// tape_test.cpp - acceptance test of the Auxiox TAPE module (dsp/tape.h, params/tape_params.h).
//
// SPDX-License-Identifier: MIT
//
// Build and run from the SDK root:
//   c++ -std=c++17 -O2 -Iframework plugins/AuxioxModules/tests/tape_test.cpp -o /tmp/tape_test && /tmp/tape_test
//
//   Part A  Binding: ids, names, ranges / defaults / tapers, settings() mapping, value text.
//   Part B  Module contract (MODULES.md): latency, off = input delayed by latency() bit-exact,
//           click-free power switching, reset and power-on clear the tails, determinism,
//           levels and DC at the defaults.
//   Part C  Filter, clipper and table unit checks, then the machine: linear response, Flux
//           sweep, even / odd balance, wow, noise, echo, Input monitor, rate independence,
//           click-free model switching.
//   Part D  Robustness: every parameter at its extremes, random parameters every block, random
//           block sizes 1..512, at 44.1, 48 and 96 kHz.
//   Part E  CPU in ns per stereo frame.
//
// Prints one PASS / FAIL line per check and a final Result line; exit code 0 = all pass.

#include "../dsp/tape.h"
#include "../params/tape_params.h"

#include <algorithm>
#include <chrono>
#include <complex>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <set>
#include <string>
#include <vector>

using namespace auxiox;

namespace {

int g_fail = 0, g_pass = 0;
std::string fmt(const char* f, ...)
{
    char b[600];
    va_list a;
    va_start(a, f);
    std::vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}
void check(bool ok, const std::string& what, const std::string& detail = "")
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.empty() ? "" : "  ", detail.c_str());
    if (ok) ++g_pass; else ++g_fail;
}
void section(const char* s) { std::printf("\n== %s\n", s); }
double toDb(double g) { return 20.0 * std::log10(g > 1e-30 ? g : 1e-30); }
double fromDb(double d) { return std::pow(10.0, d / 20.0); }
constexpr double kPi = 3.14159265358979323846;

using Buf = std::vector<float>;

TapeSettings onS() { TapeSettings s; s.enabled = true; return s; }
TapeSettings quietS() { TapeSettings s = onS(); s.noiseDb = -41.0f; return s; }   // noise off

void runBlocks(TapeMachine& t, Buf& L, Buf& R, int block = 256, size_t from = 0, size_t to = SIZE_MAX)
{
    mpc::ScopedDenormalsOff ftz;   // what the framework does around process()
    to = std::min(to, L.size());
    for (size_t p = from; p < to; p += (size_t)block)
    {
        const int n = (int)std::min<size_t>((size_t)block, to - p);
        t.process(L.data() + p, R.data() + p, n);
    }
}
struct Mod
{
    TapeMachine t;
    Mod(double fs, const TapeSettings& s) { t.setSettings(s); t.prepare(fs, 512); t.reset(); }
};
// Processes x on both channels (copies); returns L, optionally R.
Buf render(double fs, const TapeSettings& s, const Buf& x, Buf* rOut = nullptr, int block = 256)
{
    Mod m(fs, s);
    Buf L = x, R = x;
    runBlocks(m.t, L, R, block);
    if (rOut) *rOut = R;
    return L;
}

Buf sine(double fs, double f, double amp, size_t n, double ph = 0.0)
{
    Buf b(n);
    for (size_t i = 0; i < n; ++i) b[i] = (float)(amp * std::sin(2.0 * kPi * f * (double)i / fs + ph));
    return b;
}
double rms(const Buf& b, size_t a, size_t e)
{
    double s = 0.0;
    for (size_t i = a; i < e; ++i) s += (double)b[i] * (double)b[i];
    return std::sqrt(s / (double)(e - a));
}
double peak(const Buf& b, size_t a, size_t e)
{
    double p = 0.0;
    for (size_t i = a; i < e; ++i) p = std::max(p, (double)std::fabs(b[i]));
    return p;
}
double mean(const Buf& b, size_t a, size_t e)
{
    double s = 0.0;
    for (size_t i = a; i < e; ++i) s += (double)b[i];
    return s / (double)(e - a);
}
// Amplitude of the component at f over [a, e) (Hann window, amplitude-corrected).
double tone(const Buf& b, size_t a, size_t e, double f, double fs)
{
    std::complex<double> acc = 0.0;
    double ws = 0.0;
    const size_t n = e - a;
    const std::complex<double> rot = std::polar(1.0, -2.0 * kPi * f / fs);
    std::complex<double> ph = std::polar(1.0, -2.0 * kPi * f * (double)a / fs);
    for (size_t i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * (double)i / (double)(n - 1));
        ws += w;
        acc += w * (double)b[a + i] * ph;
        ph *= rot;
    }
    return 2.0 * std::abs(acc) / ws;
}
// Harmonics 2..7 relative to the fundamental (linear).
double thdOf(const Buf& b, size_t a, size_t e, double f, double fs)
{
    const double h1 = tone(b, a, e, f, fs);
    double s = 0.0;
    for (int k = 2; k <= 7; ++k) if (k * f < 0.48 * fs) { const double h = tone(b, a, e, k * f, fs); s += h * h; }
    return std::sqrt(s) / (h1 > 1e-30 ? h1 : 1e-30);
}
// Largest |second difference| over [a, e): a click detector.
double d2max(const Buf& b, size_t a, size_t e)
{
    double m = 0.0;
    for (size_t i = std::max<size_t>(a, 2); i < e && i < b.size(); ++i)
        m = std::max(m, (double)std::fabs((double)b[i] - 2.0 * (double)b[i - 1] + (double)b[i - 2]));
    return m;
}
bool allFinite(const Buf& b) { for (float v : b) if (!std::isfinite(v)) return false; return true; }

// A 2nd-order RBJ high-pass for the measurements.
struct TestHp
{
    double b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    TestHp(double f, double fs)
    {
        const double w = 2.0 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2.0 * 0.70710678);
        const double a0 = 1.0 + al;
        b0 = (1.0 + c) / 2.0 / a0; b1 = -(1.0 + c) / a0; b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
    }
    double run(double x) { const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
};
Buf highPassed(const Buf& b, double f, double fs)
{
    TestHp h1(f, fs), h2(f, fs);
    Buf o(b.size());
    for (size_t i = 0; i < b.size(); ++i) o[i] = (float)h2.run(h1.run((double)b[i]));
    return o;
}
// 4th-order low-pass (RBJ x 2) for band measurements.
Buf lowPassed(const Buf& b, double f, double fs)
{
    const double w = 2.0 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2.0 * 0.70710678), a0 = 1.0 + al;
    const double b0 = (1.0 - c) / 2.0 / a0, b1 = (1.0 - c) / a0, a1 = -2.0 * c / a0, a2 = (1.0 - al) / a0;
    double s[2][4] = {};
    Buf o(b.size());
    for (size_t i = 0; i < b.size(); ++i)
    {
        double x = (double)b[i];
        for (int k = 0; k < 2; ++k)
        {
            double* z = s[k];
            const double y = b0 * x + b1 * z[0] + b0 * z[1] - a1 * z[2] - a2 * z[3];
            z[1] = z[0]; z[0] = x; z[3] = z[2]; z[2] = y;
            x = y;
        }
        o[i] = (float)x;
    }
    return o;
}
// Click detector: the largest 4th-order 5 kHz high-passed sample in [a, e). A step, a gap or a
// burst of ringing shows up here; a smooth gain or crossfade does not.
double clickPeak(const Buf& y, size_t a, size_t e, double fs)
{
    const Buf h = highPassed(y, 5000.0, fs);
    return peak(h, a, e);
}
// Switching is click-free when its HF peak stays within 2x the steady state, or below -75 dBFS.
bool clickFree(double during, double steady) { return during <= std::max(2.0 * steady, fromDb(-75.0)); }

// Frequency response of a biquad / all-pass at f.
std::complex<double> resp(const tape_detail::Bq& c, double f, double fs)
{
    const std::complex<double> z1 = std::polar(1.0, -2.0 * kPi * f / fs), z2 = z1 * z1;
    return (c.b0 + c.b1 * z1 + c.b2 * z2) / (1.0 + c.a1 * z1 + c.a2 * z2);
}
std::complex<double> respAp1(double c, double f, double fs)
{
    const std::complex<double> z1 = std::polar(1.0, -2.0 * kPi * f / fs);
    return (c + z1) / (1.0 + c * z1);
}
std::complex<double> respAp2(const tape_detail::Ap2& a, double f, double fs)
{
    const std::complex<double> z1 = std::polar(1.0, -2.0 * kPi * f / fs), z2 = z1 * z1;
    return (a.a2 + a.a1 * z1 + z2) / (1.0 + a.a1 * z1 + a.a2 * z2);
}

// A plugin that hosts only the TAPE binding.
struct BindPlug : mpc::Plugin
{
    tape_params::Map map;
    static mpc::PluginInfo inf() { mpc::PluginInfo i; i.name = "TapeTest"; i.vendor = "Auxiox"; return i; }
    BindPlug() : mpc::Plugin(inf()) { tape_params::declare(*this, map); }
    void process(mpc::ProcessContext&) override {}
};

const char* kModelName[5] = { "15/Nom", "15/Over", "7.5/Nom", "7.5/Over", "Input" };
TapeSettings forModel(TapeSettings s, int model)
{
    s.monitor = model == 4 ? 0 : 1;
    s.speed = model < 2 ? 1 : 0;
    s.bias = (model == 1 || model == 3) ? 1 : 0;
    return s;
}

// Gain (dB) of a steady sine at f through the module.
double sineGainDb(double fs, const TapeSettings& s, double f, double ampDb, double secs = 0.6)
{
    const size_t n = (size_t)(secs * fs);
    const Buf x = sine(fs, f, fromDb(ampDb), n);
    const Buf y = render(fs, s, x);
    const size_t a = n / 2;
    return toDb(tone(y, a, n, f, fs) / tone(x, a, n, f, fs));
}

// =============================================================================================
void partA()
{
    section("A  Binding");
    BindPlug p;
    using namespace tape_params;
    check(p.numParams() == kNumFields, "declare() adds every field", fmt("%d params", p.numParams()));

    std::set<std::string> ids, names;
    bool idsOk = true, namesOk = true, prefixOk = true, choicesOk = true;
    std::string longName, badId;
    const char* taken[] = { "Echo Mix", "Echo Input", "Echo Output", "Slap Time", "Slap Sync", "Slap Div", "Tape Speed",
                            "Slap Fbk", "Slap HP", "Slap Damp", "Slap Level", "Slap Mod", "Slap>Plate", "Slap>Out",
                            "Send Plate", "Send Out", "Slap Mute", "Slap Solo", "Pre-Delay", "Plate RT", "RT Low",
                            "RT High", "Plate HP", "Plate Damp", "Plate Level", "Plate Mod", "Plate Mute", "Plate Solo",
                            "Echo", "Echo Time", "Filter", "Resonance", "Filter On", "Filter Hz", "Amount", "Mix",
                            "Input", "Output", "Width" };
    bool clash = false;
    std::string clashName;
    for (int f = 0; f < kNumFields; ++f)
    {
        const mpc::Param& q = p.param(p.map.index[f]);
        if (!ids.insert(q.id).second) { idsOk = false; badId = q.id; }
        if (!names.insert(q.name).second) namesOk = false;
        if (q.name.size() > 12) { namesOk = false; longName = q.name; }
        for (char c : q.id) if (c >= 'A' && c <= 'Z') prefixOk = false;
        if (f == kOn ? q.id != "tape_on" : q.id.rfind("tp_", 0) != 0) { prefixOk = false; badId = q.id; }
        for (const char* t : taken) if (q.name == t) { clash = true; clashName = q.name; }
        for (const std::string& c : q.choices) if (c.size() > 8) choicesOk = false;
    }
    check(idsOk, "ids unique", badId);
    check(prefixOk, "ids lower case, prefix tp_, power switch tape_on", badId);
    check(namesOk, "names unique and <= 12 characters", longName);
    check(!clash, "no name used by another module of the plugin", clashName);
    check(choicesOk, "choice labels <= 8 characters");
    const mpc::Param& pw = p.param(p.map.index[kOn]);
    check(kOn == kNumFields - 1 && pw.name == "Tape On" && pw.def == 0.0f && pw.kind == mpc::Param::Kind::Bool,
          "power switch: last field, \"Tape On\", default Off");

    // Ranges, defaults and tapers.
    struct R { int f; float lo, hi, def; };
    const R ranges[] = { { kRecord, -18, 18, 0 }, { kPlayback, -18, 18, 0 }, { kFlux, 0, 100, 25 }, { kWow, 0, 100, 50 },
                         { kNoise, -41, 0, 0 }, { kDelayTime, 1, 500, 133 }, { kDelayLevel, 0, 100, 0 },
                         { kLowPass, 200, 16000, 3500 }, { kSpread, 0, 0.1f, 0.01f } };
    bool rOk = true;
    std::string rBad;
    for (const R& r : ranges)
    {
        const mpc::Param& q = p.param(p.map.index[r.f]);
        if (q.min != r.lo || q.max != r.hi || q.def != r.def || q.logarithmic || q.skew != 1.0f) { rOk = false; rBad = q.id; }
    }
    struct Ch { int f; int n; float def; };
    const Ch chs[] = { { kSpeed, 2, 1 }, { kBias, 2, 1 }, { kMonitor, 2, 1 }, { kDelayType, 2, 0 }, { kEmphasis, 2, 1 }, { kMains, 2, 0 } };
    for (const Ch& c : chs)
    {
        const mpc::Param& q = p.param(p.map.index[c.f]);
        if ((int)q.choices.size() != c.n || q.def != c.def) { rOk = false; rBad = q.id; }
    }
    if (p.param(p.map.index[kLink]).def != 1.0f || p.param(p.map.index[kAnalog]).def != 1.0f) { rOk = false; rBad = "link/analog"; }
    check(rOk, "ranges, defaults and linear tapers (Low Pass linear in Hz)", rBad);

    // Defaults: settings() of a fresh plugin == TapeSettings{}.
    const TapeSettings d = settings(p, p.map), z;
    const bool same = d.recordDb == z.recordDb && d.playbackDb == z.playbackDb && d.linkIO == z.linkIO && d.speed == z.speed &&
                      d.bias == z.bias && d.monitor == z.monitor && d.flux == z.flux && d.wowFlutter == z.wowFlutter &&
                      d.noiseDb == z.noiseDb && d.delayMs == z.delayMs && d.delayLevel == z.delayLevel &&
                      d.delayType == z.delayType && d.lowPassHz == z.lowPassHz && d.emphasis == z.emphasis &&
                      d.analog == z.analog && std::fabs(d.stereoDev - z.stereoDev) < 1e-6f && d.mains == z.mains &&
                      d.enabled == z.enabled;
    check(same, "parameter defaults == TapeSettings defaults");

    // Each field maps to its own member.
    struct M { int f; float v; std::function<bool(const TapeSettings&)> ok; };
    const M maps[] = {
        { kRecord, 6.0f, [](const TapeSettings& s) { return std::fabs(s.recordDb - 6.0f) < 1e-4f; } },
        { kPlayback, -3.0f, [](const TapeSettings& s) { return std::fabs(s.playbackDb + 3.0f) < 1e-4f; } },
        { kLink, 0.0f, [](const TapeSettings& s) { return !s.linkIO; } },
        { kSpeed, 0.0f, [](const TapeSettings& s) { return s.speed == 0; } },
        { kBias, 0.0f, [](const TapeSettings& s) { return s.bias == 0; } },
        { kMonitor, 0.0f, [](const TapeSettings& s) { return s.monitor == 0; } },
        { kFlux, 70.0f, [](const TapeSettings& s) { return std::fabs(s.flux - 70.0f) < 1e-3f; } },
        { kWow, 80.0f, [](const TapeSettings& s) { return std::fabs(s.wowFlutter - 80.0f) < 1e-3f; } },
        { kNoise, -20.0f, [](const TapeSettings& s) { return std::fabs(s.noiseDb + 20.0f) < 1e-3f; } },
        { kDelayTime, 250.0f, [](const TapeSettings& s) { return std::fabs(s.delayMs - 250.0f) < 1e-2f; } },
        { kDelayLevel, 40.0f, [](const TapeSettings& s) { return std::fabs(s.delayLevel - 40.0f) < 1e-3f; } },
        { kDelayType, 1.0f, [](const TapeSettings& s) { return s.delayType == 1; } },
        { kLowPass, 8000.0f, [](const TapeSettings& s) { return std::fabs(s.lowPassHz - 8000.0f) < 0.1f; } },
        { kEmphasis, 0.0f, [](const TapeSettings& s) { return s.emphasis == 0; } },
        { kAnalog, 0.0f, [](const TapeSettings& s) { return !s.analog; } },
        { kSpread, 0.05f, [](const TapeSettings& s) { return std::fabs(s.stereoDev - 0.05f) < 1e-5f; } },
        { kMains, 1.0f, [](const TapeSettings& s) { return s.mains == 1; } },
        { kOn, 1.0f, [](const TapeSettings& s) { return s.enabled; } },
    };
    bool mOk = (int)(sizeof maps / sizeof maps[0]) == kNumFields;
    std::string mBad;
    for (const M& m : maps)
    {
        BindPlug q;
        q.set(q.map.index[m.f], m.v);
        if (!m.ok(settings(q, q.map))) { mOk = false; mBad = q.param(q.map.index[m.f]).id; }
    }
    check(mOk, "settings() maps every field to its own member", mBad);

    // A plugin that declares only part of the module keeps the other defaults.
    {
        struct Part : mpc::Plugin
        {
            Map map;
            Part() : mpc::Plugin(BindPlug::inf()) { declare(*this, map, kFlux, kFlux); declare(*this, map, kOn, kOn); }
            void process(mpc::ProcessContext&) override {}
        } q;
        q.set(q.map.index[kFlux], 60.0f);
        const TapeSettings s = settings(q, q.map);
        check(q.numParams() == 2 && std::fabs(s.flux - 60.0f) < 1e-3f && s.speed == 1 && s.delayMs == 133.0f,
              "partial declare(): mapped fields read, unmapped keep defaults");
    }

    // Value text.
    std::string t1, t2, t3, t4, t5, t6, t7, t8;
    const bool fOk = format(kFlux, 25.0f, t1) && format(kNoise, -41.0f, t2) && format(kNoise, -12.0f, t3) &&
                     format(kDelayLevel, 0.0f, t4) && format(kLowPass, 3500.0f, t5) && format(kRecord, 3.0f, t6) &&
                     format(kSpread, 0.01f, t7) && format(kDelayTime, 133.0f, t8);
    std::string c;
    check(fOk && t1 == "185 nWb/m" && t2 == "Off" && t3 == "-12.0 dB" && t4 == "Off" && t5 == "3.50 kHz" && t6 == "+3.0 dB" &&
              t7 == "1.0 %" && t8 == "133 ms" && !format(kSpeed, 1.0f, c) && !format(kOn, 1.0f, c),
          "value text (Flux in nWb/m, Noise Off, units); choices and On/Off use the default text",
          t1 + " | " + t2 + " | " + t3 + " | " + t4 + " | " + t5 + " | " + t6 + " | " + t7 + " | " + t8);
    {
        std::string a, b;
        format(kFlux, 0.0f, a); format(kFlux, 100.0f, b);
        check(a == "150 nWb/m" && b == "1020 nWb/m", "Flux display range 150..1020 nWb/m", a + " .. " + b);
    }
}

// =============================================================================================
void partB()
{
    section("B  Module contract");
    // Latency.
    {
        struct L { double fs; int d; };
        const L ls[] = { { 44100.0, 59 }, { 48000.0, 64 }, { 88200.0, 118 }, { 96000.0, 128 } };
        bool ok = true;
        std::string det;
        for (const L& l : ls)
        {
            Mod m(l.fs, onS());
            int lat = m.t.latency();
            TapeSettings s = onS();
            s.speed = 0; s.monitor = 0; s.delayLevel = 80; s.emphasis = 0; s.wowFlutter = 100;
            m.t.setSettings(s);
            Buf a(300, 0.1f), b(300, 0.1f);
            runBlocks(m.t, a, b);
            m.t.setSettings(TapeSettings());
            if (lat != l.d || m.t.latency() != l.d) ok = false;
            det += fmt("%.1fk:%d ", l.fs / 1000.0, lat);
        }
        check(ok, "latency() = D0 = round(128 fs / 96000), constant under any setting", det);
    }

    // Off = input delayed by latency(), bit-exact (random blocks); also after having been on.
    {
        const double fs = 44100.0;
        uint32_t r = 12345u;
        const size_t n = 60000;
        Buf x(n), y(n);
        for (size_t i = 0; i < n; ++i) { r = r * 1664525u + 1013904223u; x[i] = (float)((int32_t)r * (1.0 / 2147483648.0)); }
        for (int pass = 0; pass < 2; ++pass)
        {
            TapeSettings s = onS();
            s.enabled = pass == 1;
            s.delayLevel = 60.0f;
            Mod m(fs, s);
            Buf L = x, R = x;
            for (size_t i = 0; i < n; ++i) R[i] = -x[i];
            mpc::ScopedDenormalsOff ftz;
            size_t p = 0;
            uint32_t rb = 99u;
            size_t offAt = pass == 1 ? 10000 : 0;
            while (p < n)
            {
                rb = rb * 1664525u + 1013904223u;
                int bs = 1 + (int)((rb >> 8) % 512u);
                if (p + (size_t)bs > n) bs = (int)(n - p);
                if (pass == 1 && p >= offAt) { s.enabled = false; m.t.setSettings(s); }
                m.t.process(L.data() + p, R.data() + p, bs);
                p += (size_t)bs;
            }
            const int D = m.t.latency();
            const size_t from = pass == 0 ? 0 : offAt + 512 + (size_t)(0.031 * fs);
            bool exact = true;
            for (size_t i = from; i < n; ++i)
            {
                const float ex = i >= (size_t)D ? x[i - (size_t)D] : 0.0f;
                if (std::memcmp(&L[i], &ex, sizeof(float)) != 0) { exact = false; break; }
                const float exR = i >= (size_t)D ? -x[i - (size_t)D] : 0.0f;
                if (std::memcmp(&R[i], &exR, sizeof(float)) != 0) { exact = false; break; }
            }
            check(exact, pass == 0 ? "off = input delayed by latency(), bit-exact (random blocks 1..512)"
                                   : "switched off after running (echo on): bit-exact delayed input once faded");
        }
    }

    // Power switching is click-free: 100 Hz sine, on / off / on, with and without the echo.
    for (int echo = 0; echo < 2; ++echo)
    {
        const double fs = 44100.0;
        const size_t n = (size_t)(3.0 * fs);
        Buf x = sine(fs, 100.0, fromDb(-12.0), n, 0.7);
        TapeSettings s = quietS();
        s.enabled = false;
        if (echo) { s.delayLevel = 50.0f; s.delayType = 1; s.delayMs = 50.0f; }
        Mod m(fs, s);
        Buf L = x, R = x;
        const size_t sw[3] = { (size_t)(0.75 * fs) + 37, (size_t)(1.5 * fs) + 11, (size_t)(2.25 * fs) + 71 };
        size_t p = 0;
        for (int k = 0; k <= 3; ++k)
        {
            const size_t e = k < 3 ? sw[k] : n;
            runBlocks(m.t, L, R, 128, p, e);
            p = e;
            if (k < 3) { s.enabled = (k % 2) == 0; m.t.setSettings(s); }
        }
        const size_t w = (size_t)(0.08 * fs);
        const Buf h = highPassed(L, 5000.0, fs);
        const double steadyOn = peak(h, sw[0] + 2 * w, sw[1] - w), steadyOff = peak(h, sw[1] + 2 * w, sw[2] - w);
        double sw2 = 0.0;
        for (size_t k : sw) sw2 = std::max(sw2, peak(h, k - 10, k + w));
        const double ref = std::max(steadyOn, steadyOff);
        check(clickFree(sw2, ref), echo ? "power on / off is click-free (echo running, Slap 50 ms)" : "power on / off / on is click-free (30 ms crossfade)",
              fmt("HF (> 5 kHz) peak: switching %.1f dBFS, steady %.1f dBFS", toDb(sw2), toDb(ref)));
    }

    // reset() and power-on clear every tail.
    {
        const double fs = 44100.0;
        TapeSettings s = quietS();
        s.delayLevel = 90.0f;
        s.delayMs = 100.0f;
        Mod m(fs, s);
        Buf L = sine(fs, 300.0, 0.5, (size_t)(0.5 * fs)), R = L;
        runBlocks(m.t, L, R);
        m.t.reset();
        Buf Z((size_t)(0.5 * fs), 0.0f), Z2 = Z;
        runBlocks(m.t, Z, Z2);
        check(peak(Z, 0, Z.size()) < 1e-6, "reset() clears the tape and the echo line", fmt("peak after reset %.2e", peak(Z, 0, Z.size())));

        Mod m2(fs, s);
        Buf A = sine(fs, 300.0, 0.5, (size_t)(0.5 * fs)), B = A;
        runBlocks(m2.t, A, B);
        s.enabled = false;
        m2.t.setSettings(s);
        Buf Q((size_t)(0.2 * fs), 0.0f), Q2 = Q;
        runBlocks(m2.t, Q, Q2);                                  // fades out with the echo still ringing
        s.enabled = true;
        m2.t.setSettings(s);
        Buf P((size_t)(0.6 * fs), 0.0f), P2 = P;
        runBlocks(m2.t, P, P2);
        check(peak(P, 0, P.size()) < 1e-6, "switching on from fully off starts clean (no old echo tail)",
              fmt("peak %.2e", peak(P, 0, P.size())));
    }

    // Determinism (fixed-seed noise).
    {
        const double fs = 48000.0;
        TapeSettings s = onS();
        s.delayLevel = 30.0f;
        const Buf x = sine(fs, 440.0, 0.2, 30000);
        const Buf a = render(fs, s, x, nullptr, 100), b = render(fs, s, x, nullptr, 100);
        check(std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0, "renders are repeatable (fixed-seed noise)");
        const Buf c = render(fs, s, x, nullptr, 37);
        double md = 0.0;
        for (size_t i = 0; i < a.size(); ++i) md = std::max(md, (double)std::fabs(a[i] - c[i]));
        check(md < 1e-6, "output does not depend on the block size", fmt("max diff %.2e (blocks 100 vs 37)", md));
    }

    // Levels at the defaults (noise on, as shipped).
    {
        const double fs = 44100.0;
        const size_t n = (size_t)(1.0 * fs);
        const Buf x = sine(fs, 1000.0, fromDb(-18.0) * std::sqrt(2.0), n);
        const Buf y = render(fs, onS(), x);
        const double g = toDb(rms(y, n / 2, n) / rms(x, n / 2, n));
        check(std::fabs(g) < 1.0, "defaults: 1 kHz at -18 dBFS RMS (0 VU) passes at unity within 1 dB", fmt("%+.2f dB", g));

        // Program-like noise (pink-ish, -18 dBFS RMS), and the jump when switched on at the defaults.
        Buf pn((size_t)(3.0 * fs));
        uint32_t r = 7u;
        double b0 = 0, b1 = 0, b2 = 0;
        for (float& v : pn)
        {
            r = r * 1664525u + 1013904223u;
            const double w = (int32_t)r * (1.0 / 2147483648.0);
            b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
            v = (float)(b0 + b1 + b2 + w * 0.1848);
        }
        pn = highPassed(pn, 60.0, fs);                          // program material above the subsonic filter
        const double k = fromDb(-18.0) / rms(pn, 0, pn.size());
        for (float& v : pn) v = (float)(v * k);
        const Buf yp = render(fs, onS(), pn);
        const double gp = toDb(rms(yp, pn.size() / 3, pn.size()) / rms(pn, pn.size() / 3, pn.size()));
        check(std::fabs(gp) < 1.0, "defaults: pink noise (> 60 Hz) at -18 dBFS RMS within 1 dB", fmt("%+.2f dB", gp));

        TapeSettings s = onS();
        s.enabled = false;
        Mod m(fs, s);
        Buf L = pn, R = pn;
        const size_t at = (size_t)(1.5 * fs);
        runBlocks(m.t, L, R, 256, 0, at);
        s.enabled = true;
        m.t.setSettings(s);
        runBlocks(m.t, L, R, 256, at, L.size());
        const size_t w = (size_t)(0.3 * fs);
        const double before = rms(L, at - w, at), after = rms(L, at + (size_t)(0.05 * fs), at + (size_t)(0.05 * fs) + w);
        check(std::fabs(toDb(after / before)) < 1.0, "switching on at the defaults: no level jump (pink noise, 300 ms windows)",
              fmt("%+.2f dB", toDb(after / before)));

        // Hot levels: tape saturation compresses, it never boosts; peaks stay below 0 dBFS.
        double g6 = 0, g0 = 0, pk0 = 0;
        {
            const Buf x6 = sine(fs, 1000.0, fromDb(-6.0) * std::sqrt(2.0), n), y6 = render(fs, onS(), x6);
            g6 = toDb(rms(y6, n / 2, n) / rms(x6, n / 2, n));
            const Buf x0 = sine(fs, 1000.0, 1.0, n), y0 = render(fs, onS(), x0);
            g0 = toDb(rms(y0, n / 2, n) / rms(x0, n / 2, n));
            pk0 = peak(y0, n / 2, n);
        }
        check(g6 < 0.5 && g0 < g6 && pk0 < 1.0, "defaults: hot input saturates (compresses), output peak < 0 dBFS",
              fmt("-6 dBFS RMS: %+.1f dB, 0 dBFS peak sine: %+.1f dB, out peak %.2f dBFS", g6, g0, toDb(pk0)));
    }

    // DC: an asymmetric hot signal through the defaults, and a regenerating echo.
    {
        const double fs = 44100.0;
        const size_t n = (size_t)(3.0 * fs);
        Buf x(n);
        for (size_t i = 0; i < n; ++i)
        {
            const double t = (double)i / fs;
            x[i] = (float)(0.45 * std::sin(2 * kPi * 100 * t) + 0.3 * std::cos(2 * kPi * 200 * t) + 0.15 * std::sin(2 * kPi * 1500 * t));
        }
        const Buf y = render(fs, onS(), x);
        TapeSettings e = onS();
        e.delayLevel = 100.0f;
        e.flux = 100.0f;
        const Buf ye = render(fs, e, x);
        const double m1 = mean(y, n / 3, n), m2 = mean(ye, n / 3, n);
        check(std::fabs(m1) < 1e-5 && std::fabs(m2) < 1e-5, "no DC at the output (asymmetric -3 dBFS signal; Flux 100 + FeedBack 100 %)",
              fmt("mean %.1e / %.1e", m1, m2));
    }
}

// =============================================================================================
void partC()
{
    section("C0  Filter, clipper and table unit checks");
    {
        using namespace tape_detail;
        const double fs = 44100.0;
        // Analog-prototype biquad: DC = G0, Nyquist = G2, |H(f)| = G1 when G0 = G2 = 0 dB.
        const Bq a = protoLin(1000.0, 0.7, fromDb(6.0), 1.0, fromDb(-3.0), fs);
        const Bq b = protoLin(500.0, 2.0, 1.0, fromDb(4.0), 1.0, fs);
        const double dc = std::abs(resp(a, 0.0, fs)), ny = std::abs(resp(a, fs / 2, fs)), at = std::abs(resp(b, 500.0, fs));
        check(std::fabs(toDb(dc) - 6.0) < 1e-6 && std::fabs(toDb(ny) + 3.0) < 1e-6 && std::fabs(toDb(at) - 4.0) < 1e-6,
              "analog-prototype biquad: DC = G0, Nyquist = G2, |H(f)| = G1",
              fmt("%.3f / %.3f / %.3f dB", toDb(dc), toDb(ny), toDb(at)));
        // All-passes are flat; LP3 / HP3 at Q = 1 are power-complementary, -3 dB at f.
        double worst = 0.0, comp = 0.0;
        const double c1 = ap1Coef(2000.0, fs);
        const Ap2 A2 = ap2Coef(2000.0, 1.0, fs);
        for (double f = 10.0; f < 22000.0; f *= 1.2)
        {
            const auto p = respAp1(c1, f, fs), q = respAp2(A2, f, fs);
            worst = std::max(worst, std::max(std::fabs(std::abs(p) - 1.0), std::fabs(std::abs(q) - 1.0)));
            const double lp = std::abs(0.5 * (p + q)), hp = std::abs(0.5 * (q - p));
            comp = std::max(comp, std::fabs(lp * lp + hp * hp - 1.0));
        }
        const double lp3 = std::abs(0.5 * (respAp1(c1, 2000.0, fs) + respAp2(A2, 2000.0, fs)));
        check(worst < 1e-9 && comp < 1e-9 && std::fabs(toDb(lp3) + 3.0103) < 0.01,
              "all-passes flat; LP3 / HP3 split power-complementary, -3 dB at f",
              fmt("dev %.1e, comp %.1e, LP3(f) %.2f dB", worst, comp, toDb(lp3)));
        // First-order shelves.
        const Shelf ls = shelf(200.0, fromDb(-12.0), 1.0, fs);
        auto shelfResp = [&](const Shelf& s, double f) { return s.kS + s.kD * respAp1(s.c, f, fs); };
        check(std::fabs(toDb(std::abs(shelfResp(ls, 0.0))) + 12.0) < 1e-6 && std::fabs(std::abs(shelfResp(ls, fs / 2)) - 1.0) < 1e-9,
              "first-order shelf from an all-pass: DC and Nyquist gains");
        // Soft clipper == its formula; asymmetry 0.5 limits the positive half only.
        double cmax = 0.0;
        const int orders[] = { 1, 2, 3, 4, 6 };
        for (int n : orders)
            for (double h = -40.0; h <= 40.0; h += 0.013)
            {
                const double T = 0.2, m = std::fabs(h);
                const double ref = h * std::pow(std::pow(T, n) / (std::pow(T, n) + std::pow(m, n)), 1.0 / n);
                cmax = std::max(cmax, std::fabs(softclip(h, 1.0 / T, makeClip(n, 0.0)) - ref) / (std::fabs(ref) + 1e-12));
            }
        const double pos = softclip(1.0, 10.0, makeClip(2, 0.5)), neg = softclip(-1.0, 10.0, makeClip(2, 0.5));
        check(cmax < 1e-8 && pos < 0.11 && neg == -1.0, "soft clipper matches its formula for orders 1,2,3,4,6 (rel. err < 1e-8); a = 0.5 limits + only",
              fmt("max rel err %.1e", cmax));
        double ce = 0.0;
        for (double v = 1.0; v < 1e18; v *= 1.37) ce = std::max(ce, std::fabs(invCbrt(v) * std::cbrt(v) - 1.0));
        check(ce < 1e-9, "fast inverse cube root (1 .. 1e18)", fmt("max rel err %.1e", ce));
        // Flux curves at the breakpoints, and the Input model forces nominal Flux.
        bool fl = true;
        for (int i = 0; i < 9; ++i)
            for (int m = 0; m < 4; ++m)
                for (int r = 0; r < 6; ++r) if (fluxCurve(kFlux[m][r], kFluxX[i]) != kFlux[m][r][i]) fl = false;
        check(fl && std::fabs(fluxCurve(kFlux[3][kFIn], 465.0) - 0.5) < 1e-12 && fluxNwbm(25.0) == 185.0,
              "Flux curves: breakpoints exact, linear between, 25 -> 185 nWb/m");
        Mod a1(44100.0, forModel(onS(), 4)), a2(44100.0, [] { TapeSettings s = forModel(onS(), 4); s.flux = 90; return s; }());
        check(std::fabs(a1.t.inputGainDb() + 5.0) < 1e-9 && std::fabs(a2.t.inputGainDb() + 5.0) < 1e-9 && std::fabs(a1.t.outputGainDb() - 5.0) < 1e-9,
              "Input monitor: Flux forced to nominal (in -5 dB / out +5 dB, any Flux)");
        // Link I/O: Record Level drives the tape, the output follows -Record (gain-neutral).
        TapeSettings l1 = onS(), l2 = onS(), l3 = onS();
        l1.recordDb = 9.0f; l2.recordDb = 9.0f; l2.linkIO = false; l3.recordDb = -18.0f; l3.playbackDb = 12.0f;
        Mod m1(44100.0, l1), m2(44100.0, l2), m3(44100.0, l3), m0(44100.0, onS());
        check(std::fabs(m1.t.inputGainDb() - m0.t.inputGainDb() - 9.0) < 1e-9 && std::fabs(m1.t.outputGainDb() - m0.t.outputGainDb() + 9.0) < 1e-9 &&
                  std::fabs(m2.t.outputGainDb() - m0.t.outputGainDb()) < 1e-9 && std::fabs(m3.t.outputGainDb() - m0.t.outputGainDb() - 18.0) < 1e-9,
              "Link I/O: Record +9 dB -> output -9 dB when linked, unchanged when not; linked Playback held to +18 dB");
    }

    section("C1  Linear response per model (noise off, Flux 0, wow 0, echo off, Analog off)");
    {
        const double fs = 44100.0;
        const double fr[] = { 15, 20, 27, 32, 40, 50, 60, 80, 100, 200, 500, 1000, 2000, 4500, 8000, 10000, 12000, 15000, 18000, 20000 };
        const int nf = (int)(sizeof fr / sizeof fr[0]);
        double g[5][32];
        std::printf("      Hz:");
        for (double f : fr) std::printf(" %6.0f", f);
        std::printf("\n");
        for (int m = 0; m < 5; ++m)
        {
            TapeSettings s = forModel(quietS(), m);
            s.flux = 0.0f; s.wowFlutter = 0.0f; s.analog = false;
            std::printf("%8s:", kModelName[m]);
            for (int i = 0; i < nf; ++i) { g[m][i] = sineGainDb(fs, s, fr[i], -40.0, fr[i] < 50 ? 1.2 : 0.4); std::printf(" %+6.2f", g[m][i]); }
            std::printf("\n");
        }
        auto at = [&](int m, double f) { for (int i = 0; i < nf; ++i) if (fr[i] == f) return g[m][i]; return 0.0; };
        auto maxIn = [&](int m, double a, double b) { double v = -1e9; for (int i = 0; i < nf; ++i) if (fr[i] >= a && fr[i] <= b) v = std::max(v, g[m][i]); return v; };
        bool bump = true, sub = true, mid = true, hf15 = true, hf75 = true, head = true;
        std::string det, hdet;
        const double headDb[4] = { 3.0, 3.0, 3.8, 4.3 };
        for (int m = 0; m < 4; ++m)
        {
            const double ref = at(m, 1000.0);
            if (at(m, 15.0) - ref > -6.0) sub = false;
            if (std::fabs(ref) > 1.0) mid = false;
            // The Head EQ section itself: an LF shelf of +3 / +3 / +3.8 / +4.3 dB below 55 / 32 Hz.
            tape_detail::Coefs c;
            tape_detail::designEngine(c, m, false, 1, 0.0, 0.0, fs);
            const double lo = toDb(std::abs(resp(c.ch[0].head, 1.0, fs))), hi = toDb(std::abs(resp(c.ch[0].head, 2000.0, fs)));
            if (!c.headOn || std::fabs(lo - headDb[m]) > 0.05 || std::fabs(hi) > 0.1) head = false;
            hdet += fmt("%s %+.2f/%+.2f ", kModelName[m], lo, hi);
        }
        for (int m = 0; m < 2; ++m)
        {
            const double b = maxIn(m, 40.0, 80.0) - at(m, 1000.0);
            if (b < 0.5) bump = false;
            det += fmt("%s %+.1f dB ", kModelName[m], b);
        }
        check(head, "Head EQ: +3 / +3 / +3.8 / +4.3 dB LF shelf, flat above (1 Hz / 2 kHz)", hdet);
        for (int m = 0; m < 2; ++m) if (std::fabs(at(m, 15000.0) - at(m, 1000.0)) > 3.0) hf15 = false;
        for (int m = 2; m < 4; ++m) if (at(m, 15000.0) - at(m, 1000.0) > -4.0) hf75 = false;
        check(bump, "15 ips: head bump above the subsonic filter (40..80 Hz >= +0.5 dB re 1 kHz)", det);
        check(sub, "subsonic roll-off: 15 Hz at least 6 dB below 1 kHz in every Repro model");
        check(mid, "mid band (1 kHz) within 1 dB of unity in every Repro model at Flux 0");
        check(hf15, "15 ips: 15 kHz within 3 dB of 1 kHz", fmt("%+.1f / %+.1f dB", at(0, 15000) - at(0, 1000), at(1, 15000) - at(1, 1000)));
        check(hf75, "7.5 ips: HF roll-off, 15 kHz >= 4 dB below 1 kHz (output LP 12 / 10.75 kHz)",
              fmt("%+.1f / %+.1f dB", at(2, 15000) - at(2, 1000), at(3, 15000) - at(3, 1000)));
        bool flat = true;
        for (int i = 0; i < nf; ++i) if (fr[i] >= 100 && fr[i] <= 10000 && std::fabs(g[4][i]) > 0.5) flat = false;
        TapeSettings in = forModel(quietS(), 4);
        in.wowFlutter = 0.0f;
        const double bell = sineGainDb(fs, in, 18794.0, -40.0) - at(4, 1000.0);
        check(flat && bell > 3.0, "Input monitor: flat 100 Hz..10 kHz within 0.5 dB, pre-in bell lifts 18.8 kHz",
              fmt("18.8 kHz %+.1f dB", bell));
        check(at(0, 4500) - at(0, 1000) > 0.3 && at(2, 15000) - at(3, 15000) > 0.5,
              "post-EQ bells (4.5 kHz lift at 15 ips) and the 10.75 kHz LP of 7.5/Over audible in the response");
        // CCIR emphasis changes the response, NAB is flat (reference).
        TapeSettings c = forModel(quietS(), 1);
        c.flux = 0; c.wowFlutter = 0; c.analog = false; c.emphasis = 0;
        const double c8k = sineGainDb(fs, c, 8000.0, -40.0) - sineGainDb(fs, c, 1000.0, -40.0);
        check(c8k - (at(1, 8000) - at(1, 1000)) > 2.0, "CCIR emphasis adds its 8 kHz lift; NAB is the flat reference",
              fmt("CCIR 8k-1k %+.1f dB vs NAB %+.1f dB", c8k, at(1, 8000) - at(1, 1000)));
    }

    section("C2  Flux sweep (1 kHz and 100 Hz at -18 dBFS)");
    {
        const double fs = 44100.0;
        const float fluxes[] = { 0, 25, 50, 75, 100 };
        for (int m : { 1, 2 })
            for (double f : { 1000.0, 100.0 })
            {
                double lv[5], th[5];
                const size_t n = (size_t)(0.6 * fs);
                const Buf x = sine(fs, f, fromDb(-18.0), n);
                for (int k = 0; k < 5; ++k)
                {
                    TapeSettings s = forModel(quietS(), m);
                    s.flux = fluxes[k];
                    s.wowFlutter = 0.0f;
                    const Buf y = render(fs, s, x);
                    lv[k] = toDb(tone(y, n / 2, n, f, fs) / tone(x, n / 2, n, f, fs));
                    th[k] = toDb(thdOf(y, n / 2, n, f, fs));
                }
                double lo = 1e9, hi = -1e9;
                bool rising = true;
                for (int k = 0; k < 5; ++k) { lo = std::min(lo, lv[k]); hi = std::max(hi, lv[k]); if (k > 0 && th[k] < th[k - 1] - 1.0) rising = false; }
                check(hi - lo < 5.0 && rising && th[4] - th[0] > 10.0,
                      fmt("%s, %.0f Hz: level roughly constant over Flux (record drive moves 17 dB), THD rises", kModelName[m], f),
                      fmt("level %+.1f..%+.1f dB; THD %.0f %.0f %.0f %.0f %.0f dB", lo, hi, th[0], th[1], th[2], th[3], th[4]));
            }
        // 7.5 ips: HF compression from the HF band clipper at ~9 kHz: at -24 dBFS and Flux 100, a
        // 12 kHz tone compresses more than a 1 kHz tone (re -50 dBFS); at 15 ips (split at 20 kHz) not.
        auto hfComp = [&](int m) {
            TapeSettings s = forModel(quietS(), m);
            s.flux = 100.0f; s.wowFlutter = 0.0f;
            const double c12 = sineGainDb(fs, s, 12000.0, -24.0) - sineGainDb(fs, s, 12000.0, -50.0);
            const double c1 = sineGainDb(fs, s, 1000.0, -24.0) - sineGainDb(fs, s, 1000.0, -50.0);
            return c12 - c1;
        };
        double hc[4];
        for (int m = 0; m < 4; ++m) hc[m] = hfComp(m);
        check(hc[2] < -2.0 && hc[3] < -2.0 && std::fabs(hc[0]) < 1.0 && std::fabs(hc[1]) < 1.0,
              "7.5 ips shows HF compression (HF clipper >= 9 kHz), 15 ips does not",
              fmt("12 kHz minus 1 kHz compression at -24 dBFS: 15/Nom %+.1f, 15/Over %+.1f, 7.5/Nom %+.1f, 7.5/Over %+.1f dB",
                  hc[0], hc[1], hc[2], hc[3]));
    }

    section("C3  Even / odd balance");
    {
        using namespace tape_detail;
        const double fs = 44100.0;
        ThdK pre, post;
        designThd(pre, kModels[1].pre, true, fs);
        designThd(post, kModels[1].postThd, true, fs);
        auto harm = [&](const ThdK& k, double amp, double& h2, double& h3) {
            const size_t n = 44100;
            Buf y(n);
            double st[3] = { 0, 0, 0 };
            for (size_t i = 0; i < n; ++i)
            {
                const double v = amp * std::sin(2 * kPi * 1000.0 * (double)i / fs);
                y[i] = (float)thdStage(k, st, v);   // the harmonics alone
            }
            h2 = tone(y, n / 2, n, 2000.0, fs);
            h3 = tone(y, n / 2, n, 3000.0, fs);
        };
        double a2, a3, b2, b3;
        harm(pre, 1.0, a2, a3);
        harm(post, 1.0, b2, b3);
        check(a2 > 10.0 * a3, "PRE-THD (p 2, E -0.5): 2nd harmonic dominant", fmt("H2 %.1f dB, H3 %.1f dB", toDb(a2), toDb(a3)));
        check(b3 > 10.0 * b2, "POST-THD (p 1, E +0.5): odd (3rd) harmonic dominant; with E = +0.5 the THD formula is odd-symmetric",
              fmt("H2 %.1f dB, H3 %.1f dB", toDb(b2), toDb(b3)));
        // The whole machine: both kinds (mixed).
        TapeSettings s = quietS();
        s.flux = 75.0f; s.wowFlutter = 0.0f;
        const size_t n = 44100;
        const Buf x = sine(fs, 1000.0, fromDb(-12.0), n), y = render(fs, s, x);
        const double h1 = tone(y, n / 2, n, 1000, fs), h2 = tone(y, n / 2, n, 2000, fs) / h1, h3 = tone(y, n / 2, n, 3000, fs) / h1;
        TapeSettings sa = s;
        sa.analog = false;
        const Buf ya = render(fs, sa, x);
        const double h2a = tone(ya, n / 2, n, 2000, fs) / tone(ya, n / 2, n, 1000, fs);
        check(h2 > fromDb(-70) && h3 > fromDb(-70) && h2 > 3.0 * h2a, "full machine: 2nd and 3rd harmonics (mixed); Analog off removes most of the 2nd",
              fmt("H2 %.1f dB, H3 %.1f dB, H2 with Analog off %.1f dB", toDb(h2), toDb(h3), toDb(h2a)));
    }

    section("C4  Wow & flutter");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        // Measured: period of a 1 kHz tone from interpolated zero crossings.
        auto measure = [&](float wow, double& maxDev, double& modHz) {
            TapeSettings s = quietS();
            s.wowFlutter = wow; s.analog = false; s.flux = 0.0f;
            const size_t n = (size_t)(2.5 * fs);
            const Buf y = render(fs, s, sine(fs, 1000.0, fromDb(-30.0), n));
            std::vector<double> zc;
            for (size_t i = (size_t)(0.5 * fs); i < n; ++i)
                if (y[i - 1] < 0.0f && y[i] >= 0.0f) zc.push_back((double)(i - 1) + (double)y[i - 1] / (double)(y[i - 1] - y[i]));
            std::vector<double> per;
            for (size_t k = 1; k < zc.size(); ++k) per.push_back(zc[k] - zc[k - 1]);
            double mp = 0.0;
            for (double p : per) mp += p;
            mp /= (double)per.size();
            maxDev = 0.0;
            int cross = 0;
            for (size_t k = 0; k < per.size(); ++k)
            {
                maxDev = std::max(maxDev, std::fabs(per[k] / mp - 1.0));
                if (k > 0 && (per[k - 1] - mp) < 0.0 && (per[k] - mp) >= 0.0) ++cross;
            }
            modHz = (double)cross / (zc.back() - zc.front()) * fs;
        };
        double d50, r50, d100, r100;
        measure(50.0f, d50, r50);
        measure(100.0f, d100, r100);
        Mod m(fs, [] { TapeSettings s = quietS(); s.wowFlutter = 100.0f; return s; }());
        const double analytic = m.t.wowDepthSamples() * 2.0 * kPi * m.t.wowRateHz() / fs;
        check(d50 < 1e-4 && d100 > 0.007 && d100 < 0.016 && std::fabs(r100 - 20.0) < 2.0 && std::fabs(m.t.wowRateHz() - 20.0) < 1e-9,
              fmt("%.1f kHz: wow 50 -> <= 0.01 %% deviation; wow 100 -> ~1 %% at 20 Hz", fs / 1000.0),
              fmt("50: %.4f %%; 100: %.2f %% at %.1f Hz (analytic %.2f %%)", 100 * d50, 100 * d100, r100, 100 * analytic));
    }

    section("C5  Noise (Noise 0 dB, 15/Nom, silent input)");
    {
        auto noiseRun = [&](double fs, float noiseDb, int mains, double& hissDb, double& hum, double& hum50, double& pk) {
            TapeSettings s = forModel(onS(), 0);
            s.noiseDb = noiseDb; s.mains = mains;
            const size_t n = (size_t)(3.0 * fs);
            const Buf y = render(fs, s, Buf(n, 0.0f));
            const Buf h = highPassed(y, 1000.0, fs);
            hissDb = toDb(rms(h, n / 3, n));
            hum = tone(y, n / 3, n, 60.0, fs);
            hum50 = tone(y, n / 3, n, 50.0, fs);
            pk = peak(y, 0, n);
        };
        double h0, hum0, hum50a, pk0, h20, hum20, x1, pk20, hOff, humOff, x2, pkOff, hM, hm60, hm50, x3;
        noiseRun(44100.0, 0.0f, 0, h0, hum0, hum50a, pk0);
        noiseRun(44100.0, -20.0f, 0, h20, hum20, x1, pk20);
        noiseRun(44100.0, -41.0f, 0, hOff, humOff, x2, pkOff);
        noiseRun(44100.0, 0.0f, 1, hM, hm60, hm50, x3);
        check(h0 > -90.0 && h0 < -55.0, "hiss present at a tape-like level (above 1 kHz)", fmt("%.1f dBFS RMS", h0));
        check(toDb(hum0) > -95.0 && toDb(hum0) < -60.0 && hum0 > 10.0 * hum50a, "hum at the 60 Hz mains, triangle-derived, low level",
              fmt("60 Hz %.1f dBFS", toDb(hum0)));
        check(hm50 > 10.0 * hm60, "Mains 50 Hz moves the hum to 50 Hz", fmt("50 Hz %.1f dBFS, 60 Hz %.1f dBFS", toDb(hm50), toDb(hm60)));
        check(std::fabs(h20 - h0 + 20.0) < 1.0 && std::fabs(toDb(hum20 / hum0) + 20.0) < 1.0, "Noise -20 dB lowers hiss and hum by 20 dB",
              fmt("hiss %+.2f dB, hum %+.2f dB", h20 - h0, toDb(hum20 / hum0)));
        check(pkOff == 0.0, "Noise -41 (Off): silence in, silence out", fmt("peak %.1e", pkOff));
        double h96, a, b, c;
        noiseRun(96000.0, 0.0f, 0, h96, a, b, c);
        // Same in-band density: compare 1..20 kHz energy (96 kHz has twice the bandwidth above).
        auto band = [&](double fs) {
            TapeSettings s = forModel(onS(), 0);
            const size_t n = (size_t)(3.0 * fs);
            const Buf y = render(fs, s, Buf(n, 0.0f));
            const Buf h = lowPassed(highPassed(y, 1000.0, fs), 10000.0, fs);
            return toDb(rms(h, n / 3, n));
        };
        const double b44 = band(44100.0), b96 = band(96000.0);
        check(std::fabs(b44 - b96) < 1.5, "hiss in-band level independent of the sample rate (sqrt(fs/96k) law)",
              fmt("1..10 kHz: 44.1k %.1f dBFS, 96k %.1f dBFS", b44, b96));
    }

    section("C6  Echo");
    {
        const double fs = 44100.0;
        const size_t n = (size_t)(1.5 * fs);
        const size_t at = (size_t)(0.1 * fs);
        Buf burst(n, 0.0f);
        for (size_t i = 0; i < (size_t)(0.005 * fs); ++i) burst[at + i] = (float)(0.25 * std::sin(2 * kPi * 1000.0 * (double)i / fs));
        auto energy = [&](const Buf& y, double t0, double dur) { return rms(y, (size_t)(t0 * fs), (size_t)((t0 + dur) * fs)); };
        TapeSettings s = quietS();
        s.wowFlutter = 0.0f;
        s.delayType = 1; s.delayLevel = 70.0f; s.delayMs = 133.0f;
        const Buf slap = render(fs, s, burst);
        const double dry = energy(slap, 0.1, 0.01), r1 = energy(slap, 0.233, 0.012), r2 = energy(slap, 0.366, 0.012);
        check(r1 > dry * fromDb(-12.0) && r2 < r1 * fromDb(-60.0), "Slap: one repeat after Delay Time, no second",
              fmt("dry %.1f, 1st %.1f, 2nd %.1f dBFS", toDb(dry), toDb(r1), toDb(r2)));
        // Arrival time of the repeat.
        size_t pk = (size_t)(0.2 * fs);
        for (size_t i = (size_t)(0.2 * fs); i < (size_t)(0.3 * fs); ++i) if (std::fabs(slap[i]) > std::fabs(slap[pk])) pk = i;
        size_t pd = at;
        for (size_t i = at; i < at + (size_t)(0.02 * fs); ++i) if (std::fabs(slap[i]) > std::fabs(slap[pd])) pd = i;
        const double dt = 1000.0 * (double)(pk - pd) / fs;
        check(std::fabs(dt - 133.0) < 1.0, "repeat arrives Delay Time after the dry signal", fmt("%.2f ms", dt));

        s.delayType = 0; s.delayLevel = 50.0f;
        const Buf fb = render(fs, s, burst);
        const double f1 = energy(fb, 0.233, 0.012), f2 = energy(fb, 0.366, 0.012), f3 = energy(fb, 0.499, 0.012);
        check(f2 < f1 && f3 < f2 && f3 > fromDb(-80.0), "FeedBack 50 %: repeats re-enter the tape and decay",
              fmt("%.1f, %.1f, %.1f dBFS", toDb(f1), toDb(f2), toDb(f3)));

        // FeedBack 100 %: regenerates, bounded by the tape's saturation and the LP.
        for (int model : { 1, 4 })
        {
            TapeSettings r = forModel(quietS(), model);
            r.delayType = 0; r.delayLevel = 100.0f; r.delayMs = 133.0f;
            const size_t m = (size_t)(30.0 * fs);
            Buf x(m, 0.0f);
            for (size_t i = 0; i < (size_t)(0.05 * fs); ++i) x[at + i] = (float)(0.5 * std::sin(2 * kPi * 200.0 * (double)i / fs));
            const Buf y = render(fs, r, x);
            const double pA = peak(y, (size_t)(20 * fs), (size_t)(25 * fs)), pB = peak(y, (size_t)(25 * fs), m), e = rms(y, (size_t)(25 * fs), m);
            check(allFinite(y) && e > fromDb(-40.0) && pB < fromDb(-3.0) && pB < pA * fromDb(1.0),
                  fmt("FeedBack 100 %% (%s): regenerates, bounded by saturation, plateau (30 s)", kModelName[model]),
                  fmt("last 5 s: RMS %.1f dBFS, peak %.1f dBFS (20-25 s: %.1f)", toDb(e), toDb(pB), toDb(pA)));
        }

        // Low Pass darkens the repeats (white-noise burst, energy above 4 kHz in the first repeat).
        Buf nb(n, 0.0f);
        uint32_t rr = 5u;
        for (size_t i = 0; i < (size_t)(0.02 * fs); ++i) { rr = rr * 1664525u + 1013904223u; nb[at + i] = (float)((int32_t)rr * (0.25 / 2147483648.0)); }
        auto hfRepeat = [&](float lp) {
            TapeSettings t = quietS();
            t.delayType = 1; t.delayLevel = 100.0f; t.lowPassHz = lp; t.wowFlutter = 0.0f;
            const Buf y = highPassed(render(fs, t, nb), 4000.0, fs);
            return rms(y, (size_t)(0.233 * fs), (size_t)(0.26 * fs));
        };
        const double bright = hfRepeat(16000.0f), dark = hfRepeat(200.0f);
        check(dark < bright * fromDb(-30.0), "Low Pass 200 Hz darkens the repeats (vs 16 kHz)",
              fmt("HF of the repeat: %.1f vs %.1f dBFS", toDb(dark), toDb(bright)));

        // Changing Delay Time glides (smoothed read position): no click, the pitch moves.
        {
            TapeSettings t = quietS();
            t.delayType = 1; t.delayLevel = 100.0f; t.wowFlutter = 0.0f;
            const size_t m = (size_t)(2.0 * fs);
            Mod md(fs, t);
            Buf L = sine(fs, 500.0, fromDb(-24.0), m), R = L;
            const size_t ch = (size_t)(1.0 * fs);
            runBlocks(md.t, L, R, 64, 0, ch);
            t.delayMs = 266.0f;
            md.t.setSettings(t);
            runBlocks(md.t, L, R, 64, ch, m);
            // A gliding read position resamples the line: the echo of the 500 Hz tone is played at
            // up to (1 + v) x speed, v = jump / (20 ms * fs). Its 2nd difference stays within that of
            // a clean sine at the highest instantaneous pitch (no step), and the pitch does move.
            const double v = (0.266 - 0.133) / 0.020, A = fromDb(-24.0) * 1.2;
            const double bound = A * std::pow(2.0 * kPi * 500.0 * (1.0 + v) / fs, 2.0) + d2max(L, (size_t)(0.5 * fs), ch);
            const double during = d2max(L, ch, ch + (size_t)(0.3 * fs));
            const double hfBefore = rms(highPassed(L, 2000.0, fs), (size_t)(0.6 * fs), ch);
            const double hfGlide = rms(highPassed(L, 2000.0, fs), ch + (size_t)(0.005 * fs), ch + (size_t)(0.04 * fs));
            check(during <= bound && hfGlide > 10.0 * hfBefore && md.t.delaySamples() == 2.0 * std::floor(0.5 * 0.266 * fs),
                  "Delay Time change glides the pitch (smoothed read, no step); delay = even number of samples",
                  fmt("2nd diff %.2e <= %.2e; %d samples", during, bound, (int)md.t.delaySamples()));
        }

        // Delay Level 0: the echo stops and the line goes idle once empty.
        {
            TapeSettings t = quietS();
            t.delayLevel = 60.0f;
            Mod md(fs, t);
            Buf L = sine(fs, 300.0, 0.2, (size_t)(0.5 * fs)), R = L;
            runBlocks(md.t, L, R);
            const bool wasOn = md.t.echoRunning();
            t.delayLevel = 0.0f;
            md.t.setSettings(t);
            Buf Z((size_t)(1.2 * fs), 0.0f), Z2 = Z;
            runBlocks(md.t, Z, Z2);
            check(wasOn && !md.t.echoRunning() && peak(Z, (size_t)(0.8 * fs), Z.size()) < 1e-6, "Delay Level 0: echo stops, line idles (no CPU)");
        }

        // Delay Type switch FeedBack <-> Slap while echoes ring: click-free.
        {
            TapeSettings t = quietS();
            t.delayLevel = 70.0f; t.delayMs = 80.0f; t.wowFlutter = 0.0f;
            const size_t m = (size_t)(2.0 * fs);
            Mod md(fs, t);
            Buf L = sine(fs, 200.0, fromDb(-18.0), m), R = L;
            const size_t ch = (size_t)(1.0 * fs);
            runBlocks(md.t, L, R, 64, 0, ch);
            t.delayType = 1;
            md.t.setSettings(t);
            runBlocks(md.t, L, R, 64, ch, m);
            const double steady = std::max(clickPeak(L, (size_t)(0.5 * fs), ch, fs), clickPeak(L, ch + (size_t)(0.4 * fs), m, fs));
            const double during = clickPeak(L, ch, ch + (size_t)(0.1 * fs), fs);
            check(clickFree(during, steady), "Delay Type FeedBack -> Slap is click-free (20 ms ramp)",
                  fmt("HF peak %.1f vs %.1f dBFS", toDb(during), toDb(steady)));
        }
    }

    section("C7  Monitor Input");
    {
        const double fs = 44100.0;
        const size_t n = (size_t)(0.8 * fs);
        const Buf x = sine(fs, 1000.0, fromDb(-18.0), n);
        TapeSettings in = forModel(quietS(), 4), rp = quietS();
        const Buf yi = render(fs, in, x), yr = render(fs, rp, x);
        const double li = toDb(tone(yi, n / 2, n, 1000, fs) / tone(x, n / 2, n, 1000, fs));
        const double lr = toDb(tone(yr, n / 2, n, 1000, fs) / tone(x, n / 2, n, 1000, fs));
        const double ti = toDb(thdOf(yi, n / 2, n, 1000, fs)), tr = toDb(thdOf(yr, n / 2, n, 1000, fs));
        check(std::fabs(li - lr) < 0.5, "Input vs Repro (defaults): level-matched within 0.5 dB at nominal Flux",
              fmt("Input %+.2f dB, Repro %+.2f dB", li, lr));
        check(ti < -60.0 && ti < tr - 15.0, "Input is clean: no tape stages, only the gentle order-2 limiter",
              fmt("THD at -18 dBFS: Input %.0f dB, Repro %.0f dB", ti, tr));
        // The limiter is gentle and sits above 0 dBFS.
        const Buf xh = sine(fs, 1000.0, fromDb(-1.0), n), yh = render(fs, in, xh);
        const double lh = toDb(tone(yh, n / 2, n, 1000, fs) / tone(xh, n / 2, n, 1000, fs));
        check(lh > -2.5 && lh < 0.5, "Input: the +3 dB safety limiter only touches near full scale", fmt("-1 dBFS peak: %+.2f dB", lh));
    }

    section("C8  Rate independence (48 and 96 kHz)");
    {
        bool ok = true;
        std::string det;
        for (int m = 0; m < 4; ++m)
        {
            TapeSettings s = forModel(quietS(), m);
            s.flux = 0; s.wowFlutter = 0; s.analog = false;
            double g44[4], g[4];
            const double fq[4] = { 50.0, 1000.0, 8000.0, 15000.0 };
            for (int k = 0; k < 4; ++k) g44[k] = sineGainDb(44100.0, s, fq[k], -40.0, fq[k] < 100 ? 1.0 : 0.4);
            for (double fs : { 48000.0, 96000.0 })
                for (int k = 0; k < 4; ++k)
                {
                    g[k] = sineGainDb(fs, s, fq[k], -40.0, fq[k] < 100 ? 1.0 : 0.4);
                    const double tol = fq[k] >= 15000.0 ? 2.0 : 0.5;
                    if (std::fabs(g[k] - g44[k]) > tol) { ok = false; det += fmt("%s %.0fk %.0f Hz %+.2f vs %+.2f; ", kModelName[m], fs / 1000, fq[k], g[k], g44[k]); }
                }
        }
        check(ok, "linear response at 50 Hz / 1 / 8 kHz within 0.5 dB (15 kHz within 2 dB: bilinear filters near 22 kHz) of 44.1 kHz, every model", det);
        bool fx = true;
        std::string fd;
        for (double fs : { 48000.0, 96000.0 })
        {
            const size_t n = (size_t)(0.6 * fs);
            const Buf x = sine(fs, 1000.0, fromDb(-18.0), n);
            for (float fl : { 0.0f, 100.0f })
            {
                TapeSettings s = quietS();
                s.flux = fl; s.wowFlutter = 0;
                const Buf y = render(fs, s, x), y44 = render(44100.0, s, sine(44100.0, 1000.0, fromDb(-18.0), (size_t)(0.6 * 44100.0)));
                const double l = toDb(tone(y, n / 2, n, 1000, fs) / tone(x, n / 2, n, 1000, fs));
                const size_t n44 = (size_t)(0.6 * 44100.0);
                const double l44 = toDb(tone(y44, n44 / 2, n44, 1000, 44100.0) / fromDb(-18.0));
                const double t = toDb(thdOf(y, n / 2, n, 1000, fs)), t44 = toDb(thdOf(y44, n44 / 2, n44, 1000, 44100.0));
                if (std::fabs(l - l44) > 0.5 || std::fabs(t - t44) > 3.0) fx = false;
                fd += fmt("%.0fk Flux %.0f: %+.2f/%+.2f dB THD %.0f/%.0f; ", fs / 1000, fl, l, l44, t, t44);
            }
        }
        check(fx, "Flux 0 / 100 level within 0.5 dB and THD within 3 dB of 44.1 kHz", fd);
    }

    section("C9  Model switches are click-free (5 ms pre-roll + 20 ms crossfade)");
    {
        const double fs = 44100.0;
        struct Sw { const char* what; std::function<void(TapeSettings&)> f; };
        const Sw sws[] = { { "Speed 15 -> 7.5 ips", [](TapeSettings& s) { s.speed = 0; } },
                           { "Bias Over -> Nominal", [](TapeSettings& s) { s.bias = 0; } },
                           { "Monitor Repro -> Input", [](TapeSettings& s) { s.monitor = 0; } },
                           { "Tape EQ NAB -> CCIR", [](TapeSettings& s) { s.emphasis = 0; } },
                           { "Analog On -> Off", [](TapeSettings& s) { s.analog = false; } } };
        for (const Sw& w : sws)
        {
            TapeSettings s = quietS();
            s.wowFlutter = 0;
            const size_t m = (size_t)(1.6 * fs), ch = (size_t)(0.8 * fs) + 37;
            Mod md(fs, s);
            Buf L = sine(fs, 150.0, fromDb(-12.0), m, 0.7), R = L;
            runBlocks(md.t, L, R, 96, 0, ch);
            w.f(s);
            md.t.setSettings(s);
            const bool xf = md.t.crossfading();
            runBlocks(md.t, L, R, 96, ch, m);
            const double steady = std::max(clickPeak(L, (size_t)(0.4 * fs), ch, fs), clickPeak(L, ch + (size_t)(0.3 * fs), m, fs));
            const double during = clickPeak(L, ch, ch + (size_t)(0.1 * fs), fs);
            check(xf && clickFree(during, steady), fmt("%s: crossfaded, no click", w.what),
                  fmt("HF (> 5 kHz) peak %.1f vs steady %.1f dBFS", toDb(during), toDb(steady)));
        }
    }
}

// =============================================================================================
void partD()
{
    section("D  Robustness");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        // Every parameter at its extremes (all low, all high, and mixed), hot noise input.
        bool ok = true;
        double worst = 0.0;
        for (int combo = 0; combo < 6; ++combo)
        {
            TapeSettings s = onS();
            const bool hi = combo % 2 == 1;
            s.recordDb = hi ? 18.0f : -18.0f;
            s.playbackDb = combo >= 2 ? (hi ? 18.0f : -18.0f) : (hi ? -18.0f : 18.0f);
            s.linkIO = combo < 4;
            s.speed = hi ? 1 : 0; s.bias = combo >= 2 ? 1 : 0; s.monitor = combo == 4 ? 0 : 1;
            s.flux = hi ? 100.0f : 0.0f; s.wowFlutter = hi ? 100.0f : 0.0f; s.noiseDb = hi ? 0.0f : -41.0f;
            s.delayMs = hi ? 500.0f : 1.0f; s.delayLevel = 100.0f; s.delayType = combo % 3 == 0 ? 0 : 1;
            s.lowPassHz = hi ? 16000.0f : 200.0f; s.emphasis = combo % 2; s.analog = combo != 3;
            s.stereoDev = hi ? 0.1f : 0.0f; s.mains = combo % 2;
            const size_t n = (size_t)(3.0 * fs);
            Buf L(n), R(n);
            uint32_t r = 3u + (uint32_t)combo;
            for (size_t i = 0; i < n; ++i) { r = r * 1664525u + 1013904223u; L[i] = (float)((int32_t)r * (2.0 / 2147483648.0)); R[i] = -0.5f * L[i]; }
            Mod m(fs, s);
            runBlocks(m.t, L, R, 333);
            const double p = std::max(peak(L, 0, n), peak(R, 0, n));
            worst = std::max(worst, p);
            if (!allFinite(L) || !allFinite(R) || p > 100.0) ok = false;
        }
        check(ok, fmt("%.1f kHz: every parameter at its extremes, +6 dBFS noise: finite and bounded", fs / 1000.0),
              fmt("largest peak %.1f dBFS", toDb(worst)));

        // Random parameter changes every block, random block sizes 1..512, varying input.
        TapeMachine t;
        t.prepare(fs, 512);
        t.reset();
        uint32_t r = 0xC0FFEEu;
        auto rnd = [&]() { r = r * 1664525u + 1013904223u; return (double)(r >> 8) / 16777216.0; };
        const size_t n = (size_t)(20.0 * fs);
        Buf L(n), R(n);
        for (size_t i = 0; i < n; ++i)
        {
            const double env = 0.5 + 0.5 * std::sin(2 * kPi * 0.3 * (double)i / fs);
            L[i] = (float)(env * (rnd() * 2.0 - 1.0));
            R[i] = (float)(env * std::sin(2 * kPi * 220.0 * (double)i / fs));
        }
        mpc::ScopedDenormalsOff ftz;
        size_t p = 0;
        bool fin = true;
        double pk = 0.0;
        while (p < n)
        {
            TapeSettings s;
            s.enabled = rnd() < 0.85;
            s.recordDb = (float)(rnd() * 36 - 18); s.playbackDb = (float)(rnd() * 36 - 18); s.linkIO = rnd() < 0.5;
            s.speed = rnd() < 0.5; s.bias = rnd() < 0.5; s.monitor = rnd() < 0.8;
            s.flux = (float)(rnd() * 100); s.wowFlutter = (float)(rnd() * 100); s.noiseDb = (float)(rnd() * 41 - 41);
            s.delayMs = (float)(1 + rnd() * 499); s.delayLevel = (float)(rnd() * 100); s.delayType = rnd() < 0.5;
            s.lowPassHz = (float)(200 + rnd() * 15800); s.emphasis = rnd() < 0.5; s.analog = rnd() < 0.5;
            s.stereoDev = (float)(rnd() * 0.1); s.mains = rnd() < 0.5;
            t.setSettings(s);
            int bs = 1 + (int)(rnd() * 512.0);
            if (bs > 512) bs = 512;
            if (p + (size_t)bs > n) bs = (int)(n - p);
            t.process(L.data() + p, R.data() + p, bs);
            for (int i = 0; i < bs; ++i)
            {
                if (!std::isfinite(L[p + (size_t)i]) || !std::isfinite(R[p + (size_t)i])) fin = false;
                pk = std::max(pk, (double)std::max(std::fabs(L[p + (size_t)i]), std::fabs(R[p + (size_t)i])));
            }
            p += (size_t)bs;
        }
        check(fin && pk < 100.0, fmt("%.1f kHz: random parameters every block, random blocks 1..512, 20 s", fs / 1000.0),
              fmt("finite, peak %.1f dBFS", toDb(pk)));
    }
}

// =============================================================================================
double nsPerFrame(const TapeSettings& s, double amp, bool toggleSpeed = false, int block = 256)
{
    const double fs = 44100.0;
    const size_t n = (size_t)(10.0 * fs);
    Buf L(n), R(n);
    uint32_t r = 1u;
    for (size_t i = 0; i < n; ++i) { r = r * 1664525u + 1013904223u; L[i] = (float)((int32_t)r * (amp / 2147483648.0)); R[i] = 0.7f * L[i]; }
    double best = 1e30;
    for (int rep = 0; rep < 3; ++rep)
    {
        Mod m(fs, s);
        Buf a = L, b = R;
        TapeSettings t = s;
        mpc::ScopedDenormalsOff ftz;
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t p = 0; p < n; p += (size_t)block)
        {
            if (toggleSpeed) { t.speed = 1 - t.speed; m.t.setSettings(t); }
            m.t.process(a.data() + p, b.data() + p, (int)std::min<size_t>((size_t)block, n - p));
        }
        const auto t1 = std::chrono::steady_clock::now();
        best = std::min(best, std::chrono::duration<double, std::nano>(t1 - t0).count() / (double)n);
        volatile float sink = a[n - 1];
        (void)sink;
    }
    return best;
}

void partE()
{
    section("E  CPU (ns per stereo frame, 44.1 kHz, 256-frame blocks, best of 3 x 10 s)");
    TapeSettings def = onS();
    TapeSettings worst = onS();
    worst.speed = 0; worst.bias = 1; worst.flux = 100.0f; worst.wowFlutter = 100.0f; worst.emphasis = 0;
    worst.delayLevel = 100.0f; worst.delayType = 0;
    TapeSettings off;
    const double nDef = nsPerFrame(def, 0.25), nWorst = nsPerFrame(worst, 1.0), nOff = nsPerFrame(off, 0.25);
    const double nXf = nsPerFrame(worst, 1.0, true);
    check(nDef <= 150.0, "defaults (module on): <= 150 ns per stereo frame", fmt("%.1f ns", nDef));
    check(nWorst <= 150.0, "worst steady case (7.5/Over, CCIR, Flux 100, Wow 100, FeedBack 100 %, noise, +0 dBFS noise)",
          fmt("%.1f ns", nWorst));
    check(nXf <= 300.0, "pathological: Speed toggled every block (redesign + permanent 2-engine crossfade)", fmt("%.1f ns", nXf));
    check(nOff <= 5.0, "off (bypass delay only)", fmt("%.1f ns", nOff));

    // setSettings() runs on the audio thread at block start whenever a parameter moved.
    Mod m(44100.0, def);
    TapeSettings t = def;
    const int calls = 20000;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < calls; ++i) { t.flux = (float)(i % 100); t.delayMs = (float)(100 + i % 50); t.lowPassHz = (float)(3000 + i % 7); m.t.setSettings(t); }
    auto t1 = std::chrono::steady_clock::now();
    const double usMove = std::chrono::duration<double, std::micro>(t1 - t0).count() / calls;
    float a[64] = {}, b[64] = {};
    t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 2000; ++i) { t.speed = i % 2; m.t.setSettings(t); m.t.process(a, b, 64); }
    t1 = std::chrono::steady_clock::now();
    const double usModel = std::chrono::duration<double, std::micro>(t1 - t0).count() / 2000.0;
    check(usMove < 5.0 && usModel < 50.0, "setSettings(): cost per call", fmt("parameter move %.2f us; model change (+64 frames) %.1f us", usMove, usModel));
}

} // namespace

int main()
{
    partA();
    partB();
    partC();
    partD();
    partE();
    std::printf("\nResult: %s (%d passed, %d failed)\n", g_fail == 0 ? "PASS" : "FAIL", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

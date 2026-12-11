// vinyl_test.cpp - acceptance test of the VINYL module (../dsp/vinyl.h, ../params/vinyl_params.h).
//
// Covers response, harmonics, wow, crackle, stop / start, sweeps and switches, and MODULES.md:
// latency, bit-exact bypass, click-free power, state clearing, robustness at 44.1 / 48 / 96 kHz,
// the binding, and CPU. Also checks levels, noise and crackle against plausible values.
//
// Build and run from the SDK root:
//   c++ -std=c++17 -O2 -Wall -Wextra -Iframework plugins/AuxioxModules/tests/vinyl_test.cpp -o /tmp/vinyl_test && /tmp/vinyl_test

#include "../params/vinyl_params.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "cpu_budget.h"

namespace {

using auxiox::Vinyl;
using auxiox::VinylSettings;
namespace vp = auxiox::vinyl_params;
namespace vd = auxiox::vinyl_detail;
using Buf = std::vector<float>;

int g_fail = 0, g_pass = 0;
void check(bool ok, const char* what, const char* fmt = "", ...)
{
    char detail[512] = "";
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(detail, sizeof detail, fmt, ap);
    va_end(ap);
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail[0] ? "  " : "", detail);
    if (ok) ++g_pass; else ++g_fail;
}
void note(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    std::printf("      ");
    std::vprintf(fmt, ap);
    std::printf("\n");
    va_end(ap);
}
double toDb(double g) { return 20.0 * std::log10(g > 1e-30 ? g : 1e-30); }
double dbg(double db) { return std::pow(10.0, db / 20.0); }
constexpr double kPi = 3.14159265358979323846;

// A fixed-seed generator for the test signals.
struct Rng
{
    uint32_t s = 12345u;
    double uni() { s = s * 1664525u + 1013904223u; return (double)(s >> 8) * (1.0 / 16777216.0); }   // [0, 1)
    double bip() { return 2.0 * uni() - 1.0; }
};

VinylSettings quiet()   // all artefacts off: the music path only
{
    VinylSettings s;
    s.enabled = true;
    s.noise = 0.0f;
    s.crackle = 0.0f;
    s.wowDepth = -50.0f;
    s.flutDepth = -50.0f;
    return s;
}
VinylSettings defaultsOn() { VinylSettings s; s.enabled = true; return s; }

// A module driven like the MPC drives it: in place, block by block, flush-to-zero on.
struct Rig
{
    std::unique_ptr<Vinyl> v { new Vinyl() };
    double fs;
    VinylSettings s;
    Rig(double sampleRate, const VinylSettings& st) : fs(sampleRate), s(st)
    {
        v->setSettings(s);
        v->prepare(fs, 512);
        v->reset();
    }
    void set(const VinylSettings& st) { s = st; v->setSettings(s); }
    void run(Buf& L, Buf& R, size_t pos, size_t n, int block = 256)
    {
        mpc::ScopedDenormalsOff ftz;
        for (size_t i = 0; i < n; i += (size_t)block)
        {
            const int m = (int)std::min<size_t>((size_t)block, n - i);
            v->process(L.data() + pos + i, R.data() + pos + i, m);
        }
    }
    void run(Buf& L, Buf& R, int block = 256) { run(L, R, 0, L.size(), block); }
};

Buf sine(double f, double amp, size_t n, double fs, double ph = 0.0)
{
    Buf b(n);
    for (size_t i = 0; i < n; ++i) b[i] = (float)(amp * std::sin(2.0 * kPi * f * (double)i / fs + ph));
    return b;
}
Buf pink(size_t n, double rmsTarget, uint32_t seed)
{
    Rng r; r.s = seed;
    Buf b(n);
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, e = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double w = r.bip();
        b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
        b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
        const double p = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362;
        b6 = w * 0.115926;
        b[i] = (float)p; e += p * p;
    }
    const double g = rmsTarget / std::sqrt(e / (double)n);
    for (float& x : b) x = (float)(x * g);
    return b;
}
double rms(const Buf& x, size_t a, size_t n)
{
    double e = 0.0;
    for (size_t i = a; i < a + n && i < x.size(); ++i) e += (double)x[i] * x[i];
    return std::sqrt(e / (double)n);
}
double peak(const Buf& x, size_t a, size_t n)
{
    double p = 0.0;
    for (size_t i = a; i < a + n && i < x.size(); ++i) p = std::fmax(p, std::fabs((double)x[i]));
    return p;
}
double mean(const Buf& x, size_t a, size_t n)
{
    double s = 0.0;
    for (size_t i = a; i < a + n; ++i) s += x[i];
    return s / (double)n;
}
double maxD2(const Buf& x, size_t a, size_t n)
{
    double m = 0.0;
    for (size_t i = a + 2; i < a + n; ++i) m = std::fmax(m, std::fabs((double)x[i] - 2.0 * x[i - 1] + x[i - 2]));
    return m;
}
bool finite(const Buf& x)
{
    for (float v : x) if (!std::isfinite(v)) return false;
    return true;
}

// Amplitude of the component at f0: Hann window, energy over +-half bins (catches FM sidebands).
double bandAmp(const Buf& x, size_t start, size_t N, double f0, double fs, int half = 4)
{
    const long k0 = std::lround(f0 * (double)N / fs);
    double e = 0.0;
    for (long k = k0 - half; k <= k0 + half; ++k)
    {
        if (k <= 0) continue;
        const double w = 2.0 * kPi * (double)k / (double)N;
        double cr = 1.0, ci = 0.0, re = 0.0, im = 0.0;
        const double sr = std::cos(w), si = -std::sin(w);
        for (size_t n = 0; n < N; ++n)
        {
            const double win = 0.5 - 0.5 * std::cos(2.0 * kPi * (double)n / (double)N);
            const double v = win * x[start + n];
            re += v * cr; im += v * ci;
            const double t = cr * sr - ci * si; ci = cr * si + ci * sr; cr = t;
        }
        e += re * re + im * im;
    }
    return std::sqrt(e * 32.0 / 3.0) / (double)N;
}

// ------------------------------------------------------------------------------------------
// 1. The binding
struct TestPlugin : mpc::Plugin
{
    vp::Map map;
    TestPlugin() : mpc::Plugin(mpc::PluginInfo()) { vp::declare(*this, map); }
    void process(mpc::ProcessContext&) override {}
};

double member(const VinylSettings& s, int f)
{
    switch (f)
    {
        case vp::kType: return s.discType;
        case vp::kTurntable: return s.turntable;
        case vp::kCartridge: return s.cartridge;
        case vp::kTonearm: return s.tonearm;
        case vp::kNoise: return s.noise;
        case vp::kCrackle: return s.crackle;
        case vp::kDensity: return s.density;
        case vp::kWowRate: return s.wowRate;
        case vp::kWowDepth: return s.wowDepth;
        case vp::kFlutRate: return s.flutRate;
        case vp::kFlutDepth: return s.flutDepth;
        case vp::kDrive: return s.drive;
        case vp::kInGain: return s.inGain;
        case vp::kOutGain: return s.outGain;
        case vp::kLinkIO: return s.linkIO ? 1 : 0;
        case vp::kMonitor: return s.monitor;
        case vp::kStop: return s.stop ? 1 : 0;
        case vp::kStopTime: return s.stopTime;
        case vp::kHpfOn: return s.hpfOn ? 1 : 0;
        case vp::kHpfFreq: return s.hpfFreq;
        case vp::kOn: return s.enabled ? 1 : 0;
        default: return -12345.0;
    }
}

void testBinding()
{
    std::printf("\n-- binding --\n");
    TestPlugin p;
    std::set<std::string> ids, names;
    bool idsOk = true, namesOk = true, lenOk = true, prefixOk = true, choicesOk = true, takenOk = true;
    const char* taken[] = { "Echo Mix", "Echo Input", "Echo Output", "Slap Time", "Slap Sync", "Slap Div", "Tape Speed",
                            "Slap Fbk", "Slap HP", "Slap Damp", "Slap Level", "Slap Mod", "Slap>Plate", "Slap>Out",
                            "Send Plate", "Send Out", "Slap Mute", "Slap Solo", "Pre-Delay", "Plate RT", "RT Low",
                            "RT High", "Plate HP", "Plate Damp", "Plate Level", "Plate Mod", "Plate Mute", "Plate Solo",
                            "Echo", "Echo Time", "Filter", "Resonance", "Filter On", "Filter Hz", "Amount", "Mix",
                            "Input", "Output", "Width" };
    for (int f = 0; f < vp::kNumFields; ++f)
    {
        const mpc::Param& q = p.param(p.map.index[f]);
        idsOk = idsOk && ids.insert(q.id).second;
        namesOk = namesOk && names.insert(q.name).second;
        lenOk = lenOk && q.name.size() <= 12 && !q.name.empty();
        prefixOk = prefixOk && (f == vp::kOn ? q.id == "vinyl_on" : q.id.rfind("vn_", 0) == 0);
        for (const std::string& c : q.choices) choicesOk = choicesOk && c.size() <= 8;
        for (const char* t : taken) takenOk = takenOk && q.name != t;
    }
    check(p.numParams() == vp::kNumFields, "binding declares every field", "%d params", p.numParams());
    check(idsOk && prefixOk, "ids unique, prefixed vn_, power switch vinyl_on");
    check(namesOk && lenOk, "names unique and <= 12 characters");
    check(takenOk, "no name clashes with the other modules' names");
    check(choicesOk, "choice labels <= 8 characters");
    check(p.param(p.map.index[vp::kOn]).name == "Vinyl On" && vp::kOn == vp::kNumFields - 1, "power switch \"Vinyl On\" is the last field");

    // Defaults: a fresh binding reads back the Settings struct's defaults.
    const VinylSettings d, r = vp::settings(p, p.map);
    bool defOk = true;
    for (int f = 0; f < vp::kNumFields; ++f) defOk = defOk && std::fabs(member(d, f) - member(r, f)) < 1e-3 * (1.0 + std::fabs(member(d, f)));
    check(defOk, "parameter defaults == VinylSettings defaults");

    // settings() maps each field.
    bool mapOk = true;
    std::string bad;
    for (int f = 0; f < vp::kNumFields; ++f)
    {
        TestPlugin t;
        const mpc::Param& q = t.param(t.map.index[f]);
        float v;
        if (q.kind == mpc::Param::Kind::Bool) v = q.def >= 0.5f ? 0.0f : 1.0f;
        else if (q.kind == mpc::Param::Kind::Choice) v = q.max;
        else v = q.toPlain(0.37f);
        t.set(t.map.index[f], v);
        const VinylSettings s = vp::settings(t, t.map);
        const double got = member(s, f), want = t.get(t.map.index[f]);
        if (std::fabs(got - want) > 1e-3 * (1.0 + std::fabs(want)) || std::fabs(got - member(VinylSettings(), f)) < 1e-6)
        { mapOk = false; bad += q.id + " "; }
        for (int g = 0; g < vp::kNumFields; ++g)   // no other field moves
            if (g != f && std::fabs(member(s, g) - member(VinylSettings(), g)) > 1e-3 * (1.0 + std::fabs(member(VinylSettings(), g))))
            { mapOk = false; bad += q.id + "(x) "; }
    }
    check(mapOk, "settings() maps each field to its own member", "%s", bad.c_str());

    std::string t1, t2, t3, t4, t5, t6, t7;
    vp::format(vp::kNoise, 0.0f, t1); vp::format(vp::kWowDepth, -50.0f, t2); vp::format(vp::kInGain, 3.0f, t3);
    vp::format(vp::kStopTime, 995.0f, t4); vp::format(vp::kStopTime, 12000.0f, t5); vp::format(vp::kHpfFreq, 2.0f, t6);
    vp::format(vp::kFlutDepth, 12.0f, t7);
    std::string dummy;
    const bool choiceDefault = !vp::format(vp::kType, 0.0f, dummy) && !vp::format(vp::kStop, 1.0f, dummy) && !vp::format(vp::kOn, 1.0f, dummy);
    check(t1 == "Off" && t2 == "Off" && t3 == "+3.0 dB" && t4 == "995 ms" && t5 == "12.0 s" && t6 == "2.0 Hz" && t7 == "+12 %" && choiceDefault,
          "format(): Off states, units, default text for choices / switches",
          "'%s' '%s' '%s' '%s' '%s' '%s' '%s'", t1.c_str(), t2.c_str(), t3.c_str(), t4.c_str(), t5.c_str(), t6.c_str(), t7.c_str());
}

// ------------------------------------------------------------------------------------------
// 2. Latency, bypass, power
void testLatencyAndPower()
{
    std::printf("\n-- latency, bypass, power --\n");
    const double rates[3] = { 44100.0, 48000.0, 96000.0 };
    const int expect[3] = { 458, 497, 977 };
    for (int k = 0; k < 3; ++k)
    {
        Rig rig(rates[k], defaultsOn());
        const int l0 = rig.v->latency();
        VinylSettings s = defaultsOn();
        s.wowDepth = 50.0f; s.discType = 1; s.turntable = 1; s.cartridge = 2; s.drive = 100.0f; s.stop = true;
        rig.set(s);
        const int l1 = rig.v->latency();
        s.enabled = false; rig.set(s);
        check(l0 == expect[k] && l1 == l0 && rig.v->latency() == l0, "latency constant (settings, power)",
              "%.1f kHz: %d samples (%.2f ms)", rates[k] / 1000.0, l0, 1000.0 * l0 / rates[k]);
    }

    // Off = input delayed by latency(), bit-exact, random block sizes.
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        VinylSettings s = defaultsOn(); s.enabled = false; s.crackle = 80.0f; s.stop = true;
        Rig rig(fs, s);
        const int L = rig.v->latency();
        Rng r; const size_t n = (size_t)fs;
        Buf a(n), b(n);
        for (size_t i = 0; i < n; ++i) a[i] = (float)r.bip(), b[i] = (float)r.bip();
        Buf oa(a), ob(b);
        size_t pos = 0;
        mpc::ScopedDenormalsOff ftz;
        while (pos < n) { const int m = (int)std::min<size_t>(n - pos, 1 + (size_t)(r.uni() * 512)); rig.v->process(oa.data() + pos, ob.data() + pos, m); pos += (size_t)m; }
        bool exact = true;
        for (size_t i = 0; i < n; ++i)
        {
            const float ea = i >= (size_t)L ? a[i - (size_t)L] : 0.0f, eb = i >= (size_t)L ? b[i - (size_t)L] : 0.0f;
            if (oa[i] != ea || ob[i] != eb) { exact = false; break; }
        }
        check(exact, "off = input delayed by latency(), bit-exact (random blocks 1..512)", "%.1f kHz", fs / 1000.0);
    }

    // Power switching is click-free (200 Hz tone, noise off): no sample-step bigger than the
    // signal's own curvature allows, and the level never dips during a fade.
    {
        const double fs = 44100.0;
        VinylSettings s = quiet(); s.wowDepth = 0.0f; s.flutDepth = 0.0f;
        Rig on(fs, s), sw(fs, s), offR(fs, [&] { VinylSettings t = s; t.enabled = false; return t; }());
        const size_t n = (size_t)(fs * 3.0);
        Buf L = sine(200.0, 0.5, n, fs), R = L;
        Buf aL(L), aR(R), bL(L), bR(R), cL(L), cR(R);
        on.run(aL, aR);
        offR.run(cL, cR);
        for (size_t pos = 0; pos < n; pos += 256)
        {
            if (pos % 11025 < 256 && pos > 0) { VinylSettings t = sw.s; t.enabled = !t.enabled; sw.set(t); }
            sw.run(bL, bR, pos, std::min<size_t>(256, n - pos), 256);
        }
        const size_t a = (size_t)fs / 2;
        const double ref = std::fmax(maxD2(aL, a, n - a), maxD2(cL, a, n - a));
        const double got = maxD2(bL, a, n - a);
        double minEnv = 1.0;
        for (size_t i = a; i + 441 < n; i += 441) minEnv = std::fmin(minEnv, peak(bL, i, 441));
        check(got <= ref * 1.3 && minEnv > 0.45, "power on/off click-free (12 toggles)",
              "max |d2| %.2e vs steady %.2e, lowest 10 ms peak %.3f (tone 0.5)", got, ref, minEnv);
    }

    // Switching on from fully off clears the state: no old tail reappears.
    {
        const double fs = 48000.0;
        VinylSettings s = quiet();
        Rig rig(fs, s);
        const size_t n = (size_t)fs;
        Buf L = sine(300.0, 0.9, n, fs), R = L;
        rig.run(L, R);
        s.enabled = false; rig.set(s);
        Buf z1(n, 0.0f), z2(n, 0.0f);
        Buf hL = sine(300.0, 0.9, 4800, fs), hR = hL;   // keep feeding while off, then stop
        rig.run(hL, hR);
        rig.run(z1, z2);
        s.enabled = true; rig.set(s);
        Buf q1(n, 0.0f), q2(n, 0.0f);
        rig.run(q1, q2);
        check(peak(q1, 0, n) < 1e-6 && peak(q2, 0, n) < 1e-6, "switch-on from off starts clean (no old tails)", "peak %.1e", peak(q1, 0, n));
    }

    // reset(): power snaps, a stopped platter stays stopped.
    {
        VinylSettings s = quiet(); s.stop = true;
        Rig rig(44100.0, s);
        const size_t n = 44100;
        Buf L = sine(500.0, 0.5, n, 44100.0), R = L;
        rig.v->reset();
        rig.run(L, R);
        check(rig.v->stopHeld() && peak(L, 0, n) == 0.0, "reset(): power snaps on, Stop on = platter held, silent");
    }
}

// ------------------------------------------------------------------------------------------
// 3. Levels, noise, DC
void testLevels()
{
    std::printf("\n-- levels at defaults, noise, DC --\n");
    const double fs = 48000.0;
    const size_t n = (size_t)(fs * 4.0);
    {
        Rig rig(fs, defaultsOn());
        Buf L = pink(n, dbg(-18.0), 7u), R = pink(n, dbg(-18.0), 8u);
        const Buf iL(L), iR(R);
        rig.run(L, R);
        const size_t a = (size_t)fs;
        const double gL = toDb(rms(L, a, n - a) / rms(iL, a - 497, n - a)), gR = toDb(rms(R, a, n - a) / rms(iR, a - 497, n - a));
        check(std::fabs(gL) < 1.0 && std::fabs(gR) < 1.0, "defaults: pink-noise level change on switching on < 1 dB",
              "L %+.2f dB, R %+.2f dB", gL, gR);
    }
    {
        Rig rig(fs, defaultsOn());
        Buf L = sine(1000.0, dbg(-12.0), n, fs), R = L;
        rig.run(L, R);
        const double g = toDb(bandAmp(L, (size_t)fs, (size_t)fs, 1000.0, fs) / dbg(-12.0));
        check(std::fabs(g) < 1.0, "defaults: 1 kHz gain", "%+.2f dB", g);
    }
    {
        Rig rig(fs, defaultsOn());
        Buf L(n, 0.0f), R(n, 0.0f);
        rig.run(L, R);
        const size_t a = (size_t)fs;
        const double r = toDb(rms(L, a, n - a)), m = mean(L, a, n - a);
        // band split: hiss above 500 Hz, rumble below 60 Hz (one-pole splits are enough for a level check)
        double lp = 0.0, hp = 0.0, xp = 0.0, eLo = 0.0, eHi = 0.0;
        const double al = 1.0 - std::exp(-2.0 * kPi * 60.0 / fs), ah = std::exp(-2.0 * kPi * 500.0 / fs);
        for (size_t i = a; i < n; ++i) { lp += al * (L[i] - lp); hp = ah * (hp + L[i] - xp); xp = L[i]; eLo += lp * lp; eHi += hp * hp; }
        const double lo = toDb(std::sqrt(eLo / (double)(n - a))), hi = toDb(std::sqrt(eHi / (double)(n - a)));
        check(r > -60.0 && r < -53.0, "defaults: surface noise floor plausible", "%.1f dBFS RMS (hiss band %.1f, rumble band %.1f)", r, hi, lo);
        check(std::fabs(m) < 1e-5, "no DC in the noise", "mean %.1e", m);
    }
    {
        // Noise knob mapping: 25 -> -24 dB, 100 -> +48 dB re 50.
        double lv[3];
        const float knob[3] = { 25.0f, 50.0f, 100.0f };
        for (int k = 0; k < 3; ++k)
        {
            VinylSettings s = defaultsOn(); s.noise = knob[k];
            Rig rig(fs, s);
            Buf L(n / 2, 0.0f), R(n / 2, 0.0f);
            rig.run(L, R);
            lv[k] = toDb(rms(L, (size_t)fs, n / 2 - (size_t)fs));
        }
        check(std::fabs(lv[0] - lv[1] + 24.0) < 0.5 && std::fabs(lv[2] - lv[1] - 48.0) < 0.5, "Noise knob: 25 = -24 dB, 100 = +48 dB re 50",
              "%.1f / %.1f / %.1f dBFS", lv[0], lv[1], lv[2]);
    }
    {
        // Noise level independent of the sample rate.
        double lv[3]; int k = 0;
        for (double r : { 44100.0, 48000.0, 96000.0 })
        {
            Rig rig(r, defaultsOn());
            const size_t m = (size_t)(r * 3.0);
            Buf L(m, 0.0f), R(m, 0.0f);
            rig.run(L, R);
            lv[k++] = toDb(rms(L, (size_t)r, m - (size_t)r));
        }
        check(std::fabs(lv[0] - lv[1]) < 0.7 && std::fabs(lv[2] - lv[1]) < 0.7, "noise level the same at 44.1 / 48 / 96 kHz",
              "%.2f / %.2f / %.2f dBFS", lv[0], lv[1], lv[2]);
    }
    {
        // DC input is blocked, nothing runs away.
        Rig rig(fs, quiet());
        Buf L(n, 0.5f), R(n, -0.5f);
        rig.run(L, R);
        const double m = std::fmax(std::fabs(mean(L, n - (size_t)fs, (size_t)fs)), std::fabs(mean(R, n - (size_t)fs, (size_t)fs)));
        check(m < 1e-4 && finite(L), "DC input blocked (cartridge subsonic HP)", "residual mean %.1e after 3 s", m);
    }
    {
        // Every model at defaults: level change < 1.5 dB and noise floor sane.
        double worst = 0.0, nlo = 0.0, nhi = -200.0;
        for (int key = 0; key < 12; ++key)
        {
            VinylSettings s = defaultsOn(); s.discType = key / 6; s.turntable = (key / 3) % 2; s.cartridge = key % 3;
            Rig rig(fs, s);
            const size_t m = (size_t)(fs * 2.0);
            Buf L = pink(m, dbg(-18.0), 7u), R = pink(m, dbg(-18.0), 8u);
            const Buf iL(L);
            rig.run(L, R);
            const double g = toDb(rms(L, (size_t)fs, m - (size_t)fs) / rms(iL, (size_t)fs - 497, m - (size_t)fs));
            worst = std::fmax(worst, std::fabs(g));
            Rig rz(fs, s);
            Buf zL(m, 0.0f), zR(m, 0.0f);
            rz.run(zL, zR);
            const double nl = toDb(rms(zL, (size_t)fs, m - (size_t)fs));
            nlo = nlo == 0.0 ? nl : std::fmin(nlo, nl); nhi = std::fmax(nhi, nl);
        }
        check(worst < 1.5 && nlo > -62.0 && nhi < -48.0, "all 12 models: level change and noise floor sane",
              "worst level change %.2f dB, noise %.1f..%.1f dBFS", worst, nlo, nhi);
    }
}

// ------------------------------------------------------------------------------------------
// 4. Magnitude response
void testResponse()
{
    std::printf("\n-- frequency response (artefacts off, wow Off, drive 0) --\n");
    const double freqs[] = { 30, 40, 60, 100, 200, 500, 1000, 2000, 5000, 8000, 10000, 12000, 15000 };
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        double worstDig = 0.0, worstAna = 0.0;
        char line[512] = ""; size_t len = 0;
        for (double f : freqs)
        {
            Rig rig(fs, quiet());
            const size_t n = (size_t)(fs * 2.0);
            const double amp = dbg(-30.0);
            Buf L = sine(f, amp, n, fs), R = L;
            rig.run(L, R);
            for (int c = 0; c < 2; ++c)
            {
                const Buf& y = c == 0 ? L : R;
                const double g = toDb(bandAmp(y, (size_t)fs, (size_t)fs, f, fs) / amp);
                const double dig = rig.v->pathResponseDb(f, c, false), ana = rig.v->pathResponseDb(f, c, true);
                worstDig = std::fmax(worstDig, std::fabs(g - dig));
                worstAna = std::fmax(worstAna, std::fabs(g - ana));
                if (c == 0 && fs == 44100.0) len += (size_t)std::snprintf(line + len, sizeof line - len, " %g:%+.2f", f, g);
            }
        }
        if (fs == 44100.0) note("absolute L response (Hz:dB) model 0:%s", line);
        check(worstDig < 0.5, "flat +-0.5 dB 30 Hz..15 kHz apart from the modelled banks (RIAA pair cancels)",
              "%.1f kHz: worst %.3f dB vs the banks, %.3f dB vs their analog prototypes", fs / 1000.0, worstDig, worstAna);
    }
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Rig rig(fs, quiet());
        check(rig.v->riaaErrorDb() < 0.3, "RIAA de-emphasis vs analog curve, 20 Hz..min(20 kHz, 0.45 fs)", "%.1f kHz: max error %.3f dB",
              fs / 1000.0, rig.v->riaaErrorDb());
    }
    {
        // Matched design near Nyquist: the 18 kHz stylus resonance against its analog prototype.
        const vd::Slot sl = { 18000.0, 1.0, 0.0, 0.0, -60.0 };
        double worst = 0.0;
        for (double f = 1000.0; f <= 15000.0; f += 250.0)
            worst = std::fmax(worst, std::fabs(10.0 * std::log10(vd::coefsMag2(vd::designSlot(sl, 44100.0), f, 44100.0) / vd::slotMag2(sl, f))));
        check(worst < 0.5, "slot design near Nyquist (18 kHz resonance at 44.1 kHz) tracks the analog slot", "worst %.3f dB, 1-15 kHz", worst);
    }
}

// ------------------------------------------------------------------------------------------
// 5. Harmonics
struct Harm { double h1, h2, h3, h5; };
Harm harmonics(const VinylSettings& s, double levelDb, int c, double fs = 44100.0)
{
    Rig rig(fs, s);
    const size_t n = (size_t)(fs * 2.5);
    const double amp = dbg(levelDb);
    Buf L = sine(1000.0, amp, n, fs), R = L;
    rig.run(L, R);
    const Buf& y = c == 0 ? L : R;
    const size_t a = (size_t)(fs * 1.0), N = (size_t)fs;
    const double h1 = bandAmp(y, a, N, 1000.0, fs);
    return { toDb(h1 / amp), toDb(bandAmp(y, a, N, 2000.0, fs) / h1), toDb(bandAmp(y, a, N, 3000.0, fs) / h1),
             toDb(bandAmp(y, a, N, 5000.0, fs) / h1) };
}

void testHarmonics()
{
    std::printf("\n-- harmonics (1 kHz, AGC-normalised PolyTHD) --\n");
    VinylSettings s = defaultsOn(); s.noise = 0.0f;
    Rig ref(44100.0, s);
    const double want2[2] = { toDb(ref.v->preHarmonic(0, 2)), toDb(ref.v->preHarmonic(1, 2)) };
    const double want3[2] = { toDb(ref.v->preHarmonic(0, 3)), toDb(ref.v->preHarmonic(1, 3)) };
    for (int c = 0; c < 2; ++c)
    {
        double w2 = 0.0, w3 = 0.0;
        double h2v[3], h3v[3];
        const double lv[3] = { -12.0, -24.0, -36.0 };
        for (int k = 0; k < 3; ++k)
        {
            const Harm h = harmonics(s, lv[k], c);
            h2v[k] = h.h2; h3v[k] = h.h3;
            w2 = std::fmax(w2, std::fabs(h.h2 - want2[c]));
            if (k > 0) w3 = std::fmax(w3, std::fabs(h.h3 - want3[c]));
        }
        check(w2 < 0.5 && w3 < 1.0, c == 0 ? "L: H2 / H3 at the model levels, independent of input level" : "R: H2 / H3 at the model levels, independent of input level",
              "H2 %.2f/%.2f/%.2f (model %.2f), H3 %.2f/%.2f/%.2f (model %.2f) at -12/-24/-36 dBFS",
              h2v[0], h2v[1], h2v[2], want2[c], h3v[0], h3v[1], h3v[2], want3[c]);
        if (std::fabs(h3v[0] - want3[c]) > 1.0)
            note("H3 at -12 dBFS includes the stylus tracking (phase) distortion, which is level dependent by design");
    }

    // Drive: soft-clip harmonics only with the clipper (model 0 has none; the DJ deck has one).
    VinylSettings m0 = s, dj = s;
    dj.turntable = 1;
    VinylSettings m0d = m0, djd = dj;
    m0d.drive = 100.0f; djd.drive = 100.0f;
    const Harm a0 = harmonics(m0, -12.0, 0), a1 = harmonics(m0d, -12.0, 0), b0 = harmonics(dj, -12.0, 0), b1 = harmonics(djd, -12.0, 0);
    note("model 0: drive 0 -> 100: gain %+.2f -> %+.2f dB, H3 %.1f -> %.1f dB, H5 %.1f -> %.1f dB", a0.h1, a1.h1, a0.h3, a1.h3, a0.h5, a1.h5);
    note("DJ deck: drive 0 -> 100: gain %+.2f -> %+.2f dB, H3 %.1f -> %.1f dB, H5 %.1f -> %.1f dB", b0.h1, b1.h1, b0.h3, b1.h3, b0.h5, b1.h5);
    check(std::fabs(a1.h1 - a0.h1) < 0.3 && a1.h5 < -50.0 && (b1.h3 - b0.h3) > 15.0 && (b0.h1 - b1.h1) > 6.0,
          "Drive adds soft-clip harmonics only when the clipper is enabled",
          "model 0 compression %.2f dB, DJ compression %.1f dB, DJ H3 +%.1f dB", a0.h1 - a1.h1, b0.h1 - b1.h1, b1.h3 - b0.h3);

    // Tonearm 100: less treble, more distortion.
    VinylSettings arm = s; arm.tonearm = 100.0f;
    Rig r0(44100.0, s), r1(44100.0, arm);
    const double t0 = r0.v->pathResponseDb(12000.0, 0, false), t1 = r1.v->pathResponseDb(12000.0, 0, false);
    const Harm h0 = harmonics(s, -18.0, 0), h1 = harmonics(arm, -18.0, 0);
    check(t1 < t0 - 0.5 && std::fabs((h1.h2 - h0.h2) - 9.0) < 0.6, "Tonearm 100: less treble, preamp harmonics +9 dB",
          "12 kHz %+.2f -> %+.2f dB, H2 %.1f -> %.1f dB", t0, t1, h0.h2, h1.h2);
}

// ------------------------------------------------------------------------------------------
// 6. Wow
// Fits phase(t) of a tone to A sin(2 pi fm t) + B cos + C + D t, scanning fm; returns (fm, beta).
void wowFit(const Buf& y, double f0, double fs, int perBlock, double& fmOut, double& betaOut)
{
    std::vector<double> t, ph;
    const size_t a = (size_t)(fs * 1.0);
    double unwrap = 0.0, last = 0.0;
    bool first = true;
    for (size_t s = a; s + (size_t)perBlock < y.size(); s += (size_t)perBlock)
    {
        double re = 0.0, im = 0.0;
        for (int i = 0; i < perBlock; ++i)
        {
            const double w = 2.0 * kPi * f0 * (double)(s + (size_t)i) / fs;
            re += y[s + (size_t)i] * std::cos(w); im -= y[s + (size_t)i] * std::sin(w);
        }
        double p = std::atan2(im, re);
        if (!first) { while (p + unwrap - last > kPi) unwrap -= 2.0 * kPi; while (p + unwrap - last < -kPi) unwrap += 2.0 * kPi; }
        first = false;
        last = p + unwrap;
        t.push_back(((double)s + 0.5 * perBlock) / fs);
        ph.push_back(last);
    }
    double bestErr = 1e300;
    for (double fm = 0.40; fm <= 0.70; fm += 0.0005)
    {
        // least squares on [sin, cos, 1, t]
        double M[4][5] = {};
        for (size_t i = 0; i < t.size(); ++i)
        {
            const double v[4] = { std::sin(2.0 * kPi * fm * t[i]), std::cos(2.0 * kPi * fm * t[i]), 1.0, t[i] };
            for (int r = 0; r < 4; ++r) { for (int c = 0; c < 4; ++c) M[r][c] += v[r] * v[c]; M[r][4] += v[r] * ph[i]; }
        }
        for (int c = 0; c < 4; ++c)
            for (int r = c + 1; r < 4; ++r) { const double q = M[r][c] / M[c][c]; for (int k = c; k < 5; ++k) M[r][k] -= q * M[c][k]; }
        double x[4];
        for (int r = 3; r >= 0; --r) { double v = M[r][4]; for (int k = r + 1; k < 4; ++k) v -= M[r][k] * x[k]; x[r] = v / M[r][r]; }
        double err = 0.0;
        for (size_t i = 0; i < t.size(); ++i)
        {
            const double e = ph[i] - (x[0] * std::sin(2.0 * kPi * fm * t[i]) + x[1] * std::cos(2.0 * kPi * fm * t[i]) + x[2] + x[3] * t[i]);
            err += e * e;
        }
        if (err < bestErr) { bestErr = err; fmOut = fm; betaOut = std::sqrt(x[0] * x[0] + x[1] * x[1]); }
    }
}

void testWow()
{
    std::printf("\n-- wow --\n");
    struct Case { double fs, f0; int per; };
    for (const Case& cs : { Case { 44100.0, 3150.0, 140 }, Case { 48000.0, 3000.0, 160 } })
    {
        VinylSettings s = defaultsOn(); s.noise = 0.0f;
        Rig rig(cs.fs, s);
        const size_t n = (size_t)(cs.fs * 9.0);
        Buf L = sine(cs.f0, dbg(-12.0), n, cs.fs), R = L;
        rig.run(L, R);
        double fm = 0.0, beta = 0.0;
        wowFit(L, cs.f0, cs.fs, cs.per, fm, beta);
        const double dev = beta * fm, want = 2.0 * kPi * 0.555 * 0.04e-3 * cs.f0;
        check(std::fabs(fm - 0.555) < 0.005 && std::fabs(dev / want - 1.0) < 0.05,
              "FM sidebands at +-0.555 Hz, peak deviation 2 pi rate depth f0",
              "%.1f kHz, %.0f Hz tone: rate %.4f Hz, deviation %.4f Hz (expected %.4f)", cs.fs / 1000.0, cs.f0, fm, dev, want);
    }
    {
        // Wow Depth Off: no FM.
        VinylSettings s = defaultsOn(); s.noise = 0.0f; s.wowDepth = -50.0f;
        Rig rig(44100.0, s);
        const size_t n = (size_t)(44100.0 * 9.0);
        Buf L = sine(3150.0, dbg(-12.0), n, 44100.0), R = L;
        rig.run(L, R);
        double fm = 0.0, beta = 0.0;
        wowFit(L, 3150.0, 44100.0, 140, fm, beta);
        check(beta * fm < 0.002, "Wow Depth Off: no frequency modulation", "residual deviation %.5f Hz", beta * fm);
    }
}

// ------------------------------------------------------------------------------------------
// 7. Crackle
void testCrackle()
{
    std::printf("\n-- crackle --\n");
    const double fs = 44100.0;
    VinylSettings s = defaultsOn(); s.noise = 0.0f; s.crackle = 50.0f; s.density = 50.0f; s.monitor = 3;
    Rig rig(fs, s);
    const size_t n = (size_t)(fs * 60.0);
    Buf L(n, 0.0f), R(n, 0.0f);
    rig.run(L, R, 512);
    const double rate = (double)rig.v->clickCount() / 60.0, bed = (double)rig.v->bedClickCount() / 60.0;
    // click peaks in 50 ms windows
    std::vector<double> pk;
    for (size_t i = 0; i + 2205 <= n; i += 2205) { const double p = peak(L, i, 2205); if (p > dbg(-60.0)) pk.push_back(p); }
    std::sort(pk.begin(), pk.end());
    const double med = pk.empty() ? 0.0 : pk[pk.size() / 2], mx = pk.empty() ? 0.0 : pk.back();
    check(rate >= 0.2 && rate <= 0.8, "60 s at Density 50: 0.2-0.8 clicks/s", "%.2f stylus clicks/s (+ %.2f/s crackle bed)", rate, bed);
    check(mx > dbg(-40.0) && mx < dbg(-3.0) && finite(L), "click levels plausible at Crackle 50",
          "loudest %.1f dBFS, median window peak %.1f dBFS", toDb(mx), toDb(med));
    {
        VinylSettings t = s; t.crackle = 100.0f; t.density = 100.0f;
        Rig r2(fs, t);
        const size_t m = (size_t)(fs * 20.0);
        Buf A(m, 0.0f), B(m, 0.0f);
        r2.run(A, B, 512);
        const double r = (double)r2.v->clickCount() / 20.0;
        check(peak(A, 0, m) < 2.0 && r > 0.4 && r < 3.0, "Crackle 100 / Density 100: loud (pulses up to +6 dB), bounded",
              "loudest %.1f dBFS, %.2f clicks/s", toDb(peak(A, 0, m)), r);
    }
    {
        VinylSettings t = s; t.density = 0.0f;
        Rig r2(fs, t);
        Buf A((size_t)fs * 10, 0.0f), B((size_t)fs * 10, 0.0f);
        r2.run(A, B, 512);
        check(r2.v->clickCount() == 0 && peak(A, 0, A.size()) < 1e-9, "Density 0 / Crackle 0: generator off");
    }
}

// ------------------------------------------------------------------------------------------
// 8. Stop / start
std::vector<std::pair<double, double>> zeroCrossFreq(const Buf& y, size_t a, size_t b, double fs)
{
    std::vector<std::pair<double, double>> out;
    double lastT = -1.0;
    for (size_t i = a + 1; i < b; ++i)
        if (y[i - 1] < 0.0f && y[i] >= 0.0f)
        {
            const double t = (double)(i - 1) + (double)y[i - 1] / ((double)y[i - 1] - (double)y[i]);
            if (lastT >= 0.0) out.push_back({ 0.5 * (t + lastT) / fs, fs / (t - lastT) });
            lastT = t;
        }
    return out;
}

void testStop()
{
    std::printf("\n-- stop / start --\n");
    const double fs = 44100.0, tau = 0.995;
    VinylSettings s = quiet();
    Rig rig(fs, s);
    const size_t pre = (size_t)(fs * 0.5), run = (size_t)(fs * 10.0), n = pre + run;
    Buf L = sine(1000.0, dbg(-12.0), n, fs), R = L;
    rig.run(L, R, 0, pre, 256);
    const double before = rms(L, pre - 4410, 4410);
    s.stop = true; rig.set(s);
    rig.run(L, R, pre, run, 256);
    const auto fr = zeroCrossFreq(L, pre, n, fs);
    double worst = 0.0;
    for (double tt : { 0.1, 0.25, 0.5, 1.0, 2.0 })
    {
        double best = 1e9, got = 0.0;
        for (const auto& p : fr) { const double d = std::fabs(p.first - (double)pre / fs - tt); if (d < best) { best = d; got = p.second; } }
        worst = std::fmax(worst, std::fabs(got / (1000.0 * std::exp(-tt / tau)) - 1.0));
    }
    check(worst < 0.03, "pitch falls exponentially (time constant = Spin-Down)", "worst error %.2f %% at 0.1..2 s", 100.0 * worst);
    const double at5 = toDb(rms(L, pre + (size_t)(5.0 * tau * fs) - 2205, 4410) / before);
    size_t firstZero = n;
    for (size_t i = n; i-- > pre;) { if (L[i] != 0.0f) { firstZero = i + 1; break; } }
    check(at5 < -40.0 && firstZero < n && rig.v->stopHeld(), "silence follows after about 5 x Spin-Down",
          "level at 5 tau %.1f dB, exactly silent from %.2f tau", at5, ((double)firstZero - (double)pre) / fs / tau);

    // Start: the platter spins up and the output rejoins a render that never stopped, bit-exact.
    {
        VinylSettings d = defaultsOn();   // noise on: everything upstream must be untouched by Stop
        Rig a(fs, d), b(fs, d);
        const size_t m = (size_t)(fs * 6.0);
        Buf aL = sine(1000.0, dbg(-12.0), m, fs), aR = sine(700.0, dbg(-12.0), m, fs), bL(aL), bR(aR);
        b.run(bL, bR);
        a.run(aL, aR, 0, (size_t)fs, 256);
        d.stop = true; a.set(d);
        a.run(aL, aR, (size_t)fs, (size_t)fs, 256);
        d.stop = false; a.set(d);
        a.run(aL, aR, 2 * (size_t)fs, m - 2 * (size_t)fs, 256);
        const auto f2 = zeroCrossFreq(aL, 2 * (size_t)fs, 3 * (size_t)fs, fs);
        double fAt = 0.0;
        for (const auto& p : f2) if (p.first >= 2.2 && fAt == 0.0) fAt = p.second;
        double diff = 0.0;
        for (size_t i = 3 * (size_t)fs; i < m; ++i) diff = std::fmax(diff, std::fabs((double)aL[i] - bL[i]) + std::fabs((double)aR[i] - bR[i]));
        check(a.v->stopIdle() && diff == 0.0 && std::fabs(fAt / 1000.0 - 1.0) < 0.01,
              "Start: spins up (39.8 ms), then rejoins the live signal bit-exactly (latency unchanged)",
              "pitch at +0.2 s %.1f Hz, max diff after 1 s %.1e", fAt, diff);
        // the start transition itself is free of steps
        const double d2 = maxD2(aL, 2 * (size_t)fs - 4410, 44100), ref = maxD2(bL, 2 * (size_t)fs - 4410, 44100);
        check(d2 < ref * 1.5 + 2e-3, "Start / jump crossfades are smooth", "max |d2| %.2e vs %.2e running", d2, ref);
    }

    // A very long spin-down outgrows the line: the read pointer jumps with a crossfade, no click.
    {
        VinylSettings d = quiet(); d.stopTime = 30000.0f;
        Rig a(fs, d);
        const size_t m = (size_t)(fs * 26.0);
        Buf L2 = sine(200.0, 0.5, m, fs), R2 = L2;
        a.run(L2, R2, 0, (size_t)fs, 256);
        d.stop = true; a.set(d);
        a.run(L2, R2, (size_t)fs, m - (size_t)fs, 256);
        check(finite(L2) && maxD2(L2, (size_t)fs, m - (size_t)fs) < maxD2(L2, 0, (size_t)fs) * 1.5,
              "Spin-Down 30 s: bounded memory, jump-ahead crossfades click-free", "max |d2| %.2e vs %.2e before",
              maxD2(L2, (size_t)fs, m - (size_t)fs), maxD2(L2, 0, (size_t)fs));
    }
}

// ------------------------------------------------------------------------------------------
// 9. Zipper-free sweeps, click-free model switches
void testSweeps()
{
    std::printf("\n-- zipper-free sweeps, click-free model switches --\n");
    const double fs = 44100.0;
    const size_t n = (size_t)(fs * 4.0);
    struct P { const char* name; float VinylSettings::*m; float lo, hi; };
    const P ps[] = { { "Tonearm", &VinylSettings::tonearm, 0, 100 }, { "Wow Rate", &VinylSettings::wowRate, 0, 100 },
                     { "Wow Depth", &VinylSettings::wowDepth, -50, 50 }, { "Flutter Rate", &VinylSettings::flutRate, 0, 100 },
                     { "Flutter Dpth", &VinylSettings::flutDepth, -50, 50 }, { "Vinyl Drive", &VinylSettings::drive, 0, 100 },
                     { "Vinyl Input", &VinylSettings::inGain, -18, 18 }, { "Vinyl Output", &VinylSettings::outGain, -18, 18 },
                     { "Rumble Freq", &VinylSettings::hpfFreq, 1, 500 } };
    std::string worstName;
    double worst = 0.0;
    for (const P& p : ps)
    {
        auto render = [&](bool sweep, float fixed) {
            VinylSettings s = quiet(); s.wowDepth = 0.0f; s.flutDepth = 0.0f;
            s.*(p.m) = sweep ? p.lo : fixed;
            Rig rig(fs, s);
            Buf L = sine(200.0, dbg(-12.0), n, fs), R = L;
            for (size_t pos = 0; pos < n; pos += 64)
            {
                if (sweep)
                {
                    const double t = (double)pos / (double)n, u = t < 0.5 ? 2.0 * t : 2.0 - 2.0 * t;
                    s.*(p.m) = (float)(p.lo + (p.hi - p.lo) * u);
                    rig.set(s);
                }
                rig.run(L, R, pos, std::min<size_t>(64, n - pos), 64);
            }
            return maxD2(L, (size_t)(fs * 0.5), n - (size_t)(fs * 0.5));
        };
        const double sw = render(true, 0.0f);
        const double ref = std::fmax(render(false, p.lo), std::fmax(render(false, p.hi), render(false, 0.5f * (p.lo + p.hi))));
        const double r = sw / ref;
        if (r > worst) { worst = r; worstName = p.name; }
        if (r > 1.3) note("%s: sweep |d2| %.2e vs static %.2e", p.name, sw, ref);
    }
    check(worst < 1.3, "parameter sweeps zipper-free (9 continuous parameters, 64-sample blocks)",
          "worst sweep / static curvature %.2f (%s)", worst, worstName.c_str());

    // Model switches: cycle all 12 models every 0.25 s.
    {
        VinylSettings s = quiet(); s.wowDepth = 0.0f; s.flutDepth = 0.0f;
        Rig rig(fs, s);
        const size_t m = (size_t)(fs * 4.0);
        Buf L = sine(200.0, dbg(-12.0), m, fs), R = L;
        int key = 0;
        for (size_t pos = 0; pos < m; pos += 64)
        {
            if (pos % 11025 < 64 && pos > 0)
            {
                key = (key + 5) % 12;
                s.discType = key / 6; s.turntable = (key / 3) % 2; s.cartridge = key % 3;
                rig.set(s);
            }
            rig.run(L, R, pos, std::min<size_t>(64, m - pos), 64);
        }
        double ref = 0.0;
        for (int k = 0; k < 12; ++k)
        {
            VinylSettings t = s; t.discType = k / 6; t.turntable = (k / 3) % 2; t.cartridge = k % 3;
            Rig r2(fs, t);
            Buf A = sine(200.0, dbg(-12.0), (size_t)fs, fs), B = A;
            r2.run(A, B);
            ref = std::fmax(ref, std::fmax(maxD2(A, 11025, (size_t)fs - 11025), maxD2(B, 11025, (size_t)fs - 11025)));
        }
        const double got = std::fmax(maxD2(L, 11025, m - 11025), maxD2(R, 11025, m - 11025));
        check(got < ref * 1.3, "model switches don't click (15 switches across all 12 models)", "max |d2| %.2e vs %.2e static", got, ref);
    }
    // Monitor switches and Link changes.
    {
        VinylSettings s = quiet(); s.wowDepth = 0.0f; s.flutDepth = 0.0f;
        Rig rig(fs, s);
        Buf L = sine(200.0, dbg(-12.0), n, fs), R = L;
        for (size_t pos = 0; pos < n; pos += 64)
        {
            if (pos % 22050 < 64 && pos > 0) { s.monitor = (s.monitor + 1) % 4; s.linkIO = !s.linkIO; s.inGain = s.linkIO ? 6.0f : 0.0f; rig.set(s); }
            rig.run(L, R, pos, std::min<size_t>(64, n - pos), 64);
        }
        Rig r2(fs, quiet());
        Buf A = sine(200.0, dbg(-12.0), n, fs), B = A;
        r2.run(A, B);
        const double got = maxD2(L, 22050, n - 22050), ref = maxD2(A, 22050, n - 22050) * dbg(6.0);
        check(got < ref * 1.3, "Monitor / Link / Input changes click-free", "max |d2| %.2e vs %.2e", got, ref);
    }
}

// ------------------------------------------------------------------------------------------
// 10. Monitor taps, link, stereo
void testMonitorLink()
{
    std::printf("\n-- monitor taps, Link In/Out --\n");
    const double fs = 48000.0;
    const size_t n = (size_t)(fs * 3.0), a = (size_t)fs;
    auto render = [&](VinylSettings s, Buf& L, Buf& R) { Rig rig(fs, s); L = sine(1000.0, dbg(-12.0), n, fs); R = L; rig.run(L, R); };
    Buf L, R;
    VinylSettings s = defaultsOn(); s.crackle = 60.0f; s.density = 100.0f;
    s.monitor = 1; render(s, L, R);
    Buf zL(n, 0.0f), zR(n, 0.0f);
    { Rig rig(fs, s); rig.run(zL, zR); }
    const double tone1 = toDb(bandAmp(L, a, (size_t)fs, 1000.0, fs)), resid1 = toDb(peak(zL, a, n - a));
    auto leak = [&](const VinylSettings& t, const Buf& withTone) {   // music muted: same as a silent input
        Buf q1(n, 0.0f), q2(n, 0.0f);
        Rig rig(fs, t);
        rig.run(q1, q2);
        double d = 0.0;
        for (size_t i = 0; i < n; ++i) d = std::fmax(d, std::fabs((double)withTone[i] - q1[i]));
        return d;
    };
    s.monitor = 2; render(s, L, R);
    const double leak2 = leak(s, L), noise2 = toDb(rms(L, a, n - a));
    s.monitor = 3; render(s, L, R);
    const double leak3 = leak(s, L), crk3 = toDb(peak(L, a, n - a));
    s.monitor = 0; render(s, L, R);
    Buf fL(L);
    s.monitor = 1; render(s, L, R);
    double art = 0.0;   // Full - Music = the artefacts only
    for (size_t i = a; i < n; ++i) art = std::fmax(art, std::fabs((double)fL[i] - L[i]));
    check(tone1 > -13.0 && resid1 < -120.0, "Monitor Music: music only (silence in -> silence out)", "tone %.1f dBFS, residue %.1f dBFS", tone1, resid1);
    check(leak2 == 0.0 && noise2 > -62.0 && noise2 < -50.0, "Monitor Noise: surface noise only (output identical to a silent input)",
          "music leak %.1e, noise %.1f dBFS RMS", leak2, noise2);
    check(leak3 == 0.0 && crk3 > -50.0, "Monitor Crackle: clicks and crackle bed only (output identical to a silent input)",
          "music leak %.1e, click peak %.1f dBFS", leak3, crk3);
    check(art > dbg(-50.0), "Monitor Full = Music + artefacts", "largest artefact sample %.1f dBFS", toDb(art));

    VinylSettings q = quiet();
    Rig base(fs, q);
    Buf bL = sine(1000.0, dbg(-30.0), n, fs), bR = bL;
    base.run(bL, bR);
    q.inGain = 6.0f; q.linkIO = true;
    Rig lk(fs, q);
    Buf cL = sine(1000.0, dbg(-30.0), n, fs), cR = cL;
    lk.run(cL, cR);
    q.linkIO = false;
    Rig nl(fs, q);
    Buf dL = sine(1000.0, dbg(-30.0), n, fs), dR = dL;
    nl.run(dL, dR);
    const double g0 = toDb(bandAmp(bL, a, (size_t)fs, 1000.0, fs)), g1 = toDb(bandAmp(cL, a, (size_t)fs, 1000.0, fs)), g2 = toDb(bandAmp(dL, a, (size_t)fs, 1000.0, fs));
    check(std::fabs(g1 - g0) < 0.1 && std::fabs(g2 - g0 - 6.0) < 0.1, "Link In/Out: Output follows Input inversely",
          "Input +6: linked %+.2f dB, unlinked %+.2f dB re Input 0", g1 - g0, g2 - g0);
}

// ------------------------------------------------------------------------------------------
// 11. Robustness
void testRobustness()
{
    std::printf("\n-- robustness --\n");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        // extremes
        bool ok = true;
        double worstPk = 0.0;
        for (int combo = 0; combo < 6; ++combo)
        {
            VinylSettings s;
            s.enabled = true;
            const bool hi = combo % 2 == 1;
            s.discType = hi; s.turntable = hi; s.cartridge = hi ? 2 : (combo >= 2 ? 1 : 0);
            s.tonearm = hi ? 100.0f : 0.0f; s.noise = hi ? 100.0f : 0.0f; s.crackle = hi ? 100.0f : 0.0f; s.density = hi ? 100.0f : 0.0f;
            s.wowRate = hi ? 100.0f : 0.0f; s.wowDepth = hi ? 50.0f : -50.0f; s.flutRate = hi ? 100.0f : 0.0f; s.flutDepth = hi ? 50.0f : -50.0f;
            s.drive = hi ? 100.0f : 0.0f; s.inGain = hi ? 18.0f : -18.0f; s.outGain = hi ? 18.0f : -18.0f; s.linkIO = combo >= 4;
            s.monitor = combo % 4; s.stopTime = hi ? 30000.0f : 0.01f; s.hpfOn = hi; s.hpfFreq = hi ? 500.0f : 1.0f;
            s.stop = combo == 3;
            Rig rig(fs, s);
            Rng r;
            const size_t n = (size_t)(fs * 2.0);
            Buf L(n), R(n);
            for (size_t i = 0; i < n; ++i) { L[i] = (float)r.bip(); R[i] = (float)r.bip(); }
            rig.run(L, R, 512);
            const double p = std::fmax(peak(L, 0, n), peak(R, 0, n));
            worstPk = std::fmax(worstPk, p);
            ok = ok && finite(L) && finite(R) && p < 100.0 && rms(L, n / 2, n / 2) < 4.0 * rms(L, n / 4, n / 4) + 1e-6;
        }
        check(ok, "extreme settings, full-scale noise: finite, bounded, no growth", "%.1f kHz, loudest peak %.1f dBFS", fs / 1000.0, toDb(worstPk));

        // random parameter changes every block, random block sizes 1..512
        Rng r; r.s = 99u + (uint32_t)fs;
        VinylSettings s = defaultsOn();
        Rig rig(fs, s);
        const size_t n = (size_t)(fs * 20.0);
        Buf L(n), R(n);
        for (size_t i = 0; i < n; ++i) { L[i] = (float)(0.7 * std::sin(2.0 * kPi * 220.0 * (double)i / fs) + 0.3 * r.bip()); R[i] = (float)r.bip() * 0.5f; }
        size_t pos = 0;
        double pk = 0.0;
        mpc::ScopedDenormalsOff ftz;
        while (pos < n)
        {
            const int m = (int)std::min<size_t>(n - pos, 1 + (size_t)(r.uni() * 512));
            auto u = [&](float lo, float hi) { return (float)(lo + (hi - lo) * r.uni()); };
            s.discType = (int)(r.uni() * 2); s.turntable = (int)(r.uni() * 2); s.cartridge = (int)(r.uni() * 3);
            s.tonearm = u(0, 100); s.noise = u(0, 100); s.crackle = u(0, 100); s.density = u(0, 100);
            s.wowRate = u(0, 100); s.wowDepth = u(-50, 50); s.flutRate = u(0, 100); s.flutDepth = u(-50, 50);
            s.drive = u(0, 100); s.inGain = u(-18, 18); s.outGain = u(-18, 18); s.linkIO = r.uni() < 0.5;
            s.monitor = (int)(r.uni() * 4); s.stop = r.uni() < 0.1; s.stopTime = u(0.01f, 3000.0f);
            s.hpfOn = r.uni() < 0.7; s.hpfFreq = u(1, 500); s.enabled = r.uni() < 0.9;
            rig.v->setSettings(s);
            rig.v->process(L.data() + pos, R.data() + pos, m);
            pos += (size_t)m;
        }
        pk = std::fmax(peak(L, 0, n), peak(R, 0, n));
        check(finite(L) && finite(R) && pk < 100.0, "random settings every block, random block sizes 1..512 (20 s)",
              "%.1f kHz, peak %.1f dBFS", fs / 1000.0, toDb(pk));
    }
}

// ------------------------------------------------------------------------------------------
// 12. CPU
double nsPerFrame(const VinylSettings& s, double fs, bool toggleStop)
{
    Rig rig(fs, s);
    const size_t n = (size_t)(fs * 10.0);
    Buf L = pink(n, dbg(-18.0), 3u), R = pink(n, dbg(-18.0), 4u);
    VinylSettings t = s;
    mpc::ScopedDenormalsOff ftz;
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t pos = 0; pos < n; pos += 256)
    {
        if (toggleStop && pos % (size_t)(fs * 2.0) == 0) { t.stop = !t.stop; rig.v->setSettings(t); }
        rig.v->process(L.data() + pos, R.data() + pos, (int)std::min<size_t>(256, n - pos));
    }
    const auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::nano>(t1 - t0).count() / (double)n;
}

void testCpu()
{
    std::printf("\n-- CPU (this machine, -O2, ns per stereo frame) --\n");
    VinylSettings d = defaultsOn();
    VinylSettings w = defaultsOn();
    w.discType = 1; w.turntable = 1; w.cartridge = 2; w.tonearm = 100.0f; w.noise = 100.0f; w.crackle = 100.0f; w.density = 100.0f;
    w.wowDepth = 50.0f; w.flutDepth = 50.0f; w.drive = 100.0f; w.stopTime = 30000.0f; w.stop = true;
    VinylSettings off = defaultsOn(); off.enabled = false;
    double nd = 1e9, nw = 1e9, no = 1e9, nd44 = 1e9;
    for (int k = 0; k < 3; ++k)
    {
        nd = std::fmin(nd, nsPerFrame(d, 48000.0, false));
        nd44 = std::fmin(nd44, nsPerFrame(d, 44100.0, false));
        nw = std::fmin(nw, nsPerFrame(w, 48000.0, true));
        no = std::fmin(no, nsPerFrame(off, 48000.0, false));
    }
    check(cpuBudget(nd <= 150.0), "CPU at defaults (module on) <= 150 ns / frame", "%.1f ns at 48 kHz, %.1f ns at 44.1 kHz", nd, nd44);
    check(cpuBudget(nw <= 150.0), "CPU worst case <= 150 ns / frame",
          "%.1f ns (DJ / DJ / spherical, tonearm 100, noise / crackle / density 100, wow / flutter +50, drive 100, stop line running)", nw);
    note("module off (latency-delayed bypass): %.1f ns / frame", no);
}

} // namespace

int main()
{
    std::printf("VINYL acceptance test\n");
    testBinding();
    testLatencyAndPower();
    testLevels();
    testResponse();
    testHarmonics();
    testWow();
    testCrackle();
    testStop();
    testSweeps();
    testMonitorLink();
    testRobustness();
    testCpu();
    std::printf("\nResult: %s (%d passed, %d failed)\n", g_fail == 0 ? "PASS" : "FAIL", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

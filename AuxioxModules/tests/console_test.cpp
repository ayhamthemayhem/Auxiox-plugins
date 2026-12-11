// console_test.cpp - acceptance test of the CONSOLE module (dsp/console.h, params/console_params.h).
//
// SPDX-License-Identifier: MIT
//
// Build and run from the SDK root:
//   c++ -std=c++17 -O2 -Wall -Wextra -Iframework plugins/AuxioxModules/tests/console_test.cpp -o /tmp/console_test && /tmp/console_test
//
// Covers the neutral path, the compander (static curve, timing, bands), the saturator (level
// tracking, harmonic signatures, aliasing), the Mid / Side modes and the MODULES.md items: binding,
// off = input delayed by latency() (bit-exact), click-free switching, robustness at extremes with
// random parameters and block sizes at 44.1 / 48 / 96 kHz, levels at the defaults, CPU.

#include "../params/console_params.h"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <complex>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include "cpu_budget.h"

using namespace auxiox;

namespace {

int gFails = 0, gChecks = 0;
void check(bool ok, const char* name, const char* fmt = "", ...) __attribute__((format(printf, 3, 4)));
void check(bool ok, const char* name, const char* fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    std::printf("%s  %-46s %s\n", ok ? "PASS" : "FAIL", name, buf);
    ++gChecks;
    if (!ok) ++gFails;
}

constexpr double kPi = 3.14159265358979323846;

struct Lcg
{
    uint32_t s = 12345u;
    double next() { s = s * 1664525u + 1013904223u; return ((double)(s >> 8) / 8388608.0) - 1.0; }   // [-1, 1)
    int range(int lo, int hi) { s = s * 1664525u + 1013904223u; return lo + (int)((s >> 8) % (uint32_t)(hi - lo + 1)); }
};

double db(double a) { return 20.0 * std::log10(std::max(a, 1e-30)); }
double fromDb(double d) { return std::pow(10.0, d / 20.0); }

// In-place processing of whole buffers in blocks.
void run(Console& c, std::vector<float>& L, std::vector<float>& R, int block = 256)
{
    mpc::ScopedDenormalsOff ftz;
    const int n = (int)L.size();
    for (int i = 0; i < n; i += block) c.process(&L[(size_t)i], &R[(size_t)i], std::min(block, n - i));
}

void prepared(Console& c, double fs, const ConsoleSettings& s)
{
    c.setSettings(s);
    c.prepare(fs, 512);
    c.reset();
}

std::vector<float> sine(double fs, double f, double amp, int n, double phase = 0.0)
{
    std::vector<float> v((size_t)n);
    for (int i = 0; i < n; ++i) v[(size_t)i] = (float)(amp * std::sin(2.0 * kPi * f * i / fs + phase));
    return v;
}

double rms(const std::vector<float>& v, int from, int to)
{
    double s = 0.0;
    for (int i = from; i < to; ++i) s += (double)v[(size_t)i] * v[(size_t)i];
    return std::sqrt(s / std::max(1, to - from));
}

// Amplitude of the component at f over [from, from + n) (n = whole periods: exact).
double tone(const std::vector<float>& v, int from, int n, double f, double fs)
{
    double re = 0.0, im = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double ph = 2.0 * kPi * f * i / fs;
        re += v[(size_t)(from + i)] * std::cos(ph);
        im += v[(size_t)(from + i)] * std::sin(ph);
    }
    return 2.0 * std::sqrt(re * re + im * im) / n;
}

void fft(std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> wl = std::polar(1.0, -2.0 * kPi / (double)len);
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w(1.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const std::complex<double> u = a[i + k], t = w * a[i + k + len / 2];
                a[i + k] = u + t;
                a[i + k + len / 2] = u - t;
                w *= wl;
            }
        }
    }
}

// Largest second difference: a click shows up as a spike here.
double maxD2(const std::vector<float>& v, int from, int to)
{
    double m = 0.0;
    for (int i = std::max(from, 2); i < to; ++i)
        m = std::max(m, std::fabs((double)v[(size_t)i] - 2.0 * v[(size_t)i - 1] + v[(size_t)i - 2]));
    return m;
}

// Float members compare with a relative tolerance: log-taper parameters round-trip through the
// normalised value (740 Hz comes back as 739.9999).
bool ne(float a, float b) { return std::fabs(a - b) > 1e-5f * std::max(1.0f, std::fabs(b)); }
bool ne(int a, int b) { return a != b; }
bool ne(bool a, bool b) { return a != b; }
bool sameSettings(const ConsoleSettings& a, const ConsoleSettings& b, int* diffs = nullptr)
{
    int d = 0;
    d += ne(a.inputDb, b.inputDb);
    d += ne(a.outputDb, b.outputDb);
    d += ne(a.stereoMode, b.stereoMode);
    d += ne(a.msGainDb, b.msGainDb);
    d += ne(a.preEqOn, b.preEqOn);
    d += ne(a.preLowDb, b.preLowDb);
    d += ne(a.preBellDb, b.preBellDb);
    d += ne(a.preBellHz, b.preBellHz);
    d += ne(a.preBellQ, b.preBellQ);
    d += ne(a.preHighDb, b.preHighDb);
    d += ne(a.ratio, b.ratio);
    d += ne(a.lpBand, b.lpBand);
    d += ne(a.hpBand, b.hpBand);
    d += ne(a.flip, b.flip);
    d += ne(a.blend, b.blend);
    d += ne(a.satType, b.satType);
    d += ne(a.drive, b.drive);
    d += ne(a.postEqOn, b.postEqOn);
    d += ne(a.postLowDb, b.postLowDb);
    d += ne(a.postBellDb, b.postBellDb);
    d += ne(a.postBellHz, b.postBellHz);
    d += ne(a.postBellQ, b.postBellQ);
    d += ne(a.postHighDb, b.postHighDb);
    d += ne(a.mix, b.mix);
    d += ne(a.enabled, b.enabled);
    if (diffs) *diffs = d;
    return d == 0;
}

struct TestPlugin : mpc::Plugin
{
    TestPlugin() : mpc::Plugin(info()) {}
    static mpc::PluginInfo info() { mpc::PluginInfo i; i.name = "ConsoleTest"; i.vendor = "Auxiox"; return i; }
    void process(mpc::ProcessContext&) override {}
};

ConsoleSettings neutral()
{
    ConsoleSettings s;
    s.enabled = true;
    s.blend = 0.0f;
    s.satType = 2;
    return s;
}

// =========================================================================================
void testBinding()
{
    using namespace console_params;
    TestPlugin p;
    Map m;
    declare(p, m);
    std::set<std::string> ids, names;
    bool idsOk = true, namesOk = true, lenOk = true, choicesOk = true, mapped = true, prefix = true;
    const char* taken[] = { "Echo Mix", "Echo Input", "Echo Output", "Slap Time", "Slap Sync", "Slap Div",
                            "Tape Speed", "Slap Fbk", "Slap HP", "Slap Damp", "Slap Level", "Slap Mod",
                            "Slap>Plate", "Slap>Out", "Send Plate", "Send Out", "Slap Mute", "Slap Solo",
                            "Pre-Delay", "Plate RT", "RT Low", "RT High", "Plate HP", "Plate Damp",
                            "Plate Level", "Plate Mod", "Plate Mute", "Plate Solo", "Echo", "Echo Time",
                            "Filter", "Resonance", "Filter On", "Filter Hz", "Amount", "Mix", "Input",
                            "Output", "Width" };
    bool clash = false;
    std::string longest;
    for (int f = 0; f < kNumFields; ++f)
    {
        if (!m.has(f)) { mapped = false; continue; }
        const mpc::Param& q = p.param(m.index[f]);
        idsOk &= ids.insert(q.id).second;
        namesOk &= names.insert(q.name).second;
        lenOk &= q.name.size() <= 12;
        if (q.name.size() > longest.size()) longest = q.name;
        prefix &= q.id.rfind("cn_", 0) == 0 || q.id == "console_on";
        for (const char* t : taken) clash |= q.name == t;
        clash |= q.name.rfind("Comp ", 0) == 0;
        for (const std::string& c : q.choices) choicesOk &= c.size() <= 8;
    }
    check(mapped && p.numParams() == kNumFields, "binding: every field declared", "%d params", p.numParams());
    check(idsOk && prefix, "binding: ids unique, cn_ prefix / console_on", "");
    check(namesOk && lenOk && !clash, "binding: names unique, <= 12 chars, no clash", "longest \"%s\" (%zu)", longest.c_str(), longest.size());
    check(choicesOk, "binding: choice labels <= 8 chars", "");
    const mpc::Param& on = p.param(m.index[kOn]);
    check(on.id == "console_on" && on.name == "Console On" && on.def == 0.0f && m.index[kOn] == kNumFields - 1,
          "binding: power switch console_on, last, default Off", "");

    // Defaults map to the Settings defaults; every field maps to exactly one Settings member.
    const ConsoleSettings def;
    check(sameSettings(settings(p, m), def), "binding: defaults == ConsoleSettings defaults", "");
    int bad = 0;
    for (int f = 0; f < kNumFields; ++f)
    {
        TestPlugin q;
        Map mm;
        declare(q, mm);
        const mpc::Param& d = q.param(mm.index[f]);
        float v;
        if (d.kind == mpc::Param::Kind::Choice) v = (float)(((int)d.def + 1) % (int)d.choices.size());
        else if (d.kind == mpc::Param::Kind::Bool) v = d.def >= 0.5f ? 0.0f : 1.0f;
        else v = d.def == d.max ? d.min : d.max;
        q.set(mm.index[f], v);
        int diffs = 0;
        sameSettings(settings(q, mm), def, &diffs);
        if (diffs != 1) { ++bad; std::printf("      field %d (%s) changes %d members\n", f, d.id.c_str(), diffs); }
    }
    check(bad == 0, "binding: settings() maps each field to one member", "%d bad", bad);
    std::string t;
    bool fmtOk = format(kInput, 3.0f, t) && t == "+3.0 dB" && format(kPreFreq, 740.0f, t) && t == "740 Hz"
              && format(kRatio, 2.0f, t) && t == "2.0:1" && format(kMix, 100.0f, t) && t == "100 %"
              && !format(kSatType, 0.0f, t) && !format(kOn, 1.0f, t);
    check(fmtOk, "binding: value text", "e.g. Ratio \"2.0:1\"");
}

// =========================================================================================
void testLatencyAndOff()
{
    Lcg rng;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Console c;
        ConsoleSettings s;               // default: enabled = false
        prepared(c, fs, s);
        const int L = c.latency();
        const int n = (int)(0.5 * fs);
        std::vector<float> in((size_t)n), inR((size_t)n);
        for (int i = 0; i < n; ++i) { in[(size_t)i] = (float)(0.7 * rng.next()); inR[(size_t)i] = (float)(0.7 * rng.next()); }
        std::vector<float> l = in, r = inR;
        {
            mpc::ScopedDenormalsOff ftz;
            for (int i = 0; i < n;) { const int b = std::min(rng.range(1, 512), n - i); c.process(&l[(size_t)i], &r[(size_t)i], b); i += b; }
        }
        bool exact = true;
        for (int i = 0; i < n; ++i)
        {
            const float el = i >= L ? in[(size_t)(i - L)] : 0.0f, er = i >= L ? inR[(size_t)(i - L)] : 0.0f;
            exact &= l[(size_t)i] == el && r[(size_t)i] == er;
        }
        char name[64];
        std::snprintf(name, sizeof name, "off = input delayed by latency (%.1f kHz)", fs / 1000.0);
        check(exact, name, "latency %d, bit-exact, random blocks", L);

        // latency never changes with settings
        bool constant = true;
        ConsoleSettings t;
        for (int k = 0; k < 40; ++k)
        {
            t.enabled = rng.next() > 0; t.satType = rng.range(0, 2); t.stereoMode = rng.range(0, 2);
            t.drive = (float)(50.0 + 50.0 * rng.next()); t.mix = (float)(50.0 + 50.0 * rng.next());
            c.setSettings(t);
            std::vector<float> a(64, 0.1f), b(64, 0.1f);
            run(c, a, b, 64);
            constant &= c.latency() == L;
        }
        std::snprintf(name, sizeof name, "latency constant (%.1f kHz)", fs / 1000.0);
        check(constant && L == (fs < 60000.0 ? 29 : 0), name, "%d samples (%.3f ms)", L, 1000.0 * L / fs);
    }
}

// =========================================================================================
// A switch at t = 0.3 s: the largest second difference in the 150 ms after it must stay within
// what the signal shows in steady state on either side of the switch.
struct SwitchResult { double during, steady; };
SwitchResult switchRun(double fs, ConsoleSettings a, ConsoleSettings b, double amp = 0.25, double f = 110.0)
{
    Console c;
    prepared(c, fs, a);
    const int n = (int)(0.9 * fs), sw = (int)(0.3 * fs), win = (int)(0.15 * fs);
    std::vector<float> l = sine(fs, f, amp, n), r = sine(fs, f * 1.01, amp * 0.8, n);
    {
        mpc::ScopedDenormalsOff ftz;
        for (int i = 0; i < n; i += 64)
        {
            if (i == sw) c.setSettings(b);
            c.process(&l[(size_t)i], &r[(size_t)i], std::min(64, n - i));
        }
    }
    SwitchResult res;
    res.during = std::max(maxD2(l, sw, sw + win), maxD2(r, sw, sw + win));
    res.steady = std::max({ maxD2(l, sw - win, sw), maxD2(r, sw - win, sw), maxD2(l, n - win, n), maxD2(r, n - win, n) });
    return res;
}

void testSwitching()
{
    const double fs = 44100.0;
    struct Case { const char* name; ConsoleSettings a, b; };
    std::vector<Case> cases;
    ConsoleSettings on; on.enabled = true;
    ConsoleSettings off;
    cases.push_back({ "power on (defaults)", off, on });
    cases.push_back({ "power off (defaults)", on, off });
    ConsoleSettings hot = on; hot.drive = 100.0f; hot.satType = 1; hot.preLowDb = 12.0f; hot.postBellDb = -9.0f;
    ConsoleSettings hotOff = hot; hotOff.enabled = false;
    cases.push_back({ "power on (model B, Gain 100, EQ)", hotOff, hot });
    ConsoleSettings x = on;
    x.satType = 1; cases.push_back({ "sat type A -> B", on, x });
    x = on; x.satType = 2; cases.push_back({ "sat type A -> Off", on, x });
    ConsoleSettings y = x; y.satType = 0; cases.push_back({ "sat type Off -> A", x, y });
    x = on; x.stereoMode = 1; cases.push_back({ "stereo mode Stereo -> Mid", on, x });
    y = on; y.stereoMode = 2; cases.push_back({ "stereo mode Mid -> Side", x, y });
    x = on; x.hpBand = 2; x.lpBand = 2; cases.push_back({ "bands 3k/80 -> 750/380", on, x });
    x = on; x.hpBand = 3; x.lpBand = 3; cases.push_back({ "bands -> Off", on, x });
    x = on; x.flip = true; cases.push_back({ "residual flip", on, x });
    x = on; x.ratio = 4.0f; y = on; y.ratio = 1.0f; cases.push_back({ "ratio 1 -> 4", y, x });
    x = on; x.blend = 0.0f; cases.push_back({ "blend 100 -> 0", on, x });
    cases.push_back({ "blend 0 -> 100", x, on });
    x = on; x.drive = 100.0f; y = on; y.drive = 0.0f; cases.push_back({ "drive 0 -> 100", y, x });
    x = on; x.preEqOn = false; x.postEqOn = false; x.preBellDb = 12.0f; x.postLowDb = 10.0f;
    y = x; y.preEqOn = true; y.postEqOn = true; cases.push_back({ "EQ on (bell +12, low +10)", x, y });
    x = on; x.preBellHz = 100.0f; x.preBellDb = 12.0f; y = x; y.preBellHz = 8000.0f; cases.push_back({ "bell freq 100 -> 8k", x, y });
    x = on; x.inputDb = -24.0f; x.outputDb = 24.0f; cases.push_back({ "input -24 / output +24", on, x });
    x = on; x.mix = 0.0f; cases.push_back({ "mix 100 -> 0", on, x });
    int bad = 0;
    double worst = 0.0;
    for (const Case& k : cases)
    {
        const SwitchResult r = switchRun(fs, k.a, k.b);
        const double ratio = r.during / std::max(r.steady, 1e-9);
        worst = std::max(worst, ratio);
        const bool ok = r.during <= 1.5 * r.steady + 2e-5;
        if (!ok) { ++bad; std::printf("      %-34s during %.2e steady %.2e\n", k.name, r.during, r.steady); }
    }
    check(bad == 0, "switching click-free (19 cases)", "worst d2 ratio %.2f (limit 1.5)", worst);
}

// =========================================================================================
void testRobustness()
{
    Lcg rng;
    rng.s = 777u;
    bool finite = true, bounded = true, decays = true;
    double peakOut = 0.0, tail = 0.0;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        // corners: every parameter at an extreme, then random changes every block
        for (int trial = 0; trial < 12; ++trial)
        {
            Console c;
            ConsoleSettings s;
            s.enabled = true;
            auto pick = [&](float lo, float hi) { return rng.next() > 0 ? hi : lo; };
            s.inputDb = pick(-24, 24); s.outputDb = pick(-24, 24); s.stereoMode = rng.range(0, 2);
            s.msGainDb = pick(-24, 24); s.preEqOn = rng.next() > 0; s.preLowDb = pick(-36, 36);
            s.preBellDb = pick(-18, 18); s.preBellHz = pick(40, 10000); s.preBellQ = pick(0.5f, 100);
            s.preHighDb = pick(-36, 36); s.ratio = pick(1, 4); s.lpBand = rng.range(0, 3); s.hpBand = rng.range(0, 3);
            s.flip = rng.next() > 0; s.blend = pick(0, 100); s.satType = rng.range(0, 2); s.drive = pick(0, 100);
            s.postEqOn = rng.next() > 0; s.postLowDb = pick(-36, 36); s.postBellDb = pick(-18, 18);
            s.postBellHz = pick(40, 10000); s.postBellQ = pick(0.5f, 100); s.postHighDb = pick(-36, 36); s.mix = pick(0, 100);
            prepared(c, fs, s);
            const int n = (int)(1.0 * fs);
            std::vector<float> l((size_t)n), r((size_t)n);
            for (int i = 0; i < n; ++i)
            {
                const double t = (double)i / fs;
                l[(size_t)i] = (float)(0.9 * std::sin(2 * kPi * 55 * t) * (i % 9000 < 4500) + 0.3 * rng.next());
                r[(size_t)i] = (float)(0.9 * std::sin(2 * kPi * 3100 * t) + 0.1 * rng.next());
            }
            {
                mpc::ScopedDenormalsOff ftz;
                for (int i = 0; i < n;)
                {
                    const int b = std::min(rng.range(1, 512), n - i);
                    if (trial >= 6)   // random parameter moves every block
                    {
                        s.inputDb = (float)(24 * rng.next()); s.outputDb = (float)(24 * rng.next());
                        s.stereoMode = rng.range(0, 2); s.msGainDb = (float)(24 * rng.next());
                        s.preLowDb = (float)(36 * rng.next()); s.preBellDb = (float)(18 * rng.next());
                        s.preBellHz = (float)(40 * std::pow(250.0, 0.5 + 0.5 * rng.next()));
                        s.preBellQ = (float)(0.5 * std::pow(200.0, 0.5 + 0.5 * rng.next()));
                        s.ratio = (float)(2.5 + 1.5 * rng.next()); s.lpBand = rng.range(0, 3); s.hpBand = rng.range(0, 3);
                        s.flip = rng.next() > 0; s.blend = (float)(50 + 50 * rng.next()); s.satType = rng.range(0, 2);
                        s.drive = (float)(50 + 50 * rng.next()); s.postBellDb = (float)(18 * rng.next());
                        s.postHighDb = (float)(36 * rng.next()); s.mix = (float)(50 + 50 * rng.next());
                        s.preEqOn = rng.next() > -0.5; s.postEqOn = rng.next() > -0.5; s.enabled = rng.next() > -0.8;
                        c.setSettings(s);
                    }
                    c.process(&l[(size_t)i], &r[(size_t)i], b);
                    i += b;
                }
            }
            for (int i = 0; i < n; ++i)
            {
                const double a = std::max(std::fabs((double)l[(size_t)i]), std::fabs((double)r[(size_t)i]));
                finite &= std::isfinite(a);
                peakOut = std::max(peakOut, a);
            }
            // silence afterwards: the output must die away (no runaway, no self-oscillation). A
            // Q 100 bell boosted 18 dB at 40 Hz rings with tau = 2.2 s, and a saturator between two
            // of them holds its level while the first one decays, so allow 24 s and look at the
            // trend: no 1 s window above 4x the first one, the last one 40 dB down or below 1e-6.
            const int sec = (int)fs, secs = 24;
            std::vector<float> z((size_t)(secs * sec), 0.0f), zr((size_t)(secs * sec), 0.0f);
            run(c, z, zr, 512);
            auto pk = [&](int w) { double m = 0.0; for (int i = w * sec; i < (w + 1) * sec; ++i)
                                       m = std::max({ m, std::fabs((double)z[(size_t)i]), std::fabs((double)zr[(size_t)i]) }); return m; };
            const double first = pk(0), last = pk(secs - 1);
            double grow = 0.0;
            for (int w = 1; w < secs; ++w) grow = std::max(grow, pk(w) / std::max(first, 1e-30));
            const bool ok = (grow <= 4.0 || first < 1e-6) && (last < 1e-6 || last < 0.01 * first);
            tail = std::max(tail, first > 1e-6 ? last / first : 0.0);
            decays &= ok;
        }
    }
    bounded = peakOut < 1e7;
    check(finite && bounded, "extremes + random params / blocks: finite", "peak %.3g (gains up to +24+72+24 dB)", peakOut);
    check(decays, "extremes: silence decays (no runaway)", "worst last/first 1 s window %.1f dB over 24 s", db(tail));
}

// =========================================================================================
// Neutral: EQs flat, Blend 0, saturator Off, Mix 100 -> output = input delayed by L, -120 dB.
void testNeutral()
{
    Lcg rng;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Console c;
        prepared(c, fs, neutral());
        const int n = (int)(0.5 * fs), L = c.latency();
        std::vector<float> in((size_t)n), l((size_t)n), r((size_t)n);
        for (int i = 0; i < n; ++i) in[(size_t)i] = (float)(0.5 * rng.next());
        l = in; r = in;
        run(c, l, r, 128);
        double err = 0.0, pk = 0.0;
        for (int i = L; i < n; ++i)
        {
            err = std::max(err, std::fabs((double)l[(size_t)i] - in[(size_t)(i - L)]));
            pk = std::max(pk, std::fabs((double)in[(size_t)i]));
        }
        char name[64];
        std::snprintf(name, sizeof name, "neutral = delay (%.1f kHz)", fs / 1000.0);
        check(db(err / pk) < -120.0, name, "error %.1f dB re peak", db(err / pk));
    }
}

// Gain (dB) of the module for a 1 kHz sine at a level (dBFS peak).
double sineGain(const ConsoleSettings& s, double levelDb, double fs = 48000.0, double f = 1000.0)
{
    Console c;
    prepared(c, fs, s);
    const int n = (int)(1.0 * fs);
    std::vector<float> l = sine(fs, f, fromDb(levelDb), n), r = l;
    const std::vector<float> in = l;
    run(c, l, r);
    const int from = n / 2, len = (int)(fs / f) * (int)(0.4 * f);
    return db(tone(l, from, len, f, fs) / tone(in, from, len, f, fs));
}

// Static curve of the compander.
void testCompanderCurve()
{
    ConsoleSettings s = neutral();
    s.blend = 100.0f;
    std::vector<double> g2, g1;
    std::string line;
    for (int lv = -80; lv <= 0; lv += 10)
    {
        s.ratio = 2.0f; g2.push_back(sineGain(s, lv));
        s.ratio = 1.0f; g1.push_back(sineGain(s, lv));
        char b[32]; std::snprintf(b, sizeof b, " %+.1f", g2.back()); line += b;
    }
    const double lowBoost = g2[0] - g2.back();
    const double plateau = std::fabs(g2[0] - g2[1]);
    // most of the compression happens above -50 dBFS (the band threshold is -40 dB on xs)
    const double above = g2[3] - g2.back(), below = g2[0] - g2[3];
    check(lowBoost > 8.0 && plateau < 1.0 && above > 2.0 * below, "compander curve, Ratio 2",
          "gain -80..0 dBFS:%s", line.c_str());
    const double spread1 = *std::max_element(g1.begin(), g1.end()) - *std::min_element(g1.begin(), g1.end());
    check(spread1 < 0.2, "compander Ratio 1 level-independent", "spread %.3f dB, gain %+.3f dB", spread1, g1[0]);
}

// Attack and release of a band (10 kHz burst, +20 dB step), measured on the s1 band
// gain of stage 1.
void testCompanderTiming()
{
    const double fs = 48000.0;
    ConsoleSettings s = neutral();
    s.blend = 100.0f;
    s.ratio = 4.0f;
    Console c;
    prepared(c, fs, s);
    const int n = (int)(1.2 * fs), up = (int)(0.4 * fs), down = (int)(0.6 * fs);
    std::vector<float> l((size_t)n), r((size_t)n);
    for (int i = 0; i < n; ++i)
    {
        const double a = (i >= up && i < down) ? fromDb(-20.0) : fromDb(-40.0);
        l[(size_t)i] = r[(size_t)i] = (float)(a * std::sin(2 * kPi * 10000.0 * i / fs));
    }
    std::vector<double> g((size_t)n);
    {
        mpc::ScopedDenormalsOff ftz;
        for (int i = 0; i < n; ++i) { c.process(&l[(size_t)i], &r[(size_t)i], 1); g[(size_t)i] = c.bandGain(0, 0, 0); }
    }
    auto tau = [&](int start, int end) {
        const double g0 = g[(size_t)start - 1], g1 = g[(size_t)end - 1], target = g0 + (g1 - g0) * (1.0 - std::exp(-1.0));
        for (int i = start; i < end; ++i)
            if ((g1 < g0 && g[(size_t)i] <= target) || (g1 > g0 && g[(size_t)i] >= target)) return 1000.0 * (i - start) / fs;
        return -1.0;
    };
    const double att = tau(up, down), rel = tau(down, n);
    check(att > 1.3 && att < 2.6, "compander attack ~1.8 ms", "tau %.2f ms", att);
    check(rel > 40.0 && rel < 62.0, "compander release ~50 ms", "tau %.1f ms", rel);
}

// Band switching moves the band edges; Off removes the band's dynamics.
void testBands()
{
    const double fs = 48000.0;
    using console_detail::response;
    bool ok = true;
    std::string line;
    const double lp[3] = { 80, 160, 380 }, hp[3][2] = { { 9000, 3000 }, { 4500, 1500 }, { 2250, 750 } };
    for (int k = 0; k < 4; ++k)
    {
        Console c;
        ConsoleSettings s;
        s.enabled = true; s.lpBand = k; s.hpBand = k;
        prepared(c, fs, s);
        const int kk = k == 3 ? 0 : k;
        const double m0 = db(std::abs(response(c.bandFilter(0), hp[kk][0], fs)));
        const double m1 = db(std::abs(response(c.bandFilter(1), hp[kk][1], fs)));
        const double m2 = db(std::abs(response(c.bandFilter(2), lp[kk], fs)));
        ok &= std::fabs(m0 + 3.0103) < 0.01 && std::fabs(m1 + 3.0103) < 0.01 && std::fabs(m2 + 3.0103) < 0.01;
        const double w = k == 3 ? 0.0 : 1.0;
        ok &= c.bandWeight(0) == w && c.bandWeight(1) == w && c.bandWeight(2) == w && c.bandWeight(3) == 1.0;
    }
    check(ok, "band edges -3 dB at 80/160/380, 9k/3k..", "Off: weight 0, state-0 filters");
    // Off removes the band: at a low level the 12 kHz boost of the HF bands goes away, and the
    // LP band's 50 Hz boost likewise.
    ConsoleSettings s = neutral();
    s.blend = 100.0f;
    const double hfOn = sineGain(s, -60.0, fs, 12000.0), lfOn = sineGain(s, -60.0, fs, 50.0);
    s.hpBand = 3; s.lpBand = 3;
    const double hfOff = sineGain(s, -60.0, fs, 12000.0), lfOff = sineGain(s, -60.0, fs, 50.0);
    check(hfOn - hfOff > 3.0 && lfOn - lfOff > 1.0, "band Off removes its dynamics (-60 dBFS)",
          "12k %+.1f -> %+.1f dB, 50 Hz %+.1f -> %+.1f dB", hfOn, hfOff, lfOn, lfOff);
}

// Harmonic amplitudes (relative to the fundamental) of a 1 kHz sine through the module at 48 kHz.
struct Harm { double level, h[10]; };
Harm harmonics(ConsoleSettings s, double levelDb, double f = 1000.0, double fs = 48000.0)
{
    Console c;
    prepared(c, fs, s);
    const int n = (int)(1.2 * fs);
    std::vector<float> l = sine(fs, f, fromDb(levelDb), n), r = l;
    const std::vector<float> in = l;
    run(c, l, r);
    const int from = (int)(0.6 * fs), len = (int)(0.5 * fs);
    Harm h;
    const double a1 = tone(l, from, len, f, fs);
    h.level = db(a1 / tone(in, from, len, f, fs));
    for (int k = 2; k < 10; ++k) h.h[k] = db(tone(l, from, len, k * f, fs) / a1);
    h.h[0] = h.h[1] = 0.0;
    return h;
}
double thd(const Harm& h)
{
    double s = 0.0;
    for (int k = 2; k < 10; ++k) s += std::pow(10.0, h.h[k] / 10.0);
    return 10.0 * std::log10(s);
}

// Model A level tracking over the Gain range (compander and EQs neutral).
void testLevelTracking()
{
    ConsoleSettings s = neutral();
    s.satType = 0;
    std::string line;
    double lo = 1e9, hi = -1e9, prevThd = -1e9;
    bool rising = true;
    for (int g = 0; g <= 100; g += 25)
    {
        s.drive = (float)g;
        const Harm h = harmonics(s, -18.0);
        const double t = thd(h);
        rising &= t > prevThd;
        prevThd = t;
        lo = std::min(lo, h.level); hi = std::max(hi, h.level);
        char b[48]; std::snprintf(b, sizeof b, " %d:%+.1f/%.0f", g, h.level, t); line += b;
    }
    const console_detail::SatLaw l50 = console_detail::satLaw(0, 50.0);
    check(hi - lo < 6.0 && rising, "model A level ~constant, THD rises", "Gain:level dB/THD dB%s", line.c_str());
    check(l50.inDb == 5.5 && l50.outDb == -4.0, "model A Gain 50 = +5.5 dB in, -4 dB out", "");
    s.satType = 1;
    line.clear(); lo = 1e9; hi = -1e9; prevThd = -1e9; rising = true;
    for (int g = 0; g <= 100; g += 25)
    {
        s.drive = (float)g;
        const Harm h = harmonics(s, -18.0);
        const double t = thd(h);
        rising &= t > prevThd;
        prevThd = t;
        lo = std::min(lo, h.level); hi = std::max(hi, h.level);
        char b[48]; std::snprintf(b, sizeof b, " %d:%+.1f/%.0f", g, h.level, t); line += b;
    }
    check(hi - lo < 3.0 && rising, "model B level ~constant, THD rises", "%s", line.c_str());
}

// Harmonic signatures.
void testSignature()
{
    ConsoleSettings s = neutral();
    s.satType = 0;
    s.drive = 100.0f;
    const Harm a = harmonics(s, -18.0);
    s.drive = 50.0f;
    const Harm a50 = harmonics(s, -18.0);
    auto tail = [](const Harm& h) { double e = 0; for (int k = 6; k < 10; ++k) e += std::pow(10.0, h.h[k] / 10.0); return 10 * std::log10(e); };
    const bool oddDom = a.h[3] > a.h[2] && a.h[3] > a.h[4] && a.h[5] > a.h[4] && a.h[5] > a.h[6]
                     && a50.h[3] > a50.h[2] && a50.h[5] > a50.h[4];
    check(oddDom && tail(a) - tail(a50) > 10.0, "model A: 3rd + 5th dominant, tail rises",
          "G100 H2..H7 %.0f %.0f %.0f %.0f %.0f %.0f dB; H6-9 %.0f -> %.0f dB (G50 -> G100)",
          a.h[2], a.h[3], a.h[4], a.h[5], a.h[6], a.h[7], tail(a50), tail(a));
    s.satType = 1;
    s.drive = 75.0f;
    const Harm bq = harmonics(s, -30.0), bl = harmonics(s, -6.0);
    const bool mixed = bl.h[2] > bl.h[3] - 20.0 && bl.h[2] > -80.0 && bl.h[3] > -80.0;
    check(mixed && bl.h[2] - bq.h[2] > 6.0, "model B: even + odd, asymmetry grows",
          "-6 dBFS H2 %.0f H3 %.0f dB; H2 %.0f -> %.0f dB from -30 to -6 dBFS", bl.h[2], bl.h[3], bq.h[2], bl.h[2]);
}

// Aliasing at 44.1 kHz, 15 kHz sine, Gain 100. The fundamental sits on an FFT bin
// (k = 11146 of 32768), so every harmonic and alias does too: rectangular window, no leakage.
// Two kinds of alias land in the audio band:
//   * decimator folds: harmonics that fall between 0.592 fs and fs in the 2x domain (2nd, 3rd,
//     4th, 8th.. of 15 kHz) fold back unless the decimator removes them; interpolator images
//     likewise. These are what the oversampling filter controls.
//   * 2x-domain folds: harmonics above 2 fs (5th, 6th, 7th, 11th..) fold inside the 2x domain
//     before any filter sees them; only a higher oversampling factor or a smoother curve helps.
// The FIR part is measured where the model's harmonics fall off fast enough that the 2x-domain
// folds of very high orders do not land on the same bins (model B at -18 dBFS; model A below its
// rails, -30 dBFS). Both totals at -18 dBFS are reported.
struct AliasResult { double fir, inherent, total; };
AliasResult aliasing(int model, double levelDb)
{
    const double fs = 44100.0;
    const int N = 32768, kf = 11146;
    const double f = kf * fs / N;
    ConsoleSettings s = neutral();
    s.satType = model;
    s.drive = 100.0f;
    Console c;
    prepared(c, fs, s);
    const int n = N + (int)(0.5 * fs);
    std::vector<float> l = sine(fs, f, fromDb(levelDb), n), r = l;
    run(c, l, r);
    std::vector<std::complex<double>> X((size_t)N);
    for (int i = 0; i < N; ++i) X[(size_t)i] = l[(size_t)(n - N + i)];
    fft(X);
    auto mag = [&](int bin) { return std::abs(X[(size_t)bin]); };
    const double a1 = mag(kf);
    std::set<int> firBins, inBins;
    for (int h = 2; h <= 60; ++h)
    {
        int b2 = (int)(((long long)h * kf) % (2 * N));      // bin in the 2x domain (2N bins)
        if (b2 > N) b2 = 2 * N - b2;                         // fold at the 2x Nyquist
        if (b2 <= N / 2) inBins.insert(b2);                  // below fs / 2: a 2x-domain fold
        else firBins.insert(N - b2);                         // decimator fold
    }
    // interpolator image of the input (fs - f) and its products with the signal
    for (int h = 1; h <= 4; ++h) { const int b = (N - kf) * h % N; firBins.insert(b > N / 2 ? N - b : b); }
    AliasResult res { -300.0, -300.0, -300.0 };
    for (int b : firBins) if (!inBins.count(b) && b != kf && b > 0) res.fir = std::max(res.fir, db(mag(b) / a1));
    for (int b : inBins) if (b != kf && b > 0) res.inherent = std::max(res.inherent, db(mag(b) / a1));
    for (int b = 1; b <= N / 2; ++b) if (b != kf) res.total = std::max(res.total, db(mag(b) / a1));
    return res;
}

void testAliasing()
{
    // the filter itself: stopband from 0.592 fs, passband to 0.408 fs (fs = the base rate)
    double stop = 0.0, ripple = 0.0;
    for (int i = 0; i <= 2000; ++i)
    {
        const double fb = 0.5 * i / 2000.0;                 // base-rate frequency / fs, 0..0.5
        for (double fx : { fb, 1.0 - fb })                   // 2x-domain frequency / fs
        {
            double h = 0.5;
            for (int k = 0; k <= console_detail::kHbK; ++k) h += console_detail::kHb[k] * std::cos((2 * k + 1) * kPi * fx);
            if (fx >= 0.592) stop = std::max(stop, std::fabs(h));
            if (fx <= 0.408) ripple = std::max(ripple, std::fabs(h - 1.0));
        }
    }
    check(db(stop) <= -90.0 && db(1.0 + ripple) < 0.001, "half-band: >= 90 dB stop, flat pass",
          "stop %.1f dB from 0.592 fs, ripple %.4f dB to 0.408 fs, 59 taps", db(stop), db(1.0 + ripple));
    const AliasResult b = aliasing(1, -18.0), a = aliasing(0, -30.0);
    const AliasResult a18 = aliasing(0, -18.0);
    check(b.fir < -80.0 && a.fir < -80.0, "aliasing from the FIR < -80 dB",
          "B -18 dBFS %.1f dB, A -30 dBFS %.1f dB", b.fir, a.fir);
    std::printf("      2x-domain folds (no FIR can remove them) at -18 dBFS: model A %.1f dB, model B %.1f dB;"
                " model A at -30 dBFS %.1f dB\n", a18.total, b.total, a.inherent);
}

// Mid mode passes a pure Side signal unchanged; Side mode passes a mono signal.
void testMidSide()
{
    const double fs = 48000.0;
    Lcg rng;
    for (int mode = 1; mode <= 2; ++mode)
    {
        ConsoleSettings s;
        s.enabled = true;
        s.stereoMode = mode;
        s.msGainDb = 6.0f;
        Console c;
        prepared(c, fs, s);
        const int n = (int)(0.5 * fs), L = c.latency();
        std::vector<float> l((size_t)n), r((size_t)n);
        for (int i = 0; i < n; ++i)
        {
            const float v = (float)(0.5 * rng.next());
            l[(size_t)i] = v;
            r[(size_t)i] = mode == 1 ? -v : v;
        }
        const std::vector<float> il = l, ir = r;
        run(c, l, r);
        double err = 0.0;
        for (int i = L; i < n; ++i)
            err = std::max({ err, std::fabs((double)l[(size_t)i] - il[(size_t)(i - L)]), std::fabs((double)r[(size_t)i] - ir[(size_t)(i - L)]) });
        check(db(err / 0.5) < -120.0, mode == 1 ? "Mid mode: pure Side unchanged" : "Side mode: mono unchanged",
              "error %.1f dB", db(err / 0.5));
    }
}

// =========================================================================================
// Levels at the defaults: switching the module on must not jump; no DC.
void testDefaults()
{
    const double fs = 44100.0;
    ConsoleSettings s;
    s.enabled = true;
    const double gSine = sineGain(s, -18.0, fs, 1000.0);
    // pink noise (Paul Kellet's refined filter) at -20 dBFS rms, R partly correlated
    Console c;
    prepared(c, fs, s);
    const int n = (int)(3.0 * fs);
    std::vector<float> l((size_t)n), r((size_t)n);
    Lcg rng;
    double pf[7] = {};
    for (int i = 0; i < n; ++i)
    {
        const double w = rng.next();
        pf[0] = 0.99886 * pf[0] + w * 0.0555179; pf[1] = 0.99332 * pf[1] + w * 0.0750759;
        pf[2] = 0.96900 * pf[2] + w * 0.1538520; pf[3] = 0.86650 * pf[3] + w * 0.3104856;
        pf[4] = 0.55000 * pf[4] + w * 0.5329522; pf[5] = -0.7616 * pf[5] - w * 0.0168980;
        const double v = pf[0] + pf[1] + pf[2] + pf[3] + pf[4] + pf[5] + pf[6] + w * 0.5362;
        pf[6] = w * 0.115926;
        l[(size_t)i] = (float)v; r[(size_t)i] = (float)(0.8 * v + 0.2 * rng.next());
    }
    const double scale = fromDb(-20.0) / rms(l, 0, n);
    for (int i = 0; i < n; ++i) { l[(size_t)i] *= (float)scale; r[(size_t)i] *= (float)scale; }
    const double inRms = rms(l, (int)fs, n);
    double inMean = 0.0;
    for (int i = (int)fs; i < n; ++i) inMean += l[(size_t)i];
    run(c, l, r);
    const double gNoise = db(rms(l, (int)fs, n) / inRms);
    check(std::fabs(gSine) < 3.0 && std::fabs(gNoise) < 3.0, "defaults: no level jump when switched on",
          "-18 dBFS 1 kHz %+.2f dB, pink noise -20 dBFS %+.2f dB", gSine, gNoise);
    // DC: a sine that is exactly symmetric must come out with no offset
    Console d;
    s.drive = 100.0f;
    prepared(d, fs, s);
    std::vector<float> a = sine(fs, 100.0, fromDb(-6.0), (int)(3 * fs)), b = a;
    run(d, a, b);
    double mean = 0.0;
    for (int i = (int)(2 * fs); i < (int)(3 * fs); ++i) mean += a[(size_t)i];
    mean /= fs;
    s.satType = 1;
    Console e;
    prepared(e, fs, s);
    std::vector<float> a2 = sine(fs, 100.0, fromDb(-6.0), (int)(3 * fs)), b2 = a2;
    run(e, a2, b2);
    double mean2 = 0.0;
    for (int i = (int)(2 * fs); i < (int)(3 * fs); ++i) mean2 += a2[(size_t)i];
    mean2 /= fs;
    check(std::fabs(mean) < 1e-4 && std::fabs(mean2) < 1e-4, "no DC (models A / B at Gain 100, -6 dBFS)",
          "mean %.1e / %.1e", mean, mean2);
    (void)inMean;
}

// =========================================================================================
double cpu(ConsoleSettings s, bool automate = false)
{
    const double fs = 44100.0;
    s.enabled = true;
    Console c;
    prepared(c, fs, s);
    std::vector<float> l(256), r(256);
    Lcg rng;
    double best = 1e9;
    int flip = 0;
    mpc::ScopedDenormalsOff ftz;
    for (int rep = 0; rep < 7; ++rep)
    {
        double t = 0.0;
        const int blocks = 400;
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < 256; ++i) { l[(size_t)i] = (float)(0.3 * rng.next()); r[(size_t)i] = (float)(0.25 * rng.next()); }
            if (automate)
            {
                // every block: EQ, ratio, drive and bands move; the model flips every 20 ms
                s.preBellHz = (float)(200 + 100 * rng.next()); s.postLowDb = (float)(3 * rng.next());
                s.ratio = (float)(2.5 + rng.next()); s.drive = (float)(60 + 30 * rng.next());
                if (++flip % 4 == 0) s.satType = 1 - s.satType;
                c.setSettings(s);
            }
            const auto t0 = std::chrono::steady_clock::now();
            c.process(l.data(), r.data(), 256);
            t += std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
        }
        best = std::min(best, t / (blocks * 256.0));
    }
    return best;
}

void testCpu()
{
    ConsoleSettings d;
    const double def = cpu(d);
    ConsoleSettings a;
    a.preLowDb = 3; a.preHighDb = -2; a.preBellDb = 4; a.postLowDb = 1; a.postHighDb = 2; a.postBellDb = -3;
    a.mix = 70; a.drive = 100; a.inputDb = 12;
    const double wA = cpu(a);
    ConsoleSettings b = a;
    b.satType = 1;
    const double wB = cpu(b);
    ConsoleSettings ms = a;
    ms.stereoMode = 2;
    const double wMs = cpu(ms);
    const double autom = cpu(a, true);
    ConsoleSettings off;
    off.satType = 2;
    const double satOff = cpu(off);
    const double worst = std::max({ wA, wB, wMs });
    std::printf("      CPU ns / stereo frame (44.1 kHz, Apple M4 -O2): defaults %.1f | sat Off %.1f | all on A %.1f"
                " | all on B %.1f | Side mode %.1f | automation + A<->B crossfades %.1f\n",
                def, satOff, wA, wB, wMs, autom);
    check(cpuBudget(def <= 150.0), "CPU at defaults <= 150 ns / stereo frame", "%.1f ns", def);
    check(cpuBudget(worst <= 150.0), "CPU worst steady case <= 150 ns", "%.1f ns (model A, all EQ bands, Gain 100)", worst);
}

} // namespace

int main()
{
    std::printf("CONSOLE module acceptance test\n");
    testBinding();
    testLatencyAndOff();
    testNeutral();
    testCompanderCurve();
    testCompanderTiming();
    testBands();
    testLevelTracking();
    testSignature();
    testAliasing();
    testMidSide();
    testSwitching();
    testRobustness();
    testDefaults();
    testCpu();
    std::printf("Result: %s (%d of %d checks passed)\n", gFails == 0 ? "PASS" : "FAIL", gChecks - gFails, gChecks);
    return gFails == 0 ? 0 : 1;
}

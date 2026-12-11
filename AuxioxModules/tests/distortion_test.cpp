// distortion_test.cpp - acceptance test of the DISTORT module (dsp/distortion.h, params/distortion_params.h).
//
// SPDX-License-Identifier: MIT
//
// Build and run from the SDK root:
//   c++ -std=c++17 -O2 -Wall -Wextra -Iframework plugins/AuxioxModules/tests/distortion_test.cpp \
//       -o /tmp/distortion_test && /tmp/distortion_test
//
//   A  binding: ids, names, defaults, settings() mapping, value text
//   B  latency and power: constant latency, off = delayed input (bit-exact), measured delay, unity,
//      click-free switching (power, HQ, character, stereo mode, EQ, listen), start ramp, clean restart
//   C  shaper statics (the character curves), wet gain, dynamics Down / Up / Rider,
//      Temperature 100, oscillator, HQ aliasing and filters
//   D  links, Randomize, stereo / M/S, levels at defaults, DC, silence, sample rates, robustness, CPU
//
// Prints one PASS / FAIL line per check and a final Result line. Exit code 0 = all pass.

#include "../params/distortion_params.h"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include "cpu_budget.h"

using namespace auxiox;
namespace dp = auxiox::distortion_params;
namespace dd = auxiox::dist_detail;

namespace {

int g_fail = 0, g_pass = 0;

std::string fmt(const char* f, ...)
{
    char b[512];
    va_list a; va_start(a, f); std::vsnprintf(b, sizeof b, f, a); va_end(a);
    return b;
}
void check(bool ok, const char* what, const std::string& detail = "")
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail.empty() ? "" : "  ", detail.c_str());
    if (ok) ++g_pass; else ++g_fail;
}
double toDb(double g) { return 20.0 * std::log10(g > 1e-30 ? g : 1e-30); }
double dbg(double db) { return std::pow(10.0, db / 20.0); }
constexpr double kPi = 3.14159265358979323846;

using Buf = std::vector<float>;

struct Rng
{
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed) {}
    uint32_t u() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    double uni() { return (double)u() / 4294967296.0; }            // 0..1
    double bi() { return 2.0 * uni() - 1.0; }                       // -1..1
    int range(int lo, int hi) { return lo + (int)(u() % (uint32_t)(hi - lo + 1)); }
};

Buf sine(double f, double amp, size_t n, double fs, double ph = 0.0)
{
    Buf b(n);
    for (size_t i = 0; i < n; ++i) b[i] = (float)(amp * std::sin(2.0 * kPi * f * (double)i / fs + ph));
    return b;
}
Buf noise(size_t n, double amp, uint32_t seed)
{
    Rng r(seed); Buf b(n);
    for (auto& v : b) v = (float)(amp * r.bi());
    return b;
}
// Pink-ish noise (Paul Kellet's economy filter), scaled to an RMS in dBFS.
Buf pink(size_t n, double rmsDb, uint32_t seed)
{
    Rng r(seed); Buf b(n);
    double b0 = 0, b1 = 0, b2 = 0, acc = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double w = r.bi();
        b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
        b[i] = (float)(b0 + b1 + b2 + w * 0.1848);
        acc += (double)b[i] * b[i];
    }
    const double g = dbg(rmsDb) / std::sqrt(acc / (double)n);
    for (auto& v : b) v = (float)(v * g);
    return b;
}
double rms(const Buf& b, size_t a, size_t e)
{
    double s = 0; for (size_t i = a; i < e; ++i) s += (double)b[i] * b[i];
    return std::sqrt(s / (double)(e - a));
}
double peakAbs(const Buf& b, size_t a, size_t e) { double m = 0; for (size_t i = a; i < e; ++i) m = std::max(m, (double)std::fabs(b[i])); return m; }
double maxStep(const Buf& b, size_t a, size_t e)
{
    double m = 0; for (size_t i = a + 1; i < e; ++i) m = std::max(m, (double)std::fabs(b[i] - b[i - 1])); return m;
}
// Amplitude of the component at f (single-bin DFT over [a, e), Hann window).
double amplitudeAt(const Buf& b, size_t a, size_t e, double f, double fs)
{
    double re = 0, im = 0, wsum = 0;
    const size_t n = e - a;
    for (size_t i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * (double)i / (double)(n - 1));
        const double ph = 2.0 * kPi * f * (double)(a + i) / fs;
        re += w * b[a + i] * std::cos(ph); im += w * b[a + i] * std::sin(ph); wsum += w;
    }
    return 2.0 * std::sqrt(re * re + im * im) / wsum;
}

void fft(std::vector<double>& re, std::vector<double>& im)
{
    const size_t n = re.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * kPi / (double)len;
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const double c = std::cos(ang * (double)k), s = std::sin(ang * (double)k);
                const double xr = re[i + k + len / 2] * c - im[i + k + len / 2] * s;
                const double xi = re[i + k + len / 2] * s + im[i + k + len / 2] * c;
                re[i + k + len / 2] = re[i + k] - xr; im[i + k + len / 2] = im[i + k] - xi;
                re[i + k] += xr; im[i + k] += xi;
            }
    }
}

// Module rig, driven like the MPC drives it: in place, fixed or random block sizes, FTZ on.
struct Rig
{
    CharacterDistortion d;
    DistortionSettings s;
    double fs;
    Rig(double sampleRate, const DistortionSettings& st) : s(st), fs(sampleRate)
    {
        d.setSettings(s);
        d.prepare(fs, 512);
        d.reset();
    }
    void set(const DistortionSettings& n) { s = n; d.setSettings(s); }
    void block(float* l, float* r, int n) { mpc::ScopedDenormalsOff ftz; d.process(l, r, n); }
    void run(Buf& L, Buf& R, int bs = 256)
    {
        for (size_t p = 0; p < L.size(); p += (size_t)bs)
        {
            const int n = (int)std::min((size_t)bs, L.size() - p);
            block(L.data() + p, R.data() + p, n);
        }
    }
};

DistortionSettings on()
{
    DistortionSettings s; s.enabled = true; return s;
}

// Renders a stereo signal (same on both sides unless R is given); returns L.
Buf render(double fs, const DistortionSettings& st, const Buf& in, const Buf* inR = nullptr, Buf* outR = nullptr, int bs = 256)
{
    Rig r(fs, st);
    Buf L = in, R = inR ? *inR : in;
    r.run(L, R, bs);
    if (outR) *outR = R;
    return L;
}

// ---- independent references (written out here, not the module's code) --------------------------
struct RefBq { double b0, b1, b2, a1, a2; };
RefBq rbj(int type, double f, double q, double db, double fs)
{
    // RBJ Audio-EQ-Cookbook. type: 0 bell, 1 low shelf S=1, 2 high shelf S=1, 6/7 low/high shelf with Q.
    const double A = std::pow(10.0, db / 40.0), w0 = 2.0 * kPi * f / fs, c = std::cos(w0), s = std::sin(w0);
    if (type == 1 || type == 2) q = 1.0 / std::sqrt(2.0);
    const double al = s / (2.0 * q), sa = 2.0 * std::sqrt(A) * al;
    double b0, b1, b2, a0, a1, a2;
    if (type == 0) { b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; }
    else if (type == 1 || type == 6)
    {
        b0 = A * ((A + 1) - (A - 1) * c + sa); b1 = 2 * A * ((A - 1) - (A + 1) * c); b2 = A * ((A + 1) - (A - 1) * c - sa);
        a0 = (A + 1) + (A - 1) * c + sa; a1 = -2 * ((A - 1) + (A + 1) * c); a2 = (A + 1) + (A - 1) * c - sa;
    }
    else
    {
        b0 = A * ((A + 1) + (A - 1) * c + sa); b1 = -2 * A * ((A - 1) + (A + 1) * c); b2 = A * ((A + 1) + (A - 1) * c - sa);
        a0 = (A + 1) - (A - 1) * c + sa; a1 = 2 * ((A - 1) - (A + 1) * c); a2 = (A + 1) - (A - 1) * c - sa;
    }
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}
double magDb(const RefBq& c, double f, double fs)
{
    const double w = 2.0 * kPi * f / fs;
    const double nr = c.b0 + c.b1 * std::cos(w) + c.b2 * std::cos(2 * w), ni = -c.b1 * std::sin(w) - c.b2 * std::sin(2 * w);
    const double dr = 1.0 + c.a1 * std::cos(w) + c.a2 * std::cos(2 * w), di = -c.a1 * std::sin(w) - c.a2 * std::sin(2 * w);
    return 10.0 * std::log10((nr * nr + ni * ni) / (dr * dr + di * di));
}

// A character's transfer curve, rebuilt from its own row table: X' = Xt dB(Xg), Y' = Yt dB(Yg), edge
// points, density on the NP subset, polarity.
struct RefCurve { std::vector<double> x, y; };
RefCurve refCurve(int ch, double density, uint32_t seed)
{
    struct Row { int curve; double P, xg, yg; bool edge; double xe; int np; };
    static const Row rows[10] = {
        { 0, -1, 0, 0, true, 1, 10 }, { 1, -1, -7.8, 0, false, 1, 6 }, { 2, 1, 0, 0, true, 1, 21 },
        { 3, -1, 0, 3.1, true, 0.82, 95 }, { 4, -1, 0, 0, true, 1, 15 }, { 5, 1, 0, 0, true, 0.82, 25 },
        { 6, 1, -37.3, 0, true, 1, 7 }, { 7, 1, 1.4, 0, true, 1, 1000 }, { 8, 1, 5.5, 0, true, 1, 1000 },
        { 9, -1, 48, 5, false, 1, 1000 } };
    const Row& r = rows[ch];
    auto C = [](int k, double A) { return -A * std::cos(kPi * (k + 1) / 96.0); };
    std::vector<double> xt, yt;
    const float* Y = nullptr;
    switch (r.curve)
    {
        case 0: case 1: case 2: case 8:
        {
            const double A[] = { 0.1, 0.19912, 0.14454, 0, 0, 0, 0, 0, 0.098855 };
            for (int k = 0; k <= 94; ++k) xt.push_back(C(k, A[r.curve]));
            xt.push_back(C(94, A[r.curve])); xt.push_back(A[r.curve]);
            Y = r.curve == 0 ? dd::kT0Y : r.curve == 1 ? dd::kT1Y : r.curve == 2 ? dd::kT2Y : dd::kT8Y;
            break;
        }
        case 3: case 4:
        {
            const double A = r.curve == 3 ? 0.1 : 0.084472;
            xt = { -A, C(0, A), C(0, A), C(1, A), C(1, A) };
            for (int k = 2; k <= 93; ++k) xt.push_back(C(k, A));
            Y = r.curve == 3 ? dd::kT3Y : dd::kT4Y;
            break;
        }
        case 5:
        {
            const double A = 0.12046;
            xt = { -A, C(0, A), C(0, A) };
            for (int k = 1; k <= 94; ++k) xt.push_back(C(k, A));
            Y = dd::kT5Y;
            break;
        }
        case 6:
            for (int i = 0; i <= 20; ++i) { xt.push_back(-1.0 + 0.1 * i); yt.push_back(i < 9 ? -0.12 : i == 9 ? -0.1 : i == 10 ? 0 : i == 11 ? 0.1 : 0.12); }
            break;
        case 7:
            for (int i = 0; i < 97; ++i) xt.push_back(dd::kT7X[i]);
            Y = dd::kT7Y;
            break;
        default:
        {
            const double lv[11] = { 0.0072, 0.0065, 0.0059, 0.0052, 0.0046, 0.0039, 0.0033, 0.0026, 0.0020, 0.0013, 0.0007 };
            for (int i = 0; i < 3; ++i) xt.push_back(-0.0078);
            for (double v : lv) for (int k = 0; k < 4; ++k) xt.push_back(-v);
            for (int k = 0; k < 4; ++k) xt.push_back(0.0);
            for (int i = 10; i >= 0; --i) for (int k = 0; k < 4; ++k) xt.push_back(lv[i]);
            Y = dd::kT9Y;
            break;
        }
    }
    if (Y) for (size_t i = 0; i < xt.size(); ++i) yt.push_back(Y[i]);
    RefCurve c;
    if (r.edge) { c.x.push_back(-1); c.y.push_back(-1); }
    for (size_t i = 0; i < xt.size(); ++i) { c.x.push_back(xt[i] * dbg(r.xg)); c.y.push_back(yt[i] * dbg(r.yg)); }
    if (r.edge) { c.x.push_back(r.xe); c.y.push_back(1); }
    const int n = (int)c.x.size();
    // density: LCG s = s * 0x9E3779 + 1, rho = signed s / 2^31, one per point
    uint32_t s = seed;
    for (int k = 0; k < n; ++k)
    {
        s = s * 0x9E3779u + 1u;
        const double rho = (double)(int32_t)s / 2147483648.0;
        bool use = r.np >= n;
        if (!use)
        {
            const int step = n / std::max(1, std::min(r.np - 4, n)) + 2;
            use = k == 0 || k == 1 || k == n - 2 || k == n - 1 || k % step == 0;
        }
        if (use) c.y[k] += rho * density / 100.0;
    }
    for (double& v : c.y) v *= r.P;
    return c;
}
double refEval(const RefCurve& c, double x)
{
    const int n = (int)c.x.size();
    if (x < c.x[0]) return c.y[0];
    if (x >= c.x[n - 1]) return c.y[n - 1];
    int j = 0;
    for (int k = 0; k < n - 1; ++k) if (c.x[k] <= x) j = k;
    return c.y[j] + (x - c.x[j]) * (c.y[j + 1] - c.y[j]) / (c.x[j + 1] - c.x[j]);
}

// Settings comparison: number of members that differ.
int diffCount(const DistortionSettings& a, const DistortionSettings& b)
{
    int n = 0;
    auto F = [&](float x, float y) { if (std::fabs(x - y) > 1e-4f * (1.0f + std::fabs(y))) ++n; };
    auto I = [&](long x, long y) { if (x != y) ++n; };
    F(a.input, b.input); F(a.output, b.output); F(a.mix, b.mix); F(a.drive, b.drive); I(a.character, b.character);
    F(a.density, b.density); I(a.randomize, b.randomize); I(a.driveDensityLink, b.driveDensityLink); I(a.hq, b.hq);
    F(a.temperature, b.temperature); F(a.dynBlend, b.dynBlend); F(a.dynThreshold, b.dynThreshold);
    I(a.dynDirection, b.dynDirection); I(a.dynMode, b.dynMode); F(a.fbLevel, b.fbLevel); F(a.fbBlend, b.fbBlend);
    I(a.fbMode, b.fbMode); F(a.fbLowHz, b.fbLowHz); F(a.fbHighHz, b.fbHighHz); I(a.fbLowNote, b.fbLowNote);
    I(a.fbHighNote, b.fbHighNote); I(a.fbLowOct, b.fbLowOct); I(a.fbHighOct, b.fbHighOct); I(a.fbLink, b.fbLink);
    F(a.fbSpeed, b.fbSpeed); I(a.fbType, b.fbType); F(a.scHP, b.scHP); F(a.scLP, b.scLP); I(a.scListen, b.scListen);
    I(a.fbSync, b.fbSync); I(a.eqOn, b.eqOn); F(a.eqLowGain, b.eqLowGain); F(a.eqLowHz, b.eqLowHz); F(a.eqLowQ, b.eqLowQ);
    F(a.eqMidGain, b.eqMidGain); F(a.eqMidHz, b.eqMidHz); F(a.eqMidQ, b.eqMidQ); F(a.eqHighGain, b.eqHighGain);
    F(a.eqHighHz, b.eqHighHz); F(a.eqHighQ, b.eqHighQ); I(a.stereoMode, b.stereoMode); F(a.msGain, b.msGain);
    I(a.enabled, b.enabled);
    return n;
}

struct TestPlug : mpc::Plugin
{
    dp::Map map;
    static mpc::PluginInfo info() { mpc::PluginInfo i; i.name = "Test"; i.vendor = "Test"; return i; }
    TestPlug() : mpc::Plugin(info()) { dp::declare(*this, map); }
    void process(mpc::ProcessContext&) override {}
};

// ======================================================================================
void partA()
{
    std::printf("\n-- A  binding --\n");
    TestPlug p;
    std::set<std::string> ids, names;
    bool idOk = true, nameLen = true, prefix = true, choiceLen = true;
    std::string longest, bad;
    for (int f = 0; f < dp::kNumFields; ++f)
    {
        const mpc::Param q = dp::param(f);
        if (!ids.insert(q.id).second) { idOk = false; bad += " dup-id:" + q.id; }
        if (!names.insert(q.name).second) { idOk = false; bad += " dup-name:" + q.name; }
        if (q.name.size() > 12) { nameLen = false; bad += " long:" + q.name; }
        if (f == dp::kOn ? q.id != "dist_on" : q.id.rfind("ds_", 0) != 0) prefix = false;
        for (const auto& c : q.choices) if (c.size() > 8) { choiceLen = false; bad += " choice:" + c; }
    }
    check(idOk && (int)ids.size() == dp::kNumFields, "binding: ids and names unique", fmt("%d fields%s", dp::kNumFields, bad.c_str()));
    check(nameLen, "binding: every name <= 12 characters");
    check(prefix && dp::param(dp::kOn).name == "Dist On", "binding: ids use ds_, power switch dist_on / \"Dist On\" is the last user field",
          fmt("kOn = %d of %d", dp::kOn, dp::kNumFields));
    check(choiceLen, "binding: choice labels <= 8 characters");
    static const char* taken[] = { "Echo Mix", "Echo Input", "Echo Output", "Slap Time", "Slap Sync", "Slap Div", "Tape Speed",
        "Slap Fbk", "Slap HP", "Slap Damp", "Slap Level", "Slap Mod", "Slap>Plate", "Slap>Out", "Send Plate", "Send Out",
        "Slap Mute", "Slap Solo", "Pre-Delay", "Plate RT", "RT Low", "RT High", "Plate HP", "Plate Damp", "Plate Level",
        "Plate Mod", "Plate Mute", "Plate Solo", "Echo", "Echo Time", "Filter", "Resonance", "Filter On", "Filter Hz",
        "Amount", "Mix", "Input", "Output", "Width" };
    bool clash = false;
    for (const char* t : taken) if (names.count(t)) { clash = true; bad += std::string(" clash:") + t; }
    for (const auto& n : names)
        for (const char* pre : { "Vinyl", "Tape", "Console", "Cons", "Enh" }) if (n.rfind(pre, 0) == 0) clash = true;
    check(!clash, "binding: no name taken by another module or using another module's prefix");

    const DistortionSettings def = dp::settings(p, p.map), ref;
    check(diffCount(def, ref) == 0, "binding: parameter defaults = Settings defaults",
          fmt("%d differ", diffCount(def, ref)));
    bool maps = true; std::string unm;
    for (int f = 0; f < dp::kNumFields; ++f)
    {
        const int idx = p.map.index[f];
        const float n0 = p.getNormalised(idx);
        p.setNormalised(idx, n0 < 0.5f ? 1.0f : 0.0f);
        const int dc = diffCount(dp::settings(p, p.map), ref);
        p.setNormalised(idx, n0);
        if (dc != 1) { maps = false; unm += " " + dp::param(f).id; }
    }
    check(maps, "binding: settings() maps every field to exactly one Settings member", unm);
    bool txt = true;
    for (int f = 0; f < dp::kNumFields; ++f)
    {
        const mpc::Param q = dp::param(f);
        std::string out;
        const bool has = dp::format(f, q.def, out);
        const bool expect = q.kind == mpc::Param::Kind::Float || q.kind == mpc::Param::Kind::Int;
        if (has != expect || (has && out.empty())) { txt = false; unm += " fmt:" + q.id; }
    }
    std::string ex;
    dp::format(dp::kDrive, 6.0f, ex); std::string ex2; dp::format(dp::kFbLowHz, 65.41f, ex2);
    std::string ex3; dp::format(dp::kEqLowQ, 2.5f, ex3);
    check(txt, "binding: format() gives text for numeric fields, default text for choices / switches",
          fmt("e.g. %s, %s, %s", ex.c_str(), ex2.c_str(), ex3.c_str()));
    const mpc::Param sp = dp::param(dp::kFbSpeed), dr = dp::param(dp::kDrive), lo = dp::param(dp::kEqLowHz);
    check(dr.min == -24.0f && dr.max == 16.0f && sp.logarithmic && sp.min == 0.1f && sp.max == 100.0f && lo.logarithmic
          && dp::param(dp::kCharacter).choices.size() == 10 && dp::param(dp::kFbLowNote).choices.size() == 12,
          "binding: ranges and tapers (Drive -24..16, Speed 0.1..100 log, EQ Hz log, 10 characters, C..B)");
    check(dp::isMomentary(dp::kRandomize) && !dp::isDisplay(dp::kOn), "binding: Randomize flagged momentary, no display fields");
}

// ======================================================================================
void partB()
{
    std::printf("\n-- B  latency, power, switching --\n");
    {
        bool ok = true; std::string d;
        for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0 })
        {
            DistortionSettings s = on();
            Rig r(fs, s);
            const int L0 = r.d.latency();
            s.hq = true; r.set(s); Buf a(1000, 0.1f), b(1000, 0.1f); r.run(a, b);
            const int L1 = r.d.latency();
            s.enabled = false; r.set(s); r.run(a, b);
            const int L2 = r.d.latency();
            const int want = fs <= 50000.0 ? 31 : 23;
            if (L0 != want || L1 != want || L2 != want) ok = false;
            d += fmt("%.1fk:%d ", fs / 1000.0, L0);
        }
        check(ok, "latency: constant (HQ on/off, power), 31 samples <= 48 kHz, 23 above", d);
    }
    // off = input delayed by latency(), bit-exact (random blocks, 44.1 / 48 / 96 kHz), also after a fade-out
    {
        bool ok = true;
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            DistortionSettings s = on(); s.drive = 10; s.hq = true;
            Rig r(fs, s);
            const int L = r.d.latency();
            const size_t n = (size_t)fs;
            Buf inL = noise(n, 0.9, 7), inR = noise(n, 0.5, 8), oL = inL, oR = inR;
            Rng rng(99);
            size_t p = 0, offAt = n / 4;
            bool switched = false;
            while (p < n)
            {
                if (!switched && p >= offAt) { s.enabled = false; r.set(s); switched = true; }
                const int bs = std::min(rng.range(1, 512), (int)(n - p));
                r.block(oL.data() + p, oR.data() + p, bs);
                p += (size_t)bs;
            }
            const size_t from = offAt + (size_t)(0.02 * fs) + 512;
            for (size_t i = from; i < n; ++i)
                if (std::memcmp(&oL[i], &inL[i - L], 4) != 0 || std::memcmp(&oR[i], &inR[i - L], 4) != 0) { ok = false; break; }
            // never switched on: exact from the first sample (zeros before the delay fills)
            DistortionSettings off; Rig r2(fs, off);
            Buf a = inL, b = inR; r2.run(a, b, 77);
            for (size_t i = 0; i < n; ++i)
            {
                const float eL = i >= (size_t)L ? inL[i - L] : 0.0f, eR = i >= (size_t)L ? inR[i - L] : 0.0f;
                if (std::memcmp(&a[i], &eL, 4) != 0 || std::memcmp(&b[i], &eR, 4) != 0) { ok = false; break; }
            }
        }
        check(ok, "off = input delayed by latency(), bit-exact (random blocks 1..512, 44.1 / 48 / 96 kHz, after a fade-out)");
    }
    // unity: Mix 0 at In / Out 0 dB = input, latency-aligned
    {
        double worst = 0;
        for (bool hq : { false, true })
        {
            DistortionSettings s = on(); s.mix = 0; s.hq = hq; s.drive = 16; s.character = 7; s.temperature = 80; s.dynBlend = 100;
            const size_t n = 44100;
            Buf in = noise(n, 0.8, 3), R = noise(n, 0.6, 4);
            Buf outR; Buf out = render(44100, s, in, &R, &outR);
            for (size_t i = 31; i < n; ++i) worst = std::max({ worst, (double)std::fabs(out[i] - in[i - 31]), (double)std::fabs(outR[i] - R[i - 31]) });
        }
        check(worst == 0.0, "unity: Mix 0 %, In / Out 0 dB = input delayed by latency() (exact)", fmt("max error %.3g", worst));
    }
    // measured wet delay = latency(), HQ off and on, 44.1 and 96 kHz
    {
        bool ok = true; std::string d;
        for (double fs : { 44100.0, 96000.0 })
            for (bool hq : { false, true })
            {
                DistortionSettings s = on(); s.character = 2; s.density = 0; s.hq = hq;
                const size_t n = (size_t)fs;
                // band-limited noise (two 2nd-order sections ~ 400 Hz .. 3 kHz), -40 dBFS
                Buf in = noise(n, 1.0, 11);
                dd::Bq h = dd::design(dd::Band{ dd::kHighPass, 400, 0.707, 0 }, fs), l = dd::design(dd::Band{ dd::kLowPass, 3000, 0.707, 0 }, fs);
                dd::St sh, sl;
                for (auto& v : in) v = (float)(0.01 * dd::run(l, sl, dd::run(h, sh, v)));
                Buf out = render(fs, s, in);
                double best = 0; int lag = 0; std::vector<double> xc(80);
                for (int k = 0; k < 80; ++k)
                {
                    double acc = 0;
                    for (size_t i = (size_t)(0.1 * fs); i < n; ++i) acc += (double)out[i] * in[i - (size_t)k];
                    xc[(size_t)k] = std::fabs(acc);
                    if (xc[(size_t)k] > best) { best = xc[(size_t)k]; lag = k; }
                }
                double frac = 0;
                if (lag > 0 && lag < 79)
                {
                    const double a = xc[(size_t)lag - 1], b = xc[(size_t)lag], c = xc[(size_t)lag + 1];
                    frac = 0.5 * (a - c) / (a - 2 * b + c);
                }
                const double meas = lag + frac;
                Rig r(fs, s);
                if (std::fabs(meas - r.d.latency()) > 0.35) ok = false;
                d += fmt("%.1fk %s %.2f/%d  ", fs / 1000, hq ? "HQ" : "plain", meas, r.d.latency());
            }
        check(ok, "measured wet-path delay = reported latency (plain and HQ)", d);
    }
    // HQ and plain paths aligned: low-level 1 kHz sine, near-linear region
    {
        DistortionSettings s = on(); s.character = 2; s.density = 0;
        const size_t n = 44100;
        Buf in = sine(1000, 0.003, n, 44100);
        Buf a = render(44100, s, in); s.hq = true; Buf b = render(44100, s, in);
        double e = 0, r = 0;
        for (size_t i = 4410; i < n; ++i) { e += (a[i] - b[i]) * (double)(a[i] - b[i]); r += (double)a[i] * a[i]; }
        check(toDb(std::sqrt(e / r)) < -40.0, "HQ and plain paths time-aligned (1 kHz, near-linear)", fmt("difference %.1f dB", toDb(std::sqrt(e / r))));
    }
    // click-free switching: a switched render never steps further than the static renders
    // The bound is the largest step of static renders at a and b (and, for a parameter sweep, at
    // the settings in between: the smoothed transition passes through them).
    auto clickTest = [](const char* what, DistortionSettings a, DistortionSettings b, double margin = 0.01,
                        std::vector<DistortionSettings> between = {})
    {
        const double fs = 44100; const size_t n = 3 * 44100;
        Buf in = sine(220, 0.5, n, fs), R = sine(330, 0.4, n, fs);
        Buf ra = render(fs, a, in, &R), rb = render(fs, b, in, &R);
        double betweenMax = 0;
        for (const auto& st : between) { Buf rx = render(fs, st, in, &R); betweenMax = std::max(betweenMax, maxStep(rx, 4410, n)); }
        Rig r(fs, a);
        Buf L = in, RR = R;
        size_t p = 0; int k = 0;
        while (p < n)
        {
            const size_t bs = std::min((size_t)300, n - p);
            r.block(L.data() + p, RR.data() + p, (int)bs);
            p += bs;
            if (p % 6600 < 300) { r.set((++k) & 1 ? b : a); }
        }
        const size_t from = 4410;
        const double lim = std::max({ maxStep(ra, from, n), maxStep(rb, from, n), betweenMax }) * (between.empty() ? 1.0 : 1.2) + margin;
        const double got = maxStep(L, from, n);
        check(got <= lim && std::isfinite(got), what, fmt("max step %.4f, bound %.4f", got, lim));
    };
    {
        DistortionSettings a = on(), b = on(); a.enabled = false;
        clickTest("click-free: power on / off (repeated)", a, b);
        DistortionSettings c = on(), d = on(); c.drive = 8; d.drive = 8; d.hq = true;
        clickTest("click-free: HQ on / off", c, d);
        DistortionSettings e = on(), f = on(); f.character = 3; e.drive = -6; f.drive = -6;
        clickTest("click-free: Character change (0 <-> 3)", e, f);
        DistortionSettings g = on(), h = on(); g.character = 9; h.character = 6;
        clickTest("click-free: Character change (9 <-> 6)", g, h);
        DistortionSettings i = on(), j = on(); j.stereoMode = 1;
        clickTest("click-free: Stereo <-> Mid", i, j);
        DistortionSettings k = on(), l = on(); k.eqMidGain = 12; l.eqMidGain = 12; l.eqOn = false;
        clickTest("click-free: EQ On toggle (Mid +12 dB)", k, l);
        DistortionSettings m = on(), o = on(); o.scListen = true; o.scHP = 300; m.scHP = 300;
        clickTest("click-free: SC Listen toggle", m, o);
        DistortionSettings q = on(), t = on(); q.drive = -24; t.drive = 16; q.mix = 60; t.mix = 60;
        std::vector<DistortionSettings> sweep;
        for (float dv = -22; dv < 16; dv += 2) { DistortionSettings x = q; x.drive = dv; sweep.push_back(x); }
        clickTest("click-free: Drive -24 <-> +16 dB jumps (dB-smoothed; bound: static renders across the sweep)", q, t, 0.01, sweep);
    }
    // start ramp: after reset the wet is held for ~10 ms, then faded in over ~10 ms
    {
        DistortionSettings s = on();
        Buf in = sine(500, 0.5, 4410, 44100);
        Buf out = render(44100, s, in);
        const double held = peakAbs(out, 0, 430), later = peakAbs(out, 900, 4410);
        check(held == 0.0 && later > 0.05, "start ramp: wet held 10 ms after reset, then faded in", fmt("held %.3g, after 20 ms %.3f", held, later));
    }
    // switching on from fully off clears the state: old tails never reappear
    {
        DistortionSettings s = on(); s.temperature = 100; s.eqLowGain = 12; s.eqLowQ = 20; s.dynBlend = 100;
        Rig r(44100, s);
        Buf a = noise(22050, 0.9, 5), b = a; r.run(a, b);
        s.enabled = false; r.set(s);
        Buf z(22050, 0.0f), z2 = z; r.run(z, z2);
        s.enabled = true; r.set(s);
        Buf y(22050, 0.0f), y2 = y; r.run(y, y2);
        check(peakAbs(y, 0, y.size()) == 0.0, "switch on from fully off: state cleared (silence in, exact silence out)");
    }
}

// ======================================================================================
void partC()
{
    std::printf("\n-- C  shaper, gains, dynamics, oscillator, HQ --\n");
    // shaper statics: the built table equals the reference curve after Xg / Yg, edge, density and polarity
    {
        bool ok = true; std::string d;
        for (int ch = 0; ch < 10; ++ch)
            for (double dens : { 0.0, 25.0, 100.0 })
            {
                if (dens == 100.0 && ch != 4 && ch != 7) continue;
                DistortionSettings s = on(); s.character = ch; s.density = (float)dens;
                Rig r(44100, s);
                const RefCurve c = refCurve(ch, dens, dd::kSeed0);
                Rng rng(1234 + ch);
                double worst = 0; int tested = 0;
                for (int t = 0; t < 20000; ++t)
                {
                    const double x = rng.bi();
                    ++tested;
                    worst = std::max(worst, std::fabs(r.d.shaperCurve(x) - refEval(c, x)));
                }
                for (double bx : c.x)                      // at every breakpoint (a repeated X: the later point)
                    if (bx >= -1.0 && bx <= 1.0) { ++tested; worst = std::max(worst, std::fabs(r.d.shaperCurve(bx) - refEval(c, bx))); }
                // clamping: beyond +-1 the end of the table holds
                worst = std::max(worst, std::fabs(r.d.shaperCurve(3.0) - refEval(c, 1.0)));
                worst = std::max(worst, std::fabs(r.d.shaperCurve(-3.0) - refEval(c, -1.0)));
                if (worst > 1e-9 || tested < 1000) { ok = false; d += fmt(" ch%d/%g:%.2g", ch, dens, worst); }
            }
        check(ok, "shaper statics: curve = reference (Xg, Yg, edge, density, polarity), Density 0 / 25 / 100", d.empty() ? "max error < 1e-9, at random x and at every breakpoint" : d);
    }
    {
        bool mono = true;
        for (int ch = 0; ch < 10; ++ch)
        {
            DistortionSettings s = on(); s.character = ch; Rig r(44100, s);
            const dd::Curve& c = r.d.curve(ch);
            for (int k = 1; k < c.n; ++k) if (c.x[k] < c.x[k - 1]) mono = false;
            const int want = (ch == 1 ? 97 : ch == 6 ? 23 : ch == 9 ? 95 : 99);
            if (c.n != want) mono = false;
        }
        check(mono, "shaper curves: point counts (97 / 21 / 95 + edge points) and nondecreasing X");
    }
    // wet gain = dB(trim + makeup(drive) + G_T)
    {
        struct Case { int ch; float drive, temp; double want; };
        const Case cases[] = { { 0, 0, 0, 23.7 - 13.4 }, { 3, 3, 60, -7.9 + (0.8 - 1.65) + 12.4 }, { 9, -24, 25, 9.0 - 20 + 6.4 },
                               { 6, 16, 100, 12.8 - 19 + 17 }, { 1, -19, 87.5, 13.5 + 10.65 + 16.5 } };
        bool ok = true; std::string d;
        for (const Case& c : cases)
        {
            DistortionSettings s = on(); s.character = c.ch; s.drive = c.drive; s.temperature = c.temp;
            Rig r(44100, s);
            if (std::fabs(r.d.wetGainDb() - c.want) > 1e-6) ok = false;
            d += fmt("%.2f/%.2f ", r.d.wetGainDb(), c.want);
        }
        check(ok, "wet gain = OutTrim + makeup(Drive) + G_T(Temperature)", d);
    }
    // dynamics Down: below about -42 dBFS detector level the shaper gets 120 dB less, then compensated
    {
        const double fs = 44100;
        auto settle = [&](DistortionSettings s, double inDb, double& gDb, double& outRms)
        {
            Rig r(fs, s);
            Buf L = sine(1000, dbg(inDb), (size_t)fs, fs), R = L;
            r.run(L, R);
            gDb = r.d.dynGainDb(0);
            outRms = rms(L, (size_t)(0.5 * fs), (size_t)fs);
        };
        DistortionSettings s = on(); s.density = 0; s.dynBlend = 100;
        double g1, o1, g2, o2, g3, o3, g0, o0;
        settle(s, -48.0, g1, o1);                        // detector level -60 dBFS
        settle(s, -13.0, g2, o2);                        // -25 dBFS: on the cosine ramp
        settle(s, 0.0, g3, o3);                          // -12 dBFS: above X4 = -7.1? no: between
        DistortionSettings s0 = s; s0.dynBlend = 0;
        settle(s0, -48.0, g0, o0);
        double X[11]; for (int i = 0; i < 11; ++i) X[i] = dd::kDynX[i];
        const double e2 = dd::dynCurve(X, -25.0), e3 = dd::dynCurve(X, -12.0);
        const double mu = (-25.0 + 42.2) / 35.1, ref2 = -120.0 * (1.0 - 0.5 * (1.0 - std::cos(kPi * mu)));
        check(std::fabs(g1 + 120.0) < 0.5 && std::fabs(g2 - ref2) < 1.5 && std::fabs(g3 - e3) < 1.5 && std::fabs(e2 - ref2) < 1e-9,
              "dynamics Down (Blend 100, Threshold 100): -120 dB below -42 dBFS, cosine ramp to 0 at -7.1",
              fmt("g(-60) %.1f, g(-25) %.1f (expected %.1f), g(-12) %.1f (expected %.1f)", g1, g2, ref2, g3, e3));
        check(std::fabs(toDb(o1 / o0)) < 1.0, "dynamics Down: level-compensated (quiet sine, Blend 100 vs 0)",
              fmt("%.2f dB", toDb(o1 / o0)));
        DistortionSettings u = s; u.dynDirection = 1;
        double gu, ou; settle(u, -48.0, gu, ou);
        check(std::fabs(gu - 30.84) < 0.2 && std::fabs(toDb(ou / o0)) < 1.0, "dynamics Up (character 0, Dyn): quiet signals get +30.8 dB more drive, level-compensated",
              fmt("g %.2f dB, level %.2f dB", gu, toDb(ou / o0)));
        DistortionSettings ur = u; ur.dynMode = 1;
        double gr, orr; settle(ur, -48.0, gr, orr);
        check(std::fabs(gr - 96.0) < 0.3, "dynamics Up, Rider: ratio 80 % gives +96 dB", fmt("%.2f dB", gr));
    }
    // threshold laws
    {
        DistortionSettings s = on(); s.dynBlend = 50; s.dynThreshold = 30;
        Rig r(44100, s);
        const double x4 = r.d.dynBreakpoints()[4];
        s.dynMode = 1; r.set(s);
        s.dynThreshold = 70; r.set(s);
        const double* X = r.d.dynBreakpoints();
        const bool rider = std::fabs(X[4] - (-40.9 * 0.7 - 7.1 * 0.3)) < 1e-9 && std::fabs(X[3] - (-109 * 0.3 + 6 * 0.7)) < 1e-9
                        && std::fabs(X[2] - (-139 * 0.3 - 25 * 0.7)) < 1e-9 && x4 == X[4];
        s.dynMode = 0; r.set(s);
        const double* Y = r.d.dynBreakpoints();
        const bool dyn = std::fabs(Y[4] - (-40.9 * 0.3 - 7.1 * 0.7)) < 1e-9 && Y[3] == -42.2 && Y[2] == -54.5;
        check(rider && dyn, "threshold laws: Dyn moves X4; Rider moves X3 / X2 and keeps X4", fmt("X4 %.2f, Rider X3 %.2f X2 %.2f", X[4], X[3], X[2]));
    }
    // Temperature 100: tone response = product of the 6.8 table, plus 17 dB
    {
        const double fs = 44100;
        bool ok = true; std::string d;
        for (int ch : { 0, 2, 9 })
            for (double f : { 40.0, 90.0, 300.0, 590.0, 1500.0, 3000.0, 4851.0, 9000.0 })
            {
                DistortionSettings s = on(); s.character = ch; s.density = 0; s.drive = -24;
                Buf in = sine(f, 0.01, (size_t)fs, fs);
                Buf a = render(fs, s, in); s.temperature = 100; Buf b = render(fs, s, in);
                const double got = toDb(amplitudeAt(b, 22050, 44100, f, fs) / amplitudeAt(a, 22050, 44100, f, fs));
                const double a1q = ch == 9 ? 0.5 : 0.51, a4f = ch == 9 ? 5000 : 4851;
                const int a4t = ch == 2 ? 2 : 7;
                double want = 17.0;
                want += magDb(rbj(1, 90, a1q, 6, fs), f, fs) + magDb(rbj(0, 590, 0.5, -17, fs), f, fs) + magDb(rbj(0, 1500, 3.67, -4.2, fs), f, fs)
                      + magDb(rbj(a4t, a4f, ch == 2 ? 7 : 0.74, -7.6, fs), f, fs) + magDb(rbj(6, 48, 7, -9.63, fs), f, fs)
                      + magDb(rbj(6, 33, 7, -10.55, fs), f, fs) + magDb(rbj(7, 3100, 0.75, -2.3, fs), f, fs);
                if (std::fabs(got - want) > 0.1) { ok = false; d += fmt(" ch%d %gHz %.2f/%.2f", ch, f, got, want); }
            }
        check(ok, "Temperature 100: response = product of the tone-bank table + 17 dB (chars 0, 2, 9; 40 Hz..9 kHz)", d.empty() ? "within 0.1 dB" : d);
    }
    // oscillator: Blend 100, Sine, burst: f goes to f_hi with the envelope, back to f_lo, fades after silence
    {
        const double fs = 44100;
        DistortionSettings s = on(); s.fbBlend = 100; s.fbMode = 1; s.fbLowHz = 100; s.fbHighHz = 1000;
        Rig r(fs, s);
        const size_t n = (size_t)(2.0 * fs);
        Buf L(n, 0.0f);
        for (size_t i = (size_t)(0.2 * fs); i < (size_t)(0.6 * fs); ++i) L[i] = (float)(0.5 * std::sin(2 * kPi * 150 * (double)i / fs));
        Buf R = L, out = L;
        double fOnset = 0, fAfter = 1e9;
        for (size_t p = 0; p < n; p += 64)
        {
            Buf a(out.begin() + (long)p, out.begin() + (long)(p + 64)), b(R.begin() + (long)p, R.begin() + (long)(p + 64));
            r.block(a.data(), b.data(), 64);
            std::copy(a.begin(), a.end(), out.begin() + (long)p);
            const double t = (double)p / fs;
            if (t > 0.2 && t < 0.215) fOnset = std::max(fOnset, r.d.oscHz(0));
            if (t > 0.63 && t < 0.66) fAfter = std::min(fAfter, r.d.oscHz(0));
        }
        const double burst = rms(out, (size_t)(0.3 * fs), (size_t)(0.6 * fs));
        const double tail = rms(out, (size_t)(1.6 * fs), (size_t)(1.7 * fs));
        check(fOnset > 900 && fAfter < 150 && toDb(tail / burst) < -60.0 && burst > 0.05,
              "oscillator (Blend 100, Sine): f_lo -> f_hi with the envelope, back to f_lo, fades out after silence",
              fmt("onset %.0f Hz, after %.0f Hz, tail %.0f dB", fOnset, fAfter, toDb(tail / burst)));
        // its tone is in the output: the strongest component during the steady part lies in f_lo..f_hi
        DistortionSettings t = s; t.fbType = 1;
        Buf in2 = sine(150, 0.5, (size_t)fs, fs);
        Buf o2 = render(fs, t, in2);
        check(rms(o2, 22050, 44100) > 0.01, "oscillator Input type: ring modulation of the input is audible", fmt("rms %.3f", rms(o2, 22050, 44100)));
    }
    // HQ: aliasing of a 5 kHz sine at Drive +16, and the half-band filters
    {
        auto hbAtten = [](const float* g, int K, double from)
        {
            double worst = 0;
            for (double f = from; f <= 0.5; f += 1e-5)
            {
                double re = 0.5 * std::cos(2 * kPi * f * 0.0);
                for (int i = 0; i < 2 * K; ++i) re += g[i] * std::cos(2 * kPi * f * (2.0 * i - (2.0 * K - 1)));
                worst = std::max(worst, std::fabs(re));
            }
            return toDb(worst);
        };
        const double s1 = hbAtten(dd::kHb1, dd::kK1, 0.3160), s2 = hbAtten(dd::kHb2, dd::kK2, 0.344);
        check(s1 < -90.0 && s2 < -90.0, "HQ filters: half-band stop bands >= 90 dB (47 taps from 0.316 fs2, 35 taps from 0.344 fs4)", fmt("%.1f dB, %.1f dB", s1, s2));

        const double fs = 48000; const size_t N = 65536;
        auto alias = [&](const DistortionSettings& s, double amp, double& harm)
        {
            Buf in = sine(5000, amp, N + 8192, fs);
            Buf out = render(fs, s, in);
            std::vector<double> re(N), im(N, 0.0);
            for (size_t i = 0; i < N; ++i)
            {
                const double t = (double)i / (double)(N - 1);
                const double w = 0.35875 - 0.48829 * std::cos(2 * kPi * t) + 0.14128 * std::cos(4 * kPi * t) - 0.01168 * std::cos(6 * kPi * t);
                re[i] = w * out[8192 + i];
            }
            fft(re, im);
            double fund = 0, h = 0, rest = 0;
            for (size_t k = 1; k < N / 2; ++k)
            {
                const double f = (double)k * fs / (double)N, p = re[k] * re[k] + im[k] * im[k];
                if (f < 20.0) continue;
                const double nh = std::round(f / 5000.0);
                const bool harmonic = nh >= 1 && std::fabs(f - nh * 5000.0) < 6.0;
                if (harmonic && nh == 1) fund += p; else if (harmonic) h += p; else rest += p;
            }
            harm = 10 * std::log10(h / fund);
            return 10 * std::log10(rest / fund);
        };
        {
            DistortionSettings s = on(); s.drive = 16; s.density = 0;     // character 0 (the default)
            double h0, h1;
            const double a0 = alias(s, dbg(-30), h0);
            s.hq = true;
            const double a1 = alias(s, dbg(-30), h1);
            check(a1 < -80.0, "HQ: aliasing of a 5 kHz sine at Drive +16 below -80 dBc (character 0, -30 dBFS, 48 kHz)",
                  fmt("plain %.1f dBc, HQ %.1f dBc (harmonics %.1f dBc)", a0, a1, h1));
        }
        std::string d2; bool better = true;
        for (int ch = 0; ch < 10; ++ch)
        {
            DistortionSettings s = on(); s.character = ch; s.drive = 16; s.density = 0;
            double h0, h1;
            const double a0 = alias(s, dbg(-6), h0);
            s.hq = true;
            const double a1 = alias(s, dbg(-6), h1);
            d2 += fmt("%d:%.0f/%.0f ", ch, a0, a1);
            if (!(a1 < a0 - 4.0)) better = false;
        }
        check(better, "HQ: lowers aliasing for every character, -6 dBFS, Drive +16 (dBc plain / HQ; -80 dBc is out of reach here, see report)", d2);
    }
}

// ======================================================================================
void partD()
{
    std::printf("\n-- D  links, randomize, stereo, levels, robustness, CPU --\n");
    // Drive/Density link: Density follows Drive by the same normalised delta (2.5 % per dB)
    {
        DistortionSettings s = on(); s.density = 25; s.drive = 0; s.driveDensityLink = true;
        Rig r(44100, s);
        s.drive = 8; r.set(s); const double a = r.d.effectiveDensity();
        s.drive = -24; r.set(s); const double b = r.d.effectiveDensity();
        s.density = 50; s.drive = 4; r.set(s); const double c = r.d.effectiveDensity();
        s.driveDensityLink = false; r.set(s); const double e = r.d.effectiveDensity();
        s.driveDensityLink = true; r.set(s); s.drive = 6; r.set(s); const double f = r.d.effectiveDensity();
        check(a == 45 && b == 0 && c == 60 && e == 50 && f == 55, "Drive/Density link: +2.5 % Density per dB of Drive since engaged, clamped",
              fmt("%.1f %.1f %.1f %.1f %.1f", a, b, c, e, f));
    }
    // Low/High link: both ends move by the same interval
    {
        DistortionSettings s = on(); s.fbMode = 1; s.fbLowHz = 100; s.fbHighHz = 400; s.fbLink = true;
        Rig r(44100, s);
        s.fbLowHz = 200; r.set(s); const double l1 = r.d.rangeLowHz(), h1 = r.d.rangeHighHz();
        s.fbHighHz = 800; r.set(s); const double l2 = r.d.rangeLowHz(), h2 = r.d.rangeHighHz();
        DistortionSettings p = on(); p.fbLink = true; Rig rp(44100, p);
        p.fbLowOct = 3; rp.set(p); const double pl = rp.d.rangeLowHz(), ph = rp.d.rangeHighHz();
        check(std::fabs(l1 - 200) < 0.01 && std::fabs(h1 - 800) < 0.01 && std::fabs(l2 - 400) < 0.02 && std::fabs(h2 - 1600) < 0.05
              && std::fabs(pl - 130.81) < 0.01 && std::fabs(ph - 523.25) < 0.01,
              "Low/High link: moving one end moves the other by the same interval (Freq and Pitch modes)",
              fmt("%.1f-%.1f, %.1f-%.1f, pitch C3 -> %.2f-%.2f", l1, h1, l2, h2, pl, ph));
        DistortionSettings q = on();
        Rig rq(44100, q);
        check(std::fabs(rq.d.rangeLowHz() - 65.41) < 0.01 && std::fabs(rq.d.rangeHighHz() - 261.63) < 0.01,
              "Pitch defaults: C2 = 65.41 Hz, C4 = 261.63 Hz", fmt("%.2f, %.2f", rq.d.rangeLowHz(), rq.d.rangeHighHz()));
    }
    // Randomize: a rising edge draws a new vector; holding does not; the seed reproduces the curve
    {
        DistortionSettings s = on(); s.character = 7;
        Rig r(44100, s);
        auto snap = [&]() { std::vector<double> v; for (int i = 0; i < 64; ++i) v.push_back(r.d.shaperCurve(-0.19 + 0.006 * i)); return v; };
        auto settle = [&]() { Buf a(8192, 0.0f), b = a; r.run(a, b, 512); };
        const std::vector<double> c0 = snap(); const uint32_t seed0 = r.d.randomSeed();
        s.randomize = true; r.set(s); settle();
        const std::vector<double> c1 = snap(); const uint32_t seed1 = r.d.randomSeed();
        r.set(s); settle();
        const std::vector<double> c2 = snap();
        s.randomize = false; r.set(s); settle();
        s.randomize = true; r.set(s); settle();
        const std::vector<double> c3 = snap();
        r.d.setRandomSeed(seed1); settle();
        const std::vector<double> c4 = snap();
        check(c1 != c0 && c2 == c1 && c3 != c1 && c4 == c1 && seed0 == dd::kSeed0 && seed1 != seed0,
              "Randomize: rising edge = new curve, held = no change, setRandomSeed() restores the exact curve");
    }
    // Mid / Side: the unprocessed component passes untouched (latency-aligned); Stereo sync
    {
        const size_t n = 22050;
        Buf m = noise(n, 0.5, 21), side(n), negSide(n);
        for (size_t i = 0; i < n; ++i) { side[i] = m[i]; negSide[i] = -m[i]; }
        DistortionSettings s = on(); s.drive = 16; s.character = 8; s.stereoMode = 1;
        Buf oR; Buf oL = render(44100, s, side, &negSide, &oR);
        double e1 = 0; for (size_t i = 31; i < n; ++i) e1 = std::max({ e1, (double)std::fabs(oL[i] - side[i - 31]), (double)std::fabs(oR[i] - negSide[i - 31]) });
        s.stereoMode = 2;
        Buf oR2; Buf oL2 = render(44100, s, m, &m, &oR2);
        double e2 = 0; for (size_t i = 31; i < n; ++i) e2 = std::max({ e2, (double)std::fabs(oL2[i] - m[i - 31]), (double)std::fabs(oR2[i] - m[i - 31]) });
        s.stereoMode = 1;
        Buf oR3; Buf oL3 = render(44100, s, m, &m, &oR3);
        double moved = 0; for (size_t i = 4410; i < n; ++i) moved = std::max(moved, (double)std::fabs(oL3[i] - m[i - 31]));
        double symm = 0; for (size_t i = 0; i < n; ++i) symm = std::max(symm, (double)std::fabs(oL3[i] - oR3[i]));
        check(e1 < 1e-6 && e2 < 1e-6 && moved > 0.01 && symm < 1e-6, "Mid / Side: only M (or S) is processed; the other passes, latency-aligned",
              fmt("Mid on pure S %.2g, Side on pure M %.2g", e1, e2));

        DistortionSettings y = on(); y.fbBlend = 50; y.fbMode = 1; y.fbLowHz = 100; y.fbHighHz = 2000; y.fbSync = 1;
        Rig r(44100, y);
        Buf a = sine(200, 0.6, 22050, 44100), b = noise(22050, 0.05, 9);
        double maxd = 0;
        for (size_t p = 0; p < a.size(); p += 128) { r.block(a.data() + p, b.data() + p, 128); maxd = std::max(maxd, std::fabs(r.d.oscHz(0) - r.d.oscHz(1))); }
        y.fbSync = 0; Rig r2(44100, y);
        Buf a2 = sine(200, 0.6, 22050, 44100), b2 = noise(22050, 0.05, 9);
        double maxd2 = 0;
        for (size_t p = 0; p < a2.size(); p += 128) { r2.block(a2.data() + p, b2.data() + p, 128); maxd2 = std::max(maxd2, std::fabs(r2.d.oscHz(0) - r2.d.oscHz(1))); }
        check(maxd == 0.0 && maxd2 > 10.0, "Stereo sync: Follow R copies R's oscillator frequency to L", fmt("difference %.1f Hz (independent: %.0f Hz)", maxd, maxd2));
    }
    // levels at defaults: switching the module on at defaults changes the level only a little
    {
        const double fs = 44100; const size_t n = 3 * 44100;
        std::string d; bool ok = true;
        struct Sig { const char* name; Buf b; };
        Buf drums(n, 0.0f);
        { Rng rg(3); for (size_t i = 0; i < n; ++i) { const size_t ph = i % 11025; const double e = std::exp(-(double)ph / 1500.0);
              drums[i] = (float)(0.7 * e * (std::sin(2 * kPi * 60 * ph / fs) * 0.8 + 0.3 * rg.bi())); } }
        Buf mixs(n); { Buf a = sine(110, 0.25, n, fs), b = sine(1320, 0.12, n, fs); for (size_t i = 0; i < n; ++i) mixs[i] = a[i] + b[i]; }
        const Sig sigs[] = { { "pink -18", pink(n, -18, 1) }, { "pink -6", pink(n, -6, 2) }, { "drums", drums }, { "tones", mixs } };
        for (const Sig& sg : sigs)
        {
            Buf out = render(fs, on(), sg.b);
            const double dB = toDb(rms(out, 8820, n) / rms(sg.b, 8820 - 31, n - 31));
            d += fmt("%s %+.1f dB  ", sg.name, dB);
            if (std::fabs(dB) > 6.0 || !std::isfinite(dB)) ok = false;
        }
        check(ok, "levels at defaults: module on vs off within 6 dB (RMS)", d);
    }
    // no DC: zero-mean input, every character at Drive +10
    {
        bool ok = true; double worst = 0;
        for (int ch = 0; ch < 10; ++ch)
        {
            DistortionSettings s = on(); s.character = ch; s.drive = 10; s.density = 60;
            Buf in = pink(88200, -12, 30 + ch);
            Buf out = render(44100, s, in);
            double m = 0; for (size_t i = 44100; i < 88200; ++i) m += out[i];
            m /= 44100.0;
            const double rel = std::fabs(m) / rms(out, 44100, 88200);
            worst = std::max(worst, rel);
            if (rel > 0.01) ok = false;
        }
        check(ok, "no DC: output mean < 1 % of RMS (all characters, Drive +10)", fmt("worst %.2g", worst));
    }
    // silence in, silence out (defaults, HQ, Temperature, EQ)
    {
        double worst = 0;
        for (int v = 0; v < 4; ++v)
        {
            DistortionSettings s = on(); s.hq = v & 1; s.temperature = v & 2 ? 100.0f : 0.0f; s.eqLowGain = v & 2 ? 9.0f : 0.0f; s.character = v * 3;
            Buf z(22050, 0.0f); Buf out = render(44100, s, z);
            worst = std::max(worst, peakAbs(out, 0, out.size()));
        }
        check(worst == 0.0, "silence in = exact silence out (defaults, HQ, Temperature, EQ)");
    }
    // sample rates: 44.1 / 48 / 88.2 / 96 kHz give the same level (the high rates run HQ at 2x)
    {
        std::string d; bool ok = true; double ref = 0;
        for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0 })
            for (bool hq : { false, true })
            {
                DistortionSettings s = on(); s.hq = hq; s.drive = 6;
                const size_t n = (size_t)fs;
                Buf in = sine(441, 0.3, n, fs);
                Buf out = render(fs, s, in);
                const double lv = amplitudeAt(out, n / 2, n, 441, fs);
                if (ref == 0) ref = lv;
                const double dB = toDb(lv / ref);
                d += fmt("%.1fk%s %+.2f  ", fs / 1000, hq ? "HQ" : "", dB);
                if (std::fabs(dB) > 0.5 || !std::isfinite(dB)) ok = false;
            }
        check(ok, "sample rates: fundamental level within 0.5 dB at 44.1..96 kHz, plain and HQ", d);
    }
    // robustness: every parameter at extremes, random changes every block, random block sizes
    {
        bool ok = true; double peak = 0; std::string d;
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            Rng rg((uint32_t)fs);
            DistortionSettings s = on();
            Rig r(fs, s);
            const size_t n = (size_t)(4 * fs);
            Buf L(n), R(n);
            for (size_t i = 0; i < n; ++i)
            {
                const double t = (double)i / fs;
                const int seg = (int)(t * 4) % 4;
                L[i] = seg == 0 ? (float)rg.bi() : seg == 1 ? (float)(std::sin(2 * kPi * 3000 * t) > 0 ? 1 : -1)
                     : seg == 2 ? 0.0f : (float)(1e-5 * rg.bi());
                R[i] = (float)(0.7 * rg.bi());
            }
            auto pick = [&](float lo, float hi) { const int k = rg.range(0, 3); return k == 0 ? lo : k == 1 ? hi : (float)(lo + (hi - lo) * rg.uni()); };
            size_t p = 0;
            while (p < n)
            {
                DistortionSettings q;
                q.input = pick(-24, 24); q.output = pick(-24, 24); q.mix = pick(0, 100); q.drive = pick(-24, 16);
                q.character = rg.range(0, 9); q.density = pick(0, 100); q.randomize = rg.range(0, 1);
                q.driveDensityLink = rg.range(0, 1); q.hq = rg.range(0, 1); q.temperature = pick(0, 100);
                q.dynBlend = pick(0, 100); q.dynThreshold = pick(0, 100); q.dynDirection = rg.range(0, 1); q.dynMode = rg.range(0, 1);
                q.fbLevel = pick(0, 100); q.fbBlend = pick(0, 100); q.fbMode = rg.range(0, 1); q.fbLowHz = pick(20, 20000);
                q.fbHighHz = pick(20, 20000); q.fbLowNote = rg.range(0, 11); q.fbHighNote = rg.range(0, 11);
                q.fbLowOct = rg.range(0, 8); q.fbHighOct = rg.range(0, 8); q.fbLink = rg.range(0, 1); q.fbSpeed = pick(0.1f, 100);
                q.fbType = rg.range(0, 1); q.scHP = pick(5, 22000); q.scLP = pick(5, 22000); q.scListen = rg.range(0, 1);
                q.fbSync = rg.range(0, 2); q.eqOn = rg.range(0, 1); q.eqLowGain = pick(-12, 12); q.eqLowHz = pick(60, 550);
                q.eqLowQ = pick(0.5f, 100); q.eqMidGain = pick(-12, 12); q.eqMidHz = pick(800, 2500); q.eqMidQ = pick(0.5f, 100);
                q.eqHighGain = pick(-12, 12); q.eqHighHz = pick(3000, 11000); q.eqHighQ = pick(0.5f, 100);
                q.stereoMode = rg.range(0, 2); q.msGain = pick(-24, 24); q.enabled = rg.range(0, 5) != 0;
                if (rg.range(0, 3) == 0) r.set(q);
                const int bs = std::min(rg.range(1, 512), (int)(n - p));
                r.block(L.data() + p, R.data() + p, bs);
                for (int i = 0; i < bs; ++i)
                {
                    const double v = std::max(std::fabs(L[p + (size_t)i]), std::fabs(R[p + (size_t)i]));
                    if (!std::isfinite(v) || v > 1e4) ok = false;
                    peak = std::max(peak, v);
                }
                p += (size_t)bs;
            }
            // all at max / all at min, 1 s each
            for (int ext = 0; ext < 2; ++ext)
            {
                DistortionSettings q = on();
                const bool hi = ext == 1;
                q.input = hi ? 24 : -24; q.output = hi ? 24 : -24; q.mix = hi ? 100 : 0; q.drive = hi ? 16 : -24; q.character = hi ? 9 : 0;
                q.density = hi ? 100 : 0; q.hq = hi; q.temperature = hi ? 100 : 0; q.dynBlend = hi ? 100 : 0; q.dynThreshold = hi ? 100 : 0;
                q.dynDirection = hi; q.dynMode = hi; q.fbLevel = hi ? 100 : 0; q.fbBlend = hi ? 100 : 0; q.fbMode = hi;
                q.fbLowHz = hi ? 20000 : 20; q.fbHighHz = hi ? 20000 : 20; q.fbSpeed = hi ? 100 : 0.1f; q.fbType = hi;
                q.scHP = hi ? 22000 : 5; q.scLP = hi ? 22000 : 5; q.eqLowGain = hi ? 12 : -12; q.eqLowQ = hi ? 100 : 0.5f;
                q.eqMidGain = hi ? 12 : -12; q.eqMidQ = hi ? 100 : 0.5f; q.eqHighGain = hi ? 12 : -12; q.eqHighQ = hi ? 100 : 0.5f;
                q.msGain = hi ? 24 : -24; q.stereoMode = hi ? 2 : 0;
                Rig rx(fs, q);
                Buf a = noise((size_t)fs, 1.0, 77), b = noise((size_t)fs, 1.0, 78);
                rx.run(a, b, 333);
                for (size_t i = 0; i < a.size(); ++i)
                    if (!std::isfinite(a[i]) || !std::isfinite(b[i]) || std::fabs(a[i]) > 1e4 || std::fabs(b[i]) > 1e4) { ok = false; break; }
            }
            d += fmt("%.1fk ", fs / 1000);
        }
        check(ok, "robustness: no NaN / Inf / runaway (extremes, random changes every block, blocks 1..512)", d + fmt("peak %.1f", peak));
    }
    // CPU: ns per stereo frame
    {
        auto cpu = [](const DistortionSettings& s, double fs = 44100.0)
        {
            Rig r(fs, s);
            const size_t n = 4096;
            Buf srcL = pink(n, -12, 5), srcR = pink(n, -14, 6);
            Buf L(512), R(512);
            const int blocks = (int)(8.0 * fs / 512.0);
            for (int w = 0; w < 40; ++w) { std::copy(srcL.begin(), srcL.begin() + 512, L.begin()); std::copy(srcR.begin(), srcR.begin() + 512, R.begin()); r.block(L.data(), R.data(), 512); }
            const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b)
            {
                const size_t o = (size_t)(b % 8) * 512;
                std::copy(srcL.begin() + (long)o, srcL.begin() + (long)o + 512, L.begin());
                std::copy(srcR.begin() + (long)o, srcR.begin() + (long)o + 512, R.begin());
                r.block(L.data(), R.data(), 512);
            }
            const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            return sec * 1e9 / ((double)blocks * 512.0);
        };
        DistortionSettings def = on();
        DistortionSettings hq = on(); hq.hq = true;
        DistortionSettings worst = on();
        worst.hq = true; worst.character = 7; worst.drive = 12; worst.density = 100; worst.temperature = 100; worst.dynBlend = 100;
        worst.dynDirection = 1; worst.fbBlend = 50; worst.fbType = 1; worst.eqLowGain = 6; worst.eqMidGain = -6; worst.eqHighGain = 3;
        worst.scListen = false; worst.mix = 70;
        DistortionSettings worstNoHq = worst; worstNoHq.hq = false;
        DistortionSettings mid = on(); mid.stereoMode = 1; mid.hq = true;
        DistortionSettings off;
        const double c0 = cpu(def), c1 = cpu(hq), c2 = cpu(worstNoHq), c3 = cpu(worst), c4 = cpu(mid), c5 = cpu(off);
        const double c6 = cpu(worst, 96000.0);
        check(cpuBudget(c3 <= 150.0), "CPU (ns per stereo frame, this computer, -O2): worst case <= 150",
              fmt("defaults %.1f, HQ %.1f, worst no-HQ %.1f, worst HQ %.1f, Mid+HQ %.1f, off %.1f, worst HQ @96k %.1f", c0, c1, c2, c3, c4, c5, c6));
        // rebuild cost: a Character change spreads its table over frames
        Rig r(44100, def);
        Buf L(512, 0.1f), R(512, 0.1f);
        double maxBlock = 0;
        for (int i = 0; i < 200; ++i)
        {
            if (i % 20 == 0) { DistortionSettings s = def; s.character = (i / 20) % 10; r.set(s); }
            const auto t0 = std::chrono::steady_clock::now();
            r.block(L.data(), R.data(), 512);
            maxBlock = std::max(maxBlock, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 1e9 / 512.0);
        }
        check(cpuBudget(maxBlock < 400.0), "CPU: Character changes every 20 blocks stay cheap (curve rebuild + cross-fade)",
              fmt("worst block %.0f ns/frame", maxBlock));
    }
}

} // namespace

int main()
{
    partA();
    partB();
    partC();
    partD();
    std::printf("\nResult: %s (%d passed, %d failed)\n", g_fail == 0 ? "PASS" : "FAIL", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

// enhancer_test.cpp - acceptance test of the ENHANCE module (dsp/enhancer.h, params/enhancer_params.h).
//
// SPDX-License-Identifier: MIT
//
// Covers the module's acceptance checks S1..S11, the MODULES.md items (power, robustness, binding,
// CPU) and a comparison against Ref, an unoptimised model of the same algorithm written out
// literally (80 DF-I coefficients smoothed in groups of 4, powf soft law, 1e-10 ramp floor, the
// 16-section crossover loop per sample), so the optimised module is checked against plain arithmetic.
//
// Build and run from the SDK root:
//   c++ -std=c++17 -O2 -Iframework plugins/AuxioxModules/tests/enhancer_test.cpp -o /tmp/enhancer_test && /tmp/enhancer_test

#include "../dsp/enhancer.h"
#include "../params/enhancer_params.h"

#include <algorithm>
#include <chrono>
#include <complex>
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <vector>
#include "cpu_budget.h"

using namespace auxiox;
namespace ed = auxiox::enh_detail;
namespace ep = auxiox::enhancer_params;

namespace {

int g_failures = 0;
void check(bool ok, const std::string& what, const std::string& detail = "")
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.empty() ? "" : "  ", detail.c_str());
    if (!ok) ++g_failures;
}
std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0, double d = 0.0)
{
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c, d);
    return buf;
}
double toDb(double g) { return 20.0 * std::log10(g > 1e-30 ? g : 1e-30); }
double dbg(double db) { return std::pow(10.0, db / 20.0); }

using Buf = std::vector<float>;

// Runs a module over L/R in fixed blocks (in place, under flush-to-zero like the framework).
void run(Enhancer& e, Buf& L, Buf& R, int block = 256, size_t from = 0, size_t to = (size_t)-1)
{
    to = std::min(to, L.size());
    mpc::ScopedDenormalsOff ftz;
    for (size_t p = from; p < to; p += (size_t)block)
    {
        const int n = (int)std::min((size_t)block, to - p);
        e.process(L.data() + p, R.data() + p, n);
    }
}

Buf noise(size_t n, double amp, uint32_t seed)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    Buf b(n);
    for (float& v : b) v = (float)amp * u(rng);
    return b;
}

Buf sines(size_t n, double fs, std::vector<std::pair<double, double>> parts)   // (Hz, amplitude)
{
    Buf b(n, 0.0f);
    for (auto& p : parts)
        for (size_t i = 0; i < n; ++i) b[i] += (float)(p.second * std::sin(2.0 * ed::kPi * p.first * (double)i / fs));
    return b;
}

// A drum-ish test signal: pitched kicks, hat bursts and a quiet chord.
Buf drums(size_t n, double fs, uint32_t seed)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    Buf b(n, 0.0f);
    const size_t beat = (size_t)(0.25 * fs);
    double ph = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double)(i % (2 * beat)) / fs;
        const double f = 50.0 + 120.0 * std::exp(-t * 30.0);
        ph += 2.0 * ed::kPi * f / fs;
        double v = 0.7 * std::sin(ph) * std::exp(-t * 8.0);
        const double th = (double)(i % beat) / fs;
        v += 0.15 * u(rng) * std::exp(-th * 60.0);
        const double tt = (double)i / fs;
        v += 0.05 * (std::sin(2 * ed::kPi * 220.0 * tt) + std::sin(2 * ed::kPi * 277.2 * tt) + std::sin(2 * ed::kPi * 329.6 * tt));
        b[i] = (float)v;
    }
    return b;
}

double rms(const Buf& b, size_t from = 0, size_t to = (size_t)-1)
{
    to = std::min(to, b.size());
    double s = 0.0;
    for (size_t i = from; i < to; ++i) s += (double)b[i] * b[i];
    return std::sqrt(s / (double)std::max<size_t>(1, to - from));
}
double peak(const Buf& b, size_t from = 0, size_t to = (size_t)-1)
{
    to = std::min(to, b.size());
    double m = 0.0;
    for (size_t i = from; i < to; ++i) m = std::max(m, (double)std::fabs(b[i]));
    return m;
}
bool allFinite(const Buf& b) { for (float v : b) if (!std::isfinite(v)) return false; return true; }

EnhancerSettings onSettings()
{
    EnhancerSettings s;
    s.enabled = true;
    return s;
}

// =========================================================================================
// Ref: an unoptimised model of the module, written out literally (see the header).
// =========================================================================================
struct RBiquad
{
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    inline double tick(const double* c, double x)
    {
        const double y = c[2] * x + c[1] * x1 + c[0] * x2 - c[3] * y2 - c[4] * y1;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};

// Section -> (kind, split): kind 0 = LP, 1 = AP.
constexpr int kRefKind[16]  = { 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 0, 0, 1 };
constexpr int kRefSplit[16] = { 1, 1, 2, 3, 0, 0, 0, 1, 0, 2, 2, 3, 2, 3, 3, 3 };

void refSectionCoefs(int sec, const double b0[4], const double a1[4], const double a2[4], double* c)
{
    const int i = kRefSplit[sec];
    if (kRefKind[sec] == 0) { c[0] = b0[i]; c[1] = 2.0 * b0[i]; c[2] = b0[i]; c[3] = a2[i]; c[4] = a1[i]; }
    else                    { c[0] = 1.0;   c[1] = a1[i];       c[2] = a2[i]; c[3] = a2[i]; c[4] = a1[i]; }
}

struct RCross   // the 16-section crossover loop, one lane
{
    RBiquad q[16];
    void process(const double* c /* 80 */, double x, double band[5])
    {
        enum { A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P };
        auto t = [&](int s, double v) { return q[s].tick(c + 5 * s, v); };
        double a = t(A, x), b = t(B, a), cc = t(C, b), d = t(D, cc);
        double f = t(F, t(E, d));          band[0] = f;
        band[1] = t(G, d) - f;
        double h = t(H, x) - b;
        double i = t(I, h);
        double k = t(K, t(J, i));          band[2] = t(L, k);
        double m = t(M, i) - k;
        double o = t(O, t(N, m));          band[3] = o;
        band[4] = t(P, m) - o;
    }
};

struct Ref
{
    double fs = 44100.0;
    double cCur[80], cTgt[80], wCur[20], wTgt[20];
    float rCur[20], rTgt[20];
    float aN, rN, cR, kG, cRmp, cX, cA = 0.0f, prevCA = -1.0f, Tgate = 0.0f;
    double kXo;
    int holdN;
    RCross xo[2];
    float e0[2][5] = {}, e1[2][5] = {}, gs[2][5] = {}, eg[2] = {};
    int hold[2][5] = {};
    float f = 1e-7f;
    bool first = true, bypassed = false;
    const float TN = (float)std::pow(10.0, (-25.8 - 40.0) * 3.0 / 20.0);
    const float pExp = (float)((1.0 / 3.0) * (1.0 - 1.0 / 5.0));
    const float G = 100.0f, MG = (float)dbg(50.0), TH = 1.0f;

    static double msToCoef(double ms, double fs) { return ms > 0.0 ? std::exp(-1.0 / (ms * 0.001 * fs)) : 0.0; }

    explicit Ref(double sampleRate) : fs(sampleRate)
    {
        aN = (float)std::exp(-1.0 / (0.001 * fs));
        rN = (float)std::exp(-1.0 / (0.500 * fs));
        cR = (float)std::exp(-1.0 / (0.160 * fs));
        kG = (float)msToCoef(15, fs);
        cRmp = (float)msToCoef(20, fs);
        kXo = msToCoef(20, fs);
        cX = (float)msToCoef(10, fs);
        holdN = (int)(20e-3 * fs);
    }

    void set(const EnhancerSettings& s)   // block start
    {
        bypassed = !s.enabled;
        double fx[4];
        ed::orderCrossovers(s.xover, fx);
        double b0[4], a1[4], a2[4];
        for (int i = 0; i < 4; ++i)
        {
            const double Q = ed::kSplitQ[i];
            double fp = 0.9375 * fx[i];
            fp = std::min(fp, 0.49 * fs);
            const double w = 2.0 * ed::kPi * fp / fs, K = 2.0 * std::tan(0.5 * w);
            const double a = 1.0 / (Q * Q) - 2.0, W = K * std::sqrt((a + std::sqrt(a * a + 4.0)) / 2.0);
            const double d = 4.0 / (W * W) + 2.0 / (W * Q) + 1.0;
            b0[i] = 1.0 / d;
            a1[i] = (2.0 - 8.0 / (W * W)) / d;
            a2[i] = (4.0 / (W * W) + 1.0 - 2.0 / (W * Q)) / d;
        }
        for (int sec = 0; sec < 16; ++sec) refSectionCoefs(sec, b0, a1, a2, cTgt + 5 * sec);
        bool anySolo = false;
        for (int b = 0; b < 5; ++b) anySolo = anySolo || s.solo[b];
        for (int b = 0; b < 5; ++b)
        {
            double u = std::round(s.width[b] * 100.0) / 100.0;
            double W = s.bypass[b] ? 1.0 : u;
            double k = (W <= 1) ? 1 : std::sqrt((0.6 / (W * W) + 1) / 1.6);
            double a = k * (1 + W) / 2, c = k * (1 - W) / 2;
            wTgt[4 * b + 0] = a; wTgt[4 * b + 1] = c; wTgt[4 * b + 2] = c; wTgt[4 * b + 3] = a;
            const float pre = anySolo ? (s.solo[b] ? 1.0f : 0.0f) : 1.0f;
            rTgt[4 + b] = pre; rTgt[9 + b] = pre;
            rTgt[14 + b] = (float)((s.bypass[b] ? 0 : 1) * (s.gain[b] <= 0 ? 0 : dbg(s.gain[b] - 58)));
        }
        rTgt[0] = (float)dbg(s.input);
        rTgt[1] = (float)dbg(s.output);
        rTgt[2] = s.direct <= -48 ? 0.0f : (float)dbg(s.direct);
        const double punch = std::round(s.punch * 10.0) / 10.0;
        rTgt[3] = (float)dbg(ed::punchWetDb(punch));
        rTgt[19] = 0.0f;
        cA = (float)msToCoef(punch, fs);
        Tgate = punch > 0 ? (float)dbg(-70) : 0.0f;
        if (!first && cA != prevCA)
            for (int c = 0; c < 2; ++c) for (int b = 0; b < 5; ++b) hold[c][b] = holdN;
        prevCA = cA;
        if (first)
        {
            for (int i = 0; i < 80; ++i) cCur[i] = cTgt[i];
            for (int i = 0; i < 20; ++i) { wCur[i] = wTgt[i]; rCur[i] = rTgt[i]; }
            f = bypassed ? 1.0f : 1e-7f;
        }
    }

    float softLaw(float axn) const { float p = axn * axn * axn; return G * std::pow(TN / (TN + p), pExp); }

    void process(float* Lp, float* Rp, int n)
    {
        float* io[2] = { Lp, Rp };
        for (int i = 0; i < n; ++i)
        {
            for (int g = 0; g < 20; ++g)
            {
                double mx = 0; for (int k = 0; k < 4; ++k) mx = std::max(mx, std::fabs(cCur[4 * g + k] - cTgt[4 * g + k]));
                if (mx < 1e-8) for (int k = 0; k < 4; ++k) cCur[4 * g + k] = cTgt[4 * g + k];
                for (int k = 0; k < 4; ++k) cCur[4 * g + k] = cTgt[4 * g + k] + (cCur[4 * g + k] - cTgt[4 * g + k]) * kXo;
            }
            for (int g = 0; g < 5; ++g)
            {
                double mx = 0; for (int k = 0; k < 4; ++k) mx = std::max(mx, std::fabs(wCur[4 * g + k] - wTgt[4 * g + k]));
                if (mx < 1e-8) for (int k = 0; k < 4; ++k) wCur[4 * g + k] = wTgt[4 * g + k];
                for (int k = 0; k < 4; ++k) wCur[4 * g + k] = wTgt[4 * g + k] + (wCur[4 * g + k] - wTgt[4 * g + k]) * kXo;
            }
            for (int k = 0; k < 20; ++k)
            {
                float& c = rCur[k]; const float t = rTgt[k];
                if (c >= t) c = std::max(std::max(c * cRmp, t), 1e-10f);
                else c = std::min(c / cRmp, t);
            }
            double band[2][5];
            float x[2] = { Lp[i], Rp[i] };
            bool closed[2];
            for (int c = 0; c < 2; ++c)
            {
                eg[c] = std::max(x[c], (1 - kG) * std::fabs(x[c]) + kG * eg[c]);
                closed[c] = eg[c] < Tgate;
                xo[c].process(cCur, (double)x[c] * (double)rCur[0], band[c]);
            }
            for (int b = 0; b < 5; ++b)
            {
                const double l = band[0][b], r = band[1][b];
                band[0][b] = wCur[4 * b + 0] * l + wCur[4 * b + 1] * r;   // L' = a L + c R
                band[1][b] = wCur[4 * b + 3] * r + wCur[4 * b + 2] * l;   // R' = a R + c L
            }
            if (bypassed) f = std::min(f / cX, 1.0f);
            else { f = f * cX; }
            float fe = f;
            if (!bypassed && f <= 1e-7f) { f = 1e-7f; fe = 0.0f; }
            for (int c = 0; c < 2; ++c)
            {
                double dirSum = 0.0;
                float wetSum = 0.0f;
                for (int b = 0; b < 5; ++b)
                {
                    const float s = (float)band[c][b] * rCur[4 + b];
                    dirSum += (double)rCur[9 + b] * band[c][b];
                    const float as = std::fabs(s);
                    e0[c][b] = std::max(as, rN * e0[c][b] + (1 - rN) * as);
                    e1[c][b] = aN * e1[c][b] + (1 - aN) * e0[c][b];
                    const float env = e1[c][b];
                    const float D = std::max(env + 1 / MG, std::max(env, TH) / (MG * TH));
                    const float xn = s / D;
                    const float target = std::fabs(softLaw(std::fabs(xn)));
                    float& g = gs[c][b];
                    if (hold[c][b] > 0)
                    {
                        float v = g * (1 / cRmp);
                        if (v > 25.0f) { v = 25.0f; hold[c][b] = 0; } else hold[c][b] -= 1;
                        g = v;
                    }
                    else
                    {
                        if (closed[c]) g = 25.0f;
                        const float coef = (g - target < 0) ? cA : cR;
                        g = target + (g - target) * coef;
                    }
                    wetSum += xn * g * D * rCur[14 + b];
                }
                double wet = std::min(4.0, std::max(-4.0, (double)rCur[3] * wetSum));
                const double mix = (double)rCur[2] * dirSum + wet;
                io[c][i] = (float)((1.0 - fe) * ((double)rCur[1] * mix) + fe * x[c]);
            }
        }
        first = false;
    }
};

void runRef(Ref& r, const EnhancerSettings& s, Buf& L, Buf& R, int block, size_t from, size_t to)
{
    mpc::ScopedDenormalsOff ftz;
    for (size_t p = from; p < to; p += (size_t)block)
    {
        const int n = (int)std::min((size_t)block, to - p);
        r.set(s);
        r.process(L.data() + p, R.data() + p, n);
    }
}

// Complex response of a biquad (b0 b1 b2 / 1 a1 a2) at w.
std::complex<double> bq(double b0, double b1, double b2, double a1, double a2, double w)
{
    const std::complex<double> z1 = std::polar(1.0, -w), z2 = z1 * z1;
    return (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
}

// DFT of h at w.
std::complex<double> dft(const Buf& h, double w)
{
    std::complex<double> acc = 0.0, rot = std::polar(1.0, -w), ph = 1.0;
    for (size_t n = 0; n < h.size(); ++n)
    {
        acc += (double)h[n] * ph;
        ph *= rot;
        if ((n & 1023) == 1023) ph /= std::abs(ph);
    }
    return acc;
}

struct Host : mpc::Plugin
{
    static mpc::PluginInfo info() { mpc::PluginInfo i; i.name = "EnhTest"; i.vendor = "Auxiox"; return i; }
    Host() : mpc::Plugin(info()) {}
    void process(mpc::ProcessContext&) override {}
};

float settingOf(const EnhancerSettings& s, int f)
{
    if (f >= ep::kXover1 && f <= ep::kXover4) return s.xover[f - ep::kXover1];
    if (f >= ep::kGainA && f <= ep::kGainE) return s.gain[f - ep::kGainA];
    if (f >= ep::kWidthA && f <= ep::kWidthE) return s.width[f - ep::kWidthA];
    if (f >= ep::kSoloA && f <= ep::kSoloE) return s.solo[f - ep::kSoloA] ? 1.0f : 0.0f;
    if (f >= ep::kBypassA && f <= ep::kBypassE) return s.bypass[f - ep::kBypassA] ? 1.0f : 0.0f;
    switch (f)
    {
        case ep::kInput: return s.input;
        case ep::kOutput: return s.output;
        case ep::kPunch: return s.punch;
        case ep::kDirect: return s.direct;
        case ep::kOn: return s.enabled ? 1.0f : 0.0f;
        default: return -12345.0f;
    }
}

// ns per stereo frame over `seconds` of audio at 44.1 kHz, best of 3. mutate(e, blockIndex) runs per block.
template <class Mutate>
double cpuNs(const EnhancerSettings& base, double seconds, Mutate mutate)
{
    const double fs = 44100.0;
    const int block = 256;
    const size_t n = (size_t)(seconds * fs);
    Buf srcL = drums(n, fs, 11), srcR = drums(n, fs, 12);
    double best = 1e30;
    for (int rep = 0; rep < 3; ++rep)
    {
        Enhancer e;
        e.setSettings(base);
        e.prepare(fs, block);
        e.reset();
        Buf L = srcL, R = srcR;
        mpc::ScopedDenormalsOff ftz;
        const auto t0 = std::chrono::steady_clock::now();
        int k = 0;
        for (size_t p = 0; p < n; p += block, ++k)
        {
            mutate(e, k);
            e.process(L.data() + p, R.data() + p, (int)std::min((size_t)block, n - p));
        }
        const auto t1 = std::chrono::steady_clock::now();
        volatile float sink = L[n / 2] + R[n / 3];
        (void)sink;
        best = std::min(best, std::chrono::duration<double, std::nano>(t1 - t0).count() / (double)n);
    }
    return best;
}

} // namespace

int main()
{
    std::printf("ENHANCE module acceptance test\n\n");

    // ---------------------------------------------------------------- S1 flat sum
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Enhancer e;
        e.setSettings(onSettings());
        e.prepare(fs, 512);
        e.reset();
        const size_t N = 1 << 16;
        Buf L(N, 0.0f), R(N, 0.0f);
        L[0] = 1.0f;
        R[0] = 1.0f;
        run(e, L, R, 512);
        double b0[4], a1[4], a2[4];
        for (int i = 0; i < 4; ++i) ed::designSplit(ed::kXoverDefHz[i], ed::kSplitQ[i], fs, b0[i], a1[i], a2[i]);
        double maxMagDb = 0.0, maxPhaseErr = 0.0;
        for (int k = 0; k <= 160; ++k)
        {
            const double hz = 10.0 * std::pow(fs / 2.0 / 10.0, k / 160.0) * (k == 160 ? 0.9999 : 1.0);
            const double w = 2.0 * ed::kPi * hz / fs;
            const std::complex<double> H = dft(L, w);
            std::complex<double> ap = 1.0;
            for (int i = 0; i < 4; ++i) ap *= bq(a2[i], a1[i], 1.0, a1[i], a2[i], w);
            maxMagDb = std::max(maxMagDb, std::fabs(toDb(std::abs(H))));
            maxPhaseErr = std::max(maxPhaseErr, std::abs(H - ap));
        }
        check(maxMagDb < 0.01 && maxPhaseErr < 1e-5 && L == R,
              fmt("S1  flat sum at %.0f Hz: |H| flat 10 Hz..fs/2, phase = AP1 AP2 AP3 AP4", fs),
              fmt("max |H| deviation %.2e dB, max |H - AP| %.1e", maxMagDb, maxPhaseErr));
    }

    // ---------------------------------------------------------------- S2 reconstruction
    {
        const double fs = 44100.0;
        ed::SplitCoefs k;
        const float xo[4] = { 38.0f, 121.0f, 801.0f, 1253.0f };
        double f[4];
        ed::orderCrossovers(xo, f);
        for (int i = 0; i < 4; ++i) ed::designSplit(f[i], ed::kSplitQ[i], fs, k.b0[i], k.a1[i], k.a2[i]);
        double c80[80];
        for (int s = 0; s < 16; ++s) refSectionCoefs(s, k.b0, k.a1, k.a2, c80 + 5 * s);
        ed::Crossover xo2;
        RCross lit;
        RBiquad ap[4];
        std::mt19937 rng(5);
        std::normal_distribution<double> nd(0.0, 0.3);
        double maxRec = 0.0, maxLit = 0.0;
        for (int n = 0; n < 200000; ++n)
        {
            const double x = nd(rng);
            const double in[2] = { x, -0.5 * x };
            double band[5][2], ref[5];
            xo2.process(k, in, band);
            lit.process(c80, x, ref);
            double sum = 0.0, cas = x;
            for (int b = 0; b < 5; ++b) { sum += band[b][0]; maxLit = std::max(maxLit, std::fabs(band[b][0] - ref[b])); }
            for (int i = 0; i < 4; ++i) { const double c[5] = { 1.0, k.a1[i], k.a2[i], k.a2[i], k.a1[i] }; cas = ap[i].tick(c, cas); }
            maxRec = std::max(maxRec, std::fabs(sum - cas));
        }
        check(maxRec < 1e-9, "S2  reconstruction: sum of bands = AP1 AP2 AP3 AP4 x (double)", fmt("max error %.1e", maxRec));
        check(maxLit < 1e-12, "S2b crossover tree = the literal 16-section DF-I loop", fmt("max error %.1e", maxLit));
    }

    // ---------------------------------------------------------------- S3 split filters
    {
        double worst = 0.0;
        for (double fs : { 44100.0, 48000.0, 96000.0 })
            for (int i = 0; i < 4; ++i)
                for (double fx : { ed::kXoverDefHz[i], 20.0, 1000.0, 15000.0 })
                {
                    double b0, a1, a2;
                    ed::designSplit(fx, ed::kSplitQ[i], fs, b0, a1, a2);
                    const double g = std::abs(bq(b0, 2 * b0, b0, a1, a2, 2.0 * ed::kPi * 0.9375 * fx / fs));
                    worst = std::max(worst, std::fabs(toDb(g) - toDb(std::sqrt(0.5))));
                }
        check(worst < 0.01, "S3  each LP_i is -3 dB at 0.9375 f_i (all Q, 20 Hz..15 kHz, 44.1/48/96 kHz)", fmt("max error %.1e dB", worst));
    }

    // ---------------------------------------------------------------- S4 soft law
    {
        const double g1 = ed::softLawExact(1.0), g01 = ed::softLawExact(0.1), g001 = ed::softLawExact(0.01);
        const double slope1 = (toDb(1.0 * g1) - toDb(0.1 * g01)) / 20.0;
        const double slope2 = (toDb(10.0 * ed::softLawExact(10.0)) - toDb(1.0 * g1)) / 20.0;
        check(std::fabs(toDb(g1) + 12.6) < 0.05 && std::fabs(g01 - 1.47) < 0.01 && std::fabs(g001 - 9.3) < 0.1,
              "S4  soft law: g(1) = -12.6 dB, g(0.1) = 1.47, g(0.01) = 9.3",
              fmt("g(1) = %.2f dB, g(0.1) = %.3f, g(0.01) = %.2f", toDb(g1), g01, g001));
        check(std::fabs(slope1 - 0.2) < 0.005 && std::fabs(slope2 - 0.2) < 0.001, "S4b 5:1 slope above the knee",
              fmt("slope %.4f (0.1..1), %.4f (1..10)", slope1, slope2));
        ed::SoftLawTable t;
        t.build();
        double worst = 0.0;
        for (int k = 0; k <= 20000; ++k)
        {
            const double u = std::pow(10.0, -7.0 + 10.0 * k / 20000.0);
            const float v = (float)(u * u * u) * ed::kInvSoftT;
            const double g = t(1.0f + std::min(v, 1e30f));
            worst = std::max(worst, std::fabs(g / ed::softLawExact(u) - 1.0));
        }
        check(worst < 2e-6, "S4c soft-law table vs exact formula, |xn| 1e-7..1e3", fmt("max relative error %.1e", worst));

        // Through the module: DC into band A (Band Gain 48, Direct Off, Punch 5 -> Wet 0 dB).
        const double fs = 44100.0, dc = 0.5;
        EnhancerSettings s = onSettings();
        s.gain[0] = 48.0f; s.direct = -48.0f; s.punch = 5.0f;
        Enhancer e;
        e.setSettings(s);
        e.prepare(fs, 256);
        e.reset();
        Buf L((size_t)(4 * fs), (float)dc), R((size_t)(4 * fs), (float)dc);   // the gain falls at 160 ms: 4 s to settle
        run(e, L, R);
        const double xn = dc / (dc + 1.0 / dbg(50.0));
        const double expect = dbg(-10.0) * ed::softLawExact(xn);
        const double got = L.back() / dc;
        check(std::fabs(toDb(got) - toDb(expect)) < 0.05, "S4d steady state at |xn| = 1: gain = soft law (-12.6 dB) x post (-10 dB)",
              fmt("measured %.2f dB, expected %.2f dB", toDb(got), toDb(expect)));
    }

    // ---------------------------------------------------------------- S5 punch table
    {
        const bool ok = std::fabs(ed::punchWetDb(3.0) + 2.0) < 1e-12 && std::fabs(ed::punchWetDb(0.0) + 15.0) < 1e-12
                     && std::fabs(ed::punchWetDb(5.0)) < 1e-12 && std::fabs(ed::punchWetDb(4.5) + 0.5) < 1e-12
                     && std::fabs(ed::punchWetDb(0.15) + 12.65) < 1e-9;
        Enhancer e;
        e.prepare(44100.0, 256);
        e.setSettings(onSettings());
        check(ok && std::fabs(toDb(e.wetGain()) + 2.0) < 1e-4, "S5  Punch table: wet -2 dB at 3, -15 dB at 0, 0 dB at 5 (and between)",
              fmt("module wet at Punch 3: %.3f dB", toDb(e.wetGain())));
    }

    // ---------------------------------------------------------------- S6 band gain
    {
        const bool law = std::fabs(toDb(ed::bandPostGain(48.0, false)) + 10.0) < 1e-9 && ed::bandPostGain(0.0, false) == 0.0
                      && ed::bandPostGain(48.0, true) == 0.0 && std::fabs(toDb(ed::bandPostGain(0.1, false)) + 57.9) < 1e-9;
        // Direct Off, every Band Gain 0: the output is exactly silent.
        EnhancerSettings s = onSettings();
        s.direct = -48.0f;
        Enhancer e;
        e.setSettings(s);
        e.prepare(44100.0, 256);
        e.reset();
        Buf L = noise(44100, 0.5, 1), R = noise(44100, 0.5, 2);
        run(e, L, R);
        check(law && peak(L) == 0.0 && peak(R) == 0.0, "S6  Band Gain: 48 -> post -10 dB, 0 -> silent enhancement (exactly)",
              fmt("post(48) = %.2f dB; output peak with Direct Off %.1e", toDb(ed::bandPostGain(48.0, false)), std::max(peak(L), peak(R))));
    }

    // ---------------------------------------------------------------- S7 width
    {
        double a, c;
        ed::widthCoefs(1.0, a, c);
        bool identity = a == 1.0 && c == 0.0;
        std::mt19937 rng(9);
        std::uniform_real_distribution<double> u(-1.0, 1.0);
        for (int i = 0; i < 10000 && identity; ++i)
        {
            const double l = u(rng), r = u(rng);
            identity = (a * l + c * r) == l && (a * r + c * l) == r;
        }
        double a3, c3;
        ed::widthCoefs(3.0, a3, c3);
        // W = 0 through the module: L and R identical, enhancement included.
        EnhancerSettings s = onSettings();
        for (int b = 0; b < 5; ++b) { s.width[b] = 0.0f; s.gain[b] = 30.0f + 3.0f * b; }
        Enhancer e;
        e.setSettings(s);
        e.prepare(48000.0, 256);
        e.reset();
        Buf L = drums(48000, 48000.0, 3), R = noise(48000, 0.3, 4);
        run(e, L, R);
        check(identity && L == R && std::fabs(a3 - 1.633) < 0.001 && std::fabs(c3 + 0.816) < 0.001,
              "S7  width: W=0 -> L = R (bit-exact), W=1 -> identity (bit-exact), W=3 -> a 1.633, c -0.816",
              fmt("W=3: a = %.4f, c = %.4f", a3, c3));
    }

    // ---------------------------------------------------------------- S8 gate
    {
        const double fs = 44100.0;
        EnhancerSettings s = onSettings();
        for (int b = 0; b < 5; ++b) s.gain[b] = 40.0f;
        const float cA = (float)ed::msToCoef(3.0, fs);
        const double hi = 100.0 - 75.0 * cA + 1e-3;
        auto gsRange = [](const Enhancer& e, double& lo, double& hiv) {
            lo = 1e9; hiv = -1e9;
            for (int b = 0; b < 5; ++b) for (int c = 0; c < 2; ++c) { lo = std::min(lo, (double)e.enhancerGain(b, c)); hiv = std::max(hiv, (double)e.enhancerGain(b, c)); }
        };
        double lo1, hi1, lo2, hi2, lo3, hi3;
        {
            Enhancer e; e.setSettings(s); e.prepare(fs, 256); e.reset();
            Buf L = noise((size_t)(0.7 * fs), 0.1, 7), R = noise((size_t)(0.7 * fs), 0.1, 8);
            for (size_t i = (size_t)(0.5 * fs); i < L.size(); ++i) L[i] = R[i] = 0.0f;   // 200 ms of silence
            run(e, L, R);
            gsRange(e, lo1, hi1);
        }
        {
            Enhancer e; e.setSettings(s); e.prepare(fs, 256); e.reset();
            Buf L = noise((size_t)(0.7 * fs), 0.1, 7), R = noise((size_t)(0.7 * fs), 0.1, 8);
            Buf q = noise(L.size(), dbg(-80.0), 9);
            for (size_t i = (size_t)(0.5 * fs); i < L.size(); ++i) L[i] = R[i] = q[i];   // -80 dBFS
            run(e, L, R);
            gsRange(e, lo2, hi2);
        }
        {
            Enhancer e; e.setSettings(s); e.prepare(fs, 256); e.reset();
            Buf L = noise((size_t)(0.7 * fs), 0.1, 7), R = noise((size_t)(0.7 * fs), 0.1, 8);
            Buf q = noise(L.size(), dbg(-50.0), 9);
            for (size_t i = (size_t)(0.5 * fs); i < L.size(); ++i) L[i] = R[i] = q[i];   // -50 dBFS: open
            run(e, L, R);
            gsRange(e, lo3, hi3);
        }
        check(lo1 >= 25.0 && hi1 <= hi && lo2 >= 24.5 && hi2 <= hi, "S8  gate: 200 ms below -70 dBFS -> every band gain sits at 25",
              fmt("silence: %.2f..%.2f; -80 dBFS: %.2f..%.2f", lo1, hi1, lo2, hi2));
        check(std::fabs(lo3 - 25.0) > 1.0 || std::fabs(hi3 - 25.0) > 1.0, "S8b gate open at -50 dBFS (gains move freely)",
              fmt("range %.2f..%.2f", lo3, hi3));
    }

    // ---------------------------------------------------------------- S9 solo
    {
        const double fs = 44100.0;
        const size_t n = (size_t)fs;
        Buf srcL = drums(n, fs, 21), srcR = noise(n, 0.2, 22);
        // (a) gains 0, solo C: output = band C of the crossover.
        EnhancerSettings s = onSettings();
        s.solo[2] = true;
        Enhancer e; e.setSettings(s); e.prepare(fs, 256); e.reset();
        Buf L = srcL, R = srcR;
        run(e, L, R);
        ed::SplitCoefs k;
        for (int i = 0; i < 4; ++i) ed::designSplit(ed::kXoverDefHz[i], ed::kSplitQ[i], fs, k.b0[i], k.a1[i], k.a2[i]);
        ed::Crossover xo;
        double err = 0.0, lvl = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double x[2] = { srcL[i], srcR[i] };
            double band[5][2];
            xo.process(k, x, band);
            err = std::max(err, std::max(std::fabs(L[i] - band[2][0]), std::fabs(R[i] - band[2][1])));
            lvl = std::max(lvl, std::fabs(band[2][0]));
        }
        // (b) gains on, solo C: other bands' gains, widths and bypass change nothing.
        EnhancerSettings s1 = onSettings(), s2;
        for (int b = 0; b < 5; ++b) s1.gain[b] = 36.0f;
        s1.solo[2] = true;
        s2 = s1;
        for (int b : { 0, 1, 3, 4 }) { s2.gain[b] = 48.0f; s2.width[b] = 3.0f; s2.bypass[b] = (b & 1) != 0; }
        Enhancer e1, e2;
        e1.setSettings(s1); e1.prepare(fs, 256); e1.reset();
        e2.setSettings(s2); e2.prepare(fs, 256); e2.reset();
        Buf L1 = srcL, R1 = srcR, L2 = srcL, R2 = srcR;
        run(e1, L1, R1);
        run(e2, L2, R2);
        double diffEnh = 0.0;
        for (size_t i = 0; i < n; ++i) diffEnh = std::max(diffEnh, (double)std::fabs(L1[i] - L[i]));
        check(err < 2e-7 * std::max(1.0, lvl) && L1 == L2 && R1 == R2 && diffEnh > 1e-3,
              "S9  solo C: output = band C only (direct + enhanced), other bands have no effect",
              fmt("direct-only error %.1e; enhancement adds up to %.3f; other-band changes: ", err, diffEnh) +
              (L1 == L2 && R1 == R2 ? "none (bit-exact)" : "DIFFER"));
    }

    // ---------------------------------------------------------------- S10 bypass / power
    {
        const double fs = 44100.0;
        const size_t n = (size_t)(1.0 * fs), sw = (size_t)(0.3 * fs);
        Buf src = sines(n, fs, { { 100.0, 0.3 }, { 3000.0, 0.2 } });
        EnhancerSettings s = onSettings();
        for (int b = 0; b < 5; ++b) s.gain[b] = 40.0f;
        // Steady-state step sizes for the click test.
        auto maxStep = [](const Buf& b, size_t from, size_t to) {
            double m = 0.0;
            for (size_t i = std::max<size_t>(from, 1); i < to; ++i) m = std::max(m, (double)std::fabs(b[i] - b[i - 1]));
            return m;
        };
        Enhancer e; e.setSettings(s); e.prepare(fs, 128); e.reset();
        Buf L = src, R = src;
        run(e, L, R, 128, 0, sw);
        const double stepOn = maxStep(L, sw / 2, sw);
        s.enabled = false;
        e.setSettings(s);
        run(e, L, R, 128, sw, n);
        size_t dryAt = n;
        for (size_t i = n; i-- > sw;) { if (L[i] != src[i] || R[i] != src[i]) { dryAt = i + 1; break; } }
        const double fadeMs = 1000.0 * (double)(dryAt - sw) / fs;
        const double stepOff = std::max(maxStep(src, sw, n), stepOn);
        const double stepFade = maxStep(L, sw - 1, dryAt + 10);
        check(std::fabs(fadeMs - 161.2) < 3.0, "S10 bypass: crossfade reaches dry (bit-exact) after about 160 ms", fmt("%.1f ms", fadeMs));
        check(stepFade <= 1.05 * stepOff, "S10b switching off is click-free", fmt("max step %.4f vs steady %.4f", stepFade, stepOff));
        // Fully off: the next block is untouched.
        Buf L2 = noise(4096, 0.5, 31), R2 = noise(4096, 0.5, 32), cL = L2, cR = R2;
        run(e, L2, R2, 333);
        check(L2 == cL && R2 == cR, "S10c off = input untouched (latency 0), bit-exact");
        // Switching on from fully off: clean start (silence in -> exactly silence out) and click-free.
        s.enabled = true;
        e.setSettings(s);
        Buf z(8192, 0.0f), z2(8192, 0.0f);
        run(e, z, z2);
        Buf L3 = src, R3 = src;
        const size_t on = (size_t)(0.25 * fs), onEnd = (size_t)(0.45 * fs);
        s.enabled = false; e.setSettings(s); run(e, L3, R3, 128, 0, on);    // fade out fully
        s.enabled = true;  e.setSettings(s); run(e, L3, R3, 128, on, n);    // and back in
        // The wet signal fading in is the module's own onset from cleared state: a fresh module
        // started at the same sample. Click-free = no step beyond that onset's or the dry input's,
        // and once the fade has ended the output is exactly the fresh start (state was cleared).
        Enhancer fresh; fresh.setSettings(s); fresh.prepare(fs, 128); fresh.reset();
        Buf L4 = src, R4 = src;
        run(fresh, L4, R4, 128, on, n);
        const double stepIn = maxStep(L3, on - 1, onEnd), stepRef = std::max(maxStep(L4, on, onEnd), maxStep(src, on, onEnd));
        bool same = true;
        for (size_t i = on + (size_t)(0.17 * fs); i < n; ++i) same = same && L3[i] == L4[i] && R3[i] == R4[i];
        check(peak(z) == 0.0 && peak(z2) == 0.0 && stepIn <= 1.05 * stepRef && same,
              "S10d switching on from fully off: state cleared (= a fresh start once faded in), click-free",
              fmt("max step %.4f vs onset / dry %.4f", stepIn, stepRef));
    }

    // ---------------------------------------------------------------- S11 latency
    {
        Enhancer e;
        e.setSettings(onSettings());
        e.prepare(44100.0, 256);
        e.reset();
        Buf L(64, 0.0f), R(64, 0.0f);
        L[0] = R[0] = 1.0f;
        run(e, L, R, 64);
        double b0, a1, a2, prod = 1.0;
        for (int i = 0; i < 4; ++i) { ed::designSplit(ed::kXoverDefHz[i], ed::kSplitQ[i], 44100.0, b0, a1, a2); prod *= a2; }
        check(e.latency() == 0 && L[0] != 0.0f && std::fabs(L[0] - prod) < 1e-6, "S11 latency 0: the impulse response starts at sample 0",
              fmt("out[0] = %.6f (product of the all-passes' a2: %.6f)", L[0], prod));
    }

    // ---------------------------------------------------------------- unoptimised model (Ref)
    for (double fs : { 44100.0, 96000.0 })
    {
        const size_t n = (size_t)(2.0 * fs);
        Buf srcL = drums(n, fs, 41), srcR = drums(n, fs, 42);
        for (size_t i = 0; i < n; ++i) srcR[i] = 0.6f * srcR[i] + 0.3f * srcL[i];
        EnhancerSettings a = onSettings();
        a.xover[0] = 60.0f; a.xover[1] = 250.0f; a.xover[2] = 1800.0f; a.xover[3] = 7000.0f;
        const float gains[5] = { 35.9f, 12.0f, 21.8f, 34.6f, 31.8f }, widths[5] = { 0.4f, 1.0f, 1.6f, 2.5f, 3.0f };
        for (int b = 0; b < 5; ++b) { a.gain[b] = gains[b]; a.width[b] = widths[b]; }
        a.punch = 1.5f; a.direct = -3.1f; a.input = 2.0f; a.output = -2.2f;
        EnhancerSettings b2 = a;    // a second scene, switched to after 1 s (exercises every smoother and the hold)
        b2.xover[0] = 120.0f; b2.xover[2] = 900.0f; b2.gain[1] = 40.0f; b2.width[0] = 2.0f; b2.bypass[3] = true;
        b2.punch = 0.4f; b2.direct = -12.0f; b2.solo[0] = false; b2.input = -4.0f; b2.output = 3.0f;
        Enhancer e; e.setSettings(a); e.prepare(fs, 200); e.reset();
        Ref r(fs);
        Buf L = srcL, R = srcR, rL = srcL, rR = srcR;
        const size_t half = n / 2 / 200 * 200;    // the scene switch falls on a block boundary for both
        {
            mpc::ScopedDenormalsOff ftz;
            for (size_t p = 0; p < n; p += 200)
            {
                const int m = (int)std::min<size_t>(200, n - p);
                const EnhancerSettings& s = p < half ? a : b2;
                e.setSettings(s);
                e.process(L.data() + p, R.data() + p, m);
            }
        }
        runRef(r, a, rL, rR, 200, 0, half);
        runRef(r, b2, rL, rR, 200, half, n);
        double err = 0.0;
        for (size_t i = 0; i < n; ++i) err = std::max(err, (double)std::max(std::fabs(L[i] - rL[i]), std::fabs(R[i] - rR[i])));
        const double pk = std::max(peak(rL), peak(rR));
        check(err < 1e-4 * pk, fmt("REF module = unoptimised model at %.0f Hz (two scenes, every smoother moving)", fs),
              fmt("max error %.1e (%.0f dB below the peak)", err, toDb(err / pk)));
    }

    // ---------------------------------------------------------------- defaults: transparent
    {
        const double fs = 44100.0;
        Buf L = drums((size_t)(2 * fs), fs, 51), R = noise((size_t)(2 * fs), 0.25, 52), iL = L, iR = R;
        Enhancer e; e.setSettings(onSettings()); e.prepare(fs, 256); e.reset();
        run(e, L, R);
        const double dL = toDb(rms(L) / rms(iL)), dR = toDb(rms(R) / rms(iR));
        check(std::fabs(dL) < 0.01 && std::fabs(dR) < 0.01 && !e.enhancementActive(),
              "DEF defaults (module on): level unchanged (all-pass only), enhancement path idle",
              fmt("RMS change L %+.4f dB, R %+.4f dB; peak %+.2f dB", dL, dR, toDb(peak(L) / peak(iL))));
    }

    // ---------------------------------------------------------------- crossover ordering
    {
        std::mt19937 rng(61);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        bool ok = true;
        double minRatio = 1e9;
        for (int t = 0; t < 100000; ++t)
        {
            float in[4];
            for (float& v : in)
            {
                const double r = u(rng);
                v = r < 0.05 ? 15.625f : (r > 0.95 ? 21357.437f : (float)(15.625 * std::pow(21357.437 / 15.625, u(rng))));
            }
            if (t % 7 == 0) in[1] = in[0];
            if (t % 11 == 0) in[3] = in[2] = in[1];
            double f[4];
            ed::orderCrossovers(in, f);
            for (int i = 0; i < 4; ++i) ok = ok && f[i] >= 15.625 * 0.9999999 && f[i] <= 21357.437 * 1.0000001 && std::isfinite(f[i]);
            for (int i = 1; i < 4; ++i) { minRatio = std::min(minRatio, f[i] / f[i - 1]); ok = ok && f[i] > f[i - 1]; }
        }
        const float sorted[4] = { 20.0f, 300.0f, 2000.0f, 12000.0f };
        double f[4];
        ed::orderCrossovers(sorted, f);
        const bool same = f[0] == 20.0 && f[1] == 300.0 && f[2] == 2000.0 && f[3] == 12000.0;
        check(ok && minRatio >= 1.005 * 0.9999999 && same, "XO  crossovers in any order -> strictly increasing (>= 0.5 % apart), in range",
              fmt("min neighbour ratio %.5f; values in order unchanged: ", minRatio) + (same ? "yes" : "NO"));
    }

    // ---------------------------------------------------------------- punch quantisation / hold
    {
        const double fs = 44100.0;
        const size_t n = (size_t)fs;
        Buf src = drums(n, fs, 71);
        EnhancerSettings s = onSettings();
        for (int b = 0; b < 5; ++b) s.gain[b] = 40.0f;
        Enhancer e1, e2, e3;
        for (Enhancer* e : { &e1, &e2, &e3 }) { e->setSettings(s); e->prepare(fs, 256); e->reset(); }
        Buf L1 = src, R1 = src, L2 = src, R2 = src, L3 = src, R3 = src;
        run(e1, L1, R1, 256, 0, n / 2);
        run(e2, L2, R2, 256, 0, n / 2);
        run(e3, L3, R3, 256, 0, n / 2);
        EnhancerSettings s2 = s; s2.punch = 3.04f;          // same 0.1 step
        EnhancerSettings s3 = s; s3.punch = 3.1f;           // next step: hold
        e2.setSettings(s2);
        e3.setSettings(s3);
        const float before = e3.enhancerGain(2, 0);
        run(e1, L1, R1, 256, n / 2, n);
        run(e2, L2, R2, 256, n / 2, n);
        Buf one(1, src[n / 2]), oneR(1, src[n / 2]);
        { mpc::ScopedDenormalsOff ftz; e3.process(one.data(), oneR.data(), 1); }
        const float after = e3.enhancerGain(2, 0);
        check(L1 == L2 && R1 == R2 && std::fabs(after / before - 1.0f / (float)ed::msToCoef(20.0, fs)) < 1e-5,
              "PUN Punch: moves inside one 0.1 ms step change nothing; a step starts the hold (gain x 1/cRmp)",
              fmt("gs %.4f -> %.4f", before, after));
    }

    // ---------------------------------------------------------------- robustness
    {
        bool finite = true, bounded = true, decays = true;
        double worstPeak = 0.0, worstTail = 0.0;
        std::mt19937 rng(81);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        std::uniform_int_distribution<int> blk(1, 512);
        auto randomSettings = [&](int mode) {
            EnhancerSettings s = onSettings();
            auto pick = [&](float lo, float hi) { return mode == 0 ? lo : (mode == 1 ? hi : lo + (hi - lo) * u(rng)); };
            s.input = pick(-18, 18); s.output = pick(-18, 18);
            for (int i = 0; i < 4; ++i) s.xover[i] = pick(15.625f, 21357.437f);
            for (int b = 0; b < 5; ++b)
            {
                s.gain[b] = pick(0, 48); s.width[b] = pick(0, 3);
                s.solo[b] = mode == 1 ? true : (mode == 0 ? false : u(rng) < 0.15f);
                s.bypass[b] = mode == 1 ? true : (mode == 0 ? false : u(rng) < 0.15f);
            }
            s.punch = pick(0, 5); s.direct = pick(-48, 0);
            s.enabled = mode == 2 ? u(rng) < 0.9f : true;
            return s;
        };
        for (double fs : { 44100.0, 48000.0, 96000.0 })
            for (int mode : { 0, 1, 2, 3, 4 })     // all min, all max, random every block, max gains, max gains/no bypass
            {
                Enhancer e;
                EnhancerSettings s = randomSettings(mode < 3 ? mode : 1);
                if (mode >= 3) { for (int b = 0; b < 5; ++b) { s.solo[b] = false; s.bypass[b] = mode == 3 ? (b == 2) : false; } s.punch = mode == 3 ? 0.0f : 5.0f; }
                e.setSettings(s);
                e.prepare(fs, 512);
                e.reset();
                const size_t n = (size_t)(3.0 * fs), loud = (size_t)(1.5 * fs);
                Buf L = noise(n, 1.0, 90 + mode), R = drums(n, fs, 91);
                for (size_t i = 0; i < n; i += 4410) L[i] = (i / 4410) % 2 ? 1.0f : -1.0f;
                for (size_t i = loud; i < n; ++i) L[i] = R[i] = 0.0f;
                mpc::ScopedDenormalsOff ftz;
                for (size_t p = 0; p < n;)
                {
                    const int m = (int)std::min<size_t>((size_t)blk(rng), n - p);
                    if (mode == 2) { EnhancerSettings r = randomSettings(2); if (p >= loud) r.enabled = true; e.setSettings(r); }
                    e.process(L.data() + p, R.data() + p, m);
                    p += (size_t)m;
                }
                finite = finite && allFinite(L) && allFinite(R);
                const double pk = std::max(peak(L), peak(R));
                worstPeak = std::max(worstPeak, pk);
                bounded = bounded && pk < 2000.0;
                const double tail = std::max(peak(L, n - (size_t)(0.5 * fs)), peak(R, n - (size_t)(0.5 * fs)));
                worstTail = std::max(worstTail, tail);
                decays = decays && tail < 1e-5;
            }
        check(finite && bounded && decays,
              "ROB extremes and random settings every block, random blocks 1..512, 44.1/48/96 kHz: finite, bounded, decays",
              fmt("worst peak %.1f (input 0 dBFS, Input and Output +18 dB), worst tail after 1 s of silence %.1e", worstPeak, worstTail));
    }

    // ---------------------------------------------------------------- example settings (levels)
    {
        const double fs = 44100.0;
        struct Ex { const char* name; float xo[4]; float g[5]; float punch, direct, output; };
        const Ex ex[4] = {
            { "Neutral",          { 90, 500, 2594, 9310 }, { 0, 0, 0, 0, 0 },          3.0f,   0.0f,  0.0f },
            { "Vocal presence",   { 20, 20, 801, 1253 },   { 0, 0, 21.8f, 34.6f, 31.8f }, 0.1f, -3.1f, -2.2f },
            { "Kick body + click",{ 38, 121, 801, 1253 },  { 35.9f, 0, 0, 31, 31.8f },  3.8f,   0.0f, -2.2f },
            { "Parallel-only",    { 20, 20, 20, 4894 },    { 0, 0, 0, 33.8f, 37.1f },  0.2f, -48.0f,  0.0f },
        };
        Buf src = drums((size_t)(3 * fs), fs, 101);
        bool sane = true;
        std::string detail;
        for (const Ex& x : ex)
        {
            EnhancerSettings s = onSettings();
            for (int i = 0; i < 4; ++i) s.xover[i] = x.xo[i];
            for (int b = 0; b < 5; ++b) s.gain[b] = x.g[b];
            s.punch = x.punch; s.direct = x.direct; s.output = x.output;
            Enhancer e; e.setSettings(s); e.prepare(fs, 256); e.reset();
            Buf L = src, R = src;
            run(e, L, R);
            const double dr = toDb(rms(L, (size_t)fs) / rms(src, (size_t)fs)), dp = toDb(peak(L, (size_t)fs) / peak(src, (size_t)fs));
            sane = sane && allFinite(L) && std::fabs(dr) < 12.0 && dp < 12.0;
            char line[160];
            std::snprintf(line, sizeof line, "\n      %-18s RMS %+6.2f dB, peak %+6.2f dB (vs input)", x.name, dr, dp);
            detail += line;
        }
        check(sane, "LVL example settings give sane levels (drum loop)", detail);
    }

    // ---------------------------------------------------------------- binding
    {
        Host h;
        ep::Map m;
        ep::declare(h, m);
        std::set<std::string> ids, names;
        bool idsOk = true, namesOk = true, prefixOk = true;
        size_t longest = 0;
        for (int f = 0; f < ep::kNumFields; ++f)
        {
            const mpc::Param& p = h.param(m.index[f]);
            idsOk = idsOk && ids.insert(p.id).second;
            namesOk = namesOk && names.insert(p.name).second && p.name.size() <= 12;
            longest = std::max(longest, p.name.size());
            prefixOk = prefixOk && (f == ep::kOn ? p.id == "enh_on" && p.name == "Enh On" : p.id.rfind("en_", 0) == 0 && p.name.rfind("Enh ", 0) == 0);
            for (char c : p.id) prefixOk = prefixOk && (c == '_' || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'));
        }
        check(idsOk && namesOk && prefixOk && ids.size() == (size_t)ep::kNumFields,
              "BND ids unique (en_ prefix, enh_on), names unique and <= 12 characters ('Enh ...')", fmt("%.0f fields, longest name %.0f", ep::kNumFields, (double)longest));

        const char* taken[] = { "Echo Mix", "Echo Input", "Echo Output", "Slap Time", "Slap Sync", "Slap Div", "Tape Speed", "Slap Fbk",
                                "Slap HP", "Slap Damp", "Slap Level", "Slap Mod", "Slap>Plate", "Slap>Out", "Send Plate", "Send Out",
                                "Slap Mute", "Slap Solo", "Pre-Delay", "Plate RT", "RT Low", "RT High", "Plate HP", "Plate Damp",
                                "Plate Level", "Plate Mod", "Plate Mute", "Plate Solo", "Echo", "Echo Time", "Filter", "Resonance",
                                "Filter On", "Filter Hz", "Amount", "Mix", "Input", "Output", "Width", "Bass Amount", "Mid Comp", "Exciter",
                                "Presence", "Exc Attack", "High Shelf", "Exc Width", "Harm Input", "Clip Drive", "Harm Output" };
        bool clash = false;
        for (const char* t : taken) clash = clash || names.count(t) > 0;
        check(!clash, "BND no name clashes with the other modules' parameters");

        // Defaults agree with EnhancerSettings; each field maps to exactly its own member.
        const EnhancerSettings def;
        bool defOk = true, mapOk = true;
        std::string bad;
        for (int f = 0; f < ep::kNumFields; ++f)
        {
            const mpc::Param& p = h.param(m.index[f]);
            if (std::fabs(settingOf(ep::settings(h, m), f) - p.def) > 1e-3f * (1.0f + std::fabs(p.def)) || std::fabs(settingOf(def, f) - p.def) > 1e-6f)
            { defOk = false; bad += " def:" + p.id; }
        }
        for (int f = 0; f < ep::kNumFields; ++f)
        {
            Host h2;
            ep::Map m2;
            ep::declare(h2, m2);
            const mpc::Param& p = h2.param(m2.index[f]);
            const float v = p.kind == mpc::Param::Kind::Bool ? (p.def > 0.5f ? 0.0f : 1.0f) : (p.def == p.min ? p.max : p.min);
            h2.set(m2.index[f], v);
            const EnhancerSettings s = ep::settings(h2, m2);
            for (int g = 0; g < ep::kNumFields; ++g)
            {
                const float want = g == f ? v : settingOf(def, g);
                if (std::fabs(settingOf(s, g) - want) > 1e-3f * (1.0f + std::fabs(want))) { mapOk = false; bad += " map:" + p.id; }
            }
        }
        check(defOk && mapOk, "BND settings() maps every field to its own member; defaults agree with EnhancerSettings", bad);

        // Value text.
        std::string t1, t2, t3, t4, t5, t6, t7;
        const bool f1 = ep::format(ep::kGainA, 0.0f, t1), f2 = ep::format(ep::kGainB, 21.8f, t2), f3 = ep::format(ep::kDirect, -48.0f, t3);
        const bool f4 = ep::format(ep::kXover4, 9310.0f, t4), f5 = ep::format(ep::kWidthC, 0.0f, t5), f6 = ep::format(ep::kPunch, 3.04f, t6);
        const bool f7 = ep::format(ep::kOutput, -2.2f, t7);
        std::string dummy;
        const bool fOn = ep::format(ep::kOn, 1.0f, dummy), fSolo = ep::format(ep::kSoloA, 1.0f, dummy);
        const bool fmtOk = f1 && t1 == "Off" && f2 && t2 == "21.8 dB" && f3 && t3 == "Off" && f4 && t4 == "9.31 kHz" && f5 && t5 == "Mono"
                        && f6 && t6 == "3.0 ms" && f7 && t7 == "-2.2 dB" && !fOn && !fSolo;
        check(fmtOk, "BND value text", t1 + ", " + t2 + ", " + t3 + ", " + t4 + ", " + t5 + ", " + t6 + ", " + t7);

        // Width knob: centre = 1.0, ends 0 and 3.
        const mpc::Param& pw = h.param(m.index[ep::kWidthA]);
        check(std::fabs(pw.toPlain(0.5f) - 1.0f) < 1e-4f && pw.toPlain(0.0f) == 0.0f && std::fabs(pw.toPlain(1.0f) - 3.0f) < 1e-6f,
              "BND width knob: centre = 1.00 (as the quadratic law u + 2u^2), ends 0 and 3", fmt("toPlain(0.25) = %.3f (quadratic law 0.375)", pw.toPlain(0.25f)));
    }

    // ---------------------------------------------------------------- CPU
    {
        EnhancerSettings def = onSettings();
        const double tDef = cpuNs(def, 10.0, [](Enhancer&, int) {});
        EnhancerSettings full = onSettings();
        for (int b = 0; b < 5; ++b) { full.gain[b] = 40.0f; full.width[b] = 0.5f + 0.5f * b; }
        const double tFull = cpuNs(full, 10.0, [](Enhancer&, int) {});
        EnhancerSettings two = onSettings();     // a typical setting: two bands enhanced, widths as is
        two.gain[3] = 33.8f; two.gain[4] = 37.1f;
        const double tTwo = cpuNs(two, 10.0, [](Enhancer&, int) {});
        // Worst: all bands, widths, and every smoother moving all the time (crossovers swept,
        // widths, gains, Input and Direct changing, Punch stepping so the hold runs). No solo:
        // soloing makes the other bands skip their lanes.
        const double tWorst = cpuNs(full, 10.0, [full](Enhancer& e, int k) {
            EnhancerSettings s = full;
            const double ph = 0.05 * k;
            for (int i = 0; i < 4; ++i) s.xover[i] = (float)(ed::kXoverDefHz[i] * std::pow(2.0, std::sin(ph + i)));
            for (int b = 0; b < 5; ++b) { s.width[b] = (float)(1.5 + 1.4 * std::sin(0.7 * ph + b)); s.gain[b] = (float)(30.0 + 18.0 * std::sin(0.3 * ph + b)); }
            s.punch = (float)(0.1 * ((k / 3) % 50));
            s.input = (float)(6.0 * std::sin(0.11 * ph));
            s.direct = (float)(-6.0 - 6.0 * std::sin(0.13 * ph));
            e.setSettings(s);
        });
        EnhancerSettings off;
        const double tOff = cpuNs(off, 10.0, [](Enhancer&, int) {});
        check(cpuBudget(tDef <= 150.0 && tTwo <= 150.0 && tFull <= 150.0 && tWorst <= 150.0), "CPU ns per stereo frame (44.1 kHz, 256-frame blocks, this machine)",
              fmt("defaults %.1f, two bands on %.1f, all bands on %.1f", tDef, tTwo, tFull) + fmt(", worst (all moving) %.1f, off %.2f", tWorst, tOff));
    }

    std::printf("\nResult: %s (%d failure%s)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures, g_failures == 1 ? "" : "s");
    return g_failures == 0 ? 0 : 1;
}

// echo.h - Auxiox ECHO module (shared by every Auxiox plugin): a tape-style slap delay feeding a plate reverb.
//
// SPDX-License-Identifier: MIT
//
// Signal flow per sample, both channels:
//
//   x = in * Input
//   SLAP   x ─► delay line (time, sync, wow LFO; feedback through a 16 kHz low-pass)
//            ─► tape low-pass (7.5 ips 4 kHz, 15 ips 2.5 kHz, 30 ips flat) and -12 dB trim
//            ─► Slap HP / LP                                                 = s
//   PLATE  s * slap->plate + x * dry->plate ─► pre-delay ─► RT Low / RT High pre-shelves
//            ─► plate engine (6-line feedback network + 20-tap early reflections)
//            ─► fixed tone EQ (9 bands, +1 dB) and colour EQ (2 bells)
//            ─► Plate HP / LP (two sections each) ─► Plate Level ─► chorus (Plate Mod) = c
//          The engine takes the mono sum of its input, and everything from the pre-delay to Plate
//          HP / LP is linear and time-invariant, so it all runs once, in mono, BEFORE the engine:
//          the same result as running them after the engine in stereo, at half the filtering cost.
//   DELAY  (Athanor; off by default) a second line on the slap's engine (TapeLine): its own time or
//            sync, tape speed, feedback, wow, HP / damping, and ping-pong (the left line takes the
//            mono input, each line feeds back into the other)                  = dl
//          dl joins the plate's input (delay->plate) and the wet sum (delay->out) like the slap.
//   OUT    wet = c + s * slap->out (+ dl * delay->out);  y = (wet * Mix + x * (1 - Mix)) * make-up(Mix)
//          y = clip(y, threshold(Input));  out = y * Output
//
// Line power (Athanor's chain blocks): slapOn, delayOn and plateOn silence a line like its mute does;
// the defaults (slap and plate on, delay off) are the classic ECHO, bit-exact.
//
// Zero latency: the dry path is the input itself. The module has a power switch (30 ms
// crossfade); off, it is bypassed bit-exactly and costs nothing.
//
// Design choices:
//   * Slap LFO: centred, d = time + depth * sin; L and R share one phase.
//   * Slap feedback: independent L / R loops. A soft ceiling above +6 dBFS inside the loop
//     keeps 100 % feedback from running away; below it the loop is linear.
//   * Plate engine kernel: one delay line per network line, tapped at the split point for the
//     output and at its end for the feedback. The input is injected before the two diffusion
//     stages (injected after them, it would leave the shortest line undiffused one sample later
//     and sound like a discrete echo, not a plate). Each diffusion stage is a
//     Schroeder all-pass per line (length disp_k, coefficient 0.596 / 0.421) followed by the full
//     orthogonal matrix, with no "density blend" of v and M v (a 0.29 / 0.71 blend is not energy
//     preserving and would shorten the decay below the set RT). The losses are the A_i gains and
//     the damping shelves (setDecay).
//   * Early reflections: taps n = 1..20 (t_0 is left out: it would be an undiffused copy of the
//     pre-delayed input); A taps (left) alternate +,-,..., B taps (right) -,+,...; the two
//     diffusion stages are stereo all-passes (1.5 ms and 9 ms, coefficient 1/sqrt 3, output
//     scaled by the absorption gain) each followed by a 45 degree L/R rotation.
//   * Plate LP: both sections active whenever LP is below 21 kHz.
//   * Chorus: direct path stereo at unity; tap 1 reads the left plate channel, tap 2 the right;
//     both taps share one sine LFO and sweep from their base delay up by 2 x depth.
//   * Clipper: hard clip.
//
// CPU per stereo sample: up to 8 slap biquads, 17 mono plate biquads (most of them the fixed
// voicing), the 6-line network (two 6x6 matrices, 12 first-order damping shelves, 12 all-passes),
// 20 early-reflection taps and the chorus's two modulated reads. Coefficients are recomputed
// only when a control changes.

#ifndef AUXIOX_ECHO_H
#define AUXIOX_ECHO_H

#include <cmath>
#include <cstring>
#include <vector>

namespace auxiox {

struct EchoSettings
{
    float mix       = 50.0f;     // %, 0..100
    float input     = 0.0f;      // dB, -12..12 (also sets the clipper threshold)
    float output    = 0.0f;      // dB, -12..12 (applied x 11/12)
    float slapTime  = 229.0f;    // ms, 1..5000
    bool  slapSync  = false;
    int   slapDiv   = 5;         // 0..14 (kDivBeats), 5 = 1/8
    int   tape      = 1;         // 0 7.5 ips, 1 15 ips, 2 30 ips
    float slapFb    = 17.7f;     // %, 0..100
    float slapHP    = 16.0f;     // Hz, 16 = off
    float slapLP    = 21.0f;     // kHz, 21 = off
    float slapLvl   = 0.0f;      // dB, -48 = off
    float slapMod   = 0.0f;      // 0..100
    bool  slap2Plate = false, slap2Out = true;
    float sendPlate = 0.0f, sendOut = 0.0f;   // dB, -48 = off
    bool  slapMute = false, slapSolo = false;
    float preDelay  = 150.0f;    // ms, 0..1000
    float plateRT   = 2.0f;      // s, 0.1..20
    int   rtLow = 0, rtHigh = 1; // x0.25 / x1 / x4
    float plateHP   = 16.0f;     // Hz, 16 = off
    float plateLP   = 21.0f;     // kHz, 21 = off
    float plateLvl  = 0.0f;      // dB, -48 = off
    float plateMod  = 0.0f;      // 0..100
    bool  plateMute = false, plateSolo = false;
    // DELAY: a second tape line on the slap's engine (Athanor). Off by default: the classic ECHO.
    bool  slapOn = true, delayOn = false, plateOn = true;   // line power
    float delayTime = 375.0f;    // ms, 1..5000
    bool  delaySync = true;
    int   delayDiv  = 8;         // 0..14 (the slap's table), 8 = 1/4
    int   delayTape = 1;         // 0 7.5 ips, 1 15 ips, 2 30 ips (tone only)
    float delayFb   = 35.0f;     // %, 0..100
    float delayHP   = 16.0f;     // Hz, 16 = off
    float delayLP   = 21.0f;     // kHz, 21 = off
    float delayLvl  = 0.0f;      // dB, -48 = off
    float delayMod  = 0.0f;      // 0..100
    bool  delayPing = false;     // ping-pong: mono in on the left, each line feeds the other
    bool  delay2Plate = false, delay2Out = true;
    float dSendPlate = 0.0f, dSendOut = 0.0f;   // dB, -48 = off
    bool  delayMute = false, delaySolo = false;
    bool  enabled = false;       // module power
};

namespace echo_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxSlapMs = 5000.0;
constexpr double kMaxPreMs = 1000.0;
constexpr double kTapeTrim = 0.25118864315095801;   // -12 dB
constexpr double kOffDb = -48.0;

// Slap division table: quarter-note beats per index.
constexpr double kDivBeats[15] = { 1.0 / 6.0, 3.0 / 16.0, 0.25, 1.0 / 3.0, 3.0 / 8.0, 0.5, 2.0 / 3.0, 0.75,
                                   1.0, 4.0 / 3.0, 1.5, 2.0, 8.0 / 3.0, 3.0, 4.0 };
// Tape speed: tape low-pass (0 = flat) and the Slap Time it sets when chosen.
constexpr double kTapeLpHz[3] = { 4000.0, 2500.0, 0.0 };
constexpr float  kTapeTimeMs[3] = { 332.0f, 166.0f, 83.0f };
// RT Low / RT High: engine decay ratio and pre-shelf gain per index.
constexpr double kRtRatio[3] = { 0.25, 1.0, 2.0 };
constexpr double kRtLowShelfDb[3] = { 0.0, 0.0, 3.9 };
constexpr double kRtHighShelfDb[3] = { 0.0, 0.0, 4.0 };

inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double dbToGainOff(double db, double floorDb) { return db <= floorDb ? 0.0 : dbToGain(db); }
inline double onePole(double ms, double fs) { const double n = ms * 0.001 * fs; return n > 0.0 ? std::exp(-1.0 / n) : 0.0; }

// Piecewise-linear law through (x, y) points; a repeated x is a jump. Held outside the ends.
struct Pt { double x, y; };
template <int N>
inline double law(const Pt (&p)[N], double v)
{
    if (v <= p[0].x) return p[0].y;
    for (int i = 1; i < N; ++i)
        if (v <= p[i].x)
        {
            const double dx = p[i].x - p[i - 1].x;
            return dx > 0.0 ? p[i - 1].y + (p[i].y - p[i - 1].y) * (v - p[i - 1].x) / dx : p[i].y;
        }
    return p[N - 1].y;
}
constexpr double kJ = 1e-9;   // a point just after a breakpoint: a jump at the end of a ramp
// Clipper threshold (dB) over the Input control position s = 0..1000.
constexpr Pt kClipLaw[] = { {0, 3.0}, {750.75, 3.0}, {792.79, -0.8}, {833.80, -1.9}, {874.65, -3.0},
                            {916.90, -4.1}, {957.75, -5.0}, {1000, -9.0} };
// Mix make-up (dB) over Mix %.
constexpr Pt kMakeupLaw[] = { {0, 0.0}, {25.07, 3.0}, {50, 6.1}, {100, 7.0} };
// Slap modulator over s = 10 * Slap Mod.
constexpr Pt kSlapDepthLaw[] = { {0, 0.1}, {249.25, 0.1}, {250.70, 0.3}, {500, 0.3}, {500, 0.5}, {750.70, 0.5},
                                 {750.70, 0.7}, {1000, 0.7} };
constexpr Pt kSlapRateLaw[]  = { {0, 1.01}, {250.70, 9.92}, {250.70 + kJ, 1.04}, {500, 9.92}, {500 + kJ, 1.01},
                                 {750.70, 9.92}, {750.70 + kJ, 0.99}, {1000, 9.92} };
// Plate modulator (chorus) over s = 10 * Plate Mod.
constexpr Pt kPlateDepthLaw[] = { {0, 1.4}, {250.70, 1.4}, {250.70, 0.6}, {500, 0.6}, {500, 1.4}, {750.70, 1.4},
                                  {750.70, 2.5}, {1000, 2.5} };
constexpr Pt kPlateRateLaw[]  = { {0, 0.05}, {250.70, 20.0}, {250.70 + kJ, 0.05}, {500, 20.0}, {501.41, 0.05},
                                  {750.70, 20.0}, {750.70 + kJ, 0.05}, {1000, 20.0} };
constexpr Pt kTap1BaseLaw[] = { {0, 0.0}, {250.70, 1.6}, {250.70 + kJ, 14.4}, {1000, 14.4} };
constexpr Pt kTap2BaseLaw[] = { {0, 0.0}, {250.70, 0.0}, {250.70 + kJ, 14.4}, {1000, 14.4} };

// ---- filters (coefficients in double) ---------------------------------------------------
struct Bq   // biquad, transposed direct form II, a0 = 1
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0, z1 = 0.0, z2 = 0.0;
    void reset() { z1 = z2 = 0.0; }
    void identity() { b0 = 1.0; b1 = b2 = a1 = a2 = 0.0; }
    inline double run(double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    // 2nd-order Butterworth: bilinear with pre-warping, Q = 1/sqrt 2.
    void butter(double f, double fs, bool highPass)
    {
        f = std::fmin(f, 0.4999 * fs);
        const double w = 2.0 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2.0 * 0.70710678118654752);
        const double a0 = 1.0 + al;
        if (highPass) { b0 = (1.0 + c) / 2.0 / a0; b1 = -(1.0 + c) / a0; }
        else          { b0 = (1.0 - c) / 2.0 / a0; b1 = (1.0 - c) / a0; }
        b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
    }
    // First-order shelf: low shelf DC gain V, high shelf Nyquist gain V.
    void shelf1(double f, double gainDb, double fs, bool low)
    {
        if (gainDb == 0.0) { identity(); return; }
        const double V = dbToGain(gainDb), w = 2.0 * kPi * std::fmin(f, 0.4999 * fs) / fs;
        const double r = (V - 1.0) / (V + 1.0), k = low ? -r : r;
        const double p = (k - std::cos(w)) / (1.0 - k * std::cos(w) + std::sin(w) * std::sqrt(1.0 - r * r));
        const double c = low ? (V - 1.0) / 2.0 : (1.0 - V) / 2.0;
        b0 = (1.0 + V) / 2.0 + c * p; b1 = (1.0 + V) / 2.0 * p + c; b2 = 0.0; a1 = p; a2 = 0.0;
    }
    // Peaking bell: Regalia-Mitra all-pass section designed at +20 dB, gain-blended.
    void bell(double f, double q, double gainDb, double fs)
    {
        if (gainDb == 0.0) { identity(); return; }
        if (f / q >= fs / 3.999) q = f * 3.999 / fs;
        const double w0 = 2.0 * kPi * std::fmin(f, 0.4999 * fs) / fs;
        const double t = std::tan(std::fmin(w0 / (2.0 * q), 1.5)), a = (1.0 - t) / (1.0 + t), beta = -std::cos(w0);
        const double K = 10.0;
        const double N[3] = { (1.0 + K) / 2.0 + a * (1.0 - K) / 2.0, beta * (1.0 + a), a * (1.0 + K) / 2.0 + (1.0 - K) / 2.0 };
        const double D[3] = { 1.0, beta * (1.0 + a), a };
        const double V = dbToGain(gainDb), m = (V * K - 1.0) / ((V + 1.0) * (K - 1.0));
        double num[3], den[3];
        for (int i = 0; i < 3; ++i) { num[i] = (1.0 - m) * D[i] + m * N[i]; den[i] = (1.0 - m) * N[i] + m * D[i]; }
        b0 = num[0] / den[0]; b1 = num[1] / den[0]; b2 = num[2] / den[0]; a1 = den[1] / den[0]; a2 = den[2] / den[0];
    }
};

struct Fo   // first-order section y = (b0 x + b1 x[-1]) - p y[-1]; designed in double, run in float
{
    float b0 = 1.0f, b1 = 0.0f, p = 0.0f, x1 = 0.0f, y1 = 0.0f;
    void reset() { x1 = y1 = 0.0f; }
    inline float run(float x) { const float y = b0 * x + b1 * x1 - p * y1; x1 = x; y1 = y; return y; }
    // Shelf from its extreme gain K (low shelf: DC, high shelf: Nyquist) and its gain G at the
    // corner f. s = +1 high shelf, -1 low shelf.
    void shelfKG(double f, double K, double G, double fs, double s)
    {
        double p = 0.0;
        if (std::fabs(K - 1.0) > 1e-12)
        {
            const double w = 2.0 * kPi * std::fmin(f / fs, 0.49999999), cw = std::cos(w);
            const double m = s * (2.0 * G * G - K * K - 1.0) / (1.0 - K * K);
            const double A = cw - m, B = 2.0 - 2.0 * m * cw;
            if (std::fabs(A) > 1e-15)
            {
                const double d = std::sqrt(std::fmax(0.0, B * B - 4.0 * A * A));
                const double r1 = (-B + d) / (2.0 * A), r2 = (-B - d) / (2.0 * A);
                p = std::fabs(r1) <= 1.0 ? r1 : r2;
                if (!(std::fabs(p) < 1.0)) p = 0.0;
            }
        }
        b0 = (float)(((1.0 + K) + s * p * (1.0 - K)) / 2.0);
        b1 = (float)((s * (1.0 - K) + (1.0 + K) * p) / 2.0);
        this->p = (float)p;
    }
};

// ---- a float ring buffer: read (tap) BEFORE write gives the value d samples ago ----------
struct Line
{
    std::vector<float> buf;
    int mask = 0, pos = 0, maxDelay = 0;
    void allocate(int maxDelaySamples)
    {
        int n = 16;
        while (n < maxDelaySamples + 4) n <<= 1;
        buf.assign((size_t)n, 0.0f);
        mask = n - 1; pos = 0; maxDelay = maxDelaySamples;
    }
    void clear() { if (!buf.empty()) std::memset(buf.data(), 0, buf.size() * sizeof(float)); pos = 0; }
    inline void write(float x) { buf[(size_t)pos] = x; pos = (pos + 1) & mask; }
    // Before write(): the input d samples ago (d >= 1). After write(): d - 1 samples ago.
    inline float tap(int d) const { return buf[(size_t)((pos - d) & mask)]; }
    inline float tapLinear(double d) const
    {
        const int i = (int)d;
        const float f = (float)(d - (double)i);
        const float a = buf[(size_t)((pos - i) & mask)], b = buf[(size_t)((pos - i - 1) & mask)];
        return a + (b - a) * f;
    }
};

inline float allpass(Line& l, int d, float g, float x)
{
    const float w = l.tap(d);
    const float v = -g * x + w;
    l.write(x + g * v);
    return v;
}

// A one-pole smoothed value.
struct Sm
{
    float cur = 0.0f, tgt = 0.0f;
    inline float next(float c) { cur = tgt + (cur - tgt) * c; return cur; }
    void settle(float eps) { if (std::fabs(cur - tgt) < eps) cur = tgt; }
    void snap() { cur = tgt; }
};

constexpr int kSineSize = 1024;

// ---- the plate engine --------------------------------------------------------------------
class PlateEngine
{
public:
    static constexpr int N = 6;

    void prepare(double fs)
    {
        fs_ = fs;
        // Line lengths: prime lengths from the size and the ratio set.
        static const double r[N] = { 1.0, 1.20782937117763, 1.29209010195923, 1.44759950944365, 1.63082080620053,
                                     1.82788232431711 };
        const int l45 = (int)(fs * 0.045);
        const int base = (int)std::floor(0.711 * (double)l45);
        const int p0 = primeBelow(base);
        const double d = 0.101 + 0.02;
        const int p1 = primeBelow((int)(d * (double)base * 0.5));
        int len[N], dp0[N], dp1[N];
        for (int i = 0; i < N; ++i)
        {
            len[i] = primeBelow((int)(r[i] * (double)p0));
            dp0[i] = primeBelow((int)(1.0 * (double)p1 * r[i]));
            dp1[i] = primeBelow((int)(1.20783 * (double)p1 * r[i]));
        }
        static const int order[N] = { 0, 2, 4, 1, 3, 5 };
        int minLen = 1 << 30;
        for (int i = 0; i < N; ++i)
        {
            len_[i] = len[order[i]]; d0_[i] = dp0[order[i]]; d1_[i] = dp1[order[i]];
            if (len_[i] < minLen) minLen = len_[i];
        }
        int minEven = 1 << 30, minOdd = 1 << 30;
        for (int i = 0; i < N; ++i)
        {
            seg1_[i] = len_[i] - minLen + 1;                    // split ratio 1
            if (seg1_[i] < 1) seg1_[i] = 1;
            if (i % 2 == 0) { if (len_[i] < minEven) minEven = len_[i]; }
            else if (len_[i] < minOdd) minOdd = len_[i];
            line_[i].allocate(len_[i] + 1);
            ap0_[i].allocate(d0_[i] + 1);
            ap1_[i].allocate(d1_[i] + 1);
        }
        delta_ = minOdd - minEven;
        if (delta_ < 0) delta_ = 0;
        offR_.allocate(delta_ + 1);

        // Early reflections.
        erT_ = (int)std::lround(0.070 * fs);
        if (erT_ < 10) erT_ = 10;
        er_.allocate(erT_ + 2);
        const double e = std::pow(10.0, 0.23);
        const double a = std::fmin(2.0, std::fmax(-2.0, 2.0 * -0.774));
        const double c = std::fmin(1.0, std::fmax(0.0, -(a + 1.0)));
        int na = 0, nb = 0;
        for (int n = 1; n <= 20; ++n)
        {
            const double t = std::pow(0.05 * n, e) * (double)erT_;
            const double x = std::fmin(t / (double)erT_, 1.0);
            const double pw = 1.0 / (1.0 + std::pow(-10.0 * -0.04 * x, 5.0));
            const double g = std::fmin(1.0, std::fmax(0.0, c + (1.0 - c) * (1.0 - std::pow(x, pw))));
            int pos = (int)std::lround(t + 1.0);
            if (pos < 1) pos = 1;
            if (pos > erT_) pos = erT_;
            if (n % 2 == 0) { erPosA_[na] = pos; erGainA_[na] = (float)(na % 2 == 0 ? g : -g); ++na; }
            else            { erPosB_[nb] = pos; erGainB_[nb] = (float)(nb % 2 == 0 ? -g : g); ++nb; }
        }
        erD_[0] = (int)std::lround(0.0015 * fs);
        erD_[1] = (int)std::lround(0.009 * fs);
        for (int k = 0; k < 2; ++k)
            for (int ch = 0; ch < 2; ++ch) erAp_[k][ch].allocate(erD_[k] + 1);
        const double ks = dbToGain(-6.0);
        for (int ch = 0; ch < 2; ++ch) erShelf_[ch].shelfKG(1437.5, ks, std::sqrt(ks), fs, 1.0);
        setDecay(2.0, 0.25, 1.0);
        clear();
    }

    void clear()
    {
        for (int i = 0; i < N; ++i) { line_[i].clear(); ap0_[i].clear(); ap1_[i].clear(); dLo_[i].reset(); dHi_[i].reset(); }
        offR_.clear(); er_.clear();
        for (int k = 0; k < 2; ++k) for (int ch = 0; ch < 2; ++ch) erAp_[k][ch].clear();
        erShelf_[0].reset(); erShelf_[1].reset();
    }

    // RT (s) and the low / high decay ratios.
    void setDecay(double rt, double lfr, double hfr)
    {
        if (rt == rt_ && lfr == lfr_ && hfr == hfr_) return;
        rt_ = rt; lfr_ = lfr; hfr_ = hfr;
        const double att = -60.0 / (rt * fs_);
        double A1[N], A[N], c = -1e300;
        for (int i = 0; i < N; ++i)
        {
            A1[i] = att * seg1_[i];
            A[i] = att * (double)(len_[i] + d0_[i] + d1_[i]);
            if (A1[i] > c) c = A1[i];
        }
        double gmax = 0.0, E = 0.0;
        for (int i = 0; i < N; ++i)
        {
            const double A2 = att * (double)(len_[i] - seg1_[i]);
            gLoop_[i]  = (float)dbToGain(A1[i] - c);
            gSplit_[i] = (float)dbToGain(A2 + c);
            gRow0_[i]  = (float)dbToGain(att * d0_[i]);
            gRow1_[i]  = (float)dbToGain(att * d1_[i]);
            dLo_[i].shelfKG(249.0, dbToGain(((1.0 / lfr) - 1.0) * A[i]), dbToGain(((1.0 - lfr) / (1.0 + lfr)) * A[i]), fs_, -1.0);
            dHi_[i].shelfKG(2000.0, dbToGain(((1.0 / hfr) - 1.0) * A[i]), dbToGain(((1.0 - hfr) / (1.0 + hfr)) * A[i]), fs_, 1.0);
            const double g = dbToGain(A[i]);
            if (g > gmax) gmax = g;
            E += 1.0 / (1.0 - g * g);
        }
        gIn_ = (float)(0.12589 + 0.87411 * (1.0 - gmax));
        const double ep = std::pow(E, rt > 3.0 ? 0.5 : rt / 6.0);
        const double out = std::fmin(1.0, 1.3 / ((double)gIn_ * ep));
        chanEven_ = (float)(out * dbToGain(att * (double)delta_));
        chanOdd_ = (float)out;
        const double absorb = -60.0 / (rt * 2.0 * fs_);
        for (int k = 0; k < 2; ++k) erAbs_[k] = (float)dbToGain(absorb * (double)erD_[k]);
    }

    // Mono in (the plate input sum), stereo out: tail * tailLevel + early reflections * erLevel.
    inline void process(float in, float& outL, float& outR, float tailLevel, float erLevel)
    {
        static const float M[N][N] = {
            { -0.64377125f, -0.01895164f,  0.15913290f, -0.23515326f,  0.24494237f, -0.66677006f },
            {  0.09422685f, -0.43569707f,  0.22344080f, -0.08677141f, -0.81127452f, -0.29269087f },
            {  0.12112691f,  0.70753006f, -0.39287093f,  0.18740385f, -0.34174673f, -0.42245816f },
            {  0.28334939f,  0.48134766f,  0.72280218f, -0.40572198f,  0.00586864f,  0.03049239f },
            { -0.40071655f,  0.16074259f,  0.45974961f,  0.74097632f, -0.14899244f,  0.17599350f },
            {  0.56669878f, -0.22732436f,  0.19128685f,  0.43404751f,  0.37790591f, -0.50928907f } };
        static const float sgn[N] = { 1.0f, -1.0f, 1.0f, -1.0f, 1.0f, -1.0f };

        // Tail: split-point outputs, even positions left, odd positions right (delayed by delta).
        float y[N], u[N], v[N];
        for (int i = 0; i < N; ++i) y[i] = line_[i].tap(seg1_[i]);
        float tL = chanEven_ * (y[0] + y[2] + y[4]);
        float tR = chanOdd_ * (y[1] + y[3] + y[5]);
        if (delta_ > 0) { offR_.write(tR); tR = offR_.tap(delta_ + 1); }

        // Loop: end-of-line feedback, damping and loop gain, input, two diffusion stages.
        const float inj = gIn_ * in;
        for (int i = 0; i < N; ++i)
        {
            const float z = gSplit_[i] * line_[i].tap(len_[i]);
            u[i] = gLoop_[i] * dHi_[i].run(dLo_[i].run(z)) + inj * sgn[i];
        }
        for (int i = 0; i < N; ++i) v[i] = allpass(ap0_[i], d0_[i], 0.596f, u[i]);
        mix(M, v, gRow0_, u);
        for (int i = 0; i < N; ++i) v[i] = allpass(ap1_[i], d1_[i], 0.421f, u[i]);
        mix(M, v, gRow1_, u);
        for (int i = 0; i < N; ++i) line_[i].write(u[i]);

        // Early reflections from the plate input.
        float eL = 0.0f, eR = 0.0f;
        for (int k = 0; k < 10; ++k) { eL += erGainA_[k] * er_.tap(erPosA_[k]); eR += erGainB_[k] * er_.tap(erPosB_[k]); }
        er_.write(in);
        static const float kG = 0.57735027f, kRot = 0.70710678f;
        for (int k = 0; k < 2; ++k)
        {
            const float a = allpass(erAp_[k][0], erD_[k], kG, eL) * erAbs_[k];
            const float b = allpass(erAp_[k][1], erD_[k], kG, eR) * erAbs_[k];
            eL = kRot * (a - b);
            eR = kRot * (a + b);
        }
        eL = erShelf_[0].run(eL);
        eR = erShelf_[1].run(eR);

        outL = tailLevel * tL + 0.5f * erLevel * eL;
        outR = tailLevel * tR + 0.5f * erLevel * eR;
    }

    // At 44.1 kHz: lengths 1399 1811 2293 1699 2029 2557. For the tests.
    int length(int i) const { return len_[i]; }
    int disp(int k, int i) const { return k == 0 ? d0_[i] : d1_[i]; }
    int delta() const { return delta_; }
    float inputGain() const { return gIn_; }
    float evenGain() const { return chanEven_; }

private:
    static bool isPrime(int n)
    {
        if (n < 2) return false;
        for (int k = 2; k * k <= n; ++k) if (n % k == 0) return false;
        return true;
    }
    static int primeBelow(int x)   // largest prime strictly below x
    {
        for (int n = x - 1; n >= 2; --n) if (isPrime(n)) return n;
        return 2;
    }
    static inline void mix(const float (&M)[N][N], const float* v, const float* row, float* u)
    {
        for (int i = 0; i < N; ++i)
        {
            float s = 0.0f;
            for (int j = 0; j < N; ++j) s += M[i][j] * v[j];
            u[i] = row[i] * s;
        }
    }

    double fs_ = 44100.0, rt_ = -1.0, lfr_ = -1.0, hfr_ = -1.0;
    int len_[N] = {}, seg1_[N] = {}, d0_[N] = {}, d1_[N] = {}, delta_ = 0;
    Line line_[N], ap0_[N], ap1_[N], offR_;
    Fo dLo_[N], dHi_[N];
    float gLoop_[N] = {}, gSplit_[N] = {}, gRow0_[N] = {}, gRow1_[N] = {};
    float gIn_ = 0.2273f, chanEven_ = 1.0f, chanOdd_ = 1.0f;
    // early reflections
    Line er_;
    int erT_ = 3087, erPosA_[10] = {}, erPosB_[10] = {}, erD_[2] = { 66, 397 };
    float erGainA_[10] = {}, erGainB_[10] = {}, erAbs_[2] = { 1.0f, 1.0f };
    Line erAp_[2][2];
    Fo erShelf_[2];
};

// One tape-style delay line, both channels: the ECHO module's SLAP and DELAY both run on it.
// Per sample and channel: y = tap(d); w = x + fb * LP16k(y), with a soft ceiling
// above +6 dBFS; write w; out = Slap HP / LP (tape LP (y) * -12 dB). d = time + depth * sine, one LFO
// for both channels. Ping-pong: the left line takes the mono input and each line feeds back the other.
struct TapeLine
{
    Line buf[2];
    Bq fbLp[2], tapeLp[2], hp[2], lp[2];
    Sm depth, delay;
    float fb = 0.177f, maxD = 1.0f;
    bool tapeOn = true, hpOn = false, lpOn = false, lfoOn = false;
    int tapeDesigned = -1;
    double phase = 0.0, inc = 0.0;

    void prepare(double fs)
    {
        const double lfoMaxMs = 0.7 * 2.0;
        for (int ch = 0; ch < 2; ++ch)
        {
            buf[ch].allocate((int)std::ceil((kMaxSlapMs + lfoMaxMs + 2.0) * 0.001 * fs) + 4);
            fbLp[ch].butter(16000.0, fs, false);
        }
        tapeDesigned = -1;
    }

    // Feedback, tape stage, filters and modulator; coefficients only on a change.
    void design(float fbPct, int tapeIdx, float hpHz, float lpKHz, float mod, double fs)
    {
        fb = std::fmin(1.0f, std::fmax(0.0f, fbPct / 100.0f));
        const int tape = tapeIdx < 0 ? 0 : (tapeIdx > 2 ? 2 : tapeIdx);
        tapeOn = kTapeLpHz[tape] > 0.0;
        if (tapeOn && tape != tapeDesigned) for (int ch = 0; ch < 2; ++ch) tapeLp[ch].butter(kTapeLpHz[tape], fs, false);
        tapeDesigned = tape;
        hpOn = hpHz > 16.0f;
        lpOn = lpKHz < 21.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            if (hpOn) hp[ch].butter(hpHz, fs, true);
            if (lpOn) lp[ch].butter(lpKHz * 1000.0, fs, false);
        }
        const double sm = 10.0 * (double)mod;
        lfoOn = sm >= 1.001;
        depth.tgt = lfoOn ? (float)(law(kSlapDepthLaw, sm) * 0.001 * fs) : 0.0f;
        inc = law(kSlapRateLaw, sm) / fs;
        maxD = (float)buf[0].maxDelay - 2.0f;
    }

    void clear()
    {
        for (int ch = 0; ch < 2; ++ch) { buf[ch].clear(); fbLp[ch].reset(); tapeLp[ch].reset(); hp[ch].reset(); lp[ch].reset(); }
        phase = 0.0;
    }

    // One sample, both channels: x in, out = the line's output (before its level and routes).
    inline void run(const float* x, float* out, double d, bool ping)
    {
        const float y[2] = { buf[0].tapLinear(d), buf[1].tapLinear(d) };
        for (int ch = 0; ch < 2; ++ch)
        {
            const float in = ping ? (ch == 0 ? 0.5f * (x[0] + x[1]) : 0.0f) : x[ch];
            float w = in + fb * (float)fbLp[ch].run((double)y[ping ? 1 - ch : ch]);
            const float a = std::fabs(w);
            if (a > 2.0f) { const float e = a - 2.0f; w = (w > 0.0f ? 1.0f : -1.0f) * (2.0f + e / (1.0f + e)); }
            buf[ch].write(w);
            double t = (double)y[ch];
            if (tapeOn) t = tapeLp[ch].run(t);
            t *= kTapeTrim;
            if (hpOn) t = hp[ch].run(t);
            if (lpOn) t = lp[ch].run(t);
            out[ch] = (float)t;
        }
    }
};

// A line's delay from the manual time or the tempo.
inline double syncedMs(float timeMs, bool sync, int divIdx, double bpm)
{
    double ms = std::fmin(kMaxSlapMs, std::fmax(1.0, (double)timeMs));
    if (sync)
    {
        const double t = (bpm > 1.0 && bpm < 999.0) ? bpm : 120.0;
        int div = divIdx < 0 ? 0 : (divIdx > 14 ? 14 : divIdx);
        ms = std::round(kDivBeats[div] * 60000.0 / t);
        while (ms > kMaxSlapMs && div > 0) { --div; ms = std::round(kDivBeats[div] * 60000.0 / t); }
        ms = std::fmin(kMaxSlapMs, std::fmax(1.0, ms));
    }
    return ms;
}

} // namespace echo_detail

// -----------------------------------------------------------------------------------------
class Echo
{
public:
    // Per process() call, for the screen (taken and cleared by takeStats()).
    struct Stats
    {
        float slap = 0.0f;       // peak of the slap at its level (linear)
        float plate = 0.0f;      // peak of the plate output after its level and chorus (linear)
        float delay = 0.0f;      // peak of the delay at its level (linear)
        float clipOver = 0.0f;   // largest |y| / clip threshold before the clipper (> 1 = clipping)
    };

    void prepare(double sampleRate)
    {
        using namespace echo_detail;
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        c20_ = (float)onePole(20.0, fs_);
        cSlapGlide_ = (float)onePole(60.0, fs_);
        cPreGlide_ = (float)onePole(50.0, fs_);
        powerStep_ = (float)(1.0 / (0.030 * fs_));
        choStep_ = (float)(1.0 / (0.020 * fs_));
        slapL_.prepare(fs_);
        dlyL_.prepare(fs_);
        for (int ch = 0; ch < 2; ++ch)
        {
            cho_[ch].allocate((int)std::ceil(0.030 * fs_) + 4);
            {
                echo_detail::Bq d; d.shelf1(100.0, -3.0, fs_, true);     // first order: b2 = a2 = 0
                choShelf_[ch].b0 = (float)d.b0; choShelf_[ch].b1 = (float)d.b1; choShelf_[ch].p = (float)d.a1;
            }
        }
        pre_.allocate((int)std::ceil((kMaxPreMs + 2.0) * 0.001 * fs_) + 4);
        for (int i = 0; i <= kSineSize; ++i) sine_[i] = (float)std::sin(2.0 * kPi * (double)i / (double)kSineSize);
        // Fixed plate voicing: tone EQ (9 bands) and colour EQ (2 bells).
        tone_[0].bell(26.0, 5.3, -6.0, fs_);
        tone_[1].shelf1(20.0, -6.0, fs_, true);
        tone_[2].bell(82.0, 18.7, -7.0, fs_);
        tone_[3].bell(129.0, 39.8, 1.9, fs_);
        tone_[4].bell(408.0, 12.1, 4.1, fs_);
        tone_[5].bell(1499.7, 4.2, -3.4, fs_);
        tone_[6].shelf1(134.0, -4.3, fs_, false);
        tone_[7].butter(1499.7, fs_, false);
        tone_[8].bell(700.0, 1.5, -1.5, fs_);
        tone_[9].bell(300.0, 3.9, -3.0, fs_);      // colour EQ
        tone_[10].bell(4000.0, 2.7, 6.0, fs_);
        toneOut_ = (float)dbToGain(1.0);
        plate_.prepare(fs_);
        applySettings();
        clearState();
        snapAll();
    }

    void setSettings(const EchoSettings& s)
    {
        const bool wasEnabled = s_.enabled;
        s_ = s;
        applySettings();
        if (s_.enabled && !wasEnabled && power_ <= 0.0f) { clearState(); snapAll(); }   // start clean
    }

    void reset()
    {
        clearState();
        snapAll();
        power_ = s_.enabled ? 1.0f : 0.0f;
    }

    // The slap delay now in use (ms): the synced value when Sync is on.
    float timeMs() const { return timeMs_; }
    // The DELAY line's time now in use (ms).
    float delayMs() const { return dlyTimeMs_; }

    Stats takeStats() { Stats s = stats_; stats_ = Stats(); return s; }

    // In place, stereo. bpm: the host tempo (used when Slap Sync is on).
    void process(float* left, float* right, int numFrames, double bpm)
    {
        using namespace echo_detail;
        if (bpm > 1.0 && bpm < 999.0) lastBpm_ = bpm;
        updateTime(lastBpm_);                                   // also while off: the screen shows it
        const float target = s_.enabled ? 1.0f : 0.0f;
        if (power_ == 0.0f && target == 0.0f) return;          // off: untouched, bit-exact

        settleAll();
        // A plate that cannot be heard (muted, soloed away, Level -48) is not computed. It is
        // cleared once when it goes quiet, so it starts empty when it comes back.
        const bool plateIdle = gPOut_.tgt == 0.0f && gPOut_.cur == 0.0f;
        if (plateIdle && !plateIdle_) clearPlate();
        plateIdle_ = plateIdle;
        const float c = c20_;
        float slapPeak = 0.0f, platePeak = 0.0f, over = 0.0f, dlyPeak = 0.0f;
        // The delay runs while it is on or its routes are still fading out; it starts from silence.
        const bool dlyRun = s_.delayOn || gDl2P_.cur != 0.0f || gDl2O_.cur != 0.0f;
        if (dlyRun && !dlyRunning_) { dlyL_.clear(); dlyL_.delay.snap(); dlyL_.depth.snap(); }
        dlyRunning_ = dlyRun;
        for (int i = 0; i < numFrames; ++i)
        {
            const float gIn = gIn_.next(c), gOut = gOut_.next(c), gMk = gMk_.next(c);
            const float wWet = wWet_.next(c), wDry = wDry_.next(c), clip = clip_.next(c);
            const float gS2P = gS2P_.next(c), gS2O = gS2O_.next(c), gD2P = gD2P_.next(c), gPOut = gPOut_.next(c);
            const float tailLvl = tailLvl_.next(c), erLvl = erLvl_.next(c), slapMeter = slapMeter_.next(c);
            const float sDepth = slapL_.depth.next(c), pDepth = choDepth_.next(c);
            const float base1 = choBase1_.next(c), base2 = choBase2_.next(c);
            const float slapD = slapL_.delay.next(cSlapGlide_), preD = preDelay_.next(cPreGlide_);

            const float inL = left[i], inR = right[i];
            const float xL = inL * gIn, xR = inR * gIn;

            // ---- slap delay with its LFO and feedback loop ----
            float s[2];
            const float x[2] = { xL, xR };
            slapL_.run(x, s, lineDelay(slapL_, sDepth, slapD), false);
            const float sa = std::fmax(std::fabs(s[0]), std::fabs(s[1])) * slapMeter;
            if (sa > slapPeak) slapPeak = sa;

            // ---- DELAY (Athanor): the second line, only while it runs ----
            float dl[2] = { 0.0f, 0.0f };
            float gDl2P = 0.0f, gDl2O = 0.0f;
            if (dlyRun)
            {
                gDl2P = gDl2P_.next(c);
                gDl2O = gDl2O_.next(c);
                const float dMeter = dlyMeter_.next(c);
                const float dDepth = dlyL_.depth.next(c), dD = dlyL_.delay.next(cSlapGlide_);
                dlyL_.run(x, dl, lineDelay(dlyL_, dDepth, dD), s_.delayPing);
                const float da = std::fmax(std::fabs(dl[0]), std::fabs(dl[1])) * dMeter;
                if (da > dlyPeak) dlyPeak = da;
            }

            // ---- plate: mono input sum, pre-delay, pre-shelves, voicing, Plate HP / LP, engine ----
            float pc[2] = { 0.0f, 0.0f };
            if (!plateIdle)
            {
                if (dlyRun) pre_.write(0.5f * ((s[0] + s[1]) * gS2P + (dl[0] + dl[1]) * gDl2P + (x[0] + x[1]) * gD2P));
                else pre_.write(0.5f * ((s[0] + s[1]) * gS2P + (x[0] + x[1]) * gD2P));
                double v = (double)pre_.tapLinear((double)preD + 1.0);
                if (tiltLoOn_) v = tiltLo_.run(v);
                if (tiltHiOn_) v = tiltHi_.run(v);
                for (int b = 0; b < 9; ++b) v = tone_[b].run(v);
                v *= (double)toneOut_;
                v = tone_[10].run(tone_[9].run(v));
                if (plateHpOn_) v = plateHp_[1].run(plateHp_[0].run(v));
                if (plateLpOn_) v = plateLp_[1].run(plateLp_[0].run(v));
                plate_.process((float)v, pc[0], pc[1], tailLvl, erLvl);
                pc[0] *= gPOut;
                pc[1] *= gPOut;
            }

            // ---- chorus (Plate Mod): bypassed exactly when off ----
            cho_[0].write(pc[0]);
            cho_[1].write(pc[1]);
            if (choMix_ != 0.0f || choOn_)
            {
                const float l = sine(choPhase_);
                choPhase_ += choInc_;
                if (choPhase_ >= 1.0) choPhase_ -= 1.0;
                const float sweep = pDepth * (1.0f + l);
                const double d1 = std::fmin((double)(base1 + sweep), (double)choMaxD_);
                const double d2 = std::fmin((double)(base2 + sweep), (double)choMaxD_);
                const float t1 = choShelf_[0].run(cho_[0].tapLinear(d1 + 1.0));
                const float t2 = choShelf_[1].run(cho_[1].tapLinear(d2 + 1.0));
                const float cL = 0.70794578f * (pc[0] + t1), cR = 0.70794578f * (pc[1] + t2);
                const float tgt = choOn_ ? 1.0f : 0.0f;
                choMix_ = choMix_ < tgt ? std::fmin(tgt, choMix_ + choStep_) : std::fmax(tgt, choMix_ - choStep_);
                pc[0] += (cL - pc[0]) * choMix_;
                pc[1] += (cR - pc[1]) * choMix_;
            }
            const float pa = std::fmax(std::fabs(pc[0]), std::fabs(pc[1]));
            if (pa > platePeak) platePeak = pa;

            // ---- wet / dry, make-up, clipper, output ----
            float o[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const float wet = dlyRun ? pc[ch] + s[ch] * gS2O + dl[ch] * gDl2O : pc[ch] + s[ch] * gS2O;
                float y = (wet * wWet + x[ch] * wDry) * gMk;
                const float a = std::fabs(y);
                if (a > over * clip) over = a / clip;
                if (y > clip) y = clip; else if (y < -clip) y = -clip;
                o[ch] = y * gOut;
            }

            // ---- module power crossfade ----
            if (power_ != target)
                power_ = power_ < target ? std::fmin(target, power_ + powerStep_) : std::fmax(target, power_ - powerStep_);
            if (power_ >= 1.0f) { left[i] = o[0]; right[i] = o[1]; }
            else { left[i] = inL + (o[0] - inL) * power_; right[i] = inR + (o[1] - inR) * power_; }
        }
        if (slapPeak > stats_.slap) stats_.slap = slapPeak;
        if (platePeak > stats_.plate) stats_.plate = platePeak;
        if (dlyPeak > stats_.delay) stats_.delay = dlyPeak;
        if (over > stats_.clipOver) stats_.clipOver = over;
        if (power_ == 0.0f) stats_ = Stats();
    }

    // Exposed for the tests.
    const echo_detail::PlateEngine& plate() const { return plate_; }

private:
    // The line's LFO step and its delay now (samples), held to 1 .. its length.
    inline double lineDelay(echo_detail::TapeLine& l, float depth, float base)
    {
        float lfo = 0.0f;
        if (depth != 0.0f) lfo = sine(l.phase);
        if (l.lfoOn || depth != 0.0f) { l.phase += l.inc; if (l.phase >= 1.0) l.phase -= 1.0; }
        double d = (double)base + (double)(depth * lfo);
        if (d < 1.0) d = 1.0;
        if (d > (double)l.maxD) d = (double)l.maxD;
        return d;
    }

    inline float sine(double phase) const
    {
        const double idx = phase * (double)echo_detail::kSineSize;
        const int i = (int)idx;
        const float f = (float)(idx - (double)i);
        return sine_[i] + (sine_[i + 1] - sine_[i]) * f;
    }

    // Recomputes every target and coefficient from the settings (only when a control changed).
    void applySettings()
    {
        using namespace echo_detail;
        const EchoSettings& s = s_;
        // Gains and the clipper.
        gIn_.tgt = (float)dbToGain(s.input);
        gOut_.tgt = (float)dbToGain(s.output * 11.0 / 12.0);
        const double mix = std::fmin(100.0, std::fmax(0.0, (double)s.mix)) / 100.0;
        wWet_.tgt = (float)mix;
        wDry_.tgt = (float)(1.0 - mix);
        gMk_.tgt = (float)dbToGain(law(kMakeupLaw, mix * 100.0));
        clip_.tgt = (float)dbToGain(law(kClipLaw, 1000.0 * (s.input + 12.0) / 24.0));

        // Routing, levels, solo / mute.
        const bool anySolo = s.slapSolo || s.plateSolo || s.delaySolo;
        const double ms = (anySolo ? (s.slapSolo ? 1.0 : 0.0) : 1.0) * (s.slapMute ? 0.0 : 1.0) * (s.slapOn ? 1.0 : 0.0);
        const double mp = (anySolo ? (s.plateSolo ? 1.0 : 0.0) : 1.0) * (s.plateMute ? 0.0 : 1.0) * (s.plateOn ? 1.0 : 0.0);
        const double md = (anySolo ? (s.delaySolo ? 1.0 : 0.0) : 1.0) * (s.delayMute ? 0.0 : 1.0) * (s.delayOn ? 1.0 : 0.0);
        auto route = [&](bool on, double send) {
            return (s.slapLvl > kOffDb && send > kOffDb && on) ? dbToGain(s.slapLvl + send) : 0.0;
        };
        gS2P_.tgt = (float)(ms * route(s.slap2Plate, s.sendPlate));
        gS2O_.tgt = (float)(ms * route(s.slap2Out, s.sendOut));
        gD2P_.tgt = ((s.slap2Plate && s.slapOn) || (s.delay2Plate && s.delayOn)) ? 0.0f : 1.0f;   // the dry signal feeds the plate unless a line does
        auto routeD = [&](bool on, double send) {
            return (s.delayLvl > kOffDb && send > kOffDb && on) ? dbToGain(s.delayLvl + send) : 0.0;
        };
        gDl2P_.tgt = (float)(md * routeD(s.delay2Plate, s.dSendPlate));
        gDl2O_.tgt = (float)(md * routeD(s.delay2Out, s.dSendOut));
        dlyMeter_.tgt = (float)(md * dbToGainOff(s.delayLvl, kOffDb));
        gPOut_.tgt = (float)(mp * dbToGainOff(s.plateLvl, kOffDb));
        slapMeter_.tgt = (float)(ms * dbToGainOff(s.slapLvl, kOffDb));
        // Plate Level also re-voices the engine.
        const double sp = 1000.0 * (std::fmax(kOffDb, (double)s.plateLvl) - kOffDb) / 58.0;
        tailLvl_.tgt = (float)dbToGain(-20.2 + 20.2 * sp / 1000.0);
        erLvl_.tgt = (float)dbToGain(-23.2 + 19.6 * sp / 1000.0);

        // Slap and delay lines: feedback, tape stage, filters, modulator.
        slapL_.design(s.slapFb, s.tape, s.slapHP, s.slapLP, s.slapMod, fs_);
        dlyL_.design(s.delayFb, s.delayTape, s.delayHP, s.delayLP, s.delayMod, fs_);

        // Plate: pre-delay, decay and pre-shelves, HP / LP, chorus.
        preDelay_.tgt = (float)(std::fmin(kMaxPreMs, std::fmax(0.0, (double)s.preDelay)) * 0.001 * fs_);
        const int lo = s.rtLow < 0 ? 0 : (s.rtLow > 2 ? 2 : s.rtLow);
        const int hi = s.rtHigh < 0 ? 0 : (s.rtHigh > 2 ? 2 : s.rtHigh);
        plate_.setDecay(std::fmin(20.0, std::fmax(0.1, (double)s.plateRT)), kRtRatio[lo], kRtRatio[hi]);
        tiltLoOn_ = kRtLowShelfDb[lo] != 0.0;
        tiltHiOn_ = kRtHighShelfDb[hi] != 0.0;
        if (tiltLoOn_) tiltLo_.shelf1(348.0, kRtLowShelfDb[lo], fs_, true);
        if (tiltHiOn_) tiltHi_.shelf1(2000.0, kRtHighShelfDb[hi], fs_, false);
        plateHpOn_ = s.plateHP > 16.0f;
        plateLpOn_ = s.plateLP < 21.0f;
        for (int k = 0; k < 2; ++k)
        {
            if (plateHpOn_) plateHp_[k].butter(s.plateHP, fs_, true);
            if (plateLpOn_) plateLp_[k].butter(s.plateLP * 1000.0, fs_, false);
        }
        const double pm = 10.0 * (double)s.plateMod;
        choOn_ = pm >= 1.001;
        choDepth_.tgt = (float)(law(kPlateDepthLaw, pm) * 0.001 * fs_);
        choBase1_.tgt = (float)(law(kTap1BaseLaw, pm) * 0.001 * fs_);
        choBase2_.tgt = (float)(law(kTap2BaseLaw, pm) * 0.001 * fs_);
        choInc_ = law(kPlateRateLaw, pm) / fs_;
        choMaxD_ = (float)(0.030 * fs_) - 2.0f;
        updateTime(lastBpm_);
    }

    // Slap time from the manual value or the tempo.
    void updateTime(double bpm)
    {
        using namespace echo_detail;
        const double ms = syncedMs(s_.slapTime, s_.slapSync, s_.slapDiv, bpm);
        timeMs_ = (float)ms;
        slapL_.delay.tgt = (float)(ms * 0.001 * fs_);
        const double dms = syncedMs(s_.delayTime, s_.delaySync, s_.delayDiv, bpm);
        dlyTimeMs_ = (float)dms;
        dlyL_.delay.tgt = (float)(dms * 0.001 * fs_);
    }

    void settleAll()
    {
        echo_detail::Sm* g[] = { &gIn_, &gOut_, &gMk_, &wWet_, &wDry_, &clip_, &gS2P_, &gS2O_, &gD2P_, &gPOut_,
                                 &tailLvl_, &erLvl_, &slapMeter_, &gDl2P_, &gDl2O_, &dlyMeter_ };
        for (echo_detail::Sm* m : g) m->settle(1e-5f);
        echo_detail::Sm* d[] = { &slapL_.depth, &choDepth_, &choBase1_, &choBase2_, &slapL_.delay, &preDelay_,
                                 &dlyL_.depth, &dlyL_.delay };
        for (echo_detail::Sm* m : d) m->settle(1e-3f);   // in samples
    }

    void snapAll()
    {
        echo_detail::Sm* all[] = { &gIn_, &gOut_, &gMk_, &wWet_, &wDry_, &clip_, &gS2P_, &gS2O_, &gD2P_, &gPOut_,
                                   &tailLvl_, &erLvl_, &slapMeter_, &slapL_.depth, &choDepth_, &choBase1_, &choBase2_,
                                   &slapL_.delay, &preDelay_, &gDl2P_, &gDl2O_, &dlyMeter_, &dlyL_.depth, &dlyL_.delay };
        updateTime(lastBpm_);
        for (echo_detail::Sm* m : all) m->snap();
        choMix_ = choOn_ ? 1.0f : 0.0f;
    }

    void clearState()
    {
        slapL_.clear();
        dlyL_.clear();
        for (int ch = 0; ch < 2; ++ch) { cho_[ch].clear(); choShelf_[ch].reset(); }
        clearPlate();
        choPhase_ = 0.0;
        stats_ = Stats();
    }

    void clearPlate()
    {
        pre_.clear();
        tiltLo_.reset(); tiltHi_.reset();
        for (int b = 0; b < 11; ++b) tone_[b].reset();
        for (int k = 0; k < 2; ++k) { plateHp_[k].reset(); plateLp_[k].reset(); }
        plate_.clear();
    }

    double fs_ = 44100.0;
    EchoSettings s_;
    float power_ = 0.0f, powerStep_ = 0.001f;
    float c20_ = 0.0f, cSlapGlide_ = 0.0f, cPreGlide_ = 0.0f;
    echo_detail::Sm gIn_, gOut_, gMk_, wWet_, wDry_, clip_, gS2P_, gS2O_, gD2P_, gPOut_, tailLvl_, erLvl_, slapMeter_;
    echo_detail::Sm choDepth_, choBase1_, choBase2_, preDelay_;
    echo_detail::Sm gDl2P_, gDl2O_, dlyMeter_;
    float timeMs_ = 229.0f, dlyTimeMs_ = 375.0f;
    bool dlyRunning_ = false;
    double lastBpm_ = 120.0;

    // slap and delay: two lines on one engine
    echo_detail::TapeLine slapL_, dlyL_;

    // plate (mono up to the engine)
    echo_detail::Line pre_;
    echo_detail::Bq tiltLo_, tiltHi_;
    bool tiltLoOn_ = false, tiltHiOn_ = false;
    echo_detail::PlateEngine plate_;
    echo_detail::Bq tone_[11];
    float toneOut_ = 1.0f;
    echo_detail::Bq plateHp_[2], plateLp_[2];
    bool plateHpOn_ = false, plateLpOn_ = false, plateIdle_ = false;

    // chorus
    echo_detail::Line cho_[2];
    echo_detail::Fo choShelf_[2];
    bool choOn_ = false;
    float choMix_ = 0.0f, choStep_ = 0.001f, choMaxD_ = 1.0f;
    double choPhase_ = 0.0, choInc_ = 0.0;

    float sine_[echo_detail::kSineSize + 1] = {};
    Stats stats_;
};

} // namespace auxiox

#endif // AUXIOX_ECHO_H

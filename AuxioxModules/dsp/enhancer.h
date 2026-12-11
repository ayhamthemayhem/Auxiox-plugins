// enhancer.h - Auxiox ENHANCE module (shared by every Auxiox plugin): a five-band parallel harmonic enhancer.
//
// SPDX-License-Identifier: MIT
//
// Signal flow per sample, per channel:
//
//   x ─► gate envelope (raw input, 15 ms, -70 dB) ─► gate closed?                      (bypass dry)
//   x * Input ─► 5-band phase-matched crossover (16 double DF-I sections) ─► band A..E
//   ─► per-band M/S width matrix ────────────┬─ DIRECT   dir_b * band_b ──────────── sum ─► * Direct ─┐
//                                            └─ ENHANCE  s = pre_b * band_b                           │
//                                               normaliser D (peak 0/500 ms + 1 ms smoother) xn = s/D  │
//                                               g = soft law(|xn|) (5:1, +40 dB below the knee)        │
//                                               gs = smooth(g): rise = Punch, fall = 160 ms            │
//                                               y_b = s * gs * post_b ─ sum ─► * Wet ─► clip +-4 ──(+)┘
//   ─► * Output ─► 10 ms geometric crossfade against x (module power)
//
// The direct bands sum to the input through four all-passes (flat magnitude), so with every Band
// Gain at 0 (Off, the default) the module only changes the phase. Zero latency: off = untouched.
//
// Precision: crossover and width matrix in double; envelopes, gains and audio in float.
//
// Module power is a bypass with a geometric fade, 10 ms per neper, from 1e-7 (fully on) to 1
// (fully off) and back, so switching off reaches dry after about 160 ms and switching on fades in
// at once. Switching on from fully off starts from cleared state, with every smoother at its
// target (as on the first block after prepare() or reset()).
//
// Design choices (see also the parameter binding):
//   * The Master and Width Master macros, Trim and the meters are GUI conveniences and are not
//     part of the module (MODULES.md). Phase matching is always on.
//   * Crossover order: a DSP module cannot move parameters, so the effective frequencies
//     are made strictly increasing here, statelessly: each crossover is kept at least 0.5 %
//     above the one below it (lower crossovers win), then everything is capped below the range
//     top the same way. Values already in order are used as they are.
//   * Crossover coefficient smoothing: the 80 DF-I coefficients are fixed multiples of each
//     split's (b0, a1, a2), so those 3 doubles are smoothed per split (identical one-pole result);
//     the 1e-8 snap test is per split instead of per group of 4 coefficients.
//   * Gain ramps: a ramp heading to 0 becomes exactly 0 when it reaches the 1e-10 ramp
//     floor (-200 dB) instead of resting there. Off is then exactly off, and a band whose
//     enhanced gain (Band Gain Off, Bypass) or input weight (another band soloed) is 0 skips its
//     enhancement lanes. When it comes back its envelope state restarts from zero; its gain ramp
//     is still below -150 dB then, so this is inaudible.
//   * Soft law: g = G (1 + |xn|^3 / T)^-p is read from two small tables (the float exponent
//     and 256 linearly interpolated mantissa segments of 1 + |xn|^3 / T), relative error < 1e-6,
//     instead of powf. D = env + 1/MG, with MG = dB(50) the maximum gain.
//   * Punch is quantised to its 0.1 ms knob step, so a continuously moving MPC knob
//     re-triggers the Punch-change hold once per step, not every block. Width is quantised to
//     its 0.01 step.
//
// CPU per stereo frame: 32 double DF-I sections (both channels), the direct sum and, per band
// whose Band Gain is up, 2 envelope / soft-law lanes (one divide and two table reads each, no
// transcendental functions). Every coefficient is computed at block rate, only when a control
// moved; coefficient smoothing and gain ramps run only while something moves; the width matrix
// only while some band's width is not 1.

#ifndef AUXIOX_ENHANCER_H
#define AUXIOX_ENHANCER_H

#include <cmath>
#include <cstdint>
#include <cstring>

namespace auxiox {

struct EnhancerSettings
{
    float input    = 0.0f;                                     // dB, -18..18, before the crossover
    float output   = 0.0f;                                     // dB, -18..18
    float xover[4] = { 90.0f, 500.0f, 2594.0f, 9310.0f };      // Hz, 15.625..21357.437 (log)
    float gain[5]  = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };         // Band Gain A..E, 0..48 (0 = Off)
    float width[5] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };         // Band Width A..E, 0..3 (0 mono, 1 as is)
    bool  solo[5]   = { false, false, false, false, false };
    bool  bypass[5] = { false, false, false, false, false };   // no enhancement, width forced to 1
    float punch    = 3.0f;                                     // ms, 0..5
    float direct   = 0.0f;                                     // dB, -48..0 (-48 = Off)
    bool  enabled  = false;                                    // module power
};

namespace enh_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr int    kBands = 5;
constexpr int    kSplits = 4;
constexpr int    kLanes = 2 * kBands;              // band-major: lane = 2 * band + channel

// Crossover.
constexpr double kXoverMinHz = 15.625;
constexpr double kXoverMaxHz = 21357.437;
constexpr double kXoverDefHz[kSplits] = { 90.0, 500.0, 2594.0, 9310.0 };
constexpr double kXoverScale = 0.9375;
constexpr double kSplitQ[kSplits] = { 0.611, 0.568, 0.564, 0.627 };
constexpr double kXoverGap = 1.005;                // minimum ratio between neighbours (one step)

// Enhancer.
constexpr float  kSoftG = 100.0f;                  // dB(drive 40 + pre-gain 0)
constexpr double kSoftP = (1.0 - 1.0 / 5.0) / 3.0; // (1/N)(1 - 1/R) = 4/15
constexpr float  kInvSoftT = 7.413102413009175e9f; // 1 / T_N, T_N = dB((-25.8 - 40) * 3) = dB(-197.4)
constexpr float  kInvMaxGain = 0.0031622776601683794f;   // 1 / dB(50)
constexpr float  kGateReset = 25.0f;               // 0.25 * dB(40)
constexpr double kGateDb = -70.0;
constexpr float  kWetClip = 4.0f;
constexpr float  kRampFloor = 1e-10f;
constexpr float  kFadeFloor = 1e-7f;
constexpr double kSnap = 1e-8;
constexpr double kPostOffsetDb = -58.0;
constexpr float  kGainOffBelow = 0.05f;            // Band Gain below half a step = Off
constexpr float  kDirectOffDb = -47.95f;           // Direct at or below this = Off

// Punch -> wet make-up.
constexpr int    kPunchPts = 12;
constexpr double kPunchX[kPunchPts]  = { 0.0, 0.1, 0.2, 0.3, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 4.0, 5.0 };
constexpr double kPunchDb[kPunchPts] = { -15.0, -13.3, -12.0, -10.8, -9.0, -7.0, -5.0, -3.6, -3.0, -2.0, -1.0, 0.0 };

inline double dB(double x) { return std::pow(10.0, x / 20.0); }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double finiteOr(double v, double def) { return std::isfinite(v) ? v : def; }
// One-pole coefficient for a time constant in ms; 0 ms = instant.
inline double msToCoef(double ms, double fs) { const double n = ms * 0.001 * fs; return n > 0.0 ? std::exp(-1.0 / n) : 0.0; }

inline double quantisePunch(double p) { return std::round(clampd(finiteOr(p, 3.0), 0.0, 5.0) * 10.0) / 10.0; }
inline double quantiseWidth(double w) { return std::round(clampd(finiteOr(w, 1.0), 0.0, 3.0) * 100.0) / 100.0; }

inline double punchWetDb(double punch)
{
    if (punch <= kPunchX[0]) return kPunchDb[0];
    for (int i = 1; i < kPunchPts; ++i)
        if (punch < kPunchX[i])
            return kPunchDb[i - 1] + (kPunchDb[i] - kPunchDb[i - 1]) * (punch - kPunchX[i - 1]) / (kPunchX[i] - kPunchX[i - 1]);
    return kPunchDb[kPunchPts - 1];
}

// Band Gain (0..48) -> post-gain of the enhanced band.
inline double bandPostGain(double gain, bool bypass)
{
    if (bypass || !(gain >= (double)kGainOffBelow)) return 0.0;
    return dB(clampd(gain, 0.0, 48.0) + kPostOffsetDb);
}

// Effective crossover frequencies, strictly increasing by kXoverGap, from values in any order.
inline void orderCrossovers(const float in[kSplits], double out[kSplits])
{
    for (int i = 0; i < kSplits; ++i) out[i] = clampd(finiteOr(in[i], kXoverDefHz[i]), kXoverMinHz, kXoverMaxHz);
    for (int i = 1; i < kSplits; ++i) if (out[i] < out[i - 1] * kXoverGap) out[i] = out[i - 1] * kXoverGap;
    if (out[kSplits - 1] > kXoverMaxHz) out[kSplits - 1] = kXoverMaxHz;
    for (int i = kSplits - 2; i >= 0; --i) if (out[i] > out[i + 1] / kXoverGap) out[i] = out[i + 1] / kXoverGap;
}

// Split low-pass LP_i: bilinear 2nd order with its -3 dB point at 0.9375 f.
// LP_i = b0 (1, 2, 1) / (1, a1, a2); the all-pass AP_i = (a2, a1, 1) / (1, a1, a2).
inline void designSplit(double f, double q, double fs, double& b0, double& a1, double& a2)
{
    const double fp = std::fmin(kXoverScale * f, 0.49 * fs);
    const double K = 2.0 * std::tan(kPi * fp / fs);
    const double a = 1.0 / (q * q) - 2.0;
    const double W = K * std::sqrt(0.5 * (a + std::sqrt(a * a + 4.0)));
    const double iW2 = 1.0 / (W * W), iWQ = 1.0 / (W * q);
    const double id = 1.0 / (4.0 * iW2 + 2.0 * iWQ + 1.0);
    b0 = id;
    a1 = (2.0 - 8.0 * iW2) * id;
    a2 = (4.0 * iW2 + 1.0 - 2.0 * iWQ) * id;
}

// Width matrix: L' = a L + c R, R' = a R + c L. W = 1 gives exactly a = 1, c = 0.
inline void widthCoefs(double W, double& a, double& c)
{
    const double k = W <= 1.0 ? 1.0 : std::sqrt((0.6 / (W * W) + 1.0) / 1.6);
    a = k * (1.0 + W) * 0.5;
    c = k * (1.0 - W) * 0.5;
}

// Exact soft law, double; the tests compare the table against it.
inline double softLawExact(double axn)
{
    const double T = std::pow(10.0, (-25.8 - 40.0) * 3.0 / 20.0);
    return 100.0 * std::pow(T / (T + axn * axn * axn), kSoftP);
}

// g(x) = G x^-p for x = 1 + |xn|^3 / T >= 1, from x's float exponent e and mantissa m:
// G 2^(-p e) * m^(-p), the second factor linearly interpolated over 256 segments of [1, 2].
struct SoftLawTable
{
    static constexpr int kSeg = 256, kExp = 128;
    float mant[kSeg + 1];
    float expo[kExp];

    void build()
    {
        for (int i = 0; i <= kSeg; ++i) mant[i] = (float)std::pow(1.0 + (double)i / kSeg, -kSoftP);
        for (int e = 0; e < kExp; ++e) expo[e] = (float)((double)kSoftG * std::pow(2.0, -kSoftP * e));
    }
    inline float operator()(float x) const
    {
        uint32_t bits;
        std::memcpy(&bits, &x, sizeof bits);
        int e = (int)(bits >> 23) - 127;
        e = e < 0 ? 0 : (e >= kExp ? kExp - 1 : e);
        const uint32_t m = bits & 0x7FFFFFu;
        const int i = (int)(m >> 15);
        const float fr = (float)(m & 0x7FFFu) * (1.0f / 32768.0f);
        const float lo = mant[i];
        return expo[e] * (lo + (mant[i + 1] - lo) * fr);
    }
};

// Crossover coefficients, shared by both channels: per split (b0, a1, a2).
struct SplitCoefs { double b0[kSplits], a1[kSplits], a2[kSplits]; };

// One DF-I section, two lanes (L, R).
struct Sec
{
    double x1[2] = { 0.0, 0.0 }, x2[2] = { 0.0, 0.0 }, y1[2] = { 0.0, 0.0 }, y2[2] = { 0.0, 0.0 };

    inline void lp(const double* in, double* out, double b0, double a1, double a2)
    {
        for (int c = 0; c < 2; ++c)
        {
            const double x = in[c];
            const double y = b0 * (x + 2.0 * x1[c] + x2[c]) - a1 * y1[c] - a2 * y2[c];
            x2[c] = x1[c]; x1[c] = x; y2[c] = y1[c]; y1[c] = y;
            out[c] = y;
        }
    }
    inline void ap(const double* in, double* out, double a1, double a2)
    {
        for (int c = 0; c < 2; ++c)
        {
            const double x = in[c];
            const double y = a2 * (x - y2[c]) + a1 * (x1[c] - y1[c]) + x2[c];
            x2[c] = x1[c]; x1[c] = x; y2[c] = y1[c]; y1[c] = y;
            out[c] = y;
        }
    }
};

// The 5-band phase-matched crossover tree (phase matching on). band[b][ch].
struct Crossover
{
    enum { A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, kNumSec };
    Sec s[kNumSec];

    void clear() { for (Sec& q : s) q = Sec(); }

    inline void process(const SplitCoefs& k, const double x[2], double band[kBands][2])
    {
        double a[2], b[2], c[2], d[2], t[2], h[2], i[2], m[2];
        s[A].lp(x, a, k.b0[1], k.a1[1], k.a2[1]);                  // LP_2
        s[B].lp(a, b, k.b0[1], k.a1[1], k.a2[1]);                  // LP_2
        s[C].ap(b, c, k.a1[2], k.a2[2]);                           // AP_3
        s[D].ap(c, d, k.a1[3], k.a2[3]);                           // AP_4
        s[E].lp(d, t, k.b0[0], k.a1[0], k.a2[0]);                  // LP_1
        s[F].lp(t, band[0], k.b0[0], k.a1[0], k.a2[0]);            // LP_1 -> band A
        s[G].ap(d, t, k.a1[0], k.a2[0]);                           // AP_1
        band[1][0] = t[0] - band[0][0]; band[1][1] = t[1] - band[0][1];
        s[H].ap(x, h, k.a1[1], k.a2[1]);                           // AP_2
        h[0] -= b[0]; h[1] -= b[1];
        s[I].ap(h, i, k.a1[0], k.a2[0]);                           // AP_1
        s[J].lp(i, t, k.b0[2], k.a1[2], k.a2[2]);                  // LP_3
        s[K].lp(t, c, k.b0[2], k.a1[2], k.a2[2]);                  // LP_3 (c = K)
        s[L].ap(c, band[2], k.a1[3], k.a2[3]);                     // AP_4 -> band C
        s[M].ap(i, m, k.a1[2], k.a2[2]);                           // AP_3
        m[0] -= c[0]; m[1] -= c[1];
        s[N].lp(m, t, k.b0[3], k.a1[3], k.a2[3]);                  // LP_4
        s[O].lp(t, band[3], k.b0[3], k.a1[3], k.a2[3]);            // LP_4 -> band D
        s[P].ap(m, t, k.a1[3], k.a2[3]);                           // AP_4
        band[4][0] = t[0] - band[3][0]; band[4][1] = t[1] - band[3][1];
    }

    double probe() const   // sum of the last states, for the non-finite check
    {
        return s[F].y1[0] + s[F].y1[1] + s[L].y1[0] + s[L].y1[1] + s[O].y1[0] + s[O].y1[1]
             + s[P].y1[0] + s[P].y1[1] + s[G].y1[0] + s[G].y1[1];
    }
};

} // namespace enh_detail

// -----------------------------------------------------------------------------------------
class Enhancer
{
public:
    static constexpr int kLatency = 0;

    void prepare(double sampleRate, int maxBlockSize = 512)
    {
        using namespace enh_detail;
        (void)maxBlockSize;
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        aN_ = (float)msToCoef(1.0, fs_);
        rN_ = (float)msToCoef(500.0, fs_);
        cR_ = (float)msToCoef(160.0, fs_);
        kG_ = (float)msToCoef(15.0, fs_);
        cRmp_ = (float)msToCoef(20.0, fs_);
        invRmp_ = 1.0f / cRmp_;
        kXo_ = msToCoef(20.0, fs_);
        cX_ = (float)msToCoef(10.0, fs_);
        invCX_ = 1.0f / cX_;
        holdN_ = (int)(0.020 * fs_);
        soft_.build();
        for (double& f : fEff_) f = -1.0;     // force every split to be designed
        for (double& w : wEff_) w = -1.0;
        cA_ = -1.0f;
        firstBlock_ = true;
        computeTargets();
        clearState();
        snapAll();
        fade_ = s_.enabled ? kFadeFloor : 1.0f;
    }

    void setSettings(const EnhancerSettings& s)
    {
        const bool wasEnabled = s_.enabled;
        s_ = s;
        computeTargets();
        if (s_.enabled && !wasEnabled && fade_ >= 1.0f)        // on from fully off: start clean
        {
            clearState();
            snapAll();
            firstBlock_ = true;
        }
    }

    void reset()
    {
        clearState();
        snapAll();
        firstBlock_ = true;
        fade_ = s_.enabled ? enh_detail::kFadeFloor : 1.0f;
    }

    int latency() const { return kLatency; }

    // Read-outs (tests, displays).
    double crossoverHz(int i) const { return i >= 0 && i < enh_detail::kSplits ? fEff_[i] : 0.0; }
    float  enhancerGain(int band, int ch) const   // gs (linear), band 0..4, channel 0..1
    { return band >= 0 && band < enh_detail::kBands ? gs_[2 * band + (ch & 1)] : 0.0f; }
    float  wetGain() const { return tgt_[kRWet]; }
    float  postGain(int band) const { return band >= 0 && band < enh_detail::kBands ? tgt_[kRPost + band] : 0.0f; }
    bool   enhancementActive() const { return enhOn_; }

    void process(float* left, float* right, int numFrames)
    {
        using namespace enh_detail;
        if (!s_.enabled && fade_ >= 1.0f) return;               // fully off: untouched, bit-exact
        if (firstBlock_) snapAll();

        // A band's enhancement lanes run only while neither its enhanced gain nor its input weight
        // (solo) is settled at 0; a band that comes back restarts from cleared state.
        bool active = false, holding = false;
        for (int b = 0; b < kBands; ++b)
        {
            const bool on = (cur_[kRPost + b] > 0.0f || tgt_[kRPost + b] > 0.0f) && (cur_[kRPre + b] > 0.0f || tgt_[kRPre + b] > 0.0f);
            if (on && !bandOn_[b]) clearBand(b);
            bandOn_[b] = on;
            active = active || on;
            if (on) holding = holding || hold_[2 * b] > 0 || hold_[2 * b + 1] > 0;
        }
        enhOn_ = active;

        const bool enabled = s_.enabled;
        for (int n = 0; n < numFrames; ++n)
        {
            if (coefMoving_) stepCoefs();
            if (rampMoving_) stepRamps();

            const float in[2] = { left[n], right[n] };

            // Gate on the raw input.
            bool closed[2];
            for (int c = 0; c < 2; ++c)
            {
                const float e = (1.0f - kG_) * std::fabs(in[c]) + kG_ * eg_[c];
                eg_[c] = in[c] > e ? in[c] : e;
                closed[c] = eg_[c] < tGate_;
            }

            // Crossover and width matrix (double).
            const double ig = (double)cur_[kRIn];
            const double x[2] = { (double)in[0] * ig, (double)in[1] * ig };
            double band[kBands][2];
            xo_.process(co_, x, band);
            if (widthOn_)
                for (int b = 0; b < kBands; ++b)
                {
                    const double l = band[b][0], r = band[b][1];
                    band[b][0] = wa_[b] * l + wc_[b] * r;
                    band[b][1] = wa_[b] * r + wc_[b] * l;
                }

            // Direct path.
            double dir[2] = { 0.0, 0.0 };
            for (int b = 0; b < kBands; ++b)
            {
                const double g = (double)cur_[kRDir + b];
                dir[0] += g * band[b][0];
                dir[1] += g * band[b][1];
            }

            // Enhancement path.
            float wet[2] = { 0.0f, 0.0f };
            if (enhOn_)
            {
                if (holding) lanes<true>(band, closed, wet);
                else         lanes<false>(band, closed, wet);
            }

            // Output stage and power fade.
            float fe;
            if (enabled) { fade_ *= cX_; if (fade_ <= kFadeFloor) { fade_ = kFadeFloor; fe = 0.0f; } else fe = fade_; }
            else { fade_ *= invCX_; if (fade_ > 1.0f) fade_ = 1.0f; fe = fade_; }
            const double wg = (double)cur_[kRWet], dg = (double)cur_[kRDirect], og = (double)cur_[kROut];
            float* io[2] = { left, right };
            for (int c = 0; c < 2; ++c)
            {
                double w = wg * (double)wet[c];
                w = w > kWetClip ? kWetClip : (w < -kWetClip ? -kWetClip : w);
                const float y = (float)(og * (dg * dir[c] + w));
                io[c][n] = fe == 0.0f ? y : (fe >= 1.0f ? in[c] : (1.0f - fe) * y + fe * in[c]);
            }
        }
        firstBlock_ = false;

        double probe = xo_.probe() + (double)eg_[0] + (double)eg_[1];
        for (int l = 0; l < kLanes; ++l) probe += (double)e1_[l] + (double)gs_[l];
        if (!std::isfinite(probe)) { clearState(); }
    }

private:
    // Gain ramps.
    enum { kRIn, kROut, kRDirect, kRWet, kRPre, kRDir = kRPre + enh_detail::kBands,
           kRPost = kRDir + enh_detail::kBands, kNumRamps = kRPost + enh_detail::kBands };

    // The envelope / soft-law lanes of the active bands. Lane l = 2 * band + channel.
    template <bool kHold>
    inline void lanes(const double band[enh_detail::kBands][2], const bool closed[2], float wet[2])
    {
        using namespace enh_detail;
        const float aN = aN_, rN = rN_, cA = cA_, cR = cR_;
        for (int b = 0; b < kBands; ++b)
        {
            if (!bandOn_[b]) continue;
            const float pre = cur_[kRPre + b], post = cur_[kRPost + b];
            for (int c = 0; c < 2; ++c)
            {
                const int l = 2 * b + c;
                const float s = (float)band[b][c] * pre;
                const float as = std::fabs(s);
                float e0 = rN * e0_[l] + (1.0f - rN) * as;           // peak: instant attack, 500 ms release
                e0 = e0 > as ? e0 : as;
                const float e1 = aN * e1_[l] + (1.0f - aN) * e0;     // 1 ms smoother
                e0_[l] = e0;
                e1_[l] = e1;
                const float u = as / (e1 + kInvMaxGain);             // |xn| = |s| / D
                float v = u * u * u * kInvSoftT;
                v = v < 1e30f ? v : 1e30f;                           // also catches inf / NaN
                const float g = soft_(1.0f + v);
                float gs = gs_[l];
                if (kHold && hold_[l] > 0)                           // after a Punch change
                {
                    gs *= invRmp_;
                    if (gs > kGateReset) { gs = kGateReset; hold_[l] = 0; }
                    else --hold_[l];
                }
                else
                {
                    gs = closed[c] ? kGateReset : gs;
                    const float coef = gs < g ? cA : cR;             // rise = Punch, fall = 160 ms
                    gs = g + (gs - g) * coef;
                }
                gs_[l] = gs;
                wet[c] += s * gs * post;
            }
        }
    }

    void computeTargets()
    {
        using namespace enh_detail;
        const EnhancerSettings& s = s_;
        tgt_[kRIn]  = (float)dB(clampd(finiteOr(s.input, 0.0), -18.0, 18.0));
        tgt_[kROut] = (float)dB(clampd(finiteOr(s.output, 0.0), -18.0, 18.0));
        const double dirDb = clampd(finiteOr(s.direct, 0.0), -48.0, 0.0);
        tgt_[kRDirect] = dirDb <= kDirectOffDb ? 0.0f : (float)dB(dirDb);
        const double punch = quantisePunch(s.punch);
        tgt_[kRWet] = (float)dB(punchWetDb(punch));
        bool anySolo = false;
        for (int b = 0; b < kBands; ++b) anySolo = anySolo || s.solo[b];
        for (int b = 0; b < kBands; ++b)
        {
            const float w = anySolo ? (s.solo[b] ? 1.0f : 0.0f) : 1.0f;
            tgt_[kRPre + b] = w;
            tgt_[kRDir + b] = w;
            tgt_[kRPost + b] = (float)bandPostGain(finiteOr(s.gain[b], 0.0), s.bypass[b]);
        }
        rampMoving_ = true;

        // Punch: rise coefficient, gate threshold, and the hold after a change.
        const float cA = (float)msToCoef(punch, fs_);
        if (cA != cA_ && cA_ >= 0.0f && !firstBlock_)
            for (int l = 0; l < kLanes; ++l) hold_[l] = holdN_;
        cA_ = cA;
        tGate_ = punch > 0.0 ? (float)dB(kGateDb) : 0.0f;

        // Crossover splits.
        double f[kSplits];
        orderCrossovers(s.xover, f);
        for (int i = 0; i < kSplits; ++i)
            if (f[i] != fEff_[i])
            {
                fEff_[i] = f[i];
                designSplit(f[i], kSplitQ[i], fs_, tco_.b0[i], tco_.a1[i], tco_.a2[i]);
                splitMoving_[i] = true;
                coefMoving_ = true;
            }

        // Width matrices.
        for (int b = 0; b < kBands; ++b)
        {
            const double W = s.bypass[b] ? 1.0 : quantiseWidth(s.width[b]);
            if (W != wEff_[b])
            {
                wEff_[b] = W;
                widthCoefs(W, twa_[b], twc_[b]);
                widthMoving_[b] = true;
                coefMoving_ = true;
            }
        }
        updateWidthOn();
    }

    void updateWidthOn()
    {
        bool on = false;
        for (int b = 0; b < enh_detail::kBands; ++b)
            if (wa_[b] != 1.0 || wc_[b] != 0.0 || twa_[b] != 1.0 || twc_[b] != 0.0) on = true;
        widthOn_ = on;
    }

    // Crossover and width coefficient smoothing, per sample while moving.
    void stepCoefs()
    {
        using namespace enh_detail;
        bool moving = false;
        const double k = kXo_;
        for (int i = 0; i < kSplits; ++i)
        {
            if (!splitMoving_[i]) continue;
            double& b0 = co_.b0[i]; double& a1 = co_.a1[i]; double& a2 = co_.a2[i];
            // max |cur - tgt| < snap, written as compares (std::fmax is a library call on ARMv7)
            if (std::fabs(b0 - tco_.b0[i]) < kSnap && std::fabs(a1 - tco_.a1[i]) < kSnap && std::fabs(a2 - tco_.a2[i]) < kSnap)
            { b0 = tco_.b0[i]; a1 = tco_.a1[i]; a2 = tco_.a2[i]; splitMoving_[i] = false; continue; }
            b0 = tco_.b0[i] + (b0 - tco_.b0[i]) * k;
            a1 = tco_.a1[i] + (a1 - tco_.a1[i]) * k;
            a2 = tco_.a2[i] + (a2 - tco_.a2[i]) * k;
            moving = true;
        }
        bool widthChanged = false;
        for (int b = 0; b < kBands; ++b)
        {
            if (!widthMoving_[b]) continue;
            widthChanged = true;
            if (std::fabs(wa_[b] - twa_[b]) < kSnap && std::fabs(wc_[b] - twc_[b]) < kSnap)
            { wa_[b] = twa_[b]; wc_[b] = twc_[b]; widthMoving_[b] = false; continue; }
            wa_[b] = twa_[b] + (wa_[b] - twa_[b]) * k;
            wc_[b] = twc_[b] + (wc_[b] - twc_[b]) * k;
            moving = true;
        }
        if (widthChanged) updateWidthOn();
        coefMoving_ = moving;
    }

    // Geometric gain ramps: 20 ms per neper, dB-linear.
    void stepRamps()
    {
        using namespace enh_detail;
        bool moving = false;
        for (int k = 0; k < kNumRamps; ++k)
        {
            float c = cur_[k];
            const float t = tgt_[k];
            if (c == t) continue;
            if (c > t)
            {
                c *= cRmp_;
                if (c < t) c = t;
                if (c <= kRampFloor) c = t > kRampFloor ? t : (t == 0.0f ? 0.0f : kRampFloor);
            }
            else
            {
                c = (c > kRampFloor ? c : kRampFloor) * invRmp_;
                if (c > t) c = t;
            }
            cur_[k] = c;
            if (c != t) moving = true;
        }
        rampMoving_ = moving;
    }

    void snapAll()
    {
        using namespace enh_detail;
        for (int k = 0; k < kNumRamps; ++k) cur_[k] = tgt_[k];
        rampMoving_ = false;
        co_ = tco_;
        for (bool& m : splitMoving_) m = false;
        for (int b = 0; b < kBands; ++b) { wa_[b] = twa_[b]; wc_[b] = twc_[b]; widthMoving_[b] = false; }
        coefMoving_ = false;
        updateWidthOn();
    }

    void clearBand(int b)
    {
        for (int l = 2 * b; l < 2 * b + 2; ++l) { e0_[l] = e1_[l] = gs_[l] = 0.0f; hold_[l] = 0; }
    }

    void clearLanes()
    {
        for (int b = 0; b < enh_detail::kBands; ++b) clearBand(b);
    }

    void clearState()
    {
        xo_.clear();
        clearLanes();
        eg_[0] = eg_[1] = 0.0f;
    }

    double fs_ = 44100.0;
    EnhancerSettings s_;

    // time constants
    float aN_ = 0.0f, rN_ = 0.0f, cR_ = 0.0f, cA_ = -1.0f, kG_ = 0.0f, cRmp_ = 1.0f, invRmp_ = 1.0f;
    float cX_ = 1.0f, invCX_ = 1.0f, tGate_ = 0.0f;
    double kXo_ = 0.0;
    int holdN_ = 0;
    enh_detail::SoftLawTable soft_;

    // gains: current and target
    float cur_[kNumRamps] = {}, tgt_[kNumRamps] = {};
    bool rampMoving_ = false;

    // crossover and width: current and target
    enh_detail::SplitCoefs co_ {}, tco_ {};
    double fEff_[enh_detail::kSplits] = { -1.0, -1.0, -1.0, -1.0 };
    bool splitMoving_[enh_detail::kSplits] = {};
    double wa_[enh_detail::kBands] = { 1, 1, 1, 1, 1 }, wc_[enh_detail::kBands] = {};
    double twa_[enh_detail::kBands] = { 1, 1, 1, 1, 1 }, twc_[enh_detail::kBands] = {};
    double wEff_[enh_detail::kBands] = { -1, -1, -1, -1, -1 };
    bool widthMoving_[enh_detail::kBands] = {};
    bool coefMoving_ = false, widthOn_ = false;

    // state
    enh_detail::Crossover xo_;
    float e0_[enh_detail::kLanes] = {}, e1_[enh_detail::kLanes] = {}, gs_[enh_detail::kLanes] = {};
    int hold_[enh_detail::kLanes] = {};
    float eg_[2] = { 0.0f, 0.0f };
    float fade_ = 1.0f;
    bool bandOn_[enh_detail::kBands] = {};
    bool enhOn_ = false, firstBlock_ = true;
};

} // namespace auxiox

#endif // AUXIOX_ENHANCER_H

// densify.h - Auxiox DENSIFY module (shared by every Auxiox plugin): stereo low-end, harmonics and punch enhancer.
//
// SPDX-License-Identifier: MIT
//
// A fixed chain driven by 16 controls through "link laws".
//
//   [0] pre-trim -8.5 dB ─► [1] Input ─► [2] HPF 20 Hz ─► [3] Harmonic Exciter (Magic, Punch, ST Image)
//   ─► [4] Bass Harmonics (Low, Low Note) ─► [5] 8 kHz shelf (High) ─► [6] Multiband (Body, Focus, High)
//   ─► [7] Body trim ─► [8] HPF 20 Hz ─► [9] Low makeup ─► [10] Pusher ─► [11] Clip / Limit ─► [12] Output
//
// Section switches (Low In, Body In, Magic In, High In) crossfade their stages over 10 ms.
// The whole module has a power switch (30 ms crossfade). Off = a plain 64-sample delay, so the
// plugin's latency never changes. The output stage always runs through a 64-sample look-ahead
// delay (the limiter's; the clipper uses the same delayed signal), so Clip and Limit have the
// same latency.
//
// Design choices:
//   * Exciter split: complementary tree of 2nd-order low-passes (bands sum to the input).
//   * Exciter curve gain g = (C / (C + |xn|^3))^P from a lookup table, P and C derived from the
//     saturator's ratio 5 and threshold -25.8 dB. Gain-smoother release 0.16 ms (see prepare()).
//   * Bass harmonics: a normalised Chebyshev T2/T3 mix of the mono low band, band-passed to
//     2..6 x f0 and re-scaled to the band envelope; its output scale (5.0) is calibrated so the
//     2nd harmonic is about -20 dB below the bass at Low = 0 and level with it at Low = 20, and
//     a limiter (ceiling 0.5, 50 ms release) keeps it in range.
//   * Multiband: Linkwitz-Riley 4th-order tree with all-pass compensation; only the Mid band
//     (Body) has real dynamics (4:1, 6 dB knee); Presence, High and bell 2 are static gains
//     (their range is 0 dB).
//   * Limiter: stereo linked, 64-sample look-ahead, sliding minimum + box smoothing (never
//     overshoots), release 1..50 ms depending on how long it has been limiting.
//
// CPU: about 50 double-precision biquads, 10 normalised saturators (table lookups, no powf)
// and the limiter per stereo sample. When the module is off it only runs its delay line.

#ifndef AUXIOX_DENSIFY_H
#define AUXIOX_DENSIFY_H

#include <cmath>
#include <cstdint>
#include <cstring>

namespace auxiox {

struct DensifySettings
{
    int   lowNote = 0;        // 0..13
    float low     = 0.0f;     // 0..20
    float body    = 0.0f;     // 0..20
    float magic   = 0.0f;     // 0..100
    float focus   = 0.0f;     // 0..100
    float punch   = 0.0f;     // 0..10
    float high    = 0.0f;     // 0..10
    float stImage = 0.0f;     // 0..20
    float input   = 0.0f;     // dB, -24..24
    float pusher  = 0.0f;     // dB, 0..24
    float output  = 0.0f;     // dB, -24..0
    int   mode    = 0;        // 0 Clip, 1 Limit
    bool  lowOn = true, bodyOn = true, magicOn = true, highOn = true;
    bool  enabled = false;    // module power
};

namespace densify_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr int    kLatency = 64;                 // look-ahead delay (samples)
constexpr int    kWindow  = kLatency + 1;       // limiter window: delay = window - 1
constexpr int    kCtrl    = 32;                 // control-rate interval (samples)
constexpr double kCeil    = 0.98855309465693886; // -0.1 dBFS
constexpr double kPreTrimDb = -8.5;
constexpr double kLowNoteHz[14] = { 37, 39, 41, 44, 46, 49, 52, 55, 58, 62, 65, 69, 73, 78 };

// Exciter
constexpr double kSplitHz[4] = { 90, 500, 2594, 9310 };
constexpr double kSplitQ[4]  = { 0.611, 0.568, 0.564, 0.627 };
constexpr double kSynthBase[5] = { 8.8, 9.0, 12.7, 10.0, 10.0 };
constexpr double kDrive    = 100.0;             // 40 dB
constexpr double kGmaxInv  = 0.0031622776601683794;   // 1 / 10^(50/20)
constexpr double kSatT     = 0.051286138399136;  // 10^(-25.8/20)
constexpr double kSatN     = 3.0;
constexpr double kSatP     = (1.0 - 1.0 / 5.0) / 3.0;   // 0.26667
constexpr double kGateEnv  = 0.0316227766 ;       // -70 dB on the band input, x 100 drive
constexpr int    kLutSize  = 4096;
constexpr double kLutMax   = 4.0;               // |xn| range of the table

// Bass harmonics
constexpr double kHarmClip = 0.5;
constexpr double kHarmScale = 5.0;              // calibration of the bass harmonics generator

// Multiband
constexpr double kXoverHz[3] = { 60, 1160, 4892 };
constexpr double kMidThrDb = 0.0, kMidKneeDb = 6.0, kMidRatio = 4.0;
constexpr double kMidAttMs = 13.3, kMidRelMs = 5.0;

inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double onePole(double ms, double fs) { const double n = ms * 0.001 * fs; return n > 0.0 ? std::exp(-1.0 / n) : 0.0; }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Piecewise-linear link law: points (control value, target), linear in between, held outside.
struct Pt { double x, y; };
template <int N>
inline double law(const Pt (&p)[N], double v)
{
    if (v <= p[0].x) return p[0].y;
    for (int i = 1; i < N; ++i)
        if (v <= p[i].x) return p[i - 1].y + (p[i].y - p[i - 1].y) * (v - p[i - 1].x) / (p[i].x - p[i - 1].x);
    return p[N - 1].y;
}
// Link laws
constexpr Pt kLawLowIntensity[] = { {0, -24.0}, {20, -4.0} };
constexpr Pt kLawLowMakeup[]    = { {0, 8.0}, {9.96, 7.0}, {20, 6.5} };
constexpr Pt kLawBodyMakeup[]   = { {0, 0.0}, {20, 3.8} };
constexpr Pt kLawBodyRange[]    = { {0, 0.0}, {8.16, -4.0}, {20, -4.0} };
constexpr Pt kLawBodyTrim[]     = { {0, 0.0}, {20, -2.0} };
constexpr Pt kLawMagicOffset[]  = { {0, 0.0}, {100, 30.4} };
constexpr Pt kLawMagicOut[]     = { {0, 0.0}, {54.5, -1.0}, {100, -8.0} };
constexpr Pt kLawFocusMakeup[]  = { {0, 0.0}, {100, 4.0} };
constexpr Pt kLawFocusThr[]     = { {0, 0.0}, {100, -18.5} };   // no audible effect (range 0), kept for completeness
constexpr Pt kLawPunchMs[]      = { {0, 0.0}, {10, 5.0} };
constexpr Pt kLawHighShelf[]    = { {0, 0.0}, {10, 2.58} };
constexpr Pt kLawHighMakeup[]   = { {0, 0.0}, {10, 5.1} };
constexpr Pt kLawWidthC[]       = { {0, 1.0}, {20, 2.5} };
constexpr Pt kLawWidthD[]       = { {0, 1.0}, {20, 3.0} };

// Double-precision biquad, transposed direct form II.
struct BQ
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double run(double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0.0; }
    void set(double c0, double c1, double c2, double d0, double d1, double d2)
    { const double i = 1.0 / d0; b0 = c0 * i; b1 = c1 * i; b2 = c2 * i; a1 = d1 * i; a2 = d2 * i; }
    void lowpass(double f, double q, double fs)
    { const double w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
      set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highpass(double f, double q, double fs)
    { const double w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
      set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void allpass(double f, double q, double fs)
    { const double w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
      set(1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al); }
    void peaking(double f, double q, double db, double fs)
    { const double A = std::pow(10.0, db / 40.0), w = 2 * kPi * f / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
      set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
    void highShelf(double f, double db, double fs)   // RBJ, slope S = 1
    { const double A = std::pow(10.0, db / 40.0), w = 2 * kPi * f / fs, c = std::cos(w);
      const double al = std::sin(w) / 2.0 * std::sqrt(2.0), sa = 2.0 * std::sqrt(A) * al;
      set(A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
          (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa); }
};

// 1st-order all-pass: y = c*x + x[n-1] - c*y[n-1].
struct AP1
{
    double c = 0, x1 = 0, y1 = 0;
    void set(double f, double fs) { const double t = std::tan(kPi * f / fs); c = (t - 1.0) / (t + 1.0); }
    double run(double x) { const double y = c * x + x1 - c * y1; x1 = x; y1 = y; return y; }
    void reset() { x1 = y1 = 0.0; }
};

// Smoothed value (one-pole).
struct Sm
{
    double cur = 0, tgt = 0;
    double step(double c) { cur = tgt + (cur - tgt) * c; return cur; }
    void snap() { cur = tgt; }
};

// Fast log2 / exp2 (same as the shaper's), for the curve's asymptote above the table.
inline double fastLog2(double x)
{
    uint64_t bits; std::memcpy(&bits, &x, sizeof bits);
    int e = (int)((bits >> 52) & 0x7FFu) - 1023;
    bits = (bits & 0x000FFFFFFFFFFFFFull) | 0x3FF0000000000000ull;
    double m; std::memcpy(&m, &bits, sizeof m);
    if (m > 1.4142135623730951) { m *= 0.5; ++e; }
    const double t = (m - 1.0) / (m + 1.0), t2 = t * t;
    return (double)e + t * (2.8853900817779268 + t2 * (0.9617966939259756 + t2 * (0.5770780163555854
                       + t2 * (0.4121985831111324 + t2 * 0.3205988979753252))));
}
inline double fastExp2(double p)
{
    p = clampd(p, -60.0, 60.0);
    const int ip = (int)(p + 60.5) - 60;
    const double y = (p - (double)ip) * 0.6931471805599453;
    const double r = 1.0 + y * (1.0 + y * (0.5 + y * (1.0 / 6.0 + y * (1.0 / 24.0 + y * (1.0 / 120.0
                     + y * (1.0 / 720.0 + y * (1.0 / 5040.0)))))));
    const uint64_t bits = (uint64_t)(ip + 1023) << 52;
    double scale; std::memcpy(&scale, &bits, sizeof scale);
    return r * scale;
}

} // namespace densify_detail

class Densify
{
public:
    static constexpr int kLatency = densify_detail::kLatency;

    void prepare(double sampleRate)
    {
        using namespace densify_detail;
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        c20_ = onePole(20.0, fs_);
        c10_ = onePole(10.0, fs_);
        powerStep_ = 1.0 / (0.030 * fs_);
        // Exciter envelopes and curve table.
        aAtt_ = std::exp(-1.0 / (0.001 * 1.0 * fs_));
        aRel_ = std::exp(-1.0 / (0.001 * 500.0 * fs_));
        // Gain-smoother release 160 microseconds (0.16 ms). With Punch = 0 the curve gain is meant
        // to act per sample (a waveshaper), which only holds with a release far shorter than a
        // cycle. A release of 160 ms would hold the gain down for many cycles and the exciter
        // would hardly distort at all.
        cRelSyn_ = std::exp(-1.0 / (0.000160 * fs_));
        const double C = std::pow(kSatT, kSatN);
        satC_ = C;
        for (int i = 0; i <= kLutSize; ++i)
        {
            const double xn = kLutMax * i / kLutSize;
            lut_[i] = (float)std::pow(C / (C + xn * xn * xn), kSatP);
        }
        for (int k = 0; k < 4; ++k) for (int ch = 0; ch < 2; ++ch) split_[k][ch].lowpass(kSplitHz[k], kSplitQ[k], fs_);
        // Subsonic high-passes, bell 2.
        for (int ch = 0; ch < 2; ++ch) { hp1_[ch].highpass(20.0, 1.0, fs_); hp2_[ch].highpass(20.0, 1.0, fs_); bell_[ch].peaking(5003.0, 1.65, 1.0, fs_); }
        // Multiband LR4 tree.
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int s = 0; s < 2; ++s)
            {
                xLo_[1][ch][s].lowpass(kXoverHz[1], 0.7071067811865476, fs_);  xHi_[1][ch][s].highpass(kXoverHz[1], 0.7071067811865476, fs_);
                xLo_[0][ch][s].lowpass(kXoverHz[0], 0.7071067811865476, fs_);  xHi_[0][ch][s].highpass(kXoverHz[0], 0.7071067811865476, fs_);
                xLo_[2][ch][s].lowpass(kXoverHz[2], 0.7071067811865476, fs_);  xHi_[2][ch][s].highpass(kXoverHz[2], 0.7071067811865476, fs_);
            }
            apLo_[ch].allpass(kXoverHz[2], 0.7071067811865476, fs_);   // low branch: compensate the 4892 Hz split
            apHi_[ch].allpass(kXoverHz[0], 0.7071067811865476, fs_);   // high branch: compensate the 60 Hz split
        }
        midAtt_ = onePole(kMidAttMs, fs_);
        midRel_ = onePole(kMidRelMs, fs_);
        // Bass harmonics.
        bassEnvRel_ = onePole(30.0, fs_);
        harmRel_ = 1.0 - onePole(50.0, fs_);
        // Limiter.
        limSustain_ = onePole(200.0, fs_);
        lastLowNote_ = -1;
        lastShelfDb_ = -1e9;
        updateTargets();
        updateControl();
    }

    void setSettings(const DensifySettings& s)
    {
        const bool wasEnabled = s_.enabled;
        s_ = s;
        if (s_.enabled && !wasEnabled && power_ <= 0.0) clearState();   // start clean when switched on
        updateTargets();
    }

    void reset()
    {
        clearState();
        for (int i = 0; i < kLatency; ++i) dryL_[i] = dryR_[i] = 0.0f;
        dryPos_ = 0;
        snapAll();
        power_ = s_.enabled ? 1.0 : 0.0;
        updateControl();
    }

    // In place, stereo. Output is delayed by kLatency samples, whether the module is on or off.
    void process(float* left, float* right, int numFrames)
    {
        using namespace densify_detail;
        const double target = s_.enabled ? 1.0 : 0.0;
        if (power_ == 0.0 && target == 0.0)
        {
            // Off: just the delay (bit-exact).
            for (int i = 0; i < numFrames; ++i)
            {
                const float l = left[i], r = right[i];
                left[i] = dryL_[dryPos_];
                right[i] = dryR_[dryPos_];
                dryL_[dryPos_] = l;
                dryR_[dryPos_] = r;
                dryPos_ = dryPos_ + 1 == kLatency ? 0 : dryPos_ + 1;
            }
            return;
        }
        for (int i = 0; i < numFrames; ++i)
        {
            if (ctrlCount_ == 0) updateControl();
            ctrlCount_ = ctrlCount_ + 1 == kCtrl ? 0 : ctrlCount_ + 1;

            const float inL = left[i], inR = right[i];
            double l, r;
            processSample(inL, inR, l, r);

            // Module power crossfade against the dry signal delayed by the same latency.
            const float dl = dryL_[dryPos_], dr = dryR_[dryPos_];
            dryL_[dryPos_] = inL;
            dryR_[dryPos_] = inR;
            dryPos_ = dryPos_ + 1 == kLatency ? 0 : dryPos_ + 1;
            if (power_ != target)
                power_ = power_ < target ? (power_ + powerStep_ < target ? power_ + powerStep_ : target)
                                         : (power_ - powerStep_ > target ? power_ - powerStep_ : target);
            if (power_ >= 1.0) { left[i] = (float)l; right[i] = (float)r; }
            else
            {
                left[i]  = (float)(dl + (l - dl) * power_);
                right[i] = (float)(dr + (r - dr) * power_);
            }
        }
        if (!std::isfinite(hp1_[0].z1 + hp1_[1].z1 + gLim_ + midEnv_ + bassEnv_ + harmGain_)) clearState();
    }

    // Clipper gain reduction since the last call (1 = none), for a meter.
    float takeClipGainReduction() { const float g = (float)grMin_; grMin_ = 1.0; return g; }

    // What each section did since the last call, for the screen's activity meters:
    // the peak level of the added bass harmonics and of the exciter's added signal (linear),
    // and the lowest gain of the body compressor and of the output stage (1 = no reduction).
    // All rest values while the module is off.
    struct Stats { float harmonics = 0.0f, exciter = 0.0f, bodyGain = 1.0f, outGain = 1.0f; };
    Stats takeStats()
    {
        Stats st;
        st.harmonics = (float)statHarm_;
        st.exciter   = (float)statExcite_;
        st.bodyGain  = (float)statBody_;
        st.outGain   = (float)statOut_;
        statHarm_ = statExcite_ = 0.0;
        statBody_ = statOut_ = 1.0;
        return st;
    }

    // Law evaluation, exposed for tests.
    static double lawLowIntensity(double v) { return densify_detail::law(densify_detail::kLawLowIntensity, v); }
    static double lawLowMakeup(double v)    { return densify_detail::law(densify_detail::kLawLowMakeup, v); }
    static double lawBodyMakeup(double v)   { return densify_detail::law(densify_detail::kLawBodyMakeup, v); }
    static double lawBodyRange(double v)    { return densify_detail::law(densify_detail::kLawBodyRange, v); }
    static double lawBodyTrim(double v)     { return densify_detail::law(densify_detail::kLawBodyTrim, v); }
    static double lawMagicOffset(double v)  { return densify_detail::law(densify_detail::kLawMagicOffset, v); }
    static double lawMagicOut(double v)     { return densify_detail::law(densify_detail::kLawMagicOut, v); }
    static double lawFocusMakeup(double v)  { return densify_detail::law(densify_detail::kLawFocusMakeup, v); }
    static double lawPunchMs(double v)      { return densify_detail::law(densify_detail::kLawPunchMs, v); }
    static double lawHighShelf(double v)    { return densify_detail::law(densify_detail::kLawHighShelf, v); }
    static double lawHighMakeup(double v)   { return densify_detail::law(densify_detail::kLawHighMakeup, v); }
    static double lawWidthC(double v)       { return densify_detail::law(densify_detail::kLawWidthC, v); }
    static double lawWidthD(double v)       { return densify_detail::law(densify_detail::kLawWidthD, v); }
    double curveGain(double xn) const { return curve(xn); }

private:
    enum SmIdx {
        kGIn = 0, kGMagicOut, kLsynA, kLsynB, kLsynC, kLsynD, kLsynE, kWC, kWD, kLint, kShelfDb,
        kGMid, kMidRange, kGPres, kGHigh, kGBodyTrim, kGLowMakeup, kGPusher, kGOut, kPunchMs,
        kXMagic, kXLow, kXHigh, kXMode, kNumSm
    };

    void updateTargets()
    {
        using namespace densify_detail;
        const DensifySettings& s = s_;
        sm_[kGIn].tgt = dbToGain(s.input);
        sm_[kGMagicOut].tgt = dbToGain(law(kLawMagicOut, s.magic));
        const double offset = law(kLawMagicOffset, s.magic);
        for (int b = 0; b < 5; ++b)
        {
            const double level = kSynthBase[b] + offset;
            sm_[kLsynA + b].tgt = level <= 0.0 ? 0.0 : dbToGain(level - 58.0);
        }
        sm_[kWC].tgt = law(kLawWidthC, s.stImage);
        sm_[kWD].tgt = law(kLawWidthD, s.stImage);
        sm_[kLint].tgt = dbToGain(law(kLawLowIntensity, s.low));
        sm_[kShelfDb].tgt = law(kLawHighShelf, s.high);
        sm_[kGMid].tgt = s.bodyOn ? dbToGain(law(kLawBodyMakeup, s.body)) : 1.0;
        sm_[kMidRange].tgt = s.bodyOn ? law(kLawBodyRange, s.body) : 0.0;
        sm_[kGPres].tgt = s.magicOn ? dbToGain(law(kLawFocusMakeup, s.focus)) : 1.0;
        sm_[kGHigh].tgt = s.highOn ? dbToGain(law(kLawHighMakeup, s.high)) : 1.0;
        sm_[kGBodyTrim].tgt = s.bodyOn ? dbToGain(law(kLawBodyTrim, s.body)) : 1.0;
        sm_[kGLowMakeup].tgt = dbToGain(law(kLawLowMakeup, s.low));
        sm_[kGPusher].tgt = dbToGain(s.pusher);
        sm_[kGOut].tgt = dbToGain(s.output);
        sm_[kPunchMs].tgt = law(kLawPunchMs, s.punch);
        sm_[kXMagic].tgt = s.magicOn ? 1.0 : 0.0;
        sm_[kXLow].tgt = s.lowOn ? 1.0 : 0.0;
        sm_[kXHigh].tgt = s.highOn ? 1.0 : 0.0;
        sm_[kXMode].tgt = s.mode == 1 ? 1.0 : 0.0;
    }

    void snapAll() { for (densify_detail::Sm& m : sm_) m.snap(); }

    // Control rate (every 32 samples): coefficients that follow smoothed values.
    void updateControl()
    {
        using namespace densify_detail;
        const int ln = s_.lowNote < 0 ? 0 : (s_.lowNote > 13 ? 13 : s_.lowNote);
        if (ln != lastLowNote_)
        {
            const double f0 = kLowNoteHz[ln];
            for (int ch = 0; ch < 2; ++ch) { bassAp1_[ch].set(f0, fs_); bassAp2_[ch].allpass(f0, 1.0, fs_); }
            bassHp_.highpass(2.0 * f0, 0.7071067811865476, fs_);
            bassLp_.lowpass(6.0 * f0, 0.7071067811865476, fs_);
            lastLowNote_ = ln;
        }
        const double shelf = sm_[kShelfDb].cur;
        if (std::fabs(shelf - lastShelfDb_) > 1e-4)
        {
            for (int ch = 0; ch < 2; ++ch) shelf_[ch].highShelf(8000.0, shelf, fs_);
            lastShelfDb_ = shelf;
        }
        const double punch = sm_[kPunchMs].cur;
        cAttSyn_ = punch > 1e-6 ? std::exp(-1.0 / (0.001 * punch * fs_)) : 0.0;

        // Mid band (Body) compressor gain, from the detector, interpolated over the next 32 samples.
        const double levelDb = 20.0 * std::log10(midEnv_ + 1e-12);
        const double over = levelDb - kMidThrDb;
        double knee;
        if (over <= -kMidKneeDb / 2) knee = 0.0;
        else if (over >= kMidKneeDb / 2) knee = over;
        else knee = (over + kMidKneeDb / 2) * (over + kMidKneeDb / 2) / (2.0 * kMidKneeDb);
        double gr = -(1.0 - 1.0 / kMidRatio) * knee;
        const double range = sm_[kMidRange].cur;
        if (gr < range) gr = range;
        midGrFrom_ = midGrTo_;
        midGrTo_ = std::pow(10.0, gr / 20.0);
        midGrStep_ = (midGrTo_ - midGrFrom_) / kCtrl;
        midGr_ = midGrFrom_;

        // Limiter release: 1 ms, longer (up to 50 ms) while limiting is sustained.
        const double relMs = 1.0 + 49.0 * limHeld_;
        limRel_ = 1.0 - onePole(relMs, fs_);
    }

    double curve(double xn) const
    {
        using namespace densify_detail;
        if (xn < kLutMax)
        {
            const double pos = xn * (kLutSize / kLutMax);
            const int i = (int)pos;
            const double f = pos - i;
            return lut_[i] + (lut_[i + 1] - lut_[i]) * f;
        }
        // Asymptote C^P * xn^(-N*P).
        return fastExp2(kSatP * (fastLog2(satC_) - kSatN * fastLog2(xn)));
    }

    void processSample(float inL, float inR, double& outL, double& outR)
    {
        using namespace densify_detail;
        for (int k = 0; k < kNumSm; ++k) sm_[k].step(k >= kXMagic ? c10_ : c20_);

        // [0] pre-trim, [1] input, [2] subsonic high-pass
        const double gIn = dbToGainPreTrim() * sm_[kGIn].cur;
        double x[2] = { hp1_[0].run(inL * gIn), hp1_[1].run(inR * gIn) };

        // [3] Harmonic Exciter
        {
            double bands[2][5];
            for (int ch = 0; ch < 2; ++ch)
            {
                double rest = x[ch];
                for (int k = 0; k < 4; ++k) { bands[ch][k] = split_[k][ch].run(rest); rest -= bands[ch][k]; }
                bands[ch][4] = rest;
            }
            // Width on bands C and D.
            for (int b = 2; b <= 3; ++b)
            {
                const double w = sm_[b == 2 ? kWC : kWD].cur;
                if (w != 1.0)
                {
                    const double m = 0.5 * (bands[0][b] + bands[1][b]), sd = 0.5 * (bands[0][b] - bands[1][b]) * w;
                    bands[0][b] = m + sd;
                    bands[1][b] = m - sd;
                }
            }
            const double gOut = sm_[kGMagicOut].cur;
            double y[2], wetPeak = 0.0;
            for (int ch = 0; ch < 2; ++ch)
            {
                double dry = 0.0, wet = 0.0;
                for (int b = 0; b < 5; ++b)
                {
                    const double u = bands[ch][b];
                    dry += u;
                    const double xs = u * kDrive, ax = std::fabs(xs);
                    double& p = synP_[ch][b];
                    double& e = synE_[ch][b];
                    double& s = synS_[ch][b];
                    const double pr = aRel_ * p + (1.0 - aRel_) * ax;
                    p = ax > pr ? ax : pr;
                    e = aAtt_ * e + (1.0 - aAtt_) * p;
                    const double g = curve(ax / (e + kGmaxInv));
                    if (e > kGateEnv)
                    {
                        const double d = s - g;
                        s = g + d * (d >= 0.0 ? cAttSyn_ : cRelSyn_);
                    }
                    else s = 1.0;
                    wet += xs * s * sm_[kLsynA + b].cur;
                }
                wet = clampd(wet, -4.0, 4.0);
                y[ch] = gOut * (dry + wet);
                const double aw = std::fabs(gOut * wet);
                if (aw > wetPeak) wetPeak = aw;
            }
            const double w = sm_[kXMagic].cur;
            if (wetPeak * w > statExcite_) statExcite_ = wetPeak * w;
            for (int ch = 0; ch < 2; ++ch) x[ch] = w >= 1.0 ? y[ch] : x[ch] + (y[ch] - x[ch]) * w;
        }

        // [4] Bass Harmonics
        {
            double lp[2], a2[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const double A1 = bassAp1_[ch].run(x[ch]);
                const double A2 = bassAp2_[ch].run(x[ch]);
                lp[ch] = 0.5 * (A1 + A2);
                a2[ch] = A2;                      // HP + LP = A2: the original bass, all-passed
            }
            const double m = 0.25 * (lp[0] + lp[1]);
            const double am = std::fabs(m);
            bassEnv_ = am > bassEnv_ ? am : bassEnv_ * bassEnvRel_;
            const double xn = clampd(m / (bassEnv_ + 1e-4), -1.0, 1.0);
            const double cheb = 0.6 * (2.0 * xn * xn - 1.0) + 0.4 * (4.0 * xn * xn * xn - 3.0 * xn);
            const double harm = bassLp_.run(bassHp_.run(cheb)) * bassEnv_;
            const double ah = std::fabs(harm);
            const double gl = ah > kHarmClip ? kHarmClip / ah : 1.0;
            harmGain_ = harmGain_ > gl ? gl : harmGain_ + (gl - harmGain_) * harmRel_;
            const double harmOut = harm * harmGain_ * sm_[kLint].cur * kHarmScale;
            const double w = sm_[kXLow].cur;
            if (std::fabs(harmOut) * w > statHarm_) statHarm_ = std::fabs(harmOut) * w;
            for (int ch = 0; ch < 2; ++ch)
            {
                const double yb = a2[ch] + harmOut;
                x[ch] = w >= 1.0 ? yb : x[ch] + (yb - x[ch]) * w;
            }
        }

        // [5] HF shelf
        {
            const double w = sm_[kXHigh].cur;
            for (int ch = 0; ch < 2; ++ch)
            {
                const double ys = shelf_[ch].run(x[ch]);
                x[ch] = w >= 1.0 ? ys : x[ch] + (ys - x[ch]) * w;
            }
        }

        // [6] Multiband: LR4 tree with all-pass compensation, band gains, bell 2
        {
            double b[2][4];
            for (int ch = 0; ch < 2; ++ch)
            {
                double lo = xLo_[1][ch][1].run(xLo_[1][ch][0].run(x[ch]));
                double hi = xHi_[1][ch][1].run(xHi_[1][ch][0].run(x[ch]));
                lo = apLo_[ch].run(lo);
                hi = apHi_[ch].run(hi);
                b[ch][0] = xLo_[0][ch][1].run(xLo_[0][ch][0].run(lo));
                b[ch][1] = xHi_[0][ch][1].run(xHi_[0][ch][0].run(lo));
                b[ch][2] = xLo_[2][ch][1].run(xLo_[2][ch][0].run(hi));
                b[ch][3] = xHi_[2][ch][1].run(xHi_[2][ch][0].run(hi));
            }
            // Mid band detector (stereo linked peak, 13.3 ms attack / 5 ms release).
            const double am = std::fabs(b[0][1]) > std::fabs(b[1][1]) ? std::fabs(b[0][1]) : std::fabs(b[1][1]);
            midEnv_ = am + (midEnv_ - am) * (am > midEnv_ ? midAtt_ : midRel_);
            midGr_ += midGrStep_;
            const double gMid = sm_[kGMid].cur * midGr_;   // Body In = Out: range 0, so midGr_ returns to 1 smoothly
            if (midGr_ < statBody_) statBody_ = midGr_;
            const double gPres = sm_[kGPres].cur, gHigh = sm_[kGHigh].cur;
            for (int ch = 0; ch < 2; ++ch)
            {
                const double sum = b[ch][0] + b[ch][1] * gMid + b[ch][2] * gPres + b[ch][3] * gHigh;
                x[ch] = bell_[ch].run(sum);
            }
        }

        // [7] Body trim, [8] subsonic high-pass, [9] low makeup, [10] pusher
        const double gPost = sm_[kGBodyTrim].cur;
        const double gPush = sm_[kGLowMakeup].cur * sm_[kGPusher].cur;
        for (int ch = 0; ch < 2; ++ch) x[ch] = hp2_[ch].run(x[ch] * gPost) * gPush;

        // [11] Output stage: 64-sample look-ahead; clipper and limiter on the delayed signal.
        const double peak = std::fabs(x[0]) > std::fabs(x[1]) ? std::fabs(x[0]) : std::fabs(x[1]);
        const double req = peak > kCeil ? kCeil / peak : 1.0;
        // sliding minimum of req over the last kWindow samples (monotonic deque)
        const int64_t t = limTime_++;
        while (dqCount_ > 0 && dqVal_[(dqHead_ + dqCount_ - 1) & 127] >= req) --dqCount_;
        dqVal_[(dqHead_ + dqCount_) & 127] = req;
        dqTime_[(dqHead_ + dqCount_) & 127] = t;
        ++dqCount_;
        while (dqTime_[dqHead_] <= t - kWindow) { dqHead_ = (dqHead_ + 1) & 127; --dqCount_; }
        const double hold = dqVal_[dqHead_];
        // box average over kWindow samples (running sum)
        boxSum_ += hold - box_[boxPos_];
        box_[boxPos_] = hold;
        boxPos_ = boxPos_ + 1 == kWindow ? 0 : boxPos_ + 1;
        if (boxPos_ == 0) { double s = 0.0; for (int k = 0; k < kWindow; ++k) s += box_[k]; boxSum_ = s; }   // no drift
        const double avg = boxSum_ / kWindow;
        gLim_ = avg < gLim_ ? avg : gLim_ + (avg - gLim_) * limRel_;
        limHeld_ = (gLim_ < 0.999 ? 1.0 : 0.0) + (limHeld_ - (gLim_ < 0.999 ? 1.0 : 0.0)) * limSustain_;

        const double d0 = laL_[laPos_], d1 = laR_[laPos_];
        laL_[laPos_] = x[0];
        laR_[laPos_] = x[1];
        laPos_ = laPos_ + 1 == kLatency ? 0 : laPos_ + 1;
        const double wMode = sm_[kXMode].cur;
        const double gOut = sm_[kGOut].cur;
        double y[2];
        const double din[2] = { d0, d1 };
        if (wMode >= 0.5 && gLim_ < statOut_) statOut_ = gLim_;
        for (int ch = 0; ch < 2; ++ch)
        {
            const double a = std::fabs(din[ch]);
            if (a > kCeil && kCeil / a < grMin_) grMin_ = kCeil / a;
            if (wMode < 0.5 && a > kCeil && kCeil / a < statOut_) statOut_ = kCeil / a;
            const double clip = clampd(din[ch], -kCeil, kCeil);
            const double lim = clampd(din[ch] * gLim_, -kCeil, kCeil);
            y[ch] = (wMode <= 0.0 ? clip : (wMode >= 1.0 ? lim : clip + (lim - clip) * wMode)) * gOut;
        }
        outL = y[0];
        outR = y[1];
    }

    static double dbToGainPreTrim() { return 0.37583740428844414; }   // 10^(-8.5/20)

    void clearState()
    {
        for (auto& a : split_) for (auto& b : a) b.reset();
        for (int ch = 0; ch < 2; ++ch)
        {
            hp1_[ch].reset(); hp2_[ch].reset(); bell_[ch].reset(); shelf_[ch].reset();
            bassAp1_[ch].reset(); bassAp2_[ch].reset(); apLo_[ch].reset(); apHi_[ch].reset();
            for (int k = 0; k < 3; ++k) for (int s = 0; s < 2; ++s) { xLo_[k][ch][s].reset(); xHi_[k][ch][s].reset(); }
            for (int b = 0; b < 5; ++b) { synP_[ch][b] = 0.0; synE_[ch][b] = 0.0; synS_[ch][b] = 1.0; }
        }
        bassHp_.reset(); bassLp_.reset();
        bassEnv_ = 0.0; harmGain_ = 1.0;
        midEnv_ = 0.0; midGr_ = midGrFrom_ = midGrTo_ = 1.0; midGrStep_ = 0.0;
        for (int i = 0; i < kLatency; ++i) laL_[i] = laR_[i] = 0.0;
        laPos_ = 0;
        for (int i = 0; i < densify_detail::kWindow; ++i) box_[i] = 1.0;
        boxSum_ = densify_detail::kWindow; boxPos_ = 0;
        dqHead_ = 0; dqCount_ = 0; limTime_ = 0;
        gLim_ = 1.0; limHeld_ = 0.0; grMin_ = 1.0;
        ctrlCount_ = 0;
    }

    DensifySettings s_;
    double fs_ = 44100.0, c20_ = 0.0, c10_ = 0.0, powerStep_ = 0.001, power_ = 0.0;
    densify_detail::Sm sm_[kNumSm];
    int ctrlCount_ = 0;

    // Exciter
    densify_detail::BQ split_[4][2];
    double synP_[2][5] = {}, synE_[2][5] = {}, synS_[2][5] = { {1, 1, 1, 1, 1}, {1, 1, 1, 1, 1} };
    double aAtt_ = 0, aRel_ = 0, cAttSyn_ = 0, cRelSyn_ = 0, satC_ = 1e-4;
    float  lut_[densify_detail::kLutSize + 1] = {};
    // Bass harmonics
    densify_detail::AP1 bassAp1_[2];
    densify_detail::BQ  bassAp2_[2], bassHp_, bassLp_;
    double bassEnv_ = 0.0, bassEnvRel_ = 0.0, harmGain_ = 1.0, harmRel_ = 0.0;
    int lastLowNote_ = -1;
    // Shelf, high-passes, bell
    densify_detail::BQ shelf_[2], hp1_[2], hp2_[2], bell_[2];
    double lastShelfDb_ = -1e9;
    // Multiband
    densify_detail::BQ xLo_[3][2][2], xHi_[3][2][2], apLo_[2], apHi_[2];
    double midEnv_ = 0.0, midAtt_ = 0.0, midRel_ = 0.0, midGr_ = 1.0, midGrFrom_ = 1.0, midGrTo_ = 1.0, midGrStep_ = 0.0;
    // Output stage
    double laL_[densify_detail::kLatency] = {}, laR_[densify_detail::kLatency] = {};
    int laPos_ = 0;
    double dqVal_[128] = {}; int64_t dqTime_[128] = {}; int dqHead_ = 0, dqCount_ = 0; int64_t limTime_ = 0;
    double box_[densify_detail::kWindow] = {}; double boxSum_ = 0.0; int boxPos_ = 0;
    double gLim_ = 1.0, limRel_ = 0.0, limHeld_ = 0.0, limSustain_ = 0.0, grMin_ = 1.0;
    // Screen statistics (takeStats)
    double statHarm_ = 0.0, statExcite_ = 0.0, statBody_ = 1.0, statOut_ = 1.0;
    // Module power bypass
    float dryL_[densify_detail::kLatency] = {}, dryR_[densify_detail::kLatency] = {};
    int dryPos_ = 0;
};

} // namespace auxiox

#endif // AUXIOX_DENSIFY_H

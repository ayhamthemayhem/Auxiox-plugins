// eq.h - Auxiox EQ module (shared by every Auxiox plugin): a seven-band mixing and mastering EQ.
//
// SPDX-License-Identifier: MIT
//
// Bands, in signal order (stereo, both channels share every coefficient):
//
//   LOW CUT    Butterworth high-pass, 12 / 24 / 48 dB per octave, 10..1000 Hz (10 Hz = Off)
//   LOW SHELF  RBJ low shelf, Q 0.707, +-18 dB, 20..1000 Hz
//   LOW MID    RBJ bell, +-18 dB, 40..2000 Hz, Q 0.3..10
//   MID        RBJ bell, +-18 dB, 200..8000 Hz, Q 0.3..10
//   HIGH MID   RBJ bell, +-18 dB, 1..16 kHz, Q 0.3..10
//   HIGH SHELF RBJ high shelf, Q 0.707, +-18 dB, 1..20 kHz
//   HIGH CUT   Butterworth low-pass, 12 / 24 / 48 dB per octave, 1..22 kHz (22 kHz = Off)
//
// The RBJ cookbook designs are the same as CONSOLE's (console.h); bells and shelves are prewarped at their
// frequency, clamped below 0.45 fs. Butterworth cuts are cascades of second-order sections with the
// textbook pole Qs (4th order: 0.541, 1.307; 8th order: 0.510, 0.601, 0.900, 2.563).
//
// Changes glide: every value (gain in dB, frequency and Q on a log scale) follows its target with a 20 ms
// one-pole at the control rate (every 16 samples), and a band's coefficients are redesigned only while one
// of its values moves. A bell or shelf at 0 dB and a cut at Off are skipped entirely, so a flat EQ passes
// the signal bit-exact. Transposed direct form II, double precision.
//
// Power: on / off crossfades over 30 ms; off = untouched. Zero latency.
//
// CPU: at most 4 + 5 + 4 biquads per channel (both cuts at 48 dB, every band in use), usually far fewer;
// coefficient designs (a few pow / sin / cos) only while a value glides.

#ifndef AUXIOX_EQ_H
#define AUXIOX_EQ_H

#include <cmath>

namespace auxiox {

struct EqSettings
{
    bool  enabled = true;
    float lowCutHz = 10.0f;     // 10 = Off
    int   lowCutSlope = 1;      // 0 12 dB, 1 24 dB, 2 48 dB per octave
    float lowShelfDb = 0.0f, lowShelfHz = 100.0f;
    float lowMidDb = 0.0f, lowMidHz = 250.0f, lowMidQ = 1.0f;
    float midDb = 0.0f, midHz = 1000.0f, midQ = 1.0f;
    float highMidDb = 0.0f, highMidHz = 4000.0f, highMidQ = 1.0f;
    float highShelfDb = 0.0f, highShelfHz = 8000.0f;
    float highCutHz = 22000.0f; // 22000 = Off
    int   highCutSlope = 1;
};

namespace eq_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr int    kCtrl = 16;                    // samples per control step
constexpr double kSmoothMs = 20.0;
constexpr double kPowerMs = 30.0;
constexpr float  kLowCutOff = 10.0f, kHighCutOff = 22000.0f;
constexpr double kOffTol = 0.01;                // Hz / dB: closer than this to Off (or 0 dB) is Off

inline bool lowCutOff(double hz) { return hz < kLowCutOff + kOffTol; }
inline bool highCutOff(double hz) { return hz > kHighCutOff - 1.0; }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

struct Coef { double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; };

inline Coef norm(double b0, double b1, double b2, double a0, double a1, double a2)
{
    const double i = 1.0 / a0;
    return { b0 * i, b1 * i, b2 * i, a1 * i, a2 * i };
}
inline double omega(double f, double fs) { return 2.0 * kPi * (f < 0.45 * fs ? f : 0.45 * fs) / fs; }

inline Coef bell(double f, double Q, double db, double fs)
{
    const double A = std::pow(10.0, db / 40.0), w = omega(f, fs), al = std::sin(w) / (2.0 * Q), c = std::cos(w);
    return norm(1.0 + al * A, -2.0 * c, 1.0 - al * A, 1.0 + al / A, -2.0 * c, 1.0 - al / A);
}
inline Coef lowShelf(double f, double db, double fs)
{
    const double A = std::pow(10.0, db / 40.0), w = omega(f, fs), al = std::sin(w) / (2.0 * 0.7071067811865476);
    const double c = std::cos(w), s = 2.0 * std::sqrt(A) * al;
    return norm(A * ((A + 1.0) - (A - 1.0) * c + s), 2.0 * A * ((A - 1.0) - (A + 1.0) * c),
                A * ((A + 1.0) - (A - 1.0) * c - s), (A + 1.0) + (A - 1.0) * c + s,
                -2.0 * ((A - 1.0) + (A + 1.0) * c), (A + 1.0) + (A - 1.0) * c - s);
}
inline Coef highShelf(double f, double db, double fs)
{
    const double A = std::pow(10.0, db / 40.0), w = omega(f, fs), al = std::sin(w) / (2.0 * 0.7071067811865476);
    const double c = std::cos(w), s = 2.0 * std::sqrt(A) * al;
    return norm(A * ((A + 1.0) + (A - 1.0) * c + s), -2.0 * A * ((A - 1.0) + (A + 1.0) * c),
                A * ((A + 1.0) + (A - 1.0) * c - s), (A + 1.0) - (A - 1.0) * c + s,
                2.0 * ((A - 1.0) - (A + 1.0) * c), (A + 1.0) - (A - 1.0) * c - s);
}
// Second-order Butterworth section with pole Q `Q` (RBJ high- / low-pass).
inline Coef cut(double f, double Q, double fs, bool highPass)
{
    const double w = omega(f, fs), al = std::sin(w) / (2.0 * Q), c = std::cos(w);
    if (highPass) return norm((1.0 + c) * 0.5, -(1.0 + c), (1.0 + c) * 0.5, 1.0 + al, -2.0 * c, 1.0 - al);
    return norm((1.0 - c) * 0.5, 1.0 - c, (1.0 - c) * 0.5, 1.0 + al, -2.0 * c, 1.0 - al);
}
// Pole Qs of the Butterworth cascades: 12 dB (1 section), 24 dB (2), 48 dB (4).
constexpr int    kSections[3] = { 1, 2, 4 };
constexpr double kCutQ[3][4] = { { 0.7071067811865476, 0, 0, 0 },
                                 { 0.5411961001461970, 1.3065629648763766, 0, 0 },
                                 { 0.5097955791041592, 0.6013448869350453, 0.8999762231364156, 2.5629154477415055 } };

// One section's state for two channels (transposed direct form II).
struct State
{
    double z1[2] = {}, z2[2] = {};
    void clear() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }
    double run(const Coef& c, int ch, double x)
    {
        const double y = c.b0 * x + z1[ch];
        z1[ch] = c.b1 * x - c.a1 * y + z2[ch];
        z2[ch] = c.b2 * x - c.a2 * y;
        return y;
    }
};

// A value that glides to its target (one-pole at the control rate) and then sits exactly on it.
struct Glide
{
    double cur = 0.0, tgt = 0.0;
    void snap() { cur = tgt; }
    bool tick(double k)     // true while it moved
    {
        if (cur == tgt) return false;
        cur += (tgt - cur) * k;
        if (std::fabs(tgt - cur) < 1e-6 * (1.0 + std::fabs(tgt))) cur = tgt;
        return true;
    }
};

} // namespace eq_detail

class Eq
{
public:
    enum Band { kLowCut, kLowShelf, kLowMid, kMid, kHighMid, kHighShelf, kHighCut, kNumBands };

    void prepare(double sampleRate)
    {
        using namespace eq_detail;
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        kSm_ = 1.0 - std::exp(-(double)kCtrl / (0.001 * kSmoothMs * fs_));
        powerStep_ = 1.0 / (0.001 * kPowerMs * fs_);
        reset();
    }

    void setSettings(const EqSettings& s)
    {
        using namespace eq_detail;
        const bool wasEnabled = s_.enabled;
        s_ = s;
        lowSlope_ = s.lowCutSlope < 0 ? 0 : (s.lowCutSlope > 2 ? 2 : s.lowCutSlope);
        highSlope_ = s.highCutSlope < 0 ? 0 : (s.highCutSlope > 2 ? 2 : s.highCutSlope);
        // Targets: frequencies and Qs as log2, gains in dB.
        auto lg = [](double v) { return std::log2(v); };
        g_[kLowCut][0].tgt  = lg(clampd(s.lowCutHz, kLowCutOff, 1000.0));
        g_[kLowShelf][0].tgt = clampd(s.lowShelfDb, -18.0, 18.0);  g_[kLowShelf][1].tgt = lg(clampd(s.lowShelfHz, 20.0, 1000.0));
        g_[kLowMid][0].tgt  = clampd(s.lowMidDb, -18.0, 18.0);     g_[kLowMid][1].tgt  = lg(clampd(s.lowMidHz, 40.0, 2000.0));
        g_[kLowMid][2].tgt  = lg(clampd(s.lowMidQ, 0.3, 10.0));
        g_[kMid][0].tgt     = clampd(s.midDb, -18.0, 18.0);        g_[kMid][1].tgt     = lg(clampd(s.midHz, 200.0, 8000.0));
        g_[kMid][2].tgt     = lg(clampd(s.midQ, 0.3, 10.0));
        g_[kHighMid][0].tgt = clampd(s.highMidDb, -18.0, 18.0);    g_[kHighMid][1].tgt = lg(clampd(s.highMidHz, 1000.0, 16000.0));
        g_[kHighMid][2].tgt = lg(clampd(s.highMidQ, 0.3, 10.0));
        g_[kHighShelf][0].tgt = clampd(s.highShelfDb, -18.0, 18.0); g_[kHighShelf][1].tgt = lg(clampd(s.highShelfHz, 1000.0, 20000.0));
        g_[kHighCut][0].tgt = lg(clampd(s.highCutHz, 1000.0, kHighCutOff));
        if (lowSlope_ != designedLow_ || highSlope_ != designedHigh_) dirty_ = true;
        if (s_.enabled && !wasEnabled && power_ <= 0.0) { clearState(); snapAll(); }   // start clean when switched on
        if (!running()) snapAll();
        dirty_ = true;
    }

    void reset()
    {
        clearState();
        snapAll();
        power_ = s_.enabled ? 1.0 : 0.0;
        ctrl_ = 0;
    }

    // In place, stereo.
    void process(float* left, float* right, int numFrames)
    {
        using namespace eq_detail;
        const double target = s_.enabled ? 1.0 : 0.0;
        if (power_ == 0.0 && target == 0.0) return;   // off: untouched
        for (int i = 0; i < numFrames; ++i)
        {
            if (ctrl_ == 0) control();
            ctrl_ = ctrl_ + 1 == kCtrl ? 0 : ctrl_ + 1;
            const double inL = left[i], inR = right[i];
            double x[2] = { inL, inR };
            for (int ch = 0; ch < 2; ++ch)
            {
                double v = x[ch];
                if (active_[kLowCut])
                    for (int k = 0; k < kSections[designedLow_]; ++k) v = lc_[k].run(cLc_[k], ch, v);
                for (int b = kLowShelf; b <= kHighShelf; ++b) if (active_[b]) v = st_[b].run(c_[b], ch, v);
                if (active_[kHighCut])
                    for (int k = 0; k < kSections[designedHigh_]; ++k) v = hc_[k].run(cHc_[k], ch, v);
                x[ch] = v;
            }
            if (power_ != target)
                power_ = power_ < target ? (power_ + powerStep_ < target ? power_ + powerStep_ : target)
                                         : (power_ - powerStep_ > target ? power_ - powerStep_ : target);
            if (power_ >= 1.0) { left[i] = (float)x[0]; right[i] = (float)x[1]; }
            else
            {
                left[i]  = (float)(inL + (x[0] - inL) * power_);
                right[i] = (float)(inR + (x[1] - inR) * power_);
            }
        }
        if (!std::isfinite(probe())) { clearState(); }
    }

    // Number of bands in use (a bell or shelf away from 0 dB, a cut away from Off), for tests and CPU notes.
    int activeBands() const { int n = 0; for (bool a : active_) n += a ? 1 : 0; return n; }

private:
    bool running() const { return power_ > 0.0; }

    void snapAll()
    {
        for (auto& band : g_) for (auto& v : band) v.snap();
        dirty_ = true;
    }

    void clearState()
    {
        for (auto& s : lc_) s.clear();
        for (auto& s : hc_) s.clear();
        for (auto& s : st_) s.clear();
    }

    double probe() const
    {
        double p = 0.0;
        for (const auto& s : lc_) p += s.z1[0] + s.z1[1];
        for (const auto& s : hc_) p += s.z1[0] + s.z1[1];
        for (const auto& s : st_) p += s.z1[0] + s.z1[1];
        return p;
    }

    // Control step: glide the values; redesign the bands whose values moved.
    void control()
    {
        using namespace eq_detail;
        bool moved[kNumBands] = {};
        for (int b = 0; b < kNumBands; ++b)
            for (auto& v : g_[b]) if (v.tick(kSm_)) moved[b] = true;
        if (dirty_) for (bool& m : moved) m = true;
        dirty_ = false;

        if (moved[kLowCut] || lowSlope_ != designedLow_)
        {
            const double hz = std::exp2(g_[kLowCut][0].cur);
            const bool on = !lowCutOff(hz);
            if (on && !active_[kLowCut]) for (auto& s : lc_) s.clear();
            if (lowSlope_ != designedLow_) for (int k = kSections[designedLow_]; k < 4; ++k) lc_[k].clear();
            designedLow_ = lowSlope_;
            for (int k = 0; k < kSections[lowSlope_]; ++k) cLc_[k] = cut(hz, kCutQ[lowSlope_][k], fs_, true);
            active_[kLowCut] = on;
        }
        if (moved[kHighCut] || highSlope_ != designedHigh_)
        {
            const double hz = std::exp2(g_[kHighCut][0].cur);
            const bool on = !highCutOff(hz);
            if (on && !active_[kHighCut]) for (auto& s : hc_) s.clear();
            if (highSlope_ != designedHigh_) for (int k = kSections[designedHigh_]; k < 4; ++k) hc_[k].clear();
            designedHigh_ = highSlope_;
            for (int k = 0; k < kSections[highSlope_]; ++k) cHc_[k] = cut(hz, kCutQ[highSlope_][k], fs_, false);
            active_[kHighCut] = on;
        }
        for (int b = kLowShelf; b <= kHighShelf; ++b)
        {
            if (!moved[b]) continue;
            const double db = g_[b][0].cur, hz = std::exp2(g_[b][1].cur);
            const bool on = std::fabs(db) > 1e-9;
            if (on && !active_[b]) st_[b].clear();
            if (b == kLowShelf)       c_[b] = lowShelf(hz, db, fs_);
            else if (b == kHighShelf) c_[b] = highShelf(hz, db, fs_);
            else                      c_[b] = bell(hz, std::exp2(g_[b][2].cur), db, fs_);
            active_[b] = on;
        }
    }

    double fs_ = 44100.0, kSm_ = 0.1, powerStep_ = 0.001, power_ = 1.0;
    EqSettings s_;
    eq_detail::Glide g_[kNumBands][3];
    eq_detail::Coef c_[kNumBands], cLc_[4], cHc_[4];
    eq_detail::State st_[kNumBands], lc_[4], hc_[4];
    bool active_[kNumBands] = {};
    int  lowSlope_ = 1, highSlope_ = 1, designedLow_ = 1, designedHigh_ = 1;
    int  ctrl_ = 0;
    bool dirty_ = true;
};

} // namespace auxiox

#endif // AUXIOX_EQ_H

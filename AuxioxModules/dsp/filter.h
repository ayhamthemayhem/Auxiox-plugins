// filter.h - Auxiox FILTER module (shared by every Auxiox plugin): a one-knob resonant filter.
//
// SPDX-License-Identifier: MIT
//
// One knob (0..10) sets the cutoff (15.6 Hz .. 21.4 kHz, exponential), the shape (resonant
// low-pass up to 10 kHz, then a morph into a high shelf, flat from 20 kHz: knob 10 is "open"), the
// resonance scaling and an asymmetric, mostly even-order harmonic colour that is strongest at low
// settings.
//
//   x * -12 dB ─► 2nd-order LP / shelf morph (bilinear, no prewarp, DF-I, saturator inside the
//   recursion) = y ─► weighting shelves (sub, low, hf) = w ─► y2 = y - N w F(w)
//   ─► output saturator (0 dBFS, soft knee n = 5) ─► * +12 dB
//
// Zero latency. Stereo channels are independent and share every coefficient. Power switch:
// 30 ms crossfade; off = untouched.
//
// Speed-ups: the coefficients are recomputed only while a smoother still moves (smoothers snap
// to their targets once within 1e-9); the saturator's (1 + u)^-1/5 uses a 4-term series for
// u < 0.01 (error below 1e-9) and pow() otherwise.

#ifndef AUXIOX_FILTER_H
#define AUXIOX_FILTER_H

#include <cmath>

namespace auxiox {

struct FilterSettings
{
    float knob    = 10.0f;   // 0..10
    int   resMode = 1;       // 0 None, 1 Moderate, 2 High, 3 Extreme
    bool  enabled = false;   // module power
};

namespace filter_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr double kInGain = 0.25118864315095801;     // -12 dB
constexpr double kFiltT = 1.0;
constexpr double kOutT = 0.25118864315095801;
constexpr double kOutMakeup = 3.98107170553497250;  // +12 dB
constexpr double kK = 0.0031622776601683794;        // -50 dB
constexpr double kC = kK / (kK + 1.0);
constexpr double kModeDb[4] = { 0.0, 6.0, 12.0, 24.0 };

inline double db(double x) { return std::pow(10.0, x / 20.0); }

// SAT(v, T, 5) = v (1 + |v/T|^5)^(-1/5).
inline double sat5(double v, double T)
{
    const double r = std::fabs(v) / T, r2 = r * r;
    const double u = r2 * r2 * r;
    if (u < 0.01) return v * (1.0 + u * (-0.2 + u * (0.12 - 0.088 * u)));
    return v * std::pow(1.0 + u, -0.2);
}

// The control-rate mapping (a free function, so a test can check it).
struct Map { double f, u, g, scale, Q, E, A, NdB, W; };
inline Map mapKnob(double k, int mode, double fs)
{
    Map m;
    k = k < 0.0 ? 0.0 : (k > 10.0 ? 10.0 : k);
    mode = mode < 0 ? 0 : (mode > 3 ? 3 : mode);
    const double B = std::pow(21357.44 / 15.625, 0.1);
    m.f = 15.625 * std::pow(B, k);
    double u = std::log2(20000.0 / m.f);
    m.u = u < 0.0 ? 0.0 : (u > 1.0 ? 1.0 : u);
    m.g = m.u >= 1.0 ? 0.0 : db(-140.0 * m.u);
    double sc = 1.0 - 0.13 * std::sqrt(std::fmax(0.0, (m.f - 20.0) / 2980.0));
    m.scale = sc < 0.75 ? 0.75 : (sc > 1.0 ? 1.0 : sc);
    m.Q = db(m.u * m.scale * kModeDb[mode]);
    const double L = std::log(m.f / 20.0) / std::log(150.0);
    double E = 0.75 * L - 0.5;
    m.E = E < -0.5 ? -0.5 : (E > 0.5 ? 0.5 : E);
    m.A = 1.0 - std::fabs(m.E);
    const double taper = 20.0 * std::log10(1.0 / (1.0 + 1.29708e-13 * std::pow(k, 17.88703)));
    double level = 16.5 * L - 20.0;
    level = level < -20.0 ? -20.0 : (level > 0.0 ? 0.0 : level);
    m.NdB = taper + level;
    m.W = 2.0 * kPi * std::fmin(m.f / fs, 0.49999999);
    return m;
}

struct Shelf1   // first-order shelf from an all-pass
{
    double a = 0.0, cS = 1.0, cD = 0.0;
    void design(double fc, double fs, double gDC, double gNy)
    {
        const double w = 2.0 * kPi * std::fmin(fc / fs, 0.49999999), c = std::cos(w);
        a = c == 0.0 ? 0.0 : (std::sin(w) - 1.0) / c;
        cS = 0.5 * (gDC + gNy);
        cD = 0.5 * (gDC - gNy);
    }
    inline double tick(double v, double& st) const
    {
        const double u = v - a * st, ap = st + a * u;
        st = u;
        return cS * v + cD * ap;
    }
};

struct OnePole
{
    double s = 0.0, t = 0.0;
    inline void tick(double p) { s = t + p * (s - t); }
    bool settled() const { return std::fabs(s - t) <= 1e-9 * (1.0 + std::fabs(t)); }
};

} // namespace filter_detail

// -----------------------------------------------------------------------------------------
class OneKnobFilter
{
public:
    void prepare(double sampleRate)
    {
        using namespace filter_detail;
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        p_ = std::exp(-1.0 / (0.001 * 10.0 * fs_));
        powerStep_ = 1.0 / (0.030 * fs_);
        const double gh = db(-20.0), gs = db(22.3), gl = db(0.0), gH = db(7.1);
        const double ms = std::fmax(gs, 1.0), ml = std::fmax(gl, 1.0);
        sub_.design(125.0, fs_, gs / ms, 1.0 / ms);
        low_.design(250.0, fs_, gl / ml, 1.0 / ml);
        hf_.design(8877.9, fs_, gh * ml * ms, gh * ml * ms * gH);
        updateTargets();
        clearState();
    }

    void setSettings(const FilterSettings& s)
    {
        const bool wasEnabled = s_.enabled;
        s_ = s;
        updateTargets();
        if (s_.enabled && !wasEnabled && power_ <= 0.0) clearState();
    }

    void reset()
    {
        clearState();
        power_ = s_.enabled ? 1.0 : 0.0;
    }

    double cutoffHz() const { return target_.f; }

    void process(float* left, float* right, int numFrames)
    {
        using namespace filter_detail;
        const double target = s_.enabled ? 1.0 : 0.0;
        if (power_ == 0.0 && target == 0.0) return;          // off: untouched

        float* io[2] = { left, right };
        for (int i = 0; i < numFrames; ++i)
        {
            if (!settled_)
            {
                bool all = true;
                for (OnePole& s : sm_) { s.tick(p_); if (!s.settled()) all = false; }
                if (all) { for (OnePole& s : sm_) s.s = s.t; settled_ = true; }
                computeCoefs();
            }
            const double E = sm_[kE].s, A = sm_[kA].s, N = sm_[kN].s;
            for (int c = 0; c < 2; ++c)
            {
                Ch& S = ch_[c];
                const double in = (double)io[c][i];
                double v = in * kInGain;
                double y = b0_ * v + b1_ * S.x1 + b2_ * S.x2 - a1_ * S.y1 - a2_ * S.y2;
                S.x2 = S.x1; S.x1 = v;
                y = sat5(y, kFiltT);
                S.y2 = S.y1; S.y1 = y;
                v = y;
                const double w = hf_.tick(low_.tick(sub_.tick(v, S.st[0]), S.st[1]), S.st[2]);
                const double aw = std::fabs(w);
                const double F = A * kK / (kK + aw + w) + E * kK / (kK + aw - w) - kC;
                const double y2 = v - N * w * F;
                const double out = sat5(y2, kOutT) * kOutMakeup;
                io[c][i] = power_ >= 1.0 && target == 1.0 ? (float)out : (float)(in + (out - in) * power_);
            }
            if (power_ != target)
                power_ = power_ < target ? (power_ + powerStep_ < target ? power_ + powerStep_ : target)
                                         : (power_ - powerStep_ > target ? power_ - powerStep_ : target);
        }
    }

private:
    struct Ch { double x1 = 0, x2 = 0, y1 = 0, y2 = 0, st[3] = { 0, 0, 0 }; };

    enum { kW, kQ, kG, kSg, kE, kA, kN, kNumSm };

    void updateTargets()
    {
        using namespace filter_detail;
        target_ = mapKnob(s_.knob, s_.resMode, fs_);
        sm_[kW].t = target_.W; sm_[kQ].t = target_.Q; sm_[kG].t = target_.g; sm_[kSg].t = std::sqrt(target_.g);
        sm_[kE].t = target_.E; sm_[kA].t = target_.A; sm_[kN].t = db(target_.NdB);
        settled_ = false;
    }

    void computeCoefs()
    {
        const double W = sm_[kW].s, R = sm_[kQ].s, g = sm_[kG].s, sg = sm_[kSg].s, W2 = W * W;
        const double ia0 = 1.0 / (4.0 * R + 2.0 * W + R * W2);
        b0_ = (4.0 * g * R + 2.0 * sg * W + R * W2) * ia0;
        b1_ = (2.0 * R * W2 - 8.0 * g * R) * ia0;
        b2_ = (4.0 * g * R - 2.0 * sg * W + R * W2) * ia0;
        a1_ = (2.0 * R * W2 - 8.0 * R) * ia0;
        a2_ = (4.0 * R - 2.0 * W + R * W2) * ia0;
    }

    void clearState()
    {
        for (Ch& c : ch_) c = Ch();
        for (filter_detail::OnePole& s : sm_) s.s = s.t;   // snap: nothing sweeps on load
        settled_ = true;
        computeCoefs();
    }

    double fs_ = 44100.0, p_ = 0.0, power_ = 0.0, powerStep_ = 0.001;
    FilterSettings s_;
    filter_detail::Map target_ {};
    filter_detail::Shelf1 sub_, low_, hf_;
    filter_detail::OnePole sm_[kNumSm];
    bool settled_ = true;
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
    Ch ch_[2];
};

} // namespace auxiox

#endif // AUXIOX_FILTER_H

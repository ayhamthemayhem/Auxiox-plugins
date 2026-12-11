// comp.h - Auxiox COMP module (shared by every Auxiox plugin): a feedback-style VCA bus compressor.
//
// SPDX-License-Identifier: MIT
//
// Stereo linked, log domain, zero latency. The detector sees the sidechain multiplied
// by the gain of the previous sample (a detector after the VCA); the gain moves through
// an RC-circuit model: a capacitor charged through the attack resistor and discharged
// through the release resistor (manual release), or a two-capacitor "auto release"
// network (fast 43 ms and slow 5.1 s parts).
//
//   sidechain (per channel): HPF (2nd order, no prewarp) + DC + noise ─► peak of |d|, |d-1|, |allpass(d)|
//   linked: pk = min(max(L, R), 1) ─► L = ln(pk G + 0.005) ─► over = max(0, L - thr) ─► s = slope over
//   target T = s^2 / (s - knee) ─► RC ballistics ─► g (nepers), G = e^g
//   wet = (x + n1) G k + 2nd harmonic + noise, mains-ripple IM;  dry = x k;  y = m wet + (1 - m) dry
//   k = fade * output gain (makeup on the wet path only, trim on both)
//
// The sidechain is the module's own input: the SDK has no sidechain bus. Host bypass is the
// module's power switch (30 ms crossfade; off = untouched).
//
// Design choices:
//   * Noise shaping (analog on only, about -110 dBFS): a gentle low-tilted first-order filter.
//   * Post-filter noise multiplier K = 1; mix smoother 10 ms; hum oscillator starts at (1, 0).
//   * The LCG is seeded with a fixed value, not randomly per instance, so renders are
//     repeatable.
//
// CPU: one exp and one log (double) per stereo sample, one biquad per channel on the sidechain.

#ifndef AUXIOX_COMP_H
#define AUXIOX_COMP_H

#include <cmath>
#include <cstdint>

namespace auxiox {

struct CompSettings
{
    float threshold = 9.0f;   // -15..15
    int   ratio     = 1;      // 0 2:1, 1 4:1, 2 10:1
    int   attack    = 2;      // 0..5: 0.1 0.3 1 3 10 30 ms (nominal)
    int   release   = 3;      // 0..4: 0.1 0.3 0.6 1.2 s, Auto
    float makeup    = 3.0f;   // dB, -5..15
    float mix       = 100.0f; // %
    float trim      = 0.0f;   // dB, -18..18
    float scHpf     = 20.0f;  // Hz, 20 = off
    bool  compIn    = true;
    int   fadeMode  = 0;      // 0 Off, 1 Out, 2 In
    float fadeTime  = 1.0f;   // s, 1..60
    bool  analog    = false;  // noise floor and mains-ripple IM
    int   mains     = 0;      // 0 50 Hz, 1 60 Hz
    float harmonics = 0.0f;   // dB, 0..30
    bool  enabled   = false;  // module power
};

namespace comp_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr double kLnFloor = -5.298317366548036;     // ln(0.005)
constexpr double kDC = 0.000273;
constexpr double kApC = 0.19891236737966;
constexpr double kC1 = 0.47e-6, kC2 = 6.8e-6, kRLeak2 = 91e3, kRLeak3 = 750e3;
constexpr double kRa[6] = { 1183.0, 2700.0, 8200.0, 27e3, 82e3, 270e3 };
constexpr double kRr[5] = { 180e3, 270e3, 560e3, 1.2e6, 1.2e6 };
constexpr double kRatio[3] = { 2.3, 4.7, 8.22 };
constexpr double kNoisePre = 0.00316227766017;
constexpr double kNoisePost = 0.001122018445889542;
constexpr double kFMin = 0.000052747, kFMax = 2.0, kThLo = 0.000784864, kThHi = 0.01;
constexpr double kFadeT[7] = { 1, 3, 6, 10, 20, 40, 60 };
constexpr double kFadeA[7] = { 0.99977840858364, 0.999930253599, 0.9999579763599, 0.99997059755139,
                               0.999991872501, 0.99999562033488, 0.99999702068312 };
constexpr double kFadeB[7] = { 0.99957749824056, 0.99987053005581, 0.99992173048253, 0.99994610515219,
                               0.99998503690304, 0.99999206925022, 0.99999467123303 };
constexpr double kFadeC[7] = { 1.0003766943, 1.000110678, 1.000058141225, 1.00004545557853,
                               1.00001710540945, 1.00000981136889, 1.00000732397 };
// Fade time knob taper: position 0..1000 -> seconds.
constexpr double kFadePos[7] = { 0, 200, 350, 500, 650, 800, 1000 };

inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double dbToLn(double db) { return db * 0.05 * 2.302585092994046; }
inline double onePole(double ms, double fs) { return std::exp(-1000.0 / (ms * fs)); }
inline double q23(double x) { return std::floor(x * 8388608.0 + 0.5) / 8388608.0; }

inline double interp7(const double (&xs)[7], const double (&ys)[7], double x)
{
    if (x <= xs[0]) return ys[0];
    for (int i = 1; i < 7; ++i)
        if (x <= xs[i]) return ys[i - 1] + (ys[i] - ys[i - 1]) * (x - xs[i - 1]) / (xs[i] - xs[i - 1]);
    return ys[6];
}
inline double fadeSeconds(double position) { return interp7(kFadePos, kFadeT, position); }

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Threshold in dB, before the ln(0.005) floor.
inline double thresholdDb(double T, int ratio, bool compIn)
{
    static const double c[3][4] = { { -0.0012, 0.013, 0.1592, -35.0261 },
                                    { -0.0016, 0.0068, 0.4042, -32.4979 },
                                    { -0.0011, 0.0046, 0.3901, -30.4291 } };
    ratio = clampi(ratio, 0, 2);
    const double R = compIn ? kRatio[ratio] : 1.0;
    const double p = ((c[ratio][0] * T + c[ratio][1]) * T + c[ratio][2]) * T + c[ratio][3];
    return T + p + 24.0 * (1.0 - 1.0 / R) - 12.0;
}

// Slope and knee.
inline void slopeKnee(double T, int ratio, bool compIn, double& slope, double& knee)
{
    ratio = clampi(ratio, 0, 2);
    const double R = compIn ? kRatio[ratio] : 1.0;
    double q;
    if (ratio == 0)
    {
        q = ((-1.7361e-4 * T + 0.0038) * T - 0.0193) * T + 1.4846;
        const double k = ((4.1152e-5 * T + 0.0062) * T + 0.13) * T + 3.0;
        knee = k < 2.3 ? 2.3 : (k < 4.7 ? k : 4.7);
    }
    else if (ratio == 1)
    {
        q = ((-7.716e-5 * T + 0.0018) * T - 0.016) * T + 1.1039;
        knee = 1.5;
    }
    else
    {
        q = ((-6.1728e-5 * T + 0.0019) * T - 0.0506) * T + 1.65;
        if (q > 2.3) q = 2.3;
        knee = 0.05;
    }
    slope = (1.0 - R) * q;
}

// Low-tilted noise colouring: a one-pole low-pass plus a little of the input.
struct NoiseTilt
{
    double a = 0.0, y = 0.0;
    void design(double fs) { a = std::exp(-2.0 * kPi * 1000.0 / fs); }
    inline double run(double x) { y = x * (1.0 - a) + a * y; return y + 0.25 * x; }
};

} // namespace comp_detail

// -----------------------------------------------------------------------------------------
class Compressor
{
public:
    void prepare(double sampleRate)
    {
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        powerStep_ = 1.0 / (0.030 * fs_);
        for (int ch = 0; ch < 2; ++ch) { nA_[ch].design(fs_); nB_[ch].design(fs_); }
        applySettings(true);
        clearState();
    }

    void setSettings(const CompSettings& s)
    {
        const bool wasEnabled = s_.enabled;
        const int oldFade = s_.fadeMode;
        s_ = s;
        applySettings(false);
        if (s_.fadeMode != oldFade) startFade();
        if (s_.enabled && !wasEnabled && power_ <= 0.0) clearState();      // start clean
    }

    void reset()
    {
        clearState();
        power_ = s_.enabled ? 1.0 : 0.0;
    }

    // Smallest linear gain since the last call (1 = no reduction); for the GR display.
    float takeGrMin() { const float g = (float)grMin_; grMin_ = 1.0; return g; }

    // In place, stereo (linked).
    void process(float* left, float* right, int numFrames)
    {
        using namespace comp_detail;
        const double target = s_.enabled ? 1.0 : 0.0;
        if (power_ == 0.0 && target == 0.0) return;          // off: untouched

        const bool noise = noisePost_ != 0.0, hum = im_ != 0.0;
        double grMin = grMin_;
        for (int i = 0; i < numFrames; ++i)
        {
            m_ = mixTarget_ + pm_ * (m_ - mixTarget_);
            const double x[2] = { (double)left[i], (double)right[i] };

            // ---- sidechain, per channel; linked peak ----
            double n1[2] = { 0.0, 0.0 }, pk = 0.0;
            if (noise) for (int ch = 0; ch < 2; ++ch) n1[ch] = nA_[ch].run(kNoisePre * lcg()) * noisePost_;
            for (int ch = 0; ch < 2; ++ch)
            {
                Side& sc = side_[ch];
                double d = x[ch];
                if (hpfOn_)
                {
                    const double y = b0_ * d + b1_ * sc.x1 + b2_ * sc.x2 - a1_ * sc.y1 - a2_ * sc.y2;
                    sc.x2 = sc.x1; sc.x1 = d; sc.y2 = sc.y1; sc.y1 = (double)(float)y;   // float state
                    d = (double)(float)y;
                }
                d += kDC + n1[ch];
                sc.ap = kApC * (d - sc.ap) + sc.dz1;
                double p = std::fabs(d);
                if (std::fabs(sc.dz1) > p) p = std::fabs(sc.dz1);
                if (std::fabs(sc.ap) > p) p = std::fabs(sc.ap);
                sc.dz1 = d;
                if (p > pk) pk = p;
            }
            if (pk > 1.0) pk = 1.0;

            // ---- gain computer (feedback: uses the previous sample's gain) ----
            const double G = std::exp(g_);
            const double L = std::log(std::fabs(pk * G) + 0.005);
            const double over = L > thr_ ? L - thr_ : 0.0;
            const double s = slope_ * over;
            const double Tg = s * s / (s - knee_);

            // ---- RC ballistics ----
            if (!auto_)
            {
                if (g_ > Tg) g_ = ax_ * Tg + ay_ * g_;
                else { const double r = g_ * ry_; g_ = r < Tg ? r : Tg; }
                y2_ = g_ * kss_;
                y3_ = g_ * (1.0 - kss_);
            }
            else
            {
                if (g_ > Tg)
                {
                    const double n2 = y2x_ * Tg + y2y2_ * y2_ + y2y3_ * y3_;
                    const double n3 = y3x_ * Tg + y3y3_ * y3_ + y3y2_ * y2_;
                    y2_ = n2; y3_ = n3;
                    g_ = y2_ + y3_;
                }
                else
                {
                    y2_ *= r2_; y3_ *= r3_;
                    const double r = y2_ + y3_;
                    g_ = r < Tg ? r : Tg;
                }
            }

            // ---- fade and output-gain slew ----
            double mul = lockMid_ ? mid_ : (F_ > kThLo ? mid_ : lo_);
            if (F_ > kThHi) mul = hi_;
            F_ *= mul;
            if (F_ < kFMin) F_ = kFMin; else if (F_ > kFMax) F_ = kFMax;
            const double fade = F_ < 1.0 ? F_ : 1.0;
            if (gs_ >= gainTarget_) { const double v = gs_ * down_; gs_ = v > gainTarget_ ? v : gainTarget_; }
            else                    { const double v = gs_ * up_;   gs_ = v < gainTarget_ ? v : gainTarget_; }
            const double k = fade * gs_;
            if (G < grMin) grMin = G;

            // ---- mains ripple (shared) ----
            double h = 0.0;
            if (hum)
            {
                const double c = oc_ * oscCos_ - os_ * oscSin_, sn = oc_ * oscSin_ + os_ * oscCos_;
                const double a = 2.0 - (c * c + sn * sn);
                oc_ = c * a; os_ = sn * a;
                h = std::fabs(os_) + 0.25 * std::fabs(2.0 * os_ * oc_);
            }

            // ---- VCA, character, mix ----
            double y[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const double dry = x[ch] * k;
                double wet = (x[ch] + n1[ch]) * G * k;
                wet += h2_ * wet * wet;
                if (noise) wet += nB_[ch].run(kNoisePre * lcg()) * noisePost_;
                if (hum) wet = wet + im_ * (wet * h - wet);
                y[ch] = m_ * wet + (1.0 - m_) * dry;
            }

            // ---- module power crossfade ----
            if (power_ != target)
                power_ = power_ < target ? (power_ + powerStep_ < target ? power_ + powerStep_ : target)
                                         : (power_ - powerStep_ > target ? power_ - powerStep_ : target);
            if (power_ >= 1.0) { left[i] = (float)y[0]; right[i] = (float)y[1]; }
            else
            {
                left[i]  = (float)(x[0] + (y[0] - x[0]) * power_);
                right[i] = (float)(x[1] + (y[1] - x[1]) * power_);
            }
        }
        grMin_ = grMin;
        if (std::fabs(m_ - mixTarget_) < 1e-9) m_ = mixTarget_;
        if (power_ == 0.0) grMin_ = 1.0;
    }

    // For the tests.
    double thresholdNepers() const { return thr_; }
    double slope() const { return slope_; }
    double knee() const { return knee_; }
    double leakManual() const { return ax_ / (1.0 - ay_); }
    double fadeLevel() const { return F_ < 1.0 ? F_ : 1.0; }

private:
    struct Side { double x1 = 0, x2 = 0, y1 = 0, y2 = 0, ap = 0, dz1 = 0; };

    inline double lcg()
    {
        seed_ = seed_ * 11863283u + 1u;
        return (double)(int32_t)seed_ * (1.0 / 2147483648.0);
    }

    void applySettings(bool all)
    {
        using namespace comp_detail;
        (void)all;
        const CompSettings& s = s_;
        const double T = s.threshold;
        const int ratio = clampi(s.ratio, 0, 2);
        thr_ = dbToLn(thresholdDb(T, ratio, s.compIn));
        if (thr_ < kLnFloor) thr_ = kLnFloor;
        slopeKnee(T, ratio, s.compIn, slope_, knee_);

        // RC model
        const double Ra = kRa[clampi(s.attack, 0, 5)], Rr = kRr[clampi(s.release, 0, 4)];
        auto_ = clampi(s.release, 0, 4) == 4;
        const double fs = fs_;
        ax_ = q23(1.0 / (fs * kC1 * Ra));
        ay_ = q23(1.0 - 1.0 / (fs * kC1 * Ra) - 1.0 / (fs * kC1 * Rr));
        ry_ = q23(1.0 - 1.0 / (fs * kC1 * Rr));
        const double a2 = 1.0 / (fs * kC1 * Ra), a3 = 1.0 / (fs * kC2 * Ra);
        y2x_ = a2; y2y2_ = 1.0 - a2 - 1.0 / (fs * kC1 * kRLeak2); y2y3_ = -a2;
        y3x_ = a3; y3y3_ = 1.0 - a3 - 1.0 / (fs * kC2 * kRLeak3); y3y2_ = -a3;
        r2_ = 1.0 - 1.0 / (fs * kC1 * kRLeak2);
        r3_ = 1.0 - 1.0 / (fs * kC2 * kRLeak3);
        kss_ = (y3x_ * y2y3_ / (1.0 - y3y3_) + y2x_) / (1.0 - y2y2_ - y3y2_ * y2y3_ / (1.0 - y3y3_));

        // Sidechain HPF: bilinear without prewarp.
        hpfOn_ = s.scHpf > 20.0f;
        if (hpfOn_)
        {
            const double c = fs / (kPi * (double)s.scHpf), A = c * c + std::sqrt(2.0) * c + 1.0;
            b0_ = (double)(float)(c * c / A); b1_ = (double)(float)(-2.0 * c * c / A); b2_ = b0_;
            a1_ = (double)(float)(2.0 * (1.0 - c * c) / A); a2_ = (double)(float)((c * c - std::sqrt(2.0) * c + 1.0) / A);
        }

        // Gains and mix
        const double makeupLin = s.compIn ? dbToGain(s.makeup) : 1.0;
        const double trimLin = dbToGain(s.trim);
        const double mixF = (s.mix < 0.0f ? 0.0 : (s.mix > 100.0f ? 100.0 : (double)s.mix)) / 100.0;
        const double D = 1.0 - mixF + mixF * makeupLin;
        gainTarget_ = trimLin * D;
        mixTarget_ = makeupLin * mixF / D;

        // Smoothers
        const double pg = onePole(50.0, fs);
        up_ = 1.0 / pg; down_ = pg;
        pm_ = onePole(10.0, fs);

        // Analog character
        h2_ = dbToGain(s.harmonics) * dbToGain(-78.4);
        im_ = s.analog ? dbToGain(s.harmonics) * dbToGain(-85.3) : 0.0;
        const double w = (s.mains == 0 ? 314.159265358979 : 376.9911184307748) / fs;
        oscCos_ = std::cos(w); oscSin_ = -std::sin(w);
        noisePost_ = s.analog ? kNoisePost : 0.0;

        // Fade
        const double t = s.fadeTime < 1.0f ? 1.0 : (s.fadeTime > 60.0f ? 60.0 : (double)s.fadeTime);
        const double e = 44100.0 / fs;
        const double mA = std::pow(interp7(kFadeT, kFadeA, t), e);
        const double mB = std::pow(interp7(kFadeT, kFadeB, t), e);
        const double mC = std::pow(interp7(kFadeT, kFadeC, t), e);
        if (s.fadeMode == 1) { hi_ = mA; mid_ = mB; lo_ = mB; lockMid_ = true; }
        else                 { hi_ = 1.0 / mA; mid_ = 1.0 / mB; lo_ = mC; lockMid_ = false; }
    }

    // Fade state on a mode change: Off / Out start at full level (2.0), In at the floor.
    void startFade() { F_ = s_.fadeMode == 2 ? comp_detail::kFMin : comp_detail::kFMax; }

    void clearState()
    {
        for (Side& sc : side_) sc = Side();
        for (int ch = 0; ch < 2; ++ch) { nA_[ch].y = 0.0; nB_[ch].y = 0.0; }
        g_ = y2_ = y3_ = 0.0;
        gs_ = gainTarget_;
        m_ = mixTarget_;
        oc_ = 1.0; os_ = 0.0;
        seed_ = 0x2545F491u;
        grMin_ = 1.0;
        startFade();
    }

    double fs_ = 44100.0;
    CompSettings s_;
    double power_ = 0.0, powerStep_ = 0.001;

    double thr_ = 0.0, slope_ = 0.0, knee_ = 1.5;
    bool   auto_ = false, hpfOn_ = false, lockMid_ = false;
    double ax_ = 0.0, ay_ = 1.0, ry_ = 1.0;
    double y2x_ = 0, y2y2_ = 0, y2y3_ = 0, y3x_ = 0, y3y3_ = 0, y3y2_ = 0, r2_ = 0, r3_ = 0, kss_ = 0.5;
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
    double gainTarget_ = 1.0, mixTarget_ = 1.0, up_ = 1.0, down_ = 1.0, pm_ = 0.0;
    double h2_ = 0.0, im_ = 0.0, oscCos_ = 1.0, oscSin_ = 0.0, noisePost_ = 0.0;
    double hi_ = 1.0, mid_ = 1.0, lo_ = 1.0;

    // state
    Side side_[2];
    comp_detail::NoiseTilt nA_[2], nB_[2];
    double g_ = 0.0, y2_ = 0.0, y3_ = 0.0, gs_ = 1.0, m_ = 1.0, F_ = 2.0, oc_ = 1.0, os_ = 0.0;
    double grMin_ = 1.0;
    uint32_t seed_ = 0x2545F491u;
};

} // namespace auxiox

#endif // AUXIOX_COMP_H

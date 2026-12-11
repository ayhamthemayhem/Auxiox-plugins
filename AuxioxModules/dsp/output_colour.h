// output_colour.h - Auxiox OUTS module (shared by every Auxiox plugin): MPC2000 / MPC3000 output colour.
//
// SPDX-License-Identifier: MIT
//
// The measured (linear) tone of an MPC2000 main output and of an MPC3000 output. Per channel,
// in this order:
//
//   MPC2000:  FIR (63 taps, linear phase) -> 5 peaking bells -> 1st-order HPF 7.3 Hz
//             -> makeup -1.2 dB -> soft ceiling.   Left and right FIRs differ in the top end.
//   MPC3000:  FIR (63 taps, linear phase) -> 7 peaking bells -> makeup +0.2 dB -> soft ceiling.
//   Off:      a plain 31-sample delay, so latency and timing never change.
//
// The FIRs are designed for the running sample rate in prepare() from the target curves
// below, for every Air setting (0..100 % in 5 % steps; MPC2000 only). Every
// change of model, Air or on/off runs the old and the new stage in parallel and crossfades
// linearly over 30 ms (kFadeMs).
//
// Latency: always 31 samples (the FIR's centre tap), reported by the plugin.
// CPU: per channel a 63-tap symmetric FIR (32 multiplies) and up to 7 double-precision
// biquads; twice that during a 30 ms crossfade.

#ifndef AUXIOX_OUTPUT_COLOUR_H
#define AUXIOX_OUTPUT_COLOUR_H

#include <cmath>
#include <vector>

namespace auxiox {

enum OutsModel { kMpc2000 = 0, kMpc3000 = 1 };

namespace outs_detail {

constexpr int    kTaps      = 63;
constexpr int    kHalf      = 31;          // M; also the latency in samples
constexpr int    kBins      = 1024;        // K, design bins
constexpr int    kAirSteps  = 21;          // Air 0, 5, ..., 100 %
constexpr int    kMaxBells  = 7;
constexpr double kFadeMs    = 30.0;
constexpr double kCeilKnee  = 0.8912509;   // -1 dBFS
constexpr double kPi        = 3.14159265358979323846;

struct Pt { double hz, db; };

// (Hz, dB) tables, linearly interpolated in Hz; beyond the last point hold the last value.
constexpr Pt kCurve2000[] = {
    {0, 0}, {100, -0.02}, {1000, 0}, {1600, -0.02}, {2000, -0.04}, {2500, -0.07}, {3150, -0.11},
    {4000, -0.18}, {5000, -0.28}, {6300, -0.43}, {8000, -0.62}, {10000, -0.84}, {12500, -1.04},
    {14000, -1.11}, {16000, -1.20}, {18000, -1.47}, {19000, -1.71}, {20000, -1.12}, {21000, -0.38},
    {21500, 0.12}, {22050, 0.12}, {96000, 0.12} };
constexpr Pt kAir[] = {
    {0, 0}, {3000, 0}, {3200, 0.2}, {4000, 1.1}, {5000, 2.5}, {6300, 3.2}, {8000, 3.8}, {10000, 3.7},
    {12500, 4.4}, {14000, 5.0}, {16000, 5.5}, {18000, 5.5}, {19000, 4.8}, {20000, 3.4}, {22050, 0},
    {96000, 0} };
constexpr Pt kTilt[] = {
    {0, 0}, {5000, 0}, {6300, 0}, {8000, -0.5}, {10000, -0.4}, {12500, -0.8}, {16000, -1.1},
    {18000, -1.2}, {20000, -1.0}, {22050, 0}, {96000, 0} };
constexpr Pt kCurve3000[] = {
    {0, 0}, {3000, -0.06}, {5150, -0.3}, {7150, -0.66}, {9000, -1.07}, {11250, -1.72}, {13250, -2.45},
    {15000, -3.28}, {16500, -4.38}, {17500, -5.33}, {18500, -7.1}, {19500, -10.67}, {20500, -16.8},
    {21500, -20.5}, {22050, -21.5}, {96000, -21.5} };

template <int N>
inline double interp(const Pt (&t)[N], double f)
{
    if (f <= t[0].hz) return t[0].db;
    for (int i = 1; i < N; ++i)
        if (f <= t[i].hz)
            return t[i - 1].db + (t[i].db - t[i - 1].db) * (f - t[i - 1].hz) / (t[i].hz - t[i - 1].hz);
    return t[N - 1].db;
}

struct Bell { double hz, db, q; };
constexpr Bell kBells2000[] = { {56, 1.40, 2.15}, {111, 1.80, 1.80}, {212, 2.20, 4.00}, {645, 1.29, 1.18}, {1959, 1.69, 0.664} };
constexpr Bell kBells3000[] = { {145, 2.03, 2.37}, {204, -1.39, 1.91}, {508, 1.46, 4.12}, {863, 1.87, 1.36},
                                {3336, 0.36, 0.96}, {6238, 1.18, 2.29}, {7918, 1.68, 4.44} };
constexpr double kHp2000Hz     = 7.3;
constexpr double kMakeup2000Db = -1.2;
constexpr double kMakeup3000Db = 0.2;

// RBJ peaking EQ: b0, b1, b2, a1, a2 (a0 = 1).
inline void peakingBell(const Bell& b, double sr, double out[5])
{
    const double A = std::pow(10.0, b.db / 40.0), w = 2.0 * kPi * b.hz / sr;
    const double alpha = std::sin(w) / (2.0 * b.q), a0 = 1.0 + alpha / A, c = std::cos(w);
    out[0] = (1.0 + alpha * A) / a0;
    out[1] = -2.0 * c / a0;
    out[2] = (1.0 - alpha * A) / a0;
    out[3] = -2.0 * c / a0;
    out[4] = (1.0 - alpha / A) / a0;
}

// Soft ceiling: linear up to -1 dBFS, never above 0 dBFS.
inline double softCeiling(double x)
{
    const double a = std::fabs(x);
    if (a <= kCeilKnee) return x;
    const double y = kCeilKnee + (1.0 - kCeilKnee) * std::tanh((a - kCeilKnee) / (1.0 - kCeilKnee));
    return x < 0.0 ? -y : y;
}

} // namespace outs_detail

class OutputColour
{
public:
    static constexpr int kLatency = outs_detail::kHalf;   // samples, at every sample rate

    // Designs every FIR for this sample rate. Not realtime (allocates a temporary table).
    void prepare(double sampleRate)
    {
        using namespace outs_detail;
        sr_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        fadeLen_ = (int)std::lround(kFadeMs * 0.001 * sr_);
        if (fadeLen_ < 1) fadeLen_ = 1;

        // cos(pi*(k+0.5)*n/K) for n = 0..M, k = 0..K-1, and the window.
        std::vector<double> cosTab((size_t)(kHalf + 1) * kBins);
        for (int n = 0; n <= kHalf; ++n)
            for (int k = 0; k < kBins; ++k)
                cosTab[(size_t)n * kBins + k] = std::cos(kPi * (k + 0.5) * n / kBins);
        double window[kHalf + 1];
        for (int n = 0; n <= kHalf; ++n) window[n] = 0.5 + 0.5 * std::cos(kPi * n / (kHalf + 1));

        // Target curves per design bin.
        std::vector<double> curve((size_t)kBins), air((size_t)kBins), tilt((size_t)kBins), leftScale((size_t)kBins), c3k((size_t)kBins);
        for (int k = 0; k < kBins; ++k)
        {
            const double f = (k + 0.5) / (2.0 * kBins) * sr_;
            curve[(size_t)k] = interp(kCurve2000, f);
            air[(size_t)k]   = interp(kAir, f);
            tilt[(size_t)k]  = interp(kTilt, f);
            double t = (f - 1000.0) / 4000.0;
            t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
            leftScale[(size_t)k] = 1.0 - 0.13 * t;
            c3k[(size_t)k] = interp(kCurve3000, f);
        }

        std::vector<double> H((size_t)kBins);
        auto design = [&](float* taps) {
            for (int n = 0; n <= kHalf; ++n)
            {
                const double* cs = &cosTab[(size_t)n * kBins];
                double acc = 0.0;
                for (int k = 0; k < kBins; ++k) acc += H[(size_t)k] * cs[k];
                const float h = (float)(acc / kBins * window[n]);
                taps[kHalf + n] = h;
                taps[kHalf - n] = h;
            }
        };
        for (int s = 0; s < kAirSteps; ++s)
        {
            const double w = s / (double)(kAirSteps - 1);
            for (int k = 0; k < kBins; ++k)   // right(f) = CURVE + w*AIR + TILT
                H[(size_t)k] = std::pow(10.0, (curve[(size_t)k] + w * air[(size_t)k] + tilt[(size_t)k]) / 20.0);
            design(taps2000_[s][1]);
            for (int k = 0; k < kBins; ++k)   // left(f) = CURVE*(1 - 0.13*clamp((f-1000)/4000)) + w*AIR + TILT
                H[(size_t)k] = std::pow(10.0, (curve[(size_t)k] * leftScale[(size_t)k] + w * air[(size_t)k] + tilt[(size_t)k]) / 20.0);
            design(taps2000_[s][0]);
        }
        for (int k = 0; k < kBins; ++k) H[(size_t)k] = std::pow(10.0, c3k[(size_t)k] / 20.0);
        design(taps3000_);

        // IIR sections for this rate.
        for (int i = 0; i < 5; ++i) peakingBell(kBells2000[i], sr_, bells2000_[i]);
        for (int i = 0; i < 7; ++i) peakingBell(kBells3000[i], sr_, bells3000_[i]);
        const double kk = std::tan(kPi * kHp2000Hz / sr_), g = 1.0 / (1.0 + kk);
        hpB0_ = g;
        hpA1_ = (kk - 1.0) / (kk + 1.0);
        makeup2000_ = std::pow(10.0, kMakeup2000Db / 20.0);
        makeup3000_ = std::pow(10.0, kMakeup3000Db / 20.0);

        // Re-apply the current configuration with the new coefficients.
        configure(stage_[cur_], stage_[cur_].cfg);
        fading_ = false;
    }

    void reset()
    {
        for (float& v : histL_) v = 0.0f;
        for (float& v : histR_) v = 0.0f;
        pos_ = 0;
        // Jump straight to the target: nothing to crossfade from after a reset.
        configure(stage_[cur_], target_);
        fading_ = false;
    }

    // on: OUTS enabled; model: kMpc2000 / kMpc3000; airPercent 0..100 (MPC2000 only).
    void setTarget(bool on, int model, float airPercent)
    {
        Config c;
        c.model = on ? (model == kMpc3000 ? 2 : 1) : 0;
        int a = (int)std::lround(airPercent / 5.0f);
        c.air = a < 0 ? 0 : (a > outs_detail::kAirSteps - 1 ? outs_detail::kAirSteps - 1 : a);
        if (c.model != 1) c.air = 0;   // Air only changes the MPC2000 curve
        target_ = c;
    }

    bool fading() const { return fading_; }

    // In place, stereo. Output is delayed by kLatency samples.
    void process(float* left, float* right, int numFrames)
    {
        using namespace outs_detail;
        if (!fading_ && !(stage_[cur_].cfg == target_))
        {
            const int nxt = 1 - cur_;
            configure(stage_[nxt], target_);
            fading_ = true;
            fadePos_ = 0;
        }
        for (int i = 0; i < numFrames; ++i)
        {
            pos_ = (pos_ + 1) & 63;
            histL_[pos_] = histL_[pos_ + 64] = left[i];
            histR_[pos_] = histR_[pos_ + 64] = right[i];
            const float* pL = &histL_[pos_ + 64];   // pL[-i] = x[n - i]
            const float* pR = &histR_[pos_ + 64];

            double yL, yR;
            runStage(stage_[cur_], pL, pR, yL, yR);
            if (fading_)
            {
                double nL, nR;
                runStage(stage_[1 - cur_], pL, pR, nL, nR);
                const double t = (double)(fadePos_ + 1) / (double)fadeLen_;
                yL += (nL - yL) * t;
                yR += (nR - yR) * t;
                if (++fadePos_ >= fadeLen_) { cur_ = 1 - cur_; fading_ = false; }
            }
            left[i]  = (float)yL;
            right[i] = (float)yR;
        }
        // Recover from NaN/Inf input instead of staying broken forever.
        if (!std::isfinite(stageStateSum(stage_[0]) + stageStateSum(stage_[1])))
        {
            reset();
        }
    }

    // For tests: the designed taps (63 each) for a model, channel (0 = L, 1 = R) and Air step.
    const float* taps(int model, int channel, int airStep = 10) const
    {
        return model == kMpc3000 ? taps3000_ : taps2000_[airStep][channel];
    }

private:
    struct Config
    {
        int model = 0;   // 0 = off (delay only), 1 = MPC2000, 2 = MPC3000
        int air   = 0;   // 0..20 (MPC2000 only)
        bool operator==(const Config& o) const { return model == o.model && air == o.air; }
    };

    struct Stage
    {
        Config cfg;
        const float* tapsL = nullptr;
        const float* tapsR = nullptr;
        int    numBells = 0;
        double bell[outs_detail::kMaxBells][5] = {};
        double zL[outs_detail::kMaxBells][2] = {}, zR[outs_detail::kMaxBells][2] = {};
        bool   hp = false;
        double hpzL = 0.0, hpzR = 0.0;
        double makeup = 1.0;
    };

    void configure(Stage& st, const Config& c)
    {
        st = Stage();
        st.cfg = c;
        if (c.model == 1)
        {
            st.tapsL = taps2000_[c.air][0];
            st.tapsR = taps2000_[c.air][1];
            st.numBells = 5;
            for (int i = 0; i < 5; ++i) for (int j = 0; j < 5; ++j) st.bell[i][j] = bells2000_[i][j];
            st.hp = true;
            st.makeup = makeup2000_;
        }
        else if (c.model == 2)
        {
            st.tapsL = st.tapsR = taps3000_;
            st.numBells = 7;
            for (int i = 0; i < 7; ++i) for (int j = 0; j < 5; ++j) st.bell[i][j] = bells3000_[i][j];
            st.makeup = makeup3000_;
        }
    }

    // Symmetric 63-tap FIR: centre tap plus 31 folded pairs, summed in four independent
    // accumulators so the multiply-adds do not wait on each other (31 = 4*7 + 3).
    static double fir(const float* h, const float* p)
    {
        using namespace outs_detail;
        float a0 = h[kHalf] * p[-kHalf], a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
        int i = 0;
        for (; i + 4 <= kHalf; i += 4)
        {
            a0 += h[i]     * (p[-i]     + p[-(kTaps - 1) + i]);
            a1 += h[i + 1] * (p[-i - 1] + p[-(kTaps - 1) + i + 1]);
            a2 += h[i + 2] * (p[-i - 2] + p[-(kTaps - 1) + i + 2]);
            a3 += h[i + 3] * (p[-i - 3] + p[-(kTaps - 1) + i + 3]);
        }
        for (; i < kHalf; ++i) a0 += h[i] * (p[-i] + p[-(kTaps - 1) + i]);
        return (double)((a0 + a1) + (a2 + a3));
    }

    static double bells(Stage& st, double (*z)[2], double x)
    {
        for (int b = 0; b < st.numBells; ++b)
        {
            const double* c = st.bell[b];
            const double y = c[0] * x + z[b][0];
            z[b][0] = c[1] * x - c[3] * y + z[b][1];
            z[b][1] = c[2] * x - c[4] * y;
            x = y;
        }
        return x;
    }

    void runStage(Stage& st, const float* pL, const float* pR, double& yL, double& yR)
    {
        using namespace outs_detail;
        if (st.cfg.model == 0)
        {
            yL = pL[-kHalf];
            yR = pR[-kHalf];
            return;
        }
        double l = bells(st, st.zL, fir(st.tapsL, pL));
        double r = bells(st, st.zR, fir(st.tapsR, pR));
        if (st.hp)
        {
            // 1st-order HPF (bilinear): b = [g, -g], a1 = (k-1)/(k+1); transposed direct form.
            const double yl = hpB0_ * l + st.hpzL;
            st.hpzL = -hpB0_ * l - hpA1_ * yl;
            const double yr = hpB0_ * r + st.hpzR;
            st.hpzR = -hpB0_ * r - hpA1_ * yr;
            l = yl;
            r = yr;
        }
        yL = softCeiling(l * st.makeup);
        yR = softCeiling(r * st.makeup);
    }

    static double stageStateSum(const Stage& st)
    {
        double s = st.hpzL + st.hpzR;
        for (int b = 0; b < st.numBells; ++b) s += st.zL[b][0] + st.zL[b][1] + st.zR[b][0] + st.zR[b][1];
        return s;
    }

    double sr_ = 44100.0;
    int    fadeLen_ = 1323;

    float  taps2000_[outs_detail::kAirSteps][2][outs_detail::kTaps] = {};
    float  taps3000_[outs_detail::kTaps] = {};
    double bells2000_[5][5] = {}, bells3000_[7][5] = {};
    double hpB0_ = 1.0, hpA1_ = 0.0;
    double makeup2000_ = 1.0, makeup3000_ = 1.0;

    float  histL_[128] = {}, histR_[128] = {};
    int    pos_ = 0;

    Stage  stage_[2];
    int    cur_ = 0;
    Config target_;
    bool   fading_ = false;
    int    fadePos_ = 0;
};

} // namespace auxiox

#endif // AUXIOX_OUTPUT_COLOUR_H

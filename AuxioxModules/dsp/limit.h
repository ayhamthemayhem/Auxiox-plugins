// limit.h - Auxiox LIMIT module (shared by every Auxiox plugin): a look-ahead peak limiter or clipper
// for the end of a master chain.
//
// SPDX-License-Identifier: MIT
//
// The algorithm is HARMONICS' output stage (densify.h [11]), made a module of its own with a settable
// ceiling, drive and release (decided 2026-11-28):
//
//   x * Drive ─► peak of L / R ─► required gain min(1, ceiling / peak)
//              ─► sliding minimum over 65 samples ─► box average over 65 samples ─► attack at once,
//                 release with RELEASE ─► gain g
//   x * Drive ─► 64-sample delay ─► LIMIT: clamp(x g, +-ceiling)   CLIP: clamp(x, +-ceiling)
//
// Stereo linked. The sliding minimum holds the gain down for the whole look-ahead window and the box
// average turns it into a smooth ramp that reaches the required gain as the peak leaves the delay, so the
// limiter turns peaks down instead of cutting them; the final clamp is a backstop and makes the ceiling a
// hard guarantee in both modes. Switching CLIP / LIMIT crossfades over 10 ms; Drive and Ceiling glide over
// 10 ms.
//
// Latency: 64 samples at every rate (1.45 ms at 44.1 kHz), also when the module is off (then it is a plain
// delay of the raw input, bit-exact), so switching never shifts the timing. Power: 30 ms crossfade.
//
// CPU: per stereo sample a few compares (the monotonic deque), one running sum, two multiplies, two clamps.

#ifndef AUXIOX_LIMIT_H
#define AUXIOX_LIMIT_H

#include <cmath>
#include <cstdint>

namespace auxiox {

struct LimitSettings
{
    bool  enabled = false;
    float drive = 0.0f;          // dB, 0..24: gain into the limiter
    float ceiling = -0.3f;       // dB, -12..0: the highest peak that leaves it
    float releaseMs = 100.0f;    // ms, 1..1000
    int   mode = 1;              // 0 Clip, 1 Limit
};

namespace limit_detail {
constexpr int    kLatency = 64;              // look-ahead delay (samples)
constexpr int    kWindow  = kLatency + 1;    // sliding minimum and box average: delay = window - 1
constexpr double kGlideMs = 10.0;
constexpr double kPowerMs = 30.0;
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
} // namespace limit_detail

class Limiter
{
public:
    static constexpr int kLatency = limit_detail::kLatency;

    void prepare(double sampleRate)
    {
        using namespace limit_detail;
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        kGlide_ = 1.0 - std::exp(-1.0 / (0.001 * kGlideMs * fs_));
        powerStep_ = 1.0 / (0.001 * kPowerMs * fs_);
        updateTargets();
        reset();
    }

    void setSettings(const LimitSettings& s)
    {
        s_ = s;
        updateTargets();
    }

    void reset()
    {
        using namespace limit_detail;
        for (int i = 0; i < kLatency; ++i) dL_[i] = dR_[i] = rL_[i] = rR_[i] = 0.0;
        pos_ = 0;
        dqHead_ = dqCount_ = 0;
        time_ = 0;
        for (int i = 0; i < kWindow; ++i) box_[i] = 1.0;
        boxSum_ = kWindow; boxPos_ = 0;
        g_ = 1.0;
        drive_ = tDrive_; ceil_ = tCeil_; mode_ = tMode_;
        power_ = s_.enabled ? 1.0 : 0.0;
        grMin_ = 1.0;
    }

    // In place, stereo. Output is delayed by kLatency samples, whether the module is on or off. The detector
    // and both delay lines (the driven signal, and the raw one for the bypass) always run, so switching on or
    // off is clean; off, the output is the raw delay line, bit-exact.
    void process(float* left, float* right, int numFrames)
    {
        using namespace limit_detail;
        const double target = s_.enabled ? 1.0 : 0.0;
        for (int i = 0; i < numFrames; ++i)
        {
            drive_ += (tDrive_ - drive_) * kGlide_;
            ceil_ += (tCeil_ - ceil_) * kGlide_;
            mode_ += (tMode_ - mode_) * kGlide_;
            if (std::fabs(drive_ - tDrive_) < 1e-9) drive_ = tDrive_;
            if (std::fabs(ceil_ - tCeil_) < 1e-9) ceil_ = tCeil_;
            if (std::fabs(mode_ - tMode_) < 1e-6) mode_ = tMode_;
            const double inL = left[i], inR = right[i];
            const double xL = inL * drive_, xR = inR * drive_;
            const double peak = std::fabs(xL) > std::fabs(xR) ? std::fabs(xL) : std::fabs(xR);
            pushRequired(peak > ceil_ ? ceil_ / peak : 1.0);
            const double avg = boxSum_ / kWindow;
            g_ = avg < g_ ? avg : g_ + (avg - g_) * rel_;

            const double d0 = dL_[pos_], d1 = dR_[pos_], r0 = rL_[pos_], r1 = rR_[pos_];
            dL_[pos_] = xL; dR_[pos_] = xR;
            rL_[pos_] = inL; rR_[pos_] = inR;
            pos_ = pos_ + 1 == kLatency ? 0 : pos_ + 1;
            if (power_ != target)
                power_ = power_ < target ? (power_ + powerStep_ < target ? power_ + powerStep_ : target)
                                         : (power_ - powerStep_ > target ? power_ - powerStep_ : target);
            if (power_ <= 0.0) { left[i] = (float)r0; right[i] = (float)r1; continue; }   // off: the raw delay

            const double din[2] = { d0, d1 };
            double y[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const double clip = clampd(din[ch], -ceil_, ceil_);
                const double lim = clampd(din[ch] * g_, -ceil_, ceil_);
                y[ch] = mode_ <= 0.0 ? clip : (mode_ >= 1.0 ? lim : clip + (lim - clip) * mode_);
                const double a = std::fabs(din[ch]);
                if (a > 1e-9)
                {
                    const double gr = std::fabs(y[ch]) / a;
                    if (gr < grMin_) grMin_ = gr;
                }
            }
            if (power_ >= 1.0) { left[i] = (float)y[0]; right[i] = (float)y[1]; }
            else
            {
                left[i]  = (float)(r0 + (y[0] - r0) * power_);
                right[i] = (float)(r1 + (y[1] - r1) * power_);
            }
        }
        if (!std::isfinite(g_ + boxSum_)) reset();
    }

    // The lowest gain the limiter or clipper applied since the last call (1 = none), for a meter.
    float takeGainMin() { const float g = (float)grMin_; grMin_ = 1.0; return g; }

private:
    void updateTargets()
    {
        using namespace limit_detail;
        tDrive_ = dbToGain(clampd(s_.drive, 0.0, 24.0));
        tCeil_ = dbToGain(clampd(s_.ceiling, -12.0, 0.0));
        tMode_ = s_.mode == 0 ? 0.0 : 1.0;
        const double ms = clampd(s_.releaseMs, 1.0, 1000.0);
        rel_ = 1.0 - std::exp(-1.0 / (0.001 * ms * fs_));
    }

    // The required gain into the sliding minimum (a monotonic deque) and the box average over kWindow samples.
    void pushRequired(double req)
    {
        using namespace limit_detail;
        const int64_t t = time_++;
        while (dqCount_ > 0 && dqVal_[(dqHead_ + dqCount_ - 1) & 127] >= req) --dqCount_;
        dqVal_[(dqHead_ + dqCount_) & 127] = req;
        dqTime_[(dqHead_ + dqCount_) & 127] = t;
        ++dqCount_;
        while (dqTime_[dqHead_] <= t - kWindow) { dqHead_ = (dqHead_ + 1) & 127; --dqCount_; }
        const double hold = dqVal_[dqHead_];
        boxSum_ += hold - box_[boxPos_];
        box_[boxPos_] = hold;
        boxPos_ = boxPos_ + 1 == kWindow ? 0 : boxPos_ + 1;
        if (boxPos_ == 0) { double s = 0.0; for (int k = 0; k < kWindow; ++k) s += box_[k]; boxSum_ = s; }   // no drift
    }

    LimitSettings s_;
    double fs_ = 44100.0, kGlide_ = 0.002, powerStep_ = 0.001, power_ = 0.0, rel_ = 0.001;
    double tDrive_ = 1.0, tCeil_ = 0.966, tMode_ = 1.0, drive_ = 1.0, ceil_ = 0.966, mode_ = 1.0;
    double dL_[limit_detail::kLatency] = {}, dR_[limit_detail::kLatency] = {};   // the driven signal
    double rL_[limit_detail::kLatency] = {}, rR_[limit_detail::kLatency] = {};   // the raw signal (bypass)
    int    pos_ = 0;
    double dqVal_[128] = {};
    int64_t dqTime_[128] = {};
    int    dqHead_ = 0, dqCount_ = 0;
    int64_t time_ = 0;
    double box_[limit_detail::kWindow] = {};
    double boxSum_ = limit_detail::kWindow;
    int    boxPos_ = 0;
    double g_ = 1.0, grMin_ = 1.0;
};

} // namespace auxiox

#endif // AUXIOX_LIMIT_H

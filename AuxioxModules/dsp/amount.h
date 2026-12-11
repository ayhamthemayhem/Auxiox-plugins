// amount.h - Auxiox chain helpers (shared by every Auxiox plugin): a module's Amount, a smoothed
// gain and a stereo width stage.
//
// SPDX-License-Identifier: MIT
//
// ModuleAmount: a per-module dry / wet amount for one module (or a whole chain: the global Mix). It keeps
// the module's input delayed by the module's latency, so dry and wet line up, and crossfades:
//     out = dry + a * (wet - dry),   a smoothed (20 ms) towards the target.
// At a = 1 the module's output passes untouched (the crossfade is skipped, bit-exact).
//
//   amount.capture(L, R, n);   // the module's INPUT, before it runs
//   module.process(L, R, n);
//   amount.apply(L, R, n);     // its OUTPUT
//
// prepare() allocates; capture/apply do not.

#ifndef AUXIOX_AMOUNT_H
#define AUXIOX_AMOUNT_H

#include <algorithm>
#include <cmath>
#include <vector>

namespace auxiox {

class ModuleAmount
{
public:
    void prepare(double sampleRate, int latency, int maxBlock)
    {
        lat_ = latency < 0 ? 0 : latency;
        int size = 1;
        while (size < lat_ + 1) size <<= 1;
        mask_ = size - 1;
        ringL_.assign((size_t)size, 0.0f);
        ringR_.assign((size_t)size, 0.0f);
        dryL_.assign((size_t)(maxBlock > 0 ? maxBlock : 1), 0.0f);
        dryR_.assign(dryL_.size(), 0.0f);
        coef_ = (float)std::exp(-1.0 / (0.020 * (sampleRate > 0.0 ? sampleRate : 44100.0)));
        reset();
    }

    void reset()
    {
        std::fill(ringL_.begin(), ringL_.end(), 0.0f);
        std::fill(ringR_.begin(), ringR_.end(), 0.0f);
        w_ = 0;
        a_ = target_;
    }

    void setTarget(float a) { target_ = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a); }
    float target() const { return target_; }
    int latency() const { return lat_; }

    void capture(const float* L, const float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            ringL_[(size_t)w_] = L[i];
            ringR_[(size_t)w_] = R[i];
            const int r = (w_ - lat_) & mask_;
            dryL_[(size_t)i] = ringL_[(size_t)r];
            dryR_[(size_t)i] = ringR_[(size_t)r];
            w_ = (w_ + 1) & mask_;
        }
    }

    void apply(float* L, float* R, int n)
    {
        if (a_ == 1.0f && target_ == 1.0f) return;
        for (int i = 0; i < n; ++i)
        {
            a_ = target_ + (a_ - target_) * coef_;
            L[i] = dryL_[(size_t)i] + a_ * (L[i] - dryL_[(size_t)i]);
            R[i] = dryR_[(size_t)i] + a_ * (R[i] - dryR_[(size_t)i]);
        }
        if (std::fabs(a_ - target_) < 1e-5f) a_ = target_;
    }

private:
    std::vector<float> ringL_, ringR_, dryL_, dryR_;
    int lat_ = 0, mask_ = 0, w_ = 0;
    float a_ = 1.0f, target_ = 1.0f, coef_ = 0.999f;
};

// A gain in dB, smoothed per sample (20 ms); skipped when it sits at 0 dB.
class SmoothGain
{
public:
    void prepare(double sampleRate) { coef_ = (float)std::exp(-1.0 / (0.020 * sampleRate)); g_ = target_; }
    void setDb(float db) { target_ = std::pow(10.0f, db / 20.0f); }
    void snap() { g_ = target_; }
    void process(float* L, float* R, int n)
    {
        if (g_ == 1.0f && target_ == 1.0f) return;
        for (int i = 0; i < n; ++i)
        {
            g_ = target_ + (g_ - target_) * coef_;
            L[i] *= g_;
            R[i] *= g_;
        }
        if (std::fabs(g_ - target_) < 1e-6f * (1.0f + target_)) g_ = target_;
    }

private:
    float g_ = 1.0f, target_ = 1.0f, coef_ = 0.999f;
};

// Stereo width: 0 = mono, 1 = unchanged, 2 = sides doubled (mid kept). Smoothed; skipped at 1.
class StereoWidth
{
public:
    void prepare(double sampleRate) { coef_ = (float)std::exp(-1.0 / (0.020 * sampleRate)); w_ = target_; }
    void set(float width) { target_ = width < 0.0f ? 0.0f : (width > 2.0f ? 2.0f : width); }
    void snap() { w_ = target_; }
    void process(float* L, float* R, int n)
    {
        if (w_ == 1.0f && target_ == 1.0f) return;
        for (int i = 0; i < n; ++i)
        {
            w_ = target_ + (w_ - target_) * coef_;
            const float m = 0.5f * (L[i] + R[i]), s = 0.5f * (L[i] - R[i]) * w_;
            L[i] = m + s;
            R[i] = m - s;
        }
        if (std::fabs(w_ - target_) < 1e-5f) w_ = target_;
    }

private:
    float w_ = 1.0f, target_ = 1.0f, coef_ = 0.999f;
};

} // namespace auxiox

#endif // AUXIOX_AMOUNT_H

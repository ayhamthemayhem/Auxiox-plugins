// transient_shaper.h - Auxiox SHAPER module (shared by every Auxiox plugin): a zero-latency, dual-section transient shaper.
//
// SPDX-License-Identifier: MIT
//
// Attack and sustain gains from a multi-lane envelope cascade, with optional detector filters
// (Det HPF, Det LPF) and a ratio exponent (Ratio Exp).
//
//   in ─┬──────────────────────────────────────────────► × gm × Lg ─► clip ─► Det Listen ─► out
//       │                                                   ▲
//       └─► det = k·Σch ─► [Det HPF] ─► [Det LPF] ─► |det| ─► 4-lane, 8-stage envelope cascade
//                                                            │
//              lane 0 / lane 2 = attack numerator / denominator  ─► gA = clamp(ratio, loA, hiA)
//              lane 1 / lane 3 = sustain numerator / denominator ─► gS = clamp(ratio, loS, hiS)
//              g  = gA·gS  (each ratio ^ Ratio Exp before its clamp)
//              gm = Output · (1 + Mix·(g − 1))
//              Lg = Guard limiter gain (Guard = Limit only)
//
//   k = 1 (mono) or 0.5 (stereo, so det = 0.5·(L + R)). Envelopes run in double precision;
//   audio and the final gain are float.
//
// Each lane is a cascade of up to 8 one-pole stages with an "att" coefficient (input above
// the state) and a "rel" coefficient (input below). Attack lanes smooth rises over the attack
// duration and release over a fixed 50 ms; sustain lanes follow rises at once and smooth falls
// over the sustain duration. The sensitivity offsets (in -dB) keep the noise floor alone.
//
// Usage (the plugin shell owns the parameters):
//   shaper.prepare(sampleRate);  shaper.setSettings(s);  shaper.reset();
//   shaper.process(left, right_or_nullptr, frames);      // in place, zero latency
// setSettings() recomputes coefficients (block rate, only when a parameter moved).
// process() treats each call as one processing block (snapping happens at its start).

#ifndef AUXIOX_TRANSIENT_SHAPER_H
#define AUXIOX_TRANSIENT_SHAPER_H

#include "mpc_plugin.h"
#include "dsp/biquad.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace auxiox {

using mpc::dsp::Biquad;
using mpc::dsp::BiquadCoeffs;

enum AttShape { kSharp = 0, kMedium, kRound };
enum SusShape { kLinear = 0, kCurved, kSoft };
enum Guard    { kGuardOff = 0, kGuardClip, kGuardLimit };

constexpr float kHpfOffHz = 20.0f;      // Det HPF at its minimum = filter off
constexpr float kLpfOffHz = 20000.0f;   // Det LPF at its maximum = filter off
inline bool hpfOff(float hz) { return hz < kHpfOffHz + 0.5f; }
inline bool lpfOff(float hz) { return hz > kLpfOffHz * 0.995f; }

// Plain parameter values, exactly as the plugin's parameters report them.
struct ShaperSettings
{
    float output   = 0.0f;     // dB
    int   attack   = 0;        // %, -100..100, steps of 1
    float attSens  = 60.0f;    // 0..100 (offset in -dB)
    float attDur   = 8.0f;     // ms
    int   attShape = kMedium;
    int   sustain  = 0;        // %, -100..100, steps of 1
    float susSens  = 80.0f;
    float susDur   = 200.0f;   // ms
    int   susShape = kLinear;
    float mix      = 100.0f;   // %
    int   guard    = kGuardOff;
    float ceiling  = -0.1f;    // dB
    bool  listen   = false;
    float detHpf   = 60.0f;    // Hz (kHpfOffHz = off)
    float detLpf   = 16000.0f; // Hz (kLpfOffHz = off)
    float ratioExp = 1.0f;
};

namespace shaper_detail {

constexpr int kStages = 8;
constexpr int kLanes  = 4;

// Fixed constants.
constexpr double kSmoothMs   = 50.0;    // offsets, gain limits, output gain, mix
constexpr double kIdleRelMs  = 50.0;    // stage-0 release of the attack lanes
constexpr double kLimitRelMs = 50.0;    // Guard = Limit release
constexpr double kBig        = 1.0e6;   // disabled ceiling / threshold
constexpr double kDenormAdd  = 1.0e-30; // keeps the envelope state out of the denormal range

inline double msToCoef(double ms, double fs)
{
    const double n = ms * fs * 0.001;
    return n > 0.0 ? std::exp(-1.0 / n) : 0.0;
}
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Attack lanes per shape and sign of Attack.
struct AttackRow { double numOrd, denOrd, ratA; bool zeroAtt; };
//                                    A > 0                   A < 0                    A == 0
constexpr AttackRow kAttackTable[3][3] = {
    /* Sharp  */ { { 1, 8,   1, true  }, { 1, 8,  -43, true  }, { 1, 8, 0, true  } },
    /* Medium */ { { 1, 1,   1, true  }, { 8, 1,  -46, true  }, { 1, 1, 0, true  } },
    /* Round  */ { { 8, 1,  40, false }, { 4, 1, -100, false }, { 1, 1, 0, false } },
};
// Sustain lane order per shape (numerator and denominator alike).
constexpr double kSusOrder[3] = { 1.0, 8.0, 1.0 };

// Fast log2 / exp2 in double, used only for Ratio Exp != 1 (no libm calls per sample).
// log2: mantissa folded into [0.707, 1.414), atanh series; error < 1e-7.
inline double fastLog2(double x)   // x > 0, finite, normal
{
    uint64_t bits;
    std::memcpy(&bits, &x, sizeof bits);
    int e = (int)((bits >> 52) & 0x7FFu) - 1023;
    bits = (bits & 0x000FFFFFFFFFFFFFull) | 0x3FF0000000000000ull;
    double m;
    std::memcpy(&m, &bits, sizeof m);
    if (m > 1.4142135623730951) { m *= 0.5; ++e; }
    const double t = (m - 1.0) / (m + 1.0), t2 = t * t;
    return (double)e + t * (2.8853900817779268 + t2 * (0.9617966939259756 + t2 * (0.5770780163555854
                       + t2 * (0.4121985831111324 + t2 * 0.3205988979753252))));
}
// exp2: nearest-integer split, degree-7 polynomial on [-0.5, 0.5]; relative error < 1e-8.
// Saturates at 2^+-60 (+-361 dB), far outside every gain limit.
inline double fastExp2(double p)
{
    p = clampd(p, -60.0, 60.0);
    const int ip = (int)(p + 60.5) - 60;           // round to nearest (p + 60.5 > 0)
    const double y = (p - (double)ip) * 0.6931471805599453;
    const double r = 1.0 + y * (1.0 + y * (0.5 + y * (1.0 / 6.0 + y * (1.0 / 24.0 + y * (1.0 / 120.0
                     + y * (1.0 / 720.0 + y * (1.0 / 5040.0)))))));
    const uint64_t bits = (uint64_t)(ip + 1023) << 52;
    double scale;
    std::memcpy(&scale, &bits, sizeof scale);
    return r * scale;
}

} // namespace shaper_detail

class TransientShaper
{
public:
    void prepare(double sampleRate)
    {
        using namespace shaper_detail;
        sr_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        cs_ = msToCoef(kSmoothMs, sr_);
        updateDerived();          // every coefficient for the new rate
    }

    // New parameter values (call at a block boundary, only when something moved).
    void setSettings(const ShaperSettings& s)
    {
        s_ = s;
        updateDerived();
    }

    void reset()
    {
        clearState();
        snapSmoothers();          // smoothed parameters start at their targets
    }

    // In place. right == nullptr: mono (k = 1). Zero latency.
    void process(float* left, float* right, int numFrames)
    {
        using namespace shaper_detail;
        gainMax_ = gainMin_ = 1.0f;
        if (left == nullptr || numFrames <= 0) return;
        const bool  stereo = right != nullptr;
        const float k      = stereo ? 0.5f : 1.0f;

        beginBlockSmoothing();    // snap values that are close to their targets

        // Recover from NaN/Inf input instead of staying broken forever.
        const double* last = S_[active_ - 1];
        if (!std::isfinite(last[0] + last[1] + last[2] + last[3] + (double)Lg_)) clearState();

        const int    active = active_;
        const bool   hpfOn  = hpfOn_, lpfOn = lpfOn_, mon = mon_;
        const float  thr    = thr_, lrel = lrel_, ceil = ceil_;
        const double cs     = cs_;
        const bool   smoothing = smoothing_;
        float gMax = 1.0f, gMin = 1.0f;

        for (int i = 0; i < numFrames; ++i)
        {
            const float xL = left[i];
            const float xR = stereo ? right[i] : xL;

            // 1. Smooth parameters.
            if (smoothing)
            {
                for (int j = 0; j < kNumSmoothed; ++j)
                    cur_[j] = tgt_[j] + (cur_[j] - tgt_[j]) * cs;
            }
            const double* o  = cur_ + kSmO;
            const double* lo = cur_ + kSmLo;
            const double* hi = cur_ + kSmHi;

            // 2. Detector (stereo linked), optional detector-only filters.
            float det = stereo ? k * (xL + xR) : xL;
            if (hpfOn) det = hpf_.process(det);
            if (lpfOn) det = lpf_.process(det);
            const double e = std::fabs((double)det) + kDenormAdd;

            // 3. Eight-stage, four-lane envelope cascade.
            double v0 = e, v1 = e, v2 = e, v3 = e;
            for (int s = 0; s < active; ++s)
            {
                double* st = S_[s];
                const double* a = att_[s];
                const double* r = rel_[s];
                // Update rule: d = S - v; c = d < 0 ? att : rel; S = v + d*c. "S < v" picks the same
                // coefficient (where they could differ, d == 0 and the result is v either way)
                // and lets the compare run in parallel with the subtraction.
                const double s0 = st[0], s1 = st[1], s2 = st[2], s3 = st[3];
                const double c0 = s0 < v0 ? a[0] : r[0];
                const double c1 = s1 < v1 ? a[1] : r[1];
                const double c2 = s2 < v2 ? a[2] : r[2];
                const double c3 = s3 < v3 ? a[3] : r[3];
                v0 = st[0] = v0 + (s0 - v0) * c0;
                v1 = st[1] = v1 + (s1 - v1) * c1;
                v2 = st[2] = v2 + (s2 - v2) * c2;
                v3 = st[3] = v3 + (s3 - v3) * c3;
            }

            // 4. Attack and sustain gains.
            double ratA = (v0 + o[0]) / (v2 + o[2]);
            double ratS = (v1 + o[1]) / (v3 + o[3]);
            const double ex = cur_[kSmExp];
            if (ex != 1.0)
            {
                ratA = fastExp2(ex * fastLog2(ratA));
                ratS = fastExp2(ex * fastLog2(ratS));
            }
            const double gA = clampd(ratA, lo[0], hi[0]);
            const double gS = clampd(ratS, lo[1], hi[1]);
            const float  g  = (float)(gA * gS);

            // 5. Mix and output gain.
            const float shaped = (float)(1.0 + cur_[kSmMix] * ((double)g - 1.0));
            const float gm = (float)(cur_[kSmOut] * (double)shaped);
            if (shaped > gMax) gMax = shaped;
            if (shaped < gMin) gMin = shaped;

            // 6. Guard limiter (instant attack, 50 ms release; only active for Guard = Limit).
            const float aL = std::fabs(xL), aR = std::fabs(xR);
            const float pk = (aL > aR ? aL : aR) * gm;
            const float lt = thr / (thr > pk ? thr : pk);
            const float lg = lt + lrel * (Lg_ - lt);
            Lg_ = lt < lg ? lt : lg;

            // 7. Output (clip at the ceiling; Det Listen plays the detector instead).
            float yL = mpc::clamp(xL * gm * Lg_, -ceil, ceil);
            float yR = mpc::clamp(xR * gm * Lg_, -ceil, ceil);
            if (mon) { yL = det; yR = det; }

            left[i] = yL;
            if (stereo) right[i] = yR;
        }
        gainMax_ = gMax;
        gainMin_ = gMin;
    }

    // Shaping gain (1 + Mix·(g − 1), before Output and Guard) over the last process() call.
    float blockGainMax() const { return gainMax_; }
    float blockGainMin() const { return gainMin_; }

private:
    // Smoothed values live in one array: o[4], lo[2], hi[2], outG, mix, ratio exponent.
    enum { kSmO = 0, kSmLo = 4, kSmHi = 6, kSmOut = 8, kSmMix = 9, kSmExp = 10, kNumSmoothed = 11 };

    void clearState()
    {
        for (auto& stage : S_) for (double& s : stage) s = 0.0;
        Lg_ = 1.0f;
        hpf_.reset();
        lpf_.reset();
    }

    // Gains, limits, offsets and envelope coefficients, from the current settings.
    void updateDerived()
    {
        using namespace shaper_detail;
        const double fs = sr_;

        const int A   = s_.attack;
        const int S   = s_.sustain;
        const int ash = mpc::clamp(s_.attShape, 0, 2);
        const int ssh = mpc::clamp(s_.susShape, 0, 2);

        // Attack section.
        const AttackRow& row = kAttackTable[ash][A > 0 ? 0 : (A < 0 ? 1 : 2)];
        const double rA = dbToGain(row.ratA * 0.2);

        // Sustain section.
        const double rS        = dbToGain(S * 0.2 * (S > 0 ? 0.65 : 1.0));
        const double susOrd    = kSusOrder[ssh];
        const double idleAttMs = ssh == kSoft ? (S > 0 ? 0.2 : 3.0) : 0.0;

        // Gain limits.
        double loA = 1.0, hiA = 1.0;
        if (A > 0)      { loA = 0.0;                hiA = dbToGain(0.24 * A); }
        else if (A < 0) { loA = dbToGain(0.24 * A); hiA = 2.0; }
        const double loS = 0.0, hiS = dbToGain(100.0);

        // Detector offsets.
        const double oA = dbToGain(-(double)s_.attSens);
        const double oS = dbToGain(-(double)s_.susSens);

        // Envelope coefficient table.
        const double AD = s_.attDur;
        const double SD = s_.susDur;
        const double T[kLanes] = { AD / rA, SD * rS, AD * rA, SD / rS };
        const double N[kLanes] = { row.numOrd, susOrd, row.denOrd, susOrd };

        for (int L = 0; L < kLanes; ++L)
        {
            // Fractional-order split.
            const double ord  = mpc::clamp(N[L], 1.0, 8.0);
            const int    n    = (int)std::floor(ord);
            const double frac = ord - (double)n;
            const double part = (T[L] / (double)(n + 1)) * frac;
            const double main = (T[L] - part) / (double)n;
            const double cm   = msToCoef(main, fs);
            const double cp   = msToCoef(part, fs);
            for (int s = 0; s < kStages; ++s)
            {
                const double c = s < n ? cm : (s == n ? cp : 0.0);   // beyond the order: pass through
                if (L == 0 || L == 2) att_[s][L] = c;
                else                  rel_[s][L] = c;
            }
        }
        const double idleRel = msToCoef(kIdleRelMs, fs);
        const double idleAtt = idleAttMs > 0.01 ? msToCoef(idleAttMs, fs) : 0.0;
        for (int s = 0; s < kStages; ++s)
        {
            rel_[s][0] = rel_[s][2] = s == 0 ? idleRel : 0.0;
            att_[s][1] = att_[s][3] = s == 0 ? idleAtt : 0.0;
        }
        // Zero-attack rule.
        if (row.zeroAtt)
        {
            const int L = row.ratA > 0.0 ? 0 : 2;   // numerator: instant peak follower; else denominator instant
            for (int s = 0; s < kStages; ++s) att_[s][L] = 0.0;
        }

        // Number of stages that do anything. Stages past it pass through, so their state
        // equals the last active stage's output; copy it in when the count grows, which
        // gives exactly what running all 8 stages would. (Envelope state is preserved.)
        int active = 1;
        for (int s = 0; s < kStages; ++s)
            for (int L = 0; L < kLanes; ++L)
                if (att_[s][L] != 0.0 || rel_[s][L] != 0.0) active = s + 1;
        for (int s = active_; s < active; ++s)
            for (int L = 0; L < kLanes; ++L) S_[s][L] = S_[active_ - 1][L];
        active_ = active;

        // Guard mapping. For Limit the output is also clamped at the threshold, which only
        // ever catches a 1-ulp float overshoot of the limiter (the limiter does the work).
        const int    guard = mpc::clamp(s_.guard, 0, 2);
        const double ceilG = dbToGain(s_.ceiling);
        thr_  = (float)(guard == kGuardLimit ? ceilG : kBig);
        lrel_ = (float)(guard == kGuardLimit ? msToCoef(kLimitRelMs, fs) : 0.0);
        ceil_ = (float)(guard == kGuardOff ? kBig : ceilG);

        mon_ = s_.listen;

        // Detector filters (detector only).
        const float hpHz = s_.detHpf;
        const bool  hpOn = !hpfOff(hpHz);
        if (hpOn && !hpfOn_) hpf_.reset();
        if (hpOn) hpf_.setCoeffs(BiquadCoeffs::highpass(fs, mpc::clamp(hpHz, 10.0f, 0.45f * (float)fs), 0.70710678f));
        hpfOn_ = hpOn;
        const float lpHz = s_.detLpf;
        const bool  lpOn = !lpfOff(lpHz);
        if (lpOn && !lpfOn_) lpf_.reset();
        if (lpOn) lpf_.setCoeffs(BiquadCoeffs::lowpass(fs, mpc::clamp(lpHz, 10.0f, 0.45f * (float)fs), 0.70710678f));
        lpfOn_ = lpOn;

        // Smoothed targets.
        tgt_[kSmO + 0] = oA;  tgt_[kSmO + 1] = oS;  tgt_[kSmO + 2] = oA;  tgt_[kSmO + 3] = oS;
        tgt_[kSmLo + 0] = loA; tgt_[kSmLo + 1] = loS;
        tgt_[kSmHi + 0] = hiA; tgt_[kSmHi + 1] = hiS;
        tgt_[kSmOut] = dbToGain(s_.output);
        tgt_[kSmMix] = s_.mix / 100.0;
        tgt_[kSmExp] = s_.ratioExp;
        smoothing_ = true;
    }

    void snapSmoothers()
    {
        for (int j = 0; j < kNumSmoothed; ++j) cur_[j] = tgt_[j];
        smoothing_ = false;
    }

    // Start of block: snap values close to their targets; stop smoothing once all have arrived.
    void beginBlockSmoothing()
    {
        if (!smoothing_) return;
        bool moving = false;
        for (int j = 0; j < kNumSmoothed; ++j)
        {
            const double tol = (j == kSmOut || j == kSmMix) ? 1e-3 : 1e-4;
            if (std::fabs(cur_[j] - tgt_[j]) < tol) cur_[j] = tgt_[j];
            else moving = true;
        }
        smoothing_ = moving;
    }

    ShaperSettings s_;
    double sr_ = 44100.0;
    double cs_ = 0.0;

    // Coefficient table [stage][lane] and envelope state (double precision).
    double att_[shaper_detail::kStages][shaper_detail::kLanes] = {};
    double rel_[shaper_detail::kStages][shaper_detail::kLanes] = {};
    double S_[shaper_detail::kStages][shaper_detail::kLanes]   = {};
    int    active_ = 1;

    // Smoothed values and their targets.
    double cur_[kNumSmoothed] = { 1e-3, 1e-4, 1e-3, 1e-4, 1, 0, 1, 1e5, 1, 1, 1 };
    double tgt_[kNumSmoothed] = { 1e-3, 1e-4, 1e-3, 1e-4, 1, 0, 1, 1e5, 1, 1, 1 };
    bool   smoothing_ = false;

    // Guard and listen.
    float Lg_ = 1.0f;
    float thr_ = (float)shaper_detail::kBig, lrel_ = 0.0f, ceil_ = (float)shaper_detail::kBig;
    bool  mon_ = false;

    // Detector filters.
    Biquad hpf_, lpf_;
    bool   hpfOn_ = false, lpfOn_ = false;

    // Shaping gain over the last block (for the meter).
    float gainMax_ = 1.0f, gainMin_ = 1.0f;
};

} // namespace auxiox

#endif // AUXIOX_TRANSIENT_SHAPER_H

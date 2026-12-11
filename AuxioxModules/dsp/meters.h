// meters.h - screen meters for Auxiox plugins: level ballistics, peak hold, transient "hit" light.
//
// SPDX-License-Identifier: MIT
//
// Pure arithmetic on block peaks; no allocation, no host calls. Punchline feeds these from
// process() and publishes the results through read-only parameters that the touch screen
// draws (see Punchline.cpp, "Live display").
//
//   PeakMeter    jumps up to a new peak at once, falls at a fixed rate in dB/s; keeps a
//                peak-hold value that stays for kHoldSeconds, then falls.
//   HitDetector  compares each short block's peak with a slow follower; a jump of more than
//                kJumpDb lights the flash, which then fades over about 120 ms.
//   GainHold     holds the largest boost or cut (sign kept) for a second, then eases back
//                to the current gain.

#ifndef AUXIOX_METERS_H
#define AUXIOX_METERS_H

#include <cmath>

namespace auxiox {

inline float linToDb(float a, float floorDb)
{
    return a > 1e-6f ? 20.0f * std::log10(a) : floorDb;
}

// ---------------------------------------------------------------------------------------
class PeakMeter
{
public:
    PeakMeter(float floorDb, float fallDbPerSec, float holdFallDbPerSec, float holdSeconds = 1.5f)
        : floor_(floorDb), fall_(fallDbPerSec), holdFall_(holdFallDbPerSec), holdTime_(holdSeconds)
    {
        reset();
    }

    void reset() { level_ = hold_ = floor_; holdLeft_ = 0.0f; }

    // valueDb: this block's peak (already in dB); seconds: the block's duration.
    void push(float valueDb, float seconds)
    {
        if (!(valueDb > floor_)) valueDb = floor_;              // also catches NaN
        const float fallen = level_ - fall_ * seconds;
        level_ = valueDb > fallen ? valueDb : fallen;
        if (level_ < floor_) level_ = floor_;
        if (level_ >= hold_) { hold_ = level_; holdLeft_ = holdTime_; }
        else if (holdLeft_ > 0.0f) holdLeft_ -= seconds;
        else
        {
            hold_ -= holdFall_ * seconds;
            if (hold_ < level_) hold_ = level_;
        }
    }

    float level() const { return level_; }
    float hold() const { return hold_; }

private:
    float floor_, fall_, holdFall_, holdTime_;
    float level_ = 0.0f, hold_ = 0.0f, holdLeft_ = 0.0f;
};

// ---------------------------------------------------------------------------------------
class HitDetector
{
public:
    static constexpr float kJumpDb      = 9.0f;     // peak above the slow follower that counts as a hit
    static constexpr float kGateDb      = -50.0f;   // ignore anything quieter
    static constexpr float kFloorDb     = -70.0f;
    static constexpr float kRiseMs      = 30.0f;    // slow follower
    static constexpr float kFallMs      = 60.0f;    // (tracks a drum's decay closely, so the next hit stands out)
    static constexpr float kFlashMs     = 120.0f;   // flash fade time constant
    static constexpr float kRefractoryMs = 40.0f;   // no second hit sooner than this

    void reset() { slowDb_ = kFloorDb; flash_ = 0.0f; quiet_ = 0.0f; }

    // peak: linear peak of a short block (about 64 samples); seconds: its duration.
    void push(float peak, float seconds)
    {
        const float db = linToDb(peak, kFloorDb);
        if (quiet_ > 0.0f) quiet_ -= seconds;
        if (db > kGateDb && db - slowDb_ > kJumpDb && quiet_ <= 0.0f)
        {
            flash_ = 1.0f;
            quiet_ = kRefractoryMs * 0.001f;
        }
        else flash_ *= std::exp(-seconds / (kFlashMs * 0.001f));
        const float tau = (db > slowDb_ ? kRiseMs : kFallMs) * 0.001f;
        slowDb_ += (db - slowDb_) * (1.0f - std::exp(-seconds / tau));
        if (slowDb_ < kFloorDb) slowDb_ = kFloorDb;
        if (!(flash_ >= 0.0f)) flash_ = 0.0f;
    }

    float flash() const { return flash_; }   // 0..1

private:
    float slowDb_ = kFloorDb, flash_ = 0.0f, quiet_ = 0.0f;
};

// ---------------------------------------------------------------------------------------
class GainHold
{
public:
    void reset() { hold_ = 0.0f; left_ = 0.0f; }

    void push(float gainDb, float seconds)
    {
        if (!(std::fabs(gainDb) < 1e6f)) gainDb = 0.0f;
        if (std::fabs(gainDb) >= std::fabs(hold_)) { hold_ = gainDb; left_ = 1.0f; return; }
        if (left_ > 0.0f) { left_ -= seconds; return; }
        const float step = 30.0f * seconds;                     // dB/s back towards the current gain
        if (hold_ > gainDb) hold_ = hold_ - step > gainDb ? hold_ - step : gainDb;
        else                hold_ = hold_ + step < gainDb ? hold_ + step : gainDb;
    }

    float value() const { return hold_; }

private:
    float hold_ = 0.0f, left_ = 0.0f;
};

} // namespace auxiox

#endif // AUXIOX_METERS_H

// display_publisher.h - sends live display values (meters, read-outs) to the MPC screen.
//
// SPDX-License-Identifier: MIT
//
// What works on MPC hardware (tested on an MPC One, OS 3.10.1, plus community evidence): the
// plugin writes a read-only parameter and tells the host (audioMasterAutomate); a film-strip
// Image or a Value label bound to it redraws. Redraws load the MPC's screen thread, so values
// are published at most kHz times a second, only when they moved a visible step, and at most
// `budget` notifications per update, taking turns so no display starves. A value that reached
// its rest value is always sent, so a meter never freezes above zero.
//
//   DisplayPublisher<4> pub_;
//   pub_.slot(0, kInLevel, 0.5f, -60.0f);  ...                  // constructor
//   pub_.prepare(sampleRate);                                    // prepare()
//   if (pub_.due(numFrames)) pub_.publish(*this, values, live);  // end of process()
//
// Audio-thread safe: no allocation.

#ifndef AUXIOX_DISPLAY_PUBLISHER_H
#define AUXIOX_DISPLAY_PUBLISHER_H

#include "mpc_plugin.h"

#include <cmath>

namespace auxiox {

template <int N>
class DisplayPublisher
{
public:
    static constexpr double kHz = 25.0;     // screen updates per second (at most)

    // Slot k shows parameter `param`; it is re-sent after moving `step` (plain units) and rests at `rest`.
    void slot(int k, int param, float step, float rest)
    {
        if (k < 0 || k >= N) return;
        param_[k] = param; step_[k] = step; rest_[k] = rest;
    }

    void prepare(double sampleRate)
    {
        period_ = (int)(sampleRate / kHz);
        if (period_ < 1) period_ = 1;
        reset();
    }

    // After a program/state load: send everything once more.
    void reset()
    {
        for (int k = 0; k < N; ++k) sent_[k] = 1e30f;
        clock_ = 0;
        idle_ = false;
    }

    // Count the block; true when an update is due.
    bool due(int numFrames)
    {
        clock_ += numFrames;
        if (clock_ < period_) return false;
        clock_ = 0;
        return true;
    }

    // v[N]: the current values. live = false publishes the rest values (meters switched off),
    // and stops once they have all been sent.
    void publish(mpc::Plugin& p, const float* v, bool live, int budget = 8)
    {
        if (!live && idle_) return;
        bool pending = false;
        for (int j = 0; j < N; ++j)
        {
            const int k = (turn_ + j) % N;
            if (param_[k] < 0) continue;
            const float x = live ? v[k] : rest_[k];
            p.set(param_[k], x);
            const bool atRest = x == rest_[k];
            const bool moved = std::fabs(x - sent_[k]) >= step_[k] || (atRest && sent_[k] != x);
            if (!moved) continue;
            if (budget == 0) { pending = true; continue; }
            --budget;
            sent_[k] = x;
            p.notifyHostParameterChanged(param_[k]);
        }
        turn_ = (turn_ + 1) % N;
        idle_ = !live && !pending;
    }

private:
    int   param_[N] = {};
    float step_[N] = {}, rest_[N] = {}, sent_[N] = {};
    int   period_ = 1764, clock_ = 0, turn_ = 0;
    bool  idle_ = false;

public:
    DisplayPublisher() { for (int k = 0; k < N; ++k) param_[k] = -1; }
};

// A read-out (cutoff, echo time): sent whenever it changes by more than `tolerance`, meters on or off.
struct ReadOut
{
    int param = -1;
    float sent = -1e30f;
    void reset() { sent = -1e30f; }
    void publish(mpc::Plugin& p, float value, float tolerance)
    {
        if (param < 0 || std::fabs(value - sent) <= tolerance) return;
        p.set(param, value);
        sent = value;
        p.notifyHostParameterChanged(param);
    }
};

// A looping frame counter for an animated film strip (the pixel look's characters, 16 frames). The MPC One
// ignores a strip's `animated` flag and always shows the frame its handle selects (tested 2026-11-28), so the
// plugin steps a read-only parameter (0 .. frames-1, one per frame) through the loop itself, `fps` times a
// second, while `run` is true. Stopped, it sends nothing, so the screen costs nothing.
//
//   clock_.param = addParam(displayParam("anim", "Anim", 0.0f, 15.0f, 0.0f));   // constructor, last
//   clock_.prepare(sampleRate);                                                 // prepare()
//   clock_.tick(*this, numFrames, metersOn);                                    // end of process()
struct FrameClock
{
    static constexpr double kFps = 8.0;    // 16 frames: a 2 s loop

    int param = -1;
    int frames = 16;

    void prepare(double sampleRate)
    {
        period_ = (int)(sampleRate / kFps);
        if (period_ < 1) period_ = 1;
        clock_ = 0;
    }

    void tick(mpc::Plugin& p, int numFrames, bool run)
    {
        if (param < 0 || !run || frames < 2) return;
        clock_ += numFrames;
        if (clock_ < period_) return;
        clock_ %= period_;
        frame_ = (frame_ + 1) % frames;
        p.set(param, (float)frame_);
        p.notifyHostParameterChanged(param);
    }

    int frame() const { return frame_; }

private:
    int period_ = 5512, clock_ = 0, frame_ = 0;
};

// The scene clock (1.1.0, the 8-bit pass): one read-only parameter, 0..19, that picks the frame of every
// window's film strip, so the pixel worlds react to the sound. Three scenes:
//
//   0..7    LOOP   audio is playing: a 1.33 s loop at 6 frames a second
//   8..15   HIT    a transient: plays 8..15 once at 8 fps, then back to LOOP where LOOP left off (the loop's
//                  phase holds still during a hit)
//   16..19  REST   the input has been silent for more than 2 s: a 2 s loop at 2 fps (also where it starts)
//
// A new onset restarts HIT at 8 unless HIT is at 8..10, so steady drums at 120 BPM give one bark per kick,
// not a stutter. The detector looks only at the block's input peak (both channels, before any processing):
// an onset is a peak above -34 dBFS, more than twice (+6 dB) a slow follower of the recent block peaks (as it
// was before this block), at least 0.12 s after the previous onset. The follower falls with a 0.4 s time
// constant and rises with 0.2 s, so a held sound becomes the reference within a quarter of a second whatever
// the block size (a short block's peak swings with the waveform; with a symmetric 0.4 s follower a faded-in
// 60 Hz sine in 32-frame blocks still gave onsets half a second in, a second HIT), while a drum's tail lets
// the next hit through. Silence: block peaks under -60 dBFS for more than 2 s go to REST; the first block at or
// above -50 dBFS leaves it (to LOOP, or to HIT when that block is also an onset).
//
//   scene_.param = addParam(displayParam("scene", "Scene", 0.0f, 19.0f, 16.0f));    // constructor, last
//   scene_.prepare(sampleRate);                                                     // prepare()
//   scene_.adopt(get(scene_.param));                                                // reset()
//   scene_.tick(*this, SceneClock::peak(inL, inR, numFrames), numFrames, metersOn); // end of process()
//
// Stopped (run false: METERS off) it does nothing at all: no state change, nothing sent. Running, it writes
// the parameter and tells the host only when the frame differs from the parameter's value (any other write is
// put right on the next tick; after a program or state load, adopt() takes on the loaded frame instead, so a
// project opens on its saved frame and host_sim's state round trip holds). The value written is frame / 19 as a float,
// one float step higher where that falls just below the frame (3, 6, 7, 11, 12, 14, 17), so a host that
// truncates value x 19 shows the same frame as one that rounds. Audio-thread safe: no allocation, constant
// work per block (one exp).
struct SceneClock
{
    // Frames per scene and their rates. The parameter's frames: LOOP, then HIT, then REST.
    static constexpr int    kLoop = 8, kHit = 8, kRest = 4;
    static constexpr double kLoopFps = 6.0, kHitFps = 8.0, kRestFps = 2.0;
    static constexpr int    kLoopFirst = 0, kHitFirst = kLoop, kRestFirst = kLoop + kHit;
    static constexpr int    kFrames = kLoop + kHit + kRest;     // 20: the parameter is 0 .. kFrames - 1
    static constexpr int    kRestartFrom = 3;                   // an onset restarts HIT from its 4th frame (11) on

    static constexpr double kRestAfterS  = 2.0;         // silence before REST
    static constexpr float  kSilent      = 0.001f;      // -60 dBFS: a block peak below it is silence
    static constexpr float  kWake        = 0.0031623f;  // -50 dBFS: a block peak at or above it leaves REST
    static constexpr float  kOnsetFloor  = 0.02f;       // -34 dBFS
    static constexpr float  kOnsetRatio  = 2.0f;        // +6 dB over the follower
    static constexpr double kFallS       = 0.4;         // the follower's time constants (tuned with
    static constexpr double kRiseS       = 0.2;         // tests/scene_clock_test.cpp)
    static constexpr double kHoldOffS    = 0.12;        // at least this long between onsets

    int param = -1;

    void prepare(double sampleRate)
    {
        sr_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        loopPeriod_ = periodOf(kLoopFps);
        hitPeriod_  = periodOf(kHitFps);
        restPeriod_ = periodOf(kRestFps);
        restAfter_  = (long)(kRestAfterS * sr_);
        holdOff_    = (long)(kHoldOffS * sr_);
        reset();
    }

    // REST, frame 16, every timer and the follower cleared (the next onset is not held off).
    void reset()
    {
        scene_ = sRest;
        loopFrame_ = hitFrame_ = restFrame_ = 0;
        loopClock_ = hitClock_ = restClock_ = 0;
        silence_ = 0;
        sinceOnset_ = holdOff_;
        slow_ = 0.0;
        onsets_ = 0;
    }

    // After a program or state load (the plugin's reset()): carry on from the frame the parameter now holds, so
    // a project opens on its saved frame instead of jumping: that scene and frame, its frame clock from zero,
    // and the next onset held off 0.12 s (a load is no onset). The follower and the silence timer are kept.
    void adopt(float value)
    {
        const long v = std::lround(value);
        const int f = v < 0 ? 0 : (v >= kFrames ? kFrames - 1 : (int)v);
        if (f < kHitFirst)       { scene_ = sLoop; loopFrame_ = f - kLoopFirst; loopClock_ = 0; }
        else if (f < kRestFirst) { scene_ = sHit;  hitFrame_  = f - kHitFirst;  hitClock_  = 0; }
        else                     { scene_ = sRest; restFrame_ = f - kRestFirst; restClock_ = 0; }
        sinceOnset_ = 0;
    }

    // Once per process() call. inputPeak: max |x| of the block's input, both channels (peak() below).
    void tick(mpc::Plugin& p, float inputPeak, int numFrames, bool run)
    {
        if (param < 0 || !run || numFrames <= 0) return;
        const long n = numFrames;
        const double pk = inputPeak >= 0.0f ? (inputPeak < 16.0f ? (double)inputPeak : 16.0) : 0.0;   // NaN -> 0

        // Onset: against the follower as it was before this block.
        const bool onset = pk > kOnsetFloor && pk > kOnsetRatio * slow_ && sinceOnset_ >= holdOff_;
        if (onset) ++onsets_;
        slow_ += (pk - slow_) * (1.0 - std::exp(-(double)n / ((pk > slow_ ? kRiseS : kFallS) * sr_)));
        sinceOnset_ = onset ? n : (sinceOnset_ + n < holdOff_ ? sinceOnset_ + n : holdOff_);
        silence_ = pk < kSilent ? (silence_ + n <= restAfter_ ? silence_ + n : restAfter_ + 1) : 0;

        if (scene_ == sRest)
        {
            if (pk >= kWake) scene_ = sLoop;                    // LOOP resumes its phase
        }
        else if (silence_ > restAfter_)
        {
            scene_ = sRest;
            restFrame_ = 0;
            restClock_ = 0;
        }
        if (onset && scene_ != sRest && (scene_ != sHit || hitFrame_ >= kRestartFrom))
        {
            scene_ = sHit;
            hitFrame_ = 0;
            hitClock_ = 0;
        }

        switch (scene_)
        {
            case sLoop: loopFrame_ = (int)((loopFrame_ + steps(loopClock_, loopPeriod_, n)) % kLoop); break;
            case sRest: restFrame_ = (int)((restFrame_ + steps(restClock_, restPeriod_, n)) % kRest); break;
            case sHit:
            {
                const long s = steps(hitClock_, hitPeriod_, n);
                if (s >= kHit - hitFrame_) { scene_ = sLoop; hitFrame_ = 0; }   // played once: back to LOOP
                else hitFrame_ += (int)s;
                break;
            }
        }

        const int f = frame();
        if ((int)std::lround(p.get(param)) == f) return;
        p.setNormalised(param, normalised(p, f));
        p.notifyHostParameterChanged(param);
    }

    // Frame f as the parameter's normalised value: nudged up one float step when f / range lands below f, so
    // rounding and truncating hosts read the same frame.
    float normalised(const mpc::Plugin& p, int f) const
    {
        const mpc::Param& pr = p.param(param);
        float n = pr.toNormalised((float)f);
        if ((double)pr.min + (double)n * ((double)pr.max - (double)pr.min) < (double)f) n = std::nextafter(n, 1.0f);
        return n;
    }

    int frame() const
    {
        return scene_ == sLoop ? kLoopFirst + loopFrame_ : scene_ == sHit ? kHitFirst + hitFrame_ : kRestFirst + restFrame_;
    }

    unsigned onsets() const { return onsets_; }   // onsets detected since reset() (whether or not they restarted HIT)

    // max |x| over a block, both channels (r may be null).
    static float peak(const float* l, const float* r, int n)
    {
        float m = 0.0f;
        if (l != nullptr) for (int i = 0; i < n; ++i) { const float a = std::fabs(l[i]); if (a > m) m = a; }
        if (r != nullptr) for (int i = 0; i < n; ++i) { const float a = std::fabs(r[i]); if (a > m) m = a; }
        return m;
    }

private:
    enum Scene { sLoop, sHit, sRest };

    long periodOf(double fps) const { const long p = (long)(sr_ / fps); return p > 0 ? p : 1; }
    // Advances a frame clock by n samples; the number of frame steps due.
    static long steps(long& clock, long period, long n)
    {
        clock += n;
        if (clock < period) return 0;
        const long s = clock / period;
        clock -= s * period;
        return s;
    }

    double sr_ = 44100.0, slow_ = 0.0;
    long   loopPeriod_ = 7350, hitPeriod_ = 5512, restPeriod_ = 22050, restAfter_ = 88200, holdOff_ = 5292;
    long   loopClock_ = 0, hitClock_ = 0, restClock_ = 0, silence_ = 0, sinceOnset_ = 5292;
    int    loopFrame_ = 0, hitFrame_ = 0, restFrame_ = 0;
    unsigned onsets_ = 0;
    Scene  scene_ = sRest;
};

} // namespace auxiox

#endif // AUXIOX_DISPLAY_PUBLISHER_H

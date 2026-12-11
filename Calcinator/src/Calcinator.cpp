// Calcinator - retro colour for the MPC, by Auxiox.
//
// SPDX-License-Identifier: MIT
//
// The colour plugin of the Auxiox suite: the path a sound took through old
// equipment, in that equipment's order: the amp or pedal at the source, the desk it was recorded through,
// the tape it went onto, the record it was cut to.
//
//   in ─┬──────────────────────────────────────────────────── dry, latency-aligned ─┐
//       └► Input ► DISTORT ► CONSOLE ► TAPE ► VINYL ► Width ─► Mix ◄─────────────────┘ ► Output ► out
//
//   module    what it is                                         DSP                          latency
//   DISTORT   character distortion (10 curves, dynamics, a       AuxioxModules/dsp/distortion.h  HQ oversampling
//             level-following oscillator, its own EQ)                                          (always reported)
//   CONSOLE   console saturator + two-stage multiband compander  .../console.h                 2x oversampling FIRs
//   TAPE      tape machine: flux, bias, wow & flutter, hiss, hum .../tape.h                    wow line centre
//   VINYL     record: groove, cartridge, wow, flutter, crackle,  .../vinyl.h                   see vinyl.h
//             noise, platter stop
//
// DISTORT is first: it is the most non-linear stage and gets the clean input. VINYL is last: the record is
// the final medium, and its wow and flutter bend everything before it.
//
// Every module has a power switch and an Amount (0..100 %): the Amount crossfades the module's
// latency-aligned input with its output (AuxioxModules/dsp/amount.h). AMOUNT scales every module's Amount
// at once. A module's bypass keeps its latency (a plain delay), so Calcinator always reports the same
// latency, whatever is switched on.
//
// TAPE's echo is not here: the suite's delays live in Athanor. Calcinator declares every TAPE field but the
// four echo ones, so the tape echo stays off (its level defaults to 0).
//
// Parameters: #0..#9 are Calcinator's own (master section, Amounts, Meters); then each module's fields,
// declared through its shared binding (AuxioxModules/params/<module>_params.h), in chain order; then the
// displays. Parameter order is permanent: append new ones at the end. Anim (added in 1.0.1) stepped the
// salamander's animation until 1.1.0; it stays, at its default 0.
// Dist Back (1.0.3, momentary, after Anim) swaps DISTORT's random curve back to the one RANDOMIZE replaced.
// The last, Scene (1.1.0), is the frame every window's film strip shows (AuxioxModules/params/
// display_publisher.h, SceneClock): 0..7 LOOP while audio plays, 8..15 HIT on a transient, 16..19 REST after
// 2 s of silence, driven by the input's level (before Input; TAPE's hiss and VINYL's noise do not count),
// while METERS is on (the MPC does not play animated film strips by itself).

#include "mpc_plugin.h"
#include "../../AuxioxModules/dsp/amount.h"
#include "../../AuxioxModules/dsp/meters.h"
#include "../../AuxioxModules/params/distortion_params.h"
#include "../../AuxioxModules/params/console_params.h"
#include "../../AuxioxModules/params/tape_params.h"
#include "../../AuxioxModules/params/vinyl_params.h"
#include "../../AuxioxModules/params/display_publisher.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <utility>
#include <vector>

using namespace auxiox;

namespace {

// Calcinator's own parameters (#0..#9).
enum Main
{
    kOutput,        // dB, -24..+24: master output (parameter 0: the host nudges it on load, harmless)
    kMagnitude,     // %, 0..100: AMOUNT, scales every module's Amount
    kMix,           // %, 0..100: the whole chain against the dry input
    kInput,         // dB, -24..+24: drive into the chain
    kWidth,         // %, 0..200: stereo width of the processed signal
    kDistAmt, kConsoleAmt, kTapeAmt, kVinylAmt,   // %, 0..100
    kMeters,        // On/Off: the live displays (they cost the MPC some screen-thread CPU)
    kNumMain
};

enum Module { mDist, mConsole, mTape, mVinyl, kNumModules };

constexpr int    kChunk        = 512;       // internal block (process() may get more)
constexpr float  kLevelFloorDb = -60.0f;
constexpr float  kVuFloor      = -30.0f;    // Tape VU display floor
constexpr int    kNumDisplay   = 12;        // In/Out Level and Hold, DISTORT and CONSOLE in / out, DISTORT dynamics
                                            // gain, Tape VU, Platter, Click Rate
constexpr float  kDynRangeDb   = 40.0f;     // Dyn Gain display range (+-)
constexpr int    kNumSources   = 3;         // monitor tag sources, in chain order (kSourceName)
const char* const kSourceName[kNumSources] = { "Distort Listen", "Vinyl Listen", "Vinyl Stop" };

// TAPE's echo fields, which Calcinator leaves out (the suite's delays are Athanor's).
constexpr int kTapeEcho[] = { tape_params::kDelayTime, tape_params::kDelayLevel, tape_params::kDelayType,
                              tape_params::kLowPass };

} // namespace

class Calcinator : public mpc::Plugin
{
public:
    Calcinator() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        // ---- #0..#9: master section ----
        addParam(floatParam("output",      "Output",     -24.0f,  24.0f,   0.0f, "", 1));
        addParam(floatParam("magnitude",   "Amount",       0.0f, 100.0f, 100.0f, "", 0));
        addParam(floatParam("mix",         "Mix",          0.0f, 100.0f, 100.0f, "", 0));
        addParam(floatParam("input",       "Input",      -24.0f,  24.0f,   0.0f, "", 1));
        addParam(floatParam("width",       "Width",        0.0f, 200.0f, 100.0f, "", 0));
        addParam(floatParam("dist_amt",    "Dist Amt",     0.0f, 100.0f, 100.0f, "", 0));
        addParam(floatParam("console_amt", "Console Amt",  0.0f, 100.0f, 100.0f, "", 0));
        addParam(floatParam("tape_amt",    "Tape Amt",     0.0f, 100.0f, 100.0f, "", 0));
        addParam(floatParam("vinyl_amt",   "Vinyl Amt",    0.0f, 100.0f, 100.0f, "", 0));
        addParam(boolParam ("meters",      "Meters", true));

        // ---- the modules, in chain order, through their shared bindings. TAPE and VINYL are on when
        // Calcinator is inserted, so it sounds old at once; DISTORT and CONSOLE wait to be switched on. ----
        declareModule(mDist,    [&] { declareWith(distMap_, distortion_params::param, distortion_params::kOn, false); });
        declareModule(mConsole, [&] { declareWith(consoleMap_, console_params::param, console_params::kOn, false); });
        declareModule(mTape,    [&] { declareWith(tapeMap_, tape_params::param, tape_params::kOn, true, true); });
        declareModule(mVinyl,   [&] { declareWith(vinylMap_, vinyl_params::param, vinyl_params::kOn, true); });

        // ---- the displays (read-only, written by the plugin) ----
        inLevel_  = addParam(displayParam("in_level",      "In Level",     kLevelFloorDb, 6.0f, kLevelFloorDb));
        inHold_   = addParam(displayParam("in_hold",       "In Hold",      kLevelFloorDb, 6.0f, kLevelFloorDb));
        outLevel_ = addParam(displayParam("out_level",     "Out Level",    kLevelFloorDb, 6.0f, kLevelFloorDb));
        outHold_  = addParam(displayParam("out_hold",      "Out Hold",     kLevelFloorDb, 6.0f, kLevelFloorDb));
        distIn_   = addParam(displayParam("dist_in_lvl",   "Dist In Lvl",  kLevelFloorDb, 0.0f, kLevelFloorDb));
        distOut_  = addParam(displayParam("dist_out_lvl",  "Dist Out Lvl", kLevelFloorDb, 0.0f, kLevelFloorDb));
        dynGain_  = addParam(displayParam("dist_dyn_gain", "Dyn Gain",     -kDynRangeDb, kDynRangeDb, 0.0f));
        oscFreq_  = addParam(displayParam("dist_osc_hz",   "Osc Freq",     0.0f, 20000.0f, 0.0f));
        consIn_   = addParam(displayParam("cons_in_lvl",   "Cons In Lvl",  kLevelFloorDb, 0.0f, kLevelFloorDb));
        consOut_  = addParam(displayParam("cons_out_lvl",  "Cons Out Lvl", kLevelFloorDb, 0.0f, kLevelFloorDb));
        tapeVu_   = addParam(displayParam("tape_vu",       "Tape VU",      kVuFloor, 12.0f, kVuFloor));   // level into the tape, VU
        platter_  = addParam(displayParam("platter",       "Platter",      0.0f, 100.0f, 100.0f));        // platter speed, %
        clicks_   = addParam(displayParam("clicks",        "Click Rate",   0.0f, 60.0f, 0.0f));           // crackle clicks per second
        monitor_  = addParam(displayParam("monitor",       "Monitor",      0.0f, (float)(kNumSources * kNumSources), 0.0f));
        clear_    = addParam(boolParam("monitor_clear", "Monitor Off", false));   // momentary: every listen and stop off
        anim_.param = addParam(displayParam("anim", "Anim", 0.0f, (float)(anim_.frames - 1), 0.0f));   // 1.0.1; not stepped since 1.1.0
        back_ = addParam(boolParam("dist_back", "Dist Back", false));   // 1.0.3, momentary: DISTORT's curve before RANDOMIZE
        scene_.param = addParam(displayParam("scene", "Scene", 0.0f, 19.0f, 16.0f));   // 1.1.0, appended: the windows' frame (16 = asleep)

        markDisplays();
        pub_.slot(0, inLevel_, 0.5f, kLevelFloorDb);
        pub_.slot(1, inHold_, 0.5f, kLevelFloorDb);
        pub_.slot(2, outLevel_, 0.5f, kLevelFloorDb);
        pub_.slot(3, outHold_, 0.5f, kLevelFloorDb);
        pub_.slot(4, distIn_, 1.0f, kLevelFloorDb);
        pub_.slot(5, distOut_, 1.0f, kLevelFloorDb);
        pub_.slot(6, dynGain_, 0.5f, 0.0f);
        pub_.slot(7, consIn_, 1.0f, kLevelFloorDb);
        pub_.slot(8, consOut_, 1.0f, kLevelFloorDb);
        pub_.slot(9, tapeVu_, 0.5f, kVuFloor);
        pub_.slot(10, platter_, 1.0f, 100.0f);
        pub_.slot(11, clicks_, 1.0f, 0.0f);
        oscHz_.param = oscFreq_;
        monitorTag_.param = monitor_;

        addPrograms();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        sr_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        dist_.prepare(sr_, kChunk);
        console_.prepare(sr_, kChunk);
        tape_.prepare(sr_, kChunk);
        vinyl_.prepare(sr_, kChunk);
        const int lat[kNumModules] = { dist_.latency(), console_.latency(), tape_.latency(), vinyl_.latency() };
        int total = 0;
        for (int m = 0; m < kNumModules; ++m)
        {
            amount_[m].prepare(sr_, lat[m], kChunk);
            total += lat[m];
        }
        mix_.prepare(sr_, total, kChunk);
        inGain_.prepare(sr_);
        outGain_.prepare(sr_);
        width_.prepare(sr_);
        pub_.prepare(sr_);
        scene_.prepare(sr_);
        if (total != info().latencySamples) setLatency(total);   // 44.1 kHz is the default; other rates differ slightly
        clearWas_ = getBool(clear_);   // a state loaded before the first prepare is no press of the tag's clear
        backWas_ = getBool(back_);
        randWas_ = getBool(distMap_.index[distortion_params::kRandomize]);
        prevSeed_ = dist_.randomSeed();
        force_ = true;
        pollParameters();
    }

    void reset() override
    {
        clearWas_ = getBool(clear_);   // nor is a program or state load
        force_ = true;
        pollParameters();
        if (seedPending_.exchange(false, std::memory_order_acq_rel))
            dist_.setRandomSeed(loadedSeed_.load(std::memory_order_acquire));
        prevSeed_ = dist_.randomSeed();      // after a load BACK has nothing to go back to
        backWas_ = getBool(back_);
        dist_.reset(); console_.reset(); tape_.reset(); vinyl_.reset();
        for (ModuleAmount& a : amount_) a.reset();
        mix_.reset();
        inGain_.snap(); outGain_.snap(); width_.snap();
        resetDisplays();
        scene_.adopt(get(scene_.param));     // a load opens on its saved frame and is no onset
    }

    void process(mpc::ProcessContext& ctx) override
    {
        if (ctx.inputs == nullptr || ctx.numInputs < 1 || ctx.outputs == nullptr || ctx.numOutputs < 1) return;
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : nullptr;
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        if (inL == nullptr || outL == nullptr) return;

        pollParameters();         // lock-free: atomics in, modules updated only when their parameters moved

        for (int done = 0; done < ctx.numFrames; )
        {
            const int n = ctx.numFrames - done < kChunk ? ctx.numFrames - done : kChunk;
            for (int i = 0; i < n; ++i)    // inputs may share memory with the outputs: copy first
            {
                L_[i] = inL[done + i];
                R_[i] = inR != nullptr ? inR[done + i] : L_[i];
            }
            if (metersOn_) inPeak_ = peakOf(n, inPeak_);

            mix_.capture(L_, R_, n);              // the dry signal, aligned with the whole chain
            inGain_.process(L_, R_, n);

            if (metersOn_) lvl_[kDistIn] = peakOf(n, lvl_[kDistIn]);
            amount_[mDist].capture(L_, R_, n);    dist_.process(L_, R_, n);    amount_[mDist].apply(L_, R_, n);
            if (metersOn_) lvl_[kDistOut] = peakOf(n, lvl_[kDistOut]), lvl_[kConsIn] = lvl_[kDistOut];
            amount_[mConsole].capture(L_, R_, n); console_.process(L_, R_, n); amount_[mConsole].apply(L_, R_, n);
            if (metersOn_) lvl_[kConsOut] = peakOf(n, lvl_[kConsOut]);
            if (metersOn_) tapeSq_ += sumSquares(n), tapeN_ += n;   // the level going onto the tape
            amount_[mTape].capture(L_, R_, n);    tape_.process(L_, R_, n);    amount_[mTape].apply(L_, R_, n);
            amount_[mVinyl].capture(L_, R_, n);   vinyl_.process(L_, R_, n);   amount_[mVinyl].apply(L_, R_, n);

            width_.process(L_, R_, n);
            mix_.apply(L_, R_, n);
            outGain_.process(L_, R_, n);

            for (int i = 0; i < n; ++i) outL[done + i] = L_[i];
            if (outR != nullptr) for (int i = 0; i < n; ++i) outR[done + i] = R_[i];
            if (metersOn_) outPeak_ = peakOf(n, outPeak_);
            done += n;
        }
        const float scenePeak = inPeak_;   // the IN meter's peak of this call: the input as it arrived

        updateDisplays(ctx.numFrames);
        scene_.tick(*this, scenePeak, ctx.numFrames, metersOn_);   // the windows' frame; still with METERS off
    }

    // DISTORT's Randomize draws a new random curve; its seed is saved with the project so the same curve
    // comes back (it is applied in reset(), which runs after every state load).
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        const uint32_t seed = dist_.randomSeed();
        const uint8_t b[8] = { 'C', 'L', 'C', '1', (uint8_t)(seed), (uint8_t)(seed >> 8), (uint8_t)(seed >> 16), (uint8_t)(seed >> 24) };
        out.insert(out.end(), b, b + 8);
    }

    void loadExtraState(const uint8_t* data, size_t size) override
    {
        if (data == nullptr || size < 8 || std::memcmp(data, "CLC1", 4) != 0) return;
        loadedSeed_.store(data[4] | (data[5] << 8) | (data[6] << 16) | ((uint32_t)data[7] << 24), std::memory_order_release);
        seedPending_.store(true, std::memory_order_release);
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        if (index < kNumMain)
        {
            switch (index)
            {
                case kOutput: case kInput: out = text::signedDb(plain); return true;
                case kMeters: return false;
                default: out = text::percent(plain); return true;   // Amount, Mix, Width and the module Amounts
            }
        }
        if (index == tapeVu_)  { out = plain <= kVuFloor + 0.05f ? "-inf VU" : text::printf1("%+.1f VU", plain); return true; }
        if (index == platter_) { out = text::percent(plain); return true; }
        if (index == clicks_)  { out = text::printf1("%.0f /s", plain); return true; }
        if (index == monitor_) { out = monitor::tagText((int)std::lround(plain), kSourceName, kNumSources); return true; }
        if (index == clear_ || index == anim_.param || index == back_ || index == scene_.param) return false;
        if (index == dynGain_) { out = text::signedDb(plain); return true; }
        if (index == oscFreq_) { out = plain < 1.0f ? "Off" : text::hz(plain); return true; }
        if (index == inLevel_ || index == inHold_ || index == outLevel_ || index == outHold_ || index == consIn_
            || index == consOut_ || index == distIn_ || index == distOut_)
        {
            out = plain <= kLevelFloorDb + 0.05f ? "-inf dB" : text::printf1("%.1f dB", plain);
            return true;
        }
        if (index == distMap_.index[distortion_params::kDynThresh])    // reads the law it is set for
        {
            out = distortion_params::thresholdText(plain, get(distMap_.index[distortion_params::kDynMode]) >= 0.5f);
            return true;
        }
        int f;
        if ((f = distMap_.field(index)) >= 0)    return distortion_params::format(f, plain, out);
        if ((f = consoleMap_.field(index)) >= 0) return console_params::format(f, plain, out);
        if ((f = tapeMap_.field(index)) >= 0)    return tape_params::format(f, plain, out, true);    // NOMINAL (critique 11)
        if ((f = vinylMap_.field(index)) >= 0)   return vinyl_params::format(f, plain, out, true);   // MODEL (critique 11)
        return false;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name           = "Calcinator";
        info.vendor         = "Auxiox";   // must match plugin.json "manufacturer"
        info.uniqueId       = MPC_FOURCC('A', 'I', 'c', 'a');   // must match plugin.json "uid"
        info.version        = 1401;       // 1.4.1.0: critique 15 (screens: chosen keys toned and placed alike, pairs touch only, knob windows keep their level at rest); 1.4.0.0: critique 14 (screens: every page's Q-Links, its output on the bottom-right, chosen segments filled, knob windows); 1.3.1.0: the knob window's one-step conditions as IndexedEnabling (device check); 1.3.0.0: knob windows (screens: a window follows a knob on its page); 1.2.1.0: device check of the boxes pass (screens: one face per key row, units keep their case, titles, the graph's plate); 1.2.0.0: the boxes pass (screens: 8-bit frames, keys, LED meters, pixel type); 1.1.0.0: the 8-bit pass (Scene clock, screens); 1.0.9.0: device check after critique 13 (far props: reeds, grindstone); 1.0.8.0: critique 13 (screens; Adept: COMP THRESHOLD in dB); 1.0.7.0: critique 12 (screens); 1.0.6.0: critique 11 (screens; vinyl MODEL and tape NOMINAL text); 1.0.5.0: critique 10 (screens; DYN AMOUNT and OSC BLEND read Off at 0); 1.0.4.0: critique 9 (screens); 1.0.3.0: critique 8 (Dist Back, layout); 1.0.2.0: living windows; 1.0.1.0: Anim
        info.isInstrument   = false;
        info.numInputs      = 2;
        info.numOutputs     = 2;
        info.latencySamples = latencyAt44k();
        info.tailSamples    = 44100;      // the oversampling filters, the wow lines and VINYL's tone ring well under 1 s
        return info;
    }

    // The chain's latency at 44.1 kHz (the MPC's rate), for the plugin info before prepare().
    static int latencyAt44k()
    {
        CharacterDistortion d; Console c; TapeMachine t; Vinyl v;
        d.prepare(44100.0, 64); c.prepare(44100.0, 64); t.prepare(44100.0, 64); v.prepare(44100.0, 64);
        return d.latency() + c.latency() + t.latency() + v.latency();
    }

    template <class Fn>
    void declareModule(int m, Fn declare)
    {
        const int first = numParams();
        declare();
        moduleFirst_[m] = first;
        moduleEnd_[m] = numParams();
    }

    // Declares a binding's fields in its own order, with Calcinator's default for the power switch;
    // tapeEcho = leave out TAPE's echo fields.
    template <class Map, class ParamFn>
    void declareWith(Map& m, ParamFn param, int onField, bool on, bool tapeEcho = false)
    {
        for (int f = 0; f < Map::kNumFields; ++f)
        {
            bool skip = false;
            if (tapeEcho) for (int e : kTapeEcho) if (f == e) skip = true;
            if (skip) continue;
            mpc::Param p = param(f);
            if (f == onField) p.def = on ? 1.0f : 0.0f;
            m.index[f] = addParam(p);
        }
    }

    // Which module owns each parameter, and which parameters are read-outs the plugin writes.
    void markDisplays()
    {
        for (int i = 0; i < kMaxParams; ++i) { display_[i] = false; owner_[i] = -1; }
        for (int m = 0; m < kNumModules; ++m)
            for (int i = moduleFirst_[m]; i < moduleEnd_[m] && i < kMaxParams; ++i) owner_[i] = m;
        auto mark = [&](int idx) { if (idx >= 0 && idx < kMaxParams) display_[idx] = true; };
        mark(inLevel_); mark(inHold_); mark(outLevel_); mark(outHold_); mark(monitor_);
        mark(distIn_); mark(distOut_); mark(dynGain_); mark(oscFreq_); mark(consIn_); mark(consOut_);
        mark(tapeVu_); mark(platter_); mark(clicks_); mark(anim_.param); mark(scene_.param);
        if (numParams() > kMaxParams) mpc::log("Calcinator: too many parameters for kMaxParams");
    }

    // Reads the parameter atomics; a module is updated only when one of its own parameters moved.
    void pollParameters()
    {
        // The header tag's clear (momentary): on its rising edge every listen and stop goes off, and the
        // clear itself goes back to Off, so it is never saved pressed.
        const bool clear = getBool(clear_);
        if (clear && !clearWas_)
        {
            distortion_params::clearMonitor(*this, distMap_);
            vinyl_params::clearMonitor(*this, vinylMap_);
            monitor::switchOff(*this, clear_);
        }
        clearWas_ = clear;
        bool dirty[kNumModules] = {};
        bool mainDirty = force_;
        for (int i = 0; i < numParams() && i < kMaxParams; ++i)
        {
            if (display_[i]) continue;
            const float n = getNormalised(i);
            if (n == lastNorm_[i] && !force_) continue;
            lastNorm_[i] = n;
            if (owner_[i] >= 0) dirty[owner_[i]] = true;
            else mainDirty = true;
        }
        if (force_) for (bool& d : dirty) d = true;
        force_ = false;

        // RANDOMIZE keeps the curve it replaces; BACK (momentary) swaps back to it, and again (critique 8: no way back)
        const bool rnd = getBool(distMap_.index[distortion_params::kRandomize]);
        if (rnd && !randWas_) prevSeed_ = dist_.randomSeed();
        randWas_ = rnd;
        if (dirty[mDist])    dist_.setSettings(distortion_params::settings(*this, distMap_));
        const bool back = getBool(back_);
        if (back && !backWas_)
        {
            const uint32_t cur = dist_.randomSeed();
            dist_.setRandomSeed(prevSeed_);
            prevSeed_ = cur;
        }
        backWas_ = back;
        if (dirty[mConsole]) console_.setSettings(console_params::settings(*this, consoleMap_));
        if (dirty[mTape])    tape_.setSettings(tape_params::settings(*this, tapeMap_));
        if (dirty[mVinyl])   vinyl_.setSettings(vinyl_params::settings(*this, vinylMap_));
        if (dirty[mDist] || dirty[mVinyl])
        {
            const int d = distortion_params::monitorFlags(*this, distMap_), v = vinyl_params::monitorFlags(*this, vinylMap_);
            const bool src[kNumSources] = { (d & monitor::kListen) != 0, (v & monitor::kListen) != 0, (v & monitor::kStop) != 0 };
            monitorCode_ = monitor::tagCode(src, kNumSources);
        }

        if (mainDirty)
        {
            const float mag = get(kMagnitude) * 0.01f;
            const int amt[kNumModules] = { kDistAmt, kConsoleAmt, kTapeAmt, kVinylAmt };
            for (int m = 0; m < kNumModules; ++m) amount_[m].setTarget(get(amt[m]) * 0.01f * mag);
            mix_.setTarget(get(kMix) * 0.01f);
            inGain_.setDb(get(kInput));
            outGain_.setDb(get(kOutput));
            width_.set(get(kWidth) * 0.01f);
            const bool meters = getBool(kMeters);
            if (meters != metersOn_) { metersOn_ = meters; resetDisplays(); }
        }
    }

    double sumSquares(int n) const
    {
        double acc = 0.0;
        for (int i = 0; i < n; ++i) acc += 0.5 * ((double)L_[i] * L_[i] + (double)R_[i] * R_[i]);
        return acc;
    }

    float peakOf(int n, float peak) const
    {
        for (int i = 0; i < n; ++i)
        {
            const float a = std::fabs(L_[i]) > std::fabs(R_[i]) ? std::fabs(L_[i]) : std::fabs(R_[i]);
            if (a > peak) peak = a;
        }
        return peak;
    }

    void updateDisplays(int numFrames)
    {
        if (metersOn_)
        {
            const float sec = (float)(numFrames / sr_);
            inMeter_.push(linToDb(inPeak_, kLevelFloorDb), sec);
            outMeter_.push(linToDb(outPeak_, kLevelFloorDb), sec);
            inPeak_ = outPeak_ = 0.0f;
            // TAPE: VU ballistics (300 ms) on the RMS level into the tape after Record Level, like a machine's
            // record meter; 0 VU = a sine peaking at -18 dBFS (the tape's calibration).
            const bool tapeOn = getBool(tapeMap_.index[tape_params::kOn]);
            const double ms = tapeN_ > 0 ? tapeSq_ / (double)tapeN_ : 0.0;
            tapeSq_ = 0.0; tapeN_ = 0;
            const float vuNow = !tapeOn || ms < 1e-12 ? kVuFloor
                : (float)(10.0 * std::log10(ms) + 3.0103 + 18.0 + get(tapeMap_.index[tape_params::kRecord]));
            tapeVu_s_ += ((vuNow < kVuFloor ? kVuFloor : vuNow) - tapeVu_s_) * (1.0f - std::exp(-sec / 0.3f));
            // VINYL: the platter speed, and the crackle clicks per second (smoothed over 0.5 s).
            const bool vinylOn = getBool(vinylMap_.index[vinyl_params::kOn]);
            const long count = vinyl_.clickCount() + vinyl_.bedClickCount();
            const float rate = vinylOn && sec > 0.0f ? (float)(count - lastClicks_) / sec : 0.0f;
            lastClicks_ = count;
            clickRate_ += (rate - clickRate_) * (1.0f - std::exp(-sec / 0.5f));
            platterPct_ = vinylOn ? (float)(100.0 * vinyl_.platterSpeed()) : 0.0f;   // at rest while VINYL is off
            // DISTORT / CONSOLE: the level into and out of each module (rests while it is off).
            const bool distOn = getBool(distMap_.index[distortion_params::kOn]);
            const bool consOn = getBool(consoleMap_.index[console_params::kOn]);
            const bool on[kNumLvl] = { distOn, distOn, consOn, consOn };
            for (int k = 0; k < kNumLvl; ++k)
            {
                lvlMeter_[k].push(on[k] ? linToDb(lvl_[k], kLevelFloorDb) : kLevelFloorDb, sec);
                lvl_[k] = 0.0f;
            }
            const double g = distOn ? dist_.dynGainDb(0) : 0.0;
            dynGainS_ += ((float)(g > kDynRangeDb ? kDynRangeDb : (g < -kDynRangeDb ? -kDynRangeDb : g)) - dynGainS_)
                       * (1.0f - std::exp(-sec / 0.05f));
        }
        if (!pub_.due(numFrames)) return;
        // Read-outs: shown also when the meters are off.
        monitorTag_.publish(*this, (float)monitorCode_, 0.5f);
        const float osc = getBool(distMap_.index[distortion_params::kOn]) ? (float)dist_.oscHz(0) : 0.0f;
        oscHz_.publish(*this, osc < 20000.0f ? osc : 20000.0f, 0.005f * osc + 0.5f);
        const float v[kNumDisplay] = { inMeter_.level(), inMeter_.hold(), outMeter_.level(), outMeter_.hold(),
                                       lvlMeter_[kDistIn].level(), lvlMeter_[kDistOut].level(), metersOn_ ? dynGainS_ : 0.0f,
                                       lvlMeter_[kConsIn].level(), lvlMeter_[kConsOut].level(),
                                       tapeVu_s_ > 12.0f ? 12.0f : tapeVu_s_, platterPct_, clickRate_ > 60.0f ? 60.0f : clickRate_ };
        pub_.publish(*this, v, metersOn_);
    }

    void resetDisplays()
    {
        inMeter_.reset(); outMeter_.reset();
        inPeak_ = outPeak_ = 0.0f;
        for (int k = 0; k < kNumLvl; ++k) { lvl_[k] = 0.0f; lvlMeter_[k].reset(); }
        dynGainS_ = 0.0f;
        oscHz_.reset();
        tapeSq_ = 0.0; tapeN_ = 0; tapeVu_s_ = kVuFloor; clickRate_ = 0.0f; platterPct_ = 0.0f;
        lastClicks_ = vinyl_.clickCount() + vinyl_.bedClickCount();
        pub_.reset();
        monitorTag_.reset();
    }

    // ---- Built-in programs --------------------------------------------------------------------------
    // Every program starts from the defaults and changes only what it names (by parameter id).
    void program(const char* name, std::initializer_list<std::pair<const char*, float>> changes)
    {
        std::vector<float> v((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
        for (const auto& c : changes)
        {
            int idx = -1;
            for (int i = 0; i < numParams(); ++i) if (param(i).id == c.first) { idx = i; break; }
            if (idx < 0) { mpc::log("Calcinator: unknown parameter id in a program"); continue; }
            v[(size_t)idx] = c.second;
        }
        addProgram(name, std::move(v));
    }

    void addPrograms();

    static constexpr int kMaxParams = 160;

    double sr_ = 44100.0;

    CharacterDistortion dist_;
    Console             console_;
    TapeMachine         tape_;
    Vinyl               vinyl_;

    distortion_params::Map distMap_;
    console_params::Map    consoleMap_;
    tape_params::Map       tapeMap_;
    vinyl_params::Map      vinylMap_;

    ModuleAmount amount_[kNumModules];
    ModuleAmount mix_;
    SmoothGain   inGain_, outGain_;
    StereoWidth  width_;

    int  moduleFirst_[kNumModules] = {}, moduleEnd_[kNumModules] = {};
    int  owner_[kMaxParams] = {};
    bool display_[kMaxParams] = {};
    float lastNorm_[kMaxParams] = {};
    bool force_ = true;

    // live displays
    int inLevel_ = -1, inHold_ = -1, outLevel_ = -1, outHold_ = -1, monitor_ = -1, clear_ = -1;
    int distIn_ = -1, distOut_ = -1, dynGain_ = -1, oscFreq_ = -1, consIn_ = -1, consOut_ = -1;
    int tapeVu_ = -1, platter_ = -1, clicks_ = -1;
    enum { kDistIn, kDistOut, kConsIn, kConsOut, kNumLvl };
    float lvl_[kNumLvl] = {};       // block peaks into / out of DISTORT and CONSOLE since the last update
    PeakMeter lvlMeter_[kNumLvl] = { { kLevelFloorDb, 24.0f, 24.0f, 0.0f }, { kLevelFloorDb, 24.0f, 24.0f, 0.0f },
                                     { kLevelFloorDb, 24.0f, 24.0f, 0.0f }, { kLevelFloorDb, 24.0f, 24.0f, 0.0f } };
    float dynGainS_ = 0.0f;         // DISTORT dynamics gain, smoothed 50 ms
    bool clearWas_ = false;
    double tapeSq_ = 0.0;           // sum of squares into the tape since the last display update
    long   tapeN_ = 0, lastClicks_ = 0;
    float  tapeVu_s_ = -30.0f, clickRate_ = 0.0f, platterPct_ = 0.0f;
    int monitorCode_ = 0;           // the header tag (monitor::tagCode), recomputed when a module's parameters move
    bool metersOn_ = true;
    float inPeak_ = 0.0f, outPeak_ = 0.0f;
    PeakMeter inMeter_  { kLevelFloorDb, 20.0f, 20.0f, 1.5f };
    PeakMeter outMeter_ { kLevelFloorDb, 20.0f, 20.0f, 1.5f };
    DisplayPublisher<kNumDisplay> pub_;
    ReadOut monitorTag_, oscHz_;
    FrameClock anim_;     // only its parameter (Anim, 1.0.1): no longer stepped
    SceneClock scene_;    // Scene (1.1.0)

    int back_ = -1;
    bool backWas_ = false, randWas_ = false;
    uint32_t prevSeed_ = 0;
    std::atomic<uint32_t> loadedSeed_ { 1u };
    std::atomic<bool> seedPending_ { false };

    float L_[kChunk] = {}, R_[kChunk] = {};
};

// ---- Built-in programs --------------------------------------------------------------------------------
// Each program starts from the defaults (TAPE and VINYL on, everything else at its default) and lists only
// what it changes, by parameter id. Choice values are the choice's index; switches are 0 / 1. Patina's
// programs, without the echo, enhancer and filter.
inline void Calcinator::addPrograms()
{
    // 0: what you get when Calcinator is inserted: a tape machine and a record, at their models' settings.
    program("Init", {});

    // Everything off: the signal passes untouched (delayed by the latency).
    program("Clean Slate", { { "tape_on", 0 }, { "vinyl_on", 0 } });

    program("Dusty Vinyl", {
        { "vn_crackle", 45 }, { "vn_density", 35 }, { "vn_noise", 60 }, { "vn_wow_depth", 8 }, { "vn_type", 1 },
        { "tp_flux", 35 } });

    program("Cassette Deck", {
        { "tp_speed", 0 }, { "tp_bias", 0 }, { "tp_flux", 45 }, { "tp_wow", 78 }, { "tp_noise", -6 },
        { "vinyl_on", 0 }, { "width", 80 }, { "output", 3 } });

    program("Old 45", {
        { "vn_type", 1 }, { "vn_turntable", 1 }, { "vn_cartridge", 2 }, { "vn_tonearm", 80 }, { "vn_crackle", 60 },
        { "vn_density", 50 }, { "vn_noise", 70 }, { "vn_wow_depth", 15 }, { "width", 60 } });

    program("Warm Console", {
        { "console_on", 1 }, { "cn_sat", 1 }, { "cn_drive", 60 }, { "cn_in", -6 }, { "vinyl_on", 0 } });

    // The radio band from CONSOLE's post-EQ shelves (Patina used its filter), a little grit, a mono-ish image.
    program("Lo-Fi Radio", {
        { "dist_on", 1 }, { "ds_char", 4 }, { "ds_drive", 4 }, { "dist_amt", 70 },
        { "console_on", 1 }, { "cn_sat", 2 }, { "cn_ratio", 1 }, { "cn_post_lo", -24 }, { "cn_post_hi", -18 },
        { "cn_post_bell", 6 }, { "cn_post_freq", 1500 }, { "cn_post_q", 1 },
        { "vn_noise", 70 }, { "vn_crackle", 20 }, { "width", 20 }, { "output", 2 } });

    program("Crushed Sampler", {
        { "dist_on", 1 }, { "ds_char", 9 }, { "ds_density", 50 }, { "ds_drive", 6 }, { "dist_amt", 65 },
        { "tp_speed", 0 }, { "tp_flux", 55 }, { "vinyl_on", 0 }, { "output", 5 } });
}

MPC_PLUGIN_ENTRY(Calcinator)

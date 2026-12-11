// Athanor - room, delay and space for the MPC, by Auxiox.
//
// SPDX-License-Identifier: MIT
//
// The space plugin of the Auxiox suite: three lines on the shared ECHO module
// (AuxioxModules/dsp/echo.h), in the order a natural space builds up:
//
//   in * Input ─┬─► SLAP  (short tape slap: doubling, slapback)       ─┬─► direct  ─┐
//               ├─► DELAY (rhythmic tape echoes, ping-pong; same engine)┼─► direct  ─┤
//               │                                       each line's ──┘            │
//               │                                       PLATE feed                 │
//               └─► (the dry signal, unless a line feeds the plate) ─► PLATE ──────┤
//                                                                                  ▼
//   out = (wet * Mix + in * (1 - Mix)) * make-up, clipped above +6 dB, * Output
//
// SLAP and DELAY are two lines on one tape engine (echo_detail::TapeLine): time or tempo sync, tape
// speed (tone), feedback, wow, high-pass and damping; DELAY adds ping-pong. Delay feeds reverb, the
// natural order. Each line has its own power (MAIN's chain blocks: Slap On,
// Delay On, Plate On), level, routes, mute and solo; the header tag names a solo or mute.
//
// On a return (send) track set MIX to 100 % (the Return program does). Zero latency.
//
// Parameters: Athanor's own permanent order (Echo Output first: the host nudges parameter 0 on
// load, harmless), all through the shared ECHO binding (AuxioxModules/params/echo_params.h), then
// the live displays. The live displays (In / Out meters, each line's level, the clipper) can be
// switched off with "Meters" (they cost the MPC some screen-thread CPU). Anim (added in 1.0.1) stepped the
// art windows' animation until 1.1.0; it stays, at its default 0. The last, Scene (1.1.0), is the frame every
// window's film strip shows (the star-gazer's lantern, the furnace's fire and smoke, the dog;
// AuxioxModules/params/display_publisher.h, SceneClock): 0..7 LOOP while audio plays, 8..15 HIT on a
// transient, 16..19 REST after 2 s of silence, driven by the input's level, while METERS is on (the MPC does
// not play animated film strips).

#include "mpc_plugin.h"
#include "../../AuxioxModules/dsp/echo.h"
#include "../../AuxioxModules/dsp/meters.h"
#include "../../AuxioxModules/params/echo_params.h"
#include "../../AuxioxModules/params/display_publisher.h"

#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

using namespace auxiox;

namespace {

constexpr int   kChunk        = 512;       // internal block (process() may get more)
constexpr float kLevelFloorDb = -60.0f;
constexpr int   kNumDisplay   = 8;         // In / Out Level and Hold, Slap, Delay, Plate meters, Echo Clip
constexpr int   kNumSources   = 6;         // monitor tag sources, in chain order (kSourceName)
const char* const kSourceName[kNumSources] = { "Slap Solo", "Slap Mute", "Delay Solo", "Delay Mute", "Plate Solo", "Plate Mute" };

// Athanor's parameter order (permanent once shipped): ECHO binding fields, line by line.
const int kOrder[] = {
    echo_params::kOutput, echo_params::kMix, echo_params::kInput,
    // SLAP
    echo_params::kSlapOn, echo_params::kSlapTime, echo_params::kSlapSync, echo_params::kSlapDiv, echo_params::kTape,
    echo_params::kSlapFb, echo_params::kSlapHP, echo_params::kSlapLP, echo_params::kSlapLvl, echo_params::kSlapMod,
    echo_params::kSlap2Plate, echo_params::kSlap2Out, echo_params::kSendPlate, echo_params::kSendOut,
    echo_params::kSlapMute, echo_params::kSlapSolo,
    // DELAY
    echo_params::kDelayOn, echo_params::kDelayTime, echo_params::kDelaySync, echo_params::kDelayDiv, echo_params::kDelayTape,
    echo_params::kDelayFb, echo_params::kDelayHP, echo_params::kDelayLP, echo_params::kDelayLvl, echo_params::kDelayMod,
    echo_params::kDelayPing, echo_params::kDelay2Plate, echo_params::kDelay2Out, echo_params::kDSendPlate,
    echo_params::kDSendOut, echo_params::kDelayMute, echo_params::kDelaySolo,
    // PLATE
    echo_params::kPlateOn, echo_params::kPreDelay, echo_params::kPlateRT, echo_params::kRtLow, echo_params::kRtHigh,
    echo_params::kPlateHP, echo_params::kPlateLP, echo_params::kPlateLvl, echo_params::kPlateMod,
    echo_params::kPlateMute, echo_params::kPlateSolo,
    // the module's power (always on: the MPC's insert switch bypasses Athanor), then its read-outs
    echo_params::kOn,
    echo_params::kTime, echo_params::kDelayNow, echo_params::kSlapMeter, echo_params::kDelayMeter,
    echo_params::kPlateMeter, echo_params::kClip,
};

} // namespace

class Athanor : public mpc::Plugin
{
public:
    Athanor() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        for (int f : kOrder)
        {
            Param p = echo_params::param(f);
            if (f == echo_params::kOn) p.def = 1.0f;       // Athanor is the echo: its power is on
            echoMap_.index[f] = addParam(p);
        }
        meters_   = addParam(boolParam("meters", "Meters", true));
        inLevel_  = addParam(displayParam("in_level",  "In Level",  kLevelFloorDb, 6.0f, kLevelFloorDb));
        inHold_   = addParam(displayParam("in_hold",   "In Hold",   kLevelFloorDb, 6.0f, kLevelFloorDb));
        outLevel_ = addParam(displayParam("out_level", "Out Level", kLevelFloorDb, 6.0f, kLevelFloorDb));
        outHold_  = addParam(displayParam("out_hold",  "Out Hold",  kLevelFloorDb, 6.0f, kLevelFloorDb));
        monitor_  = addParam(displayParam("monitor",   "Monitor",   0.0f, (float)(kNumSources * kNumSources), 0.0f));
        clear_    = addParam(boolParam("monitor_clear", "Monitor Off", false));
        anim_.param = addParam(displayParam("anim", "Anim", 0.0f, (float)(anim_.frames - 1), 0.0f));   // 1.0.1; not stepped since 1.1.0
        scene_.param = addParam(displayParam("scene", "Scene", 0.0f, 19.0f, 16.0f));   // 1.1.0, appended: the windows' frame (16 = asleep)

        for (int i = 0; i < numParams() && i < kMaxParams; ++i) display_[i] = false;
        for (int f = 0; f < echo_params::kNumFields; ++f)
            if (echo_params::isDisplay(f) && echoMap_.has(f)) display_[echoMap_.index[f]] = true;
        for (int i : { inLevel_, inHold_, outLevel_, outHold_, monitor_, anim_.param, scene_.param }) display_[i] = true;

        pub_.slot(0, inLevel_, 0.5f, kLevelFloorDb);
        pub_.slot(1, inHold_, 0.5f, kLevelFloorDb);
        pub_.slot(2, outLevel_, 0.5f, kLevelFloorDb);
        pub_.slot(3, outHold_, 0.5f, kLevelFloorDb);
        pub_.slot(4, echoMap_.index[echo_params::kSlapMeter], 1.0f, kLevelFloorDb);
        pub_.slot(5, echoMap_.index[echo_params::kDelayMeter], 1.0f, kLevelFloorDb);
        pub_.slot(6, echoMap_.index[echo_params::kPlateMeter], 1.0f, kLevelFloorDb);
        pub_.slot(7, echoMap_.index[echo_params::kClip], 0.25f, 0.0f);
        slapTime_.param = echoMap_.index[echo_params::kTime];
        delayTime_.param = echoMap_.index[echo_params::kDelayNow];
        monitorTag_.param = monitor_;

        addPrograms();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        sr_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        echo_.prepare(sr_);       // allocates the lines (two 5 s tape lines, 1 s pre-delay, the plate)
        pub_.prepare(sr_);
        scene_.prepare(sr_);
        tapePair_.baseline(*this, echoMap_);
        force_ = true;
        pollParameters();
    }

    void reset() override
    {
        tapePair_.baseline(*this, echoMap_);   // after a program or state load: never pair Tape Speed with Slap Time
        clearWas_ = getBool(clear_);           // nor act on a saved "Monitor Off": a load is no press (it kept the solos)
        force_ = true;
        pollParameters();
        echo_.reset();
        resetDisplays();
        scene_.adopt(get(scene_.param));       // a load opens on its saved frame and is no onset
    }

    void process(mpc::ProcessContext& ctx) override
    {
        if (ctx.inputs == nullptr || ctx.numInputs < 1 || ctx.outputs == nullptr || ctx.numOutputs < 1) return;
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : nullptr;
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        if (inL == nullptr || outL == nullptr) return;

        pollParameters();         // lock-free: atomics in, the echo updated only when a parameter moved

        for (int done = 0; done < ctx.numFrames; )
        {
            const int n = ctx.numFrames - done < kChunk ? ctx.numFrames - done : kChunk;
            for (int i = 0; i < n; ++i)    // inputs may share memory with the outputs: copy first
            {
                L_[i] = inL[done + i];
                R_[i] = inR != nullptr ? inR[done + i] : L_[i];
            }
            if (metersOn_) inPeak_ = peakOf(n, inPeak_);
            echo_.process(L_, R_, n, ctx.transport.bpm);
            for (int i = 0; i < n; ++i) outL[done + i] = L_[i];
            if (outR != nullptr) for (int i = 0; i < n; ++i) outR[done + i] = R_[i];
            if (metersOn_) outPeak_ = peakOf(n, outPeak_);
            done += n;
        }
        const float scenePeak = inPeak_;   // the IN meter's peak of this call: the input as it arrived

        if (tapePair_.advance(*this, echoMap_, ctx.numFrames)) pollParameters();
        updateDisplays(ctx.numFrames);
        scene_.tick(*this, scenePeak, ctx.numFrames, metersOn_);   // the windows' frame; still with METERS off
    }

    // Value text with its unit, so the touch screen and the MPC Sample's knob display read "375 ms".
    bool formatValue(int index, float plain, std::string& out) override
    {
        if (index == monitor_) { out = monitor::tagText((int)std::lround(plain), kSourceName, kNumSources); return true; }
        if (index == clear_ || index == meters_ || index == anim_.param || index == scene_.param) return false;
        if (index == inLevel_ || index == inHold_ || index == outLevel_ || index == outHold_)
        {
            out = plain <= kLevelFloorDb + 0.05f ? "-inf dB" : text::printf1("%.1f dB", plain);
            return true;
        }
        const int f = echoMap_.field(index);
        return f >= 0 && echo_params::format(f, plain, out);
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name           = "Athanor";
        info.vendor         = "Auxiox";   // must match plugin.json "manufacturer"
        info.uniqueId       = MPC_FOURCC('A', '6', 'W', 'C');   // must match plugin.json "uid"
        info.version        = 1402;       // 1.4.2.0: program 4 renamed Tape Echoes (no third-party names); 1.4.1.0: critique 15 (screens: chosen keys toned and placed alike, pairs touch only, knob windows keep their level at rest); 1.4.0.0: critique 14 (screens: every page's Q-Links, its output on the bottom-right, chosen segments filled, knob windows); 1.3.0.0: knob windows (screens: a window follows a knob on its page); 1.2.1.0: device check of the boxes pass (screens: one face per key row, units keep their case, titles, the graph's plate); 1.2.0.0: the boxes pass (screens: 8-bit frames, keys, LED meters, pixel type); 1.1.0.0: the 8-bit pass (Scene clock, screens); 1.0.7.0: critique 13 (screens); 1.0.6.0: critique 12 (screens); 1.0.5.0: critique 11 (screens); 1.0.4.0: critique 10 (screens); 1.0.3.0: critique 9 (screens); 1.0.2.0: critique 8 (Dub Delay second, routes cues); 1.0.1.0: Anim
        info.isInstrument   = false;
        info.numInputs      = 2;
        info.numOutputs     = 2;
        info.latencySamples = 0;
        info.tailSamples    = 44100 * 26; // up to a 20 s plate after a 5 s line
        return info;
    }

    // Reads the parameter atomics; when any of them moved, updates the echo.
    void pollParameters()
    {
        // The header tag's clear (momentary): on its rising edge every solo and mute goes off; the
        // switched parameters are then picked up below like any other change.
        const bool clear = getBool(clear_);
        if (clear && !clearWas_)
        {
            echo_params::clearMonitor(*this, echoMap_);
            monitor::switchOff(*this, clear_);     // momentary: back to Off, so it is never saved pressed
        }
        clearWas_ = clear;
        bool changed = force_;
        for (int i = 0; i < numParams() && i < kMaxParams; ++i)
        {
            if (display_[i]) continue;
            const float n = getNormalised(i);
            if (n != lastNorm_[i]) { lastNorm_[i] = n; changed = true; }
        }
        if (!changed) return;
        force_ = false;
        echo_.setSettings(echo_params::settings(*this, echoMap_));
        tapePair_.track(*this, echoMap_, sr_);   // Tape Speed chosen by the user sets Slap Time
        const echo_params::LineMonitor e = echo_params::lineMonitor(*this, echoMap_);
        const bool src[kNumSources] = { e.slapSolo, e.slapMute, e.delaySolo, e.delayMute, e.plateSolo, e.plateMute };
        monitorCode_ = monitor::tagCode(src, kNumSources);
        const bool meters = getBool(meters_);
        if (meters != metersOn_) { metersOn_ = meters; resetDisplays(); }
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
        const Echo::Stats es = echo_.takeStats();   // always taken, so it never goes stale
        if (metersOn_)
        {
            const float sec = (float)(numFrames / sr_);
            inMeter_.push(linToDb(inPeak_, kLevelFloorDb), sec);
            outMeter_.push(linToDb(outPeak_, kLevelFloorDb), sec);
            inPeak_ = outPeak_ = 0.0f;
            slapMeter_.push(linToDb(es.slap, kLevelFloorDb), sec);
            delayMeter_.push(linToDb(es.delay, kLevelFloorDb), sec);
            plateMeter_.push(linToDb(es.plate, kLevelFloorDb), sec);
            echoClip_.push(es.clipOver > 1.0f ? 20.0f * std::log10(es.clipOver) : 0.0f, sec);
        }
        if (!pub_.due(numFrames)) return;
        // Read-outs: shown also when the meters are off.
        slapTime_.publish(*this, echo_.timeMs(), 0.49f);
        delayTime_.publish(*this, echo_.delayMs(), 0.49f);
        monitorTag_.publish(*this, (float)monitorCode_, 0.5f);
        const float v[kNumDisplay] = { inMeter_.level(), inMeter_.hold(), outMeter_.level(), outMeter_.hold(),
                                       slapMeter_.level(), delayMeter_.level(), plateMeter_.level(), echoClip_.level() };
        pub_.publish(*this, v, metersOn_);
    }

    void resetDisplays()
    {
        inMeter_.reset(); outMeter_.reset(); slapMeter_.reset(); delayMeter_.reset(); plateMeter_.reset(); echoClip_.reset();
        inPeak_ = outPeak_ = 0.0f;
        pub_.reset();
        slapTime_.reset();
        delayTime_.reset();
        monitorTag_.reset();
    }

    // ---- Built-in programs --------------------------------------------------------------------
    // Every program starts from the defaults and changes only what it names (by parameter id).
    void program(const char* name, std::initializer_list<std::pair<const char*, float>> changes)
    {
        std::vector<float> v((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
        for (const auto& c : changes)
        {
            int idx = -1;
            for (int i = 0; i < numParams(); ++i) if (param(i).id == c.first) { idx = i; break; }
            if (idx < 0) { mpc::log("Athanor: unknown parameter id in a program"); continue; }
            v[(size_t)idx] = c.second;
        }
        addProgram(name, std::move(v));
    }

    void addPrograms();

    static constexpr int kMaxParams = 96;

    double sr_ = 44100.0;
    Echo echo_;
    echo_params::Map echoMap_;
    echo_params::TapePairing tapePair_;

    int meters_ = -1, inLevel_ = -1, inHold_ = -1, outLevel_ = -1, outHold_ = -1, monitor_ = -1, clear_ = -1;
    bool display_[kMaxParams] = {};
    float lastNorm_[kMaxParams] = {};
    bool force_ = true, clearWas_ = false, metersOn_ = true;
    int monitorCode_ = 0;

    float inPeak_ = 0.0f, outPeak_ = 0.0f;
    PeakMeter inMeter_    { kLevelFloorDb, 20.0f, 20.0f, 1.5f };
    PeakMeter outMeter_   { kLevelFloorDb, 20.0f, 20.0f, 1.5f };
    PeakMeter slapMeter_  { kLevelFloorDb, 24.0f, 24.0f, 0.0f };
    PeakMeter delayMeter_ { kLevelFloorDb, 24.0f, 24.0f, 0.0f };
    PeakMeter plateMeter_ { kLevelFloorDb, 24.0f, 24.0f, 0.0f };
    PeakMeter echoClip_   { 0.0f, 30.0f, 30.0f, 0.0f };
    DisplayPublisher<kNumDisplay> pub_;
    ReadOut slapTime_, delayTime_, monitorTag_;
    FrameClock anim_;     // only its parameter (Anim, 1.0.1): no longer stepped
    SceneClock scene_;    // Scene (1.1.0)

    float L_[kChunk] = {}, R_[kChunk] = {};
};

// ---- Built-in programs ------------------------------------------------------------------------
// Choice values are the choice's index; switches are 0 / 1. Delay Div: 5 = 1/8, 7 = 1/8D, 8 = 1/4.
inline void Athanor::addPrograms()
{
    // 0: what you get when Athanor is inserted: a slap into a 2 s plate, half wet.
    program("Init", {});

    // 1, right after Init: the delay plugin's best-known sound, the first thing in its list (critique 8).
    program("Dub Delay", {
        { "ec_mix", 40 }, { "ec_slap_on", 0 }, { "ec_dly_on", 1 }, { "ec_dly_div", 7 }, { "ec_dly_fb", 62 },
        { "ec_dly_ping", 1 }, { "ec_dly_tape", 0 }, { "ec_dly_lp", 3.5f }, { "ec_dly_hp", 120 }, { "ec_dly_mod", 20 },
        { "ec_dly2plate", 1 }, { "ec_plate_rt", 3.5f }, { "ec_plate_lvl", -6 } });

    // On a return (send) track: wet only, all three lines, both delays into the plate.
    program("Return", {
        { "ec_mix", 100 }, { "ec_dly_on", 1 }, { "ec_dly_lvl", -4 }, { "ec_slap2plate", 1 }, { "ec_dly2plate", 1 },
        { "ec_plate_rt", 2.4f }, { "ec_predelay", 40 } });

    program("Slapback", {
        { "ec_mix", 35 }, { "ec_slap_time", 110 }, { "ec_slap_fb", 8 }, { "ec_tape", 0 }, { "ec_plate_on", 0 } });

    program("Tape Echoes", {   // 1.4.2: renamed; program names carry no third-party names
        { "ec_mix", 45 }, { "ec_slap_time", 140 }, { "ec_slap_fb", 25 }, { "ec_tape", 0 }, { "ec_slap_mod", 30 },
        { "ec_dly_on", 1 }, { "ec_dly_fb", 45 }, { "ec_dly_mod", 30 }, { "ec_dly_ping", 1 }, { "ec_dly_lp", 6 },
        { "ec_slap2plate", 1 }, { "ec_dly2plate", 1 }, { "ec_plate_rt", 4 }, { "ec_plate_mod", 25 } });

    program("Plate Only", {
        { "ec_mix", 30 }, { "ec_slap_on", 0 }, { "ec_plate_rt", 1.6f }, { "ec_predelay", 20 } });

    program("Long Plate", {
        { "ec_mix", 35 }, { "ec_slap_on", 0 }, { "ec_plate_rt", 8 }, { "ec_predelay", 60 }, { "ec_plate_hp", 150 },
        { "ec_plate_lp", 6 }, { "ec_plate_mod", 30 } });
}

MPC_PLUGIN_ENTRY(Athanor)

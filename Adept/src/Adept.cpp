// Adept - EQ and master for the MPC, by Auxiox.
//
// SPDX-License-Identifier: MIT
//
// The master plugin of the Auxiox suite: last on the master, it cleans up, glues,
// polishes and sets the final level, in the order a mastering engineer works:
//
//   in * Input ─► FILTER ─► EQ ─► COMP ─► ENHANCE ─► LIMIT ─► * Output ─► out
//
//   FILTER   one-knob resonant filter                 AuxioxModules/dsp/filter.h     zero latency
//   EQ       seven bands: cuts, shelves, three bells  AuxioxModules/dsp/eq.h         zero latency
//   COMP     feedback-style VCA bus compressor        AuxioxModules/dsp/comp.h       zero latency
//   ENHANCE  five-band parallel harmonic enhancer     AuxioxModules/dsp/enhancer.h   zero latency
//   LIMIT    look-ahead peak limiter or clipper       AuxioxModules/dsp/limit.h      64 samples
//
// Clean-up first (FILTER, corrective EQ), so later stages react to the right signal; then glue (COMP), then
// harmonics and width (ENHANCE), and the limiter always last. Every module has a
// power switch (MAIN's chain blocks). At Init the EQ (flat) and LIMIT (-0.3 dB ceiling, no drive) are on:
// Adept is transparent until it is asked to do something, and the master never goes over.
//
// Output is a trim after the limiter and only turns down (-24..0 dB), so LIMIT's ceiling holds. Adept has no
// dry/wet Mix: COMP has its own (parallel compression), ENHANCE its own Dry, and a blend across an EQ or a
// limiter has no use on a master.
//
// Latency: 64 samples (1.45 ms at 44.1 kHz), LIMIT's look-ahead, also while LIMIT is off.
//
// Parameters: Adept's own permanent order: Output, Input, then each module's fields through its shared
// binding (AuxioxModules/params/<module>_params.h) in chain order, then the screen's displays. Anim (added
// 2026-11-28) stepped the sage's animation until 1.1.0; it stays, at its default 0. The last, Scene (1.1.0),
// is the frame every window's film strip shows (AuxioxModules/params/display_publisher.h, SceneClock): 0..7
// LOOP while audio plays, 8..15 HIT on a transient, 16..19 REST after 2 s of silence, driven by the input's
// level before Input, while METERS is on (the MPC does not play animated film strips by itself).

#include "mpc_plugin.h"
#include "../../AuxioxModules/dsp/amount.h"
#include "../../AuxioxModules/dsp/meters.h"
#include "../../AuxioxModules/params/filter_params.h"
#include "../../AuxioxModules/params/eq_params.h"
#include "../../AuxioxModules/params/comp_params.h"
#include "../../AuxioxModules/params/enhancer_params.h"
#include "../../AuxioxModules/params/limit_params.h"
#include "../../AuxioxModules/params/display_publisher.h"

#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

using namespace auxiox;

namespace {

enum Main { kOutput, kInput, kNumMain };
enum Module { mFilter, mEq, mComp, mEnh, mLimit, kNumModules };

constexpr int   kChunk        = 512;       // internal block (process() may get more)
constexpr float kLevelFloorDb = -60.0f;
constexpr int   kNumDisplay   = 8;         // In / Out Level and Hold, Comp GR, Limit GR, ENHANCE in / out
constexpr int   kNumSources   = 2;         // monitor tag sources, in chain order (kSourceName)
const char* const kSourceName[kNumSources] = { "Comp Fade Out", "Enhance Solo" };

} // namespace

class Adept : public mpc::Plugin
{
public:
    Adept() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        addParam(floatParam("output", "Output", -24.0f, 0.0f, 0.0f, "", 1));    // after the limiter: it only turns down
        addParam(floatParam("input",  "Input",  -24.0f, 24.0f, 0.0f, "", 1));

        // The modules, in chain order, through their shared bindings, with Adept's power defaults.
        declareModule(mFilter, [&] { declareWith(filterMap_, filter_params::param, filter_params::kOn, false); });
        declareModule(mEq,     [&] { declareWith(eqMap_, eq_params::param, eq_params::kOn, true); });
        declareModule(mComp,   [&] { declareWith(compMap_, comp_params::param, comp_params::kOn, false); });
        declareModule(mEnh,    [&] { declareWith(enhMap_, enhancer_params::param, enhancer_params::kOn, false); });
        declareModule(mLimit,  [&] { declareWith(limitMap_, limit_params::param, limit_params::kOn, true); });

        meters_   = addParam(boolParam("meters", "Meters", true));
        inLevel_  = addParam(displayParam("in_level",     "In Level",    kLevelFloorDb, 6.0f, kLevelFloorDb));
        inHold_   = addParam(displayParam("in_hold",      "In Hold",     kLevelFloorDb, 6.0f, kLevelFloorDb));
        outLevel_ = addParam(displayParam("out_level",    "Out Level",   kLevelFloorDb, 6.0f, kLevelFloorDb));
        outHold_  = addParam(displayParam("out_hold",     "Out Hold",    kLevelFloorDb, 6.0f, kLevelFloorDb));
        enhIn_    = addParam(displayParam("enh_in_lvl",   "Enh In Lvl",  kLevelFloorDb, 0.0f, kLevelFloorDb));
        enhOut_   = addParam(displayParam("enh_out_lvl",  "Enh Out Lvl", kLevelFloorDb, 0.0f, kLevelFloorDb));
        monitor_  = addParam(displayParam("monitor",      "Monitor",     0.0f, (float)(kNumSources * kNumSources), 0.0f));
        clear_    = addParam(boolParam("monitor_clear", "Monitor Off", false));   // momentary: fade and solos off
        anim_.param = addParam(displayParam("anim", "Anim", 0.0f, (float)(anim_.frames - 1), 0.0f));   // 1.0.1; not stepped since 1.1.0
        scene_.param = addParam(displayParam("scene", "Scene", 0.0f, 19.0f, 16.0f));   // 1.1.0, appended: the windows' frame (16 = asleep)

        markDisplays();
        pub_.slot(0, inLevel_, 0.5f, kLevelFloorDb);
        pub_.slot(1, inHold_, 0.5f, kLevelFloorDb);
        pub_.slot(2, outLevel_, 0.5f, kLevelFloorDb);
        pub_.slot(3, outHold_, 0.5f, kLevelFloorDb);
        pub_.slot(4, compMap_.index[comp_params::kGr], 0.2f, 0.0f);
        pub_.slot(5, limitMap_.index[limit_params::kGr], 0.2f, 0.0f);
        pub_.slot(6, enhIn_, 1.0f, kLevelFloorDb);
        pub_.slot(7, enhOut_, 1.0f, kLevelFloorDb);
        filterHz_.param = filterMap_.index[filter_params::kHz];
        monitorTag_.param = monitor_;

        addPrograms();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        sr_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        filter_.prepare(sr_);
        eq_.prepare(sr_);
        comp_.prepare(sr_);
        enh_.prepare(sr_, kChunk);
        limit_.prepare(sr_);
        inGain_.prepare(sr_);
        outGain_.prepare(sr_);
        pub_.prepare(sr_);
        scene_.prepare(sr_);
        clearWas_ = getBool(clear_);   // a state loaded before the first prepare is no press of the tag's clear
        force_ = true;
        pollParameters();
    }

    void reset() override
    {
        clearWas_ = getBool(clear_);   // nor is a program or state load
        force_ = true;
        pollParameters();
        filter_.reset(); eq_.reset(); comp_.reset(); enh_.reset(); limit_.reset();
        inGain_.snap(); outGain_.snap();
        resetDisplays();
        scene_.adopt(get(scene_.param));   // a load opens on its saved frame and is no onset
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
        // The scene clock listens to the input as it arrives (before Input; the IN meter is after it).
        const float scenePeak = metersOn_ ? SceneClock::peak(inL, inR, ctx.numFrames) : 0.0f;

        for (int done = 0; done < ctx.numFrames; )
        {
            const int n = ctx.numFrames - done < kChunk ? ctx.numFrames - done : kChunk;
            for (int i = 0; i < n; ++i)    // inputs may share memory with the outputs: copy first
            {
                L_[i] = inL[done + i];
                R_[i] = inR != nullptr ? inR[done + i] : L_[i];
            }
            inGain_.process(L_, R_, n);
            if (metersOn_) inPeak_ = peakOf(n, inPeak_);

            filter_.process(L_, R_, n);
            eq_.process(L_, R_, n);
            comp_.process(L_, R_, n);
            if (metersOn_) enhInPeak_ = peakOf(n, enhInPeak_);
            enh_.process(L_, R_, n);
            if (metersOn_) enhOutPeak_ = peakOf(n, enhOutPeak_);
            limit_.process(L_, R_, n);
            outGain_.process(L_, R_, n);

            for (int i = 0; i < n; ++i) outL[done + i] = L_[i];
            if (outR != nullptr) for (int i = 0; i < n; ++i) outR[done + i] = R_[i];
            if (metersOn_) outPeak_ = peakOf(n, outPeak_);
            done += n;
        }

        updateDisplays(ctx.numFrames);
        scene_.tick(*this, scenePeak, ctx.numFrames, metersOn_);   // the windows' frame; still with METERS off
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        if (index == kOutput || index == kInput) { out = text::signedDb(plain); return true; }
        if (index == monitor_) { out = monitor::tagText((int)std::lround(plain), kSourceName, kNumSources); return true; }
        if (index == clear_ || index == meters_ || index == anim_.param || index == scene_.param) return false;
        if (index == inLevel_ || index == inHold_ || index == outLevel_ || index == outHold_ || index == enhIn_
            || index == enhOut_)
        {
            out = plain <= kLevelFloorDb + 0.05f ? "-inf dB" : text::printf1("%.1f dB", plain);
            return true;
        }
        if (index == compMap_.index[comp_params::kThreshold])
        {   // critique 13: the knob's console scale had read as dB ("+6.9 dB" with 9 dB of gain reduction). Show the
            // threshold it sets, in dB, for the RATIO in use (COMPRESSOR IN is always In here). Display only.
            const int ratio = (int)std::lround(get(compMap_.index[comp_params::kRatio]));
            out = text::signedDb((float)comp_detail::thresholdDb(plain, ratio, true));
            return true;
        }
        int f;
        if ((f = filterMap_.field(index)) >= 0) return filter_params::format(f, plain, out);
        if ((f = eqMap_.field(index)) >= 0)     return eq_params::format(f, plain, out);
        if ((f = compMap_.field(index)) >= 0)   return comp_params::format(f, plain, out);
        if ((f = enhMap_.field(index)) >= 0)    return enhancer_params::format(f, plain, out);
        if ((f = limitMap_.field(index)) >= 0)  return limit_params::format(f, plain, out);
        return false;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name           = "Adept";
        info.vendor         = "Auxiox";   // must match plugin.json "manufacturer"
        info.uniqueId       = MPC_FOURCC('A', 't', 'D', 'h');   // must match plugin.json "uid"
        info.version        = 1401;       // 1.4.1.0: critique 15 (screens: chosen keys toned and placed alike, pairs touch only, knob windows keep their level at rest); 1.4.0.0: critique 14 (screens: every page's Q-Links, its output on the bottom-right, chosen segments filled, knob windows); 1.3.0.0: knob windows (screens: a window follows a knob on its page); 1.2.1.0: device check of the boxes pass (screens: one face per key row, units keep their case, titles, the graph's plate); 1.2.0.0: the boxes pass (screens: 8-bit frames, keys, LED meters, pixel type); 1.1.0.0: the 8-bit pass (Scene clock, screens); 1.0.8.0: critique 13 (screens; Adept: COMP THRESHOLD in dB); 1.0.7.0: critique 12 (screens); 1.0.6.0: critique 11 (screens); 1.0.5.0: critique 10 (screens); 1.0.4.0: critique 9 (screens); 1.0.3.0: critique 8 (COMPRESSOR IN always In, LIMIT page); 1.0.2.0: living windows; 1.0.1.0: Anim
        info.isInstrument   = false;
        info.numInputs      = 2;
        info.numOutputs     = 2;
        info.latencySamples = Limiter::kLatency;   // 64 samples, constant (LIMIT off is a plain delay)
        info.tailSamples    = 44100;      // the compressor's and limiter's release, the filters' ring
        return info;
    }

    template <class Fn>
    void declareModule(int m, Fn declare)
    {
        const int first = numParams();
        declare();
        moduleFirst_[m] = first;
        moduleEnd_[m] = numParams();
    }

    template <class Map, class ParamFn>
    void declareWith(Map& m, ParamFn param, int onField, bool on)
    {
        for (int f = 0; f < Map::kNumFields; ++f)
        {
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
        mark(filterMap_.index[filter_params::kHz]);
        mark(compMap_.index[comp_params::kGr]);
        mark(limitMap_.index[limit_params::kGr]);
        for (int i : { inLevel_, inHold_, outLevel_, outHold_, enhIn_, enhOut_, monitor_, anim_.param, scene_.param }) mark(i);
        if (numParams() > kMaxParams) mpc::log("Adept: too many parameters for kMaxParams");
    }

    // Reads the parameter atomics; a module is updated only when one of its own parameters moved.
    void pollParameters()
    {
        // The header tag's clear (momentary): on its rising edge AUTO FADE and every band solo go off, and the
        // clear itself goes back to Off, so it is never saved pressed.
        const bool clear = getBool(clear_);
        if (clear && !clearWas_)
        {
            comp_params::clearMonitor(*this, compMap_);
            enhancer_params::clearMonitor(*this, enhMap_);
            monitor::switchOff(*this, clear_);
        }
        clearWas_ = clear;
        bool dirty[kNumModules] = {};
        bool mainDirty = force_;
        for (int i = 0; i < numParams() && i < kMaxParams; ++i)
        {
            if (display_[i]) continue;
            const float v = getNormalised(i);
            if (v == lastNorm_[i] && !force_) continue;
            lastNorm_[i] = v;
            if (owner_[i] >= 0) dirty[owner_[i]] = true;
            else mainDirty = true;
        }
        if (force_) for (bool& d : dirty) d = true;
        force_ = false;

        if (dirty[mFilter]) filter_.setSettings(filter_params::settings(*this, filterMap_));
        if (dirty[mEq])     eq_.setSettings(eq_params::settings(*this, eqMap_));
        if (dirty[mComp])        // COMPRESSOR IN is off the screen since 1.0.3 and always In (critique 8: a second gate inside COMP)
        {
            CompSettings cs = comp_params::settings(*this, compMap_);
            cs.compIn = true;
            comp_.setSettings(cs);
        }
        if (dirty[mEnh])    enh_.setSettings(enhancer_params::settings(*this, enhMap_));
        if (dirty[mLimit])  limit_.setSettings(limit_params::settings(*this, limitMap_));
        if (dirty[mComp] || dirty[mEnh])
        {
            const bool src[kNumSources] = { (comp_params::monitorFlags(*this, compMap_) & monitor::kStop) != 0,
                                            (enhancer_params::monitorFlags(*this, enhMap_) & monitor::kSolo) != 0 };
            monitorCode_ = monitor::tagCode(src, kNumSources);
        }
        if (mainDirty)
        {
            inGain_.setDb(get(kInput));
            outGain_.setDb(get(kOutput));
            const bool meters = getBool(meters_);
            if (meters != metersOn_) { metersOn_ = meters; resetDisplays(); }
        }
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

    // Gain reduction for a meter: display ballistics (per update: attack 0.001, release 0.895), as Punchline
    // shows COMP's.
    static float grBallistics(float shown, float gmin, float range)
    {
        float gr = gmin < 1.0f ? -20.0f * std::log10(gmin > 1e-6f ? gmin : 1e-6f) : 0.0f;
        gr = gr > range ? range : gr;
        const float v = gr + (shown - gr) * (gr > shown ? 0.001f : 0.895f);
        return v < 0.01f ? 0.0f : v;
    }

    void updateDisplays(int numFrames)
    {
        const float compMin = comp_.takeGrMin(), limitMin = limit_.takeGainMin();   // always taken: never stale
        if (metersOn_)
        {
            const float sec = (float)(numFrames / sr_);
            inMeter_.push(linToDb(inPeak_, kLevelFloorDb), sec);
            outMeter_.push(linToDb(outPeak_, kLevelFloorDb), sec);
            const bool enhOn = getBool(enhMap_.index[enhancer_params::kOn]);
            enhInMeter_.push(enhOn ? linToDb(enhInPeak_, kLevelFloorDb) : kLevelFloorDb, sec);
            enhOutMeter_.push(enhOn ? linToDb(enhOutPeak_, kLevelFloorDb) : kLevelFloorDb, sec);
            inPeak_ = outPeak_ = enhInPeak_ = enhOutPeak_ = 0.0f;
            compMinAcc_ = compMin < compMinAcc_ ? compMin : compMinAcc_;
            limitMinAcc_ = limitMin < limitMinAcc_ ? limitMin : limitMinAcc_;
        }
        if (!pub_.due(numFrames)) return;
        // Read-outs: shown also when the meters are off.
        const float hz = (float)filter_.cutoffHz();
        filterHz_.publish(*this, hz, 0.0005f * hz);
        monitorTag_.publish(*this, (float)monitorCode_, 0.5f);
        compGr_ = grBallistics(compGr_, compMinAcc_, comp_params::kGrRange);
        limitGr_ = grBallistics(limitGr_, limitMinAcc_, limit_params::kGrRange);
        compMinAcc_ = limitMinAcc_ = 1.0f;
        const float v[kNumDisplay] = { inMeter_.level(), inMeter_.hold(), outMeter_.level(), outMeter_.hold(),
                                       compGr_, limitGr_, enhInMeter_.level(), enhOutMeter_.level() };
        pub_.publish(*this, v, metersOn_);
    }

    void resetDisplays()
    {
        inMeter_.reset(); outMeter_.reset(); enhInMeter_.reset(); enhOutMeter_.reset();
        inPeak_ = outPeak_ = enhInPeak_ = enhOutPeak_ = 0.0f;
        compGr_ = limitGr_ = 0.0f;
        compMinAcc_ = limitMinAcc_ = 1.0f;
        pub_.reset();
        filterHz_.reset();
        monitorTag_.reset();
    }

    // ---- Built-in programs ----------------------------------------------------------------------------
    // Every program starts from the defaults and changes only what it names (by parameter id).
    void program(const char* name, std::initializer_list<std::pair<const char*, float>> changes)
    {
        std::vector<float> v((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
        for (const auto& c : changes)
        {
            int idx = -1;
            for (int i = 0; i < numParams(); ++i) if (param(i).id == c.first) { idx = i; break; }
            if (idx < 0) { mpc::log("Adept: unknown parameter id in a program"); continue; }
            v[(size_t)idx] = c.second;
        }
        addProgram(name, std::move(v));
    }

    void addPrograms();

    static constexpr int kMaxParams = 96;

    double sr_ = 44100.0;

    OneKnobFilter filter_;
    Eq            eq_;
    Compressor    comp_;
    Enhancer      enh_;
    Limiter       limit_;

    filter_params::Map   filterMap_;
    eq_params::Map       eqMap_;
    comp_params::Map     compMap_;
    enhancer_params::Map enhMap_;
    limit_params::Map    limitMap_;

    SmoothGain inGain_, outGain_;

    int  moduleFirst_[kNumModules] = {}, moduleEnd_[kNumModules] = {};
    int  owner_[kMaxParams] = {};
    bool display_[kMaxParams] = {};
    float lastNorm_[kMaxParams] = {};
    bool force_ = true, clearWas_ = false, metersOn_ = true;
    int  monitorCode_ = 0;

    int meters_ = -1, inLevel_ = -1, inHold_ = -1, outLevel_ = -1, outHold_ = -1, enhIn_ = -1, enhOut_ = -1;
    int monitor_ = -1, clear_ = -1;
    float inPeak_ = 0.0f, outPeak_ = 0.0f, enhInPeak_ = 0.0f, enhOutPeak_ = 0.0f;
    float compGr_ = 0.0f, limitGr_ = 0.0f, compMinAcc_ = 1.0f, limitMinAcc_ = 1.0f;
    PeakMeter inMeter_     { kLevelFloorDb, 20.0f, 20.0f, 1.5f };
    PeakMeter outMeter_    { kLevelFloorDb, 20.0f, 20.0f, 1.5f };
    PeakMeter enhInMeter_  { kLevelFloorDb, 24.0f, 24.0f, 0.0f };
    PeakMeter enhOutMeter_ { kLevelFloorDb, 24.0f, 24.0f, 0.0f };
    DisplayPublisher<kNumDisplay> pub_;
    ReadOut filterHz_, monitorTag_;
    FrameClock anim_;     // only its parameter (Anim, 1.0.1): no longer stepped
    SceneClock scene_;    // Scene (1.1.0)

    float L_[kChunk] = {}, R_[kChunk] = {};
};

// ---- Built-in programs --------------------------------------------------------------------------------
// Choice values are the choice's index; switches are 0 / 1. Comp Ratio: 0 2:1, 1 4:1, 2 10:1. Comp Attack:
// 0.1, 0.3, 1, 3, 10, 30 ms. Comp Release: 0.1, 0.3, 0.6, 1.2 s, 4 Auto. Slopes: 0 12, 1 24, 2 48 dB.
inline void Adept::addPrograms()
{
    // 0: what you get when Adept is inserted: a flat EQ and the limiter at -0.3 dB, transparent until pushed.
    program("Init", {});

    // Everything off: the signal passes untouched (delayed by the 64-sample latency).
    program("Clean Slate", { { "eq_on", 0 }, { "limit_on", 0 } });

    // Bus glue: 2:1, slow attack, auto release, the sidechain high-passed so the low end does not pump.
    program("Master Glue", {
        { "comp_on", 1 }, { "cp_threshold", 6 }, { "cp_ratio", 0 }, { "cp_attack", 5 }, { "cp_release", 4 },
        { "cp_makeup", 2 }, { "cp_sc_hpf", 90 }, { "lim_drive", 2 } });

    program("Loud And Clear", {
        { "eq_lc_hz", 25 }, { "eq_ls_db", 1 }, { "eq_hs_db", 1.5f }, { "comp_on", 1 }, { "cp_threshold", 3 },
        { "cp_attack", 4 }, { "cp_release", 4 }, { "cp_makeup", 3 }, { "cp_sc_hpf", 90 }, { "enh_on", 1 },
        { "en_gain_e", 10 }, { "lim_drive", 6 }, { "lim_release", 60 } });

    program("Warm Tilt", {
        { "eq_lc_hz", 25 }, { "eq_ls_db", 2.5f }, { "eq_ls_hz", 120 }, { "eq_hs_db", -2 }, { "eq_hs_hz", 9000 } });

    program("Bright Air", {
        { "eq_lm_db", -1.5f }, { "eq_lm_hz", 300 }, { "eq_hs_db", 3 }, { "eq_hs_hz", 12000 }, { "enh_on", 1 },
        { "en_gain_d", 8 }, { "en_gain_e", 14 }, { "lim_drive", 1 } });

    // Corrective: rumble and ultrasonics out, a little mud taken away.
    program("Clean Up", {
        { "eq_lc_hz", 30 }, { "eq_lc_slope", 2 }, { "eq_lm_db", -2.5f }, { "eq_lm_hz", 250 }, { "eq_lm_q", 1.4f },
        { "eq_hc_hz", 18000 } });

    program("Filter Sweep", { { "filter_on", 1 }, { "flt_knob", 6.5f }, { "flt_res", 2 } });
}

MPC_PLUGIN_ENTRY(Adept)

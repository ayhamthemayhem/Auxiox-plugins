// Azoth - drum punch and character for the MPC, by Auxiox.
//
// SPDX-License-Identifier: MIT
//
// The drum plugin of the Auxiox suite: it shapes each hit before anything else
// reacts to it, then adds harmonics and the old MPCs' output colour. Modules, in signal order:
//
//   in * Input ─┬─► SHAPER ─► HARMONICS ─► OUTS ─► wet ─┐
//               │                                       ├─► Mix ─► * Output ─► out
//               └─► dry, delayed 95 samples to match ───┘
//
//   SHAPER     transient shaper             AuxioxModules/dsp/transient_shaper.h   zero latency
//   HARMONICS  bass harmonics, exciter,     AuxioxModules/dsp/densify.h            64 samples (look-ahead)
//              mid comp, high shelf, clip
//   OUTS       MPC2000 / MPC3000 colour     AuxioxModules/dsp/output_colour.h      31 samples (linear-phase FIR)
//
// The SHAPER comes first: its attack boost raises the peaks that later stages react to. The HARMONICS'
// clip or limit stage is the drum chain's peak catcher, and OUTS is last, as the machine's own output
//. Each module has a power switch (MAIN's chain blocks: "Shaper",
// "Harmonics", "Outs"); off crossfades over 30 ms to its bypass. A module's bypass keeps its latency (a
// plain delay), so Azoth always reports 95 samples (2.2 ms at 44.1 kHz) and switching never shifts the
// timing. Mix crossfades the whole chain against the dry signal delayed by the same 95 samples, so a
// parallel setting has no comb filtering. While the detector is heard (LISTEN), Mix is held at 100 %.
//
// Parameters: Azoth's own permanent order (Output first: the host nudges parameter 0 on load, harmless).
// The SHAPER's own Output is "Shaper Trim" here: the shaper's level into its own ceiling. The live
// displays (levels, the shaper's gain, the hit light, the HARMONICS activity) are read-only parameters
// the plugin writes; "Meters" switches them off (they cost the MPC some screen-thread CPU). Anim (added in
// 1.0.1) stepped the alchemist's animation until 1.1.0; it stays, at its default 0. The last, Scene (1.1.0),
// is the frame every window's film strip shows (AuxioxModules/params/display_publisher.h, SceneClock): 0..7
// LOOP while audio plays, 8..15 HIT on a transient, 16..19 REST after 2 s of silence, driven by the input's
// level before Input, while METERS is on (the MPC does not play animated film strips by itself).

#include "mpc_plugin.h"
#include "../../AuxioxModules/dsp/transient_shaper.h"
#include "../../AuxioxModules/dsp/densify.h"
#include "../../AuxioxModules/dsp/output_colour.h"
#include "../../AuxioxModules/dsp/meters.h"
#include "../../AuxioxModules/params/module_params.h"
#include "../../AuxioxModules/params/display_publisher.h"

#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

using namespace auxiox;

namespace {

// ---------------------------------------------------------------------------------------------------
// Parameters. The order is PERMANENT once anyone has a project using the plugin: append new parameters
// at the end, never reorder or rename ids. The MPC Sample Knob FX mapping in plugin.json uses these
// indices (4 Attack, 8 Sustain, 1 Mix; SHIFT: 5 Att Sens, 6 Att Duration, 10 Sus Duration).
// ---------------------------------------------------------------------------------------------------
enum ParamIndex
{
    kOutput = 0,    // dB, -24..+24: the master level, last in the chain. Parameter 0: harmless.
    kMix,           // %, 0..100: the whole chain against the (delayed) dry signal
    kInput,         // dB, -24..+24: into the chain (and the dry path)
    // SHAPER (the transient shaper's controls)
    kShaperOn,      // SHAPER power
    kAttack,        // %, -100..+100: boosts (+) or cuts (-) the transient
    kAttSens,       // 0..100: attack detector offset in -dB
    kAttDur,        // ms, 0.5..500
    kAttShape,      // Sharp / Medium / Round
    kSustain,       // %, -100..+100: boosts (+) or cuts (-) the body / tail
    kSusSens,       // 0..100: sustain detector offset in -dB
    kSusDur,        // ms, 30..1000
    kSusShape,      // Linear / Curved / Soft
    kShaperTrim,    // dB, -24..+24: the shaper's Output, its level into its ceiling
    kGuard,         // Ceil Mode: Off / Clip / Limit
    kCeiling,       // dB, -24..0
    kRatioExp,      // 0..4: ratio exponent
    kDetHpf,        // Hz, detector high-pass; 20 Hz = Off
    kDetLpf,        // Hz, detector low-pass; 20 kHz = Off
    kListen,        // play the detector signal instead of the output (a monitor: the header tag shows it)
    // HARMONICS (the DENSIFY module; grouped by section, in page order)
    kHarmOn,        // HARMONICS power
    kDnInput,       // dB, -24..+24
    kDnLowOn,       // section switches (In / Out)
    kDnLow,         // 0..20: bass harmonics level (and low makeup)
    kDnLowNote,     // 14 notes, 37..78 Hz: bass-harmonics crossover
    kDnBodyOn,
    kDnBody,        // 0..20: mid band compression, body trim
    kDnMagicOn,
    kDnMagic,       // 0..100: exciter amount
    kDnFocus,       // 0..100: presence band gain
    kDnPunch,       // 0..10: exciter attack (transients pass less saturated)
    kDnStImage,     // 0..20: exciter width on 500 Hz..9.3 kHz
    kDnHighOn,
    kDnHigh,        // 0..10: 8 kHz shelf and high band gain
    kDnPusher,      // dB, 0..24: drive into the clip / limit stage
    kDnMode,        // Clip / Limit
    kDnOutput,      // dB, -24..0
    // OUTS
    kOutsOn,        // OUTS power
    kOutsModel,     // MPC2000 / MPC3000
    kOutsAir,       // %, 0..100 in steps of 5: MPC2000 top-end "air" weight (nominal 50, the default)
    // Screen
    kMeters,        // user switch: the live displays on / off
    // Live displays, written by the plugin (read-only, not automatable)
    kGainMeter,     // dB, -40..+40: the SHAPER's gain now
    kGainHold,      // dB: the largest recent SHAPER boost or cut (held 1 s)
    kHit,           // 0..1: transient flash
    kInLevel,       // dB, -60..+6: chain input peak (after Input; falls 20 dB/s)
    kInHold,        // dB: its peak hold (1.5 s, then falls)
    kOutLevel,      // dB: output peak
    kOutHold,       // dB: its peak hold
    kDnHarmMeter,   // dB, -60..0: level of the bass harmonics HARMONICS adds
    kDnExciteMeter, // dB, -60..0: level of the exciter's added signal
    kDnBodyGr,      // dB, 0..6: mid comp gain reduction
    kDnOutGr,       // dB, 0..24: clip / limit stage gain reduction
    kMonitor,       // the header tag's code (module_params.h monitor::tagCode over kSourceName)
    kClearMonitor,  // momentary: the tag's clear (LISTEN off)
    kAnim,          // 0..15, read-only: the character's animation frame (1.0.1); stays at 0 since 1.1.0
    kScene,         // 0..19, read-only: the windows' frame, SceneClock (1.1.0, appended; 16 = asleep)
    kNumParams
};

constexpr int    kChainLatency = Densify::kLatency + OutputColour::kLatency;   // SHAPER adds none
constexpr int    kChunk        = 512;     // internal block (process() may get more)
constexpr double kPowerFadeMs  = 30.0;    // SHAPER power crossfade
constexpr double kRampMs       = 20.0;    // Input, Mix and Output changes
constexpr double kMeterRelMs   = 250.0;   // gain meter release towards the current gain
constexpr float  kMeterRangeDb = 40.0f;   // +-40 dB = gain 0.01 .. 100
constexpr int    kHitBlock     = 64;      // samples per hit-detector step
constexpr float  kLevelFloorDb = -60.0f;
constexpr int    kNumDisplay   = 11;
constexpr int    kNumSources   = 1;       // monitor tag sources, in chain order
const char* const kSourceName[kNumSources] = { "Shaper Listen" };

constexpr bool isDisplayParam(int i) { return (i >= kGainMeter && i <= kMonitor) || i == kAnim || i == kScene; }

inline float dbToLin(float db) { return (float)std::pow(10.0, (double)db / 20.0); }

// A gain that moves to its target in a straight line over a set time and then sits exactly on it,
// so 0 dB and 100 % stay bit-exact.
struct Ramp
{
    float cur = 1.0f, target = 1.0f, step = 0.0f;
    int left = 0;
    void snap(float t) { cur = target = t; step = 0.0f; left = 0; }
    void set(float t, int samples)
    {
        if (t == target) return;
        target = t;
        left = samples > 0 ? samples : 1;
        step = (target - cur) / (float)left;
    }
    bool still() const { return left == 0; }
    float next()
    {
        if (left > 0) { cur += step; if (--left == 0) cur = target; }
        return cur;
    }
};

} // namespace

class Azoth : public mpc::Plugin
{
public:
    Azoth() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        addParam(floatParam ("output",      "Output",      -24.0f,    24.0f,     0.0f, "", 1));
        addParam(floatParam ("mix",         "Mix",           0.0f,   100.0f,   100.0f, "", 0));
        addParam(floatParam ("input",       "Input",       -24.0f,    24.0f,     0.0f, "", 1));
        // SHAPER
        addParam(boolParam  ("shaper_on",   "Shaper", true));
        addParam(floatParam ("attack",      "Attack",     -100.0f,   100.0f,     0.0f, "", 0));
        addParam(floatParam ("att_sens",    "Att Sens",      0.0f,   100.0f,    60.0f, "", 1));
        addParam(logParam   ("att_len",     "Att Duration",  0.5f,   500.0f,     8.0f, "", 1));
        addParam(choiceParam("shape",       "Att Shape", { "Sharp", "Medium", "Round" }, kMedium));
        addParam(floatParam ("sustain",     "Sustain",    -100.0f,   100.0f,     0.0f, "", 0));
        addParam(floatParam ("sus_sens",    "Sus Sens",      0.0f,   100.0f,    80.0f, "", 1));
        addParam(logParam   ("sus_len",     "Sus Duration", 30.0f,  1000.0f,   200.0f, "", 0));
        addParam(choiceParam("sus_shape",   "Sus Shape", { "Linear", "Curved", "Soft" }, kLinear));
        addParam(floatParam ("sh_trim",     "Shaper Trim", -24.0f,    24.0f,     0.0f, "", 1));
        addParam(choiceParam("clipper",     "Ceil Mode", { "Off", "Clip", "Limit" }, kGuardOff));
        addParam(floatParam ("ceiling",     "Ceiling",     -24.0f,     0.0f,    -0.1f, "", 1));
        addParam(floatParam ("ratio_exp",   "Ratio Exp",     0.0f,     4.0f,     1.0f, "", 2));
        addParam(logParam   ("det_lc",      "Det HPF",  kHpfOffHz,  1000.0f,    60.0f, "", 0));
        addParam(logParam   ("det_hc",      "Det LPF",    1000.0f, kLpfOffHz, 16000.0f, "", 0));
        addParam(boolParam  ("listen",      "Det Listen", false));
        // HARMONICS
        addParam(boolParam  ("densify_on",  "Harmonics", false));
        addParam(floatParam ("dn_input",    "Harm Input",  -24.0f,    24.0f,     0.0f, "", 1));
        addParam(boolParam  ("dn_low_on",   "Bass In", true));
        addParam(floatParam ("dn_low",      "Bass Amount",   0.0f,    20.0f,     0.0f, "", 1));
        addParam(choiceParam("dn_low_note", "Bass Freq", { "D1 37 Hz", "D#1 39 Hz", "E1 41 Hz", "F1 44 Hz", "F#1 46 Hz",
                             "G1 49 Hz", "G#1 52 Hz", "A1 55 Hz", "A#1 58 Hz", "B1 62 Hz", "C2 65 Hz", "C#2 69 Hz",
                             "D2 73 Hz", "D#2 78 Hz" }, 0));
        addParam(boolParam  ("dn_body_on",  "Mid In", true));
        addParam(floatParam ("dn_body",     "Mid Comp",      0.0f,    20.0f,     0.0f, "", 1));
        addParam(boolParam  ("dn_magic_on", "Exciter In", true));
        addParam(floatParam ("dn_magic",    "Exciter",       0.0f,   100.0f,     0.0f, "", 1));
        addParam(floatParam ("dn_focus",    "Presence",      0.0f,   100.0f,     0.0f, "", 1));
        addParam(floatParam ("dn_punch",    "Exc Attack",    0.0f,    10.0f,     0.0f, "", 1));
        addParam(floatParam ("dn_st_image", "Exc Width",     0.0f,    20.0f,     0.0f, "", 1));
        addParam(boolParam  ("dn_high_on",  "High In", true));
        addParam(floatParam ("dn_high",     "High Shelf",    0.0f,    10.0f,     0.0f, "", 1));
        addParam(floatParam ("dn_pusher",   "Clip Drive",    0.0f,    24.0f,     0.0f, "", 1));
        addParam(choiceParam("dn_mode",     "Clip Mode", { "Clip", "Limit" }, 0));
        addParam(floatParam ("dn_output",   "Harm Output", -24.0f,     0.0f,     0.0f, "", 1));
        // OUTS
        addParam(boolParam  ("outs_on",     "Outs", false));
        addParam(choiceParam("outs_model",  "Outs Model", { "MPC2000", "MPC3000" }, kMpc2000));
        addParam(floatParam ("outs_air",    "Outs Air",      0.0f,   100.0f,    50.0f, "", 0));
        // Screen
        addParam(boolParam  ("meters",      "Meters", true));
        addParam(displayParam("gain_meter",      "Gain Meter", -kMeterRangeDb, kMeterRangeDb, 0.0f));
        addParam(displayParam("gain_hold",       "Gain Hold",  -kMeterRangeDb, kMeterRangeDb, 0.0f));
        addParam(displayParam("hit",             "Hit",         0.0f, 1.0f, 0.0f));
        addParam(displayParam("in_level",        "In Level",    kLevelFloorDb, 6.0f, kLevelFloorDb));
        addParam(displayParam("in_hold",         "In Hold",     kLevelFloorDb, 6.0f, kLevelFloorDb));
        addParam(displayParam("out_level",       "Out Level",   kLevelFloorDb, 6.0f, kLevelFloorDb));
        addParam(displayParam("out_hold",        "Out Hold",    kLevelFloorDb, 6.0f, kLevelFloorDb));
        addParam(displayParam("dn_harm_meter",   "Bass Level",  kLevelFloorDb, 0.0f, kLevelFloorDb));
        addParam(displayParam("dn_excite_meter", "Exc Level",   kLevelFloorDb, 0.0f, kLevelFloorDb));
        addParam(displayParam("dn_body_gr",      "Mid GR",      0.0f, 6.0f, 0.0f));     // the mid comp reduces at most 4 dB
        addParam(displayParam("dn_out_gr",       "Clip GR",     0.0f, 24.0f, 0.0f));
        addParam(displayParam("monitor",         "Monitor",     0.0f, (float)(kNumSources * kNumSources), 0.0f));
        addParam(boolParam  ("monitor_clear", "Monitor Off", false));
        anim_.param = addParam(displayParam("anim", "Anim", 0.0f, (float)(anim_.frames - 1), 0.0f));   // 1.0.1; not stepped since 1.1.0
        scene_.param = addParam(displayParam("scene", "Scene", 0.0f, 19.0f, 16.0f));   // 1.1.0, appended: the windows' frame (16 = asleep)
        if (numParams() != kNumParams || scene_.param != kScene) mpc::log("Azoth: parameter count mismatch");

        // The display publisher's slots: parameter, the step that is worth a redraw, its rest value.
        const int   param[kNumDisplay] = { kGainMeter, kHit, kGainHold, kInLevel, kOutLevel, kInHold, kOutHold,
                                           kDnHarmMeter, kDnExciteMeter, kDnBodyGr, kDnOutGr };
        const float step[kNumDisplay]  = { 0.2f, 0.07f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 1.0f, 1.0f, 0.25f, 0.25f };
        for (int k = 0; k < kNumDisplay; ++k)
        {
            const bool level = param[k] >= kInLevel && param[k] <= kDnExciteMeter;
            pub_.slot(k, param[k], step[k], level ? kLevelFloorDb : 0.0f);
        }
        monitorTag_.param = kMonitor;

        addPrograms();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        sr_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        powerStep_ = (float)(1.0 / (kPowerFadeMs * 0.001 * sr_));
        rampLen_ = (int)(kRampMs * 0.001 * sr_);
        shaper_.prepare(sr_);
        densify_.prepare(sr_);
        outs_.prepare(sr_);       // designs the FIRs for this rate
        pub_.prepare(sr_);
        scene_.prepare(sr_);
        clearWas_ = getBool(kClearMonitor);   // as in reset(): a state loaded before the first prepare is no press
        force_ = true;
        pollParameters();
    }

    void reset() override
    {
        clearWas_ = getBool(kClearMonitor);   // a program or state load is no press of the tag's clear
        force_ = true;
        pollParameters();
        shaper_.reset();
        densify_.reset();
        outs_.reset();
        for (int i = 0; i < kChainLatency; ++i) dryL_[i] = dryR_[i] = 0.0f;
        dryPos_ = 0;
        shaperMix_ = shaperOn_ ? 1.0f : 0.0f;
        inGain_.snap(inGain_.target);
        outGain_.snap(outGain_.target);
        mix_.snap(mix_.target);
        meterDb_ = 0.0f;
        resetDisplays();
        scene_.adopt(get(kScene));   // a load opens on its saved frame and is no onset
    }

    void process(mpc::ProcessContext& ctx) override
    {
        if (ctx.inputs == nullptr || ctx.numInputs < 1 || ctx.outputs == nullptr || ctx.numOutputs < 1) return;
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : nullptr;
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        if (inL == nullptr || outL == nullptr) return;
        const bool stereo = inR != nullptr;

        pollParameters();         // lock-free: atomics in, modules updated only on change
        // The scene clock listens to the input as it arrives (before Input; the IN meter is after it).
        const float scenePeak = metersOn_ ? SceneClock::peak(inL, inR, ctx.numFrames) : 0.0f;

        for (int done = 0; done < ctx.numFrames; )
        {
            const int n = ctx.numFrames - done < kChunk ? ctx.numFrames - done : kChunk;

            // Inputs may share memory with the outputs: copy first, with the Input trim.
            if (inGain_.still() && inGain_.cur == 1.0f)
                for (int i = 0; i < n; ++i) { wL_[i] = inL[done + i]; wR_[i] = stereo ? inR[done + i] : wL_[i]; }
            else
                for (int i = 0; i < n; ++i)
                {
                    const float g = inGain_.next();
                    wL_[i] = inL[done + i] * g;
                    wR_[i] = (stereo ? inR[done + i] : inL[done + i]) * g;
                }
            if (metersOn_) measureInput(n);

            // The dry path, delayed by the chain's latency (for Mix).
            for (int i = 0; i < n; ++i)
            {
                xL_[i] = dryL_[dryPos_];
                xR_[i] = dryR_[dryPos_];
                dryL_[dryPos_] = wL_[i];
                dryR_[dryPos_] = wR_[i];
                dryPos_ = dryPos_ + 1 == kChainLatency ? 0 : dryPos_ + 1;
            }

            // ---- SHAPER (zero latency) with its power crossfade ----
            const float target = shaperOn_ ? 1.0f : 0.0f;
            const bool  blend  = !(shaperMix_ == 1.0f && target == 1.0f);
            if (blend) for (int i = 0; i < n; ++i) { dL_[i] = wL_[i]; dR_[i] = wR_[i]; }
            shaper_.process(wL_, stereo ? wR_ : nullptr, n);
            if (!stereo) for (int i = 0; i < n; ++i) wR_[i] = wL_[i];
            if (blend)
            {
                float m = shaperMix_;
                for (int i = 0; i < n; ++i)
                {
                    m = m < target ? (m + powerStep_ < target ? m + powerStep_ : target)
                                   : (m - powerStep_ > target ? m - powerStep_ : target);
                    wL_[i] = dL_[i] + (wL_[i] - dL_[i]) * m;
                    wR_[i] = dR_[i] + (wR_[i] - dR_[i]) * m;
                }
                shaperMix_ = m;
            }
            updateMeter(n);

            // ---- HARMONICS (64 samples latency, also when off) ----
            densify_.process(wL_, wR_, n);

            // ---- OUTS (31 samples latency, also when off) ----
            outs_.process(wL_, wR_, n);

            // ---- Mix against the delayed dry signal, then Output ----
            if (!(mix_.still() && mix_.cur == 1.0f))
                for (int i = 0; i < n; ++i)
                {
                    const float m = mix_.next();
                    wL_[i] = xL_[i] + (wL_[i] - xL_[i]) * m;
                    wR_[i] = xR_[i] + (wR_[i] - xR_[i]) * m;
                }
            if (!(outGain_.still() && outGain_.cur == 1.0f))
                for (int i = 0; i < n; ++i)
                {
                    const float g = outGain_.next();
                    wL_[i] *= g;
                    wR_[i] *= g;
                }

            for (int i = 0; i < n; ++i) outL[done + i] = wL_[i];
            if (outR != nullptr) for (int i = 0; i < n; ++i) outR[done + i] = wR_[i];
            if (metersOn_)
                for (int i = 0; i < n; ++i)
                {
                    const float a = std::fabs(wL_[i]) > std::fabs(wR_[i]) ? std::fabs(wL_[i]) : std::fabs(wR_[i]);
                    if (a > outPeak_) outPeak_ = a;
                }
            done += n;
        }

        updateDisplays(ctx.numFrames);
        scene_.tick(*this, scenePeak, ctx.numFrames, metersOn_);   // the windows' frame; still with METERS off
    }

    // Value text with its unit (the parameters have no separate unit label), so the touch screen and
    // the MPC Sample's knob display read "+40 %", "8.0 ms", "-0.1 dB".
    bool formatValue(int index, float plain, std::string& out) override
    {
        switch (index)
        {
            case kMonitor:
                out = monitor::tagText((int)std::lround(plain), kSourceName, kNumSources);
                return true;
            case kOutput: case kInput: case kShaperTrim: case kGainMeter: case kGainHold: case kDnInput:
            case kDnPusher: case kDnOutput:
                out = text::signedDb(plain);
                return true;
            case kMix: case kAttSens: case kSusSens: case kDnMagic: case kDnFocus:
                out = text::percent(plain);
                return true;
            case kCeiling:
                out = plain > -0.05f ? "0.0 dB" : text::printf1("%.1f dB", plain);
                return true;
            case kAttack: case kSustain:
            {
                const long v = std::lround(plain);
                out = v == 0 ? "0 %" : text::printf1("%+.0f %%", (double)v);
                return true;
            }
            case kAttDur: case kSusDur:
                out = text::ms(plain);
                return true;
            case kDetHpf:
                out = hpfOff(plain) ? "Off" : text::printf1("%.0f Hz", plain);
                return true;
            case kDetLpf:
                out = lpfOff(plain) ? "Off" : text::printf1("%.1f kHz", plain * 0.001);
                return true;
            case kRatioExp:
                out = text::printf1("%.2f", plain);
                return true;
            case kDnLow: case kDnBody: case kDnStImage:   // 0..20 laws, shown as a share of the range
                out = text::percent(5.0f * plain);
                return true;
            case kDnPunch:   // the exciter's attack: 0..10 -> 0..5 ms (densify.h kLawPunchMs)
                out = text::printf1("%.1f ms", 0.5 * plain);
                return true;
            case kDnHigh:    // the 8 kHz shelf: 0..10 -> 0..+2.58 dB (densify.h kLawHighShelf)
                out = plain < 0.02f ? "0.0 dB" : text::printf1("+%.1f dB", 0.258 * plain);
                return true;
            case kDnLowOn: case kDnBodyOn: case kDnMagicOn: case kDnHighOn:
                out = plain >= 0.5f ? "In" : "Out";
                return true;
            case kOutsAir:   // moves in steps of 5 %
                out = text::printf1("%.0f %%", 5.0 * std::lround(plain / 5.0f));
                return true;
            case kInLevel: case kInHold: case kOutLevel: case kOutHold: case kDnHarmMeter: case kDnExciteMeter:
                out = plain <= kLevelFloorDb + 0.05f ? "-inf dB" : text::printf1("%.1f dB", plain);
                return true;
            case kHit:
                out = text::printf1("%.0f %%", plain * 100.0);
                return true;
            case kDnBodyGr: case kDnOutGr:   // gain reduction, shown as a cut
                out = plain < 0.05f ? "0.0 dB" : text::printf1("-%.1f dB", plain);
                return true;
            default:
                return false;
        }
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name           = "Azoth";
        info.vendor         = "Auxiox";   // must match plugin.json "manufacturer"
        info.uniqueId       = MPC_FOURCC('A', 'T', 'N', 'f');   // must match plugin.json "uid"
        info.version        = 1401;       // 1.4.1.0: critique 15 (screens: chosen keys toned and placed alike, pairs touch only, knob windows keep their level at rest); 1.4.0.0: critique 14 (screens: every page's Q-Links, its output on the bottom-right, chosen segments filled, knob windows); 1.3.1.0: the knob window's one-step conditions as IndexedEnabling (device check); 1.3.0.0: knob windows (screens: a window follows a knob on its page); 1.2.1.0: device check of the boxes pass (screens: one face per key row, units keep their case, titles, the graph's plate); 1.2.0.0: the boxes pass (screens: 8-bit frames, keys, LED meters, pixel type); 1.1.0.0: the 8-bit pass (Scene clock, screens); 1.0.9.0: device check after critique 13 (far props: reeds, grindstone); 1.0.8.0: critique 13 (screens; Adept: COMP THRESHOLD in dB); 1.0.7.0: critique 12 (screens); 1.0.6.0: critique 11 (screens); 1.0.5.0: critique 10 (screens); 1.0.4.0: critique 9 (screens); 1.0.3.0: critique 8 (screens); 1.0.2.0: living windows; 1.0.1.0: Anim
        info.isInstrument   = false;
        info.numInputs      = 2;
        info.numOutputs     = 2;
        info.latencySamples = kChainLatency;   // 95 samples: HARMONICS look-ahead + OUTS FIR, constant (also when off)
        info.tailSamples    = 44100 / 4;       // OUTS rings about 0.2 s; nothing else has a tail
        return info;
    }

    // Reads the parameter atomics; when any of them moved, updates the modules.
    void pollParameters()
    {
        // The header tag's clear (momentary): on its rising edge LISTEN goes off, and the clear itself
        // goes back to Off, so it is never saved pressed.
        const bool clear = getBool(kClearMonitor);
        if (clear && !clearWas_)
        {
            monitor::switchOff(*this, kListen);
            monitor::switchOff(*this, kClearMonitor);
        }
        clearWas_ = clear;
        bool changed = force_;
        for (int i = 0; i < kNumParams; ++i)
        {
            if (isDisplayParam(i)) continue;   // written by the plugin itself
            const float v = getNormalised(i);
            if (v != lastNorm_[i]) { lastNorm_[i] = v; changed = true; }
        }
        if (!changed) return;
        force_ = false;

        ShaperSettings s;
        s.output   = get(kShaperTrim);
        s.attack   = (int)std::lround(get(kAttack));    // steps of 1 %
        s.attSens  = get(kAttSens);
        s.attDur   = get(kAttDur);
        s.attShape = getInt(kAttShape);
        s.sustain  = (int)std::lround(get(kSustain));
        s.susSens  = get(kSusSens);
        s.susDur   = get(kSusDur);
        s.susShape = getInt(kSusShape);
        s.mix      = 100.0f;                            // the chain's Mix does this job
        s.guard    = getInt(kGuard);
        s.ceiling  = get(kCeiling);
        s.listen   = getBool(kListen);
        s.detHpf   = get(kDetHpf);
        s.detLpf   = get(kDetLpf);
        s.ratioExp = get(kRatioExp);
        shaper_.setSettings(s);
        shaperOn_ = getBool(kShaperOn);

        DensifySettings d;
        d.lowNote = getInt(kDnLowNote);
        d.low     = get(kDnLow);
        d.body    = get(kDnBody);
        d.magic   = get(kDnMagic);
        d.focus   = get(kDnFocus);
        d.punch   = get(kDnPunch);
        d.high    = get(kDnHigh);
        d.stImage = get(kDnStImage);
        d.input   = get(kDnInput);
        d.pusher  = get(kDnPusher);
        d.output  = get(kDnOutput);
        d.mode    = getInt(kDnMode);
        d.lowOn   = getBool(kDnLowOn);
        d.bodyOn  = getBool(kDnBodyOn);
        d.magicOn = getBool(kDnMagicOn);
        d.highOn  = getBool(kDnHighOn);
        d.enabled = getBool(kHarmOn);
        densify_.setSettings(d);

        outs_.setTarget(getBool(kOutsOn), getInt(kOutsModel), get(kOutsAir));

        listening_ = shaperOn_ && getBool(kListen);
        inGain_.set(dbToLin(get(kInput)), rampLen_);
        outGain_.set(dbToLin(get(kOutput)), rampLen_);
        mix_.set(listening_ ? 1.0f : get(kMix) * 0.01f, rampLen_);   // the detector is heard alone
        const bool src[kNumSources] = { listening_ };
        monitorCode_ = monitor::tagCode(src, kNumSources);

        const bool meters = getBool(kMeters);
        if (meters != metersOn_) { metersOn_ = meters; resetDisplays(); }   // start from scratch when switched
    }

    // Gain-change meter: per block, whichever of boost or cut is larger,
    // in dB; it jumps to a larger value at once and releases towards the current one over 250 ms so short
    // transients stay readable. Scaled by the SHAPER power crossfade.
    void updateMeter(int n)
    {
        const float gmax = shaper_.blockGainMax(), gmin = shaper_.blockGainMin();
        const float g = (gmin > 0.0f && 1.0f / gmin > gmax) ? gmin : gmax;
        float db = g > 1e-6f ? 20.0f * std::log10(g) : -kMeterRangeDb;
        db *= shaperMix_;
        if (std::fabs(db) >= std::fabs(meterDb_)) meterDb_ = db;
        else meterDb_ = db + (meterDb_ - db) * (float)std::exp(-(double)n / (kMeterRelMs * 0.001 * sr_));
        meterDb_ = mpc::clamp(meterDb_, -kMeterRangeDb, kMeterRangeDb);
    }

    // ---- Live display -------------------------------------------------------------------------------
    // Input peak of this chunk, and the transient detector on 64-sample steps.
    void measureInput(int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float a = std::fabs(wL_[i]) > std::fabs(wR_[i]) ? std::fabs(wL_[i]) : std::fabs(wR_[i]);
            if (a > inPeak_) inPeak_ = a;
            if (a > hitPeak_) hitPeak_ = a;
            if (++hitCount_ == kHitBlock)
            {
                hit_.push(hitPeak_, (float)(kHitBlock / sr_));
                hitPeak_ = 0.0f;
                hitCount_ = 0;
            }
        }
    }

    // Once per process() call: advance the meters; every 1/25 s publish them.
    void updateDisplays(int numFrames)
    {
        const Densify::Stats st = densify_.takeStats();   // always taken, so it never goes stale
        if (metersOn_)
        {
            const float sec = (float)(numFrames / sr_);
            inMeter_.push(linToDb(inPeak_, kLevelFloorDb), sec);
            outMeter_.push(linToDb(outPeak_, kLevelFloorDb), sec);
            inPeak_ = outPeak_ = 0.0f;
            gainHold_.push(meterDb_, sec);
            harmMeter_.push(linToDb(st.harmonics, kLevelFloorDb), sec);
            exciteMeter_.push(linToDb(st.exciter, kLevelFloorDb), sec);
            bodyGr_.push(st.bodyGain < 1.0f ? -linToDb(st.bodyGain, -24.0f) : 0.0f, sec);
            outGr_.push(st.outGain < 1.0f ? -linToDb(st.outGain, -24.0f) : 0.0f, sec);
        }
        if (!pub_.due(numFrames)) return;
        monitorTag_.publish(*this, (float)monitorCode_, 0.5f);   // shown also when the meters are off
        const float v[kNumDisplay] = { meterDb_, hit_.flash(), gainHold_.value(), inMeter_.level(), outMeter_.level(),
                                       inMeter_.hold(), outMeter_.hold(), harmMeter_.level(), exciteMeter_.level(),
                                       bodyGr_.level(), outGr_.level() };
        pub_.publish(*this, v, metersOn_);
    }

    void resetDisplays()
    {
        inMeter_.reset(); outMeter_.reset(); harmMeter_.reset(); exciteMeter_.reset(); bodyGr_.reset(); outGr_.reset();
        hit_.reset(); gainHold_.reset();
        inPeak_ = outPeak_ = hitPeak_ = 0.0f;
        hitCount_ = 0;
        pub_.reset();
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
            if (idx < 0) { mpc::log("Azoth: unknown parameter id in a program"); continue; }
            v[(size_t)idx] = c.second;
        }
        addProgram(name, std::move(v));
    }

    void addPrograms();

    double sr_ = 44100.0;

    TransientShaper shaper_;
    Densify         densify_;
    OutputColour    outs_;

    bool  shaperOn_ = true, listening_ = false, clearWas_ = false, force_ = true, metersOn_ = true;
    float shaperMix_ = 1.0f, powerStep_ = 0.001f;
    int   rampLen_ = 882;
    Ramp  inGain_, outGain_, mix_;
    float meterDb_ = 0.0f;
    int   monitorCode_ = 0;
    float lastNorm_[kNumParams] = {};

    float dryL_[kChainLatency] = {}, dryR_[kChainLatency] = {};
    int   dryPos_ = 0;

    PeakMeter   inMeter_    { kLevelFloorDb, 20.0f, 20.0f, 1.5f };
    PeakMeter   outMeter_   { kLevelFloorDb, 20.0f, 20.0f, 1.5f };
    PeakMeter   harmMeter_  { kLevelFloorDb, 24.0f, 24.0f, 0.0f };
    PeakMeter   exciteMeter_{ kLevelFloorDb, 24.0f, 24.0f, 0.0f };
    PeakMeter   bodyGr_     { 0.0f, 30.0f, 30.0f, 0.0f };      // gain reduction in dB, 0 = none
    PeakMeter   outGr_      { 0.0f, 30.0f, 30.0f, 0.0f };
    HitDetector hit_;
    GainHold    gainHold_;
    float inPeak_ = 0.0f, outPeak_ = 0.0f, hitPeak_ = 0.0f;
    int   hitCount_ = 0;
    DisplayPublisher<kNumDisplay> pub_;
    ReadOut monitorTag_;
    FrameClock anim_;     // only its parameter (Anim, 1.0.1): no longer stepped
    SceneClock scene_;    // Scene (1.1.0)

    float wL_[kChunk] = {}, wR_[kChunk] = {}, dL_[kChunk] = {}, dR_[kChunk] = {}, xL_[kChunk] = {}, xR_[kChunk] = {};
};

// ---- Built-in programs --------------------------------------------------------------------------------
// Choice values are the choice's index; switches are 0 / 1. Att Shape: 0 Sharp, 1 Medium, 2 Round.
// Sus Shape: 0 Linear, 1 Curved, 2 Soft. Ceil Mode: 0 Off, 1 Clip, 2 Limit. Clip Mode: 0 Clip, 1 Limit.
// The SHAPER settings come from Punchline's drum programs; the HARMONICS ones from DENSIFY's original programs.
inline void Azoth::addPrograms()
{
    // 0: what you get when Azoth is inserted: the SHAPER at its defaults (no change yet), the rest off.
    program("Init", {});

    program("Drum Punch", {
        { "sh_trim", -4 }, { "attack", 40 }, { "shape", 0 }, { "sustain", -20 }, { "sus_sens", 60 }, { "clipper", 2 },
        { "outs_on", 1 } });

    program("Snare Crack", {
        { "sh_trim", -8 }, { "attack", 60 }, { "att_sens", 55 }, { "att_len", 5 }, { "shape", 0 }, { "sustain", -30 },
        { "sus_sens", 60 }, { "sus_len", 150 }, { "sus_shape", 1 }, { "clipper", 2 }, { "det_lc", 150 } });

    program("Tight Kick", {
        { "sh_trim", -3 }, { "attack", 35 }, { "att_len", 15 }, { "sustain", -60 }, { "sus_sens", 60 }, { "sus_len", 120 },
        { "sus_shape", 1 }, { "clipper", 2 }, { "det_lc", 20 } });

    program("Soft Hits", {
        { "sh_trim", 2 }, { "attack", -60 }, { "att_len", 20 }, { "shape", 2 }, { "sustain", 15 }, { "sus_sens", 50 },
        { "sus_len", 300 }, { "sus_shape", 2 } });

    program("Harmonic Kick", {
        { "densify_on", 1 }, { "dn_low_note", 13 }, { "dn_low", 20 }, { "dn_body", 4 }, { "dn_pusher", 3.7f },
        { "dn_output", -3 }, { "dn_mode", 1 }, { "dn_magic_on", 0 }, { "dn_high_on", 0 } });

    // Parallel: the whole chain hard, then half of it under the dry drums.
    program("Parallel Smash", {
        { "mix", 50 }, { "sh_trim", -6 }, { "attack", 100 }, { "att_sens", 65 }, { "att_len", 10 }, { "shape", 0 },
        { "sustain", 30 }, { "sus_sens", 50 }, { "sus_len", 300 }, { "clipper", 2 }, { "ceiling", -0.5f },
        { "det_lc", 80 }, { "ratio_exp", 1.5f }, { "outs_on", 1 }, { "outs_model", 1 } });

    program("Full Chain", {
        { "sh_trim", -4 }, { "attack", 40 }, { "shape", 0 }, { "sustain", -20 }, { "sus_sens", 60 },
        { "densify_on", 1 }, { "dn_low_note", 9 }, { "dn_low", 10 }, { "dn_magic", 55.6f }, { "dn_focus", 35.1f },
        { "dn_punch", 5.4f }, { "dn_high", 1.5f }, { "dn_st_image", 6.9f }, { "dn_pusher", 8.1f }, { "dn_mode", 1 },
        { "outs_on", 1 } });
}

MPC_PLUGIN_ENTRY(Azoth)

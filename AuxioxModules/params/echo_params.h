// echo_params.h - parameters of the ECHO module (../dsp/echo.h), shared by every plugin.
//
// SPDX-License-Identifier: MIT
//
// See module_params.h for how bindings work. Ids are permanent once a plugin ships (Punchline
// 2.5.0 has them at #49..#81). The four display fields after kOn are read-outs the plugin writes.
// Fields after kClip (the DELAY line and line power, Athanor 1.0) were appended later: Punchline and
// Patina declare 0..kClassicLast only, so their parameter lists never change.
//
// TapePairing: choosing a Tape Speed while Sync is off sets Slap Time to that speed's head-gap
// time (332 / 166 / 83 ms). With Sync on it changes the tone only and Sync stays on, so a tone
// choice never breaks tempo sync (Auxiox 2.7 / 1.2). A program or a project load also
// changes Tape Speed and must keep its own Slap Time, so the pairing waits kPairSec; a load in
// that time (the plugin calls baseline() from reset()) or a Slap Time change with it cancels it.

#ifndef AUXIOX_ECHO_PARAMS_H
#define AUXIOX_ECHO_PARAMS_H

#include "module_params.h"
#include "../dsp/echo.h"

namespace auxiox {
namespace echo_params {

enum Field
{
    kMix, kInput, kOutput,
    kSlapTime, kSlapSync, kSlapDiv, kTape, kSlapFb, kSlapHP, kSlapLP, kSlapLvl, kSlapMod,
    kSlap2Plate, kSlap2Out, kSendPlate, kSendOut, kSlapMute, kSlapSolo,
    kPreDelay, kPlateRT, kRtLow, kRtHigh, kPlateHP, kPlateLP, kPlateLvl, kPlateMod, kPlateMute, kPlateSolo,
    kOn,
    // read-outs written by the plugin
    kTime, kSlapMeter, kPlateMeter, kClip,
    // appended (Athanor): the DELAY line and each line's power
    kDelayTime, kDelaySync, kDelayDiv, kDelayTape, kDelayFb, kDelayHP, kDelayLP, kDelayLvl, kDelayMod, kDelayPing,
    kDelay2Plate, kDelay2Out, kDSendPlate, kDSendOut, kDelayMute, kDelaySolo, kSlapOn, kDelayOn, kPlateOn,
    // appended read-outs
    kDelayNow, kDelayMeter,
    kNumFields
};
using Map = FieldMap<kNumFields>;

constexpr float kLevelFloorDb = -60.0f;   // meters: -inf below this
constexpr int kClassicLast = kClip;        // Punchline and Patina declare fields 0..kClassicLast

inline mpc::Param param(int f)
{
    using namespace mpc;
    switch (f)
    {
        case kMix:        return floatParam ("ec_mix",        "Echo Mix",      0.0f,   100.0f,   50.0f, "", 0);
        case kInput:      return floatParam ("ec_in",         "Echo Input",  -12.0f,    12.0f,    0.0f, "", 1);
        case kOutput:     return floatParam ("ec_out",        "Echo Output", -12.0f,    12.0f,    0.0f, "", 1);
        case kSlapTime:   return logParam   ("ec_slap_time",  "Slap Time",     1.0f,  5000.0f,  229.0f, "", 0);
        case kSlapSync:   return boolParam  ("ec_slap_sync",  "Slap Sync", false);
        case kSlapDiv:    return choiceParam("ec_slap_div",   "Slap Div", { "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T",
                                             "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1T", "1/2D", "1 bar" }, 5);
        case kTape:       return choiceParam("ec_tape",       "Tape Speed", { "7.5 ips", "15 ips", "30 ips" }, 1);
        case kSlapFb:     return floatParam ("ec_slap_fb",    "Slap Fbk",      0.0f,   100.0f,   17.7f, "", 1);
        case kSlapHP:     return logParam   ("ec_slap_hp",    "Slap HP",      16.0f,   350.0f,   16.0f, "", 0);
        case kSlapLP:     return floatParam ("ec_slap_lp",    "Slap Damp",    21.0f,     3.0f,   21.0f, "", 1);   // a low-pass shown as damping: right = darker
        case kSlapLvl:    return floatParam ("ec_slap_lvl",   "Slap Level",  -48.0f,    10.0f,    0.0f, "", 1);
        case kSlapMod:    return floatParam ("ec_slap_mod",   "Slap Mod",      0.0f,   100.0f,    0.0f, "", 1);
        case kSlap2Plate: return boolParam  ("ec_slap2plate", "Slap>Plate", false);
        case kSlap2Out:   return boolParam  ("ec_slap2out",   "Slap>Out", true);
        case kSendPlate:  return floatParam ("ec_send_plate", "Send Plate",  -48.0f,    10.0f,    0.0f, "", 1);
        case kSendOut:    return floatParam ("ec_send_out",   "Send Out",    -48.0f,    10.0f,    0.0f, "", 1);
        case kSlapMute:   return boolParam  ("ec_slap_mute",  "Slap Mute", false);
        case kSlapSolo:   return boolParam  ("ec_slap_solo",  "Slap Solo", false);
        case kPreDelay:   return floatParam ("ec_predelay",   "Pre-Delay",     0.0f,  1000.0f,  150.0f, "", 0, 0.5f);   // finer at the low end
        case kPlateRT:    return logParam   ("ec_plate_rt",   "Plate RT",      0.1f,    20.0f,    2.0f, "", 2);
        case kRtLow:      return choiceParam("ec_rt_low",     "RT Low",  { "x0.25", "x1", "x4" }, 0);
        case kRtHigh:     return choiceParam("ec_rt_high",    "RT High", { "x0.25", "x1", "x4" }, 1);
        case kPlateHP:    return logParam   ("ec_plate_hp",   "Plate HP",     16.0f,   500.0f,   16.0f, "", 0);
        case kPlateLP:    return floatParam ("ec_plate_lp",   "Plate Damp",   21.0f,     1.0f,   21.0f, "", 1);   // a low-pass shown as damping: right = darker
        case kPlateLvl:   return floatParam ("ec_plate_lvl",  "Plate Level", -48.0f,    10.0f,    0.0f, "", 1);
        case kPlateMod:   return floatParam ("ec_plate_mod",  "Plate Mod",     0.0f,   100.0f,    0.0f, "", 1);
        case kPlateMute:  return boolParam  ("ec_plate_mute", "Plate Mute", false);
        case kPlateSolo:  return boolParam  ("ec_plate_solo", "Plate Solo", false);
        case kOn:         return boolParam  ("echo_on",       "Echo", false);
        case kTime:       return displayParam("ec_time",       "Echo Time",   0.0f, 5000.0f, 229.0f);
        case kSlapMeter:  return displayParam("ec_slap_meter", "Slap Meter",  kLevelFloorDb, 0.0f, kLevelFloorDb);
        case kPlateMeter: return displayParam("ec_plate_meter","Plate Meter", kLevelFloorDb, 0.0f, kLevelFloorDb);
        case kClip:       return displayParam("ec_clip_gr",    "Echo Clip",   0.0f, 24.0f, 0.0f);
        case kDelayTime:  return logParam   ("ec_dly_time",   "Delay Time",    1.0f,  5000.0f,  375.0f, "", 0);
        case kDelaySync:  return boolParam  ("ec_dly_sync",   "Delay Sync", true);
        case kDelayDiv:   return choiceParam("ec_dly_div",    "Delay Div", { "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T",
                                             "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1T", "1/2D", "1 bar" }, 8);
        case kDelayTape:  return choiceParam("ec_dly_tape",   "Delay Tape", { "7.5 ips", "15 ips", "30 ips" }, 1);
        case kDelayFb:    return floatParam ("ec_dly_fb",     "Delay Fbk",     0.0f,   100.0f,   35.0f, "", 1);
        case kDelayHP:    return logParam   ("ec_dly_hp",     "Delay HP",     16.0f,   350.0f,   16.0f, "", 0);
        case kDelayLP:    return floatParam ("ec_dly_lp",     "Delay Damp",   21.0f,     3.0f,   21.0f, "", 1);   // right = darker
        case kDelayLvl:   return floatParam ("ec_dly_lvl",    "Delay Level", -48.0f,    10.0f,    0.0f, "", 1);
        case kDelayMod:   return floatParam ("ec_dly_mod",    "Delay Mod",     0.0f,   100.0f,    0.0f, "", 1);
        case kDelayPing:  return boolParam  ("ec_dly_ping",   "Delay Ping", false);
        case kDelay2Plate:return boolParam  ("ec_dly2plate",  "Delay>Plate", false);
        case kDelay2Out:  return boolParam  ("ec_dly2out",    "Delay>Out", true);
        case kDSendPlate: return floatParam ("ec_dsend_plate","DPlate Trim", -48.0f,    10.0f,    0.0f, "", 1);
        case kDSendOut:   return floatParam ("ec_dsend_out",  "DOut Trim",   -48.0f,    10.0f,    0.0f, "", 1);
        case kDelayMute:  return boolParam  ("ec_dly_mute",   "Delay Mute", false);
        case kDelaySolo:  return boolParam  ("ec_dly_solo",   "Delay Solo", false);
        case kSlapOn:     return boolParam  ("ec_slap_on",    "Slap On", true);
        case kDelayOn:    return boolParam  ("ec_dly_on",     "Delay On", false);
        case kPlateOn:    return boolParam  ("ec_plate_on",   "Plate On", true);
        case kDelayNow:   return displayParam("ec_dly_now",   "Delay Now",   0.0f, 5000.0f, 375.0f);
        case kDelayMeter: return displayParam("ec_dly_meter", "Delay Meter", kLevelFloorDb, 0.0f, kLevelFloorDb);
        default:          return Param();
    }
}

inline void declare(mpc::Plugin& p, Map& m, int first = 0, int last = kNumFields - 1)
{
    declareFields(p, m, param, first, last);
}

inline bool isDisplay(int f) { return (f >= kTime && f <= kClip) || f == kDelayNow || f == kDelayMeter; }

// Monitor flags (module_params.h monitor::), while the module is on.
inline int monitorFlags(const mpc::Plugin& p, const Map& m)
{
    auto on = [&](int f) { return m.has(f) && p.get(m.index[f]) >= 0.5f; };
    if (!on(kOn)) return 0;
    return ((on(kSlapSolo) || on(kPlateSolo) || on(kDelaySolo)) ? monitor::kSolo : 0)
         | ((on(kSlapMute) || on(kPlateMute) || on(kDelayMute)) ? monitor::kMute : 0);
}

// Each line's own solo and mute, so the header tag can name the line (SLAP SOLO, PLATE MUTE).
struct LineMonitor { bool slapSolo, slapMute, plateSolo, plateMute, delaySolo, delayMute; };
inline LineMonitor lineMonitor(const mpc::Plugin& p, const Map& m)
{
    auto on = [&](int f) { return m.has(f) && p.get(m.index[f]) >= 0.5f; };
    if (!on(kOn)) return { false, false, false, false, false, false };
    return { on(kSlapSolo), on(kSlapMute), on(kPlateSolo), on(kPlateMute), on(kDelaySolo), on(kDelayMute) };
}

// The header tag's clear: solo and mute off on every line.
inline void clearMonitor(mpc::Plugin& p, const Map& m)
{
    for (int f : { kSlapSolo, kPlateSolo, kSlapMute, kPlateMute, kDelaySolo, kDelayMute })
        if (m.has(f)) monitor::switchOff(p, m.index[f]);
}

inline EchoSettings settings(const mpc::Plugin& p, const Map& m)
{
    EchoSettings e;
    FieldReader<Map> r{ p, m };
    r.f(kMix, e.mix);           r.f(kInput, e.input);       r.f(kOutput, e.output);
    r.f(kSlapTime, e.slapTime); r.b(kSlapSync, e.slapSync); r.i(kSlapDiv, e.slapDiv);
    r.i(kTape, e.tape);         r.f(kSlapFb, e.slapFb);     r.f(kSlapHP, e.slapHP);
    r.f(kSlapLP, e.slapLP);     r.f(kSlapLvl, e.slapLvl);   r.f(kSlapMod, e.slapMod);
    r.b(kSlap2Plate, e.slap2Plate); r.b(kSlap2Out, e.slap2Out);
    r.f(kSendPlate, e.sendPlate);   r.f(kSendOut, e.sendOut);
    r.b(kSlapMute, e.slapMute); r.b(kSlapSolo, e.slapSolo);
    r.f(kPreDelay, e.preDelay); r.f(kPlateRT, e.plateRT);   r.i(kRtLow, e.rtLow);   r.i(kRtHigh, e.rtHigh);
    r.f(kPlateHP, e.plateHP);   r.f(kPlateLP, e.plateLP);   r.f(kPlateLvl, e.plateLvl); r.f(kPlateMod, e.plateMod);
    r.b(kPlateMute, e.plateMute); r.b(kPlateSolo, e.plateSolo);
    r.f(kDelayTime, e.delayTime); r.b(kDelaySync, e.delaySync); r.i(kDelayDiv, e.delayDiv);
    r.i(kDelayTape, e.delayTape); r.f(kDelayFb, e.delayFb);     r.f(kDelayHP, e.delayHP);
    r.f(kDelayLP, e.delayLP);     r.f(kDelayLvl, e.delayLvl);   r.f(kDelayMod, e.delayMod);
    r.b(kDelayPing, e.delayPing); r.b(kDelay2Plate, e.delay2Plate); r.b(kDelay2Out, e.delay2Out);
    r.f(kDSendPlate, e.dSendPlate); r.f(kDSendOut, e.dSendOut);
    r.b(kDelayMute, e.delayMute); r.b(kDelaySolo, e.delaySolo);
    r.b(kSlapOn, e.slapOn);       r.b(kDelayOn, e.delayOn);     r.b(kPlateOn, e.plateOn);
    r.b(kOn, e.enabled);
    return e;
}

inline bool format(int f, float plain, std::string& out)
{
    using text::printf1;
    switch (f)
    {
        case kMix:      out = printf1("%.0f %%", plain); return true;
        case kInput: case kOutput: out = text::signedDb(plain); return true;
        case kSlapTime: case kTime: case kDelayTime: case kDelayNow: out = text::ms(plain); return true;
        case kPreDelay: out = printf1("%.0f ms", plain); return true;
        case kSlapFb: case kDelayFb: out = printf1("%.1f %%", plain); return true;
        case kSlapHP: case kPlateHP: case kDelayHP: out = plain <= 16.05f ? "Off" : printf1("%.0f Hz", plain); return true;
        case kSlapLP: case kPlateLP: case kDelayLP: out = plain >= 20.95f ? "Off" : printf1("%.1f kHz", plain); return true;
        case kSlapLvl: case kSendPlate: case kSendOut: case kPlateLvl: case kDelayLvl: case kDSendPlate: case kDSendOut:
            out = plain <= -47.95f ? "-inf dB" : text::signedDb(plain); return true;
        case kSlapMod: case kPlateMod: case kDelayMod: out = plain < 0.1f ? "Off" : printf1("%.0f %%", plain); return true;
        case kPlateRT:  out = text::seconds(plain); return true;
        case kSlapMeter: case kPlateMeter: case kDelayMeter:
            out = plain <= kLevelFloorDb + 0.05f ? "-inf dB" : printf1("%.1f dB", plain); return true;
        case kClip:     out = plain < 0.05f ? "0.0 dB" : printf1("-%.1f dB", plain); return true;
        default:        return false;
    }
}

// Tape Speed -> Slap Time pairing (see the top of this file). Audio-thread safe.
class TapePairing
{
public:
    static constexpr double kPairSec = 0.05;

    // After prepare, reset, a program or a state load: never pair what was just loaded.
    void baseline(const mpc::Plugin& p, const Map& m)
    {
        if (!m.has(kTape) || !m.has(kSlapTime)) return;
        lastTape_ = (int)std::lround(p.get(m.index[kTape]));
        lastTimeNorm_ = p.getNormalised(m.index[kSlapTime]);
        pending_ = -1;
    }

    // Call whenever the plugin has re-read its parameters.
    void track(const mpc::Plugin& p, const Map& m, double sampleRate)
    {
        if (!m.has(kTape) || !m.has(kSlapTime)) return;
        const int tape = (int)std::lround(p.get(m.index[kTape]));
        const float timeNorm = p.getNormalised(m.index[kSlapTime]);
        if (tape != lastTape_)
        {
            // With Sync on, Tape Speed is tone only: the synced time stays (Auxiox 2.7 / 1.2), so a
            // tone choice never breaks tempo sync.
            pending_ = timeNorm == lastTimeNorm_ && !synced(p, m) ? tape : -1;
            left_ = (int)(kPairSec * sampleRate);
            lastTape_ = tape;
        }
        else if (timeNorm != lastTimeNorm_) pending_ = -1;
        lastTimeNorm_ = timeNorm;
    }

    // Call once per block. Returns true when it wrote Slap Time (re-read the parameters).
    bool advance(mpc::Plugin& p, const Map& m, int numFrames)
    {
        if (pending_ < 0 || (left_ -= numFrames) > 0) return false;
        const int t = pending_ > 2 ? 2 : pending_;
        pending_ = -1;
        if (synced(p, m)) return false;          // Sync went on in the meantime: tone only
        p.set(m.index[kSlapTime], (float)echo_detail::kTapeTimeMs[t]);
        p.notifyHostParameterChanged(m.index[kSlapTime]);
        return true;
    }

private:
    static bool synced(const mpc::Plugin& p, const Map& m) { return m.has(kSlapSync) && p.get(m.index[kSlapSync]) >= 0.5f; }

    int lastTape_ = -1, pending_ = -1, left_ = 0;
    float lastTimeNorm_ = -1.0f;
};

} // namespace echo_params
} // namespace auxiox

#endif // AUXIOX_ECHO_PARAMS_H

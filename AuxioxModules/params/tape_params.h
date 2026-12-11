// tape_params.h - parameters of the TAPE module (../dsp/tape.h), shared by every plugin.
//
// SPDX-License-Identifier: MIT
//
// See module_params.h for how bindings work. Field order here is the module's own (the main
// controls, then the optional ones); each plugin decides where the fields sit in its
// parameter list. Ids are permanent once a plugin ships.
//
//   field        id            name          range                          default
//   kRecord      tp_record     Record Lvl    -18..18 dB                     0 dB
//   kPlayback    tp_playback   Playback Lvl  -18..18 dB                     0 dB
//   kLink        tp_link       Tape Link IO  Off / On                       On
//   kSpeed       tp_speed      Tape IPS      7.5 ips / 15 ips               15 ips
//   kBias        tp_bias       Tape Bias     Nominal / Over                 Over
//   kMonitor     tp_monitor    Tape Monitor  Input / Repro                  Repro
//   kFlux        tp_flux       Tape Flux     0..100 (150..1020 nWb/m)       25 (185 nWb/m)
//   kWow         tp_wow        Tape Wow      0..100 (50 = nominal machine)  50
//   kNoise       tp_noise      Tape Noise    -41..0 dB (<= -40 = Off)       0 dB
//   kDelayTime   tp_dly_time   TapeDly Time  1..500 ms                      133 ms
//   kDelayLevel  tp_dly_level  TapeDly Lvl   0..100 % (0 = Off)             0
//   kDelayType   tp_dly_type   TapeDly Type  Repeat / Single               Repeat
//   kLowPass     tp_dly_lp     TapeDly LP    200..16000 Hz (linear)         3500 Hz
//   kEmphasis    tp_emphasis   Tape EQ       CCIR / NAB                     NAB
//   kAnalog      tp_analog     Tape THD      Off / On                       On
//   kSpread      tp_spread     Tape Spread   0..0.1 (shown 0..10 %)         0.01
//   kMains       tp_mains      Tape Mains    60 Hz / 50 Hz                  60 Hz
//   kOn          tape_on       Tape On       module power                   Off
//
// Not exposed (MODULES.md): the meter selector and VU calibration (metering only).

#ifndef AUXIOX_TAPE_PARAMS_H
#define AUXIOX_TAPE_PARAMS_H

#include <cmath>
#include "module_params.h"
#include "../dsp/tape.h"

namespace auxiox {
namespace tape_params {

enum Field
{
    kRecord, kPlayback, kLink, kSpeed, kBias, kMonitor, kFlux, kWow, kNoise,
    kDelayTime, kDelayLevel, kDelayType, kLowPass, kEmphasis, kAnalog, kSpread, kMains,
    kOn, kNumFields
};
using Map = FieldMap<kNumFields>;

inline mpc::Param param(int f)
{
    using namespace mpc;
    switch (f)
    {
        case kRecord:     return floatParam ("tp_record",    "Record Lvl",   -18.0f, 18.0f, 0.0f, "", 1);
        case kPlayback:   return floatParam ("tp_playback",  "Playback Lvl", -18.0f, 18.0f, 0.0f, "", 1);
        case kLink:       return boolParam  ("tp_link",      "Tape Link IO", true);
        case kSpeed:      return choiceParam("tp_speed",     "Tape IPS",     { "7.5 ips", "15 ips" }, 1);
        case kBias:       return choiceParam("tp_bias",      "Tape Bias",    { "Nominal", "Over" }, 1);
        case kMonitor:    return choiceParam("tp_monitor",   "Tape Monitor", { "Input", "Repro" }, 1);
        case kFlux:       return floatParam ("tp_flux",      "Tape Flux",    0.0f, 100.0f, 25.0f, "", 1);
        case kWow:        return floatParam ("tp_wow",       "Tape Wow",     0.0f, 100.0f, 50.0f, "", 1);
        case kNoise:      return floatParam ("tp_noise",     "Tape Noise",   -41.0f, 0.0f, 0.0f, "", 1);
        case kDelayTime:  return floatParam ("tp_dly_time",  "TapeDly Time", 1.0f, 500.0f, 133.0f, "", 0);
        case kDelayLevel: return floatParam ("tp_dly_level", "TapeDly Lvl",  0.0f, 100.0f, 0.0f, "", 1);
        case kDelayType:  return choiceParam("tp_dly_type",  "TapeDly Type", { "Repeat", "Single" }, 0);   // FeedBack (in the loop) / Slap (one echo at the output)
        case kLowPass:    return floatParam ("tp_dly_lp",    "TapeDly LP",   200.0f, 16000.0f, 3500.0f, "", 0);
        case kEmphasis:   return choiceParam("tp_emphasis",  "Tape EQ",      { "CCIR", "NAB" }, 1);
        case kAnalog:     return boolParam  ("tp_analog",    "Tape THD",  true);
        case kSpread:     return floatParam ("tp_spread",    "Tape Spread",  0.0f, 0.1f, 0.01f, "", 3);
        case kMains:      return choiceParam("tp_mains",     "Tape Mains",   { "60 Hz", "50 Hz" }, 0);
        case kOn:         return boolParam  ("tape_on",      "Tape On",      false);
        default:          return Param();
    }
}

inline void declare(mpc::Plugin& p, Map& m, int first = 0, int last = kNumFields - 1)
{
    declareFields(p, m, param, first, last);
}

inline bool isDisplay(int) { return false; }

inline TapeSettings settings(const mpc::Plugin& p, const Map& m)
{
    TapeSettings s;
    FieldReader<Map> r{ p, m };
    r.f(kRecord, s.recordDb);
    r.f(kPlayback, s.playbackDb);
    r.b(kLink, s.linkIO);
    r.i(kSpeed, s.speed);
    r.i(kBias, s.bias);
    r.i(kMonitor, s.monitor);
    r.f(kFlux, s.flux);
    r.f(kWow, s.wowFlutter);
    r.f(kNoise, s.noiseDb);
    r.f(kDelayTime, s.delayMs);
    r.f(kDelayLevel, s.delayLevel);
    r.i(kDelayType, s.delayType);
    r.f(kLowPass, s.lowPassHz);
    r.i(kEmphasis, s.emphasis);
    r.b(kAnalog, s.analog);
    r.f(kSpread, s.stereoDev);
    r.i(kMains, s.mains);
    r.b(kOn, s.enabled);
    return s;
}

// Value text; false = use the default text (choices, On/Off). modelWords (the suite, critique 11): the
// nominal machine's wow and flutter reads NOMINAL, not "50 %". Patina keeps its numbers (the default).
inline bool format(int f, float plain, std::string& out, bool modelWords = false)
{
    switch (f)
    {
        case kRecord:
        case kPlayback:   out = text::signedDb(plain); return true;
        case kFlux:       out = text::printf1("%.0f nWb/m", tape_detail::fluxNwbm(plain)); return true;   // the skin gives FLUX a compact value font
        case kWow:        out = (modelWords && std::fabs(plain - 50.0f) < 0.05f) ? std::string("NOMINAL") : text::percent(plain); return true;
        case kNoise:      out = plain <= -40.0f ? std::string("Off") : text::db(plain); return true;
        case kDelayTime:  out = text::ms(plain); return true;
        case kDelayLevel: out = plain <= 0.0f ? std::string("Off") : text::percent1(plain); return true;
        case kLowPass:    out = text::hz(plain); return true;
        case kSpread:     out = text::percent1(plain * 100.0f); return true;
        default:          return false;
    }
}

} // namespace tape_params
} // namespace auxiox

#endif // AUXIOX_TAPE_PARAMS_H

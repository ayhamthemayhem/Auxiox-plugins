// console_params.h - parameters of the CONSOLE module (../dsp/console.h), shared by every plugin.
//
// SPDX-License-Identifier: MIT
//
// See module_params.h for how bindings work. Field order here is the module's own; each plugin
// decides where the fields sit in its parameter list. Ids are permanent once a plugin ships.
// Not exposed (MODULES.md): the VU meter source and calibration.
//
//   field         id            name          range                              default
//   kInput        cn_in         Cons Input    -24..24 dB                         0
//   kOutput       cn_out        Cons Output   -24..24 dB                         0
//   kStereoMode   cn_stmode     Cons Stereo   Stereo / Mid / Side                Stereo
//   kMsGain       cn_msgain     Cons M/S In   -24..24 dB (Mid / Side modes)      0
//   kPreEqOn      cn_pre_on     Pre EQ On     on / off                           On
//   kPreLow       cn_pre_lo     Pre Low       -36..36 dB (shelf 200 Hz)          0
//   kPreBell      cn_pre_bell   Pre Bell      -18..18 dB                         0
//   kPreFreq      cn_pre_freq   Pre Freq      40..10000 Hz (log)                 740
//   kPreQ         cn_pre_q      Pre Q         0.5..100 (log)                     4.05
//   kPreHigh      cn_pre_hi     Pre High      -36..36 dB (shelf 2550 Hz)         0
//   kRatio        cn_ratio      Cons Ratio    1..4                               2.0
//   kLpBand       cn_lpband     Cons LP Band  80 Hz / 160 Hz / 380 Hz / Off      80 Hz
//   kHpBand       cn_hpband     Cons HP Band  3 kHz / 1.5 kHz / 750 Hz / Off     3 kHz
//   kFlip         cn_flip       Cons Flip     off / on                           Off
//   kBlend        cn_blend      Cons Blend    0..100 %                           100
//   kSatType      cn_sat        Cons Sat      Iron / Valve / Off (A / B)         Iron
//   kDrive        cn_drive      Cons Drive    0..100                             50
//   kPostEqOn     cn_post_on    Post EQ On    on / off                           On
//   kPostLow      cn_post_lo    Post Low      -36..36 dB (shelf 200 Hz)          0
//   kPostBell     cn_post_bell  Post Bell     -18..18 dB                         0
//   kPostFreq     cn_post_freq  Post Freq     40..10000 Hz (log)                 740
//   kPostQ        cn_post_q     Post Q        0.5..100 (log)                     4.05
//   kPostHigh     cn_post_hi    Post High     -36..36 dB (shelf 2550 Hz)         0
//   kMix          cn_mix        Cons Mix      0..100 %                           100
//   kOn           console_on    Console On    module power                       Off

#ifndef AUXIOX_CONSOLE_PARAMS_H
#define AUXIOX_CONSOLE_PARAMS_H

#include "module_params.h"
#include "../dsp/console.h"

namespace auxiox {
namespace console_params {

enum Field
{
    kInput, kOutput, kStereoMode, kMsGain,
    kPreEqOn, kPreLow, kPreBell, kPreFreq, kPreQ, kPreHigh,
    kRatio, kLpBand, kHpBand, kFlip, kBlend,
    kSatType, kDrive,
    kPostEqOn, kPostLow, kPostBell, kPostFreq, kPostQ, kPostHigh,
    kMix, kOn, kNumFields
};
using Map = FieldMap<kNumFields>;

inline mpc::Param param(int f)
{
    using namespace mpc;
    switch (f)
    {
        case kInput:      return floatParam ("cn_in",        "Cons Input",   -24.0f, 24.0f, 0.0f, "", 1);
        case kOutput:     return floatParam ("cn_out",       "Cons Output",  -24.0f, 24.0f, 0.0f, "", 1);
        case kStereoMode: return choiceParam("cn_stmode",    "Cons Stereo",  { "Stereo", "Mid", "Side" }, 0);
        case kMsGain:     return floatParam ("cn_msgain",    "Cons M/S In",  -24.0f, 24.0f, 0.0f, "", 1);
        case kPreEqOn:    return boolParam  ("cn_pre_on",    "Pre EQ On",    true);
        case kPreLow:     return floatParam ("cn_pre_lo",    "Pre Low",      -36.0f, 36.0f, 0.0f, "", 2);
        case kPreBell:    return floatParam ("cn_pre_bell",  "Pre Bell",     -18.0f, 18.0f, 0.0f, "", 2);
        case kPreFreq:    return logParam   ("cn_pre_freq",  "Pre Freq",      40.0f, 10000.0f, 740.0f, "", 0);
        case kPreQ:       return logParam   ("cn_pre_q",     "Pre Q",          0.5f, 100.0f, 4.05f, "", 2);
        case kPreHigh:    return floatParam ("cn_pre_hi",    "Pre High",     -36.0f, 36.0f, 0.0f, "", 2);
        case kRatio:      return floatParam ("cn_ratio",     "Cons Ratio",     1.0f, 4.0f, 2.0f, "", 1);
        case kLpBand:     return choiceParam("cn_lpband",    "Cons LP Band", { "80 Hz", "160 Hz", "380 Hz", "Off" }, 0);
        case kHpBand:     return choiceParam("cn_hpband",    "Cons HP Band", { "3 kHz", "1.5 kHz", "750 Hz", "Off" }, 0);
        case kFlip:       return boolParam  ("cn_flip",      "Cons Flip",    false);
        case kBlend:      return floatParam ("cn_blend",     "Cons Blend",     0.0f, 100.0f, 100.0f, "", 1);
        case kSatType:    return choiceParam("cn_sat",       "Cons Sat",     { "Iron", "Valve", "Off" }, 0);   // A = iron (odd), B = valve / op-amp
        case kDrive:      return floatParam ("cn_drive",     "Cons Drive",     0.0f, 100.0f, 50.0f, "", 1);
        case kPostEqOn:   return boolParam  ("cn_post_on",   "Post EQ On",   true);
        case kPostLow:    return floatParam ("cn_post_lo",   "Post Low",     -36.0f, 36.0f, 0.0f, "", 2);
        case kPostBell:   return floatParam ("cn_post_bell", "Post Bell",    -18.0f, 18.0f, 0.0f, "", 2);
        case kPostFreq:   return logParam   ("cn_post_freq", "Post Freq",     40.0f, 10000.0f, 740.0f, "", 0);
        case kPostQ:      return logParam   ("cn_post_q",    "Post Q",         0.5f, 100.0f, 4.05f, "", 2);
        case kPostHigh:   return floatParam ("cn_post_hi",   "Post High",    -36.0f, 36.0f, 0.0f, "", 2);
        case kMix:        return floatParam ("cn_mix",       "Cons Mix",       0.0f, 100.0f, 100.0f, "", 1);
        case kOn:         return boolParam  ("console_on",   "Console On",   false);
        default:          return Param();
    }
}

inline void declare(mpc::Plugin& p, Map& m, int first = 0, int last = kNumFields - 1)
{
    declareFields(p, m, param, first, last);
}

inline bool isDisplay(int) { return false; }

inline ConsoleSettings settings(const mpc::Plugin& p, const Map& m)
{
    ConsoleSettings s;
    FieldReader<Map> r{ p, m };
    r.f(kInput, s.inputDb);
    r.f(kOutput, s.outputDb);
    r.i(kStereoMode, s.stereoMode);
    r.f(kMsGain, s.msGainDb);
    r.b(kPreEqOn, s.preEqOn);
    r.f(kPreLow, s.preLowDb);
    r.f(kPreBell, s.preBellDb);
    r.f(kPreFreq, s.preBellHz);
    r.f(kPreQ, s.preBellQ);
    r.f(kPreHigh, s.preHighDb);
    r.f(kRatio, s.ratio);
    r.i(kLpBand, s.lpBand);
    r.i(kHpBand, s.hpBand);
    r.b(kFlip, s.flip);
    r.f(kBlend, s.blend);
    r.i(kSatType, s.satType);
    r.f(kDrive, s.drive);
    r.b(kPostEqOn, s.postEqOn);
    r.f(kPostLow, s.postLowDb);
    r.f(kPostBell, s.postBellDb);
    r.f(kPostFreq, s.postBellHz);
    r.f(kPostQ, s.postBellQ);
    r.f(kPostHigh, s.postHighDb);
    r.f(kMix, s.mix);
    r.b(kOn, s.enabled);
    return s;
}

// Value text; false = use the default text (choices, On/Off).
inline bool format(int f, float plain, std::string& out)
{
    switch (f)
    {
        case kInput: case kOutput: case kMsGain:
        case kPreLow: case kPreBell: case kPreHigh:
        case kPostLow: case kPostBell: case kPostHigh:
            out = text::signedDb(plain); return true;
        case kPreFreq: case kPostFreq: out = text::hz(plain); return true;
        case kPreQ: case kPostQ:       out = text::printf1(plain < 9.995f ? "%.2f" : "%.1f", plain); return true;
        case kRatio:                   out = text::printf1("%.1f:1", plain); return true;
        case kBlend: case kMix:        out = text::percent(plain); return true;
        case kDrive:                   out = text::percent(plain); return true;
        default: return false;
    }
}

} // namespace console_params
} // namespace auxiox

#endif // AUXIOX_CONSOLE_PARAMS_H

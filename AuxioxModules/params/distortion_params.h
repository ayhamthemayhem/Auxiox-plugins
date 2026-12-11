// distortion_params.h - parameters of the DISTORT module (../dsp/distortion.h), shared by every plugin.
//
// SPDX-License-Identifier: MIT
//
// See module_params.h for how bindings work. Field order is the module's own; each plugin decides
// where the fields sit in its parameter list. Ids are permanent once a plugin ships.
//
//   field        id             name          range                         default   taper
//   kInput       ds_input       Dist Input    -24..24 dB                    0         linear, 0.1
//   kOutput      ds_output      Dist Output   -24..24 dB                    0         linear, 0.1
//   kMix         ds_mix         Dist Mix      0..100 %                      100       linear
//   kDrive       ds_drive       Dist Drive    -24..16 dB                    0         linear, 0.1
//   kCharacter   ds_char        Dist Curve    10 characters                 SoftFold  choice
//   kDensity     ds_density     Dist Var      0..100 %                      25        linear
//   kRandomize   ds_random      Dist Random   momentary: rising edge = new random vector      Off
//   kDensLink    ds_dd_link     Var Link      Drive/Density link            Off
//   kHQ          ds_hq          Dist HQ       oversampled shaper            Off
//   kTemp        ds_temp        Dist Tone     0..100 %                      0         linear
//   kDynBlend    ds_dyn_amt     Dyn Amount    0..100 % (dynamics amount)    0         linear
//   kDynThresh   ds_dyn_thr     Dyn Thresh    0..100 %                      100       linear
//   kDynDir      ds_dyn_dir     Dyn Dir       Down / Up                     Down      choice
//   kDynMode     ds_dyn_mode    Dyn Mode      Dyn / Rider                   Dyn       choice
//   kFbLevel     ds_fb_level    Osc Level     0..100 %                      100       linear
//   kFbBlend     ds_fb_blend    Osc Blend     0..100 %                      0         linear
//   kFbMode      ds_fb_mode     Osc Mode      Pitch / Freq                  Pitch     choice
//   kFbLowHz     ds_fb_lo_hz    Osc Low Hz    20..20000 Hz                  65.41     log
//   kFbHighHz    ds_fb_hi_hz    Osc High Hz   20..20000 Hz                  261.63    log
//   kFbLowNote   ds_fb_lo_note  Osc Lo Note   C..B                          C         choice
//   kFbHighNote  ds_fb_hi_note  Osc Hi Note   C..B                          C         choice
//   kFbLowOct    ds_fb_lo_oct   Osc Lo Oct    0..8                          2         int
//   kFbHighOct   ds_fb_hi_oct   Osc Hi Oct    0..8                          4         int
//   kFbLink      ds_fb_link     Osc Link      Low/High link                 Off
//   kFbSpeed     ds_fb_speed    Osc Speed     0.1..100                      50        log
//   kFbType      ds_fb_type     Osc Type      Sine / Input                  Sine      choice
//   kScHP        ds_sc_hp       Dist SC HP    5..22000 Hz                   5         log
//   kScLP        ds_sc_lp       Dist SC LP    5..22000 Hz                   21000     log
//   kScListen    ds_sc_listen   Dist Listen   SC listen                     Off
//   kFbSync      ds_fb_sync     Osc Stereo    Off / Follow R / Follow L     Off       choice
//   kEqOn        ds_eq_on       Dist EQ On    post-EQ on                    On
//   kEqLowGain   ds_eq_lo_db    Dist Low dB   -12..12 dB                    0         linear, 0.1
//   kEqLowHz     ds_eq_lo_hz    Dist Low Hz   60..550 Hz                    125       log
//   kEqLowQ      ds_eq_lo_q     Dist Low Q    0.5..100                      2.5       log
//   kEqMidGain   ds_eq_mid_db   Dist Mid dB   -12..12 dB                    0         linear, 0.1
//   kEqMidHz     ds_eq_mid_hz   Dist Mid Hz   800..2500 Hz                  1000      log
//   kEqMidQ      ds_eq_mid_q    Dist Mid Q    0.5..100                      2.5       log
//   kEqHighGain  ds_eq_hi_db    Dist High dB  -12..12 dB                    0         linear, 0.1
//   kEqHighHz    ds_eq_hi_hz    Dist High Hz  3000..11000 Hz                5000      log
//   kEqHighQ     ds_eq_hi_q     Dist High Q   0.5..100                      2.5       log
//   kStMode      ds_st_mode     Dist Stereo   Stereo / Mid / Side           Stereo    choice
//   kMsGain      ds_ms_gain     Dist M/S In   -24..24 dB                    0         linear, 0.1
//   kOn          dist_on        Dist On       module power                  Off
//
// Not exposed (MODULES.md): the SC source switch (the MPC has no external side-chain: the detector
// always uses the internal signal) and the meters. Randomize is momentary: a plugin's skin should
// drive it as a push button (Off -> On -> Off); the module acts on the Off -> On edge. A plugin that
// wants the random curve recalled exactly saves CharacterDistortion::randomSeed() in its extra state
// and gives it back with setRandomSeed() before the module's reset().

#ifndef AUXIOX_DISTORTION_PARAMS_H
#define AUXIOX_DISTORTION_PARAMS_H

#include "module_params.h"
#include "../dsp/distortion.h"

namespace auxiox {
namespace distortion_params {

enum Field
{
    kInput, kOutput, kMix, kDrive, kCharacter, kDensity, kRandomize, kDensLink, kHQ, kTemp,
    kDynBlend, kDynThresh, kDynDir, kDynMode,
    kFbLevel, kFbBlend, kFbMode, kFbLowHz, kFbHighHz, kFbLowNote, kFbHighNote, kFbLowOct, kFbHighOct,
    kFbLink, kFbSpeed, kFbType, kScHP, kScLP, kScListen, kFbSync,
    kEqOn, kEqLowGain, kEqLowHz, kEqLowQ, kEqMidGain, kEqMidHz, kEqMidQ, kEqHighGain, kEqHighHz, kEqHighQ,
    kStMode, kMsGain,
    kOn,
    kNumFields
};
using Map = FieldMap<kNumFields>;

inline std::vector<std::string> noteNames()
{
    return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
}

inline mpc::Param param(int f)
{
    using namespace mpc;
    switch (f)
    {
        case kInput:      return floatParam ("ds_input",      "Dist Input",   -24.0f, 24.0f, 0.0f, "", 1);
        case kOutput:     return floatParam ("ds_output",     "Dist Output",  -24.0f, 24.0f, 0.0f, "", 1);
        case kMix:        return floatParam ("ds_mix",        "Dist Mix",       0.0f, 100.0f, 100.0f, "", 0);
        case kDrive:      return floatParam ("ds_drive",      "Dist Drive",   -24.0f, 16.0f, 0.0f, "", 1);
        case kCharacter:  return choiceParam("ds_char",       "Dist Curve",
                                             { "SoftFold", "WideSat", "Gentle", "Glitch", "Squash",
                                               "SineFold", "HardClip", "SqrFold", "OctFuzz", "Crusher" }, 0);
        case kDensity:    return floatParam ("ds_density",    "Dist Var",   0.0f, 100.0f, 25.0f, "", 0);
        case kRandomize:  return boolParam  ("ds_random",     "Dist Random",  false);
        case kDensLink:   return boolParam  ("ds_dd_link",    "Var Link", false);
        case kHQ:         return boolParam  ("ds_hq",         "Dist HQ",      false);
        case kTemp:       return floatParam ("ds_temp",       "Dist Tone",      0.0f, 100.0f, 0.0f, "", 0);
        case kDynBlend:   return floatParam ("ds_dyn_amt",    "Dyn Amount",      0.0f, 100.0f, 0.0f, "", 0);
        case kDynThresh:  return floatParam ("ds_dyn_thr",    "Dyn Thresh",     0.0f, 100.0f, 100.0f, "", 0);
        case kDynDir:     return choiceParam("ds_dyn_dir",    "Dyn Dir",  { "Down", "Up" }, 0);
        case kDynMode:    return choiceParam("ds_dyn_mode",   "Dyn Mode",    { "Dyn", "Rider" }, 0);
        case kFbLevel:    return floatParam ("ds_fb_level",   "Osc Level",      0.0f, 100.0f, 100.0f, "", 0);
        case kFbBlend:    return floatParam ("ds_fb_blend",   "Osc Blend",      0.0f, 100.0f, 0.0f, "", 0);
        case kFbMode:     return choiceParam("ds_fb_mode",    "Osc Mode",     { "Pitch", "Freq" }, 0);
        case kFbLowHz:    return logParam   ("ds_fb_lo_hz",   "Osc Low Hz",    20.0f, 20000.0f, 65.41f, "", 1);
        case kFbHighHz:   return logParam   ("ds_fb_hi_hz",   "Osc High Hz",   20.0f, 20000.0f, 261.63f, "", 1);
        case kFbLowNote:  return choiceParam("ds_fb_lo_note", "Osc Lo Note",  noteNames(), 0);
        case kFbHighNote: return choiceParam("ds_fb_hi_note", "Osc Hi Note",  noteNames(), 0);
        case kFbLowOct:   return intParam   ("ds_fb_lo_oct",  "Osc Lo Oct",   0, 8, 2);
        case kFbHighOct:  return intParam   ("ds_fb_hi_oct",  "Osc Hi Oct",   0, 8, 4);
        case kFbLink:     return boolParam  ("ds_fb_link",    "Osc Link",     false);
        case kFbSpeed:    return logParam   ("ds_fb_speed",   "Osc Speed",      0.1f, 100.0f, 50.0f, "", 1);
        case kFbType:     return choiceParam("ds_fb_type",    "Osc Type",     { "Sine", "Input" }, 0);
        case kScHP:       return logParam   ("ds_sc_hp",      "Dist SC HP",     5.0f, 22000.0f, 5.0f, "", 1);
        case kScLP:       return logParam   ("ds_sc_lp",      "Dist SC LP",     5.0f, 22000.0f, 21000.0f, "", 1);
        case kScListen:   return boolParam  ("ds_sc_listen",  "Dist Listen",  false);
        case kFbSync:     return choiceParam("ds_fb_sync",    "Osc Stereo",     { "Off", "Follow R", "Follow L" }, 0);
        case kEqOn:       return boolParam  ("ds_eq_on",      "Dist EQ On",   true);
        case kEqLowGain:  return floatParam ("ds_eq_lo_db",   "Dist Low dB",  -12.0f, 12.0f, 0.0f, "", 1);
        case kEqLowHz:    return logParam   ("ds_eq_lo_hz",   "Dist Low Hz",   60.0f, 550.0f, 125.0f, "", 1);
        case kEqLowQ:     return logParam   ("ds_eq_lo_q",    "Dist Low Q",     0.5f, 100.0f, 2.5f, "", 2);
        case kEqMidGain:  return floatParam ("ds_eq_mid_db",  "Dist Mid dB",  -12.0f, 12.0f, 0.0f, "", 1);
        case kEqMidHz:    return logParam   ("ds_eq_mid_hz",  "Dist Mid Hz",  800.0f, 2500.0f, 1000.0f, "", 0);
        case kEqMidQ:     return logParam   ("ds_eq_mid_q",   "Dist Mid Q",     0.5f, 100.0f, 2.5f, "", 2);
        case kEqHighGain: return floatParam ("ds_eq_hi_db",   "Dist High dB", -12.0f, 12.0f, 0.0f, "", 1);
        case kEqHighHz:   return logParam   ("ds_eq_hi_hz",   "Dist High Hz", 3000.0f, 11000.0f, 5000.0f, "", 0);
        case kEqHighQ:    return logParam   ("ds_eq_hi_q",    "Dist High Q",    0.5f, 100.0f, 2.5f, "", 2);
        case kStMode:     return choiceParam("ds_st_mode",    "Dist Stereo",  { "Stereo", "Mid", "Side" }, 0);
        case kMsGain:     return floatParam ("ds_ms_gain",    "Dist M/S In",  -24.0f, 24.0f, 0.0f, "", 1);
        case kOn:         return boolParam  ("dist_on",       "Dist On",      false);
        default:          return mpc::Param();
    }
}

inline void declare(mpc::Plugin& p, Map& m, int first = 0, int last = kNumFields - 1)
{
    declareFields(p, m, param, first, last);
}

inline bool isDisplay(int) { return false; }
inline bool isMomentary(int f) { return f == kRandomize; }   // a push button in the skin

// Monitor flags (module_params.h monitor::): the side-chain listen, while the module is on.
inline int monitorFlags(const mpc::Plugin& p, const Map& m)
{
    auto on = [&](int f) { return m.has(f) && p.get(m.index[f]) >= 0.5f; };
    return on(kOn) && on(kScListen) ? monitor::kListen : 0;
}

// The header tag's clear: the sidechain listen off.
inline void clearMonitor(mpc::Plugin& p, const Map& m)
{
    if (m.has(kScListen)) monitor::switchOff(p, m.index[kScListen]);
}

inline DistortionSettings settings(const mpc::Plugin& p, const Map& m)
{
    DistortionSettings s;
    FieldReader<Map> r{ p, m };
    r.f(kInput, s.input);          r.f(kOutput, s.output);        r.f(kMix, s.mix);
    r.f(kDrive, s.drive);          r.i(kCharacter, s.character);  r.f(kDensity, s.density);
    r.b(kRandomize, s.randomize);  r.b(kDensLink, s.driveDensityLink);
    r.b(kHQ, s.hq);                r.f(kTemp, s.temperature);
    r.f(kDynBlend, s.dynBlend);    r.f(kDynThresh, s.dynThreshold);
    r.i(kDynDir, s.dynDirection);  r.i(kDynMode, s.dynMode);
    r.f(kFbLevel, s.fbLevel);      r.f(kFbBlend, s.fbBlend);      r.i(kFbMode, s.fbMode);
    r.f(kFbLowHz, s.fbLowHz);      r.f(kFbHighHz, s.fbHighHz);
    r.i(kFbLowNote, s.fbLowNote);  r.i(kFbHighNote, s.fbHighNote);
    r.i(kFbLowOct, s.fbLowOct);    r.i(kFbHighOct, s.fbHighOct);
    r.b(kFbLink, s.fbLink);        r.f(kFbSpeed, s.fbSpeed);      r.i(kFbType, s.fbType);
    r.f(kScHP, s.scHP);            r.f(kScLP, s.scLP);            r.b(kScListen, s.scListen);
    r.i(kFbSync, s.fbSync);        r.b(kEqOn, s.eqOn);
    r.f(kEqLowGain, s.eqLowGain);  r.f(kEqLowHz, s.eqLowHz);      r.f(kEqLowQ, s.eqLowQ);
    r.f(kEqMidGain, s.eqMidGain);  r.f(kEqMidHz, s.eqMidHz);      r.f(kEqMidQ, s.eqMidQ);
    r.f(kEqHighGain, s.eqHighGain); r.f(kEqHighHz, s.eqHighHz);   r.f(kEqHighQ, s.eqHighQ);
    r.i(kStMode, s.stereoMode);    r.f(kMsGain, s.msGain);
    r.b(kOn, s.enabled);
    return s;
}

// Value text; false = use the default text (choices, On/Off).
// Dyn Thresh as a level (a plain "100 %" said nothing): the detector level in dBFS where the dynamics
// curve bends. The DYN law moves its threshold point X4 (-40.9 .. -7.1 dB); the RIDER law keeps X4 and
// moves its lower breakpoint X3 (-109 .. +6 dB), so the knob reads that instead.
inline std::string thresholdText(float plain, bool rider)
{
    const double u = (plain < 0.0f ? 0.0 : (plain > 100.0f ? 100.0 : (double)plain)) * 0.01;
    return text::printf1("%.1f dB", rider ? dist_detail::dynRiderX3(u) : dist_detail::dynX4(u));
}

inline bool format(int f, float plain, std::string& out)
{
    switch (f)
    {
        case kInput: case kOutput: case kDrive: case kMsGain:
        case kEqLowGain: case kEqMidGain: case kEqHighGain:
            out = text::signedDb(plain); return true;
        case kDynBlend: case kFbBlend:     // 0 bypasses the dynamics / the oscillator: "Off", as CRACKLE reads
            out = plain < 0.05f ? std::string("Off") : text::percent(plain); return true;
        case kMix: case kDensity: case kTemp: case kFbLevel:
            out = text::percent(plain); return true;
        case kDynThresh:      // the DYN law's threshold point; a plugin that knows the mode uses thresholdText()
            out = thresholdText(plain, false); return true;
        case kFbLowHz: case kFbHighHz: case kScHP: case kScLP: case kEqLowHz: case kEqMidHz: case kEqHighHz:
            out = text::hz(plain); return true;
        case kEqLowQ: case kEqMidQ: case kEqHighQ:
            out = text::printf1(plain < 9.995f ? "%.2f" : "%.1f", plain); return true;
        case kFbSpeed:
            out = text::printf1(plain < 9.95f ? "%.1f %%" : "%.0f %%", plain); return true;
        case kFbLowOct: case kFbHighOct:
            out = text::printf1("Oct %.0f", plain); return true;
        default: return false;
    }
}

} // namespace distortion_params
} // namespace auxiox

#endif // AUXIOX_DISTORTION_PARAMS_H

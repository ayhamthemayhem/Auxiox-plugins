// comp_params.h - parameters of the COMP module (../dsp/comp.h), shared by every plugin.
//
// SPDX-License-Identifier: MIT
//
// See module_params.h for how bindings work. Field order is the compressor's controls, then the
// power switch and the gain-reduction display. The ids, names and ranges are the ones
// Punchline declared directly (Punchline keeps its own declarations); this binding lets any plugin host the
// module. Ids are permanent once a plugin ships.
//
//   field        id             name          range                                   default
//   kThreshold   cp_threshold   Comp Thresh   -15..15 (the console knob's scale)      9
//   kRatio       cp_ratio       Comp Ratio    2:1 / 4:1 / 10:1                        4:1
//   kAttack      cp_attack      Comp Attack   0.1 / 0.3 / 1 / 3 / 10 / 30 ms          1 ms
//   kRelease     cp_release     Comp Release  0.1 / 0.3 / 0.6 / 1.2 s / Auto          1.2 s
//   kMakeup      cp_makeup      Comp Makeup   -5..15 dB                               3 dB
//   kMix         cp_mix         Comp Mix      0..100 %                                100 %
//   kTrim        cp_trim        Comp Trim     -18..18 dB                              0 dB
//   kScHpf       cp_sc_hpf      SC HPF        20..500 Hz (log; 20 = Off)              Off
//   kCompIn      cp_in          Comp In       Out / In                                In
//   kFade        cp_fade        Fade          Off / Out / In                          Off
//   kFadeTime    cp_fade_time   Fade Time     knob 0..1000 -> 1..60 s                 1 s
//   kAnalog      cp_analog      Comp Noise    Off / On (noise floor, mains ripple)    Off
//   kMains       cp_mains       Hum Freq      50 / 60 Hz                              50 Hz
//   kHarmonics   cp_harmonics   Comp Sat      0..30 dB (2nd harmonic)                 0
//   kOn          comp_on        Comp          module power                            Off
//   kGr          cp_gr          Comp GR       display, dB 0..20 (written by the plugin)

#ifndef AUXIOX_COMP_PARAMS_H
#define AUXIOX_COMP_PARAMS_H

#include "module_params.h"
#include "../dsp/comp.h"

namespace auxiox {
namespace comp_params {

enum Field
{
    kThreshold, kRatio, kAttack, kRelease, kMakeup, kMix, kTrim, kScHpf, kCompIn, kFade, kFadeTime, kAnalog,
    kMains, kHarmonics, kOn, kGr, kNumFields
};
using Map = FieldMap<kNumFields>;

constexpr float kGrRange = 20.0f;   // the Comp GR display's range, dB

inline mpc::Param param(int f)
{
    using namespace mpc;
    switch (f)
    {
        case kThreshold: return floatParam ("cp_threshold", "Comp Thresh", -15.0f, 15.0f, 9.0f, "", 1);
        case kRatio:     return choiceParam("cp_ratio",     "Comp Ratio",   { "2:1", "4:1", "10:1" }, 1);
        case kAttack:    return choiceParam("cp_attack",    "Comp Attack",  { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 2);
        case kRelease:   return choiceParam("cp_release",   "Comp Release", { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "Auto" }, 3);
        case kMakeup:    return floatParam ("cp_makeup",    "Comp Makeup",  -5.0f, 15.0f, 3.0f, "", 1);
        case kMix:       return floatParam ("cp_mix",       "Comp Mix",      0.0f, 100.0f, 100.0f, "", 1);
        case kTrim:      return floatParam ("cp_trim",      "Comp Trim",   -18.0f, 18.0f, 0.0f, "", 1);
        case kScHpf:     return logParam   ("cp_sc_hpf",    "SC HPF",       20.0f, 500.0f, 20.0f, "", 0);
        case kCompIn:    return boolParam  ("cp_in",        "Comp In", true);
        case kFade:      return choiceParam("cp_fade",      "Fade",         { "Off", "Out", "In" }, 0);
        case kFadeTime:  return floatParam ("cp_fade_time", "Fade Time",     0.0f, 1000.0f, 0.0f, "", 0);   // knob position
        case kAnalog:    return boolParam  ("cp_analog",    "Comp Noise", false);
        case kMains:     return choiceParam("cp_mains",     "Hum Freq",     { "50 Hz", "60 Hz" }, 0);
        case kHarmonics: return floatParam ("cp_harmonics", "Comp Sat",      0.0f, 30.0f, 0.0f, "", 1);
        case kOn:        return boolParam  ("comp_on",      "Comp", false);
        case kGr:        return displayParam("cp_gr",       "Comp GR",       0.0f, kGrRange, 0.0f);
        default:         return mpc::Param();
    }
}

inline void declare(mpc::Plugin& p, Map& m, int first = 0, int last = kNumFields - 1)
{
    declareFields(p, m, param, first, last);
}

inline bool isDisplay(int f) { return f == kGr; }

// Monitor flags (module_params.h monitor::): AUTO FADE set to OUT holds the output silent.
inline int monitorFlags(const mpc::Plugin& p, const Map& m)
{
    if (!m.has(kOn) || !m.has(kFade) || p.get(m.index[kOn]) < 0.5f) return 0;
    return std::lround(p.get(m.index[kFade])) == 1 ? monitor::kStop : 0;
}

// The header tag's clear: AUTO FADE back to Off.
inline void clearMonitor(mpc::Plugin& p, const Map& m)
{
    if (m.has(kFade)) monitor::switchOff(p, m.index[kFade]);
}

inline CompSettings settings(const mpc::Plugin& p, const Map& m)
{
    CompSettings s;
    FieldReader<Map> r{ p, m };
    r.f(kThreshold, s.threshold); r.i(kRatio, s.ratio);     r.i(kAttack, s.attack);   r.i(kRelease, s.release);
    r.f(kMakeup, s.makeup);       r.f(kMix, s.mix);         r.f(kTrim, s.trim);       r.f(kScHpf, s.scHpf);
    r.b(kCompIn, s.compIn);       r.i(kFade, s.fadeMode);   r.b(kAnalog, s.analog);   r.i(kMains, s.mains);
    r.f(kHarmonics, s.harmonics); r.b(kOn, s.enabled);
    if (m.has(kFadeTime)) s.fadeTime = (float)comp_detail::fadeSeconds(p.get(m.index[kFadeTime]));
    return s;
}

// Value text; false = use the default text (choices, On/Off). As Punchline formats them.
inline bool format(int f, float plain, std::string& out)
{
    switch (f)
    {
        case kThreshold: case kMakeup: case kTrim: out = text::signedDb(plain); return true;
        case kMix:       out = text::percent(plain); return true;
        case kScHpf:     out = plain <= 20.5f ? std::string("Off") : text::printf1("%.0f Hz", plain); return true;
        case kCompIn:    out = plain >= 0.5f ? "In" : "Out"; return true;
        case kFadeTime:
        {
            const double sec = comp_detail::fadeSeconds(plain);
            out = text::printf1(sec < 9.95 ? "%.1f s" : "%.0f s", sec);
            return true;
        }
        case kHarmonics: out = text::printf1("+%.1f dB", plain); return true;
        case kGr:        out = plain < 0.05f ? std::string("0.0 dB") : text::printf1("-%.1f dB", plain); return true;
        default:         return false;
    }
}

} // namespace comp_params
} // namespace auxiox

#endif // AUXIOX_COMP_PARAMS_H

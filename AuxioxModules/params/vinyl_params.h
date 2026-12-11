// vinyl_params.h - parameters of the VINYL module (../dsp/vinyl.h), shared by every plugin.
//
// SPDX-License-Identifier: MIT
//
// See module_params.h for how bindings work. Field order here is the module's own; each
// plugin decides where the fields sit in its parameter list. Ids are permanent once a
// plugin ships.
//
//   field       id              name          range                                   default
//   kType       vn_type         Disc Type     Lacquer / Pressed                       Lacquer
//   kTurntable  vn_turntable    Turntable     Studio / DJ                             Studio
//   kCartridge  vn_cartridge    Cartridge     MM / MC / DJ Sph                        MM
//   kTonearm    vn_tonearm      Tonearm       0..100 (outer .. inner groove)          0
//   kNoise      vn_noise        Vinyl Noise   0 (Off)..100, 50 = model level          50
//   kCrackle    vn_crackle      Crackle       0 (Off)..100                            0
//   kDensity    vn_density      Crackle Rate  0 (Off)..100                            20
//   kWowRate    vn_wow_rate     Wow Rate      0..100, 50 = model                      50
//   kWowDepth   vn_wow_depth    Wow Depth     -50 (Off)..+50, 0 = model               0
//   kFlutRate   vn_flut_rate    Flutter Rate  0..100, 50 = model                      50
//   kFlutDepth  vn_flut_depth   Flutter Dpth  -50 (Off)..+50, 0 = model               0
//   kDrive      vn_drive        Vinyl Drive   0..100                                  0
//   kInGain     vn_in_gain      Vinyl Input   -18..+18 dB                             0 dB
//   kOutGain    vn_out_gain     Vinyl Output  -18..+18 dB                             0 dB
//   kLinkIO     vn_link_io      Vinyl Link    Off / On (Output follows Input)         On
//   kMonitor    vn_monitor      Vinyl Mon     Full / Music / Noise / Crackle          Full
//   kStop       vn_stop         Vinyl Stop    Off / On (platter stop / start)         Off
//   kStopTime   vn_stop_time    Spin-Down     0.01..30000 ms (log knob)               995 ms
//   kHpfOn      vn_hpf_on       Rumble HPF    Off / On                                On
//   kHpfFreq    vn_hpf_freq     Rumble Freq   1..500 Hz (log)                         2 Hz
//   kOn         vinyl_on        Vinyl On      module power                            Off

#ifndef AUXIOX_VINYL_PARAMS_H
#define AUXIOX_VINYL_PARAMS_H

#include "module_params.h"
#include "../dsp/vinyl.h"

namespace auxiox {
namespace vinyl_params {

enum Field
{
    kType, kTurntable, kCartridge, kTonearm, kNoise, kCrackle, kDensity, kWowRate, kWowDepth,
    kFlutRate, kFlutDepth, kDrive, kInGain, kOutGain, kLinkIO, kMonitor, kStop, kStopTime,
    kHpfOn, kHpfFreq, kOn, kNumFields
};
using Map = FieldMap<kNumFields>;

inline mpc::Param param(int f)
{
    using namespace mpc;
    switch (f)
    {
        case kType:      return choiceParam("vn_type",       "Disc Type",    { "Lacquer", "Pressed" }, 0);
        case kTurntable: return choiceParam("vn_turntable",  "Turntable",    { "Studio", "DJ" }, 0);
        case kCartridge: return choiceParam("vn_cartridge",  "Cartridge",    { "MM", "MC", "DJ Sph" }, 0);
        case kTonearm:   return floatParam ("vn_tonearm",    "Tonearm",      0.0f, 100.0f, 0.0f, "", 1);
        case kNoise:     return floatParam ("vn_noise",      "Vinyl Noise",  0.0f, 100.0f, 50.0f, "", 0);
        case kCrackle:   return floatParam ("vn_crackle",    "Crackle",      0.0f, 100.0f, 0.0f, "", 0);
        case kDensity:   return floatParam ("vn_density",    "Crackle Rate", 0.0f, 100.0f, 20.0f, "", 0);
        case kWowRate:   return floatParam ("vn_wow_rate",   "Wow Rate",     0.0f, 100.0f, 50.0f, "", 0);
        case kWowDepth:  return floatParam ("vn_wow_depth",  "Wow Depth",    -50.0f, 50.0f, 0.0f, "", 0);
        case kFlutRate:  return floatParam ("vn_flut_rate",  "Flutter Rate", 0.0f, 100.0f, 50.0f, "", 0);
        case kFlutDepth: return floatParam ("vn_flut_depth", "Flutter Dpth", -50.0f, 50.0f, 0.0f, "", 0);
        case kDrive:     return floatParam ("vn_drive",      "Vinyl Drive",  0.0f, 100.0f, 0.0f, "", 0);
        case kInGain:    return floatParam ("vn_in_gain",    "Vinyl Input",  -18.0f, 18.0f, 0.0f, "", 1);
        case kOutGain:   return floatParam ("vn_out_gain",   "Vinyl Output", -18.0f, 18.0f, 0.0f, "", 1);
        case kLinkIO:    return boolParam  ("vn_link_io",    "Vinyl Link",   true);
        case kMonitor:   return choiceParam("vn_monitor",    "Vinyl Mon",    { "Full", "Music", "Noise", "Crackle" }, 0);
        case kStop:      return boolParam  ("vn_stop",       "Vinyl Stop",   false);
        case kStopTime:  return logParam   ("vn_stop_time",  "Spin-Down",    0.01f, 30000.0f, 995.0f, "", 0);   // log: usable on a knob (995 ms sits at 77 %)
        case kHpfOn:     return boolParam  ("vn_hpf_on",     "Rumble HPF",   true);
        case kHpfFreq:   return logParam   ("vn_hpf_freq",   "Rumble Freq",  1.0f, 500.0f, 2.0f, "", 1);
        case kOn:        return boolParam  ("vinyl_on",      "Vinyl On",     false);
        default:         return Param();
    }
}

inline void declare(mpc::Plugin& p, Map& m, int first = 0, int last = kNumFields - 1)
{
    declareFields(p, m, param, first, last);
}

inline bool isDisplay(int) { return false; }

// Monitor flags (module_params.h monitor::): Listen other than Full, and the platter stop, while on.
inline int monitorFlags(const mpc::Plugin& p, const Map& m)
{
    auto on = [&](int f) { return m.has(f) && p.get(m.index[f]) >= 0.5f; };
    if (!on(kOn)) return 0;
    const bool listen = m.has(kMonitor) && std::lround(p.get(m.index[kMonitor])) != 0;
    return (listen ? monitor::kListen : 0) | (on(kStop) ? monitor::kStop : 0);
}

// The header tag's clear: listen back to All, and the platter running again.
inline void clearMonitor(mpc::Plugin& p, const Map& m)
{
    if (m.has(kMonitor)) monitor::switchOff(p, m.index[kMonitor]);
    if (m.has(kStop)) monitor::switchOff(p, m.index[kStop]);
}

inline VinylSettings settings(const mpc::Plugin& p, const Map& m)
{
    VinylSettings s;
    FieldReader<Map> r{ p, m };
    r.i(kType, s.discType);
    r.i(kTurntable, s.turntable);
    r.i(kCartridge, s.cartridge);
    r.f(kTonearm, s.tonearm);
    r.f(kNoise, s.noise);
    r.f(kCrackle, s.crackle);
    r.f(kDensity, s.density);
    r.f(kWowRate, s.wowRate);
    r.f(kWowDepth, s.wowDepth);
    r.f(kFlutRate, s.flutRate);
    r.f(kFlutDepth, s.flutDepth);
    r.f(kDrive, s.drive);
    r.f(kInGain, s.inGain);
    r.f(kOutGain, s.outGain);
    r.b(kLinkIO, s.linkIO);
    r.i(kMonitor, s.monitor);
    r.b(kStop, s.stop);
    r.f(kStopTime, s.stopTime);
    r.b(kHpfOn, s.hpfOn);
    r.f(kHpfFreq, s.hpfFreq);
    r.b(kOn, s.enabled);
    return s;
}

// Value text; false = use the default text (choices, On/Off). modelWords (the suite, critique 11): the
// record model's own rate and depth read MODEL, not "50 %" / "0 %", which read as "none" while the
// model's wow plays. Patina keeps its numbers (the default).
inline bool format(int f, float plain, std::string& out, bool modelWords = false)
{
    switch (f)
    {
        case kTonearm: out = text::percent(plain); return true;
        case kNoise: case kCrackle: case kDensity:
            out = plain <= 0.0f ? std::string("Off") : text::percent(plain);
            return true;
        case kWowRate: case kFlutRate:
            out = (modelWords && std::fabs(plain - 50.0f) < 0.5f) ? std::string("MODEL") : text::percent(plain);
            return true;
        case kDrive:
            out = text::percent(plain);
            return true;
        case kWowDepth: case kFlutDepth:
            out = plain <= -50.0f ? std::string("Off")
                : (std::fabs(plain) < 0.5f ? std::string(modelWords ? "MODEL" : "0 %") : text::printf1("%+.0f %%", plain));
            return true;
        case kInGain: case kOutGain: out = text::signedDb(plain); return true;
        case kStopTime:
            out = plain < 0.995f ? text::printf1("%.2f ms", plain) : (plain < 999.5f ? text::ms(plain) : text::seconds(plain * 0.001f));
            return true;
        case kHpfFreq: out = text::hz(plain); return true;
        default: return false;
    }
}

} // namespace vinyl_params
} // namespace auxiox

#endif // AUXIOX_VINYL_PARAMS_H

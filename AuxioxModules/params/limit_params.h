// limit_params.h - parameters of the LIMIT module (../dsp/limit.h), shared by every plugin.
//
// SPDX-License-Identifier: MIT
//
// See module_params.h for how bindings work. Ids are permanent once a plugin ships.
//
//   field      id           name         range                          default
//   kDrive     lim_drive    Lim Drive    0..24 dB                       0 dB
//   kCeiling   lim_ceiling  Lim Ceiling  -12..0 dB                      -0.3 dB
//   kRelease   lim_release  Lim Release  1..1000 ms (log)               100 ms
//   kMode      lim_mode     Lim Mode     Clip / Limit                   Limit
//   kOn        limit_on     Limit On     module power                   Off
//   kGr        lim_gr       Limit GR     display, dB 0..20 (written by the plugin)

#ifndef AUXIOX_LIMIT_PARAMS_H
#define AUXIOX_LIMIT_PARAMS_H

#include "module_params.h"
#include "../dsp/limit.h"

namespace auxiox {
namespace limit_params {

enum Field { kDrive, kCeiling, kRelease, kMode, kOn, kGr, kNumFields };
using Map = FieldMap<kNumFields>;

constexpr float kGrRange = 20.0f;   // the Limit GR display's range, dB

inline mpc::Param param(int f)
{
    using namespace mpc;
    switch (f)
    {
        case kDrive:   return floatParam ("lim_drive",   "Lim Drive",     0.0f, 24.0f, 0.0f, "", 1);
        case kCeiling: return floatParam ("lim_ceiling", "Lim Ceiling", -12.0f,  0.0f, -0.3f, "", 1);
        case kRelease: return logParam   ("lim_release", "Lim Release",   1.0f, 1000.0f, 100.0f, "", 0);
        case kMode:    return choiceParam("lim_mode",    "Lim Mode",    { "Clip", "Limit" }, 1);
        case kOn:      return boolParam  ("limit_on",    "Limit On",    false);
        case kGr:      return displayParam("lim_gr",     "Limit GR",      0.0f, kGrRange, 0.0f);
        default:       return mpc::Param();
    }
}

inline void declare(mpc::Plugin& p, Map& m, int first = 0, int last = kNumFields - 1)
{
    declareFields(p, m, param, first, last);
}

inline bool isDisplay(int f) { return f == kGr; }

inline LimitSettings settings(const mpc::Plugin& p, const Map& m)
{
    LimitSettings s;
    FieldReader<Map> r{ p, m };
    r.f(kDrive, s.drive);
    r.f(kCeiling, s.ceiling);
    r.f(kRelease, s.releaseMs);
    r.i(kMode, s.mode);
    r.b(kOn, s.enabled);
    return s;
}

inline bool format(int f, float plain, std::string& out)
{
    switch (f)
    {
        case kDrive:   out = plain < 0.05f ? std::string("0.0 dB") : text::printf1("+%.1f dB", plain); return true;
        case kCeiling: out = plain > -0.05f ? std::string("0.0 dB") : text::printf1("%.1f dB", plain); return true;
        case kRelease: out = text::ms(plain); return true;
        case kGr:      out = plain < 0.05f ? std::string("0.0 dB") : text::printf1("-%.1f dB", plain); return true;
        default:       return false;
    }
}

} // namespace limit_params
} // namespace auxiox

#endif // AUXIOX_LIMIT_PARAMS_H

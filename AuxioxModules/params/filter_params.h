// filter_params.h - parameters of the FILTER module (../dsp/filter.h), shared by every plugin.
//
// SPDX-License-Identifier: MIT
//
// See module_params.h for how bindings work. Field order here is the module's own; each plugin
// decides where the fields sit in its parameter list. Ids are permanent once a plugin ships.
//
//   field       id          name        range                          default
//   kKnob       flt_knob    Filter      0..10 (10 = open)              10
//   kResMode    flt_res     Resonance   None / Medium / High / Max         Medium
//   kOn         filter_on   Filter On   module power                   Off
//   kHz         flt_hz      Filter Hz   read-out of the cutoff (display, written by the plugin)

#ifndef AUXIOX_FILTER_PARAMS_H
#define AUXIOX_FILTER_PARAMS_H

#include "module_params.h"
#include "../dsp/filter.h"

namespace auxiox {
namespace filter_params {

enum Field { kKnob, kResMode, kOn, kHz, kNumFields };
using Map = FieldMap<kNumFields>;

inline mpc::Param param(int f)
{
    using namespace mpc;
    switch (f)
    {
        case kKnob:    return floatParam ("flt_knob",  "Filter",     0.0f, 10.0f, 10.0f, "", 1);
        case kResMode: return choiceParam("flt_res",   "Resonance", { "None", "Medium", "High", "Max" }, 1);
        case kOn:      return boolParam  ("filter_on", "Filter On", false);
        case kHz:      return displayParam("flt_hz",   "Filter Hz", 15.0f, 21400.0f, 21357.44f);
        default:       return Param();
    }
}

inline void declare(mpc::Plugin& p, Map& m, int first = 0, int last = kNumFields - 1)
{
    declareFields(p, m, param, first, last);
}

inline bool isDisplay(int f) { return f == kHz; }

inline FilterSettings settings(const mpc::Plugin& p, const Map& m)
{
    FilterSettings s;
    FieldReader<Map> r{ p, m };
    r.f(kKnob, s.knob);
    r.i(kResMode, s.resMode);
    r.b(kOn, s.enabled);
    return s;
}

// Value text; false = use the default text (choices, On/Off).
inline bool format(int f, float plain, std::string& out)
{
    switch (f)
    {
        case kKnob:   // the cutoff the knob sets (filter.h mapKnob); fully right is open (flat)
        {
            if (plain >= 9.995f) { out = "Open"; return true; }
            const double hz = 15.625 * std::pow(21357.44 / 15.625, plain * 0.1);
            out = hz >= 999.5 ? text::printf1(hz >= 9995.0 ? "%.1f kHz" : "%.2f kHz", hz * 0.001) : text::printf1("%.0f Hz", hz);
            return true;
        }
        case kHz:
            out = plain >= 999.5f ? text::printf1(plain >= 9995.0f ? "%.1f kHz" : "%.2f kHz", plain * 0.001)
                                  : text::printf1("%.0f Hz", plain);
            return true;
        default: return false;
    }
}

} // namespace filter_params
} // namespace auxiox

#endif // AUXIOX_FILTER_PARAMS_H

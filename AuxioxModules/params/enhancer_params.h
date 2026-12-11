// enhancer_params.h - parameters of the ENHANCE module (../dsp/enhancer.h), shared by every plugin.
//
// SPDX-License-Identifier: MIT
//
// See module_params.h for how bindings work. Field order here is the module's own (its 28
// controls, then the power switch); each plugin decides where the fields sit in its parameter
// list. Ids are permanent once a plugin ships.
//
//   field          id              name           range                     default   taper
//   kInput         en_input        Enh Input      -18..18 dB                0         linear
//   kOutput        en_output       Enh Output     -18..18 dB                0         linear
//   kXover1..4     en_xover1..4    Enh Xover 1..4 15.625..21357.437 Hz      90 / 500 / 2594 / 9310   log
//   kGainA..E      en_gain_a..e    Enh A..E Gain  0..48 (0 = Off)           0         linear
//   kWidthA..E     en_width_a..e   Enh A..E Width 0..3 (0 mono, 1 as is)    1         skew 0.631 (1 at mid)
//   kSoloA..E      en_solo_a..e    Enh A..E Solo  Off / On                  Off
//   kBypassA..E    en_bypass_a..e  Enh A..E Bypass Off / On                 Off
//   kPunch         en_punch        Enh Attack     0..5 ms                   3         linear
//   kDirect        en_direct       Enh Dry        -48..0 dB (-48 = Off)     0         linear
//   kOn            enh_on          Enh On         module power              Off
//
// Not exposed (MODULES.md): the Master and Width Master macros (they would move the five Band
// Gains / Widths together), the Trim button and the meters.
//
// Width: the MPC parameter is the plain width W with a power-law skew chosen so the knob centre is
// exactly W = 1 (W = 3 u^1.585, u = knob position); it stays within 0.05 of the quadratic knob
// law W = u + 2u^2, which also gives 1 at the centre.

#ifndef AUXIOX_ENHANCER_PARAMS_H
#define AUXIOX_ENHANCER_PARAMS_H

#include "module_params.h"
#include "../dsp/enhancer.h"

namespace auxiox {
namespace enhancer_params {

enum Field
{
    kInput, kOutput,
    kXover1, kXover2, kXover3, kXover4,
    kGainA, kGainB, kGainC, kGainD, kGainE,
    kWidthA, kWidthB, kWidthC, kWidthD, kWidthE,
    kSoloA, kSoloB, kSoloC, kSoloD, kSoloE,
    kBypassA, kBypassB, kBypassC, kBypassD, kBypassE,
    kPunch, kDirect,
    kOn,
    kNumFields
};
using Map = FieldMap<kNumFields>;

constexpr float kWidthSkew = 0.63092975f;   // log(1/2) / log(1/3): 3 * 0.5^(1/skew) = 1

inline mpc::Param param(int f)
{
    using namespace mpc;
    static const char* const xoId[4]   = { "en_xover1", "en_xover2", "en_xover3", "en_xover4" };
    static const char* const xoName[4] = { "Enh Xover 1", "Enh Xover 2", "Enh Xover 3", "Enh Xover 4" };
    static const char* const gainId[5]   = { "en_gain_a", "en_gain_b", "en_gain_c", "en_gain_d", "en_gain_e" };
    static const char* const gainName[5] = { "Enh A Gain", "Enh B Gain", "Enh C Gain", "Enh D Gain", "Enh E Gain" };
    static const char* const widthId[5]   = { "en_width_a", "en_width_b", "en_width_c", "en_width_d", "en_width_e" };
    static const char* const widthName[5] = { "Enh A Width", "Enh B Width", "Enh C Width", "Enh D Width", "Enh E Width" };
    static const char* const soloId[5]   = { "en_solo_a", "en_solo_b", "en_solo_c", "en_solo_d", "en_solo_e" };
    static const char* const soloName[5] = { "Enh A Solo", "Enh B Solo", "Enh C Solo", "Enh D Solo", "Enh E Solo" };
    static const char* const bypId[5]   = { "en_bypass_a", "en_bypass_b", "en_bypass_c", "en_bypass_d", "en_bypass_e" };
    static const char* const bypName[5] = { "Enh A Bypass", "Enh B Bypass", "Enh C Bypass", "Enh D Bypass", "Enh E Bypass" };

    if (f >= kXover1 && f <= kXover4)
    {
        const int i = f - kXover1;
        return logParam(xoId[i], xoName[i], (float)enh_detail::kXoverMinHz, (float)enh_detail::kXoverMaxHz,
                        (float)enh_detail::kXoverDefHz[i], "", 0);
    }
    if (f >= kGainA && f <= kGainE)   return floatParam(gainId[f - kGainA], gainName[f - kGainA], 0.0f, 48.0f, 0.0f, "", 1);
    if (f >= kWidthA && f <= kWidthE) return floatParam(widthId[f - kWidthA], widthName[f - kWidthA], 0.0f, 3.0f, 1.0f, "", 2, kWidthSkew);
    if (f >= kSoloA && f <= kSoloE)   return boolParam(soloId[f - kSoloA], soloName[f - kSoloA], false);
    if (f >= kBypassA && f <= kBypassE) return boolParam(bypId[f - kBypassA], bypName[f - kBypassA], false);
    switch (f)
    {
        case kInput:  return floatParam("en_input",  "Enh Input",  -18.0f, 18.0f, 0.0f, "", 1);
        case kOutput: return floatParam("en_output", "Enh Output", -18.0f, 18.0f, 0.0f, "", 1);
        case kPunch:  return floatParam("en_punch",  "Enh Attack",    0.0f,  5.0f, 3.0f, "", 1);
        case kDirect: return floatParam("en_direct", "Enh Dry", -48.0f,  0.0f, 0.0f, "", 1);
        case kOn:     return boolParam ("enh_on",    "Enh On", false);
        default:      return Param();
    }
}

inline void declare(mpc::Plugin& p, Map& m, int first = 0, int last = kNumFields - 1)
{
    declareFields(p, m, param, first, last);
}

inline bool isDisplay(int) { return false; }

// Monitor flags (module_params.h monitor::): any band soloed, while the module is on.
inline int monitorFlags(const mpc::Plugin& p, const Map& m)
{
    auto on = [&](int f) { return m.has(f) && p.get(m.index[f]) >= 0.5f; };
    if (!on(kOn)) return 0;
    for (int f = kSoloA; f <= kSoloE; ++f) if (on(f)) return monitor::kSolo;
    return 0;
}

// The header tag's clear: every band's solo off.
inline void clearMonitor(mpc::Plugin& p, const Map& m)
{
    for (int f = kSoloA; f <= kSoloE; ++f) if (m.has(f)) monitor::switchOff(p, m.index[f]);
}

inline EnhancerSettings settings(const mpc::Plugin& p, const Map& m)
{
    EnhancerSettings s;
    FieldReader<Map> r{ p, m };
    r.f(kInput, s.input);
    r.f(kOutput, s.output);
    for (int i = 0; i < 4; ++i) r.f(kXover1 + i, s.xover[i]);
    for (int b = 0; b < 5; ++b)
    {
        r.f(kGainA + b, s.gain[b]);
        r.f(kWidthA + b, s.width[b]);
        r.b(kSoloA + b, s.solo[b]);
        r.b(kBypassA + b, s.bypass[b]);
    }
    r.f(kPunch, s.punch);
    r.f(kDirect, s.direct);
    r.b(kOn, s.enabled);
    return s;
}

// Value text; false = use the default text (On/Off).
inline bool format(int f, float plain, std::string& out)
{
    if (f >= kXover1 && f <= kXover4) { out = text::hz(plain); return true; }
    if (f >= kGainA && f <= kGainE)
    {
        // dB added to the band's enhanced signal (its post-gain is Band Gain - 58 dB)
        out = plain < enh_detail::kGainOffBelow ? std::string("Off") : text::db(plain);
        return true;
    }
    if (f >= kWidthA && f <= kWidthE)
    {
        const double w = enh_detail::quantiseWidth(plain);
        out = w < 0.005 ? std::string("Mono") : text::printf1("\xC3\x97%.2f", w);   // "×1.00"
        return true;
    }
    switch (f)
    {
        case kInput:
        case kOutput: out = text::signedDb(plain); return true;
        case kPunch:  out = text::ms((float)enh_detail::quantisePunch(plain)); return true;
        case kDirect: out = plain <= enh_detail::kDirectOffDb ? std::string("Off") : text::db(plain); return true;
        default:      return false;
    }
}

} // namespace enhancer_params
} // namespace auxiox

#endif // AUXIOX_ENHANCER_PARAMS_H

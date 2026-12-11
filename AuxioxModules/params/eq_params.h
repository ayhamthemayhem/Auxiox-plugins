// eq_params.h - parameters of the EQ module (../dsp/eq.h), shared by every plugin.
//
// SPDX-License-Identifier: MIT
//
// See module_params.h for how bindings work. Field order is the module's own (its bands in signal order,
// then the power switch); each plugin decides where the fields sit in its parameter list. Ids are
// permanent once a plugin ships.
//
//   field          id             name        range                               default
//   kLowCut        eq_lc_hz       Low Cut     10..1000 Hz (log; 10 = Off)         Off
//   kLowCutSlope   eq_lc_slope    LC Slope    12 / 24 / 48 dB per octave          24 dB
//   kLowShelf      eq_ls_db       Low Shelf   -18..18 dB                          0 dB
//   kLowShelfHz    eq_ls_hz       LS Freq     20..1000 Hz (log)                   100 Hz
//   kLowMid        eq_lm_db       Low Mid     -18..18 dB                          0 dB
//   kLowMidHz      eq_lm_hz       LM Freq     40..2000 Hz (log)                   250 Hz
//   kLowMidQ       eq_lm_q        LM Q        0.3..10 (log)                       1.0
//   kMid           eq_md_db       Mid         -18..18 dB                          0 dB
//   kMidHz         eq_md_hz       Mid Freq    200..8000 Hz (log)                  1 kHz
//   kMidQ          eq_md_q        Mid Q       0.3..10 (log)                       1.0
//   kHighMid       eq_hm_db       High Mid    -18..18 dB                          0 dB
//   kHighMidHz     eq_hm_hz       HM Freq     1..16 kHz (log)                     4 kHz
//   kHighMidQ      eq_hm_q        HM Q        0.3..10 (log)                       1.0
//   kHighShelf     eq_hs_db       High Shelf  -18..18 dB                          0 dB
//   kHighShelfHz   eq_hs_hz       HS Freq     1..20 kHz (log)                     8 kHz
//   kHighCut       eq_hc_hz       High Cut    1..22 kHz (log; 22 kHz = Off)       Off
//   kHighCutSlope  eq_hc_slope    HC Slope    12 / 24 / 48 dB per octave          24 dB
//   kOn            eq_on          EQ On       module power                        On

#ifndef AUXIOX_EQ_PARAMS_H
#define AUXIOX_EQ_PARAMS_H

#include "module_params.h"
#include "../dsp/eq.h"

namespace auxiox {
namespace eq_params {

enum Field
{
    kLowCut, kLowCutSlope, kLowShelf, kLowShelfHz, kLowMid, kLowMidHz, kLowMidQ, kMid, kMidHz, kMidQ,
    kHighMid, kHighMidHz, kHighMidQ, kHighShelf, kHighShelfHz, kHighCut, kHighCutSlope, kOn,
    kNumFields
};
using Map = FieldMap<kNumFields>;

inline mpc::Param param(int f)
{
    using namespace mpc;
    const std::vector<std::string> slopes = { "12 dB", "24 dB", "48 dB" };
    switch (f)
    {
        case kLowCut:       return logParam   ("eq_lc_hz",    "Low Cut",     10.0f, 1000.0f, 10.0f, "", 0);
        case kLowCutSlope:  return choiceParam("eq_lc_slope", "LC Slope",    slopes, 1);
        case kLowShelf:     return floatParam ("eq_ls_db",    "Low Shelf",  -18.0f, 18.0f, 0.0f, "", 1);
        case kLowShelfHz:   return logParam   ("eq_ls_hz",    "LS Freq",     20.0f, 1000.0f, 100.0f, "", 0);
        case kLowMid:       return floatParam ("eq_lm_db",    "Low Mid",    -18.0f, 18.0f, 0.0f, "", 1);
        case kLowMidHz:     return logParam   ("eq_lm_hz",    "LM Freq",     40.0f, 2000.0f, 250.0f, "", 0);
        case kLowMidQ:      return logParam   ("eq_lm_q",     "LM Q",         0.3f, 10.0f, 1.0f, "", 2);
        case kMid:          return floatParam ("eq_md_db",    "Mid",        -18.0f, 18.0f, 0.0f, "", 1);
        case kMidHz:        return logParam   ("eq_md_hz",    "Mid Freq",   200.0f, 8000.0f, 1000.0f, "", 0);
        case kMidQ:         return logParam   ("eq_md_q",     "Mid Q",        0.3f, 10.0f, 1.0f, "", 2);
        case kHighMid:      return floatParam ("eq_hm_db",    "High Mid",   -18.0f, 18.0f, 0.0f, "", 1);
        case kHighMidHz:    return logParam   ("eq_hm_hz",    "HM Freq",   1000.0f, 16000.0f, 4000.0f, "", 0);
        case kHighMidQ:     return logParam   ("eq_hm_q",     "HM Q",         0.3f, 10.0f, 1.0f, "", 2);
        case kHighShelf:    return floatParam ("eq_hs_db",    "High Shelf", -18.0f, 18.0f, 0.0f, "", 1);
        case kHighShelfHz:  return logParam   ("eq_hs_hz",    "HS Freq",   1000.0f, 20000.0f, 8000.0f, "", 0);
        case kHighCut:      return logParam   ("eq_hc_hz",    "High Cut",  1000.0f, 22000.0f, 22000.0f, "", 0);
        case kHighCutSlope: return choiceParam("eq_hc_slope", "HC Slope",    slopes, 1);
        case kOn:           return boolParam  ("eq_on",       "EQ On",       true);
        default:            return mpc::Param();
    }
}

inline void declare(mpc::Plugin& p, Map& m, int first = 0, int last = kNumFields - 1)
{
    declareFields(p, m, param, first, last);
}

inline bool isDisplay(int) { return false; }

inline EqSettings settings(const mpc::Plugin& p, const Map& m)
{
    EqSettings s;
    FieldReader<Map> r{ p, m };
    r.f(kLowCut, s.lowCutHz);       r.i(kLowCutSlope, s.lowCutSlope);
    r.f(kLowShelf, s.lowShelfDb);   r.f(kLowShelfHz, s.lowShelfHz);
    r.f(kLowMid, s.lowMidDb);       r.f(kLowMidHz, s.lowMidHz);     r.f(kLowMidQ, s.lowMidQ);
    r.f(kMid, s.midDb);             r.f(kMidHz, s.midHz);           r.f(kMidQ, s.midQ);
    r.f(kHighMid, s.highMidDb);     r.f(kHighMidHz, s.highMidHz);   r.f(kHighMidQ, s.highMidQ);
    r.f(kHighShelf, s.highShelfDb); r.f(kHighShelfHz, s.highShelfHz);
    r.f(kHighCut, s.highCutHz);     r.i(kHighCutSlope, s.highCutSlope);
    r.b(kOn, s.enabled);
    return s;
}

// Value text; false = use the default text (choices, On/Off).
inline bool format(int f, float plain, std::string& out)
{
    switch (f)
    {
        case kLowCut:   out = eq_detail::lowCutOff(plain) ? std::string("Off") : text::hz(plain); return true;
        case kHighCut:  out = eq_detail::highCutOff(plain) ? std::string("Off") : text::hz(plain); return true;
        case kLowShelfHz: case kLowMidHz: case kMidHz: case kHighMidHz: case kHighShelfHz:
            out = text::hz(plain); return true;
        case kLowShelf: case kLowMid: case kMid: case kHighMid: case kHighShelf:
            out = text::signedDb(plain); return true;
        case kLowMidQ: case kMidQ: case kHighMidQ:
            out = text::printf1(plain < 9.995f ? "%.2f" : "%.1f", plain); return true;
        default: return false;
    }
}

} // namespace eq_params
} // namespace auxiox

#endif // AUXIOX_EQ_PARAMS_H

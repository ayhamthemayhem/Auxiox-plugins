// module_params.h - how an Auxiox module's parameters are shared between plugins.
//
// SPDX-License-Identifier: MIT
//
// Every module in ../dsp has a binding next to it here (<module>_params.h) that holds, once:
//   - its parameter descriptors (id, name, range, default) as numbered *fields*,
//   - the conversion from parameter values to the module's Settings struct,
//   - the on-screen value text for each field.
//
// A plugin declares the fields it wants, in ITS OWN permanent parameter order, and keeps a
// FieldMap from field to parameter index. Different plugins can therefore give the same module
// different parameter numbers, and a module that gains a field later is appended at the end of
// each plugin's list (parameter order is permanent) without disturbing the others.
//
//   auxiox::filter_params::Map filterMap_;
//   filter_params::declare(*this, filterMap_);                  // in the constructor
//   filter_.setSettings(filter_params::settings(*this, filterMap_));   // when parameters move
//   int f = filterMap_.field(index); if (f >= 0) return filter_params::format(f, plain, out);
//
// settings() only reads mapped fields; unmapped ones keep the Settings struct's defaults. It
// does not allocate, so it is safe on the audio thread.

#ifndef AUXIOX_MODULE_PARAMS_H
#define AUXIOX_MODULE_PARAMS_H

#include "mpc_plugin.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace auxiox {

template <int N>
struct FieldMap
{
    static constexpr int kNumFields = N;
    int index[N];

    FieldMap() { for (int& i : index) i = -1; }
    bool has(int f) const { return f >= 0 && f < N && index[f] >= 0; }
    // The field a parameter index belongs to, or -1.
    int field(int paramIndex) const
    {
        for (int f = 0; f < N; ++f) if (index[f] == paramIndex) return f;
        return -1;
    }
};

// Declares fields first..last (inclusive) of a binding, in order, and records their indices.
template <class Map, class ParamFn>
inline void declareFields(mpc::Plugin& p, Map& m, ParamFn param, int first, int last)
{
    for (int f = first; f <= last; ++f) m.index[f] = p.addParam(param(f));
}

// Reads mapped fields into a Settings struct; unmapped fields are left untouched.
template <class Map>
struct FieldReader
{
    const mpc::Plugin& p;
    const Map& m;
    void f(int field, float& dst) const { if (m.has(field)) dst = p.get(m.index[field]); }
    void f(int field, double& dst) const { if (m.has(field)) dst = (double)p.get(m.index[field]); }
    void i(int field, int& dst) const { if (m.has(field)) dst = (int)std::lround(p.get(m.index[field])); }
    void b(int field, bool& dst) const { if (m.has(field)) dst = p.get(m.index[field]) >= 0.5f; }
};

// Monitor states that change what the whole plugin outputs (listen / solo / mute / stop). Each
// module reports its own as flags (<module>_params.h monitorFlags()); a plugin turns them into one
// read-out, so its skin can show a header tag on every page, and clears them all with one tap
// (<module>_params.h clearMonitor()).
namespace monitor {
enum : int { kListen = 1, kSolo = 2, kMute = 4, kStop = 8, kAll = 15 };

// The header tag's code: the plugin lists its monitor sources (DISTORT LISTEN, ECHO SOLO, ...) in
// chain order; the code is the first active one (1..n) plus n for every further active one
// ("VINYL LISTEN +2"), or 0 when none is. Codes run 0..n * n.
inline int tagCode(const bool* active, int n)
{
    int first = 0, count = 0;
    for (int i = 0; i < n; ++i)
        if (active[i]) { if (first == 0) first = i + 1; ++count; }
    return first == 0 ? 0 : first + n * (count - 1);
}

// The tag's text for a code, from the plugin's source names ("Vinyl Listen +2", or "-").
inline std::string tagText(int code, const char* const* names, int n)
{
    if (code <= 0 || code > n * n) return "-";
    std::string s = names[(code - 1) % n];
    const int more = (code - 1) / n;
    if (more > 0) { s += " +"; s += (char)('0' + more); }
    return s;
}

// Sets a bool (Off) or choice (its first choice) parameter to 0 if it is not already, and tells
// the host. Audio-thread safe (it is what the display read-outs do).
inline void switchOff(mpc::Plugin& p, int index)
{
    if (index < 0 || index >= p.numParams() || std::lround(p.get(index)) == 0) return;
    p.set(index, 0.0f);
    p.notifyHostParameterChanged(index);
}
} // namespace monitor

// A read-only parameter that the plugin itself writes (meters, read-outs).
inline mpc::Param displayParam(const char* id, const char* name, float lo, float hi, float def)
{
    mpc::Param p = mpc::floatParam(id, name, lo, hi, def, "", 1);
    p.automatable = false;
    return p;
}

// Shared value-text helpers, so every module and plugin formats the same way.
namespace text {

inline std::string printf1(const char* f, double v) { char b[40]; std::snprintf(b, sizeof b, f, v); return b; }
inline std::string signedDb(float v)   { return std::fabs(v) < 0.05f ? "0.0 dB" : printf1("%+.1f dB", v); }
inline std::string db(float v)         { return std::fabs(v) < 0.05f ? "0.0 dB" : printf1("%.1f dB", v); }
inline std::string percent(float v)    { return printf1("%.0f %%", v); }
inline std::string percent1(float v)   { return printf1("%.1f %%", v); }
inline std::string ms(float v)         { return printf1(v < 9.95f ? "%.1f ms" : "%.0f ms", v); }
inline std::string seconds(float v)    { return printf1(v < 0.995f ? "%.2f s" : "%.1f s", v); }
inline std::string hz(float v)
{
    if (v >= 999.5f) return printf1(v >= 9995.0f ? "%.1f kHz" : "%.2f kHz", v * 0.001);
    return printf1(v < 99.95f ? "%.1f Hz" : "%.0f Hz", v);
}
inline std::string plain1(float v)     { return printf1("%.1f", v); }

} // namespace text

} // namespace auxiox

#endif // AUXIOX_MODULE_PARAMS_H

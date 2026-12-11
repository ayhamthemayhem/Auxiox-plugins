// tape.h - Auxiox TAPE module (shared by every Auxiox plugin): a two-track 1/4-inch tape machine
// (record electronics -> tape -> repro head -> playback electronics) with its tape echo.
//
// SPDX-License-Identifier: MIT
//
// Everything runs in double precision, except the three sample rings (float).
// Signal flow, both channels, in block order. The result is that of a per-sample
// implementation (FeedBack loop included), but each stage runs over a sub-block (see CPU below):
//
//   x ─► dry-align ring (D0) ──────────────────────────────────────────────┐ power crossfade
//   x * gIn + kIn * echo + hum(pre) ─► PRE-THD (p = 2: even) ─► pre-in bell ─► AM ─► WOW delay
//     ─► subsonic HP3 * mid ─► HF band clipper ─► band clipper 1 ─► band clipper 2 ─► phase all-pass
//     ─► head EQ, post EQ 1-4 ─► + hiss + hum(post) ─► POST-THD (p = 1) ─► output clipper
//     ─► + modulation noise ─► output HP shelf / LP ─► CCIR emphasis (NAB: flat)            = y
//   echo  LP3(y) * gFb ─► echo ring (one per channel) ─► FeedBack: back into the record input
//                                                       Slap:     added to y at the output
//   out = (y + kOut * echo) * gOut
//
// Speed x Bias x Monitor select one of five fixed models; Flux moves the
// input / output gains and the band-clipper thresholds and gains along per-model curves.
//
// Latency: the wow line's nominal delay D0 = round(128 fs / 96000) (59 at 44.1 kHz, 64 at 48 kHz),
// constant. The dry path (power crossfade, fully off) is the input delayed by D0, so off is
// bit-exact delayed and the crossfade is phase-aligned.
//
// Design notes (some of them follow from the module contract):
//   * Link I/O: a DSP module cannot move Playback Level, so the link is applied as its effective
//     value: with Link on, the output gain uses Playback Level - Record Level, held to the
//     control's -18..18 dB range (Record Level then drives the tape at constant output;
//     Playback Level stays an independent trim on top).
//   * Smoothing: the 8 gain targets slew geometrically at 400 dB/s with a floor of
//     -100 dB (a target below the floor snaps to it from there, so 0 is reached exactly). The
//     echo LP coefficients and the delay use one-pole smoothing, 20 ms.
//   * Model switches (Speed, Bias, Monitor, CCIR/NAB, Analog) crossfade for 20 ms between the
//     running engine and a copy of it that carries the new model; the copy runs unheard
//     for 5 ms first, so stages the old model did not use settle before they are heard. Filter
//     states sit in fixed slots by role, so every stage keeps its own state across the switch.
//     Stereo spread changes update the coefficients in place.
//   * Delay Type (FeedBack / Slap) moves the echo between input and output with a 20 ms ramp.
//   * Every fade (power, model, delay type) is a smoothstep of a linear ramp: no slope kinks,
//     and stages that start from rest are weighted ~0 while their first transient decays.
//   * No separate transport fade: the module's power fade does that job. It weights the output
//     crossfade and the echo writes; the state is cleared on power-on. After a power-on from
//     fully off the fade-in waits D0 samples, until the cleared wow line holds signal, so neither
//     the output nor the echo ever carries an onset step.
//   * Modulation noise: A1 = band-pass 17.3 Hz Q 0.6, B = low-pass 10 Hz Q 0.707; path A has
//     no second smoothing filter after A1 (unity).
//   * Output HP shelf of order 2 = two first-order low shelves, each with half the LF gain.
//   * Phase all-pass: used in the Repro models, not in Input (electronics only).
//   * Mains: 60 Hz by default, with a 50 Hz option.
//   * Sine oscillators renormalise once per sub-block with k = (3 - |z|^2) / 2 (a per-sample
//     k = 2 - |z|^2 would be only marginally stable).
//   * DC blocker: a first-order high-pass at 3 Hz ends the engine. The odd clippers turn
//     the pre-THD's even harmonics into a little DC (about -62 dBFS for a 0 dBFS
//     sine) that the output HP shelf only lowers by 12 dB. -0.1 dB at 20 Hz.
//
// CPU: per channel about 12 biquads, 11 first-order sections, 5 soft clippers and 2 THD shapers.
// Every stage runs over a sub-block of up to 32 samples with both channels in one loop (the
// samples of a sub-block pipeline instead of waiting on a 25-stage chain); flat filters are
// skipped; noise / hum / echo are skipped when off (an echo that was on keeps running until its
// line has emptied); the soft clippers have no data-dependent branches and use a Newton inverse
// cube root. Coefficients are recomputed only when the model or the echo low-pass changes.

#ifndef AUXIOX_TAPE_H
#define AUXIOX_TAPE_H

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace auxiox {

struct TapeSettings
{
    float recordDb   = 0.0f;      // Record Level, dB, -18..18
    float playbackDb = 0.0f;      // Playback Level, dB, -18..18
    bool  linkIO     = true;      // Link I/O: Record Level changes are compensated at the output
    int   speed      = 1;         // 0 = 7.5 ips, 1 = 15 ips
    int   bias       = 1;         // 0 = Nominal, 1 = Over
    int   monitor    = 1;         // 0 = Input (electronics only), 1 = Repro (tape)
    float flux       = 25.0f;     // 0..100 (state 0..1000), shown in nWb/m
    float wowFlutter = 50.0f;     // 0..100; 50 = the nominal machine, above exaggerates
    float noiseDb    = 0.0f;      // -41..0 dB; <= -40 = Off. Hiss, modulation noise, hum
    float delayMs    = 133.0f;    // 1..500 ms
    float delayLevel = 0.0f;      // 0..100 %, echo send (0 = no echo)
    int   delayType  = 0;         // 0 = FeedBack, 1 = Slap
    float lowPassHz  = 3500.0f;   // echo-path low-pass, 200..16000 Hz
    int   emphasis   = 1;         // 0 = CCIR, 1 = NAB (flat)
    bool  analog     = true;      // false: both THD stages off
    float stereoDev  = 0.01f;     // 0..0.1, L/R component spread
    int   mains      = 0;         // hum: 0 = 60 Hz, 1 = 50 Hz
    bool  enabled    = false;     // module power
};

namespace tape_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr int    kRing = 512;                // wow and dry-align rings (512 allows > 96 kHz)
constexpr int    kRingMask = kRing - 1;
constexpr double kOffDb = -140.0;            // gains at or below this are 0
constexpr double kSlewDbPerS = 400.0;        // geometric gain slew
constexpr double kFloor = 1e-5;              // -100 dB
constexpr double kSmoothMs = 20.0;           // echo LP / delay one-pole
constexpr double kPowerMs = 30.0;
constexpr double kModelFadeMs = 20.0;
constexpr double kModelPreMs = 5.0;           // the new engine runs unheard first (start-up transients)
constexpr double kTypeFadeMs = 20.0;
constexpr double kMaxDelayMs = 500.0;

inline double gainDb(double db) { return db <= kOffDb ? 0.0 : std::pow(10.0, db / 20.0); }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
// Fade weight from a linear ramp 0..1: smoothstep, zero slope at both ends (no kinks; a stage
// that starts from rest in a crossfade is weighted ~0 while its first transient decays).
inline double smooth(double p) { return p * p * (3.0 - 2.0 * p); }

// ---- model data --------------------------------------------------------------------------
enum SplitType { kBand = 0, kLow = 1, kHigh = 2, kSplit3 = 3 };

struct Bq5 { double f, q, g0, g1, g2; };                          // analog-prototype biquad, dB
struct Wt  { double gainDb, fSub, gSub, fLow, gLow, fHf, gHf; };  // THD weighting shelves
struct Thd { Wt w; double e, kDb, nDb; int p; };                  // THD stage
struct Hum { double levelDb, lpF, lpQ, hpF, hpQ, h2Db, h4Db; };   // hum generator
struct Clp { double f, q, thrDb; int n; double a, gainDb; int type; };   // split + soft clipper

struct Model
{
    bool   tape;                      // false: the Input monitor (electronics only)
    Thd    pre;
    double bellF, bellDb, bellQ;      // pre-in bell
    Bq5    head;                      // head EQ ("mag")
    double subF, subQ, midDb;         // subsonic HP3 and the mid gain after it
    double wowRate, wowDb, wow1Db;
    double amRate, amDb;
    Clp    hf, b1, b2;                // b1 / b2 threshold and gain come from the Flux curves
    Bq5    post[4];
    double hissDb; Bq5 hiss1, hiss2;
    Hum    humPre, humPost;
    Thd    postThd;
    double outThrDb; int outN;        // output clipper
    double modADb, modBDb;            // modulation noise
    double ohpF, ohpLfDb; int ohpOrder;
    double olpF;
    double trimDb;
};

constexpr Bq5 kFlat = { 1000.0, 0.7, 0.0, 0.0, 0.0 };
constexpr double kNo = -200.0;        // "off" level

// 0 = 15 ips / Nominal (A), 1 = 15 / Over (B), 2 = 7.5 / Nominal (C), 3 = 7.5 / Over (D), 4 = Input.
constexpr Model kModels[5] = {
    { true,
      { { -18.1, 288.4, 0.0, 180.0, 6.0, 3592.5, 12.0 }, -0.5, -15.0, -15.2, 2 },
      20000.0, 0.0, 4.5,
      { 55.0, 0.99, 3.0, 3.0, 0.0 },
      27.0, 0.9, -0.5,
      2.0, -10.0, -19.9,
      8250.0, -80.0,
      { 20000.0, 0.7, -26.0, 6, 0.0, 0.0, kSplit3 },
      { 260.0, 9.85, 0.0, 2, 0.0, 0.0, kHigh },
      { 120.0, 1.2, 0.0, 4, 1.0, 0.0, kLow },
      { { 100.0, 0.9, 0.0, -0.6, 0.0 }, { 4500.0, 0.6, 0.0, 1.5, 0.0 }, { 16522.0, 1.369, 0.0, 1.6, 0.5 },
        { 80.0, 0.4, 0.0, 0.0, 0.0 } },
      -59.5, { 460.0, 0.29, 12.0, 0.0, 0.0 }, { 18141.0, 0.2, 0.0, 0.0, 0.0 },
      { -66.0, 45.0, 0.5, 5.0, 2.0, -70.0, -70.0 },
      { -102.7, 2000.0, 0.871, 5.0, 1.919, -70.0, 20.9 },
      { { -18.1, 128.5, 0.0, 180.0, 12.0, 15455.6, 0.0 }, 0.5, -9.0, -24.0, 1 },
      -9.5, 2,
      -23.0, 0.0,
      27.0, -12.0, 2,
      20500.0,
      0.4 },
    { true,
      { { -18.1, 288.4, 0.0, 180.0, 0.0, 3592.5, 12.0 }, -0.5, -15.0, -15.2, 2 },
      20000.0, 0.0, 4.5,
      { 55.0, 0.99, 3.0, 3.0, 0.0 },
      40.0, 0.9, -0.5,
      2.0, -10.0, -19.9,
      8250.0, -80.0,
      { 20000.0, 0.7, -26.0, 6, 0.0, 0.0, kSplit3 },
      { 250.0, 9.85, 0.0, 3, 0.0, 0.0, kHigh },
      { 120.0, 1.2, 0.0, 4, 1.0, 0.0, kLow },
      { { 100.0, 0.9, 0.0, -0.6, 0.0 }, { 4500.0, 0.6, 0.0, 1.0, 0.0 }, { 16402.0, 1.369, 0.0, 1.6, 0.5 },
        { 80.0, 0.4, 0.0, 0.0, 0.0 } },
      -61.0, { 460.0, 0.29, 12.0, 0.0, 0.0 }, { 8086.0, 0.2, 0.0, 1.1, -60.0 },
      { -66.0, 45.0, 0.5, 5.0, 2.0, -70.0, -70.0 },
      { -102.7, 2000.0, 0.871, 5.0, 1.919, -70.0, 20.9 },
      { { -18.1, 128.5, 0.0, 180.0, 0.0, 2959.4, 24.0 }, 0.5, -9.0, -24.0, 1 },
      -10.0, 4,
      -23.0, 0.0,
      27.0, -12.0, 2,
      20500.0,
      0.5 },
    { true,
      { { -10.5, 288.4, 0.0, 180.0, 0.0, 3592.5, -24.0 }, -0.5, -15.0, -18.0, 2 },
      20000.0, 0.0, 4.5,
      { 32.0, 0.8, 3.8, 3.8, 0.0 },
      30.0, 0.9, -0.7,
      2.0, -10.0, -19.9,
      8250.0, -80.0,
      { 9072.0, 0.7, -26.0, 2, 0.0, 1.0, kSplit3 },
      { 366.0, 9.85, 0.0, 2, 0.0, 0.0, kHigh },
      { 120.0, 1.2, 0.0, 2, 1.0, 0.0, kLow },
      { { 50.0, 0.99, 0.0, -2.3, 0.0 }, { 4500.0, 0.61, 0.0, 0.7, 0.0 }, { 16522.0, 1.369, 0.0, 0.0, 0.0 },
        { 70.0, 0.4, 0.3, 0.3, 0.5 } },
      -72.1, { 460.0, 0.29, 12.0, 12.0, 2.0 }, { 1909.0, 0.2, 0.0, 0.0, -3.0 },
      { -60.0, 72.0, 0.5, 5.0, 2.0, -70.0, -70.0 },
      { -102.7, 2000.0, 0.871, 5.0, 1.919, -70.0, 20.9 },
      { { -9.8, 128.5, 0.0, 90.0, -6.0, 3000.0, -3.0 }, 0.5, -9.0, -18.0, 1 },
      -11.0, 2,
      -23.0, 0.0,
      27.0, -6.0, 1,
      12000.0,
      -0.1 },
    { true,
      { { -10.5, 288.4, 0.0, 180.0, 0.0, 3592.5, -24.0 }, -0.5, -15.0, -18.0, 2 },
      20000.0, 0.0, 4.5,
      { 32.0, 0.8, 4.3, 4.3, 0.0 },
      31.0, 0.9, -0.7,
      2.0, -10.0, -19.9,
      8250.0, -80.0,
      { 9062.0, 0.7, -26.0, 2, 0.0, 1.0, kSplit3 },
      { 386.0, 9.85, 0.0, 3, 0.0, 0.0, kHigh },
      { 120.0, 1.2, 0.0, 6, 1.0, 0.0, kLow },
      { { 50.0, 0.99, 0.0, -2.0, 0.0 }, { 4500.0, 0.61, 0.0, 1.0, 0.0 }, { 16522.0, 1.369, 0.0, 0.0, 0.0 },
        { 70.0, 0.4, 0.0, 0.0, 0.0 } },
      -72.1, { 460.0, 0.29, 12.0, 12.0, 2.0 }, { 1909.0, 0.2, 0.0, 0.0, -3.0 },
      { -60.0, 72.0, 0.5, 5.0, 2.0, -70.0, -70.0 },
      { -102.7, 2000.0, 0.871, 5.0, 1.919, -70.0, 20.9 },
      { { -9.8, 128.5, 0.0, 90.0, -12.0, 3000.0, 12.0 }, 0.5, -9.0, -18.0, 1 },
      -11.5, 3,
      -23.0, 0.0,
      20.0, -6.1, 1,
      10750.0,
      0.2 },
    // Input monitor: tape stages off (THD norms, band clippers, AM, modulation noise).
    { false,
      { { 0.0, 288.4, 0.0, 180.0, 0.0, 3592.5, 0.0 }, -0.5, -15.0, kNo, 2 },
      18794.0, 7.0, 3.4,
      kFlat,
      10.0, 0.57, 0.0,
      2.0, -60.0, -19.9,
      8250.0, kNo,
      { 20000.0, 0.7, 100.0, 0, 0.0, 0.0, kSplit3 },
      { 260.0, 9.85, 100.0, 0, 0.0, 0.0, kHigh },
      { 120.0, 1.2, 100.0, 0, 0.0, 0.0, kLow },
      { kFlat, kFlat, kFlat, kFlat },
      -76.9, { 210.0, 0.699, 0.0, 0.0, 0.0 }, { 2009.0, 0.23, 0.0, 0.0, 0.0 },
      { -76.9, 1064.0, 0.709, 8.0, 2.0, -9.8, -54.3 },
      { kNo, 2000.0, 0.871, 5.0, 1.919, -70.0, 20.9 },
      { { 0.0, 128.5, 0.0, 180.0, 0.0, 15455.6, 0.0 }, 0.5, -9.0, kNo, 1 },
      3.0, 2,
      kNo, kNo,
      24.0, -4.5, 1,
      20500.0,
      0.0 },
};

constexpr int kInputModel = 4;
inline int modelIndex(int speed, int bias, int monitor)
{
    if (monitor == 0) return kInputModel;
    return speed == 1 ? (bias == 0 ? 0 : 1) : (bias == 0 ? 2 : 3);
}
// Flux model: 0 7.5/Nom, 1 7.5/Over, 2 15/Nom, 3 15/Over (also Input).
inline int fluxModelIndex(int speed, int bias, int monitor) { return monitor == 0 ? 3 : 2 * speed + bias; }

// ---- Flux curves -----------------------------------------------------------------------------
constexpr double kFluxX[9]   = { 0, 250, 350, 430, 500, 650, 800, 950, 1000 };
constexpr double kFluxNwb[9] = { 150, 185, 250, 320, 370, 520, 640, 800, 1020 };
enum FluxRow { kFIn, kFOut, kFB2Thr, kFB1Thr, kFB2Gain, kFB1Gain };
constexpr double kFlux[4][6][9] = {
    { { -9.5, -7.5, -4.5, -2.5, -1, 2, 4, 6, 8 },
      { 9.5, 7.5, 4.5, 2.5, 1.5, -1.5, -3.5, -5.5, -7.5 },
      { -15, -16, -17, -17.5, -18, -19, -19, -19, -19 },
      { -14, -15, -16, -16.5, -17, -18, -19, -19, -19 },
      { 0, 1.5, 2.5, 3, 3.5, 4, 4, 4, 4 },
      { 0, 0.7, 1.3, 1.7, 2, 2.5, 3, 3, 3 } },
    { { -9.5, -7.5, -4.5, -2.5, -1.5, 2.5, 4.5, 6.5, 8.5 },
      { 9.5, 7.5, 4.5, 2.5, 1.5, -1.5, -3.5, -5.5, -7.5 },
      { -13, -15, -18, -19, -20, -21, -22, -22, -22 },
      { -11, -15, -15, -15, -15, -16, -17, -18, -18 },
      { 0, 0, 1, 1.5, 2, 2.2, 2.5, 2.5, 2.5 },
      { 0, 0.7, 0.75, 1.25, 1.5, 1.75, 2, 2, 2 } },
    { { -7, -5, -2, 0, 1, 4, 6, 8, 10 },
      { 7, 5, 2, 0, -1, -4, -6, -8, -10 },
      { -14, -15, -15.5, -16, -16, -17, -17, -18, -18 },
      { -12, -13, -14, -15, -16, -16, -17, -17, -18 },
      { 0, 0, 1.5, 2.5, 3, 3, 3.5, 4, 4 },
      { 0, 0.5, 1.5, 2, 2.5, 2.5, 3, 3, 3.5 } },
    { { -7, -5, -2, 0, 1, 4, 6, 8, 10 },
      { 7, 5, 2, 0, -1, -4, -6, -8, -10 },
      { -13, -14.3, -15, -15, -16.3, -17, -17, -17, -17 },
      { -11, -14, -14, -14, -14, -15, -15, -15, -15 },
      { 0, 0, 1, 1.5, 2, 2.5, 2.5, 3, 3 },
      { 0, 0, 0.5, 0.75, 1.2, 1.5, 1.5, 2, 2 } },
};

inline double fluxCurve(const double (&y)[9], double s)
{
    s = clampd(s, 0.0, 1000.0);
    for (int i = 1; i < 9; ++i)
        if (s <= kFluxX[i]) return y[i - 1] + (y[i] - y[i - 1]) * (s - kFluxX[i - 1]) / (kFluxX[i] - kFluxX[i - 1]);
    return y[8];
}
// The Flux control (0..100) shown in nWb/m.
inline double fluxNwbm(double flux) { return fluxCurve(kFluxNwb, 10.0 * flux); }

// ---- CCIR emphasis: f, Q (fs <= 65 kHz), Q (> 65 kHz), G0, G1, G2 (<= 65k), G2 (> 65k)
struct Emph { double f, q, qHi, g0, g1, g2, g2Hi; };
constexpr Emph kCcir15[3] = { { 8000.0, 0.7, 0.8, 0.8, 6.0, 4.5, 4.0 },
                              { 50.0, 0.4, 0.4, 3.1, -0.6, 0.25, 0.25 },
                              { 900.0, 0.7, 0.7, 0.3, -0.7, 0.4, 0.4 } };
constexpr Emph kCcir75[3] = { { 2600.0, 0.3, 0.3, 2.2, -1.2, 2.35, 2.6 },
                              { 40.0, 0.4, 0.4, 5.2, 0.7, -1.1, -1.1 },
                              { 900.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0 } };

// ---- Wow & Flutter law -----------------------------------------------------------------------
struct WowLaw { double W, S2, rateMul; };
inline WowLaw wowLaw(double d)
{
    d = clampd(d, 0.0, 100.0);
    if (d <= 50.0) return { d / 50.0, 1.0, 1.0 };
    const double r = d / 50.0 - 1.0, rp = std::pow(r, 0.1);
    return { 1.0 + rp * (std::pow(10.0, 30.0 / 20.0) - 1.0), 1.0 + rp * (std::pow(10.0, 19.9 / 20.0) - 1.0), 1.0 + 9.0 * r };
}

// ---- filters -----------------------------------------------------------------------------------
inline double warp(double f, double fs) { return std::tan(kPi * clampd(f, 1.0, 0.49 * fs) / fs); }

struct Bq { double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; };   // a0 = 1
struct Bs { double z1 = 0.0, z2 = 0.0; };                                  // transposed DF-II state
inline double run(const Bq& c, Bs& s, double x)
{
    const double y = c.b0 * x + s.z1;
    s.z1 = c.b1 * x - c.a1 * y + s.z2;
    s.z2 = c.b2 * x - c.a2 * y;
    return y;
}

// Analog-prototype biquad: H(s) = (gH s^2/w^2 + gB s/(w Q) + gL) / (s^2/w^2 + s/(w Q) + 1),
// bilinear, pre-warped at f. Linear gains.
inline Bq protoLin(double f, double q, double gL, double gB, double gH, double fs)
{
    const double K = warp(f, fs), KQ = K / q, K2 = K * K, ia0 = 1.0 / (1.0 + KQ + K2);
    Bq c;
    c.b0 = (gH + gB * KQ + gL * K2) * ia0;
    c.b1 = 2.0 * (gL * K2 - gH) * ia0;
    c.b2 = (gH - gB * KQ + gL * K2) * ia0;
    c.a1 = 2.0 * (K2 - 1.0) * ia0;
    c.a2 = (1.0 - KQ + K2) * ia0;
    return c;
}
// The same from a dB row; false (and identity) when all three gains are 0 dB.
inline bool proto(Bq& c, const Bq5& p, double fMul, double fs)
{
    if (p.g0 == 0.0 && p.g1 == 0.0 && p.g2 == 0.0) { c = Bq(); return false; }
    c = protoLin(p.f * fMul, p.q, gainDb(p.g0), gainDb(p.g1), gainDb(p.g2), fs);
    return true;
}
// Peaking EQ (RBJ analog prototype, bilinear pre-warped at f) for the pre-in bell.
inline Bq peaking(double f, double db, double q, double fs)
{
    const double A = std::pow(10.0, db / 40.0), K = warp(f, fs), K2 = K * K;
    const double ia0 = 1.0 / (1.0 + K / (A * q) + K2);
    Bq c;
    c.b0 = (1.0 + A * K / q + K2) * ia0;
    c.b1 = 2.0 * (K2 - 1.0) * ia0;
    c.b2 = (1.0 - A * K / q + K2) * ia0;
    c.a1 = c.b1;
    c.a2 = (1.0 - K / (A * q) + K2) * ia0;
    return c;
}

// All-passes. A1 runs as a lattice, A2 in transposed DF-II.
struct Ap2 { double a1 = 0.0, a2 = 0.0; };
inline double ap1Coef(double f, double fs) { const double K = warp(f, fs); return (K - 1.0) / (K + 1.0); }
inline Ap2 ap2Coef(double f, double q, double fs)
{
    const double K = warp(f, fs), KQ = K / q, K2 = K * K, ia0 = 1.0 / (1.0 + KQ + K2);
    return { 2.0 * (K2 - 1.0) * ia0, (1.0 - KQ + K2) * ia0 };
}
inline double runAp1(double c, double& s, double x) { const double v = x - c * s, ap = s + c * v; s = v; return ap; }
inline double runAp2(const Ap2& a, Bs& s, double x)
{
    const double y = a.a2 * x + s.z1;
    s.z1 = a.a1 * (x - y) + s.z2;
    s.z2 = x - a.a2 * y;
    return y;
}

// First-order shelf from an all-pass: H = (gDC + gNy)/2 + (gDC - gNy)/2 * A1.
struct Shelf { double c = 0.0, kS = 1.0, kD = 0.0; };
inline Shelf shelf(double f, double gDC, double gNy, double fs) { return { ap1Coef(f, fs), 0.5 * (gDC + gNy), 0.5 * (gDC - gNy) }; }
inline double runShelf(const Shelf& k, double& s, double x) { return k.kS * x + k.kD * runAp1(k.c, s, x); }

// ---- nonlinear stages ------------------------------------------------------------------------
// v^(-1/3) for 1 <= v <= 1e30: a float bit-level estimate and three Newton steps (relative
// error < 1e-9; 2.5x faster than 1 / cbrt and much faster on 32-bit ARM).
inline double invCbrt(double v)
{
    const float f = (float)v;
    uint32_t i;
    std::memcpy(&i, &f, sizeof i);
    i = 0x54a2fa8cu - i / 3u;
    float y0;
    std::memcpy(&y0, &i, sizeof y0);
    double y = (double)y0;
    const double v3 = v * (1.0 / 3.0);
    y *= 4.0 / 3.0 - v3 * y * y * y;
    y *= 4.0 / 3.0 - v3 * y * y * y;
    y *= 4.0 / 3.0 - v3 * y * y * y;
    return y;
}

// Soft clipper: h * (T^n / (T^n + m^n))^(1/n) = h (1 + (m/T)^n)^(-1/n), m = |(1-a) h + a|h||.
// Integer orders by multiplication and sqrt / invCbrt. No data-dependent branches (a
// small-signal shortcut costs more in branch misses than it saves on real material).
struct Clip { int n = 0; double a = 0.0; };
inline Clip makeClip(int n, double a) { Clip c; c.n = n < 0 ? 0 : n; c.a = a; return c; }
inline double softclip(double h, double invT, const Clip& k)
{
    const double m = k.a == 0.0 ? std::fabs(h) : std::fabs((1.0 - k.a) * h + k.a * std::fabs(h));
    double q = m * invT;
    q = q < 1e5 ? q : 1e5;                                // keeps q^6 finite
    switch (k.n)
    {
        case 0: return h;
        case 1: return h / (1.0 + q);
        case 2: return h / std::sqrt(1.0 + q * q);
        case 3: return h * invCbrt(1.0 + q * q * q);
        case 4: { const double q2 = q * q; return h / std::sqrt(std::sqrt(1.0 + q2 * q2)); }
        case 6: { const double q3 = q * q * q; return h * invCbrt(std::sqrt(1.0 + q3 * q3)); }
        default: return h * std::pow(1.0 + std::pow(q, (double)k.n), -1.0 / (double)k.n);
    }
}

// Asymmetric THD stage: w = weighting(x); thd = N w [(1-|E|) Xp + E Xm - (E + 1 - |E|)].
// Only one of Xp / Xm depends on w for a given sign (the other is its small-signal value X0),
// so the stage costs one division (p = 1) or one sqrt and one division (p = 2) per sample.
struct ThdK
{
    bool on = false;
    int p = 1;
    double g = 1.0, K = 1.0, sK = 1.0, K2 = 1.0;
    double pa = 0.0, pc = 0.0, ma = 0.0, mc = 0.0;   // w >= 0: w (pa X + pc); w < 0: w (ma X + mc)
    bool won[3] = { false, false, false };          // weighting shelves by role: sub, low, HF (fixed
    Shelf w[3];                                      // slots, so a model switch keeps each state's role)
};
inline void designThd(ThdK& k, const Thd& t, bool analog, double fs)
{
    const double N = analog ? gainDb(t.nDb) : 0.0;
    k = ThdK();
    k.on = N > 0.0;
    const double E = clampd(t.e, -0.5, 0.5), aE = std::fabs(E), K = gainDb(t.kDb);
    k.p = t.p == 1 ? 1 : 2;
    k.K = K; k.sK = std::sqrt(K); k.K2 = K * K;
    const double X0 = k.p == 1 ? 1.0 : 1.0 / k.sK, C = E + 1.0 - aE;
    k.pa = N * (1.0 - aE); k.pc = N * (E * X0 - C);
    k.ma = N * E;          k.mc = N * ((1.0 - aE) * X0 - C);
    const double G = gainDb(t.w.gainDb);
    k.won[0] = t.w.gSub != 0.0; k.w[0] = shelf(t.w.fSub, gainDb(t.w.gSub), 1.0, fs);
    k.won[1] = t.w.gLow != 0.0; k.w[1] = shelf(t.w.fLow, gainDb(t.w.gLow), 1.0, fs);
    k.won[2] = t.w.gHf != 0.0;  k.w[2] = shelf(t.w.fHf, 1.0, gainDb(t.w.gHf), fs);
    k.g = G;                                          // folded into the first active shelf
    for (int i = 0; i < 3; ++i) if (k.won[i]) { k.w[i].kS *= G; k.w[i].kD *= G; k.g = 1.0; break; }
}

// Fixed-seed LCG: uniform in about +-0.418.
inline double rnd(uint32_t& r)
{
    r = r * 0x9E3779u + 1u;
    return (double)(int32_t)r * 1.946917e-10;
}

// Sine oscillator: complex rotator. Renormalised once per sub-block (normalise(), with
// k = (3 - |z|^2) / 2) rather than every sample: the drift per sample is ~1e-16.
struct Rot
{
    double re = 1.0, im = 0.0, c = 1.0, s = 0.0, hz = 0.0;
    void set(double f, double fs) { hz = f; const double w = 2.0 * kPi * f / fs; c = std::cos(w); s = std::sin(w); }
    void reset() { re = 1.0; im = 0.0; }
    inline double tick() { const double r = re * c - im * s; im = re * s + im * c; re = r; return im; }
    void normalise() { const double k = 1.5 - 0.5 * (re * re + im * im); re *= k; im *= k; }
};

// ---- one engine: coefficients and state ----------------------------------------------------------
constexpr int kSub = 32;              // samples per sub-block: every stage runs over a sub-block,
                                      // both channels in one loop (the echo's shortest delay, 1 ms,
                                      // is longer, so the FeedBack loop stays sample-exact)
constexpr double kDcHz = 3.0;         // DC blocker at the end of the engine

struct ChK { double subC = 0.0, hfC = 0.0; Ap2 subA, hfA; Bq head; };   // per channel (stereo spread)
struct BandK { bool on = false; int type = kHigh; double c = 0.0; Ap2 A; Clip clip; };

struct Coefs
{
    int model = -1; bool analog = true; int emphasis = 1;
    ThdK pre, post;
    bool bellOn = false; Bq bell;
    double aAM = 0.0;
    ChK ch[2];
    bool headOn = false;
    double gHP = 0.5;                                  // 0.5 (HP3) * mid gain
    bool hfOn = false; Clip hfClip; double hfInvT = 1.0, hfG = 1.0;
    BandK band[2];
    bool phOn = false; Ap2 ph;
    bool eqOn[4] = { false, false, false, false }; Bq eq[4];      // post EQ 1-4 (fixed slots)
    bool hissOn[2] = { false, false }; Bq hiss[2];
    Bq humPreHp, humPreLp, humPostHp, humPostLp;
    double humPreC2 = 0.0, humPreC4 = 0.0, humPostC2 = 0.0, humPostC4 = 0.0;
    Clip outClip; double outInvT = 1.0;
    Bq modA1, modB;
    int nHp = 1; Shelf out[3];                         // [0], [1] output HP shelf sections, [2] LP
    bool emphOn[3] = { false, false, false }; Bq emph[3];
    Shelf dc;
    // noise gains (Noise control x model levels)
    double hissG = 0.0, modAG = 0.0, modBG = 0.0, humPreG = 0.0, humPostG = 0.0;
};

inline void designChannels(Coefs& C, double dev, double fs)
{
    const Model& M = kModels[C.model];
    for (int ch = 0; ch < 2; ++ch)
    {
        const double m = ch == 0 ? 1.0 - dev : 1.0 + dev;   // L low, R high
        ChK& K = C.ch[ch];
        K.subC = ap1Coef(M.subF * m, fs);
        K.subA = ap2Coef(M.subF * m, M.subQ, fs);
        K.hfC = ap1Coef(M.hf.f * m, fs);
        K.hfA = ap2Coef(M.hf.f * m, M.hf.q, fs);
        C.headOn = proto(K.head, M.head, m, fs);
    }
}

inline void setNoise(Coefs& C, double nr, double fs)
{
    const Model& M = kModels[C.model];
    const double ns = nr * std::sqrt(fs / 96000.0);
    C.hissG = ns * gainDb(M.hissDb);
    C.modAG = ns * gainDb(M.modADb);
    C.modBG = ns * gainDb(M.modBDb);
    C.humPreG = nr * gainDb(M.humPre.levelDb);
    C.humPostG = nr * gainDb(M.humPost.levelDb);
}

inline BandK designBand(const Clp& b, double fs)
{
    BandK k;
    k.on = b.n > 0; k.type = b.type; k.c = ap1Coef(b.f, fs); k.A = ap2Coef(b.f, b.q, fs); k.clip = makeClip(b.n, b.a);
    return k;
}

inline void designEngine(Coefs& C, int model, bool analog, int emphasis, double dev, double nr, double fs)
{
    const Model& M = kModels[model];
    C = Coefs();
    C.model = model; C.analog = analog; C.emphasis = emphasis;
    designThd(C.pre, M.pre, analog, fs);
    designThd(C.post, M.postThd, analog, fs);
    C.bellOn = M.bellDb != 0.0;
    if (C.bellOn) C.bell = peaking(M.bellF, M.bellDb, M.bellQ, fs);
    C.aAM = M.tape ? gainDb(M.amDb) : 0.0;
    designChannels(C, dev, fs);
    C.gHP = 0.5 * gainDb(M.midDb);
    C.hfOn = M.hf.n > 0;
    C.hfClip = makeClip(M.hf.n, M.hf.a);
    C.hfInvT = 1.0 / gainDb(M.hf.thrDb);
    C.hfG = gainDb(M.hf.gainDb);
    C.band[0] = designBand(M.b1, fs);
    C.band[1] = designBand(M.b2, fs);
    C.phOn = M.tape;
    C.ph = ap2Coef(100.0, 1.0, fs);
    for (int k = 0; k < 4; ++k) C.eqOn[k] = proto(C.eq[k], M.post[k], 1.0, fs);
    C.hissOn[0] = proto(C.hiss[0], M.hiss1, 1.0, fs);
    C.hissOn[1] = proto(C.hiss[1], M.hiss2, 1.0, fs);
    C.humPreHp  = protoLin(M.humPre.hpF, M.humPre.hpQ, 0.0, 0.0, 1.0, fs);
    C.humPreLp  = protoLin(M.humPre.lpF, M.humPre.lpQ, 1.0, 0.0, 0.0, fs);
    C.humPostHp = protoLin(M.humPost.hpF, M.humPost.hpQ, 0.0, 0.0, 1.0, fs);
    C.humPostLp = protoLin(M.humPost.lpF, M.humPost.lpQ, 1.0, 0.0, 0.0, fs);
    C.humPreC2 = gainDb(M.humPre.h2Db);   C.humPreC4 = gainDb(M.humPre.h4Db);
    C.humPostC2 = gainDb(M.humPost.h2Db); C.humPostC4 = gainDb(M.humPost.h4Db);
    C.outClip = makeClip(M.outN, 0.0);
    C.outInvT = 1.0 / gainDb(M.outThrDb);
    C.modA1 = protoLin(std::sqrt(10.0 * 30.0), 0.6, 0.0, 1.0, 0.0, fs);
    C.modB  = protoLin(10.0, 0.70710678118654752, 1.0, 0.0, 0.0, fs);
    C.nHp = M.ohpOrder < 1 ? 1 : (M.ohpOrder > 2 ? 2 : M.ohpOrder);
    for (int k = 0; k < C.nHp; ++k) C.out[k] = shelf(M.ohpF, gainDb(M.ohpLfDb / C.nHp), 1.0, fs);
    C.out[2] = shelf(M.olpF, 1.0, 0.0, fs);
    if (emphasis == 0)
    {
        const Emph* t = (model == 2 || model == 3) ? kCcir75 : kCcir15;
        const bool hi = fs > 65000.0;
        for (int k = 0; k < 3; ++k)
        {
            const Bq5 b = { t[k].f, hi ? t[k].qHi : t[k].q, t[k].g0, t[k].g1, hi ? t[k].g2Hi : t[k].g2 };
            C.emphOn[k] = proto(C.emph[k], b, 1.0, fs);
        }
    }
    C.dc = shelf(kDcHz, 0.0, 1.0, fs);
    setNoise(C, nr, fs);
}

struct ChS
{
    double preW[3] = { 0, 0, 0 }, postW[3] = { 0, 0, 0 }, out[3] = { 0, 0, 0 }, bandS[2] = { 0, 0 };
    double subS = 0.0, hfS = 0.0, dcS = 0.0;
    Bs bell, subA, hfA, bandA[2], ph, head, eq[4], hiss[2], modA1, modB, emph[3];
    uint32_t rng = 1u;
    float wow[kRing] = {};
};
struct EngS { ChS ch[2]; Bs humPreHp, humPreLp, humPostHp, humPostLp; };

// Per-sample values of one sub-block, shared by both channels and both engines.
struct Block
{
    int n = 0, w0 = 0;                // length; wow / dry ring write index at its first sample
    bool noise = false;
    double dly[kSub], am[kSub], tri[kSub], gB[2][kSub], iT[2][kSub];
};

// ---- stages over a sub-block, both channels (states are copied to locals for the loop) ----------
inline void bqBlock(const Bq& c0, const Bq& c1, Bs& s0, Bs& s1, double* v0, double* v1, int n)
{
    const Bq k0 = c0, k1 = c1;
    Bs a = s0, b = s1;
    for (int i = 0; i < n; ++i) { v0[i] = run(k0, a, v0[i]); v1[i] = run(k1, b, v1[i]); }
    s0 = a; s1 = b;
}
inline void shelfBlock(const Shelf& c, double& s0, double& s1, double* v0, double* v1, int n)
{
    const Shelf k = c;
    double a = s0, b = s1;
    for (int i = 0; i < n; ++i) { v0[i] = runShelf(k, a, v0[i]); v1[i] = runShelf(k, b, v1[i]); }
    s0 = a; s1 = b;
}
inline double thdShape(const ThdK& k, double w)
{
    const double aw = std::fabs(w);
    const double X = k.p == 1 ? k.K / (k.K + 2.0 * aw) : k.sK / std::sqrt(k.K2 + 2.0 * aw * aw);
    const bool pos = w >= 0.0;                            // selects, not branches
    const double a = pos ? k.pa : k.ma, c = pos ? k.pc : k.mc;
    return w * (a * X + c);
}
inline void thdBlock(const ThdK& K, double* st0, double* st1, double* v0, double* v1, int n)
{
    const ThdK k = K;
    double a0 = st0[0], b0 = st0[1], c0 = st0[2], a1 = st1[0], b1 = st1[1], c1 = st1[2];
    for (int i = 0; i < n; ++i)
    {
        double w0 = k.g * v0[i], w1 = k.g * v1[i];
        if (k.won[0]) { w0 = runShelf(k.w[0], a0, w0); w1 = runShelf(k.w[0], a1, w1); }
        if (k.won[1]) { w0 = runShelf(k.w[1], b0, w0); w1 = runShelf(k.w[1], b1, w1); }
        if (k.won[2]) { w0 = runShelf(k.w[2], c0, w0); w1 = runShelf(k.w[2], c1, w1); }
        v0[i] += thdShape(k, w0);
        v1[i] += thdShape(k, w1);
    }
    st0[0] = a0; st0[1] = b0; st0[2] = c0; st1[0] = a1; st1[1] = b1; st1[2] = c1;
}
// Scalar form of one THD stage (the tests use it): returns the harmonics to add to v.
inline double thdStage(const ThdK& k, double* st, double v)
{
    double w = k.g * v;
    for (int i = 0; i < 3; ++i) if (k.won[i]) w = runShelf(k.w[i], st[i], w);
    return thdShape(k, w);
}
// Band clipper: y = rest + g * softclip(band).
inline void bandBlock(const BandK& K, ChS& S0, ChS& S1, int idx, double* v0, double* v1, const double* g, const double* iT, int n)
{
    const BandK k = K;
    if (k.type == kBand)
    {
        Bs a = S0.bandA[idx], b = S1.bandA[idx];
        for (int i = 0; i < n; ++i)
        {
            const double x0 = v0[i], x1 = v1[i], p0 = runAp2(k.A, a, x0), p1 = runAp2(k.A, b, x1);
            v0[i] = 0.5 * (x0 + p0) + g[i] * softclip(0.5 * (x0 - p0), iT[i], k.clip);
            v1[i] = 0.5 * (x1 + p1) + g[i] * softclip(0.5 * (x1 - p1), iT[i], k.clip);
        }
        S0.bandA[idx] = a; S1.bandA[idx] = b;
        return;
    }
    const double sg = k.type == kLow ? -1.0 : 1.0;        // Low: negated all-pass, clip the low band
    double a = S0.bandS[idx], b = S1.bandS[idx];
    for (int i = 0; i < n; ++i)
    {
        const double x0 = v0[i], x1 = v1[i], p0 = sg * runAp1(k.c, a, x0), p1 = sg * runAp1(k.c, b, x1);
        v0[i] = 0.5 * (x0 + p0) + g[i] * softclip(0.5 * (x0 - p0), iT[i], k.clip);
        v1[i] = 0.5 * (x1 + p1) + g[i] * softclip(0.5 * (x1 - p1), iT[i], k.clip);
    }
    S0.bandS[idx] = a; S1.bandS[idx] = b;
}

// One engine over a sub-block, both channels: v = the record input (incl. echo) in, y out.
inline void runEngine(const Coefs& C, EngS& E, const Block& B, double (*v)[kSub])
{
    const int n = B.n;
    ChS& S0 = E.ch[0];
    ChS& S1 = E.ch[1];
    double* v0 = v[0];
    double* v1 = v[1];
    double hPost[kSub];
    if (C.humPreG != 0.0)                                            // hum, pre-tape
    {
        const Bq hp = C.humPreHp, lp = C.humPreLp;
        Bs a = E.humPreHp, b = E.humPreLp;
        for (int i = 0; i < n; ++i)
        {
            const double t = B.tri[i];
            const double h = C.humPreG * run(lp, b, run(hp, a, t + C.humPreC2 * std::fabs(t) + C.humPreC4 * t * t));
            v0[i] += h; v1[i] += h;
        }
        E.humPreHp = a; E.humPreLp = b;
    }
    const bool hasPost = C.humPostG != 0.0;
    if (hasPost)                                                     // hum, post-tape
    {
        const Bq hp = C.humPostHp, lp = C.humPostLp;
        Bs a = E.humPostHp, b = E.humPostLp;
        for (int i = 0; i < n; ++i)
        {
            const double t = B.tri[i];
            hPost[i] = C.humPostG * run(lp, b, run(hp, a, t + C.humPostC2 * std::fabs(t) + C.humPostC4 * t * t));
        }
        E.humPostHp = a; E.humPostLp = b;
    }
    if (C.pre.on) thdBlock(C.pre, S0.preW, S1.preW, v0, v1, n);    // PRE-THD
    if (C.bellOn) bqBlock(C.bell, C.bell, S0.bell, S1.bell, v0, v1, n);
    if (C.aAM != 0.0)                                                // AM
        for (int i = 0; i < n; ++i) { const double m = 1.0 + C.aAM * B.am[i]; v0[i] *= m; v1[i] *= m; }
    {                                                                // wow delay
        float* r0 = S0.wow;
        float* r1 = S1.wow;
        for (int i = 0; i < n; ++i)
        {
            const int w = (B.w0 - i) & kRingMask;
            r0[w] = (float)v0[i]; r1[w] = (float)v1[i];
            const double d = B.dly[i];
            const int di = (int)d, j = (w + di) & kRingMask, k = (j + 1) & kRingMask;
            const double f = d - (double)di;
            v0[i] = (double)r0[j] + f * (double)(r0[k] - r0[j]);
            v1[i] = (double)r1[j] + f * (double)(r1[k] - r1[j]);
        }
    }
    {                                                                // subsonic HP3 * mid
        const ChK k0 = C.ch[0], k1 = C.ch[1];
        const double g = C.gHP;
        double s0 = S0.subS, s1 = S1.subS;
        Bs a0 = S0.subA, a1 = S1.subA;
        for (int i = 0; i < n; ++i)
        {
            const double x0 = v0[i], x1 = v1[i];
            v0[i] = g * (runAp2(k0.subA, a0, x0) - runAp1(k0.subC, s0, x0));
            v1[i] = g * (runAp2(k1.subA, a1, x1) - runAp1(k1.subC, s1, x1));
        }
        S0.subS = s0; S1.subS = s1; S0.subA = a0; S1.subA = a1;
    }
    if (C.hfOn)                                                      // HF band clipper
    {
        const ChK k0 = C.ch[0], k1 = C.ch[1];
        const Clip cl = C.hfClip;
        const double iT = C.hfInvT, g = C.hfG;
        double s0 = S0.hfS, s1 = S1.hfS;
        Bs a0 = S0.hfA, a1 = S1.hfA;
        for (int i = 0; i < n; ++i)
        {
            const double x0 = v0[i], x1 = v1[i];
            const double p0 = runAp1(k0.hfC, s0, x0), q0 = runAp2(k0.hfA, a0, x0);
            const double p1 = runAp1(k1.hfC, s1, x1), q1 = runAp2(k1.hfA, a1, x1);
            v0[i] = 0.5 * (p0 + q0) + g * softclip(0.5 * (q0 - p0), iT, cl);
            v1[i] = 0.5 * (p1 + q1) + g * softclip(0.5 * (q1 - p1), iT, cl);
        }
        S0.hfS = s0; S1.hfS = s1; S0.hfA = a0; S1.hfA = a1;
    }
    if (C.band[0].on) bandBlock(C.band[0], S0, S1, 0, v0, v1, B.gB[0], B.iT[0], n);
    if (C.band[1].on) bandBlock(C.band[1], S0, S1, 1, v0, v1, B.gB[1], B.iT[1], n);
    if (C.phOn)                                                      // phase all-pass
    {
        const Ap2 A = C.ph;
        Bs a = S0.ph, b = S1.ph;
        for (int i = 0; i < n; ++i) { v0[i] = runAp2(A, a, v0[i]); v1[i] = runAp2(A, b, v1[i]); }
        S0.ph = a; S1.ph = b;
    }
    if (C.headOn) bqBlock(C.ch[0].head, C.ch[1].head, S0.head, S1.head, v0, v1, n);   // EQ bank
    for (int k = 0; k < 4; ++k) if (C.eqOn[k]) bqBlock(C.eq[k], C.eq[k], S0.eq[k], S1.eq[k], v0, v1, n);
    double n2[2][kSub];
    if (B.noise)                                                     // hiss and post hum
    {
        const Bq h0 = C.hiss[0], h1 = C.hiss[1];
        const bool on0 = C.hissOn[0], on1 = C.hissOn[1];
        const double g = C.hissG;
        uint32_t r0 = S0.rng, r1 = S1.rng;
        Bs a0 = S0.hiss[0], b0 = S0.hiss[1], a1 = S1.hiss[0], b1 = S1.hiss[1];
        for (int i = 0; i < n; ++i)
        {
            double p = rnd(r0);
            n2[0][i] = rnd(r0);
            double q = rnd(r1);
            n2[1][i] = rnd(r1);
            if (on0) { p = run(h0, a0, p); q = run(h0, a1, q); }
            if (on1) { p = run(h1, b0, p); q = run(h1, b1, q); }
            const double hp = hasPost ? hPost[i] : 0.0;
            v0[i] += g * p + hp;
            v1[i] += g * q + hp;
        }
        S0.rng = r0; S1.rng = r1;
        S0.hiss[0] = a0; S0.hiss[1] = b0; S1.hiss[0] = a1; S1.hiss[1] = b1;
    }
    if (C.post.on) thdBlock(C.post, S0.postW, S1.postW, v0, v1, n);   // POST-THD
    {                                                                // output clipper + modulation noise
        const Clip cl = C.outClip;
        const double iT = C.outInvT;
        if (B.noise && (C.modAG != 0.0 || C.modBG != 0.0))
        {
            const Bq fa = C.modA1, fb = C.modB;
            const double ga = C.modAG, gb = C.modBG;
            Bs a0 = S0.modA1, b0 = S0.modB, a1 = S1.modA1, b1 = S1.modB;
            for (int i = 0; i < n; ++i)
            {
                const double y0 = v0[i], y1 = v1[i];
                v0[i] = softclip(y0, iT, cl) + y0 * (ga * run(fa, a0, n2[0][i]) + gb * run(fb, b0, n2[0][i]));
                v1[i] = softclip(y1, iT, cl) + y1 * (ga * run(fa, a1, n2[1][i]) + gb * run(fb, b1, n2[1][i]));
            }
            S0.modA1 = a0; S0.modB = b0; S1.modA1 = a1; S1.modB = b1;
        }
        else
            for (int i = 0; i < n; ++i) { v0[i] = softclip(v0[i], iT, cl); v1[i] = softclip(v1[i], iT, cl); }
    }
    for (int k = 0; k < C.nHp; ++k) shelfBlock(C.out[k], S0.out[k], S1.out[k], v0, v1, n);    // output HP shelf
    shelfBlock(C.out[2], S0.out[2], S1.out[2], v0, v1, n);
    for (int k = 0; k < 3; ++k) if (C.emphOn[k]) bqBlock(C.emph[k], C.emph[k], S0.emph[k], S1.emph[k], v0, v1, n);   // CCIR emphasis
    shelfBlock(C.dc, S0.dcS, S1.dcS, v0, v1, n);
}

} // namespace tape_detail

// -----------------------------------------------------------------------------------------------
class TapeMachine
{
public:
    void prepare(double sampleRate, int maxBlockSize = 512)
    {
        using namespace tape_detail;
        (void)maxBlockSize;                                   // processed in sub-blocks of kSub
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        d0_ = (int)std::lround(128.0 * fs_ / 96000.0);
        if (d0_ < 1) d0_ = 1;
        if (d0_ > kRing / 2) d0_ = kRing / 2;
        up_ = std::pow(10.0, kSlewDbPerS / (20.0 * fs_));
        down_ = 1.0 / up_;
        pSm_ = std::exp(-1.0 / (0.001 * kSmoothMs * fs_));
        powerStep_ = 1.0 / (0.001 * kPowerMs * fs_);
        xfStep_ = 1.0 / (0.001 * kModelFadeMs * fs_);
        kStep_ = 1.0 / (0.001 * kTypeFadeMs * fs_);
        const int need = (int)std::ceil(kMaxDelayMs * 0.001 * fs_) + 8;
        int n = 1024;
        while (n < need) n <<= 1;
        for (int ch = 0; ch < 2; ++ch) echo_[ch].assign((size_t)n, 0.0f);
        eMask_ = n - 1;
        eMax_ = (double)(n - 4);
        idleLen_ = n + 2 + kSub;
        echoDirty_ = false;
        coef_[0].model = coef_[1].model = -1;                 // force a redesign at this rate
        dev_ = nrSet_ = lpSet_ = -1.0;
        wowRot_.hz = amRot_.hz = -1.0;
        applySettings(true);
        echoDirty_ = true;
        clearState();
        std::memset(dry_, 0, sizeof dry_);
        w_ = 0;
        snapAll();
        power_ = s_.enabled ? 1.0 : 0.0;
        holdOff_ = 0;
    }

    void setSettings(const TapeSettings& s)
    {
        const bool wasEnabled = s_.enabled;
        s_ = s;
        applySettings(false);
        if (s_.enabled && !wasEnabled && power_ <= 0.0)       // start clean; fade in once the wow
        {                                                     // line holds signal (no onset step)
            clearState();
            snapAll();
            holdOff_ = d0_ + 2;
        }
    }

    void reset()
    {
        echoDirty_ = true;
        clearState();
        std::memset(dry_, 0, sizeof dry_);
        w_ = 0;
        snapAll();
        power_ = s_.enabled ? 1.0 : 0.0;
        holdOff_ = 0;
    }

    int latency() const { return d0_; }

    // Read-outs (screens, tests).
    int    model() const { return coef_[cur_].model; }       // 0 15/Nom, 1 15/Over, 2 7.5/Nom, 3 7.5/Over, 4 Input
    double fluxNwbm() const { return s_.monitor == 0 ? 185.0 : tape_detail::fluxNwbm(s_.flux); }
    double wowDepthSamples() const { return t_[kWow]; }     // peak deviation of the wow delay (target)
    double wowRateHz() const { return wowRot_.hz; }
    double inputGainDb() const { return 20.0 * std::log10(t_[kGIn]); }
    double outputGainDb() const { return 20.0 * std::log10(t_[kGOut]); }
    double delaySamples() const { return et_[kED]; }
    bool   echoRunning() const { return echoActive_; }
    bool   crossfading() const { return xfading_; }

    void process(float* left, float* right, int numFrames)
    {
        using namespace tape_detail;
        const double target = s_.enabled ? 1.0 : 0.0;
        if (power_ == 0.0 && target == 0.0)                   // off: the input delayed by D0
        {
            float* io[2] = { left, right };
            for (int i = 0; i < numFrames; ++i)
            {
                const int r = (w_ + d0_) & kRingMask;
                for (int ch = 0; ch < 2; ++ch) { const float x = io[ch][i]; io[ch][i] = dry_[ch][r]; dry_[ch][w_] = x; }
                w_ = (w_ - 1) & kRingMask;
            }
            return;
        }
        int done = 0;
        while (done < numFrames)
        {
            int n = numFrames - done;
            if (n > kSub) n = kSub;
            if (echoActive_)                                  // reads must reach only earlier sub-blocks
            {
                const int lim = (int)std::fmin(ec_[kED], et_[kED]) - 2;
                if (n > lim) n = lim < 1 ? 1 : lim;
            }
            subBlock(left + done, right + done, n, target);
            done += n;
        }
    }

private:
    enum { kGIn, kGOut, kGFb, kIT1, kIT2, kGB1, kGB2, kWow, kNumG };
    enum { kEC1, kEA1, kEA2, kED, kNumE };
    using Buf = double[2][tape_detail::kSub];

    void subBlock(float* left, float* right, int n, double target)
    {
        using namespace tape_detail;
        Block& B = blk_;
        B.n = n; B.w0 = w_; B.noise = noiseOn_;
        // Per-sample shared values: smoothed gains, wow (one tape for both channels), AM, mains.
        const double maxD = (double)(kRing - 3);
        for (int i = 0; i < n; ++i)
        {
            if (!gSettled_) stepGains();
            gIn_[i] = g_[kGIn]; gOut_[i] = g_[kGOut]; gFb_[i] = g_[kGFb];
            B.gB[0][i] = g_[kGB1]; B.gB[1][i] = g_[kGB2]; B.iT[0][i] = g_[kIT1]; B.iT[1][i] = g_[kIT2];
            const double d = (double)d0_ + g_[kWow] * wowRot_.tick();
            B.dly[i] = d < 1.0 ? 1.0 : (d > maxD ? maxD : d);
            B.am[i] = amRot_.tick();
            tri_ += triDir_ * triStep_;
            if (tri_ >= 1.0) { tri_ = 2.0 - tri_; triDir_ = -1.0; }
            else if (tri_ <= -1.0) { tri_ = -2.0 - tri_; triDir_ = 1.0; }
            B.tri[i] = tri_;
        }
        wowRot_.normalise();
        amRot_.normalise();

        // Input and the dry-align ring (read D0 back, then write).
        float* io[2] = { left, right };
        for (int i = 0; i < n; ++i)
        {
            const int w = (w_ - i) & kRingMask, r = (w + d0_) & kRingMask;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float x = io[ch][i];
                x_[ch][i] = (double)x;
                dryB_[ch][i] = (double)dry_[ch][r];
                dry_[ch][w] = x;
            }
        }

        // Echo read and the record input.
        if (echoActive_)
        {
            for (int i = 0; i < n; ++i)
            {
                if (!eSettled_) stepEcho();
                if (kIn_ != kInT_ || kOut_ != kOutT_) stepTypeRamp();
                eC1_[i] = ec_[kEC1]; eA1_[i] = ec_[kEA1]; eA2_[i] = ec_[kEA2];
                kInB_[i] = smooth(kIn_); kOutB_[i] = smooth(kOut_);
                const double d = ec_[kED];
                const int di = (int)d;
                const double f = d - (double)di;
                const int j = (wE_ - i + di) & eMask_, k = (j + 1) & eMask_;
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float* b = echo_[ch].data();
                    e_[ch][i] = (double)b[j] + f * (double)(b[k] - b[j]);
                    y_[ch][i] = gIn_[i] * x_[ch][i] + kIn_ * e_[ch][i];
                }
            }
        }
        else
            for (int i = 0; i < n; ++i) for (int ch = 0; ch < 2; ++ch) { e_[ch][i] = 0.0; y_[ch][i] = gIn_[i] * x_[ch][i]; }

        // The engine; during a model change also the previous one, crossfaded.
        if (xfading_)
        {
            for (int i = 0; i < n; ++i) { yo_[0][i] = y_[0][i]; yo_[1][i] = y_[1][i]; }
            runEngine(coef_[1 - cur_], eng_[1 - cur_], B, yo_);
        }
        runEngine(coef_[cur_], eng_[cur_], B, y_);
        if (xfading_)
        {
            for (int i = 0; i < n; ++i)
            {
                const double x = xf_ <= 0.0 ? 0.0 : smooth(xf_ < 1.0 ? xf_ : 1.0);
                for (int ch = 0; ch < 2; ++ch) y_[ch][i] = yo_[ch][i] + (y_[ch][i] - yo_[ch][i]) * x;
                xf_ += xfStep_;
            }
            if (xf_ >= 1.0) { xf_ = 1.0; xfading_ = false; }
        }

        // The module's power ramp (30 ms; after a cold start it waits until the wow line is full).
        for (int i = 0; i < n; ++i)
        {
            if (power_ != target)
            {
                if (holdOff_ > 0 && target > power_) --holdOff_;
                else power_ = power_ < target ? std::fmin(target, power_ + powerStep_) : std::fmax(target, power_ - powerStep_);
            }
            pwB_[i] = power_;
        }

        // Echo send: LP3(y) * gFb, written one sample later. The power fade weights the
        // writes, as a transport fade would: an echo never repeats a cold-start onset.
        if (echoActive_)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                float* b = echo_[ch].data();
                double send = send_[ch], s1 = e1s_[ch];
                Bs s2 = e2s_[ch];
                for (int i = 0; i < n; ++i)
                {
                    b[(wE_ - i) & eMask_] = (float)send;
                    const Ap2 a = { eA1_[i], eA2_[i] };
                    const double yv = y_[ch][i];
                    const double fade = pwB_[i] >= 1.0 ? 1.0 : smooth(pwB_[i]);
                    send = 0.5 * (runAp1(eC1_[i], s1, yv) + runAp2(a, s2, yv)) * gFb_[i] * fade;
                }
                send_[ch] = send; e1s_[ch] = s1; e2s_[ch] = s2;
            }
            wE_ = (wE_ - n) & eMask_;
            if (t_[kGFb] > 0.0 || g_[kGFb] > 0.0) echoIdle_ = idleLen_;
            else if ((echoIdle_ -= n) <= 0) stopEcho();       // every slot of the line is 0 now
        }
        else
            for (int i = 0; i < n; ++i) kOutB_[i] = 0.0;

        // Output and the power crossfade against the latency-aligned dry signal.
        for (int i = 0; i < n; ++i)
        {
            const double p = pwB_[i], pw = smooth(p);
            for (int ch = 0; ch < 2; ++ch)
            {
                const double o = (y_[ch][i] + kOutB_[i] * e_[ch][i]) * gOut_[i], d = dryB_[ch][i];
                io[ch][i] = p >= 1.0 ? (float)o : (p <= 0.0 ? (float)d : (float)(d + (o - d) * pw));
            }
        }
        w_ = (w_ - n) & kRingMask;
    }

    // Targets from the settings; the model is redesigned only when it changes.
    void applySettings(bool immediate)
    {
        using namespace tape_detail;
        TapeSettings& s = s_;
        s.speed = s.speed != 0 ? 1 : 0;
        s.bias = s.bias != 0 ? 1 : 0;
        s.monitor = s.monitor != 0 ? 1 : 0;
        s.delayType = s.delayType != 0 ? 1 : 0;
        s.emphasis = s.emphasis != 0 ? 1 : 0;
        s.mains = s.mains != 0 ? 1 : 0;
        const double rec = clampd(s.recordDb, -18.0, 18.0), pb = clampd(s.playbackDb, -18.0, 18.0);
        const double dev = clampd(s.stereoDev, 0.0, 0.1);
        nr_ = s.noiseDb <= -40.0f ? 0.0 : std::pow(10.0, clampd(s.noiseDb, -41.0, 0.0) / 20.0);   // Noise control as a gain
        noiseOn_ = nr_ > 0.0;

        // Model; a change while running crossfades from a copy of the running engine.
        const int model = modelIndex(s.speed, s.bias, s.monitor);
        Coefs& C = coef_[cur_];
        if (model != C.model || s.analog != C.analog || s.emphasis != C.emphasis)
        {
            if (!immediate && power_ > 0.0)
            {
                const int nw = 1 - cur_;
                eng_[nw] = eng_[cur_];
                designEngine(coef_[nw], model, s.analog, s.emphasis, dev, nr_, fs_);
                setNoise(coef_[cur_], nr_, fs_);
                cur_ = nw;
                xf_ = -kModelPreMs / kModelFadeMs;
                xfading_ = true;
            }
            else
            {
                designEngine(C, model, s.analog, s.emphasis, dev, nr_, fs_);
                xfading_ = false;
            }
            dev_ = dev;
        }
        if (dev != dev_)
        {
            for (int k = 0; k < 2; ++k) if (coef_[k].model >= 0) designChannels(coef_[k], dev, fs_);
            dev_ = dev;
        }
        if (nr_ != nrSet_)
        {
            for (int k = 0; k < 2; ++k) if (coef_[k].model >= 0) setNoise(coef_[k], nr_, fs_);
            nrSet_ = nr_;
        }
        const Model& M = kModels[model];
        if (amRot_.hz != M.amRate) amRot_.set(M.amRate, fs_);

        // Gains: Flux curves, levels, trim; Link I/O as its effective value.
        const int fm = fluxModelIndex(s.speed, s.bias, s.monitor);
        const double st = s.monitor == 0 ? 250.0 : 10.0 * clampd(s.flux, 0.0, 100.0);
        const double inDb = fluxCurve(kFlux[fm][kFIn], st) + rec;
        const double pbEff = s.linkIO ? clampd(pb - rec, -18.0, 18.0) : pb;   // the linked Playback Level
        const double outDb = M.trimDb + fluxCurve(kFlux[fm][kFOut], st) + pbEff;
        t_[kGIn] = std::pow(10.0, inDb / 20.0);
        t_[kGOut] = std::pow(10.0, outDb / 20.0);
        t_[kIT1] = 1.0 / gainDb(fluxCurve(kFlux[fm][kFB1Thr], st));
        t_[kIT2] = 1.0 / gainDb(fluxCurve(kFlux[fm][kFB2Thr], st));
        t_[kGB1] = gainDb(fluxCurve(kFlux[fm][kFB1Gain], st));
        t_[kGB2] = gainDb(fluxCurve(kFlux[fm][kFB2Gain], st));

        // Wow & flutter.
        const WowLaw wl = wowLaw(s.wowFlutter);
        t_[kWow] = wl.W * gainDb(M.wowDb) * (fs_ / 96000.0) * gainDb(M.wow1Db) * wl.S2;
        if (wowRot_.hz != M.wowRate * wl.rateMul) wowRot_.set(M.wowRate * wl.rateMul, fs_);
        triStep_ = 4.0 * (s.mains == 1 ? 50.0 : 60.0) / fs_;

        // Echo: delay floored to an even number of samples; LP3 at min(LP, 0.45 fs), Q 1.2.
        t_[kGFb] = clampd(s.delayLevel, 0.0, 100.0) / 100.0;
        double ds = clampd(s.delayMs, 1.0, kMaxDelayMs) * 0.001 * fs_;
        ds = clampd(ds, 2.0, eMax_);
        et_[kED] = 2.0 * std::floor(0.5 * ds);
        const double flp = std::fmin(clampd(s.lowPassHz, 200.0, 16000.0), 0.45 * fs_);
        if (flp != lpSet_)
        {
            const Ap2 a = ap2Coef(flp, 1.2, fs_);
            et_[kEC1] = ap1Coef(flp, fs_); et_[kEA1] = a.a1; et_[kEA2] = a.a2;
            lpSet_ = flp;
        }
        kInT_ = s.delayType == 0 ? 1.0 : 0.0;
        kOutT_ = 1.0 - kInT_;
        gSettled_ = false;
        eSettled_ = false;
        startEchoIfNeeded();
    }

    void startEchoIfNeeded()
    {
        if (echoActive_ || t_[kGFb] <= 0.0) return;
        echoActive_ = true;                                   // the line is empty here
        echoDirty_ = true;
        echoIdle_ = idleLen_;
        for (int k = 0; k < kNumE; ++k) ec_[k] = et_[k];
        eSettled_ = true;
        kIn_ = kInT_; kOut_ = kOutT_;
    }

    void stopEcho()
    {
        echoActive_ = false;
        echoDirty_ = false;                                   // every slot has been written with 0
        for (int ch = 0; ch < 2; ++ch) { send_[ch] = 0.0; e1s_[ch] = 0.0; e2s_[ch] = tape_detail::Bs(); }
    }

    void stepGains()
    {
        bool all = true;
        for (int k = 0; k < kNumG; ++k)
        {
            double& g = g_[k];
            const double t = t_[k];
            if (g < t) { g *= up_; if (g < tape_detail::kFloor) g = tape_detail::kFloor; if (g > t) g = t; }
            else if (g > t) { g *= down_; if (g < t || g < tape_detail::kFloor) g = t; }
            if (g != t) all = false;
        }
        gSettled_ = all;
    }

    void stepEcho()
    {
        bool all = true;
        for (int k = 0; k < kNumE; ++k)
        {
            ec_[k] = et_[k] + (ec_[k] - et_[k]) * pSm_;
            if (std::fabs(et_[k] - ec_[k]) < 1e-8) ec_[k] = et_[k];
            else all = false;
        }
        eSettled_ = all;
    }

    void stepTypeRamp()
    {
        kIn_ = kIn_ < kInT_ ? std::fmin(kInT_, kIn_ + kStep_) : std::fmax(kInT_, kIn_ - kStep_);
        kOut_ = kOut_ < kOutT_ ? std::fmin(kOutT_, kOut_ + kStep_) : std::fmax(kOutT_, kOut_ - kStep_);
    }

    void snapAll()
    {
        for (int k = 0; k < kNumG; ++k) g_[k] = t_[k];
        for (int k = 0; k < kNumE; ++k) ec_[k] = et_[k];
        kIn_ = kInT_; kOut_ = kOutT_;
        gSettled_ = eSettled_ = true;
    }

    // Clears every tape / echo state (not the dry-align ring, which feeds the power crossfade).
    void clearState()
    {
        for (int k = 0; k < 2; ++k)
        {
            tape_detail::EngS& E = eng_[k];
            for (tape_detail::ChS& c : E.ch) c = tape_detail::ChS();
            E.humPreHp = E.humPreLp = E.humPostHp = E.humPostLp = tape_detail::Bs();
            E.ch[0].rng = 0x2545F491u;                        // fixed seeds, different per channel
            E.ch[1].rng = 0x9E3779B9u;
        }
        if (echoDirty_) for (int ch = 0; ch < 2; ++ch) std::memset(echo_[ch].data(), 0, echo_[ch].size() * sizeof(float));
        wE_ = 0;
        echoActive_ = false;
        stopEcho();
        startEchoIfNeeded();
        wowRot_.reset(); amRot_.reset();
        tri_ = 0.0; triDir_ = 1.0;
        xfading_ = false; xf_ = 1.0;
    }

    double fs_ = 44100.0;
    int d0_ = 59;
    TapeSettings s_;
    double nr_ = 1.0, dev_ = -1.0, nrSet_ = -1.0, lpSet_ = -1.0;   // last applied (skip recomputation)
    bool noiseOn_ = true;

    tape_detail::Coefs coef_[2];
    tape_detail::EngS eng_[2];
    int cur_ = 0;
    bool xfading_ = false;
    double xf_ = 1.0, xfStep_ = 0.001;

    float dry_[2][tape_detail::kRing] = {};
    int w_ = 0;

    // sub-block scratch
    tape_detail::Block blk_;
    Buf x_ = {}, dryB_ = {}, e_ = {}, y_ = {}, yo_ = {};
    double gIn_[tape_detail::kSub] = {}, gOut_[tape_detail::kSub] = {}, gFb_[tape_detail::kSub] = {};
    double eC1_[tape_detail::kSub] = {}, eA1_[tape_detail::kSub] = {}, eA2_[tape_detail::kSub] = {};
    double kInB_[tape_detail::kSub] = {}, kOutB_[tape_detail::kSub] = {}, pwB_[tape_detail::kSub] = {};

    // smoothers
    double g_[kNumG] = { 1, 1, 0, 1, 1, 1, 1, 0 }, t_[kNumG] = { 1, 1, 0, 1, 1, 1, 1, 0 };
    double up_ = 1.0, down_ = 1.0;
    bool gSettled_ = true;
    double ec_[kNumE] = {}, et_[kNumE] = {}, pSm_ = 0.0;
    bool eSettled_ = true;

    // echo
    std::vector<float> echo_[2];
    int eMask_ = 1023, wE_ = 0, idleLen_ = 1026, echoIdle_ = 0;
    double eMax_ = 1020.0;
    bool echoActive_ = false, echoDirty_ = false;
    double send_[2] = { 0.0, 0.0 }, e1s_[2] = { 0.0, 0.0 };
    tape_detail::Bs e2s_[2];
    double kIn_ = 1.0, kOut_ = 0.0, kInT_ = 1.0, kOutT_ = 0.0, kStep_ = 0.001;

    // transport
    tape_detail::Rot wowRot_, amRot_;
    double tri_ = 0.0, triDir_ = 1.0, triStep_ = 0.0;

    double power_ = 0.0, powerStep_ = 0.001;
    int holdOff_ = 0;
};

} // namespace auxiox

#endif // AUXIOX_TAPE_H

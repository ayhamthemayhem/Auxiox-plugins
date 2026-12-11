// vinyl.h - Auxiox VINYL module (shared by every Auxiox plugin): a vinyl record emulator.
//
// SPDX-License-Identifier: MIT
//
// The surface noise is synthesised (no recordings).
// Signal flow:
//
//   in * Input * Drive(+0.3 dB/unit) * monitor ─► M/S encode
//   CUT     RIAA pre-emphasis ─► groove PolyTHD (#1) ─► groove bank
//   STYLUS  + synthetic clicks ─► cartridge PolyTHD (#3) ─► cartridge bank ─► pickup gain
//           ─► wow + stylus phase-distortion delay (16-tap windowed sinc) ─► flutter AM
//           ─► M/S decode with crosstalk leak
//   PREAMP  RIAA de-emphasis ─► preamp PolyTHD (#2) ─► preamp tone bank      (per L / R)
//           ─► asymmetric soft clipper ─► Drive(-0.3 dB/unit)
//   DISC    + surface noise (hiss, rumble, platter tone) + crackle bed ─► rumble HPF
//           ─► stop / start variable-speed line ─► Output ─► power crossfade
//
// Latency is constant: 8 + ceil(10 ms * fs) + 1 samples for the wow line (its centre delay must
// cover the largest wow depth, 10 ms) plus 8 samples for the stop line's interpolator:
// 458 samples at 44.1 kHz, 497 at 48 kHz, 977 at 96 kHz. Off = the input delayed by exactly that.
// Power switch: 10 ms crossfade. Switching on from fully off clears the state and
// waits one latency + 5 ms for the chain to fill and settle before the fade starts, so nothing
// old reappears and the fade never dips into an empty delay line.
//
// Models. The 12 models (disc type x turntable x cartridge) are built from model 0 (Lacquer
// master, Studio deck, MM cartridge A) plus per-factor changes in the tables below. Each
// model has L and R sets.
// The cutting and stylus stages run on M/S and use the L set for M and the R set for S; the
// preamp runs per L / R with the L and R sets, so the M/S decode sits after the flutter stage,
// before the preamp.
//
// Design notes (some of them follow from MODULES.md):
//   * PolyTHD: the harmonic sum uses Chebyshev polynomials, sum g_n T_n(xn) (Clenshaw), so a
//     normalised sine gets exactly H_n at level_n dB, as the harmonics test checks (plain
//     powers xn^(k+1) would put H2 6 dB low and leak into lower harmonics).
//     The polynomial's value at xn = 0 is subtracted, so silence in gives exactly 0 out.
//     Cartridge PolyTHD (#3): HP 50 Hz, LP off (as the preamp).
//   * Interpolators: 16-tap Kaiser (beta 6) windowed sinc, 256 phases with linear interpolation
//     between phases: within +-0.01 dB to 15 kHz at 44.1 kHz.
//   * Wow: M and S share one LFO (the platter speed is common to both groove walls; there is no
//     L / R phase offset), so both read through one kernel.
//   * Phase distortion e is in samples at 96 kHz (10.4 us per unit), scaled to the running rate
//     so tracking distortion does not change with the sample rate. Measured: 3-5 % IMD on
//     8 kHz under -6 dBFS bass. The surface noise feeds e with gain kNoise = 1.
//     A single e = EH M' + EV S' (with EH = EV) would follow the left groove wall only, so
//     hard-right material would never mistrack. e is therefore computed for both walls
//     (EH M' +- EV S'), each one filtered and limited, and the larger |e| drives the delay.
//     For mono material both walls give the same e, so the result equals the single-wall
//     form.
//   * Wow / flutter Depth -50 ("Off") is exactly zero, not the internal minimum.
//   * Soft clipper orders 1, 2 and 4 (every model uses 2).
//   * Filter slots: bilinear with prewarp up to 0.1 fs, above that a magnitude-matched design
//     (matched-Z poles, numerator matched at DC, Nyquist and min(F, 0.28 fs)); within about
//     0.4 dB of the analog slots to 15 kHz at 44.1 kHz (bilinear alone is off by up to 2 dB).
//   * RIAA: matched-Z poles / zero plus one extra zero, placed at prepare() to minimise the error
//     against the analog curve; pre-emphasis is its exact inverse, so the pair cancels.
//     Component trims are not modelled (every model uses the defaults).
//   * Surface noise: hiss L / R, rumble mostly vertical (S), the platter tone at the wow
//     rate, and the crackle bed (a second click generator per L / R, density x 8, -20 dB, 3-9 kHz).
//     The noise knob scales hiss, rumble and platter tone; the bed follows Crackle / Density.
//   * Stop / Start: amplitude follows the platter speed (a velocity cartridge), so the spin-down
//     reaches -43 dB at 5 x Spin-Down and is muted below speed 1e-4. The line holds
//     5 s; if the lag outgrows it the read pointer jumps forward under a 10 ms crossfade. On
//     Start it jumps to the live input (10 ms crossfade), spins up with the 39.8 ms tail TC and,
//     once at speed, crossfades back onto the exact live tap, so the latency never changes.
//     Spin-Down values below 1 ms act as 1 ms (still an instant stop, without a digital click).
//   * Link In/Out (MODULES.md links): the effective output gain is Output - Input (clamped to
//     -18..18 dB) while Link is on. Stop is acted on by level (on = stopping / stopped). Both stay
//     automatable: on the MPC automation is how a stop is played in a sequence.
//   * Model switches morph every derived value over 120 ms: filters by one-pole smoothing
//     of their coefficients (a convex blend of two stable biquads is stable), harmonic
//     levels, gains and rates directly. Other changes use 20 ms.
//   * Not implemented: hum and dither (off in every model), RIAA trims,
//     NormPeak modes 1-4, a de-esser and diagnostic controls.
//
// CPU: the chain runs stage by stage over each 16-sample control segment (filter states stay in
// registers, the two channels of a stage run interleaved): about 30 double biquads, two PolyTHD
// instances, one shared-kernel sinc read and the noise per stereo frame; coefficient smoothing
// only while something moves. Clicks, bed, noise, leak, clipper and the stop line cost nothing
// when unused. Apple M4, -O2: about 60 ns per stereo frame at defaults, 80 ns worst case.

#ifndef AUXIOX_VINYL_H
#define AUXIOX_VINYL_H

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace auxiox {

struct VinylSettings
{
    int   discType  = 0;        // 0 Lacquer master, 1 Pressed print
    int   turntable = 0;        // 0 Studio / broadcast deck, 1 DJ deck
    int   cartridge = 0;        // 0 Moving-magnet A, 1 Moving-coil, 2 DJ (spherical)
    float tonearm   = 0.0f;     // 0 (outer groove) .. 100 (inner groove)
    float noise     = 50.0f;    // 0 (Off) .. 100; 50 = the model's calibrated surface noise
    float crackle   = 0.0f;     // 0 (Off) .. 100
    float density   = 20.0f;    // 0 (Off) .. 100
    float wowRate   = 50.0f;    // 0..100, 50 = the model's rate
    float wowDepth  = 0.0f;     // -50 (Off) .. +50, 0 = the model's depth
    float flutRate  = 50.0f;    // 0..100, 50 = the model's rate
    float flutDepth = 0.0f;     // -50 (Off) .. +50, 0 = the model's depth
    float drive     = 0.0f;     // 0..100: +0.3 dB per unit into the nonlinear stages, -0.3 dB after
    float inGain    = 0.0f;     // dB, -18..18
    float outGain   = 0.0f;     // dB, -18..18
    bool  linkIO    = true;     // Output follows Input inversely
    int   monitor   = 0;        // 0 Full, 1 Music only, 2 Noise only, 3 Crackle only
    bool  stop      = false;    // platter: on = stop (spin down), off = start / play
    float stopTime  = 995.0f;   // ms, 0.01..30000: spin-down time constant
    bool  hpfOn     = true;     // output rumble filter
    float hpfFreq   = 2.0f;     // Hz, 1..500
    bool  enabled   = false;    // module power
};

namespace vinyl_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr int    kCtl = 16;                // control-rate interval (samples)
constexpr int    kTaps = 16;               // windowed-sinc interpolator length
constexpr int    kHalf = kTaps / 2;        // smallest delay a sinc read may use (samples)
constexpr int    kPhases = 256;            // sub-sample phases (table has kPhases + 1 rows)
constexpr double kKaiserBeta = 6.0;
constexpr double kMaxWowMs = 10.0;         // top of the internal wow-depth range
constexpr double kFastMs = 20.0;           // parameter smoothing TC
constexpr double kSlowMs = 120.0;          // model-switch morph TC
constexpr double kPowerMs = 10.0;          // bypass crossfade
constexpr double kJumpMs = 10.0;           // stop-line read-pointer crossfade
constexpr double kStartTcMs = 39.8;        // stop / start speed tail TC, model 0
constexpr double kStopMute = 1e-4;         // spin-down: mute and hold below this speed
constexpr double kMinSpinMs = 1.0;         // shortest spin-down TC actually used (no digital click)
constexpr double kStopLineSec = 5.0;       // stop line length (rounded up to a power of two)
constexpr double kAgcRelMs = 500.0;        // PolyTHD peak-follower release
constexpr double kDcTrackHz = 5.0;         // PolyTHD DC tracker
constexpr double kOffDb = -140.0;          // levels at or below this are exactly 0
constexpr double kFilterOffDb = -144.0;    // the same for filter-slot gains
constexpr int    kHarm = 11;               // PolyTHD bands H2..H12
constexpr int    kMaxN = 12;               // highest harmonic
// Phase distortion (the same in every model).
constexpr double kPdLimitDb = -6.5, kPdPostDb = 0.0, kPdHpHz = 16.0, kPdLpHz = 613.0;
constexpr double kPdRandDb = 9.0, kPdRandHz = 5.0;
constexpr double kPdUnitRate = 96000.0;    // e is in samples at this rate (see the notes above)
constexpr double kNoiseToPd = 1.0;         // kNoise: surface noise into e
// Flutter AM clipper.
constexpr double kAmClipPosDb = -5.97, kAmClipNegDb = -6.07;
// Synthetic clicks.
constexpr double kClickWindowMs = 0.13, kClickLpStart = 12000.0, kClickLpStep = 888.7, kClickLpQ = 0.7;
constexpr int    kClickShapes = 10;
// Procedural surface noise.
constexpr double kHissLpHz = 7000.0, kHissShelfHz = 2000.0, kHissShelfDb = 3.0;
constexpr double kHissDb = -62.0, kRumbleDb = -58.0, kRotDb = -70.0;   // model 0 at Noise 50 (RMS / peak)
constexpr double kRumbleHz = 21.2, kRumbleQ = 0.7;        // the 15-30 Hz band
constexpr double kRumbleS = 0.86602540378443865, kRumbleM = 0.5;   // rumble is mostly vertical
constexpr double kBedHz = 5196.15, kBedQ = 0.866;         // the 3-9 kHz band
constexpr double kBedDensity = 8.0, kBedGainDb = -20.0;
// "Centre = model" ranges.
constexpr double kWowRateMin = 0.3, kWowRateMax = 5.0, kWowDepthMin = 0.01, kWowDepthMax = kMaxWowMs;
constexpr double kFlutRateMin = 0.05, kFlutRateMax = 5.0, kFlutDepthMin = -52.0, kFlutDepthMax = 0.0;
constexpr double kWarmExtraMs = 5.0;       // switch-on: extra wait after one latency, so the
                                           // cleared chain's start-up has passed before the fade
constexpr double kOutHpQ = 0.7;            // output HP Q

// ---- model data ---------------------------------------------------------------------------
// A generic filter slot: F Hz, Q, G0 (LP), G1 (BP), G2 (HP) in dB. All 0 = flat.
struct Slot { double F, Q, G0, G1, G2; };
constexpr Slot kFlat = { 1000.0, 0.707, 0.0, 0.0, 0.0 };
constexpr int kGrooveSlots = 2, kCartSlots = 4, kPreSlots = 5;
constexpr double X = kOffDb;   // "off" harmonic, for the tables

// Model 0 (Lacquer master, Studio deck, MM cartridge A).
constexpr double kPreH0[2][kHarm] = {
    { -31.34, -46.98, -60.63, -71.18, -54.89, -65.31, X, X, X, X, X },     // L
    { -28.03, -40.47, -67.38, -54.52, -47.54, -50.43, X, X, X, X, X } };   // R
constexpr Slot kPreTone0[4] = { { 10.0, 0.53, -2.9, -1.4, 0.0 }, { 80.0, 0.4, -0.2, 0.0, 0.06 },
                                { 2500.0, 0.6, 0.0, 0.2, -0.18 }, { 20500.0, 1.15, 0.0, -1.15, -5.0 } };
constexpr Slot kCartSub = { 20.0, 1.0, -144.0, 0.0, 0.0 };     // 20 Hz subsonic HP (+ band)
constexpr Slot kGrooveLpf2 = { 1000.0, 0.3, 0.0, 0.05, 0.05 };
constexpr double kGrooveHpHz = 100.0, kGrooveHpQ = 1.001, kGrooveLpHz = 14930.3, kGrooveLpQ = 0.899;
constexpr double kGrooveMaxGainDb = 90.0, kCartMaxGainDb = 90.0, kPreMaxGainDb = 40.0;
constexpr double kPreHpHz = 50.0, kPreHpQ = 0.7, kCartHpHz = 50.0, kCartHpQ = 0.7;
constexpr double kClipPosDb = 7.0, kClipNegDb = 9.0;
constexpr int    kClipN = 2;

// Disc type: 0 Lacquer master (model 0), 1 Pressed print.
constexpr double kDiscGrooveH[2][kHarm] = {
    { -79.4, -79.7, -90.97, -80.64, -90.48, -82.66, X, -83.79, X, X, X },
    { -58.0, -66.0, -74.0, -78.0, -84.0, -86.0, X, -90.0, X, X, X } };
constexpr Slot   kDiscSlot[2] = { kFlat, { 15000.0, 0.7, 0.0, -0.5, -1.5 } };   // pressing: a little less top
constexpr double kDiscHissDb[2] = { 0.0, 4.0 }, kDiscRumbleDb[2] = { 0.0, 2.0 }, kDiscBedDb[2] = { 0.0, 6.0 };

// Turntable: 0 Studio / broadcast deck (model 0), 1 DJ deck.
constexpr double kTtWowRate[2] = { 0.555, 0.555 }, kTtWowMs[2] = { 0.04, 0.07 };
constexpr double kTtFlutRate[2] = { 0.85, 1.6 }, kTtFlutDb[2] = { -49.0, -43.0 };
constexpr double kTtRumbleDb[2] = { 0.0, 6.0 };
constexpr bool   kTtClip[2] = { false, true };            // a DJ mixer's phono stage runs hot
constexpr double kTtPreDb[2] = { 0.0, 3.0 };              // preamp harmonics offset
constexpr double kTtLeakDb[2] = { X, -30.0 };             // M <-> S leak (azimuth error)
constexpr Slot   kTtPreSlot[2] = { kFlat, { 70.0, 0.6, 1.0, 0.5, 0.0 } };       // mixer low lift

// Cartridge: 0 Moving-magnet A (model 0), 1 Moving-coil, 2 DJ spherical.
constexpr double kCartResHz[3] = { 18000.0, 24000.0, 14500.0 };                  // stylus-mass resonance
constexpr double kCartResQ[3][2] = { { 1.0, 1.1 }, { 0.9, 1.0 }, { 0.75, 0.8 } };
constexpr Slot   kCartLow[3] = { { 130.0, 0.75, 0.0, 0.6, 0.0 }, { 130.0, 0.75, 0.0, 0.4, 0.0 },
                                 { 110.0, 0.75, 0.0, 1.2, 0.0 } };               // arm / cartridge LF
constexpr Slot   kCartDip[3] = { { 5050.6, 0.35, 0.0, -0.3, -1.4 }, { 5050.6, 0.35, 0.0, -0.2, -0.6 },
                                 { 5050.6, 0.35, 0.0, -0.6, -2.5 } };
constexpr double kCartPostDb[3] = { 0.4, 0.0, 0.6 };      // PICKUP_GAIN_POST
constexpr double kCartH[3][kHarm] = { { X, X, X, X, X, X, X, X, X, X, X }, { X, X, X, X, X, X, X, X, X, X, X },
                                      { -48.0, -58.0, X, X, X, X, X, X, X, X, X } };
constexpr double kCartPreDb[3] = { 0.0, -3.0, 1.0 };
constexpr double kCartPdDb[3] = { 0.0, -3.0, 6.0 };       // tracing error: elliptical / fine line / spherical
constexpr double kCartHissDb[3] = { 0.0, 1.5, -1.0 };
// Tonearm "inner-groove additions" at 100.
constexpr double kArmResHz[3] = { -3000.0, -2000.0, -3500.0 }, kArmResQ[3] = { -0.3, -0.2, -0.25 };
constexpr double kArmDipG1 = -0.7, kArmDipG2 = -0.7;
constexpr double kArmPreDb[3] = { 9.0, 6.0, 12.0 };

struct ChanModel
{
    double grooveH[kHarm], cartH[kHarm], preH[kHarm];
    Slot groove[kGrooveSlots], cart[kCartSlots], pre[kPreSlots];
};
struct Model
{
    ChanModel ch[2];            // [0] = L set (M in the M/S stages), [1] = R set (S)
    double pickupDb;
    bool clip;
    double wowRate, wowMs, flutRate, flutDb, pdDb, leakDb;
    double hissDb, rumbleDb, rotDb, bedDb;
};

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Builds a model with the tonearm additions; tonearm in 0..1.
inline Model buildModel(int type, int deck, int cart, double arm)
{
    type = clampi(type, 0, 1); deck = clampi(deck, 0, 1); cart = clampi(cart, 0, 2);
    arm = clampd(arm, 0.0, 1.0);
    Model m;
    for (int c = 0; c < 2; ++c)
    {
        ChanModel& h = m.ch[c];
        const double preOff = kTtPreDb[deck] + kCartPreDb[cart] + arm * kArmPreDb[cart];
        for (int k = 0; k < kHarm; ++k)
        {
            h.grooveH[k] = kDiscGrooveH[type][k];
            h.cartH[k] = kCartH[cart][k];
            h.preH[k] = kPreH0[c][k] <= kOffDb ? kOffDb : kPreH0[c][k] + preOff;
        }
        h.groove[0] = kGrooveLpf2;
        h.groove[1] = kDiscSlot[type];
        h.cart[0] = kCartSub;
        h.cart[1] = { kCartResHz[cart] + arm * kArmResHz[cart], kCartResQ[cart][c] + arm * kArmResQ[cart], 0.0, 0.0, -60.0 };
        h.cart[2] = kCartLow[cart];
        h.cart[3] = kCartDip[cart];
        h.cart[3].G1 += arm * kArmDipG1;
        h.cart[3].G2 += arm * kArmDipG2;
        for (int k = 0; k < 4; ++k) h.pre[k] = kPreTone0[k];
        h.pre[4] = kTtPreSlot[deck];
    }
    m.pickupDb = kCartPostDb[cart];
    m.clip = kTtClip[deck];
    m.wowRate = kTtWowRate[deck];
    m.wowMs = kTtWowMs[deck];
    m.flutRate = kTtFlutRate[deck];
    m.flutDb = kTtFlutDb[deck];
    m.pdDb = kCartPdDb[cart];
    m.leakDb = kTtLeakDb[deck];
    m.hissDb = kHissDb + kDiscHissDb[type] + kCartHissDb[cart];
    m.rumbleDb = kRumbleDb + kDiscRumbleDb[type] + kTtRumbleDb[deck];
    m.rotDb = kRotDb + kTtRumbleDb[deck];
    m.bedDb = kDiscBedDb[type];
    return m;
}

// ---- user mappings ------------------------------------------------------------------------
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double gainOrOff(double db, double offDb) { return db <= offDb ? 0.0 : dbToGain(db); }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }
inline double retain(double ms, double fs) { const double n = ms * 0.001 * fs; return n > 0.0 ? std::exp(-1.0 / n) : 0.0; }

// Piecewise-linear "centre = model" map.
inline double centreMap(double u, double uMin, double uMid, double uMax, double m, double pMin, double pMax)
{
    if (u <= uMid) return m - (u - uMid) / (uMin - uMid) * (m - pMin);
    return m + (u - uMid) / (uMax - uMid) * (pMax - m);
}
// Noise knob -> dB re the model level: 0 off, 0+ -48, 25 -24, 50 0, 100 +48.
inline double noiseKnobDb(double u)
{
    if (u <= 0.0) return -1000.0;
    if (u <= 25.0) return -48.0 + 24.0 * (u / 25.0);
    if (u <= 50.0) return -24.0 + 24.0 * ((u - 25.0) / 25.0);
    return 48.0 * ((clampd(u, 50.0, 100.0) - 50.0) / 50.0);
}
// Crackle amount -> [gMin, gMax] dB; false = off.
inline bool crackleRangeDb(double u, double& lo, double& hi)
{
    if (u <= 0.0) return false;
    const double t = clampd(u, 0.0, 100.0) * 0.02;
    if (t <= 1.0) { lo = lerp(-45.0, -24.0, t); hi = lerp(-27.0, -6.0, t); }
    else          { lo = -24.0; hi = lerp(-6.0, 6.0, t - 1.0); }
    return true;
}
// Crackle density -> [fMin, fMax] clicks/s; false = off.
inline bool densityRangeHz(double u, double& lo, double& hi)
{
    if (u <= 0.0) return false;
    const double t = clampd(u, 0.0, 100.0) * 0.02;
    if (t <= 1.0) { lo = lerp(0.05, 0.2, t); hi = lerp(0.1, 0.8, t); }
    else          { lo = lerp(0.2, 0.4, t - 1.0); hi = lerp(0.8, 3.0, t - 1.0); }
    return true;
}

// ---- filters ------------------------------------------------------------------------------
struct Coefs { double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; };
inline bool isIdentity(const Coefs& c) { return c.b0 == 1.0 && c.b1 == 0.0 && c.b2 == 0.0 && c.a1 == 0.0 && c.a2 == 0.0; }
inline bool sameCoefs(const Coefs& a, const Coefs& b)
{
    return a.b0 == b.b0 && a.b1 == b.b1 && a.b2 == b.b2 && a.a1 == b.a1 && a.a2 == b.a2;
}

// Analog |H(j 2 pi f)|^2 of a slot.
inline double slotMag2(const Slot& s, double f)
{
    const double gL = gainOrOff(s.G0, kFilterOffDb), gB = gainOrOff(s.G1, kFilterOffDb), gH = gainOrOff(s.G2, kFilterOffDb);
    const double x = f / s.F, x2 = x * x, q = s.Q;
    const double nr = gL - gH * x2, ni = gB * x / q, dr = 1.0 - x2, di = x / q;
    return (nr * nr + ni * ni) / (dr * dr + di * di);
}

// Digital |H(e^jw)|^2 of a biquad.
inline double coefsMag2(const Coefs& c, double f, double fs)
{
    const double w = 2.0 * kPi * f / fs, c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2.0 * w), s2 = std::sin(2.0 * w);
    const double nr = c.b0 + c.b1 * c1 + c.b2 * c2, ni = -(c.b1 * s1 + c.b2 * s2);
    const double dr = 1.0 + c.a1 * c1 + c.a2 * c2, di = -(c.a1 * s1 + c.a2 * s2);
    return (nr * nr + ni * ni) / (dr * dr + di * di);
}

// Slot design. Flat slots are the identity.
inline Coefs designSlot(const Slot& s, double fs)
{
    Coefs c;
    if (s.G0 == 0.0 && s.G1 == 0.0 && s.G2 == 0.0) return c;
    const double gL = gainOrOff(s.G0, kFilterOffDb), gB = gainOrOff(s.G1, kFilterOffDb), gH = gainOrOff(s.G2, kFilterOffDb);
    const double Q = std::fmax(s.Q, 0.05), F = std::fmax(s.F, 0.01);
    if (F <= 0.1 * fs)   // bilinear, prewarped at F
    {
        const double t = std::tan(kPi * F / fs), t2 = t * t, tq = t / Q, ia0 = 1.0 / (1.0 + tq + t2);
        c.b0 = (gH + gB * tq + gL * t2) * ia0;
        c.b1 = (2.0 * gL * t2 - 2.0 * gH) * ia0;
        c.b2 = (gH - gB * tq + gL * t2) * ia0;
        c.a1 = (2.0 * t2 - 2.0) * ia0;
        c.a2 = (1.0 - tq + t2) * ia0;
        return c;
    }
    // Magnitude-matched: matched-Z poles, numerator matched at DC, Nyquist and wm = min(F, 0.28 fs)
    // (0.28 fs keeps the error against the analog slot within about 0.4 dB up to 15 kHz).
    const double w0 = 2.0 * kPi * std::fmin(F, 0.47 * fs) / fs, z = 0.5 / Q;
    double a1;
    if (z < 1.0) a1 = -2.0 * std::exp(-z * w0) * std::cos(std::fmin(w0 * std::sqrt(1.0 - z * z), 0.98 * kPi));
    else         a1 = -2.0 * std::exp(-z * w0) * std::cosh(w0 * std::sqrt(z * z - 1.0));
    const double a2 = std::exp(-2.0 * z * w0);
    const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2), A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2), A2 = -4.0 * a2;
    const double fm = std::fmin(F, 0.28 * fs), wm = 2.0 * kPi * fm / fs, sn = std::sin(0.5 * wm);
    const double p1 = sn * sn, p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
    const double B0 = gL * gL * A0, B1 = slotMag2(s, 0.5 * fs) * A1;
    const double B2 = (slotMag2(s, fm) * (A0 * p0 + A1 * p1 + A2 * p2) - B0 * p0 - B1 * p1) / p2;
    const double r0 = std::sqrt(B0), r1 = std::sqrt(B1), W = 0.5 * (r0 + r1);
    const double d = W * W + B2;
    c.b0 = 0.5 * (W + std::sqrt(d > 0.0 ? d : 0.0));
    c.b1 = 0.5 * (r0 - r1);
    c.b2 = c.b0 != 0.0 ? -(d > 0.0 ? B2 : -W * W) / (4.0 * c.b0) : 0.0;
    c.a1 = a1;
    c.a2 = a2;
    return c;
}
inline Coefs designHp2(double f, double q, double fs) { return designSlot({ f, q, kFilterOffDb, kFilterOffDb, 0.0 }, fs); }
inline Coefs designLp2(double f, double q, double fs) { return designSlot({ f, q, 0.0, kFilterOffDb, kFilterOffDb }, fs); }
inline Coefs designBp2(double f, double q, double fs) { return designSlot({ f, q, kFilterOffDb, 0.0, kFilterOffDb }, fs); }

// First order (bilinear, prewarped): LP, HP and a high shelf (DC 1, HF gain V).
inline Coefs designLp1(double f, double fs)
{
    const double t = std::tan(kPi * std::fmin(f, 0.49 * fs) / fs);
    Coefs c; c.b0 = c.b1 = t / (1.0 + t); c.b2 = 0.0; c.a1 = (t - 1.0) / (1.0 + t); c.a2 = 0.0; return c;
}
inline Coefs designHp1(double f, double fs)
{
    const double t = std::tan(kPi * std::fmin(f, 0.49 * fs) / fs);
    Coefs c; c.b0 = 1.0 / (1.0 + t); c.b1 = -c.b0; c.b2 = 0.0; c.a1 = (t - 1.0) / (1.0 + t); c.a2 = 0.0; return c;
}
inline Coefs designHighShelf1(double f, double db, double fs)
{
    const double V = dbToGain(db), t = std::tan(kPi * std::fmin(f, 0.49 * fs) / fs);
    Coefs c; c.b0 = (V + t) / (1.0 + t); c.b1 = (t - V) / (1.0 + t); c.b2 = 0.0; c.a1 = (t - 1.0) / (1.0 + t); c.a2 = 0.0; return c;
}

// RIAA. De-emphasis: matched-Z poles (3180 us, 75 us) and zero (318 us) plus one
// extra zero zc that corrects the top octave; zc is searched to minimise the largest error
// against the analog curve from 20 Hz to min(20 kHz, 0.45 fs). Pre-emphasis is the exact inverse.
struct Riaa { Coefs de, pre; double zc = 0.0, maxErrDb = 0.0; };
inline double riaaAnalogDb(double f)
{
    const double w = 2.0 * kPi * f, t1 = 3180e-6, t2 = 318e-6, t3 = 75e-6;
    const double num = 1.0 + (w * t2) * (w * t2), den = (1.0 + (w * t1) * (w * t1)) * (1.0 + (w * t3) * (w * t3));
    return 10.0 * std::log10(num / den);
}
inline Riaa designRiaa(double fs)
{
    const double T = 1.0 / fs, p1 = std::exp(-T / 3180e-6), z2 = std::exp(-T / 318e-6), p3 = std::exp(-T / 75e-6);
    auto rawDb = [&](double zc, double f) {
        const double w = 2.0 * kPi * f / fs, cw = std::cos(w), sw = std::sin(w);
        auto m2 = [&](double r) { const double re = 1.0 - r * cw, im = r * sw; return re * re + im * im; };
        return 10.0 * std::log10(m2(z2) * m2(zc) / (m2(p1) * m2(p3)));
    };
    const double fTop = std::fmin(20000.0, 0.45 * fs), ref = riaaAnalogDb(1000.0);
    auto err = [&](double zc) {
        const double off = rawDb(zc, 1000.0);
        double e = 0.0;
        for (double f = 20.0; f <= fTop; f *= 1.08)
        {
            const double d = std::fabs((rawDb(zc, f) - off) - (riaaAnalogDb(f) - ref));
            if (d > e) e = d;
        }
        return e;
    };
    double best = 0.0, bestE = err(0.0);
    for (int k = -18; k <= 18; ++k) { const double zc = 0.05 * k, e = err(zc); if (e < bestE) { bestE = e; best = zc; } }
    double lo = best - 0.05, hi = best + 0.05;
    for (int it = 0; it < 40; ++it)
    {
        const double a = lo + 0.381966 * (hi - lo), b = hi - 0.381966 * (hi - lo);
        if (err(a) < err(b)) hi = b; else lo = a;
    }
    Riaa r;
    r.zc = clampd(0.5 * (lo + hi), -0.95, 0.95);
    r.maxErrDb = err(r.zc);
    const double g = 1.0 / dbToGain(rawDb(r.zc, 1000.0));   // 0 dB at 1 kHz
    r.de.b0 = g; r.de.b1 = -g * (z2 + r.zc); r.de.b2 = g * z2 * r.zc; r.de.a1 = -(p1 + p3); r.de.a2 = p1 * p3;
    r.pre.b0 = 1.0 / g; r.pre.b1 = -(p1 + p3) / g; r.pre.b2 = p1 * p3 / g; r.pre.a1 = -(z2 + r.zc); r.pre.a2 = z2 * r.zc;
    return r;
}

// Direct form I biquad in double (rather than float with error feedback).
// The chain runs stage by stage over a control segment (<= kCtl samples), so every filter has a
// block method (states stay in registers) and a pair method that runs the two channels of a
// stage interleaved.
struct Bq
{
    Coefs c;
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    void clear() { x1 = x2 = y1 = y2 = 0.0; }
    inline double run(double x)
    {
        const double y = c.b0 * x + c.b1 * x1 + c.b2 * x2 - c.a1 * y1 - c.a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
    inline void block(double* x, int n)
    {
        const double b0 = c.b0, b1 = c.b1, b2 = c.b2, a1 = c.a1, a2 = c.a2;
        double X1 = x1, X2 = x2, Y1 = y1, Y2 = y2;
        for (int i = 0; i < n; ++i)
        {
            const double v = x[i], y = b0 * v + b1 * X1 + b2 * X2 - a2 * Y2 - a1 * Y1;
            X2 = X1; X1 = v; Y2 = Y1; Y1 = y; x[i] = y;
        }
        x1 = X1; x2 = X2; y1 = Y1; y2 = Y2;
    }
};
inline void pairBlock(Bq& a, Bq& b, double* xa, double* xb, int n)
{
    const double a0 = a.c.b0, a1 = a.c.b1, a2 = a.c.b2, a3 = a.c.a1, a4 = a.c.a2;
    const double b0 = b.c.b0, b1 = b.c.b1, b2 = b.c.b2, b3 = b.c.a1, b4 = b.c.a2;
    double AX1 = a.x1, AX2 = a.x2, AY1 = a.y1, AY2 = a.y2, BX1 = b.x1, BX2 = b.x2, BY1 = b.y1, BY2 = b.y2;
    for (int i = 0; i < n; ++i)
    {
        const double u = xa[i], v = xb[i];
        const double ya = a0 * u + a1 * AX1 + a2 * AX2 - a4 * AY2 - a3 * AY1;
        const double yb = b0 * v + b1 * BX1 + b2 * BX2 - b4 * BY2 - b3 * BY1;
        AX2 = AX1; AX1 = u; AY2 = AY1; AY1 = ya; xa[i] = ya;
        BX2 = BX1; BX1 = v; BY2 = BY1; BY1 = yb; xb[i] = yb;
    }
    a.x1 = AX1; a.x2 = AX2; a.y1 = AY1; a.y2 = AY2; b.x1 = BX1; b.x2 = BX2; b.y1 = BY1; b.y2 = BY2;
}

// A biquad whose coefficients glide to a target at control rate (one-pole per coefficient).
struct SBq
{
    Bq f;
    Coefs t;
    double k = 1.0;
    bool moving = false, ident = true;
    void clear() { f.clear(); }
    void setTarget(const Coefs& n, double kk, bool snap)
    {
        t = n; k = kk;
        if (snap) f.c = n;
        moving = !sameCoefs(f.c, t);
        ident = !moving && isIdentity(f.c);
    }
    void tick()
    {
        if (!moving) return;
        Coefs& c = f.c;
        double* cc[5] = { &c.b0, &c.b1, &c.b2, &c.a1, &c.a2 };
        const double tt[5] = { t.b0, t.b1, t.b2, t.a1, t.a2 };
        double dmax = 0.0;
        for (int i = 0; i < 5; ++i) { *cc[i] += (tt[i] - *cc[i]) * k; const double d = std::fabs(tt[i] - *cc[i]); if (d > dmax) dmax = d; }
        if (dmax < 1e-11) { c = t; moving = false; ident = isIdentity(c); }
    }
    inline void block(double* x, int n)
    {
        if (!ident) { f.block(x, n); return; }
        // the identity keeps its state continuous (y = x), so it can start filtering seamlessly
        if (n >= 2) { f.x2 = x[n - 2]; f.x1 = x[n - 1]; }
        else { f.x2 = f.x1; f.x1 = x[0]; }
        f.y2 = f.x2; f.y1 = f.x1;
    }
};
inline void pairBlock(SBq& a, SBq& b, double* xa, double* xb, int n)
{
    if (a.ident || b.ident) { a.block(xa, n); b.block(xb, n); }
    else pairBlock(a.f, b.f, xa, xb, n);
}

// One-pole smoothers: per sample (P) and per control tick (T). Each keeps its own rate, so a
// model switch can use the slow morph and a knob the fast one.
struct PSm
{
    double cur = 0.0, tgt = 0.0, c = 0.0;
    void set(double v, double cc, bool snap) { tgt = v; c = cc; if (snap) cur = v; }
    inline double next() { cur = tgt + (cur - tgt) * c; return cur; }
    void settle(double eps) { if (std::fabs(cur - tgt) <= eps) cur = tgt; }
    bool still() const { return cur == tgt; }
};
struct TSm
{
    double cur = 0.0, tgt = 0.0, k = 1.0;
    void set(double v, double kk, bool snap) { tgt = v; k = kk; if (snap) cur = v; }
    bool tick()   // true while moving
    {
        if (cur == tgt) return false;
        cur += (tgt - cur) * k;
        if (std::fabs(tgt - cur) <= 1e-10 * (1.0 + std::fabs(tgt))) cur = tgt;
        return true;
    }
};

// ---- PolyTHD ------------------------------------------------------------------------------
// h = sum g_n T_n(xn) - sum g_n T_n(0), n = 2..12 (Chebyshev, Clenshaw), xn = x / NormPeak(x)
// (mode 0: peak hold with release, instantaneous attack, floor = -maxGain dB). The T_n(0) term
// only removes the constant, so silence gives exactly 0; the remaining DC is tracked out before
// the de-normalisation, then HP (and LP) in double; y = x + h (dry and wet at 0 dB).
struct Thd
{
    double g[2][kMaxN + 1] = {}, gt[2][kMaxN + 1] = {};
    double h0[2] = { 0.0, 0.0 };
    int    n[2] = { 0, 0 };
    double k = 1.0, envFloor = 3.2e-5, rel = 0.99995, dcK = 0.0007;
    double env[2] = { 0.0, 0.0 }, dc[2] = { 0.0, 0.0 };
    Bq     hp[2], lp[2];
    bool   lpOn = false, moving = false;

    bool active() const { return n[0] >= 2 || n[1] >= 2; }
    void clear() { for (int c = 0; c < 2; ++c) { env[c] = dc[c] = 0.0; hp[c].clear(); lp[c].clear(); } }
    void setLevels(int c, const double* levelsDb, double kk, bool snap)
    {
        k = kk;
        for (int h = 2; h <= kMaxN; ++h) gt[c][h] = gainOrOff(levelsDb[h - 2], kOffDb);
        if (snap) for (int h = 0; h <= kMaxN; ++h) g[c][h] = gt[c][h];
        updateOrder(c);
        moving = false;
        for (int cc = 0; cc < 2; ++cc) for (int h = 2; h <= kMaxN; ++h) if (g[cc][h] != gt[cc][h]) moving = true;
    }
    void updateOrder(int c)
    {
        n[c] = 0;
        for (int h = kMaxN; h >= 2; --h) if (g[c][h] != 0.0 || gt[c][h] != 0.0) { n[c] = h; break; }
        double z = 0.0;   // sum g_n T_n(0): T_n(0) = 0 (n odd), (-1)^(n/2) (n even)
        for (int h = 2; h <= kMaxN; h += 2) z += (h % 4 == 0 ? 1.0 : -1.0) * g[c][h];
        h0[c] = z;
    }
    inline double wet(int c, double x)   // the harmonics of one sample, before HP / LP
    {
        const int N = n[c];
        if (N < 2) return 0.0;
        const double a = std::fabs(x);
        double e = env[c] * rel;
        if (a > e) e = a;
        if (e < envFloor) e = envFloor;
        env[c] = e;
        const double xn = x * (double)(1.0f / (float)e), x2 = 2.0 * xn;
        const double* gg = g[c];
        double b1 = 0.0, b2 = 0.0;
        for (int h = N; h >= 2; --h) { const double b0 = gg[h] + x2 * b1 - b2; b2 = b1; b1 = b0; }
        const double v = xn * (x2 * b1 - b2) - b1 - h0[c];
        dc[c] += dcK * (v - dc[c]);
        return (v - dc[c]) * e;
    }
    // Both channels of a segment, in place.
    inline void block(double* xa, double* xb, int len, double* ha, double* hb)
    {
        for (int i = 0; i < len; ++i) { ha[i] = wet(0, xa[i]); hb[i] = wet(1, xb[i]); }
        pairBlock(hp[0], hp[1], ha, hb, len);
        if (lpOn) pairBlock(lp[0], lp[1], ha, hb, len);
        for (int i = 0; i < len; ++i) { xa[i] += ha[i]; xb[i] += hb[i]; }
    }
    void tick()
    {
        if (!moving) return;
        bool still = true;
        for (int c = 0; c < 2; ++c)
        {
            for (int h = 2; h <= kMaxN; ++h)
            {
                double& v = g[c][h];
                if (v == gt[c][h]) continue;
                v += (gt[c][h] - v) * k;
                if (std::fabs(gt[c][h] - v) <= 1e-12) v = gt[c][h]; else still = false;
            }
            updateOrder(c);
        }
        moving = !still;
    }
};

// ---- synthetic clicks ---------------------------------------------------------------------
struct ClickCfg { bool on = false; double nMin = 1.0, nMax = 1.0, gMin = 0.0, gMax = 0.0; };

struct Clicker
{
    uint32_t seed = 1u, seed0 = 1u;
    double countdown = 0.0, amp = 0.0, env = 0.0;
    int pulseLeft = 0, shape = 0;
    bool armed = false, ringing = false;
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;      // click-shaping LP
    double u1 = 0.0, u2 = 0.0, v1 = 0.0, v2 = 0.0;      // optional band-pass (crackle bed)
    long count = 0;

    void clear() { seed = seed0; countdown = 0.0; amp = env = 0.0; pulseLeft = 0; shape = 0; armed = ringing = false;
                   x1 = x2 = y1 = y2 = u1 = u2 = v1 = v2 = 0.0; count = 0; }
    inline double rnd()   // fixed-seed LCG: seed = seed * 0x9E3779 + 1; r = int32(seed) * 2^-31
    {
        seed = seed * 0x9E3779u + 1u;
        return (double)(int32_t)seed * (1.0 / 2147483648.0);
    }
    inline double tick(const ClickCfg& cfg, const Coefs* shapes, int nPulse, double envStep, const Coefs* bp)
    {
        if (cfg.on)
        {
            if (countdown <= 0.0)
            {
                countdown = cfg.nMin + std::fabs(rnd()) * (cfg.nMax - cfg.nMin);
                if (armed)
                {
                    const double r2 = rnd(), a2 = std::fabs(r2), a = cfg.gMin + a2 * (cfg.gMax - cfg.gMin);
                    amp = r2 < 0.0 ? -a : a;
                    shape = clampi((int)(a2 * kClickShapes), 0, kClickShapes - 1);
                    pulseLeft = nPulse;
                    env = 1.0;
                    ringing = true;
                    ++count;
                }
                armed = true;
            }
            else countdown -= 1.0;
        }
        else armed = false;
        if (!ringing) return 0.0;
        double p = 0.0;
        if (pulseLeft > 0) { p = amp * env; env = env - envStep > 0.0 ? env - envStep : 0.0; --pulseLeft; }
        const Coefs& f = shapes[shape];
        double y = f.b0 * p + f.b1 * x1 + f.b2 * x2 - f.a1 * y1 - f.a2 * y2;
        x2 = x1; x1 = p; y2 = y1; y1 = y;
        if (bp)
        {
            const double z = bp->b0 * y + bp->b1 * u1 + bp->b2 * u2 - bp->a1 * v1 - bp->a2 * v2;
            u2 = u1; u1 = y; v2 = v1; v1 = z;
            y = z;
        }
        if (pulseLeft == 0 && std::fabs(y1) + std::fabs(y2) + std::fabs(v1) + std::fabs(v2) < 1e-10)
        {
            ringing = false;
            x1 = x2 = y1 = y2 = u1 = u2 = v1 = v2 = 0.0;
        }
        return y;
    }
};

// Uniform white noise in [-1, 1) from a 32-bit LCG (fixed seed: renders repeat).
struct Lcg
{
    uint32_t s = 1u;
    inline double next() { s = s * 1664525u + 1013904223u; return (double)(int32_t)s * (1.0 / 2147483648.0); }
};

inline int nextPow2(int n) { int p = 16; while (p < n) p <<= 1; return p; }

} // namespace vinyl_detail

// -----------------------------------------------------------------------------------------
class Vinyl
{
public:
    void prepare(double sampleRate, int maxBlockSize)
    {
        using namespace vinyl_detail;
        (void)maxBlockSize;
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        cFast_ = retain(kFastMs, fs_);
        cSlow_ = retain(kSlowMs, fs_);
        kFast_ = 1.0 - std::exp(-(double)kCtl / (kFastMs * 0.001 * fs_));
        kSlow_ = 1.0 - std::exp(-(double)kCtl / (kSlowMs * 0.001 * fs_));
        powerStep_ = 1.0 / (kPowerMs * 0.001 * fs_);
        jumpLen_ = (int)std::lround(kJumpMs * 0.001 * fs_);
        if (jumpLen_ < 1) jumpLen_ = 1;
        aUp_ = 1.0 / (kStartTcMs * 0.001 * fs_);
        buildSinc();

        // Delay lines and the constant latency.
        wowMax_ = (int)std::ceil(kMaxWowMs * fs_ / 1000.0 - 1e-9);
        off_ = kHalf + wowMax_ + 1;
        latency_ = off_ + kHalf;
        eScale_ = fs_ / kPdUnitRate;
        eMax_ = 4.0 * eScale_;
        wowN_ = nextPow2(off_ + wowMax_ + (int)std::ceil(eMax_) + 2 * kTaps);
        wowMaxD_ = (double)(wowN_ - 2 * kTaps);
        for (int c = 0; c < 2; ++c) wow_[c].assign((size_t)(wowN_ + kTaps), 0.0f);
        dryN_ = nextPow2(latency_ + 1);
        for (int c = 0; c < 2; ++c) dry_[c].assign((size_t)dryN_, 0.0f);
        stopN_ = nextPow2((int)std::ceil(kStopLineSec * fs_));
        for (int c = 0; c < 2; ++c) stop_[c].assign((size_t)(stopN_ + kTaps), 0.0f);
        lagLimit_ = (double)(stopN_ - 2 * kTaps - jumpLen_ - 16);

        // Fixed filters.
        const Riaa r = designRiaa(fs_);
        riaaErr_ = r.maxErrDb;
        for (int c = 0; c < 2; ++c) { riaaPre_[c].c = r.pre; riaaDe_[c].c = r.de; }
        const double agcRel = std::exp(-1.0 / (kAgcRelMs * 0.001 * fs_)), dcK = 1.0 - std::exp(-2.0 * kPi * kDcTrackHz / fs_);
        Thd* thd[3] = { &grooveThd_, &cartThd_, &preThd_ };
        const double maxGain[3] = { kGrooveMaxGainDb, kCartMaxGainDb, kPreMaxGainDb };
        for (int i = 0; i < 3; ++i) { thd[i]->rel = agcRel; thd[i]->dcK = dcK; thd[i]->envFloor = dbToGain(-maxGain[i]); }
        for (int c = 0; c < 2; ++c)
        {
            grooveThd_.hp[c].c = designHp2(kGrooveHpHz, kGrooveHpQ, fs_);
            grooveThd_.lp[c].c = designLp2(kGrooveLpHz, kGrooveLpQ, fs_);
            cartThd_.hp[c].c = designHp2(kCartHpHz, kCartHpQ, fs_);
            preThd_.hp[c].c = designHp2(kPreHpHz, kPreHpQ, fs_);
        }
        grooveThd_.lpOn = true;
        for (int k = 0; k < kClickShapes; ++k)
            clickShape_[k] = designLp2(kClickLpStart - kClickLpStep * k, kClickLpQ, fs_);
        bedBp_ = designBp2(kBedHz, kBedQ, fs_);
        nPulse_ = (int)std::floor(kClickWindowMs * 0.001 * fs_);
        if (nPulse_ < 1) nPulse_ = 1;
        envStep_ = 1.0 / (double)nPulse_;
        for (int c = 0; c < 2; ++c)
        {
            pdHp_[c].c = designHp1(kPdHpHz, fs_);
            pdLp_[c].c = designLp2(kPdLpHz, 0.70710678118654752, fs_);
        }
        clipPos_ = dbToGain(kClipPosDb);
        clipNeg_ = dbToGain(kClipNegDb);
        pdT_ = dbToGain(kPdLimitDb);
        pdPost_ = dbToGain(kPdPostDb);
        {   // the PD random walk: unit-RMS low-passed noise, updated at control rate
            const double a = 1.0 - std::exp(-2.0 * kPi * kPdRandHz * kCtl / fs_);
            randK_ = a;
            randScale_ = dbToGain(kPdRandDb) * 1e-3 * eScale_ / std::sqrt((1.0 / 3.0) * a / (2.0 - a));
        }
        amPos_ = dbToGain(kAmClipPosDb);
        amNeg_ = dbToGain(kAmClipNegDb);
        {   // hiss: first-order LP times first-order high shelf, as one biquad
            const Coefs a = designLp1(kHissLpHz, fs_), b = designHighShelf1(kHissShelfHz, kHissShelfDb, fs_);
            Coefs h;
            h.b0 = a.b0 * b.b0; h.b1 = a.b0 * b.b1 + a.b1 * b.b0; h.b2 = a.b1 * b.b1;
            h.a1 = a.a1 + b.a1; h.a2 = a.a1 * b.a1;
            for (int c = 0; c < 2; ++c) { hiss_[c].c = h; rumble_[c].c = designBp2(kRumbleHz, kRumbleQ, fs_); }
        }
        // Noise normalisation: RMS of the shaped uniform noise (variance 1/3) -> 1.
        {
            Bq a; a.c = hiss_[0].c;
            Bq r2; r2.c = rumble_[0].c;
            double eh = 0.0, er = 0.0;
            const int len = (int)(fs_ * 2.0);
            for (int i = 0; i < len; ++i)
            {
                const double x = i == 0 ? 1.0 : 0.0, h = a.run(x), q = r2.run(x);
                eh += h * h; er += q * q;
            }
            hissNorm_ = 1.0 / std::sqrt(eh / 3.0);
            rumbleNorm_ = 1.0 / std::sqrt(er / 3.0);
        }

        modelKey_ = -1;
        hpfKey_ = -1.0f;
        hpfKeyOn_ = !s_.hpfOn;
        applySettings(VinylSettings(), true);
        clearState();
        dryW_ = 0;
        for (int c = 0; c < 2; ++c) std::memset(dry_[c].data(), 0, dry_[c].size() * sizeof(float));
        power_ = s_.enabled ? 1.0 : 0.0;
        warm_ = 0;
        prepared_ = true;
    }

    void setSettings(const VinylSettings& s)
    {
        const VinylSettings old = s_;
        s_ = s;
        if (!prepared_) return;
        const bool switchOn = s_.enabled && !old.enabled && power_ <= 0.0;
        applySettings(old, switchOn);
        if (switchOn)
        {
            clearState();           // nothing old may reappear
            warm_ = latency_ + (int)(vinyl_detail::kWarmExtraMs * 0.001 * fs_);   // let the chain fill first
        }
    }

    void reset()
    {
        if (!prepared_) return;
        applySettings(s_, true);
        clearState();
        dryW_ = 0;
        for (int c = 0; c < 2; ++c) std::memset(dry_[c].data(), 0, dry_[c].size() * sizeof(float));
        power_ = s_.enabled ? 1.0 : 0.0;
        warm_ = 0;
    }

    int latency() const { return latency_; }

    void process(float* left, float* right, int numFrames)
    {
        if (!prepared_ || numFrames <= 0) return;
        if (power_ <= 0.0 && !s_.enabled && warm_ == 0) { passDry(left, right, numFrames); return; }
        int i = 0;
        while (i < numFrames)
        {
            if (ctl_ <= 0) { controlTick(); ctl_ = vinyl_detail::kCtl; }
            const int n = numFrames - i < ctl_ ? numFrames - i : ctl_;
            runChain(left + i, right + i, n);
            i += n;
            ctl_ -= n;
        }
    }

    // ---- read-outs for the tests ----
    long clickCount() const { return click_[0].count + click_[1].count; }
    long bedClickCount() const { return bed_[0].count + bed_[1].count; }
    double riaaErrorDb() const { return riaaErr_; }
    double platterSpeed() const { return v_; }
    bool stopIdle() const { return stopIdle_; }
    bool stopHeld() const { return held_; }
    double wowCentreDelay() const { return (double)off_; }
    // |H| (dB) of the linear filters along the music path, channel c, for a mono input
    // (target coefficients); analog = the same from the analog slot prototypes and an exact RIAA pair.
    double pathResponseDb(double f, int c, bool analog) const
    {
        using namespace vinyl_detail;
        const Model m = buildModel(s_.discType, s_.turntable, s_.cartridge, s_.tonearm / 100.0);
        double p2 = 1.0;
        for (int k = 0; k < kGrooveSlots; ++k) p2 *= analog ? slotMag2N(m.ch[0].groove[k], f) : coefsMag2(groove_[0][k].t, f, fs_);
        for (int k = 0; k < kCartSlots; ++k) p2 *= analog ? slotMag2N(m.ch[0].cart[k], f) : coefsMag2(cart_[0][k].t, f, fs_);
        for (int k = 0; k < kPreSlots; ++k) p2 *= analog ? slotMag2N(m.ch[c].pre[k], f) : coefsMag2(pre_[c][k].t, f, fs_);
        if (!analog) p2 *= coefsMag2(riaaPre_[0].c, f, fs_) * coefsMag2(riaaDe_[0].c, f, fs_);
        if (s_.hpfOn) p2 *= analog ? slotMag2N({ (double)s_.hpfFreq, kOutHpQ, kFilterOffDb, kFilterOffDb, 0.0 }, f)
                                   : coefsMag2(hpf_[0].t, f, fs_);
        return 10.0 * std::log10(p2) + m.pickupDb;
    }
    // Target harmonic level (linear) of the preamp PolyTHD, channel c (L / R), harmonic h.
    double preHarmonic(int c, int h) const { return preThd_.gt[c][h]; }

private:
    static double slotMag2N(const vinyl_detail::Slot& s, double f)
    {
        return (s.G0 == 0.0 && s.G1 == 0.0 && s.G2 == 0.0) ? 1.0 : vinyl_detail::slotMag2(s, f);
    }

    // Kaiser-windowed sinc, phase p = fractional delay p / kPhases, taps t = 0..15 multiply the
    // samples n - di - 8 + t. Rows 0 and kPhases are exact deltas.
    void buildSinc()
    {
        using namespace vinyl_detail;
        auto i0 = [](double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 50; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; };
        const double inv = 1.0 / i0(kKaiserBeta);
        for (int p = 0; p <= kPhases; ++p)
        {
            const double fd = (double)p / kPhases;
            double h[kTaps], sum = 0.0;
            for (int t = 0; t < kTaps; ++t)
            {
                const double x = (double)(kHalf - t) - fd, r = x / (double)kHalf;
                const double w = std::fabs(r) <= 1.0 ? i0(kKaiserBeta * std::sqrt(1.0 - r * r)) * inv : 0.0;
                const double sc = std::fabs(x) < 1e-12 ? 1.0 : std::sin(kPi * x) / (kPi * x);
                h[t] = sc * w;
                sum += h[t];
            }
            for (int t = 0; t < kTaps; ++t) sinc_[p][t] = (float)(h[t] / sum);
            if (p == 0 || p == kPhases)
                for (int t = 0; t < kTaps; ++t) sinc_[p][t] = t == (p == 0 ? kHalf : kHalf - 1) ? 1.0f : 0.0f;
        }
    }

    // Sinc read of a line written at index w (the newest sample), delay d >= kHalf samples.
    inline float sincRead(const float* buf, int mask, int w, double d) const
    {
        using namespace vinyl_detail;
        const int di = (int)d;
        const double ph = (d - (double)di) * kPhases;
        const int p = (int)ph;
        const float mu = (float)(ph - (double)p);
        const float* x = buf + ((w - di - kHalf) & mask);
        const float* h0 = sinc_[p];
        const float* h1 = sinc_[p + 1];
        float a0 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, b0 = 0.0f, b1 = 0.0f, b2 = 0.0f, b3 = 0.0f;
        for (int t = 0; t < kTaps; t += 4)
        {
            a0 += h0[t] * x[t]; a1 += h0[t + 1] * x[t + 1]; a2 += h0[t + 2] * x[t + 2]; a3 += h0[t + 3] * x[t + 3];
            b0 += h1[t] * x[t]; b1 += h1[t + 1] * x[t + 1]; b2 += h1[t + 2] * x[t + 2]; b3 += h1[t + 3] * x[t + 3];
        }
        const float a = (a0 + a1) + (a2 + a3), b = (b0 + b1) + (b2 + b3);
        return a + mu * (b - a);
    }
    // Two lines read at the same delay: one interpolated kernel, two dot products.
    inline void sincRead2(const float* bufA, const float* bufB, int mask, int w, double d, double& ya, double& yb) const
    {
        using namespace vinyl_detail;
        const int di = (int)d;
        const double ph = (d - (double)di) * kPhases;
        const int p = (int)ph;
        const float mu = (float)(ph - (double)p);
        const int base = (w - di - kHalf) & mask;
        const float* xa = bufA + base;
        const float* xb = bufB + base;
        const float* h0 = sinc_[p];
        const float* h1 = sinc_[p + 1];
        float k[kTaps];
        for (int t = 0; t < kTaps; ++t) k[t] = h0[t] + mu * (h1[t] - h0[t]);
        float a[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, b[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        for (int t = 0; t < kTaps; t += 4)
            for (int j = 0; j < 4; ++j) { a[j] += k[t + j] * xa[t + j]; b[j] += k[t + j] * xb[t + j]; }
        ya = (double)((a[0] + a[1]) + (a[2] + a[3]));
        yb = (double)((b[0] + b[1]) + (b[2] + b[3]));
    }
    static inline void writeLine(float* buf, int n, int w, float v)
    {
        buf[w] = v;
        if (w < vinyl_detail::kTaps) buf[w + n] = v;   // guard copy: reads never wrap
    }

    // Recomputes the targets of everything that depends on the settings that changed.
    void applySettings(const VinylSettings& old, bool snap)
    {
        using namespace vinyl_detail;
        const VinylSettings& s = s_;
        const int key = clampi(s.discType, 0, 1) * 6 + clampi(s.turntable, 0, 1) * 3 + clampi(s.cartridge, 0, 2);
        const bool modelChanged = key != modelKey_;
        const bool armChanged = s.tonearm != armKey_;
        const double kt = modelChanged && modelKey_ >= 0 ? kSlow_ : kFast_;    // per tick
        const double cs = modelChanged && modelKey_ >= 0 ? cSlow_ : cFast_;    // per sample
        if (modelChanged || armChanged || snap)
        {
            model_ = buildModel(s.discType, s.turntable, s.cartridge, s.tonearm / 100.0);
            for (int c = 0; c < 2; ++c)
            {
                const ChanModel& h = model_.ch[c];
                for (int k = 0; k < kGrooveSlots; ++k) groove_[c][k].setTarget(designSlot(h.groove[k], fs_), kt, snap);
                for (int k = 0; k < kCartSlots; ++k) cart_[c][k].setTarget(designSlot(h.cart[k], fs_), kt, snap);
                for (int k = 0; k < kPreSlots; ++k) pre_[c][k].setTarget(designSlot(h.pre[k], fs_), kt, snap);
                grooveThd_.setLevels(c, h.grooveH, kt, snap);
                cartThd_.setLevels(c, h.cartH, kt, snap);
                preThd_.setLevels(c, h.preH, kt, snap);
            }
            pickup_.set(dbToGain(model_.pickupDb), kt, snap);
            clipAmt_.set(model_.clip ? 1.0 : 0.0, kt, snap);
            pdGain_.set(dbToGain(model_.pdDb), kt, snap);
            leak_.set(gainOrOff(model_.leakDb, kOffDb), kt, snap);
            hissK_.set(dbToGain(model_.hissDb) * hissNorm_, kt, snap);
            rumbleK_.set(dbToGain(model_.rumbleDb) * rumbleNorm_, kt, snap);
            rotK_.set(dbToGain(model_.rotDb), kt, snap);
            modelKey_ = key;
            armKey_ = s.tonearm;
        }

        // Wow and flutter: user offsets around the model's centre values.
        wowRate_.set(centreMap(clampd(s.wowRate, 0.0, 100.0), 0.0, 50.0, 100.0, model_.wowRate, kWowRateMin, kWowRateMax), kt, snap);
        flutRate_.set(centreMap(clampd(s.flutRate, 0.0, 100.0), 0.0, 50.0, 100.0, model_.flutRate, kFlutRateMin, kFlutRateMax), kt, snap);
        const double wd = s.wowDepth <= -50.0f ? 0.0
                        : centreMap(clampd(s.wowDepth, -50.0, 50.0), -50.0, 0.0, 50.0, model_.wowMs, kWowDepthMin, kWowDepthMax);
        wowDepth_.set(std::fmin(wd * 0.001 * fs_, (double)wowMax_), cs, snap);
        const double fd = s.flutDepth <= -50.0f ? 0.0
                        : dbToGain(centreMap(clampd(s.flutDepth, -50.0, 50.0), -50.0, 0.0, 50.0, model_.flutDb, kFlutDepthMin, kFlutDepthMax));
        flutDepth_.set(fd, cs, snap);

        // Gains, Link In/Out as the equivalent effective output gain, monitor taps.
        const int mon = clampi(s.monitor, 0, 3);
        const double inDb = clampd(s.inGain, -18.0, 18.0), drive = clampd(s.drive, 0.0, 100.0);
        const double outDb = clampd(clampd(s.outGain, -18.0, 18.0) - (s.linkIO ? inDb : 0.0), -18.0, 18.0);
        const double music = (mon == 0 || mon == 1) ? 1.0 : 0.0;
        gPre_.set(dbToGain(inDb + 0.3 * drive) * music, cFast_, snap);
        gPost_.set(dbToGain(-0.3 * drive), cFast_, snap);
        gOut_.set(dbToGain(outDb), cFast_, snap);
        const double nDb = noiseKnobDb(s.noise);
        gNoise_.set((mon == 0 || mon == 2) && nDb > -999.0 ? dbToGain(nDb) : 0.0, cFast_, snap);
        gCrackle_.set((mon == 0 || mon == 3) ? 1.0 : 0.0, cFast_, snap);

        // Clicks and the crackle bed.
        double gLo = 0.0, gHi = 0.0, fLo = 0.0, fHi = 0.0;
        const bool on = crackleRangeDb(s.crackle, gLo, gHi) && densityRangeHz(s.density, fLo, fHi);
        clickCfg_.on = bedCfg_.on = on;
        if (on)
        {
            clickCfg_.nMin = fs_ / fHi; clickCfg_.nMax = fs_ / fLo;
            clickCfg_.gMin = dbToGain(gLo); clickCfg_.gMax = dbToGain(gHi);
            bedCfg_.nMin = fs_ / (fHi * kBedDensity); bedCfg_.nMax = fs_ / (fLo * kBedDensity);
            bedCfg_.gMin = dbToGain(gLo + kBedGainDb + model_.bedDb); bedCfg_.gMax = dbToGain(gHi + kBedGainDb + model_.bedDb);
        }

        // Output rumble HPF.
        if (s.hpfOn != hpfKeyOn_ || s.hpfFreq != hpfKey_ || snap)
        {
            const vinyl_detail::Coefs c = s.hpfOn ? designHp2(clampd(s.hpfFreq, 1.0, 500.0), kOutHpQ, fs_) : vinyl_detail::Coefs();
            for (int ch = 0; ch < 2; ++ch) hpf_[ch].setTarget(c, kFast_, snap);
            hpfKey_ = s.hpfFreq; hpfKeyOn_ = s.hpfOn;
        }

        // Stop / Start.
        aDown_ = clampd(1.0 / (clampd(s.stopTime, kMinSpinMs, 30000.0) * 0.001 * fs_), 0.0, 1.0);
        if (snap) snapStop();
        else if (s.stop != old.stop) setStop(s.stop);
    }

    // ---- stop / start state machine ----
    void snapStop()
    {
        using namespace vinyl_detail;
        stopTarget_ = s_.stop ? 0.0 : 1.0;
        held_ = s_.stop;
        stopIdle_ = !s_.stop;
        v_ = s_.stop ? 0.0 : 1.0;
        lag_ = fromLag_ = (double)kHalf;
        fadeLeft_ = 0;
        pendingJump_ = false;
    }
    void setStop(bool stop)
    {
        using namespace vinyl_detail;
        if (stop)
        {
            stopTarget_ = 0.0;
            if (stopIdle_) { stopIdle_ = false; v_ = 1.0; lag_ = (double)kHalf; fadeLeft_ = 0; }
            return;
        }
        stopTarget_ = 1.0;
        if (stopIdle_) return;
        if (held_) { held_ = false; v_ = 0.0; lag_ = (double)kHalf; fadeLeft_ = 0; pendingJump_ = false; return; }
        requestJump();
    }
    void requestJump()   // read the live input again (jump back to the write pointer)
    {
        using namespace vinyl_detail;
        if (fadeLeft_ > 0) { pendingJump_ = true; return; }
        fromLag_ = lag_;
        lag_ = (double)kHalf;
        fadeLeft_ = jumpLen_;
    }

    void clearState()
    {
        using namespace vinyl_detail;
        for (int c = 0; c < 2; ++c)
        {
            riaaPre_[c].clear(); riaaDe_[c].clear(); hpf_[c].clear();
            for (int k = 0; k < kGrooveSlots; ++k) groove_[c][k].clear();
            for (int k = 0; k < kCartSlots; ++k) cart_[c][k].clear();
            for (int k = 0; k < kPreSlots; ++k) pre_[c][k].clear();
            hiss_[c].clear(); rumble_[c].clear();
            std::memset(wow_[c].data(), 0, wow_[c].size() * sizeof(float));
            std::memset(stop_[c].data(), 0, stop_[c].size() * sizeof(float));
        }
        grooveThd_.clear(); cartThd_.clear(); preThd_.clear();
        const uint32_t seeds[4] = { 0x1234567u, 0x7654321u, 0x2468ACEu, 0x13579BDu };
        for (int c = 0; c < 2; ++c)
        {
            click_[c].seed0 = seeds[c]; click_[c].clear();
            bed_[c].seed0 = seeds[2 + c]; bed_[c].clear();
        }
        for (int c = 0; c < 4; ++c) noiseRng_[c].s = 0xA5A5A5u + 977u * (uint32_t)c;
        randRng_.s = 0x5EEDu;
        rand_ = 0.0;
        for (int c = 0; c < 2; ++c) { pdHp_[c].clear(); pdLp_[c].clear(); }
        wowW_ = stopW_ = 0;
        zr_ = 1.0; zi_ = 0.0; fr_ = 1.0; fi_ = 0.0;
        // smoothers snap, so nothing sweeps after a clear
        PSm* ps[] = { &gPre_, &gPost_, &gOut_, &gNoise_, &gCrackle_, &wowDepth_, &flutDepth_ };
        for (PSm* p : ps) p->cur = p->tgt;
        TSm* ts[] = { &pickup_, &clipAmt_, &pdGain_, &leak_, &hissK_, &rumbleK_, &rotK_, &wowRate_, &flutRate_ };
        for (TSm* t : ts) t->cur = t->tgt;
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < kGrooveSlots; ++k) groove_[c][k].setTarget(groove_[c][k].t, kFast_, true);
            for (int k = 0; k < kCartSlots; ++k) cart_[c][k].setTarget(cart_[c][k].t, kFast_, true);
            for (int k = 0; k < kPreSlots; ++k) pre_[c][k].setTarget(pre_[c][k].t, kFast_, true);
            hpf_[c].setTarget(hpf_[c].t, kFast_, true);
            Thd* th[3] = { &grooveThd_, &cartThd_, &preThd_ };
            for (Thd* t : th) { for (int h = 0; h <= kMaxN; ++h) t->g[c][h] = t->gt[c][h]; t->updateOrder(c); t->moving = false; }
        }
        snapStop();
        updateRates();
        ctl_ = 0;
    }

    void updateRates()
    {
        const double w = 2.0 * vinyl_detail::kPi * wowRate_.cur / fs_, f = 2.0 * vinyl_detail::kPi * flutRate_.cur / fs_;
        wc_ = std::cos(w); ws_ = std::sin(w);
        fc_ = std::cos(f); fsn_ = std::sin(f);
    }

    // Control rate: coefficient glides, scalar glides, LFO rates and renormalisation, PD walk.
    void controlTick()
    {
        using namespace vinyl_detail;
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < kGrooveSlots; ++k) groove_[c][k].tick();
            for (int k = 0; k < kCartSlots; ++k) cart_[c][k].tick();
            for (int k = 0; k < kPreSlots; ++k) pre_[c][k].tick();
            hpf_[c].tick();
        }
        grooveThd_.tick(); cartThd_.tick(); preThd_.tick();
        pickup_.tick(); clipAmt_.tick(); pdGain_.tick(); leak_.tick();
        hissK_.tick(); rumbleK_.tick(); rotK_.tick();
        const bool r1 = wowRate_.tick(), r2 = flutRate_.tick();
        if (r1 || r2) updateRates();
        double m = zr_ * zr_ + zi_ * zi_, g = 0.5 * (3.0 - m);
        zr_ *= g; zi_ *= g;
        m = fr_ * fr_ + fi_ * fi_; g = 0.5 * (3.0 - m);
        fr_ *= g; fi_ *= g;
        rand_ += randK_ * (randRng_.next() - rand_);
        PSm* ps[] = { &gPre_, &gPost_, &gOut_, &gNoise_, &gCrackle_, &flutDepth_ };
        for (PSm* p : ps) p->settle(1e-9);
        wowDepth_.settle(1e-7);
        noiseOn_ = !(gNoise_.cur == 0.0 && gNoise_.tgt == 0.0);
        crackleLive_ = !(gCrackle_.cur == 0.0 && gCrackle_.tgt == 0.0);
    }

    void passDry(float* left, float* right, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            dry_[0][(size_t)dryW_] = left[i];
            dry_[1][(size_t)dryW_] = right[i];
            const int r = (dryW_ - latency_) & (dryN_ - 1);
            left[i] = dry_[0][(size_t)r];
            right[i] = dry_[1][(size_t)r];
            dryW_ = (dryW_ + 1) & (dryN_ - 1);
        }
    }

    // One control segment (n <= kCtl samples) of the whole chain, stage by stage in signal-flow order,
    // with the power crossfade.
    void runChain(float* left, float* right, int n)
    {
        using namespace vinyl_detail;
        double* M = bA_;
        double* S = bB_;
        double* nl = bNL_;
        double* nr = bNR_;
        double* crk = bCrk_;
        double* zi = bZi_;
        double* t0 = bT0_;
        double* t1 = bT1_;
        float dryL[kCtl], dryR[kCtl];
        const int dryMask = dryN_ - 1, wowMask = wowN_ - 1;

        // ---- dry (latency-aligned) path, input gain + drive, M/S encode ----
        for (int i = 0; i < n; ++i)
        {
            const float inL = left[i], inR = right[i];
            dry_[0][(size_t)dryW_] = inL;
            dry_[1][(size_t)dryW_] = inR;
            const int dr = (dryW_ - latency_) & dryMask;
            dryL[i] = dry_[0][(size_t)dr];
            dryR[i] = dry_[1][(size_t)dr];
            dryW_ = (dryW_ + 1) & dryMask;
            const double g = gPre_.next(), xl = (double)inL * g, xr = (double)inR * g;
            M[i] = 0.5 * (xl + xr);
            S[i] = 0.5 * (xl - xr);
            crk[i] = gCrackle_.next();
        }
        // ---- platter: the wow LFO (one phase for both walls) ----
        {
            double zr = zr_, zz = zi_;
            const double c = wc_, s = ws_;
            for (int i = 0; i < n; ++i) { const double r = zr * c - zz * s; zz = zr * s + zz * c; zr = r; zi[i] = zz; }
            zr_ = zr; zi_ = zz;
        }

        // ---- surface noise and crackle bed (L / R); first, as it also excites the stylus ----
        if (noiseOn_)
        {
            const double hissK = hissK_.cur, rumM = rumbleK_.cur * kRumbleM, rumS = rumbleK_.cur * kRumbleS, rotK = rotK_.cur;
            for (int i = 0; i < n; ++i)
            {
                nl[i] = noiseRng_[0].next(); nr[i] = noiseRng_[1].next();
                t0[i] = noiseRng_[2].next(); t1[i] = noiseRng_[3].next();
            }
            pairBlock(hiss_[0], hiss_[1], nl, nr, n);
            pairBlock(rumble_[0], rumble_[1], t0, t1, n);
            for (int i = 0; i < n; ++i)
            {
                const double g = gNoise_.next(), rM = rumM * t0[i], rS = rumS * t1[i] + rotK * zi[i];   // + platter tone
                nl[i] = g * (hissK * nl[i] + rM + rS);
                nr[i] = g * (hissK * nr[i] + rM - rS);
            }
        }
        else for (int i = 0; i < n; ++i) nl[i] = nr[i] = 0.0;
        if ((crackleLive_ && bedCfg_.on) || bed_[0].ringing || bed_[1].ringing)
            for (int i = 0; i < n; ++i)
            {
                nl[i] += crk[i] * bed_[0].tick(bedCfg_, clickShape_, nPulse_, envStep_, &bedBp_);
                nr[i] += crk[i] * bed_[1].tick(bedCfg_, clickShape_, nPulse_, envStep_, &bedBp_);
            }

        // ---- cutting: RIAA pre-emphasis, groove nonlinearity, groove bank ----
        pairBlock(riaaPre_[0], riaaPre_[1], M, S, n);
        if (grooveThd_.active()) grooveThd_.block(M, S, n, t0, t1);
        for (int k = 0; k < kGrooveSlots; ++k) pairBlock(groove_[0][k], groove_[1][k], M, S, n);

        // ---- stylus: clicks, cartridge nonlinearity and resonance bank ----
        if ((crackleLive_ && clickCfg_.on) || click_[0].ringing || click_[1].ringing)
            for (int i = 0; i < n; ++i)
            {
                M[i] += crk[i] * click_[0].tick(clickCfg_, clickShape_, nPulse_, envStep_, nullptr);
                S[i] += crk[i] * click_[1].tick(clickCfg_, clickShape_, nPulse_, envStep_, nullptr);
            }
        if (cartThd_.active()) cartThd_.block(M, S, n, t0, t1);
        for (int k = 0; k < kCartSlots; ++k) pairBlock(cart_[0][k], cart_[1][k], M, S, n);

        // ---- wow + stylus phase distortion ----
        {
            const double pick = pickup_.cur, g2 = 2.0 * pdGain_.cur * pick;
            float* wM = wow_[0].data();
            float* wS = wow_[1].data();
            for (int i = 0; i < n; ++i)
            {
                const double m = M[i] * pick, s = S[i] * pick;
                const int w = (wowW_ + i) & wowMask;
                writeLine(wM, wowN_, w, (float)m);
                writeLine(wS, wowN_, w, (float)s);
                // groove walls: EH M' + EV S' and EH M' - EV S', M', S' = music + kNoise noise
                t0[i] = g2 * (M[i] + S[i]) + 2.0 * pdGain_.cur * kNoiseToPd * nl[i];
                t1[i] = g2 * (M[i] - S[i]) + 2.0 * pdGain_.cur * kNoiseToPd * nr[i];
            }
            pairBlock(pdHp_[0], pdHp_[1], t0, t1, n);
            pairBlock(pdLp_[0], pdLp_[1], t0, t1, n);
            const double T = pdT_, post = pdPost_ * eScale_, rnd = rand_ * randScale_, off = (double)off_;
            for (int i = 0; i < n; ++i)
            {
                const float el = (float)std::fabs(t0[i]), er = (float)std::fabs(t1[i]), Tf = (float)T;
                const float ql = el * Tf / (Tf + el), qr = er * Tf / (Tf + er);   // soft limit, abs mode
                const double e = (double)(ql > qr ? ql : qr) * post + rnd;
                const double d = clampd(off + e + wowDepth_.next() * zi[i], (double)kHalf, wowMaxD_);
                sincRead2(wM, wS, wowMask, (wowW_ + i) & wowMask, d, M[i], S[i]);
            }
            wowW_ = (wowW_ + n) & wowMask;
        }

        // ---- flutter AM ----
        {
            double fr = fr_, fi = fi_;
            const double c = fc_, s = fsn_, P = amPos_, Ng = -amNeg_;
            for (int i = 0; i < n; ++i)
            {
                const double r = fr * c - fi * s; fi = fr * s + fi * c; fr = r;
                const double d = flutDepth_.next();
                if (d != 0.0)
                {
                    double am = d * fi;
                    am = am > P ? P : (am < Ng ? Ng : am);
                    M[i] *= 1.0 + am;
                    S[i] *= 1.0 + am;
                }
            }
            fr_ = fr; fi_ = fi;
        }

        // ---- M/S decode with crosstalk leak; from here on A = L, B = R ----
        {
            const double k = leak_.cur;
            if (k != 0.0)
                for (int i = 0; i < n; ++i) { const double m = M[i] + k * S[i], s = S[i] + k * M[i]; M[i] = m + s; S[i] = m - s; }
            else
                for (int i = 0; i < n; ++i) { const double m = M[i], s = S[i]; M[i] = m + s; S[i] = m - s; }
        }
        double* L = M;
        double* R = S;

        // ---- phono preamp: RIAA de-emphasis, nonlinearity, tone bank ----
        pairBlock(riaaDe_[0], riaaDe_[1], L, R, n);
        if (preThd_.active()) preThd_.block(L, R, n, t0, t1);
        for (int k = 0; k < kPreSlots; ++k) pairBlock(pre_[0][k], pre_[1][k], L, R, n);

        // ---- asymmetric soft clipper, order 2 ----
        if (clipAmt_.cur > 0.0)
        {
            const double a = clipAmt_.cur, Tp = clipPos_, Tn = clipNeg_;
            for (int i = 0; i < n; ++i)
            {
                const double l = L[i], r = R[i], Tl = l >= 0.0 ? Tp : Tn, Tr = r >= 0.0 ? Tp : Tn;
                L[i] = l + a * (l * Tl / std::sqrt(Tl * Tl + l * l) - l);
                R[i] = r + a * (r * Tr / std::sqrt(Tr * Tr + r * r) - r);
            }
        }

        // ---- drive out, + surface noise, output rumble HPF ----
        for (int i = 0; i < n; ++i) { const double g = gPost_.next(); L[i] = L[i] * g + nl[i]; R[i] = R[i] * g + nr[i]; }
        pairBlock(hpf_[0], hpf_[1], L, R, n);

        // ---- stop / start, output gain, module power ----
        const double target = s_.enabled ? 1.0 : 0.0;
        for (int i = 0; i < n; ++i)
        {
            float oL, oR;
            stopTick((float)L[i], (float)R[i], oL, oR);
            const double g = gOut_.next(), yl = (double)oL * g, yr = (double)oR * g;
            if (warm_ > 0) --warm_;
            else if (power_ != target)
                power_ = power_ < target ? (power_ + powerStep_ < target ? power_ + powerStep_ : target)
                                         : (power_ - powerStep_ > target ? power_ - powerStep_ : target);
            if (power_ >= 1.0) { left[i] = (float)yl; right[i] = (float)yr; }
            else if (power_ <= 0.0) { left[i] = dryL[i]; right[i] = dryR[i]; }
            else
            {
                left[i] = (float)((double)dryL[i] + (yl - (double)dryL[i]) * power_);
                right[i] = (float)((double)dryR[i] + (yr - (double)dryR[i]) * power_);
            }
        }
    }

    inline void stopTick(float l, float r, float& oL, float& oR)
    {
        using namespace vinyl_detail;
        const int mask = stopN_ - 1;
        float* bL = stop_[0].data();
        float* bR = stop_[1].data();
        writeLine(bL, stopN_, stopW_, l);
        writeLine(bR, stopN_, stopW_, r);
        const int w = stopW_;
        stopW_ = (stopW_ + 1) & mask;
        if (stopIdle_)
        {
            const int t = (w - kHalf) & mask;
            oL = bL[t]; oR = bR[t];
            return;
        }
        // platter speed
        if (stopTarget_ == 0.0)
        {
            v_ -= v_ * aDown_;
            if (v_ < kStopMute) { v_ = 0.0; held_ = true; fadeLeft_ = 0; pendingJump_ = false; }
        }
        else v_ += (1.0 - v_) * aUp_;
        if (held_) { oL = oR = 0.0f; return; }
        lag_ += 1.0 - v_;
        if (fadeLeft_ > 0) fromLag_ += 1.0 - v_;
        if (fadeLeft_ == 0 && lag_ > lagLimit_) { fromLag_ = lag_; lag_ -= 0.5 * (double)stopN_; fadeLeft_ = jumpLen_; }
        float yl = sincRead(bL, mask, w, lag_), yr = sincRead(bR, mask, w, lag_);
        if (fadeLeft_ > 0)
        {
            const float a = 1.0f - (float)fadeLeft_ / (float)jumpLen_;
            const float zl = sincRead(bL, mask, w, fromLag_), zr = sincRead(bR, mask, w, fromLag_);
            yl = zl + (yl - zl) * a;
            yr = zr + (yr - zr) * a;
            if (--fadeLeft_ == 0 && pendingJump_) { pendingJump_ = false; requestJump(); }
        }
        const float g = (float)v_;   // a velocity cartridge: level follows the platter speed
        oL = yl * g;
        oR = yr * g;
        // back at speed: settle onto the exact live tap, then go idle
        if (stopTarget_ == 1.0 && v_ >= 1.0 - 1e-5 && fadeLeft_ == 0)
        {
            v_ = 1.0;
            if (lag_ != (double)kHalf) requestJump();
            else stopIdle_ = true;
        }
    }

    // ---- state ----
    double fs_ = 44100.0;
    bool prepared_ = false;
    VinylSettings s_;
    vinyl_detail::Model model_ {};
    int modelKey_ = -1;
    float armKey_ = -1.0f, hpfKey_ = -1.0f;
    bool hpfKeyOn_ = false;

    double cFast_ = 0.0, cSlow_ = 0.0, kFast_ = 1.0, kSlow_ = 1.0, powerStep_ = 0.001;
    double power_ = 0.0;
    int warm_ = 0, ctl_ = 0;

    // latency, lines
    int latency_ = 458, off_ = 450, wowMax_ = 441, wowN_ = 1024, dryN_ = 512, stopN_ = 262144, dryW_ = 0, wowW_ = 0, stopW_ = 0;
    double wowMaxD_ = 990.0, eScale_ = 1.0, eMax_ = 4.0;
    std::vector<float> wow_[2], dry_[2], stop_[2];
    float sinc_[vinyl_detail::kPhases + 1][vinyl_detail::kTaps] = {};

    // filters
    vinyl_detail::Bq riaaPre_[2], riaaDe_[2];
    double riaaErr_ = 0.0;
    vinyl_detail::SBq groove_[2][vinyl_detail::kGrooveSlots], cart_[2][vinyl_detail::kCartSlots], pre_[2][vinyl_detail::kPreSlots];
    vinyl_detail::SBq hpf_[2];
    vinyl_detail::Thd grooveThd_, cartThd_, preThd_;

    // smoothed values
    vinyl_detail::PSm gPre_, gPost_, gOut_, gNoise_, gCrackle_, wowDepth_, flutDepth_;
    vinyl_detail::TSm pickup_, clipAmt_, pdGain_, leak_, hissK_, rumbleK_, rotK_, wowRate_, flutRate_;

    // wow / flutter / phase distortion
    double zr_ = 1.0, zi_ = 0.0, fr_ = 1.0, fi_ = 0.0, wc_ = 1.0, ws_ = 0.0, fc_ = 1.0, fsn_ = 0.0;
    double amPos_ = 0.5, amNeg_ = 0.5;
    vinyl_detail::Bq pdHp_[2], pdLp_[2];
    double pdT_ = 0.47, pdPost_ = 1.0, rand_ = 0.0, randK_ = 0.0, randScale_ = 0.0, clipPos_ = 2.24, clipNeg_ = 2.82;
    vinyl_detail::Lcg randRng_;

    // clicks and noise
    vinyl_detail::ClickCfg clickCfg_, bedCfg_;
    vinyl_detail::Clicker click_[2], bed_[2];
    vinyl_detail::Coefs clickShape_[vinyl_detail::kClickShapes], bedBp_;
    int nPulse_ = 5;
    double envStep_ = 0.2;
    vinyl_detail::Lcg noiseRng_[4];
    vinyl_detail::Bq hiss_[2], rumble_[2];

    // segment scratch (kCtl samples)
    double bA_[vinyl_detail::kCtl] = {}, bB_[vinyl_detail::kCtl] = {}, bNL_[vinyl_detail::kCtl] = {}, bNR_[vinyl_detail::kCtl] = {};
    double bCrk_[vinyl_detail::kCtl] = {}, bZi_[vinyl_detail::kCtl] = {}, bT0_[vinyl_detail::kCtl] = {}, bT1_[vinyl_detail::kCtl] = {};
    double hissNorm_ = 1.0, rumbleNorm_ = 1.0;
    bool noiseOn_ = true, crackleLive_ = true;

    // stop / start
    double v_ = 1.0, stopTarget_ = 1.0, lag_ = 8.0, fromLag_ = 8.0, aDown_ = 0.0, aUp_ = 0.0, lagLimit_ = 1000.0;
    int fadeLeft_ = 0, jumpLen_ = 441;
    bool stopIdle_ = true, held_ = false, pendingJump_ = false;
};

} // namespace auxiox

#endif // AUXIOX_VINYL_H

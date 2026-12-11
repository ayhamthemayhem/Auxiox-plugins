// console.h - Auxiox CONSOLE module (shared by every Auxiox plugin): a mixing-console saturator
// with a two-stage multiband compander.
//
// SPDX-License-Identifier: MIT
//
// Signal flow, per sample, for both channels (L / R, or Mid / Side in the M and S modes):
//
//   x ─► Input ─► [M/S encode] ─┬─────────────────────────── dry ring (L samples) ──────────┐
//                               └─► M/S In (selected side) ─► PRE-EQ ─► COMPANDER ─► SATURATOR
//        ─► POST-EQ = wet ─► wet / dry Mix ─► [M/S decode] ─► Output ─► power crossfade ─► out
//
//   PRE / POST-EQ  low shelf 200 Hz, high shelf 2550 Hz (Q 0.75), bell; RBJ biquads, DF-I, double.
//   COMPANDER      two identical stages: four overlapping bands (HP 9k / HP 3k / LP 80 Hz /
//                  residual), each a parallel ("side-chain") gain cell that falls
//                  from a low-level boost G to k G above -40 dB; stage = xs + 0.5 sum(bands),
//                  blended with its input.
//   SATURATOR      model A (iron: pre-filters, peak-normalised harmonic polynomial, |x|^(1/11)
//                  shaper, tonal biquads, coupling caps, asymmetric rail limiter) or model B
//                  (valve / op-amp: two odd + even gain-cell pairs, a power clipper with sagging
//                  rails), 2x oversampled at 44.1 / 48 kHz, 1x from 60 kHz up.
//
// Latency: the 2x oversampler is a 59-tap equiripple half-band FIR used for both interpolation
// and decimation (polyphase: 15 multiplies per branch, the other branch a pure delay). Each
// filter delays 29 samples at the 2x rate, so the pair delays exactly L = 29 base-rate samples.
// latency() is 29 at any rate below 60 kHz and 0 above (1x). It never changes with settings:
// the saturator's Off position, the dry path of Mix and the module's own bypass all read the
// same delay lines. Off (power) = the input delayed by L, bit-exact.
//
// Filter choice: passband flat (+-0.0002 dB) to 0.408 fs (18.0 kHz at 44.1, 19.6 kHz at 48),
// -6 dB at fs/2, stopband >= 91.7 dB from 0.592 fs. A passband to 0.45 fs with >= 90 dB of
// stopband would need ~107 taps; 59 taps keeps the 90 dB and costs 30 multiply-adds per channel
// per sample, small next to the models. The up / down pair is -1.1 dB at 20 kHz at 44.1 kHz and
// flat to 20 kHz at 48 kHz. Aliasing: what the filters control (decimator folds, interpolator
// images) measures < -100 dB; harmonics above 2 fs fold inside the 2x domain before any filter
// (model A's h7 polynomial, |x| kink and rail limiter at Gain 100 put those near -20 dB for a
// 15 kHz sine at -18 dBFS; only a higher oversampling factor would reduce them).
//
// Design notes:
//   * Coefficient smoothing: every gain-like value and every EQ / band-filter coefficient
//     glides per sample with the 10 ms one-pole, then snaps to its target once 1e-9 of the step
//     remains (counted, so settled values cost nothing).
//   * Stage trim: each stage carries its own trim inside its blend: x' = x + blend (gStg yStg - x).
//     A single trim gComp after both stages would make Blend 0 louder than the input (the neutral
//     check would fail). gStg is set at prepare so a 1 kHz sine passes a stage at 0 dB with Ratio 1
//     (gStg^2 = that single gComp).
//   * Band "Off": the band keeps its state-0 filter and weight w = 0 (no dynamics).
//   * Program-dependent release time is fixed at 0 ms, so d = 0 and the release is always crel.
//   * Gain computer threshold: T = dB(T'(R)) (-40 dB above Ratio 1.25).
//   * Model A PolyTHD: n = max(e2, 1) and |x / n| <= 1.5. FLOOR = 1, not 1e-3: with 1e-3 the
//     polynomial runs normalised at every level, giving a fixed ~6 % THD at every Gain, so the
//     h6 / h7 tail would not rise with Gain (the harmonic-signature check). With 1 it is a
//     plain polynomial up to unit level and peak-normalised above. The 1.5 bound catches the
//     10 ms lag of e2 after a jump (otherwise xn^7 explodes). A1/B1 = 50 ms, A2/B2 = 10 ms,
//     BQ_t1 = HP 20 Hz, BQ_t2 = LP 18 kHz. n comes from the envelope up to the previous sample
//     and 1/n is tracked by a Newton step (speed; inaudible).
//   * Model A tonal biquads: +1 dB bell at 100 Hz (Q 0.7), -0.5 dB bell at 3 kHz (Q 1), LP 22 kHz
//     at the oversampled rate; the other six are flat. FO_1..3: HP 5 Hz. FO_1 * FO_2 * 0.9851446
//     run as one biquad (identical response).
//   * Rail limiter: the dB(4.5) / dB(4.6) polarity make-up is the gain of the stage that drives
//     the rails, normalised back afterwards: y = clip_U(gA v) / gA. So the rails sit at
//     +U / gA+ = 0.437 and -U / gA- = -0.432 (U = dB(-2.69)), the residual slopes are
//     dB(-32.5) / dB(-32.97) and the small-signal gain is unity. The other order (limit at U, then
//     x gA) would make every Gain setting 4.5 dB louder (+6 dB at the defaults) although the
//     satIn / satOut tables are unity at Gain 0, and with the rails at U the Gain sweep of the
//     level-tracking check would rise +5.8 dB at Gain 100. The tables keep satOut at -11 dB from
//     Gain 75 to 100 while satIn rises 7 dB, which only levels out if the limiter absorbs those
//     7 dB at -18 dBFS: these rails do (sweep within 2 dB). Consequence: at Gain 50 model A clips
//     peaks above about -12.7 dBFS at its input (after the compander), so hot material wants a
//     lower Gain or Input.
//   * Model B: gain cells gc = 1/sqrt(1 + (D x)^2) (K = 1, n = 2, m = 0.5) with D = dB(driveB);
//     o1 = o2 = 1 with s1 = -1, s2 = +0.15. With o = 0 / s1 = 1, w = t - c1 would cancel the
//     signal itself (output ~ the rectified even cell); with o = 1 the cells model the deviation
//     from linear: w = t gc(Dt) + 0.15 |t| (1 - gc(Dt)). BQ_B1 = HP 10 Hz, Leaky1 / Leaky3 =
//     first-order HP 10 Hz, BQ_B12 = LP 20 kHz, the rest flat. Power clipper: n = 4, m = 0.25,
//     rails rest at +-1, sag time 11.3 ms, pull 0.5, limits 0.5..1.2, all on the cell output
//     scaled by D (so the rails sit where the cells put the signal at every Gain).
//   * Saturator Type changes crossfade over 20 ms (both models run during the fade); Off is the
//     plain L-sample delay, so Off is exact and costs no oversampling.
//   * Stereo Mode: Mid or Side processes that component, the other stays dry. Switching between
//     Stereo and M/S dips to the dry signal for 20 ms each way (the processing states change
//     domain and are cleared at the bottom of the dip); Mid <-> Side crossfades directly.
//     M/S In is a gain on the selected component's wet path (after the dry tap).
//   * Not implemented: the VU meter, its source and calibration (MODULES.md: meters not exposed).
//
// Real time: no allocation anywhere (fixed arrays); prepare() only designs coefficients.
// CPU (Apple M4, -O2, ns per stereo frame at 44.1 kHz, tests/console_test.cpp): defaults ~112,
// saturator Off ~36, all on with model A / B ~130 / ~123, transient worst (automation plus model
// A <-> B crossfades, both models running) ~190. Divides avoided in model A; double precision
// throughout. The compander cells run as 8 lanes (4 bands x 2 channels).

#ifndef AUXIOX_CONSOLE_H
#define AUXIOX_CONSOLE_H

#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>

namespace auxiox {

struct ConsoleSettings
{
    float inputDb    = 0.0f;     // -24..24 dB, before everything (also the dry path)
    float outputDb   = 0.0f;     // -24..24 dB, after Mix
    int   stereoMode = 0;        // 0 Stereo, 1 Mid, 2 Side
    float msGainDb   = 0.0f;     // -24..24 dB, the selected component's input (Mid / Side modes)
    bool  preEqOn    = true;
    float preLowDb   = 0.0f;     // -36..36 dB, low shelf 200 Hz
    float preBellDb  = 0.0f;     // -18..18 dB
    float preBellHz  = 740.0f;   // 40..10000 Hz
    float preBellQ   = 4.05f;    // 0.5..100
    float preHighDb  = 0.0f;     // -36..36 dB, high shelf 2550 Hz
    float ratio      = 2.0f;     // 1..4, compander
    int   lpBand     = 0;        // 0 80 Hz, 1 160 Hz, 2 380 Hz, 3 Off
    int   hpBand     = 0;        // 0 3 kHz, 1 1.5 kHz, 2 750 Hz, 3 Off
    bool  flip       = false;    // residual-band polarity flip
    float blend      = 100.0f;   // %, compander parallel mix
    int   satType    = 0;        // 0 model A, 1 model B, 2 Off
    float drive      = 50.0f;    // 0..100, saturator Gain
    bool  postEqOn   = true;
    float postLowDb  = 0.0f;
    float postBellDb = 0.0f;
    float postBellHz = 740.0f;
    float postBellQ  = 4.05f;
    float postHighDb = 0.0f;
    float mix        = 100.0f;   // %, global wet / dry
    bool  enabled    = false;    // module power
};

namespace console_detail {

constexpr double kPi      = 3.14159265358979323846;
constexpr double kHalf6dB = 0.50118723362727224;     // -6 dB
constexpr double kSmoothMs = 10.0;                   // gain / coefficient smoothing
constexpr double kPowerMs  = 30.0;                   // module power crossfade (MODULES.md)
constexpr double kSwitchMs = 20.0;                   // saturator type / stereo mode crossfades
constexpr int    kRing = 64, kRingMask = kRing - 1;  // dry / bypass delay rings (>= L + 1)

// ---- 2x oversampler: 59-tap equiripple half-band (Remez, passband 0.204 / stopband 0.296 of
// the 2x rate, ripple 2.6e-5 = -91.7 dB). Taps h[c +- (2i+1)] = kHb[i] / 2, h[c] = 1/2, the other
// even offsets are zero. Both branches use kHb: interpolation x2 gain makes them kHb, decimation
// takes kHb / 2.
constexpr int kHbK = 14;
constexpr int kLatency2x = 2 * kHbK + 1;             // 29 base-rate samples for the pair
constexpr double kHb[kHbK + 1] = {
     0.63385364015972556, -0.20403530009707052, 0.11411733473965506, -0.073283243715234619,
     0.049356044274408505, -0.033614426025562846, 0.022698665532982172, -0.014996056187709231,
     0.0095865598421609882, -0.0058650673935805664, 0.0033899015376122055, -0.001818874196950757,
     0.00088171935706732514, -0.00036745353952734707, 0.00012239729892677735 };
constexpr int kHist = 32, kHistMask = kHist - 1;     // >= 2k + 2 taps

// ---- model A pre-filters, [b0, b1, b2, a1, a2].
// Rows: 88.2 kHz (44.1 x 2), 96 kHz (48 x 2), 176.4 kHz, 192 kHz. pre2 is first order.
constexpr double kPreRate[4] = { 88200.0, 96000.0, 176400.0, 192000.0 };
constexpr double kPre1[4][5] = {
    { 0.8865633292887779, 0.34336347226368102, -0.043577354456215904, 0.20873446387761824, -0.022385016781375226 },
    { 0.8576573083621335, 0.33018347996791625, -0.040741060299207231, 0.15970085878700674, -0.012601130756164146 },
    { 0.55517148833985663, 0.20173423925173037, -0.017913991031331494, -0.37767464903608117, 0.11666638559633657 },
    { 0.50864169509869817, 0.18289356660568701, -0.015359209993248243, -0.46627193077924167, 0.14244798249037871 } };
constexpr double kPre2[4][3] = {      // [b0, b1, a1]
    { 1.2693909012219926, -0.26404892704098193,  0.0053419741810108706 },
    { 1.2914152151282767, -0.31866328778873398, -0.027248072660457239 },
    { 1.4377999047790544, -0.73192315258694896, -0.29412324780789445 },
    { 1.4530412106847554, -0.78786304022483045, -0.33482182954007511 } };

// ---- model A PolyTHD: h1..h7, wet gain
constexpr double kH2 = 0.0029682467434632431, kH3 = 0.0067920363261718434, kH4 = 0.0022335722228305306;
constexpr double kH5 = 0.0041020410298660678, kH6 = 0.058210321777087126,  kH7 = 0.13228177080099346;
constexpr double kGwet  = 1.2161860466003418;
constexpr double kFloor = 1.0;                       // see the design notes above
constexpr double kXnMax = 1.5;
constexpr double kTrimA = 0.9851446;
// Rail limiter: driveA = 5 -> T = -0.2 - 49.8 * 5 / 99.98 dB.
constexpr double kDriveA = 5.0;
constexpr double kSlopeP = 0.023713737056616554;     // dB(-32.5)
constexpr double kSlopeN = 0.022464667759918656;     // dB(-32.97)
constexpr double kMakeP  = 1.6788040181225603;       // dB(4.5)
constexpr double kMakeN  = 1.6982436524617444;       // dB(4.6)

// ---- model B
constexpr double kEvenShare = 0.15;                  // s2
constexpr double kSagMs = 11.34, kSagPull = 0.5;     // rails: a = P(11.34 ms) (0.999 at 88.2k)
constexpr double kRailMax = 1.2, kRailMin = 0.5;

inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
// One-pole coefficient: P(t) = exp(-1 / (t_ms 0.001 fs)), 0 for t <= 0.
inline double pole(double ms, double fs) { return ms > 0.0 ? std::exp(-1.0 / (ms * 0.001 * fs)) : 0.0; }
inline double clampd(double v, double lo, double hi) { return std::fmin(std::fmax(v, lo), hi); }   // branch-free
inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Piecewise-linear laws, flat outside the end points.
struct Pt { double x, y; };
template <int N>
inline double law(const Pt (&p)[N], double v)
{
    if (v <= p[0].x) return p[0].y;
    for (int i = 1; i < N; ++i)
        if (v <= p[i].x) return p[i - 1].y + (p[i].y - p[i - 1].y) * (v - p[i - 1].x) / (p[i].x - p[i - 1].x);
    return p[N - 1].y;
}
// Ratio -> band output level (dB).
constexpr Pt kRatioOut[] = { {1.0, 0.0}, {1.1, -0.3}, {1.2, -1.4}, {1.3, -2.5}, {1.4, -4.2}, {1.5, -5.5},
                             {1.6, -7.3}, {1.7, -8.6}, {2.0, -9.5}, {2.2, -11.1}, {2.5, -13.5},
                             {3.0, -15.5}, {4.0, -18.0} };
// Gain -> satIn / satOut (dB) and model B drive (dB).
constexpr Pt kSatInA[]  = { {0, -19.5}, {50, 5.5}, {100, 19.5} };
constexpr Pt kSatOutA[] = { {0, 19.5}, {50, -4.0}, {75, -11.0}, {100, -11.0} };
constexpr Pt kSatInB[]  = { {0, -12.0}, {25, -4.5}, {50, 1.5}, {75, 3.5}, {100, 12.0} };
constexpr Pt kSatOutB[] = { {0, 12.0}, {25, 5.0}, {50, -1.0}, {75, -3.5}, {100, -4.0} };
constexpr Pt kDriveB[]  = { {0, -3.0}, {25, -1.0}, {50, 1.0}, {75, 4.5}, {100, 10.5} };

// Saturator tables for a model (0 A, 1 B) at a Gain: dB values.
struct SatLaw { double inDb, outDb, driveDb; };
inline SatLaw satLaw(int model, double gain)
{
    if (model == 1) return { law(kSatInB, gain), law(kSatOutB, gain), law(kDriveB, gain) };
    return { law(kSatInA, gain), law(kSatOutA, gain), kDriveA };
}

// Band dynamics from the Ratio (threshold -40 dB, make-up 0 dB).
struct BandLaw { double k, c, T, G, outDb, Ldb; };
inline BandLaw bandLaw(double R)
{
    BandLaw b;
    const double thr = -40.0, makeup = 0.0;
    if (R > 1.0)       b.k = 1.0062 / std::pow(R, 3.0 - std::log10(R)) - 0.0062;
    else if (R >= 0.5) b.k = std::pow(2.0, 8.0 * (1.0 - R));
    else               b.k = (std::pow(0.35, -0.2 * R) - 2.77e-5) * (-0.3) / 0.34997;
    const double Tp = (R >= 0.5 && R <= 1.25) ? thr + 25.0 - 20.0 * R : thr;
    const double g0 = dbToGain(Tp), q = g0 / (g0 + 1.0);
    b.c = b.k < 1.0 ? 0.5 : 0.25;
    b.Ldb = 20.0 * std::log10(std::fabs(b.k + (1.0 - b.k) * q * ((b.c + 1.0) * q * (1.0 - q) + 1.0)));
    b.outDb = clampd(law(kRatioOut, R), -18.0, 0.0);
    b.G = dbToGain(std::fmin(b.outDb + makeup - b.Ldb, 40.0));
    b.T = g0;
    return b;
}
constexpr double kHpHz[3][2] = { { 9000.0, 3000.0 }, { 4500.0, 1500.0 }, { 2250.0, 750.0 } };
constexpr double kLpHz[3] = { 80.0, 160.0, 380.0 };

// ---- biquads ------------------------------------------------------------------------------
struct BqC { double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; };
struct FoC { double b0 = 1.0, b1 = 0.0, a1 = 0.0; };

inline bool sameC(const BqC& a, const BqC& b)
{
    return a.b0 == b.b0 && a.b1 == b.b1 && a.b2 == b.b2 && a.a1 == b.a1 && a.a2 == b.a2;
}
inline BqC norm(double b0, double b1, double b2, double a0, double a1, double a2)
{
    const double i = 1.0 / a0;
    return { b0 * i, b1 * i, b2 * i, a1 * i, a2 * i };
}
// RBJ cookbook (bilinear, prewarped at f0).
inline BqC peak(double f, double Q, double db, double fs)
{
    const double A = std::pow(10.0, db / 40.0), w = 2.0 * kPi * std::fmin(f, 0.45 * fs) / fs;
    const double al = std::sin(w) / (2.0 * Q), c = std::cos(w);
    return norm(1.0 + al * A, -2.0 * c, 1.0 - al * A, 1.0 + al / A, -2.0 * c, 1.0 - al / A);
}
inline BqC lowShelf(double f, double Q, double db, double fs)
{
    const double A = std::pow(10.0, db / 40.0), w = 2.0 * kPi * std::fmin(f, 0.45 * fs) / fs;
    const double al = std::sin(w) / (2.0 * Q), c = std::cos(w), s = 2.0 * std::sqrt(A) * al;
    return norm(A * ((A + 1.0) - (A - 1.0) * c + s), 2.0 * A * ((A - 1.0) - (A + 1.0) * c),
                A * ((A + 1.0) - (A - 1.0) * c - s), (A + 1.0) + (A - 1.0) * c + s,
                -2.0 * ((A - 1.0) + (A + 1.0) * c), (A + 1.0) + (A - 1.0) * c - s);
}
inline BqC highShelf(double f, double Q, double db, double fs)
{
    const double A = std::pow(10.0, db / 40.0), w = 2.0 * kPi * std::fmin(f, 0.45 * fs) / fs;
    const double al = std::sin(w) / (2.0 * Q), c = std::cos(w), s = 2.0 * std::sqrt(A) * al;
    return norm(A * ((A + 1.0) + (A - 1.0) * c + s), -2.0 * A * ((A - 1.0) + (A + 1.0) * c),
                A * ((A + 1.0) + (A - 1.0) * c - s), (A + 1.0) - (A - 1.0) * c + s,
                2.0 * ((A - 1.0) - (A + 1.0) * c), (A + 1.0) - (A - 1.0) * c - s);
}
// 2nd-order Butterworth, bilinear with prewarping.
inline BqC butter(double f, double fs, bool highPass)
{
    const double K = std::tan(kPi * std::fmin(f, 0.45 * fs) / fs), K2 = K * K, r2 = 1.4142135623730951;
    const double n = 1.0 / (1.0 + r2 * K + K2);
    const double a1 = 2.0 * (K2 - 1.0) * n, a2 = (1.0 - r2 * K + K2) * n;
    if (highPass) return { n, -2.0 * n, n, a1, a2 };
    return { K2 * n, 2.0 * K2 * n, K2 * n, a1, a2 };
}
inline FoC highPass1(double f, double fs)
{
    const double K = std::tan(kPi * f / fs), b0 = 1.0 / (1.0 + K);
    return { b0, -b0, (K - 1.0) / (K + 1.0) };
}
inline std::complex<double> response(const BqC& c, double f, double fs)
{
    const std::complex<double> z1 = std::polar(1.0, -2.0 * kPi * f / fs), z2 = z1 * z1;
    return (c.b0 + c.b1 * z1 + c.b2 * z2) / (1.0 + c.a1 * z1 + c.a2 * z2);
}


// ---- two-lane filters: lane = channel (L / R, or Mid / Side). Both lanes share coefficients and
// run the same operations, so the compiler can pair them into SIMD.

// Direct form I, double: EQ and compander bands, whose coefficients glide.
struct Df1x2
{
    double x1[2] = {}, x2[2] = {}, y1[2] = {}, y2[2] = {};
    inline void run(const BqC& c, double (&x)[2])
    {
        for (int k = 0; k < 2; ++k)
        {
            const double y = c.b0 * x[k] + c.b1 * x1[k] + c.b2 * x2[k] - c.a1 * y1[k] - c.a2 * y2[k];
            x2[k] = x1[k]; x1[k] = x[k]; y2[k] = y1[k]; y1[k] = y;
            x[k] = y;
        }
    }
};
// Transposed direct form II, double: the fixed filters inside the saturator models.
struct Tdfx2
{
    double z1[2] = {}, z2[2] = {};
    inline void run(const BqC& c, double (&x)[2])
    {
        for (int k = 0; k < 2; ++k)
        {
            const double y = c.b0 * x[k] + z1[k];
            z1[k] = c.b1 * x[k] - c.a1 * y + z2[k];
            z2[k] = c.b2 * x[k] - c.a2 * y;
            x[k] = y;
        }
    }
};
struct Fox2
{
    double x1[2] = {}, y1[2] = {};
    inline void run(const FoC& c, double (&x)[2])
    {
        for (int k = 0; k < 2; ++k)
        {
            const double y = c.b0 * x[k] + c.b1 * x1[k] - c.a1 * y1[k];
            x1[k] = x[k]; y1[k] = y;
            x[k] = y;
        }
    }
};

// Scalar versions for the saturator models (one state per channel, the two channels'
// calls interleaved so their dependency chains overlap).
struct Tdf
{
    double z1 = 0.0, z2 = 0.0;
    inline double run(const BqC& c, double x)
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};
struct Fo
{
    double x1 = 0.0, y1 = 0.0;
    inline double run(const FoC& c, double x)
    {
        const double y = c.b0 * x + c.b1 * x1 - c.a1 * y1;
        x1 = x; y1 = y;
        return y;
    }
};

// t^(-1/11) for t >= 1 (the model A shaper), relative error < 4e-9 (-168 dB): t = 2^e m with
// m in [1, 2), so t^(-1/11) = 2^(-e/11) m^(-1/11): a table per octave times a degree-8 polynomial
// (least squares on Chebyshev nodes, Estrin form). No divide; valid to t = 2^64.
constexpr double kShaperOct[64] = {
    1, 0.93893091066170631, 0.8815912549960212, 0.82775327988481073,
    0.77720314088545961, 0.72974005284072307, 0.68517549236006192, 0.64333244900471587,
    0.60404472220222361, 0.56715626109773132, 0.53252054471998134, 0.5,
    0.46946545533085321, 0.4407956274980106, 0.41387663994240537, 0.38860157044272986,
    0.36487002642036154, 0.34258774618003096, 0.32166622450235793, 0.3020223611011118,
    0.28357813054886566, 0.26626027235999067, 0.25, 0.2347327276654266,
    0.22039781374900533, 0.20693831997120266, 0.1943007852213649, 0.18243501321018077,
    0.17129387309001548, 0.16083311225117899, 0.15101118055055593, 0.1417890652744328,
    0.13313013617999533, 0.125, 0.1173663638327133, 0.11019890687450266,
    0.10346915998560133, 0.097150392610682451, 0.091217506605090384, 0.08564693654500774,
    0.080416556125589497, 0.075505590275277965, 0.070894532637216401, 0.066565068089997667,
    0.0625, 0.058683181916356651, 0.055099453437251332, 0.051734579992800678,
    0.048575196305341239, 0.045608753302545206, 0.042823468272503856, 0.040208278062794735,
    0.037752795137638975, 0.0354472663186082, 0.033282534044998834, 0.03125,
    0.029341590958178326, 0.027549726718625666, 0.025867289996400339, 0.02428759815267062,
    0.022804376651272603, 0.021411734136251928, 0.020104139031397367, 0.018876397568819488 };
constexpr double kShaperP[9] = {
    0.96381061237257515, -0.029206354141536148, 0.005310227150490422,
    -0.0012340631568308026, 0.00031796003797129315, -8.5369899120000026e-05,
    2.3992565084765872e-05, -8.7541821565264564e-06, 2.6626914125480597e-06 };
inline double powNeg11th(double t)
{
    uint64_t b;
    std::memcpy(&b, &t, sizeof b);
    int e = (int)(b >> 52) - 1023;
    e = e < 0 ? 0 : (e > 63 ? 63 : e);
    b = (b & 0x000FFFFFFFFFFFFFull) | 0x3FF0000000000000ull;
    double m;
    std::memcpy(&m, &b, sizeof m);
    const double z = 2.0 * m - 3.0, z2 = z * z, z4 = z2 * z2;
    const double* c = kShaperP;
    const double r0 = (c[0] + c[1] * z) + z2 * (c[2] + c[3] * z);
    const double r1 = (c[4] + c[5] * z) + z2 * (c[6] + c[7] * z) + z4 * c[8];
    return kShaperOct[e] * (r0 + z4 * r1);
}

// A one-pole smoothed value.
struct Sm
{
    double cur = 0.0, tgt = 0.0;
    bool set(double t) { if (t == tgt) return false; tgt = t; return true; }
    inline void tick(double k) { cur += k * (tgt - cur); }
    void snap() { cur = tgt; }
};
inline void glide(BqC& c, const BqC& t, double k)
{
    c.b0 += k * (t.b0 - c.b0); c.b1 += k * (t.b1 - c.b1); c.b2 += k * (t.b2 - c.b2);
    c.a1 += k * (t.a1 - c.a1); c.a2 += k * (t.a2 - c.a2);
}

// ---- states (two lanes each) ----------------------------------------------------------------
struct EqState { Df1x2 bq[3]; double h1[2] = {}, h2[2] = {}; };   // h: input history while skipped
struct CompState                                                  // cells: index band * 2 + lane
{
    Df1x2 f[2][3];
    double env[2][8] = {};
    double gs[2][8] = { { 1, 1, 1, 1, 1, 1, 1, 1 }, { 1, 1, 1, 1, 1, 1, 1, 1 } };
};
struct ModelAState { Tdf pre1; Fo pre2; double e1 = 0.0, e2 = 0.0, rn = 1.0; Tdf t1, t2, bump, dip, lp, fo12; Fo fo3; };
struct ModelBState { Tdf hp, lp; Fo leak1, leak3; double tp = 1.0, tn = -1.0; };
struct OsState { double up[2 * kHist][2] = {}, de[2 * kHist][2] = {}, dO[2 * kHist][2] = {}; };   // doubled rings

} // namespace console_detail

// -----------------------------------------------------------------------------------------
class Console
{
public:
    void prepare(double sampleRate, int maxBlockSize)
    {
        using namespace console_detail;
        (void)maxBlockSize;
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        os_ = fs_ < 60000.0 ? 2 : 1;
        latency_ = os_ == 2 ? kLatency2x : 0;
        fsP_ = fs_ * os_;
        kSm_ = 1.0 - std::exp(-1.0 / (0.001 * kSmoothMs * fs_));
        settleN_ = (int)std::ceil(std::log(1e-9) / std::log(1.0 - kSm_));
        powerStep_ = 1.0 / (0.001 * kPowerMs * fs_);
        switchStep_ = 1.0 / (0.001 * kSwitchMs * fs_);

        // Compander ballistics, at the base rate.
        const double att = 2.0, rel = 50.0, m = 0.09 * std::fmin(att, rel);
        cEnv_ = pole(m, fs_);
        cAtt_ = pole(att - m, fs_);
        cRel_ = pole(rel - m, fs_);

        // Per-stage trim: a 1 kHz sine passes one stage at 0 dB with Ratio 1 (default bands).
        {
            const std::complex<double> S1 = response(butter(kHpHz[0][0], fs_, true), 1000.0, fs_);
            const std::complex<double> S2 = response(butter(kHpHz[0][1], fs_, true), 1000.0, fs_);
            const std::complex<double> S3 = response(butter(kLpHz[0], fs_, false), 1000.0, fs_);
            const std::complex<double> S4 = 1.0 - kHalf6dB * (S2 + S3);
            gStg_ = 1.0 / std::abs(kHalf6dB * (1.0 + kHalf6dB * (S1 + S2 + S3 + S4)));
        }

        // Model A: pre-filter table for the processing rate (other rates use the 96 kHz set).
        int row = 1;
        for (int r = 0; r < 4; ++r) if (std::fabs(fsP_ - kPreRate[r]) < 1.0) row = r;
        preA1_ = { kPre1[row][0], kPre1[row][1], kPre1[row][2], kPre1[row][3], kPre1[row][4] };
        preA2_ = { kPre2[row][0], kPre2[row][1], kPre2[row][2] };
        thdA1_ = 1.0 - pole(50.0, fsP_);
        thdB1_ = pole(50.0, fsP_);
        thdA2_ = 1.0 - pole(10.0, fsP_);
        t1_ = butter(20.0, fsP_, true);
        t2_ = butter(18000.0, fsP_, false);
        bump_ = peak(100.0, 0.7, 1.0, fsP_);
        dip_ = peak(3000.0, 1.0, -0.5, fsP_);
        lp22_ = butter(22000.0, fsP_, false);
        {
            const FoC h = highPass1(5.0, fsP_);
            const double g = kTrimA * h.b0 * h.b0;
            fo12_ = { g, -2.0 * g, g, 2.0 * h.a1, h.a1 * h.a1 };
            fo3_ = h;
        }
        const double U = dbToGain(-0.2 - 49.8 * kDriveA / 99.98);
        railP_ = U / kMakeP;                     // the make-up stage drives the rails (see notes)
        railN_ = -U / kMakeN;
        // Model B
        hp10_ = butter(10.0, fsP_, true);
        lp20_ = butter(20000.0, fsP_, false);
        leak_ = highPass1(10.0, fsP_);
        sagA_ = pole(kSagMs, fsP_);
        sagB_ = 1.0 - sagA_;
        sagC_ = kSagPull * (1.0 - sagA_);

        prepared_ = true;
        applySettings();
        clearAll();
        snapAll();
        power_ = s_.enabled ? 1.0 : 0.0;
    }

    void setSettings(const ConsoleSettings& s)
    {
        const bool wasEnabled = s_.enabled;
        s_ = s;
        if (!prepared_) return;
        applySettings();
        if (s_.enabled && !wasEnabled && power_ <= 0.0) { clearProcessing(); snapAll(); reseedDry(); }
    }

    void reset()
    {
        clearAll();
        snapAll();
        power_ = s_.enabled ? 1.0 : 0.0;
    }

    int latency() const { return latency_; }

    // ---- for the tests ----
    int oversampling() const { return os_; }
    double bandGain(int stage, int band, int lane) const { return comp_.gs[stage][band * 2 + lane]; }
    const console_detail::BqC& bandFilter(int f) const { return bandC_[f]; }   // 0 HP s1, 1 HP s2, 2 LP s3
    double bandWeight(int band) const { return weight_[band]; }
    double stageTrim() const { return gStg_; }
    double railPos() const { return railP_; }
    double railNeg() const { return railN_; }

    void process(float* left, float* right, int numFrames)
    {
        using namespace console_detail;
        float* io[2] = { left, right };
        const double target = s_.enabled ? 1.0 : 0.0;
        const int L = latency_;
        if (power_ == 0.0 && target == 0.0)
        {
            if (L == 0) return;                                 // off, no latency: untouched
            for (int i = 0; i < numFrames; ++i)                 // off: a plain L-sample delay
            {
                const int r = (w_ - L) & kRingMask;
                for (int c = 0; c < 2; ++c) { raw_[c][w_] = io[c][i]; io[c][i] = raw_[c][r]; }
                w_ = (w_ + 1) & kRingMask;
            }
            return;
        }

        for (int i = 0; i < numFrames; ++i)
        {
            // ---- smoothers and crossfade ramps ----
            if (gCount_ > 0) { for (Sm& v : g_) v.tick(kSm_); if (--gCount_ == 0) for (Sm& v : g_) v.snap(); }
            if (preCount_ > 0) tickCoefs(preC_, preT_, preCount_);
            if (postCount_ > 0) tickCoefs(postC_, postT_, postCount_);
            if (bandCount_ > 0) tickCoefs(bandC_, bandT_, bandCount_);
            if (modeMoving_) stepMode();
            if (satMoving_) stepSat();

            // ---- input, dry and bypass rings, M/S encode ----
            const int r = (w_ - L) & kRingMask;
            double x[2], dry[2], dp[2];
            const double gIn = g_[kGin].cur;
            for (int c = 0; c < 2; ++c)
            {
                raw_[c][w_] = io[c][i];
                x[c] = dry_[c][w_] = gIn * (double)io[c][i];
                dry[c] = dry_[c][r];
            }
            if (ms_)
            {
                const double a = x[0], b = x[1];
                x[0] = 0.5 * (a + b);           x[1] = 0.5 * (a - b);
                dp[0] = 0.5 * (dry[0] + dry[1]); dp[1] = 0.5 * (dry[0] - dry[1]);
            }
            else { dp[0] = dry[0]; dp[1] = dry[1]; }
            x[0] *= g_[kMs0].cur;
            x[1] *= g_[kMs1].cur;

            // ---- pre-EQ, compander, saturator, post-EQ ----
            eq(pre_, preC_, preCount_, preFlat_, g_[kPreMix], preActive_, x);
            compander(x);
            saturator(x);
            eq(post_, postC_, postCount_, postFlat_, g_[kPostMix], postActive_, x);

            // ---- wet / dry, decode, output, power ----
            const double d0 = g_[kMix].cur * pw_[0] * (x[0] - dp[0]);
            const double d1 = g_[kMix].cur * pw_[1] * (x[1] - dp[1]);
            double o[2];
            if (ms_) { o[0] = dry[0] + d0 + d1; o[1] = dry[1] + d0 - d1; }
            else     { o[0] = dry[0] + d0;      o[1] = dry[1] + d1; }
            if (power_ != target)
                power_ = power_ < target ? std::fmin(target, power_ + powerStep_) : std::fmax(target, power_ - powerStep_);
            const double gOut = g_[kGout].cur;
            for (int c = 0; c < 2; ++c)
            {
                const double y = o[c] * gOut;
                const double a = (double)raw_[c][r];
                io[c][i] = (float)(power_ >= 1.0 ? y : a + (y - a) * power_);
            }
            w_ = (w_ + 1) & kRingMask;
        }

        // Recover from a non-finite state (e.g. a NaN input) instead of staying broken.
        const double probe = comp_.env[1][7] + comp_.gs[1][7] + a_[0].fo3.y1 + a_[1].fo3.y1 + b_[0].leak3.y1
                           + b_[1].leak3.y1 + post_.bq[2].y1[0] + post_.bq[2].y1[1] + os_s_.up[0][0] + os_s_.up[0][1];
        if (!std::isfinite(probe)) { clearAll(); snapAll(); }
    }

private:
    enum { kGin, kGout, kMix, kBlend, kPreMix, kPostMix, kMs0, kMs1, kSigma, kT,
           kA0, kA1 = kA0 + 4, kInA = kA1 + 4, kOutA, kInB, kOutB, kDrvB, kNumG };

    // ---- settings -> targets ------------------------------------------------------------
    void applySettings()
    {
        using namespace console_detail;
        const ConsoleSettings& s = s_;
        bool moved = false;
        moved |= g_[kGin].set(dbToGain(clampd(s.inputDb, -24.0, 24.0)));
        moved |= g_[kGout].set(dbToGain(clampd(s.outputDb, -24.0, 24.0)));
        moved |= g_[kMix].set(clampd(s.mix, 0.0, 100.0) * 0.01);
        moved |= g_[kBlend].set(clampd(s.blend, 0.0, 100.0) * 0.01);
        moved |= g_[kPreMix].set(s.preEqOn ? 1.0 : 0.0);
        moved |= g_[kPostMix].set(s.postEqOn ? 1.0 : 0.0);

        // Stereo mode: matrix (LR / MS), which components are processed, M/S In gain.
        const int mode = clampi(s.stereoMode, 0, 2);
        const double ms = dbToGain(clampd(s.msGainDb, -24.0, 24.0));
        wantMs_ = mode != 0;
        pwTgt_[0] = mode == 2 ? 0.0 : 1.0;
        pwTgt_[1] = mode == 1 ? 0.0 : 1.0;
        moved |= g_[kMs0].set(mode == 1 ? ms : 1.0);
        moved |= g_[kMs1].set(mode == 2 ? ms : 1.0);
        modeMoving_ = wantMs_ != ms_ || pw_[0] != pwTgt_[0] || pw_[1] != pwTgt_[1];

        // EQs: slots low shelf, high shelf, bell.
        eqTargets(preT_, preCount_, preFlat_, s.preLowDb, s.preHighDb, s.preBellDb, s.preBellHz, s.preBellQ);
        eqTargets(postT_, postCount_, postFlat_, s.postLowDb, s.postHighDb, s.postBellDb, s.postBellHz, s.postBellQ);

        // Compander: band filters, weights, polarity, ratio law.
        const int hp = clampi(s.hpBand, 0, 3), lp = clampi(s.lpBand, 0, 3);
        const BqC b0 = butter(kHpHz[hp == 3 ? 0 : hp][0], fs_, true);
        const BqC b1 = butter(kHpHz[hp == 3 ? 0 : hp][1], fs_, true);
        const BqC b2 = butter(kLpHz[lp == 3 ? 0 : lp], fs_, false);
        if (!sameC(b0, bandT_[0]) || !sameC(b1, bandT_[1]) || !sameC(b2, bandT_[2]))
        {
            bandT_[0] = b0; bandT_[1] = b1; bandT_[2] = b2;
            bandCount_ = settleN_;
        }
        weight_[0] = weight_[1] = hp == 3 ? 0.0 : 1.0;
        weight_[2] = lp == 3 ? 0.0 : 1.0;
        weight_[3] = 1.0;
        moved |= g_[kSigma].set(s.flip ? -1.0 : 1.0);
        const BandLaw bl = bandLaw(clampd(s.ratio, 1.0, 4.0));
        knee1_ = bl.c + 1.0;
        moved |= g_[kT].set(bl.T);
        for (int b = 0; b < 4; ++b)
        {
            moved |= g_[kA0 + b].set((1.0 - weight_[b]) + weight_[b] * bl.G * bl.k);
            moved |= g_[kA1 + b].set(weight_[b] * bl.G * (1.0 - bl.k));
        }

        // Saturator: the Gain laws and the type crossfade.
        const double drive = clampd(s.drive, 0.0, 100.0);
        const SatLaw la = satLaw(0, drive), lb = satLaw(1, drive);
        moved |= g_[kInA].set(dbToGain(la.inDb));
        moved |= g_[kOutA].set(dbToGain(la.outDb));
        moved |= g_[kInB].set(dbToGain(lb.inDb));
        moved |= g_[kOutB].set(dbToGain(lb.outDb));
        moved |= g_[kDrvB].set(dbToGain(lb.driveDb));
        const int sel = clampi(s.satType, 0, 2);
        if (sel != satSel_)
        {
            satSel_ = sel;
            for (int m = 0; m < 3; ++m) satFrom_[m] = satW_[m];
            satT_ = 0.0;
            satMoving_ = true;
        }
        if (moved) gCount_ = settleN_;
    }

    void eqTargets(console_detail::BqC (&t)[3], int& count, bool& flat,
                   float lowDb, float highDb, float bellDb, float bellHz, float bellQ)
    {
        using namespace console_detail;
        const BqC n0 = lowShelf(200.0, 0.75, clampd(lowDb, -36.0, 36.0), fs_);
        const BqC n1 = highShelf(2550.0, 0.75, clampd(highDb, -36.0, 36.0), fs_);
        const BqC n2 = peak(clampd(bellHz, 40.0, 10000.0), clampd(bellQ, 0.5, 100.0), clampd(bellDb, -18.0, 18.0), fs_);
        flat = lowDb == 0.0f && highDb == 0.0f && bellDb == 0.0f;
        if (!sameC(n0, t[0]) || !sameC(n1, t[1]) || !sameC(n2, t[2]))
        {
            t[0] = n0; t[1] = n1; t[2] = n2;
            count = settleN_;
        }
    }

    void tickCoefs(console_detail::BqC (&c)[3], const console_detail::BqC (&t)[3], int& count)
    {
        for (int k = 0; k < 3; ++k) console_detail::glide(c[k], t[k], kSm_);
        if (--count == 0) for (int k = 0; k < 3; ++k) c[k] = t[k];
    }

    // ---- stereo mode: dip to dry when the matrix changes, then fade the processed sides in.
    void stepMode()
    {
        if (ms_ != wantMs_)
        {
            for (double& p : pw_) p = std::fmax(0.0, p - switchStep_);
            if (pw_[0] == 0.0 && pw_[1] == 0.0) { ms_ = wantMs_; clearProcessing(); }
        }
        else
        {
            for (int c = 0; c < 2; ++c)
                pw_[c] = pw_[c] < pwTgt_[c] ? std::fmin(pwTgt_[c], pw_[c] + switchStep_)
                                            : std::fmax(pwTgt_[c], pw_[c] - switchStep_);
        }
        modeMoving_ = ms_ != wantMs_ || pw_[0] != pwTgt_[0] || pw_[1] != pwTgt_[1];
    }

    // ---- saturator type crossfade: weights move on a straight line from where they were.
    void stepSat()
    {
        satT_ = std::fmin(1.0, satT_ + switchStep_);
        for (int m = 0; m < 3; ++m) satW_[m] = satFrom_[m] + ((m == satSel_ ? 1.0 : 0.0) - satFrom_[m]) * satT_;
        if (satT_ >= 1.0) { for (int m = 0; m < 3; ++m) satW_[m] = m == satSel_ ? 1.0 : 0.0; satMoving_ = false; }
    }

    // ---- EQ: skipped (exactly identity) while flat or off; resumes from the input
    // history, which is exactly the state of a flat filter.
    void eq(console_detail::EqState& st, const console_detail::BqC (&C)[3], int count, bool flat,
            const console_detail::Sm& mix, bool& was, double (&x)[2])
    {
        const bool active = !(mix.tgt == 0.0 && mix.cur == 0.0) && !(flat && count == 0);
        if (!active)
        {
            for (int c = 0; c < 2; ++c) { st.h2[c] = st.h1[c]; st.h1[c] = x[c]; }
            was = false;
            return;
        }
        if (!was)
        {
            for (console_detail::Df1x2& b : st.bq)
                for (int c = 0; c < 2; ++c) { b.x1[c] = b.y1[c] = st.h1[c]; b.x2[c] = b.y2[c] = st.h2[c]; }
            was = true;
        }
        double e[2] = { x[0], x[1] };
        st.bq[0].run(C[0], e);
        st.bq[1].run(C[1], e);
        st.bq[2].run(C[2], e);
        const double m = mix.cur;
        if (m >= 1.0) { x[0] = e[0]; x[1] = e[1]; }
        else for (int c = 0; c < 2; ++c) x[c] += m * (e[c] - x[c]);
    }

    // ---- compander, two stages; the 4 bands x 2 lanes of cells run as 8 lanes.
    void compander(double (&x)[2])
    {
        using namespace console_detail;
        if (g_[kBlend].tgt == 0.0 && g_[kBlend].cur == 0.0) { compOn_ = false; return; }
        if (!compOn_) { comp_ = CompState(); compOn_ = true; }
        const double blend = g_[kBlend].cur, T = g_[kT].cur, sig = g_[kSigma].cur * kHalf6dB;
        const double ke = 1.0 - cEnv_, k1 = knee1_, ca = cAtt_, cr = cRel_;
        double a0[8], a1[8];
        for (int j = 0; j < 8; ++j) { a0[j] = g_[kA0 + (j >> 1)].cur; a1[j] = g_[kA1 + (j >> 1)].cur; }
        for (int st = 0; st < 2; ++st)
        {
            double s[8], xs[2];
            for (int c = 0; c < 2; ++c) xs[c] = kHalf6dB * x[c];
            double t0[2] = { xs[0], xs[1] }, t1[2] = { xs[0], xs[1] }, t2[2] = { xs[0], xs[1] };
            comp_.f[st][0].run(bandC_[0], t0);
            comp_.f[st][1].run(bandC_[1], t1);
            comp_.f[st][2].run(bandC_[2], t2);
            for (int c = 0; c < 2; ++c)
            {
                s[0 + c] = t0[c];
                s[2 + c] = t1[c];
                s[4 + c] = t2[c];
                s[6 + c] = xs[c] - sig * (t1[c] + t2[c]);
            }
            double* env = comp_.env[st];
            double* gs = comp_.gs[st];
            double o[8];
            for (int j = 0; j < 8; ++j)
            {
                env[j] += ke * (std::fabs(s[j]) - env[j]);
                double g = T / (T + env[j]);
                g += k1 * g * g * (1.0 - g);
                const double rr = gs[j] <= g ? cr : ca;
                gs[j] = g + rr * (gs[j] - g);
                o[j] = s[j] * (a0[j] + a1[j] * gs[j]);
            }
            for (int c = 0; c < 2; ++c)
            {
                const double y = (xs[c] + kHalf6dB * (o[c] + o[2 + c] + o[4 + c] + o[6 + c])) * gStg_;
                x[c] += blend * (y - x[c]);
            }
        }
    }

    // ---- saturator ----
    inline double modelA(console_detail::ModelAState& m, double x) const
    {
        using namespace console_detail;
        x = m.pre2.run(preA2_, m.pre1.run(preA1_, x));
        // PolyTHD: peak follower, smoothed, normaliser, h2..h7, harmonic-path filters
        // (the normaliser uses the envelope up to the previous sample: one sample of a 10 ms
        // smoothing, inaudible, and it keeps the envelope off the signal's dependency chain)
        const double n = std::fmax(m.e2, kFloor);
        // 1 / n tracked by one Newton step per sample (n is a 10 ms smoothed envelope, so it moves
        // < 0.2 % per sample and the error squares away); a jump falls back to a divide.
        const double err = 1.0 - n * m.rn;
        if (std::fabs(err) < 0.25) m.rn += m.rn * err;
        else m.rn = 1.0 / n;
        const double xn = clampd(x * m.rn, -kXnMax, kXnMax), x2 = xn * xn, x4 = x2 * x2;
        double p = n * x2 * ((kH2 + kH3 * xn) + x2 * (kH4 + kH5 * xn) + x4 * (kH6 + kH7 * xn));
        const double a = std::fabs(x);
        m.e1 = std::fmax(a, thdA1_ * a + thdB1_ * m.e1);
        m.e2 += thdA2_ * (m.e1 - m.e2);
        p = m.t2.run(t2_, m.t1.run(t1_, p));
        x += kGwet * p;
        // shaper y = x (1 + |x| + 1e-6)^(-1/11)
        x *= powNeg11th(1.0 + std::fabs(x) + 1e-6);
        // tonal biquads, trim and coupling caps FO_1 / FO_2
        x = m.fo12.run(fo12_, m.lp.run(lp22_, m.dip.run(dip_, m.bump.run(bump_, x))));
        // rail limiter (asymmetric), then FO_3
        x = std::fmax(std::fmin(x, railP_ + kSlopeP * (x - railP_)), railN_ + kSlopeN * (x - railN_));
        return m.fo3.run(fo3_, x);
    }

    static inline double cellPair(double t, double D)
    {
        const double v = D * t, gc = 1.0 / std::sqrt(1.0 + v * v);
        return t * gc + console_detail::kEvenShare * std::fabs(t) * (1.0 - gc);
    }

    inline double modelB(console_detail::ModelBState& m, double x, double D, double invD) const
    {
        using namespace console_detail;
        x = m.hp.run(hp10_, x);                  // BQ_B1 (B2..B6 flat): t = y5 = b6
        x = cellPair(x, D);                      // odd + even cells
        x = m.leak1.run(leak_, x);               // Leaky1 (B7, Leaky2 flat)
        x = cellPair(x, D);                      // second pair (B8..B11 flat)
        x = m.lp.run(lp20_, x);                  // BQ_B12 (B13 flat)
        // power clipper with sagging rails, on the D-scaled signal
        const double z = D * x;
        const double T = z > 0.0 ? m.tp : -m.tn, T2 = T * T, z2 = z * z;
        const double y = z * T / std::sqrt(std::sqrt(z2 * z2 + T2 * T2));
        const double vc = clampd(y, m.tn, m.tp);
        m.tp = clampd(m.tp * sagA_ + sagB_ - std::fmax(vc, 0.0) * sagC_, kRailMin, kRailMax);
        m.tn = clampd(m.tn * sagA_ - sagB_ - std::fmin(vc, 0.0) * sagC_, -kRailMax, -kRailMin);
        return m.leak3.run(leak_, y * invD);     // BQ_B14 flat, Leaky3
    }

    // The two oversampled samples (even, odd) of both channels through the active models, mixed by
    // their weights and output gains. Channel calls are interleaved; each channel's own order is
    // even then odd.
    inline void models(double (&ue)[2], double (&uo)[2], bool runA, bool runB,
                       double gA, double inA, double gB, double inB, double D)
    {
        const double invD = runB ? 1.0 / D : 1.0;
        double e0 = 0.0, e1 = 0.0, o0 = 0.0, o1 = 0.0;
        if (runA)
        {
            e0 += gA * modelA(a_[0], inA * ue[0]);
            e1 += gA * modelA(a_[1], inA * ue[1]);
            o0 += gA * modelA(a_[0], inA * uo[0]);
            o1 += gA * modelA(a_[1], inA * uo[1]);
        }
        if (runB)
        {
            e0 += gB * modelB(b_[0], inB * ue[0], D, invD);
            e1 += gB * modelB(b_[1], inB * ue[1], D, invD);
            o0 += gB * modelB(b_[0], inB * uo[0], D, invD);
            o1 += gB * modelB(b_[1], inB * uo[1], D, invD);
        }
        ue[0] = e0; ue[1] = e1; uo[0] = o0; uo[1] = o1;
    }

    void saturator(double (&x)[2])
    {
        using namespace console_detail;
        const bool runA = satW_[0] > 0.0 || satSel_ == 0, runB = satW_[1] > 0.0 || satSel_ == 1;
        if (runA && !aOn_) { a_[0] = ModelAState(); a_[1] = ModelAState(); }
        if (runB && !bOn_) { b_[0] = ModelBState(); b_[1] = ModelBState(); }
        aOn_ = runA; bOn_ = runB;
        const double gA = satW_[0] * g_[kOutA].cur, inA = g_[kInA].cur;
        const double gB = satW_[1] * g_[kOutB].cur, inB = g_[kInB].cur, D = g_[kDrvB].cur;
        const double wOff = satW_[2];

        if (os_ == 1)
        {
            const double invD = runB ? 1.0 / D : 1.0;
            if (!runA && !runB) return;
            const double v[2] = { x[0], x[1] };
            double y0 = 0.0, y1 = 0.0;
            if (runA) { y0 += gA * modelA(a_[0], inA * v[0]); y1 += gA * modelA(a_[1], inA * v[1]); }
            if (runB) { y0 += gB * modelB(b_[0], inB * v[0], D, invD); y1 += gB * modelB(b_[1], inB * v[1], D, invD); }
            x[0] = y0 + wOff * x[0];
            x[1] = y1 + wOff * x[1];
            return;
        }

        OsState& S = os_s_;
        upPos_ = (upPos_ + 1) & kHistMask;
        for (int c = 0; c < 2; ++c) S.up[upPos_][c] = S.up[upPos_ + kHist][c] = x[c];
        const double (*p)[2] = &S.up[upPos_ + kHist];             // p[-j][c] = y_c[n - j]
        if (!runA && !runB)
        {
            satOn_ = false;
            for (int c = 0; c < 2; ++c) x[c] = p[-kLatency2x][c];
            return;
        }
        if (!satOn_)
        {
            for (int k = 0; k < 2 * kHist; ++k) for (int c = 0; c < 2; ++c) S.de[k][c] = S.dO[k][c] = 0.0;
            satOn_ = true;
        }
        // interpolate: even phase = FIR branch, odd phase = centre tap (a pure delay)
        double ue[2] = { 0.0, 0.0 }, uo[2] = { p[-kHbK][0], p[-kHbK][1] };
        for (int i = 0; i <= kHbK; ++i)
            for (int c = 0; c < 2; ++c) ue[c] += kHb[i] * (p[-(kHbK - i)][c] + p[-(kHbK + 1 + i)][c]);
        models(ue, uo, runA, runB, gA, inA, gB, inB, D);
        // decimate
        for (int c = 0; c < 2; ++c)
        {
            S.de[upPos_][c] = S.de[upPos_ + kHist][c] = ue[c];
            S.dO[upPos_][c] = S.dO[upPos_ + kHist][c] = uo[c];
        }
        const double (*pe)[2] = &S.de[upPos_ + kHist];
        const double (*po)[2] = &S.dO[upPos_ + kHist];
        double acc[2] = { 0.0, 0.0 };
        for (int i = 0; i <= kHbK; ++i)
            for (int c = 0; c < 2; ++c) acc[c] += kHb[i] * (pe[-(kHbK - i)][c] + pe[-(kHbK + 1 + i)][c]);
        for (int c = 0; c < 2; ++c) x[c] = 0.5 * (acc[c] + po[-(kHbK + 1)][c]) + wOff * p[-kLatency2x][c];
    }

    // ---- state ----
    void snapAll()
    {
        for (console_detail::Sm& v : g_) v.snap();
        gCount_ = 0;
        for (int k = 0; k < 3; ++k) { preC_[k] = preT_[k]; postC_[k] = postT_[k]; bandC_[k] = bandT_[k]; }
        preCount_ = postCount_ = bandCount_ = 0;
        ms_ = wantMs_;
        pw_[0] = pwTgt_[0]; pw_[1] = pwTgt_[1];
        modeMoving_ = false;
        for (int m = 0; m < 3; ++m) satW_[m] = m == satSel_ ? 1.0 : 0.0;
        satMoving_ = false;
    }

    void clearProcessing()
    {
        pre_ = console_detail::EqState();
        post_ = console_detail::EqState();
        comp_ = console_detail::CompState();
        a_[0] = a_[1] = console_detail::ModelAState();
        b_[0] = b_[1] = console_detail::ModelBState();
        os_s_ = console_detail::OsState();
        preActive_ = postActive_ = false;
        compOn_ = aOn_ = bOn_ = satOn_ = false;
    }

    void clearAll()
    {
        clearProcessing();
        for (int c = 0; c < 2; ++c) for (int k = 0; k < console_detail::kRing; ++k) { raw_[c][k] = 0.0f; dry_[c][k] = 0.0; }
        w_ = 0;
        upPos_ = 0;
    }

    // After a power-on from fully off the dry ring is rebuilt from the bypass ring.
    void reseedDry()
    {
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < console_detail::kRing; ++k) dry_[c][k] = g_[kGin].cur * (double)raw_[c][k];
    }

    ConsoleSettings s_;
    bool prepared_ = false;
    double fs_ = 44100.0, fsP_ = 88200.0;
    int os_ = 2, latency_ = console_detail::kLatency2x;
    double kSm_ = 0.0023, powerStep_ = 0.001, switchStep_ = 0.001, power_ = 0.0;
    int settleN_ = 9000;

    console_detail::Sm g_[kNumG];
    int gCount_ = 0;
    console_detail::BqC preC_[3], preT_[3], postC_[3], postT_[3], bandC_[3], bandT_[3];
    int preCount_ = 0, postCount_ = 0, bandCount_ = 0;
    bool preFlat_ = true, postFlat_ = true, preActive_ = false, postActive_ = false;

    // stereo mode
    bool ms_ = false, wantMs_ = false, modeMoving_ = false;
    double pw_[2] = { 1.0, 1.0 }, pwTgt_[2] = { 1.0, 1.0 };

    // compander
    double cEnv_ = 0.0, cAtt_ = 0.0, cRel_ = 0.0, gStg_ = 1.0, knee1_ = 1.5;
    double weight_[4] = { 1.0, 1.0, 1.0, 1.0 };
    bool compOn_ = false;

    // saturator
    int satSel_ = 0;
    double satW_[3] = { 1.0, 0.0, 0.0 }, satFrom_[3] = { 1.0, 0.0, 0.0 }, satT_ = 1.0;
    bool satMoving_ = false, aOn_ = false, bOn_ = false, satOn_ = false;
    console_detail::BqC preA1_, t1_, t2_, bump_, dip_, lp22_, fo12_, hp10_, lp20_;
    console_detail::FoC preA2_, fo3_, leak_;
    double thdA1_ = 0.0, thdB1_ = 0.0, thdA2_ = 0.0, railP_ = 1.0, railN_ = -1.0;
    double sagA_ = 0.999, sagB_ = 0.001, sagC_ = 0.0005;

    // processing states (two lanes each) and the L / R rings
    console_detail::EqState pre_, post_;
    console_detail::CompState comp_;
    console_detail::ModelAState a_[2];
    console_detail::ModelBState b_[2];
    console_detail::OsState os_s_;
    float raw_[2][console_detail::kRing] = {};
    double dry_[2][console_detail::kRing] = {};
    int w_ = 0, upPos_ = 0;
};

} // namespace auxiox

#endif // AUXIOX_CONSOLE_H

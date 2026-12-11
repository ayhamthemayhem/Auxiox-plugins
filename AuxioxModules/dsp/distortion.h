// distortion.h - Auxiox DISTORT module (shared by every Auxiox plugin): the character distortion.
//
// SPDX-License-Identifier: MIT
//
// The core is a waveshaper with 10 piecewise-linear transfer curves ("Characters"); around it sit
// a level-dependent dynamics stage, an envelope-tracked sine oscillator, a pre / post EQ, a fixed
// 8-band "temperature" tone bank and the wet / dry mix. Per processed channel (a "lane"), per
// sample:
//
//   x * Input = xu ─────────────────────────────────────────────────── dry (delayed by latency())
//   xu * -12 dB = xw ─► detector: 1 Hz DC HP ─► char. HP / LP / bell ─► peak envelope ─► dB
//                       ─► 11-point cosine curve (Blend, Threshold, Up/Down, Dyn/Rider) = g_dyn
//   xw * g_dyn ─► oscillator stage (SC HP / LP ─► envelope ─► sine f_lo..f_hi ─► Fbk Blend)
//     ─► * Drive ─► pre-EQ (2 char. biquads) ─► SHAPER ─► DC blocker ─► start ramp
//     ─► / g_dyn (latency-aligned) ─► post-EQ (Low, Mid, High bells, EQ On) ─► tone bank
//     ─► * dB(char. trim + makeup(Drive) + G_T(Temperature)) ─► clip +-dB(-0.9) = wet
//   y = (Mix * wet + (1 - Mix) * dry) * Output;   SC Listen: y = the oscillator stage's SC signal / g_dyn
//
// SHAPER: plain = the curve at v delayed by latency(); HQ = two cascaded 2x half-band FIR
// up-samplers (47 and 35 taps, Kaiser, >= 90 dB stop band), the curve at 4x, mirrored decimators.
//
// Latency: latency() = the HQ group delay, always: 31 samples at <= 50 kHz (4x), 23 samples above
// (2x: the shaper still runs at 176-192 kHz). The plain path, the dry path, SC Listen and the
// divisor g_dyn are delayed by the same amount, so switching HQ changes no timing (10 ms
// crossfade after the oversampler has warmed up). Off = the input delayed by latency(), bit-exact.
//
// Stereo: L and R are two lanes with shared coefficients and separate states. Mid / Side: only
// M or S (times M/S In) is a lane; the other component passes dry, latency-aligned.
//
// Design notes (see also the parameter binding):
//   * Up / Down: both use the gain-ride path (core input * g_dyn, output / g_dyn). A cross-fade
//     path (k xw + (1 - k) core) cannot act with the Up curve (g_dyn >= 1 gives k = 0), and Up
//     mode gives quiet signals more drive (+30.8 dB on character 0, Dyn law) through the gain ride.
//   * The dynamics curve is evaluated directly every 8 samples (cosine interpolation of the 11
//     breakpoints), not through a 16384-point table: the same curve, without the table's own
//     interpolation error, and no 16384-cosine rebuild on the audio thread.
//   * Rider mode moves X2 / X3 and keeps X4 from the last Dyn-mode threshold;
//     reset() (after a state load) derives X4 from the current threshold. Dyn mode uses the
//     base X2 / X3.
//   * The shaper curve is evaluated exactly (its <= 99 segments, found through a 2048-cell
//     index: ~7 KB, cache-resident) instead of a 32768-point table (2 x 128 KB, which misses the
//     MPC's 32 KB L1 cache on every hot read). It is the exact curve; a table would only
//     differ within 1/16384 of each breakpoint. Density moves per sample (value = base +
//     Density * perturbation, both exact), so Density and the Drive/Density link need no rebuild.
//     A Character change or Randomize builds the other curve (microseconds) and cross-fades for
//     10 ms; the character's filters and gains switch at the same moment.
//   * The curve's value at x = 0 is subtracted (the DC blocker removes that constant anyway), and
//     the curve is evaluated in double: small signals keep full precision through the shaper,
//     which the Down path's / g_dyn (up to +120 dB) needs.
//   * Post-EQ fixed band (0 dB) and tone band B4 (0 dB) are identities and are not computed.
//     Shelf types 1 / 2 use slope S = 1, so the Q values listed for them are unused.
//   * Biquad coefficients glide (one-pole, 10 ms, updated every 8 samples): a convex mix of two
//     stable sections is stable, so Character and EQ changes do not click. Gains glide in dB, so
//     Drive and its makeup never overshoot together.
//   * Power on from fully off: state cleared, the shaper start ramp (10 ms hold + 10 ms
//     fade) runs while the output is still the delayed input, then the 10 ms power crossfade.
//     Stereo-mode changes fade out to the delayed input, switch, clear and fade back in.
//   * Links are DSP-level: Drive/Density link adds 2.5 % Density per dB of Drive moved since the
//     link was engaged; Low/High link shifts both ends of the oscillator range by the same
//     interval (octaves) when either one moves (anchors are taken when the link is engaged, the
//     Pitch/Freq mode changes, or on reset()).
//   * Random vector: 128 values per draw from a 32-bit LCG (signed 32-bit scaling), first seed
//     fixed. randomSeed() / setRandomSeed() let a plugin keep it in its state.
//   * SC Listen is divided by g_dyn like the wet path (in Up mode the raw SC signal is up to
//     +120 dB hot). No external side-chain (the MPC has none): the detector uses the core input.
//   * Above 48 kHz everything is designed from Hz and ms values, so the module behaves the same
//     at 88.2 / 96 kHz; HQ then oversamples 2x instead of 4x.
//
// CPU: processing runs in sub-blocks of 8 frames (the control interval) with one loop per stage,
// so independent work (the oversampler) overlaps. Per lane and frame at defaults: 2 pre-EQ
// biquads, one curve evaluation, a DC blocker and the gains; the detector (4 sections), the
// oscillator stage (2 sections + rotator), the post-EQ (3) and the tone bank (7) run only while
// they can be heard; HQ adds 120 float MACs and 4 curve evaluations. Nothing is allocated.

#ifndef AUXIOX_DISTORTION_H
#define AUXIOX_DISTORTION_H

#include <cmath>
#include <cstdint>
#include <cstring>

namespace auxiox {

struct DistortionSettings
{
    float input       = 0.0f;      // dB, -24..24 (whole signal, dry and wet)
    float output      = 0.0f;      // dB, -24..24 (after the mix)
    float mix         = 100.0f;    // %, 0..100
    float drive       = 0.0f;      // dB, -24..16
    int   character   = 0;         // 0..9 (kChars)
    float density     = 25.0f;     // %, 0..100
    bool  randomize   = false;     // momentary: a rising edge draws a new random vector
    bool  driveDensityLink = false;
    bool  hq          = false;     // oversampled shaper
    float temperature = 0.0f;      // %, 0..100
    float dynBlend    = 0.0f;      // %, 0..100 (dynamics amount)
    float dynThreshold = 100.0f;   // %, 0..100
    int   dynDirection = 0;        // 0 Down, 1 Up
    int   dynMode     = 0;         // 0 Dyn, 1 Rider
    float fbLevel     = 100.0f;    // %, oscillator level
    float fbBlend     = 0.0f;      // %, oscillator amount (0 = inaudible)
    int   fbMode      = 0;         // 0 Pitch, 1 Freq
    float fbLowHz     = 65.41f;    // Hz, 20..20000 (Freq mode)
    float fbHighHz    = 261.63f;
    int   fbLowNote   = 0;         // 0..11 = C..B (Pitch mode)
    int   fbHighNote  = 0;
    int   fbLowOct    = 2;         // 0..8 (Pitch mode)
    int   fbHighOct   = 4;
    bool  fbLink      = false;     // Low/High link
    float fbSpeed     = 50.0f;     // 0.1..100 (envelope speed)
    int   fbType      = 0;         // 0 Sine (add), 1 Input (ring modulation)
    float scHP        = 5.0f;      // Hz, 5..22000
    float scLP        = 21000.0f;  // Hz, 5..22000
    bool  scListen    = false;
    int   fbSync      = 0;         // 0 independent, 1 follow R, 2 follow L
    bool  eqOn        = true;
    float eqLowGain   = 0.0f, eqLowHz  = 125.0f,  eqLowQ  = 2.5f;   // dB / 60..550 Hz / 0.5..100
    float eqMidGain   = 0.0f, eqMidHz  = 1000.0f, eqMidQ  = 2.5f;   // dB / 800..2500 Hz
    float eqHighGain  = 0.0f, eqHighHz = 5000.0f, eqHighQ = 2.5f;   // dB / 3000..11000 Hz
    int   stereoMode  = 0;         // 0 Stereo, 1 Mid, 2 Side
    float msGain      = 0.0f;      // dB, -24..24 (on the processed M or S)
    bool  enabled     = false;     // module power
};

namespace dist_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr double kWetIn = 0.25118864315095801;   // -12 dB wet-path input
constexpr int    kCtl = 8;                      // control-rate interval (samples)
constexpr int    kRing = 64;                    // latency rings (latency() <= 30)
constexpr int    kRingMask = kRing - 1;
constexpr int    kMaxPts = 100;                 // breakpoints per curve, edge points included
constexpr int    kRho = 128;                    // random values per draw (one per breakpoint)
constexpr uint32_t kSeed0 = 0x2545F491u;        // first seed: renders are repeatable
constexpr uint32_t kLcgMul = 0x9E3779u;         // random-vector LCG multiplier
constexpr int    kCells = 2048;                 // shaper segment index over x = -1..+1
constexpr int    kMaxSeg = kMaxPts + 1;         // shaper segments (the ends held)
constexpr double kSmoothMs = 10.0;              // parameter smoothing
constexpr double kFadeMs = 10.0;                // power, HQ, shaper and start-ramp fades
constexpr double kC0Hz = 16.351597831287414;    // C0: f = C0 * 2^(oct + note / 12)
constexpr int    kK1 = 12, kK2 = 9;             // half-band stages: 4K - 1 taps (47, 35)

inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---- shaper breakpoint tables ---------------------------------------------------------------
constexpr float kT0Y[97] = {
    0.14969f, 0.14854f, 0.14721f, 0.14574f, 0.14410f, 0.14230f, 0.14033f, 0.13821f, 0.13592f, 0.13344f,
    0.13082f, 0.12802f, 0.12506f, 0.12195f, 0.11867f, 0.11524f, 0.11168f, 0.10798f, 0.10414f, 0.10017f,
    0.096083f, 0.091895f, 0.087592f, 0.083182f, 0.078693f, 0.074123f, 0.069472f, 0.064732f, 0.059944f, 0.055101f,
    0.050195f, 0.045249f, 0.040259f, 0.035246f, 0.030178f, 0.025109f, 0.020008f, 0.014907f, 0.0097896f, 0.0046916f,
    -0.00041175f, -0.0054988f, -0.010574f, -0.015614f, -0.020630f, -0.025618f, -0.030558f, -0.035450f, -0.040295f, -0.045079f,
    -0.049802f, -0.054457f, -0.059035f, -0.063540f, -0.067960f, -0.072309f, -0.076565f, -0.080728f, -0.084791f, -0.088763f,
    -0.092615f, -0.096376f, -0.10002f, -0.10356f, -0.10698f, -0.11027f, -0.11346f, -0.11652f, -0.11945f, -0.12226f,
    -0.12493f, -0.12749f, -0.12990f, -0.13219f, -0.13433f, -0.13634f, -0.13821f, -0.13994f, -0.14153f, -0.14300f,
    -0.14430f, -0.14546f, -0.14649f, -0.14738f, -0.14812f, -0.14872f, -0.14917f, -0.14947f, -0.14963f, -0.14966f,
    -0.14952f, -0.14926f, -0.14884f, -0.14828f, -0.14573f, -0.14758f, -0.14672f,
};
constexpr float kT1Y[97] = {
    0.36850f, 0.36839f, 0.36829f, 0.36812f, 0.36791f, 0.36772f, 0.36751f, 0.36719f, 0.36695f, 0.36668f,
    0.36631f, 0.36593f, 0.36537f, 0.36494f, 0.36435f, 0.36379f, 0.36306f, 0.36234f, 0.36157f, 0.36062f,
    0.35970f, 0.35863f, 0.35751f, 0.35623f, 0.35492f, 0.35342f, 0.35179f, 0.35007f, 0.34821f, 0.34613f,
    0.34394f, 0.34155f, 0.33887f, 0.33607f, 0.33301f, 0.32973f, 0.32617f, 0.32229f, 0.31806f, 0.31361f,
    0.30871f, 0.30342f, 0.29772f, 0.29152f, 0.28493f, 0.27773f, 0.27000f, 0.26160f, 0.25261f, 0.24285f,
    0.23236f, 0.22098f, 0.20871f, 0.19549f, 0.18127f, 0.16585f, 0.14934f, 0.13133f, 0.11211f, 0.091257f,
    0.068937f, 0.044561f, 0.018603f, -0.0098112f, -0.039798f, -0.073049f, -0.10781f, -0.14662f, -0.18695f, -0.23244f,
    -0.27904f, -0.33226f, -0.36234f, -0.36225f, -0.36318f, -0.36278f, -0.36316f, -0.36314f, -0.36334f, -0.36335f,
    -0.36350f, -0.36357f, -0.36367f, -0.36374f, -0.36377f, -0.36380f, -0.36384f, -0.36395f, -0.36398f, -0.36398f,
    -0.36396f, -0.36401f, -0.36403f, -0.36402f, -0.36381f, -0.36394f, -0.36384f,
};
constexpr float kT2Y[97] = {
    0.22248f, 0.22328f, 0.22449f, 0.22579f, 0.22708f, 0.22858f, 0.23043f, 0.23237f, 0.23454f, 0.23690f,
    0.23911f, 0.24113f, 0.24301f, 0.24422f, 0.24541f, 0.24660f, 0.24750f, 0.24869f, 0.24984f, 0.25077f,
    0.25186f, 0.25294f, 0.25407f, 0.25520f, 0.25602f, 0.25718f, 0.25807f, 0.25892f, 0.25990f, 0.26078f,
    0.26153f, 0.26229f, 0.26274f, 0.26320f, 0.26357f, 0.26373f, 0.26365f, 0.26334f, 0.26270f, 0.26185f,
    0.26062f, 0.25884f, 0.25664f, 0.25394f, 0.25060f, 0.24657f, 0.24172f, 0.23610f, 0.22955f, 0.22212f,
    0.21334f, 0.20375f, 0.19271f, 0.18061f, 0.16694f, 0.15215f, 0.13591f, 0.11837f, 0.099567f, 0.079302f,
    0.058199f, 0.036007f, 0.013176f, -0.010030f, -0.033456f, -0.056427f, -0.078404f, -0.098907f, -0.11711f, -0.13219f,
    -0.14312f, -0.14955f, -0.15254f, -0.15404f, -0.15496f, -0.15591f, -0.15702f, -0.15785f, -0.15884f, -0.15976f,
    -0.16070f, -0.16162f, -0.16265f, -0.16364f, -0.16442f, -0.16526f, -0.16627f, -0.16716f, -0.16813f, -0.16904f,
    -0.16992f, -0.17090f, -0.17187f, -0.17272f, -0.17542f, -0.17359f, -0.17451f,
};
constexpr float kT3Y[97] = {
    0.26855f, 0.28477f, 0.25282f, 0.30127f, 0.23773f, 0.22337f, 0.20978f, 0.19696f, 0.18485f, 0.17339f,
    0.16247f, 0.15200f, 0.14186f, 0.13196f, 0.12221f, 0.11252f, 0.10280f, 0.093001f, 0.083081f, 0.073048f,
    0.062936f, 0.052791f, 0.042660f, 0.032577f, 0.022554f, 0.012576f, 0.0026010f, -0.0074492f, -0.017693f, -0.028299f,
    -0.039493f, -0.051569f, -0.064883f, -0.079848f, -0.096912f, -0.11651f, -0.13902f, -0.16470f, -0.19361f, -0.22561f,
    -0.26030f, -0.29708f, -0.33517f, -0.37368f, -0.41168f, -0.44821f, -0.48236f, -0.51329f, -0.54027f, -0.56271f,
    -0.58020f, -0.59256f, -0.59979f, -0.60210f, -0.59987f, -0.59365f, -0.58411f, -0.57197f, -0.55803f, -0.54305f,
    -0.52775f, -0.51279f, -0.49868f, -0.48584f, -0.47454f, -0.46498f, -0.45719f, -0.45117f, -0.44677f, -0.44384f,
    -0.44213f, -0.44141f, -0.44144f, -0.44197f, -0.44279f, -0.44371f, -0.44457f, -0.44524f, -0.44560f, -0.44558f,
    -0.44509f, -0.44407f, -0.44244f, -0.44012f, -0.43702f, -0.43301f, -0.42799f, -0.42183f, -0.41444f, -0.40574f,
    -0.39570f, -0.38433f, -0.37174f, -0.35807f, -0.34352f, -0.32833f, -0.31273f,
};
constexpr float kT4Y[97] = {
    0.21596f, 0.21059f, 0.22669f, 0.21848f, 0.22680f, 0.21621f, 0.20738f, 0.18984f, 0.18754f, 0.18581f,
    0.16055f, 0.15525f, 0.14740f, 0.13751f, 0.13426f, 0.12771f, 0.13127f, 0.13866f, 0.14914f, 0.14690f,
    0.13750f, 0.14138f, 0.14468f, 0.14888f, 0.15606f, 0.15543f, 0.13894f, 0.14089f, 0.14383f, 0.13312f,
    0.12247f, 0.12575f, 0.11396f, 0.10176f, 0.10912f, 0.10667f, 0.094659f, 0.078573f, 0.086301f, 0.086063f,
    0.066839f, 0.062126f, 0.059916f, 0.058252f, 0.054766f, 0.051442f, 0.034090f, 0.024776f, 0.027792f, 0.032517f,
    0.032138f, 0.016947f, 0.013185f, 0.013160f, 0.0034562f, -0.011646f, -0.0078973f, -0.0064369f, -0.018315f, -0.020134f,
    -0.020520f, -0.018139f, -0.018754f, -0.027889f, -0.039527f, -0.036447f, -0.025076f, -0.034952f, -0.044861f, -0.050609f,
    -0.056396f, -0.059867f, -0.062112f, -0.084583f, -0.087713f, -0.087570f, -0.082698f, -0.091489f, -0.10577f, -0.10848f,
    -0.11346f, -0.11044f, -0.11022f, -0.13220f, -0.13943f, -0.12603f, -0.12967f, -0.13978f, -0.13557f, -0.14002f,
    -0.15624f, -0.17212f, -0.17091f, -0.17378f, -0.17356f, -0.16251f, -0.15955f,
};
constexpr float kT5Y[97] = {
    0.33469f, 0.32473f, 0.34402f, 0.35260f, 0.36068f, 0.36832f, 0.37545f, 0.38221f, 0.38784f, 0.39043f,
    0.38752f, 0.37793f, 0.36193f, 0.34053f, 0.31473f, 0.28552f, 0.25358f, 0.21973f, 0.18464f, 0.14876f,
    0.11257f, 0.076454f, 0.040779f, 0.0057995f, -0.028276f, -0.061217f, -0.092879f, -0.12273f, -0.14907f, -0.16922f,
    -0.18166f, -0.18641f, -0.18457f, -0.17724f, -0.16535f, -0.14987f, -0.13146f, -0.11088f, -0.088659f, -0.065305f,
    -0.041214f, -0.016761f, 0.0077032f, 0.032017f, 0.055870f, 0.079144f, 0.10165f, 0.12340f, 0.14415f, 0.16398f,
    0.18279f, 0.20059f, 0.21736f, 0.23302f, 0.24783f, 0.26151f, 0.27432f, 0.28617f, 0.29721f, 0.30739f,
    0.31678f, 0.32553f, 0.33374f, 0.34135f, 0.34846f, 0.35382f, 0.35466f, 0.34900f, 0.33631f, 0.31755f,
    0.29393f, 0.26631f, 0.23559f, 0.20260f, 0.16793f, 0.13229f, 0.096100f, 0.059789f, 0.023776f, -0.011748f,
    -0.046501f, -0.080169f, -0.11277f, -0.14414f, -0.17415f, -0.20278f, -0.22998f, -0.25576f, -0.28013f, -0.30302f,
    -0.32459f, -0.34481f, -0.36370f, -0.38141f, -0.39782f, -0.41316f, -0.42740f,
};
constexpr float kT7X[97] = {
    -0.18702f, -0.18666f, -0.18612f, -0.18542f, -0.18461f, -0.18365f, -0.18260f, -0.18143f, -0.18014f, -0.17877f,
    -0.17728f, -0.17572f, -0.17404f, -0.17227f, -0.17044f, -0.16850f, -0.16649f, -0.16439f, -0.16221f, -0.15995f,
    -0.15761f, -0.15519f, -0.15270f, -0.15011f, -0.14747f, -0.14475f, -0.14196f, -0.13910f, -0.13614f, -0.13313f,
    -0.13004f, -0.12689f, -0.12367f, -0.12037f, -0.11701f, -0.11357f, -0.11008f, -0.10650f, -0.10287f, -0.099152f,
    -0.095387f, -0.091545f, -0.087627f, -0.083670f, -0.079611f, -0.075506f, -0.071326f, -0.067101f, -0.062760f, -0.058403f,
    -0.053954f, -0.049440f, -0.044851f, -0.040209f, -0.035493f, -0.030704f, -0.025850f, -0.020935f, -0.015957f, -0.010932f,
    -0.0058300f, -0.00071907f, 0.0044607f, 0.0096623f, 0.014940f, 0.020281f, 0.025708f, 0.031221f, 0.036807f, 0.042497f,
    0.048271f, 0.054120f, 0.060103f, 0.066193f, 0.072361f, 0.078671f, 0.085086f, 0.091642f, 0.098367f, 0.10524f,
    0.11233f, 0.11969f, 0.12738f, 0.13556f, 0.14439f, 0.15415f, 0.16392f, 0.17195f, 0.17772f, 0.18165f,
    0.18423f, 0.18588f, 0.18695f, 0.18756f, 0.18767f, 0.18784f, 0.18785f,
};
constexpr float kT7Y[97] = {
    -0.45033f, -0.45203f, -0.47612f, -0.45628f, -0.47955f, -0.48419f, -0.51308f, -0.49873f, -0.53200f, -0.49463f,
    -0.50406f, 0.059680f, 0.36778f, 0.34498f, 0.37266f, 0.36438f, 0.37766f, 0.37408f, 0.37881f, 0.38088f,
    0.38650f, 0.38984f, 0.39346f, 0.39737f, 0.40200f, 0.40364f, 0.40809f, 0.40813f, 0.41617f, 0.41447f,
    0.42343f, 0.41992f, 0.43233f, 0.42543f, 0.43999f, 0.40528f, 0.32222f, -0.11941f, -0.27132f, -0.29962f,
    -0.39627f, -0.41954f, -0.41923f, -0.41606f, -0.36427f, -0.37210f, -0.39453f, -0.41499f, -0.45530f, -0.45630f,
    -0.45532f, -0.45561f, -0.46714f, -0.47144f, -0.50397f, -0.50660f, -0.50239f, -0.51164f, -0.49964f, -0.49062f,
    -0.39045f, 0.23821f, 0.36411f, 0.33731f, 0.34957f, 0.36566f, 0.37298f, 0.37521f, 0.38273f, 0.38676f,
    0.38927f, 0.39162f, 0.39421f, 0.39906f, 0.40275f, 0.40644f, 0.40912f, 0.41343f, 0.41539f, 0.42147f,
    0.42111f, 0.42925f, 0.42522f, 0.43937f, 0.42772f, 0.44883f, 0.27892f, -0.24522f, -0.25305f, -0.10846f,
    0.074853f, -0.25173f, -0.43830f, -0.36407f, -0.40891f, -0.38323f, -0.36378f,
};
constexpr float kT8Y[97] = {
    -0.38824f, -0.36376f, -0.39655f, -0.35817f, -0.41167f, 0.14827f, 0.33107f, 0.28483f, 0.30996f, 0.29609f,
    0.30770f, 0.30054f, 0.30866f, 0.30357f, 0.31045f, 0.30671f, 0.31123f, 0.31417f, 0.28000f, -0.30965f,
    -0.38402f, -0.36255f, -0.37991f, -0.36553f, -0.38433f, -0.36529f, -0.39100f, -0.36282f, -0.40104f, -0.35440f,
    -0.42430f, 0.12217f, 0.33222f, 0.28414f, 0.30582f, 0.29932f, 0.29974f, 0.30772f, 0.29643f, 0.31544f,
    0.29286f, 0.32458f, 0.28675f, 0.33867f, 0.27064f, 0.38093f, -0.062945f, -0.41479f, -0.35361f, -0.37632f,
    -0.37561f, -0.36619f, -0.38866f, -0.35902f, -0.40271f, -0.34555f, -0.43831f, 0.057328f, 0.34528f, 0.27870f,
    0.31504f, 0.29324f, 0.31174f, 0.29742f, 0.31407f, 0.29788f, 0.31934f, 0.29609f, 0.32705f, 0.29153f,
    0.33934f, 0.27790f, 0.37741f, -0.091575f, -0.41774f, -0.34141f, -0.38612f, -0.35630f, -0.38431f, -0.35898f,
    -0.39087f, -0.35237f, -0.41744f, -0.22129f, 0.32303f, 0.29057f, 0.31430f, 0.29969f, 0.31299f, 0.30318f,
    0.31536f, 0.30406f, 0.32009f, 0.30286f, 0.33933f, 0.32734f, 0.29864f,
};
constexpr float kT9Y[95] = {
    0.0858f, -0.0990f, 0.0859f, -0.0989f, 0.0867f, -0.0989f, 0.0868f, -0.0987f, 0.0875f, -0.0987f,
    0.0876f, -0.0985f, 0.0884f, -0.0985f, 0.0884f, -0.0984f, 0.0891f, -0.0984f, 0.0892f, -0.0982f,
    0.0899f, -0.0982f, 0.0900f, -0.0980f, 0.0906f, -0.0980f, 0.0908f, -0.0978f, 0.0914f, -0.0978f,
    0.0915f, -0.0976f, 0.0922f, -0.0976f, 0.0922f, 0.0928f, 0.0929f, -0.0975f, -0.0975f, -0.0973f,
    0.0935f, -0.0973f, 0.0936f, -0.0971f, 0.0942f, -0.0971f, 0.0943f, 0.0948f, 0.0949f, -0.0969f,
    -0.0969f, -0.0967f, 0.0955f, -0.0966f, 0.0955f, -0.0964f, 0.0961f, -0.0964f, 0.0961f, 0.0967f,
    0.0967f, -0.0962f, -0.0962f, -0.0960f, 0.0973f, -0.0960f, 0.0973f, -0.0958f, 0.0979f, -0.0958f,
    0.0979f, -0.0955f, 0.0985f, -0.0955f, 0.0985f, -0.0953f, 0.0990f, -0.0953f, 0.0990f, -0.0951f,
    0.0995f, -0.0951f, 0.0995f, -0.0948f, 0.1000f, -0.0948f, 0.1001f, -0.0946f, 0.1006f, -0.0945f,
    0.1006f, -0.0943f, 0.1011f, -0.0943f, 0.1011f,
};

// T9 X: a staircase of these levels (each 4x, both signs), -0.0078 3x at the bottom, 0 4x.
constexpr double kT9Lv[11] = { 0.0072, 0.0065, 0.0059, 0.0052, 0.0046, 0.0039, 0.0033, 0.0026,
                               0.0020, 0.0013, 0.0007 };

// ---- oversampling half-bands: the 2K even taps (symmetric); the centre tap is 0.5 ----------------
constexpr float kHb1[24] = {
    -7.892546055e-06f, 8.770384328e-05f, -3.574458302e-04f, 1.034270793e-03f,
    -2.459517190e-03f, 5.126561679e-03f, -9.729855062e-03f, 1.730709844e-02f,
    -2.970981141e-02f, 5.135942342e-02f, -9.826441834e-02f, 3.156138822e-01f,
    3.156138822e-01f, -9.826441834e-02f, 5.135942342e-02f, -2.970981141e-02f,
    1.730709844e-02f, -9.729855062e-03f, 5.126561679e-03f, -2.459517190e-03f,
    1.034270793e-03f, -3.574458302e-04f, 8.770384328e-05f, -7.892546055e-06f,
};
constexpr float kHb2[18] = {
    6.649919559e-06f, -1.580227649e-04f, 8.777902068e-04f, -3.094458800e-03f,
    8.450413946e-03f, -1.964544558e-02f, 4.186953941e-02f, -9.143373541e-02f,
    3.131272691e-01f, 3.131272691e-01f, -9.143373541e-02f, 4.186953941e-02f,
    -1.964544558e-02f, 8.450413946e-03f, -3.094458800e-03f, 8.777902068e-04f,
    -1.580227649e-04f, 6.649919559e-06f,
};

// ---- filters (RBJ cookbook, bilinear with pre-warping, double precision) ---------------------
enum FilterType { kNone = -1, kBell = 0, kLowShelf = 1, kHighShelf = 2, kLowPass = 3, kHighPass = 4,
                  kHighPass1 = 5, kLowResShelf = 6, kHighResShelf = 7, kButterLP = 8 };
struct Band { int type; double hz, q, db; };

struct Bq { double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0; };
inline bool isIdentity(const Bq& c) { return c.b0 == 1.0 && c.b1 == 0.0 && c.b2 == 0.0 && c.a1 == 0.0 && c.a2 == 0.0; }
inline bool sameBq(const Bq& a, const Bq& b)
{
    return a.b0 == b.b0 && a.b1 == b.b1 && a.b2 == b.b2 && a.a1 == b.a1 && a.a2 == b.a2;
}

inline Bq design(const Band& b, double fs)
{
    Bq c;
    if (b.type == kNone) return c;
    const bool gainType = b.type == kBell || b.type == kLowShelf || b.type == kHighShelf
                       || b.type == kLowResShelf || b.type == kHighResShelf;
    if (gainType && b.db == 0.0) return c;                       // 0 dB: exact identity
    const double f = clampd(b.hz, 1.0, 0.49 * fs);
    const double w0 = 2.0 * kPi * f / fs, cs = std::cos(w0), sn = std::sin(w0);
    if (b.type == kHighPass1)                                     // 1st order, bilinear
    {
        const double K = std::tan(0.5 * w0);
        c.b0 = 1.0 / (1.0 + K); c.b1 = -c.b0; c.b2 = 0.0; c.a1 = (K - 1.0) / (K + 1.0); c.a2 = 0.0;
        return c;
    }
    double q = b.q > 0.01 ? b.q : 0.01;
    if (b.type == kLowShelf || b.type == kHighShelf || b.type == kButterLP) q = 0.70710678118654752;  // S = 1
    const double al = sn / (2.0 * q);
    double B0, B1, B2, A0, A1, A2;
    switch (b.type)
    {
        case kBell:
        {
            const double A = std::pow(10.0, b.db / 40.0);
            B0 = 1.0 + al * A; B1 = -2.0 * cs; B2 = 1.0 - al * A;
            A0 = 1.0 + al / A; A1 = -2.0 * cs; A2 = 1.0 - al / A;
            break;
        }
        case kLowPass: case kButterLP:
            B0 = 0.5 * (1.0 - cs); B1 = 1.0 - cs; B2 = B0; A0 = 1.0 + al; A1 = -2.0 * cs; A2 = 1.0 - al;
            break;
        case kHighPass:
            B0 = 0.5 * (1.0 + cs); B1 = -(1.0 + cs); B2 = B0; A0 = 1.0 + al; A1 = -2.0 * cs; A2 = 1.0 - al;
            break;
        case kLowShelf: case kLowResShelf:
        {
            const double A = std::pow(10.0, b.db / 40.0), r = 2.0 * std::sqrt(A) * al;
            B0 = A * ((A + 1.0) - (A - 1.0) * cs + r); B1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cs);
            B2 = A * ((A + 1.0) - (A - 1.0) * cs - r);
            A0 = (A + 1.0) + (A - 1.0) * cs + r; A1 = -2.0 * ((A - 1.0) + (A + 1.0) * cs);
            A2 = (A + 1.0) + (A - 1.0) * cs - r;
            break;
        }
        default:   // kHighShelf, kHighResShelf
        {
            const double A = std::pow(10.0, b.db / 40.0), r = 2.0 * std::sqrt(A) * al;
            B0 = A * ((A + 1.0) + (A - 1.0) * cs + r); B1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cs);
            B2 = A * ((A + 1.0) + (A - 1.0) * cs - r);
            A0 = (A + 1.0) - (A - 1.0) * cs + r; A1 = 2.0 * ((A - 1.0) - (A + 1.0) * cs);
            A2 = (A + 1.0) - (A - 1.0) * cs - r;
            break;
        }
    }
    c.b0 = B0 / A0; c.b1 = B1 / A0; c.b2 = B2 / A0; c.a1 = A1 / A0; c.a2 = A2 / A0;
    return c;
}

struct St { double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0; };   // direct form I state
inline double run(const Bq& c, St& s, double x)
{
    const double y = c.b0 * x + c.b1 * s.x1 + c.b2 * s.x2 - c.a1 * s.y1 - c.a2 * s.y2;
    s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = y;
    return y;
}

// Coefficients gliding to a target (smoothed biquad coefficients).
struct SmBq
{
    Bq cur, tgt;
    bool settled = true;
    void set(const Bq& t) { if (!sameBq(t, tgt)) { tgt = t; settled = sameBq(cur, tgt); } }
    void snap() { cur = tgt; settled = true; }
    void step(double k)
    {
        if (settled) return;
        cur.b0 += (tgt.b0 - cur.b0) * k; cur.b1 += (tgt.b1 - cur.b1) * k; cur.b2 += (tgt.b2 - cur.b2) * k;
        cur.a1 += (tgt.a1 - cur.a1) * k; cur.a2 += (tgt.a2 - cur.a2) * k;
        const double e = std::fabs(tgt.b0 - cur.b0) + std::fabs(tgt.b1 - cur.b1) + std::fabs(tgt.b2 - cur.b2)
                       + std::fabs(tgt.a1 - cur.a1) + std::fabs(tgt.a2 - cur.a2);
        if (e < 1e-10) snap();
    }
    bool live() const { return !(settled && isIdentity(cur)); }   // false = passes the signal unchanged
};

// One-pole parameter smoother.
struct Sm
{
    double s = 0.0, t = 0.0;
    inline double next(double k) { s += (t - s) * k; return s; }
    void snap() { s = t; }
    bool settle() { if (std::fabs(t - s) <= 1e-7 * (1.0 + std::fabs(t))) s = t; return s == t; }
};

// ---- character table --------------------------------------------------------------------------
struct CharSpec
{
    const char* nick;
    int curve, polarity;
    double xgDb, ygDb;
    bool edge; double xe;
    double dcHz;
    Band detHp, detLp, detBell;
    double attMs, relMs;
    Band pre1, pre2;
    double trimDb, rDyn, rRider;
    int np;
    double makeup[5];          // dB at Drive -24, -14, 0, 6, 16
    // tone-bank overrides
    double a1q, a3q, a4hz; int a4type; double a4q; double b1hz, b3hz;
};

constexpr Band kOff = { kNone, 1000.0, 0.707, 0.0 };
constexpr Band mkHP(double f) { return Band{ kHighPass, f, 0.70710678118654752, 0.0 }; }
constexpr Band mkLP(double f) { return Band{ kLowPass, f, 0.70710678118654752, 0.0 }; }
constexpr Band mkLS(double f, double db) { return Band{ kLowShelf, f, 0.70710678118654752, db }; }
constexpr Band mkHS(double f, double db) { return Band{ kHighShelf, f, 0.70710678118654752, db }; }

constexpr CharSpec kChars[10] = {
    { "Soft inverting fold",  0, -1,   0.0, 0.0, true, 1.0,  30.0, mkHP(60), kOff, kOff, 0.01, 170,
      mkLS(890, -3), mkHS(11000, -3), 23.7, 25.7, 80, 10,   { 9, 2, -13.4, -18.6, -28 },
      0.51, 3.67, 4851, kHighResShelf, 0.74, 48, 3100 },
    { "Wide inverting sat",   1, -1,  -7.8, 0.0, false, 1.0, 30.0, mkHP(60), mkLP(4192), { kBell, 678.7, 3.5, 39.8 }, 0.01, 170,
      mkLS(890, -3), mkHS(11000, -3), 13.5, 30.0, 80, 6,    { 15.3, 6, -16.3, -15.4, -25 },
      0.51, 3.67, 4187, kHighResShelf, 0.74, 48, 3100 },
    { "Gentle inverting sat", 2, +1,   0.0, 0.0, true, 1.0,  40.0, mkHP(50), kOff, kOff, 0.01, 170,
      mkLS(80, -3), mkHS(11000, -3), 23.4, 31.9, 30, 21,    { 12, 2.5, -16.3, -18.5, -31 },
      0.51, 3.67, 4851, kHighShelf, 7.0, 48, 3100 },
    { "Glitch-edge fold",     3, -1,   0.0, 3.1, true, 0.82, 5.5, mkHP(50), mkLP(7027), kOff, 0.01, 170,
      mkLS(40, -3), mkHS(8000, -3), -7.9, 20.0, 80, 95,     { 29, 18, 0.8, -2.5, -6.6 },
      0.51, 3.67, 4187, kHighResShelf, 0.74, 43, 3100 },
    { "Noisy squash",         4, -1,   0.0, 0.0, true, 1.0,  30.0, mkHP(60), kOff, kOff, 0.01, 170,
      mkLS(100.4, -3), mkHS(6886, -3), 8.1, 22.9, 80, 15,   { 17.5, 10.2, -1.4, -7, -12.2 },
      0.51, 3.67, 4187, kHighResShelf, 0.74, 48, 3103.3 },
    { "Sine multi-fold",      5, +1,   0.0, 0.0, true, 0.82, 5.5, mkHP(60), mkLP(7027), kOff, 0.39, 340,
      mkLS(40, -3), mkHS(8000, -3), -3.1, 30.0, 80, 25,     { 25.4, 16.4, 1.5, -4, -8.5 },
      0.51, 3.67, 4187, kHighResShelf, 0.74, 43, 3100 },
    { "Hard clipper",         6, +1, -37.3, 0.0, true, 1.0,  40.0, mkHP(60), kOff, kOff, 0.6, 170,
      mkLS(80, -3), mkHS(11000, -3), 12.8, 30.0, 80, 7,     { -10, -15, -18.5, -17.5, -19 },
      0.51, 3.67, 4851, kHighShelf, 7.0, 48, 3100 },
    { "Square multi-fold",    7, +1,   1.4, 0.0, true, 1.0,  28.9, mkHP(60), mkLP(7979), kOff, 0.01, 170,
      { kBell, 8276, 7.0, -11 }, mkHS(11000, -3), 12.9, 50.0, 80, 1000, { -6, -17.6, -29, -29.4, -32 },
      0.51, 3.87, 4851, kHighResShelf, 0.74, 48, 3100 },
    { "Octave-fuzz fold",     8, +1,   5.5, 0.0, true, 1.0,  5.5, mkHP(60), mkLP(7027), kOff, 0.01, 100,
      mkLS(40, -3), mkHS(8000, -3), 13.8, 30.0, 80, 1000,   { -8, -18.5, -27, -28, -32.4 },
      0.51, 3.67, 4187, kHighResShelf, 0.74, 43, 3100 },
    { "Bit-ladder crusher",   9, -1,  48.0, 5.0, false, 1.0, 20.0, mkHP(60), mkLP(4393), kOff, 0.01, 170,
      { kLowResShelf, 215.6, 0.5, -12 }, mkHS(2003.6, -12), 9.0, 30.8, 80, 1000, { -20, -20.5, -19.7, -20, -20.6 },
      0.5, 3.67, 5000, kHighResShelf, 0.74, 48, 3100 },
};

// The 7 tone-bank sections at Temperature v = 0..1 (B4 is 0 dB and left out).
constexpr int kToneN = 7;
inline Band toneBand(int ch, int i, double v)
{
    const CharSpec& c = kChars[ch];
    switch (i)
    {
        case 0:  return Band{ kLowShelf, 90.0, c.a1q, 6.0 * v };
        case 1:  return Band{ kBell, 590.0, 0.5, -17.0 * v };
        case 2:  return Band{ kBell, 1500.0, c.a3q, -4.2 * v };
        case 3:  return Band{ c.a4type, c.a4hz, c.a4q, -7.6 * v };
        case 4:  return Band{ kLowResShelf, c.b1hz, 7.0, -9.63 * v };
        case 5:  return Band{ kLowResShelf, 33.0, 7.0, -10.55 * v };
        default: return Band{ kHighResShelf, c.b3hz, 0.75, -2.3 * v };
    }
}

// Temperature post gain G_T and the Drive makeup, piecewise linear, clamped.
inline double interp5(const double (&xs)[5], const double (&ys)[5], double x)
{
    if (x <= xs[0]) return ys[0];
    for (int i = 1; i < 5; ++i)
        if (x <= xs[i]) return ys[i - 1] + (ys[i] - ys[i - 1]) * (x - xs[i - 1]) / (xs[i] - xs[i - 1]);
    return ys[4];
}
inline double tempGainDb(double t)
{
    static constexpr double xs[5] = { 0, 25, 50, 75, 100 }, ys[5] = { 0, 6.4, 10, 16, 17 };
    return interp5(xs, ys, t);
}
inline double makeupDb(int ch, double drive)
{
    static constexpr double xs[5] = { -24, -14, 0, 6, 16 };
    return interp5(xs, kChars[ch].makeup, drive);
}

// ---- dynamics curve (11 breakpoints, cosine interpolation) --------------------------------------
constexpr double kDynX[11] = { -140, -140, -54.5, -42.2, -7.1, -7.1, -7.1, -2.8, 1.5, 5.8, 5.8 };
constexpr double kDynY[11] = { -120, -120, -120, -120, 0, 0, 0, 0, 0, 0, 0 };
inline double dynX4(double u) { return -40.9 * (1.0 - u) - 7.1 * u; }
inline double dynRiderX3(double u) { return -109.0 * (1.0 - u) + 6.0 * u; }
inline double dynRiderX2(double u) { return -139.0 * (1.0 - u) - 25.0 * u; }

// Curve value (dB, before Blend and Up scaling) at detector level L (dBFS). The first segment
// with X_i <= L <= X_i+1 is used (the Rider law can make X non-monotonic); outside, the end
// value is held.
inline double dynCurve(const double (&X)[11], double L)
{
    L = clampd(L, -140.0, 6.0);
    for (int i = 0; i < 10; ++i)
        if (X[i] <= L && L <= X[i + 1])
        {
            const double y1 = kDynY[i], y2 = kDynY[i + 1];
            if (y1 == y2) return y1;
            const double w = X[i + 1] - X[i];
            const double mu = (L - X[i]) / (w > 1e-12 ? w : 1e-12);
            const double mu2 = 0.5 * (1.0 - std::cos(kPi * mu));
            return y1 * (1.0 - mu2) + y2 * mu2;
        }
    return L < X[0] ? kDynY[0] : kDynY[10];
}

// ---- shaper curves ------------------------------------------------------------------------------
struct Curve
{
    int n = 0;
    double x[kMaxPts];       // X' (nondecreasing)
    double y[kMaxPts];       // P * Y' (no density)
    bool perturb[kMaxPts];   // the NP subset (moved by Density)
};

inline void buildCurve(int ch, Curve& out)
{
    const CharSpec& cs = kChars[ch];
    double xt[kMaxPts], yt[kMaxPts];
    int n = 0;
    auto C = [](int k, double A) { return -A * std::cos(kPi * (double)(k + 1) / 96.0); };
    const float* ys = nullptr;
    switch (cs.curve)
    {
        case 0: case 1: case 2: case 8:
        {
            const double A = cs.curve == 0 ? 0.1 : cs.curve == 1 ? 0.19912 : cs.curve == 2 ? 0.14454 : 0.098855;
            for (int k = 0; k <= 94; ++k) xt[n++] = C(k, A);
            xt[n++] = C(94, A);
            xt[n++] = A;
            ys = cs.curve == 0 ? kT0Y : cs.curve == 1 ? kT1Y : cs.curve == 2 ? kT2Y : kT8Y;
            break;
        }
        case 3: case 4:
        {
            const double A = cs.curve == 3 ? 0.1 : 0.084472;
            xt[n++] = -A;
            xt[n++] = C(0, A); xt[n++] = C(0, A); xt[n++] = C(1, A); xt[n++] = C(1, A);
            for (int k = 2; k <= 93; ++k) xt[n++] = C(k, A);
            ys = cs.curve == 3 ? kT3Y : kT4Y;
            break;
        }
        case 5:
        {
            const double A = 0.12046;
            xt[n++] = -A;
            xt[n++] = C(0, A); xt[n++] = C(0, A);
            for (int k = 1; k <= 94; ++k) xt[n++] = C(k, A);
            ys = kT5Y;
            break;
        }
        case 6:
            for (int i = 0; i <= 20; ++i)
            {
                xt[n] = -1.0 + 0.1 * i;
                yt[n] = i < 9 ? -0.12 : i == 9 ? -0.10 : i == 10 ? 0.0 : i == 11 ? 0.10 : 0.12;
                ++n;
            }
            break;
        case 7:
            for (int i = 0; i < 97; ++i) xt[n++] = (double)kT7X[i];
            ys = kT7Y;
            break;
        default:   // 9: staircase
            for (int i = 0; i < 3; ++i) xt[n++] = -0.0078;
            for (int l = 0; l < 11; ++l) for (int r = 0; r < 4; ++r) xt[n++] = -kT9Lv[l];
            for (int r = 0; r < 4; ++r) xt[n++] = 0.0;
            for (int l = 10; l >= 0; --l) for (int r = 0; r < 4; ++r) xt[n++] = kT9Lv[l];
            ys = kT9Y;
            break;
    }
    if (ys) for (int i = 0; i < n; ++i) yt[i] = (double)ys[i];
    const double gx = dbToGain(cs.xgDb), gy = dbToGain(cs.ygDb), P = (double)cs.polarity;
    int m = 0;
    if (cs.edge) { out.x[m] = -1.0; out.y[m] = -P; ++m; }
    for (int i = 0; i < n; ++i) { out.x[m] = xt[i] * gx; out.y[m] = P * yt[i] * gy; ++m; }
    if (cs.edge) { out.x[m] = cs.xe; out.y[m] = P; ++m; }
    out.n = m;
    if (cs.np >= m) for (int k = 0; k < m; ++k) out.perturb[k] = true;
    else
    {
        const int lim = cs.np - 4 < m ? cs.np - 4 : m;
        const int step = m / (lim > 1 ? lim : 1) + 2;
        for (int k = 0; k < m; ++k) out.perturb[k] = k == 0 || k == 1 || k == m - 2 || k == m - 1 || k % step == 0;
    }
}

// One character's transfer curve, evaluated exactly (piecewise linear), as
// segments s = 0..n: value = yb + d yp + (x - x0) (sb + d sp) for start[s] <= x < start[s + 1].
// Segment 0 holds the first value below X'_0, segment n the last value above X'_last; a repeated X
// gives an empty segment, so the later point wins. d = Density / 100. A cell index over -1..1
// finds the segment in one lookup and a step or two. The value at x = 0 is subtracted (the DC
// blocker removes that constant anyway): small inputs keep full precision through the curve.
struct Shaper
{
    int segs = 0;
    double start[kMaxSeg + 1] = {}, x0[kMaxSeg] = {}, yb[kMaxSeg] = {}, yp[kMaxSeg] = {}, sb[kMaxSeg] = {}, sp[kMaxSeg] = {};
    uint8_t cell[kCells] = {};
    double offB = 0.0, offP = 0.0;     // the curve (base, perturbation) at x = 0

    // pert[k]: the perturbation direction of point k (P * rho_k on the NP subset, else 0).
    void build(const Curve& c, const double* pert)
    {
        const int n = c.n;
        segs = n + 1;
        start[0] = -1e300; x0[0] = 0.0; yb[0] = c.y[0]; yp[0] = pert[0]; sb[0] = sp[0] = 0.0;
        for (int k = 1; k < n; ++k)
        {
            const double w = c.x[k] - c.x[k - 1];
            start[k] = x0[k] = c.x[k - 1];
            yb[k] = c.y[k - 1]; yp[k] = pert[k - 1];
            sb[k] = w > 0.0 ? (c.y[k] - c.y[k - 1]) / w : 0.0;
            sp[k] = w > 0.0 ? (pert[k] - pert[k - 1]) / w : 0.0;
        }
        start[n] = x0[n] = c.x[n - 1]; yb[n] = c.y[n - 1]; yp[n] = pert[n - 1]; sb[n] = sp[n] = 0.0;
        start[n + 1] = 1e300;
        int s = 0;
        for (int i = 0; i < kCells; ++i)
        {
            const double xc = -1.0 + 2.0 * (double)i / (double)kCells - 1e-12;   // left edge, rounding margin
            while (start[s + 1] <= xc) ++s;
            cell[i] = (uint8_t)s;
        }
        offB = offP = 0.0;
        const int z = segAt(0.0);
        offB = yb[z] - x0[z] * sb[z];
        offP = yp[z] - x0[z] * sp[z];
        for (int k = 0; k < segs; ++k) { yb[k] -= offB; yp[k] -= offP; }
    }
    inline int segAt(double x) const
    {
        int c = (int)((x + 1.0) * (0.5 * (double)kCells));
        c = c < 0 ? 0 : (c >= kCells ? kCells - 1 : c);
        int s = cell[c];
        while (x >= start[s + 1]) ++s;
        return s;
    }
    // The curve at x (clamped to +-1) minus its value at 0.
    inline double eval(double x, double d) const
    {
        x = x > -1.0 ? (x < 1.0 ? x : 1.0) : -1.0;          // also maps NaN to -1
        if (x == 0.0) return 0.0;
        const int s = segAt(x);
        return yb[s] + d * yp[s] + (x - x0[s]) * (sb[s] + d * sp[s]);
    }
};

// A gain smoothed in dB (10 ms time constant) every 8 samples and ramped linearly in between,
// so gains that move together (Drive and its makeup) cross-fade without an overshoot.
struct Gain
{
    double db = 0.0, tdb = 0.0, g = 1.0, gT = 1.0, step = 0.0;
    void set(double targetDb) { tdb = targetDb; }
    void snap() { db = tdb; g = gT = dbToGain(db); step = 0.0; }
    bool tick(double k)                                  // true once settled
    {
        g = gT;
        if (db == tdb) { step = 0.0; return true; }
        db += (tdb - db) * k;
        if (std::fabs(tdb - db) < 1e-6) db = tdb;
        gT = dbToGain(db);
        step = (gT - g) / (double)kCtl;
        return false;
    }
    inline double next() { g += step; return g; }
};

// ---- oversampling: polyphase half-band stages ---------------------------------------------------
// Up: e[n] = 2 sum g[i] x[n - i], o[n] = x[n - K + 1]. Down: y = sum g[i] a[m - i] + 0.5 b[m - d]
// (phase 0: a = even, b = odd, d = K; phase 1: a = odd, b = even, d = K - 1).
template <int N>
inline float dotN(const float* g, const float* h)
{
    float a[4] = { 0.0f, 0.0f, 0.0f, 0.0f };             // four partial sums: one vector register
    int i = 0;
    for (; i + 4 <= N; i += 4) for (int k = 0; k < 4; ++k) a[k] += g[i + k] * h[i + k];
    for (; i < N; ++i) a[0] += g[i] * h[i];
    return (a[0] + a[1]) + (a[2] + a[3]);
}

template <int K>
struct HbUp
{
    float w[4 * K] = {};
    int p = 0;
    void clear() { std::memset(w, 0, sizeof w); p = 0; }
    inline void run(const float* g, float x, float& e, float& o)
    {
        w[p] = x; w[p + 2 * K] = x;
        p = p + 1 == 2 * K ? 0 : p + 1;
        const float* h = w + p;                        // oldest .. newest
        e = 2.0f * dotN<2 * K>(g, h);
        o = h[K];
    }
};

template <int K>
struct HbDown
{
    float wa[4 * K] = {}, wb[4 * K] = {};
    int p = 0;
    void clear() { std::memset(wa, 0, sizeof wa); std::memset(wb, 0, sizeof wb); p = 0; }
    inline float run(const float* g, float a, float b, int d)
    {
        wa[p] = a; wa[p + 2 * K] = a; wb[p] = b; wb[p + 2 * K] = b;
        p = p + 1 == 2 * K ? 0 : p + 1;
        return dotN<2 * K>(g, wa + p) + 0.5f * wb[p + 2 * K - 1 - d];
    }
};

} // namespace dist_detail

// -----------------------------------------------------------------------------------------
class CharacterDistortion
{
public:
    // Allocates nothing (all state is fixed-size); maxBlockSize is not needed.
    void prepare(double sampleRate, int maxBlockSize = 512)
    {
        using namespace dist_detail;
        (void)maxBlockSize;
        fs_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        os4_ = fs_ <= 50000.0;
        latency_ = os4_ ? 2 * kK1 + kK2 - 2 : 2 * kK1 - 1;
        const double kSm = 1.0 - std::exp(-1.0 / (kSmoothMs * 0.001 * fs_));
        kSm_ = kSm;
        kSm8_ = 1.0 - std::pow(1.0 - kSm, (double)kCtl);
        fadeStep_ = 1.0 / (kFadeMs * 0.001 * fs_);
        gateHold_ = (int)std::lround(0.050 * fs_);
        gateDecay_ = std::pow(10.0, -3.0 / (0.100 * fs_));
        kFollow_ = 1.0 - std::exp(-1.0 / (0.5 * fs_));
        clip_ = dbToGain(-0.9);
        dcHp_ = design(Band{ kHighPass1, 1.0, 0.707, 0.0 }, fs_);
        for (int c = 0; c < 10; ++c) buildCurve(c, curves_[c]);
        drawRho(seed_);
        wantChar_ = clampi(s_.character, 0, 9);
        pending_ = true; fading_ = false;
        completeShaperNow();
        x4_ = dynX4(clampd(s_.dynThreshold, 0.0, 100.0) * 0.01);
        anchorLinks();
        designed_ = false;
        updateTargets();
        mode_ = clampi(s_.stereoMode, 0, 2); modePending_ = false;
        std::memset(raw_, 0, sizeof raw_);
        w_ = 0;
        prepared_ = true;
        clearState();
        snapAll();
        if (!s_.enabled) { running_ = false; power_ = 0.0; }
        else if (!running_) startFromOff();
    }

    void setSettings(const DistortionSettings& in)
    {
        using namespace dist_detail;
        const DistortionSettings prev = s_;
        s_ = sanitize(in);
        if (!prepared_) return;                    // prepare() takes it from here
        if (s_.character != wantChar_) { wantChar_ = s_.character; pending_ = true; }
        if (s_.randomize && !prev.randomize) { seed_ = lcg_; drawRho(seed_); pending_ = true; }   // rising edge
        if (s_.dynMode == 0) x4_ = dynX4(s_.dynThreshold * 0.01);
        if (s_.driveDensityLink && !prev.driveDensityLink) driveAnchor_ = s_.drive;
        if (s_.fbLink && (!prev.fbLink || s_.fbMode != prev.fbMode)) anchorRange();
        updateTargets();
        if (s_.stereoMode != mode_)
        {
            if (!running_) mode_ = s_.stereoMode;
            else modePending_ = true;
        }
        else modePending_ = false;
        if (s_.enabled && !running_) startFromOff();
        else if (power_ < 1.0) snapAll();          // smoothers jump while the fade is below 1
    }

    void reset()
    {
        if (!prepared_) return;
        completeShaperNow();
        x4_ = dist_detail::dynX4(s_.dynThreshold * 0.01);
        anchorLinks();
        updateTargets();
        mode_ = s_.stereoMode; modePending_ = false;
        std::memset(raw_, 0, sizeof raw_);
        clearState();
        snapAll();
        running_ = s_.enabled;
        power_ = s_.enabled ? 1.0 : 0.0;
    }

    int latency() const { return latency_; }

    // ---- the random vector: a plugin that wants the curve recalled exactly
    //      saves randomSeed() in its state and gives it back with setRandomSeed() before reset().
    uint32_t randomSeed() const { return seed_; }
    void setRandomSeed(uint32_t seed) { seed_ = seed; drawRho(seed_); pending_ = true; }

    // ---- read-outs (tests, displays) ----
    int    activeCharacter() const { return charEff_; }
    bool   shaperBusy() const { return pending_ || fading_; }
    double effectiveDensity() const { return densEff_; }              // %, after the Drive link
    double rangeLowHz() const { return fLo_; }                       // oscillator range after the link
    double rangeHighHz() const { return fHi_; }
    double dynGainDb(int lane) const { return lanes_[lane & 1].gDb; }
    double oscHz(int lane) const { return lanes_[lane & 1].f; }
    double oscGate(int lane) const { return lanes_[lane & 1].gate; }
    double wetGainDb() const { return wetDb_; }
    const double* dynBreakpoints() const { return dynX_; }           // X0..X10 (dBFS) in use
    // The active transfer curve at x (P * Y' + density): the static shaper curve.
    double shaperCurve(double x) const
    {
        const double d = dens_.s;
        const dist_detail::Shaper& sh = sh_[cur_];
        return sh.eval(x, d) + sh.offB + d * sh.offP;
    }
    const dist_detail::Curve& curve(int ch) const { return curves_[ch < 0 ? 0 : (ch > 9 ? 9 : ch)]; }

    // In place, stereo. Runs in sub-blocks of up to 8 frames between control ticks; inside one,
    // each stage loops over the frames, so independent work (the oversampler) overlaps.
    void process(float* left, float* right, int numFrames)
    {
        using namespace dist_detail;
        if (!running_) { bypass(left, right, numFrames); return; }
        if (pending_ && !fading_) nextShaper();
        blockFlags();
        int i = 0;
        while (i < numFrames)
        {
            if (ctl_ <= 0) { tick(); ctl_ = kCtl; }
            const int m = ctl_ < numFrames - i ? ctl_ : numFrames - i;
            sub(left + i, right + i, m);
            ctl_ -= m;
            i += m;
        }
        if (hqRun_ && !s_.hq && hqMix_ <= 0.0) hqRun_ = false;
        if (!(s_.enabled && !modePending_) && power_ <= 0.0)
        {
            running_ = false;
            if (modePending_)
            {
                mode_ = s_.stereoMode; modePending_ = false;
                if (s_.enabled) startFromOff();
            }
        }
    }

private:
    // Per-frame values of one sub-block (at most kCtl frames).
    struct Frame
    {
        double gDrive[dist_detail::kCtl], gWet[dist_detail::kCtl], gOut[dist_detail::kCtl], mix[dist_detail::kCtl];
        double dens[dist_detail::kCtl], fbLvl[dist_detail::kCtl], fbB[dist_detail::kCtl], eqMix[dist_detail::kCtl];
        double lst[dist_detail::kCtl], ramp[dist_detail::kCtl], hq[dist_detail::kCtl], xf[dist_detail::kCtl];
        int m = 0, w0 = 0;
        bool fading = false, rampOn = false;
    };

    void sub(float* left, float* right, int m)
    {
        using namespace dist_detail;
        const int L = latency_;
        const double k = kSm_;
        const bool want = s_.enabled && !modePending_;
        Frame f;
        f.m = m; f.w0 = w_; f.fading = fading_; f.rampOn = ramp_ < 2.0;
        double gIn[kCtl], msG[kCtl], pw[kCtl];
        for (int j = 0; j < m; ++j)
        {
            if (smoothing_)
            {
                gIn_.next(); gOut_.next(); gDrive_.next(); gWet_.next(); msG_.next();
                mix_.next(k); dens_.next(k); fbLvl_.next(k); fbB_.next(k); eqMix_.next(k); lst_.next(k);
            }
            gIn[j] = gIn_.g; msG[j] = msG_.g;
            f.gDrive[j] = gDrive_.g; f.gWet[j] = gWet_.g; f.gOut[j] = gOut_.g; f.mix[j] = mix_.s;
            f.dens[j] = dens_.s; f.fbLvl[j] = fbLvl_.s; f.fbB[j] = fbB_.s; f.eqMix[j] = eqMix_.s; f.lst[j] = lst_.s;
            // start ramp (held, then faded in), HQ crossfade, shaper crossfade, power
            f.ramp[j] = ramp_ >= 2.0 ? 1.0 : (ramp_ > 1.0 ? ramp_ - 1.0 : 0.0);
            f.hq[j] = hqMix_;
            f.xf[j] = xf_;
            if (ramp_ < 2.0) ramp_ = ramp_ + fadeStep_ < 2.0 ? ramp_ + fadeStep_ : 2.0;
            if (hqRun_)
            {
                if (s_.hq) { if (hqWarm_ > 0) --hqWarm_; else if (hqMix_ < 1.0) hqMix_ = hqMix_ + fadeStep_ < 1.0 ? hqMix_ + fadeStep_ : 1.0; }
                else if (hqMix_ > 0.0) hqMix_ = hqMix_ - fadeStep_ > 0.0 ? hqMix_ - fadeStep_ : 0.0;
            }
            if (fading_) xf_ = xf_ + fadeStep_ < 1.0 ? xf_ + fadeStep_ : 1.0;
            if (want) { if (ramp_ >= 2.0 && power_ < 1.0) power_ = power_ + fadeStep_ < 1.0 ? power_ + fadeStep_ : 1.0; }
            else if (power_ > 0.0) power_ = power_ - fadeStep_ > 0.0 ? power_ - fadeStep_ : 0.0;
            pw[j] = power_;
        }

        // inputs: the bypass / dry ring, and the lanes' inputs (stereo, or M or S)
        float dL[kCtl], dR[kCtl];
        double xu[2][kCtl], dry[2][kCtl], other[kCtl], o[2][kCtl];
        for (int j = 0; j < m; ++j)
        {
            const int w = (f.w0 + j) & kRingMask, rd = (w - L) & kRingMask;
            const double inL = (double)left[j], inR = (double)right[j];
            raw_[0][w] = left[j]; raw_[1][w] = right[j];
            dL[j] = raw_[0][rd]; dR[j] = raw_[1][rd];
            if (mode_ == 0)
            {
                xu[0][j] = inL * gIn[j]; dry[0][j] = (double)dL[j] * gIn[j];
                xu[1][j] = inR * gIn[j]; dry[1][j] = (double)dR[j] * gIn[j];
            }
            else
            {
                const double g = gIn[j] * msG[j], sgn = mode_ == 1 ? 1.0 : -1.0;
                xu[0][j] = 0.5 * (inL + sgn * inR) * g;
                dry[0][j] = 0.5 * ((double)dL[j] + sgn * (double)dR[j]) * g;
                other[j] = 0.5 * ((double)dL[j] - sgn * (double)dR[j]);       // S (Mid mode) or M (Side mode)
            }
        }
        const int lanes = mode_ == 0 ? 2 : 1;
        for (int c = 0; c < lanes; ++c) laneSub(lanes_[c], xu[c], dry[c], o[c], f);

        // outputs and the power crossfade (fully off: the delayed input itself)
        for (int j = 0; j < m; ++j)
        {
            double oL, oR;
            if (mode_ == 0) { oL = o[0][j]; oR = o[1][j]; }
            else if (mode_ == 1) { oL = o[0][j] + other[j]; oR = o[0][j] - other[j]; }
            else { oL = other[j] + o[0][j]; oR = other[j] - o[0][j]; }
            const double p = pw[j];
            if (p >= 1.0) { left[j] = (float)oL; right[j] = (float)oR; }
            else if (p <= 0.0) { left[j] = dL[j]; right[j] = dR[j]; }
            else
            {
                left[j]  = (float)((double)dL[j] + (oL - (double)dL[j]) * p);
                right[j] = (float)((double)dR[j] + (oR - (double)dR[j]) * p);
            }
        }
        w_ = (f.w0 + m) & kRingMask;
        if (fading_ && xf_ >= 1.0) { fading_ = false; xf_ = 0.0; cur_ ^= 1; }
    }

    struct Lane
    {
        // detector
        double dcx1 = 0.0, dcy1 = 0.0, env = 1e-7;
        dist_detail::St det[3];
        double gDb = 0.0, g = 1.0, gT = 1.0, gStep = 0.0, inv = 1.0, invT = 1.0, invStep = 0.0;
        // oscillator stage
        dist_detail::St sc[2];
        double a = 0.0, M = 0.0, m = 0.0, gate = 1.0, re = 1.0, im = 0.0, cw = 1.0, sw = 0.0, f = 20.0;
        int quiet = 0;
        // pre-EQ, DC blocker, post-EQ, tone bank (+ their input histories)
        dist_detail::St pre[2];
        double dbx1 = 0.0, dby1 = 0.0;
        dist_detail::St eq[3], tone[dist_detail::kToneN];
        double eqH1 = 0.0, eqH2 = 0.0, toneH1 = 0.0, toneH2 = 0.0;
        // oversampler and latency rings
        dist_detail::HbUp<dist_detail::kK1> up1;
        dist_detail::HbUp<dist_detail::kK2> up2;
        dist_detail::HbDown<dist_detail::kK2> dn2;
        dist_detail::HbDown<dist_detail::kK1> dn1;
        float vRing[dist_detail::kRing] = {};      // pre-shaper signal (plain path)
        float invRing[dist_detail::kRing] = {};    // 1 / g_dyn
        float scRing[dist_detail::kRing] = {};     // SC Listen
    };

    static DistortionSettings sanitize(DistortionSettings s)
    {
        using namespace dist_detail;
        auto cf = [](float v, float lo, float hi) { return v > lo ? (v < hi ? v : hi) : lo; };   // NaN -> lo
        s.input = cf(s.input, -24, 24); s.output = cf(s.output, -24, 24); s.mix = cf(s.mix, 0, 100);
        s.drive = cf(s.drive, -24, 16); s.character = clampi(s.character, 0, 9); s.density = cf(s.density, 0, 100);
        s.temperature = cf(s.temperature, 0, 100); s.dynBlend = cf(s.dynBlend, 0, 100);
        s.dynThreshold = cf(s.dynThreshold, 0, 100); s.dynDirection = clampi(s.dynDirection, 0, 1);
        s.dynMode = clampi(s.dynMode, 0, 1); s.fbLevel = cf(s.fbLevel, 0, 100); s.fbBlend = cf(s.fbBlend, 0, 100);
        s.fbMode = clampi(s.fbMode, 0, 1); s.fbLowHz = cf(s.fbLowHz, 20, 20000); s.fbHighHz = cf(s.fbHighHz, 20, 20000);
        s.fbLowNote = clampi(s.fbLowNote, 0, 11); s.fbHighNote = clampi(s.fbHighNote, 0, 11);
        s.fbLowOct = clampi(s.fbLowOct, 0, 8); s.fbHighOct = clampi(s.fbHighOct, 0, 8);
        s.fbSpeed = cf(s.fbSpeed, 0.1f, 100); s.fbType = clampi(s.fbType, 0, 1);
        s.scHP = cf(s.scHP, 5, 22000); s.scLP = cf(s.scLP, 5, 22000); s.fbSync = clampi(s.fbSync, 0, 2);
        s.eqLowGain = cf(s.eqLowGain, -12, 12); s.eqLowHz = cf(s.eqLowHz, 60, 550); s.eqLowQ = cf(s.eqLowQ, 0.5f, 100);
        s.eqMidGain = cf(s.eqMidGain, -12, 12); s.eqMidHz = cf(s.eqMidHz, 800, 2500); s.eqMidQ = cf(s.eqMidQ, 0.5f, 100);
        s.eqHighGain = cf(s.eqHighGain, -12, 12); s.eqHighHz = cf(s.eqHighHz, 3000, 11000); s.eqHighQ = cf(s.eqHighQ, 0.5f, 100);
        s.stereoMode = clampi(s.stereoMode, 0, 2); s.msGain = cf(s.msGain, -24, 24);
        return s;
    }

    // ---- random vector: s = s * 0x9E3779 + 1 (32-bit), rho = 2 s / 2^32 (signed) ----
    void drawRho(uint32_t seed)
    {
        uint32_t s = seed;
        for (int k = 0; k < dist_detail::kRho; ++k)
        {
            s = s * dist_detail::kLcgMul + 1u;
            rho_[k] = (double)(int32_t)s / 2147483648.0;
        }
        lcg_ = s;
    }

    // ---- links (DSP-level equivalents, see the header) ----
    void anchorLinks() { driveAnchor_ = s_.drive; anchorRange(); }
    void anchorRange() { rangeOct(loA_, hiA_); }
    void rangeOct(double& lo, double& hi) const
    {
        using namespace dist_detail;
        if (s_.fbMode == 0)
        {
            lo = (double)s_.fbLowOct + (double)s_.fbLowNote / 12.0;
            hi = (double)s_.fbHighOct + (double)s_.fbHighNote / 12.0;
        }
        else
        {
            lo = std::log2((double)s_.fbLowHz / kC0Hz);
            hi = std::log2((double)s_.fbHighHz / kC0Hz);
        }
    }

    // ---- targets: gains, smoothers and coefficients (gliding) ----
    void updateTargets()
    {
        using namespace dist_detail;
        const DistortionSettings& s = s_;
        const int c = charEff_;
        const CharSpec& cs = kChars[c];
        densEff_ = s.driveDensityLink ? clampd((double)s.density + 2.5 * ((double)s.drive - driveAnchor_), 0.0, 100.0)
                                      : (double)s.density;
        wetDb_ = cs.trimDb + makeupDb(c, s.drive) + tempGainDb(s.temperature);
        gIn_.set(s.input); gOut_.set(s.output); gDrive_.set(s.drive); gWet_.set(wetDb_); msG_.set(s.msGain);
        mix_.t = s.mix * 0.01; dens_.t = densEff_ * 0.01;
        fbLvl_.t = s.fbLevel * 0.01; fbB_.t = s.fbBlend * 0.01; eqMix_.t = s.eqOn ? 1.0 : 0.0;
        lst_.t = s.scListen ? 1.0 : 0.0;
        smoothing_ = true;

        // dynamics
        const double u = s.dynThreshold * 0.01;
        for (int i = 0; i < 11; ++i) dynX_[i] = kDynX[i];
        dynX_[4] = x4_;
        if (s.dynMode == 1) { dynX_[3] = dynRiderX3(u); dynX_[2] = dynRiderX2(u); }
        const double ratio = s.dynMode == 0 ? cs.rDyn : cs.rRider;
        dynScale_ = s.dynBlend * 0.01 * (s.dynDirection == 0 ? 1.0 : -ratio * 0.01);

        // oscillator stage
        double lo, hi;
        rangeOct(lo, hi);
        if (s.fbLink) { const double l = lo + (hi - hiA_), h = hi + (lo - loA_); lo = l; hi = h; }
        fLo_ = clampd(kC0Hz * std::exp2(lo), 20.0, 20000.0);
        fHi_ = clampd(kC0Hz * std::exp2(hi), 20.0, 20000.0);
        const double tMs = 100.0 / (double)s.fbSpeed;                // Speed 100..0.1 -> 1 ms..1 s
        kEnv_ = 1.0 - std::exp(-1.0 / (tMs * 0.001 * fs_));

        // coefficients: only what changed
        if (!designed_ || c != dChar_)
        {
            det_[0].set(design(cs.detHp, fs_)); det_[1].set(design(cs.detLp, fs_)); det_[2].set(design(cs.detBell, fs_));
            cAtt_ = std::exp(-1.0 / (cs.attMs * 0.001 * fs_));
            cRel_ = std::exp(-1.0 / (cs.relMs * 0.001 * fs_));
            pre_[0].set(design(cs.pre1, fs_)); pre_[1].set(design(cs.pre2, fs_));
            dcR_ = std::exp(-2.0 * kPi * cs.dcHz / fs_);
        }
        if (!designed_ || c != dChar_ || s.temperature != dTemp_)
            for (int b = 0; b < kToneN; ++b) tone_[b].set(design(toneBand(c, b, s.temperature * 0.01), fs_));
        if (!designed_ || s.scHP != dScHP_) sc_[0].set(design(Band{ kHighPass, s.scHP, 0.5, 0.0 }, fs_));
        if (!designed_ || s.scLP != dScLP_) sc_[1].set(design(Band{ kLowPass, s.scLP, 0.5, 0.0 }, fs_));
        const float eqv[9] = { s.eqLowGain, s.eqLowHz, s.eqLowQ, s.eqMidGain, s.eqMidHz, s.eqMidQ,
                               s.eqHighGain, s.eqHighHz, s.eqHighQ };
        for (int b = 0; b < 3; ++b)
            if (!designed_ || eqv[3 * b] != dEq_[3 * b] || eqv[3 * b + 1] != dEq_[3 * b + 1] || eqv[3 * b + 2] != dEq_[3 * b + 2])
                eq_[b].set(design(Band{ kBell, eqv[3 * b + 1], eqv[3 * b + 2], eqv[3 * b] }, fs_));
        for (int i = 0; i < 9; ++i) dEq_[i] = eqv[i];
        dChar_ = c; dTemp_ = s.temperature; dScHP_ = s.scHP; dScLP_ = s.scLP;
        designed_ = true;
    }

    void snapAll()
    {
        dist_detail::Gain* gains[] = { &gIn_, &gOut_, &gDrive_, &gWet_, &msG_ };
        for (dist_detail::Gain* g : gains) g->snap();
        dist_detail::Sm* lin[] = { &mix_, &dens_, &fbLvl_, &fbB_, &eqMix_, &lst_ };
        for (dist_detail::Sm* m : lin) m->snap();
        smoothing_ = false;
        for (auto& b : det_) b.snap();
        for (auto& b : sc_) b.snap();
        for (auto& b : pre_) b.snap();
        for (auto& b : eq_) b.snap();
        for (auto& b : tone_) b.snap();
    }

    void clearLane(Lane& ln)
    {
        ln = Lane();
        for (int i = 0; i < dist_detail::kRing; ++i) ln.invRing[i] = 1.0f;
    }

    // All processing state except the bypass ring (it keeps the input for the crossfade).
    void clearState()
    {
        for (Lane& ln : lanes_) clearLane(ln);
        ramp_ = 0.0;                                     // shaper start ramp
        hqRun_ = s_.hq; hqMix_ = s_.hq ? 1.0 : 0.0; hqWarm_ = 0;
        dynRun_ = fbRun_ = scRun_ = eqRun_ = toneRun_ = false;
        ctl_ = 0;
    }

    void startFromOff()
    {
        completeShaperNow();
        updateTargets();
        clearState();
        snapAll();
        power_ = 0.0;
        running_ = true;
    }

    // ---- fully off: the input delayed by latency(), bit-exact ----
    void bypass(float* left, float* right, int n)
    {
        const int L = latency_;
        for (int i = 0; i < n; ++i)
        {
            const int w = w_, rd = (w - L) & dist_detail::kRingMask;
            raw_[0][w] = left[i]; raw_[1][w] = right[i];
            left[i] = raw_[0][rd]; right[i] = raw_[1][rd];
            w_ = (w + 1) & dist_detail::kRingMask;
        }
    }

    // ---- shaper changes (Character, Randomize): build the other curve, cross-fade 10 ms, and
    //      switch the character's filters and gains at the same moment ----
    void buildNext()
    {
        using namespace dist_detail;
        const int c = wantChar_;
        const Curve& cv = curves_[c];
        const double P = (double)kChars[c].polarity;
        double pert[kMaxPts];
        for (int k = 0; k < cv.n; ++k) pert[k] = cv.perturb[k] ? P * rho_[k] : 0.0;
        sh_[cur_ ^ 1].build(cv, pert);
        charEff_ = c;
        pending_ = false;
        updateTargets();
    }
    void nextShaper() { buildNext(); fading_ = true; xf_ = 0.0; }
    void completeShaperNow()
    {
        if (fading_) { fading_ = false; xf_ = 0.0; cur_ ^= 1; }
        if (pending_) { buildNext(); cur_ ^= 1; }
    }

    // ---- per-block run decisions; a section that starts again starts from a matching state ----
    void blockFlags()
    {
        bool dyn = s_.dynBlend > 0.0f;
        for (const Lane& ln : lanes_) if (ln.gDb != 0.0 || ln.g != 1.0 || ln.gT != 1.0) dyn = true;
        if (dyn && !dynRun_)
            for (Lane& ln : lanes_)
            {
                ln.dcx1 = ln.dcy1 = 0.0; ln.env = 1e-7;
                for (auto& st : ln.det) st = dist_detail::St();
            }
        dynRun_ = dyn;
        detLpOn_ = det_[1].live(); detBellOn_ = det_[2].live();

        const bool fb = fbB_.t > 0.0 || fbB_.s > 0.0, listen = lst_.t > 0.0 || lst_.s > 0.0;
        if (fb && !fbRun_)
            for (Lane& ln : lanes_)
            { ln.a = ln.M = ln.m = 0.0; ln.gate = 1.0; ln.quiet = 0; ln.re = 1.0; ln.im = 0.0; }
        if ((fb || listen) && !scRun_)
            for (Lane& ln : lanes_) { ln.sc[0] = ln.sc[1] = dist_detail::St(); }
        fbRun_ = fb; scRun_ = fb || listen;

        bool eqLive = false;
        for (const auto& b : eq_) if (b.live()) eqLive = true;
        const bool eq = eqLive && (eqMix_.t > 0.0 || eqMix_.s > 0.0);
        if (eq && !eqRun_)
            for (Lane& ln : lanes_) for (auto& st : ln.eq) { st.x1 = st.y1 = ln.eqH1; st.x2 = st.y2 = ln.eqH2; }
        eqRun_ = eq;

        bool tone = false;
        for (const auto& b : tone_) if (b.live()) tone = true;
        if (tone && !toneRun_)
            for (Lane& ln : lanes_) for (auto& st : ln.tone) { st.x1 = st.y1 = ln.toneH1; st.x2 = st.y2 = ln.toneH2; }
        toneRun_ = tone;

        if (s_.hq && !hqRun_)
        {
            for (Lane& ln : lanes_) { ln.up1.clear(); ln.up2.clear(); ln.dn2.clear(); ln.dn1.clear(); }
            hqRun_ = true; hqWarm_ = 2 * latency_ + 16; hqMix_ = 0.0;
        }
    }

    // ---- control rate (every 8 samples) ----
    void tick()
    {
        using namespace dist_detail;
        const double k8 = kSm8_;
        for (auto& b : det_) b.step(k8);
        for (auto& b : sc_) b.step(k8);
        for (auto& b : pre_) b.step(k8);
        for (auto& b : eq_) b.step(k8);
        for (auto& b : tone_) b.step(k8);
        if (smoothing_)
        {
            bool done = true;
            Gain* gains[] = { &gIn_, &gOut_, &gDrive_, &gWet_, &msG_ };
            for (Gain* g : gains) if (!g->tick(k8)) done = false;
            Sm* lin[] = { &mix_, &dens_, &fbLvl_, &fbB_, &eqMix_, &lst_ };
            for (Sm* m : lin) if (!m->settle()) done = false;
            smoothing_ = !done;
        }
        const int lanes = mode_ == 0 ? 2 : 1;
        if (dynRun_)
            for (int c = 0; c < lanes; ++c)
            {
                Lane& ln = lanes_[c];
                ln.g = ln.gT; ln.inv = ln.invT;
                const double L = 20.0 * std::log10(ln.env);
                const double t = dynScale_ == 0.0 ? 0.0 : dynScale_ * dynCurve(dynX_, L);
                ln.gDb += (t - ln.gDb) * k8;
                if (std::fabs(t - ln.gDb) < 1e-6) ln.gDb = t;
                ln.gT = ln.gDb == 0.0 ? 1.0 : dbToGain(ln.gDb);
                ln.invT = 1.0 / ln.gT;
                ln.gStep = (ln.gT - ln.g) / (double)kCtl;
                ln.invStep = (ln.invT - ln.inv) / (double)kCtl;
            }
        if (fbRun_)
        {
            for (int c = 0; c < lanes; ++c)
            {
                Lane& ln = lanes_[c];
                const double h = 0.5 * (ln.M - ln.m), ctr = ln.m + h;
                const double n = (ln.a - ctr) / (1e-4 + h);
                const double v = n < -1.0 ? 0.0 : 0.5 * ((n < 1.0 ? n : 1.0) + 1.0);
                ln.f = clampd(fLo_ + v * (fHi_ - fLo_), 20.0, 20000.0);
            }
            if (lanes == 2 && s_.fbSync == 1) lanes_[0].f = lanes_[1].f;
            if (lanes == 2 && s_.fbSync == 2) lanes_[1].f = lanes_[0].f;
            for (int c = 0; c < lanes; ++c)
            {
                Lane& ln = lanes_[c];
                const double om = 2.0 * kPi * ln.f / fs_;
                ln.cw = std::cos(om); ln.sw = std::sin(om);
            }
        }
    }

    // ---- the shaper: the active curve, cross-faded into the next one after a change ----
    inline double shape(double x, double d, bool fading, double xf) const
    {
        double y = sh_[cur_].eval(x, d);
        if (fading) y += (sh_[cur_ ^ 1].eval(x, d) - y) * xf;
        return y;
    }

    // One lane over one sub-block: xu = input after Input (and M/S In), dry = the same, delayed.
    void laneSub(Lane& ln, const double* xu, const double* dry, double* out, const Frame& f)
    {
        using namespace dist_detail;
        const int m = f.m, L = latency_;

        // A: dynamics detector and gain ramp, oscillator stage, Drive and pre-EQ
        for (int j = 0; j < m; ++j)
        {
            const int w = (f.w0 + j) & kRingMask;
            const double xw = xu[j] * kWetIn;
            double g = 1.0;
            if (dynRun_)
            {
                double d = dcHp_.b0 * xw + dcHp_.b1 * ln.dcx1 - dcHp_.a1 * ln.dcy1;
                ln.dcx1 = xw; ln.dcy1 = d;
                d = run(det_[0].cur, ln.det[0], d);
                if (detLpOn_) d = run(det_[1].cur, ln.det[1], d);
                if (detBellOn_) d = run(det_[2].cur, ln.det[2], d);
                const double e = std::fabs(d);
                const double c = e > ln.env ? cAtt_ : cRel_;
                ln.env = c * ln.env + (1.0 - c) * e;
                if (ln.env < 1e-7) ln.env = 1e-7;
                ln.g += ln.gStep; ln.inv += ln.invStep;
                g = ln.g;
                ln.invRing[w] = (float)ln.inv;
            }
            else ln.invRing[w] = 1.0f;
            double v = xw * g;
            if (scRun_)
            {
                const double s = run(sc_[1].cur, ln.sc[1], run(sc_[0].cur, ln.sc[0], v));
                ln.scRing[w] = (float)s;
                if (fbRun_)
                {
                    const double as = std::fabs(s);
                    if (as < 1e-6) { if (ln.quiet < gateHold_) ++ln.quiet; else if (ln.gate > 1e-9) ln.gate *= gateDecay_; else ln.gate = 0.0; }
                    else { ln.quiet = 0; ln.gate = 1.0; }
                    ln.a += (as - ln.a) * kEnv_;
                    ln.M = ln.a > ln.M ? ln.a : ln.M + (ln.a - ln.M) * kFollow_;
                    ln.m = ln.a < ln.m ? ln.a : ln.m + (ln.a - ln.m) * kFollow_;
                    const double re = ln.re * ln.cw - ln.im * ln.sw, im = ln.re * ln.sw + ln.im * ln.cw;
                    const double nk = 2.0 - (re * re + im * im);
                    ln.re = re * nk; ln.im = im * nk;
                    double o = ln.im;
                    if (s_.fbType == 1) o *= v;
                    o = clampd(o * f.fbLvl[j], -1.0, 1.0);
                    v += (ln.gate * o - v) * f.fbB[j];
                }
            }
            else ln.scRing[w] = 0.0f;
            v *= f.gDrive[j];
            v = run(pre_[1].cur, ln.pre[1], run(pre_[0].cur, ln.pre[0], v));
            ln.vRing[w] = (float)v;
        }

        // B: the shaper: plain = the curve at the signal delayed to the HQ latency;
        //    HQ = 2x + 2x up, the curve at 4x (2x above 50 kHz), down. Frames are independent here.
        double y[kCtl];
        for (int j = 0; j < m; ++j)
        {
            const int rd = (f.w0 + j - L) & kRingMask;
            y[j] = f.hq[j] < 1.0 ? shape((double)ln.vRing[rd], f.dens[j], f.fading, f.xf[j]) : 0.0;
        }
        if (hqRun_)
            for (int j = 0; j < m; ++j)
            {
                const float vf = ln.vRing[(f.w0 + j) & kRingMask];
                const double d = f.dens[j], xf = f.xf[j];
                const bool fd = f.fading;
                float e1, o1;
                double yq;
                ln.up1.run(kHb1, vf, e1, o1);
                if (os4_)
                {
                    float e2, o2;
                    ln.up2.run(kHb2, e1, e2, o2);
                    const float w0 = ln.dn2.run(kHb2, (float)shape((double)e2, d, fd, xf), (float)shape((double)o2, d, fd, xf), kK2);
                    ln.up2.run(kHb2, o1, e2, o2);
                    const float w1 = ln.dn2.run(kHb2, (float)shape((double)e2, d, fd, xf), (float)shape((double)o2, d, fd, xf), kK2);
                    yq = (double)ln.dn1.run(kHb1, w1, w0, kK1 - 1);
                }
                else yq = (double)ln.dn1.run(kHb1, (float)shape((double)e1, d, fd, xf), (float)shape((double)o1, d, fd, xf), kK1);
                y[j] = f.hq[j] >= 1.0 ? yq : y[j] + (yq - y[j]) * f.hq[j];
            }

        // C: DC blocker, start ramp, / g_dyn, post-EQ, tone bank,
        //    wet gain and clip, mix, output, SC Listen (level-compensated like the wet)
        for (int j = 0; j < m; ++j)
        {
            const int rd = (f.w0 + j - L) & kRingMask;
            const double yy = y[j] - ln.dbx1 + dcR_ * ln.dby1;
            ln.dbx1 = y[j]; ln.dby1 = yy;
            double v = yy;
            if (f.rampOn) v *= f.ramp[j];
            const double inv = (double)ln.invRing[rd];
            v *= inv;
            if (eqRun_)
            {
                double e = run(eq_[0].cur, ln.eq[0], v);
                e = run(eq_[1].cur, ln.eq[1], e);
                e = run(eq_[2].cur, ln.eq[2], e);
                ln.eqH2 = ln.eqH1; ln.eqH1 = v;
                v += (e - v) * f.eqMix[j];
            }
            else { ln.eqH2 = ln.eqH1; ln.eqH1 = v; }
            ln.toneH2 = ln.toneH1; ln.toneH1 = v;
            if (toneRun_) for (int b = 0; b < kToneN; ++b) v = run(tone_[b].cur, ln.tone[b], v);
            double wet = v * f.gWet[j];
            wet = wet > clip_ ? clip_ : (wet < -clip_ ? -clip_ : wet);
            double o = (f.mix[j] * wet + (1.0 - f.mix[j]) * dry[j]) * f.gOut[j];
            if (f.lst[j] > 0.0) o += ((double)ln.scRing[rd] * inv - o) * f.lst[j];
            out[j] = o;
        }
    }

    // ---- state ----
    double fs_ = 44100.0;
    bool os4_ = true;
    int latency_ = 2 * dist_detail::kK1 + dist_detail::kK2 - 2;
    DistortionSettings s_;
    double kSm_ = 0.0, kSm8_ = 0.0, fadeStep_ = 0.001, gateDecay_ = 1.0, kFollow_ = 0.0, kEnv_ = 0.0, clip_ = 0.9;
    int gateHold_ = 2205;
    dist_detail::Bq dcHp_;

    // power, mode, ramps
    bool prepared_ = false, running_ = false, modePending_ = false;
    int mode_ = 0;
    double power_ = 0.0, ramp_ = 2.0;
    bool hqRun_ = false;
    double hqMix_ = 0.0;
    int hqWarm_ = 0;
    int ctl_ = 0, w_ = 0;              // frames to the next control tick; ring write index
    float raw_[2][dist_detail::kRing] = {};

    // smoothers and coefficient sets (shared by the lanes)
    dist_detail::Gain gIn_, gOut_, gDrive_, gWet_, msG_;
    dist_detail::Sm mix_, dens_, fbLvl_, fbB_, eqMix_, lst_;
    bool smoothing_ = true;
    dist_detail::SmBq det_[3], sc_[2], pre_[2], eq_[3], tone_[dist_detail::kToneN];
    double cAtt_ = 0.0, cRel_ = 0.0, dcR_ = 0.99;
    bool designed_ = false;
    int dChar_ = -1;
    float dTemp_ = -1.0f, dScHP_ = -1.0f, dScLP_ = -1.0f, dEq_[9] = {};

    // dynamics, oscillator, links
    double dynX_[11] = {}, dynScale_ = 0.0, x4_ = -7.1;
    double densEff_ = 25.0, wetDb_ = 0.0, fLo_ = 65.41, fHi_ = 261.63;
    double driveAnchor_ = 0.0, loA_ = 0.0, hiA_ = 0.0;
    bool dynRun_ = false, fbRun_ = false, scRun_ = false, eqRun_ = false, toneRun_ = false;
    bool detLpOn_ = false, detBellOn_ = false;

    // shaper curves: the active one and the next (cross-faded after a change)
    dist_detail::Curve curves_[10];
    dist_detail::Shaper sh_[2];
    int cur_ = 0, charEff_ = 0, wantChar_ = 0;
    bool pending_ = true, fading_ = false;
    double xf_ = 0.0;
    double rho_[dist_detail::kRho] = {};
    uint32_t seed_ = dist_detail::kSeed0, lcg_ = dist_detail::kSeed0;

    Lane lanes_[2];
};

} // namespace auxiox

#endif // AUXIOX_DISTORTION_H

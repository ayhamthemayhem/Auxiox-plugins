# SHAPER (transient shaper)

Source: [AuxioxModules/dsp/transient_shaper.h](../../AuxioxModules/dsp/transient_shaper.h) · binding: none (no `params/` header; the parameters are declared in [Azoth.cpp](../../Azoth/src/Azoth.cpp#L170)) · used by: [Azoth](../plugins/azoth.md)

## What it does

A zero-latency, stereo-linked, dual-section transient shaper. A detector (the mono sum, optionally high- and low-passed) drives four envelope followers ("lanes"); the ratio of two fast/slow pairs gives an attack gain and a sustain gain, each limited to a range, whose product scales the audio. An optional guard after the gain hard-clips or limits at a ceiling, and Det Listen replaces the output with the detector signal. Envelopes run in double precision; audio, detector filters and the final gain are float.

## Signal flow

```mermaid
flowchart LR
    X(["x L/R"]) --> MUL["× gm × Lg"] --> CLP["clamp to ± ceil"] --> SEL{"Det Listen"} --> Y(["y L/R"])
    X --> DET["det = k·(L + R)"] --> HPF["Det HPF<br/>RBJ, float"] --> LPF["Det LPF<br/>RBJ, float"] --> ABS["e = abs(det) + 1e-30"]
    ABS --> CAS["4 lanes, up to 8<br/>one-pole stages each"]
    CAS --> RA["ratA = (v0 + oA) / (v2 + oA)"] --> GA["gA = clamp(ratA^ex, loA, hiA)"]
    CAS --> RS["ratS = (v1 + oS) / (v3 + oS)"] --> GS["gS = clamp(ratS^ex, 0, 1e5)"]
    GA --> G["g = gA·gS<br/>gm = out·(1 + mix·(g − 1))"]
    GS --> G
    G --> MUL
    X --> PK["max(abs L, abs R)·gm"] --> LIM["Guard limiter<br/>Lg"] --> MUL
    LPF -.->|det| SEL
```

Per sample, in this order ([transient_shaper.h:186](../../AuxioxModules/dsp/transient_shaper.h#L186)):

1. Smooth the 11 smoothed values (offsets, gain limits, output gain, mix, ratio exponent).
2. Detector: `det = 0.5·(xL + xR)` (stereo) or `xL` (mono), through the optional Det HPF and Det LPF; `e = |det| + 1e−30` in double.
3. Envelope cascade: four lanes, each up to 8 one-pole stages.
4. Attack gain `gA` and sustain gain `gS` from the lane ratios, each raised to Ratio Exp and clamped.
5. `g = gA·gS`; `shaped = 1 + mix·(g − 1)`; `gm = out·shaped`.
6. Guard limiter gain `Lg` (Limit mode only).
7. `y = clamp(x·gm·Lg, −ceil, +ceil)` per channel; if Det Listen, `y = det` on both channels.

## Settings and parameters

`ShaperSettings` ([transient_shaper.h:57](../../AuxioxModules/dsp/transient_shaper.h#L57)) holds plain values. Azoth builds it in `pollParameters()` ([Azoth.cpp:479](../../Azoth/src/Azoth.cpp#L479)).

| Field | Type, default | Azoth parameter (index, id, name) | Plain range and host mapping (n = normalised) |
|---|---|---|---|
| `output` | float, 0 dB | 12 `sh_trim` Shaper Trim | −24 … +24 dB, linear `p = −24 + 48n` |
| `attack` | int, 0 | 4 `attack` Attack | −100 … +100 %, linear, then `lround` (steps of 1 %) |
| `attSens` | float, 60 | 5 `att_sens` Att Sens | 0 … 100, linear |
| `attDur` | float, 8 ms | 6 `att_len` Att Duration | 0.5 … 500 ms, log `p = 0.5·1000^n` |
| `attShape` | int, Medium (1) | 7 `shape` Att Shape | choice: 0 Sharp, 1 Medium, 2 Round |
| `sustain` | int, 0 | 8 `sustain` Sustain | −100 … +100 %, linear, then `lround` |
| `susSens` | float, 80 | 9 `sus_sens` Sus Sens | 0 … 100, linear |
| `susDur` | float, 200 ms | 10 `sus_len` Sus Duration | 30 … 1000 ms, log `p = 30·(1000/30)^n` |
| `susShape` | int, Linear (0) | 11 `sus_shape` Sus Shape | choice: 0 Linear, 1 Curved, 2 Soft |
| `mix` | float, 100 % | none: Azoth always passes 100 | (0 … 100 %) |
| `guard` | int, Off (0) | 13 `clipper` Ceil Mode | choice: 0 Off, 1 Clip, 2 Limit |
| `ceiling` | float, −0.1 dB | 14 `ceiling` Ceiling | −24 … 0 dB, linear |
| `listen` | bool, false | 18 `listen` Det Listen | bool |
| `detHpf` | float, 60 Hz | 16 `det_lc` Det HPF | 20 … 1000 Hz, log `p = 20·50^n`; off when `p < 20.5` (`hpfOff`) |
| `detLpf` | float, 16000 Hz | 17 `det_hc` Det LPF | 1000 … 20000 Hz, log `p = 1000·20^n`; off when `p > 19900` (`lpfOff`) |
| `ratioExp` | float, 1.0 | 15 `ratio_exp` Ratio Exp | 0 … 4, linear |

The module has no power switch; Azoth's `Shaper` (#3) is a 30 ms crossfade done outside the module (see [azoth.md](../plugins/azoth.md#signal-flow)). The module's defaults equal Azoth's parameter defaults.

Enums: `AttShape { kSharp = 0, kMedium, kRound }`, `SusShape { kLinear = 0, kCurved, kSoft }`, `Guard { kGuardOff = 0, kGuardClip, kGuardLimit }`.

## Algorithm, stage by stage

### Constants

| Name | Value | Use |
|---|---|---|
| `kStages` | 8 | stages per lane |
| `kLanes` | 4 | 0 attack numerator, 1 sustain numerator, 2 attack denominator, 3 sustain denominator |
| `kSmoothMs` | 50.0 ms | smoothing of offsets, gain limits, output gain, mix, ratio exponent |
| `kIdleRelMs` | 50.0 ms | stage-0 fall of the attack lanes |
| `kLimitRelMs` | 50.0 ms | Guard Limit release |
| `kBig` | 1.0e6 | "disabled" ceiling and threshold |
| `kDenormAdd` | 1.0e−30 | added to the detector magnitude |
| `kHpfOffHz`, `kLpfOffHz` | 20, 20000 Hz | Off ends of the detector filters |

`msToCoef(ms, fs) = exp(−1 / (ms·fs/1000))`, or 0 when `ms·fs/1000 ≤ 0` ([transient_shaper.h:89](../../AuxioxModules/dsp/transient_shaper.h#L89)). `dbToGain(dB) = 10^(dB/20)` in double.

### Derived values (`updateDerived`, on every `setSettings` and `prepare`)

All of this runs at block rate, only when a setting changed ([transient_shaper.h:283](../../AuxioxModules/dsp/transient_shaper.h#L283)). `A = attack`, `S = sustain` (integers), shapes clamped to 0–2.

**Attack row.** `row = kAttackTable[attShape][A > 0 ? 0 : A < 0 ? 1 : 2]`, with `rA = dbToGain(row.ratA·0.2)`:

| Shape | A > 0: num order, den order, ratA, zero-attack | A < 0 | A = 0 |
|---|---|---|---|
| Sharp | 1, 8, +1, yes | 1, 8, −43, yes | 1, 8, 0, yes |
| Medium | 1, 1, +1, yes | 8, 1, −46, yes | 1, 1, 0, yes |
| Round | 8, 1, +40, no | 4, 1, −100, no | 1, 1, 0, no |

So `rA` = 1.023293 (ratA +1), 0.371535 (−43), 0.346737 (−46), 2.511886 (+40), 0.1 (−100), 1 (0).

**Sustain.** `rS = dbToGain(S·0.2·(S > 0 ? 0.65 : 1.0))` (S = +100 → 4.4668; S = −100 → 0.1). Sustain lane order `kSusOrder = {1, 8, 1}` for Linear, Curved, Soft. Idle attack of the sustain lanes: `idleAttMs = Soft ? (S > 0 ? 0.2 : 3.0) : 0` ms.

**Gain limits.**

| | lo | hi |
|---|---|---|
| attack, A > 0 | 0 | `dbToGain(0.24·A)` (A = 100 → +24 dB) |
| attack, A < 0 | `dbToGain(0.24·A)` (A = −100 → −24 dB) | 2.0 (+6.02 dB) |
| attack, A = 0 | 1 | 1 (the attack section does nothing) |
| sustain | 0 | `dbToGain(100)` = 1e5 |

**Detector offsets.** `oA = dbToGain(−attSens)`, `oS = dbToGain(−susSens)` (defaults 1e−3 and 1e−4). They are added to both the numerator and the denominator of each ratio, so envelopes far below the offset give a ratio near 1: the noise floor is left alone. Higher Sens means a smaller offset, so quieter material is shaped.

**Envelope coefficient table.** Lane time constants and orders:

```
T = { AD / rA,  SD · rS,  AD · rA,  SD / rS }        (ms; AD = attDur, SD = susDur)
N = { row.numOrd, susOrd, row.denOrd, susOrd }
```

For each lane L, fractional-order split: `ord = clamp(N, 1, 8)`, `n = floor(ord)`, `frac = ord − n`, `part = (T/(n+1))·frac`, `main = (T − part)/n`, `cm = msToCoef(main)`, `cp = msToCoef(part)`; stage s gets `cm` for `s < n`, `cp` for `s == n`, 0 beyond (0 = pass-through). Every order in the tables is an integer, so `frac = 0`, `cp = 0`, and a lane of order n is n stages with time constant `T/n` each.

- Lanes 0 and 2 (attack) put that coefficient in `att[s][L]` (used while the stage's state is below its input, i.e. rising). Their fall coefficient is `rel[0][L] = msToCoef(50 ms)` in stage 0 and `rel[s][L] = 0` (instant) in stages 1–7.
- Lanes 1 and 3 (sustain) put it in `rel[s][L]` (falling). Their rise coefficient is `att[0][L] = msToCoef(idleAttMs)` in stage 0 when `idleAttMs > 0.01`, else 0 (instant), and 0 in stages 1–7.
- **Zero-attack rule:** if the row's zero-attack flag is set, the lane `L = (ratA > 0 ? 0 : 2)` gets `att[s][L] = 0` for every stage (an instant peak follower).

Resulting attack-lane rise behaviour (both lanes fall with 50 ms in stage 0, instantly in later stages):

| Shape, sign of A | lane 0 (numerator) rise | lane 2 (denominator) rise | effect at an onset |
|---|---|---|---|
| Sharp, A > 0 | instant | 8 stages of `1.023293·AD/8` | ratio > 1: boost |
| Sharp, A < 0 | 1 stage, `2.69153·AD` | instant | ratio < 1: cut |
| Medium, A > 0 | instant | 1 stage, `1.023293·AD` | boost |
| Medium, A < 0 | 8 stages of `2.88403·AD/8` | instant | cut |
| Round, A > 0 | 8 stages of `0.398107·AD/8` | 1 stage, `2.511886·AD` | boost |
| Round, A < 0 | 4 stages of `10·AD/4` | 1 stage, `0.1·AD` | cut |

The magnitude of A changes only the gain limits, not the time constants. For sustain, lane 1 falls over `SD·rS` and lane 3 over `SD/rS` (each split into `susOrd` stages): S > 0 makes the numerator fall more slowly, so the ratio rises above 1 in the tail (boost); S < 0 the reverse (cut). With S = 0 lanes 1 and 3 are identical, so `ratS = 1` exactly.

**Active stages.** `active` = 1 + the highest stage index with any non-zero coefficient in any lane. Stages beyond it are skipped (they would pass through). When `active` grows, the new stages' states are copied from the old last active stage, which equals running all 8 (envelope state is preserved across setting changes).

**Guard mapping.** `ceilG = dbToGain(ceiling)`. `thr = (guard == Limit) ? ceilG : 1e6`; `lrel = (guard == Limit) ? msToCoef(50 ms) : 0`; `ceil = (guard == Off) ? 1e6 : ceilG`. These are not smoothed: a Ceiling change applies at the next block.

**Detector filters.** HPF on when `!hpfOff(detHpf)`, LPF on when `!lpfOff(detLpf)`. A filter's state is reset when it switches from off to on. Coefficients: the SDK's `BiquadCoeffs::highpass/lowpass(fs, clamp(hz, 10, 0.45·fs), 0.70710678f)` (SDK `framework/dsp/biquad.h`, outside this repository): RBJ cookbook in float, `w = 2·3.14159265358979f·hz/(float)fs`, `c = cos w`, `alpha = sin w / (2Q)` (the SDK also clamps hz to [1, 0.49·fs] and Q ≥ 0.025), `a0 = 1 + alpha`, HPF `b = ((1+c)/2, −(1+c), (1+c)/2)/a0`, LPF `b = ((1−c)/2, 1−c, (1−c)/2)/a0`, `a1 = −2c/a0`, `a2 = (1 − alpha)/a0`. Run as transposed direct form II in float: `y = b0·x + z1; z1 = b1·x − a1·y + z2; z2 = b2·x − a2·y`. They filter the detector only.

**Smoothed targets** (array of 11, [transient_shaper.h:383](../../AuxioxModules/dsp/transient_shaper.h#L383)): `o = {oA, oS, oA, oS}`, `lo = {loA, 0}`, `hi = {hiA, 1e5}`, `out = dbToGain(output)`, `mix = mix/100`, `exp = ratioExp`. Initial values (before any setting) are the defaults `{1e−3, 1e−4, 1e−3, 1e−4, 1, 0, 1, 1e5, 1, 1, 1}`.

### Smoothing

While smoothing is active, every sample: `cur[j] = tgt[j] + (cur[j] − tgt[j])·cs` with `cs = msToCoef(50 ms, fs)` (a one-pole, 50 ms time constant, double). At the start of each `process()` call, each value within an absolute tolerance of its target (1e−3 for `out` and `mix`, 1e−4 for the others) snaps to the target; smoothing stops when all have arrived. Time constants, orders, detector filters and the guard are not smoothed.

### Per-sample processing

```
det = stereo ? 0.5f·(xL + xR) : xL                       // float
if HPF on: det = hpf(det);  if LPF on: det = lpf(det)    // float biquads
e = |det| + 1e-30                                        // double
v0 = v1 = v2 = v3 = e
for s in 0 .. active-1:                                  // double
    for each lane L:
        c = (S[s][L] < vL) ? att[s][L] : rel[s][L]
        vL = S[s][L] = vL + (S[s][L] − vL)·c
ratA = (v0 + o0) / (v2 + o2)
ratS = (v1 + o1) / (v3 + o3)
if ex != 1: ratA = fastExp2(ex·fastLog2(ratA)); ratS = fastExp2(ex·fastLog2(ratS))
gA = clamp(ratA, lo0, hi0);  gS = clamp(ratS, lo1, hi1)
g      = (float)(gA·gS)
shaped = (float)(1 + mix·(g − 1))
gm     = (float)(out·shaped)
pk = max(|xL|, |xR|)·gm                                  // float
lt = thr / max(thr, pk)
lg = lt + lrel·(Lg − lt)
Lg = min(lt, lg)                                         // instant attack, 50 ms release (Limit only)
yL = clamp(xL·gm·Lg, −ceil, ceil);  yR likewise          // float, evaluated left to right
if Det Listen: yL = yR = det
```

The stage update is `d = S − v; c = d < 0 ? att : rel; S = v + d·c`; the code compares `S < v`, which picks the same coefficient wherever the result can differ ([transient_shaper.h:214](../../AuxioxModules/dsp/transient_shaper.h#L214)).

The guard limiter has no look-ahead: at a peak sample the gain is exactly `thr/pk`, so the output equals the threshold; the clamp at `ceil` (= `thr` in Limit mode) only catches a 1-ulp float overshoot. In Clip mode `Lg` stays 1 and the clamp is a hard clip at the ceiling. In Off mode both are at 1e6.

In Det Listen the output is the filtered detector (the mono sum times 0.5 in stereo), on both channels, unaffected by Shaper Trim and the guard.

**Ratio exponent** (only when the smoothed exponent is not exactly 1). `fastLog2` ([transient_shaper.h:110](../../AuxioxModules/dsp/transient_shaper.h#L110)): split the double into exponent `e` and mantissa `m ∈ [1, 2)`; if `m > 1.4142135623730951` then `m *= 0.5, e += 1`; `t = (m − 1)/(m + 1)`, `t2 = t²`; result `e + t·(2.8853900817779268 + t2·(0.9617966939259756 + t2·(0.5770780163555854 + t2·(0.4121985831111324 + t2·0.3205988979753252))))` (error < 1e−7). `fastExp2` ([transient_shaper.h:125](../../AuxioxModules/dsp/transient_shaper.h#L125)): clamp `p` to ±60, `ip = (int)(p + 60.5) − 60`, `y = (p − ip)·0.6931471805599453`, `r = 1 + y(1 + y(1/2 + y(1/6 + y(1/24 + y(1/120 + y(1/720 + y/5040))))))`, result `r·2^ip` built from the exponent bits (relative error < 1e−8). An exponent of 0 makes both ratios 1 (no shaping); values above 1 exaggerate the shaping.

### Meter outputs

`blockGainMax()` / `blockGainMin()`: the largest and smallest `shaped` value over the last `process()` call (before Shaper Trim and the guard), reset to 1 at the start of every call. Azoth turns them into its Gain Meter.

### Precision summary

Envelope states, coefficients, offsets, limits, ratios and smoothed values: double. Detector signal, detector filters, audio, `g`, `shaped`, `gm`, `Lg`, `thr`, `lrel`, `ceil`: float.

## Sample rate, block size, latency

- Latency: 0 samples.
- Every time constant is converted with the running sample rate (`prepare(fs)`, default 44100 if `fs ≤ 0`). Detector filter cutoffs are clamped to 0.45·fs.
- Block size: any. A `process()` call is one processing block: smoothers snap and the gain extremes reset at its start. In Azoth a call is one internal chunk of at most 512 samples.
- Mono: `right == nullptr` uses `k = 1` (the detector is the left channel).

## State and reset

- State: `S[8][4]` envelope states (double), `Lg` (float), the two detector biquads' `z1, z2` (float), the 11 smoothed values.
- `reset()`: zeroes the envelopes and filter states, sets `Lg = 1`, and snaps every smoothed value to its target.
- `setSettings()`: recomputes coefficients and targets and starts smoothing; envelope state is kept (new active stages copy the last active stage's state). A detector filter's state is reset only when it switches on.
- NaN / Inf recovery: at the start of each call, if the last active stage's four states or `Lg` are not finite, the state is cleared (smoothers are not snapped).
- Azoth calls `reset()` after `prepare()` and after every program or state load.

## Design notes

- Besides the attack and sustain sections, the shaper has detector filters (Det HPF, Det LPF) and a ratio exponent (Ratio Exp).
- The cascade compares `S < v` instead of `d < 0` (equivalent, see above).
- Guard = Limit also clamps at the threshold, to catch a 1-ulp float overshoot of the limiter.
- In Azoth, the module's own Mix is fixed at 100 % (Azoth's whole-chain Mix replaces it) and its Output is exposed as "Shaper Trim".

## Porting notes

- Keep the envelope cascade in double and the detector and audio in float, as listed above; the coefficient selection (`S < v`) and the per-stage update order (lane by lane inside each stage, stage 0 first) define the sound.
- Port `fastLog2`/`fastExp2` as written if you need bit-exact output when Ratio Exp ≠ 1; `std::pow` differs by up to about 1e−7 relative.
- The detector filters are the SDK's float RBJ biquads with the float π constant `3.14159265358979f`; use the same coefficient arithmetic in float for bit-exactness.
- Attack's magnitude only changes the clamp; Sustain's magnitude changes the time-constant ratio. Do not "simplify" either into a gain scale.
- Ceiling, guard mode, durations and shapes switch at block boundaries without smoothing (only offsets, limits, trim, mix and the exponent are smoothed). Reproduce that, including the snap tolerances, for null tests.
- Azoth runs the module also while SHAPER is off, so its envelopes are warm when it is switched on; a port that skips processing while off will differ after switching on until its envelopes have caught up (up to the attack and sustain durations).
- A signal in one channel only triggers like a signal 6 dB lower (detector `0.5·(L + R)`).

## Tests

- No module test for the shaper exists in this repository (`AuxioxModules/tests/` has none).
- [Azoth's acceptance test](../../Azoth/tests/acceptance_test.cpp) runs the module by hand with Azoth's plain values and checks that Azoth's Mix 100 % output equals SHAPER → HARMONICS → OUTS bit-exactly, and that LISTEN plays the detector at Mix 0 %.
- The module was verified in Punchline's acceptance test (transparency at A = S = 0, attack boost reaching +24 dB at A = +100 and never exceeding `hiA`, attack cut reaching −24 dB and never above +6.02 dB, sustain cut, Guard ceiling and 50 ms release, the −6 dB stereo detector, NaN recovery, fast power vs `std::pow`). Punchline was retired on 2026-11-29 and its test is not in this repository.
- Measured for this document (scratch harness, 44.1 kHz): Azoth's Init program, with the SHAPER on at A = 0 and S = 0, outputs the input delayed by 95 samples bit-exactly, so the module is transparent at its defaults.

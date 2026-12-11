# OUTS (output colour)

Source: [AuxioxModules/dsp/output_colour.h](../../AuxioxModules/dsp/output_colour.h) · binding: none (no `params/` header; the parameters are declared in [Azoth.cpp](../../Azoth/src/Azoth.cpp#L207), #36–#38) · used by: [Azoth](../plugins/azoth.md)

## What it does

A linear "output colour" stage that reproduces the measured magnitude response of an Akai MPC2000 main output or an MPC3000 output: per channel a 63-tap linear-phase FIR designed from a target curve, a chain of RBJ peaking bells, a 7.3 Hz first-order high-pass (MPC2000 only), a fixed makeup gain and a soft ceiling that never exceeds 0 dBFS. Off, it is a plain 31-sample delay, so its latency is constant. Every change of model, Air or on/off crossfades the old and the new stage linearly over 30 ms.

## Signal flow

```mermaid
flowchart LR
    IN(["in L/R"]) --> H["history buffer<br/>64 samples per channel"]
    H --> A["stage A (current)"]
    H --> B["stage B (next, during a fade)"]
    subgraph ST ["one stage, per channel"]
        F["FIR 63 taps<br/>linear phase"] --> BL["peaking bells<br/>5 or 7"] --> HP["HPF 7.3 Hz<br/>MPC2000 only"] --> MK["× makeup"] --> SC["soft ceiling<br/>knee −1 dBFS"]
    end
    A --> X["linear crossfade<br/>30 ms"]
    B --> X
    X --> O(["out L/R"])
```

Per channel, in this order ([output_colour.h:321](../../AuxioxModules/dsp/output_colour.h#L321)):

1. **MPC2000**: FIR (left and right FIRs differ above 1 kHz) → 5 peaking bells → 1st-order high-pass 7.3 Hz → makeup −1.2 dB → soft ceiling.
2. **MPC3000**: FIR (same for both channels) → 7 peaking bells → makeup +0.2 dB → soft ceiling.
3. **Off**: the input delayed by 31 samples (the FIR's centre tap position).

## Settings and parameters

The module takes `setTarget(bool on, int model, float airPercent)` ([output_colour.h:189](../../AuxioxModules/dsp/output_colour.h#L189)); Azoth calls it with its parameters on every settings change.

| Argument | Azoth parameter (index, id, name) | Range and host mapping | Use |
|---|---|---|---|
| `on` | 36 `outs_on` Outs | bool (default Off) | Off → configuration "off" (delay only) |
| `model` | 37 `outs_model` Outs Model | choice: 0 MPC2000 (`kMpc2000`), 1 MPC3000 (`kMpc3000`); default MPC2000 | |
| `airPercent` | 38 `outs_air` Outs Air | 0 … 100 %, linear `p = 100n`; default 50 % | MPC2000 only |

Internally a `Config { model, air }`: `model = on ? (model == kMpc3000 ? 2 : 1) : 0`; `air = clamp(lround(airPercent / 5.0f), 0, 20)` (21 steps of 5 %; float division, round half away from zero); `air = 0` unless the model is 1 (MPC2000). Air 50 % (step 10, weight 0.5) is the default and the nominal setting.

## Algorithm, stage by stage

### Constants

| Name | Value |
|---|---|
| `kTaps` | 63 |
| `kHalf` (M) | 31 (also the latency in samples) |
| `kBins` (K) | 1024 design bins |
| `kAirSteps` | 21 (Air 0, 5, …, 100 %) |
| `kMaxBells` | 7 |
| `kFadeMs` | 30.0 ms |
| `kCeilKnee` | 0.8912509 (−1 dBFS) |
| `kHp2000Hz` | 7.3 Hz |
| `kMakeup2000Db`, `kMakeup3000Db` | −1.2 dB, +0.2 dB |

### Target curves

(Hz, dB) tables, linearly interpolated in Hz; below the first point the first value, beyond the last point the last value ([output_colour.h:46](../../AuxioxModules/dsp/output_colour.h#L46)):

- `CURVE` (MPC2000 base): 0 0 · 100 −0.02 · 1000 0 · 1600 −0.02 · 2000 −0.04 · 2500 −0.07 · 3150 −0.11 · 4000 −0.18 · 5000 −0.28 · 6300 −0.43 · 8000 −0.62 · 10000 −0.84 · 12500 −1.04 · 14000 −1.11 · 16000 −1.20 · 18000 −1.47 · 19000 −1.71 · 20000 −1.12 · 21000 −0.38 · 21500 +0.12 · 22050 +0.12 · 96000 +0.12
- `AIR` (MPC2000 top-end correction): 0 0 · 3000 0 · 3200 0.2 · 4000 1.1 · 5000 2.5 · 6300 3.2 · 8000 3.8 · 10000 3.7 · 12500 4.4 · 14000 5.0 · 16000 5.5 · 18000 5.5 · 19000 4.8 · 20000 3.4 · 22050 0 · 96000 0
- `TILT` (MPC2000 top-end trim): 0 0 · 5000 0 · 6300 0 · 8000 −0.5 · 10000 −0.4 · 12500 −0.8 · 16000 −1.1 · 18000 −1.2 · 20000 −1.0 · 22050 0 · 96000 0
- `CURVE3K` (MPC3000): 0 0 · 3000 −0.06 · 5150 −0.3 · 7150 −0.66 · 9000 −1.07 · 11250 −1.72 · 13250 −2.45 · 15000 −3.28 · 16500 −4.38 · 17500 −5.33 · 18500 −7.1 · 19500 −10.67 · 20500 −16.8 · 21500 −20.5 · 22050 −21.5 · 96000 −21.5

With `w = air/20` (0 … 1):

```
MPC2000 right(f) = CURVE(f) + w·AIR(f) + TILT(f)
MPC2000 left(f)  = CURVE(f)·(1 − 0.13·clamp((f − 1000)/4000, 0, 1)) + w·AIR(f) + TILT(f)
MPC3000 (both)   = CURVE3K(f)
```

### FIR design (in `prepare`, for the running sample rate)

([output_colour.h:110](../../AuxioxModules/dsp/output_colour.h#L110)) In double, for every Air step (21 × left and right) and once for the MPC3000:

```
f_k  = (k + 0.5)/(2K) · fs,                k = 0 … K−1
H[k] = 10^(dB(f_k)/20)
h[n] = (1/K)·Σ_k H[k]·cos(π(k + 0.5)·n/K) · (0.5 + 0.5·cos(π·n/(M + 1))),   n = 0 … M
taps[M + n] = taps[M − n] = (float)h[n]
```

The taps are stored as float. At 44.1 kHz they match their expected values to float precision (measured centre taps 1.053945780 left, 1.042699575 right, 0.733722329 MPC3000; expected: 1.053945834, 1.042699536, 0.733722340). `prepare()` allocates temporary tables, so it is not real-time.

### FIR at run time

([output_colour.h:292](../../AuxioxModules/dsp/output_colour.h#L292)) A 128-float history per channel holds each input twice: `pos = (pos + 1) & 63; hist[pos] = hist[pos + 64] = x`, and `p = &hist[pos + 64]` so `p[−i] = x[n − i]` for `i = 0 … 63`. The symmetric FIR folds the pairs and sums in four float accumulators:

```
a0 = h[31]·p[−31];  a1 = a2 = a3 = 0
for i = 0, 4, …, 24:   a0 += h[i]  ·(p[−i]   + p[−62 + i])
                       a1 += h[i+1]·(p[−i−1] + p[−61 + i])
                       a2 += h[i+2]·(p[−i−2] + p[−60 + i])
                       a3 += h[i+3]·(p[−i−3] + p[−59 + i])
for i = 28, 29, 30:    a0 += h[i]·(p[−i] + p[−62 + i])
y = (double)((a0 + a1) + (a2 + a3))
```

The output is `Σ h[i]·x[n − i]`, i = 0 … 62, a linear-phase filter delayed by 31 samples.

### Peaking bells

RBJ peaking EQ in double ([output_colour.h:82](../../AuxioxModules/dsp/output_colour.h#L82)): `A = 10^(dB/40)`, `w = 2π·f/fs`, `alpha = sin w/(2Q)`, `a0 = 1 + alpha/A`; `b0 = (1 + alpha·A)/a0`, `b1 = −2cos w/a0`, `b2 = (1 − alpha·A)/a0`, `a1 = −2cos w/a0`, `a2 = (1 − alpha/A)/a0`. Each bell is its own section, run in series in transposed direct form II, double: `y = b0·x + z0; z0 = b1·x − a1·y + z1; z1 = b2·x − a2·y`.

| MPC2000 bells (f Hz, dB, Q) | MPC3000 bells (f Hz, dB, Q) |
|---|---|
| 56, +1.40, 2.15 | 145, +2.03, 2.37 |
| 111, +1.80, 1.80 | 204, −1.39, 1.91 |
| 212, +2.20, 4.00 | 508, +1.46, 4.12 |
| 645, +1.29, 1.18 | 863, +1.87, 1.36 |
| 1959, +1.69, 0.664 | 3336, +0.36, 0.96 |
| | 6238, +1.18, 2.29 |
| | 7918, +1.68, 4.44 |

### High-pass (MPC2000)

Bilinear first order: `k = tan(π·7.3/fs)`, `g = 1/(1 + k)`, `a1 = (k − 1)/(k + 1)`; per channel, double: `y = g·x + z; z = −g·x − a1·y`.

### Makeup and soft ceiling

`y = softCeiling(x·makeup)` with makeup `10^(−1.2/20)` (MPC2000) or `10^(0.2/20)` (MPC3000), and ([output_colour.h:94](../../AuxioxModules/dsp/output_colour.h#L94)):

```
softCeiling(x) = x                                            if |x| ≤ 0.8912509
               = sign(x)·(0.8912509 + 0.1087491·tanh((|x| − 0.8912509)/0.1087491))   otherwise
```

Linear up to −1 dBFS, never above 0 dBFS. `std::tanh` runs per sample only above the knee.

### Switching (crossfade)

([output_colour.h:202](../../AuxioxModules/dsp/output_colour.h#L202)) Two stage slots, `cur` and the other. At the start of each `process()` call, if no fade is running and the current stage's configuration differs from the target, the other slot is configured for the target (its bell and high-pass states start at zero; it shares the FIR history) and a fade starts. During the fade both stages run on every sample and `y = yOld + (yNew − yOld)·t` with `t = (fadePos + 1)/fadeLen`, `fadeLen = lround(0.030·fs)` (1323 at 44.1 kHz); after the last sample (`t = 1`) the new stage becomes current. A target change during a fade waits until that fade has finished and starts at the next `process()` call. Output is rounded to float.

## Sample rate, block size, latency

- Latency: 31 samples at every sample rate and setting, also off (0.70 ms at 44.1 kHz, 0.32 ms at 96 kHz).
- The FIRs, bells and high-pass are designed for the running rate in `prepare()`. The target tables extend to 96 kHz holding their last values, so above 22.05 kHz the MPC2000 curve is +0.12 dB (Air and Tilt 0) and the MPC3000 curve −21.5 dB.
- The 30 ms fade length follows the sample rate. Block size: any; fades start only at a `process()` call boundary.

## State and reset

- State: the 64-sample input history per channel (float, mirrored to 128), each stage's bell and high-pass states (double), the fade position.
- `prepare(fs)`: designs everything, re-configures the current stage with the new coefficients (its filter states are cleared) and cancels a fade.
- `reset()`: clears the history, configures the current stage directly for the target (no fade), cancels a fade.
- NaN / Inf recovery: after each block, if any bell or high-pass state of either stage is not finite, `reset()` runs.
- In Azoth, `reset()` runs after `prepare()` and after program or state loads, so a loaded setting applies at once without a fade.

## Design notes

- Air is quantised to 21 steps of 5 % (weight 0, 0.05, …, 1), one FIR design each; 50 % = weight 0.5.
- Off is a 31-sample delay, so switching never shifts timing.
- Switching runs the old and the new stage in parallel and crossfades linearly over 30 ms. The incoming stage's bells and high-pass start from zero state at the start of the fade.
- The module models the linear output tone only. Playback habits, a voice filter and 12-bit colour are not part of it: they belong in a sampler, not an insert effect.
- Stereo imaging and phase are not modelled; the FIR is linear phase.
- At 44.1 kHz the whole linear stage matches its target response within 0.005 dB for MPC2000 left, right and MPC3000 (measured, see [Tests](#tests)).

## Porting notes

- Use the design formula above with float-stored taps, designed for each sample rate.
- For bit-exact output, keep the folded-pair FIR with four float accumulators summed as `(a0 + a1) + (a2 + a3)`, and the bells and high-pass in double. Fused multiply-add contraction changes the low bits.
- Keep the soft ceiling after the makeup; it guarantees the output never exceeds ±1.0.
- Air is quantised to 21 designs; a port with a continuous Air would not null against the MPC build.
- The off state is a delay, not a bypass: report the 31 samples always.

## Tests

- No module test for OUTS exists in this repository (`AuxioxModules/tests/` has none).
- [Azoth's acceptance test](../../Azoth/tests/acceptance_test.cpp) checks that all modules off give an exact delay by the reported latency and that Azoth's chain output equals SHAPER → HARMONICS → OUTS run by hand, bit-exact.
- The module was verified in Punchline's acceptance test (the 44.1 kHz FIR taps, the filter coefficients, the response within ±0.1 dB of its targets, the soft ceiling, click-free switching). Punchline was retired on 2026-11-29 and its test is not in this repository.
- Measured for this document (scratch harness, 44.1 kHz, Air 50 %, an impulse of 0.5 × 2 through the module, magnitude at the 19 check frequencies, 8 of them shown):

  | Hz | 2000 L | 2000 R | 3000 |
  |---|---|---|---|
  | 20 | −1.68 | −1.68 | +0.20 |
  | 56 | +0.36 | +0.36 | +0.24 |
  | 212 | +1.42 | +1.42 | −0.62 |
  | 1000 | +0.28 | +0.28 | +1.86 |
  | 5000 | +0.25 | +0.21 | +0.73 |
  | 10000 | −0.38 | −0.49 | −0.80 |
  | 16000 | −0.61 | −0.77 | −3.79 |
  | 20000 | −1.39 | −1.53 | −13.13 |

  All 19 agree with their target values within 0.005 dB. `softCeiling(0.5) = 0.5`; `softCeiling(2.0)` rounds to 1.000000000 at 9 decimals.

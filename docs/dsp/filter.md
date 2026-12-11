# FILTER (one-knob resonant filter)

Source: [AuxioxModules/dsp/filter.h](../../AuxioxModules/dsp/filter.h) · binding: [params/filter_params.h](../../AuxioxModules/params/filter_params.h) · used by: Adept

Binding helpers (`FieldMap`, `FieldReader`, `text::`): [module-bindings.md](module-bindings.md).

## What it does

One knob (0–10) sets the cutoff of a resonant second-order low-pass (15.6 Hz to 10 kHz), which then morphs into a high shelf that is flat at 20 kHz and above; knob 10 is "Open". A four-way RESONANCE choice scales the resonance peak. A saturator sits inside the filter's recursion, and an asymmetric, mostly even-order colour stage plus a soft output saturator follow it; the colour is strongest at low knob settings and about −100 dB at Open. Zero latency; both channels are processed independently with shared coefficients.

## Signal flow

```mermaid
flowchart LR
  X([x per channel]) --> G1["× kInGain<br/>−12 dB"]
  G1 --> BQ["2nd-order LP/shelf morph<br/>DF-I, bilinear, no prewarp<br/>sat5 T=1 inside the recursion"]
  BQ --> W["weighting:<br/>sub shelf 125 Hz → low shelf 250 Hz → HF shelf 8877.9 Hz"]
  BQ --> COL["y2 = y − N·w·F(w)"]
  W --> COL
  COL --> S2["sat5 T=0.2512"]
  S2 --> G2["× kOutMakeup<br/>+12 dB"]
  G2 --> PW["power crossfade<br/>30 ms linear"]
  X --> PW
  PW --> Y([out])
```

1. Input gain: `v = x · kInGain` (−12 dB).
2. Biquad (DF-I) on `v` with smoothed coefficients; its output is saturated by `sat5(·, T = 1)` **before** it is stored as the recursion's `y1` ([filter.h:168-171](../../AuxioxModules/dsp/filter.h#L168)).
3. Weighting network on the saturated biquad output `y`: three first-order shelves in series give `w`.
4. Colour: `y2 = y − N · w · F(w)`.
5. Output saturator `sat5(y2, T = 0.25118864315095801)`, then `× 3.98107170553497250` (+12 dB).
6. Module power crossfade against the unprocessed input.

## Settings and parameters

`FilterSettings` ([filter.h:28-33](../../AuxioxModules/dsp/filter.h#L28)):

| Field | Type | Range | Default | Unit | Meaning |
|---|---|---|---|---|---|
| `knob` | float | 0..10 (clamped in `mapKnob`) | 10 | knob position | Cutoff, shape, resonance scaling and colour level, all from one value. 10 = Open. |
| `resMode` | int | 0..3 (clamped) | 1 | choice | Resonance peak: 0 dB, 6 dB, 12 dB, 24 dB (`kModeDb`), scaled by the knob (see below). The header comment names them None / Moderate / High / Extreme; the binding's choice labels are None / Medium / High / Max. |
| `enabled` | bool | | false | | Module power. |

Binding fields ([filter_params.h:23-37](../../AuxioxModules/params/filter_params.h#L23)). `n` is the normalised 0–1 host value; the SDK maps it with `Param::toPlain` (float arithmetic):

| Field | id | Display name | Kind | Plain range | Default | normalised → plain | Value text |
|---|---|---|---|---|---|---|---|
| `kKnob` | `flt_knob` | Filter | float | 0..10 | 10 | `10 n` (linear) | "Open" when plain ≥ 9.995; else the cutoff `15.625·(21357.44/15.625)^(plain/10)` as "%.0f Hz" (< 999.5), "%.2f kHz" (< 9995), "%.1f kHz" |
| `kResMode` | `flt_res` | Resonance | choice | None, Medium, High, Max | Medium (1) | `round(3 n)` | choice label |
| `kOn` | `filter_on` | Filter On | bool | Off/On | Off | `n ≥ 0.5` | On/Off |
| `kHz` | `flt_hz` | Filter Hz | display (read-only, not automatable) | 15..21400 | 21357.44 | `15 + 21385 n` | as `kKnob`'s Hz text |

`settings()` reads `kKnob` (float), `kResMode` (`lround`) and `kOn` (`≥ 0.5`) only; `kHz` is written by the plugin with `OneKnobFilter::cutoffHz()` (the target cutoff, not the smoothed one) ([filter.h:144](../../AuxioxModules/dsp/filter.h#L144)).

## Algorithm, stage by stage

All arithmetic is `double`; input and output samples are `float`.

### Constants ([filter.h:37-44](../../AuxioxModules/dsp/filter.h#L37))

| Name | Value |
|---|---|
| `kInGain` | 0.25118864315095801 (−12 dB) |
| `kFiltT` | 1.0 (saturator threshold inside the biquad) |
| `kOutT` | 0.25118864315095801 (output saturator threshold) |
| `kOutMakeup` | 3.98107170553497250 (+12 dB) |
| `kK` | 0.0031622776601683794 (−50 dB) |
| `kC` | `kK / (kK + 1)` |
| `kModeDb` | { 0, 6, 12, 24 } dB |
| `db(x)` | `10^(x/20)` |

### Control mapping `mapKnob(k, mode, fs)` ([filter.h:59-82](../../AuxioxModules/dsp/filter.h#L59))

`k` clamped to 0..10, `mode` to 0..3.

```
B     = (21357.44 / 15.625)^0.1                    = 2.0586044957770384
f     = 15.625 · B^k                               Hz, 15.625 .. 21357.44
u     = clamp(log2(20000 / f), 0, 1)               1 for f <= 10 kHz, 0 for f >= 20 kHz
g     = (u >= 1) ? 0 : db(-140 · u)                shelf gain (0 = pure low-pass)
scale = clamp(1 - 0.13 · sqrt(max(0, (f - 20) / 2980)), 0.75, 1)
Q     = db(u · scale · kModeDb[mode])              pole Q (1 at u = 0, i.e. Open)
L     = ln(f / 20) / ln(150)
E     = clamp(0.75 · L - 0.5, -0.5, 0.5)
A     = 1 - |E|
taper = 20 · log10(1 / (1 + 1.29708e-13 · k^17.88703))   dB
level = clamp(16.5 · L - 20, -20, 0)                      dB
NdB   = taper + level                              colour amount, dB
W     = 2π · min(f / fs, 0.49999999)               analog prototype frequency, rad/sample
```

Values at 44.1 kHz (computed with the code's `mapKnob`; `Q` columns are None / Medium / High / Max):

| knob | f (Hz) | u | g (dB) | Q None | Q Med | Q High | Q Max | E | NdB |
|---|---|---|---|---|---|---|---|---|---|
| 0 | 15.62 | 1 | −∞ | 1 | 1.9953 | 3.9811 | 15.849 | −0.5 | −20.00 |
| 2 | 66.22 | 1 | −∞ | 1 | 1.9731 | 3.8930 | 15.156 | −0.3208 | −16.06 |
| 4 | 280.62 | 1 | −∞ | 1 | 1.9430 | 3.7751 | 14.252 | −0.1047 | −11.37 |
| 5 | 577.68 | 1 | −∞ | 1 | 1.9192 | 3.6835 | 13.568 | 0.0034 | −11.92 |
| 6.5 | 1706.26 | 1 | −∞ | 1 | 1.8649 | 3.4780 | 12.096 | 0.1655 | −38.62 |
| 8 | 5039.68 | 1 | −∞ | 1 | 1.7758 | 3.1533 | 9.9434 | 0.3276 | −67.13 |
| 9 | 10374.72 | 0.9469 | −132.6 | 1 | 1.6415 | 2.6945 | 7.2603 | 0.4357 | −83.63 |
| 9.5 | 14885.48 | 0.4261 | −59.7 | 1 | 1.2470 | 1.5550 | 2.4182 | 0.4898 | −92.03 |
| 10 | 21357.44 | 0 | 0 | 1 | 1 | 1 | 1 | 0.5 | −100.00 |

Note that "None" is Q = 1 (not 0.707), and every mode gives Q = 1 at Open, so RESONANCE has no effect there.

### Smoothing ([filter.h:105-106](../../AuxioxModules/dsp/filter.h#L105), [filter.h:155-161](../../AuxioxModules/dsp/filter.h#L155), [filter.h:191-198](../../AuxioxModules/dsp/filter.h#L191))

Seven one-pole smoothers, ticked **per sample** while not settled: `W`, `Q`, `g`, `√g` (its own smoother with target `sqrt(g)`, not the square root of the smoothed `g`), `E`, `A`, `N` (target `db(NdB)`, linear).

```
p = exp(-1 / (0.010 · fs))         10 ms
s = t + p · (s - t)                each sample, before the sample is filtered
settled when |s - t| <= 1e-9 · (1 + |t|) for all seven; then every s = t exactly
```

While any smoother moves, the biquad coefficients are recomputed every sample from the smoothed values (after the tick). `setSettings()` always calls `updateTargets()`, which marks the smoothers unsettled.

### Biquad ([filter.h:200-209](../../AuxioxModules/dsp/filter.h#L200), [filter.h:166-171](../../AuxioxModules/dsp/filter.h#L166))

With `R = Q`, `W2 = W²`:

```
ia0 = 1 / (4R + 2W + R·W2)
b0  = (4gR + 2·√g·W + R·W2) · ia0
b1  = (2R·W2 - 8gR)         · ia0
b2  = (4gR - 2·√g·W + R·W2) · ia0
a1  = (2R·W2 - 8R)          · ia0
a2  = (4R - 2W + R·W2)      · ia0
```

This is the bilinear transform `s = 2(1 − z⁻¹)/(1 + z⁻¹)` (sample period 1, **no prewarp**) of

```
H(s) = (g·s² + √g·(W/Q)·s + W²) / (s² + (W/Q)·s + W²)
```

`g = 0` is a resonant low-pass, `g = 1` is flat; in between it is a high shelf whose top gain is `g`. Because there is no prewarp, the digital resonance sits at `fs/π · atan(π f / fs)`: 998 Hz for f = 1 kHz, 8689 Hz for f = 10 kHz at 44.1 kHz.

Per channel, direct form I with the saturator in the loop:

```
v  = x · kInGain
y  = b0·v + b1·x1 + b2·x2 - a1·y1 - a2·y2
x2 = x1;  x1 = v
y  = sat5(y, kFiltT)
y2 = y1;  y1 = y          (the saturated value is the stored output)
```

### Saturator `sat5` ([filter.h:49-55](../../AuxioxModules/dsp/filter.h#L49))

```
sat5(v, T) = v · (1 + |v/T|^5)^(-1/5)
```

Implementation: `u = |v/T|^5` (as `r2·r2·r`); if `u < 0.01`, `v · (1 + u·(−0.2 + u·(0.12 − 0.088u)))` (4-term binomial series, error below 1e-9), else `v · pow(1 + u, −0.2)`.

### Weighting shelves ([filter.h:84-100](../../AuxioxModules/dsp/filter.h#L84), [filter.h:121-125](../../AuxioxModules/dsp/filter.h#L121))

Each shelf is a first-order all-pass `AP(z) = (a + z⁻¹)/(1 + a z⁻¹)` blended with its input:

```
w_c = 2π · min(fc / fs, 0.49999999);  a = (cos w_c == 0) ? 0 : (sin w_c - 1) / cos w_c
cS  = (gDC + gNy) / 2;  cD = (gDC - gNy) / 2
per sample:  u = v - a·st;  ap = st + a·u;  st = u;  out = cS·v + cD·ap
```

DC gain is `gDC`, Nyquist gain `gNy`. Designed in `prepare()` from `gh = db(−20)`, `gs = db(22.3)`, `gl = db(0)`, `gH = db(7.1)`, `ms = max(gs, 1)`, `ml = max(gl, 1)`:

| Shelf | fc | gDC | gNy |
|---|---|---|---|
| `sub_` | 125 Hz | `gs/ms` = 1 | `1/ms` = 0.0767361 (−22.3 dB) |
| `low_` | 250 Hz | `gl/ml` = 1 | `1/ml` = 1 (identity: `cD = 0`) |
| `hf_` | 8877.9 Hz | `gh·ml·ms` = 1.3031668 (+2.3 dB) | `gh·ml·ms·gH` = 2.9512092 (+9.4 dB) |

`w = hf(low(sub(y)))`, each with its own per-channel state `st[0..2]`.

### Colour ([filter.h:173-176](../../AuxioxModules/dsp/filter.h#L173))

```
F  = A·kK / (kK + |w| + w)  +  E·kK / (kK + |w| - w)  -  kC
y2 = y - N · w · F
```

with the smoothed `A`, `E`, `N` (linear). For `w ≫ kK`, `F ≈ E − kC` on positive `w` and `F ≈ A − kC` on negative `w`, so the two half-waves get different gains: an asymmetric, mostly even-order term. `N` follows `NdB`: −20 dB at knob 0, about −11 dB around knob 4–5, −100 dB at Open.

### Output ([filter.h:177](../../AuxioxModules/dsp/filter.h#L177))

`out = sat5(y2, kOutT) · kOutMakeup`. The output saturator's knee is at 0 dBFS after the +12 dB makeup. Ignoring the (−100 dB) colour, a sample at Open passes with an instantaneous gain of −1.20 dB at 0 dBFS, −0.054 dB at −6 dBFS and −0.0017 dB at −12 dBFS, so the module **on at Open is close to, but not, transparent**.

### Power ([filter.h:148-183](../../AuxioxModules/dsp/filter.h#L148))

```
powerStep = 1 / (0.030 · fs)                         linear 30 ms ramp
target    = enabled ? 1 : 0
if power == 0 and target == 0: return (block untouched)
per sample, per channel: out_c = (power >= 1 and target == 1) ? out : in + (out - in) · power
then (after both channels) power steps towards target by powerStep
```

The mix uses the power value **before** this sample's step.

## Sample rate, block size, latency

- Depends on `fs`: `W`, the shelf coefficients, the 10 ms smoother and the 30 ms power ramp. No 44.1 kHz assumption; `prepare()` falls back to 44100 if given ≤ 0.
- Latency: 0 samples.
- Processing is per sample and keeps no block-level state, so output does not depend on the block size for a given sequence of `setSettings()` calls (in Adept those happen at host-block starts).

## State and reset

- Per channel: `x1, x2, y1, y2`, shelf states `st[3]`. Shared: seven smoothers, the coefficients, `power_`.
- `prepare(fs)`: smoother coefficient, power step, shelf designs, targets, then `clearState()` (zero channel state, smoothers snapped to targets, coefficients recomputed). `power_` is not set here.
- `reset()`: `clearState()` and `power_ = enabled ? 1 : 0`.
- `setSettings()`: new targets (smoothers glide); if the module is switched on while `power_ <= 0`, `clearState()` first, so it starts clean and snapped.
- No NaN guard in this module.

## Design notes

The header lists two speed-ups ([filter.h:17-19](../../AuxioxModules/dsp/filter.h#L17)): coefficients are recomputed only while a smoother moves (smoothers snap within 1e-9), and the saturator's `(1 + u)^-1/5` uses a 4-term series for `u < 0.01` (error below 1e-9) and `pow()` otherwise.

## Porting notes

- Keep the saturator **inside** the recursion and store the saturated value as `y1`; a port that saturates after the filter sounds different at high resonance.
- Keep the bilinear transform without prewarp (`W = 2πf/fs` used as the analog frequency) and the `0.49999999` clamp.
- Smooth `√g` with its own smoother; do not take the square root of the smoothed `g`.
- Smoothers tick before the sample is filtered, and coefficients are recomputed every sample while unsettled.
- Power mix uses the pre-step power value; the power ramp is linear, not equal-power.
- The −12 dB / +12 dB staging matters: the saturators' thresholds are fixed in that domain.
- Everything inside is `double`; the SDK runs `process()` with flush-to-zero on.

## Tests

There is no FILTER test in this repository. Adept's acceptance test header says FILTER was tested with Punchline, whose test is not here. Adept's [acceptance test](../../Adept/tests/acceptance_test.cpp) covers it only indirectly: the chain wiring check (FILTER → EQ → COMP → ENHANCE → LIMIT run by hand matches the plugin bit for bit, with FILTER on at knob 8.5), the random-settings robustness run (finite output at 44.1, 48 and 96 kHz), the programs check (Filter Sweep plays finite audio under 0 dBFS) and CPU.

# ENHANCE (five-band parallel harmonic enhancer)

Source: [AuxioxModules/dsp/enhancer.h](../../AuxioxModules/dsp/enhancer.h) · binding: [params/enhancer_params.h](../../AuxioxModules/params/enhancer_params.h) · used by: Adept

The module came from the retired Patina. Binding helpers and the monitor tag: [module-bindings.md](module-bindings.md).

## What it does

A phase-matched IIR crossover tree splits the signal into five bands (A low … E air) whose plain sum is an all-pass copy of the input. Each band gets an M/S width matrix, then feeds two paths: a direct path, and an enhancement path that normalises the band by a fast peak envelope, applies an instantaneous 5:1 soft law with +40 dB below the knee, smooths that gain (rise = Punch, fall = 160 ms) and applies it back, scaled by the band's GAIN. The result is level-independent upward compression / waveshaping per band. With every Band Gain at Off (the default) the module only changes the phase. Zero latency.

## Signal flow

```mermaid
flowchart LR
  X([x raw]) --> GATE["gate envelope<br/>15 ms, -70 dB<br/>(per channel)"]
  X --> IG["× Input"] --> XO["5-band crossover<br/>16 DF-I sections, double"]
  XO --> WM["per-band width matrix<br/>(M/S, double)"]
  WM --> DIR["direct: Σ dir_b · band_b"] --> DG["× Direct (Dry)"]
  WM --> ENH["per band, per channel:<br/>s = pre_b·band_b<br/>D = env + 1/MG, xn = s/D<br/>g = soft law(abs(xn))<br/>gs = smooth(g)<br/>y_b = s·gs·post_b"]
  GATE -.-> ENH
  ENH --> WET["Σ y_b × Wet<br/>clip ±4"]
  DG --> SUM(("+"))
  WET --> SUM
  SUM --> OG["× Output"] --> PW["geometric power fade<br/>10 ms per neper"]
  X --> PW
  PW --> Y([out])
```

Per sample ([enhancer.h:359-418](../../AuxioxModules/dsp/enhancer.h#L359)):

1. If a crossover or width coefficient is moving, step the coefficient smoothers; if a gain ramp is moving, step the ramps.
2. Gate envelope per channel on the raw input.
3. `x · Input` (double) into the crossover; five bands per channel.
4. Width matrix per band (only while some band's matrix is not identity).
5. Direct sum `Σ dir_b · band_b`.
6. Enhancement lanes of the active bands (10 lanes: 5 bands × 2 channels), summed to `wet`.
7. Power-fade step, then `y = Output · (Direct · dir + clip(Wet · wet, ±4))`, crossfaded with the raw input.

## Settings and parameters

`EnhancerSettings` ([enhancer.h:64-76](../../AuxioxModules/dsp/enhancer.h#L64)):

| Field | Type | Range | Default | Unit | Meaning |
|---|---|---|---|---|---|
| `input` | float | −18..18 | 0 | dB | Gain before the crossover (the gate does not see it) |
| `output` | float | −18..18 | 0 | dB | Gain after the sum |
| `xover[4]` | float | 15.625..21357.437 | 90, 500, 2594, 9310 | Hz | Split frequencies (re-ordered if out of order) |
| `gain[5]` | float | 0..48 | 0 | "dB" | Band Gain A–E; below 0.05 = Off; post-gain `dB(G − 58)` |
| `width[5]` | float | 0..3 | 1 | × | Band width: 0 mono, 1 unchanged, 3 widest; quantised to 0.01 |
| `solo[5]` | bool | | false | | Any solo: only soloed bands are heard (both paths) |
| `bypass[5]` | bool | | false | | No enhancement for the band, width forced to 1 |
| `punch` | float | 0..5 | 3 | ms | Gain rise time and wet make-up; quantised to 0.1 ms |
| `direct` | float | −48..0 | 0 | dB | Direct path level; ≤ −47.95 = Off |
| `enabled` | bool | | false | | Module power |

Binding fields ([enhancer_params.h:53-86](../../AuxioxModules/params/enhancer_params.h#L53)), field order = the 28 controls as listed, then power; `n` = normalised value:

| Field | id | Name | Plain range | Default | normalised → plain | Value text |
|---|---|---|---|---|---|---|
| `kInput` | `en_input` | Enh Input | −18..18 dB | 0 | `−18 + 36n` | signedDb |
| `kOutput` | `en_output` | Enh Output | −18..18 dB | 0 | `−18 + 36n` | signedDb |
| `kXover1..4` | `en_xover1..4` | Enh Xover 1..4 | 15.625..21357.437 Hz | 90 / 500 / 2594 / 9310 | log: `15.625 · 1366.875968^n` | `text::hz` |
| `kGainA..E` | `en_gain_a..e` | Enh A..E Gain | 0..48 | 0 | `48n` | "Off" below 0.05, else `text::db` ("%.1f dB") |
| `kWidthA..E` | `en_width_a..e` | Enh A..E Width | 0..3 | 1 | skew: `3 · n^(1/0.63092975)` = `3n^1.58496` (n = 0.5 → exactly 1) | "Mono" if quantised < 0.005, else "×%.2f" |
| `kSoloA..E` | `en_solo_a..e` | Enh A..E Solo | Off/On | Off | `n ≥ 0.5` | On/Off |
| `kBypassA..E` | `en_bypass_a..e` | Enh A..E Bypass | Off/On | Off | `n ≥ 0.5` | On/Off |
| `kPunch` | `en_punch` | Enh Attack | 0..5 ms | 3 | `5n` | `text::ms` of the quantised value |
| `kDirect` | `en_direct` | Enh Dry | −48..0 dB | 0 | `−48 + 48n` | "Off" at ≤ −47.95, else `text::db` |
| `kOn` | `enh_on` | Enh On | Off/On | Off | `n ≥ 0.5` | On/Off |

Not exposed ([enhancer_params.h:21-22](../../AuxioxModules/params/enhancer_params.h#L21)): the Master and Width Master macros (they would move the five Band Gains / Widths together), the Trim button and the meters.

Monitor ([enhancer_params.h:96-108](../../AuxioxModules/params/enhancer_params.h#L96)): `monitorFlags()` returns `monitor::kSolo` when the module is on and any band is soloed; `clearMonitor()` turns every solo off.

## Algorithm, stage by stage

Precision: crossover and width matrix in `double`; envelopes, gains, the soft law and audio in `float`; the final output sum in `double`, then `float`.

### Constants ([enhancer.h:80-111](../../AuxioxModules/dsp/enhancer.h#L80))

| Name | Value | Meaning |
|---|---|---|
| `kXoverMinHz`, `kXoverMaxHz` | 15.625, 21357.437 | crossover range |
| `kXoverDefHz` | 90, 500, 2594, 9310 | |
| `kXoverScale` | 0.9375 | split −3 dB point = 0.9375·f |
| `kSplitQ` | 0.611, 0.568, 0.564, 0.627 | |
| `kXoverGap` | 1.005 | minimum ratio between neighbouring splits |
| `kSoftG` | 100 | `dB(40 + 0)` |
| `kSoftP` | `(1 − 1/5)/3` = 4/15 | soft-law exponent |
| `kInvSoftT` | 7.413102413009175e9 (float) | `1/T_N`, `T_N = dB((−25.8 − 40)·3) = 1.348963e-10` |
| `kInvMaxGain` | 0.0031622776601683794 | `1/dB(50)` |
| `kGateReset` | 25 | `0.25 · dB(40)` |
| `kGateDb` | −70 | gate threshold |
| `kWetClip` | 4 | |
| `kRampFloor` | 1e-10 | |
| `kFadeFloor` | 1e-7 | |
| `kSnap` | 1e-8 | coefficient snap |
| `kPostOffsetDb` | −58 | |
| `kGainOffBelow` | 0.05 | |
| `kDirectOffDb` | −47.95 | |
| `kPunchX` | 0, 0.1, 0.2, 0.3, 0.5, 1, 1.5, 2, 2.5, 3, 4, 5 | ms |
| `kPunchDb` | −15, −13.3, −12, −10.8, −9, −7, −5, −3.6, −3, −2, −1, 0 | wet make-up, dB |

`dB(x) = 10^(x/20)`; `msToCoef(ms, fs) = exp(−1/(ms·0.001·fs))`, 0 for 0 ms.

### Time constants ([enhancer.h:287-296](../../AuxioxModules/dsp/enhancer.h#L287))

| Coefficient | Value | Use |
|---|---|---|
| `aN` | `msToCoef(1)` | normaliser smoother |
| `rN` | `msToCoef(500)` | normaliser peak release |
| `cR` | `msToCoef(160)` | enhancer gain fall |
| `cA` | `msToCoef(punch)` (0 at Punch 0) | enhancer gain rise |
| `kG` | `msToCoef(15)` | gate envelope |
| `cRmp`, `invRmp` | `msToCoef(20)`, its inverse | gain ramps (20 ms per neper) |
| `kXo` | `msToCoef(20)` (double) | crossover / width coefficient smoothing |
| `cX`, `invCX` | `msToCoef(10)`, its inverse | power fade (10 ms per neper) |
| `holdN` | `(int)(0.020·fs)` | Punch-change hold length |

All but `kXo` are stored as `float`.

### Control-rate targets (`computeTargets`, [enhancer.h:474-527](../../AuxioxModules/dsp/enhancer.h#L474))

Run on every `setSettings()` (in Adept: at a host-block start when an ENHANCE parameter moved).

```
In     = dB(clamp(input, -18, 18));  Out = dB(clamp(output, -18, 18))
Direct = (clamp(direct, -48, 0) <= -47.95) ? 0 : dB(direct)
punch  = round(clamp(punch, 0, 5) · 10) / 10
Wet    = dB(punchWetDb(punch))          piecewise-linear over kPunchX/kPunchDb (3 ms -> -2 dB)
anySolo = OR(solo)
pre_b = dir_b = anySolo ? (solo_b ? 1 : 0) : 1
post_b = (bypass_b or !(gain_b >= 0.05)) ? 0 : dB(clamp(gain_b, 0, 48) - 58)   (48 -> -10 dB)
cA     = msToCoef(punch);  if cA changed and not the first block: hold = holdN on all 10 lanes
Tgate  = punch > 0 ? dB(-70) : 0       (Punch 0 disables the gate)
```

Crossovers: `orderCrossovers()` ([enhancer.h:139-145](../../AuxioxModules/dsp/enhancer.h#L139)), stateless:

```
f_i = clamp(xover_i, 15.625, 21357.437)        (NaN -> default)
for i = 1..3: if f_i < f_{i-1}·1.005: f_i = f_{i-1}·1.005      (lower crossovers win)
if f_3 > 21357.437: f_3 = 21357.437
for i = 2..0: if f_i > f_{i+1}/1.005: f_i = f_{i+1}/1.005
```

A split whose effective frequency changed is redesigned (`designSplit`) and starts gliding.

Widths: `W = bypass_b ? 1 : round(clamp(width_b, 0, 3)·100)/100`; changed widths get new matrix targets.

### Crossover split design ([enhancer.h:149-160](../../AuxioxModules/dsp/enhancer.h#L149))

```
f'  = min(0.9375 · f, 0.49 · fs)
K   = 2 · tan(π · f' / fs)
a   = 1/Q² - 2
W   = K · sqrt(0.5 · (a + sqrt(a² + 4)))
d   = 4/W² + 2/(W·Q) + 1
b0  = 1/d;  a1 = (2 - 8/W²)/d;  a2 = (4/W² + 1 - 2/(W·Q))/d
LP_i(z) = b0·(1 + 2z⁻¹ + z⁻²) / (1 + a1 z⁻¹ + a2 z⁻²)
AP_i(z) = (a2 + a1 z⁻¹ + z⁻²) / (1 + a1 z⁻¹ + a2 z⁻²)
```

Each `LP_i` alone is −3 dB at `0.9375·f_i`. Default splits at 44.1 kHz: (b0, a1, a2) = (4.9830990e-05, −1.9768276136, 0.9770269376), (1.7498328e-03, −1.8511611687, 0.8581605000), (3.6153033e-02, −1.2974029894, 0.4420151229), (2.2549664e-01, −0.2203966739, 0.1223832313).

DF-I sections, two lanes each ([enhancer.h:208-232](../../AuxioxModules/dsp/enhancer.h#L208)):

```
LP: y = b0·(x + 2·x1 + x2) - a1·y1 - a2·y2
AP: y = a2·(x - y2) + a1·(x1 - y1) + x2
```

### Crossover tree (phase matching on, [enhancer.h:242-265](../../AuxioxModules/dsp/enhancer.h#L242))

```
A = LP2(x);  B = LP2(A);  C = AP3(B);  D = AP4(C)
band A = LP1(LP1(D))                  (sections E, F)
band B = AP1(D) - band A              (section G)
H = AP2(x) - B;  I = AP1(H)
K = LP3(LP3(I));  band C = AP4(K)     (sections J, K, L)
M = AP3(I) - K
band D = LP4(LP4(M))                  (sections N, O)
band E = AP4(M) - band D              (section P)
```

16 sections per lane; Σ bands = `AP1·AP2·AP3·AP4·x` (flat magnitude for any Q).

### Coefficient smoothing ([enhancer.h:538-568](../../AuxioxModules/dsp/enhancer.h#L538))

Per sample while anything moves. Per split `i`: if `|b0 − b0t|`, `|a1 − a1t|` and `|a2 − a2t|` are all `< 1e-8`, snap and stop; else each `= target + (cur − target)·kXo`. The same for each band's width pair `(a_b, c_b)`. Because every crossover section coefficient is a fixed function of its split's `(b0, a1, a2)`, smoothing these three per split equals smoothing all 80 coefficients one-pole.

### Width matrix ([enhancer.h:163-168](../../AuxioxModules/dsp/enhancer.h#L163))

```
k = (W <= 1) ? 1 : sqrt((0.6/W² + 1) / 1.6)
a = k·(1 + W)/2;  c = k·(1 - W)/2
L' = a·L + c·R;   R' = a·R + c·L
```

W = 0 → mono; W = 1 → exactly identity; W = 2 → (1.2717, −0.4239); W = 3 → (1.6330, −0.8165). The matrix is applied (to all five bands) only while some band's current or target matrix is not identity.

### Gain ramps ([enhancer.h:571-595](../../AuxioxModules/dsp/enhancer.h#L571))

19 ramps (`In, Out, Direct, Wet, pre[5], dir[5], post[5]`), float, per sample while any moves:

```
if cur > tgt:  cur = cur · cRmp;  if cur < tgt: cur = tgt
               if cur <= 1e-10: cur = (tgt > 1e-10) ? tgt : (tgt == 0 ? 0 : 1e-10)
if cur < tgt:  cur = max(cur, 1e-10) · invRmp;  if cur > tgt: cur = tgt
```

dB-linear, 20 ms per neper (8.69 dB per 20 ms). From 0 a ramp starts at 1e-10, so a Band Gain or a solo coming in from Off takes about 0.46 s to reach unity level from −200 dB. A ramp heading to 0 becomes exactly 0 at the floor.

### Gate ([enhancer.h:367-373](../../AuxioxModules/dsp/enhancer.h#L367))

Per channel, on the raw module input (before Input):

```
e  = (1 - kG)·|x| + kG·eg
eg = (x > e) ? x : e            (compares the signed x)
closed = eg < Tgate
```

### Band activity ([enhancer.h:347-356](../../AuxioxModules/dsp/enhancer.h#L347))

At the start of each `process()` call, band `b` is active if `(post_cur > 0 or post_tgt > 0) and (pre_cur > 0 or pre_tgt > 0)`. A band that becomes active has its two lanes cleared (`e0 = e1 = gs = 0`, `hold = 0`). Inactive bands skip their lanes (they contribute exactly 0).

### Enhancement lane ([enhancer.h:432-472](../../AuxioxModules/dsp/enhancer.h#L432))

For each active band `b` and channel `c` (lane `l = 2b + c`), all `float`:

```
s   = (float)band_b,c · pre_b
as  = |s|
e0  = max(rN·e0 + (1 - rN)·as, as)            peak: instant attack, 500 ms release
e1  = aN·e1 + (1 - aN)·e0                     1 ms smoother
u   = as / (e1 + 1/dB(50))                    |xn| = |s| / D,  D = env + 1/MG (MG = dB(50))
v   = min(u·u·u · kInvSoftT, 1e30)            also catches inf / NaN
g   = softLaw(1 + v)                          = 100 · (1 + |xn|³/T_N)^(-4/15)
if hold > 0:                                  after a Punch change
    gs = gs · invRmp;  if gs > 25: gs = 25, hold = 0  else hold -= 1
else:
    if gate closed: gs = 25
    gs = g + (gs - g) · (gs < g ? cA : cR)     rise = Punch, fall = 160 ms
wet_c += s · gs · post_b
```

Shape of the law: about +40 dB below the knee (|xn| ≪ dB(−65.8)); above it the output follows |xn|^0.2 (5:1); g(1) = −12.6 dB, g(0.1) = 1.47, g(0.01) = 9.3.

### Soft-law table ([enhancer.h:179-202](../../AuxioxModules/dsp/enhancer.h#L179))

`g(x) = 100 · x^(−p)` for `x = 1 + v ≥ 1`, from the IEEE-754 float bits of `x`:

```
built once (double, stored as float):
  mant[i] = (1 + i/256)^(-p),     i = 0..256
  expo[e] = 100 · 2^(-p·e),       e = 0..127
lookup:
  e  = clamp((bits >> 23) - 127, 0, 127)
  m  = bits & 0x7FFFFF
  i  = m >> 15;  fr = (m & 0x7FFF) / 32768
  g  = expo[e] · (mant[i] + (mant[i+1] - mant[i]) · fr)
```

Relative error against the exact law is below 1e-6 (measured 7.0e-7 over |xn| 1e-7..1e3).

### Output and power ([enhancer.h:406-417](../../AuxioxModules/dsp/enhancer.h#L406))

```
fade (per sample, before the output):
  on:  fade = fade·cX;  if fade <= 1e-7: fade = 1e-7, fe = 0  else fe = fade
  off: fade = min(fade·invCX, 1);  fe = fade
w = clamp(Wet · wet_c, -4, 4)                 (double)
y = (float)(Out · (Direct · dir_c + w))
out = (fe == 0) ? y : (fe >= 1 ? x_raw : (1 - fe)·y + fe·x_raw)
```

Switching on fades in as `1 − e^(−t/10 ms)`; switching off reaches dry (bit-exact) after `ln(1e7) · 10 ms` ≈ 161 ms. When `enabled` is false and `fade ≥ 1`, `process()` returns at once (untouched).

### NaN guard

After each block, the sum of selected crossover states, both gate envelopes and every lane's `e1` and `gs` is tested; if not finite, all state is cleared ([enhancer.h:421-423](../../AuxioxModules/dsp/enhancer.h#L421)).

## Sample rate, block size, latency

- `fs` enters every time constant, `holdN` and the split designs (`f' ≤ 0.49·fs`). Tested at 44.1, 48 and 96 kHz.
- Latency: 0 (`kLatency`; an impulse starts at sample 0 with the product of the all-passes' `a2`).
- Mostly block-size independent: smoothers and ramps run per sample. Block-level decisions: band activity and lane clearing, the Punch-change hold trigger and the first-block snap happen at `process()` / `setSettings()` boundaries, so a band that returns from 0 can restart its lane state at a different sample for different block sizes (the header calls this inaudible: its ramp is still below −150 dB then).

## State and reset

- State: crossover (16 sections × 2 lanes), lanes `e0, e1, gs, hold` (10 each), gate `eg[2]`, ramps (`cur`, `tgt`), coefficient currents/targets, `fade`, `bandOn[5]`, `firstBlock`.
- `prepare(fs, maxBlock)`: time constants, soft-law table, forces every split and width to be designed, `computeTargets()`, `clearState()`, `snapAll()`, `fade = enabled ? 1e-7 : 1`.
- `reset()`: `clearState()`, `snapAll()`, `firstBlock = true`, `fade = enabled ? 1e-7 : 1`.
- `setSettings()`: `computeTargets()`; switching on from fully off (`fade ≥ 1`) clears state, snaps and sets `firstBlock`.
- First block: `snapAll()` (ramps and coefficients jump to target).

## Design notes

From the header ([enhancer.h:27-47](../../AuxioxModules/dsp/enhancer.h#L27)) and the binding:

| Topic | Code |
|---|---|
| Master, Width Master macros; Trim button; meters | Not part of the module. |
| Channels, phase matching | Stereo only; phase matching always on. |
| Crossover order | Effective frequencies re-ordered statelessly with a 0.5 % gap (`kXoverGap`), lower crossovers win, top capped; the parameters themselves are never moved. |
| Coefficient smoothing | `(b0, a1, a2)` smoothed per split, snap per split: the same one-pole result as smoothing all 80 DF-I coefficients (the test's `Ref` does that, snapping per group of 4). |
| Gain ramps | A ramp heading to 0 becomes exactly 0 at 1e-10; bands with post or pre settled at 0 skip their lanes and restart cleared. |
| Soft law | Table lookup instead of `powf` (relative error < 1e-6); `D = env + 1/MG`. |
| Punch | Quantised to its 0.1 ms step, so the Punch-change hold re-triggers once per step, not every block; width quantised to 0.01. |
| Width knob | `W = 3·n^1.585` (skew 0.63092975) so the centre is exactly 1; within 0.05 of the quadratic law `W = u + 2u²` (at n = 0.25: 0.333 vs 0.375). |
| Band Gain Off | Off below 0.05 (half a step). |
| Direct Off | Off at ≤ −47.95. |
| First block | `snapAll()` on the first block. |
| Bypass | Module power with a geometric fade (10 ms per neper, between 1e-7 and 1). |

## Porting notes

- Keep the float/double split exactly: the lanes are `float` (including `s = (float)band · pre`), the crossover, width and output sum `double`.
- For a bit-exact port, use the same soft-law table (built in double, stored in float) and the float `kInvSoftT`; `powf` gives about 1e-6 relative difference.
- Ramps and coefficient smoothers step at the **start** of each sample, before that sample is processed.
- The ±4 wet clip is applied after `× Wet` and before `× Out`.
- At defaults with the module on, the output is the all-pass-filtered input (not bit-transparent: RMS change about −0.0005 dB, peaks up to +0.13 dB on a drum loop, per the module test).
- Turning a Band Gain up from Off fades the enhancement in over about 0.46 s (dB-linear from −200 dB); a port with a linear 20 ms ramp sounds different on automation.

## Tests

[AuxioxModules/tests/enhancer_test.cpp](../../AuxioxModules/tests/enhancer_test.cpp) covers the acceptance checks S1–S11, a comparison with `Ref`, an unoptimised model of the same algorithm (80 smoothed DF-I coefficients, `powf` soft law, 1e-10 ramp floor; max error 1.7e-05 at 44.1 kHz, 3.3e-05 at 96 kHz), crossover ordering, Punch quantisation, robustness at extremes (random settings, random blocks 1..512, 44.1/48/96 kHz), four example settings (levels), the binding and CPU (44.1 kHz, this Mac: defaults 27.4 ns per stereo frame, all bands on 61.8, worst case 68.0, off 0.01).

Run on 2026-11-30: 33 PASS, **1 FAIL**: "BND value text" expects Band Gain 21.8 to read `21.8`, while the binding now writes `21.8 dB` ([enhancer_params.h:137](../../AuxioxModules/params/enhancer_params.h#L137)). The DSP checks all pass.

Adept's [acceptance test](../../Adept/tests/acceptance_test.cpp) also runs ENHANCE in the chain wiring check (bit-exact against the modules run by hand), the header tag (an ENHANCE solo and its clear) and the programs that switch it on (Loud And Clear, Bright Air).

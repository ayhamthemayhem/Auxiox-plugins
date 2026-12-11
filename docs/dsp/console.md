# CONSOLE

Source: [AuxioxModules/dsp/console.h](../../AuxioxModules/dsp/console.h) · binding: [params/console_params.h](../../AuxioxModules/params/console_params.h) · used by: Calcinator ([calcinator.md](../plugins/calcinator.md), parameters #53–#77)

## What it does

CONSOLE models a mixing-console channel. Between an input trim and a latency-aligned wet/dry mix it runs, in series:
- a three-band **pre-EQ**;
- a two-stage, four-band **compander**: a parallel ("side-chain") multiband compressor that boosts low-level band content and pulls loud content down, so quiet detail rises and peaks stay put;
- a **saturator** with two models, run 2× oversampled at 44.1 and 48 kHz: model A (IRON, a transformer stage) or model B (VALVE, a valve / op-amp stage);
- a three-band **post-EQ**.

It works in L/R, or on the Mid or the Side alone.

## Signal flow

```mermaid
flowchart LR
    X(["x (L, R)"]) --> RAW["raw ring<br/>(bypass, power fade)"]
    X --> GI["x gIn"]
    GI --> DRY["dry ring, delayed L"]
    GI --> MS["M/S encode<br/>(Mid / Side modes)"]
    MS --> MSG["x M/S In<br/>(selected component)"]
    MSG --> PRE["PRE-EQ<br/>low shelf 200, high shelf 2550, bell"]
    PRE --> C1["COMPANDER stage 1<br/>4 bands, Blend"]
    C1 --> C2["COMPANDER stage 2"]
    C2 --> SAT["SATURATOR<br/>2x: up, model A / B, down<br/>(Off: delay L)"]
    SAT --> POST["POST-EQ"]
    POST --> WD["wet/dry: dry + Mix x pw x (wet - dry)"]
    DRY --> WD
    WD --> DEC["M/S decode"]
    DEC --> GO["x gOut"]
    GO --> PW["power crossfade<br/>with raw delayed"]
    RAW --> PW
    PW --> Y(["y"])
```

Per sample, for both channels (lanes = L/R, or M/S in the Mid and Side modes):

1. **Smoothers and ramps**: gains, coefficient sets, the stereo-mode and saturator-type crossfades.
2. **Rings**:
   - `raw` takes `x`;
   - `x ← gIn·x`, and the dry ring takes `gIn·x`;
   - `dry` = the dry ring at `w − L`.
3. **M/S encode** (Mid or Side mode): `A = ½(L+R)`, `B = ½(L−R)`, for the signal and for the dry. Then the selected component is multiplied by M/S In.
4. **Pre-EQ**.
5. **Compander**: stage 1, then stage 2.
6. **Saturator**.
7. **Post-EQ**.
8. **Wet/dry**: `d_c = Mix·pw_c·(wet_c − dryEnc_c)`. Then `out = dry + d` in Stereo, or `L = dry_L + d_A + d_B`, `R = dry_R + d_A − d_B` in M/S.
9. **Output and power**: `y = out·gOut`, then `io = raw_delayed + p·(y − raw_delayed)`.

## Settings and parameters

`ConsoleSettings` ([console.h:101-128](../../AuxioxModules/dsp/console.h#L101)), in plain units. The binding ([console_params.h](../../AuxioxModules/params/console_params.h)) declares one parameter per field in this order. `settings()` reads floats as plain values, ints as `lround(plain)` and bools as `plain ≥ 0.5`. In the mapping column, `lin` is `min + (max−min)·n` and `log` is `min·(max/min)^n`; see [module-bindings.md](module-bindings.md).

| Field (binding) | Settings member | id | Name | Range | Default | Mapping | Calcinator # |
|---|---|---|---|---|---|---|---|
| kInput | `inputDb` | `cn_in` | Cons Input | −24 … +24 dB | 0 | lin | 53 |
| kOutput | `outputDb` | `cn_out` | Cons Output | −24 … +24 dB | 0 | lin | 54 |
| kStereoMode | `stereoMode` | `cn_stmode` | Cons Stereo | Stereo / Mid / Side | Stereo | choice | 55 |
| kMsGain | `msGainDb` | `cn_msgain` | Cons M/S In | −24 … +24 dB | 0 | lin | 56 |
| kPreEqOn | `preEqOn` | `cn_pre_on` | Pre EQ On | Off / On | On | bool | 57 |
| kPreLow | `preLowDb` | `cn_pre_lo` | Pre Low | −36 … +36 dB | 0 | lin | 58 |
| kPreBell | `preBellDb` | `cn_pre_bell` | Pre Bell | −18 … +18 dB | 0 | lin | 59 |
| kPreFreq | `preBellHz` | `cn_pre_freq` | Pre Freq | 40 … 10000 Hz | 740 | log | 60 |
| kPreQ | `preBellQ` | `cn_pre_q` | Pre Q | 0.5 … 100 | 4.05 | log | 61 |
| kPreHigh | `preHighDb` | `cn_pre_hi` | Pre High | −36 … +36 dB | 0 | lin | 62 |
| kRatio | `ratio` | `cn_ratio` | Cons Ratio | 1 … 4 | 2.0 | lin (continuous) | 63 |
| kLpBand | `lpBand` | `cn_lpband` | Cons LP Band | 80 Hz / 160 Hz / 380 Hz / Off | 80 Hz | choice | 64 |
| kHpBand | `hpBand` | `cn_hpband` | Cons HP Band | 3 kHz / 1.5 kHz / 750 Hz / Off | 3 kHz | choice | 65 |
| kFlip | `flip` | `cn_flip` | Cons Flip | Off / On | Off | bool | 66 |
| kBlend | `blend` | `cn_blend` | Cons Blend | 0 … 100 % | 100 | lin | 67 |
| kSatType | `satType` | `cn_sat` | Cons Sat | Iron / Valve / Off | Iron | choice | 68 |
| kDrive | `drive` | `cn_drive` | Cons Drive | 0 … 100 | 50 | lin | 69 |
| kPostEqOn | `postEqOn` | `cn_post_on` | Post EQ On | Off / On | On | bool | 70 |
| kPostLow | `postLowDb` | `cn_post_lo` | Post Low | −36 … +36 dB | 0 | lin | 71 |
| kPostBell | `postBellDb` | `cn_post_bell` | Post Bell | −18 … +18 dB | 0 | lin | 72 |
| kPostFreq | `postBellHz` | `cn_post_freq` | Post Freq | 40 … 10000 Hz | 740 | log | 73 |
| kPostQ | `postBellQ` | `cn_post_q` | Post Q | 0.5 … 100 | 4.05 | log | 74 |
| kPostHigh | `postHighDb` | `cn_post_hi` | Post High | −36 … +36 dB | 0 | lin | 75 |
| kMix | `mix` | `cn_mix` | Cons Mix | 0 … 100 % | 100 | lin | 76 |
| kOn | `enabled` | `console_on` | Console On | Off / On | Off | bool | 77 |

- **Choice indices**:
  - Cons Sat: 0 = Iron (model A), 1 = Valve (model B), 2 = Off.
  - LP Band: 0 = 80 Hz, 1 = 160 Hz, 2 = 380 Hz, 3 = Off.
  - HP Band: 0 = 3 kHz (bands at 9 kHz and 3 kHz), 1 = 1.5 kHz (4.5 kHz and 1.5 kHz), 2 = 750 Hz (2.25 kHz and 750 Hz), 3 = Off.
- **Clamping**, in `applySettings` and `eqTargets`: gains, frequencies and Q to the ranges above, Ratio to 1 … 4, Drive to 0 … 100, modes and bands to their index ranges. The float clamp is `fmin(fmax(v, lo), hi)`, so a NaN becomes the lower bound. There is no separate sanitiser.
- **Not exposed**: a VU meter, its source selector and its calibration (none is implemented).

**Value text** (`console_params::format`):

| Fields | Text |
|---|---|
| Input, Output, M/S In, the shelf and bell gains | `"%+.1f dB"`, or "0.0 dB" when \|v\| < 0.05 |
| Pre/Post Freq | `text::hz`: `"%.1f Hz"` below 99.95, `"%.0f Hz"` below 999.5, `"%.2f kHz"` below 9995, else `"%.1f kHz"` |
| Pre/Post Q | `"%.2f"` below 9.995, else `"%.1f"` |
| Ratio | `"%.1f:1"` |
| Blend, Mix, Drive | `"%.0f %"` |
| Choices, switches | the choice label, Off / On |

## Algorithm, stage by stage

### Conventions and rates

- **Precision**: `double` throughout. Only the I/O and the `raw` bypass ring are `float`; the dry ring is `double`.
- **Conversions**: `dB(x) = 10^(x/20)`. Time constants use `P(t_ms, fs) = exp(−1/(t_ms·0.001·fs))`, with `P = 0` for `t ≤ 0`.
- **Rates**: `os = 2` when `fs < 60000`, else 1. The saturator runs at `fsP = os·fs`. The EQs, the compander and all smoothers run at the base rate `fs`.
- **Constants** ([console.h:132-183](../../AuxioxModules/dsp/console.h#L132)):

| Constant | Value |
|---|---|
| −6 dB factor (`kHalf6dB`) | `0.50118723362727224` |
| Smoothing `Tc` | 10 ms |
| Power crossfade | 30 ms |
| Saturator-type and stereo-mode crossfades | 20 ms |
| Rings | 64 (mask 63) |

### Smoothing

- **One-pole**: `kSm = 1 − exp(−1/(0.010·fs))`, which is 0.00226500469 at 44.1 kHz. Every smoothed value moves per sample as `c ← c + kSm·(t − c)`.
- **Gain-like values** (`g_[]`): gIn, gOut, Mix, Blend, the pre/post EQ mixes, the two M/S gains, σ, T, the four `a0` and four `a1` band factors, satIn/satOut for A and B, and model B's drive `D`.
  - When **any** of their targets changes, a counter restarts at `settleN = ceil(ln(1e−9)/ln(1 − kSm))` samples: 9139 at 44.1 kHz, 9948 at 48 kHz.
  - All of them tick until the counter runs out, then snap to their targets. Settled values cost nothing.
- **Coefficient sets** (pre-EQ, post-EQ, the three band filters): each set glides each coefficient the same way and snaps after its own `settleN` count.
- `prepare()` and `reset()` snap everything.

### Pre-EQ and post-EQ

Three biquads in series, in direct form I, double ([console.h:683-696](../../AuxioxModules/dsp/console.h#L683), [:731-754](../../AuxioxModules/dsp/console.h#L731)):

| Slot | Type | Frequency | Q | Gain |
|---|---|---|---|---|
| 1 | Low shelf | 200 Hz (fixed) | 0.75 (fixed) | Low, −36 … +36 dB |
| 2 | High shelf | 2550 Hz (fixed) | 0.75 (fixed) | High, −36 … +36 dB |
| 3 | Peaking bell | Freq 40 … 10000 Hz | Q 0.5 … 100 | Bell, −18 … +18 dB |

**Designs** are RBJ, pre-warped at f0, with `w = 2π·min(f, 0.45·fs)/fs`, `α = sin w/(2Q)`, `c = cos w` and `A = 10^(dB/40)`:
- **Bell**: B = `[1 + αA, −2c, 1 − αA]`, A = `[1 + α/A, −2c, 1 − α/A]`.
- **Low shelf**, with `s = 2√A·α`:
  - B = `[A((A+1) − (A−1)c + s), 2A((A−1) − (A+1)c), A((A+1) − (A−1)c − s)]`
  - A = `[(A+1) + (A−1)c + s, −2((A−1) + (A+1)c), (A+1) + (A−1)c − s]`
- **High shelf**:
  - B = `[A((A+1) + (A−1)c + s), −2A((A−1) + (A+1)c), A((A+1) + (A−1)c − s)]`
  - A = `[(A+1) − (A−1)c + s, 2((A−1) − (A+1)c), (A+1) − (A−1)c − s]`
- All coefficients are divided by `A0`.

**Output**: `x ← x + m·(EQ(x) − x)`, where `m` is the section's On switch smoothed from 0 to 1. When `m ≥ 1`, `x = EQ(x)` exactly.

**Skipping**: the section does nothing while its mix target and current value are both 0, or while all three gains are exactly 0 and the coefficients have settled. Meanwhile it records the input history `h1`, `h2`. When it becomes active it seeds each biquad with `x1 = y1 = h1` and `x2 = y2 = h2` (the state of an identity filter), so it resumes without a click.

### Compander

Two identical stages in series ([console.h:757-799](../../AuxioxModules/dsp/console.h#L757)). Each stage has its own filter and cell states; the coefficients and gains are shared.

**Band filters**: 2nd-order Butterworth, bilinear and pre-warped, designed at the base rate:

```
K = tan(π·min(f, 0.45·fs)/fs),  n = 1/(1 + √2·K + K²)
a1 = 2(K² − 1)·n,  a2 = (1 − √2·K + K²)·n
HP: b = [n, −2n, n]          LP: b = [K²n, 2K²n, K²n]
```

| Band | Filter | Cutoff (HP Band 0 / 1 / 2) or (LP Band 0 / 1 / 2) |
|---|---|---|
| s1 | HP | 9000 / 4500 / 2250 Hz |
| s2 | HP | 3000 / 1500 / 750 Hz |
| s3 | LP | 80 / 160 / 380 Hz |
| s4 | residual | `s4 = xs − σ·0.50118723·(s2 + s3)`; `σ = −1` with Flip on, else +1 (σ is smoothed, so flipping glides) |

**"Off"** (choice 3) keeps the band-0 filter and sets that band's weight `w = 0`: HP Off zeroes s1 and s2, LP Off zeroes s3. A band with `w = 0` still enters the sum, but without dynamics (gain 1).

**Per stage, per sample:**

```
xs   = 0.50118723362727224 · x
s1 = HP1(xs); s2 = HP2(xs); s3 = LP3(xs); s4 = xs − σ·0.50118723·(s2 + s3)
for each band b and lane:
    env = env + (1 − cEnv)·(|s| − env)
    g   = T/(T + env);   g = g + (c + 1)·g²·(1 − g)          // knee cubic
    r   = (gs ≤ g) ? cRel : cAtt                             // gain rising → release
    gs  = g + r·(gs − g)
    out_b = s_b · (a0_b + a1_b·gs)
y    = (xs + 0.50118723·(out_1 + out_2 + out_3 + out_4)) · gStg
x    = x + Blend·(y − x)
```

- **Band factors**: `a0_b = (1 − w_b) + w_b·G·k` and `a1_b = w_b·G·(1 − k)`, both smoothed.
- **Initial state**: `gs` starts at 1 and `env` at 0.
- **Skipping**: while Blend's target and current value are both 0 the compander is skipped. Its state is reset on the next entry.
- **Time constants** (at the base rate):
  - `m = 0.09·min(att, rel) = 0.18 ms`, with `att = 2 ms` and `rel = 50 ms`.
  - `cEnv = P(0.18 ms)`, `cAtt = P(1.82 ms)`, `cRel = P(49.82 ms)`: 0.88164, 0.98762 and 0.99954 at 44.1 kHz.
  - Program-dependent release is 0, so the release is always `cRel`.

**Ratio law** (`bandLaw`, [console.h:221-237](../../AuxioxModules/dsp/console.h#L221)), with `R = clamp(Ratio, 1, 4)`, threshold −40 dB and makeup 0 dB:

```
k  = 1.0062 / R^(3 − log10 R) − 0.0062           (R > 1)
   = 2^(8(1 − R))                                 (0.5 ≤ R ≤ 1)
T' = (0.5 ≤ R ≤ 1.25) ? −40 + 25 − 20R : −40     // dB
g0 = dB(T');  q = g0/(g0 + 1);  c = (k < 1) ? 0.5 : 0.25
Ldb = 20·log10 | k + (1 − k)·q·((c + 1)·q·(1 − q) + 1) |
Out = clamp(interp(R; table), −18, 0)
G  = dB( min(Out − Ldb, 40) );   T = g0
```

The Out table is piecewise-linear and flat outside its ends:

| R | 1.0 | 1.1 | 1.2 | 1.3 | 1.4 | 1.5 | 1.6 | 1.7 | 2.0 | 2.2 | 2.5 | 3.0 | 4.0 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Out (dB) | 0 | −0.3 | −1.4 | −2.5 | −4.2 | −5.5 | −7.3 | −8.6 | −9.5 | −11.1 | −13.5 | −15.5 | −18.0 |

Computed values:

| R | k | T | Ldb | G | a0 = Gk | a1 = G(1−k) |
|---|---|---|---|---|---|---|
| 1.0 | 1 | −35 dB | 0 | 0 dB | 1 | 0 |
| 1.5 | 0.313998 | −40 dB | −9.8729 | +4.3729 dB | 0.519482 | 1.134930 |
| 2.0 (default) | 0.148758 | −40 dB | −16.0649 | +6.5649 dB | 0.316755 | 1.812580 |
| 3.0 | 0.056746 | −40 dB | −23.5799 | +8.0799 dB | 0.143856 | 2.391257 |
| 4.0 | 0.030023 | −40 dB | −28.0094 | +10.0094 dB | 0.095043 | 3.070661 |

**Stage trim `gStg`**, computed once in `prepare()` ([console.h:459-466](../../AuxioxModules/dsp/console.h#L459)):
- It uses the **band-0 filters** (9 kHz, 3 kHz, 80 Hz), whatever the current band settings.
- With `S1, S2, S3` the complex responses of those filters at 1 kHz and `S4 = 1 − 0.50118723·(S2 + S3)`:

  ```
  gStg = 1 / | 0.50118723 · (1 + 0.50118723·(S1 + S2 + S3 + S4)) |
  ```

- At Ratio 1 (all band gains 1), a 1 kHz sine passes one stage at 0 dB.
- Values: 1.356128738 (+2.646 dB) at 44.1 kHz, 1.356427258 at 48 kHz, 1.357593161 at 88.2 kHz, 1.357671112 at 96 kHz.

### Saturator: gain laws and type crossfade

**Drive laws**: `Drive ∈ [0, 100]` gives, by piecewise-linear interpolation (flat beyond the ends):

| Model | Value | Breakpoints (Drive → dB) |
|---|---|---|
| A | satIn | 0 → −19.5, 50 → +5.5, 100 → +19.5 |
| A | satOut | 0 → +19.5, 50 → −4.0, 75 → −11.0, 100 → −11.0 |
| A | driveA | constant 5 (fixes the rail level) |
| B | satIn | 0 → −12, 25 → −4.5, 50 → +1.5, 75 → +3.5, 100 → +12 |
| B | satOut | 0 → +12, 25 → +5, 50 → −1, 75 → −3.5, 100 → −4 |
| B | driveB (`D = dB(driveB)`) | 0 → −3, 25 → −1, 50 → +1, 75 → +4.5, 100 → +10.5 |

**Model weights**: `satW = (w_A, w_B, w_Off)`, one-hot on the selected type.
- On a type change the weights move in a straight line from where they were to the new one-hot over 20 ms. Both models run while their weight is > 0.
- The saturator output is `Σ_model w_model·dB(satOut_model)·Model(dB(satIn_model)·u) + w_Off·u_delayed`.
- **Off** is the plain L-sample delay, so it is exact and costs no oversampling.

### Oversampling (2× at fs < 60 kHz)

The filter is a 59-tap equiripple half-band (Remez):
- passband edge 0.204 and stopband edge 0.296 of the 2× rate; ripple 2.6e−5;
- stopband −91.7 dB; flat ±0.0002 dB to 0.408·fs.

Of its taps, `h[c ± (2i+1)] = kHb[i]/2` for i = 0…14, the centre tap `h[c] = ½`, and the other even offsets are zero:

```
kHb = { 0.63385364015972556, −0.20403530009707052, 0.11411733473965506, −0.073283243715234619,
        0.049356044274408505, −0.033614426025562846, 0.022698665532982172, −0.014996056187709231,
        0.0095865598421609882, −0.0058650673935805664, 0.0033899015376122055, −0.001818874196950757,
        0.00088171935706732514, −0.00036745353952734707, 0.00012239729892677735 }
```

Per base-rate sample `n`, per channel ([console.h:880-936](../../AuxioxModules/dsp/console.h#L880)), with `p[−j] = x[n − j]` (the compander output):

```
ue = Σ_{i=0..14} kHb[i]·(p[−(14 − i)] + p[−(15 + i)])     // interpolated sample (first in time)
uo = p[−14]                                                // centre-tap branch (second in time)
ve, vo = Models(ue), Models(uo)                            // each channel: even first, then odd, same state
acc = Σ_{i=0..14} kHb[i]·(ve[n − 14 + i] + ve[n − 15 − i])
x   = 0.5·(acc + vo[n − 15]) + w_Off·p[−29]
```

- **Latency**: each filter delays 29 samples at the 2× rate, so the pair delays exactly **L = 29** base-rate samples.
- **Levels**: the up/down pair is −1.1 dB at 20 kHz at 44.1 kHz and flat to 20 kHz at 48 kHz.
- **Aliasing**: what the filters control stays below −100 dB. Harmonics above 2·fs fold inside the 2× domain before any filter (see [Tests](#tests)).
- **No saturator running**: when neither model runs, the output is `p[−29]`.
- **Fresh start**: the decimator rings are cleared when the saturator starts again.
- **At fs ≥ 60 kHz** the models run at the base rate and `latency() = 0`.

### Model A (IRON)

Runs at `fsP`, one state per channel ([console.h:802-829](../../AuxioxModules/dsp/console.h#L802)). The input is `u·dB(satIn_A)`.

```
x  = pre2(pre1(x))                                         // pre1: TDF-II biquad; pre2: 1st order, DF-I
n  = max(e2, 1.0);   rn ≈ 1/n                               // e2 from the previous sample
xn = clamp(x·rn, −1.5, 1.5)
p  = n·xn²·((h2 + h3·xn) + xn²·(h4 + h5·xn) + xn⁴·(h6 + h7·xn))     // = n·Σ_{k=2..7} h_k·xn^k
a  = |x|;  e1 = max(a, A1·a + B1·e1);  e2 = e2 + A2·(e1 − e2)
p  = LP18k(HP20(p))                                        // Butterworth, TDF-II
x  = x + Gwet·p
x  = x · (1 + |x| + 1e−6)^(−1/11)                          // the shaper
x  = fo12(lp22(dip(bump(x))))                              // TDF-II
x  = max( min(x, rP + sP·(x − rP)),  rN + sN·(x − rN) )    // asymmetric rail limiter
return fo3(x)                                              // 1st-order HP 5 Hz, DF-I
```

| Item | Value |
|---|---|
| pre1, pre2 | Rate tables, chosen by `fsP` within 1 Hz: rows 88.2 kHz (44.1 × 2), 96 kHz (48 × 2), 176.4 kHz and 192 kHz. Any other `fsP` uses the 96 kHz row. In `[b0, b1, b2, a1, a2]` / `[b0, b1, a1]` order: see `kPre1` / `kPre2` ([console.h:154-164](../../AuxioxModules/dsp/console.h#L154)). 88.2 kHz: pre1 = `0.8865633292887779, 0.34336347226368102, −0.043577354456215904, 0.20873446387761824, −0.022385016781375226`; pre2 = `1.2693909012219926, −0.26404892704098193, 0.0053419741810108706` |
| h2 … h7 | `0.0029682467434632431, 0.0067920363261718434, 0.0022335722228305306, 0.0041020410298660678, 0.058210321777087126, 0.13228177080099346` (h1 = Gdry = 1) |
| Gwet | `1.2161860466003418` |
| Normaliser | FLOOR = 1 (`n = max(e2, 1)`), \|xn\| ≤ 1.5. `rn` is tracked by one Newton step per sample, `err = 1 − n·rn`; `rn += rn·err` if \|err\| < 0.25, else `rn = 1/n` |
| Envelope | `A1 = 1 − P(50 ms, fsP)`, `B1 = P(50 ms, fsP)`, `A2 = 1 − P(10 ms, fsP)` |
| Harmonic-path filters | Butterworth HP 20 Hz, Butterworth LP 18 kHz, at `fsP` |
| `(1+t)^(−1/11)` | `powNeg11th(t)`: `t = 2^e·m` with m ∈ [1, 2); `kShaperOct[e]·poly8(2m − 3)` (Estrin); relative error < 4e−9. Coefficients in `kShaperOct` / `kShaperP` ([console.h:371-406](../../AuxioxModules/dsp/console.h#L371)) |
| bump | Bell 100 Hz, Q 0.7, +1 dB (at `fsP`) |
| dip | Bell 3 kHz, Q 1, −0.5 dB |
| lp22 | Butterworth LP 22 kHz (clamped to 0.45·fsP) |
| fo12 | FO₁·FO₂·0.9851446 as one biquad: with `h = highPass1(5 Hz)`, `g = 0.9851446·h.b0²`, b = `[g, −2g, g]`, a = `[2·h.a1, h.a1²]` |
| highPass1(f) | `K = tan(πf/fs)`, `b0 = 1/(1+K)`, `b1 = −b0`, `a1 = (K−1)/(K+1)` |
| Rails | `U = dB(−0.2 − 49.8·5/99.98) = dB(−2.690498) = 0.733626643`. `rP = U/dB(4.5) = 0.436993619`, `rN = −U/dB(4.6) = −0.431991394` |
| Slopes beyond the rails | `sP = dB(−32.5) = 0.023713737056616554`, `sN = dB(−32.97) = 0.022464667759918656` |
| fo3 | `highPass1(5 Hz)` at `fsP` |

The tonal biquads, the harmonic-path filters, pre1 and fo12 run as transposed direct form II (`z1`, `z2`). The first-order sections run as direct form I.

### Model B (VALVE)

Runs at `fsP` ([console.h:831-853](../../AuxioxModules/dsp/console.h#L831)). The input is `u·dB(satIn_B)`, and `D = dB(driveB)` is smoothed.

```
cell(t) = t·gc + 0.15·|t|·(1 − gc),   gc = 1/√(1 + (D·t)²)          // odd + even cell pair
x = HP10(x)                       // Butterworth HP 10 Hz, TDF-II
x = cell(x)
x = leak(x)                       // highPass1(10 Hz), DF-I
x = cell(x)
x = LP20k(x)                      // Butterworth LP 20 kHz, TDF-II
z = D·x
T = (z > 0) ? tp : −tn
y = z·T / (z⁴ + T⁴)^(1/4)         // power clipper, n = 4, m = 0.25 (sqrt of sqrt)
vc = clamp(y, tn, tp)
tp = clamp(tp·a + (1 − a) − max(vc, 0)·cS, 0.5, 1.2)
tn = clamp(tn·a − (1 − a) − min(vc, 0)·cS, −1.2, −0.5)
return leak3(y / D)               // highPass1(10 Hz)
```

- **Rails**: `a = P(11.34 ms, fsP)`, which is 0.99900069 at 88.2 kHz. `cS = 0.5·(1 − a)`. The rails rest at ±1 (state starts `tp = 1`, `tn = −1`) and are limited to 0.5 … 1.2.
- **Scaling**: the clipper works on the D-scaled signal and the result is divided by D again, so the rails sit where the cells put the signal at every Drive.

### Stereo modes

- **Stereo** (0): two lanes L and R, shared coefficients, separate states. Both processing weights `pw = 1`.
- **Mid** (1) or **Side** (2):
  - The matrix encodes `A = ½(L+R)`, `B = ½(L−R)` for the signal and for the dry.
  - Both components are processed, but the non-selected one has `pw = 0`, so its output equals its dry.
  - M/S In (`dB(msGainDb)`, smoothed) multiplies the selected component after the dry tap.
  - Decode: `L = dry_L + d_A + d_B`, `R = dry_R + d_A − d_B`.
  - **Unlike DISTORT**, Input and Output gains apply to both components: the dry ring stores `gIn·x`, and gOut is applied after the decode.
- **Changing between Stereo and M/S**:
  - both `pw` ramp to 0 over 20 ms (the dry is heard);
  - then the matrix switches and all processing state is cleared;
  - then `pw` ramps to the targets over 20 ms.
- **Mid ↔ Side** crossfades the two `pw` directly (20 ms).

### Wet/dry, output, power, recovery

- **Mix** (smoothed) acts as `d = Mix·pw·(wet − dry)`, so Mix 0 or `pw = 0` gives the dry exactly.
- **Output**: `y = (dry + d)·gOut`.
- **Power** `p` moves linearly toward Enabled at `1/(0.030·fs)` per sample. The output is `raw_delayed + p·(y − raw_delayed)`, where `raw_delayed` is the ungained input delayed by L.
- **Fully off** (`p = 0` and Enabled off): a plain L-sample delay through the raw ring, or untouched when `L = 0`.
- **Switching on from fully off** clears all processing state, snaps the smoothers and rebuilds the dry ring from the raw ring (`dry = gIn·raw`).
- **NaN recovery**: after each `process()` call a probe sums a few internal states. If the sum is not finite, all state is cleared and snapped, so a NaN input does not leave the module broken.

## Sample rate, block size, latency

- **Latency**: **29** samples at fs < 60 kHz (0.658 ms at 44.1 kHz, 0.604 ms at 48 kHz). **0** at fs ≥ 60 kHz, where there is no oversampling. Constant with settings and power.
- **Aligned paths**: the saturator's Off position, the dry path of Mix and the bypass all read the same delay.
- **Sample rates**: model A's pre-filters come from rate tables (88.2, 96, 176.4, 192 kHz processing rates). Every other filter is designed from Hz. Tested at 44.1, 48 and 96 kHz.
- **Block size**: processing is strictly per sample, so the output does not depend on block partitioning. The only per-call step is the NaN probe at the end of `process()`. `maxBlockSize` is unused, and nothing is allocated.

## State and reset

- **`prepare(fs, maxBlock)`**:
  - chooses the oversampling factor;
  - computes `kSm`, `settleN`, the ramp steps, the compander ballistics, `gStg`, model A's filters and rails, and model B's filters and sag constants;
  - applies the settings, clears every state and ring, and snaps;
  - sets `power = enabled`.
- **`setSettings(s)`** retargets the gains and coefficients and starts the crossfades. Turning on from fully off clears, snaps and reseeds the dry ring.
- **`reset()`** clears all state and both rings (`raw`, `dry`), snaps everything and sets `power = enabled` with no fade.
- **Read-outs** (tests): `oversampling()`, `bandGain(stage, band, lane)`, `bandFilter(f)`, `bandWeight(b)`, `stageTrim()`, `railPos()`, `railNeg()`.

## Design notes

The header lists these ([console.h:38-83](../../AuxioxModules/dsp/console.h#L38)); the tests confirm them:

| Item | Code | Why |
|---|---|---|
| Compander trim | A trim `gStg` inside each stage's blend: `x' = x + Blend·(gStg·yStg − x)`; `gStg²` equals a single trim `gComp` after both stages | With one trim after both stages, Blend 0 would be louder than the input, and the neutral check would fail |
| Smoother settling | Counted: snap after `settleN` samples, i.e. once 1e−9 of the step remains | Settled values cost nothing |
| Oversampler | 59 taps, −91.7 dB, passband to 0.408·fs (−1.1 dB at 20 kHz at 44.1 kHz) | Keeps ≥ 90 dB of stopband; a passband to 0.45·fs as well would need about 107 taps |
| Oversampling factor | 2× below 60 kHz, 1× from 60 kHz (`os = fs < 60000 ? 2 : 1`) | 44.1 and 48 kHz run at 2×; 88.2 kHz and above run at 1× |
| PolyTHD normaliser | `n = max(e2, 1)` (FLOOR = 1), `\|xn\| ≤ 1.5`, `1/n` by Newton step, envelope from the previous sample | A FLOOR of 1e−3 would give a fixed ~6 % THD at every Gain, so the H6–H9 tail would not rise with Gain; the 1.5 bound catches the envelope lag after a jump |
| Model A tonal biquads | bump +1 dB at 100 Hz Q 0.7, dip −0.5 dB at 3 kHz Q 1, LP 22 kHz; the other six flat; FO₁·FO₂·trim as one biquad | Identical response to running FO₁, FO₂ and the trim separately |
| Rail limiter | `y = clip_U(gA·v)/gA`: rails at +U/dB(4.5) = 0.437 and −U/dB(4.6) = −0.432; unity small-signal gain | Limiting at ±U and then multiplying by `gA` = dB(4.5)/dB(4.6) would make every Gain 4.5 dB louder and the Gain sweep would rise 5.8 dB. These rails keep the sweep within 2 dB. Consequence: at Drive 50, model A clips peaks above about −12.7 dBFS at its input |
| Model B gain cells | `o = 1`, `s1 = −1`, `s2 = +0.15`: `w = t·gc + 0.15·\|t\|·(1 − gc)` | The cells model the deviation from linear; with `o1 = o2 = 0` and `s1 = 1` they would cancel the signal itself (output ≈ the rectified even cell) |
| Model B filters | Leaky sections first-order HP 10 Hz; BQ_B1 HP 10 Hz, BQ_B12 LP 20 kHz, the rest flat; no BQ_c filters in the clipper | DC blocking and a 20 kHz band limit around the cells |
| Power clipper rails | Clamped to 0.5 … 1.2 on both sides; sag `a = P(11.34 ms)` (0.999 at 88.2 kHz) | The rails rest at ±1 and sag with the signal, within bounds |
| Saturator Off | Off is the L-sample delay; 20 ms crossfades between types | Constant latency and click-free switching |
| Stereo-mode switching | Stereo ↔ M/S dips to dry for 20 ms each way; Mid ↔ Side crossfades | Processing states change domain |
| Power fade | 30 ms linear power crossfade (MODULES.md default) | |
| EQ | Three biquads per EQ: low shelf, high shelf, bell | |
| Dry-align ring | 64 samples | L ≤ 29 |
| VU meter, meter source, VU calibration | Not implemented | Meters are not exposed by suite modules |
| Pre-filter and PolyTHD coefficients | `kPre1`, `kPre2` and `kH2` … `kH7` hold full-precision values (for example 88.2 kHz pre1 b0 = 0.8865633…, 96 kHz pre1 b0 = 0.8576573…, 176.4 kHz pre2 b0 = 1.4377999…, h7 = 0.13228177…) | A port must copy them exactly; rounded decimals change the responses |

## Porting notes

- **Keep `double`** everywhere and the same filter forms: DF-I for the EQs and band filters, TDF-II for the model filters, the first-order sections as written. Do not replace the 2× FIR or the band filters with a framework's.
- **Keep the smoothing counts**: a target change restarts `settleN` for all gains (or for that coefficient set), and the values then snap. A different settle rule leaves small residuals after automation.
- **`gStg`** comes from the band-0 filters at 1 kHz, whatever the band settings. Compute it in `prepare()`.
- **`powNeg11th`**: `std::pow(t, −1/11)` differs by < 4e−9 relative, below −160 dB. Fine for a sound match, but bit-exactness needs the table and polynomial. The same goes for the Newton reciprocal in model A.
- **Model A's pre-filter row** is chosen by the processing rate with a 1 Hz tolerance. A host at 44.1 kHz uses the 88.2 kHz row; any non-listed rate uses the 96 kHz row.
- **M/S**: Input and Output apply to both components (unlike DISTORT).
- **Output is block-size independent**: everything runs per sample, so CONSOLE alone nulls at any block size.
- **Drive headroom**: at the default Drive 50 with IRON, model A starts clipping peaks above about −12.7 dBFS at its input. That is the calibrated behaviour, not a bug.

## Tests

[AuxioxModules/tests/console_test.cpp](../../AuxioxModules/tests/console_test.cpp). Build and run from the SDK root:

```
c++ -std=c++17 -O2 -Wall -Wextra -Iframework plugins/AuxioxModules/tests/console_test.cpp -o /tmp/console_test && /tmp/console_test
```

Run for this document: **39 of 39 passed**. Measured values:

- **Binding**: 25 parameters; ids and names unique, ≤ 12 characters (longest "Cons LP Band"); defaults equal `ConsoleSettings`; Ratio text "2.0:1".
- **Off and latency**: Off equals the input delayed by L, bit-exact. L = 29 at 44.1 and 48 kHz, 0 at 96 kHz.
- **Neutral check**: an error of −600 dB re peak at all three rates.
- **Compander curve** at Ratio 2, 1 kHz, −80 … 0 dBFS: gain +5.4, +5.4, +5.5, +5.5, +4.5, +1.5, −2.1, −4.0, −4.4 dB. Ratio 1 is level-independent (spread 0.000 dB).
- **Compander timing**: attack τ 2.02 ms, release τ 49.6 ms.
- **Band edges** −3 dB at 80 / 160 / 380 Hz and 9 k / 3 k …; Off removes the band's boost (12 kHz +13.8 → +7.8 dB, 50 Hz +8.4 → +5.8 dB at −60 dBFS).
- **Model A**, level and THD by Gain (level dB / THD dB): 0: −0.2/−74, 25: +0.5/−62, 50: +1.2/−51, 75: +0.5/−24, 100: +1.9/−11. Gain 50 = +5.5 dB in, −4 dB out.
- **Model B**, the same: 0: −0.0/−78, 25: +0.5/−59, 50: +0.3/−43, 75: −0.6/−32, 100: +0.7/−13.
- **Harmonics**:
  - Model A at Gain 100, H2 … H7: −32, −12, −36, −20, −42, −33 dB. The H6–H9 tail rises from −74 to −32 dB (Gain 50 → 100).
  - Model B at −6 dBFS: H2 −26 and H3 −15 dB. H2 rises from −66 to −26 dB (−30 → −6 dBFS).
- **Half-band**: stop band −91.7 dB from 0.592·fs; ripple 0.0002 dB to 0.408·fs; 59 taps.
- **Aliasing** that the FIR controls: B at −18 dBFS −104.9 dB; A at −30 dBFS −115.2 dB. Folds in the 2× domain at −18 dBFS, which no FIR can remove: model A −18.9 dB, model B −25.1 dB; model A at −30 dBFS −62.2 dB.
- **M/S**: Mid mode passes pure Side unchanged, and Side mode passes mono unchanged (error −600 dB).
- **Switching**: click-free in 19 cases.
- **Robustness**: extremes with random parameters and blocks stay finite; silence decays (−106.1 dB over 24 s).
- **Level at defaults**, switching on: a −18 dBFS 1 kHz sine −1.39 dB; pink noise at −20 dBFS +1.15 dB.
- **No DC**: mean 2.8e−10 (A) and 6.5e−11 (B).
- **CPU** (ns per stereo frame, 44.1 kHz, this desktop, `-O2`): defaults 97.7; saturator Off 32.0; all on with A 117.0, with B 114.8; Side mode 113.0; automation plus A ↔ B crossfades 160.2.

# DISTORT

Source: [AuxioxModules/dsp/distortion.h](../../AuxioxModules/dsp/distortion.h) · binding: [params/distortion_params.h](../../AuxioxModules/params/distortion_params.h) · used by: Calcinator ([calcinator.md](../plugins/calcinator.md), parameters #10–#52)

## What it does

DISTORT is a character distortion. Its core is a waveshaper with ten piecewise-linear transfer curves ("Characters"), each randomly perturbed by a seeded vector ("Density"). Around the core sit:
- a level-dependent **dynamics** stage that rides the drive into the shaper and compensates the level afterwards;
- an envelope-tracked **sine oscillator** that adds a tone (or ring-modulates);
- per-character pre-EQ, a three-band post-EQ and a 7-section **Temperature** tone bank;
- a fixed wet gain and clip, and a wet/dry mix.

The shaper can run 4× oversampled (HQ). The module reports the HQ latency at all times.

## Signal flow

```mermaid
flowchart LR
    X(["x (L, R)"]) --> IG["x dB(Input)<br/>(M/S: x dB(M/S In))"]
    IG --> XW["x dB(-12) = xw"]
    IG --> DRY["dry: delayed L samples"]
    XW --> DET["detector: 1 Hz HP, char. HP/LP/bell,<br/>peak env, dB, cosine curve"]
    DET --> GD(["g_dyn"])
    XW --> MUL["x g_dyn"]
    GD --> MUL
    MUL --> OSC["oscillator stage<br/>SC HP/LP, envelope, sine rotator"]
    OSC --> DRV["x dB(Drive), pre-EQ 1, pre-EQ 2"]
    DRV --> SH["shaper (plain, delayed L)<br/>or HQ 4x"]
    SH --> DC["DC blocker, start ramp"]
    DC --> DIV["/ g_dyn (delayed L)"]
    GD --> DIV
    DIV --> EQ["post-EQ: 3 bells, EQ On"]
    EQ --> TB["tone bank (Temperature)"]
    TB --> WG["x dB(trim + makeup + G_T),<br/>clip +-dB(-0.9) = wet"]
    WG --> MIX["Mix, x dB(Output)"]
    DRY --> MIX
    MIX --> LST["SC Listen crossfade"]
    LST --> PW["power crossfade with the raw delayed input"]
    PW --> Y(["y"])
```

Per processed channel (a *lane*), per sample:

1. `xu = x·dB(Input)`. In Mid or Side mode the lane is `½(L ± R)·dB(Input)·dB(M/S In)`.
2. `dry = xu` delayed by `L = latency()` samples.
3. `xw = xu · 0.25118864315095801` (−12 dB).
4. **Detector** (runs only while dynamics are audible): DC high-pass at 1 Hz → the character's detector HP → LP → bell → peak envelope with attack/release → `L_det = 20·log10(env)`. Every 8 samples, the 11-point cosine curve gives a target gain, smoothed to `g_dyn`.
5. `v = xw·g_dyn`.
6. **Oscillator stage** (runs only while Osc Blend or SC Listen is > 0): SC HP → SC LP of `v` (also kept for SC Listen) → silence gate, envelope tracker → sine frequency between the low and high limits → `v ← v + B·(gate·o − v)`.
7. `v ← v·dB(Drive)`, then pre-EQ section 1, then section 2 (the character's).
8. **Shaper**:
   - plain: the transfer curve at `v` delayed by L samples;
   - HQ: 2× up → 2× up → curve at 4× → 2× down → 2× down, from the undelayed `v`. The filters' group delay is L.
9. **DC blocker** at the character's frequency, then the **start ramp** (after a reset or power-on).
10. `÷ g_dyn`, using `1/g_dyn` delayed by L.
11. **Post-EQ**: Low, Mid and High bells, crossfaded by EQ On.
12. **Tone bank**: 7 sections whose gains scale with Temperature.
13. `wet = clip(v · dB(trim_char + makeup_char(Drive) + G_T(Temperature)), ±dB(−0.9))`.
14. `o = (Mix·wet + (1 − Mix)·dry)·dB(Output)`.
15. **SC Listen**: `o ← o + Listen·(sc_delayed/g_dyn_delayed − o)`.
16. **Power**: `y = raw_delayed + p·(o − raw_delayed)`, where `raw_delayed` is the input delayed by L with no gain.

In Mid/Side mode only one lane runs. The other component is taken from the raw delayed input and added back at the M/S decode, before step 16 (see [Stereo and Mid/Side](#stereo-and-midside)).

## Settings and parameters

`DistortionSettings` ([distortion.h:84-123](../../AuxioxModules/dsp/distortion.h#L84)), in plain units. The binding ([distortion_params.h](../../AuxioxModules/params/distortion_params.h)) declares one parameter per field in this order. `settings()` reads floats as plain values, ints as `lround(plain)` and bools as `plain ≥ 0.5`. In the mapping column, `lin` is `min + (max−min)·n` and `log` is `min·(max/min)^n`; see [module-bindings.md](module-bindings.md).

| Field (binding) | Settings member | id | Name | Range | Default | Mapping | Calcinator # |
|---|---|---|---|---|---|---|---|
| kInput | `input` | `ds_input` | Dist Input | −24 … +24 dB | 0 | lin | 10 |
| kOutput | `output` | `ds_output` | Dist Output | −24 … +24 dB | 0 | lin | 11 |
| kMix | `mix` | `ds_mix` | Dist Mix | 0 … 100 % | 100 | lin | 12 |
| kDrive | `drive` | `ds_drive` | Dist Drive | −24 … +16 dB | 0 | lin | 13 |
| kCharacter | `character` | `ds_char` | Dist Curve | 10 choices (below) | 0 SoftFold | choice | 14 |
| kDensity | `density` | `ds_density` | Dist Var | 0 … 100 % | 25 | lin | 15 |
| kRandomize | `randomize` | `ds_random` | Dist Random | Off / On, momentary | Off | bool | 16 |
| kDensLink | `driveDensityLink` | `ds_dd_link` | Var Link | Off / On | Off | bool | 17 |
| kHQ | `hq` | `ds_hq` | Dist HQ | Off / On | Off | bool | 18 |
| kTemp | `temperature` | `ds_temp` | Dist Tone | 0 … 100 % | 0 | lin | 19 |
| kDynBlend | `dynBlend` | `ds_dyn_amt` | Dyn Amount | 0 … 100 % | 0 | lin | 20 |
| kDynThresh | `dynThreshold` | `ds_dyn_thr` | Dyn Thresh | 0 … 100 % | 100 | lin | 21 |
| kDynDir | `dynDirection` | `ds_dyn_dir` | Dyn Dir | Down / Up | Down | choice | 22 |
| kDynMode | `dynMode` | `ds_dyn_mode` | Dyn Mode | Dyn / Rider | Dyn | choice | 23 |
| kFbLevel | `fbLevel` | `ds_fb_level` | Osc Level | 0 … 100 % | 100 | lin | 24 |
| kFbBlend | `fbBlend` | `ds_fb_blend` | Osc Blend | 0 … 100 % | 0 | lin | 25 |
| kFbMode | `fbMode` | `ds_fb_mode` | Osc Mode | Pitch / Freq | Pitch | choice | 26 |
| kFbLowHz | `fbLowHz` | `ds_fb_lo_hz` | Osc Low Hz | 20 … 20000 Hz | 65.41 | log | 27 |
| kFbHighHz | `fbHighHz` | `ds_fb_hi_hz` | Osc High Hz | 20 … 20000 Hz | 261.63 | log | 28 |
| kFbLowNote | `fbLowNote` | `ds_fb_lo_note` | Osc Lo Note | C … B (12) | C | choice | 29 |
| kFbHighNote | `fbHighNote` | `ds_fb_hi_note` | Osc Hi Note | C … B (12) | C | choice | 30 |
| kFbLowOct | `fbLowOct` | `ds_fb_lo_oct` | Osc Lo Oct | 0 … 8 | 2 | int | 31 |
| kFbHighOct | `fbHighOct` | `ds_fb_hi_oct` | Osc Hi Oct | 0 … 8 | 4 | int | 32 |
| kFbLink | `fbLink` | `ds_fb_link` | Osc Link | Off / On | Off | bool | 33 |
| kFbSpeed | `fbSpeed` | `ds_fb_speed` | Osc Speed | 0.1 … 100 | 50 | log | 34 |
| kFbType | `fbType` | `ds_fb_type` | Osc Type | Sine / Input | Sine | choice | 35 |
| kScHP | `scHP` | `ds_sc_hp` | Dist SC HP | 5 … 22000 Hz | 5 | log | 36 |
| kScLP | `scLP` | `ds_sc_lp` | Dist SC LP | 5 … 22000 Hz | 21000 | log | 37 |
| kScListen | `scListen` | `ds_sc_listen` | Dist Listen | Off / On | Off | bool | 38 |
| kFbSync | `fbSync` | `ds_fb_sync` | Osc Stereo | Off / Follow R / Follow L | Off | choice | 39 |
| kEqOn | `eqOn` | `ds_eq_on` | Dist EQ On | Off / On | On | bool | 40 |
| kEqLowGain | `eqLowGain` | `ds_eq_lo_db` | Dist Low dB | −12 … +12 dB | 0 | lin | 41 |
| kEqLowHz | `eqLowHz` | `ds_eq_lo_hz` | Dist Low Hz | 60 … 550 Hz | 125 | log | 42 |
| kEqLowQ | `eqLowQ` | `ds_eq_lo_q` | Dist Low Q | 0.5 … 100 | 2.5 | log | 43 |
| kEqMidGain | `eqMidGain` | `ds_eq_mid_db` | Dist Mid dB | −12 … +12 dB | 0 | lin | 44 |
| kEqMidHz | `eqMidHz` | `ds_eq_mid_hz` | Dist Mid Hz | 800 … 2500 Hz | 1000 | log | 45 |
| kEqMidQ | `eqMidQ` | `ds_eq_mid_q` | Dist Mid Q | 0.5 … 100 | 2.5 | log | 46 |
| kEqHighGain | `eqHighGain` | `ds_eq_hi_db` | Dist High dB | −12 … +12 dB | 0 | lin | 47 |
| kEqHighHz | `eqHighHz` | `ds_eq_hi_hz` | Dist High Hz | 3000 … 11000 Hz | 5000 | log | 48 |
| kEqHighQ | `eqHighQ` | `ds_eq_hi_q` | Dist High Q | 0.5 … 100 | 2.5 | log | 49 |
| kStMode | `stereoMode` | `ds_st_mode` | Dist Stereo | Stereo / Mid / Side | Stereo | choice | 50 |
| kMsGain | `msGain` | `ds_ms_gain` | Dist M/S In | −24 … +24 dB | 0 | lin | 51 |
| kOn | `enabled` | `dist_on` | Dist On | Off / On | Off | bool | 52 |

- **Character choices** (`ds_char`): SoftFold, WideSat, Gentle, Glitch, Squash, SineFold, HardClip, SqrFold, OctFuzz, Crusher. Index *i* is character *i* of the [character table](#character-table).
- **Note choices**: C, C#, D, D#, E, F, F#, G, G#, A, A#, B (0 … 11).
- **Sanitising** (`sanitize()`, [distortion.h:969-988](../../AuxioxModules/dsp/distortion.h#L969)): every float is clamped to its range above, and NaN maps to the lower bound. Ints are clamped to their index ranges.
- **Not exposed**: an SC source switch (the MPC has no side-chain input, so the detector always uses the internal signal) and the meters. Randomize is momentary: the module acts on the Off → On edge.

**Value text** (`distortion_params::format`):

| Fields | Text |
|---|---|
| Input, Output, Drive, M/S In, the three EQ gains | `"%+.1f dB"`, or "0.0 dB" when \|v\| < 0.05 |
| Dyn Amount, Osc Blend | "Off" below 0.05, else `"%.0f %"` |
| Mix, Density, Temperature, Osc Level | `"%.0f %"` |
| Dyn Thresh | `thresholdText`: the DYN law's X4 in dB, `"%.1f dB"` of `−40.9(1−u) − 7.1u`. A plugin that knows the mode passes `rider = true` to get X3, `−109(1−u) + 6u` (Calcinator does) |
| Hz fields | `text::hz`: `"%.1f Hz"` below 99.95, `"%.0f Hz"` below 999.5, `"%.2f kHz"` below 9995, else `"%.1f kHz"` |
| Q fields | `"%.2f"` below 9.995, else `"%.1f"` |
| Osc Speed | `"%.1f %"` below 9.95, else `"%.0f %"` |
| Osc Lo/Hi Oct | `"Oct %.0f"` |
| Choices, switches | the choice label, Off / On |

## Algorithm, stage by stage

### Conventions and constants

- **Precision.** Audio arrives as `float`; all filter states, coefficients, gains and the shaper run in `double`. Exceptions (stored as `float`): the latency rings `raw_`, `vRing` (pre-shaper signal), `invRing` (1/g_dyn) and `scRing` (SC Listen), and the whole HQ oversampler (taps, states, accumulators). A port that wants bit-exact output must keep these `float` casts.
- **Conversions.** `dB(x) = 10^(x/20)`; `π = 3.14159265358979323846`.
- **Fixed constants** ([distortion.h:127-141](../../AuxioxModules/dsp/distortion.h#L127)):

| Constant | Value |
|---|---|
| `kWetIn` (−12 dB) | `0.25118864315095801` |
| `kCtl` (control interval) | 8 samples |
| `kRing` | 64 |
| `kMaxPts` (curve points incl. edges) | 100 |
| `kRho` (random values per draw) | 128 |
| `kSeed0` (first seed) | `0x2545F491` |
| `kLcgMul` | `0x9E3779` |
| `kCells` (shaper index) | 2048 |
| `kSmoothMs` (parameter smoothing) | 10 |
| `kFadeMs` (power, HQ, shaper and start-ramp fades) | 10 |
| `kC0Hz` | `16.351597831287414` |
| `kK1`, `kK2` (half-band sizes) | 12, 9 (47 and 35 taps) |
| Clip ceiling | `dB(−0.9) = 0.901571137606` |

### Filters

All filters come from `design(Band, fs)` ([distortion.h:302-357](../../AuxioxModules/dsp/distortion.h#L302)): RBJ cookbook, bilinear with pre-warping, in double, normalised by `a0`. They run as direct form I:

```
y = b0·x + b1·x1 + b2·x2 − a1·y1 − a2·y2
```

- **Frequency clamp**: `f = clamp(hz, 1, 0.49·fs)`.
- **Common terms**: `w0 = 2πf/fs`, `cs = cos w0`, `sn = sin w0`.
- **Q**: `q = max(Q, 0.01)`. Low shelf, high shelf and Butterworth LP force `q = 0.70710678118654752` (slope S = 1). Then `α = sn/(2q)`.
- **Identity cases**: a gain type (bell, shelves, resonant shelves) at exactly 0 dB returns the identity section (`b0 = 1`, all others 0). Type `kNone` (an "off" filter) is also the identity.

| Type | Coefficients (before dividing by A0) |
|---|---|
| Bell (0) | `A = 10^(dB/40)`; B = `[1+αA, −2cs, 1−αA]`, A = `[1+α/A, −2cs, 1−α/A]` |
| Low-pass (3), Butterworth LP (8) | B = `[(1−cs)/2, 1−cs, (1−cs)/2]`, A = `[1+α, −2cs, 1−α]` |
| High-pass (4) | B = `[(1+cs)/2, −(1+cs), (1+cs)/2]`, A = `[1+α, −2cs, 1−α]` |
| Low shelf (1) and low resonant shelf (6) | `A = 10^(dB/40)`, `r = 2√A·α`; B0 = `A((A+1) − (A−1)cs + r)`, B1 = `2A((A−1) − (A+1)cs)`, B2 = `A((A+1) − (A−1)cs − r)`, A0 = `(A+1) + (A−1)cs + r`, A1 = `−2((A−1) + (A+1)cs)`, A2 = `(A+1) + (A−1)cs − r` |
| High shelf (2) and high resonant shelf (7) | B0 = `A((A+1) + (A−1)cs + r)`, B1 = `−2A((A−1) + (A+1)cs)`, B2 = `A((A+1) + (A−1)cs − r)`, A0 = `(A+1) − (A−1)cs + r`, A1 = `2((A−1) − (A+1)cs)`, A2 = `(A+1) − (A−1)cs − r` |
| 1st-order HP (5) | `K = tan(w0/2)`; `b0 = 1/(1+K)`, `b1 = −b0`, `a1 = (K−1)/(K+1)`, `b2 = a2 = 0` |

The resonant shelves are the shelf formulas with the given Q (Q-form α), so Q > 0.707 overshoots. The plain shelves always use S = 1, so the Q values the character table lists for them are ignored.

**Coefficient glide** (`SmBq`):
- Every filter whose coefficients can change (detector, SC, pre-EQ, post-EQ, tone bank) glides toward its target design every 8 samples: `c ← c + (t − c)·k8` for each of `b0, b1, b2, a1, a2`.
- It snaps to the target once `Σ|t − c| < 1e−10`.
- `k8 = 1 − (1 − kSm)^8`, where `kSm = 1 − exp(−1/(0.010·fs))`. At 44.1 kHz `kSm = 0.00226500469` and `k8 = 0.0179770395`.
- A section counts as *live* unless it is settled on the identity. A convex mix of two stable sections is stable, so changes do not click.

### Smoothing

- **Gains in dB** (`Gain`; Input, Output, Drive, wet gain, M/S In). Every 8 samples, at the tick:
  - `g ← gT`.
  - If the dB value is not at its target: `dB ← dB + (tdB − dB)·k8`, snapped when within 1e−6.
  - `gT = dB(dB)` and `step = (gT − g)/8`.

  Each sample then does `g ← g + step`: the linear gain ramps straight to the new tick value. Gains that move together, such as Drive and its makeup, therefore never overshoot.
- **Linear smoothers** (`Sm`; Mix, Density, Osc Level, Osc Blend, EQ On as 0/1, SC Listen as 0/1):
  - Per sample, `s ← s + (t − s)·kSm`, a 10 ms one-pole.
  - Settled at a tick when `|t − s| ≤ 1e−7·(1 + |t|)`, which snaps `s` to `t`.
- **All smoothers advance only while `smoothing_` is true.** It becomes true on every `setSettings` and false once every gain and linear smoother has settled at a tick.
- While the power fade is below 1 (start-up), `setSettings` snaps everything instead.
- **The control tick** happens at the start of every 8-sample sub-block. The counter `ctl_` carries across `process()` calls and restarts at 0 on `clearState()`. Its phase is therefore counted from the last reset, not from block boundaries.

### Stereo and Mid/Side

- **Stereo** (mode 0): L and R are two lanes with shared coefficients and separate states.
- **Mid** (1) and **Side** (2): one lane.
  - Lane input: `½(L + sgn·R)·dB(Input)·dB(M/S In)`, with `sgn = +1` for Mid and −1 for Side. The lane's dry path is the same expression on the delayed input.
  - The other component, `½(L_d − sgn·R_d)` from the raw delayed input, gets **no Input, Output or M/S In gain**.
  - Output: Mid gives `L = o + other`, `R = o − other`; Side gives `L = other + o`, `R = other − o`.
- **Changing the mode while running:**
  - The module fades out to the delayed input (10 ms).
  - It then switches, clears all lane state (`startFromOff`) and runs the start ramp, then fades back in (10 ms hold + 10 ms ramp + 10 ms fade).
  - While off it switches immediately.

### Dynamics (detector and gain ride)

Runs while `dynBlend > 0`, or while any lane's gain has not yet returned to unity (`dynRun_`, decided once per `process()` call). When it starts again, each lane's detector state is cleared and `env = 1e−7`.

Per sample, per lane:
1. **DC high-pass**, 1st-order bilinear at 1 Hz: `d = b0·xw + b1·x1 − a1·y1`.
2. **Character detector filters**: detector HP (always), then LP and bell only if live.
3. **Peak envelope**: `e = |d|`; `c = (e > env) ? c_att : c_rel`; `env = c·env + (1−c)·e`; floored at `1e−7`.
   - `c_att = exp(−1/(att_ms·0.001·fs))`, `c_rel = exp(−1/(rel_ms·0.001·fs))`, with att/rel from the character table.
4. **Gain ramp**: `g ← g + gStep` and `inv ← inv + invStep`. `inv` is written to `invRing` for the delayed division.

At each 8-sample tick, per lane ([distortion.h:1213-1226](../../AuxioxModules/dsp/distortion.h#L1213)):

```
L      = 20·log10(env)
t      = (dynScale == 0) ? 0 : dynScale · curve(X, L)                     // dB
gDb    = gDb + (t − gDb)·k8;  if |t − gDb| < 1e−6: gDb = t
gT     = (gDb == 0) ? 1 : dB(gDb);   invT = 1/gT
gStep  = (gT − g)/8;  invStep = (invT − inv)/8                            // after g = old gT, inv = old invT
```

- **Scale**:
  - `dynScale = (Blend/100)·1` in **Down**.
  - `dynScale = (Blend/100)·(−ratio/100)` in **Up**, where `ratio` is the character's `r_dyn` (Dyn law) or `r_rider` (Rider law).
- **Curve** ([distortion.h:489-512](../../AuxioxModules/dsp/distortion.h#L489)): 11 breakpoints.
  - `X = [−140, −140, −54.5, −42.2, X4, −7.1, −7.1, −2.8, 1.5, 5.8, 5.8]` dBFS.
  - `Y = [−120, −120, −120, −120, 0, 0, 0, 0, 0, 0, 0]` dB.
  - `L` is clamped to [−140, 6].
  - The first segment `i` with `X_i ≤ L ≤ X_{i+1}` is used. If `Y_i == Y_{i+1}` the value is `Y_i`; else `μ = (L − X_i)/max(X_{i+1} − X_i, 1e−12)`, `μ2 = (1 − cos πμ)/2` and `y = Y_i(1 − μ2) + Y_{i+1}μ2`.
  - Outside every segment, the end value is held.
  - The curve is evaluated directly; there is no lookup table.
- **Threshold laws**, `u = Threshold/100`:
  - **Dyn** law: `X4 = −40.9(1−u) − 7.1u`. `setSettings` updates it only while the law is Dyn, so it keeps its last value under Rider.
  - **Rider** law also sets `X3 = −109(1−u) + 6u` and `X2 = −139(1−u) − 25u`, keeping X4.
  - The search takes the first matching segment, so a non-monotonic X sequence (Rider at high u) is handled.
- **Where the gain is applied** (both directions use the same gain-ride path):
  - core input `v = xw·g_dyn`;
  - core output `÷ g_dyn`, using `invRing` delayed by L so it lines up with the shaper delay.
- **Reference values** (Down, Blend 100, Threshold 100): `g(−60 dBFS) = −120 dB`, `g(−25) = −61.9 dB`, `g(−12) = −5.7 dB`, `g(−7.1) = 0`. Up, character 0, Dyn law: up to +30.84 dB. Up with the Rider law (ratio 80): +96 dB.

### Oscillator stage (envelope-tracked sine)

Runs while Osc Blend's target or current value is > 0 (`fbRun_`). The SC filters also run while SC Listen is > 0 (`scRun_`). When either starts, its state is cleared: `a = M = m = 0`, `gate = 1`, `quiet = 0`, `re = 1`, `im = 0`, and the SC filter states are zeroed.

Per sample, per lane, with `v` the core input after `g_dyn`:

```
s = LP_scLP( HP_scHP(v) )                      // RBJ HP / LP, Q 0.5; s → scRing (SC Listen)
if |s| < 1e−6:  if quiet < hold: quiet++ ; elif gate > 1e−9: gate *= decay ; else gate = 0
else:           quiet = 0; gate = 1
a += (|s| − a)·kEnv
M = (a > M) ? a : M + (a − M)·kFollow
m = (a < m) ? a : m + (a − m)·kFollow
(re, im) = (re·cw − im·sw, re·sw + im·cw);  k = 2 − (re² + im²);  re *= k; im *= k
o = im;  if Type == Input: o *= v
o = clamp(o·Level/100, −1, 1)                  // Level smoothed
v = v + (gate·o − v)·Blend/100                  // Blend smoothed
```

- **Silence gate**: `hold = lround(0.050·fs)` (2205 samples at 44.1 kHz); `decay = 10^(−3/(0.100·fs))`, i.e. −60 dB in 100 ms.
- **Envelope speed**: `kEnv = 1 − exp(−1/(T·0.001·fs))` with `T = 100/Speed` ms. Speed 100 gives 1 ms, 50 gives 2 ms, 0.1 gives 1000 ms.
- **Min/max followers**: `kFollow = 1 − exp(−1/(0.5·fs))`, a 0.5 s time constant.
- **Frequency**, at each tick ([distortion.h:1227-1245](../../AuxioxModules/dsp/distortion.h#L1227)):

  ```
  h = (M − m)/2;  c = m + h;  n = (a − c)/(1e−4 + h)
  v01 = (n < −1) ? 0 : (min(n, 1) + 1)/2
  f = clamp(f_lo + v01·(f_hi − f_lo), 20, 20000)        // linear in Hz
  Osc Stereo: Follow R → f_L = f_R;  Follow L → f_R = f_L   (stereo mode only)
  cw = cos(2πf/fs);  sw = sin(2πf/fs)
  ```

- **Range**, in octaves above C0:
  - Pitch mode: `lo = oct_lo + note_lo/12`.
  - Freq mode: `lo = log2(f_lo/16.351597831287414)`.
  - High end likewise.
  - With **Osc Link** on: `lo' = lo + (hi − hi_anchor)`, `hi' = hi + (lo − lo_anchor)`. The anchors are taken when the link is engaged, when the mode changes while linked, and in `prepare` and `reset`.
  - `f_lo = clamp(16.3516…·2^lo', 20, 20000)`, and `f_hi` likewise.

### Drive and pre-EQ

- `v ← v·g_drive`, where `g_drive = dB(Drive)` through the dB smoother.
- Then the character's **pre-EQ section 1, then section 2**.
- The result is written to `vRing` as `float`.

### The shaper

**Curves** (`buildCurve`, [distortion.h:523-593](../../AuxioxModules/dsp/distortion.h#L523)). Each character's curve is built once in `prepare()` from its breakpoint tables:

- **X grids**, with `C_k(A) = −A·cos(π(k+1)/96)`:
  - T0, T1, T2, T8: `[C_0 … C_94, C_94, A]`, with A = 0.1, 0.19912, 0.14454 and 0.098855.
  - T3, T4: `[−A, C_0, C_0, C_1, C_1, C_2 … C_93]`, with A = 0.1 and 0.084472.
  - T5: `[−A, C_0, C_0, C_1 … C_94]`, with A = 0.12046.
  - T6: `x_i = −1 + 0.1i`, i = 0…20, with `y = −0.12` for i < 9, −0.10 at 9, 0 at 10, 0.10 at 11 and 0.12 for i ≥ 12.
  - T7: the explicit `kT7X`.
  - T9 (staircase): −0.0078 × 3; then −0.0072, −0.0065, −0.0059, −0.0052, −0.0046, −0.0039, −0.0033, −0.0026, −0.0020, −0.0013, −0.0007, each × 4; then 0 × 4; then the same levels positive, rising, each × 4.
- **Y tables** `kT0Y … kT9Y` ([distortion.h:148-267](../../AuxioxModules/dsp/distortion.h#L148)) hold the breakpoint values. Copy them verbatim.
- **Assembly**:
  - `x' = x_t·dB(Xg)` and `y' = P·y_t·dB(Yg)`.
  - With *edge* on, `(−1, −P)` is prepended and `(Xe, +P)` appended.
  - Point counts: 99 for characters 0, 2, 3, 4, 5, 7 and 8; 97 for 1; 23 for 6; 95 for 9.
- **Density subset** (NP):
  - With `m` points, every point is perturbed if `NP ≥ m`.
  - Otherwise `lim = min(NP − 4, m)` and `step = m / max(lim, 1) + 2` (integer division), and point *k* is perturbed if `k ∈ {0, 1, m−2, m−1}` or `k % step == 0`.
  - Result: char 0 perturbs {0, 1, 18, 36, 54, 72, 90, 97, 98}; char 1 {0, 1, 50, 95, 96}; char 2 every 7th; char 3 every 3rd; char 4 every 11th; char 5 every 6th; char 6 {0, 1, 9, 18, 21, 22}; chars 7, 8 and 9 every point.

**Random vector** (`drawRho`, [distortion.h:991-1000](../../AuxioxModules/dsp/distortion.h#L991)):

```
s = seed
for k in 0..127:  s = s·0x9E3779 + 1  (uint32 wrap);  ρ_k = (int32)s / 2147483648.0
lcg = s
```

- **First seed** `0x2545F491` (625341585). From it, ρ_0 = −0.819526727, ρ_1 = 0.331975726, ρ_2 = −0.546980990, ρ_3 = 0.828574868.
- **Randomize**, on its rising edge: `seed = lcg; drawRho(seed)`. The new seed is the generator state after the previous draw.
- **`setRandomSeed(seed)`** redraws from a given seed. **`randomSeed()`** returns the seed of the current vector.
- **Perturbation direction**: point *k* gets `pert_k = P·ρ_k` if *k* is in the subset, else 0.

**Evaluation** (`Shaper`, [distortion.h:601-653](../../AuxioxModules/dsp/distortion.h#L601)):
- **Segments.** The curve with `n` points becomes `n + 1` segments:
  - Segment 0 holds `y_0 + d·pert_0` below `x'_0`.
  - Segment *k* (1 … n−1) is the line from point k−1 to point k.
  - Segment *n* holds the last value above `x'_{n−1}`.
  - A repeated X gives an empty segment, so the later point wins: the search advances while `x ≥ start[s+1]`.
- **Value at x**, with `d = Density_eff/100` (smoothed per sample):

  ```
  x = clamp(x, −1, +1)   (NaN → −1);   if x == 0: return 0
  value = yb[s] + d·yp[s] + (x − x0[s])·(sb[s] + d·sp[s])  −  (offB + d·offP)
  ```

  `yb`, `sb` (base) and `yp`, `sp` (perturbation) are the segment's start values and slopes. `offB + d·offP` is the curve's value at x = 0, subtracted so small signals keep full precision.
- **Index.** A 2048-cell index over [−1, 1] gives a starting segment, so each lookup takes one table read and a step or two. Any exact segment search gives the same result.
- **No table.** The curve is evaluated exactly, not through a 32768-point lookup table.
- **Effective density** with Var Link on: `Density_eff = clamp(Density + 2.5·(Drive − Drive_anchor), 0, 100)`. The anchor is Drive at the moment the link was engaged, or at `prepare`/`reset`. 2.5 % per dB equals "the same normalised delta", because Drive spans 40 dB.

**Curve changes.**
- A Character change or Randomize marks a rebuild as pending.
- At the start of the next `process()` call (if no fade is running), the other shaper slot is built with the wanted character and the current ρ. The effective character switches at once, so its detector, pre-EQ and tone filters and its wet gain retarget and glide.
- The output crossfades linearly over 10 ms: `y = y_old + (y_new − y_old)·xf`, with `xf += 1/(0.010·fs)` per sample.
- A change that arrives during a fade waits for it to finish.

**Plain path**: `y = shape(vRing[w − L])`. The plain shaper sees the signal delayed by the HQ latency, so plain and HQ line up.

### HQ oversampling

Two cascaded polyphase half-band stages: a 47-tap FIR (`kHb1`, K = 12) and a 35-tap FIR (`kHb2`, K = 9).
- Kaiser designs with stop bands ≥ 90 dB (measured −92.8 and −96.3 dB).
- Each array holds the 2K even-indexed taps; the centre tap is 0.5 and the other odd taps are 0.
- Taps, states and accumulators are `float`.
- Dot products use four partial sums (`a[k] += g[i+k]·h[i+k]` for i stepping by 4, a scalar tail into `a[0]`, then `(a0 + a1) + (a2 + a3)`).

```
HbUp<K>::run(g, x) → (e, o):   window h = last 2K inputs, oldest first
    e = 2 · dot(g, h);   o = h[K]                      // FIR branch, centre-tap branch (delay K−1)
HbDown<K>::run(g, a, b, d) → y:
    y = dot(g, last 2K values of a) + 0.5 · b[now − d]
```

Per base-rate sample, with `S(·)` the shaper (double, cast to float):
- **fs ≤ 50 kHz (4×)**:

  ```
  (e1, o1) = up1(v)
  (e2, o2) = up2(e1);  w0 = dn2(S(e2), S(o2), d = 9)
  (e2, o2) = up2(o1);  w1 = dn2(S(e2), S(o2), d = 9)
  y_hq     = dn1(w1, w0, d = 11)
  ```

- **fs > 50 kHz (2×)**: `y_hq = dn1(S(e1), S(o1), d = 12)`.
- **Latency**: 31 samples (4×), `2·12 + 9 − 2`; 23 samples (2×), `2·12 − 1`.
- **Switching HQ on**:
  - The oversampler states are cleared and warmed for `2L + 16` samples.
  - Then `hqMix` ramps from 0 to 1 over 10 ms; `y = y_plain + (y_hq − y_plain)·hqMix`.
  - Switching off ramps back and stops the oversampler once it reaches 0.
  - The plain shaper is skipped while `hqMix = 1`.

### DC blocker, start ramp, ÷ g_dyn

```
yy = y − x1 + R·y1,   R = exp(−2π·dcHz/fs)     (dcHz from the character table)
if ramping: yy *= w,  w = 0 while r ≤ 1, r − 1 while 1 < r < 2, 1 at r = 2;  r += 1/(0.010·fs) per sample
yy *= invRing[w − L]                               // 1/g_dyn, delayed
```

The ramp counter `r` restarts at 0 in `clearState()` (prepare, reset, power-on from off, stereo-mode change). The wet path is therefore silent for 10 ms, then fades in over 10 ms. During those 20 ms the output at Mix 100 % is near silence, unless the module is fading in from off, in which case the delayed input is heard.

### Post-EQ

- Three RBJ bells: Low (60–550 Hz), Mid (800–2500 Hz), High (3000–11000 Hz), each ±12 dB, Q 0.5–100.
- They run in series: `e = bell_H(bell_M(bell_L(v)))`, then `v ← v + (e − v)·eqMix`, where `eqMix` is EQ On smoothed to 0…1.
- The fixed 0 dB band is the identity and is not computed.
- **Skipping**: the stage is skipped while every band is the settled identity or EQ On is off and settled. When it starts again, each band's state is set to `x1 = y1 = h1`, `x2 = y2 = h2` from the input history, which is the exact state of an identity filter.

### Tone bank (Temperature)

`v_T = Temperature/100`. Seven sections in series. Band B4 is 0 dB and is left out.

| # | Type | Frequency | Q | Gain |
|---|---|---|---|---|
| A1 | Low shelf (S = 1) | 90 Hz | (a1q unused) | +6·v_T |
| A2 | Bell | 590 Hz | 0.5 | −17·v_T |
| A3 | Bell | 1500 Hz | a3q | −4.2·v_T |
| A4 | a4type (high resonant shelf, or plain high shelf for chars 2 and 6) | a4hz | a4q | −7.6·v_T |
| B1 | Low resonant shelf | b1hz | 7 | −9.63·v_T |
| B2 | Low resonant shelf | 33 Hz | 7 | −10.55·v_T |
| B3 | High resonant shelf | b3hz | 0.75 | −2.3·v_T |

- All sections are the identity at `v_T = 0`. The bank runs only while a section is live.
- Its input history is kept for a seamless restart, as for the post-EQ.

### Wet gain, mix, output, listen, power

```
wetDb = trim_char + makeup_char(Drive) + G_T(Temperature)        // target of a dB smoother
wet   = clamp(v · g_wet, −0.901571137606, +0.901571137606)
o     = (mix·wet + (1 − mix)·dry) · g_out
o     = o + listen·(scRing[w − L]·invRing[w − L] − o)           // SC Listen, smoothed 0/1
out   = p ≥ 1 ? o : (p ≤ 0 ? raw[w − L] : raw[w − L] + (o − raw[w − L])·p)
```

- **Makeup and G_T**:
  - `makeup_char(Drive)` interpolates piecewise-linearly over Drive = [−24, −14, 0, 6, 16] (the character's five values), holding the end values outside.
  - `G_T(T)` interpolates over [0, 25, 50, 75, 100] → [0, 6.4, 10, 16, 17] dB.
- **Wet gain at Drive 0, Temperature 0**, per character 0 … 9: +10.3, −2.8, +7.1, −7.1, +6.7, −1.6, −5.7, −16.1, −13.2, −10.7 dB.
- **SC Listen** crossfades the output, after the Output gain, to the delayed SC signal divided by `g_dyn` (like the wet path). Output and Mix therefore do not scale the Listen signal.
- **Power** `p` moves by `1/(0.010·fs)` per sample:
  - toward 1 while on, but only after the start ramp has finished;
  - toward 0 when off.
  - At 0 the module stops computing and becomes a pure delay of the raw input (`bypass()`), bit-exact.
- **Switching on from fully off** (`startFromOff`):
  - completes a pending curve, clears all lane state and snaps all smoothers;
  - runs the 10 ms + 10 ms start ramp with `p = 0` (the delayed input is heard);
  - then fades `p` in over 10 ms.

### Character table

From `kChars` ([distortion.h:419-450](../../AuxioxModules/dsp/distortion.h#L419)).

- **Filters**: the detector HP and LP are RBJ with Q 0.7071. Pre-EQ shelves are S = 1, so their Q is not used. "off" is the identity.
- **Makeup** is in dB at Drive −24, −14, 0, 6, 16.
- **Tone-bank values** are the A3 Q, the A4 frequency / type / Q, and the B1 and B3 frequencies (A1 Q is unused).
- **Abbreviations**: LS low shelf, HS high shelf, LRS low resonant shelf, HRS high resonant shelf. For the edge column, "on (Xe)" means the edge points `(−1, −P)` and `(Xe, P)`.

| # | Label | Curve | P | Xg dB | Yg dB | Edge (Xe) | DC Hz | Det HP / LP / bell | Att / Rel ms | Pre 1 | Pre 2 | Trim dB | r_dyn % | r_rider % | NP | Makeup dB | A3 Q | A4 | B1 Hz | B3 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | SoftFold (Soft inverting fold) | T0 | −1 | 0 | 0 | on (1.0) | 30 | 60 / off / off | 0.01 / 170 | LS 890 Hz −3 | HS 11 kHz −3 | 23.7 | 25.7 | 80 | 10 | 9, 2, −13.4, −18.6, −28 | 3.67 | HRS 4851 Q 0.74 | 48 | 3100 |
| 1 | WideSat (Wide inverting sat) | T1 | −1 | −7.8 | 0 | off | 30 | 60 / 4192 / bell 678.7 Hz Q 3.5 +39.8 dB | 0.01 / 170 | LS 890 −3 | HS 11 kHz −3 | 13.5 | 30.0 | 80 | 6 | 15.3, 6, −16.3, −15.4, −25 | 3.67 | HRS 4187 Q 0.74 | 48 | 3100 |
| 2 | Gentle (Gentle inverting sat) | T2 | +1 | 0 | 0 | on (1.0) | 40 | 50 / off / off | 0.01 / 170 | LS 80 −3 | HS 11 kHz −3 | 23.4 | 31.9 | **30** | 21 | 12, 2.5, −16.3, −18.5, −31 | 3.67 | HS 4851 (S = 1) | 48 | 3100 |
| 3 | Glitch (Glitch-edge fold) | T3 | −1 | 0 | +3.1 | on (0.82) | 5.5 | 50 / 7027 / off | 0.01 / 170 | LS 40 −3 | HS 8 kHz −3 | −7.9 | 20.0 | 80 | 95 | 29, 18, 0.8, −2.5, −6.6 | 3.67 | HRS 4187 Q 0.74 | 43 | 3100 |
| 4 | Squash (Noisy squash) | T4 | −1 | 0 | 0 | on (1.0) | 30 | 60 / off / off | 0.01 / 170 | LS 100.4 −3 | HS 6886 −3 | 8.1 | 22.9 | 80 | 15 | 17.5, 10.2, −1.4, −7, −12.2 | 3.67 | HRS 4187 Q 0.74 | 48 | 3103.3 |
| 5 | SineFold (Sine multi-fold) | T5 | +1 | 0 | 0 | on (0.82) | 5.5 | 60 / 7027 / off | 0.39 / 340 | LS 40 −3 | HS 8 kHz −3 | −3.1 | 30.0 | 80 | 25 | 25.4, 16.4, 1.5, −4, −8.5 | 3.67 | HRS 4187 Q 0.74 | 43 | 3100 |
| 6 | HardClip (Hard clipper) | T6 | +1 | −37.3 | 0 | on (1.0) | 40 | 60 / off / off | 0.6 / 170 | LS 80 −3 | HS 11 kHz −3 | 12.8 | 30.0 | 80 | 7 | −10, −15, −18.5, −17.5, −19 | 3.67 | HS 4851 (S = 1) | 48 | 3100 |
| 7 | SqrFold (Square multi-fold) | T7 | +1 | +1.4 | 0 | on (1.0) | 28.9 | 60 / 7979 / off | 0.01 / 170 | Bell 8276 Hz Q 7 −11 | HS 11 kHz −3 | 12.9 | 50.0 | 80 | 1000 | −6, −17.6, −29, −29.4, −32 | **3.87** | HRS 4851 Q 0.74 | 48 | 3100 |
| 8 | OctFuzz (Octave-fuzz fold) | T8 | +1 | +5.5 | 0 | on (1.0) | 5.5 | 60 / 7027 / off | 0.01 / 100 | LS 40 −3 | HS 8 kHz −3 | 13.8 | 30.0 | 80 | 1000 | −8, −18.5, −27, −28, −32.4 | 3.67 | HRS 4187 Q 0.74 | 43 | 3100 |
| 9 | Crusher (Bit-ladder crusher) | T9 | −1 | +48 | +5 | off | 20 | 60 / 4393 / off | 0.01 / 170 | LRS 215.6 Hz Q 0.5 −12 | HS 2003.6 −12 | 9.0 | 30.8 | 80 | 1000 | −20, −20.5, −19.7, −20, −20.6 | 3.67 | HRS 5000 Q 0.74 | 48 | 3100 |

### Which sections run (once per `process()` call)

`blockFlags()` ([distortion.h:1152-1191](../../AuxioxModules/dsp/distortion.h#L1152)) decides per call which sections run:

| Section | Runs while |
|---|---|
| Dynamics | `dynBlend > 0` or a lane's gain ≠ unity |
| Oscillator | Osc Blend (target or current) > 0 |
| SC filters | Osc Blend or SC Listen > 0 |
| Post-EQ | a band is live and EQ On (target or current) > 0 |
| Tone bank | a section is live |
| HQ | starts when `hq` is on |

Skipped sections are exactly the identity, so the output is the same. The detector restarts from a cleared state, and the EQ and tone bank restart from their input history.

## Sample rate, block size, latency

- **Latency** `latency()` = the HQ group delay, reported **always**, whether HQ or power is on or off:
  - **31** samples at fs ≤ 50 kHz (4× HQ);
  - **23** above (2× HQ, so the shaper still runs at 176.4–192 kHz).
- **Aligned paths.** The plain shaper path, the dry path, SC Listen, the `1/g_dyn` divisor and the bypass all read the same delay, so switching HQ changes no timing.
- **Sample rates.** Every filter, time constant and fade is designed from Hz and ms, so the module behaves the same from 44.1 to 96 kHz; it is tested at 44.1, 48, 88.2 and 96 kHz. Above 50 kHz the HQ factor halves, so aliasing differs.
- **Block size.** `process(left, right, n)` accepts any `n`. The module runs in sub-blocks of at most 8 frames between control ticks, with the tick phase carried across calls. `maxBlockSize` is not used, and nothing is allocated.
- **Decision timing.** The run decisions above and pending curve rebuilds are taken at the start of each `process()` call. A port that wants bit-exact output must call `process` with the same partition. Calcinator calls it in chunks of at most 512 frames inside each host block, and calls `setSettings` only at host-block starts when a DISTORT parameter moved.

## State and reset

- **`prepare(fs, maxBlock)`**:
  - computes all constants, builds the ten curves and draws ρ from the current seed (`kSeed0` at first);
  - builds the shaper at once, sets X4 from the threshold and anchors the links;
  - designs all filters and clears all state;
  - if enabled, starts from off (start ramp, then power fade).
- **`setSettings(s)`**: sanitises the settings, then acts on rising edges (Randomize, Var Link, Osc Link) and character or mode changes, and retargets the smoothers.
- **`reset()`** (after a program or state load):
  - completes a pending curve;
  - recomputes X4 from the threshold and re-anchors both links;
  - clears the bypass ring and all lane state, and snaps all smoothers;
  - sets `power = enabled` with no fade.
  - The start ramp runs, because `clearState()` sets `r = 0`.
- **Random curve**: `randomSeed()` / `setRandomSeed()` let a plugin keep the curve in its state. Call `setRandomSeed` before `reset()`; Calcinator does this from its extra state.
- **Read-outs** (tests and displays): `activeCharacter`, `effectiveDensity`, `rangeLowHz` / `rangeHighHz`, `dynGainDb(lane)`, `oscHz(lane)`, `oscGate(lane)`, `wetGainDb`, `dynBreakpoints`, `shaperCurve(x)`.

## Design notes

The header lists these ([distortion.h:30-67](../../AuxioxModules/dsp/distortion.h#L30)); the tests confirm them:

| Item | Code | Why |
|---|---|---|
| Latency | 31 / 23 samples always, HQ on or off | Constant latency (MODULES.md); the plain path is delayed to match |
| Dynamics direction | Both Up and Down use the gain ride (`×g_dyn` in, `÷g_dyn` out) | A crossfade path `k·xw + (1−k)·core` cannot act with the Up curve (`g_dyn ≥ 1` gives k = 0); the gain ride gives quiet signals +30.8 dB more drive in Up mode (character 0, Dyn law) |
| Dynamics curve | Cosine curve evaluated directly every 8 samples | The same curve as a 16384-point table, without table error, and no rebuild on the audio thread |
| Shaper curve | Exact piecewise-linear evaluation through a 2048-cell segment index; the value at x = 0 subtracted; double precision | Cache-friendly on the MPC (a 32768-point table would miss the 32 KB L1 cache, and would differ only within 1/16384 of each breakpoint); small-signal precision for the Down path's `÷g_dyn` (up to +120 dB) |
| Shaper start ramp | The wet is multiplied by the ramp weight `w` (held at 0 for 10 ms, then faded in over 10 ms), so the ramp starts from silence | |
| Plain shelves | Shelf types 1 and 2 use S = 1; the Qs listed for them in the character table are unused | |
| Post-EQ fixed band and tone band B4 (0 dB) | Not computed | Identities |
| Random vector | `s ← s·0x9E3779 + 1` (32-bit), `ρ = (int32)s / 2^31` (s read as signed, so ρ ∈ [−1, 1)); the first seed is fixed at `0x2545F491` | Signed 32-bit scaling; a fixed first seed makes renders repeatable |
| Drive/Density link | +2.5 % Density per dB of Drive since the link was engaged, clamped 0–100 | The same normalised change on both: Drive spans 40 dB |
| Low/High link | Both ends move by the same interval in octaves when either moves; anchors at engage, mode change and reset | DSP-level link: a module cannot move another parameter |
| Rider X4 | Rider keeps X4 from the last Dyn-mode threshold; `reset()` derives X4 from the current threshold | No history after a state load |
| SC Listen | Crossfaded by a smoothed Listen and divided by `g_dyn` | In Up mode the raw SC signal is up to +120 dB hot |
| External side-chain | Not exposed; the detector always uses the core input | The MPC has no side-chain input |
| Sample rates | Works to 96 kHz; HQ is 2× above 50 kHz | Designed from Hz and ms |
| Biquad coefficient smoothing | One-pole glide of each coefficient every 8 samples, 10 ms | A convex mix of stable sections is stable |
| HQ aliasing (5 kHz, Drive +16) | Below −80 dBc at −30 dBFS (plain −80.6, HQ −89.2 dBc, character 0, 48 kHz); at −6 dBFS HQ lowers aliasing by 5–14 dB per character but stays above −80 dBc | The shaper's corners create harmonics above 4 fs that fold inside the oversampled domain |

## Porting notes

- **Transcribe, don't redesign.** Use `design()`, the direct-form-I `run()`, the coefficient glide, the dB gain ramps and the half-band classes as written. A framework oversampler or filter class changes the sound (see [porting.md](../porting.md)).
- **Keep the `float` points**: the latency rings, `vRing`, `invRing`, `scRing`, and the HQ oversampler with its four-partial-sum dot product. Everything else is `double`. No fast-math.
- **Keep the seed.** The Init sound depends on ρ drawn from `0x2545F491` (Density 25 % perturbs the curve). Save `randomSeed()` with the plugin state and restore it before `reset()`.
- **Keep the timing structure**: the 8-sample control tick counted from the last reset, the per-`process()` run decisions, and `setSettings` only at block starts. For bit-exact output, process in the same chunks: at most 512 frames per call inside each host block, as Calcinator does.
- **Mid/Side**: Input, Output and M/S In apply only to the processed component; the other passes raw and delayed. CONSOLE treats this differently, see [console.md](console.md).
- **After every reset** the wet path is silent for 10 ms and fades in over 10 ms. A null test must start each render from a reset, as the reference renders do.
- **Momentary Randomize**: act on the rising edge only. Holding it does nothing.
- **Above 50 kHz** the latency is 23 samples and HQ runs at 2×. Report `latency()` after `prepare()`.

## Tests

[AuxioxModules/tests/distortion_test.cpp](../../AuxioxModules/tests/distortion_test.cpp). Build and run from the SDK root:

```
c++ -std=c++17 -O2 -Wall -Wextra -Iframework plugins/AuxioxModules/tests/distortion_test.cpp -o /tmp/distortion_test && /tmp/distortion_test
```

Run for this document: **52 passed, 0 failed**. Measured values:

- **Binding**: 43 fields; ids and names unique, ≤ 12 characters; defaults equal the Settings defaults; every field maps to one member.
- **Latency**: 31 at 44.1 and 48 kHz, 23 at 88.2 and 96 kHz.
  - The measured wet delay is 31.08 / 31 (plain and HQ) and 23.24 / 23 at 96 kHz.
  - The HQ and plain paths are aligned to −68.8 dB.
- **Off and unity**: Off equals the delayed input, bit-exact. Mix 0 % equals the delayed input exactly.
- **Click-free switching** (each within its bound): power, HQ, Character, stereo mode, EQ On, Listen, Drive jumps.
- **Start ramp**: held 0, then 0.902 after 20 ms.
- **Shaper statics** equal the test's independently rebuilt curves after Xg, Yg, edge, density and polarity, with max error < 1e−9.
- **Wet gain** equals trim + makeup + G_T (e.g. 10.30, 3.65, −4.60, 10.80, 40.65 dB).
- **Dynamics**:
  - Down: g(−60) −120.0, g(−25) −61.9 and g(−12) −5.7 dB, as expected; level-compensated (0.00 dB).
  - Up (character 0): +30.84 dB. Rider: +96 dB.
  - Threshold laws: X4 −17.24; Rider X3 −42.20, X2 −54.50.
- **Temperature 100** equals the tone-bank product + 17 dB, within 0.1 dB.
- **Oscillator**: tracks f_lo → f_hi (onset 998 Hz, then 101 Hz) and fades after silence (−600 dB). The Input type is audible.
- **HQ filters**: stop bands −92.8 and −96.3 dB.
- **HQ aliasing**: at −30 dBFS, plain −80.6 and HQ −89.2 dBc. At −6 dBFS, plain / HQ dBc per character: 0: −18/−30, 1: −11/−24, 2: −13/−26, 3: −8/−22, 4: −16/−29, 5: −10/−23, 6: −25/−37, 7: −8/−22, 8: −12/−17, 9: 17/3.
- **Links**: Drive/Density gives 45.0, 0.0, 60.0, 50.0, 55.0. Low/High gives 200–800 → 400–1600 Hz, and Pitch C3 gives 130.81–523.25 Hz.
- **Pitch defaults**: 65.41 and 261.63 Hz.
- **Randomize** and `setRandomSeed` restore the exact curve.
- **Mid/Side** pass the other component unchanged.
- **Follow R**: difference 0 Hz.
- **Levels on vs off at defaults**: pink −18 +1.4 dB, pink −6 −3.1 dB, drums −0.9 dB, tones +0.1 dB.
- **Clean output**: no DC; silence in gives silence out; levels within 0.5 dB from 44.1 to 96 kHz.
- **Robustness**: finite with random settings and blocks of 1–512.
- **CPU** (ns per stereo frame, this desktop, `-O2`): defaults 21.6, HQ 63.3, worst without HQ 64.6, worst with HQ 108.9, Mid + HQ 35.2, off 0.6, worst HQ at 96 kHz 78.0.

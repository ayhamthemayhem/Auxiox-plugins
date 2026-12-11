# HARMONICS (DENSIFY)

Source: [AuxioxModules/dsp/densify.h](../../AuxioxModules/dsp/densify.h) · binding: none (no `params/` header; the parameters are declared in [Azoth.cpp](../../Azoth/src/Azoth.cpp#L187), #19–#35) · used by: [Azoth](../plugins/azoth.md) (shown on screen as HARMONICS)

"DENSIFY" is the module's working name in the code; on screen it is HARMONICS.

## What it does

A fixed stereo chain for low end, harmonics and punch, driven by 16 controls through piecewise-linear "link laws": a −8.5 dB pre-trim and input gain, a 20 Hz high-pass, a 5-band level-normalised harmonic exciter with per-band width, a psychoacoustic bass-harmonics generator, an 8 kHz shelf, a 4-band Linkwitz-Riley split in which only the mid band compresses, a body trim, a second 20 Hz high-pass, a low makeup gain, a drive ("Pusher"), and a 64-sample look-ahead output stage that hard-clips or limits at −0.1 dBFS. Four section switches crossfade their stages; a module power switch crossfades the whole module against a 64-sample delay. All internal processing is double precision.

## Signal flow

```mermaid
flowchart LR
    IN(["in L/R"]) --> PT["pre-trim −8.5 dB<br/>× Input"] --> HP1["HPF 20 Hz, Q 1"]
    HP1 --> EXC["Exciter: 5-band split,<br/>width C/D, synth path"] --> XM{"Exciter In<br/>10 ms"}
    HP1 --> XM
    XM --> BAS["Bass harmonics<br/>all-pass split, Chebyshev"] --> XL{"Bass In<br/>10 ms"}
    XM --> XL
    XL --> SHF["8 kHz shelf"] --> XH{"High In<br/>10 ms"}
    XL --> XH
    XH --> MB["LR4 4-band tree<br/>mid comp, band gains,<br/>bell 5003 Hz +1 dB"]
    MB --> TRIM["× body trim<br/>HPF 20 Hz, Q 1<br/>× low makeup × Pusher"]
    TRIM --> LA["64-sample delay"] --> OS["Clip / Limit at −0.1 dBFS<br/>10 ms mode crossfade<br/>× Output"]
    TRIM -->|peak| GC["look-ahead limiter gain<br/>sliding min + box average"] --> OS
    OS --> PW{"power<br/>30 ms linear"}
    IN --> DLY["dry delay 64"] --> PW
    PW --> O(["out L/R"])
```

Stages in order, per sample ([densify.h:444](../../AuxioxModules/dsp/densify.h#L444)), numbered as in the chain diagram at the top of [densify.h](../../AuxioxModules/dsp/densify.h#L7):

0. Pre-trim, fixed −8.5 dB (`0.37583740428844414`).
1. Input gain (Harm Input).
2. Subsonic high-pass #1: 20 Hz, 2nd order, Q 1.0.
3. Harmonic exciter (Exciter, Exc Attack, Exc Width; Exciter In crossfade).
4. Bass harmonics (Bass Amount, Bass Freq; Bass In crossfade).
5. 8 kHz high shelf (High Shelf; High In crossfade).
6. Multiband: LR4 4-band tree, mid band compressor (Mid Comp), Presence and High band gains, a fixed +1 dB bell at 5003 Hz.
7. Body trim (Mid Comp; Mid In).
8. Subsonic high-pass #2: 20 Hz, Q 1.0.
9. Low makeup (Bass Amount law; always active).
10. Pusher drive (Clip Drive).
11. Output stage: 64-sample look-ahead; hard clip or look-ahead limiter at −0.1 dBFS (Clip Mode).
12. Output gain (Harm Output).

Then the module power crossfade against the input delayed by 64 samples.

A control-rate update runs every 32 samples (`kCtrl`) before the sample that starts the period.

## Settings and parameters

`DensifySettings` ([densify.h:43](../../AuxioxModules/dsp/densify.h#L43)) holds plain values. Azoth fills it in `pollParameters()` ([Azoth.cpp:499](../../Azoth/src/Azoth.cpp#L499)). All Azoth mappings are linear (`p = min + (max − min)·n`) except the choices and bools.

| Field | Default | Module control | Azoth parameter (index, id, name) | Range | Azoth value text |
|---|---|---|---|---|---|
| `enabled` | false | (module power) | 19 `densify_on` Harmonics | bool | On / Off |
| `input` | 0 dB | Input | 20 `dn_input` Harm Input | −24 … +24 dB | `%+.1f dB` |
| `lowOn` | true | Low In | 21 `dn_low_on` Bass In | bool | In / Out |
| `low` | 0 | Low | 22 `dn_low` Bass Amount | 0 … 20 | `5·p` % |
| `lowNote` | 0 | Low Note | 23 `dn_low_note` Bass Freq | choice 0–13 | `D1 37 Hz` … `D#2 78 Hz` |
| `bodyOn` | true | Body In | 24 `dn_body_on` Mid In | bool | In / Out |
| `body` | 0 | Body | 25 `dn_body` Mid Comp | 0 … 20 | `5·p` % |
| `magicOn` | true | Magic In | 26 `dn_magic_on` Exciter In | bool | In / Out |
| `magic` | 0 | Magic | 27 `dn_magic` Exciter | 0 … 100 | % |
| `focus` | 0 | Focus | 28 `dn_focus` Presence | 0 … 100 | % |
| `punch` | 0 | Punch | 29 `dn_punch` Exc Attack | 0 … 10 | `0.5·p` ms |
| `stImage` | 0 | ST Image | 30 `dn_st_image` Exc Width | 0 … 20 | `5·p` % |
| `highOn` | true | High In | 31 `dn_high_on` High In | bool | In / Out |
| `high` | 0 | High | 32 `dn_high` High Shelf | 0 … 10 | `+0.258·p` dB |
| `pusher` | 0 dB | Pusher | 33 `dn_pusher` Clip Drive | 0 … 24 dB | `%+.1f dB` |
| `mode` | 0 | Mode | 34 `dn_mode` Clip Mode | choice: 0 Clip, 1 Limit | label |
| `output` | 0 dB | Output | 35 `dn_output` Harm Output | −24 … 0 dB | `%+.1f dB` |

**Low Note table** (`kLowNoteHz`, index → f0): 37, 39, 41, 44, 46, 49, 52, 55, 58, 62, 65, 69, 73, 78 Hz.

**Link laws** ([densify.h:108](../../AuxioxModules/dsp/densify.h#L108)): `law(points, v)` returns the first point's y for `v ≤ x0`, interpolates linearly between points in the control's plain units, and holds the last y beyond the last point.

| Law | Breakpoints (control → target) | Drives |
|---|---|---|
| `kLawLowIntensity` | 0 → −24 dB, 20 → −4 dB | [4] harmonics level `Lint` |
| `kLawLowMakeup` | 0 → +8.0 dB, 9.96 → +7.0 dB, 20 → +6.5 dB | [9] low makeup |
| `kLawBodyMakeup` | 0 → 0 dB, 20 → +3.8 dB | [6] mid band makeup |
| `kLawBodyRange` | 0 → 0 dB, 8.16 → −4 dB, 20 → −4 dB | [6] mid band maximum gain reduction |
| `kLawBodyTrim` | 0 → 0 dB, 20 → −2 dB | [7] body trim |
| `kLawMagicOffset` | 0 → 0 dB, 100 → +30.4 dB | [3] offset added to all 5 synth levels |
| `kLawMagicOut` | 0 → 0 dB, 54.5 → −1 dB, 100 → −8 dB | [3] exciter output gain |
| `kLawFocusMakeup` | 0 → 0 dB, 100 → +4 dB | [6] Presence band gain |
| `kLawFocusThr` | 0 → 0 dB, 100 → −18.5 dB | not used (the band never compresses) |
| `kLawPunchMs` | 0 → 0 ms, 10 → 5 ms | [3] synth gain-smoother attack |
| `kLawHighShelf` | 0 → 0 dB, 10 → +2.58 dB | [5] shelf gain |
| `kLawHighMakeup` | 0 → 0 dB, 10 → +5.1 dB | [6] High band gain |
| `kLawWidthC` | 0 → 1.0, 20 → 2.5 | [3] band C width |
| `kLawWidthD` | 0 → 1.0, 20 → 3.0 | [3] band D width |

**Smoothed values** (`updateTargets`, [densify.h:355](../../AuxioxModules/dsp/densify.h#L355)). Each is a one-pole `cur = tgt + (cur − tgt)·c`, stepped once per sample at the top of `processSample()`, before use. `c = c20 = exp(−1/(0.020·fs))` (20 ms) for the gains and levels, `c = c10 = exp(−1/(0.010·fs))` (10 ms) for the four crossfade weights. `dbToGain(x) = 10^(x/20)`.

| Index | Target | Smoother |
|---|---|---|
| `kGIn` | `dbToGain(input)` | 20 ms |
| `kGMagicOut` | `dbToGain(MagicOut(magic))` | 20 ms |
| `kLsynA`…`kLsynE` | `level_b = kSynthBase[b] + MagicOffset(magic)`; `level_b ≤ 0 ? 0 : dbToGain(level_b − 58)` | 20 ms |
| `kWC`, `kWD` | `WidthC(stImage)`, `WidthD(stImage)` | 20 ms |
| `kLint` | `dbToGain(LowIntensity(low))` | 20 ms |
| `kShelfDb` | `HighShelf(high)` (in dB) | 20 ms |
| `kGMid` | `bodyOn ? dbToGain(BodyMakeup(body)) : 1` | 20 ms |
| `kMidRange` | `bodyOn ? BodyRange(body) : 0` (in dB) | 20 ms |
| `kGPres` | `magicOn ? dbToGain(FocusMakeup(focus)) : 1` | 20 ms |
| `kGHigh` | `highOn ? dbToGain(HighMakeup(high)) : 1` | 20 ms |
| `kGBodyTrim` | `bodyOn ? dbToGain(BodyTrim(body)) : 1` | 20 ms |
| `kGLowMakeup` | `dbToGain(LowMakeup(low))` (not gated by Bass In) | 20 ms |
| `kGPusher` | `dbToGain(pusher)` | 20 ms |
| `kGOut` | `dbToGain(output)` | 20 ms |
| `kPunchMs` | `PunchMs(punch)` (in ms) | 20 ms |
| `kXMagic`, `kXLow`, `kXHigh` | 1 when the section is In, else 0 | 10 ms |
| `kXMode` | `mode == 1 ? 1 : 0` | 10 ms |

## Algorithm, stage by stage

### Building blocks

- `onePole(ms, fs) = exp(−1/(ms·0.001·fs))` (0 when the argument is ≤ 0).
- `BQ`: double-precision biquad, transposed direct form II: `y = b0·x + z1; z1 = b1·x − a1·y + z2; z2 = b2·x − a2·y`, all coefficients divided by `a0`. With `w = 2π·f/fs`, `c = cos w`, `al = sin w / (2Q)` (RBJ cookbook, [densify.h:124](../../AuxioxModules/dsp/densify.h#L124)):
  - low-pass: `b = ((1−c)/2, 1−c, (1−c)/2)`, `a = (1+al, −2c, 1−al)`
  - high-pass: `b = ((1+c)/2, −(1+c), (1+c)/2)`, `a = (1+al, −2c, 1−al)`
  - all-pass: `b = (1−al, −2c, 1+al)`, `a = (1+al, −2c, 1−al)`
  - peaking: `A = 10^(dB/40)`, `b = (1+al·A, −2c, 1−al·A)`, `a = (1+al/A, −2c, 1−al/A)`
  - high shelf, slope S = 1: `A = 10^(dB/40)`, `al = (sin w / 2)·√2`, `sa = 2·√A·al`; `b = (A((A+1)+(A−1)c+sa), −2A((A−1)+(A+1)c), A((A+1)+(A−1)c−sa))`, `a = ((A+1)−(A−1)c+sa, 2((A−1)−(A+1)c), (A+1)−(A−1)c−sa)`
- `AP1`: first-order all-pass, `t = tan(π·f/fs)`, `c = (t − 1)/(t + 1)`, `y = c·x + x[n−1] − c·y[n−1]`.
- `fastLog2` / `fastExp2`: identical to the shaper's (see [transient-shaper.md](transient-shaper.md#per-sample-processing)); used only for the exciter curve above the table.

### Control rate (every 32 samples)

`updateControl()` ([densify.h:389](../../AuxioxModules/dsp/densify.h#L389)) runs when the sample counter is 0 (the counter runs across `process()` calls, reset only by `clearState()`):

- If Low Note changed: per channel `bassAp1.set(f0)` (AP1) and `bassAp2.allpass(f0, Q 1.0)`; mono `bassHp.highpass(2·f0, Q 0.7071067811865476)` and `bassLp.lowpass(6·f0, Q 0.7071067811865476)`. Filter states are kept.
- If the smoothed shelf gain moved by more than 1e−4 dB since the last design: both shelves `highShelf(8000 Hz, shelfDb)`.
- `cAttSyn = punchMs > 1e−6 ? exp(−1/(0.001·punchMs·fs)) : 0` from the smoothed Punch.
- Mid compressor gain (below).
- Limiter release: `relMs = 1 + 49·limHeld`, `limRel = 1 − onePole(relMs)`.

### [0]–[2] Pre-trim, input, high-pass #1

`gIn = 0.37583740428844414 · Gin` (the pre-trim, 10^(−8.5/20), times the smoothed Input gain); per channel `x = hp1(in·gIn)`, `hp1` = high-pass 20 Hz, Q 1.0. The float input is promoted to double here.

### [3] Harmonic exciter

([densify.h:453](../../AuxioxModules/dsp/densify.h#L453)) Constants: split frequencies `kSplitHz = {90, 500, 2594, 9310}` Hz with Q `kSplitQ = {0.611, 0.568, 0.564, 0.627}`; synth base levels `kSynthBase = {8.8, 9.0, 12.7, 10.0, 10.0}` dB (bands A–E); drive `kDrive = 100` (+40 dB); `kGmaxInv = 0.0031622776601683794` (10^(−50/20)); saturator threshold `kSatT = 0.051286138399136` (10^(−25.8/20)), order `kSatN = 3`, exponent `kSatP = (1 − 1/5)/3 = 0.2666…`; gate `kGateEnv = 0.0316227766` (−70 dB on the band input after the 40 dB drive); envelope coefficients `aAtt = exp(−1/(0.001·fs))` (1 ms), `aRel = exp(−1/(0.5·fs))` (500 ms); gain-smoother release `cRelSyn = exp(−1/(0.000160·fs))` (0.16 ms).

1. **Split** (per channel, complementary, perfect reconstruction): `rest = x; for k = 0..3: band[k] = LP2(kSplitHz[k], kSplitQ[k])(rest); rest −= band[k]; band[4] = rest`. Each LP2 is an RBJ low-pass with its own state per split and channel.
2. **Width** on bands C (index 2, `w = Wc`) and D (index 3, `w = Wd`), skipped when `w == 1.0` exactly: `m = 0.5(L + R)`, `sd = 0.5(L − R)·w`, `L = m + sd`, `R = m − sd`. Width applies to the dry part too.
3. **Per channel, per band** (`u` = the widened band):
   ```
   dry += u
   xs  = 100·u;  ax = |xs|
   p   = max(ax, aRel·p + (1 − aRel)·ax)          // peak, 500 ms release
   e   = aAtt·e + (1 − aAtt)·p                    // 1 ms smoothing
   g   = curve(ax / (e + kGmaxInv))               // level-normalised curve gain
   if e > kGateEnv:  d = s − g;  s = g + d·(d >= 0 ? cAttSyn : cRelSyn)
   else:             s = 1
   wet += xs · s · Lsyn_b
   ```
   A falling gain (`g < s`) uses the attack coefficient (Exc Attack: 0 ms = instant, up to 5 ms); a rising gain uses the 0.16 ms release. The curve gain multiplies the signed `xs`, so the waveshaper is odd-symmetric (odd harmonics).
4. **Curve** ([densify.h:430](../../AuxioxModules/dsp/densify.h#L430)): `g(xn) = (C/(C + xn³))^P` with `C = kSatT³`, `P = kSatP`. For `xn < 4` it is read from a 4097-entry float table over 0 … 4 (`lut[i] = (float)pow(C/(C + xn³), P)`, `xn = 4i/4096`) with linear interpolation (`pos = xn·1024`, `i = (int)pos`, `lut[i] + (lut[i+1] − lut[i])·(pos − i)`, in double). For `xn ≥ 4`: the asymptote `fastExp2(P·(fastLog2(C) − 3·fastLog2(xn)))`.
5. **Sum**: `wet = clamp(wet, −4, +4)`; `y = Gout·(dry + wet)` with `Gout` = smoothed `dbToGain(MagicOut(magic))`. `wetPeak = max |Gout·wet|` over the two channels.
6. **Exciter In** crossfade with `w = Xmagic`: `x = (w ≥ 1) ? y : x + (y − x)·w`.

The normaliser denominator is `e + 1/Gmax`: the general form `max(e + 1/Gmax, max(e, Thard)/(Gmax·Thard))` with a hard threshold `Thard = 1` always equals it.

### [4] Bass harmonics

([densify.h:508](../../AuxioxModules/dsp/densify.h#L508)) With `f0` = Low Note:

```
per channel:  A1 = AP1(f0)(x);  A2 = allpass2(f0, Q 1.0)(x)
              lp = 0.5·(A1 + A2)                       // LP of the 3rd-order all-pass crossover
              a2 = A2                                  // HP + LP = A2: the whole signal, all-passed
m    = 0.25·(lpL + lpR)                                // 0.5·(LP_L + LP_R)·0.5
env  = |m| > env ? |m| : env·exp(−1/(0.030·fs))        // instant attack, 30 ms release
xn   = clamp(m / (env + 1e−4), −1, 1)
cheb = 0.6·(2xn² − 1) + 0.4·(4xn³ − 3xn)                // Chebyshev T2 / T3 mix
harm = LP2(6·f0, Q 0.7071)(HP2(2·f0, Q 0.7071)(cheb)) · env     // mono filters
gl   = |harm| > 0.5 ? 0.5/|harm| : 1
hg   = hg > gl ? gl : hg + (gl − hg)·(1 − exp(−1/(0.050·fs)))  // instant attack, 50 ms release
harmOut = harm · hg · Lint · 5.0
per channel:  yb = a2 + harmOut;   x = (w ≥ 1) ? yb : x + (yb − x)·w     (w = Xlow)
```

`kHarmClip = 0.5`; `kHarmScale = 5.0` is calibrated so the 2nd harmonic is about 20 dB below the bass at Low = 0 and level with it at Low = 20 (code comment). With Bass In = In the whole signal passes through the 2nd-order all-pass at f0, also at Bass Amount 0.

### [5] High shelf

Per channel `ys = shelf(x)` (RBJ high shelf, 8 kHz, S = 1, gain = smoothed `HighShelf(high)` dB, redesigned at control rate); `x = (w ≥ 1) ? ys : x + (ys − x)·w` with `w = Xhigh`.

### [6] Multiband

([densify.h:547](../../AuxioxModules/dsp/densify.h#L547)) Crossovers `kXoverHz = {60, 1160, 4892}` Hz, each a Linkwitz-Riley 4th order (two cascaded RBJ Butterworth sections, Q 0.7071067811865476), in a tree with all-pass phase compensation:

```
per channel:
lo = LP(1160)·LP(1160)(x);       hi = HP(1160)·HP(1160)(x)
lo = AP2(4892, Q 0.7071)(lo);    hi = AP2(60, Q 0.7071)(hi)
b0 = LP(60)²(lo)     (< 60 Hz)       b1 = HP(60)²(lo)     (60–1160 Hz, Mid)
b2 = LP(4892)²(hi)   (1160–4892 Hz)  b3 = HP(4892)²(hi)   (> 4892 Hz)
```

At unity gains the four bands sum to an all-pass (flat magnitude).

**Mid compressor** (stereo-linked peak detector, per sample): `am = max(|b1L|, |b1R|)`; `midEnv = am + (midEnv − am)·(am > midEnv ? midAtt : midRel)` with `midAtt = onePole(13.3 ms)`, `midRel = onePole(5 ms)`. Gain computer at control rate: `level = 20·log10(midEnv + 1e−12)`, `over = level − 0` (threshold 0 dBFS), soft knee width 6 dB: `knee = 0` if `over ≤ −3`, `over` if `over ≥ 3`, else `(over + 3)²/12`; `gr = −(1 − 1/4)·knee` (ratio 4:1); `gr = max(gr, range)` with `range` = smoothed `kMidRange` (0 … −4 dB); `midGrTo = 10^(gr/20)`. The applied gain ramps linearly from the previous target to the new one over the next 32 samples (`midGr += (to − from)/32` before each use, reaching `to` on the 32nd sample).

**Band gains and bell**: `gMid = Gmid·midGr`, `gPres = Gpres`, `gHigh = Ghigh` (smoothed); per channel `sum = b0 + b1·gMid + b2·gPres + b3·gHigh`; `x = bell(sum)`, bell = RBJ peaking 5003 Hz, Q 1.65, +1.0 dB (static, always on). The low band (< 60 Hz) always passes at unity. Presence and High never compress (their range is 0 dB), so they are static gains.

### [7]–[10] Gain stages and high-pass #2

Per channel `x = hp2(x·Gbodytrim) · (Glowmakeup·Gpusher)`; `hp2` = high-pass 20 Hz, Q 1.0.

### [11]–[12] Output stage

([densify.h:580](../../AuxioxModules/dsp/densify.h#L580)) Ceiling `kCeil = 0.98855309465693886` (−0.1 dBFS); look-ahead `kLatency = 64`; window `kWindow = 65`.

```
peak = max(|xL|, |xR|);  req = peak > kCeil ? kCeil/peak : 1
hold = min(req over the last 65 samples)            // monotonic deque, capacity 128
avg  = mean(hold over the last 65 samples)          // running sum; recomputed exactly every 65 samples
gLim = avg < gLim ? avg : gLim + (avg − gLim)·limRel
limHeld = t + (limHeld − t)·onePole(200 ms),  t = (gLim < 0.999 ? 1 : 0)
d = x delayed by 64 samples (per channel)
clip = clamp(d, ±kCeil);  lim = clamp(d·gLim, ±kCeil)
y = (wMode ≤ 0 ? clip : wMode ≥ 1 ? lim : clip + (lim − clip)·wMode) · Gout
```

`limRel = 1 − onePole(1 + 49·limHeld ms)` is updated every 32 samples, so the release is 1 ms and grows towards 50 ms while limiting is sustained (200 ms time constant). Because every `hold` value in the 65-sample average covers the delayed sample, `gLim ≤ req` of the sample it is applied to: the limiter never overshoots; the clamp is a safety. Clip mode clips the same delayed signal, so both modes have the same latency, and both are computed every sample (`wMode` = the 10 ms-smoothed Clip Mode).

### Module power

([densify.h:267](../../AuxioxModules/dsp/densify.h#L267)) Target 1 when `enabled`. If the power value is 0 and the target is 0, the module is a plain 64-sample delay (bit-exact) and does nothing else (smoothers are not stepped). Otherwise, per sample: `processSample`, then the input is written into the 64-sample dry delay and the delayed dry sample read, the power value moves linearly by `1/(0.030·fs)` towards the target (in double), and `out = power ≥ 1 ? wet : dry + (wet − dry)·power`, rounded to float.

### Statistics (screen meters)

`takeStats()` returns and resets, once per Azoth `process()` call: `harmonics` = peak `|harmOut|·Xlow`; `exciter` = peak `|Gout·wet|·Xmagic`; `bodyGain` = lowest `midGr`; `outGain` = lowest limiter gain while `wMode ≥ 0.5`, or lowest `kCeil/|d|` of clipped samples while `wMode < 0.5`. Rest values: 0, 0, 1, 1. `takeClipGainReduction()` (clip-only, read-and-reset) exists but Azoth does not use it.

### NaN recovery

After every processed block, if `hp1` (both channels' `z1`), `gLim`, `midEnv`, `bassEnv` or the harmonic limiter gain is not finite, `clearState()` runs.

### Precision

All filter states, envelopes, gains and the look-ahead delay are double. The curve table is float (interpolated in double). Input is float, output is rounded to float after the power crossfade; the power-off delay line is float.

## Sample rate, block size, latency

- Latency: 64 samples at every sample rate and setting, also when off (1.45 ms at 44.1 kHz, 0.67 ms at 96 kHz).
- Every coefficient and time constant is computed from `fs` in `prepare()` (default 44100 if `fs ≤ 0`); frequencies are fixed in Hz.
- Block size: any. The 32-sample control-rate grid runs continuously across blocks (it restarts only at `clearState()`), so the control updates do not align with block boundaries.
- CPU (code comment): about 50 double-precision biquads, 10 curve-table lookups and the limiter per stereo sample when on; only the delay line when off. Azoth with all three modules on measures 154 ns per stereo frame (Apple M4).

## State and reset

- `prepare(fs)`: computes all coefficients and the curve table, forces the bass filters and shelf to be redesigned, sets targets and runs `updateControl()`. It does not clear state; Azoth calls `reset()` after it.
- `reset()`: `clearState()`, clears the power-bypass delay, snaps every smoother to its target, sets the power value to 1 or 0 from `enabled`, runs `updateControl()`.
- `clearState()`: zeroes every filter state and envelope; exciter states `p = e = 0`, `s = 1`; `bassEnv = 0`, harmonic limiter gain 1; `midEnv = 0`, mid gains 1, step 0; look-ahead delay 0; box filled with 1.0 (sum 65); deque empty; `gLim = 1`, `limHeld = 0`, `grMin = 1`; control counter 0. It keeps the smoothers, the statistics and the power-bypass delay.
- `setSettings()`: if the module is switched on while its power value is 0 (fully off), `clearState()` runs first, so old tails never return; then the targets update. Smoothers continue from the values they held when the module went fully off (they are not stepped while off), so gains glide 20 ms to the new targets.

## Design notes

- Parameter order, ids and names are Azoth's own (#19–#35; table above): the module has no `params/` binding.
- The exciter normaliser is `e + 1/Gmax` (the hard-threshold form with `Thard = 1`).
- The exciter curve is a 4097-entry float table over 0 … 4, with the asymptote computed above 4.
- The exciter's gain-smoother release is 160 µs (`0.000160·fs`), so the curve acts as a per-sample waveshaper at Punch = 0 (code comment, [densify.h:208](../../AuxioxModules/dsp/densify.h#L208)).
- Bass harmonics: Chebyshev T2/T3 on the normalised mono low band, band-passed 2·f0 … 6·f0 with 2nd-order Butterworth HP and LP, re-scaled by the envelope, scaled ×5.0 (calibrated), limiter at 0.5 with a 50 ms release.
- Crossovers: LR4 from Butterworth sections (Q 0.7071), all-pass compensated.
- Presence and High are static gains and bell 2 a static +1 dB bell (their range is 0 dB, so dynamics would never act). The Focus threshold law is unused. The low band (< 60 Hz) always passes at unity, and bell 2 is the only bell.
- The mid band compressor has no auto-release. Its gain is computed every 32 samples and ramped.
- Limiter release: 1 ms, rising to 50 ms with sustained limiting (`limHeld`, 200 ms). Look-ahead 64 samples at every sample rate.
- The clipper is not oversampled.
- In Limit mode the gain-reduction statistic (Azoth's Clip GR) shows the limiter.
- The module has no meters of its own; `takeStats()` feeds Azoth's own displays.
- Processing is double precision throughout (float in and out).
- Default state, measured (module on, all controls 0): 0.00 dB on a 1 kHz sine at −18 dBFS, with harmonics 37.9 dB below the fundamental; −0.48 dB with Exciter In = Out. The synth levels (−49.2 … −45.3 dB) apply after the 40 dB drive, so the exciter is already active at Magic 0.
- Module power: 30 ms linear crossfade; fully off = exact 64-sample delay; switching on from fully off clears the state.
- Programs: Azoth uses the original "Kick 1" settings as Harmonic Kick and "Master Punch" in Full Chain, but with Clip Mode Limit instead of Clip.

## Porting notes

- Keep double precision for every filter and envelope; keep the float curve table with double interpolation for bit-exactness.
- Step all smoothers once per sample before the stage code, and run the 32-sample control update before the sample that starts each period, on a grid that runs continuously across blocks.
- The exact `w ≥ 1` / `wMode ≤ 0` paths and smoothers settling exactly on their targets depend on flush-to-zero being on (the MPC framework sets FTZ/DAZ around `process()`).
- HARMONICS on at its defaults is neither level- nor phase-neutral: the bass all-pass (at f0), the LR4 tree's all-pass response, the two 20 Hz high-passes, the +1 dB bell at 5003 Hz and the exciter's synth path all act. Do not shortcut any stage when its control is at 0.
- The limiter needs a sliding minimum over exactly 65 samples and a 65-sample box average; the gain applies to the sample delayed by 64.
- Section switches crossfade with one-pole 10 ms weights (not linear); module power and the mode switch differ (linear 30 ms; one-pole 10 ms).
- Low Note changes redesign the bass filters without smoothing or state reset.

## Tests

- No module test for HARMONICS exists in this repository (`AuxioxModules/tests/` has none).
- [Azoth's acceptance test](../../Azoth/tests/acceptance_test.cpp) runs the module by hand and checks Azoth's chain output bit-exactly; checks that the Full Chain program has HARMONICS limiting; that the HARMONICS meters move with METERS on and rest with it off; and robustness under random settings at 44.1, 48 and 96 kHz.
- The module was verified in Punchline's acceptance test (link laws at every breakpoint, level-independent odd exciter harmonics, Low Note moving the split, no sample above −0.1 dBFS in either mode, the limiter catching a lone spike, click-free mode and power switching). Punchline was retired on 2026-11-29 and its test is not in this repository.
- Measured for this document (scratch harness, 44.1 kHz, module on, every control at its default, sine at −18 dBFS, steady-state power gain including harmonics):

  | Frequency | 30 Hz | 60 Hz | 100 Hz | 1 kHz | 5 kHz | 8 kHz | 10 kHz | 15 kHz |
  |---|---|---|---|---|---|---|---|---|
  | Gain | +2.24 dB | +0.68 dB | +0.15 dB | 0.00 dB | +0.83 dB | +0.04 dB | −0.07 dB | −0.14 dB |

  At 1 kHz the non-fundamental residual is −37.9 dB relative to the fundamental; with Exciter In = Out the gain is −0.48 dB and the residual below −129 dB.

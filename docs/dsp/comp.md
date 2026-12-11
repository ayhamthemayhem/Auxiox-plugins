# COMP (feedback-style VCA bus compressor)

Source: [AuxioxModules/dsp/comp.h](../../AuxioxModules/dsp/comp.h) · binding: [params/comp_params.h](../../AuxioxModules/params/comp_params.h) · used by: Adept

The module came from the retired Punchline; the binding keeps Punchline's ids, names and ranges ([comp_params.h:5-8](../../AuxioxModules/params/comp_params.h#L5)). Binding helpers and the monitor tag: [module-bindings.md](module-bindings.md).

## What it does

A stereo-linked compressor in the log domain whose detector sees the signal after the gain cell (feedback: it uses the previous sample's gain). The gain moves through a model of an RC network: one capacitor charged through an attack resistor and discharged through a release resistor, or a two-capacitor "auto release" network. Around it: a sidechain high-pass, makeup on the wet path, a parallel MIX, an output trim, an AUTO FADE (fade out / fade in over 1–60 s), a second-harmonic term, and an optional noise floor with mains-ripple modulation. Zero latency.

## Signal flow

```mermaid
flowchart LR
  X([x L/R]) --> HP["sidechain HPF<br/>2nd-order Butterworth, float state<br/>(only above 20 Hz)"]
  HP --> DC["+ DC 0.000273<br/>+ noise n1"]
  DC --> PK["peak of abs(d), abs(d[n-1]), abs(allpass(d))<br/>linked: max L/R, min 1"]
  G0["G = e^g (previous sample)"] --> GC
  PK --> GC["L = ln(pk·G + 0.005)<br/>over = max(0, L - thr)<br/>s = slope·over<br/>T = s²/(s - knee)"]
  GC --> RC["RC ballistics<br/>manual or auto release<br/>→ g (nepers)"]
  RC -.-> G0
  X --> VCA["wet = (x + n1)·G·k<br/>+ h2·wet²<br/>+ noise, mains ripple"]
  G0 --> VCA
  X --> DRY["dry = x·k"]
  FADE["k = fade · gs<br/>(AUTO FADE, trim/makeup slew)"] --> VCA & DRY
  VCA --> MIX["y = m·wet + (1 - m)·dry"]
  DRY --> MIX
  MIX --> PW["power crossfade<br/>30 ms linear"]
  X --> PW
  PW --> Y([out])
```

Per sample, in this exact order ([comp.h:183-285](../../AuxioxModules/dsp/comp.h#L183)):

1. Mix smoother: `m = mixTarget + pm·(m − mixTarget)`.
2. Noise `n1[ch]` (only with Comp Noise on), channel 0 then 1.
3. Sidechain per channel: HPF (if on), add DC and `n1`, first-order all-pass, three-way peak; linked peak `pk`, capped at 1.
4. Gain computer with `G = exp(g)` from the previous sample.
5. RC ballistics update `g`.
6. AUTO FADE level and output-gain slew give `k = fade · gs`; the GR read-out takes `min(G)`.
7. Mains-ripple oscillator step (only with Comp Noise on).
8. Per channel: dry, wet (VCA with the *previous* `G`), 2nd harmonic, post-VCA noise, ripple, mix.
9. Power crossfade.

## Settings and parameters

`CompSettings` ([comp.h:36-53](../../AuxioxModules/dsp/comp.h#L36)):

| Field | Type | Range | Default | Unit | Meaning |
|---|---|---|---|---|---|
| `threshold` | float | −15..15 | 9 | console knob scale | Threshold knob; converted to dB by a per-ratio cubic (below) |
| `ratio` | int | 0..2 | 1 | choice | 2:1, 4:1, 10:1 (effective ratios 2.3, 4.7, 8.22) |
| `attack` | int | 0..5 | 2 | choice | Attack resistor index (labels 0.1, 0.3, 1, 3, 10, 30 ms) |
| `release` | int | 0..4 | 3 | choice | Release resistor index (labels 0.1, 0.3, 0.6, 1.2 s); 4 = Auto |
| `makeup` | float | −5..15 | 3 | dB | Gain on the wet path only |
| `mix` | float | 0..100 | 100 | % | Wet/dry |
| `trim` | float | −18..18 | 0 | dB | Output trim on both paths |
| `scHpf` | float | 20..500 | 20 | Hz | Sidechain high-pass; 20 = Off (on only when `> 20`) |
| `compIn` | bool | | true | | Compression in; Out sets the ratio to 1 and the makeup to 0 dB. **Adept forces it true.** |
| `fadeMode` | int | 0..2 | 0 | choice | 0 Off, 1 Out, 2 In |
| `fadeTime` | float | 1..60 | 1 | s | Fade duration (already converted from the knob position by the binding) |
| `analog` | bool | | false | | Noise floor and mains-ripple modulation |
| `mains` | int | 0..1 | 0 | choice | 50 Hz, 60 Hz ripple |
| `harmonics` | float | 0..30 | 0 | dB | 2nd-harmonic amount (and ripple depth) |
| `enabled` | bool | | false | | Module power |

Binding fields ([comp_params.h:46-69](../../AuxioxModules/params/comp_params.h#L46)); `n` = normalised value:

| Field | id | Name | Kind | Plain range | Default | normalised → plain | Value text |
|---|---|---|---|---|---|---|---|
| `kThreshold` | `cp_threshold` | Comp Thresh | float | −15..15 | 9 | `−15 + 30n` | `signedDb(plain)` (Adept overrides: see [adept.md](../plugins/adept.md#parameters)) |
| `kRatio` | `cp_ratio` | Comp Ratio | choice | 2:1, 4:1, 10:1 | 4:1 | `round(2n)` | choice |
| `kAttack` | `cp_attack` | Comp Attack | choice | 0.1 ms … 30 ms (6) | 1 ms | `round(5n)` | choice |
| `kRelease` | `cp_release` | Comp Release | choice | 0.1 s, 0.3 s, 0.6 s, 1.2 s, Auto | 1.2 s | `round(4n)` | choice |
| `kMakeup` | `cp_makeup` | Comp Makeup | float | −5..15 dB | 3 | `−5 + 20n` | signedDb |
| `kMix` | `cp_mix` | Comp Mix | float | 0..100 % | 100 | `100n` | "%.0f %" |
| `kTrim` | `cp_trim` | Comp Trim | float | −18..18 dB | 0 | `−18 + 36n` | signedDb |
| `kScHpf` | `cp_sc_hpf` | SC HPF | float, log | 20..500 Hz | 20 | `20 · 25^n` | "Off" at ≤ 20.5, else "%.0f Hz" |
| `kCompIn` | `cp_in` | Comp In | bool | Out/In | In | `n ≥ 0.5` | "In" / "Out" |
| `kFade` | `cp_fade` | Fade | choice | Off, Out, In | Off | `round(2n)` | choice |
| `kFadeTime` | `cp_fade_time` | Fade Time | float | 0..1000 (knob position) | 0 | `1000n`, then `fadeSeconds()` | "%.1f s" below 9.95 s, else "%.0f s" |
| `kAnalog` | `cp_analog` | Comp Noise | bool | Off/On | Off | `n ≥ 0.5` | On/Off |
| `kMains` | `cp_mains` | Hum Freq | choice | 50 Hz, 60 Hz | 50 Hz | `round(n)` | choice |
| `kHarmonics` | `cp_harmonics` | Comp Sat | float | 0..30 dB | 0 | `30n` | "+%.1f dB" |
| `kOn` | `comp_on` | Comp | bool | Off/On | Off | `n ≥ 0.5` | On/Off |
| `kGr` | `cp_gr` | Comp GR | display (read-only) | 0..20 dB | 0 | `20n` | "0.0 dB" below 0.05, else "-%.1f dB" |

Fade Time taper (`fadeSeconds`, piecewise linear, [comp.h:75-90](../../AuxioxModules/dsp/comp.h#L75)):

| knob position | 0 | 200 | 350 | 500 | 650 | 800 | 1000 |
|---|---|---|---|---|---|---|---|
| seconds | 1 | 3 | 6 | 10 | 20 | 40 | 60 |

Monitor ([comp_params.h:79-89](../../AuxioxModules/params/comp_params.h#L79)): `monitorFlags()` returns `monitor::kStop` when the module is on and Fade is Out; `clearMonitor()` sets Fade to Off.

## Algorithm, stage by stage

All `double`. Helpers ([comp.h:78-81](../../AuxioxModules/dsp/comp.h#L78)): `dbToGain(x) = 10^(x/20)`; `dbToLn(x) = x · 0.05 · 2.302585092994046` (dB to nepers); `onePole(ms, fs) = exp(−1000/(ms·fs))`; `q23(x) = floor(x · 8388608 + 0.5) / 8388608` (rounds to a multiple of 2⁻²³).

### Constants ([comp.h:57-76](../../AuxioxModules/dsp/comp.h#L57))

| Name | Value |
|---|---|
| `kLnFloor` | −5.298317366548036 (ln 0.005, −46.02 dB) |
| `kDC` | 0.000273 |
| `kApC` | 0.19891236737966 |
| `kC1`, `kC2` | 0.47e-6, 6.8e-6 F |
| `kRLeak2`, `kRLeak3` | 91e3, 750e3 Ω |
| `kRa` (attack) | 1183, 2700, 8200, 27e3, 82e3, 270e3 Ω |
| `kRr` (release) | 180e3, 270e3, 560e3, 1.2e6, 1.2e6 Ω (index 4 = Auto) |
| `kRatio` | 2.3, 4.7, 8.22 |
| `kNoisePre` | 0.00316227766017 (−50 dB) |
| `kNoisePost` | 0.001122018445889542 (−59 dB) |
| `kFMin`, `kFMax` | 0.000052747 (−85.56 dB), 2.0 |
| `kThLo`, `kThHi` | 0.000784864, 0.01 |
| `kFadeT` | 1, 3, 6, 10, 20, 40, 60 s |
| `kFadeA` | 0.99977840858364, 0.999930253599, 0.9999579763599, 0.99997059755139, 0.999991872501, 0.99999562033488, 0.99999702068312 |
| `kFadeB` | 0.99957749824056, 0.99987053005581, 0.99992173048253, 0.99994610515219, 0.99998503690304, 0.99999206925022, 0.99999467123303 |
| `kFadeC` | 1.0003766943, 1.000110678, 1.000058141225, 1.00004545557853, 1.00001710540945, 1.00000981136889, 1.00000732397 |

### Threshold, slope and knee (control rate, [comp.h:95-130](../../AuxioxModules/dsp/comp.h#L95))

With `T = threshold`, `R = compIn ? kRatio[ratio] : 1`:

```
p(T)  = ((c0·T + c1)·T + c2)·T + c3
thrDb = T + p(T) + 24·(1 - 1/R) - 12
thr   = max(dbToLn(thrDb), kLnFloor)            nepers
```

| ratio | c0 | c1 | c2 | c3 |
|---|---|---|---|---|
| 0 (2:1) | −0.0012 | 0.013 | 0.1592 | −35.0261 |
| 1 (4:1) | −0.0016 | 0.0068 | 0.4042 | −32.4979 |
| 2 (10:1) | −0.0011 | 0.0046 | 0.3901 | −30.4291 |

Slope and knee:

```
ratio 0: q = ((-1.7361e-4·T + 0.0038)·T - 0.0193)·T + 1.4846
         knee = clamp(((4.1152e-5·T + 0.0062)·T + 0.13)·T + 3.0, 2.3, 4.7)
ratio 1: q = ((-7.716e-5·T + 0.0018)·T - 0.016)·T + 1.1039;   knee = 1.5
ratio 2: q = min(((-6.1728e-5·T + 0.0019)·T - 0.0506)·T + 1.65, 2.3);   knee = 0.05
slope = (1 - R) · q
```

Computed values (compIn = true):

| ratio | T = −15 | T = 0 | T = 3 | T = 6 | T = 9 (default) | T = 15 |
|---|---|---|---|---|---|---|
| 2:1 thrDb / slope / knee | −43.87 / −4.180 / 2.306 | −33.46 / −1.930 / 3.000 | −29.90 / −1.893 / 3.447 | −26.30 / −1.909 / 4.012 | −22.85 / −1.940 / 4.700 | −17.20 / −1.903 / 4.700 |
| 4:1 | −39.74 / −7.435 / 1.5 | −25.60 / −4.084 / 1.5 | −21.37 / −3.959 / 1.5 | −17.28 / −3.907 / 1.5 | −13.58 / −3.883 / 1.5 | −8.41 / −3.731 / 1.5 |
| 10:1 | −37.45 / −16.606 / 0.05 | −21.35 / −11.913 / 0.05 | −17.17 / −10.928 / 0.05 | −13.08 / −10.119 / 0.05 | −9.27 / −9.411 / 0.05 | −3.17 / −8.015 / 0.05 |

### Sidechain ([comp.h:189-209](../../AuxioxModules/dsp/comp.h#L189), [comp.h:333-340](../../AuxioxModules/dsp/comp.h#L333))

High-pass, on only when `scHpf > 20`: second-order Butterworth by the bilinear transform **without prewarp**:

```
c  = fs / (π · scHpf);   A = c² + √2·c + 1
b0 = c²/A;  b1 = -2c²/A;  b2 = b0;  a1 = 2(1 - c²)/A;  a2 = (c² - √2·c + 1)/A
```

Each coefficient is rounded to `float` and back. Direct form I; the output is rounded to `float` and that rounded value is both stored as `y1` and used (float state):

```
y = b0·d + b1·x1 + b2·x2 - a1·y1 - a2·y2
x2 = x1; x1 = d; y2 = y1; y1 = (float)y;  d = (float)y
```

Then per channel:

```
d  += kDC + n1[ch]
ap  = kApC · (d - ap) + dz1          first-order all-pass (dz1 = previous d)
p   = max(|d|, |dz1|, |ap|)
dz1 = d
pk  = max over channels of p;  pk = min(pk, 1)
```

The sidechain is the module's own input; the SDK has no sidechain bus.

### Gain computer ([comp.h:212-216](../../AuxioxModules/dsp/comp.h#L212))

```
G    = exp(g)                      g from the previous sample (nepers, <= 0)
L    = ln(|pk · G| + 0.005)
over = max(0, L - thr)
s    = slope · over                (<= 0)
Tg   = s² / (s - knee)             soft knee: about -s²/knee near threshold, s + knee far above
```

### RC ballistics ([comp.h:219-241](../../AuxioxModules/dsp/comp.h#L219), [comp.h:320-331](../../AuxioxModules/dsp/comp.h#L320))

Coefficients (control rate):

```
ax = q23(1 / (fs·C1·Ra))
ay = q23(1 - 1/(fs·C1·Ra) - 1/(fs·C1·Rr))
ry = q23(1 - 1/(fs·C1·Rr))
a2 = 1/(fs·C1·Ra);  a3 = 1/(fs·C2·Ra)
y2x = a2;  y2y2 = 1 - a2 - 1/(fs·C1·RLeak2);  y2y3 = -a2
y3x = a3;  y3y3 = 1 - a3 - 1/(fs·C2·RLeak3);  y3y2 = -a3
r2  = 1 - 1/(fs·C1·RLeak2);  r3 = 1 - 1/(fs·C2·RLeak3)
kss = (y3x·y2y3/(1 - y3y3) + y2x) / (1 - y2y2 - y3y2·y2y3/(1 - y3y3))
```

Manual release (`release` 0..3):

```
if g > Tg:  g = ax·Tg + ay·g                (attack; the release resistor also leaks)
else:       g = min(g·ry, Tg)               (release towards 0, never past the target)
y2 = g·kss;  y3 = g·(1 - kss)               (keeps the auto network consistent)
```

The attack's fixed point is `Tg · Rr/(Ra + Rr)` (`leakManual()`), e.g. 0.9932 of the target for Ra = 8.2 kΩ, Rr = 1.2 MΩ.

Auto release (`release` = 4):

```
if g > Tg:  n2 = y2x·Tg + y2y2·y2 + y2y3·y3;  n3 = y3x·Tg + y3y3·y3 + y3y2·y2;  y2 = n2; y3 = n3; g = y2 + y3
else:       y2 *= r2;  y3 *= r3;  g = min(y2 + y3, Tg)      (y2, y3 are not clamped)
```

RC time constants: attack `C1·Ra` = 0.556, 1.269, 3.854, 12.69, 38.54, 126.9 ms; release `C1·Rr` = 84.6, 126.9, 263.2, 564 ms; auto release parts `C1·91k` = 42.8 ms and `C2·750k` = 5.1 s. The UI labels (0.1 ms … 30 ms, 0.1 s … 1.2 s) are nominal.

### AUTO FADE and output slew ([comp.h:244-251](../../AuxioxModules/dsp/comp.h#L244), [comp.h:362-373](../../AuxioxModules/dsp/comp.h#L362))

Multipliers (control rate), `t = clamp(fadeTime, 1, 60)`, `e = 44100/fs`, `interp7` = linear interpolation over `kFadeT`:

```
mA = interp7(kFadeA, t)^e;  mB = interp7(kFadeB, t)^e;  mC = interp7(kFadeC, t)^e
Out (mode 1):     hi = mA;   mid = mB;   lo = mB;  lockMid = true
Off or In (0, 2): hi = 1/mA; mid = 1/mB; lo = mC;  lockMid = false
```

Per sample:

```
mul = lockMid ? mid : (F > kThLo ? mid : lo);  if F > kThHi: mul = hi
F   = clamp(F · mul, kFMin, kFMax);   fade = min(F, 1)
```

`F` restarts on every mode change (`startFade()`): at `kFMax = 2.0` for Off and Out, at `kFMin` for In. So Off holds full level; Out first falls from 2.0 to 1.0 (a hold of about 71 ms at 1 s) and then fades to the floor `kFMin` (−85.6 dB, not silence; about 0.82 s in total at Fade Time 1 s, 44.1 kHz); In rises from the floor to full level. The fade multiplies dry and wet alike.

Output gain slew (geometric, 50 ms per neper): `pg = onePole(50, fs)`, `up = 1/pg`, `down = pg`:

```
if gs >= gainTarget: gs = max(gs·down, gainTarget)   else: gs = min(gs·up, gainTarget)
k = fade · gs
```

### Gains and mix ([comp.h:343-348](../../AuxioxModules/dsp/comp.h#L343))

```
makeupLin = compIn ? dbToGain(makeup) : 1;   trimLin = dbToGain(trim)
mixF = clamp(mix, 0, 100) / 100
D = 1 - mixF + mixF·makeupLin
gainTarget = trimLin · D;   mixTarget = makeupLin · mixF / D
pm = onePole(10, fs)        mix smoother, 10 ms, per sample
```

In steady state this gives `y = trim · (mixF · makeup · G·x + (1 − mixF) · x)`: makeup applies only to the compressed path.

### VCA, character, mix ([comp.h:255-274](../../AuxioxModules/dsp/comp.h#L255), [comp.h:356-360](../../AuxioxModules/dsp/comp.h#L356))

```
h2 = dbToGain(harmonics) · dbToGain(-78.4)               always non-zero: 1.2023e-4 at 0 dB
im = analog ? dbToGain(harmonics) · dbToGain(-85.3) : 0
noisePost = analog ? kNoisePost : 0
w  = (mains == 0 ? 314.159265358979 : 376.9911184307748) / fs;  oscCos = cos w;  oscSin = -sin w

hum oscillator (analog only), per sample:
  c = oc·oscCos - os·oscSin;  sn = oc·oscSin + os·oscCos
  a = 2 - (c² + sn²);  oc = c·a;  os = sn·a                 (amplitude renormalisation)
  h = |os| + 0.25·|2·os·oc|

per channel:
  dry = x·k
  wet = (x + n1)·G·k
  wet += h2·wet²
  if analog: wet += nB[ch].run(kNoisePre·lcg())·noisePost
  if analog: wet = wet + im·(wet·h - wet)
  y = m·wet + (1 - m)·dry
```

`G` here is the value computed in the gain computer from the previous sample's `g`.

### Noise ([comp.h:133-138](../../AuxioxModules/dsp/comp.h#L133), [comp.h:302-306](../../AuxioxModules/dsp/comp.h#L302))

LCG: `seed = seed · 11863283 + 1` (uint32 wrap), value `(int32)seed / 2147483648.0` in [−1, 1). Seed `0x2545F491` at every `clearState()`. Call order per sample (analog on): `nA[0]`, `nA[1]` (sidechain and wet input), then `nB[0]`, `nB[1]` (post-VCA). Each noise passes a tilt filter per channel: `a = exp(−2π·1000/fs)`, `y = x(1 − a) + a·y`, output `y + 0.25·x`.

### Power ([comp.h:277-285](../../AuxioxModules/dsp/comp.h#L277))

Linear 30 ms; the power value steps first, then `out = in + (y − in)·power` (or `y` at full power). Fully off with target off: the block returns untouched.

### Gain-reduction read-out

`grMin = min(G)` over the samples since the last `takeGrMin()` (1 = none); reset to 1 when the block ends with power at 0. The plugin turns it into dB (Adept: [adept.md](../plugins/adept.md#modules)).

## Sample rate, block size, latency

- `fs` enters every RC coefficient, the HPF, the smoothers, the oscillator and the fade (tabulated at 44.1 kHz and raised to `44100/fs`). The `q23` rounding makes the manual-release coefficients slightly `fs`-dependent in their rounding.
- Latency: 0.
- Per-sample processing with no block-level state, so output is independent of the block size (given the same `setSettings()` times).

## State and reset

- State: per channel HPF `x1, x2, y1, y2`, all-pass `ap`, `dz1`, noise filters; shared `g, y2, y3, gs, m, F, oc, os, seed, grMin, power`.
- `prepare(fs)`: power step, noise filters, all coefficients, `clearState()`.
- `clearState()`: zero sidechain and noise states, `g = y2 = y3 = 0`, `gs = gainTarget`, `m = mixTarget`, oscillator at (1, 0), seed reset, `grMin = 1`, `startFade()`.
- `reset()`: `clearState()` and `power = enabled`.
- `setSettings()`: recompute every coefficient (no state change); a Fade mode change restarts `F`; switching on while `power ≤ 0` clears state.
- No NaN guard.

## Design notes

The header lists the design choices ([comp.h:20-24](../../AuxioxModules/dsp/comp.h#L20)): the noise shaping filter (a gentle low-tilted first-order filter, about −110 dBFS, with Comp Noise on only), post-filter noise multiplier K = 1, mix smoother 10 ms, hum oscillator starting at (1, 0), and a fixed LCG seed rather than a random one per instance, so renders are repeatable.

## Porting notes

- The feedback loop is one sample: the VCA and the detector use `G = exp(g)` from before this sample's ballistics update. Keep that order.
- Reproduce the float rounding in the sidechain HPF (coefficients and state) and `q23` on `ax, ay, ry`.
- The 2nd-harmonic term is active at Comp Sat 0 dB (`h2 = 1.2e-4`), so COMP on with no reduction is not bit-transparent.
- AUTO FADE Out ends at −85.6 dB, not at silence.
- With Comp Noise on, the LCG order and seed matter for a sample-exact null; otherwise the module is deterministic.
- Makeup is inside `k` before the 2nd harmonic, so `h2` acts on the made-up level.

## Tests

There is no COMP test in this repository; Adept's acceptance test header says COMP was tested with Punchline (not here). Adept's [acceptance test](../../Adept/tests/acceptance_test.cpp) checks: the binding uses Punchline's ids; the fade-time taper (knob 500 → 10.0 s); COMPRESSOR IN Out compresses bit-identically to In (Adept forces it); the COMP gain-reduction read-out moves with +18 dB in; the chain wiring (bit-exact); random-settings robustness at 44.1, 48 and 96 kHz; the header tag for AUTO FADE OUT and its clear.

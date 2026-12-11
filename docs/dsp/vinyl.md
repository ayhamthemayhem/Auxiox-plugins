# VINYL

Source: [AuxioxModules/dsp/vinyl.h](../../AuxioxModules/dsp/vinyl.h) · binding: [params/vinyl_params.h](../../AuxioxModules/params/vinyl_params.h) · used by: Calcinator ([plugin spec](../plugins/calcinator.md))

Class `auxiox::Vinyl`, settings struct `auxiox::VinylSettings`, internals in namespace `auxiox::vinyl_detail`. How a binding turns parameters into a settings struct is described in [module-bindings.md](../dsp/module-bindings.md). The binding's `format()` default (`modelWords = false`, plain numbers) exists for the retired plugin Patina, which is no longer in this repository; Calcinator passes `true`.

## What it does

A vinyl record emulator covering the whole disc chain: cutting (RIAA pre-emphasis, groove nonlinearity), playback (cartridge nonlinearity and resonances, platter wow with stylus tracking distortion, flutter), the phono preamp (RIAA de-emphasis, preamp harmonics and tone, an optional hot soft clipper), surface noise and crackle synthesised in code (no recordings), and a turntable stop/start with real pitch change. Disc type × turntable × cartridge select one of 12 models built from a base model plus per-factor changes; the tonearm position moves some values toward the inner groove. Harmonic stages are level-normalised ("calibrated THD"): their harmonic levels do not depend on input level. Latency is constant: `17 + ceil(0.01 fs)` samples (458 at 44.1 kHz).

## Signal flow

```mermaid
flowchart LR
    x(["L, R in"]) --> dry["dry ring, latency"]
    x --> gpre["× Input × Drive up × music tap"]
    gpre --> ms["M/S encode, ½ (L ± R)"]
    ms --> riaaPre["RIAA pre-emphasis"]
    riaaPre --> gthd["groove PolyTHD"]
    gthd --> gbank["groove bank, 2 slots"]
    gbank --> clk(("+"))
    clicks["stylus click generators, M and S"] --> clk
    clk --> cthd["cartridge PolyTHD"]
    cthd --> cbank["cartridge bank, 4 slots"]
    cbank --> pick["× pickup gain"]
    pick --> wow["wow + phase-distortion delay, 16-tap sinc"]
    wow --> flut["flutter AM"]
    flut --> dec["M/S decode + leak"]
    dec --> riaaDe["RIAA de-emphasis"]
    riaaDe --> pthd["preamp PolyTHD"]
    pthd --> pbank["preamp tone bank, 5 slots"]
    pbank --> clip["asymmetric soft clipper"]
    clip --> gpost["× Drive down"]
    gpost --> nsum(("+"))
    noise["surface noise: hiss, rumble, platter tone, crackle bed"] --> nsum
    noise -.->|"excites"| wow
    nsum --> hpf["rumble HPF"]
    hpf --> stop["stop / start line"]
    stop --> gout["× Output"]
    gout --> xf["power crossfade"]
    dry --> xf
    xf --> out(["L, R out"])
```

The chain runs in control segments of at most 16 samples, stage by stage, both channels of a stage interleaved ([vinyl.h:1170](../../AuxioxModules/dsp/vinyl.h#L1170)). Exact order:

0. **Control tick** at the start of each 16-sample segment ([vinyl.h:1128](../../AuxioxModules/dsp/vinyl.h#L1128)): coefficient and scalar glides, LFO rates and renormalisation, the phase-distortion random walk.
1. **Input stage** ([vinyl.h:1185](../../AuxioxModules/dsp/vinyl.h#L1185)): dry ring write/read; `g = gPre` (Input × Drive up × music tap, smoothed per sample); `M = ½ (g L + g R)`, `S = ½ (g L - g R)`; crackle tap gain per sample.
2. **Platter wow LFO** ([vinyl.h:1200](../../AuxioxModules/dsp/vinyl.h#L1200)): one sine for the segment, shared by M and S.
3. **Surface noise and crackle bed** (L / R) ([vinyl.h:1208](../../AuxioxModules/dsp/vinyl.h#L1208)): hiss, rumble, platter tone, crackle bed. Computed first because it also excites the stylus (stage 9); added to the music at stage 16.
4. **Cutting, groove** ([vinyl.h:1234](../../AuxioxModules/dsp/vinyl.h#L1234)): RIAA pre-emphasis, groove PolyTHD, groove bank (2 slots), on M and S.
5. **Crackle / pops** ([vinyl.h:1239](../../AuxioxModules/dsp/vinyl.h#L1239)): stylus clicks added to M and S.
6. **Cartridge** ([vinyl.h:1245](../../AuxioxModules/dsp/vinyl.h#L1245)): cartridge PolyTHD, cartridge bank (4 slots), on M and S.
7. **Wow and flutter, pickup** ([vinyl.h:1249](../../AuxioxModules/dsp/vinyl.h#L1249)): × pickup gain, write the wow lines, phase-distortion signal (HP1 16 Hz, LP2 613 Hz, soft limit), modulated sinc read. Then flutter AM ([vinyl.h:1278](../../AuxioxModules/dsp/vinyl.h#L1278)).
8. **M/S decode** with crosstalk leak ([vinyl.h:1297](../../AuxioxModules/dsp/vinyl.h#L1297)); from here on L / R.
9. **Phono preamp** ([vinyl.h:1308](../../AuxioxModules/dsp/vinyl.h#L1308)): RIAA de-emphasis, preamp PolyTHD, preamp tone bank (5 slots), asymmetric soft clipper.
10. **Output** ([vinyl.h:1325](../../AuxioxModules/dsp/vinyl.h#L1325)): × Drive down, + surface noise and bed, rumble HPF, stop / start line, × Output, power crossfade against the dry ring.

## Settings and parameters

### `VinylSettings` ([vinyl.h:92](../../AuxioxModules/dsp/vinyl.h#L92))

| Field | Type | Range (clamped in code) | Default | Unit | Meaning |
|---|---|---|---|---|---|
| `discType` | int | 0..1 | 0 | | 0 Lacquer master, 1 Pressed print |
| `turntable` | int | 0..1 | 0 | | 0 Studio / broadcast deck, 1 DJ deck |
| `cartridge` | int | 0..2 | 0 | | 0 Moving-magnet A, 1 Moving-coil, 2 DJ (spherical) |
| `tonearm` | float | 0..100 | 0 | % | 0 outer groove, 100 inner groove |
| `noise` | float | 0..100 | 50 | knob | surface noise; 0 Off, 50 = the model's level |
| `crackle` | float | 0..100 | 0 | knob | click amplitude range; 0 Off |
| `density` | float | 0..100 | 20 | knob | click rate range; 0 Off |
| `wowRate` | float | 0..100 | 50 | knob | 50 = model rate |
| `wowDepth` | float | -50..50 | 0 | knob | -50 Off (exactly 0), 0 = model depth |
| `flutRate` | float | 0..100 | 50 | knob | 50 = model rate |
| `flutDepth` | float | -50..50 | 0 | knob | -50 Off (exactly 0), 0 = model depth |
| `drive` | float | 0..100 | 0 | knob | +0.3 dB per unit before the nonlinear stages, -0.3 dB per unit after |
| `inGain` | float | -18..18 | 0 | dB | Input gain |
| `outGain` | float | -18..18 | 0 | dB | Output gain |
| `linkIO` | bool | | true | | Output follows Input inversely |
| `monitor` | int | 0..3 | 0 | | 0 Full, 1 Music only, 2 Noise only, 3 Crackle only |
| `stop` | bool | | false | | platter: true = stop (spin down), false = start / play |
| `stopTime` | float | 1..30000 used (0.01..30000 accepted) | 995 | ms | spin-down time constant; below 1 ms acts as 1 ms |
| `hpfOn` | bool | | true | | output rumble filter |
| `hpfFreq` | float | 1..500 | 2 | Hz | rumble filter corner |
| `enabled` | bool | | false | | module power |

### Binding ([vinyl_params.h:49](../../AuxioxModules/params/vinyl_params.h#L49))

The SDK maps a host value `n ∈ [0, 1]` with `mpc::Param::toPlain()` (the SDK's `framework/mpc_plugin.h`, outside this repository): linear float `plain = min + (max - min) · n`; log float `plain = min · (max/min)^n`; choice `index = lround(n · (count - 1))`; bool `n ≥ 0.5`. `settings()` reads ints with `lround(plain)` and bools with `plain ≥ 0.5` ([module_params.h:59](../../AuxioxModules/params/module_params.h#L59)). Every field is bound by Calcinator; Calcinator overrides the `vinyl_on` default to On.

| Field | Id | Display name | Kind | Range / choices | Default | Member | Value text (`format`, `modelWords` = true) |
|---|---|---|---|---|---|---|---|
| `kType` | `vn_type` | Disc Type | choice | `Lacquer`, `Pressed` | 0 | `discType` | choice text |
| `kTurntable` | `vn_turntable` | Turntable | choice | `Studio`, `DJ` | 0 | `turntable` | choice text |
| `kCartridge` | `vn_cartridge` | Cartridge | choice | `MM`, `MC`, `DJ Sph` | 0 | `cartridge` | choice text |
| `kTonearm` | `vn_tonearm` | Tonearm | float, linear | 0..100 | 0 | `tonearm` | `40 %` |
| `kNoise` | `vn_noise` | Vinyl Noise | float, linear | 0..100 | 50 | `noise` | `Off` at 0, else `50 %` |
| `kCrackle` | `vn_crackle` | Crackle | float, linear | 0..100 | 0 | `crackle` | `Off` at 0, else `%` |
| `kDensity` | `vn_density` | Crackle Rate | float, linear | 0..100 | 20 | `density` | `Off` at 0, else `%` |
| `kWowRate` | `vn_wow_rate` | Wow Rate | float, linear | 0..100 | 50 | `wowRate` | `MODEL` within 0.5 of 50, else `%` |
| `kWowDepth` | `vn_wow_depth` | Wow Depth | float, linear | -50..50 | 0 | `wowDepth` | `Off` at ≤ -50; `MODEL` within 0.5 of 0; else `+12 %` |
| `kFlutRate` | `vn_flut_rate` | Flutter Rate | float, linear | 0..100 | 50 | `flutRate` | as Wow Rate |
| `kFlutDepth` | `vn_flut_depth` | Flutter Dpth | float, linear | -50..50 | 0 | `flutDepth` | as Wow Depth |
| `kDrive` | `vn_drive` | Vinyl Drive | float, linear | 0..100 | 0 | `drive` | `%` |
| `kInGain` | `vn_in_gain` | Vinyl Input | float, linear | -18..18 | 0 | `inGain` | `+3.0 dB` |
| `kOutGain` | `vn_out_gain` | Vinyl Output | float, linear | -18..18 | 0 | `outGain` | `+3.0 dB` |
| `kLinkIO` | `vn_link_io` | Vinyl Link | bool | Off / On | On | `linkIO` | On / Off |
| `kMonitor` | `vn_monitor` | Vinyl Mon | choice | `Full`, `Music`, `Noise`, `Crackle` | 0 | `monitor` | choice text |
| `kStop` | `vn_stop` | Vinyl Stop | bool | Off / On | Off | `stop` | On / Off |
| `kStopTime` | `vn_stop_time` | Spin-Down | float, **log** | 0.01..30000 | 995 (n = 0.7716) | `stopTime` | `0.50 ms` below 0.995, `995 ms` below 999.5, else `12.0 s` |
| `kHpfOn` | `vn_hpf_on` | Rumble HPF | bool | Off / On | On | `hpfOn` | On / Off |
| `kHpfFreq` | `vn_hpf_freq` | Rumble Freq | float, **log** | 1..500 | 2 (n = 0.1115) | `hpfFreq` | `2.0 Hz` |
| `kOn` | `vinyl_on` | Vinyl On | bool | Off / On | Off | `enabled` | On / Off |

The binding also reports two monitor states to the plugin ([vinyl_params.h:87](../../AuxioxModules/params/vinyl_params.h#L87)): "listen" while Monitor is not Full and "stop" while Stop is on (both only while Vinyl On), and `clearMonitor()` sets Monitor back to Full and Stop to Off. How Calcinator shows and clears these is in [calcinator.md](../plugins/calcinator.md).

## Algorithm, stage by stage

### Conventions

- **Precision.** Filters, gains, smoothers and the nonlinear stages run in `double`. In `float`: the audio I/O, the three delay lines (wow, stop, dry), the sinc table and the sinc dot products, the phase-distortion soft limit, the PolyTHD normalisation reciprocal (`1.0f / (float) env`), and the stop line's speed gain.
- **dB to gain.** `dbToGain(db) = 10^(db/20)`; `gainOrOff(db, off) = db ≤ off ? 0 : dbToGain(db)` with `off = -140` for levels and `-144` for filter-slot gains ([vinyl.h:279](../../AuxioxModules/dsp/vinyl.h#L279)).
- **One-pole retain.** `retain(ms) = exp(-1 / (ms · 0.001 · fs))` ([vinyl.h:282](../../AuxioxModules/dsp/vinyl.h#L282)).
- **Biquad** `Bq`: **direct form I** in double ([vinyl.h:452](../../AuxioxModules/dsp/vinyl.h#L452)), `y = b0 x + b1 x1 + b2 x2 - a1 y1 - a2 y2` (`a0 = 1`). DF-I matters here because many coefficients glide while the filter runs.
- **Gliding biquad** `SBq` ([vinyl.h:492](../../AuxioxModules/dsp/vinyl.h#L492)): per control tick each of the 5 coefficients moves `c += (target - c) · k`; when the largest remaining difference is below 1e-11 the coefficients snap to the target. While the filter is exactly the identity and not moving, it is skipped, but its state is kept as if it ran (`x1, x2` = the last inputs, `y1, y2 = x1, x2`), so it can start filtering without a step.
- **Denormals.** No explicit protection; the module relies on flush-to-zero, which the SDK framework enables around `process()`.

### Filter design

**Generic slot** `{F, Q, G0, G1, G2}` (dB), analog prototype `H(s) = (gH s²/ω² + gB s/(ωQ) + gL) / (s²/ω² + s/(ωQ) + 1)` with `gL, gB, gH = gainOrOff(G0, G1, G2; -144)` ([vinyl.h:344](../../AuxioxModules/dsp/vinyl.h#L344)). All three gains 0 dB = identity. `Q = max(Q, 0.05)`, `F = max(F, 0.01)`.

- **F ≤ 0.1 fs: bilinear, pre-warped at F.** `t = tan(πF/fs)`, `tq = t/Q`, `ia0 = 1/(1 + tq + t²)`; `b0 = (gH + gB tq + gL t²) ia0`, `b1 = (2 gL t² - 2 gH) ia0`, `b2 = (gH - gB tq + gL t²) ia0`, `a1 = (2t² - 2) ia0`, `a2 = (1 - tq + t²) ia0`.
- **F > 0.1 fs: magnitude-matched.** Matched-Z poles: `w0 = 2π min(F, 0.47 fs)/fs`, `z = 0.5/Q`; `a1 = -2 e^(-z w0) cos(min(w0 √(1 - z²), 0.98π))` if `z < 1`, else `a1 = -2 e^(-z w0) cosh(w0 √(z² - 1))`; `a2 = e^(-2 z w0)`. Numerator matched in magnitude at DC, Nyquist and `fm = min(F, 0.28 fs)`:
  ```
  A0 = (1 + a1 + a2)²,  A1 = (1 - a1 + a2)²,  A2 = -4 a2
  wm = 2π fm / fs;  p1 = sin²(wm/2);  p0 = 1 - p1;  p2 = 4 p0 p1
  B0 = gL² A0;  B1 = |H(fs/2)|² A1;  B2 = (|H(fm)|² (A0 p0 + A1 p1 + A2 p2) - B0 p0 - B1 p1) / p2
  r0 = √B0;  r1 = √B1;  W = ½ (r0 + r1);  d = W² + B2
  b0 = ½ (W + √max(d, 0));  b1 = ½ (r0 - r1);  b2 = b0 ≠ 0 ? -(d > 0 ? B2 : -W²) / (4 b0) : 0
  ```
  `|H(f)|²` is the analog slot's magnitude: with `x = f/F`, `(gL - gH x²)² + (gB x/Q)²` over `(1 - x²)² + (x/Q)²` ([vinyl.h:326](../../AuxioxModules/dsp/vinyl.h#L326), using the unclamped F and Q).
- Shorthands: `designHp2(f, Q)` = slot `{f, Q, -144, -144, 0}`; `designLp2` = `{f, Q, 0, -144, -144}`; `designBp2` = `{f, Q, -144, 0, -144}` (unity peak).
- **First order** (bilinear, `t = tan(π min(f, 0.49 fs)/fs)`, [vinyl.h:386](../../AuxioxModules/dsp/vinyl.h#L386)): `LP1`: `b0 = b1 = t/(1+t)`, `a1 = (t-1)/(1+t)`. `HP1`: `b0 = 1/(1+t)`, `b1 = -b0`, same `a1`. High shelf `HS1(f, dB)` with `V = dbToGain(dB)`: `b0 = (V + t)/(1+t)`, `b1 = (t - V)/(1+t)`, same `a1` (DC gain 1, Nyquist gain V).

**RIAA** ([vinyl.h:412](../../AuxioxModules/dsp/vinyl.h#L412)), designed once in `prepare()`. Time constants 3180 µs, 318 µs, 75 µs; `T = 1/fs`, `p1 = e^(-T/3180e-6)`, `z2 = e^(-T/318e-6)`, `p3 = e^(-T/75e-6)`.

- De-emphasis: `H(z) = g (1 - z2 z⁻¹)(1 - zc z⁻¹) / ((1 - p1 z⁻¹)(1 - p3 z⁻¹))`, i.e. `b = g · (1, -(z2 + zc), z2 zc)`, `a = (1, -(p1 + p3), p1 p3)`; `g` normalises the gain to 0 dB at 1 kHz.
- `zc` (the extra zero that corrects the top octave) minimises the largest absolute error against the analog curve `10 log10((1 + (ωτ2)²) / ((1 + (ωτ1)²)(1 + (ωτ3)²)))`, both normalised at 1 kHz, over `f = 20 · 1.08^k` Hz up to `min(20000, 0.45 fs)`. Search: `zc = 0.05 k` for `k = -18..18` (start value 0), then 40 golden-section steps (factor 0.381966) on `[best - 0.05, best + 0.05]`; result clamped to ±0.95.
- Pre-emphasis is the exact inverse: `b = (1, -(p1 + p3), p1 p3) / g`, `a = (1, -(z2 + zc), z2 zc)`. The pair cancels to rounding error.

Measured (scratch program against the header):

| fs | zc | max error vs analog | de-emphasis b0, b1, b2 | a1, a2 |
|---|---|---|---|---|
| 44100 | -0.154946 | 0.2542 dB | 0.230929715, -0.179254421, -0.033319054 | -1.731979026, 0.733832928 |
| 48000 | -0.143546 | 0.1673 dB | 0.216220705, -0.171471703, -0.029069432 | -1.750935179, 0.752518920 |
| 88200 | -0.111014 | 0.0111 dB | 0.127010858, -0.108462207, -0.013606162 | -1.856141160, 0.856640490 |
| 96000 | -0.109340 | 0.0078 dB | 0.117417054, -0.100794791, -0.012424636 | -1.867054404, 0.867478484 |

### Models (disc, turntable, cartridge, tonearm)

`buildModel(type, deck, cart, arm = tonearm/100)` ([vinyl.h:237](../../AuxioxModules/dsp/vinyl.h#L237)) builds the 12 models from model 0 (Lacquer / Studio / MM) plus per-factor changes chosen in code. Each model has an L set and an R set (index `c` = 0, 1). In the M/S stages (groove, cartridge) the L set is used for M and the R set for S; the preamp uses the L set for L and the R set for R.

Base values (model 0):

| Item | Value |
|---|---|
| Preamp harmonics H2..H7, L (dB) | -31.34, -46.98, -60.63, -71.18, -54.89, -65.31; H8..H12 off |
| Preamp harmonics H2..H7, R (dB) | -28.03, -40.47, -67.38, -54.52, -47.54, -50.43; H8..H12 off |
| Preamp tone slots 0..3 `{F, Q, G0, G1, G2}` | (10, 0.53, -2.9, -1.4, 0) · (80, 0.4, -0.2, 0, 0.06) · (2500, 0.6, 0, 0.2, -0.18) · (20500, 1.15, 0, -1.15, -5) |
| Groove slot 0 | (1000, 0.3, 0, 0.05, 0.05) |
| Cartridge slot 0 (subsonic HP + band) | (20, 1.0, -144, 0, 0) |
| Groove PolyTHD harmonic HP / LP | HP2 100 Hz Q 1.001; LP2 14930.3 Hz Q 0.899 |
| Cartridge / preamp PolyTHD harmonic HP | HP2 50 Hz Q 0.7 each; no LP |
| PolyTHD max gain (envelope floor) | groove 90 dB, cartridge 90 dB, preamp 40 dB |
| Soft clipper | +7 dB (positive), +9 dB (negative), order 2 |
| Phase distortion | limit -6.5 dB, post 0 dB, HP1 16 Hz, LP2 613 Hz, random 9 dB at 5 Hz; e unit = 1 sample at 96 kHz; kNoise = 1 |
| Flutter AM clipper | +thr -5.97 dB, -thr -6.07 dB |
| Clicks | window 0.13 ms; 10 shaping LP2 at 12000 - 888.7 k Hz (k = 0..9), Q 0.7 |
| Surface noise | hiss -62 dB RMS, rumble -58 dB RMS, platter tone -70 dB peak (at Noise 50) |
| Hiss shape | LP1 7000 Hz × high shelf 2000 Hz +3 dB |
| Rumble band | BP2 21.2 Hz Q 0.7; M weight 0.5, S weight 0.86602540378443865 |
| Crackle bed | BP2 5196.15 Hz Q 0.866; density × 8; -20 dB |
| Output HPF Q | 0.7 |

Per-factor tables ([vinyl.h:186](../../AuxioxModules/dsp/vinyl.h#L186)):

| Disc type | Groove harmonics H2..H12 (dB) | Groove slot 1 | hiss / rumble / bed offset (dB) |
|---|---|---|---|
| 0 Lacquer | -79.4, -79.7, -90.97, -80.64, -90.48, -82.66, off, -83.79, off, off, off | flat | 0 / 0 / 0 |
| 1 Pressed | -58, -66, -74, -78, -84, -86, off, -90, off, off, off | (15000, 0.7, 0, -0.5, -1.5) | +4 / +2 / +6 |

| Turntable | wow rate Hz | wow depth ms | flutter rate Hz | flutter depth dB | rumble + platter tone offset dB | soft clipper | preamp harmonics offset dB | M↔S leak dB | preamp slot 4 |
|---|---|---|---|---|---|---|---|---|---|
| 0 Studio | 0.555 | 0.04 | 0.85 | -49 | 0 | off | 0 | off | flat |
| 1 DJ | 0.555 | 0.07 | 1.6 | -43 | +6 | on | +3 | -30 | (70, 0.6, 1.0, 0.5, 0) |

| Cartridge | resonance F Hz | resonance Q (L / R set) | low slot | dip slot | pickup gain dB | cartridge harmonics | preamp harm. offset dB | PD gain dB | hiss offset dB |
|---|---|---|---|---|---|---|---|---|---|
| 0 MM | 18000 | 1.0 / 1.1 | (130, 0.75, 0, 0.6, 0) | (5050.6, 0.35, 0, -0.3, -1.4) | 0.4 | all off | 0 | 0 | 0 |
| 1 MC | 24000 | 0.9 / 1.0 | (130, 0.75, 0, 0.4, 0) | (5050.6, 0.35, 0, -0.2, -0.6) | 0 | all off | -3 | -3 | +1.5 |
| 2 DJ Sph | 14500 | 0.75 / 0.8 | (110, 0.75, 0, 1.2, 0) | (5050.6, 0.35, 0, -0.6, -2.5) | 0.6 | H2 -48, H3 -58 | +1 | +6 | -1 |

Tonearm additions at 100 (× `arm`): resonance F -3000 / -2000 / -3500 Hz and resonance Q -0.3 / -0.2 / -0.25 (MM / MC / DJ Sph); dip slot G1 -0.7 dB and G2 -0.7 dB (all); preamp harmonics +9 / +6 / +12 dB.

Assembly, per channel set `c`:

```
preOff     = ttPreDb[deck] + cartPreDb[cart] + arm · armPreDb[cart]
preH[k]    = preH0[c][k] ≤ -140 ? -140 : preH0[c][k] + preOff        (k = H2..H12)
grooveH    = discGrooveH[type];  cartH = cartH[cart]
groove     = { (1000, 0.3, 0, 0.05, 0.05), discSlot[type] }
cart       = { (20, 1, -144, 0, 0),
               (resHz[cart] + arm · armResHz[cart], resQ[cart][c] + arm · armResQ[cart], 0, 0, -60),
               cartLow[cart],
               cartDip[cart] with G1, G2 += arm · (-0.7) }
pre        = { preTone0[0..3], ttPreSlot[deck] }
pickupDb = cartPostDb[cart];  clip = ttClip[deck];  pdDb = cartPdDb[cart];  leakDb = ttLeakDb[deck]
wowRate, wowMs, flutRate, flutDb from the turntable
hissDb   = -62 + discHiss[type] + cartHiss[cart]
rumbleDb = -58 + discRumble[type] + ttRumble[deck];  rotDb = -70 + ttRumble[deck];  bedDb = discBed[type]
```

The resonance slot `(F, Q, 0, 0, -60)` is a resonant low-pass: flat below F, a peak of about `√(1 + Q²)` at F, falling toward -60 dB above.

### User mappings ([vinyl.h:959](../../AuxioxModules/dsp/vinyl.h#L959))

- **"Centre = model" map** ([vinyl.h:285](../../AuxioxModules/dsp/vinyl.h#L285)): `u ≤ uMid: p = m - (u - uMid)/(uMin - uMid) · (m - pMin)`, else `p = m + (u - uMid)/(uMax - uMid) · (pMax - m)`.
  - Wow rate: `u ∈ [0, 100]`, centre 50, Hz range 0.3..5.0.
  - Flutter rate: centre 50, Hz range 0.05..5.0.
  - Wow depth: `u ≤ -50` → 0 exactly; else centre 0 over -50..50, ms range 0.01..10; samples = `min(ms · 0.001 · fs, wowMax)`.
  - Flutter depth: `u ≤ -50` → 0 exactly; else centre 0, dB range -52..0, linear gain = `dbToGain(p)`.
- **Gains:**
  ```
  inDb  = clamp(inGain, -18, 18);  drive = clamp(drive, 0, 100)
  outDb = clamp(clamp(outGain, -18, 18) - (linkIO ? inDb : 0), -18, 18)       (Link: effective value)
  music = monitor ∈ {0, 1} ? 1 : 0
  gPre  = dbToGain(inDb + 0.3 · drive) · music;  gPost = dbToGain(-0.3 · drive);  gOut = dbToGain(outDb)
  ```
- **Noise knob** ([vinyl.h:291](../../AuxioxModules/dsp/vinyl.h#L291)), dB re the model level: `u ≤ 0` → off; `u ≤ 25`: `-48 + 24 u/25`; `u ≤ 50`: `-24 + 24 (u - 25)/25`; else `48 (u - 50)/50`. `gNoise = monitor ∈ {0, 2} ? dbToGain(that) : 0`. Note the knob is discontinuous at 0 (off, then -48 dB just above).
- **Crackle tap:** `gCrackle = monitor ∈ {0, 3} ? 1 : 0`.
- **Crackle amount → click amplitude range** ([vinyl.h:299](../../AuxioxModules/dsp/vinyl.h#L299)), `t = 0.02 u`: `u ≤ 0` off; `t ≤ 1`: `[gLo, gHi] = [-45 + 21t, -27 + 21t]` dB; `t > 1`: `[-24, -6 + 12 (t - 1)]` dB.
- **Density → click rate range** ([vinyl.h:308](../../AuxioxModules/dsp/vinyl.h#L308)): `u ≤ 0` off; `t ≤ 1`: `[fLo, fHi] = [0.05 + 0.15t, 0.1 + 0.7t]` clicks/s; `t > 1`: `[0.2 + 0.2 (t - 1), 0.8 + 2.2 (t - 1)]`. The default 20 gives 0.11..0.38 clicks/s.
- Clicks are on when both Crackle and Density are above 0. Stylus generator: `nMin = fs/fHi`, `nMax = fs/fLo` samples, amplitudes `dbToGain(gLo)..dbToGain(gHi)`. Crackle bed: `nMin = fs/(8 fHi)`, `nMax = fs/(8 fLo)`, amplitudes `dbToGain(g + (-20) + bedDb)`. These are not smoothed.
- **Rumble HPF:** `hpfOn ? designHp2(clamp(hpfFreq, 1, 500), 0.7) : identity`, glides with the fast rate.
- **Stop:** `aDown = clamp(1 / (clamp(stopTime, 1, 30000) · 0.001 · fs), 0, 1)`; `aUp = 1 / (0.0398 fs)` (39.8 ms).

### Smoothing

Constants: `cFast = retain(20 ms)`, `cSlow = retain(120 ms)` per sample; `kFast = 1 - exp(-16 / (0.02 fs))`, `kSlow = 1 - exp(-16 / (0.12 fs))` per 16-sample control tick (the same time constants).

| What | Smoother | Rate |
|---|---|---|
| `gPre`, `gPost`, `gOut`, `gNoise`, `gCrackle` (linear gains) | per sample, `cur = tgt + (cur - tgt) · c`, applied before use; snap at the tick when within 1e-9 | always `cFast` |
| Wow depth (samples), flutter depth (linear) | per sample, same form; snap within 1e-7 (wow) / 1e-9 (flutter) | `cSlow` if the model changed, else `cFast` |
| All slot coefficients (groove, cartridge, preamp) | per tick, `SBq` coefficient glide | `kSlow` on a model change, `kFast` on a tonearm-only change |
| PolyTHD harmonic gains (linear) | per tick, `g += (gt - g) k`, snap within 1e-12 | as the slots |
| Pickup gain, clipper amount (0 / 1), PD gain, leak, hiss / rumble / platter gains, wow rate, flutter rate | per tick, `cur += (tgt - cur) k`, snap within `1e-10 (1 + |tgt|)` | `kSlow` on a model change, else `kFast` |
| Rumble HPF coefficients | per tick `SBq` glide | `kFast` |
| Power | linear ramp, step `1/(0.01 fs)` (10 ms) | |

The rate of a glide is the one given at the last `applySettings()` call: a later knob move during a model morph switches the scalar glides (wow and flutter rate / depth) to the fast rate, while the slot coefficients keep the slow rate until their targets change again. A model change therefore morphs every derived value over about 120 ms instead of crossfading two outputs.

### Control tick ([vinyl.h:1128](../../AuxioxModules/dsp/vinyl.h#L1128))

Runs before the first sample of every 16-sample segment; the counter persists across `process()` calls, so ticks fall on fixed sample positions counted from the last clear. In order: slot glides (groove, cartridge, preamp, HPF); PolyTHD glides; scalar glides; if the wow or flutter rate moved, recompute `cos/sin(2π rate/fs)`; renormalise both LFO rotators with `k = ½ (3 - |z|²)`; advance the phase-distortion random walk `rand += randK (lcg() - rand)` with `randK = 1 - exp(-2π · 5 · 16 / fs)`; settle the per-sample smoothers; update `noiseOn` (`gNoise` current or target ≠ 0) and `crackleLive` (`gCrackle` current or target ≠ 0).

### Input stage and M/S

Per sample: write `L, R` into the dry ring at `dryW`, read `dryW - latency`, `dryW++`; `g = gPre.next()`; `M = ½ (g L + g R)`, `S = ½ (g L - g R)`; `crk = gCrackle.next()`. Music is muted by the Noise and Crackle monitor taps through `gPre` (a 20 ms fade); the chain keeps running.

### Platter LFOs

Wow: complex rotator `(zr, zi)`, `c = cos(2π wowRate/fs)`, `s = sin(...)`, per sample `r = zr c - zi s; zi = zr s + zi c; zr = r`, output `zi`. One LFO for M and S. Flutter: a second rotator `(fr, fi)` at the flutter rate, advanced every sample in the flutter stage. Both start at `(1, 0)` after a clear.

### Surface noise and crackle bed (L / R)

Only while `noiseOn` ([vinyl.h:1208](../../AuxioxModules/dsp/vinyl.h#L1208)). Four LCGs give uniform white noise in [-1, 1) (variance 1/3): `hL, hR` (hiss), `r0, r1` (rumble).

```
hL, hR → hiss biquad (LP1(7000) · HS1(2000, +3 dB), one biquad: b0 = a.b0 b.b0, b1 = a.b0 b.b1 + a.b1 b.b0, b2 = a.b1 b.b1, a1 = a.a1 + b.a1, a2 = a.a1 b.a1)
r0, r1 → BP2(21.2 Hz, Q 0.7)
hissK   = dbToGain(hissDb) · hissNorm;   rumbleK = dbToGain(rumbleDb) · rumbleNorm;   rotK = dbToGain(rotDb)
g  = gNoise.next()
nL = g · (hissK hL + 0.5 rumbleK r0 + 0.8660254 rumbleK r1 + rotK · zi)
nR = g · (hissK hR + 0.5 rumbleK r0 - 0.8660254 rumbleK r1 - rotK · zi)
```

`hissNorm = 1/√(E/3)` and `rumbleNorm` likewise, with `E` the energy of the filter's impulse response summed over `2 fs` samples ([vinyl.h:786](../../AuxioxModules/dsp/vinyl.h#L786)): the shaped noise has unit RMS before `hissK`, so at Noise 50 the hiss is -62 dB RMS per channel and the rumble -58 dB RMS per channel (model 0). The rumble is mostly vertical: its S (difference) part has weight 0.866, the M part 0.5. The platter tone is a sine at the wow rate in the S part, -70 dB peak.

Crackle bed ([vinyl.h:1226](../../AuxioxModules/dsp/vinyl.h#L1226)), while `crackleLive` and clicks are on, or while a bed click still rings: `nL += crk · bedL.tick(bedCfg, shapes, nPulse, envStep, BP2(5196.15, 0.866))`, `nR` likewise with `bedR`.

### Cutting: RIAA pre-emphasis, groove PolyTHD, groove bank

On M and S: RIAA pre-emphasis biquad, groove PolyTHD (if any harmonic is on; HP and LP on the harmonics), groove slots 0 and 1 (M with the L set, S with the R set).

### PolyTHD ([vinyl.h:559](../../AuxioxModules/dsp/vinyl.h#L559))

Per channel `c`, per sample, with `g[h] = gainOrOff(level_h, -140)` for h = 2..12 and `N` = the highest h with a non-zero current or target gain:

```
env = max(|x|, env · rel);  env = max(env, floor)          rel = exp(-1/(0.5 fs)) (500 ms), floor = 10^(-maxGain/20)
xn  = x · (double)(1.0f / (float) env)                      (normalised to about ±1)
Clenshaw: b1 = b2 = 0;  for h = N .. 2: b0 = g[h] + 2 xn b1 - b2;  b2 = b1;  b1 = b0
v   = xn (2 xn b1 - b2) - b1 - h0                           (= Σ g_h T_h(xn) - Σ g_h T_h(0))
dc += dcK (v - dc)                                          dcK = 1 - exp(-2π · 5 / fs)
h   = (v - dc) · env
```

`h0 = Σ_{h even} (-1)^(h/2) g[h]` (the polynomial's value at 0, recomputed whenever the gains move), so silence in gives exactly 0 out. The harmonic signal `h` is filtered (HP2, and LP2 for the groove stage) and added: `y = x + h`. Because `xn` is a peak-normalised signal and `T_n(cos θ) = cos(nθ)`, a steady sine gets harmonic n at exactly `level_n` dB below the fundamental at any input level (instantaneous-attack peak follower, 500 ms release).

### Crackle / pops: stylus clicks ([vinyl.h:633](../../AuxioxModules/dsp/vinyl.h#L633))

While `crackleLive` and clicks are on, or while a click still rings: `M += crk · clickM.tick(...)`, `S += crk · clickS.tick(...)`, no band-pass. Generator (same algorithm for the bed, which adds the band-pass):

```
rnd(): seed = seed · 0x9E3779 + 1 (uint32);  return (int32) seed / 2^31            in [-1, 1)
tick(cfg):
  if cfg.on:
      if countdown ≤ 0:
          countdown = nMin + |rnd()| · (nMax - nMin)
          if armed:                                   (the first expiry after switching on only arms)
              r2 = rnd();  a = gMin + |r2| (gMax - gMin);  amp = r2 < 0 ? -a : a
              shape = clamp(floor(|r2| · 10), 0, 9)     (louder clicks get the darker shapes)
              pulseLeft = nPulse;  env = 1;  ringing = true;  count++
          armed = true
      else countdown -= 1
  else armed = false
  if not ringing: return 0
  p = 0;  if pulseLeft > 0: p = amp · env;  env = max(env - 1/nPulse, 0);  pulseLeft--
  y = LP2_shape(p)                  (DF-I, coefficients designLp2(12000 - 888.7 shape, 0.7))
  if band-pass: y = BP2(y)           (bed only)
  if pulseLeft == 0 and |y1| + |y2| + |v1| + |v2| < 1e-10: ringing = false, filter states zeroed
  return y
```

`nPulse = max(1, floor(0.13e-3 · fs))` (5 at 44.1 kHz, 6 at 48 kHz, 12 at 96 kHz), so a click is a linearly decaying pulse `amp · (1, 1 - 1/N, ..., 1/N)` through one of ten low-passes (12000 Hz down to 4001.7 Hz). The countdown is a double, so the interval between clicks is `ceil(countdown) + 1` samples. A new click retargets the shaping filter's coefficients without clearing its state.

### Cartridge: PolyTHD and resonance bank

On M and S: cartridge PolyTHD (active only for DJ Sph: H2 -48, H3 -58 dB; HP2 50 Hz on the harmonics), then cartridge slots 0..3.

### Wow and stylus phase distortion ([vinyl.h:1249](../../AuxioxModules/dsp/vinyl.h#L1249))

```
pick = pickup (linear);  pd = pdGain (linear)
per sample i:
    write (float) M·pick and S·pick into the wow lines at w = (wowW + i) & mask (+ guard copy)
    eL = 2 pd (pick (M + S) + nL)          (left groove wall: EH M' + EV S', with EH = EV)
    eR = 2 pd (pick (M - S) + nR)          (right groove wall)
eL, eR → HP1(16 Hz) → LP2(613 Hz, Q 0.70710678118654752)
per sample i (float soft limit, abs mode):
    T  = (float) 10^(-6.5/20)
    qL = |eL| T / (T + |eL|);  qR = |eR| T / (T + |eR|)
    e  = max(qL, qR) · (fs / 96000) + rand · randScale
    d  = clamp(off + e + wowDepth.next() · zi[i], 8, wowN - 32)
    M, S = sincRead2(wow lines, d)
wowW += n
```

`e` is in samples at 96 kHz scaled to the running rate, so tracking distortion does not change with the sample rate. `randScale = dbToGain(9) · 1e-3 · (fs/96000) / √((1/3) · randK / (2 - randK))`: the random walk (one-pole low-passed uniform noise, updated per tick, constant within a segment) has an RMS of `2.818e-3 · fs/96000` samples (1.29e-3 samples at 44.1 kHz, by the formula). It is always on.

Line sizes: `wowMax = ceil(0.01 fs - 1e-9)` samples (441 at 44.1 kHz), centre `off = 8 + wowMax + 1` (450), `wowN = nextPow2(off + wowMax + ceil(4 fs/96000) + 32)` (1024 at 44.1 kHz), each line `wowN + 16` floats.

### Sinc interpolator ([vinyl.h:888](../../AuxioxModules/dsp/vinyl.h#L888))

Table `sinc[257][16]` (float), built in `prepare()`:

```
for p = 0..256:  fd = p / 256
    for t = 0..15:  x = (8 - t) - fd;  r = x / 8
                    w = |r| ≤ 1 ? I0(6 √(1 - r²)) / I0(6) : 0         (Kaiser, β = 6)
                    h[t] = sinc(x) · w,   sinc(x) = sin(πx)/(πx), 1 at x = 0
    row = h / Σ h                      (unity DC gain)
rows 0 and 256 are exact deltas: 1 at t = 8 (row 0), at t = 7 (row 256)
I0(x) = Σ_{k=0}^{49} ((x/2)^k / k!)²   (series, 49 terms after the 1)
```

Read at delay `d ≥ 8` of a line whose newest sample is at `w` (lines are written with an increasing index and a 16-sample guard copy, so a read never wraps):

```
di = floor(d);  ph = (d - di) · 256;  p = floor(ph);  mu = (float)(ph - p)
x  = &buf[(w - di - 8) & mask]                     (tap t multiplies the sample of delay di + 8 - t)
sincRead2 (wow, two lines):  k[t] = h_p[t] + mu (h_{p+1}[t] - h_p[t]);  y = Σ k[t] x[t]
sincRead  (stop line):        a = Σ h_p[t] x[t];  b = Σ h_{p+1}[t] x[t];  y = a + mu (b - a)
```

Dot products are in float with four partial sums (taps t mod 4), combined as `(s0 + s1) + (s2 + s3)`. The table has no cutoff below Nyquist (full-band sinc).

### Flutter AM ([vinyl.h:1278](../../AuxioxModules/dsp/vinyl.h#L1278))

Per sample: advance the flutter rotator; `d = flutDepth.next()`; if `d ≠ 0`: `am = clamp(d · fi, -0.4971..., +0.5029...)` (limits `dbToGain(-6.07)` and `dbToGain(-5.97)`); `M *= 1 + am`, `S *= 1 + am`. At the model 0 depth (-49 dB) this is about ±0.35 % gain ripple at 0.85 Hz.

### M/S decode with crosstalk leak

`k = leak` (linear; 0 except DJ deck, -30 dB = 0.0316): `m = M + k S`, `s = S + k M`, `L = m + s`, `R = m - s`. Without leak `L = M + S`, `R = M - S` (no ½: the encode carried it).

### Phono preamp

Per L / R: RIAA de-emphasis, preamp PolyTHD (L set on L, R set on R; HP2 50 Hz on the harmonics), preamp slots 0..4.

**Asymmetric soft clipper** ([vinyl.h:1313](../../AuxioxModules/dsp/vinyl.h#L1313)), while the clipper amount `a` (0 or 1, glided on a model change) is above 0:

```
T = x ≥ 0 ? 10^(7/20) : 10^(9/20)
y = x + a · (x T / √(T² + x²) - x)            (order 2: x (T² / (T² + x²))^(1/2))
```

Only the DJ deck turns it on. Drive raises the level into it (+0.3 dB per unit) and lowers the level after it (-0.3 dB per unit), so Drive changes the sound only through this clipper and the level-dependent phase distortion; the PolyTHD stages are level-normalised.

### Output: noise, rumble HPF, stop / start, power

Per sample: `L = L · gPost.next() + nL`, `R = R · gPost + nR` (the noise is added after Drive down); rumble HPF (2nd-order HP, Q 0.7); then the stop line, `× gOut.next()`, and the power crossfade.

**Stop / start** ([vinyl.h:1349](../../AuxioxModules/dsp/vinyl.h#L1349)). Stop line: `stopN = nextPow2(ceil(5 fs))` floats per channel (262144 at 44.1 / 48 kHz), always written (float, with guard copy). States: `idle` (playing), `v` (platter speed), `lag` (read delay in samples), `held` (stopped and muted), a 10 ms read crossfade (`jumpLen = lround(0.01 fs)`). Per sample, after writing the input at `w`:

```
if idle: out = line[w - 8]                                     (exact 8-sample delay)
else:
    if stopping: v -= v · aDown;  if v < 1e-4: v = 0, held = true (crossfade cancelled)
    else:        v += (1 - v) · aUp                              (39.8 ms)
    if held: out = 0
    lag += 1 - v;  if crossfading: fromLag += 1 - v
    if not crossfading and lag > stopN - 32 - jumpLen - 16: fromLag = lag; lag -= stopN/2; start crossfade
    y = sincRead(line, w, lag);  if crossfading: y = z + (y - z) · (1 - left/jumpLen), z = sincRead(line, w, fromLag)
    out = y · (float) v                                          (velocity cartridge: level follows speed)
    if starting and v ≥ 1 - 1e-5 and not crossfading: v = 1; if lag ≠ 8: crossfade to lag = 8, else idle = true
```

Stop on (level-acted, [vinyl.h:1052](../../AuxioxModules/dsp/vinyl.h#L1052)): from idle, start spinning down from `v = 1`, `lag = 8`; during a spin-up, spin down again from the current speed and lag. Stop off: if held, restart at `v = 0`, `lag = 8` (the live input, no crossfade, output was silent); if still spinning down, crossfade the read position to the live input (`lag = 8`) over 10 ms and spin up from the current speed. Once back at speed the read position is crossfaded onto the exact live tap and the line goes idle, so the output rejoins the dry path bit-exactly and the latency never changes. Spin-down reaches -43 dB at 5 × Spin-Down (`e⁻⁵`) and mutes at `v < 1e-4` (9.21 × Spin-Down).

**Power** ([vinyl.h:1329](../../AuxioxModules/dsp/vinyl.h#L1329)): `power` ramps linearly toward the target by `1/(0.01 fs)` per sample, except while the switch-on wait `warm` counts down (`latency + (int)(0.005 fs)` samples after a switch-on from fully off). Output: `power ≥ 1 ? y : power ≤ 0 ? dry : dry + (y - dry) · power` (a **linear** 10 ms crossfade). When `power = 0`, the module is off and no wait is pending, `process()` only runs the dry ring: output = input delayed by `latency()`, bit-exact.

## Sample rate, block size, latency

- **Latency:** `latency() = off + 8 = 8 + ceil(0.01 fs - 1e-9) + 1 + 8` samples: 458 at 44.1 kHz, 497 at 48 kHz, 977 at 96 kHz (test). The wow line's centre delay (450 at 44.1 kHz) must cover the largest wow depth, 10 ms; the stop line adds 8 samples (its sinc half-length) even when idle. Constant under every setting and power state; the dry path is delayed by the same amount.
- **What depends on fs:** every coefficient (slot design switches from bilinear to magnitude-matched at 0.1 fs, so a slot can change method between rates); RIAA `zc`; wow depth ms → samples; phase distortion scaled by fs/96000; noise normalisation (computed at `prepare()`); click pulse length `floor(0.13 ms · fs)` (0.113 ms at 44.1 kHz, 0.125 ms at 48 kHz); line sizes; smoothing coefficients (computed per sample or per 16-sample tick from the time constants). If `fs ≤ 0` is passed, 44.1 kHz is used. Nothing else assumes 44.1 kHz.
- **Block size:** `maxBlockSize` is ignored; any length works. The 16-sample control grid is counted across calls, so the output does not depend on the host block size. Measured (scratch program, 48 kHz, DJ deck, crackle 60 / density 80, wow and flutter +20, drive 30): blocks of 100 vs 37 samples give a max difference of 0.0 on both channels. Settings changes take effect at `setSettings()` calls, between blocks.

## State and reset

| Call | Effect |
|---|---|
| `prepare(fs, maxBlock)` | The only allocation: wow, dry and stop lines. Builds the sinc table, RIAA, fixed filters (PolyTHD HP/LP, click shapes, bed BP, PD HP/LP, hiss, rumble), noise normalisation. Applies default-constructed settings as "old" with snap, clears all state, zeroes the dry ring, power = `enabled ? 1 : 0`. |
| `reset()` | Applies the current settings with snap, clears all state, zeroes the dry ring, power snaps to `enabled`, no wait. |
| `setSettings(s)` | Recomputes targets (model rebuilt only when type / turntable / cartridge / tonearm changed). Switching on from fully off clears all state (smoothers snap) and starts the `latency + 5 ms` wait. Before `prepare()` it only stores the settings. |

"Clears all state" (`clearState()`, [vinyl.h:1075](../../AuxioxModules/dsp/vinyl.h#L1075)): every biquad state, the three PolyTHD envelopes, DC trackers and filters, the wow and stop lines, all four click generators (back to their seeds, unarmed), the four noise LCGs and the PD random-walk LCG (back to their seeds), the PD filters, line indices, both LFOs to `(1, 0)`; all smoothers snap to their targets (coefficients too); the stop state snaps to the `stop` setting (stopped = held, silent); the control counter restarts so the next sample begins with a tick. The dry ring survives a switch-on (it feeds the crossfade).

## Randomness and reproducibility

| Source | Generator | Seed after a clear | Advances |
|---|---|---|---|
| Hiss L, hiss R, rumble 0, rumble 1 | `s = s · 1664525 + 1013904223`, out `(int32) s / 2^31` | `0xA5A5A5 + 977 c`, c = 0..3 | once per sample each, only while `noiseOn` |
| Phase-distortion random walk | same LCG | `0x5EED` | once per 16-sample tick, **always** |
| Stylus clicks M, S | `seed = seed · 0x9E3779 + 1`, out `(int32) seed / 2^31` | `0x1234567`, `0x7654321` | per countdown expiry (1 or 2 draws), only while the generator is ticked |
| Crackle bed L, R | same | `0x2468ACE`, `0x13579BD` | same |

- Everything is seeded at each clear (prepare, reset, switch-on from off). There is no time- or address-based seed: two instances given the same input, settings and call sequence produce identical output (measured: bit-identical renders of two instances).
- The generators pause while their gate is closed (noise at 0 or a monitor tap that excludes it; crackle off), and resume where they stopped. Output therefore depends on the settings history since the last clear, deterministically.
- **Null test.** Set Noise 0 and Crackle or Density 0 (or use these as seeds): then the only random source left is the phase-distortion random walk, which is always on and cannot be switched off by a parameter. A port must reproduce it (seed `0x5EED`, one draw per 16-sample tick on the absolute tick grid, the one-pole update and `randScale`) to null below roughly -55 dB at high frequencies; by the formula, its RMS delay modulation of 1.29e-3 samples at 44.1 kHz is about 1.8e-3 rad of phase at 10 kHz.

## Design notes

- **Surface noise and crackle** are synthesised in code, with no recordings: hiss, rumble (mostly vertical), the platter tone at the wow rate, and a crackle bed (a second click generator per L / R, density × 8, -20 dB, 3-9 kHz band-pass). Noise scales hiss, rumble and platter tone; the bed follows Crackle / Density.
- **Models.** The 12 models are model 0 plus per-factor changes chosen in code.
- **Harmonics** use Chebyshev polynomials, `Σ g_n T_n(xn)` (Clenshaw), minus their value at 0. Plain powers `xn^(k+1)` would put H2 6 dB low and leak into lower harmonics.
- **Cartridge PolyTHD**: HP2 50 Hz Q 0.7, no LP, as the preamp.
- **PolyTHD DC tracker**: one-pole at 5 Hz.
- **Interpolators**: 16-tap Kaiser (β 6) windowed sinc, 256 phases, full-band. The header gives within ±0.01 dB to 15 kHz at 44.1 kHz (not covered by the test).
- **Wow**: one LFO for M and S, with no L / R phase offset.
- **Tracking distortion** is computed for both groove walls (`EH M' ± EV S'`), and the larger `|e|` drives the delay; a single `e = EH M' + EV S'` would follow the left wall only. For mono material both give the same result.
- **Units**: `e` is in samples at 96 kHz, scaled by fs/96000; `kNoise = 1`.
- **LFO renormalisation**: `k = ½ (3 - |z|²)` once per 16-sample tick.
- **Wow / flutter Depth -50** ("Off") is exactly zero, not the internal minimum.
- **Filter slots**: bilinear up to 0.1 fs, magnitude-matched above; double-precision DF-I.
- **RIAA**: matched-Z poles / zero plus one optimised extra zero; pre-emphasis is its exact inverse. Component trims are not modelled.
- **M/S decode** sits after flutter, before RIAA de-emphasis; the preamp runs per L / R.
- **Stop and Link are automatable**, and Stop is acted on by level (on = stopping / stopped): on the MPC, automation is how a stop is played in a sequence.
- **Spin-Down** has a log taper, default 995 ms; values below 1 ms act as 1 ms.
- **Stop line**: 5 s. If the lag outgrows it, the read jumps forward under a 10 ms crossfade. Amplitude follows platter speed.
- **Model switches**: every derived value glides (one-pole on coefficients, levels, gains, rates) with a 120 ms TC; other changes use 20 ms. A convex blend of two stable biquads is stable.
- **Link In/Out** is applied as the effective output gain `Output - Input`, clamped to -18..18 dB, because a module cannot move another parameter.
- **Not implemented**: hum and dither (off in every model), NormPeak modes 1-4, a de-esser and diagnostic controls.
- **Filter banks**: 2 groove, 4 cartridge and 5 preamp slots; preamp slot 4 is the DJ deck's low lift.
- **Bypass crossfade**: 10 ms, linear; after a switch-on from off, it waits one latency + 5 ms.

## Porting notes

- **Control grid.** All coefficient, harmonic-gain and scalar glides, LFO renormalisation and the PD random walk happen once per 16 samples, before the segment's first sample, on a grid counted from the last clear (not from the block start). Per-sample smoothers (`gPre`, `gPost`, `gOut`, `gNoise`, `gCrackle`, wow and flutter depth) advance before their sample is used.
- **DF-I with gliding coefficients.** Keep direct form I: during a 20 ms or 120 ms glide the filter output depends on the structure.
- **Identity slots** keep their state as if they ran (`y = x`), so a slot that starts gliding away from flat has no transient.
- **Float steps:** the line contents, the sinc table and dot products (4 partial sums), the PD soft limit (`ql = el · Tf / (Tf + el)` in float), the PolyTHD reciprocal `1.0f / (float) env`, the stop line gain `(float) v`, and the stop line's input (`(float) L`). `sincRead2` interpolates the kernel first; `sincRead` interpolates the two dot products; both differ at float rounding.
- **M/S scaling** is ½ on encode and 1 on decode. Clicks are added to M and S by separate generators: an M click is in phase in L and R, an S click is opposite.
- **The PD excitation** uses the music after the cartridge bank and the pickup gain, plus the surface noise and bed signal (`nL`, `nR`, already scaled by the Noise and crackle taps), both × `2 · pdGain`. The soft limit uses absolute values; `e ≥ 0` apart from the random walk.
- **Noise normalisation** is computed numerically from 2 s of impulse response; a closed form is close but not bit-equal.
- **RIAA**: reproduce the search (grid, golden section, clamp) or hard-code the `zc` values above for 44.1 / 48 / 88.2 / 96 kHz.
- **Slot design** switches method at exactly `F > 0.1 fs`; the matched design uses `min(F, 0.47 fs)` for the poles and `min(F, 0.28 fs)` for the match frequency.
- **The click generator** arms on its first expiry (no click at time 0), draws the amplitude and the shape from the same random number, and keeps its countdown while paused.
- **Stop line** output is an integer 8-sample tap while idle; the sinc row 0 is an exact delta, so a return to idle is bit-exact.
- **Power crossfade is linear** (TAPE's is smoothstep).
- **Monitor taps** mute music through `gPre` (20 ms); the noise tap through `gNoise`; the crackle tap through `gCrackle`, which gates both the stylus clicks and the bed.
- **Not unity at the defaults**: model 0 has +0.4 dB pickup gain and gentle bank shapes; the measured 1 kHz gain at the defaults is +0.68 dB.
- **Denormals**: enable flush-to-zero around the processing.
- **In Calcinator** the module is the last one in the chain and sits inside an Amount crossfade ([amount.md](../dsp/amount.md)); see [calcinator.md](../plugins/calcinator.md).

## Tests

[AuxioxModules/tests/vinyl_test.cpp](../../AuxioxModules/tests/vinyl_test.cpp). Build and run from the SDK root (as run for this page; binaries go under an ignored `build/` folder):

```
c++ -std=c++17 -O2 -Iframework plugins/AuxioxModules/tests/vinyl_test.cpp -o plugins/Calcinator/build/vinyl_test && plugins/Calcinator/build/vinyl_test
```

Result on 2026-11-30 (Apple Mac, -O2): **PASS, 65 passed, 0 failed**. Main checks and measured values:

| Group | Check | Measured |
|---|---|---|
| Binding | 21 fields; ids unique with `vn_` prefix, power `vinyl_on` last; names ≤ 12 characters and no clash with other modules; choice labels ≤ 8; defaults = `VinylSettings`; `settings()` maps each field; value text | `Off`, `+3.0 dB`, `995 ms`, `12.0 s`, `2.0 Hz`, `+12 %` |
| Latency, bypass, power | latency constant under settings and power | 458 / 497 / 977 samples (10.39 / 10.35 / 10.18 ms) at 44.1 / 48 / 96 kHz |
| | off = input delayed by latency, bit-exact, random blocks 1..512, three rates | pass |
| | power on / off click-free (12 toggles) | max second difference 9.73e-4 vs 8.96e-4 steady |
| | switch-on starts clean; `reset()` with Stop on = held, silent | peak 0.0 |
| Levels | pink-noise level change on switching on at the defaults | L +0.53, R +0.57 dB |
| | defaults, 1 kHz gain | +0.68 dB |
| | noise floor at the defaults (hiss band, rumble band) | -56.5 dBFS RMS (-62.0, -60.1) |
| | Noise knob 25 / 50 / 100 | -80.5 / -56.5 / -8.5 dBFS (-24 / 0 / +48 dB re 50) |
| | noise level vs sample rate | -56.69 / -56.70 / -56.64 dBFS at 44.1 / 48 / 96 kHz |
| | DC input blocked; all 12 models sane | residual mean 7.6e-16; worst level change 1.16 dB, noise -56.8..-49.1 dBFS |
| Response (artefacts off, wow Off, drive 0) | flat apart from the modelled banks (RIAA pair cancels) | worst 0.004 / 0.125 / 0.023 dB vs the digital banks, 0.555 / 0.332 / 0.086 dB vs their analog prototypes (44.1 / 48 / 96 kHz) |
| | RIAA de-emphasis vs analog curve | 0.254 / 0.167 / 0.008 dB |
| | 18 kHz resonance slot vs analog at 44.1 kHz (1-15 kHz) | 0.294 dB |
| Harmonics (1 kHz) | L: H2 / H3 at the model levels at -12 / -24 / -36 dBFS | H2 -31.17 (model -31.34); H3 -48.26 / -47.26 / -46.92 (model -46.98; H3 at -12 dBFS includes the level-dependent phase distortion) |
| | R | H2 -27.87 / -27.86 / -27.86 (model -28.03); H3 -40.91 / -40.46 / -40.30 (model -40.47) |
| | Drive adds clip harmonics only with the clipper on | model 0: compression 0.00 dB; DJ deck: 9.5 dB compression, H3 +35.5 dB |
| | Tonearm 100 | 12 kHz +3.34 → +1.84 dB; H2 -31.2 → -22.2 dB |
| Wow | FM sidebands at ±0.555 Hz, peak deviation `2π · rate · depth · f0` | 44.1 kHz, 3150 Hz tone: 0.4401 Hz (expected 0.4394); 48 kHz, 3000 Hz: 0.4193 (0.4185); Wow Depth Off residual 0.00006 Hz |
| Crackle | 60 s at Density 50 | 0.62 stylus clicks/s (+ 5.15/s bed) |
| | click levels at Crackle 50; Crackle 100 / Density 100; off | loudest -11.8 dBFS, median -38.1 dBFS; loudest 0.2 dBFS, 1.35 clicks/s; none |
| Stop / start | exponential pitch fall | worst error 0.18 % (0.1..2 s) |
| | silence after about 5 × Spin-Down | -43.6 dB at 5 τ, exactly silent from 9.21 τ |
| | Start: spin-up, then bit-exact rejoin | pitch at +0.2 s 995.4 Hz (of 1 kHz); max diff after 1 s 0.0 |
| | crossfades smooth; 30 s Spin-Down with jump-ahead | max second difference 9.28e-3 vs 9.27e-3; 1.04e-3 vs 1.85e-2 |
| Sweeps and switches | sweeps zipper-free (9 parameters); 15 model switches; Monitor / Link / Input changes | worst curvature ratio 1.15; 1.02e-3 vs 1.10e-3; 6.19e-4 vs 8.97e-4 |
| Monitor, Link | Music / Noise / Crackle taps; Full = sum; Link | residue -600 dBFS; music leak 0.0; Link: Input +6 dB → +0.00 dB linked, +6.00 dB unlinked |
| Robustness | extremes with full-scale noise; random settings every block with random blocks 1..512, 20 s; three rates | finite; peaks up to 36.0 dBFS in the random test |
| CPU (ns per stereo frame) | defaults; worst case; off | 55.7 (48 kHz), 54.7 (44.1 kHz); 73.8; 0.6 |

Not covered by the test: determinism across instances and block-size independence (measured separately for this page, see above), the interpolator's ±0.01 dB claim, and the header's "3-5 % IMD on 8 kHz under -6 dBFS bass".

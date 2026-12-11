# TAPE

Source: [AuxioxModules/dsp/tape.h](../../AuxioxModules/dsp/tape.h) · binding: [params/tape_params.h](../../AuxioxModules/params/tape_params.h) · used by: Calcinator ([plugin spec](../plugins/calcinator.md))

Class `auxiox::TapeMachine`, settings struct `auxiox::TapeSettings`, internals in namespace `auxiox::tape_detail`. How a binding turns parameters into a settings struct is described in [module-bindings.md](../dsp/module-bindings.md). The binding's `format()` default (`modelWords = false`, plain numbers) exists for the retired plugin Patina, which is no longer in this repository; Calcinator passes `true`.

## What it does

A two-track 1/4-inch tape machine: record electronics, tape, repro head and playback electronics, plus the machine's tape echo. Speed (7.5 / 15 ips), Bias (Nominal / Over) and Monitor (Input / Repro) select one of five fixed models. Each model is a table of about 100 constants: EQ, two asymmetric harmonic stages, three band-split soft clippers, an output clipper, wow, AM, hiss, hum and modulation noise. Flux moves the record/playback gains and the band-clipper thresholds and gains along per-model curves, so it changes the drive into the nonlinear stages at roughly constant output level. Everything runs in double precision, stereo, with a constant latency of `D0 = round(128 fs / 96000)` samples.

## Signal flow

```mermaid
flowchart LR
    x(["x in"]) --> dry["dry-align ring, D0 samples"]
    x --> gin["× gIn"]
    gin --> sumIn(("+"))
    e["echo e"] -->|"× kIn (FeedBack)"| sumIn
    sumIn --> humPre["+ hum pre"]
    humPre --> preThd["PRE-THD, p = 2"]
    preThd --> bell["pre-in bell"]
    bell --> am["AM × (1 + a sin)"]
    am --> wow["wow delay, linear interp"]
    wow --> hp3["subsonic HP3 × mid gain"]
    hp3 --> hf["HF band clipper"]
    hf --> b1["band clipper 1"]
    b1 --> b2["band clipper 2"]
    b2 --> ph["phase all-pass, Repro only"]
    ph --> eq["head EQ, post EQ 1-4"]
    eq --> hiss["+ hiss + hum post"]
    hiss --> postThd["POST-THD, p = 1"]
    postThd --> oc["output clipper + modulation noise"]
    oc --> of["output HP shelf, output LP"]
    of --> emph["CCIR emphasis, NAB = flat"]
    emph --> dcb["DC blocker 3 Hz"]
    dcb --> y["y"]
    y --> lp3["echo LP3 × gFb × power fade"]
    lp3 --> ring["echo ring"]
    ring --> e
    y --> sumOut(("+"))
    e -->|"× kOut (Slap)"| sumOut
    sumOut --> gout["× gOut"]
    gout --> xf["power crossfade"]
    dry --> xf
    xf --> out(["out"])
```

Processing order inside one sub-block of `n ≤ 32` samples ([tape.h:948](../../AuxioxModules/dsp/tape.h#L948)); every step runs over the whole sub-block, both channels, before the next one:

1. **Per-sample shared values** ([tape.h:955](../../AuxioxModules/dsp/tape.h#L955)): step the 8 gain smoothers; wow delay `d = D0 + depth · sin` (one LFO for both channels); AM sine; mains triangle. Then renormalise the two sine oscillators.
2. **Dry-align ring** ([tape.h:972](../../AuxioxModules/dsp/tape.h#L972)): read the input from `D0` samples ago, write the new input.
3. **Echo read and record input** ([tape.h:986](../../AuxioxModules/dsp/tape.h#L986)): step the echo smoothers and the Delay Type ramp, read the echo line, `v = gIn · x + kIn · e`.
4. **Record path / tape / playback path** (the engine, [tape.h:695](../../AuxioxModules/dsp/tape.h#L695)), in this order: hum pre, PRE-THD, pre-in bell, AM, wow delay, subsonic HP3 × mid gain, HF band clipper, band clipper 1, band clipper 2, phase all-pass, head EQ, post EQ 1-4, hiss + hum post, POST-THD, output clipper + modulation noise, output HP shelf section(s), output LP, CCIR emphasis, DC blocker. During a model change a second engine (the previous model) runs on the same input and the two are crossfaded ([tape.h:1010](../../AuxioxModules/dsp/tape.h#L1010)).
5. **Power ramp** ([tape.h:1028](../../AuxioxModules/dsp/tape.h#L1028)): 30 ms linear ramp, per sample.
6. **Echo write** ([tape.h:1040](../../AuxioxModules/dsp/tape.h#L1040)): write the previous sample's send, compute the new send `LP3(y) · gFb · fade`.
7. **Output and link IO** ([tape.h:1065](../../AuxioxModules/dsp/tape.h#L1065)): `o = (y + kOut · e) · gOut`, crossfaded against the dry ring with the power weight. Link I/O is not a stage: it is folded into `gOut` (see [Gains](#gains-flux-and-link-io)).

## Settings and parameters

### `TapeSettings` ([tape.h:74](../../AuxioxModules/dsp/tape.h#L74))

`applySettings()` clamps every value before use ([tape.h:1082](../../AuxioxModules/dsp/tape.h#L1082)); integer switches are normalised to 0/1 (any non-zero value is 1).

| Field | Type | Range (clamped) | Default | Unit | Meaning |
|---|---|---|---|---|---|
| `recordDb` | float | -18..18 | 0 | dB | Record Level: added to the input gain |
| `playbackDb` | float | -18..18 | 0 | dB | Playback Level: added to the output gain |
| `linkIO` | bool | | true | | Link I/O: output gain uses `clamp(playback - record, -18, 18)` |
| `speed` | int | 0, 1 | 1 | | 0 = 7.5 ips, 1 = 15 ips |
| `bias` | int | 0, 1 | 1 | | 0 = Nominal, 1 = Over |
| `monitor` | int | 0, 1 | 1 | | 0 = Input (electronics only), 1 = Repro (tape) |
| `flux` | float | 0..100 | 25 | knob (state = 10 × knob) | record level into tape; display in nWb/m |
| `wowFlutter` | float | 0..100 | 50 | knob | 50 = the model's wow; above 50 deeper and faster |
| `noiseDb` | float | -41..0 | 0 | dB | hiss, modulation noise and hum level; `≤ -40` = Off (exactly 0) |
| `delayMs` | float | 1..500 | 133 | ms | echo delay time |
| `delayLevel` | float | 0..100 | 0 | % | echo send `gFb = level / 100`; 0 = no echo |
| `delayType` | int | 0, 1 | 0 | | 0 = FeedBack (echo into the record input), 1 = Slap (echo at the output) |
| `lowPassHz` | float | 200..16000 | 3500 | Hz | echo-path low-pass corner |
| `emphasis` | int | 0, 1 | 1 | | 0 = CCIR (three emphasis biquads), 1 = NAB (flat) |
| `analog` | bool | | true | | false: both THD stages off |
| `stereoDev` | float | 0..0.1 | 0.01 | ratio | L/R component spread (L × (1 - dev), R × (1 + dev)) |
| `mains` | int | 0, 1 | 0 | | hum frequency: 0 = 60 Hz, 1 = 50 Hz |
| `enabled` | bool | | false | | module power |

### Binding ([tape_params.h:49](../../AuxioxModules/params/tape_params.h#L49))

The SDK maps a host value `n ∈ [0, 1]` to a plain value with `mpc::Param::toPlain()` (the SDK's `framework/mpc_plugin.h`, outside this repository): linear float `plain = min + (max - min) · n`; choice `index = lround(n · (count - 1))`; bool `n ≥ 0.5`. `settings()` reads ints with `lround(plain)` and bools with `plain ≥ 0.5` ([module_params.h:59](../../AuxioxModules/params/module_params.h#L59)). No tape parameter is logarithmic or skewed.

| Field | Id | Display name | Kind | Range / choices | Default | `TapeSettings` member | Value text (`format`) |
|---|---|---|---|---|---|---|---|
| `kRecord` | `tp_record` | Record Lvl | float, linear | -18..18 | 0 | `recordDb` | `+3.0 dB` |
| `kPlayback` | `tp_playback` | Playback Lvl | float, linear | -18..18 | 0 | `playbackDb` | `+3.0 dB` |
| `kLink` | `tp_link` | Tape Link IO | bool | Off / On | On | `linkIO` | On / Off |
| `kSpeed` | `tp_speed` | Tape IPS | choice | `7.5 ips`, `15 ips` | 1 (15 ips) | `speed` | choice text |
| `kBias` | `tp_bias` | Tape Bias | choice | `Nominal`, `Over` | 1 (Over) | `bias` | choice text |
| `kMonitor` | `tp_monitor` | Tape Monitor | choice | `Input`, `Repro` | 1 (Repro) | `monitor` | choice text |
| `kFlux` | `tp_flux` | Tape Flux | float, linear | 0..100 | 25 | `flux` | `fluxNwbm(plain)` as `185 nWb/m` |
| `kWow` | `tp_wow` | Tape Wow | float, linear | 0..100 | 50 | `wowFlutter` | `50 %`; `NOMINAL` at 50 when `modelWords` (Calcinator passes true) |
| `kNoise` | `tp_noise` | Tape Noise | float, linear | -41..0 | 0 | `noiseDb` | `Off` at ≤ -40, else `-12.0 dB` |
| `kDelayTime` | `tp_dly_time` | TapeDly Time | float, linear | 1..500 | 133 | `delayMs` | `133 ms` |
| `kDelayLevel` | `tp_dly_level` | TapeDly Lvl | float, linear | 0..100 | 0 | `delayLevel` | `Off` at 0, else `40.0 %` |
| `kDelayType` | `tp_dly_type` | TapeDly Type | choice | `Repeat`, `Single` | 0 (Repeat) | `delayType` (Repeat = FeedBack, Single = Slap) | choice text |
| `kLowPass` | `tp_dly_lp` | TapeDly LP | float, linear | 200..16000 | 3500 | `lowPassHz` | `3.50 kHz` |
| `kEmphasis` | `tp_emphasis` | Tape EQ | choice | `CCIR`, `NAB` | 1 (NAB) | `emphasis` | choice text |
| `kAnalog` | `tp_analog` | Tape THD | bool | Off / On | On | `analog` | On / Off |
| `kSpread` | `tp_spread` | Tape Spread | float, linear | 0..0.1 | 0.01 | `stereoDev` | `plain × 100` as `1.0 %` |
| `kMains` | `tp_mains` | Tape Mains | choice | `60 Hz`, `50 Hz` | 0 (60 Hz) | `mains` | choice text |
| `kOn` | `tape_on` | Tape On | bool | Off / On | Off | `enabled` | On / Off |

Not bound anywhere: a meter selector and VU calibration (metering only, see [tape_params.h:29](../../AuxioxModules/params/tape_params.h#L29)).

**What Calcinator binds.** Calcinator declares every field except the four echo fields `kDelayTime`, `kDelayLevel`, `kDelayType`, `kLowPass` (`kTapeEcho`, [Calcinator.cpp:87](../../Calcinator/src/Calcinator.cpp#L87)), and overrides the `tape_on` default to On. The unbound fields keep the `TapeSettings` defaults, so in Calcinator `delayLevel = 0` and the echo never starts (no echo line is read or written, see [Echo](#echo)). The echo is still documented below because it is part of the module. Plugin-level wiring (parameter order, Amount crossfade, the Tape VU display) is in [calcinator.md](../plugins/calcinator.md).

## Algorithm, stage by stage

### Conventions

- **Precision.** All arithmetic, coefficients and filter states are `double`. The audio I/O is `float`, and the three delay lines (wow ring, dry ring, echo ring) store `float` ([tape.h:610](../../AuxioxModules/dsp/tape.h#L610), [tape.h:1257](../../AuxioxModules/dsp/tape.h#L1257), [tape.h:1275](../../AuxioxModules/dsp/tape.h#L1275)), so the signal is rounded to float when it is written into them.
- **dB to gain.** `gainDb(db) = db ≤ -140 ? 0 : 10^(db/20)` ([tape.h:111](../../AuxioxModules/dsp/tape.h#L111)). The model tables use -200 (`kNo`) for "off".
- **Fade shape.** `smooth(p) = p² (3 - 2p)` (smoothstep), used for the power, model and Slap-output fades ([tape.h:115](../../AuxioxModules/dsp/tape.h#L115)).
- **Pre-warp.** `warp(f) = tan(π · clamp(f, 1, 0.49 fs) / fs)` ([tape.h:329](../../AuxioxModules/dsp/tape.h#L329)). Every IIR design below uses it, so every frequency is clamped to `[1 Hz, 0.49 fs]`.
- **Biquad** `Bq` is run in **transposed direct form II** with `a0 = 1` ([tape.h:333](../../AuxioxModules/dsp/tape.h#L333)):
  `y = b0 x + z1;  z1 = b1 x - a1 y + z2;  z2 = b2 x - a2 y`.
- **Analog-prototype biquad** `protoLin(f, Q, gL, gB, gH)` ([tape.h:343](../../AuxioxModules/dsp/tape.h#L343)) for `H(s) = (gH s²/ω² + gB s/(ωQ) + gL) / (s²/ω² + s/(ωQ) + 1)`, bilinear, pre-warped at f. With `K = warp(f)`, `KQ = K/Q`, `ia0 = 1/(1 + KQ + K²)`:
  `b0 = (gH + gB KQ + gL K²) ia0`, `b1 = 2 (gL K² - gH) ia0`, `b2 = (gH - gB KQ + gL K²) ia0`, `a1 = 2 (K² - 1) ia0`, `a2 = (1 - KQ + K²) ia0`.
  `proto()` ([tape.h:355](../../AuxioxModules/dsp/tape.h#L355)) takes a table row `{f, Q, G0, G1, G2}` in dB (`gL = gainDb(G0)`, `gB = gainDb(G1)`, `gH = gainDb(G2)`); a row whose three gains are all 0 dB is the identity and the stage is skipped. Pure HP2 = `protoLin(f, Q, 0, 0, 1)`, pure LP2 = `protoLin(f, Q, 1, 0, 0)`, BP2 with unity peak = `protoLin(f, Q, 0, 1, 0)`.
- **First-order all-pass** `A1(z) = (c + z⁻¹)/(1 + c z⁻¹)`, `c = (K - 1)/(K + 1)`, `K = warp(f)` ([tape.h:377](../../AuxioxModules/dsp/tape.h#L377)), run as a lattice with one state `s`: `v = x - c s; out = s + c v; s = v`.
- **Second-order all-pass** `A2(z) = (a2 + a1 z⁻¹ + z⁻²)/(1 + a1 z⁻¹ + a2 z⁻²)` with `a1 = 2 (K² - 1) ia0`, `a2 = (1 - K/Q + K²) ia0` ([tape.h:378](../../AuxioxModules/dsp/tape.h#L378)), run in TDF-II: `y = a2 x + z1; z1 = a1 (x - y) + z2; z2 = x - a2 y` ([tape.h:384](../../AuxioxModules/dsp/tape.h#L384)).
- **3rd-order split** at (f, Q): `LP3 = ½ (A1 + A2)`, `HP3 = ½ (A2 - A1)`, both all-passes at f (A2 with Q). Q = 1 gives an exact power-complementary Butterworth split.
- **First-order shelf** `shelf(f, gDC, gNy)` ([tape.h:393](../../AuxioxModules/dsp/tape.h#L393)): `H = kS + kD · A1(f)` with `kS = ½ (gDC + gNy)`, `kD = ½ (gDC - gNy)`. Low shelf `LS(f, g) = shelf(f, g, 1)`, high shelf `HS(f, g) = shelf(f, 1, g)`, first-order low-pass `LP1(f) = shelf(f, 1, 0)`, first-order high-pass `HP1(f) = shelf(f, 0, 1)`.
- **Peaking EQ** (pre-in bell only, [tape.h:362](../../AuxioxModules/dsp/tape.h#L362)): RBJ form, `A = 10^(dB/40)`, `K = warp(f)`, `ia0 = 1/(1 + K/(A Q) + K²)`, `b0 = (1 + A K/Q + K²) ia0`, `b1 = a1 = 2 (K² - 1) ia0`, `b2 = (1 - A K/Q + K²) ia0`, `a2 = (1 - K/(A Q) + K²) ia0`.
- **Sine oscillator** `Rot` ([tape.h:478](../../AuxioxModules/dsp/tape.h#L478)): complex rotator, `c = cos(2πf/fs)`, `s = sin(2πf/fs)`; per sample `re' = re c - im s; im' = re s + im c`, output `im'`. Start state `(re, im) = (1, 0)`, so the first output is `sin(ω)`. Renormalised once per sub-block: `k = 1.5 - 0.5 (re² + im²)`, `re *= k, im *= k`. A frequency change replaces `c, s` and keeps the phase.
- **Denormals.** No explicit protection; the module relies on flush-to-zero, which the SDK framework enables around `process()` (`mpc::ScopedDenormalsOff`). The tests do the same.

### Model selection ([tape.h:260](../../AuxioxModules/dsp/tape.h#L260))

```
model     = monitor == 0 ? 4 : (speed == 1 ? (bias == 0 ? 0 : 1) : (bias == 0 ? 2 : 3))
fluxModel = monitor == 0 ? 3 : 2 · speed + bias
fluxState = monitor == 0 ? 250 : 10 · clamp(flux, 0, 100)
```

Note the two index orders differ: `model` 0 = 15 ips / Nominal, while `fluxModel` 0 = 7.5 ips / Nominal.

The model table `kModels[5]` ([tape.h:151](../../AuxioxModules/dsp/tape.h#L151)), as compiled (generated from the code; "flat" = all three gains 0 dB, stage skipped; "off" = -200 dB = exactly 0). The same table is used at every sample rate.

| Field | 0: 15/Nom | 1: 15/Over | 2: 7.5/Nom | 3: 7.5/Over | 4: Input |
|---|---|---|---|---|---|
| tape (Repro) | yes | yes | yes | yes | no |
| PRE-THD weighting gain dB | -18.1 | -18.1 | -10.5 | -10.5 | 0 |
| PRE-THD sub shelf f / g dB | 288.4 / 0 | 288.4 / 0 | 288.4 / 0 | 288.4 / 0 | 288.4 / 0 |
| PRE-THD low shelf f / g dB | 180 / 6 | 180 / 0 | 180 / 0 | 180 / 0 | 180 / 0 |
| PRE-THD HF shelf f / g dB | 3592.5 / 12 | 3592.5 / 12 | 3592.5 / -24 | 3592.5 / -24 | 3592.5 / 0 |
| PRE-THD E / K dB / N dB / p | -0.5 / -15 / -15.2 / 2 | -0.5 / -15 / -15.2 / 2 | -0.5 / -15 / -18 / 2 | -0.5 / -15 / -18 / 2 | -0.5 / -15 / off / 2 |
| Pre-in bell f / dB / Q | 20000 / 0 / 4.5 | 20000 / 0 / 4.5 | 20000 / 0 / 4.5 | 20000 / 0 / 4.5 | 18794 / 7 / 3.4 |
| Head EQ f / Q / G0 / G1 / G2 | 55 / 0.99 / 3 / 3 / 0 | 55 / 0.99 / 3 / 3 / 0 | 32 / 0.8 / 3.8 / 3.8 / 0 | 32 / 0.8 / 4.3 / 4.3 / 0 | flat |
| Subsonic HP3 f / Q | 27 / 0.9 | 40 / 0.9 | 30 / 0.9 | 31 / 0.9 | 10 / 0.57 |
| Mid gain dB | -0.5 | -0.5 | -0.7 | -0.7 | 0 |
| Wow rate Hz / gain dB / gain-1 dB | 2 / -10 / -19.9 | 2 / -10 / -19.9 | 2 / -10 / -19.9 | 2 / -10 / -19.9 | 2 / -60 / -19.9 |
| AM rate Hz / depth dB | 8250 / -80 | 8250 / -80 | 8250 / -80 | 8250 / -80 | 8250 / off |
| HF clipper f / Q / thr dB / n / a / gain dB | 20000 / 0.7 / -26 / 6 / 0 / 0 | 20000 / 0.7 / -26 / 6 / 0 / 0 | 9072 / 0.7 / -26 / 2 / 0 / 1 | 9062 / 0.7 / -26 / 2 / 0 / 1 | 20000 / 0.7 / 100 / 0 / 0 / 0 |
| Band clipper 1 type / f / n / a | High / 260 / 2 / 0 | High / 250 / 3 / 0 | High / 366 / 2 / 0 | High / 386 / 3 / 0 | High / 260 / 0 / 0 |
| Band clipper 2 type / f / n / a | Low / 120 / 4 / 1 | Low / 120 / 4 / 1 | Low / 120 / 2 / 1 | Low / 120 / 6 / 1 | Low / 120 / 0 / 0 |
| Post EQ 1 f / Q / G0 / G1 / G2 | 100 / 0.9 / 0 / -0.6 / 0 | 100 / 0.9 / 0 / -0.6 / 0 | 50 / 0.99 / 0 / -2.3 / 0 | 50 / 0.99 / 0 / -2 / 0 | flat |
| Post EQ 2 f / Q / G0 / G1 / G2 | 4500 / 0.6 / 0 / 1.5 / 0 | 4500 / 0.6 / 0 / 1 / 0 | 4500 / 0.61 / 0 / 0.7 / 0 | 4500 / 0.61 / 0 / 1 / 0 | flat |
| Post EQ 3 f / Q / G0 / G1 / G2 | 16522 / 1.369 / 0 / 1.6 / 0.5 | 16402 / 1.369 / 0 / 1.6 / 0.5 | flat | flat | flat |
| Post EQ 4 f / Q / G0 / G1 / G2 | flat | flat | 70 / 0.4 / 0.3 / 0.3 / 0.5 | flat | flat |
| Hiss level dB | -59.5 | -61 | -72.1 | -72.1 | -76.9 |
| Hiss shape 1 f / Q / G0 / G1 / G2 | 460 / 0.29 / 12 / 0 / 0 | 460 / 0.29 / 12 / 0 / 0 | 460 / 0.29 / 12 / 12 / 2 | 460 / 0.29 / 12 / 12 / 2 | flat |
| Hiss shape 2 f / Q / G0 / G1 / G2 | flat | 8086 / 0.2 / 0 / 1.1 / -60 | 1909 / 0.2 / 0 / 0 / -3 | 1909 / 0.2 / 0 / 0 / -3 | flat |
| Hum pre level dB / LP f, Q / HP f, Q / 2nd dB / 4th dB | -66 / 45, 0.5 / 5, 2 / -70 / -70 | -66 / 45, 0.5 / 5, 2 / -70 / -70 | -60 / 72, 0.5 / 5, 2 / -70 / -70 | -60 / 72, 0.5 / 5, 2 / -70 / -70 | -76.9 / 1064, 0.709 / 8, 2 / -9.8 / -54.3 |
| Hum post (same columns) | -102.7 / 2000, 0.871 / 5, 1.919 / -70 / 20.9 | same | same | same | off |
| POST-THD weighting gain dB | -18.1 | -18.1 | -9.8 | -9.8 | 0 |
| POST-THD sub shelf f / g dB | 128.5 / 0 | 128.5 / 0 | 128.5 / 0 | 128.5 / 0 | 128.5 / 0 |
| POST-THD low shelf f / g dB | 180 / 12 | 180 / 0 | 90 / -6 | 90 / -12 | 180 / 0 |
| POST-THD HF shelf f / g dB | 15455.6 / 0 | 2959.4 / 24 | 3000 / -3 | 3000 / 12 | 15455.6 / 0 |
| POST-THD E / K dB / N dB / p | 0.5 / -9 / -24 / 1 | 0.5 / -9 / -24 / 1 | 0.5 / -9 / -18 / 1 | 0.5 / -9 / -18 / 1 | 0.5 / -9 / off / 1 |
| Output clipper thr dB / n | -9.5 / 2 | -10 / 4 | -11 / 2 | -11.5 / 3 | 3 / 2 |
| Modulation noise A dB / B dB | -23 / 0 | -23 / 0 | -23 / 0 | -23 / 0 | off / off |
| Output HP shelf f / LF dB / order | 27 / -12 / 2 | 27 / -12 / 2 | 27 / -6 / 1 | 20 / -6.1 / 1 | 24 / -4.5 / 1 |
| Output LP f | 20500 | 20500 | 12000 | 10750 | 20500 |
| Trim dB | 0.4 | 0.5 | -0.1 | 0.2 | 0 |

Unused table fields: the band clippers' Q (9.85, 1.2), threshold and gain columns (threshold and gain come from the Flux curves; the split is first order, so Q is ignored for types High and Low, [tape.h:683](../../AuxioxModules/dsp/tape.h#L683)). A sub shelf with 0 dB and a bell with 0 dB are skipped. In model 4 the AM, phase all-pass, band clippers, THD stages, modulation noise and post hum are off.

### Gains, Flux and Link IO

[tape.h:1128](../../AuxioxModules/dsp/tape.h#L1128). `fluxCurve(row, s)` is piecewise-linear interpolation over the breakpoints `X = {0, 250, 350, 430, 500, 650, 800, 950, 1000}` with `s` clamped to 0..1000 ([tape.h:299](../../AuxioxModules/dsp/tape.h#L299)).

```
rec   = clamp(recordDb, -18, 18);  pb = clamp(playbackDb, -18, 18)
inDb  = fluxCurve(in[fm], st) + rec
pbEff = linkIO ? clamp(pb - rec, -18, 18) : pb
outDb = trim[model] + fluxCurve(out[fm], st) + pbEff
gIn  = 10^(inDb/20);   gOut = 10^(outDb/20)
iT1  = 1 / gainDb(fluxCurve(band1Thr[fm], st));   iT2 = 1 / gainDb(fluxCurve(band2Thr[fm], st))
gB1  = gainDb(fluxCurve(band1Gain[fm], st));      gB2 = gainDb(fluxCurve(band2Gain[fm], st))
```

At the defaults (model 1, flux model 3, state 250): `inDb = -5`, `outDb = 0.5 + 5 = +5.5` (measured read-outs `inputGainDb() = -5.000`, `outputGainDb() = 5.500`). In Input mode `st = 250` and `fm = 3` whatever Flux is, so the gains are -5 / +5 dB.

**Link IO** is applied as its effective value (a change Δ of Record Level would apply -Δ to Playback Level): the DSP cannot move another parameter, so with Link on the output uses `Playback - Record`, held to -18..18 dB. Record Level then drives the tape at constant output, and Playback Level stays an independent trim.

Flux curves `kFlux[fm][row][9]` ([tape.h:272](../../AuxioxModules/dsp/tape.h#L272)), dB:

| fm 0: 7.5 / Nominal | 0 | 250 | 350 | 430 | 500 | 650 | 800 | 950 | 1000 |
|---|---|---|---|---|---|---|---|---|---|
| in gain | -9.5 | -7.5 | -4.5 | -2.5 | -1 | 2 | 4 | 6 | 8 |
| out gain | 9.5 | 7.5 | 4.5 | 2.5 | 1.5 | -1.5 | -3.5 | -5.5 | -7.5 |
| band 2 threshold | -15 | -16 | -17 | -17.5 | -18 | -19 | -19 | -19 | -19 |
| band 1 threshold | -14 | -15 | -16 | -16.5 | -17 | -18 | -19 | -19 | -19 |
| band 2 gain | 0 | 1.5 | 2.5 | 3 | 3.5 | 4 | 4 | 4 | 4 |
| band 1 gain | 0 | 0.7 | 1.3 | 1.7 | 2 | 2.5 | 3 | 3 | 3 |

| fm 1: 7.5 / Over | 0 | 250 | 350 | 430 | 500 | 650 | 800 | 950 | 1000 |
|---|---|---|---|---|---|---|---|---|---|
| in gain | -9.5 | -7.5 | -4.5 | -2.5 | -1.5 | 2.5 | 4.5 | 6.5 | 8.5 |
| out gain | 9.5 | 7.5 | 4.5 | 2.5 | 1.5 | -1.5 | -3.5 | -5.5 | -7.5 |
| band 2 threshold | -13 | -15 | -18 | -19 | -20 | -21 | -22 | -22 | -22 |
| band 1 threshold | -11 | -15 | -15 | -15 | -15 | -16 | -17 | -18 | -18 |
| band 2 gain | 0 | 0 | 1 | 1.5 | 2 | 2.2 | 2.5 | 2.5 | 2.5 |
| band 1 gain | 0 | 0.7 | 0.75 | 1.25 | 1.5 | 1.75 | 2 | 2 | 2 |

| fm 2: 15 / Nominal | 0 | 250 | 350 | 430 | 500 | 650 | 800 | 950 | 1000 |
|---|---|---|---|---|---|---|---|---|---|
| in gain | -7 | -5 | -2 | 0 | 1 | 4 | 6 | 8 | 10 |
| out gain | 7 | 5 | 2 | 0 | -1 | -4 | -6 | -8 | -10 |
| band 2 threshold | -14 | -15 | -15.5 | -16 | -16 | -17 | -17 | -18 | -18 |
| band 1 threshold | -12 | -13 | -14 | -15 | -16 | -16 | -17 | -17 | -18 |
| band 2 gain | 0 | 0 | 1.5 | 2.5 | 3 | 3 | 3.5 | 4 | 4 |
| band 1 gain | 0 | 0.5 | 1.5 | 2 | 2.5 | 2.5 | 3 | 3 | 3.5 |

| fm 3: 15 / Over (and Input) | 0 | 250 | 350 | 430 | 500 | 650 | 800 | 950 | 1000 |
|---|---|---|---|---|---|---|---|---|---|
| in gain | -7 | -5 | -2 | 0 | 1 | 4 | 6 | 8 | 10 |
| out gain | 7 | 5 | 2 | 0 | -1 | -4 | -6 | -8 | -10 |
| band 2 threshold | -13 | -14.3 | -15 | -15 | -16.3 | -17 | -17 | -17 | -17 |
| band 1 threshold | -11 | -14 | -14 | -14 | -14 | -15 | -15 | -15 | -15 |
| band 2 gain | 0 | 0 | 1 | 1.5 | 2 | 2.5 | 2.5 | 3 | 3 |
| band 1 gain | 0 | 0 | 0.5 | 0.75 | 1.2 | 1.5 | 1.5 | 2 | 2 |

Display: `fluxNwbm(flux) = interp(X, {150, 185, 250, 320, 370, 520, 640, 800, 1020}, 10 · flux)` ([tape.h:307](../../AuxioxModules/dsp/tape.h#L307)); the default 25 shows 185 nWb/m. The `fluxNwbm()` member read-out returns 185 in Input mode.

### Wow & flutter law ([tape.h:320](../../AuxioxModules/dsp/tape.h#L320), [tape.h:1142](../../AuxioxModules/dsp/tape.h#L1142))

```
d = clamp(wowFlutter, 0, 100)
d ≤ 50:  W = d/50,  S2 = 1,  rateMul = 1
d > 50:  r = d/50 - 1;  W = 1 + r^0.1 (10^(30/20) - 1);  S2 = 1 + r^0.1 (10^(19.9/20) - 1);  rateMul = 1 + 9 r
depth (samples, peak) = W · gainDb(wowDb) · (fs/96000) · gainDb(wow1Db) · S2
rate (Hz)             = wowRate · rateMul          (wowRate = 2 Hz in every model)
```

Measured read-outs: at the defaults (d = 50, model 1) the depth is 0.014695 samples at 2 Hz at 44.1 kHz (0.015994 at 48 kHz); at d = 100 it is 4.5938 samples at 20 Hz at 44.1 kHz (5.0000 at 48 kHz), i.e. a constant time depth of `10/96000` s. The depth is one of the slewed gains (below). The rate is applied by `wowRot_.set()` without smoothing, phase-continuous.

### Noise levels ([tape.h:536](../../AuxioxModules/dsp/tape.h#L536), [tape.h:1090](../../AuxioxModules/dsp/tape.h#L1090))

```
nr    = noiseDb ≤ -40 ? 0 : 10^(clamp(noiseDb, -41, 0)/20)
ns    = nr · sqrt(fs / 96000)
hissG = ns · gainDb(hissDb);  modAG = ns · gainDb(modADb);  modBG = ns · gainDb(modBDb)
humPreG = nr · gainDb(humPre.levelDb);  humPostG = nr · gainDb(humPost.levelDb)     (no fs factor on hum)
```

These gains are **not smoothed**: they jump when Noise moves (both engine coefficient sets are updated in place).

### Echo

[tape.h:1147](../../AuxioxModules/dsp/tape.h#L1147). Targets:

```
gFb  = clamp(delayLevel, 0, 100) / 100                             (a slewed gain)
ds   = clamp(clamp(delayMs, 1, 500) · 0.001 · fs, 2, eMax);  D = 2 · floor(ds / 2)   (even samples)
flp  = min(clamp(lowPassHz, 200, 16000), 0.45 fs)
echo LP3 coefficients: c1 = ap1Coef(flp), (a1, a2) = ap2Coef(flp, Q = 1.2)
kIn target  = delayType == 0 ? 1 : 0;   kOut target = 1 - kIn target
```

The echo ring holds `N` floats per channel, `N` = the smallest power of two ≥ max(1024, ceil(0.5 fs) + 8) (32768 at 44.1/48 kHz, 65536 at 88.2/96 kHz); `eMax = N - 4` ([tape.h:855](../../AuxioxModules/dsp/tape.h#L855)). One line per channel, no cross-feed.

The echo runs only while it is active ([tape.h:1166](../../AuxioxModules/dsp/tape.h#L1166)): it starts when the `gFb` target becomes > 0 (smoothers for the four echo coefficients and the Delay Type weights snap to their targets at that moment), and it stops after `gFb` (target and current) has been 0 for `N + 2 + 32` samples, when every slot of the line holds 0 ([tape.h:1058](../../AuxioxModules/dsp/tape.h#L1058)). While inactive, `e = 0` and the Slap weight is 0.

Per sample, for sub-block index `i` (write index `wE` decrements by `n` per sub-block):

```
read  (step 3):  d = smoothed D;  di = floor(d);  f = d - di
                 j = (wE - i + di) & mask;  k = (j + 1) & mask
                 e = ring[j] + f · (ring[k] - ring[j])                      (linear interpolation)
                 v = gIn · x + kIn · e                                       (kIn = the linear ramp value)
write (step 6):  ring[(wE - i) & mask] = (float) send                      (send of the previous sample)
                 fade = power ≥ 1 ? 1 : smooth(power)
                 send = ½ (A1(y; c1) + A2(y; a1, a2)) · gFb · fade          (LP3 of the engine output y)
output (step 7): o = (y + smooth(kOut) · e) · gOut
```

The structural delay is `D + 1` samples from `y` to `e` (the send is written one sample late). Measured with an impulse (wow 0, analog off, noise off, 10 ms at 44.1 kHz, `D = 440`): the Slap repeat arrives 441 samples after the dry peak; the FeedBack repeat arrives 500 = 440 + 1 + D0 samples after it, because a FeedBack repeat passes the wow line again.

FeedBack: the echo re-enters the record input and gets every stage again on each repeat (regeneration through `gFb`). Slap: the send is taken from `y`, which no longer contains the echo, so there is exactly one repeat.

To keep the loop sample-exact while processing in sub-blocks, a sub-block is shortened to `min(current D, target D) - 2` samples (at least 1) while the echo is active ([tape.h:933](../../AuxioxModules/dsp/tape.h#L933)), so every read hits a slot written in an earlier sub-block. A per-sample port does not need this.

### Smoothing

| What | How | Constants | Where |
|---|---|---|---|
| 8 gains: `gIn, gOut, gFb, iT1, iT2, gB1, gB2, wowDepth` | geometric slew per sample, before the sample is processed: if `g < t`: `g *= up`, `g = max(g, 1e-5)`, `g = min(g, t)`; if `g > t`: `g *= down`, and `g = t` once `g < t` or `g < 1e-5` | `up = 10^(400 / (20 fs))` (400 dB/s), `down = 1/up`, floor `1e-5` (-100 dB) | [tape.h:1184](../../AuxioxModules/dsp/tape.h#L1184) |
| Echo LP coefficients `c1, a1, a2` and delay `D` | one-pole per sample: `v = t + (v - t) · p`, each snaps to `t` when `|t - v| < 1e-8` | `p = exp(-1 / (0.02 fs))` (20 ms) | [tape.h:1198](../../AuxioxModules/dsp/tape.h#L1198) |
| Delay Type `kIn, kOut` | linear ramp per sample | step `1 / (0.02 fs)` (20 ms) | [tape.h:1210](../../AuxioxModules/dsp/tape.h#L1210) |
| Model, Analog, Tape EQ changes | engine crossfade (below) | 5 ms pre-roll + 20 ms smoothstep | [tape.h:1096](../../AuxioxModules/dsp/tape.h#L1096) |
| Power | linear ramp per sample, smoothstep weight | step `1 / (0.03 fs)` (30 ms) | [tape.h:1028](../../AuxioxModules/dsp/tape.h#L1028) |
| Noise gains, Spread, AM / wow rate | none (instant) | | |

A rising gain from 0 starts at the floor: e.g. Delay Level 0 → 100 % ramps `gFb` from 1e-5 to 1 in 100 dB / 400 dB/s = 250 ms.

### Per-sample shared values (step 1)

```
if gains not settled: stepGains()
d       = D0 + wowDepth · wowRot.tick();  d = clamp(d, 1, 509)           (509 = ring size 512 - 3)
am      = amRot.tick()                                                   (8250 Hz)
tri    += dir · 4 · fMains / fs;  if tri ≥ 1: tri = 2 - tri, dir = -1;  elif tri ≤ -1: tri = -2 - tri, dir = +1
```

`fMains` = 60 Hz (`mains = 0`) or 50 Hz. The triangle starts at 0 with `dir = +1`. After the sub-block: `wowRot.normalise(); amRot.normalise()`.

### Engine stages (step 4)

The engine input is `v = gIn · x + kIn · e` per channel. Channel 0 = L, channel 1 = R. All filter states are per channel unless stated.

1. **Hum pre** (if `humPreG ≠ 0`) ([tape.h:703](../../AuxioxModules/dsp/tape.h#L703)): `h = humPreG · LP2(HP2(t + c2 |t| + c4 t²))` with `t` = triangle, `c2 = gainDb(h2Db)`, `c4 = gainDb(h4Db)`, `HP2 = protoLin(hpF, hpQ, 0, 0, 1)`, `LP2 = protoLin(lpF, lpQ, 1, 0, 0)`. One generator and one filter state per engine (mono); the same `h` is added to both channels.
2. **PRE-THD** (if on), see [THD stage](#thd-stage-pre-thd-and-post-thd): `v += thd(weight(v))`.
3. **Pre-in bell** (if `bellDb ≠ 0`, Input model only): peaking EQ at (18794 Hz, +7 dB, Q 3.4).
4. **AM** (Repro models only): `v *= 1 + gainDb(amDb) · am` = `1 + 1e-4 · sin(2π 8250 t)`, the same factor on both channels.
5. **Wow delay** ([tape.h:731](../../AuxioxModules/dsp/tape.h#L731)): ring of 512 floats per channel, write index `w = (w0 - i) & 511` (decrements once per sample, shared with the dry ring). `ring[w] = (float) v`; `di = floor(d)`, `f = d - di`, `j = (w + di) & 511`, `k = (j + 1) & 511`; `v = ring[j] + f · (ring[k] - ring[j])`. With wow at 0 the delay is exactly `D0` samples.
6. **Subsonic HP3 × mid gain** ([tape.h:745](../../AuxioxModules/dsp/tape.h#L745)): `v = 0.5 · gainDb(midDb) · (A2(v; subF·m, subQ) - A1(v; subF·m))`, where `m = 1 - dev` on L and `1 + dev` on R.
7. **HF band clipper** (if `n > 0`) ([tape.h:758](../../AuxioxModules/dsp/tape.h#L758)): `p = A1(v; hfF·m)`, `q = A2(v; hfF·m, hfQ)`; `v = ½ (p + q) + gainDb(hf.gain) · softclip(½ (q - p); 1/gainDb(hf.thr), n, a)`. Threshold and gain are fixed per model (not Flux).
8. **Band clipper 1, then band clipper 2** (if `n > 0`) ([tape.h:668](../../AuxioxModules/dsp/tape.h#L668)): type High: `p = A1(v; f)`; type Low: `p = -A1(v; f)`; `v = ½ (v + p) + gB[i] · softclip(½ (v - p); iT[i], n, a)`, with the per-sample slewed `gB1/iT1` (band 1) and `gB2/iT2` (band 2). So High clips the high band (`½(x - A1 x)`) and passes the low band; Low clips the low band (`½(x + A1 x)`) and passes the high band. No stereo spread here. (Type Band, a second-order split, exists in the code but no model uses it.)
9. **Phase all-pass** (Repro models only): `v = A2(v; 100 Hz, Q = 1)`.
10. **Head EQ** (if not flat): `proto(head row, f × m)` per channel (stereo spread applies). Then **post EQ 1-4**, each skipped when flat, identical on both channels.
11. **Hiss + hum post** (only while noise is on, `nr > 0`) ([tape.h:787](../../AuxioxModules/dsp/tape.h#L787)): per sample and channel, two LCG draws `n1 = rnd(r)`, `n2 = rnd(r)` (L uses its own `r`, R its own). `hiss = BQshape2(BQshape1(n1))` (each skipped when flat); `v += hissG · hiss + hPost`, where `hPost = humPostG · LP2(HP2(t + c2 |t| + c4 t²))` with the post-hum constants (mono, as in 1). `n2` is kept for stage 13.
12. **POST-THD** (if on): `v += thd(weight(v))` with the post constants.
13. **Output clipper + modulation noise** ([tape.h:810](../../AuxioxModules/dsp/tape.h#L810)): with `yc = v` (before clipping),
    `v = softclip(yc; 1/gainDb(outThrDb), outN, a = 0) + yc · (modAG · BP(n2) + modBG · LP(n2))`,
    where `BP = protoLin(√(10·30) = 17.3205 Hz, Q 0.6, 0, 1, 0)` (band-pass, unity peak) and `LP = protoLin(10 Hz, Q 0.70710678118654752, 1, 0, 0)`, per channel. The modulation term is only computed while noise is on and one of the two gains is non-zero (Repro models); otherwise `v = softclip(v)`.
14. **Output HP shelf** ([tape.h:829](../../AuxioxModules/dsp/tape.h#L829)): `nHp = clamp(order, 1, 2)` first-order low shelves in series, each `LS(ohpF, gainDb(ohpLfDb / nHp))` (order 2 = two sections of half the dB each). Then **output LP** `LP1(olpF)`. Both always run.
15. **CCIR emphasis** (only when `emphasis = 0`) ([tape.h:590](../../AuxioxModules/dsp/tape.h#L590)): three `proto` biquads from `kCcir75` for models 2 and 3, `kCcir15` for models 0, 1 and 4. Above 65 kHz the Q and G2 columns switch to the `> 65 kHz` values. A band whose gains are all 0 is skipped.

    | Table | Band | f Hz | Q (≤ 65 kHz / > 65 kHz) | G0 | G1 | G2 (≤ 65 kHz / > 65 kHz) |
    |---|---|---|---|---|---|---|
    | 15 ips (and Input) | 1 | 8000 | 0.7 / 0.8 | 0.8 | 6 | 4.5 / 4 |
    | | 2 | 50 | 0.4 / 0.4 | 3.1 | -0.6 | 0.25 / 0.25 |
    | | 3 | 900 | 0.7 / 0.7 | 0.3 | -0.7 | 0.4 / 0.4 |
    | 7.5 ips | 1 | 2600 | 0.3 / 0.3 | 2.2 | -1.2 | 2.35 / 2.6 |
    | | 2 | 40 | 0.4 / 0.4 | 5.2 | 0.7 | -1.1 / -1.1 |
    | | 3 | 900 | 1.0 / 1.0 | 0 | 0 | 0 / 0 (flat, skipped) |

16. **DC blocker**: `HP1(3 Hz) = shelf(3, 0, 1)`, always on. Its job: the odd clippers turn the PRE-THD's even harmonics into a little DC (about -62 dBFS for a 0 dBFS sine, per the header comment); -0.1 dB at 20 Hz.

### THD stage (PRE-THD and POST-THD)

[tape.h:441](../../AuxioxModules/dsp/tape.h#L441). Design, from the model's `{w: {G dB, fSub, gSub, fLow, gLow, fHf, gHf}, E, K dB, N dB, p}`:

```
N  = analog ? gainDb(N dB) : 0          (stage is off when N = 0: Analog Off, or model 4)
E  = clamp(E, -0.5, 0.5);  K = gainDb(K dB);  p ∈ {1, 2} (anything but 1 is 2)
X0 = p == 1 ? 1 : 1/√K;    C = E + 1 - |E|
pa = N (1 - |E|);   pc = N (E · X0 - C)       (used for w ≥ 0)
ma = N · E;         mc = N ((1 - |E|) X0 - C)  (used for w < 0)
weighting: w = HS(fHf, gHf)( LS(fLow, gLow)( LS(fSub, gSub)( G · v ) ) ),  G = gainDb(G dB)
           a shelf whose gain is 0 dB is skipped; G is folded into the first active shelf's kS, kD
```

Per sample: `X = p == 1 ? K / (K + 2|w|) : √K / √(K² + 2 w²)`, `thd = w · (a X + c)` with `(a, c) = w ≥ 0 ? (pa, pc) : (ma, mc)`, and `v += thd` ([tape.h:637](../../AuxioxModules/dsp/tape.h#L637)). This is the general form `thd = N w [(1 - |E|) Xp + E Xm - (E + 1 - |E|)]` with the one of `Xp`, `Xm` that does not depend on `w` replaced by its constant small-signal value `X0`.

With the model constants this reduces to:
- PRE (E = -0.5, p = 2): `thd = 0.5 N |w| (X(|w|) - 1/√K)`, an even function: even harmonics only (test: H2 -42.0 dB, H3 -215.7 dB on the stage alone, model 1, 0 dBFS sine).
- POST (E = +0.5, p = 1): `thd = 0.5 N w (X(|w|) - 1)`, an odd function: odd harmonics only (test: H2 -179.4 dB, H3 -59.7 dB).

The three shelf states are per channel and kept in fixed slots (sub, low, HF), so a model switch does not move a state into a different role.

### Soft clipper

[tape.h:421](../../AuxioxModules/dsp/tape.h#L421). `softclip(h; invT, n, a) = h · (1 + q^n)^(-1/n)` with `m = a == 0 ? |h| : |(1 - a) h + a |h||`, `q = min(m · invT, 1e5)`. Equal to `h (Tⁿ / (Tⁿ + mⁿ))^(1/n)`.

| n | Computed as |
|---|---|
| 0 | `h` (bypass) |
| 1 | `h / (1 + q)` |
| 2 | `h / sqrt(1 + q²)` |
| 3 | `h · invCbrt(1 + q³)` |
| 4 | `h / sqrt(sqrt(1 + q⁴))` |
| 6 | `h · invCbrt(sqrt(1 + q⁶))` |
| other | `h · pow(1 + pow(q, n), -1/n)` |

`invCbrt(v)` ([tape.h:400](../../AuxioxModules/dsp/tape.h#L400)) = `v^(-1/3)`: a float bit-trick seed `i = 0x54a2fa8c - bits(float(v)) / 3`, then three Newton steps in double, `y *= 4/3 - (v/3) y³`. Relative error measured below 7.0e-10 (test). Every model uses `a = 0` or `a = 1`, which both give `m = |h|` (symmetric).

### Model crossfade

[tape.h:1093](../../AuxioxModules/dsp/tape.h#L1093). When `model`, `analog` or `emphasis` changes while the module is running (`power > 0`): the running engine's state is copied into the other slot (`eng_[new] = eng_[cur]`), that slot is designed for the new model, `cur` switches to it, and `xf = -5/20 = -0.25`. Per sample: `x = xf ≤ 0 ? 0 : smooth(min(xf, 1))`, `y = yOld + (yNew - yOld) · x`, `xf += 1/(0.02 fs)`. So the new engine runs unheard for 5 ms, then fades in over 20 ms (smoothstep). Both engines receive the same input `v` (including echo). The old engine also gets the current noise gains. Because the state was copied, both engines draw the same noise. If a second change arrives during a crossfade, the engine that was fading in is copied again and the crossfade restarts from it: the engine that was fading out is dropped at that sample. When the module is off, a model change is applied directly, without a crossfade. Stereo Spread changes recompute both coefficient sets in place (no crossfade).

### Power

[tape.h:1027](../../AuxioxModules/dsp/tape.h#L1027), [tape.h:1065](../../AuxioxModules/dsp/tape.h#L1065). `power` moves linearly toward the target (1 on, 0 off) by `1/(0.03 fs)` per sample. After a power-on from fully off, the upward ramp waits `holdOff = D0 + 2` samples (until the cleared wow line holds signal). Output per sample:

```
pw  = smooth(power)
out = power ≥ 1 ? (float) o : power ≤ 0 ? dry : (float)(dry + (o - dry) · pw)
```

`dry` is the input from exactly `D0` samples ago (dry ring of 512 floats, read `(w + D0) & 511` before writing the input at `w`). When `power = 0` and the target is 0, `process()` runs only the dry ring ([tape.h:917](../../AuxioxModules/dsp/tape.h#L917)): output = input delayed by `D0`, bit-exact. The engine state freezes while off; it is cleared at the next power-on from fully off.

### Random source

[tape.h:470](../../AuxioxModules/dsp/tape.h#L470): `r = r · 0x9E3779 + 1` (uint32, wraps), `n = (double)(int32) r · 1.946917e-10` (uniform, about ±0.418, RMS about 0.241). Two draws per sample per channel, in order `n1` (hiss) then `n2` (modulation noise), only while noise is on.

## Sample rate, block size, latency

- **Latency:** `latency() = D0 = lround(128 fs / 96000)`, clamped to 1..256 ([tape.h:846](../../AuxioxModules/dsp/tape.h#L846)): 59 samples at 44.1 kHz, 64 at 48 kHz, 118 at 88.2 kHz, 128 at 96 kHz (test). It depends only on fs, never on settings or power. The dry path is delayed by the same amount.
- **What depends on fs:** every filter coefficient (bilinear, pre-warped, clamped at 0.49 fs); D0; wow depth (× fs/96000, constant in seconds); noise scale √(fs/96000) for hiss and modulation noise (constant in-band density; hum is not scaled); smoothing steps; echo delay in samples and the ring size; echo LP corner clamped to 0.45 fs; CCIR Q / G2 columns above 65 kHz. The model table is the same at every rate. If `fs ≤ 0` is passed, 44.1 kHz is used. Nothing else assumes 44.1 kHz.
- **Block size:** `maxBlockSize` is ignored. Any block length works; internally the module processes sub-blocks of at most 32 samples (shorter while the echo runs, see [Echo](#echo)). Sub-block boundaries follow each `process()` call, and the two sine oscillators are renormalised once per sub-block, so in principle the double-precision wow / AM phase differs at the 1e-16 level between block sizes. Measured: output identical (max diff 0.0) for blocks of 100 vs 37 samples. Settings changes take effect at `setSettings()` calls, which happen between blocks.

## State and reset

| Call | Effect |
|---|---|
| `prepare(fs, maxBlock)` | Allocates the echo lines (the only allocation). Computes `D0`, smoothing steps, forces a model redesign, applies the settings (no crossfade), clears all state, zeroes the dry ring, snaps all smoothers, power = `enabled ? 1 : 0`. |
| `reset()` | Clears all state including the echo line, zeroes the dry ring, snaps smoothers, power snaps to `enabled`. |
| `setSettings(s)` | Recomputes targets; redesigns or crossfades the engine only if the model, Analog or Tape EQ changed. Switching on from fully off (`power ≤ 0`) clears all state, snaps smoothers and sets the `D0 + 2` hold. |

"Clears all state" (`clearState()`, [tape.h:1225](../../AuxioxModules/dsp/tape.h#L1225)) means, for both engine slots: every filter, THD shelf, all-pass and clipper-split state, the wow ring, the hum filters; the noise seeds are set back to L `0x2545F491`, R `0x9E3779B9`; the echo line is zeroed (if it was written since the last clear), its index reset, the echo stopped and restarted if `gFb > 0`; wow and AM oscillators back to `(1, 0)`; the triangle back to 0, rising; any crossfade cancelled. The dry ring is not cleared by a power-on (it feeds the crossfade), only by `prepare()` and `reset()`.

## Randomness and reproducibility

- One LCG per channel (above), seeds L `0x2545F491`, R `0x9E3779B9`, re-seeded on every clear. The two engine slots hold identical seeds and, after a crossfade copy, identical states.
- The LCG advances only while noise is on (`noiseDb > -40`). Turning Noise off and on continues the sequence where it stopped, so the noise depends on the history of the Noise setting since the last clear.
- There is no other randomness (no time- or address-based seeds). Two instances fed the same input and settings give identical output; the test confirms that two renders are bit-identical.
- **Null test.** With Noise at Off (`≤ -40 dB`) the module is fully deterministic and has no random source. With noise on, a port nulls only if it reproduces the LCG exactly (constants, seeds, two draws per sample per channel in the order hiss, modulation; only while noise is on) and the hiss / modulation filters.

## Design notes

- **Rings.** The wow and dry-align rings hold 512 samples, which allows rates above 96 kHz. The echo ring is the smallest power of two ≥ 500 ms + 8 samples (at least 1024).
- **Precision.** Everything runs in double precision except the three rings, which store float; biquads run in transposed direct form II.
- **Labels and meters.** The Delay Type choices read Repeat / Single (FeedBack / Slap in the code). There are no meter parameters.
- **Link IO** is applied as the effective output gain `clamp(Playback - Record, -18, 18)`, because a module cannot move another parameter.
- **Gain slew.** 400 dB/s with a floor of 1e-5 (-100 dB); a target below the floor snaps to 0.
- **Echo delay** is clamped to 2..ring size - 4 samples, then made even.
- **Power fade.** The power fade weights only the echo writes. The output is a smoothstep crossfade against the latency-aligned dry signal; the echo return is not faded.
- **No separate transport fade.** The 30 ms power fade does that job: the state is cleared at power-on, and the fade-in is held for `D0 + 2` samples.
- **Phase all-pass** is used in the Repro models, not in Input.
- **Modulation noise.** Path A is A1 = BP 17.3 Hz Q 0.6 with no second smoothing filter (unity); path B is LP 10 Hz Q 0.707.
- **Output HP shelf.** Order 2 is two first-order sections, each with half the LF dB.
- **Sine oscillators** renormalise once per sub-block with `k = (3 - |z|²)/2`; a per-sample `k = 2 - |z|²` would be only marginally stable.
- **Model changes** crossfade with a 5 ms unheard pre-roll and a 20 ms smoothstep; Analog and Tape EQ changes do the same.
- **Delay Type changes** ramp over 20 ms.
- **DC blocker.** HP1 at 3 Hz ends the engine.
- **Input model AM** is -200 dB (off), and AM is forced off for model 4 anyway.
- **Mains.** 60 Hz by default, with a 50 Hz option (`mains`).

## Porting notes

- **Two index orders.** `model` (0 = 15/Nom … 3 = 7.5/Over, 4 = Input) and `fluxModel` (0 = 7.5/Nom … 3 = 15/Over, also used for Input) are ordered differently. Copy `modelIndex()` and `fluxModelIndex()` literally.
- **Float rounding in the rings.** The wow ring, dry ring and echo ring store `float`. A bit-exact port must round to float on write. The wow ring's write index decrements; the read is at `w + floor(d)` and interpolates toward the older sample `w + floor(d) + 1`.
- **Gains are stepped before use.** The slewed gains, the echo smoothers and the Delay Type ramp are advanced at the start of each sample; the sample uses the new values. Power is advanced before the echo write and the output of the same sample.
- **The FeedBack injection uses the linear Delay Type ramp** (`kIn_`), while the Slap output uses `smooth(kOut_)`. The array `kInB_` (smoothstep of `kIn_`) is computed and never read ([tape.h:993](../../AuxioxModules/dsp/tape.h#L993), [tape.h:1002](../../AuxioxModules/dsp/tape.h#L1002)). Match the code, not the header comment, for exactness.
- **Unsmoothed parameters.** Noise level, Stereo Spread and the wow rate (it changes only above 50) jump to their new values. Moving Noise steps the hiss, hum and modulation-noise levels.
- **Stereo spread** multiplies only the head EQ, subsonic HP3 and HF-split frequencies (L × (1 - dev), R × (1 + dev)). The parameter is float: the default 0.01 arrives as `(double) 0.01f`.
- **Band clipper Q is ignored** (first-order split). The table values 9.85 and 1.2 have no effect.
- **Hum is mono**: one triangle and one filter state per engine, the same value added to both channels, and it is not scaled by √(fs/96000).
- **`invCbrt`** is an approximation (relative error < 1e-9). `std::cbrt` differs only at that level; inaudible, but not bit-exact.
- **Echo timing**: `D + 1` samples from `y` to the Slap repeat, `D + 1 + D0` between FeedBack repeats, with `D` an even number of samples. The delay read position glides with a 20 ms one-pole, which makes a Delay Time change glide in pitch.
- **Crossfade copy**: on a model change the new engine starts from a copy of the old engine's state, not from silence. A second change during a crossfade drops the engine that was fading out.
- **Off path**: when fully off, only the dry ring runs; the engine and the oscillators do not advance.
- **Denormals**: enable flush-to-zero around the processing, as the SDK does.
- **In Calcinator** the module sits inside an Amount crossfade (see [amount.md](../dsp/amount.md)) and the echo fields are unbound (echo off). A port of Calcinator does not need the echo path to sound the same, but a port of the module does.

## Tests

[AuxioxModules/tests/tape_test.cpp](../../AuxioxModules/tests/tape_test.cpp). Build and run from the SDK root (as run for this page; binaries go under an ignored `build/` folder):

```
c++ -std=c++17 -O2 -Iframework plugins/AuxioxModules/tests/tape_test.cpp -o plugins/Calcinator/build/tape_test && plugins/Calcinator/build/tape_test
```

Result on 2026-11-30 (Apple Mac, -O2): **PASS, 91 passed, 0 failed**. Main checks and measured values:

| Part | Check | Measured |
|---|---|---|
| A binding | 18 fields, ids unique with `tp_` prefix, names ≤ 12 characters, choice labels ≤ 8, ranges / defaults / linear tapers, `settings()` maps every field, partial declare keeps defaults, value text | Flux 25 = `185 nWb/m`, range `150 .. 1020 nWb/m` |
| B contract | latency = D0 under any setting | 59 / 64 / 118 / 128 at 44.1 / 48 / 88.2 / 96 kHz |
| | off = input delayed by latency, bit-exact (random blocks 1..512), also after running with the echo | pass |
| | power on / off click-free (5 kHz HP peak) | -92.4 dBFS switching vs -92.4 steady; with Slap echo -92.4 vs -92.5 |
| | reset and power-on from off clear every tail | peak 0.0 |
| | repeatable renders; block-size independence | identical; max diff 0.0 (blocks 100 vs 37) |
| | defaults, 1 kHz at -18 dBFS RMS (0 VU) | -0.05 dB |
| | defaults, pink noise > 60 Hz at -18 dBFS RMS; level jump at switch-on | -0.16 dB; -0.01 dB |
| | hot input compresses | -6 dBFS RMS: -4.0 dB; 0 dBFS sine: -6.1 dB, out peak -6.89 dBFS |
| | no DC (asymmetric -3 dBFS signal; Flux 100 + FeedBack 100 %) | mean -2.8e-6 / -1.1e-6 |
| C0 units | prototype biquad DC / Nyquist / band gain; all-pass flatness; LP3/HP3 power complement; shelves; soft clipper vs formula; invCbrt; Flux breakpoints; Input forces nominal Flux (-5 / +5 dB); Link I/O (+9 dB record → -9 dB output; held at +18 dB) | clipper rel. err 7.0e-10; all-pass dev 1.3e-15; LP3(f) -3.01 dB |
| C1 linear response (noise off, Flux 0, wow 0, Analog off, 44.1 kHz) | see table below | head EQ shelves +3.00 / +3.00 / +3.80 / +4.30 dB; 15 ips 40-80 Hz bump +1.4 / +0.8 dB; 7.5 ips 15 kHz -4.5 / -5.7 dB re 1 kHz; Input 18.8 kHz bell +6.1 dB; CCIR 8k-1k +6.8 dB vs NAB +0.5 dB |
| C2 Flux sweep (-18 dBFS) | level roughly constant, THD rises | 15/Over 1 kHz: level -3.2..+0.8 dB, THD -73 / -50 / -32 / -20 / -14 dB at Flux 0 / 25 / 50 / 75 / 100; 7.5/Nom 1 kHz: -4.5..+0.4 dB, THD -44 .. -14 dB |
| | HF compression at 7.5 ips only (12 kHz minus 1 kHz compression at -24 dBFS, Flux 100) | 15/Nom -0.3, 15/Over -0.4, 7.5/Nom -3.8, 7.5/Over -4.4 dB |
| C3 even / odd | PRE-THD stage alone; POST-THD stage alone; full machine at Flux 75, -12 dBFS | PRE H2 -42.0 / H3 -215.7 dB; POST H2 -179.4 / H3 -59.7 dB; machine H2 -53.0, H3 -13.5 dB, H2 with Analog off -181.0 dB |
| C4 wow | deviation of a 1 kHz tone | 44.1 kHz: wow 50 → 0.0017 %; wow 100 → 1.33 % at 20.0 Hz (analytic 1.31 %); same within 0.01 % at 48 and 96 kHz |
| C5 noise (15/Nom, silent input) | hiss above 1 kHz; 60 Hz hum; 50 Hz option; -20 dB; Off; rate independence | -70.7 dBFS RMS; -70.5 dBFS; 50 Hz -68.3 dBFS; -20.00 / -20.00 dB; peak 0; 1-10 kHz -75.0 (44.1k) vs -75.4 dBFS (96k) |
| C6 echo | Slap single repeat; arrival; FeedBack 50 % decay; FeedBack 100 % plateau; Low Pass; Delay Time glide; Delay Level 0 idles; Type change click-free | 1st -22.3, 2nd -116.7 dBFS; 133.06 ms; -25.7, -32.1, -38.5 dBFS; 15/Over RMS -13.2 dBFS; repeat HF -70.5 (200 Hz) vs -21.3 dBFS (16 kHz) |
| C7 Input monitor | level match with Repro; cleanliness; limiter | -0.01 vs +0.05 dB; THD -70 vs -50 dB; -0.39 dB at -1 dBFS peak |
| C8 rate independence | response and Flux 0 / 100 levels at 48 / 96 kHz vs 44.1 | within 0.5 dB (THD within 3 dB) |
| C9 model switches | Speed, Bias, Monitor, Tape EQ, Analog crossfades (5 kHz HP peak vs steady) | worst -80.6 vs -92.3 dBFS (Speed) |
| D robustness | extremes with +6 dBFS noise; random parameters every block, random blocks, 20 s; at 44.1 / 48 / 96 kHz | finite; peaks up to 23.9 dBFS in the random test |
| E CPU (ns per stereo frame, 44.1 kHz) | defaults; worst steady case; Speed toggled every block; off | 57.0; 66.0; 129.9; 0.6 |

C1 measured response (dB, -40 dBFS sine, 44.1 kHz):

| Model | 15 Hz | 20 | 27 | 32 | 40 | 50 | 60 | 80 | 100 | 200 | 500 | 1k | 2k | 4.5k | 8k | 10k | 12k | 15k | 18k | 20k |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 15/Nom | -17.43 | -10.02 | -3.62 | -1.17 | +0.79 | +1.52 | +1.25 | +0.12 | -0.45 | -0.32 | -0.08 | +0.11 | +0.62 | +1.40 | +0.85 | +0.55 | +0.40 | +0.75 | +0.70 | -1.38 |
| 15/Over | -24.86 | -17.58 | -9.74 | -5.67 | -1.49 | +0.67 | +0.94 | +0.12 | -0.38 | -0.23 | -0.00 | +0.13 | +0.47 | +1.00 | +0.63 | +0.44 | +0.38 | +0.86 | +0.75 | -1.29 |
| 7.5/Nom | -15.23 | -8.62 | -3.06 | -1.42 | -1.15 | -1.70 | -1.63 | -1.07 | -0.79 | -0.44 | -0.31 | -0.23 | -0.05 | +0.12 | -0.67 | -1.33 | -2.33 | -4.74 | -9.12 | -14.87 |
| 7.5/Over | -14.47 | -7.82 | -2.16 | -0.44 | -0.09 | -0.71 | -0.85 | -0.64 | -0.54 | -0.49 | -0.47 | -0.39 | -0.13 | +0.08 | -1.10 | -2.04 | -3.29 | -6.07 | -10.72 | -16.58 |
| Input | -4.18 | -2.88 | -1.87 | -1.44 | -1.00 | -0.67 | -0.48 | -0.28 | -0.18 | -0.05 | -0.01 | -0.00 | -0.00 | -0.00 | -0.01 | -0.01 | -0.01 | +0.01 | +1.52 | -1.33 |

These tables are a useful port target: a port that reproduces them within a few hundredths of a dB has the linear path right.

Not covered by the test: the claim in the header that the DC from the THD stages is about -62 dBFS before the DC blocker; the behaviour of a second model change during a crossfade.

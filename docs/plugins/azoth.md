# Azoth

Azoth is the drum plugin of the Auxiox suite (Azoth, Calcinator, Athanor, Adept): a stereo insert effect that shapes each hit's attack and sustain with a zero-latency transient shaper (SHAPER), then adds bass harmonics, an exciter, a mid-band compressor, a high shelf and a clip / limit stage (HARMONICS), then applies the measured linear tone of an Akai MPC2000 or MPC3000 output (OUTS), with a latency-matched dry/wet Mix around the whole chain. It took over the SHAPER, HARMONICS and OUTS modules of the retired Punchline plugin. Its colour family is verdigris: the accent is verdigris `#3cc48e`, and the module shades are SHAPER lime `#a6d93a`, HARMONICS verdigris `#3cc48e` and OUTS mint `#3fd9c4`.

Sources: [Azoth.cpp](../../Azoth/src/Azoth.cpp), [plugin.json](../../Azoth/plugin.json), [README.md](../../Azoth/README.md), [ui/make_skin.py](../../Azoth/ui/make_skin.py), [tests/acceptance_test.cpp](../../Azoth/tests/acceptance_test.cpp).

## At a glance

| Item | Value |
|---|---|
| Unique id | `"ATNf"` = `MPC_FOURCC('A','T','N','f')` = `0x41544E66` (1096044134) ([Azoth.cpp:447](../../Azoth/src/Azoth.cpp#L447)) |
| Vendor / name | `Auxiox` / `Azoth` (plugin.json `manufacturer` / `name`, `PluginInfo` `vendor` / `name`) |
| Version | plugin.json `"1.4.1"`; `info.version = 1401` (1.4.1.0) |
| Kind | effect (`isInstrument = false`), plugin.json `"kind": "effect"`, `"category": "Effect"`, licence MIT |
| Channels | 2 in, 2 out (stereo; a mono input is handled, see [Signal flow](#signal-flow)) |
| Latency | 95 samples at every sample rate and every setting: HARMONICS 64 + OUTS 31, SHAPER 0 ([Azoth.cpp:121](../../Azoth/src/Azoth.cpp#L121)). 2.15 ms at 44.1 kHz |
| Tail | `tailSamples = 44100 / 4` = 11025 samples (a fixed count, not scaled with the rate) |
| Parameters | 55 (indices 0–54): 41 user parameters (0–39 and 52) and 14 read-only displays (40–51, 53, 54) |
| Programs | 8: Init, Drum Punch, Snare Crack, Tight Kick, Soft Hits, Harmonic Kick, Parallel Smash, Full Chain |
| CPU (measured) | 154 ns per stereo frame with all three modules on (acceptance test, Apple M4, Apple clang 17, `-O2`, 2026-11-30). host_sim at Init: 0.10 % of a 128-frame block on average, worst block 0.51 % (desktop). The MPC is 10–40× slower |

## Signal flow

```mermaid
flowchart LR
    IN(["in L/R"]) --> GIN["× Input<br/>20 ms linear ramp"]
    IN -.-> SCN["Scene clock<br/>block peak, before Input"]
    GIN -.-> MIN["In Level, In Hold,<br/>Hit detector"]
    GIN --> DRY["dry delay<br/>95 samples"]
    subgraph SH ["SHAPER, 0 samples"]
        DET["detector 0.5·(L+R)<br/>Det HPF, Det LPF"] --> ENV["4 lanes × 8 stages<br/>envelopes"] --> GC["gA·gS, Shaper Trim,<br/>Guard limiter"] --> SHX["× gain, clip at Ceiling<br/>or Det Listen"]
    end
    SPW["SHAPER power<br/>30 ms crossfade"]
    GIN --> DET
    GIN --> SHX
    GIN -->|pre-SHAPER copy| SPW
    SHX --> SPW
    SPW -.-> GMT["Gain Meter, Gain Hold"]
    SPW --> HARM["HARMONICS<br/>64 samples"]
    HARM -.-> HMT["Bass Level, Exc Level,<br/>Mid GR, Clip GR"]
    HARM --> OUTS["OUTS<br/>31 samples"]
    OUTS --> MIX["Mix<br/>20 ms linear ramp"]
    DRY --> MIX
    MIX --> GOUT["× Output<br/>20 ms linear ramp"]
    GOUT --> O(["out L/R"])
    GOUT -.-> OMT["Out Level, Out Hold"]
```

Processing order inside `process()` ([Azoth.cpp:278](../../Azoth/src/Azoth.cpp#L278)). The host block is cut into internal chunks of at most `kChunk = 512` samples; every step below runs per chunk, in this order.

1. **Parameter poll** (once per `process()` call, before the first chunk): see [Parameter handling](#parameter-handling).
2. **Scene clock input**: if METERS is on, the peak `max|x|` of the raw input block (both channels, before Input) is taken for the Scene clock (display only).
3. **Input**: the input is copied into internal buffers and multiplied by the Input gain `g = (float)10^(dB/20)`, ramped linearly (below). A mono input (`inputs[1] == nullptr`) is copied to both channels. When the ramp is settled at exactly 1.0 the copy is bit-exact.
4. **Input meters** (METERS on): per-sample peak of `max(|L|, |R|)` after Input feeds In Level; the same signal in 64-sample blocks feeds the Hit detector.
5. **Dry path**: the post-Input signal enters a 95-sample delay line (`kChainLatency`) whose output is the Mix's dry input.
6. **SHAPER**: [transient-shaper.md](../dsp/transient-shaper.md). It always runs (also while its power is off; its state stays warm). Azoth then crossfades from the pre-SHAPER copy to the SHAPER output: `y = d + (s − d)·m`, where `m` moves linearly towards 1 (on) or 0 (off) by `powerStep = (float)(1 / (0.030·fs))` per sample (30 ms). The crossfade is skipped only when `m == 1` and the target is 1. At `m == 0` the output is the input exactly.
7. **Gain meter**: from the SHAPER's per-chunk gain extremes (below).
8. **HARMONICS**: [densify.md](../dsp/densify.md), in place, stereo, always 64 samples of delay (a plain delay when off).
9. **OUTS**: [output-colour.md](../dsp/output-colour.md), in place, stereo, always 31 samples of delay (a plain delay when off).
10. **Mix**: `y = dry + (wet − dry)·m` with `m = Mix / 100`, ramped linearly. While LISTEN is heard (`Shaper` on and `Det Listen` on) the Mix target is 1.0. Skipped when settled at exactly 1.0 (so Mix 100 % is bit-exact).
11. **Output**: multiplied by `(float)10^(Output/20)`, ramped linearly. Skipped when settled at exactly 1.0.
12. **Output meters** (METERS on): peak of `max(|L|, |R|)` after Output feeds Out Level.
13. After all chunks: the meters are advanced and published at most 25 times a second, and the Scene clock is ticked ([MPC-specific behaviour](#mpc-specific-behaviour-a-port-must-replace)).

**Ramps** ([Azoth.cpp:139](../../Azoth/src/Azoth.cpp#L139)): `Ramp::set(t, n)` does nothing if `t` equals the current target; otherwise it restarts a straight line from the current value to `t` over `n = (int)(0.020·fs)` samples (882 at 44.1 kHz), and the last step lands exactly on `t`. `reset()` snaps all three ramps to their targets.

**Gain meter** ([Azoth.cpp:535](../../Azoth/src/Azoth.cpp#L535)), per chunk of `n` samples: `g = (gmin > 0 && 1/gmin > gmax) ? gmin : gmax`, where `gmax`/`gmin` are the SHAPER's largest and smallest shaping gain in the chunk; `db = g > 1e−6 ? 20·log10(g) : −40`; `db *= m` (the SHAPER power crossfade); if `|db| ≥ |meter|` the meter jumps to `db`, else `meter = db + (meter − db)·exp(−n / (0.250·fs))`; then clamp to ±40 dB.

### Parameter handling

`pollParameters()` ([Azoth.cpp:458](../../Azoth/src/Azoth.cpp#L458)) runs at the start of every `process()` call and from `prepare()` and `reset()`:

1. **Monitor Off** (#52) is a momentary: on its rising edge (Off → On) the plugin sets Det Listen (#18) to Off and Monitor Off itself back to Off, and tells the host. `prepare()` and `reset()` prime the edge detector with the current value, so a saved or program-loaded "On" does not act.
2. Every non-display parameter's normalised value is compared with the last one seen. If none changed (and no forced update is pending) nothing else happens.
3. If anything changed, **all** module settings are rebuilt from the current plain values: the SHAPER's `ShaperSettings` (Attack and Sustain rounded with `lround` to whole percent; `mix = 100`), HARMONICS' `DensifySettings`, `OutputColour::setTarget(Outs, Outs Model, Outs Air)`, and the Input, Output and Mix ramp targets. Plain values come from the framework's float mapping (`Param::toPlain`, below), so for example 8 ms reads back as 7.9999995 ms after a 0–1 round trip.

Parameter changes therefore take effect at `process()` call boundaries, never inside a block.

## Parameters

Ids, order and the uid are permanent once anyone has a project using the plugin: new parameters are appended at the end, ids are never renamed, indices never move. The MPC Sample Knob FX mapping in plugin.json uses indices 1, 4, 5, 6, 8 and 10.

**Mappings** (the SDK's `mpc::Param` in `framework/mpc_plugin.h`, all in float; `n` is the normalised 0–1 host value, `p` the plain value):

- *linear*: `p = min + (max − min)·n`, `n = (p − min)/(max − min)`.
- *log*: `p = min·(max/min)^n`, `n = ln(p/min)/ln(max/min)`.
- *choice k*: `index = clamp(round(n·(k − 1)), 0, k − 1)`, `n = index/(k − 1)`.
- *bool*: on when `n ≥ 0.5`; stored as 0 or 1.
- *display*: a linear float with 1 decimal, `automatable = false`, written only by the plugin itself (read-only by intent; nothing in the code rejects a host write).

The "default" column gives the plain default and, in parentheses, the normalised default reported by `host_sim … dump`. The dump reports `id: null` for every entry; ids below are from the code ([Azoth.cpp:167](../../Azoth/src/Azoth.cpp#L167)). The dump's `kind` column is inferred by host_sim from the value text and differs from the code for #21, #24, #26, #31 (code: bool with In/Out text; dump: choice), and #29, #32, #38, #49, #51 (code: float; dump: choice, because their text has few distinct values). The code's kinds are listed here.

| # | id | name | range (plain) | default (plain, norm.) | unit / mapping | module | notes |
|---|---|---|---|---|---|---|---|
| 0 | `output` | Output | −24 … +24 | 0 (0.5) | dB, linear; gain `10^(p/20)`, 20 ms ramp | plugin | Last stage. Parameter 0 (the MPC host nudges it). |
| 1 | `mix` | Mix | 0 … 100 | 100 (1.0) | %, linear; `m = p/100`, 20 ms ramp | plugin | Whole chain vs. 95-sample-delayed dry. Held at 100 % while LISTEN is heard. Knob FX knob 3. |
| 2 | `input` | Input | −24 … +24 | 0 (0.5) | dB, linear; 20 ms ramp | plugin | Before the dry/wet split (affects both). |
| 3 | `shaper_on` | Shaper | Off / On | On (1.0) | bool | SHAPER power | 30 ms linear crossfade, done by Azoth. |
| 4 | `attack` | Attack | −100 … +100 | 0 (0.5) | %, linear; rounded to an integer | SHAPER | Sign picks the attack lanes; magnitude sets the gain limit ±0.24·A dB. Knob FX knob 1. |
| 5 | `att_sens` | Att Sens | 0 … 100 | 60 (0.6) | linear; detector offset `10^(−p/20)` | SHAPER | Shown as %. Knob FX SHIFT 1. |
| 6 | `att_len` | Att Duration | 0.5 … 500 | 8 (0.401373) | ms, log | SHAPER | Knob FX SHIFT 2 ("Att Dur"). |
| 7 | `shape` | Att Shape | Sharp, Medium, Round | Medium (0.5) | choice 3 | SHAPER | |
| 8 | `sustain` | Sustain | −100 … +100 | 0 (0.5) | %, linear; rounded to an integer | SHAPER | Knob FX knob 2. |
| 9 | `sus_sens` | Sus Sens | 0 … 100 | 80 (0.8) | linear; detector offset `10^(−p/20)` | SHAPER | Shown as %. |
| 10 | `sus_len` | Sus Duration | 30 … 1000 | 200 (0.541021) | ms, log | SHAPER | Knob FX SHIFT 3. |
| 11 | `sus_shape` | Sus Shape | Linear, Curved, Soft | Linear (0.0) | choice 3 | SHAPER | |
| 12 | `sh_trim` | Shaper Trim | −24 … +24 | 0 (0.5) | dB, linear | SHAPER | The shaper's own "Output": its gain before its ceiling (50 ms smoothing in the module). |
| 13 | `clipper` | Ceil Mode | Off, Clip, Limit | Off (0.0) | choice 3 | SHAPER (Guard) | Clip: hard clip at Ceiling. Limit: instant-attack, 50 ms-release limiter at Ceiling. |
| 14 | `ceiling` | Ceiling | −24 … 0 | −0.1 (0.995833) | dB, linear | SHAPER (Guard) | No effect at Ceil Mode Off. |
| 15 | `ratio_exp` | Ratio Exp | 0 … 4 | 1.0 (0.25) | linear | SHAPER | Exponent on both detector ratios (0 = no shaping). |
| 16 | `det_lc` | Det HPF | 20 … 1000 | 60 (0.28083) | Hz, log | SHAPER detector | Off below 20.5 Hz (`hpfOff`). Filters the detector only. |
| 17 | `det_hc` | Det LPF | 1000 … 20000 | 16000 (0.925513) | Hz, log | SHAPER detector | Off above 19900 Hz (`lpfOff`). |
| 18 | `listen` | Det Listen | Off / On | Off (0.0) | bool | SHAPER | Output = the filtered detector on both channels; Mix held at 100 %. No effect while Shaper is off. Touch only. |
| 19 | `densify_on` | Harmonics | Off / On | Off (0.0) | bool | HARMONICS power | 30 ms linear crossfade in the module; state cleared when switched on from fully off. |
| 20 | `dn_input` | Harm Input | −24 … +24 | 0 (0.5) | dB, linear | HARMONICS | Module control "Input". |
| 21 | `dn_low_on` | Bass In | Out / In | In (1.0) | bool, text In/Out | HARMONICS | Module control "Low In". 10 ms one-pole crossfade. |
| 22 | `dn_low` | Bass Amount | 0 … 20 | 0 (0.0) | linear; shown as `5·p` % | HARMONICS | Module control "Low". |
| 23 | `dn_low_note` | Bass Freq | 14 choices, D1 37 Hz … D#2 78 Hz | D1 37 Hz (0.0) | choice 14 → 37, 39, 41, 44, 46, 49, 52, 55, 58, 62, 65, 69, 73, 78 Hz | HARMONICS | Module control "Low Note". |
| 24 | `dn_body_on` | Mid In | Out / In | In (1.0) | bool, text In/Out | HARMONICS | Module control "Body In". Touch only. |
| 25 | `dn_body` | Mid Comp | 0 … 20 | 0 (0.0) | linear; shown as `5·p` % | HARMONICS | Module control "Body". |
| 26 | `dn_magic_on` | Exciter In | Out / In | In (1.0) | bool, text In/Out | HARMONICS | Module control "Magic In"; also gates the Presence band gain. |
| 27 | `dn_magic` | Exciter | 0 … 100 | 0 (0.0) | linear; shown as % | HARMONICS | Module control "Magic". |
| 28 | `dn_focus` | Presence | 0 … 100 | 0 (0.0) | linear; shown as % | HARMONICS | Module control "Focus". |
| 29 | `dn_punch` | Exc Attack | 0 … 10 | 0 (0.0) | linear; shown as `0.5·p` ms | HARMONICS | Module control "Punch". |
| 30 | `dn_st_image` | Exc Width | 0 … 20 | 0 (0.0) | linear; shown as `5·p` % | HARMONICS | Module control "ST Image". |
| 31 | `dn_high_on` | High In | Out / In | In (1.0) | bool, text In/Out | HARMONICS | Module control "High In". Touch only. |
| 32 | `dn_high` | High Shelf | 0 … 10 | 0 (0.0) | linear; shown as `0.258·p` dB | HARMONICS | Module control "High". |
| 33 | `dn_pusher` | Clip Drive | 0 … 24 | 0 (0.0) | dB, linear | HARMONICS | Module control "Pusher". |
| 34 | `dn_mode` | Clip Mode | Clip, Limit | Clip (0.0) | choice 2 | HARMONICS | Module control "Mode". |
| 35 | `dn_output` | Harm Output | −24 … 0 | 0 (1.0) | dB, linear | HARMONICS | Module control "Output". |
| 36 | `outs_on` | Outs | Off / On | Off (0.0) | bool | OUTS power | 30 ms linear crossfade in the module. |
| 37 | `outs_model` | Outs Model | MPC2000, MPC3000 | MPC2000 (0.0) | choice 2 | OUTS | |
| 38 | `outs_air` | Outs Air | 0 … 100 | 50 (0.5) | %, linear; DSP uses `round(p/5)` of 21 steps | OUTS | MPC2000 only (ignored at MPC3000). 50 % is weight 0.5, the nominal setting. |
| 39 | `meters` | Meters | Off / On | On (1.0) | bool | screen | Live displays and Scene clock on/off. Never changes the audio. |
| 40 | `gain_meter` | Gain Meter | −40 … +40 | 0 (0.5) | dB; display | read-out | SHAPER gain now. Read-only. |
| 41 | `gain_hold` | Gain Hold | −40 … +40 | 0 (0.5) | dB; display | read-out | Largest recent boost or cut, held 1 s, then 30 dB/s back. Read-only. |
| 42 | `hit` | Hit | 0 … 1 | 0 (0.0) | display | read-out | Transient flash; shown as %. Read-only. |
| 43 | `in_level` | In Level | −60 … +6 | −60 (0.0) | dB; display | read-out | Post-Input peak, falls 20 dB/s. Read-only. |
| 44 | `in_hold` | In Hold | −60 … +6 | −60 (0.0) | dB; display | read-out | Peak hold 1.5 s, then 20 dB/s. Read-only. |
| 45 | `out_level` | Out Level | −60 … +6 | −60 (0.0) | dB; display | read-out | Post-Output peak. Read-only. |
| 46 | `out_hold` | Out Hold | −60 … +6 | −60 (0.0) | dB; display | read-out | Read-only. |
| 47 | `dn_harm_meter` | Bass Level | −60 … 0 | −60 (0.0) | dB; display | read-out | Peak of the added bass harmonics, falls 24 dB/s. Read-only. |
| 48 | `dn_excite_meter` | Exc Level | −60 … 0 | −60 (0.0) | dB; display | read-out | Peak of the exciter's added signal, falls 24 dB/s. Read-only. |
| 49 | `dn_body_gr` | Mid GR | 0 … 6 | 0 (0.0) | dB of reduction; display | read-out | Mid compressor GR (at most 4 dB), falls 30 dB/s. Read-only. |
| 50 | `dn_out_gr` | Clip GR | 0 … 24 | 0 (0.0) | dB of reduction; display | read-out | Clipper (Clip mode) or limiter (Limit mode) GR, falls 30 dB/s. Read-only. |
| 51 | `monitor` | Monitor | 0 … 1 | 0 (0.0) | display; 0 = "-", 1 = "Shaper Listen" | read-out | Header tag code (`monitor::tagCode`). Read-only. |
| 52 | `monitor_clear` | Monitor Off | Off / On | Off (0.0) | bool, momentary | plugin | Rising edge: Det Listen off, then itself back to Off. Automatable in the code; screen-only use. |
| 53 | `anim` | Anim | 0 … 15 | 0 (0.0) | display | read-out | Added 1.0.1; not written since 1.1.0 (stays 0). Read-only, screen-hidden. |
| 54 | `scene` | Scene | 0 … 19 | 16 (0.842105) | display | read-out | Added 1.1.0: the windows' frame (Scene clock). Read-only, screen-hidden (drives film strips only). |

Count: 55 parameters, matching `host_sim … dump` (indices 0–54) and `kNumParams`.

### Value text

The parameters have no unit label; `formatValue()` ([Azoth.cpp:377](../../Azoth/src/Azoth.cpp#L377)) puts the unit in the text. A port must reproduce it (the helpers are in `params/module_params.h`, see [module-bindings.md](../dsp/module-bindings.md)).

| Parameters | Text |
|---|---|
| Output, Input, Shaper Trim, Gain Meter, Gain Hold, Harm Input, Clip Drive, Harm Output | `\|p\| < 0.05` → `"0.0 dB"`, else `"%+.1f dB"` |
| Mix, Att Sens, Sus Sens, Exciter, Presence | `"%.0f %"` |
| Ceiling | `p > −0.05` → `"0.0 dB"`, else `"%.1f dB"` |
| Attack, Sustain | `v = lround(p)`; `v == 0` → `"0 %"`, else `"%+.0f %"` |
| Att Duration, Sus Duration | `p < 9.95` → `"%.1f ms"`, else `"%.0f ms"` |
| Det HPF | `p < 20.5` → `"Off"`, else `"%.0f Hz"` |
| Det LPF | `p > 19900` → `"Off"`, else `"%.1f kHz"` of `p/1000` |
| Ratio Exp | `"%.2f"` |
| Bass Amount, Mid Comp, Exc Width | `"%.0f %"` of `5·p` |
| Exc Attack | `"%.1f ms"` of `0.5·p` |
| High Shelf | `p < 0.02` → `"0.0 dB"`, else `"+%.1f dB"` of `0.258·p` (so 0.02 ≤ p < 0.194 reads `"+0.0 dB"`) |
| Bass In, Mid In, Exciter In, High In | `p ≥ 0.5` → `"In"`, else `"Out"` |
| Outs Air | `"%.0f %"` of `5·lround(p/5)` |
| In/Out Level and Hold, Bass Level, Exc Level | `p ≤ −59.95` → `"-inf dB"`, else `"%.1f dB"` |
| Hit | `"%.0f %"` of `100·p` |
| Mid GR, Clip GR | `p < 0.05` → `"0.0 dB"`, else `"-%.1f dB"` |
| Monitor | `"-"` or `"Shaper Listen"` (`monitor::tagText`) |
| all others | framework default: bool `"On"`/`"Off"`, choice label, float `"%.1f"` (Anim, Scene) |

## Modules

| Module | Doc | Header | How Azoth wires it |
|---|---|---|---|
| SHAPER | [transient-shaper.md](../dsp/transient-shaper.md) | `AuxioxModules/dsp/transient_shaper.h` | `ShaperSettings` from #4–#18 and Shaper Trim; `mix` fixed at 100 (the chain's Mix replaces it); `process(L, R or nullptr, n)` on the post-Input signal. The module has no power switch: Azoth runs it always and crossfades it against its input over 30 ms (#3). Its per-call gain extremes feed the gain meter. |
| HARMONICS | [densify.md](../dsp/densify.md) | `AuxioxModules/dsp/densify.h` | `DensifySettings` from #19–#35 (`enabled` = Harmonics). The module does its own 30 ms power crossfade and stays a 64-sample delay when off. `takeStats()` once per `process()` call feeds #47–#50. |
| OUTS | [output-colour.md](../dsp/output-colour.md) | `AuxioxModules/dsp/output_colour.h` | `setTarget(Outs, Outs Model, Outs Air)`. The module crossfades every change over 30 ms and stays a 31-sample delay when off. |
| Meters | [meters.md](../dsp/meters.md) | `AuxioxModules/dsp/meters.h` | `PeakMeter` for In/Out (floor −60 dB, 20 dB/s fall, hold 1.5 s then 20 dB/s), Bass/Exc Level (24 dB/s, no hold), Mid/Clip GR (floor 0, 30 dB/s); `HitDetector` on 64-sample post-Input peaks; `GainHold` on the gain meter. Display only. |
| Display publisher, Scene clock, monitor tag, value text | [module-bindings.md](../dsp/module-bindings.md) | `AuxioxModules/params/display_publisher.h`, `params/module_params.h` | `DisplayPublisher<11>`, `ReadOut` (Monitor), `FrameClock` (Anim, not ticked), `SceneClock` (Scene), `displayParam`, `monitor::*`, `text::*`. Display only. |

Azoth uses no other suite module (no filter, eq, comp, enhancer, limit, echo, amount, distortion, console, tape or vinyl).

Plugin-level DSP that lives in Azoth.cpp and not in a module: the Input, Mix and Output ramps, the 95-sample dry delay, the SHAPER power crossfade and the gain meter (all described under [Signal flow](#signal-flow)).

## Programs

Every program starts from the defaults and changes only the listed parameters ([Azoth.cpp:655](../../Azoth/src/Azoth.cpp#L655)). Values are plain; choices are given by label with their index. Loading a program sets every parameter (through `set(plain)`) and makes the framework call `reset()` before the next block, which clears all DSP state.

| # | Name | Non-default values |
|---|---|---|
| 0 | Init | none: SHAPER on at its neutral defaults (Attack 0, Sustain 0, Ceil Mode Off), HARMONICS and OUTS off. Output is the input delayed by 95 samples, bit-exact (measured). |
| 1 | Drum Punch | Shaper Trim −4 dB; Attack +40 %; Att Shape Sharp (0); Sustain −20 %; Sus Sens 60; Ceil Mode Limit (2); Outs On |
| 2 | Snare Crack | Shaper Trim −8 dB; Attack +60 %; Att Sens 55; Att Duration 5 ms; Att Shape Sharp (0); Sustain −30 %; Sus Sens 60; Sus Duration 150 ms; Sus Shape Curved (1); Ceil Mode Limit (2); Det HPF 150 Hz |
| 3 | Tight Kick | Shaper Trim −3 dB; Attack +35 %; Att Duration 15 ms; Sustain −60 %; Sus Sens 60; Sus Duration 120 ms; Sus Shape Curved (1); Ceil Mode Limit (2); Det HPF 20 Hz (= Off) |
| 4 | Soft Hits | Shaper Trim +2 dB; Attack −60 %; Att Duration 20 ms; Att Shape Round (2); Sustain +15 %; Sus Sens 50; Sus Duration 300 ms; Sus Shape Soft (2) |
| 5 | Harmonic Kick | Harmonics On; Bass Freq D#2 78 Hz (13); Bass Amount 20; Mid Comp 4; Clip Drive 3.7 dB; Harm Output −3 dB; Clip Mode Limit (1); Exciter In Out; High In Out |
| 6 | Parallel Smash | Mix 50 %; Shaper Trim −6 dB; Attack +100 %; Att Sens 65; Att Duration 10 ms; Att Shape Sharp (0); Sustain +30 %; Sus Sens 50; Sus Duration 300 ms; Ceil Mode Limit (2); Ceiling −0.5 dB; Det HPF 80 Hz; Ratio Exp 1.5; Outs On; Outs Model MPC3000 (1) |
| 7 | Full Chain | Shaper Trim −4 dB; Attack +40 %; Att Shape Sharp (0); Sustain −20 %; Sus Sens 60; Harmonics On; Bass Freq B1 62 Hz (9); Bass Amount 10; Exciter 55.6; Presence 35.1; Exc Attack 5.4 (2.7 ms); High Shelf 1.5; Exc Width 6.9; Clip Drive 8.1 dB; Clip Mode Limit (1); Outs On |

Program 5 is DENSIFY's original "Kick 1" setting. Program 7's HARMONICS values are its original "Master Punch" setting except Clip Mode, which is Limit here instead of Clip (0).

## MPC Sample Knob FX

From [plugin.json](../../Azoth/plugin.json) (`shortName` `"Azoth"`). On the MPC Sample these six are the plugin's entire UI; HARMONICS and OUTS stay at their Init state (off) there.

| Knob | Plain | SHIFT |
|---|---|---|
| 1 | #4 Attack, label `Attack` | #5 Att Sens, label `Att Sens` |
| 2 | #8 Sustain, label `Sustain` | #6 Att Duration, label `Att Dur` |
| 3 | #1 Mix, label `Mix` | #10 Sus Duration, label `Sus Dur` |

The mapping is as permanent as the parameter order.

## Screens

Suite-wide rules (grid, accent, chrome, type, windows) are in [design-language.md](../ui/design-language.md); this section gives what is specific to Azoth. Sources: [ui/make_skin.py](../../Azoth/ui/make_skin.py), the generated `skins/TUI.json` and `skins/Q-Links.json`, the shared kit `AuxioxModules/ui/` (`skin_kit.py`, `stories.py`, `pixel_art.py`), the README screen map and [DESIGN.md](../../DESIGN.md).

### Language

| Item | Azoth |
|---|---|
| Family | `AZOTH` (`skin_kit.FAMILIES`): verdigris, "the alchemist's metals"; family deep tone `#0e2e26` (14, 46, 38) |
| Accent (on, active, measured) | verdigris `#3cc48e`. The kit draws in the brand violet (`#a020f0`) and turns every violet-band colour to this hue when the skin is saved (`use_pixel_look`, `rehue_*`), so the accent lands exactly on `#3cc48e` and its shades and plum greys become verdigris tones. Knob value arcs use the family hue directly (`knob_accent`: `#3cc48e`, light `#a0e8c8`). |
| Module shades | SHAPER lime `#a6d93a` (light `#d6f296`); HARMONICS verdigris `#3cc48e` (light `#a0e8c8`); OUTS mint `#3fd9c4` (light `#a6f0e6`). Panel title plates carry a rule in their module's shade. |
| Monitor | magenta `#ff3d9a` (the LISTEN key and the header tag) |
| Page background colour | `#0c1410` under the per-page background image (`bg_<page>.png`) |
| Look | the suite's pixel look: 8-bit knobs (33-frame film strips, so a bipolar knob has an exact centre frame), 8-bit chrome (pixel frames, keys with square lamps, LED-block meters; `retro.py`), 8-bit value glyphs on small knobs (72 × 44 px, 17 frames, `_off` variants while their module or section is off). Baked words in Silkscreen and Press Start 2P; live values in Titillium Web (drawn by the MPC). |
| World | a verdigris marsh by night under the moon, the alembic tower, the alchemist with a flask of mercury; the dog is a husky (`pixel_art.WORLDS["AZOTH"]`, `stories.WORLD_DOG`) |

### Geometry

Screen 1280 × 628 px. Header 0–60. Live strip at (16, 68, 1248, 88). Four panels at x = 16, 332, 648, 964, y = 164, each 300 × 456: a 44 px title band, then three rows at y = 208 (138 px, a 120 px large knob), 346 and 483 (137 px each, 76 px small knobs, segment switches or keys). Each panel is one Q-Link column; the fourth Q-Link row is left free.

**Q-Links** (`Q-Links.json`, every page `"Bank Direction": "Column"`): in screen mode, row 1 of columns 1–4 is Q-Links 13–16, row 2 is 9–12, row 3 is 5–8; Q-Links 1–4 (the free row) are unassigned. In program mode Q-Links 1–16 map to parameters 0–15. In the tables below, "touch" marks a control with no Q-Link.

### Header (every page)

Left to right: the cream nameplate `AZOTH` at (16, 10, h 40); `AUXIOX` in the accent's light tone; the page row (the key's pages side by side, the current one lit and underlined: `MAIN`; `SHAPER` and `DETECTOR`; `HARMONICS` and `EXCITER`; `OUTS`); the monitor tag at (606, 15, 172, 30), a 2-frame strip on Monitor (#51) that shows `SHAPER LISTEN` in magenta while LISTEN is heard, with a 44 px tap target on Monitor Off (#52, reset at gesture end); the IN and OUT meters (MPC Meter widgets at (816, 14) and (816, 36), 154 × 10, on In Level/In Hold and Out Level/Out Hold), the `METERS` switch (#39) at (984, 8, 90, 44), and on module pages the module's power switch at (1084, 8, 180, 44) naming its module (`SHAPER ON` / `SHAPER OFF`, `HARMONICS …`, `OUTS …`). MAIN has no header power switch.

### Keys and pages

Four function keys in signal order: MAIN (fnKey 0); SHAPER (fnKey 1: SHAPER, press again for DETECTOR); HARMONICS (fnKey 2: HARMONICS, press again for EXCITER); OUTS (fnKey 3). A panel repeated on a key's second page keeps its column (SHAPE and MIX · LEVEL on both SHAPER pages, MID · HIGH and CLIPPER on both HARMONICS pages), so its Q-Links stay put. Panels marked "(module)" grey out with an armed twin while that module is off; panels marked "(section X)" grey out while section switch X is Out. MIX · LEVEL never greys.

**MAIN** (strip: the chain; 11 Q-Links)

| Row | Col 1: SHAPER (module) | Col 2: HARMONICS (module) | Col 3: OUTS (module) | Col 4: MIX · LEVEL |
|---|---|---|---|---|
| 1 | ATTACK AMOUNT: Attack #4, large, bipolar | BASS: Bass Amount #22, large | AIR: Outs Air #38, large; replaced by the text `MPC2000 ONLY` while Outs Model is MPC3000 | MIX: Mix #1, large |
| 2 | SUSTAIN AMOUNT: Sustain #8, small, bipolar | EXCITER: Exciter #27, small | MODEL: Outs Model #37, 2-segment | INPUT: Input #2, small, bipolar |
| 3 | SUSTAIN DURATION: Sus Duration #10, small | CLIP DRIVE: Clip Drive #33, small | window: fireflies (knob window on AIR); no Q-Link | OUTPUT: Output #0, small, bipolar |

Strip: three chain blocks `SHAPER › HARMONICS › OUTS` at (32, 84), (343, 84), (654, 84), each 285 × 56; each block is its module's power switch (#3, #19, #36; lit = on, tap to switch). Over column 4 the strip ends in a window with the husky under the marsh sky.

**SHAPER** (strip: shaper; 12 Q-Links)

| Row | Col 1: ATTACK | Col 2: SUSTAIN | Col 3: SHAPE | Col 4: MIX · LEVEL |
|---|---|---|---|---|
| 1 | AMOUNT: Attack #4, large, bipolar | AMOUNT: Sustain #8, large, bipolar | ATTACK SHAPE: Att Shape #7, 3-segment | MIX: Mix #1, large |
| 2 | SENSITIVITY: Att Sens #5, small | SENSITIVITY: Sus Sens #9, small | SUSTAIN SHAPE: Sus Shape #11, 3-segment | INPUT: Input #2, small, bipolar |
| 3 | DURATION: Att Duration #6, small | DURATION: Sus Duration #10, small | RATIO EXPONENT: Ratio Exp #15, small | OUTPUT: Output #0, small, bipolar |

**DETECTOR** (strip: shaper; 11 Q-Links)

| Row | Col 1: DETECTOR | Col 2: TRIM · CEILING | Col 3: SHAPE | Col 4: MIX · LEVEL |
|---|---|---|---|---|
| 1 | HIGH-PASS: Det HPF #16, small | TRIM: Shaper Trim #12, small, bipolar | ATTACK SHAPE: Att Shape #7 | MIX: Mix #1, large |
| 2 | LOW-PASS: Det LPF #17, small | CEILING MODE: Ceil Mode #13, 3-segment | SUSTAIN SHAPE: Sus Shape #11 | INPUT: Input #2 |
| 3 | LISTEN: Det Listen #18, key in the monitor tone (magenta); touch | CEILING: Ceiling #14, small; greys at Ceil Mode Off; its value drawn as a dot (position) | RATIO EXPONENT: Ratio Exp #15 | OUTPUT: Output #0 |

**HARMONICS** (strip: activity; 11 Q-Links)

| Row | Col 1: BASS (section Bass In) | Col 2: EXCITER (section Exciter In) | Col 3: MID · HIGH | Col 4: CLIPPER |
|---|---|---|---|---|
| 1 | AMOUNT: Bass Amount #22, large | AMOUNT: Exciter #27, large | MID COMP: Mid Comp #25, large (section Mid In) | DRIVE: Clip Drive #33, large |
| 2 | FREQUENCY: Bass Freq #23, small knob with a menu | PRESENCE: Presence #28, small | HIGH SHELF: High Shelf #32, small (section High In) | MODE: Clip Mode #34, 2-segment |
| 3 | BASS IN: Bass In #21, key (Q-Link 5) | EXCITER IN: Exciter In #26, key (Q-Link 6) | MID IN · HIGH IN: #24 and #31, two keys side by side; touch | HARM OUTPUT: Harm Output #35, small |

**EXCITER** (strip: activity; 9 Q-Links)

| Row | Col 1: HARMONICS | Col 2: EXCITER (section Exciter In) | Col 3: MID · HIGH | Col 4: CLIPPER |
|---|---|---|---|---|
| 1 | HARM INPUT: Harm Input #20, large, bipolar | AMOUNT: Exciter #27, large | as HARMONICS | as HARMONICS |
| 2 | window (rows 2–3): the alchemist at the alembic; no Q-Link | ATTACK: Exc Attack #29, small | as HARMONICS | as HARMONICS |
| 3 | (window) | WIDTH: Exc Width #30, small | MID IN · HIGH IN; touch | as HARMONICS |

**OUTS** (no strip; 5 Q-Links)

| Row | Col 1: AIR · MODEL (module) | Cols 2–3: RESPONSE | Col 4: MIX · LEVEL |
|---|---|---|---|
| 1 | AIR: Outs Air #38, large (`MPC2000 ONLY` at MPC3000) | the output stage's frequency response (no controls) | MIX: Mix #1 |
| 2 | MODEL: Outs Model #37, 2-segment | | INPUT: Input #2 |
| 3 | window: the husky howling at the moon; no Q-Link | | OUTPUT: Output #0 |

The RESPONSE panel spans columns 2–3 from y = 68 (it replaces the strip there; Q-Link bounds 332, 68, 616 × 552), with its plot at (388, 118, 524, 432). Frequency axis log, 20 Hz–20 kHz, labelled 20, 100, 1k, 10k, 20k. dB axis per model: MPC2000 +4 … −6 dB (2 dB grid), MPC3000 +4 … −16 dB (4 dB grid). The MPC2000 curve is an 11-frame film strip on Outs Air (0, 10, …, 100 %); the MPC3000 curve is one image. The curves are the left channel's full linear stage (FIR × bells × high-pass × makeup) computed by the skin generator (`skin_kit.response_2000/3000`), drawn in the accent with a soft fill to 0 dB. While OUTS is off the panel shows a flat grey 0 dB line on the model's grid. Above column 1 and column 4 the strip area holds two windows (fireflies on AIR; a flask on a burner).

### Live strips

| Strip | Pages | Contents |
|---|---|---|
| chain | MAIN | the three chain blocks (above) and the husky window over column 4 |
| shaper | SHAPER, DETECTOR | `SHAPE`: a picture of a hit at (28, 92, 404, 56), its attack part a 41-frame strip on Attack and its sustain part a 41-frame strip on Sustain (steps of 5 %), one pair per shape, drawn while the SHAPER is on. Then (METERS on): the `HIT` light (Hit #42, 8 frames) at (468, 84, 44, 44); `GAIN`, the Gain Meter #40 as text; a `CUT … BOOST` bar at (700, 98, 532, 18) on Gain Meter (81 frames, 1 dB per frame, showing −24 … +24 dB and pinned beyond) with a Gain Hold (#41) marker, scale −24 … +24 in 6 dB steps |
| activity | HARMONICS, EXCITER | one cell over each panel (METERS on): `BASS` Bass Level #47 (61 frames, −60 … 0 dB), `EXCITER` Exc Level #48 (61 frames, −60 … 0 dB), `MID COMP` Mid GR #49 (25 frames, 0 … −6 dB), `CLIPPER` Clip GR #50 (49 frames, 0 … −24 dB); each with caption, value text and an LED bar |

With METERS off the meters rest (their parameters are published at rest values once) and the windows stand still.

### Windows (stories and knob windows)

Every window is a pixel scene (`AuxioxModules/ui/stories.py`, `PLAN`). Moving parts are 20-frame film strips on Scene (#54); still poses are separate images shown while Scene is in HIT (8–15) or REST (16–19). Scene states: LOOP 0–7 while audio plays (6 fps), HIT 8–15 once at 8 fps on a transient, REST 16–19 after 2 s of silence (2 fps). All windows move only while METERS is on, and, where named, while their module is on.

| Page | Where | Scene | Moves while |
|---|---|---|---|
| MAIN | strip, over column 4 | the husky under the marsh sky: moving in LOOP, ears up on a hit, asleep in REST | METERS on |
| MAIN | OUTS panel, row 3 | fireflies over the marsh water (`s_fireflies`), a knob window on Outs Air | METERS, OUTS on, Outs Model MPC2000 |
| EXCITER | column 1, rows 2–3 | the alchemist at the alembic, facing the other way (`stage_with(st_alembic_boil, mirror=True)`); sparks fountain from the flask on a hit | METERS, HARMONICS on |
| OUTS | strip area over column 1 | fireflies (`s_fireflies`), a knob window on Outs Air | METERS, OUTS on, MPC2000 |
| OUTS | column 1, row 3 | the husky on a mound under the moon (`s_howl`): wags in LOOP, howls on a hit, curled asleep in REST | METERS, OUTS on |
| OUTS | strip area over column 4 | a flask on a burner (`s_flask`): bubbles in LOOP, boils over on a hit, burner out in REST | METERS, OUTS on |

**Knob windows** (`stories.KNOBS`): the fireflies follow Outs Air in 5 levels with 0, 3, 8, 15 and 25 flies (DESIGN.md, README 1.4.0). Level 0 is baked into the page background; levels 1–4 show while Outs Air's step of 101 is in 13–37, 38–62, 63–87, 88–100 (`RangedEnabling` on #38 in TUI.json). While OUTS is off or the model is MPC3000 the window shows level 0, a grey still. In REST the level stays, dim and still (1.4.1).

SHAPER, DETECTOR and HARMONICS have no windows. `stories.STAGES` still lists a frog (`st_frog`) for DETECTOR, but DETECTOR has had no free column since 1.4.0, and TUI.json has no Scene-bound item on those pages.

## MPC-specific behaviour a port must replace

| MPC behaviour | Where | What a desktop port should do |
|---|---|---|
| Read-only display parameters #40–#51 are written from the audio thread with `set()` + `notifyHostParameterChanged` (VST2 `audioMasterAutomate`), at most 25 times a second, only when a value moved a visible step, at most 8 notifications per update (`DisplayPublisher`), and #51 through `ReadOut` (tolerance 0.5). This is how the MPC redraws meters. | [Azoth.cpp:565](../../Azoth/src/Azoth.cpp#L565), [module-bindings.md](../dsp/module-bindings.md) | Never write host parameters from the audio thread. Compute the same values (same ballistics, see [meters.md](../dsp/meters.md)) into lock-free atomics and let the editor poll them. Keep the 55 entries in order for preset and state compatibility, flagged read-only, hidden and non-automatable (VST3 `kIsReadOnly`, CLAP `CLAP_PARAM_IS_READONLY`), or keep an index map if you drop them from the host list. |
| Scene (#54): the MPC ignores film-strip `animated` flags, so the plugin steps a read-only parameter (the `SceneClock`, ticked once per `process()` from the raw input's block peak, before Input, only while METERS is on). `reset()` adopts the saved frame. | [Azoth.cpp:290](../../Azoth/src/Azoth.cpp#L290), [Azoth.cpp:372](../../Azoth/src/Azoth.cpp#L372) | Drive the window animations from a UI timer. If you want the same reactions (LOOP, HIT on transients, REST after 2 s of silence), run `SceneClock`'s logic on the UI side from an atomic block peak. The audio never depends on it. |
| Anim (#53): a `FrameClock` parameter from 1.0.1; not ticked since 1.1.0 and always 0. | [Azoth.cpp:226](../../Azoth/src/Azoth.cpp#L226) | Keep as an inert read-only entry (for state compatibility) or drop it. |
| Meters (#39) exists to save the MPC's screen-thread CPU; it stops the meters and the Scene clock and never changes the audio. | [Azoth.cpp:528](../../Azoth/src/Azoth.cpp#L528) | Keep as a UI preference or ignore. |
| Monitor (#51) and Monitor Off (#52): the header tag's code, and a momentary "clear" parameter the plugin resets itself from the audio thread (`monitor::switchOff` writes #18 and #52 and notifies the host). | [Azoth.cpp:462](../../Azoth/src/Azoth.cpp#L462) | Show the tag from Det Listen's state; implement "clear" as a UI button that sets Det Listen to Off through the host parameter API (with begin/end gesture) on the message thread. Keep #52 as an inert entry. |
| Parameter 0 is nudged by the MPC host to 1.0 or 0.0 and straight back on every prepare (a VST2 host quirk for plugins without a native editor). That is why Output (harmless, ramped) is index 0. | SDK `docs/host-contract.md` | Nothing to replace; keep Output at index 0 for state compatibility. |
| `formatValue()` text carries the units because the MPC shows no unit label. There is no text-to-value parsing. | [Value text](#value-text) | Reproduce the value text exactly; add text-to-value parsing (absent on the MPC). |
| Parameters are read once per `process()` call (latest value wins) and any change rebuilds every module's settings; processing runs in chunks of ≤ 512 samples. | [Parameter handling](#parameter-handling) | Keep block-rate semantics for null tests. Sample-accurate automation (splitting blocks) is possible but will not null against the MPC build. |
| Latency 95 samples, constant; tail 11025 samples at every rate. | `makeInfo()` | Report 95 samples (not a time) to the host; report the tail as ≈ 0.25 s. |
| The framework sets flush-to-zero (x86: MXCSR FTZ + DAZ; ARM: FPCR/FPSCR FZ) around `process()`. | SDK `framework/mpc_plugin.h` `ScopedDenormalsOff` | Do the same (e.g. JUCE `ScopedNoDenormals`). HARMONICS' smoothers reach their exact targets, and its exact `≥ 1.0` / `≤ 0.0` paths, only with flush-to-zero. |
| The MPC runs at 44.1 kHz; the code is rate-generic. `prepare()` designs the OUTS FIRs and allocates temporary tables (not real-time). | [Azoth.cpp:244](../../Azoth/src/Azoth.cpp#L244) | Call `prepare()` from `prepareToPlay`/activation, off the audio thread. |
| A program load or state load triggers `reset()` before the next block: all DSP state, ramps and meters are cleared or snapped; the Scene clock adopts the loaded frame. | framework `setProgram`, `internalLoadState` | Decide per format; to match the MPC, reset DSP state on preset change. |
| State chunk: `"MPCP"`, version 2, then per parameter `id`, plain and normalised float. On load, the normalised value is used if it round-trips to the plain value, else the plain value. | SDK `framework/mpc_plugin.h` | Optional: import MPC states by id with the same rule. |
| UI: `TUI.json`, `Q-Links.json` and PNG film strips are MPC formats; per-page Q-Link maps and program-mode Q-Links 1–16 → params 0–15; the MPC Sample's 3 + 3 knobs. | `skins/`, plugin.json | Rebuild the UI from [Screens](#screens). Expose the Knob FX six as quick controls if the format has them. |
| `mpc::Param::toPlain` maps in float (e.g. Att Duration 8 ms reads 7.9999995 ms). The modules receive these exact plain values. | SDK `framework/mpc_plugin.h` | For bit-exact null tests, reproduce the float mapping. |

## Verification

What [tests/acceptance_test.cpp](../../Azoth/tests/acceptance_test.cpp) checks (built and run from the SDK root with the command in its header; 44 of 44 passed on 2026-11-30):

- The parameter list: 55 parameters; Anim at #53 and Scene at #54 (appended last, 0–19, default 16, read-only, no value text); unique ids; unique names of at most 12 characters; parameter 0 is Output at 0 dB; the Knob FX indices name Attack, Sustain, Mix, Att Sens, Att Duration, Sus Duration; #40–#51 not automatable.
- At 44.1 and 48 kHz: all modules off is an exact 95-sample delay; Mix 0 % with every module on hard is the dry signal, bit-exact and aligned; Mix 50 % with modules off has no comb filtering (difference 0.0); Mix 100 % equals SHAPER → HARMONICS → OUTS run by hand on the same plain values, bit-exact; Input +6 dB and Output −6 dB (errors ≤ 1.8e−7).
- LISTEN at Mix 0 % plays the detector (difference 0.502 from the dry signal); the tag reads `Shaper Listen`; the clear turns LISTEN off, resets itself and empties the tag; after the clear, Mix 0 % is exactly dry again; a saved Monitor Off does not act on load.
- Programs: 8; Init is the defaults; every other program changes something; Parallel Smash is Mix 50 % and MPC3000; Full Chain has all modules on and HARMONICS limiting; every program plays finite audio.
- The Meters switch never changes the audio; meters move when on and rest when off.
- Scene: REST (16–19) on silence, leaves REST with audio, integer frames only, at 44.1 and 48 kHz with random block sizes 32–512; Anim stays 0; with METERS off Scene stays 16.
- Random settings every block with random block sizes at 44.1, 48 and 96 kHz: finite output.
- CPU: 154 ns per stereo frame, all modules on (limit 1500 ns).

host_sim (`.sdk-tools/host_sim plugins/Azoth/build/native/azoth.dylib test`): 20 passed, 0 warnings, 0 failures (block sizes 32 and 512, parameter sweep, state round trip of all 55 parameters, in-place processing, silence, no NaN/denormals, timing 0.10 %).

Additional measurements made for this document with a scratch harness (not in the repository), at 44.1 kHz: the Init program's output equals the input delayed by 95 samples, bit-exact; the OUTS linear stage matches its target response within 0.005 dB for both models (see [output-colour.md](../dsp/output-colour.md#tests)); HARMONICS at its defaults gains 0.00 dB on a 1 kHz sine at −18 dBFS (see [densify.md](../dsp/densify.md#tests)).

For null-testing a port against the MPC build, see [sound-reference.md](../sound-reference.md): Azoth's reference renders are `reference/Azoth/00-init.wav` … `07-full-chain.wav` (one per program, from `reference/Azoth/input.wav`), with hashes in `reference/Azoth/manifest.json`; compare with `tools/reference/null_test.py` and an offset of −95 samples. The quickest anchors are the exact cases above: Init and all-modules-off must be a pure 95-sample delay, and Mix 0 % must be the dry signal delayed by 95 samples, at any setting.

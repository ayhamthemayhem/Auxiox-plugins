# Calcinator

Calcinator is the colour plugin of the Auxiox suite (Azoth, Calcinator, Athanor, Adept). It runs a stereo signal through four "old equipment" stages in the order the equipment sat: **DISTORT** (a character distortion, the amp or pedal at the source), **CONSOLE** (a console saturator with a two-stage multiband compander, the desk), **TAPE** (a ¼-inch tape machine) and **VINYL** (a record from cut to playback). Each stage has a power switch and its own Amount, and one global **AMOUNT** scales all four. At Init, TAPE and VINYL are on and DISTORT and CONSOLE are off, so the plugin colours the sound as soon as it is inserted. Its colour family runs from ember to ash: DISTORT ember, CONSOLE flame, TAPE rust, VINYL ash, with a red **cinder** accent (`#FA562C`).

Sources: [Calcinator.cpp](../../Calcinator/src/Calcinator.cpp) · [plugin.json](../../Calcinator/plugin.json) · [README](../../Calcinator/README.md) · [ui/make_skin.py](../../Calcinator/ui/make_skin.py) · [tests/acceptance_test.cpp](../../Calcinator/tests/acceptance_test.cpp)

## At a glance

| Item | Value |
|---|---|
| Name / vendor | `Calcinator` / `Auxiox` (`plugin.json` `name` / `manufacturer` = `PluginInfo` `name` / `vendor`) |
| uid / FourCC | `AIca`: `MPC_FOURCC('A','I','c','a')` = 1095328609 ([Calcinator.cpp:309](../../Calcinator/src/Calcinator.cpp#L309)) |
| Version | `plugin.json` `1.4.1`; `info.version` = `1401` (1.4.1.0) ([Calcinator.cpp:310](../../Calcinator/src/Calcinator.cpp#L310)) |
| Kind | Effect (`isInstrument = false`, `category` Effect, format VST2) |
| Channels | 2 in / 2 out. With one input the right channel is a copy of the left; with one output only the left is written ([Calcinator.cpp:204-209](../../Calcinator/src/Calcinator.cpp#L204)) |
| Latency | Sum of the four modules' latencies, constant whatever is on or off: **577** samples at 44.1 kHz (31 + 29 + 59 + 458), **621** at 48 kHz (31 + 29 + 64 + 497), 1040 at 88.2 kHz (23 + 0 + 118 + 899), 1128 at 96 kHz (23 + 0 + 128 + 977). Measured with the modules' `latency()` |
| Tail | `tailSamples = 44100` |
| Parameters | **131** (#0–#130); the `host_sim dump` reports 131 |
| Programs | 8 |
| CPU | 267 ns per stereo frame with all four modules on (acceptance test, desktop CPU, `-O2`); `host_sim` at Init: 0.51 % of a 128-frame block on average (desktop). The README estimates "about a fifth of an MPC One core" |
| State | Framework chunk `"MPCP"` (every parameter by id, plain + normalised) plus 8 extra bytes: `'C','L','C','1'` and DISTORT's random seed as a little-endian `uint32` ([Calcinator.cpp:252-264](../../Calcinator/src/Calcinator.cpp#L252)) |
| Licence | MIT |

## Signal flow

```mermaid
flowchart LR
    IN(["in L, R"]) --> DRY["Mix dry ring<br/>delay = total latency"]
    IN --> IG["Input<br/>SmoothGain, 20 ms"]
    IG --> DS["DISTORT<br/>crossfade: Dist Amt x AMOUNT"]
    DS --> CN["CONSOLE<br/>crossfade: Console Amt x AMOUNT"]
    CN --> TP["TAPE<br/>crossfade: Tape Amt x AMOUNT"]
    TP --> VN["VINYL<br/>crossfade: Vinyl Amt x AMOUNT"]
    VN --> WD["Width<br/>M/S, 0..2"]
    WD --> MX{"Mix<br/>20 ms"}
    DRY --> MX
    MX --> OG["Output<br/>SmoothGain, 20 ms"]
    OG --> OUT(["out L, R"])
    IN -.-> M1[/"IN peak, Scene clock"/]
    IG -.-> M2[/"Dist In Lvl"/]
    DS -.-> M3[/"Dist Out Lvl = Cons In Lvl"/]
    CN -.-> M4[/"Cons Out Lvl, Tape VU (RMS)"/]
    OG -.-> M5[/"OUT peak"/]
```

Processing runs in internal chunks of at most `kChunk = 512` frames inside each host call ([Calcinator.cpp:213-243](../../Calcinator/src/Calcinator.cpp#L213)). Per chunk, in this order:

1. **Copy in.** The input is copied to internal buffers `L_`, `R_` first, because the MPC processes in place. A missing right input is replaced by the left.
2. **IN meter tap** (only while METERS is on): the chunk's peak `max(|L|, |R|)`. This peak also feeds the Scene clock.
3. **Mix capture.** `mix_` (a `ModuleAmount` prepared with the *total* latency) stores the input in its delay ring. The global dry signal is therefore taken **before** Input.
4. **Input**: `SmoothGain`, `−24…+24 dB`, one-pole smoothing of the linear gain, 20 ms ([amount.h](../../AuxioxModules/dsp/amount.h)).
5. **DISTORT stage**: `amount_[mDist].capture` (the module's input, delayed by the module's latency) → `dist_.process` → `amount_[mDist].apply` (crossfade). Meters tap the level into (after Input) and out of this stage.
6. **CONSOLE stage**: the same capture / process / apply. "Cons In Lvl" is the DISTORT stage's output peak. After the stage, CONSOLE's output peak and the **Tape VU** sum of squares are taken. That sum of squares is the level going onto the tape, before TAPE's own Record Level.
7. **TAPE stage**: capture / process / apply.
8. **VINYL stage**: capture / process / apply.
9. **Width**: `StereoWidth`, `w = Width / 100` (0…2): `m = (L+R)/2`, `s = (L−R)/2 · w`, `L = m+s`, `R = m−s`. `w` is smoothed per sample (20 ms one-pole), and the stage is skipped while `w` and its target are exactly 1. Width acts only on the wet chain.
10. **Mix**: `out = dry + a·(wet − dry)`, with `a = Mix / 100` smoothed per sample (20 ms). The stage is skipped (bit-exact) while `a` and its target are 1.
11. **Output**: `SmoothGain`, `−24…+24 dB`, 20 ms. It applies to both wet and dry.
12. **Copy out**, then the **OUT meter tap** (peak, after Output).

After the chunk loop, `updateDisplays()` and the Scene clock run once per host call (see [MPC-specific behaviour](#mpc-specific-behaviour-a-port-must-replace)).

**The module Amount crossfade** (`ModuleAmount`, [amount.h](../../AuxioxModules/dsp/amount.h); details in [amount.md](../dsp/amount.md)):
- `out = dry + a·(wet − dry)`, where `dry` is the module's input delayed by that module's `latency()`.
- `a` moves per sample, `a ← t + (a − t)·exp(−1/(0.020·fs))`, and snaps to `t` when `|a − t| < 1e−5` at the end of a block.
- The target is `t_m = (Amt_m / 100) · (AMOUNT / 100)` ([Calcinator.cpp:417-419](../../Calcinator/src/Calcinator.cpp#L417)).
- At `a = t = 1` the module output passes untouched. At `a = 0` the output is the delayed input, bit-exact.
- The module still runs at Amount 0, so it still costs CPU.

**Power and latency.**
- Each module, when switched off, outputs its input delayed by its own `latency()`, bit-exact. The chain's latency is therefore constant.
- `info.latencySamples` is computed at construction by preparing throwaway modules at 44.1 kHz ([Calcinator.cpp:320-325](../../Calcinator/src/Calcinator.cpp#L320)).
- `prepare()` calls `setLatency(total)` when the rate gives a different sum ([Calcinator.cpp:176](../../Calcinator/src/Calcinator.cpp#L176)).

**When parameters reach the DSP** (`pollParameters`, [Calcinator.cpp:366-427](../../Calcinator/src/Calcinator.cpp#L366)):
- Runs once at the start of every host `process()` call, and in `prepare()` and `reset()`.
- It compares every non-display parameter's normalised value with the last one seen. A module gets a fresh `setSettings(<module>_params::settings(...))` only when one of its own parameters moved. The master-section targets are recomputed when any master parameter moved.
- Parameter changes therefore land at host-block boundaries; the modules smooth them internally.
- `reset()` (after every program or state load) forces a full update, then resets every module, the Amount and Mix crossfades (they snap to their targets), and the gains.

## Parameters

Parameter **ids, their order and the uid `AIca` are permanent**. New parameters are appended at the end (Anim in 1.0.1, Dist Back in 1.0.3 and Scene in 1.1.0 were added this way). Saved projects are matched by id.

**Mapping** from the host's normalised value `n` (0…1) to the plain value, from `mpc::Param::toPlain` ([framework/mpc_plugin.h](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/framework/mpc_plugin.h)):

| Kind | Formula |
|---|---|
| `lin` | `plain = min + (max − min)·n` |
| `log` | `plain = min·(max/min)^n` |
| `int` | `plain = round(min + (max − min)·n)` |
| `bool` | `n ≥ 0.5` → On (1) |
| `choice` (N entries) | `index = clamp(lround(n·(N−1)), 0, N−1)` |

When the bindings read a parameter, a float field takes the plain value, an int or choice field `lround(plain)`, and a bool `plain ≥ 0.5`. "Default" gives the plain value, followed by the normalised default `n` from the dump. The binding tables in the module docs give each field's purpose.

Markers used in the notes:
- **RO**: read-only display, written by the plugin (`automatable = false`).
- **hidden**: on no screen page.
- **momentary**: acted on at the rising edge.
- **KFX**: MPC Sample Knob FX knob.

| # | id | name | range (plain) | default (plain) | unit / mapping | module | notes |
|---|---|---|---|---|---|---|---|
| 0 | `output` | Output | −24 … +24 | 0 (n 0.5) | dB, lin | master | Final level, after Mix. Parameter 0: the MPC nudges it on every prepare |
| 1 | `magnitude` | Amount | 0 … 100 | 100 (n 1) | %, lin | master | AMOUNT: multiplies every module's Amount. KFX knob 1 |
| 2 | `mix` | Mix | 0 … 100 | 100 (n 1) | %, lin | master | Whole chain against the latency-aligned dry (taken before Input). KFX knob 3 |
| 3 | `input` | Input | −24 … +24 | 0 (n 0.5) | dB, lin | master | Into the chain, after the dry tap |
| 4 | `width` | Width | 0 … 200 | 100 (n 0.5) | %, lin | master | 0 mono, 100 unchanged, 200 sides × 2; wet chain only |
| 5 | `dist_amt` | Dist Amt | 0 … 100 | 100 (n 1) | %, lin | master → DISTORT | DISTORT crossfade = Dist Amt × Amount |
| 6 | `console_amt` | Console Amt | 0 … 100 | 100 (n 1) | %, lin | master → CONSOLE | CONSOLE crossfade |
| 7 | `tape_amt` | Tape Amt | 0 … 100 | 100 (n 1) | %, lin | master → TAPE | TAPE crossfade |
| 8 | `vinyl_amt` | Vinyl Amt | 0 … 100 | 100 (n 1) | %, lin | master → VINYL | VINYL crossfade |
| 9 | `meters` | Meters | Off / On | On (n 1) | bool | master | Live displays and Scene clock only; never changes the audio (tested) |
| 10 | `ds_input` | Dist Input | −24 … +24 | 0 (n 0.5) | dB, lin | DISTORT | |
| 11 | `ds_output` | Dist Output | −24 … +24 | 0 (n 0.5) | dB, lin | DISTORT | |
| 12 | `ds_mix` | Dist Mix | 0 … 100 | 100 (n 1) | %, lin | DISTORT | **hidden** since 1.0.3 (Dist Amt is the blend); still active in the DSP |
| 13 | `ds_drive` | Dist Drive | −24 … +16 | 0 (n 0.6) | dB, lin | DISTORT | |
| 14 | `ds_char` | Dist Curve | 10 choices | SoftFold (0; n 0) | choice: SoftFold, WideSat, Gentle, Glitch, Squash, SineFold, HardClip, SqrFold, OctFuzz, Crusher | DISTORT | Character |
| 15 | `ds_density` | Dist Var | 0 … 100 | 25 (n 0.25) | %, lin | DISTORT | Density |
| 16 | `ds_random` | Dist Random | Off / On | Off (n 0) | bool | DISTORT | **momentary**: draws a new random curve |
| 17 | `ds_dd_link` | Var Link | Off / On | Off (n 0) | bool | DISTORT | Drive/Density link |
| 18 | `ds_hq` | Dist HQ | Off / On | Off (n 0) | bool | DISTORT | Oversampled shaper |
| 19 | `ds_temp` | Dist Tone | 0 … 100 | 0 (n 0) | %, lin | DISTORT | Temperature |
| 20 | `ds_dyn_amt` | Dyn Amount | 0 … 100 | 0 (n 0) | %, lin | DISTORT | Reads "Off" below 0.05 |
| 21 | `ds_dyn_thr` | Dyn Thresh | 0 … 100 | 100 (n 1) | %, lin | DISTORT | Text is a level in dB that depends on Dyn Mode ("−7.1 dB" at default) |
| 22 | `ds_dyn_dir` | Dyn Dir | Down / Up | Down (0; n 0) | choice | DISTORT | |
| 23 | `ds_dyn_mode` | Dyn Mode | Dyn / Rider | Dyn (0; n 0) | choice | DISTORT | |
| 24 | `ds_fb_level` | Osc Level | 0 … 100 | 100 (n 1) | %, lin | DISTORT | |
| 25 | `ds_fb_blend` | Osc Blend | 0 … 100 | 0 (n 0) | %, lin | DISTORT | Reads "Off" below 0.05 |
| 26 | `ds_fb_mode` | Osc Mode | Pitch / Freq | Pitch (0; n 0) | choice | DISTORT | |
| 27 | `ds_fb_lo_hz` | Osc Low Hz | 20 … 20000 | 65.41 (n 0.171538) | Hz, log | DISTORT | Freq mode |
| 28 | `ds_fb_hi_hz` | Osc High Hz | 20 … 20000 | 261.63 (n 0.372219) | Hz, log | DISTORT | Freq mode |
| 29 | `ds_fb_lo_note` | Osc Lo Note | 12 choices | C (0; n 0) | choice: C, C#, D, D#, E, F, F#, G, G#, A, A#, B | DISTORT | Pitch mode |
| 30 | `ds_fb_hi_note` | Osc Hi Note | 12 choices | C (0; n 0) | choice: as #29 | DISTORT | Pitch mode |
| 31 | `ds_fb_lo_oct` | Osc Lo Oct | 0 … 8 | 2 (n 0.25) | int | DISTORT | Text "Oct 2" |
| 32 | `ds_fb_hi_oct` | Osc Hi Oct | 0 … 8 | 4 (n 0.5) | int | DISTORT | |
| 33 | `ds_fb_link` | Osc Link | Off / On | Off (n 0) | bool | DISTORT | Low/High link |
| 34 | `ds_fb_speed` | Osc Speed | 0.1 … 100 | 50 (n 0.899657) | log | DISTORT | Shown with a "%" |
| 35 | `ds_fb_type` | Osc Type | Sine / Input | Sine (0; n 0) | choice | DISTORT | |
| 36 | `ds_sc_hp` | Dist SC HP | 5 … 22000 | 5 (n 0) | Hz, log | DISTORT | |
| 37 | `ds_sc_lp` | Dist SC LP | 5 … 22000 | 21000 (n 0.994455) | Hz, log | DISTORT | |
| 38 | `ds_sc_listen` | Dist Listen | Off / On | Off (n 0) | bool | DISTORT | Monitor source "Distort Listen" |
| 39 | `ds_fb_sync` | Osc Stereo | Off / Follow R / Follow L | Off (0; n 0) | choice | DISTORT | |
| 40 | `ds_eq_on` | Dist EQ On | Off / On | On (n 1) | bool | DISTORT | |
| 41 | `ds_eq_lo_db` | Dist Low dB | −12 … +12 | 0 (n 0.5) | dB, lin | DISTORT | |
| 42 | `ds_eq_lo_hz` | Dist Low Hz | 60 … 550 | 125 (n 0.331277) | Hz, log | DISTORT | |
| 43 | `ds_eq_lo_q` | Dist Low Q | 0.5 … 100 | 2.5 (n 0.303764) | log | DISTORT | |
| 44 | `ds_eq_mid_db` | Dist Mid dB | −12 … +12 | 0 (n 0.5) | dB, lin | DISTORT | |
| 45 | `ds_eq_mid_hz` | Dist Mid Hz | 800 … 2500 | 1000 (n 0.195837) | Hz, log | DISTORT | |
| 46 | `ds_eq_mid_q` | Dist Mid Q | 0.5 … 100 | 2.5 (n 0.303764) | log | DISTORT | |
| 47 | `ds_eq_hi_db` | Dist High dB | −12 … +12 | 0 (n 0.5) | dB, lin | DISTORT | |
| 48 | `ds_eq_hi_hz` | Dist High Hz | 3000 … 11000 | 5000 (n 0.39316) | Hz, log | DISTORT | |
| 49 | `ds_eq_hi_q` | Dist High Q | 0.5 … 100 | 2.5 (n 0.303764) | log | DISTORT | |
| 50 | `ds_st_mode` | Dist Stereo | Stereo / Mid / Side | Stereo (0; n 0) | choice | DISTORT | |
| 51 | `ds_ms_gain` | Dist M/S In | −24 … +24 | 0 (n 0.5) | dB, lin | DISTORT | |
| 52 | `dist_on` | Dist On | Off / On | Off (n 0) | bool | DISTORT | Power |
| 53 | `cn_in` | Cons Input | −24 … +24 | 0 (n 0.5) | dB, lin | CONSOLE | |
| 54 | `cn_out` | Cons Output | −24 … +24 | 0 (n 0.5) | dB, lin | CONSOLE | |
| 55 | `cn_stmode` | Cons Stereo | Stereo / Mid / Side | Stereo (0; n 0) | choice | CONSOLE | |
| 56 | `cn_msgain` | Cons M/S In | −24 … +24 | 0 (n 0.5) | dB, lin | CONSOLE | |
| 57 | `cn_pre_on` | Pre EQ On | Off / On | On (n 1) | bool | CONSOLE | |
| 58 | `cn_pre_lo` | Pre Low | −36 … +36 | 0 (n 0.5) | dB, lin | CONSOLE | Low shelf, 200 Hz |
| 59 | `cn_pre_bell` | Pre Bell | −18 … +18 | 0 (n 0.5) | dB, lin | CONSOLE | |
| 60 | `cn_pre_freq` | Pre Freq | 40 … 10000 | 740 (n 0.528442) | Hz, log | CONSOLE | |
| 61 | `cn_pre_q` | Pre Q | 0.5 … 100 | 4.05 (n 0.394817) | log | CONSOLE | |
| 62 | `cn_pre_hi` | Pre High | −36 … +36 | 0 (n 0.5) | dB, lin | CONSOLE | High shelf, 2550 Hz |
| 63 | `cn_ratio` | Cons Ratio | 1 … 4 | 2.0 (n 0.333333) | lin | CONSOLE | Continuous float. Text "2.0:1". `host_sim` lists 31 "choices" only because it probes the display strings |
| 64 | `cn_lpband` | Cons LP Band | 4 choices | 80 Hz (0; n 0) | choice: 80 Hz, 160 Hz, 380 Hz, Off | CONSOLE | |
| 65 | `cn_hpband` | Cons HP Band | 4 choices | 3 kHz (0; n 0) | choice: 3 kHz, 1.5 kHz, 750 Hz, Off | CONSOLE | |
| 66 | `cn_flip` | Cons Flip | Off / On | Off (n 0) | bool | CONSOLE | |
| 67 | `cn_blend` | Cons Blend | 0 … 100 | 100 (n 1) | %, lin | CONSOLE | |
| 68 | `cn_sat` | Cons Sat | Iron / Valve / Off | Iron (0; n 0) | choice | CONSOLE | Saturator model A / B / Off |
| 69 | `cn_drive` | Cons Drive | 0 … 100 | 50 (n 0.5) | %, lin | CONSOLE | Saturator Gain |
| 70 | `cn_post_on` | Post EQ On | Off / On | On (n 1) | bool | CONSOLE | |
| 71 | `cn_post_lo` | Post Low | −36 … +36 | 0 (n 0.5) | dB, lin | CONSOLE | |
| 72 | `cn_post_bell` | Post Bell | −18 … +18 | 0 (n 0.5) | dB, lin | CONSOLE | |
| 73 | `cn_post_freq` | Post Freq | 40 … 10000 | 740 (n 0.528442) | Hz, log | CONSOLE | |
| 74 | `cn_post_q` | Post Q | 0.5 … 100 | 4.05 (n 0.394817) | log | CONSOLE | |
| 75 | `cn_post_hi` | Post High | −36 … +36 | 0 (n 0.5) | dB, lin | CONSOLE | |
| 76 | `cn_mix` | Cons Mix | 0 … 100 | 100 (n 1) | %, lin | CONSOLE | **hidden** since 1.0.3; still active |
| 77 | `console_on` | Console On | Off / On | Off (n 0) | bool | CONSOLE | Power |
| 78 | `tp_record` | Record Lvl | −18 … +18 | 0 (n 0.5) | dB, lin | TAPE | |
| 79 | `tp_playback` | Playback Lvl | −18 … +18 | 0 (n 0.5) | dB, lin | TAPE | |
| 80 | `tp_link` | Tape Link IO | Off / On | On (n 1) | bool | TAPE | LINK REC / PLAY |
| 81 | `tp_speed` | Tape IPS | 7.5 ips / 15 ips | 15 ips (1; n 1) | choice | TAPE | |
| 82 | `tp_bias` | Tape Bias | Nominal / Over | Over (1; n 1) | choice | TAPE | |
| 83 | `tp_monitor` | Tape Monitor | Input / Repro | Repro (1; n 1) | choice | TAPE | |
| 84 | `tp_flux` | Tape Flux | 0 … 100 | 25 (n 0.25) | lin | TAPE | Shown in nWb/m ("185 nWb/m" at default). KFX SHIFT 2 |
| 85 | `tp_wow` | Tape Wow | 0 … 100 | 50 (n 0.5) | lin | TAPE | Reads "NOMINAL" at 50 |
| 86 | `tp_noise` | Tape Noise | −41 … 0 | 0 (n 1) | dB, lin | TAPE | ≤ −40 reads Off. KFX SHIFT 3 ("Hiss") |
| 87 | `tp_emphasis` | Tape EQ | CCIR / NAB | NAB (1; n 1) | choice | TAPE | |
| 88 | `tp_analog` | Tape THD | Off / On | On (n 1) | bool | TAPE | |
| 89 | `tp_spread` | Tape Spread | 0 … 0.1 | 0.01 (n 0.1) | lin | TAPE | **hidden** (automatable). Shown × 100 as "1.0 %" |
| 90 | `tp_mains` | Tape Mains | 60 Hz / 50 Hz | 60 Hz (0; n 0) | choice | TAPE | |
| 91 | `tape_on` | Tape On | Off / On | **On** (n 1) | bool | TAPE | Power. Calcinator's default is On; the binding's own default is Off |
| 92 | `vn_type` | Disc Type | Lacquer / Pressed | Lacquer (0; n 0) | choice | VINYL | |
| 93 | `vn_turntable` | Turntable | Studio / DJ | Studio (0; n 0) | choice | VINYL | |
| 94 | `vn_cartridge` | Cartridge | MM / MC / DJ Sph | MM (0; n 0) | choice | VINYL | The screen labels DJ Sph "CONICAL" |
| 95 | `vn_tonearm` | Tonearm | 0 … 100 | 0 (n 0) | %, lin | VINYL | Outer to inner groove |
| 96 | `vn_noise` | Vinyl Noise | 0 … 100 | 50 (n 0.5) | %, lin | VINYL | 0 reads Off |
| 97 | `vn_crackle` | Crackle | 0 … 100 | 0 (n 0) | %, lin | VINYL | 0 reads Off. KFX knob 2 |
| 98 | `vn_density` | Crackle Rate | 0 … 100 | 20 (n 0.2) | %, lin | VINYL | 0 reads Off |
| 99 | `vn_wow_rate` | Wow Rate | 0 … 100 | 50 (n 0.5) | %, lin | VINYL | Reads "MODEL" at 50 |
| 100 | `vn_wow_depth` | Wow Depth | −50 … +50 | 0 (n 0.5) | %, lin | VINYL | "MODEL" at 0, "Off" at −50. KFX SHIFT 1 ("Wow") |
| 101 | `vn_flut_rate` | Flutter Rate | 0 … 100 | 50 (n 0.5) | %, lin | VINYL | "MODEL" at 50 |
| 102 | `vn_flut_depth` | Flutter Dpth | −50 … +50 | 0 (n 0.5) | %, lin | VINYL | "MODEL" at 0, "Off" at −50 |
| 103 | `vn_drive` | Vinyl Drive | 0 … 100 | 0 (n 0) | %, lin | VINYL | |
| 104 | `vn_in_gain` | Vinyl Input | −18 … +18 | 0 (n 0.5) | dB, lin | VINYL | |
| 105 | `vn_out_gain` | Vinyl Output | −18 … +18 | 0 (n 0.5) | dB, lin | VINYL | |
| 106 | `vn_link_io` | Vinyl Link | Off / On | On (n 1) | bool | VINYL | LINK IN / OUT |
| 107 | `vn_monitor` | Vinyl Mon | Full / Music / Noise / Crackle | Full (0; n 0) | choice | VINYL | Not Full = monitor source "Vinyl Listen". Screen labels ALL / MUSIC / NOISE / POPS |
| 108 | `vn_stop` | Vinyl Stop | Off / On | Off (n 0) | bool | VINYL | Platter stop. Monitor source "Vinyl Stop" |
| 109 | `vn_stop_time` | Spin-Down | 0.01 … 30000 | 995 (n 0.771612) | ms, log | VINYL | |
| 110 | `vn_hpf_on` | Rumble HPF | Off / On | On (n 1) | bool | VINYL | |
| 111 | `vn_hpf_freq` | Rumble Freq | 1 … 500 | 2 (n 0.111535) | Hz, log | VINYL | |
| 112 | `vinyl_on` | Vinyl On | Off / On | **On** (n 1) | bool | VINYL | Power. Calcinator's default is On; the binding's own default is Off |
| 113 | `in_level` | In Level | −60 … +6 | −60 (n 0) | dB, lin | display | **RO**. Input peak (before Input), ballistics below |
| 114 | `in_hold` | In Hold | −60 … +6 | −60 (n 0) | dB, lin | display | **RO** |
| 115 | `out_level` | Out Level | −60 … +6 | −60 (n 0) | dB, lin | display | **RO**. Output peak |
| 116 | `out_hold` | Out Hold | −60 … +6 | −60 (n 0) | dB, lin | display | **RO** |
| 117 | `dist_in_lvl` | Dist In Lvl | −60 … 0 | −60 (n 0) | dB, lin | display | **RO**. At rest while DISTORT is off |
| 118 | `dist_out_lvl` | Dist Out Lvl | −60 … 0 | −60 (n 0) | dB, lin | display | **RO** |
| 119 | `dist_dyn_gain` | Dyn Gain | −40 … +40 | 0 (n 0.5) | dB, lin | display | **RO**. DISTORT dynamics gain, lane 0 |
| 120 | `dist_osc_hz` | Osc Freq | 0 … 20000 | 0 (n 0) | Hz, lin | display | **RO**. Reads "Off" below 1 Hz |
| 121 | `cons_in_lvl` | Cons In Lvl | −60 … 0 | −60 (n 0) | dB, lin | display | **RO** |
| 122 | `cons_out_lvl` | Cons Out Lvl | −60 … 0 | −60 (n 0) | dB, lin | display | **RO** |
| 123 | `tape_vu` | Tape VU | −30 … +12 | −30 (n 0) | VU, lin | display | **RO**. "−inf VU" at the floor |
| 124 | `platter` | Platter | 0 … 100 | 100 (n 1) | %, lin | display | **RO**. Platter speed |
| 125 | `clicks` | Click Rate | 0 … 60 | 0 (n 0) | /s, lin | display | **RO**. `host_sim` lists 61 "choices" only because it probes the display strings |
| 126 | `monitor` | Monitor | 0 … 9 | 0 (n 0) | code, lin | display | **RO**. The header tag code; text "-" or the source name, "+1", "+2" |
| 127 | `monitor_clear` | Monitor Off | Off / On | Off (n 0) | bool | plugin | **momentary** (automatable): clears every listen and stop; the plugin resets it to Off |
| 128 | `anim` | Anim | 0 … 15 | 0 (n 0) | lin | display | **RO**, **hidden**. Added 1.0.1; not stepped since 1.1.0 and not referenced by the 1.4.1 skin. Kept for identity |
| 129 | `dist_back` | Dist Back | Off / On | Off (n 0) | bool | plugin → DISTORT | **momentary** (1.0.3): swaps DISTORT's curve with the one the last Randomize replaced |
| 130 | `scene` | Scene | 0 … 19 | 16 (n 0.842105) | frame, lin | display | **RO** (1.1.0): the frame of every story window. 0–7 LOOP, 8–15 HIT, 16–19 REST |

Display parameters (#113–#126, #128, #130) are `displayParam`s: linear floats with one decimal, not automatable ([module_params.h](../../AuxioxModules/params/module_params.h)). `pollParameters` skips them. Programs reset them to their defaults.

### Value text (`formatValue`, [Calcinator.cpp:266-301](../../Calcinator/src/Calcinator.cpp#L266))

| Parameters | Text |
|---|---|
| Output, Input | `signedDb`: "0.0 dB" when \|v\| < 0.05, else `"%+.1f dB"` |
| Amount, Mix, Width, the four module Amts, Platter | `"%.0f %"` |
| Meters, Monitor Off, Dist Back | Framework default: Off / On |
| Anim, Scene | Framework default: `"%.1f"` |
| DISTORT fields | `distortion_params::format` ([distortion.md](../dsp/distortion.md#settings-and-parameters)). Exception: **Dyn Thresh** uses `thresholdText(plain, Dyn Mode ≥ 0.5)`, the RIDER law's X3 when Dyn Mode is Rider, else the DYN law's X4 |
| CONSOLE fields | `console_params::format` ([console.md](../dsp/console.md#settings-and-parameters)) |
| TAPE fields | `tape_params::format(…, modelWords = true)`: Tape Wow reads "NOMINAL" at 50 ([tape.md](../dsp/tape.md)) |
| VINYL fields | `vinyl_params::format(…, modelWords = true)`: rates and depths read "MODEL" at the model setting ([vinyl.md](../dsp/vinyl.md)) |
| In/Out Level and Hold, Dist/Cons In/Out Lvl | "-inf dB" at ≤ −59.95, else `"%.1f dB"` |
| Dyn Gain | `signedDb` |
| Osc Freq | "Off" below 1, else `text::hz`: `"%.1f Hz"` below 99.95, `"%.0f Hz"` below 999.5, `"%.2f kHz"` below 9995, else `"%.1f kHz"` |
| Tape VU | "-inf VU" at ≤ −29.95, else `"%+.1f VU"` |
| Click Rate | `"%.0f /s"` |
| Monitor | `monitor::tagText`: code 0 → "-"; else source `(code−1) mod 3` + `" +k"` with `k = (code−1) div 3` |

## Modules

| Module | Doc | Calcinator params | Wiring |
|---|---|---|---|
| DISTORT | [distortion.md](../dsp/distortion.md) | #10–#52 (all 43 fields of `distortion_params`) | See below |
| CONSOLE | [console.md](../dsp/console.md) | #53–#77 (all 25 fields of `console_params`) | See below |
| TAPE | [tape.md](../dsp/tape.md) | #78–#91 (14 of `tape_params`' 18 fields) | See below |
| VINYL | [vinyl.md](../dsp/vinyl.md) | #92–#112 (all 21 fields of `vinyl_params`) | See below |
| Shared | [amount.md](../dsp/amount.md), [meters.md](../dsp/meters.md), [module-bindings.md](../dsp/module-bindings.md) | — | `ModuleAmount`, `SmoothGain`, `StereoWidth`, `PeakMeter`, `FieldMap` / `FieldReader`, the monitor tag, `DisplayPublisher`, `ReadOut`, `SceneClock`, `FrameClock` |

How each module is declared and driven:
- **Declaration.** Each module is declared through `declareWith` ([Calcinator.cpp:338-350](../../Calcinator/src/Calcinator.cpp#L338)): its binding's fields in the binding's own order, with Calcinator's default for the power switch.
- **Prepare.** Every module is prepared with `maxBlockSize = 512`.
- **Settings.** Each one receives `setSettings(<module>_params::settings(*this, map))` whenever one of its parameters moved.
- **Unmapped fields** keep the module's `Settings` struct default.

**DISTORT** (`CharacterDistortion`).
- Power default Off.
- Every field is bound. Dist Mix stays active although it is off the screen.
- **Randomize / Back**, plugin level ([Calcinator.cpp:392-404](../../Calcinator/src/Calcinator.cpp#L392)):
  - On the rising edge of `ds_random`, the current seed is remembered as `prevSeed_` before `setSettings` draws a new curve.
  - On the rising edge of `dist_back`, the module's seed and `prevSeed_` are swapped with `setRandomSeed`, so pressing BACK again returns.
- **Seed in the state.** The seed is saved in the extra state and applied in `reset()` after a state load, before the module's own `reset()`. After a load, BACK has nothing to go back to.
- **Displays:**
  - *Dyn Gain* is `dynGainDb(0)` (lane 0 only), clamped to ±40 dB and smoothed with a 50 ms one-pole per display update; 0 while DISTORT is off.
  - *Osc Freq* is `oscHz(0)` (lane 0) while DISTORT is on, else 0.

**CONSOLE** (`Console`).
- Power default Off.
- Every field is bound. Cons Mix stays active although it is off the screen.
- No plugin-level extras besides the level displays.

**TAPE** (`TapeMachine`).
- Power default **On**.
- **Echo fields not declared.** The four echo fields (`tp_dly_time`, `tp_dly_level`, `tp_dly_type`, `tp_dly_lp`) are not declared ([Calcinator.cpp:87](../../Calcinator/src/Calcinator.cpp#L87)), because the suite's delays live in Athanor. `TapeSettings` therefore keeps its defaults: `delayMs 133`, `delayLevel 0` (no echo), `delayType 0` (FeedBack), `lowPassHz 3500`. The acceptance test measures an impulse's energy after 100 ms at 1.24e−9 of the initial energy (no repeats).
- **Tape Link IO** (`tp_link`, default On) is TAPE's own DSP-level link: Record Level changes are compensated at the output (`TapeSettings::linkIO`). The screen does not move PLAYBACK.
- **Tape VU display.** The level going onto the tape, measured after CONSOLE's Amount stage and before TAPE:
  - `ms` = mean of `½(L² + R²)` over the host call.
  - `VU = 10·log10(ms) + 3.0103 + 18 + Record Lvl`, so 0 VU is a sine peaking at −18 dBFS, the tape's calibration.
  - Smoothed with a 300 ms one-pole per update, floored at −30 and capped at +12 for display. −30 while TAPE is off.

**VINYL** (`Vinyl`).
- Power default **On**.
- Every field is bound.
- **Vinyl Link** (`vn_link_io`, default On) is VINYL's DSP-level link: Output follows Input (`VinylSettings::linkIO`).
- **Platter display**: `100·platterSpeed()` while VINYL is on, else 0 (its rest value when METERS is off is 100).
- **Click Rate display**: the increase of `clickCount() + bedClickCount()` per second, smoothed over 0.5 s; 0 while VINYL is off.

**The header monitor tag** (`monitor` #126).
- **Sources**, in this order:
  - DISTORT Listen: `ds_sc_listen` while `dist_on`.
  - VINYL Listen: `vn_monitor ≠ Full` while `vinyl_on`.
  - VINYL Stop: `vn_stop` while `vinyl_on`.
- **Code**: `first + 3·(count − 1)`, where `first` is the 1-based index of the first active source. 0 means none.
- **Monitor Off** (#127). On its rising edge, `ds_sc_listen`, `vn_monitor` and `vn_stop` are set to 0, then `monitor_clear` itself. Each write is followed by a host notification. A Monitor Off saved as On does not act on load ([Calcinator.cpp:177](../../Calcinator/src/Calcinator.cpp#L177), [:187](../../Calcinator/src/Calcinator.cpp#L187)).

## Programs

Each program starts from the defaults (TAPE and VINYL on, everything else at its default) and lists only what it changes. Values are plain; choices are indices ([Calcinator.cpp:586-619](../../Calcinator/src/Calcinator.cpp#L586)). The last column is the reference render's peak / RMS of the full 7 s test signal, from [reference/Calcinator/manifest.json](../../reference/Calcinator/manifest.json) (see [sound-reference.md](../sound-reference.md)).

| # | Name | Non-default values | Ref. peak / RMS (dBFS) |
|---|---|---|---|
| 0 | Init | none | −7.44 / −18.78 |
| 1 | Clean Slate | `tape_on` 0, `vinyl_on` 0. Bit-transparent after 577 samples | −6.62 / −19.63 |
| 2 | Dusty Vinyl | `vn_crackle` 45, `vn_density` 35, `vn_noise` 60, `vn_wow_depth` 8, `vn_type` 1 (Pressed), `tp_flux` 35 | −7.90 / −18.80 |
| 3 | Cassette Deck | `tp_speed` 0 (7.5 ips), `tp_bias` 0 (Nominal), `tp_flux` 45, `tp_wow` 78, `tp_noise` −6 dB, `vinyl_on` 0, `width` 80, `output` +3 dB | −9.41 / −19.04 |
| 4 | Old 45 | `vn_type` 1 (Pressed), `vn_turntable` 1 (DJ), `vn_cartridge` 2 (DJ Sph), `vn_tonearm` 80, `vn_crackle` 60, `vn_density` 50, `vn_noise` 70, `vn_wow_depth` 15, `width` 60 | −6.03 / −18.93 |
| 5 | Warm Console | `console_on` 1, `cn_sat` 1 (Valve), `cn_drive` 60, `cn_in` −6 dB, `vinyl_on` 0 | −9.75 / −26.09 |
| 6 | Lo-Fi Radio | `dist_on` 1, `ds_char` 4 (Squash), `ds_drive` +4 dB, `dist_amt` 70, `console_on` 1, `cn_sat` 2 (Off), `cn_ratio` 1.0, `cn_post_lo` −24 dB, `cn_post_hi` −18 dB, `cn_post_bell` +6 dB, `cn_post_freq` 1500 Hz, `cn_post_q` 1, `vn_noise` 70, `vn_crackle` 20, `width` 20, `output` +2 dB | −6.64 / −22.29 |
| 7 | Crushed Sampler | `dist_on` 1, `ds_char` 9 (Crusher), `ds_density` 50, `ds_drive` +6 dB, `dist_amt` 65, `tp_speed` 0 (7.5 ips), `tp_flux` 55, `vinyl_on` 0, `output` +5 dB | −10.29 / −24.53 |

A program load sets every parameter, including the read-outs (Scene to 16). It then triggers `reset()` before the next block. After `reset()`, DISTORT's shaper start ramp holds its wet path silent for 10 ms and fades it in over 10 ms (see [distortion.md](../dsp/distortion.md#state-and-reset)).

## MPC Sample Knob FX

From [plugin.json](../../Calcinator/plugin.json) (`shortName` "Calcinator"):

| Knob | Normal | SHIFT |
|---|---|---|
| 1 | #1 Amount ("Amount") | #100 Wow Depth ("Wow") |
| 2 | #97 Crackle ("Crackle") | #84 Tape Flux ("Flux") |
| 3 | #2 Mix ("Mix") | #86 Tape Noise ("Hiss") |

TAPE and VINYL are on at Init, so all six knobs act on the MPC Sample, where there is no screen. The mapping is as permanent as the parameter order. It is a sensible default for a desktop "quick controls" row.

## Screens

The suite-wide rules (8-bit chrome, the 3-row grid, Q-Link rules, the accent rule, windows, type) are in [design-language.md](../ui/design-language.md). How to rebuild them on desktop is in [porting-the-ui.md](../ui/porting-the-ui.md). Everything below is generated by [make_skin.py](../../Calcinator/ui/make_skin.py) through the shared kit (`skin_kit.use_grid(3)`, `use_family("CALCINATOR")`, `knob_style="pixel"`).

**Colours** ([skin_kit.py FAMILIES / HUES](../../AuxioxModules/ui/skin_kit.py)):

| Role | Base | Light |
|---|---|---|
| Accent (CA_CINDER, hue 12: on / measured, chosen segments, lit keys) | `#FA562C` | `#FFAA88` |
| Family deep tone | `#3A140C` | |
| DISTORT (CA_EMBER) | `#FF5038` | `#FFAA96` |
| CONSOLE (CA_FLAME) | `#FF8A2C` | `#FFC48C` |
| TAPE (CA_RUST) | `#C65428` | `#ECA27A` |
| VINYL (CA_ASH) | `#A87860` | `#DEC2B2` |
| Monitor tag, LISTEN, STOP (suite monitor magenta) | `#FF3D9A` | |

The cinder accent is redder than the MPC's own orange Q-Link frame (hue 30), so the two stay apart.

**World** (`pixel_art.WORLDS["CALCINATOR"]`):
- Setting: an ember wasteland: a smouldering sky gradient, a low red sun, falling ash, cracked ash terrain with glowing cracks.
- Landmark: the bottle kiln with its smoke.
- Hero: the fire salamander.
- Dog: a German Shepherd x dachshund.
- Far props: cairn, cart, dead tree, anvil, bellows, amphora, grindstone, brazier.

**Keys and pages.** Five keys in signal order; the page order is the `TABS` list:

| Key | Pages (header row) | Header power switch |
|---|---|---|
| MAIN | MAIN | none |
| DISTORT | DIST · DYN · EQ (DIST EQ) · OSC · RANGE | Dist On, on all five pages |
| CONSOLE | CONSOLE · CONS EQ · SPLITS | Console On |
| TAPE | TAPE | Tape On |
| VINYL | VINYL · PLAYBACK · PLATTER | Vinyl On |

**Header** (every page):
- The CALCINATOR nameplate badge and the AUXIOX maker mark.
- The key's page row: the current page lit and underlined. Since 1.4.0 the row is in the pixel face.
- The pink monitor tag: `Monitor` #126, 10 frames. Tap it to clear (`Monitor Off` #127, reset at the end of the gesture).
- IN and OUT meters: the MPC's Meter widget on In Level / In Hold and Out Level / Out Hold.
- The METERS switch (#9).
- The page's module power switch.

**Grid.** Each page has four panels (columns) of three rows. The Q-Links map by column:
- Row 1 = Q13–Q16.
- Row 2 = Q9–Q12.
- Row 3 = Q5–Q8.
- Row 4 (Q1–Q4) is always free.

The bottom-right Q-Link (Q8) is the page's output wherever the key has a level panel. Below, **(touch)** marks a control with no Q-Link, and "window" a free cell that shows a story window. Counted from [skins/Q-Links.json](../../Calcinator/skins/Q-Links.json), 132 of the 156 page slots act.

**MAIN.** Strip: the chain, four blocks `DISTORT › CONSOLE › TAPE › VINYL`. Each block is that module's power switch, lit while the module is on, with "AMT 0" under a block whose Amount is 0. The strip ends, over column 4, in a window with the dog under the ember sky.

| Col | Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | AMOUNT · WIDTH | AMOUNT (Amount, large) | WIDTH (Width, bipolar ring, 100 % at centre) | window: the bottle kiln |
| 2 | DISTORT · CONSOLE | DISTORT (Dist Amt) | CONSOLE (Console Amt) | DISTORT DRIVE (Dist Drive, fill from −24 dB) |
| 3 | TAPE · VINYL | TAPE (Tape Amt) | VINYL (Vinyl Amt) | CRACKLE (Crackle) |
| 4 | MIX · LEVEL | MIX (Mix, large) | INPUT (Input, bipolar) | OUTPUT (Output, bipolar) |

The module Amount knobs on MAIN dim while their module is off.

**DISTORT key, strip**: INPUT LEVEL (Dist In Lvl, −60…0 dB) · OUTPUT LEVEL (Dist Out Lvl) · DYNAMICS (Dyn Gain bar, scaled −24…+24 dB, pinned beyond) · OSCILLATOR (Osc Freq read-out, dimmed while Osc Blend is Off). On DIST EQ, the last cell is instead the **EQ IN / EQ OUT** switch (Dist EQ On, touch only, armed while DISTORT is off).

Column 4 of every DISTORT page is **DISTORT LEVEL**: DIST AMOUNT (Dist Amt, large) · DIST INPUT (Dist Input, bipolar) · DIST OUTPUT (Dist Output, bipolar).

| Page | Col 1 | Col 2 | Col 3 |
|---|---|---|---|
| DIST | **CHARACTER**: DRIVE (Dist Drive, large) · VARIATION (Dist Var) · LINK TO DRIVE (Var Link switch) | **SHAPE**: CURVE (Dist Curve, large knob with menu) · TONE (Dist Tone) · RANDOMIZE \| BACK (Dist Random, Dist Back: two push keys, touch) | **STEREO · HQ**: PROCESS (Dist Stereo segment STEREO / MID / SIDE) · M / S INPUT (Dist M/S In, bipolar; "MID / SIDE ONLY" in Stereo) · 4× OVERSAMPLING (Dist HQ switch) |
| DYN | **DYNAMICS**: AMOUNT (Dyn Amount, large, "Off" at 0) · THRESHOLD (Dyn Thresh; grey while AMOUNT is Off) · window: bellows | **RESPONSE**: LAW (Dyn Mode segment DYN / RIDER) · DIRECTION (Dyn Dir segment) · window: brazier; both rows grey while AMOUNT is Off | **STEREO · HQ** (as DIST) |
| EQ (DIST EQ) | **EQ · LOW**: GAIN (Dist Low dB, large, bipolar) · FREQUENCY (Dist Low Hz) · Q (Dist Low Q) | **EQ · MID**: same, Mid | **EQ · HIGH**: same, High |
| OSC | **OSCILLATOR**: BLEND (Osc Blend, large, "Off" at 0) · LEVEL (Osc Level) · SOURCE (Osc Type segment) | **FOLLOWER**: HIGH-PASS (Dist SC HP) · LOW-PASS (Dist SC LP) · LISTEN (Dist Listen, monitor pink, touch) | **SPEED · STEREO**: SPEED (Osc Speed) · FOLLOW (Osc Stereo segment OFF / R / L) · window: grindstone. The whole panel dims while BLEND is Off |
| RANGE | **BLEND · RANGE**: BLEND (Osc Blend, large) · RANGE (Osc Mode segment NOTE / FREQ) · LINK LOW / HIGH (Osc Link switch) | **LOW LIMIT**: FREQUENCY (Osc Low Hz; "FREQ ONLY" in NOTE mode) · NOTE (Osc Lo Note, knob with menu; "NOTE ONLY" in FREQ mode) · OCTAVE (Osc Lo Oct; "NOTE ONLY" in FREQ mode) | **HIGH LIMIT**: same, High |

On DYN, OSC (except LISTEN) and RANGE, the rows that Dyn Amount or Osc Blend govern are grey while that control reads Off. The DSP bypasses those sections there.

**CONSOLE key, strip**: INPUT LEVEL (Cons In Lvl) and OUTPUT LEVEL (Cons Out Lvl), two wide −60…0 dB bars of two panels each.

| Page | Col 1 | Col 2 | Col 3 | Col 4 |
|---|---|---|---|---|
| CONSOLE | **STEREO**: PROCESS (Cons Stereo segment) · M / S INPUT (Cons M/S In; "MID / SIDE ONLY" in Stereo) · window: anvil and trip hammer | **COMPANDER**: RATIO (Cons Ratio, large) · BLEND (Cons Blend) · INVERT RESIDUAL (Cons Flip switch) | **SATURATION**: DRIVE (Cons Drive, large; "SAT OFF" while Cons Sat = Off) · MODEL (Cons Sat segment IRON / VALVE / OFF) · knob window: the salamander | **CONSOLE LEVEL**: CONS AMOUNT (Console Amt, large) · CONS INPUT · CONS OUTPUT |
| CONS EQ | **PRE EQ · BELL** ("PRE EQ · OUT" while off): GAIN (Pre Bell, large) · FREQUENCY (Pre Freq) · Q (Pre Q) | **PRE EQ · SHELVES**: LOW SHELF (Pre Low) · HIGH SHELF (Pre High) · PRE EQ IN (Pre EQ On, touch) | **POST EQ · BELL** ("POST EQ · OUT" while off): GAIN · FREQUENCY · Q | **POST EQ · SHELVES**: LOW SHELF · HIGH SHELF · POST EQ IN (Post EQ On, touch) |
| SPLITS | **STEREO** (as CONSOLE) · window: grindstone | **COMPANDER** (as CONSOLE) | **SPLITS**: HIGH SPLIT (Cons HP Band segment 3 kHz / 1.5 kHz / 750 Hz / OFF) · LOW SPLIT (Cons LP Band segment 80 Hz / 160 Hz / 380 Hz / OFF) · window: brazier | **CONSOLE LEVEL** |

CONS EQ is a band page: its four panels run in signal order, so it has no level panel. The salamander's **knob window** follows Cons Drive (#69) in 5 levels, from embers at 0 % to a blaze at 100 %. It shows level 0 (a grey still) while Cons Sat is Off or CONSOLE is off. In silence it keeps its level, dim and still.

**TAPE** (one page). Strip:
- **TAPE LEVEL**: the Tape VU read-out.
- A **VU** bar over columns 2–3 (−30…+12, magenta above 0 VU).
- In column 4's cell, the **LINK** switch (Tape Link IO, caption "REC / PLAY", LINK OFF / LINK ON, touch).

| Col | Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | FLUX · BIAS | FLUX (Tape Flux, large, compact nWb/m value) | BIAS (Tape Bias segment) | EQ STANDARD (Tape EQ segment) |
| 2 | TRANSPORT | WOW & FLUTTER (Tape Wow, large, bipolar, NOMINAL at centre) | SPEED (Tape IPS segment 7.5 IPS / 15 IPS) | MONITOR (Tape Monitor segment, touch) |
| 3 | NOISE · THD | HISS (Tape Noise, large) | HUM (Tape Mains segment, shown 50 Hz \| 60 Hz) | ELECTRONICS THD (Tape THD switch, touch) |
| 4 | TAPE LEVEL | TAPE AMOUNT (Tape Amt, large) | RECORD (Record Lvl, bipolar) | PLAYBACK (Playback Lvl, bipolar) |

**VINYL key, strip**:
- PLATTER (Platter, 0…100 %, bar in VINYL ash).
- CRACKLE (Click Rate, 0…60 /s).
- A window: embers in the cracked ash.
- In column 4's cell, the **LINK** switch (Vinyl Link, caption "IN / OUT", touch).

Column 4 of all three VINYL pages is **VINYL LEVEL**: VINYL AMOUNT (Vinyl Amt, large) · VINYL INPUT · VINYL OUTPUT.

| Page | Col 1 | Col 2 | Col 3 |
|---|---|---|---|
| VINYL | **SURFACE**: CRACKLE (Crackle, large, "Off" at 0) · DENSITY (Crackle Rate; grey while CRACKLE is Off) · NOISE (Vinyl Noise) | **WOW**: DEPTH (Wow Depth, large, bipolar) · RATE (Wow Rate, bipolar; grey at DEPTH Off) · window: gramophone | **FLUTTER**: DEPTH (Flutter Dpth) · RATE (Flutter Rate; grey at DEPTH Off) · window: the dog by its campfire |
| PLAYBACK | **PLAYBACK**: ARM POSITION (Tonearm, large) · CARTRIDGE (segment MM / MC / CONICAL) · DISC (Disc Type segment) | **PREAMP**: DRIVE (Vinyl Drive, large) · HIGH-PASS (Rumble Freq; grey while RUMBLE IN is off) · RUMBLE IN (Rumble HPF switch, on a Q-Link) | **LISTEN**: one segment row, Vinyl Mon ALL / MUSIC / NOISE / POPS (monitor pink when not ALL, touch) · window: windmill |
| PLATTER | **PLATTER**: SPIN-DOWN TC (Spin-Down, large) · STOP (Vinyl Stop, monitor pink, touch) · TURNTABLE (Turntable segment) | **WOW** (as VINYL) · window: the dog by its campfire | The deck: a pixel-art turntable whose label turns with the Platter read-out (no Q-Links) |

**Story windows** (`AuxioxModules/ui/stories.py` `PLAN`):
- Every window is a 20-frame film strip selected by **Scene** (#130): LOOP 0–7, HIT 8–15, REST 16–19.
- Windows move only while METERS and the window's module are on; otherwise the page shows the still image.
- Per page, in the kit's window order:
  - MAIN: the kiln, plus the strip's dog window.
  - DYN: bellows, brazier.
  - OSC: grindstone.
  - CONSOLE: anvil, salamander (the knob window).
  - SPLITS: grindstone, brazier.
  - VINYL: embers, gramophone, the dog by its campfire.
  - PLAYBACK: embers, windmill.
  - PLATTER: embers, the dog by its campfire.
- DIST, DIST EQ, RANGE, CONS EQ and TAPE have no windows.
- The kiln's smoke billows and its door flickers in LOOP, flames burst on a HIT, and the door glows low in REST. The dog sleeps in REST and pricks its ears on a HIT. The salamander's flames flare on a HIT.

**Naming on screen.**
- Module trims read DIST / CONS / VINYL INPUT and OUTPUT. Plain INPUT, OUTPUT and AMOUNT are the plugin's own (MAIN).
- Every level panel reads `<MODULE> AMOUNT`, then INPUT and OUTPUT (TAPE: RECORD and PLAYBACK).
- Choice words are drawn in capitals in the pixel face. Exceptions keep Titillium and their own case: choices that carry a unit (3 kHz, 50 Hz) and choices too long for the pixel face.

## MPC-specific behaviour a port must replace

| MPC behaviour | Where | What a desktop port should do |
|---|---|---|
| **Read-out parameters** #113–#126 are written by the audio thread (`set` + `audioMasterAutomate`) through `DisplayPublisher<12>`: at most 25 updates per second (period `sr/25` samples, counted per host call), only when a value moved a step, and at most 8 notifications per update, taken in turns. The steps per slot: In/Out Level and Hold 0.5 dB; Dist In/Out and Cons In/Out 1 dB; Dyn Gain 0.5 dB; Tape VU 0.5; Platter 1 %; Click Rate 1 /s. Monitor and Osc Freq are `ReadOut`s (tolerance 0.5, and `0.005·f + 0.5` Hz), sent whether METERS is on or off | [Calcinator.cpp:138-151](../../Calcinator/src/Calcinator.cpp#L138), [:446-492](../../Calcinator/src/Calcinator.cpp#L446), [display_publisher.h](../../AuxioxModules/params/display_publisher.h) | Publish meter values through lock-free atomics read by the editor at its frame rate. Keep the parameters in the list, read-only or non-automatable and hidden from automation lanes: removing them would shift the later indices (Monitor Off, Anim, Dist Back, Scene) and break state import |
| **Meter ballistics** (display only): In/Out `PeakMeter(floor −60, fall 20 dB/s, hold-fall 20 dB/s, hold 1.5 s)`; DISTORT / CONSOLE levels `PeakMeter(−60, 24, 24, 0)`; Dyn Gain 50 ms one-pole; Tape VU 300 ms; Click Rate 0.5 s. All are computed per host call from block peaks, only while METERS is on | [Calcinator.cpp:446-481](../../Calcinator/src/Calcinator.cpp#L446), [meters.h](../../AuxioxModules/dsp/meters.h) | Reproduce them in the editor if the meters should look the same. They never touch the audio |
| **Scene clock** #130: `SceneClock::tick` once per host call with the IN peak, only while METERS is on. LOOP 6 fps, HIT 8 fps, REST 2 fps after 2 s below −60 dBFS. An onset is a peak above −34 dBFS and more than 2× a follower (rise 0.2 s, fall 0.4 s), with ≥ 0.12 s between onsets. Writes `setNormalised` + notify when the frame changes; `adopt()` takes on the loaded frame after a program or state load | [Calcinator.cpp:244-247](../../Calcinator/src/Calcinator.cpp#L244), [display_publisher.h SceneClock](../../AuxioxModules/params/display_publisher.h) | The MPC needs it because it does not animate film strips by itself. On desktop, drive the windows from an editor timer and an atomic input peak, or keep `SceneClock` and read its frame. Keep the parameter for identity; its value is saved in state but has no audio effect |
| **Anim** #128 stays at 0 (the `FrameClock` is declared but no longer ticked since 1.1.0) and the 1.4.1 skin does not use it | [Calcinator.cpp:133](../../Calcinator/src/Calcinator.cpp#L133), [:570](../../Calcinator/src/Calcinator.cpp#L570) | Keep it as a hidden, read-only slot. Nothing to drive |
| **Parameter 0 nudge**: on every prepare the MPC writes parameter 0 to 0 or 1 and back. Parameter 0 is Output, smoothed over 20 ms, and the nudge happens before audio, so it is harmless | [SDK host-contract.md](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/host-contract.md) | Nothing to do. Keep Output at index 0 for state compatibility |
| **The plugin writes parameters from the audio thread**: Monitor Off clears `ds_sc_listen`, `vn_monitor`, `vn_stop` and itself; the display publishers; the Scene clock | `monitor::switchOff`, `DisplayPublisher`, `SceneClock` | Report audio-side parameter changes the way the target format allows: VST3 has output parameter changes in `process()`; otherwise queue the change to the message thread. Or make the clear a UI-side action that sets the three parameters. The sound only needs the new values at the next block |
| **Momentary buttons**: Dist Random, Dist Back and Monitor Off are bool parameters. The skin's push keys send On, then Off at the end of the gesture; the DSP acts on the rising edge, read at the next host block | `pollParameters` | Implement them as momentary buttons that write 1 then 0, so that host automation of a rising edge behaves the same. Save DISTORT's seed in the state, as `saveExtraState` does (`'CLC1'` + `uint32` LE) |
| **`formatValue` strings**, including Dyn Thresh, whose text depends on Dyn Mode | [Calcinator.cpp:266-301](../../Calcinator/src/Calcinator.cpp#L266) | Port them to the framework's value-to-text callback. Refresh Dyn Thresh's text when Dyn Mode changes |
| **Latency reporting**: `info.latencySamples` = the 44.1 kHz sum; `prepare()` calls `setLatency()` (`audioMasterIOChanged`) when the rate gives a different sum | [Calcinator.cpp:176](../../Calcinator/src/Calcinator.cpp#L176) | Report the sum of the modules' `latency()` from `prepareToPlay` (577 at 44.1 kHz, 621 at 48 kHz, 1040 at 88.2 kHz, 1128 at 96 kHz) |
| **Denormals**: the framework wraps `process()` in `ScopedDenormalsOff` | framework `internalProcess` | Use the framework's equivalent, such as JUCE's `ScopedNoDenormals` |
| **Parameter polling at host-block boundaries** | `pollParameters` | Keep it: module settings update once per host block, from the normalised values. Sample-accurate automation would change the sound slightly |
| **Touch skin** (Plugin Skins JSON, film strips, IndexedEnabling / RangedEnabling, Q-Links.json, the MPC Meter widget) | `ui/make_skin.py`, `skins/` | Replace it with a desktop editor; see [porting-the-ui.md](../ui/porting-the-ui.md). The Q-Link columns (rows 1–3 = Q13–16, Q9–12, Q5–8) map naturally to a 4 × 3 "quick controls" grid per page |
| **MPC Sample Knob FX mapping** (`plugin.json`) | [plugin.json](../../Calcinator/plugin.json) | Not used on desktop; a default for quick controls or MIDI learn |

## Verification

**Acceptance test** ([tests/acceptance_test.cpp](../../Calcinator/tests/acceptance_test.cpp)). Build and run from the SDK root:

```
c++ -std=c++17 -O2 -Iframework -Iplugins/Calcinator/src plugins/Calcinator/tests/acceptance_test.cpp \
    -o plugins/Calcinator/build/acceptance_test && plugins/Calcinator/build/acceptance_test
```

Run for this document: **45 passed, 0 failed**. It checks:

- **The parameter list.**
  - 131 parameters; Anim #128, Dist Back #129 and Scene #130 in place.
  - Unique ids; unique names of at most 12 characters.
  - TAPE's echo fields absent; parameter 0 is Output at 0 dB.
  - Knob FX indices 1, 97, 2 / 100, 84, 86.
  - TAPE and VINYL on and DISTORT and CONSOLE off at Init.
  - Read-only displays; modules in chain order.
- **Transparency** (at 44.1 and 48 kHz):
  - Every module off gives `out[i + 577] == in[i]` (621 at 48 kHz).
  - Mix 0 % gives only the dry signal, bit-exact.
  - AMOUNT 0 % gives a largest difference of 0.
- **Wiring.**
  - Mix 100 % equals DISTORT → CONSOLE → TAPE → VINYL run by hand, bit-exact (difference 0).
  - CONSOLE first instead differs by 0.624.
- **No tape echo**: energy after 100 ms 1.24e−9 of 0.2.
- **Silent input**: Init gives −12.3 dB of energy (TAPE hiss and hum, VINYL noise); with them off, −300 dB.
- **Input, Output, Width**: Input +6 / Output −12 errs by at most 2.98e−8; Width 0 gives L − R = 0.
- **Monitor tag**: the tag reads "Distort Listen +1"; the clear works; a saved Monitor Off does not act on prepare or reset.
- **Programs**: 8; Init equals the defaults; every program is distinct, finite and peaks at most 0.73.
- **DISTORT's seed**: saved and restored; BACK swaps seeds (625341585 ↔ 4283048721; 625341585 = `0x2545F491`, the module's first seed).
- **METERS**: never changes the audio; the meters move when on and rest when off.
- **Scene**: rests (16–19) on silence and wakes with audio at 44.1 and 48 kHz with random block sizes; stays at 16 with METERS off; Anim stays 0.
- **Random settings**: finite at 44.1, 48 and 96 kHz.
- **CPU**: 267 ns per stereo frame.

**`host_sim`** (`.sdk-tools/host_sim plugins/Calcinator/build/native/calcinator.dylib test`): 19 passed, **1 warning**, 0 failures. The warning is known and understood: *"effect outputs −43.3 dBFS with silent input"*. It is TAPE's hiss and hum and VINYL's surface noise at Init, by design. Clean Slate is silent. The other checks:
- The MPC load sequence and the parameter-0 quirk.
- Block sizes 32 and 512.
- 200 random parameter writes.
- A byte-identical state round trip (2410-byte chunk).
- In-place processing.
- No NaN, clipping or denormals.

**Module tests**:
- DISTORT and CONSOLE: see [distortion.md](../dsp/distortion.md#tests) and [console.md](../dsp/console.md#tests).
- TAPE and VINYL: see their docs.
- The scene clock: `AuxioxModules/tests/scene_clock_test.cpp` (65 / 65 according to the README; not re-run for this document).

**Null-testing a port.** Render the reference set and compare as described in [sound-reference.md](../sound-reference.md):
- Use the fixed test signal, 44.1 kHz, 128-frame blocks, and a fresh instance per program.
- Calcinator's Init colours the sound on purpose.
- Clean Slate must null against `input.wav` at `--offset -577`.
- Every render is deterministic: TAPE's and VINYL's generators are seeded, and DISTORT's seed starts at `0x2545F491`.

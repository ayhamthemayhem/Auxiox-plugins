# Athanor

Athanor is the suite's space processor: a tape **SLAP** and a tape **DELAY** (two lines on one tape engine, the delay with ping-pong) that can feed a vintage-style **PLATE** reverb, in parallel or in series, with a wet/dry Mix, an input-driven output clipper and an Output level. In the suite's chain (Azoth → Calcinator → Athanor → Adept) it is the send effect: on a return track with Mix at 100 % (the **Return** program), or as the last insert on a track with Mix below 100 %. All its audio comes from the shared ECHO module ([echo.md](../dsp/echo.md)). Its colour family is dusk violet ("ATHANOR" in the skin kit): the brand violet `#a020f0` is its accent, and its lines are shades of it (SLAP periwinkle, DELAY lavender, PLATE indigo).

Sources: [Athanor/src/Athanor.cpp](../../Athanor/src/Athanor.cpp), [Athanor/plugin.json](../../Athanor/plugin.json), [Athanor/README.md](../../Athanor/README.md), [Athanor/ui/make_skin.py](../../Athanor/ui/make_skin.py), [Athanor/tests/acceptance_test.cpp](../../Athanor/tests/acceptance_test.cpp).

## At a glance

| | |
|---|---|
| uid / FourCC | `A6WC` (`MPC_FOURCC('A','6','W','C')` = 0x41365743 = 1094080323) |
| Vendor (manufacturer) | `Auxiox` |
| Version | `plugin.json` `"1.4.2"`; `info.version = 1402` (commented "1.4.2.0" in the code); `version.xml` 1.4.2.0 |
| Kind | effect (`isInstrument = false`), category `Effect`, no MIDI |
| Channels | 2 in, 2 out (a mono input is processed as R = L) |
| Latency | 0 samples |
| Tail | `tailSamples = 44100 × 26` = 1 146 600 samples (a 20 s plate after a 5 s line; a fixed count, not scaled by the sample rate) |
| Parameters | 63 (54 from the ECHO binding, 9 of Athanor's own) |
| Programs | 7 |
| CPU | 72 ns per stereo frame with SLAP, DELAY (ping-pong) and PLATE on and both modulators on (acceptance test, Mac, -O2, 2026-11-30); host simulator: 0.26 % of a 128-frame block on average, worst block 1.14 % (desktop CPU) |
| Binaries | `VST/athanor-arm32.so`, `VST/athanor-arm64.so` |
| Licence | MIT |

## Signal flow

```mermaid
flowchart LR
  HIN["host in L/R<br/>(R = L when mono)"] --> CP["copy into L_, R_<br/>chunks of ≤ 512"]
  CP -.-> INM["IN peak<br/>(METERS on)"]
  INM -.-> SC["Scene clock"]
  CP --> GIN["× Echo Input"]
  GIN --> SLAP["SLAP tape line"]
  SLAP -- "Slap Fbk, LP 16 kHz" --> SLAP
  GIN --> DLY["DELAY tape line"]
  DLY -- "Delay Fbk (crossed in ping-pong)" --> DLY
  SLAP -- "Slap>Plate · Send Plate" --> PIN(("plate in"))
  DLY -- "Delay>Plate · DPlate Trim" --> PIN
  GIN -- "dry, while no line that is on feeds the plate" --> PIN
  PIN --> PLATE["PLATE: pre-delay, voicing,<br/>FDN + early reflections,<br/>Plate Level, chorus"]
  PLATE --> WET(("wet"))
  SLAP -- "Slap>Out · Send Out" --> WET
  DLY -- "Delay>Out · DOut Trim" --> WET
  WET -- "× Mix" --> SUM(("+"))
  GIN -- "× (1 − Mix)" --> SUM
  SUM --> MK["× make-up(Mix)"] --> CLIP["hard clip at<br/>threshold(Input)"] --> OG["× Echo Output"] --> PWR["Echo power<br/>30 ms fade"]
  PWR --> HOUT["host out L/R"]
  PWR -.-> OUTM["OUT peak"]
```

Per host `process()` call ([Athanor.cpp:143](../../Athanor/src/Athanor.cpp#L143)):

1. **Poll parameters** once: if any non-display parameter moved, rebuild `EchoSettings` from the binding and call `Echo::setSettings`; handle the header tag's momentary clear; track Tape Speed for the Slap Time pairing; recompute the header tag code; switch the meters on or off ([`pollParameters`](../../Athanor/src/Athanor.cpp#L207)).
2. Split the block into chunks of at most 512 frames. For each chunk: copy the input into internal buffers (the host may process in place), with `R = L` when there is no right input.
3. If METERS is on, take the chunk's input peak (`max |L|, |R|`): the IN meter and the Scene clock's input.
4. `Echo::process(L, R, n, ctx.transport.bpm)`, in place ([echo.md](../dsp/echo.md#signal-flow)): Input gain; SLAP and DELAY lines (each with its own feedback loop, crossed in ping-pong); the plate input sum (each line's plate route and trim, or the dry signal when no line that is on feeds the plate); PLATE; the wet sum (the plate, plus each line's direct route and trim); Mix crossfade with the dry; make-up; clipper; Output; the module's power fade.
5. Copy to the host outputs; if METERS is on, take the output peak (OUT meter).
6. After all chunks: let the Tape Speed pairing write Slap Time if due (then poll again); update the meters and publish read-outs ([`updateDisplays`](../../Athanor/src/Athanor.cpp#L246)); advance the Scene clock.

Meter taps: IN = the host input before Echo Input; OUT = the final output; Slap and Delay Meter = each line's output at its level (after mute, solo and power, before its route trims); Plate Meter = the plate after Plate Level and the chorus; Echo Clip = how far the pre-clip signal exceeds the clip threshold.

## Parameters

Ids, order and the uid are permanent: MPC projects, the Q-Links, the skins' `Parameter N` handles and the Knob FX mapping depend on them. New parameters may only be appended at the end. All 63 are listed here; the count, every name and every normalised default agree with `host_sim … dump` (2026-11-30), and so does every kind except Monitor (#59), which the dump infers from its text.

Mapping (host value `n` in 0 … 1 to plain value): **linear** `min + (max − min)·n`; **log** `min·(max/min)^n`; **skew 0.5** `min + (max − min)·n²`; **choice** `round(n·(N − 1))`; **bool** `n ≥ 0.5`. Read-outs are non-automatable `displayParam`s that Athanor writes itself; the host should never set them. Value text is listed in [echo.md](../dsp/echo.md#settings-and-parameters).

| # | id | name | range (plain) | default (plain; n) | unit / mapping | module | notes |
|---|---|---|---|---|---|---|---|
| 0 | `ec_out` | Echo Output | −12 … +12 | 0.0 dB; 0.5 | dB, linear | ECHO output | Applied as `output·11/12` dB (±11 dB). Parameter 0: the MPC nudges it on every load |
| 1 | `ec_mix` | Echo Mix | 0 … 100 | 50 %; 0.5 | %, linear | ECHO output | Wet/dry crossfade; make-up 0 / +3 / +6.1 / +7 dB at 0 / 25.07 / 50 / 100 %. Knob FX knob 3 |
| 2 | `ec_in` | Echo Input | −12 … +12 | 0.0 dB; 0.5 | dB, linear | ECHO input | Gain into the lines and the dry path; above +6.02 dB it lowers the clip threshold from +3 to −9 dBFS |
| 3 | `ec_slap_on` | Slap On | Off / On | On; 1 | bool | SLAP | Line power (acts as a mute; the line keeps running). MAIN chain block 1, SLAP page header switch |
| 4 | `ec_slap_time` | Slap Time | 1 … 5000 | 229 ms; 0.637971 | ms, log | SLAP | Used while Slap Sync is off. Knob FX knob 1 |
| 5 | `ec_slap_sync` | Slap Sync | Off / On | Off; 0 | bool | SLAP | Time from the host tempo and Slap Div |
| 6 | `ec_slap_div` | Slap Div | 1/16T … 1 bar (15) | 1/8 (index 5); 0.357143 | choice | SLAP | Choices: 1/16T 1/32D 1/16 1/8T 1/16D 1/8 1/4T 1/8D 1/4 1/2T 1/4D 1/2 1/1T 1/2D 1 bar |
| 7 | `ec_tape` | Tape Speed | 7.5 / 15 / 30 ips | 15 ips (index 1); 0.5 | choice | SLAP | Tape low-pass 4 kHz / 2.5 kHz / flat. A user change with Sync off sets Slap Time to 332 / 166 / 83 ms 50 ms later |
| 8 | `ec_slap_fb` | Slap Fbk | 0 … 100 | 17.7 %; 0.177 | %, linear | SLAP | Knob FX knob 2 |
| 9 | `ec_slap_hp` | Slap HP | 16 … 350 | 16 Hz = Off; 0 | Hz, log | SLAP | 2nd-order Butterworth, on above 16 Hz |
| 10 | `ec_slap_lp` | Slap Damp | 21 … 3 (reversed) | 21 kHz = Off; 0 | kHz, linear `21 − 18n` | SLAP | 2nd-order Butterworth low-pass, on below 21 kHz (right = darker) |
| 11 | `ec_slap_lvl` | Slap Level | −48 … +10 | 0.0 dB; 0.827586 | dB, linear | SLAP | −48 = −inf (the line is silent) |
| 12 | `ec_slap_mod` | Slap Mod | 0 … 100 | 0 = Off; 0 | linear | SLAP | Wow: four zones of 0.1 / 0.3 / 0.5 / 0.7 ms depth, rate about 1 → 9.92 Hz within each |
| 13 | `ec_slap2plate` | Slap>Plate | Off / On | Off; 0 | bool | SLAP route | The slap feeds the plate (series). Touch only |
| 14 | `ec_slap2out` | Slap>Out | Off / On | On; 1 | bool | SLAP route | The slap goes to the output (parallel). Touch only |
| 15 | `ec_send_plate` | Send Plate | −48 … +10 | 0.0 dB; 0.827586 | dB, linear | SLAP route | PLATE TRIM: added to Slap Level for the plate route |
| 16 | `ec_send_out` | Send Out | −48 … +10 | 0.0 dB; 0.827586 | dB, linear | SLAP route | DIRECT TRIM |
| 17 | `ec_slap_mute` | Slap Mute | Off / On | Off; 0 | bool | SLAP | Touch only; named by the header tag |
| 18 | `ec_slap_solo` | Slap Solo | Off / On | Off; 0 | bool | SLAP | Touch only; named by the header tag |
| 19 | `ec_dly_on` | Delay On | Off / On | Off; 0 | bool | DELAY | Line power; while off and faded the line stops and is cleared. MAIN chain block 2 |
| 20 | `ec_dly_time` | Delay Time | 1 … 5000 | 375 ms; 0.695878 | ms, log | DELAY | Used while Delay Sync is off |
| 21 | `ec_dly_sync` | Delay Sync | Off / On | On; 1 | bool | DELAY | |
| 22 | `ec_dly_div` | Delay Div | 1/16T … 1 bar (15) | 1/4 (index 8); 0.571429 | choice | DELAY | Same choices as Slap Div |
| 23 | `ec_dly_tape` | Delay Tape | 7.5 / 15 / 30 ips | 15 ips; 0.5 | choice | DELAY | Tone only; never moves Delay Time |
| 24 | `ec_dly_fb` | Delay Fbk | 0 … 100 | 35.0 %; 0.35 | %, linear | DELAY | |
| 25 | `ec_dly_hp` | Delay HP | 16 … 350 | Off; 0 | Hz, log | DELAY | |
| 26 | `ec_dly_lp` | Delay Damp | 21 … 3 (reversed) | Off; 0 | kHz, linear `21 − 18n` | DELAY | |
| 27 | `ec_dly_lvl` | Delay Level | −48 … +10 | 0.0 dB; 0.827586 | dB, linear | DELAY | |
| 28 | `ec_dly_mod` | Delay Mod | 0 … 100 | Off; 0 | linear | DELAY | Same laws as Slap Mod |
| 29 | `ec_dly_ping` | Delay Ping | Off / On | Off; 0 | bool | DELAY | Ping-pong: the mono input enters the left line; each line feeds back the other |
| 30 | `ec_dly2plate` | Delay>Plate | Off / On | Off; 0 | bool | DELAY route | Touch only |
| 31 | `ec_dly2out` | Delay>Out | Off / On | On; 1 | bool | DELAY route | Touch only |
| 32 | `ec_dsend_plate` | DPlate Trim | −48 … +10 | 0.0 dB; 0.827586 | dB, linear | DELAY route | PLATE TRIM |
| 33 | `ec_dsend_out` | DOut Trim | −48 … +10 | 0.0 dB; 0.827586 | dB, linear | DELAY route | DIRECT TRIM |
| 34 | `ec_dly_mute` | Delay Mute | Off / On | Off; 0 | bool | DELAY | Touch only |
| 35 | `ec_dly_solo` | Delay Solo | Off / On | Off; 0 | bool | DELAY | Touch only |
| 36 | `ec_plate_on` | Plate On | Off / On | On; 1 | bool | PLATE | Line power; an inaudible plate is cleared. MAIN chain block 3 |
| 37 | `ec_predelay` | Pre-Delay | 0 … 1000 | 150 ms; 0.387298 | ms, skew 0.5: `1000·n²` | PLATE | Knob FX SHIFT knob 2 |
| 38 | `ec_plate_rt` | Plate RT | 0.1 … 20 | 2.0 s; 0.565412 | s, log | PLATE | DECAY. Knob FX SHIFT knob 1; PLATE's knob window follows it |
| 39 | `ec_rt_low` | RT Low | x0.25 / x1 / x4 | x0.25 (index 0); 0 | choice | PLATE | Low decay ratio 0.25 / 1 / 2, plus a +3.9 dB 348 Hz pre-shelf at x4 |
| 40 | `ec_rt_high` | RT High | x0.25 / x1 / x4 | x1 (index 1); 0.5 | choice | PLATE | High decay ratio 0.25 / 1 / 2, plus a +4.0 dB 2 kHz pre-shelf at x4 |
| 41 | `ec_plate_hp` | Plate HP | 16 … 500 | Off; 0 | Hz, log | PLATE | Two Butterworth sections (24 dB/oct) |
| 42 | `ec_plate_lp` | Plate Damp | 21 … 1 (reversed) | Off; 0 | kHz, linear `21 − 20n` | PLATE | Two Butterworth sections. Knob FX SHIFT knob 3 |
| 43 | `ec_plate_lvl` | Plate Level | −48 … +10 | 0.0 dB; 0.827586 | dB, linear | PLATE | Also re-voices the engine (tail and early-reflection levels) |
| 44 | `ec_plate_mod` | Plate Mod | 0 … 100 | Off; 0 | linear | PLATE | CHORUS on the plate output |
| 45 | `ec_plate_mute` | Plate Mute | Off / On | Off; 0 | bool | PLATE | Touch only |
| 46 | `ec_plate_solo` | Plate Solo | Off / On | Off; 0 | bool | PLATE | Touch only |
| 47 | `echo_on` | Echo | Off / On | **On**; 1 | bool | ECHO power | Binding default Off, overridden to On by Athanor. 30 ms fade; off is a bit-exact bypass. **Not on any screen** (the MPC's insert switch is the usual bypass) |
| 48 | `ec_time` | Echo Time | 0 … 5000 | 229 ms; 0.0458 | ms, linear | read-out | The slap time in use (the synced value when Slap Sync is on). SLAP strip |
| 49 | `ec_dly_now` | Delay Now | 0 … 5000 | 375 ms; 0.075 | ms, linear | read-out | The delay time in use. DELAY strip |
| 50 | `ec_slap_meter` | Slap Meter | −60 … 0 | −60 dB; 0 | dB, linear | read-out | Strip level cell |
| 51 | `ec_dly_meter` | Delay Meter | −60 … 0 | −60 dB; 0 | dB, linear | read-out | Strip level cell |
| 52 | `ec_plate_meter` | Plate Meter | −60 … 0 | −60 dB; 0 | dB, linear | read-out | Strip level cell |
| 53 | `ec_clip_gr` | Echo Clip | 0 … 24 | 0 dB; 0 | dB, linear | read-out | Clipper overshoot `20·log10(max |y| / threshold)`; the strip calls it OUT CLIP |
| 54 | `meters` | Meters | Off / On | On; 1 | bool | Athanor | The live displays and the Scene clock; never changes the audio. Header switch |
| 55 | `in_level` | In Level | −60 … +6 | −60 dB; 0 | dB, linear | read-out | Header IN meter (level) |
| 56 | `in_hold` | In Hold | −60 … +6 | −60 dB; 0 | dB, linear | read-out | Header IN meter (peak hold) |
| 57 | `out_level` | Out Level | −60 … +6 | −60 dB; 0 | dB, linear | read-out | Header OUT meter |
| 58 | `out_hold` | Out Hold | −60 … +6 | −60 dB; 0 | dB, linear | read-out | Header OUT meter (peak hold) |
| 59 | `monitor` | Monitor | 0 … 36 | 0; 0 | code, linear | read-out | The header tag: `tagCode` over Slap Solo, Slap Mute, Delay Solo, Delay Mute, Plate Solo, Plate Mute; text such as `Delay Mute +1`, `-` for none. A float `displayParam`; the host simulator's dump infers a 37-entry choice from its text |
| 60 | `monitor_clear` | Monitor Off | Off / On | Off; 0 | bool | Athanor | Momentary (the header tag's tap): on its rising edge every solo and mute goes off, then it switches itself off. Automatable in the code |
| 61 | `anim` | Anim | 0 … 15 | 0; 0 | frame, linear | read-out | Added 1.0.1; not stepped since 1.1.0, stays 0. **Not on any screen** |
| 62 | `scene` | Scene | 0 … 19 | 16; 0.842105 | frame, linear | read-out | Added 1.1.0: the frame every art window shows (0–7 LOOP, 8–15 HIT, 16–19 REST) |

Value text: Athanor's [`formatValue`](../../Athanor/src/Athanor.cpp#L177) uses the ECHO binding's `format()` for #0–53, `-inf dB` or `%.1f dB` for #55–58, the tag text for #59, and the framework default for #54, #60–62 (`On` / `Off`, `%.1f`).

## Modules

| Module | Page | How Athanor uses it |
|---|---|---|
| ECHO | [echo.md](../dsp/echo.md) | All 54 fields of the ECHO binding, in Athanor's own order ([`kOrder`](../../Athanor/src/Athanor.cpp#L55)): globals first (Echo Output at #0), then SLAP, DELAY and PLATE line by line, the module power, then the read-outs |
| Meters | [meters.md](../dsp/meters.md) | `PeakMeter`s for In / Out (−60 dB floor, 20 dB/s, 1.5 s hold), the three line levels (24 dB/s, no hold) and the clipper (floor 0, 30 dB/s) |
| Bindings and read-outs | [module-bindings.md](../dsp/module-bindings.md) | `echo_params` field map, `TapePairing`, the monitor tag, `DisplayPublisher<8>`, `ReadOut`s, `FrameClock` (Anim, idle), `SceneClock` |

Athanor does not include `amount.h`: the ECHO module has its own Mix, Input and Output.

**The three lines.** SLAP and DELAY are two instances of one engine (`echo_detail::TapeLine`) with identical fixed parts: a 16 kHz Butterworth low-pass inside the feedback loop, a soft ceiling above +6 dBFS in the loop, the tape low-pass per speed (4 kHz / 2.5 kHz / flat) and a −12 dB trim on the output, the wow laws, a 60 ms glide on time changes and a 5 s maximum. Bound per line: time, sync, division, tape speed, feedback, HP, damping (LP), level, wow, the two routes and their trims, mute, solo and power. Only DELAY has ping-pong; only SLAP's Tape Speed pairs with its time. PLATE's engine, early reflections, 11-band voicing EQ and chorus taps are fixed; bound are pre-delay, decay, low and high decay ratios, HP, damping, level, chorus, mute, solo and power.

**Routing.** Each line goes to the output directly (`>Out`), into the plate (`>Plate`), or both, each route at line level + its trim. While no line that is switched on feeds the plate, the plate takes the dry signal (`gD2P = 1`); the screens show DRY IN by the plate meter then. While any line is soloed, every line that is not soloed is silent (several may be soloed at once); a line's power, mute and solo multiply its gains.

**Tempo sync.** Each `process()` call passes `ctx.transport.bpm` to the echo. The SDK framework fills it from the host's `audioMasterGetTime` when the host marks the tempo valid; otherwise it stays 120 (`fetchTransport` in the SDK's `framework/mpc_plugin.h`, one folder above this repository). The echo ignores tempos outside 1 … 999 BPM and keeps the last valid one. A synced time is `round(beats·60000/bpm)` ms, stepped down a division while above 5000 ms; it follows tempo changes at block starts with the 60 ms glide, and is not aligned to the song position (no ppq). The read-outs Echo Time and Delay Now show the times in use. At Init, SLAP is manual (229 ms) and DELAY is synced to 1/4.

## Programs

Every program starts from the defaults (including Echo On) and changes only the values below ([Athanor.cpp:328](../../Athanor/src/Athanor.cpp#L328)). Choosing a program writes all 63 values, then the framework calls `reset()` before the next block, which clears every tail and snaps every smoother. Indices are the order in the code and the host simulator's dump.

| # | Name | Non-default values (plain) |
|---|---|---|
| 0 | Init | none: SLAP 229 ms, 17.7 %, 15 ips, direct; PLATE 2.0 s, 150 ms pre-delay, fed by the dry signal; DELAY off; Mix 50 % |
| 1 | Dub Delay | Echo Mix 40 %; Slap On Off; Delay On On; Delay Div 1/8D (index 7, synced: 375 ms at 120 BPM); Delay Fbk 62 %; Delay Ping On; Delay Tape 7.5 ips (index 0); Delay Damp 3.5 kHz; Delay HP 120 Hz; Delay Mod 20; Delay>Plate On; Plate RT 3.5 s; Plate Level −6 dB |
| 2 | Return | Echo Mix 100 %; Delay On On; Delay Level −4 dB; Slap>Plate On; Delay>Plate On; Plate RT 2.4 s; Pre-Delay 40 ms |
| 3 | Slapback | Echo Mix 35 %; Slap Time 110 ms; Slap Fbk 8 %; Tape Speed 7.5 ips (index 0); Plate On Off |
| 4 | Tape Echoes | Echo Mix 45 %; Slap Time 140 ms; Slap Fbk 25 %; Tape Speed 7.5 ips; Slap Mod 30; Delay On On; Delay Fbk 45 %; Delay Mod 30; Delay Ping On; Delay Damp 6 kHz; Slap>Plate On; Delay>Plate On; Plate RT 4 s; Plate Mod 25 |
| 5 | Plate Only | Echo Mix 30 %; Slap On Off; Plate RT 1.6 s; Pre-Delay 20 ms |
| 6 | Long Plate | Echo Mix 35 %; Slap On Off; Plate RT 8 s; Pre-Delay 60 ms; Plate HP 150 Hz; Plate Damp 6 kHz; Plate Mod 30 |

In Return and Tape Echoes the lines keep their direct routes (Slap>Out and Delay>Out stay On), so they go both to the output and into the plate; DELAY stays synced to 1/4. In Dub Delay, Return and Tape Echoes a line feeds the plate, so the dry signal does not. Programs leave the read-outs at their defaults (Scene 16, Anim 0).

## MPC Sample Knob FX

From [plugin.json](../../Athanor/plugin.json) (`shortName` "Athanor"). On the MPC Sample these six parameters are the whole interface; DELAY cannot be switched on there, so Time and Fbk give a repeating slap.

| Knob | Parameter | Label |
|---|---|---|
| 1 | #4 Slap Time | Time |
| 2 | #8 Slap Fbk | Fbk |
| 3 | #1 Echo Mix | Mix |
| SHIFT 1 | #38 Plate RT | Decay |
| SHIFT 2 | #37 Pre-Delay | PreDly |
| SHIFT 3 | #42 Plate Damp | Damp |

The mapping is as permanent as the parameter order. Plate Damp's range is reversed: turning the knob up darkens the plate.

## Screens

Suite-wide rules (grid, chrome, type, colours, windows) are in [../ui/design-language.md](../ui/design-language.md) and [DESIGN.md](../../DESIGN.md); the generator is [make_skin.py](../../Athanor/ui/make_skin.py) on the shared kit (`skin_kit.use_grid(3)`, `use_family("ATHANOR")`, `knob_style="pixel"`). The generated `skins/TUI.json` and `skins/Q-Links.json` are the source of truth for the layout below.

### Colour and look

| Role | Value |
|---|---|
| Accent (on, measured, knob arcs, lit keys, meters) | violet `#a020f0`, light `#cd96ff` (the family's main hue `AT_VIOLET`, which is the brand violet); the kit's brand light `#d8b4fe` marks the AUXIOX maker name and the current page's underline |
| Family | ATHANOR, "dusk furnace"; deep band `#180a2c` (24, 10, 44) |
| SLAP | periwinkle `#7c9cff`, light `#becdff` |
| DELAY | lavender `#b292fa`, light `#dac8fe` |
| PLATE | indigo `#7c68f8`, light `#bab0fe` |
| (ROOM, reserved, unused) | plum `#bc6cc4` |
| Monitor tag (solo / mute) | magenta `#ff3d9a` |

The pixel look: 8-bit knobs, pixel-window chrome, Silkscreen and Press Start 2P for baked words, Titillium Web for live values; Athanor's world (violet mountains at dusk, the furnace tower, a hooded star-gazer and a Jack Russell) behind the frosted dark glass panels.

### Layout

The plugin area is 1280 × 628 px: a header (y 0–60), a live strip (16, 68, 1248 × 88), and four panels of 300 × 456 at x = 16, 332, 648, 964, each a column of three rows (a large knob row of 138 px, then two of 137 px). Each panel column is one Q-Link column; row 1 is the top knob; the fourth Q-Link row (Q-Links 1–4) is left free. Q-Links 13–16 are row 1, 9–12 row 2, 5–8 row 3, columns left to right.

Four function keys, in signal order: **MAIN** (press again for **ROUTES**), **SLAP**, **DELAY**, **PLATE**.

**MAIN.** Strip: the chain, three blocks SLAP › DELAY › PLATE, each that line's power switch (lit = on; SLAP and DELAY show "armed" when on but feeding nothing), and at the strip's right end over column 4 a window with the Jack Russell.

| Column | Title (dims with) | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | SLAP (Slap On) | FEEDBACK · Slap Fbk | TIME · Slap Time (while Sync off; else a SYNC ON stand-in) | SLAP LEVEL · Slap Level |
| 2 | DELAY (Delay On) | FEEDBACK · Delay Fbk | NOTE VALUE · Delay Div, menu (while Sync on; else SYNC OFF) | DELAY LEVEL · Delay Level |
| 3 | PLATE (Plate On) | DECAY · Plate RT | PRE-DELAY · Pre-Delay | PLATE LEVEL · Plate Level |
| 4 | MIX · LEVEL (always lit) | MIX · Echo Mix | INPUT · Echo Input (bipolar) | OUTPUT · Echo Output (bipolar) |

Q-Links: all 12.

**ROUTES** (MAIN, second page). Strip: OUT CLIP (Echo Clip, 0 … 24 dB), then the SLAP, DELAY and PLATE level cells (−60 … 0 dB), each dimmed by its own line's power, and DRY IN by PLATE while no line that is on feeds the plate.

| Column | Title (dims with) | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | SLAP FEEDS (Slap On) | DIRECT · PLATE keys: Slap>Out, Slap>Plate | DIRECT TRIM · Send Out (dims while Slap>Out is off) | PLATE TRIM · Send Plate (dims while Slap>Plate is off) |
| 2 | DELAY FEEDS (Delay On) | DIRECT · PLATE keys: Delay>Out, Delay>Plate | DIRECT TRIM · DOut Trim | PLATE TRIM · DPlate Trim |
| 3 | PLATE (Plate On) | as MAIN | as MAIN | as MAIN |
| 4 | MIX · LEVEL | as MAIN | as MAIN | as MAIN |

Q-Links: 10 (the route keys are touch only).

**SLAP.** Header switch: Slap On (SLAP ON / SLAP OFF). Strip: SLAP with Echo Time (the time in use) over a picture of the repeats (21 frames following Slap Fbk, 0 … 100 % in 5 % steps), then the three level cells.

| Column | Title | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | TIME | TEMPO SYNC key · Slap Sync | TIME · Slap Time (Sync off; else SYNC ON) | NOTE VALUE · Slap Div, menu (Sync on; else SYNC OFF) |
| 2 | REPEATS | FEEDBACK · Slap Fbk | WOW · Slap Mod | DAMPING · Slap Damp |
| 3 | TAPE · FILTER | SLAP SPEED · Tape Speed (keys 7.5 IPS, 15 IPS, 30 IPS) | HIGH-PASS · Slap HP | window: the Jack Russell barks at a cliff |
| 4 | LEVEL | SLAP LEVEL · Slap Level | MUTE · SOLO keys | OUTPUT · Echo Output (stays lit while SLAP is off) |

Q-Links: 10 (row 1: Slap Sync, Slap Fbk, Tape Speed, Slap Level; row 2: Slap Time, Slap Mod, Slap HP, –; row 3: Slap Div, Slap Damp, –, Echo Output).

**DELAY.** Header switch: Delay On. Strip: DELAY with Delay Now over the repeats picture (following Delay Fbk), then the level cells.

| Column | Title | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | TIME | TEMPO SYNC key · Delay Sync | TIME · Delay Time (Sync off; else SYNC ON) | NOTE VALUE · Delay Div, menu (Sync on; else SYNC OFF) |
| 2 | REPEATS | FEEDBACK · Delay Fbk | WOW · Delay Mod | DAMPING · Delay Damp |
| 3 | TAPE · STEREO | DELAY SPEED · Delay Tape (keys) | HIGH-PASS · Delay HP | PING-PONG key · Delay Ping |
| 4 | LEVEL | DELAY LEVEL · Delay Level | MUTE · SOLO keys | OUTPUT · Echo Output |

Q-Links: 11 (row 1: Delay Sync, Delay Fbk, Delay Tape, Delay Level; row 2: Delay Time, Delay Mod, Delay HP, –; row 3: Delay Div, Delay Damp, Delay Ping, Echo Output). No art window: every slot holds a control.

**PLATE.** Header switch: Plate On. Strip: as ROUTES (OUT CLIP first).

| Column | Title | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | TIME | DECAY · Plate RT | PRE-DELAY · Pre-Delay | knob window: a comet whose tail follows DECAY; a meteor shower on a hit |
| 2 | DECAY SHAPE | LOW DECAY · RT Low (keys ×0.25, ×1, ×4) | HIGH DECAY · RT High (keys) | window: an aurora that brightens on a hit |
| 3 | TONE | DAMPING · Plate Damp | HIGH-PASS · Plate HP | CHORUS · Plate Mod |
| 4 | LEVEL | PLATE LEVEL · Plate Level | MUTE · SOLO keys | OUTPUT · Echo Output |

Q-Links: 9 (row 1: Plate RT, RT Low, Plate Damp, Plate Level; row 2: Pre-Delay, RT High, Plate HP, –; row 3: –, –, Plate Mod, Echo Output).

In all, 52 of the 60 Q-Link slots act. **Touch only:** MUTE and SOLO (DESIGN.md: never on a Q-Link), and the route pairs DIRECT · PLATE (a pair of keys side by side is touch only on both sides). Program-mode Q-Links (outside the plugin's screen) map Q-Links 1–16 to parameters 0–15.

### Header and strip

Every page's header: the ATHANOR wordmark on a cream nameplate and the AUXIOX maker name; the page row (on the MAIN key "MAIN  ROUTES" with the current page lit and underlined); the magenta monitor tag (a 37-frame strip bound to Monitor; tap it to set Monitor Off, which clears every solo and mute); IN and OUT meters (the MPC's Meter widget bound to In Level / In Hold and Out Level / Out Hold, −60 … +6 dB); the METERS switch; on SLAP, DELAY and PLATE the line's power switch at the top right. Strip level cells are LED-block film strips (61 frames, 1 dB steps); OUT CLIP has 49 frames (0.5 dB steps).

### Windows, the knob window and the dog

Every art window is a film strip whose frame is the **Scene** parameter (#62): LOOP 0–7 while audio plays, HIT 8–15 on a transient, REST 16–19 after 2 s of silence (the dog sleeps). The windows stand still while METERS is off (Scene is not stepped) or while their line is off. Athanor has four: MAIN's strip window (the Jack Russell: asleep in silence, ears up and a bark on a hit); SLAP column 3 row 3 (the Jack Russell barks at a cliff and one ring comes back); PLATE column 1 row 3, the **knob window** (`stories.KNOBS`): drawn in 5 levels of Plate RT, a comet whose tail is the reverb's tail (a stub at 0.10 s, half the sky at 20 s), its meteor trails growing with it on a hit, and keeping its level, dim, at rest; PLATE column 2 row 3 (an aurora). ROUTES and DELAY have no window. Anim (#61) is bound to nothing. Images: 39.5 MB decoded (README, 1.4.1).

## MPC-specific behaviour a port must replace

| MPC behaviour | What it does here | What a desktop port should do |
|---|---|---|
| Read-outs as parameters (`DisplayPublisher`, `ReadOut`) | Meters, Echo Time, Delay Now and the monitor code are written into read-only parameters from the audio thread and announced with `audioMasterAutomate` at most 25 times a second, so the MPC redraws bound widgets | Keep #48–53 and #55–62 as read-only, non-automatable parameters so indices and ids stay compatible, but feed the editor from atomics on a UI timer (see [module-bindings.md](../dsp/module-bindings.md#what-a-port-does-instead)) |
| Scene clock (#62) | Steps the art windows' frame from the input's block peaks while METERS is on | Run the same `SceneClock` logic on the UI side from an atomic input peak, or animate the editor directly; never automate it |
| Anim (#61) | A frame counter for the windows from 1.0.1; not stepped since 1.1.0 | Keep the slot; nothing else |
| METERS (#54) | Switches the live displays and the Scene clock off to spare the MPC's screen thread; never changes the audio | Keep the parameter (programs and states carry it); it may simply gate the editor's meters |
| Host tempo | `ctx.transport.bpm` from `audioMasterGetTime` each block; 120 when the host gives none | Read the host's BPM each block (JUCE `AudioPlayHead::getPosition()->getBpm()`); pass 120 when there is none. No song-position sync is needed |
| Parameter 0 nudge | The MPC sets parameter 0 to 0 or 1 and straight back on every prepare (SDK `docs/host-contract.md`); Echo Output sits at #0 so this is harmless | Nothing to emulate; keep Echo Output at index 0 for compatibility |
| `formatValue` strings | Units are inside the value text ("375 ms", "-inf dB", "Off") because the MPC does not show unit labels | Use the same strings for `getText`, and add text-to-value parsing; mind that the "Off" text thresholds differ slightly from the DSP's on / off tests ([echo.md](../dsp/echo.md#porting-notes)) |
| Monitor Off (#60) | A momentary bool the header tag sets; the audio thread clears the solos and mutes and switches it back off | Make it an editor action; keep the parameter for compatibility |
| Tape Speed → Slap Time pairing | The audio thread writes Slap Time (`set` + notify) 50 ms after a user's Tape Speed change with Sync off; never on a load | Do it from the message thread with the same rules (user change only, Sync off, not on program or state load) |
| Echo (#47) | The module's power, On, hidden; the MPC insert switch bypasses | Map the host's bypass to the host's own mechanism; keep #47 (On) so saved states load |
| Block handling | Parameters polled once per host call; audio processed in ≤ 512-frame chunks; inputs copied first (in-place hosts) | Apply parameter changes at block starts to match the references; chunking does not change the output |
| State and programs | SDK chunk `"MPCP"` v2: per parameter id, plain and normalised value; programs are full value lists; a program change resets the audio state | Store the same ids; on a program change call the echo's `reset()` |
| Denormals | The framework flushes denormals to zero around `process()` | Use `ScopedNoDenormals` or equivalent |

The suite's porting guide is [../porting.md](../porting.md).

## Verification

- **Acceptance test** ([acceptance_test.cpp](../../Athanor/tests/acceptance_test.cpp); build and run from the SDK root with `c++ -std=c++17 -O2 -Iframework -Iplugins/Athanor/src plugins/Athanor/tests/acceptance_test.cpp -o <out> && <out>`): 30 checks, all passing on 2026-11-30. DELAY time (first echo at exactly 250 ms at 44.1 and 48 kHz, silence before it), tempo sync (1/4 at 120 BPM = 500 ms), ping-pong (left first, then right), bounded 100 % feedback, Delay On / Slap On off silence their lines, DELAY feeding the plate in series, random settings and block sizes at 44.1, 48 and 96 kHz staying finite and bounded, the binding (unique ids, names ≤ 12 characters, appended fields after the classic ones), the parameter count (63), Anim (#61) and Scene (#62) in place and read-only, Scene asleep (16–19) in silence and awake with audio while METERS is on and still with METERS off, Anim staying 0, and CPU (< 400 ns per stereo frame; measured 72).
- **Scene clock** ([scene_clock_test.cpp](../../AuxioxModules/tests/scene_clock_test.cpp)): 65 checks, all passing ([module-bindings.md](../dsp/module-bindings.md#tests)).
- **SDK host simulator** (`.sdk-tools/host_sim plugins/Athanor/build/native/athanor.dylib test`): 20 passed, 0 warnings on 2026-11-30, including block sizes 32 and 512, a random parameter sweep, the state round trip of all 63 parameters, in-place processing and timing.
- **Reference renders** for null-testing a port: [../sound-reference.md](../sound-reference.md). `tools/reference/render_all.sh Athanor` renders all 7 programs (`reference/Athanor/00-init.wav` … `06-long-plate.wav`, hashes in [reference/Athanor/manifest.json](../../reference/Athanor/manifest.json)) from a fixed 7 s test signal at 44.1 kHz, 128-frame blocks, the transport playing at **120 BPM** (DELAY is on and synced in Dub Delay, Return and Tape Echoes), a fresh instance per program: construct → `prepare(44100, 512)` → `setProgram(k)` → `reset()` → process.

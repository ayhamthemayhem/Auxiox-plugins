# Adept

Adept is the Auxiox suite's mastering and finishing processor: a one-knob FILTER, a seven-band EQ, a VCA bus COMP, a five-band harmonic ENHANCE and a look-ahead LIMIT, in the order a mastering engineer works. It goes last on the master, after Azoth, Calcinator and Athanor. At Init only the EQ (flat) and LIMIT (−0.3 dB ceiling, no drive) are on, which is bit-transparent (64 samples late) until a peak would pass the ceiling. Its colour family is gold on charcoal: accent gold `#f0c840`, with FILTER cream, EQ gold, COMP brass, ENHANCE pale gold and LIMIT bronze.

Sources: [Adept/src/Adept.cpp](../../Adept/src/Adept.cpp), [Adept/plugin.json](../../Adept/plugin.json), [Adept/README.md](../../Adept/README.md), [Adept/ui/make_skin.py](../../Adept/ui/make_skin.py), [Adept/tests/acceptance_test.cpp](../../Adept/tests/acceptance_test.cpp).

## At a glance

| Item | Value |
|---|---|
| Name / vendor | Adept / Auxiox |
| uid (FourCC) | `AtDh` (`MPC_FOURCC('A','t','D','h')`, int 1098138728) ([Adept.cpp:211](../../Adept/src/Adept.cpp#L211)) |
| Version | plugin.json `1.4.1`; `info.version = 1401` ([Adept.cpp:212](../../Adept/src/Adept.cpp#L212)) |
| Kind | effect (`isInstrument = false`), VST2 for MPC, category Effect |
| Channels | 2 in, 2 out. A missing right input is replaced by the left; a missing right output is not written ([Adept.cpp:137-142](../../Adept/src/Adept.cpp#L137)) |
| Latency | 64 samples at every rate (`Limiter::kLatency`, LIMIT's look-ahead), constant, also with LIMIT or every module off ([Adept.cpp:216](../../Adept/src/Adept.cpp#L216)) |
| Tail | 44100 samples (`info.tailSamples`) |
| Parameters | 86 (index 0–85) |
| Programs | 8 |
| CPU (measured) | 112 ns per stereo frame, all five modules on, 44.1 kHz, 256-frame blocks (acceptance test on this Mac, 2026-11-30; the README quotes about 130 ns). `host_sim`: 0.09 % average of a 128-frame block. The MPC is roughly 10–40× slower. |
| Licence | MIT |

## Signal flow

```mermaid
flowchart LR
  IN([in L/R]) --> SCN{{"Scene clock<br/>input peak (METERS on)"}}
  IN --> IG["INPUT<br/>SmoothGain −24..+24 dB"]
  IG --> MIN{{"IN meter"}}
  IG --> F["FILTER"]
  F --> E["EQ"]
  E --> C["COMP"]
  C -.-> GRC{{"Comp GR"}}
  C --> MEI{{"Enh In meter"}}
  C --> H["ENHANCE"]
  H --> MEO{{"Enh Out meter"}}
  H --> L["LIMIT<br/>64-sample look-ahead"]
  L -.-> GRL{{"Limit GR"}}
  L --> OG["OUTPUT<br/>SmoothGain −24..0 dB"]
  OG --> MOUT{{"OUT meter"}}
  OG --> OUT([out L/R])
```

Per `process()` call ([Adept.cpp:135-176](../../Adept/src/Adept.cpp#L135)): poll parameters once; take the Scene clock's input peak; then, in internal chunks of up to 512 frames (`kChunk`), copy the input to the chunk buffers and run:

1. **INPUT**: `SmoothGain` with the Input target (dB → `powf(10, dB/20)`, float, one-pole per sample, 20 ms, skipped at unity) ([amount.md](../dsp/amount.md)).
2. **IN meter tap** (block peak of max(|L|, |R|), only while METERS is on).
3. **FILTER** ([filter.md](../dsp/filter.md)).
4. **EQ** ([eq.md](../dsp/eq.md)).
5. **COMP** ([comp.md](../dsp/comp.md)); its gain-reduction minimum is read after the block.
6. **Enh In meter tap**.
7. **ENHANCE** ([enhancer.md](../dsp/enhancer.md)).
8. **Enh Out meter tap**.
9. **LIMIT** ([limit.md](../dsp/limit.md)); its gain minimum is read after the block.
10. **OUTPUT**: `SmoothGain` with the Output target (−24..0 dB, after the ceiling: it only turns down).
11. Copy to the outputs; **OUT meter tap**.

After the chunks: update the displays (meters, read-outs) and tick the Scene clock. Adept has no global dry/wet: COMP has its own MIX and ENHANCE its own DRY. The SDK flushes denormals to zero around `process()`. Nothing in the metering touches the audio (tested bit-exact with METERS on and off).

## Parameters

Ids, the parameter order and the uid are permanent once users have projects: append new parameters at the end, never reorder or rename ids (`AGENTS.md`). The order is Adept's own: Output, Input, then each module's binding fields in chain order, then the screen's displays ([Adept.cpp:27-32](../../Adept/src/Adept.cpp#L27)). The list below matches `host_sim … dump` (86 entries). `n` is the normalised host value 0–1; the SDK maps it to the plain value in `float` (`Param::toPlain`): linear `min + (max − min)·n`; log `min·(max/min)^n`; skew `min + (max − min)·n^(1/skew)`; choice `round(n·(count − 1))`; bool `n ≥ 0.5`. Read-only = written by the plugin, `automatable = false`; "hidden" = not drawn or bound anywhere in the skin.

| # | id | name | range (plain) | default (plain) | unit / mapping | module | notes |
|---|---|---|---|---|---|---|---|
| 0 | `output` | Output | −24 … 0 | 0 | dB, linear | plugin (after LIMIT) | Parameter 0: the MPC host nudges it on load. Text "0.0 dB" / "%+.1f dB" |
| 1 | `input` | Input | −24 … +24 | 0 | dB, linear | plugin (before FILTER) | |
| 2 | `flt_knob` | Filter | 0 … 10 | 10 | knob, linear `10n`; cutoff `15.625·(21357.44/15.625)^(p/10)` Hz | FILTER | Text "Open" at ≥ 9.995, else the cutoff in Hz/kHz. Screen: CUTOFF |
| 3 | `flt_res` | Resonance | None, Medium, High, Max | Medium | choice (4) | FILTER | 0 / 6 / 12 / 24 dB resonance, scaled by the knob |
| 4 | `filter_on` | Filter On | Off/On | Off | bool | FILTER | Module power |
| 5 | `flt_hz` | Filter Hz | 15 … 21400 | 21357.44 | Hz, linear | FILTER | **Read-only**; the target cutoff, published when it moves > 0.05 %; **hidden** |
| 6 | `eq_lc_hz` | Low Cut | 10 … 1000 | 10 (Off) | Hz, log `10·100^n` | EQ | < 10.01 Hz = Off |
| 7 | `eq_lc_slope` | LC Slope | 12 dB, 24 dB, 48 dB | 24 dB | choice (3) | EQ | Butterworth order 2 / 4 / 8 |
| 8 | `eq_ls_db` | Low Shelf | −18 … 18 | 0 | dB, linear | EQ | Knob FX knob 1 |
| 9 | `eq_ls_hz` | LS Freq | 20 … 1000 | 100 | Hz, log `20·50^n` | EQ | |
| 10 | `eq_lm_db` | Low Mid | −18 … 18 | 0 | dB, linear | EQ | |
| 11 | `eq_lm_hz` | LM Freq | 40 … 2000 | 250 | Hz, log `40·50^n` | EQ | |
| 12 | `eq_lm_q` | LM Q | 0.3 … 10 | 1.0 | log `0.3·(100/3)^n` | EQ | |
| 13 | `eq_md_db` | Mid | −18 … 18 | 0 | dB, linear | EQ | Knob FX SHIFT knob 1 |
| 14 | `eq_md_hz` | Mid Freq | 200 … 8000 | 1000 | Hz, log `200·40^n` | EQ | |
| 15 | `eq_md_q` | Mid Q | 0.3 … 10 | 1.0 | log | EQ | |
| 16 | `eq_hm_db` | High Mid | −18 … 18 | 0 | dB, linear | EQ | |
| 17 | `eq_hm_hz` | HM Freq | 1000 … 16000 | 4000 | Hz, log `1000·16^n` | EQ | |
| 18 | `eq_hm_q` | HM Q | 0.3 … 10 | 1.0 | log | EQ | |
| 19 | `eq_hs_db` | High Shelf | −18 … 18 | 0 | dB, linear | EQ | Knob FX knob 2 |
| 20 | `eq_hs_hz` | HS Freq | 1000 … 20000 | 8000 | Hz, log `1000·20^n` | EQ | |
| 21 | `eq_hc_hz` | High Cut | 1000 … 22000 | 22000 (Off) | Hz, log `1000·22^n` | EQ | > 21999 Hz = Off |
| 22 | `eq_hc_slope` | HC Slope | 12 dB, 24 dB, 48 dB | 24 dB | choice (3) | EQ | |
| 23 | `eq_on` | EQ On | Off/On | **On** | bool | EQ | Module power |
| 24 | `cp_threshold` | Comp Thresh | −15 … 15 | 9 | console knob scale, linear | COMP | Adept's text is the threshold in dB for the current ratio: `thresholdDb(p, ratio, compIn = true)`, "−13.6 dB" at the default ([Adept.cpp:189-195](../../Adept/src/Adept.cpp#L189)) |
| 25 | `cp_ratio` | Comp Ratio | 2:1, 4:1, 10:1 | 4:1 | choice (3) | COMP | Effective ratios 2.3 / 4.7 / 8.22 |
| 26 | `cp_attack` | Comp Attack | 0.1, 0.3, 1, 3, 10, 30 ms | 1 ms | choice (6) | COMP | RC attack resistor |
| 27 | `cp_release` | Comp Release | 0.1, 0.3, 0.6, 1.2 s, Auto | 1.2 s | choice (5) | COMP | |
| 28 | `cp_makeup` | Comp Makeup | −5 … 15 | 3 | dB, linear | COMP | Wet path only |
| 29 | `cp_mix` | Comp Mix | 0 … 100 | 100 | %, linear | COMP | Parallel compression |
| 30 | `cp_trim` | Comp Trim | −18 … 18 | 0 | dB, linear | COMP | Screen: COMP OUTPUT |
| 31 | `cp_sc_hpf` | SC HPF | 20 … 500 | 20 (Off) | Hz, log `20·25^n` | COMP | Sidechain high-pass on when > 20 Hz |
| 32 | `cp_in` | Comp In | Out/In | In | bool | COMP | **Ignored**: Adept forces `compIn = true` since 1.0.3 ([Adept.cpp:284-289](../../Adept/src/Adept.cpp#L284)); **hidden**. `host_sim` lists it as a choice because its text is "Out"/"In" |
| 33 | `cp_fade` | Fade | Off, Out, In | Off | choice (3) | COMP | AUTO FADE. Out raises the header tag; Monitor Off sets it to Off |
| 34 | `cp_fade_time` | Fade Time | 0 … 1000 (knob position) | 0 (= 1 s) | linear `1000n`, then piecewise linear to 1–60 s (0→1, 200→3, 350→6, 500→10, 650→20, 800→40, 1000→60) | COMP | |
| 35 | `cp_analog` | Comp Noise | Off/On | Off | bool | COMP | Noise floor and mains ripple. Screen: NOISE + HUM |
| 36 | `cp_mains` | Hum Freq | 50 Hz, 60 Hz | 50 Hz | choice (2) | COMP | |
| 37 | `cp_harmonics` | Comp Sat | 0 … 30 | 0 | dB, linear | COMP | 2nd harmonic. Text "+%.1f dB" |
| 38 | `comp_on` | Comp | Off/On | Off | bool | COMP | Module power |
| 39 | `cp_gr` | Comp GR | 0 … 20 | 0 | dB, linear | COMP | **Read-only** gain-reduction display (ballistics below) |
| 40 | `en_input` | Enh Input | −18 … 18 | 0 | dB, linear | ENHANCE | Screen: ENH INPUT |
| 41 | `en_output` | Enh Output | −18 … 18 | 0 | dB, linear | ENHANCE | Screen: ENH OUTPUT |
| 42 | `en_xover1` | Enh Xover 1 | 15.625 … 21357.437 | 90 | Hz, log `15.625·1366.876^n` | ENHANCE | LOW \| LOW MID |
| 43 | `en_xover2` | Enh Xover 2 | 15.625 … 21357.437 | 500 | Hz, log | ENHANCE | LOW MID \| MID |
| 44 | `en_xover3` | Enh Xover 3 | 15.625 … 21357.437 | 2594 | Hz, log | ENHANCE | MID \| PRESENCE |
| 45 | `en_xover4` | Enh Xover 4 | 15.625 … 21357.437 | 9310 | Hz, log | ENHANCE | PRESENCE \| AIR |
| 46 | `en_gain_a` | Enh A Gain | 0 … 48 | 0 (Off) | linear `48n` | ENHANCE | Post-gain `dB(G − 58)`; < 0.05 = Off |
| 47 | `en_gain_b` | Enh B Gain | 0 … 48 | 0 (Off) | linear | ENHANCE | |
| 48 | `en_gain_c` | Enh C Gain | 0 … 48 | 0 (Off) | linear | ENHANCE | |
| 49 | `en_gain_d` | Enh D Gain | 0 … 48 | 0 (Off) | linear | ENHANCE | |
| 50 | `en_gain_e` | Enh E Gain | 0 … 48 | 0 (Off) | linear | ENHANCE | Drives the AIR page's kite window |
| 51 | `en_width_a` | Enh A Width | 0 … 3 | 1 | skew 0.63092975: `3·n^1.585` (n = 0.5 → 1) | ENHANCE | Quantised to 0.01; text "Mono" / "×1.00" |
| 52 | `en_width_b` | Enh B Width | 0 … 3 | 1 | skew | ENHANCE | |
| 53 | `en_width_c` | Enh C Width | 0 … 3 | 1 | skew | ENHANCE | |
| 54 | `en_width_d` | Enh D Width | 0 … 3 | 1 | skew | ENHANCE | |
| 55 | `en_width_e` | Enh E Width | 0 … 3 | 1 | skew | ENHANCE | |
| 56 | `en_solo_a` | Enh A Solo | Off/On | Off | bool | ENHANCE | Any solo raises the header tag; Monitor Off clears all |
| 57 | `en_solo_b` | Enh B Solo | Off/On | Off | bool | ENHANCE | |
| 58 | `en_solo_c` | Enh C Solo | Off/On | Off | bool | ENHANCE | |
| 59 | `en_solo_d` | Enh D Solo | Off/On | Off | bool | ENHANCE | |
| 60 | `en_solo_e` | Enh E Solo | Off/On | Off | bool | ENHANCE | |
| 61 | `en_bypass_a` | Enh A Bypass | Off/On | Off | bool | ENHANCE | No enhancement, width 1 |
| 62 | `en_bypass_b` | Enh B Bypass | Off/On | Off | bool | ENHANCE | |
| 63 | `en_bypass_c` | Enh C Bypass | Off/On | Off | bool | ENHANCE | |
| 64 | `en_bypass_d` | Enh D Bypass | Off/On | Off | bool | ENHANCE | |
| 65 | `en_bypass_e` | Enh E Bypass | Off/On | Off | bool | ENHANCE | |
| 66 | `en_punch` | Enh Attack | 0 … 5 | 3 | ms, linear `5n`; quantised to 0.1 ms in the DSP | ENHANCE | `host_sim` lists 51 choices because its text is quantised |
| 67 | `en_direct` | Enh Dry | −48 … 0 | 0 | dB, linear | ENHANCE | ≤ −47.95 = Off |
| 68 | `enh_on` | Enh On | Off/On | Off | bool | ENHANCE | Module power |
| 69 | `lim_drive` | Lim Drive | 0 … 24 | 0 | dB, linear | LIMIT | Knob FX SHIFT knob 2 |
| 70 | `lim_ceiling` | Lim Ceiling | −12 … 0 | −0.3 | dB, linear | LIMIT | Knob FX SHIFT knob 3 |
| 71 | `lim_release` | Lim Release | 1 … 1000 | 100 | ms, log `1000^n` | LIMIT | LIMIT mode only |
| 72 | `lim_mode` | Lim Mode | Clip, Limit | Limit | choice (2) | LIMIT | |
| 73 | `limit_on` | Limit On | Off/On | **On** | bool | LIMIT | Module power (the binding's default is Off; Adept declares On) |
| 74 | `lim_gr` | Limit GR | 0 … 20 | 0 | dB, linear | LIMIT | **Read-only** gain-reduction display |
| 75 | `meters` | Meters | Off/On | On | bool | plugin | Gates the meters, the GR displays and the Scene clock; never the audio |
| 76 | `in_level` | In Level | −60 … 6 | −60 | dB, linear | plugin | **Read-only**; after INPUT. Text "-inf dB" at ≤ −59.95 |
| 77 | `in_hold` | In Hold | −60 … 6 | −60 | dB, linear | plugin | **Read-only** peak hold |
| 78 | `out_level` | Out Level | −60 … 6 | −60 | dB, linear | plugin | **Read-only**; after OUTPUT |
| 79 | `out_hold` | Out Hold | −60 … 6 | −60 | dB, linear | plugin | **Read-only** peak hold |
| 80 | `enh_in_lvl` | Enh In Lvl | −60 … 0 | −60 | dB, linear | plugin | **Read-only**; before ENHANCE, −60 while ENHANCE is off |
| 81 | `enh_out_lvl` | Enh Out Lvl | −60 … 0 | −60 | dB, linear | plugin | **Read-only**; after ENHANCE |
| 82 | `monitor` | Monitor | 0 … 4 | 0 | code, linear `4n` | plugin | **Read-only** header-tag code: 0 "-", 1 "Comp Fade Out", 2 "Enhance Solo", 3 "Comp Fade Out +1", 4 "Enhance Solo +1". `host_sim` lists it as a choice |
| 83 | `monitor_clear` | Monitor Off | Off/On | Off | bool | plugin | Momentary: on its rising edge Fade → Off, every solo → Off, and itself → Off |
| 84 | `anim` | Anim | 0 … 15 | 0 | linear | plugin | **Read-only**; added 1.0.1, not stepped since 1.1.0 (always 0); **hidden** |
| 85 | `scene` | Scene | 0 … 19 | 16 | frame, linear `19n` | plugin | **Read-only** scene-clock frame (1.1.0) |

Text conventions: `signedDb` = "0.0 dB" when |v| < 0.05, else "%+.1f dB". Parameters for which `formatValue` returns false (Meters, Monitor Off, Anim, Scene, the choices and bools) use the SDK's default text ([Adept.cpp:178-203](../../Adept/src/Adept.cpp#L178)).

## Modules

Every module's fields are declared through its shared binding in field order ([Adept.cpp:74-78](../../Adept/src/Adept.cpp#L74), [Adept.cpp:231-239](../../Adept/src/Adept.cpp#L231)); only the power field's default is overridden. All five modules are prepared in `prepare()` with the host sample rate (44100 if ≤ 0).

**Parameter polling** ([Adept.cpp:256-305](../../Adept/src/Adept.cpp#L256)), once per `process()` call and in `prepare()` / `reset()`: the Monitor Off edge is handled first; then every non-display parameter's normalised value is compared with the last one seen, and only the modules owning a changed parameter get `setSettings()` (all of them after `prepare()` / `reset()`). Changes therefore reach the DSP at host-block boundaries; the modules smooth from there.

| Module | Doc | How Adept wires it |
|---|---|---|
| FILTER | [../dsp/filter.md](../dsp/filter.md) | All 4 fields (#2–#5). Power default Off. `flt_hz` (#5) is a read-only read-out, `filter_.cutoffHz()` published at the display rate when it moves by more than 0.05 % (meters on or off). No page of its own: CUTOFF and RESONANCE are on MAIN. |
| EQ | [../dsp/eq.md](../dsp/eq.md) | All 18 fields (#6–#23). Power default **On**; flat at Init, so bit-transparent. |
| COMP | [../dsp/comp.md](../dsp/comp.md) | All 16 fields (#24–#39). Power default Off. **`compIn` is forced true** whatever `cp_in` says ([Adept.cpp:284-289](../../Adept/src/Adept.cpp#L284)). Threshold text overridden (dB for the current ratio). Sidechain = its own input (the EQ output). Its AUTO FADE Out (`kStop`) is header-tag source 1. GR read-out: below. |
| ENHANCE | [../dsp/enhancer.md](../dsp/enhancer.md) | All 29 fields (#40–#68). Power default Off. Prepared with `maxBlock = 512`. Its solos (`kSolo`) are header-tag source 2. Enh In / Out meters tap either side of it. |
| LIMIT | [../dsp/limit.md](../dsp/limit.md) | All 6 fields (#69–#74). Power default **On** (ceiling −0.3 dB, drive 0). Its 64-sample latency is the plugin's. GR read-out: below. |

Plugin-level stages and read-outs:

- **Input / Output** gains: `SmoothGain` ([amount.md](../dsp/amount.md)): target `powf(10, dB/20)`; per sample `g = target + (g − target)·exp(−1/(0.020·fs))` (float); snaps when `|g − target| < 1e-6·(1 + target)`; skipped entirely while both are 1.0. Snapped on `reset()`.
- **Meters** ([meters.md](../dsp/meters.md)): `PeakMeter` on block peaks in dB (floor −60): IN and OUT fall 20 dB/s with a 1.5 s hold falling 20 dB/s; Enh In / Out fall 24 dB/s with no hold ([Adept.cpp:413-416](../../Adept/src/Adept.cpp#L413)).
- **Gain-reduction displays** ([Adept.cpp:319-325](../../Adept/src/Adept.cpp#L319)): per display update, `gr = −20·log10(max(gmin, 1e-6))` dB (0 if `gmin ≥ 1`), capped at 20; `shown = gr + (shown − gr)·(gr > shown ? 0.001 : 0.895)`; below 0.01 → 0. `gmin` is the smallest module gain since the last update (COMP: `min G`; LIMIT: `min |y|/|d|`).
- **Display publisher** ([module-bindings.md](../dsp/module-bindings.md#read-outs-display_publisherh), `params/display_publisher.h`): at most 25 updates a second (`period = (int)(fs/25)` samples), at most 8 host notifications per update, round robin. Slots: In Level and In Hold (step 0.5 dB, rest −60), Out Level and Out Hold (0.5, −60), Comp GR and Limit GR (0.2 dB, rest 0), Enh In / Out (1.0, −60) ([Adept.cpp:93-100](../../Adept/src/Adept.cpp#L93)). METERS off publishes the rest values once, then nothing.
- **Monitor tag**: `monitor::tagCode` over {COMP fade Out, ENHANCE solo}: first active source (1..2) plus 2 per further active source; published with tolerance 0.5 at the display rate.
- **Scene clock**: below, in MPC-specific behaviour.

## Programs

Every program starts from the defaults and changes only the listed ids ([Adept.cpp:428-459](../../Adept/src/Adept.cpp#L428)). Values are plain; choices are indices. Programs set every parameter (display parameters to their defaults, Scene to 16) and trigger `reset()`.

| # | Name | Non-default values |
|---|---|---|
| 0 | Init | none (EQ on and flat, LIMIT on at −0.3 dB) |
| 1 | Clean Slate | `eq_on` Off, `limit_on` Off (pure 64-sample delay) |
| 2 | Master Glue | `comp_on` On, `cp_threshold` 6, `cp_ratio` 2:1, `cp_attack` 30 ms, `cp_release` Auto, `cp_makeup` 2 dB, `cp_sc_hpf` 90 Hz, `lim_drive` 2 dB |
| 3 | Loud And Clear | `eq_lc_hz` 25 Hz, `eq_ls_db` +1 dB, `eq_hs_db` +1.5 dB, `comp_on` On, `cp_threshold` 3, `cp_attack` 10 ms, `cp_release` Auto, `cp_sc_hpf` 90 Hz, `enh_on` On, `en_gain_e` 10, `lim_drive` 6 dB, `lim_release` 60 ms (the code also sets `cp_makeup` 3, which is the default) |
| 4 | Warm Tilt | `eq_lc_hz` 25 Hz, `eq_ls_db` +2.5 dB, `eq_ls_hz` 120 Hz, `eq_hs_db` −2 dB, `eq_hs_hz` 9000 Hz |
| 5 | Bright Air | `eq_lm_db` −1.5 dB, `eq_lm_hz` 300 Hz, `eq_hs_db` +3 dB, `eq_hs_hz` 12000 Hz, `enh_on` On, `en_gain_d` 8, `en_gain_e` 14, `lim_drive` 1 dB |
| 6 | Clean Up | `eq_lc_hz` 30 Hz, `eq_lc_slope` 48 dB, `eq_lm_db` −2.5 dB, `eq_lm_q` 1.4, `eq_hc_hz` 18000 Hz (the code also sets `eq_lm_hz` 250, the default) |
| 7 | Filter Sweep | `filter_on` On, `flt_knob` 6.5 (cutoff 1706 Hz), `flt_res` High |

Program values are stored plain and pass through `toNormalised` / `toPlain` in `float` when applied, so log-mapped values (e.g. 25 Hz) land within float rounding of the number written.

## MPC Sample Knob FX

From [plugin.json](../../Adept/plugin.json) (`shortName` "Adept"); the mapping is as permanent as the parameter order:

| Knob | Parameter | Label |
|---|---|---|
| 1 | 8 `eq_ls_db` Low Shelf | Low |
| 2 | 19 `eq_hs_db` High Shelf | High |
| 3 | 0 `output` Output | Output |
| SHIFT 1 | 13 `eq_md_db` Mid | Mid |
| SHIFT 2 | 69 `lim_drive` Lim Drive | Drive |
| SHIFT 3 | 70 `lim_ceiling` Lim Ceiling | Ceiling |

All six act at Init (EQ and LIMIT are on); knob 3 is the suite's level slot (Adept has no Mix).

## Screens

Suite-wide rules (grid, accent rule, chosen segments, Q-Link floor, story windows, 8-bit chrome): [../ui/design-language.md](../ui/design-language.md) and [DESIGN.md](../../DESIGN.md). Adept's skin is generated by [make_skin.py](../../Adept/ui/make_skin.py) with `skin_kit.use_grid(3)`, `use_family("ADEPT")` and `knob_style="pixel"`; never edit `skins/` by hand.

**Colour.** Family "gold on charcoal" (`skin_kit.FAMILIES["ADEPT"]`): main/accent `AD_GOLD` `#f0c840` (light shade `#fae496`), deep band charcoal `#1e1c1a`. Module hues: FILTER cream `#e8dec4`, EQ gold `#f0c840`, COMP brass `#dab03c`, ENHANCE pale gold `#f6e284`, LIMIT bronze `#c4963a`. Monitor states (the header tag, SOLO) use the suite's monitor magenta `#ff3d9a`. The world behind the pages: gold dunes at sunset, a temple, a robed sage and a Windhund (a fawn sighthound) (`pixel_art.WORLDS["ADEPT"]`).

**Layout.** Header (60 px), a live strip under it, then four panels (columns) of three rows. Each column is one Q-Link column: hardware Q-Links 13–16 are row 1 of columns 1–4, 9–12 row 2, 5–8 row 3; Q-Links 1–4 (the fourth row) are always unassigned. The bottom-right Q-Link (8) is the page's output where the page has one. 69 of the 84 page slots are on Q-Links. In the MPC's Program mode the Q-Links map to parameters 0–15 in order (`Q-Links.json`, "Program Mode Q-Links").

**Keys** (function keys in signal order) and sub-pages: MAIN · EQ (LOW, HIGH) · COMP · ENHANCE (ENHANCE, AIR) · LIMIT. FILTER has no page of its own.

**Header** (every page): the sub-page row on EQ and ENHANCE; the monitor tag (Monitor #82, magenta, shows "COMP FADE OUT" or "ENHANCE SOLO"; tapping it sets Monitor Off #83); the IN and OUT meters (level #76 / #78 with peak hold #77 / #79); the METERS switch (#75); the page's module power switch (EQ On, Comp, Enh On, Limit On; none on MAIN). All touch only.

Per page, top to bottom in each column; `#` = parameter index; "touch" = not on a Q-Link; "window" = a story window in a free row:

**MAIN** (title MAIN). Strip: the five chain blocks FILTER, EQ, COMP, ENHANCE, LIMIT (#4, #23, #38, #68, #73; lit = on; tap to switch; touch) and the Windhund's window. Q-Links 12 of 12.

| Column | Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | FILTER · INPUT | CUTOFF #2 (large; ring empty at Open) | RESONANCE #3 (segment NONE/MED/HIGH/MAX; greys at Open) | INPUT #1 (bipolar) |
| 2 | EQ (dims with EQ On) | LOW SHELF #8 | MID #13 | HIGH SHELF #19 |
| 3 | COMP (dims with Comp) | THRESHOLD #24 (large, dot at value) | MAKEUP #28 | MIX #29 |
| 4 | LIMIT · OUTPUT | DRIVE #69 (large) | CEILING #70 (dot at value) | OUTPUT #0 |

**EQ · LOW**. Strip: In Level / Out Level (#76 / #78). Q-Links 10 of 12.

| Column | Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | LOW CUT | FREQUENCY #6 | SLOPE #7 (segment; grey while LOW CUT is Off) | window: heat shimmer |
| 2 | LOW SHELF | GAIN #8 | FREQUENCY #9 | window: the temple and its fire bowl |
| 3 | LOW MID | GAIN #10 | FREQUENCY #11 | Q #12 |
| 4 | MID | GAIN #13 | FREQUENCY #14 | Q #15 |

**EQ · HIGH**. Strip: In / Out Level. Q-Links 10 of 12. Column 4 repeats MID so that knob is the centre band on both EQ pages.

| Column | Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | HIGH MID | GAIN #16 | FREQUENCY #17 | Q #18 |
| 2 | HIGH SHELF | GAIN #19 | FREQUENCY #20 | window: the sage's orb |
| 3 | HIGH CUT | FREQUENCY #21 (ring empty at Off) | SLOPE #22 (grey while Off) | window: the obelisk |
| 4 | MID | GAIN #13 | FREQUENCY #14 | Q #15 |

**COMP** (title BUS COMPRESSOR). Strip: Comp GR (#39, value and bar). Q-Links 10 of 12.

| Column | Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | COMPRESSOR | THRESHOLD #24 | ATTACK #26 (knob with list) | RELEASE #27 (knob with list) |
| 2 | RATIO · SIDECHAIN | RATIO #25 (segment) | HIGH-PASS #31 | window: the temple |
| 3 | SATURATION | 2ND HARMONIC #37 | NOISE + HUM #35 (switch, on Q-Link) | HUM #36 (segment, touch; shown while NOISE + HUM is on, else "NOISE + HUM OFF") |
| 4 | MAKEUP · MIX | MAKEUP #28 | MIX #29 | COMP OUTPUT #30 (bipolar) |

COMPRESSOR IN (#32) is not on the screen.

**ENHANCE** (title ENHANCER). Strip: Enh In / Out Lvl (#80 / #81). Q-Links 8 of 12 (the SOLO | BYPASS row is touch only).

| Column | Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | A · LOW | GAIN #46 | WIDTH #51 (bipolar, ×1.00 at centre) | SOLO #56 \| BYPASS #61 (touch) |
| 2 | B · LOW MID | GAIN #47 | WIDTH #52 | SOLO #57 \| BYPASS #62 (touch) |
| 3 | C · MID | GAIN #48 | WIDTH #53 | SOLO #58 \| BYPASS #63 (touch) |
| 4 | D · PRESENCE | GAIN #49 | WIDTH #54 | SOLO #59 \| BYPASS #64 (touch) |

A band's BYPASS greys its GAIN and WIDTH. SOLO is a monitor (magenta).

**ENHANCE · AIR** (title ENHANCER · AIR). Strip: Enh In / Out Lvl. Q-Links 10 of 12.

| Column | Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | E · AIR | GAIN #50 | WIDTH #55 | SOLO #60 \| BYPASS #65 (touch) |
| 2 | XOVER · ATTACK | window: the kite (knob window on #50) | PRESENCE \| AIR #45 | ATTACK #66 |
| 3 | CROSSOVER | LOW \| LOW MID #42 | LOW MID \| MID #43 | MID \| PRESENCE #44 |
| 4 | LEVEL | DRY #67 | ENH INPUT #40 (bipolar) | ENH OUTPUT #41 (bipolar) |

**LIMIT** (title LIMITER), the finishing page. Strip: Limit GR (#74, value and bar captioned CLIPPING or LIMITING by Lim Mode) and the Out Level value (#78). Q-Links 9 of 12.

| Column | Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|---|
| 1 | LIMITER | MODE #72 (segment CLIP/LIMIT) | RELEASE #71 (shown in LIMIT mode, else "LIMIT ONLY") | window: the obelisk |
| 2 | COMP · AUTO FADE (dims with Comp) | AUTO FADE #33 (segment OFF/OUT/IN, monitor, touch) | FADE TIME #34 (shown while Fade is Out or In, else "FADE OFF") | window: the sage's orb |
| 3 | COMP | THRESHOLD #24 | MAKEUP #28 | MIX #29 |
| 4 | LIMIT · OUTPUT | DRIVE #69 | CEILING #70 | OUTPUT #0 |

Columns 3 and 4 are the same panels, on the same Q-Links, as MAIN's.

**Story windows** (`AuxioxModules/ui/stories.py`, PLAN). Each window's film strips take their frame from Scene (#85): 0–7 LOOP, 8–15 HIT, 16–19 REST. A window's moving parts show only while METERS is on and its module is on (EQ On for the EQ windows, Comp for COMP's temple and LIMIT's orb, Limit On for LIMIT's obelisk, Enh On for the kite; MAIN's dog needs only METERS). Still poses for HIT and REST are separate images selected by `RangedEnabling` on Scene ranges 8–15 and 16–19.

| Page | Window | Loop / hit / rest |
|---|---|---|
| MAIN strip | the Windhund (dog spot) | awake, wagging / ears up and a bark / asleep |
| EQ · LOW | heat shimmer over the dunes | bands waver / a bright ripple / still air |
| EQ · LOW | the temple, a fire bowl on its steps | fire flickers / it flares and throws sparks / unlit |
| EQ · HIGH | the orb on the sage's staff | pulses / squeezed narrow and springs back / dim |
| EQ · HIGH | an obelisk on the dunes | tip glints / a wave of sand breaks against it / calm |
| COMP | the temple | as on EQ · LOW |
| ENHANCE · AIR | the kite | bobs / a gust lifts it / (see knob window) |
| LIMIT | the obelisk | as on EQ · HIGH |
| LIMIT | the orb | as on EQ · HIGH |

**Knob window** (1.3.0, `stories.KNOBS`): the AIR kite follows Enh E Gain (#50) in 5 levels (level 0 = Off, the kite on the sand; higher gain, higher kite), selected by `RangedEnabling` over 101 steps of the parameter; while ENHANCE is off it shows level 0. In REST it keeps its level, still.

## MPC-specific behaviour a port must replace

| MPC behaviour | Where | What a desktop port should do |
|---|---|---|
| **Read-out parameters.** Meters (#76–#81), GR (#39, #74), Filter Hz (#5), Monitor (#82), Scene (#85) are host parameters the plugin writes with `set()` + `notifyHostParameterChanged` (VST2 `audioMasterAutomate`), throttled to 25 Hz and 8 notifications per update, because a film strip or label bound to a parameter is the only way to animate the MPC skin. | [Adept.cpp:327-353](../../Adept/src/Adept.cpp#L327), [module-bindings.md](../dsp/module-bindings.md#read-outs-display_publisherh) | Keep the parameters (ids and order are permanent and saved in state) but mark them read-only / non-automatable, or hidden; drive the editor from audio-thread atomics read on a GUI timer instead of host notifications. Never let a host write them back into the DSP (Adept's poll already skips them). |
| **Scene clock** (#85, 1.1.0): a 20-frame read-only parameter stepped from the *input* peak (before INPUT), only while METERS is on: LOOP 0–7 at 6 fps while audio plays; HIT 8–15 once at 8 fps on an onset (block peak > −34 dBFS and > 2× a slow follower with 0.2 s rise / 0.4 s fall, at least 0.12 s apart; a new onset restarts HIT only from frame 11 on); REST 16–19 at 2 fps after 2 s of block peaks under −60 dBFS (wakes at ≥ −50 dBFS). Starts at 16. Written as `frame/19`, nudged one float step up where that would truncate low. `reset()` adopts the saved frame. | [Adept.cpp:146](../../Adept/src/Adept.cpp#L146), [Adept.cpp:175](../../Adept/src/Adept.cpp#L175), `SceneClock` in [module-bindings.md](../dsp/module-bindings.md#read-outs-display_publisherh) | Run the same detector (or a GUI-side equivalent fed by an atomic input peak) and animate the windows in the editor at the GUI frame rate. Keep parameter #85 for state compatibility; it carries no sound. |
| **Anim** (#84): added in 1.0.1 to step the sage's 16-frame animation at 8 Hz because the MPC ignores a film strip's `animated` flag; not stepped since 1.1.0 (`FrameClock` is never prepared or ticked), so it stays 0. | [Adept.cpp:89](../../Adept/src/Adept.cpp#L89), [Adept.cpp:419](../../Adept/src/Adept.cpp#L419) | Keep the id and slot; ignore it. |
| **Parameter 0 nudge**: on every prepare the MPC host sets parameter 0 to 1.0 or 0.0 and straight back (SDK `docs/host-contract.md`). Output (#0) is there because a momentary change of a smoothed output trim is harmless. | [Adept.cpp:70](../../Adept/src/Adept.cpp#L70) | Nothing to emulate; keep Output at index 0 for state compatibility. |
| **`formatValue` strings** (custom units, "Open", "Off", "-inf dB", "×1.00", the threshold in dB) | [Adept.cpp:178-203](../../Adept/src/Adept.cpp#L178) and each binding's `format()` | Reproduce as the parameters' value-to-text functions (JUCE `AudioParameterFloat` string-from-value, VST3 `getParamStringByValue`). |
| **Monitor Off** (#83): a bool the skin's tag writes; the audio thread acts on its rising edge, writes Fade and the solos to Off and itself back to Off with host notifications. A state saved with it On does not fire on load. | [Adept.cpp:258-267](../../Adept/src/Adept.cpp#L258) | Make the tag a GUI button that sets `cp_fade` and the five solos to 0 through the host's parameter-edit gestures; keep #83 as a hidden parameter for state compatibility. |
| **COMPRESSOR IN** (#32) is ignored (forced In). | [Adept.cpp:284-289](../../Adept/src/Adept.cpp#L284) | Keep ignoring it; keep the id. |
| **Parameters polled once per host block**; module changes start at block boundaries. | [Adept.cpp:144](../../Adept/src/Adept.cpp#L144) | Same, or per sub-block; the modules smooth internally. For a bit-exact match with automation, apply changes at the same sample positions. |
| **Internal chunking** of 512 frames and in-place I/O. | [Adept.cpp:148-172](../../Adept/src/Adept.cpp#L148) | Any block size works; output does not depend on it (except the ENHANCE edge cases in [enhancer.md](../dsp/enhancer.md#sample-rate-block-size-latency)). |
| **Flush-to-zero** around `process()` (SDK `ScopedDenormalsOff`). | SDK `mpc_plugin.h` | Use `juce::ScopedNoDenormals` or the equivalent; the DSP relies on it. |
| **State format**: SDK chunk `"MPCP"`, version 2, then per parameter `{u8 idLen, id, f32 plain, f32 normalised}`, matched by id on load. | SDK `mpc_plugin.h` | To open users' MPC presets, parse this chunk and map by id. |
| **Built-in programs** as VST2 programs (load = set every parameter, then `reset()`). | [Adept.cpp:368-380](../../Adept/src/Adept.cpp#L368) | Factory presets with the same values. |
| **Knob FX** mapping and Q-Link maps (`plugin.json`, `Q-Links.json`). | | Hardware-only; a port may expose the same six parameters as macro controls. |
| **Screens**: film-strip PNGs and `TUI.json` for a 4 × 3 grid with no animation by itself. | `ui/make_skin.py` | Rebuild the layout from the page tables above; animate natively. |

## Verification

[Adept/tests/acceptance_test.cpp](../../Adept/tests/acceptance_test.cpp), 61 checks, all PASS on 2026-11-30 (build and run from the SDK root with the command in its header):

- **EQ**: flat defaults bit-exact; off untouched; bell, shelves and cuts measured (see [eq.md](../dsp/eq.md#tests)); a gain jump glides.
- **LIMIT**: off = exact 64-sample delay and below the ceiling bit-exact, at 44.1 / 48 / 96 kHz; never above the ceiling in either mode; CLIP 73.9 % vs LIMIT 2.7 % of samples on the ceiling; release reduces by exactly the needed −6.3 dB and recovers.
- **COMP binding**: Punchline's ids; fade-time taper (500 → 10 s).
- **Plugin**: 86 parameters; Anim #84 and Scene #85 last, read-only; ids unique; names unique and ≤ 12 characters; Output is #0 at 0 dB and only turns down; the Knob FX indices; power defaults (EQ and LIMIT on); latency 64.
- **Init is transparent**: bit-exact, 64 samples late, at 44.1 and 48 kHz; Clean Slate is an exact delay.
- **The ceiling holds**: +18 dB input with every module on peaks at exactly 0.966051 (−0.3 dB); the GR read-outs move.
- **Chain order**: FILTER → EQ → COMP → ENHANCE → LIMIT run by hand matches the plugin bit for bit (largest difference 0).
- **Header tag**: "Comp Fade Out +1" with AUTO FADE Out and a solo; the clear; a saved Monitor Off does not act.
- **Programs**: Init = defaults; each other program differs; all play finite audio under 0 dBFS (loudest peak 0.966).
- **Meters never change the audio** (bit-exact with METERS off); meters off rest.
- **COMPRESSOR IN** Out compresses bit-identically to In.
- **Scene**: REST on silence, awake with audio, integer frames, at 44.1 and 48 kHz with random 32–512 blocks; still with METERS off; Anim stays 0.
- **Robustness**: random settings every block, random blocks 1–511, full-scale noise, 44.1 / 48 / 96 kHz: finite, peak 0.966.
- **CPU**: 112 ns per stereo frame.

`host_sim … test`: 20 / 20 PASS, no warnings (state round trip of all 86 parameters, in-place processing, silence, no NaN/denormals). The ENHANCE module's own test is in [enhancer.md](../dsp/enhancer.md#tests).

To null-test a port against the MPC build, use the reference renders and the procedure in [../sound-reference.md](../sound-reference.md). Remember the 64-sample latency, the float parameter mapping, and that COMP with Comp Noise on uses a fixed-seed LCG.

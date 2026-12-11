# Azoth, by Auxiox

Drum punch and character for the MPC: a zero-latency **transient shaper**, then **harmonics** (bass harmonics, an exciter, a mid compressor, a high shelf and a clip / limit stage), then the measured **MPC2000 / MPC3000 output stage**, with a dry/wet mix whose dry path is delayed to match. Azoth is the drum plugin of the Auxiox suite (Azoth, Calcinator, Athanor, Adept). It takes over Punchline's SHAPER, HARMONICS and OUTS; Punchline's COMP and FILTER go to Adept, and its ECHO went to Athanor.

**Requirements:** MPC OS **3.10.1 or later**, with **Preferences → Enhancements (Beta) → Enable Enhancements** and **External Plugin Support** switched on. It runs on 32-bit and 64-bit MPCs.

**MPC Sample:** Azoth also runs there as a Knob FX (firmware 1.4.0 or later; MIDI Config → Dev Enhancements (Beta), then Custom Plug-In Support), installed through the MPC Sample's microSD card in SD Card Access mode (`docs/knob-fx.md`). Its knobs are **Attack**, **Sustain** and **Mix**; with SHIFT, **Att Sens**, **Att Dur** and **Sus Dur**. They are all SHAPER controls: HARMONICS and OUTS are off at Init, and the MPC Sample has no screen to switch them on.

## Signal flow

```
in × Input ─┬─► SHAPER ─► HARMONICS ─► OUTS ─► wet ─┐
            │                                       ├─► Mix ─► × Output ─► out
            └─► dry, delayed 95 samples to match ───┘
```

- **SHAPER first:** it shapes each hit's attack and sustain before anything reacts to the peaks. Its own trim and ceiling (Off, Clip, Limit) sit at its output.
- **HARMONICS next:** the harmonics follow the shaped hit, and its clip or limit stage is the drum chain's peak catcher.
- **OUTS last:** the old machines' output, through which everything inside them played.
- **Power:** each module switches on and off (MAIN's chain blocks, and the header switch on its pages) with a 30 ms crossfade. At Init the SHAPER is on (at its defaults it changes nothing yet), HARMONICS and OUTS are off.
- **Mix** blends the whole chain with the dry signal, delayed by the chain's 95 samples, so a parallel setting has no comb filtering. While **LISTEN** plays the shaper's detector, Mix is held at 100 %.
- **Latency:** 95 samples (2.2 ms at 44.1 kHz), always the same: a module that is off still delays by its latency. **CPU:** about 160 ns per stereo frame on a Mac with all three modules on (the MPC is 10–40× slower; the host simulator measures 0.1 % of a block at Init).

## Keys and pages

The MPC shows four function keys under the screen, in signal order: **MAIN**, **SHAPER** (press again for **DETECTOR**), **HARMONICS** (press again for **EXCITER**), **OUTS**. Pages use the Auxiox suite's grid: four panels of three rows, one Q-Link column each (row 1 is the top knob; the fourth Q-Link row is left free). Colour family: verdigris (SHAPER lime, HARMONICS verdigris, OUTS mint).

- **MAIN:** the three modules as chain blocks (lit = on; tap to switch), each module's main controls, and MIX · LEVEL (Mix, Input, Output).
- **SHAPER:** ATTACK and SUSTAIN (amount, sensitivity, duration), SHAPE (the attack and sustain curves, the ratio exponent), MIX · LEVEL. The live strip draws the shaped hit, the hit light and the shaper's gain.
- **DETECTOR:** the detector's high-pass, low-pass and LISTEN; TRIM · CEILING (the shaper's level into its ceiling, the ceiling mode and level); SHAPE and MIX · LEVEL again in columns 3 and 4.
- **HARMONICS:** BASS, EXCITER (amount, presence), MID · HIGH and CLIPPER, each section with its IN switch. The live strip shows the bass harmonics, the exciter, the mid compressor's and the clipper's work.
- **EXCITER:** the harmonics' input (HARM INPUT) under a window onto the alchemist, the exciter's attack and width, and MID · HIGH and CLIPPER again in columns 3 and 4.
- **OUTS:** AIR and MODEL, the output stage's frequency response over columns 2 and 3, and MIX · LEVEL in column 4.
- **Header:** the IN / OUT meters, the METERS switch, the page's module switch (SHAPER ON), and a pink tag while LISTEN is on; tap it to switch LISTEN off.

### Screen map

<!-- screen-map:start -->
The skin's pages, generated from the skin (`ui/make_skin.py --update-readme`). Each panel is one Q-Link
column: row 1 is the top knob of that column. A panel marked IN dims while that switch is off.

**MAIN**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| SHAPER | ATTACK AMOUNT (`Attack`) | SUSTAIN AMOUNT (`Sustain`) | SUSTAIN DURATION (`Sus Duration`) |
| HARMONICS | BASS (`Bass Amount`) | EXCITER (`Exciter`) | CLIP DRIVE (`Clip Drive`) |
| OUTS | AIR (`Outs Air`) | MODEL (`Outs Model`) | – |
| MIX · LEVEL | MIX (`Mix`) | INPUT (`Input`) | OUTPUT (`Output`) |

**SHAPER**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| ATTACK | AMOUNT (`Attack`) | SENSITIVITY (`Att Sens`) | DURATION (`Att Duration`) |
| SUSTAIN | AMOUNT (`Sustain`) | SENSITIVITY (`Sus Sens`) | DURATION (`Sus Duration`) |
| SHAPE | ATTACK SHAPE (`Att Shape`) | SUSTAIN SHAPE (`Sus Shape`) | RATIO EXPONENT (`Ratio Exp`) |
| MIX · LEVEL | MIX (`Mix`) | INPUT (`Input`) | OUTPUT (`Output`) |

**SHAPER** · DETECTOR

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| DETECTOR | HIGH-PASS (`Det HPF`) | LOW-PASS (`Det LPF`) | LISTEN (`Det Listen`) |
| TRIM · CEILING | TRIM (`Shaper Trim`) | CEILING MODE (`Ceil Mode`) | CEILING (`Ceiling`) |
| SHAPE | ATTACK SHAPE (`Att Shape`) | SUSTAIN SHAPE (`Sus Shape`) | RATIO EXPONENT (`Ratio Exp`) |
| MIX · LEVEL | MIX (`Mix`) | INPUT (`Input`) | OUTPUT (`Output`) |

**HARMONICS**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| BASS (IN: `Bass In`) | AMOUNT (`Bass Amount`) | FREQUENCY (`Bass Freq`) | BASS IN (`Bass In`) |
| EXCITER (IN: `Exciter In`) | AMOUNT (`Exciter`) | PRESENCE (`Presence`) | EXCITER IN (`Exciter In`) |
| MID · HIGH | MID COMP (`Mid Comp`) | HIGH SHELF (`High Shelf`) | MID IN · HIGH IN (`Mid In`, `High In`) |
| CLIPPER | DRIVE (`Clip Drive`) | MODE (`Clip Mode`) | HARM OUTPUT (`Harm Output`) |

**HARMONICS** · EXCITER

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| HARMONICS | HARM INPUT (`Harm Input`) | – | – |
| EXCITER (IN: `Exciter In`) | AMOUNT (`Exciter`) | ATTACK (`Exc Attack`) | WIDTH (`Exc Width`) |
| MID · HIGH | MID COMP (`Mid Comp`) | HIGH SHELF (`High Shelf`) | MID IN · HIGH IN (`Mid In`, `High In`) |
| CLIPPER | DRIVE (`Clip Drive`) | MODE (`Clip Mode`) | HARM OUTPUT (`Harm Output`) |

**OUTS**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| AIR · MODEL | AIR (`Outs Air`) | MODEL (`Outs Model`) | – |
| RESPONSE | the output stage's frequency response | | |
| MIX · LEVEL | MIX (`Mix`) | INPUT (`Input`) | OUTPUT (`Output`) |
<!-- screen-map:end -->

## Parameters

| # | Name | Range | Default | What it does |
|---|---|---|---|---|
| 0 | Output | -24 … +24 dB | 0.0 dB | Master level, last in the chain (parameter 0: the host nudges it on load, harmless). |
| 1 | Mix | 0 … 100 % | 100 % | The whole chain against the dry signal (delayed to match). |
| 2 | Input | -24 … +24 dB | 0.0 dB | Level into the chain and the dry path. |
| 3 | Shaper | Off / On | On | SHAPER power (MAIN's first chain block). |
| 4 | Attack | -100 … +100 % | 0 % | Boosts (+) or cuts (-) each hit's transient. |
| 5 | Att Sens | 0 … 100 % | 60 % | Attack detector sensitivity. |
| 6 | Att Duration | 0.5 … 500 ms | 8.0 ms | How long the attack change lasts. |
| 7 | Att Shape | Sharp / Medium / Round | Medium | The attack change's curve. |
| 8 | Sustain | -100 … +100 % | 0 % | Boosts (+) or cuts (-) each hit's body and tail. |
| 9 | Sus Sens | 0 … 100 % | 80 % | Sustain detector sensitivity. |
| 10 | Sus Duration | 30 … 1000 ms | 200 ms | How long the sustain change lasts. |
| 11 | Sus Shape | Linear / Curved / Soft | Linear | The sustain change's curve. |
| 12 | Shaper Trim | -24 … +24 dB | 0.0 dB | The shaper's level into its ceiling (the shaper's own Output). |
| 13 | Ceil Mode | Off / Clip / Limit | Off | The shaper's ceiling: off, a hard clip, or a limiter (instant attack, 50 ms release). |
| 14 | Ceiling | -24 … 0 dB | -0.1 dB | The ceiling's level. |
| 15 | Ratio Exp | 0 … 4 | 1.00 | Ratio exponent: how strongly the gain follows the detectors. |
| 16 | Det HPF | Off, 21 Hz … 1 kHz | 60 Hz | Detector high-pass (the sound itself is not filtered). |
| 17 | Det LPF | 1 kHz … 20 kHz, Off | 16.0 kHz | Detector low-pass. |
| 18 | Det Listen | Off / On | Off | Play the detector signal instead of the output (Mix held at 100 %). |
| 19 | Harmonics | Off / On | Off | HARMONICS power. |
| 20 | Harm Input | -24 … +24 dB | 0.0 dB | Level into HARMONICS. |
| 21 | Bass In | Out / In | In | Bass harmonics section switch. |
| 22 | Bass Amount | 0 … 100 % | 0 % | Bass harmonics level (and low make-up). |
| 23 | Bass Freq | D1 37 Hz … D#2 78 Hz | D1 37 Hz | Bass harmonics crossover, by note. |
| 24 | Mid In | Out / In | In | Mid compressor section switch. |
| 25 | Mid Comp | 0 … 100 % | 0 % | Mid band compression (at most 4 dB) and body trim. |
| 26 | Exciter In | Out / In | In | Exciter section switch (also governs Presence). |
| 27 | Exciter | 0 … 100 % | 0 % | Exciter amount. |
| 28 | Presence | 0 … 100 % | 0 % | Presence band gain. |
| 29 | Exc Attack | 0 … 5 ms | 0.0 ms | Exciter attack: transients pass less saturated. |
| 30 | Exc Width | 0 … 100 % | 0 % | Exciter stereo width (500 Hz to 9.3 kHz). |
| 31 | High In | Out / In | In | High shelf section switch. |
| 32 | High Shelf | 0 … +2.6 dB | 0.0 dB | 8 kHz shelf and high band gain. |
| 33 | Clip Drive | 0 … +24 dB | 0.0 dB | Drive into the clip / limit stage. |
| 34 | Clip Mode | Clip / Limit | Clip | The output stage: a clipper, or a 64-sample look-ahead limiter. |
| 35 | Harm Output | -24 … 0 dB | 0.0 dB | Level out of HARMONICS. |
| 36 | Outs | Off / On | Off | OUTS power. |
| 37 | Outs Model | MPC2000 / MPC3000 | MPC2000 | Which machine's measured output stage. |
| 38 | Outs Air | 0 … 100 % (steps of 5) | 50 % | The MPC2000's top-end "air" (MPC2000 only). |
| 39 | Meters | Off / On | On | The live displays (they cost the MPC some screen-thread CPU). |
| 40 | Gain Meter | read-out | 0.0 dB | The SHAPER's gain now. |
| 41 | Gain Hold | read-out | 0.0 dB | The largest recent SHAPER boost or cut (held 1 s). |
| 42 | Hit | read-out | 0 % | The transient light. |
| 43 | In Level | read-out | -inf dB | Chain input level (after Input). |
| 44 | In Hold | read-out | -inf dB | Input peak hold. |
| 45 | Out Level | read-out | -inf dB | Output level. |
| 46 | Out Hold | read-out | -inf dB | Output peak hold. |
| 47 | Bass Level | read-out | -inf dB | Level of the bass harmonics HARMONICS adds. |
| 48 | Exc Level | read-out | -inf dB | Level of the exciter's added signal. |
| 49 | Mid GR | read-out | 0.0 dB | Mid compressor gain reduction. |
| 50 | Clip GR | read-out | 0.0 dB | Clip / limit stage gain reduction. |
| 51 | Monitor | read-out | - | The header tag: Shaper Listen while LISTEN is on. |
| 52 | Monitor Off | Off / On | Off | Momentary: LISTEN off (tap the header tag). |
| 53 | Anim | read-out, 0–15 | 0 | Added in 1.0.1: the frame of the alchemist's animation; stays at 0 since 1.1.0. |
| 54 | Scene | read-out, 0–19 | 16 | Added in 1.1.0: the frame every window shows: 0–7 LOOP while audio plays, 8–15 HIT on a transient, 16–19 REST after 2 s of silence; stepped from the input's level (before INPUT) while METERS is on. |

Parameter order, ids and names are permanent once Azoth ships (projects store them).

## Programs

| # | Name | What it sets |
|---|---|---|
| 0 | Init | The SHAPER at its defaults (no change yet); HARMONICS and OUTS off. |
| 1 | Drum Punch | +40 % sharp attack, -20 % sustain, limited at -0.1 dB, through the MPC2000. |
| 2 | Snare Crack | +60 % fast attack, -30 % curved sustain, detector high-passed at 150 Hz, limited. |
| 3 | Tight Kick | +35 % attack, -60 % short sustain, limited. |
| 4 | Soft Hits | -60 % round attack, +15 % soft sustain. |
| 5 | Harmonic Kick | Full bass harmonics on D#2, a touch of mid compression, limited. |
| 6 | Parallel Smash | +100 % attack and +30 % sustain into a limiter and the MPC3000, half under the dry drums. |
| 7 | Full Chain | Drum Punch's shaper, then bass harmonics, exciter and limiter, then the MPC2000. |

The SHAPER settings come from Punchline's drum programs, the HARMONICS ones from DENSIFY's original programs.

## Release notes

What changed for players, version by version (the release pages on GitHub carry these notes; the detailed development log is under [Status](#status)).

### 1.4.1

First public release, and the first for desktop DAWs: VST3, AU and a standalone app on macOS, with the MPC's own screens and the same sound as the MPC build.

## Build and test

```
python3 tools/build.py plugins/Azoth
.sdk-tools/host_sim plugins/Azoth/build/native/azoth.dylib test --wav plugins/Azoth/build/test.wav
c++ -std=c++17 -O2 -Iframework -Iplugins/Azoth/src plugins/Azoth/tests/acceptance_test.cpp -o plugins/Azoth/build/acceptance_test && plugins/Azoth/build/acceptance_test
PY=.sdk-tools/punchline-skin-env/bin/python3; $PY plugins/Azoth/ui/make_skin.py [--preview DIR] [--update-readme]
```

The acceptance test checks the parameter list (ids, names, the Knob FX indices), that the reported latency is exact with every module off, that Mix 0 % is exactly the dry signal and Mix 50 % has no comb filtering, that Mix 100 % equals SHAPER → HARMONICS → OUTS run by hand (bit-exact), Input and Output, LISTEN with its header tag and clear, the programs, that the meters never change the audio, that Scene (#54) is appended last as a read-only display, sleeps (16–19) on silence, wakes with audio and stands still with METERS off while Anim stays at 0 (the scene clock itself: `plugins/AuxioxModules/tests/scene_clock_test.cpp`), stability under random settings at 44.1, 48 and 96 kHz, and CPU. The modules themselves were tested with Punchline (`plugins/Punchline/tests`).

## Status

- **1.0.0:** first version. Built and tested on the computer; installed on an MPC One, where all six pages draw. Not yet listened to on the device.
- **1.0.0, pixel look (2026-11-28):** only the screens changed: the sound, parameters, saved projects and the MPC Sample knobs are the same. The screens now have 8-bit knobs and verdigris green instead of the Auxiox violet for lit controls, meters and menus, and Azoth's world (a verdigris marsh by night, the alembic tower and an alchemist with a flask of mercury) behind every page and in the free columns. Images in memory: 93 MB → 71 MB; on disk: 11.1 MB → 2.1 MB, so the plugin opens faster. Installed on the MPC One, where all 6 pages draw as designed with all four suite plugins open at once (2026-11-28). The panels are frosted dark glass over the world. The character in each free column stands still: the MPC does not play animated film strips.
- **1.0.1 (2026-11-28):** the alchemist moves. Because the MPC ignores a strip's `animated` flag, Azoth drives the animation itself: a new read-only parameter, **Anim** (#53, appended last), steps through the 16 frames 8 times a second (a 2 s loop) while METERS is on, and the free columns' character strips follow it (DETECTOR and EXCITER, each while its module is on). METERS off stops it, and then it costs nothing. The sound, the other parameters, saved projects and the MPC Sample knobs are unchanged. Validate 0 / 0, host_sim 20 / 20, acceptance 40 / 40. Adept 1.0.1 proved the method on the MPC One (8.0 frames a second, measured). Installed on the MPC One (2026-11-29): the alchemist moves (timed captures on DETECTOR fit 8 frames a second).
- **1.0.2 (2026-11-29):** every window onto the world comes alive, not only the free columns: the alchemist's flask, the tower's flickering window and steam bubbling from its flask, twinkling stars, and a husky sitting beside the alembic tower, wagging its tail and flicking an ear. The moving parts are small film strips over the still page, cut from 16 moments of each window and bound to Anim; each runs only while METERS and its window's module are on. The small windows now frame the character, the dog or the landmark whole (never cut in half, each once a page, never under the emblem). Only the screens changed. Installed on the MPC One (2026-11-29); its pages were seen on the device in critique 9's captures.
- The modules are unchanged from Punchline 2.7.0, where they were verified on an MPC One.
- **1.0.3 (2026-11-29), critique 8:** only the screens changed. The EXCITER page's input panel is titled HARMONICS (it is HARMONICS' input, not the plugin's). The worlds: the moon toned so it never outshines the values, calm glass (no shapes behind values), small windows that each frame one subject whole (the alchemist, the husky, the tower, the moon) or show an emblem tile, a blend glyph for MIX, taller chain blocks, armed switches in the accent. Validate 0 / 0, host_sim 20 / 20, acceptance 40 / 40. Verified on the MPC One (2026-11-29): all pages captured for critique 9.
- **1.0.4 (2026-11-29), critique 9:** only the screens changed. Captions keep their brightness when the colours turn to verdigris (the captions of a module that is off were at 2.8:1, now about 3.9:1). DETECTOR and EXCITER show the world from two sides (one faces the other way). The windows: one emblem a page; a window with nothing whole to frame shows the sky; no subject split across two windows; no view repeated on another page. An armed choice (its module off) is outlined in dim cream, not the accent. Unused images no longer ship. Validate 0 / 0, host_sim 20 / 20, acceptance 40 / 40. Installed and verified on the MPC One (2026-11-29): all pages captured.
- **1.0.5 (2026-11-29), critique 10:** only the screens changed. EXCITER's input reads HARM INPUT. The windows: the alchemist only in two-row windows, whole; one-row windows show the sky, each unlike the others; emblems toned under the values; DETECTOR's and EXCITER's moons in different places. Scales and ticks 13 px. Validate 0 / 0, host_sim 20 / 20, acceptance 40 / 40. Installed and verified on the MPC One (2026-11-29): all pages captured.
- **1.0.6 (2026-11-29), critique 11:** only the screens changed. HIGH SHELF's glyph draws a boost from flat (it had drawn a cut at 0 dB). A bipolar ring lights its first dot as soon as the value leaves zero (ATTACK -6 % had looked like 0). MAIN's chain makes room for a window with the husky under the marsh sky, moving while METERS is on. Windows with nothing to frame are clear panes; the world's brightest sparks stay under the values. Validate 0 / 0, host_sim 20 / 20, acceptance 40 / 40. Installed on the MPC One (2026-11-29).
- **1.0.7 (2026-11-29), critique 12:** only the screens changed. HARMONICS' output reads HARM OUTPUT. OUTS' corner window shows reeds of the marsh instead of a bare swatch. Emblem roundels are toned under the values, and filter glyphs at Off draw a dim line.
- **1.0.9 (2026-11-29):** only the screens changed. The reeds on OUTS are upright cattails (on the MPC their thin stems had merged into a dark blob).
- **1.0.8 (2026-11-29), critique 13:** only the screens changed. CEILING shows a dot at its value (the fill had been empty at −24 dB, where it clamps hardest). The marsh's far props are larger and rim-lit, and move a little.
- **1.1.0 (2026-11-29), the 8-bit pass:** the windows react to the sound. A new read-only parameter, **Scene** (#54, appended last; the scene clock in `plugins/AuxioxModules/params/display_publisher.h`), is the frame every window's film strip shows: 0–7 loop at 6 frames a second while audio plays; 8–15 play once at 8 frames a second on a transient (a new hit restarts them only from frame 11 on, so a kick every half second gives one bark per kick, not a stutter); 16–19 loop at 2 frames a second once the input has been silent for 2 s (where a freshly loaded Azoth starts). It listens to the input before INPUT, only while METERS is on; Anim stays at 0. The sound, the other parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 44 / 44, scene_clock_test 65 / 65. **Screens:** every window is a scene with a job (`AuxioxModules/ui/stories.py`), moved by Scene: MAIN, the husky (asleep in silence, ears up on a hit) and fireflies over the marsh; DETECTOR, the alchemist and the husky by the water, where a frog leaps from its lily pad on every hit and lands in spreading ripples; EXCITER, the alembic boiling over with sparks and a flask on its burner; OUTS, the husky howling at the moon and fireflies flashing together on a hit. The husky is redrawn larger with its mask, blue eye, ruff and sickle tail; the alchemist is larger and rim-lit; the module emblems left the windows. The value glyphs are 8-bit (18 x 11 art px, 72 x 44). Images 77.0 MB decoded (75 before). All four suite plugins together: about 271 MB (258 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-29, files verified); on the device the dog sleeps while the music is stopped (the user, 2026-11-30).
- **1.2.0 (2026-11-30), the boxes pass (screens only):** the chrome turns 8-bit to match the art (`plugins/AuxioxModules/ui/retro.py`). Panels, windows and the strip are pixel windows with stepped corners, an ink outline and light from above; each panel title sits on a dark header plate with a rule in its module's colour. Switches are raised keys that press in when on, with a square lamp. Every meter lights in whole LED blocks, level meters hot near the top. Captions and switch words are in Silkscreen; titles, the page row and the wordmark badge in Press Start 2P (both SIL OFL). Live values, and the small numbers on scales, stay in Titillium to match what the MPC draws. The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 44 / 44, scene_clock_test 65 / 65. Images 77.0 MB decoded, unchanged; 1.61 MB on disk (1.86 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked page by page on the device the same day (fixed in 1.2.1).
- **1.2.1 (2026-11-30), the boxes pass checked on the device (screens only):** all pages captured on the MPC One; fixed: the RESPONSE graph on OUTS gets its header plate like every other panel (it still had the old underline); the header's OUT is in the pixel face like IN. The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 44 / 44, scene_clock_test 65 / 65. Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked on the device with music playing: every fix shows as built.
- **1.3.0 (2026-11-30), knob windows (screens only):** a window follows a knob on its page, so the picture shows what the knob does; the scene clock (loop, hit, rest) runs on top. MAIN's OUTS window and OUTS' top window follow AIR (`Outs Air`, #38): one dim firefly at 0 % to a swarm of 16 at 100 %, more lit at once. One firefly in MPC3000 mode (AIR does nothing there) or while OUTS is off. The knob is drawn in 5 levels (`AuxioxModules/ui/stories.py` KNOBS; the kit shows the level the knob is in). The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 44 / 44, scene_clock_test 65 / 65. Images 81.0 MB decoded (77.1 before); all four suite plugins 281.5 MB (271.9 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified); fixed in 1.3.1 after the device check.
- **1.3.1 (2026-11-30), knob window fix (screens only):** in 1.3.0 the fireflies never left level 0 on the MPC One: their MODEL gate was a one-step range, which the MPC never shows; one-step conditions are now IndexedEnabling. host_sim 20 / 20, acceptance 44 / 44. Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked on the device: the window shows the knob's level and drops to level 0 where the knob does nothing.
- **1.4.0 (2026-11-30), critique 14 (screens only):** more of every page answers the Q-Links (61 of 72 slots act, 52 before), and the bottom-right Q-Link is the output. DETECTOR's free column holds SHAPE and EXCITER's holds MID · HIGH, the same panels on the same Q-Links as on SHAPER and HARMONICS. OUTS: the response graph spans columns 2 and 3 and MIX · LEVEL sits in column 4 (10 of OUTS' 12 Q-Links had done nothing); the graph's MPC2000 / MPC3000 legend is gone, as the MODEL switch says which curve it is. MIX · LEVEL stays lit while SHAPER is off (on the SHAPER pages it had dimmed with it). AIR's fireflies show 0, 3, 8, 15 and 25 flies, each lit one with a glow; in MPC3000 mode, where AIR does nothing, the window is a grey still. EXCITER's tall window shows the alchemist at the alembic. A chosen segment is now filled with the plugin's colour under its word, the other choices' words muted, and it keeps that look, in grey, while its module is off (a chosen key had differed from its neighbours by a 2 px outline). The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 44 / 44, scene_clock_test 65 / 65. Images 76.4 MB decoded (81.0 before); all four suite plugins 271.3 MB (281.5 before). Built and tested on the computer. Installed on the MPC One (drive 1, 2026-11-30, files verified) and checked page by page on the device with music playing.
- **1.4.1 (2026-11-30), critique 15 (screens only):** a chosen segment's face is a toned verdigris, about 2:1 above its neighbours, with its word drawn exactly over the muted one (1.4.0 had drawn MPC3000 and LIMIT 1 px off). MID IN and HIGH IN are both touch only (MID IN had been on a knob, HIGH IN not). The fireflies keep their number while the music is stopped, dim and still (they had fallen to two whatever AIR was). The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 44 / 44, scene_clock_test 65 / 65. Images 76.5 MB decoded; all four suite plugins 268.8 MB (271.3 before). Built and tested on the computer. Installed on the MPC One (drive 1, 2026-11-30, files verified). Checked on the device with music playing.

## Licence

MIT. The DSP is Auxiox's own (`plugins/AuxioxModules/dsp/transient_shaper.h`, `densify.h`, `output_colour.h`). The screen text is rendered from Titillium Web, Silkscreen and Press Start 2P (each under the SIL Open Font License 1.1, with its licence in `plugins/AuxioxModules/ui/fonts/`), and only the rendered images ship.

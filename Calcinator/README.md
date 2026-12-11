# Calcinator, by Auxiox

Retro colour for the MPC: the path a sound took through old equipment, in that equipment's order. A **character distortion** (the amp or pedal at the source), a **console** (the desk it was recorded through), a **tape machine** (the tape it went onto) and a **record** (the disc it was cut to). Each one switches on and off and has its own **Amount**, and one **AMOUNT** knob scales them all. Calcinator is the colour plugin of the Auxiox suite (Azoth, Calcinator, Athanor, Adept). It takes over Patina's DISTORT, CONSOLE, TAPE and VINYL. Patina's ECHO and its tape delay went to Athanor; ENHANCE and FILTER go to Adept.

**Requirements:** MPC OS **3.10.1 or later**, with **Preferences → Enhancements (Beta) → Enable Enhancements** and **External Plugin Support** switched on. It runs on 32-bit and 64-bit MPCs.

**MPC Sample:** Calcinator also runs there as a Knob FX (firmware 1.4.0 or later; MIDI Config → Dev Enhancements (Beta), then Custom Plug-In Support), installed through the MPC Sample's microSD card in SD Card Access mode (`docs/knob-fx.md`). Its knobs are **Amount**, **Crackle** and **Mix**; with SHIFT, **Wow** (VINYL's wow depth), **Flux** and **Hiss** (TAPE's). TAPE and VINYL are on at Init, so all six do something there.

## Signal flow

```
in ─┬──────────────────────────────────────────────────── dry, latency-aligned ─┐
    └► Input ► DISTORT ► CONSOLE ► TAPE ► VINYL ► Width ─► Mix ◄────────────────┘ ► Output ► out
```

| Module | What it is | Latency at 44.1 kHz |
|---|---|---|
| **DISTORT** | Character distortion: ten curves with Variation and Randomize, Tone, a dynamics stage (DYN or RIDER law), a level-following oscillator, its own three-band EQ, Stereo / Mid / Side, 4× oversampling | 31 samples |
| **CONSOLE** | Console saturator: M / S processing, pre and post EQ, a two-stage four-band compander, and a 2× oversampled saturator (model IRON or VALVE) | 29 samples |
| **TAPE** | ¼-inch tape machine: record and playback levels, flux, bias, EQ standard, 7.5 / 15 ips, wow & flutter, hiss, hum, electronics THD | 59 samples |
| **VINYL** | A record from cut to playback: disc, turntable and cartridge models, arm position, wow, flutter, surface noise, crackle, preamp drive, rumble filter, and a platter stop with a true pitch drop | 458 samples |

- **Why this order:** DISTORT is the most non-linear stage, so it gets the clean input. The console's EQ shapes what goes onto the tape. VINYL is last: the record is the final medium, and its wow and flutter bend everything before it.
- **Amounts:** a module's Amount crossfades its latency-aligned input with its output; AMOUNT scales every module's Amount. An Amount of 0 sounds exactly like the module switched off (tested bit-exact).
- **At Init** TAPE and VINYL are on, so Calcinator sounds old at once: tape warmth, a little hiss, record surface noise. **Clean Slate** switches everything off.
- **No tape echo:** TAPE's echo controls are not part of Calcinator (the suite's delays are Athanor's), so the tape machine never repeats.
- **Latency:** a fixed **577 samples (13.1 ms) at 44.1 kHz**, 621 at 48 kHz. A module that is off is replaced by a plain delay of the same length, so switching never shifts your timing. Most of it is VINYL's: its wow can bend the pitch by up to ±10 ms, and its delay line is centred for the deepest setting.
- **CPU:** about 300 ns per stereo frame on a Mac with all four modules on (the MPC is 10–40× slower: expect around a fifth of an MPC One core, so a few instances at most). Modules that are off cost almost nothing.

## Keys and pages

Five function keys under the screen, in signal order: **MAIN**, **DISTORT** (press again for **DYN**, **DIST EQ**, then the oscillator's **OSC** and **RANGE**), **CONSOLE** (then **CONS EQ**, then **SPLITS**), **TAPE**, **VINYL** (then **PLAYBACK**, then **PLATTER**). Pages use the Auxiox suite's grid: four panels of three rows, one Q-Link column each (row 1 is the top knob; the fourth Q-Link row is left free). Colour family: ember to ash (DISTORT ember, CONSOLE flame, TAPE rust, VINYL ash), with a red cinder accent.

- **MAIN** (left to right, like the chain): the four modules as chain blocks (lit = on; tap to switch; "AMT 0" under a block whose Amount is 0); AMOUNT · WIDTH (AMOUNT, Knob FX knob 1, top-left); DISTORT · CONSOLE (their Amounts and DISTORT DRIVE); TAPE · VINYL (their Amounts and CRACKLE); MIX · LEVEL (MIX, INPUT, OUTPUT on the bottom-right Q-Link: the same Q-Links as Azoth and Athanor).
- **DISTORT pages** (DIST, DYN, DIST EQ, OSC, RANGE on one key; the header names DIST EQ simply EQ): CHARACTER, SHAPE (RANDOMIZE | BACK), STEREO · HQ; DYNAMICS and its RESPONSE (law, direction), grey while AMOUNT is Off, with STEREO · HQ again in column 3; the three-band EQ, whose IN is a touch switch in the strip's last cell (EQ IN; the header switch stays DISTORT's); the oscillator, grey while its BLEND is Off (the strip's OSCILLATOR reading dims too). DYNAMICS' AMOUNT and the oscillator's BLEND read Off at 0, where the DSP bypasses them. DISTORT LEVEL (its AMOUNT, INPUT, OUTPUT) is column 4 on every page. The live strip shows DISTORT's level in and out, its dynamics gain and the oscillator's frequency.
- **OSC / RANGE** (on the DISTORT key): the OSCILLATOR (blend, level, source), the FOLLOWER (side-chain filters, LISTEN), its speed and stereo; then the RANGE (by note or in Hz) and its low and high limits (a limit's other controls read FREQ ONLY or NOTE ONLY).
- **CONSOLE pages:** STEREO, COMPANDER, SATURATION; PRE and POST EQ; the compander's SPLITS, with STEREO again in column 1. CONSOLE LEVEL (its AMOUNT, INPUT, OUTPUT) in column 4 on CONSOLE and SPLITS (the EQ page's four panels are all EQ), the COMPANDER in column 2 on both pages that show it. The live strip shows the console's level in and out.
- **TAPE:** FLUX · BIAS, TRANSPORT, NOISE · THD and TAPE LEVEL (TAPE AMOUNT, RECORD, PLAYBACK) on one page, with LINK REC / PLAY in the strip's last cell: PLAYBACK, the level leaving the tape, on the bottom-right Q-Link. The live strip is the level going onto the tape, in VU.
- **VINYL pages:** SURFACE, WOW, FLUTTER (each RATE greys out at DEPTH Off; 0 % is the model's own depth); PLAYBACK (arm, cartridge, disc), PREAMP (drive and the rumble filter), LISTEN; the PLATTER (spin-down, STOP, turntable) and WOW again beside a pixel-art turntable that slows with STOP. VINYL LEVEL (VINYL AMOUNT, INPUT, OUTPUT) in column 4 on all three, with LINK IN / OUT in the strip's last cell, OUTPUT on the bottom-right Q-Link. STOP, TAPE's MONITOR and every link and IN switch that sat on a bottom-right Q-Link (LINK IN / OUT, LINK REC / PLAY, ELECTRONICS THD, POST EQ IN) are touch only (no Q-Link). The live strip shows the platter speed and the crackle rate.
- **Header:** the IN / OUT meters, the METERS switch, the page's module switch (TAPE ON), and a pink tag while DISTORT's LISTEN, VINYL's LISTEN or STOP is on; tap it to clear them all.

### Screen map

<!-- screen-map:start -->
The skin's pages, generated from the skin (`ui/make_skin.py --update-readme`). Each panel is one Q-Link
column: row 1 is the top knob of that column. A panel marked IN dims while that switch is off.

**MAIN**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| AMOUNT · WIDTH | AMOUNT (`Amount`) | WIDTH (`Width`) | – |
| DISTORT · CONSOLE | DISTORT (`Dist Amt`) | CONSOLE (`Console Amt`) | DISTORT DRIVE (`Dist Drive`) |
| TAPE · VINYL | TAPE (`Tape Amt`) | VINYL (`Vinyl Amt`) | CRACKLE (`Crackle`) |
| MIX · LEVEL | MIX (`Mix`) | INPUT (`Input`) | OUTPUT (`Output`) |

**DISTORT** · DIST

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| CHARACTER | DRIVE (`Dist Drive`) | VARIATION (`Dist Var`) | LINK TO DRIVE (`Var Link`) |
| SHAPE | CURVE (`Dist Curve`) | TONE (`Dist Tone`) | RANDOMIZE · BACK (`Dist Random`, `Dist Back`) |
| STEREO · HQ | PROCESS (`Dist Stereo`) | M / S INPUT (`Dist M/S In`) | 4× OVERSAMPLING (`Dist HQ`) |
| DISTORT LEVEL | DIST AMOUNT (`Dist Amt`) | DIST INPUT (`Dist Input`) | DIST OUTPUT (`Dist Output`) |

**DISTORT** · DYN

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| DYNAMICS | AMOUNT (`Dyn Amount`) | THRESHOLD (`Dyn Thresh`) | – |
| RESPONSE | LAW (`Dyn Mode`) | DIRECTION (`Dyn Dir`) | – |
| STEREO · HQ | PROCESS (`Dist Stereo`) | M / S INPUT (`Dist M/S In`) | 4× OVERSAMPLING (`Dist HQ`) |
| DISTORT LEVEL | DIST AMOUNT (`Dist Amt`) | DIST INPUT (`Dist Input`) | DIST OUTPUT (`Dist Output`) |

**DISTORT** · EQ

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| EQ · LOW (IN: `Dist EQ On`) | GAIN (`Dist Low dB`) | FREQUENCY (`Dist Low Hz`) | Q (`Dist Low Q`) |
| EQ · MID (IN: `Dist EQ On`) | GAIN (`Dist Mid dB`) | FREQUENCY (`Dist Mid Hz`) | Q (`Dist Mid Q`) |
| EQ · HIGH (IN: `Dist EQ On`) | GAIN (`Dist High dB`) | FREQUENCY (`Dist High Hz`) | Q (`Dist High Q`) |
| DISTORT LEVEL | DIST AMOUNT (`Dist Amt`) | DIST INPUT (`Dist Input`) | DIST OUTPUT (`Dist Output`) |

**DISTORT** · OSC

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| OSCILLATOR | BLEND (`Osc Blend`) | LEVEL (`Osc Level`) | SOURCE (`Osc Type`) |
| FOLLOWER | HIGH-PASS (`Dist SC HP`) | LOW-PASS (`Dist SC LP`) | LISTEN (`Dist Listen`) |
| SPEED · STEREO (IN: `Osc Blend`) | SPEED (`Osc Speed`) | FOLLOW (`Osc Stereo`) | – |
| DISTORT LEVEL | DIST AMOUNT (`Dist Amt`) | DIST INPUT (`Dist Input`) | DIST OUTPUT (`Dist Output`) |

**DISTORT** · RANGE

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| BLEND · RANGE (IN: `Osc Blend`) | BLEND (`Osc Blend`) | RANGE (`Osc Mode`) | LINK LOW / HIGH (`Osc Link`) |
| LOW LIMIT (IN: `Osc Blend`) | FREQUENCY (`Osc Low Hz`) | NOTE (`Osc Lo Note`) | OCTAVE (`Osc Lo Oct`) |
| HIGH LIMIT (IN: `Osc Blend`) | FREQUENCY (`Osc High Hz`) | NOTE (`Osc Hi Note`) | OCTAVE (`Osc Hi Oct`) |
| DISTORT LEVEL | DIST AMOUNT (`Dist Amt`) | DIST INPUT (`Dist Input`) | DIST OUTPUT (`Dist Output`) |

**CONSOLE**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| STEREO | PROCESS (`Cons Stereo`) | M / S INPUT (`Cons M/S In`) | – |
| COMPANDER | RATIO (`Cons Ratio`) | BLEND (`Cons Blend`) | INVERT RESIDUAL (`Cons Flip`) |
| SATURATION | DRIVE (`Cons Drive`) | MODEL (`Cons Sat`) | – |
| CONSOLE LEVEL | CONS AMOUNT (`Console Amt`) | CONS INPUT (`Cons Input`) | CONS OUTPUT (`Cons Output`) |

**CONSOLE** · CONS EQ

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| PRE EQ · BELL (IN: `Pre EQ On`) | GAIN (`Pre Bell`) | FREQUENCY (`Pre Freq`) | Q (`Pre Q`) |
| PRE EQ · SHELVES (IN: `Pre EQ On`) | LOW SHELF (`Pre Low`) | HIGH SHELF (`Pre High`) | PRE EQ IN (`Pre EQ On`) |
| POST EQ · BELL (IN: `Post EQ On`) | GAIN (`Post Bell`) | FREQUENCY (`Post Freq`) | Q (`Post Q`) |
| POST EQ · SHELVES (IN: `Post EQ On`) | LOW SHELF (`Post Low`) | HIGH SHELF (`Post High`) | POST EQ IN (`Post EQ On`) |

**CONSOLE** · SPLITS

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| STEREO | PROCESS (`Cons Stereo`) | M / S INPUT (`Cons M/S In`) | – |
| COMPANDER | RATIO (`Cons Ratio`) | BLEND (`Cons Blend`) | INVERT RESIDUAL (`Cons Flip`) |
| SPLITS | HIGH SPLIT (`Cons HP Band`) | LOW SPLIT (`Cons LP Band`) | – |
| CONSOLE LEVEL | CONS AMOUNT (`Console Amt`) | CONS INPUT (`Cons Input`) | CONS OUTPUT (`Cons Output`) |

**TAPE**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| FLUX · BIAS | FLUX (`Tape Flux`) | BIAS (`Tape Bias`) | EQ STANDARD (`Tape EQ`) |
| TRANSPORT | WOW & FLUTTER (`Tape Wow`) | SPEED (`Tape IPS`) | MONITOR (`Tape Monitor`) |
| NOISE · THD | HISS (`Tape Noise`) | HUM (`Tape Mains`) | ELECTRONICS THD (`Tape THD`) |
| TAPE LEVEL | TAPE AMOUNT (`Tape Amt`) | RECORD (`Record Lvl`) | PLAYBACK (`Playback Lvl`) |

**VINYL**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| SURFACE | CRACKLE (`Crackle`) | DENSITY (`Crackle Rate`) | NOISE (`Vinyl Noise`) |
| WOW | DEPTH (`Wow Depth`) | RATE (`Wow Rate`) | – |
| FLUTTER | DEPTH (`Flutter Dpth`) | RATE (`Flutter Rate`) | – |
| VINYL LEVEL | VINYL AMOUNT (`Vinyl Amt`) | VINYL INPUT (`Vinyl Input`) | VINYL OUTPUT (`Vinyl Output`) |

**VINYL** · PLAYBACK

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| PLAYBACK | ARM POSITION (`Tonearm`) | CARTRIDGE (`Cartridge`) | DISC (`Disc Type`) |
| PREAMP | DRIVE (`Vinyl Drive`) | HIGH-PASS (`Rumble Freq`) | RUMBLE IN (`Rumble HPF`) |
| LISTEN | None (`Vinyl Mon`) | – | – |
| VINYL LEVEL | VINYL AMOUNT (`Vinyl Amt`) | VINYL INPUT (`Vinyl Input`) | VINYL OUTPUT (`Vinyl Output`) |

**VINYL** · PLATTER

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| PLATTER | SPIN-DOWN TC (`Spin-Down`) | STOP (`Vinyl Stop`) | TURNTABLE (`Turntable`) |
| WOW | DEPTH (`Wow Depth`) | RATE (`Wow Rate`) | – |
| (turntable) | – | – | – |
| VINYL LEVEL | VINYL AMOUNT (`Vinyl Amt`) | VINYL INPUT (`Vinyl Input`) | VINYL OUTPUT (`Vinyl Output`) |
<!-- screen-map:end -->

## Master section (parameters #0 to #9)

| # | Name | Range | Default | What it does |
|---|---|---|---|---|
| 0 | Output | −24 … +24 dB | 0.0 dB | Final level (parameter 0: the host nudges it on load, harmless) |
| 1 | Amount | 0 … 100 % | 100 % | AMOUNT: scales every module's Amount |
| 2 | Mix | 0 … 100 % | 100 % | The whole chain against the dry input, which is latency-aligned |
| 3 | Input | −24 … +24 dB | 0.0 dB | Drive into the chain (the dry signal is taken before it) |
| 4 | Width | 0 … 200 % | 100 % | 0 is mono, 100 is unchanged, 200 doubles the sides |
| 5–8 | Dist / Console / Tape / Vinyl Amt | 0 … 100 % | 100 % | Crossfades the module's latency-aligned input with its output |
| 9 | Meters | On / Off | On | The live displays (they cost the MPC some screen CPU) |

The modules' parameters follow in chain order: DISTORT (#10–#52), CONSOLE (#53–#77), TAPE (#78–#91: every field but the four echo ones), VINYL (#92–#112). They are declared through each module's shared binding (`plugins/AuxioxModules/params/`), whose header lists every field with its range and default. Then come the read-only displays (#113–#126), **Monitor Off** (#127, momentary: the header tag's clear), **Anim** (#128, read-only, added in 1.0.1: the frame of the salamander's animation, 0–15; it stays at 0 since 1.1.0), **Dist Back** (#129, momentary, added in 1.0.3: DISTORT's curve before the last RANDOMIZE; press again for the newer one) and **Scene** (#130, read-only, added in 1.1.0: the frame every window shows, 0–19: 0–7 LOOP while audio plays, 8–15 HIT on a transient, 16–19 REST after 2 s of silence; stepped from the input's level before INPUT, so TAPE's hiss and VINYL's noise do not wake it, while METERS is on). **Dist Mix** and **Cons Mix** are off the screen since 1.0.3 (each module's AMOUNT is the one blend); their parameters stay. Parameter order, ids and names are permanent once Calcinator ships.

## Programs

| # | Name | What it sets |
|---|---|---|
| 0 | Init | TAPE and VINYL at their models' settings. |
| 1 | Clean Slate | Everything off. |
| 2 | Dusty Vinyl | A pressed disc with crackle, more surface noise and a little wow; a touch more tape flux. |
| 3 | Cassette Deck | 7.5 ips, nominal bias, hot flux, heavy wow & flutter, more hiss; no record. |
| 4 | Old 45 | A pressed disc on a DJ deck with a spherical stylus near the label: crackle, noise, wow, a narrow image. |
| 5 | Warm Console | CONSOLE's VALVE model driven, 6 dB under the input; no record. |
| 6 | Lo-Fi Radio | A little DISTORT grit, CONSOLE's post-EQ as a radio band (shelves cut, a 1.5 kHz lift), surface noise, near-mono. |
| 7 | Crushed Sampler | DISTORT's Crusher curve, a slow hot tape; no record. |

Patina's programs, without the echo, enhancer and filter (Lo-Fi Radio's band now comes from CONSOLE's post-EQ).

## Release notes

What changed for players, version by version (the release pages on GitHub carry these notes; the detailed development log is under [Status](#status)).

### 1.4.1

First public release, and the first for desktop DAWs: VST3, AU and a standalone app on macOS, with the MPC's own screens and the same sound as the MPC build.

## Build and test

```
python3 tools/build.py plugins/Calcinator
.sdk-tools/host_sim plugins/Calcinator/build/native/calcinator.dylib test --wav plugins/Calcinator/build/test.wav
c++ -std=c++17 -O2 -Iframework -Iplugins/Calcinator/src plugins/Calcinator/tests/acceptance_test.cpp -o plugins/Calcinator/build/acceptance_test && plugins/Calcinator/build/acceptance_test
PY=.sdk-tools/punchline-skin-env/bin/python3; $PY plugins/Calcinator/ui/make_skin.py [--preview DIR] [--update-readme]
```

The acceptance test checks:
- **The parameter list:** ids, names, the Knob FX indices, the power defaults, and that TAPE's echo fields are absent.
- **Transparency:** an exact delay by the reported latency with every module off, at Mix 0 % and at AMOUNT 0 %, at 44.1 and 48 kHz.
- **Wiring:** Mix 100 % equals DISTORT → CONSOLE → TAPE → VINYL run by hand, bit-exact (and CONSOLE first gives a different result).
- **No tape echo:** an impulse through TAPE has no repeats.
- **The rest:** silence in gives only TAPE's hiss and VINYL's noise; Input, Output and Width; the header tag and its clear; the programs; DISTORT's saved random curve; that the meters never change the audio; that Scene (#130) is appended last as a read-only display, sleeps (16–19) on silence at Init, wakes with audio and stands still with METERS off while Anim stays at 0 (the scene clock itself: `plugins/AuxioxModules/tests/scene_clock_test.cpp`); stability under random settings at 44.1, 48 and 96 kHz; CPU.

The modules themselves are tested on their own in `plugins/AuxioxModules/tests`. `host_sim` passes with one understood warning: Calcinator makes noise with silent input, which is TAPE's hiss and hum and VINYL's surface noise at Init. `validate.py` warns that MAIN's Q-Link frames sit unevenly around the amount panels (their third row is an art window), as on Patina's MAIN.

## Notes

The module design choices that you can hear are Patina's, unchanged (each module's header lists its design notes in full):
- **CONSOLE headroom.** At the default Drive (model IRON) it starts to clip peaks above about −12.7 dBFS, because the console is calibrated for −18 dBFS programme. For a cleaner sound on hot drums, lower the console's INPUT or DRIVE.
- **TAPE calibration.** 0 VU = −18 dBFS, so hot input compresses: a 0 dBFS sine comes out at −6.9 dBFS peak. Use RECORD (with LINK REC / PLAY on) to set the drive.
- **VINYL models.** Lacquer, Studio deck, MM cartridge is the base model; the other 11 are built from it with per-factor tables. Its surface noise is synthesised, with no recordings.
- **DISTORT HQ** improves aliasing by about 13 dB. **RANDOMIZE** draws a new random curve on each press; the curve is saved with the project.
- **Links** (LINK REC / PLAY, LINK IN / OUT, LINK TO DRIVE, LINK LOW / HIGH) act inside the audio; the other knob on screen does not move.
- **TAPE's L / R spread** is automatable but not on a page, as in Patina.

## Status

- **1.0.0:** first version. Built and tested on the computer; installed on an MPC One, where all 13 pages draw. Not yet listened to on the device.
- **1.0.0, pixel look (2026-11-28):** only the screens changed: the sound, parameters, saved projects and the MPC Sample knobs are the same. The screens now have 8-bit knobs and ember orange instead of the Auxiox violet for lit controls, meters and menus, and Calcinator's world (an ember wasteland, a bottle kiln and a fire salamander) behind every page and in the free columns. Images in memory: 108 MB → 86 MB; on disk: 13.4 MB → 2.8 MB, so the plugin opens faster. Installed on the MPC One, where all 13 pages draw as designed with all four suite plugins open at once (2026-11-28). The panels are frosted dark glass over the world. The character in each free column stands still: the MPC does not play animated film strips.
- **1.0.1 (2026-11-28):** the salamander moves. Because the MPC ignores a strip's `animated` flag, Calcinator drives the animation itself: a new read-only parameter, **Anim** (#128, appended last), steps through the 16 frames 8 times a second (a 2 s loop) while METERS is on, and the free columns' character strips follow it (DYNAMICS and SPLITS, each while its module is on). METERS off stops it, and then it costs nothing. The sound, the other parameters, saved projects and the MPC Sample knobs are unchanged. Validate 0 errors (MAIN's 3 known layout warnings), host_sim 19 / 20 (the understood hiss warning), acceptance 39 / 39. Adept 1.0.1 proved the method on the MPC One (8.0 frames a second, measured). Installed on the MPC One (2026-11-29): the salamander's flames move (seen on the device with DISTORT on).
- **1.0.2 (2026-11-29):** every window onto the world comes alive, not only the free columns: the salamander's flames, the kiln's billowing smoke and flickering door, and a German Shepherd x dachshund sitting beside the bottle kiln, wagging its tail and flicking an ear. The moving parts are small film strips over the still page, cut from 16 moments of each window and bound to Anim; each runs only while METERS and its window's module are on. The small windows now frame the character, the dog or the landmark whole (never cut in half, each once a page, never under the emblem). Only the screens changed. Installed on the MPC One (2026-11-29); its pages were seen on the device in critique 9's captures.
- **1.0.3 (2026-11-29), critique 8:** MAIN reads left to right (INPUT · WIDTH, DISTORT – CONSOLE with DISTORT DRIVE, TAPE – VINYL with CRACKLE, MIX · LEVEL with OUTPUT on the bottom-right Q-Link, as in every suite plugin). The oscillator's OSC and RANGE pages are on the DISTORT key (5 keys: MAIN, DISTORT, CONSOLE, TAPE, VINYL; DISTORT's pages DIST, DYN, EQ, OSC, RANGE). Column 4 of every DISTORT and CONSOLE page is the module's level: its AMOUNT (the same control as MAIN's), INPUT and OUTPUT; DIST MIX and CONS MIX are off the screen (two presets moved from DIST MIX to AMOUNT). DIST EQ's IN is the page's header switch (EQ ON). RANDOMIZE has a BACK beside it. STOP and TAPE MONITOR are touch only. PLATTER keeps LEVEL in column 4, the turntable redrawn as pixel art in one column. The accent is a redder cinder, clear of the MPC's orange Q-Link frame. Windows: one subject each or an emblem tile; calm glass; a toned sun; the Shepherd mix rim-lit. Validate 0 errors and 1 known MAIN spacing warning, host_sim 19 / 20 (the understood hiss), acceptance 41 / 41. Verified on the MPC One (2026-11-29): all pages captured for critique 9.
- **1.0.4 (2026-11-29), critique 9:** only the screens changed. MAIN: AMOUNT · WIDTH first (AMOUNT, Knob FX knob 1, top-left) and MIX · LEVEL last as MIX, INPUT, OUTPUT, the same Q-Links as Azoth and Athanor; titles DISTORT · CONSOLE and TAPE · VINYL. DIST EQ: the header switch is DISTORT's again, as on the other four DISTORT pages; EQ IN is a touch switch in the strip's last cell (armed while DISTORT is off). The tabs read DIST EQ and CONS EQ, so no two pages are called EQ. WOW and FLUTTER RATE grey out at DEPTH 0 % instead of at Off (a mistake: 0 % is the model's own depth, and -50 % is Off; 1.0.5 puts it back). RANGE's stand-ins read HZ ONLY and NOTE ONLY. The windows: one emblem a page; the kiln whole and once a page (VINYL had shown it in two windows); a window with nothing whole to frame shows the sky; no view repeated on another page; DYNAMICS and SPLITS show the world from two sides. An armed choice is outlined in dim cream, not the accent. Validate 0 errors and 1 known MAIN spacing warning, host_sim 19 / 20 (the understood hiss), acceptance 41 / 41. Installed and verified on the MPC One (2026-11-29): all pages captured.
- **1.0.5 (2026-11-29), critique 10:** WOW and FLUTTER RATE grey out at DEPTH Off again (1.0.4 had it inverted). DYNAMICS' AMOUNT and the oscillator's BLEND read Off at 0, where the DSP bypasses them, and the rows they govern (THRESHOLD, LAW, DIRECTION; the OSC and RANGE pages but LISTEN) are grey there, with the strip's OSCILLATOR reading dimmed; a display change only, the parameters are the same. The bottom-right Q-Link is never a toggle: VINYL LEVEL is LINK IN / OUT, INPUT, OUTPUT on all three VINYL pages; TAPE has a TAPE LEVEL column (LINK REC / PLAY, RECORD, PLAYBACK); the links, ELECTRONICS THD and POST EQ IN are touch only. DIST EQ's strip switch reads EQ IN / EQ OUT. The windows: the salamander only in two-row windows, whole; one-row windows show the kiln, the dog or the sky, the sky windows unlike each other, with the far land where the world leaves room; emblems toned under the values; DYNAMICS' and SPLITS' suns in different places. Scales and ticks 13 px. The README's page table no longer prints RANDOMIZE | BACK as code. Validate 0 errors and 1 known MAIN spacing warning, host_sim 19 / 20 (the understood hiss), acceptance 41 / 41. Installed and verified on the MPC One (2026-11-29): all pages captured.
- **1.0.6 (2026-11-29), critique 11:** WOW and FLUTTER DEPTH read **MODEL** at the record model's own depth (was "0 %", which read as none while it warbled), both RATEs read MODEL at the model's rate, and TAPE's WOW & FLUTTER reads **NOMINAL** at the nominal machine; their rings are bipolar. This is display text only: the MPC Sample's SHIFT knob 1 now reads MODEL too. The screens: the EQ glyphs draw what the band does (LOW SHELF a low shelf, each FREQUENCY the band either way); a bipolar ring lights its first dot as soon as the value leaves zero; MAIN's WIDTH is bipolar (100 % at the centre); RANGE's titles say BLEND OFF while the oscillator is off; MAIN's chain makes room for a window with the dog under the ember sky; windows with nothing to frame are clear panes; the campfire's sparks stay under the values. Validate 0 errors and 1 known spacing warning, host_sim 19 / 20 (the known hiss), acceptance 41 / 41. Installed on the MPC One (2026-11-29).
- **1.0.7 (2026-11-29), critique 12:** only the screens changed. Module trims say their stage: DIST, CONS and VINYL INPUT / OUTPUT (plain INPUT and OUTPUT are the plugin's own). RANGE carries BLEND on OSC's Q-Link, so its limits no longer depend on another page; OSC's SPEED · STEREO dims as a whole while BLEND is Off. The eight bare windows show far props of the ember waste (a cairn, a cart, a dead tree, an anvil).
- **1.0.9 (2026-11-29):** only the screens changed. A grindstone throwing sparks replaces the crucible, which looked like the brazier beside it on PLATTER.
- **1.0.8 (2026-11-29), critique 13:** only the screens changed. DRIVE's ring fills from −24 dB (its centre mark had sat at −4 dB). The ember waste has eight far props, larger and rim-lit, each with a little motion (a cairn, a cart, a dead tree, an anvil, bellows, an amphora, a crucible (a grindstone from 1.0.9), a brazier), so none repeats across the pages.
- **1.1.0 (2026-11-29), the 8-bit pass:** the windows react to the sound. A new read-only parameter, **Scene** (#130, appended last; the scene clock in `plugins/AuxioxModules/params/display_publisher.h`), is the frame every window's film strip shows: 0–7 loop at 6 frames a second while audio plays; 8–15 play once at 8 frames a second on a transient (a new hit restarts them only from frame 11 on, so a kick every half second gives one bark per kick, not a stutter); 16–19 loop at 2 frames a second once the input has been silent for 2 s (where a freshly loaded Calcinator starts). It listens to the input before INPUT (TAPE's hiss and VINYL's noise do not count), only while METERS is on; Anim stays at 0. The sound, the other parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 19 / 20 (the known hiss), acceptance 45 / 45, scene_clock_test 65 / 65. **Screens:** every window is a scene with a job (`AuxioxModules/ui/stories.py`), moved by Scene: MAIN, the dog (asleep in silence, ears up on a hit) and the bottle kiln flaring; DYNAMICS, the salamander and the dog by the kiln, bellows feeding a fire, a brazier; OSC, a grindstone throwing sparks; CONSOLE, an anvil and its trip hammer, the salamander on its rock; SPLITS, the forge; VINYL, PLAYBACK and PLATTER, embers popping in the cracked ash, a gramophone, the dog by its campfire, a windmill, the salamander. The German Shepherd x dachshund is redrawn longer and lower with tall ears and a black saddle; the salamander is larger; the module emblems left the windows. The value glyphs are 8-bit (18 x 11 art px, 72 x 44). Images 92.5 MB decoded (86 before). All four suite plugins together: about 271 MB (258 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-29, files verified); on the device the dog sleeps while the music is stopped (the user, 2026-11-30).
- **1.2.0 (2026-11-30), the boxes pass (screens only):** the chrome turns 8-bit to match the art (`plugins/AuxioxModules/ui/retro.py`). Panels, windows and the strip are pixel windows with stepped corners, an ink outline and light from above; each panel title sits on a dark header plate with a rule in its module's colour. Switches are raised keys that press in when on, with a square lamp. Every meter lights in whole LED blocks, level meters hot near the top. Calcinator's five-page header row does not fit in pixel type, so it and the AUXIOX mark stay in Titillium on every page, and the CALCINATOR badge uses the smaller pixel size. Captions and switch words are in Silkscreen; titles, the page row and the wordmark badge in Press Start 2P (both SIL OFL). Live values, and the small numbers on scales, stay in Titillium to match what the MPC draws. The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 19 / 20 (the known hiss), acceptance 45 / 45, scene_clock_test 65 / 65. Images 92.5 MB decoded, unchanged; 1.36 MB on disk (1.87 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked page by page on the device the same day (fixed in 1.2.1).
- **1.2.1 (2026-11-30), the boxes pass checked on the device (screens only):** all pages captured on the MPC One; fixed: DISTORT · CONSOLE (MAIN), POST EQ · SHELVES and PRE EQ · BELL · OUT (CONS EQ) are in the title face again (a tighter dot when a title is a cell too long); each row of keys is in one face (SPLITS, OSC STEREO, PLAYBACK CARTRIDGE and LISTEN had mixed faces and sizes): Titillium when a choice does not fit the pixel face or carries a unit (3 kHz, 50 Hz), whose case it keeps; the header's OUT is in the pixel face like IN. While an EQ is off, its BELL panel reads PRE EQ · OUT or POST EQ · OUT (POST EQ · BELL · OUT was a cell too long for the title face). The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 19 / 20 (the known hiss), acceptance 45 / 45, scene_clock_test 65 / 65. Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked on the device with music playing: every fix shows as built.
- **1.3.0 (2026-11-30), knob windows (screens only):** a window follows a knob on its page, so the picture shows what the knob does; the scene clock (loop, hit, rest) runs on top. CONSOLE's SATURATION window follows DRIVE (`Cons Drive`, #69): the salamander's flames, embers at 0 % to a blaze of tongues at 100 %. Embers while SAT is OFF or CONSOLE is off (DRIVE does nothing then). The knob is drawn in 5 levels (`AuxioxModules/ui/stories.py` KNOBS; the kit shows the level the knob is in). The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 19 / 20 (the known hiss), acceptance 45 / 45, scene_clock_test 65 / 65. Images 94.4 MB decoded (92.6 before); all four suite plugins 281.5 MB (271.9 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified); fixed in 1.3.1 after the device check.
- **1.3.1 (2026-11-30), knob window fix (screens only):** in 1.3.0 its SAT OFF case was a one-step range, which the MPC never shows (DRIVE's levels themselves worked); one-step conditions are now IndexedEnabling. host_sim 19 / 20 (the known hiss), acceptance 45 / 45. Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked on the device: the window shows the knob's level and drops to level 0 where the knob does nothing.
- **1.4.0 (2026-11-30), critique 14 (screens only):** more of every page answers the Q-Links (129 of 156 slots act, 122 before). DYNAMICS' free column holds STEREO · HQ and SPLITS' holds STEREO, the same panels on the same Q-Links as on DIST and CONSOLE. PLAYBACK's PREAMP takes the rumble filter (HIGH-PASS, RUMBLE IN), and PLATTER shows WOW in its place. The salamander appears only on CONSOLE, beside DRIVE; with SAT OFF, where DRIVE does nothing, its window is a grey still. The VINYL strip's bars are in VINYL's ash (the platter's normal 100 % had read as a full red meter). RANDOMIZE and BACK are rounder keys with a deeper lip, apart from the segments. Renamed so every word fits the pixel face (the user's OK): DIST EQ is EQ in the header (the DISTORT row, and with it the header's AUXIOX, is in the pixel face now), the oscillator's STEREO is FOLLOW: OFF / R / L, the cartridge SPHERICAL is CONICAL (the same stylus tip), the LISTEN row's CRACKLE is POPS, RANGE's HZ is FREQ (FREQ ONLY), and AMOUNT 0 under a chain block is AMT 0. A chosen segment is now filled with the plugin's colour under its word, the other choices' words muted, and it keeps that look, in grey, while its module is off (a chosen key had differed from its neighbours by a 2 px outline). The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 19 / 20 (the known hiss), acceptance 45 / 45, scene_clock_test 65 / 65. Images 91.9 MB decoded (94.4 before); all four suite plugins 271.3 MB (281.5 before). Built and tested on the computer. Installed on the MPC One (drive 1, 2026-11-30, files verified) and checked page by page on the device with music playing.
- **1.4.1 (2026-11-30), critique 15 (screens only):** every key's level panel reads AMOUNT, INPUT, OUTPUT: TAPE LEVEL is TAPE AMOUNT, RECORD, PLAYBACK and VINYL LEVEL is VINYL AMOUNT, VINYL INPUT, VINYL OUTPUT (TAPE and VINYL AMOUNT had been only on MAIN); LINK REC / PLAY and LINK IN / OUT moved to the strip's last cell (TAPE's VU now spans columns 2 and 3), touch only as before. The module amounts are named DIST AMOUNT and CONS AMOUNT (the user's OK; plain AMOUNT is MAIN's global one). PRE EQ IN is touch only like POST EQ IN. A chosen segment's face is a toned cinder, about 2:1 above its neighbours, with its word drawn exactly over the muted one (1.4.0 had drawn OVER, NAB, 15 IPS and REPRO 1 px off, a pink fringe). The salamander keeps its flames while the music is stopped. The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 19 / 20 (the known hiss), acceptance 45 / 45, scene_clock_test 65 / 65. Images 89.7 MB decoded; all four suite plugins 268.8 MB (271.3 before). Built and tested on the computer. Installed on the MPC One (drive 1, 2026-11-30, files verified). Checked on the device with music playing.

## Licence

MIT, by Auxiox. All the DSP is original code (`plugins/AuxioxModules/dsp/distortion.h`, `console.h`, `tape.h`, `vinyl.h`); it uses no third-party DSP code and no recordings. The screen text is rendered from Titillium Web, Silkscreen and Press Start 2P (each under the SIL Open Font License 1.1, with its licence in `plugins/AuxioxModules/ui/fonts/`), and only the rendered images ship.

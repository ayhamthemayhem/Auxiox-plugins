# Adept, by Auxiox

EQ and master for the MPC: a one-knob **filter**, a seven-band **EQ**, a VCA **bus compressor**, a five-band harmonic **enhancer** and a look-ahead **limiter**, in the order a mastering engineer works. Adept is the master plugin of the Auxiox suite (Azoth, Calcinator, Athanor, Adept): it goes last on the master. FILTER and COMP come from Punchline, ENHANCE from Patina; the EQ and LIMIT are new.

**Requirements:** MPC OS **3.10.1 or later**, with **Preferences → Enhancements (Beta) → Enable Enhancements** and **External Plugin Support** switched on. It runs on 32-bit and 64-bit MPCs.

**MPC Sample:** Adept also runs there as a Knob FX (firmware 1.4.0 or later; MIDI Config → Dev Enhancements (Beta), then Custom Plug-In Support), installed through the MPC Sample's microSD card in SD Card Access mode (`docs/knob-fx.md`). Its knobs are **Low** and **High** (the EQ's shelves) and **Output** (knob 3, the suite's level slot: Adept has no Mix); with SHIFT, **Mid** (the EQ's mid bell), **Drive** and **Ceiling** (the limiter's). The EQ and LIMIT are on at Init, so all six work there.

## Signal flow

```
in × Input ─► FILTER ─► EQ ─► COMP ─► ENHANCE ─► LIMIT ─► × Output ─► out
```

| Module | What it is | Latency |
|---|---|---|
| **FILTER** | One-knob resonant filter (Punchline's): cutoff, shape and resonance in one knob; fully right is open | none |
| **EQ** | Seven bands: LOW CUT and HIGH CUT (Butterworth, 12 / 24 / 48 dB per octave), LOW SHELF and HIGH SHELF, three bells (LOW MID, MID, HIGH MID, Q 0.3–10), ±18 dB | none |
| **COMP** | Feedback-style VCA bus compressor (Punchline's): threshold, ratio, attack, release or Auto, makeup, mix, sidechain high-pass, 2nd harmonic, noise and hum, AUTO FADE | none |
| **ENHANCE** | Five-band parallel harmonic enhancer (Patina's): gain, width, solo and bypass per band, crossovers, attack, dry | none |
| **LIMIT** | Look-ahead peak limiter (HARMONICS' algorithm as a module): drive, ceiling, release, CLIP or LIMIT | 64 samples |

- **Why this order:** clean-up first (FILTER, corrective EQ), so later stages react to the right signal; then glue (COMP); then harmonics and width (ENHANCE); the limiter always last.
- **At Init** the EQ (flat) and LIMIT (ceiling −0.3 dB, no drive) are on, the rest off. That is transparent, bit for bit, until a peak would pass the ceiling: Adept is safe to leave on the master. **Clean Slate** switches everything off.
- **The ceiling holds:** LIMIT never lets a sample past its ceiling, in either mode; OUTPUT comes after it and only turns down (−24 … 0 dB).
- **LIMIT vs CLIP:** LIMIT turns peaks down smoothly (a sliding minimum over the 64-sample look-ahead, then a ramp); CLIP cuts them flat at the ceiling, louder and grittier. RELEASE sets how fast LIMIT lets go.
- **No dry/wet MIX:** COMP has its own MIX (parallel compression) and ENHANCE its own DRY; a blend across an EQ or a limiter has no use on a master.
- **Latency:** a fixed **64 samples (1.45 ms)**, LIMIT's look-ahead, also while LIMIT is off.
- **CPU:** about 130 ns per stereo frame on a Mac with all five modules on (the MPC is 10–40× slower: roughly a tenth of an MPC One core). Flat EQ bands and modules that are off cost almost nothing.

## Keys and pages

Five function keys under the screen, in signal order: **MAIN**, **EQ** (**LOW**, then **HIGH**), **COMP**, **ENHANCE** (then **AIR**), **LIMIT**. Pages use the Auxiox suite's grid: four panels of three rows, one Q-Link column each (row 1 is the top knob; the fourth Q-Link row is left free). Colour family: gold on charcoal (FILTER cream, EQ gold, COMP brass, ENHANCE pale gold, LIMIT bronze).

- **MAIN:** the five modules as chain blocks (lit = on; tap to switch); FILTER (CUTOFF, RESONANCE) with INPUT; the EQ's tone (LOW SHELF, MID, HIGH SHELF); COMP's THRESHOLD, MAKEUP and MIX; LIMIT's DRIVE and CEILING with OUTPUT. FILTER has no page of its own.
- **EQ · LOW / HIGH:** the seven bands from low to high, each in its own panel; MID repeats in column 4 of HIGH, so that knob is the centre band on both pages. SLOPE greys while its cut is Off; HIGH CUT's ring fills down from the top, so it is empty at Off. The live strip shows the level in and out.
- **COMP:** COMPRESSOR (threshold, attack, release), RATIO · SIDECHAIN, SATURATION, and MAKEUP · MIX in column 4, ending on COMP OUTPUT (the bottom-right Q-Link is the output on every page). The live strip is the gain reduction.
- **ENHANCE / AIR:** one band per column (gain, width, SOLO | BYPASS): A to D, then E with its own crossover (PRESENCE | AIR) and attack beside it under the kite's window, the other crossovers, and level. The live strip shows the enhancer's level in and out.
- **LIMIT** (the finishing page): LIMITER (MODE, then RELEASE in LIMIT mode), COMP · AUTO FADE (COMP's fade, dimmed while COMP is off; only here), COMP (THRESHOLD, MAKEUP, MIX, as on MAIN), and LIMIT · OUTPUT in column 4 (DRIVE, CEILING, OUTPUT: the same Q-Links as on MAIN). The live strip is the limiter's gain reduction and the output level.
- **Header:** the IN / OUT meters, the METERS switch, the page's module switch (LIMIT ON), and a pink tag while COMP's AUTO FADE is OUT (the output is held silent) or an ENHANCE band is soloed; tap it to clear them.

### Screen map

<!-- screen-map:start -->
The skin's pages, generated from the skin (`ui/make_skin.py --update-readme`). Each panel is one Q-Link
column: row 1 is the top knob of that column. A panel marked IN dims while that switch is off.

**MAIN**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| FILTER · INPUT | CUTOFF (`Filter`) | RESONANCE (`Resonance`) | INPUT (`Input`) |
| EQ | LOW SHELF (`Low Shelf`) | MID (`Mid`) | HIGH SHELF (`High Shelf`) |
| COMP | THRESHOLD (`Comp Thresh`) | MAKEUP (`Comp Makeup`) | MIX (`Comp Mix`) |
| LIMIT · OUTPUT | DRIVE (`Lim Drive`) | CEILING (`Lim Ceiling`) | OUTPUT (`Output`) |

**EQ** · LOW

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| LOW CUT | FREQUENCY (`Low Cut`) | SLOPE (`LC Slope`) | – |
| LOW SHELF | GAIN (`Low Shelf`) | FREQUENCY (`LS Freq`) | – |
| LOW MID | GAIN (`Low Mid`) | FREQUENCY (`LM Freq`) | Q (`LM Q`) |
| MID | GAIN (`Mid`) | FREQUENCY (`Mid Freq`) | Q (`Mid Q`) |

**EQ** · HIGH

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| HIGH MID | GAIN (`High Mid`) | FREQUENCY (`HM Freq`) | Q (`HM Q`) |
| HIGH SHELF | GAIN (`High Shelf`) | FREQUENCY (`HS Freq`) | – |
| HIGH CUT | FREQUENCY (`High Cut`) | SLOPE (`HC Slope`) | – |
| MID | GAIN (`Mid`) | FREQUENCY (`Mid Freq`) | Q (`Mid Q`) |

**COMP**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| COMPRESSOR | THRESHOLD (`Comp Thresh`) | ATTACK (`Comp Attack`) | RELEASE (`Comp Release`) |
| RATIO · SIDECHAIN | RATIO (`Comp Ratio`) | HIGH-PASS (`SC HPF`) | – |
| SATURATION | 2ND HARMONIC (`Comp Sat`) | NOISE + HUM (`Comp Noise`) | HUM (`Hum Freq`) |
| MAKEUP · MIX | MAKEUP (`Comp Makeup`) | MIX (`Comp Mix`) | COMP OUTPUT (`Comp Trim`) |

**ENHANCE**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| A · LOW | GAIN (`Enh A Gain`) | WIDTH (`Enh A Width`) | SOLO · BYPASS (`Enh A Solo`, `Enh A Bypass`) |
| B · LOW MID | GAIN (`Enh B Gain`) | WIDTH (`Enh B Width`) | SOLO · BYPASS (`Enh B Solo`, `Enh B Bypass`) |
| C · MID | GAIN (`Enh C Gain`) | WIDTH (`Enh C Width`) | SOLO · BYPASS (`Enh C Solo`, `Enh C Bypass`) |
| D · PRESENCE | GAIN (`Enh D Gain`) | WIDTH (`Enh D Width`) | SOLO · BYPASS (`Enh D Solo`, `Enh D Bypass`) |

**ENHANCE** · AIR

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| E · AIR | GAIN (`Enh E Gain`) | WIDTH (`Enh E Width`) | SOLO · BYPASS (`Enh E Solo`, `Enh E Bypass`) |
| XOVER · ATTACK | – | PRESENCE | AIR (`Enh Xover 4`) | ATTACK (`Enh Attack`) |
| CROSSOVER | LOW | LOW MID (`Enh Xover 1`) | LOW MID | MID (`Enh Xover 2`) | MID | PRESENCE (`Enh Xover 3`) |
| LEVEL | DRY (`Enh Dry`) | ENH INPUT (`Enh Input`) | ENH OUTPUT (`Enh Output`) |

**LIMIT**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| LIMITER | MODE (`Lim Mode`) | RELEASE (`Lim Release`) | – |
| COMP · AUTO FADE | AUTO FADE (`Fade`) | FADE TIME (`Fade Time`) | – |
| COMP | THRESHOLD (`Comp Thresh`) | MAKEUP (`Comp Makeup`) | MIX (`Comp Mix`) |
| LIMIT · OUTPUT | DRIVE (`Lim Drive`) | CEILING (`Lim Ceiling`) | OUTPUT (`Output`) |
<!-- screen-map:end -->

## Parameters

| # | Name | Range | Default | What it does |
|---|---|---|---|---|
| 0 | Output | −24 … 0 dB | 0.0 dB | Final level, after LIMIT: it only turns down (parameter 0: the host nudges it on load, harmless) |
| 1 | Input | −24 … +24 dB | 0.0 dB | Level into the chain |

The modules' parameters follow in chain order, each through its shared binding in `plugins/AuxioxModules/params/`, whose header lists every field with its range and default: FILTER (#2–#5, `filter_params.h`), EQ (#6–#23, `eq_params.h`), COMP (#24–#39, `comp_params.h`, with Punchline's ids), ENHANCE (#40–#68, `enhancer_params.h`), LIMIT (#69–#74, `limit_params.h`). Then **Meters** (#75), the read-only displays (#76–#82), **Monitor Off** (#83, momentary: the header tag's clear), **Anim** (#84, read-only, added in 1.0.1: the frame of the sage's animation, 0–15; it stays at 0 since 1.1.0) and **Scene** (#85, read-only, added in 1.1.0: the frame every window shows, 0–19: 0–7 LOOP while audio plays, 8–15 HIT on a transient, 16–19 REST after 2 s of silence; Adept steps it from the input's level before INPUT, while METERS is on). Parameter order, ids and names are permanent once Adept ships.

## Programs

| # | Name | What it sets |
|---|---|---|
| 0 | Init | A flat EQ and the limiter at −0.3 dB: transparent until pushed. |
| 1 | Clean Slate | Everything off. |
| 2 | Master Glue | COMP at 2:1, 30 ms attack, Auto release, sidechain high-passed at 90 Hz; +2 dB into the limiter. |
| 3 | Loud And Clear | A 25 Hz low cut, gentle shelves, 4:1 glue, a touch of AIR, +6 dB into a faster limiter. |
| 4 | Warm Tilt | Low shelf up, high shelf down, a 25 Hz low cut. |
| 5 | Bright Air | A little mud out, a 12 kHz shelf up, the enhancer's presence and air bands. |
| 6 | Clean Up | Corrective: 30 Hz low cut at 48 dB, a cut around 250 Hz, an 18 kHz high cut. |
| 7 | Filter Sweep | The FILTER on, part-way closed, with resonance. |

## Release notes

What changed for players, version by version (the release pages on GitHub carry these notes; the detailed development log is under [Status](#status)).

### 1.4.1

First public release, and the first for desktop DAWs: VST3, AU and a standalone app on macOS, with the MPC's own screens and the same sound as the MPC build.

## Build and test

```
python3 tools/build.py plugins/Adept
.sdk-tools/host_sim plugins/Adept/build/native/adept.dylib test --wav plugins/Adept/build/test.wav
c++ -std=c++17 -O2 -Iframework -Iplugins/Adept/src plugins/Adept/tests/acceptance_test.cpp -o plugins/Adept/build/acceptance_test && plugins/Adept/build/acceptance_test
PY=.sdk-tools/punchline-skin-env/bin/python3; $PY plugins/Adept/ui/make_skin.py [--preview DIR] [--update-readme]
```

The acceptance test (61 checks) covers:
- **The EQ:**
  - a flat EQ is bit-exact, and off it is untouched;
  - the bell and the shelves measure their gain (+6.00 dB at the bell's centre, half the gain at a shelf's frequency);
  - the cuts are −3 dB at the cutoff, with the Butterworth slopes (−12, −24, −48 dB an octave out);
  - a gain jump glides without a click.
- **LIMIT:**
  - off, it is an exact 64-sample delay, and below the ceiling it is bit-exact;
  - it never passes the ceiling in either mode at 44.1, 48 and 96 kHz;
  - LIMIT keeps 3 % of samples on the ceiling where CLIP keeps 74 %;
  - it reduces by exactly the gain needed, then releases.
- **COMP's binding:** Punchline's ids, and the fade-time taper.
- **The plugin:**
  - the parameter list, the Knob FX indices, the power defaults and the latency;
  - Init is transparent, bit for bit;
  - the ceiling holds with +18 dB in and every module on;
  - the chain order, run by hand, matches bit for bit;
  - the header tag and its clear;
  - the programs;
  - the meters never change the audio;
  - Scene is appended last as a read-only display, sleeps (16–19) on silence and wakes with audio at 44.1 and 48 kHz, and stands still with METERS off; Anim stays at 0 (the scene clock itself: `plugins/AuxioxModules/tests/scene_clock_test.cpp`);
  - random settings with full-scale noise stay finite and under 0 dBFS;
  - CPU.

`host_sim` passes 20 / 20 with no warnings.

## Status

- **1.0.0:** first version. Built and tested on the computer; installed on an MPC One, where all 8 pages draw as designed (2026-11-28). Not yet listened to on the device.
- **1.0.0, pixel look (2026-11-28):** only the screens changed: the sound, parameters, saved projects and the MPC Sample knobs are the same. The screens now have 8-bit knobs and gold instead of the Auxiox violet for lit controls, meters and menus, and Adept's world (gold dunes at sunset, a temple and a robed sage) behind every page and in the free columns. Images in memory: 75 MB → 53 MB; on disk: 10.8 MB → 1.3 MB, so the plugin opens faster. Installed on the MPC One, where all 8 pages draw as designed with all four suite plugins open at once (2026-11-28). The panels are frosted dark glass over the world. The character in each free column stands still: the MPC does not play animated film strips.
- **1.0.1 (2026-11-28):** the sage moves. Because the MPC ignores a strip's `animated` flag, Adept drives the animation itself: a new read-only parameter, **Anim** (#84, appended last), steps through the 16 frames 8 times a second (a 2 s loop) while METERS is on, and the free columns' character strips follow it (EQ HIGH, FADE and LIMIT, each while its module is on). METERS off stops it, and then it costs nothing. The sound, the other 84 parameters, saved projects and the MPC Sample knobs are unchanged. Validate 0 / 0, host_sim 20 / 20, acceptance 56 / 56. Installed on the MPC One (2026-11-28): the sage moves, and a timed burst of captures on LIMIT fits 8.0 frames a second exactly (a 2 s loop).
- **1.0.2 (2026-11-29):** every window onto the world comes alive, not only the free columns: the sage's orb and spark, twinkling stars, and a Windhund (a slender fawn sighthound) sitting beside the temple, wagging its tail and flicking an ear. The moving parts are small film strips over the still page, cut from 16 moments of each window and bound to Anim; each runs only while METERS and its window's module are on. The small windows now frame the character, the dog or the landmark whole (never cut in half, each once a page, never under the emblem). Only the screens changed. Installed on the MPC One (2026-11-29); its pages were seen on the device in critique 9's captures.
- **1.0.3 (2026-11-29), critique 8:** COMPRESSOR IN is off the screen and always In (a second gate inside COMP; the parameter stays, Adept ignores it; raise THRESHOLD for saturation without compression). The FADE page is gone: AUTO FADE sits on LIMIT, which is now the finishing page (LIMIT · OUTPUT in column 4, the output level in the strip). HIGH CUT's ring is empty at Off and greys SLOPE there. Knob FX: Output on knob 3, Drive and Ceiling on SHIFT. The screens: the sage's sun toned so it never outshines the values, calm glass, a slimmer grey Windhund, emblem tiles where a window has nothing to frame, a blend glyph for MIX, a shelf glyph on the shelf frequencies, taller chain blocks, armed switches in the accent. The sound and saved projects are unchanged except COMPRESSOR IN. Validate 0 / 0, host_sim 20 / 20, acceptance 57 / 57. Verified on the MPC One (2026-11-29): all pages captured for critique 9.
- **1.0.4 (2026-11-29), critique 9:** only the screens changed. RELEASE's stand-in reads LIMIT ONLY (was CLIP: NONE). HUM's stand-in is plain dim text, no longer a dashed box that looked like a disabled switch. The windows: one emblem a page (EQ HIGH had two identical EQ tiles); a window with nothing whole to frame shows the sky; the temple whole and once a page; no view repeated on another page; EQ HIGH and LIMIT show the world from two sides. An armed choice is outlined in dim cream, not the accent. Unused images no longer ship. Validate 0 / 0, host_sim 20 / 20, acceptance 57 / 57. Installed and verified on the MPC One (2026-11-29): all pages captured.
- **1.0.5 (2026-11-29), critique 10:** only the screens changed. AUTO FADE is also on COMP (MAKEUP · MIX, row 3), as well as on LIMIT. The windows: the sage only in two-row windows, whole; one-row windows show the sky, each unlike the others; emblems toned under the values; EQ HIGH's and LIMIT's suns in different places. Scales and ticks 13 px. Validate 0 / 0, host_sim 20 / 20, acceptance 57 / 57. Installed and verified on the MPC One (2026-11-29): all pages captured.
- **1.0.6 (2026-11-29), critique 11:** only the screens changed. The EQ glyphs draw what the band does: MID, LOW MID and HIGH MID a centred bell up or down with their gain, LOW SHELF a low shelf, and each FREQUENCY the band either way with a mark where it sits (MID had drawn a boost while cutting). A bipolar ring lights its first dot as soon as the value leaves zero (+2.2 dB had shown nothing); WIDTH is bipolar (x1.00 at the centre, Mono to the left); CEILING's ring is empty at 0 dB. LIMIT's strip reads CLIPPING or LIMITING with MODE. MAIN's chain makes room for a window with the Windhund under the night sky, moving while METERS is on. Windows with nothing to frame are clear panes, and the ENHANCE emblem no longer outshines the values. Validate 0 / 0, host_sim 20 / 20, acceptance 57 / 57. Installed on the MPC One (2026-11-29).
- **1.0.7 (2026-11-29), critique 12:** only the screens changed. CEILING shows a dot at its value (1.0.6's reversed ring had been empty at 0 dB, where the ceiling clamps hardest). ENHANCE's trims read ENH INPUT and ENH OUTPUT. COMP's HUM (50 / 60 Hz) is touch only. Windows with nothing of their own to frame show a far prop of the desert (an obelisk, a palm, a ruin, a cairn). Every emblem roundel is toned under the values (AIR's had been brighter than them).
- **1.0.8 (2026-11-29), critique 13:** THRESHOLD shows the threshold it sets, in dB, for the RATIO in use (e.g. −13.6 dB at the default, where it read "+9.0 dB" on the console's scale). Only the display text changed; the parameter, its range and saved projects are as before. The screens:
  - CUTOFF's ring is empty at Open, where the filter is flat, and RESONANCE greys there.
  - THRESHOLD and CEILING show a dot at their value.
  - A band's BYPASS greys its GAIN and WIDTH.
  - COMP's trim reads COMP OUTPUT.
  - The desert's far props are larger and rim-lit, and move a little.
- **1.1.0 (2026-11-29), the 8-bit pass:** the windows react to the sound. A new read-only parameter, **Scene** (#85, appended last; the scene clock in `plugins/AuxioxModules/params/display_publisher.h`), is the frame every window's film strip shows: 0–7 loop at 6 frames a second while audio plays; 8–15 play once at 8 frames a second on a transient (a new hit restarts them only from frame 11 on, so a kick every half second gives one bark per kick, not a stutter); 16–19 loop at 2 frames a second once the input has been silent for 2 s (where a freshly loaded Adept starts). It listens to the input before INPUT, only while METERS is on; Anim stays at 0. The sound, the other parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 61 / 61, scene_clock_test 65 / 65. **Screens:** every window is a scene with a job (`AuxioxModules/ui/stories.py`), moved by Scene: MAIN, the Windhund (asleep in silence, ears up and a bark on a hit); EQ, heat shimmer over the dunes and the temple's fire bowl; EQ HIGH, the sage and the Windhund at the temple (the staff's orb swells on a hit), a kite, the shimmer; AIR, the kite (a gust lifts it); LIMIT, the gate holding back a sandstorm, the obelisk, and the staff's orb squeezed on each hit (COMP). The Windhund and the sage are redrawn larger and in more detail (deep chest, tucked waist, gold collar); the module emblems left the windows. The value glyphs are 8-bit (18 x 11 art px, 72 x 44): MIX a flask filling, levels an LED staircase, filters the band that passes, THRESHOLD and CEILING pixel bars against their line. Images 63.2 MB decoded (61 before). All four suite plugins together: about 271 MB (258 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-29, files verified); on the device the dog sleeps while the music is stopped (the user, 2026-11-30).
- **1.2.0 (2026-11-30), the boxes pass (screens only):** the chrome turns 8-bit to match the art (`plugins/AuxioxModules/ui/retro.py`). Panels, windows and the strip are pixel windows with stepped corners, an ink outline and light from above; each panel title sits on a dark header plate with a rule in its module's colour. Switches are raised keys that press in when on, with a square lamp. Every meter lights in whole LED blocks, level meters hot near the top. Captions and switch words are in Silkscreen; titles, the page row and the wordmark badge in Press Start 2P (both SIL OFL). Live values, and the small numbers on scales, stay in Titillium to match what the MPC draws. The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 61 / 61, scene_clock_test 65 / 65. Images 63.2 MB decoded, unchanged; 0.67 MB on disk (0.95 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked page by page on the device the same day (fixed in 1.2.1).
- **1.2.1 (2026-11-30), the boxes pass checked on the device (screens only):** all pages captured on the MPC One; fixed: SLOPE reads 12 dB / 24 dB / 48 dB and HUM 50 Hz / 60 Hz (the pixel face had drawn DB and HZ); RATIO · SIDECHAIN is in the title face again; the header's OUT is in the pixel face like IN. CROSSOVER · ATTACK (AIR) is a cell too long for the title face, so it reads XOVER · ATTACK. The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 61 / 61, scene_clock_test 65 / 65. Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked on the device with music playing: every fix shows as built.
- **1.3.0 (2026-11-30), knob windows (screens only):** a window follows a knob on its page, so the picture shows what the knob does; the scene clock (loop, hit, rest) runs on top. AIR's window follows the AIR band's GAIN (`Enh E Gain`, #50): the wind, so the kite lies on the sand at Off and flies higher with the gain. On the sand while ENHANCE is off. EQ HIGH's kite is unchanged. The knob is drawn in 5 levels (`AuxioxModules/ui/stories.py` KNOBS; the kit shows the level the knob is in). The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 61 / 61, scene_clock_test 65 / 65. Images 64.5 MB decoded (63.3 before); all four suite plugins 281.5 MB (271.9 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked on the device with music playing (the knob window shows its level).
- **1.4.0 (2026-11-30), critique 14 (screens only):** more of every page answers the Q-Links (69 of 84 slots act, 63 before), and the bottom-right Q-Link is the output. COMP: MAKEUP · MIX moves to column 4 and ends on COMP OUTPUT, so RATIO · SIDECHAIN and SATURATION each move one column left; AUTO FADE lives only on LIMIT. EQ HIGH holds LIMIT · OUTPUT in its free column 4, and LIMIT holds MAIN's COMP panel in column 3 (the same Q-Links as on MAIN). AIR: the kite's window sits on GAIN's row next to the AIR band (XOVER · ATTACK moves to column 2, CROSSOVER to column 3), and the kite no longer flies on EQ HIGH. A chosen segment is now filled with the plugin's colour under its word, the other choices' words muted, and it keeps that look, in grey, while its module is off (a chosen key had differed from its neighbours by a 2 px outline). The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 61 / 61, scene_clock_test 65 / 65. Images 63.4 MB decoded (64.5 before); all four suite plugins 271.3 MB (281.5 before). Built and tested on the computer. Installed on the MPC One (drive 1, 2026-11-30, files verified) and checked page by page on the device with music playing.
- **1.4.1 (2026-11-30), critique 15 (screens only):** a chosen segment's face is a toned shade of the plugin's gold, about 2:1 above its neighbours (1.4.0's wash was about 1.25:1), with its word drawn exactly over the muted one (1.4.0 had drawn it 1 px off in some keys). EQ HIGH repeats MID in column 4, so that knob is the centre band on both EQ pages (1.4.0 had put the limiter's DRIVE there). AIR's kite keeps its height while the music is stopped. The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 61 / 61, scene_clock_test 65 / 65. Images 63.1 MB decoded; all four suite plugins 268.8 MB (271.3 before). Built and tested on the computer. Installed on the MPC One (drive 1, 2026-11-30, files verified). Checked on the device with music playing.

## Licence

MIT, by Auxiox. All the DSP is original code (`plugins/AuxioxModules/dsp/filter.h`, `eq.h`, `comp.h`, `enhancer.h`, `limit.h`): the EQ follows the RBJ Audio EQ Cookbook formulas (public) and the limiter is HARMONICS' output stage. The screen text is rendered from Titillium Web, Silkscreen and Press Start 2P (each under the SIL Open Font License 1.1, with its licence in `plugins/AuxioxModules/ui/fonts/`), and only the rendered images ship.

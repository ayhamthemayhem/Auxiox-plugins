# Athanor, by Auxiox

Room, delay and space for the MPC: a tape **slap** and a tape **delay** (two lines on one tape engine, the delay with ping-pong) feeding a vintage-style **plate** reverb. Athanor is the space plugin of the Auxiox suite (Azoth, Calcinator, Athanor, Adept); it takes over the echo of Punchline and Patina.

**Requirements:** MPC OS **3.10.1 or later**, with **Preferences → Enhancements (Beta) → Enable Enhancements** and **External Plugin Support** switched on. It runs on 32-bit and 64-bit MPCs.

**MPC Sample:** Athanor also runs there as a Knob FX (firmware 1.4.0 or later; MIDI Config → Dev Enhancements (Beta), then Custom Plug-In Support), installed through the MPC Sample's microSD card in SD Card Access mode (`docs/knob-fx.md`). Its knobs are **Time** (Slap Time), **Fbk** (Slap Fbk: with TIME, a repeating echo, since DELAY cannot be switched on there) and **Mix** (knob 3, as in every suite plugin); with SHIFT, **Decay** (Plate RT), **PreDly** (Pre-Delay) and **Damp** (Plate Damp).

## Signal flow

```
in × Input ─┬─► SLAP  (short tape slap)                ─┬─► direct ───────────┐
            ├─► DELAY (rhythmic tape echoes, ping-pong) ─┼─► direct ───────────┤
            │                                  each line's plate feed          │
            └─► (the dry signal, unless a line feeds the plate) ─► PLATE ──────┤
                                                                               ▼
out = (wet × Mix + in × (1 − Mix)) × make-up, clipped above +6 dB, × Output
```

- **SLAP and DELAY** run on the same tape engine (the ECHO module's `TapeLine`): time or tempo sync (1/16T to a bar), tape speed (7.5 ips 4 kHz, 15 ips 2.5 kHz, 30 ips flat), feedback through a 16 kHz low-pass with a soft ceiling, wow, high-pass and damping. DELAY adds **ping-pong**.
- **Delay feeds reverb:** each line can feed the plate (series), go to the output directly (parallel), or both, each with its own trim. When no line feeds the plate, the dry signal does.
- **Line power:** SLAP, DELAY and PLATE each switch on and off (MAIN's chain blocks, and the header switch on their pages). At Init, SLAP and PLATE are on and DELAY is off.
- **On a return (send) track,** set **Mix** to 100 % (the **Return** program does), so the return carries only the space.
- **Latency:** none. **CPU:** about 76 ns per stereo frame on a Mac with all three lines on (the MPC is 10–40× slower; the host simulator measures 0.3 % of a block).

## Keys and pages

The MPC shows four function keys under the screen, in signal order: **MAIN** (press again for **ROUTES**), **SLAP**, **DELAY**, **PLATE**. Pages use the Auxiox suite's grid: four panels of three rows, one Q-Link column each (row 1 is the top knob; the fourth Q-Link row is left free). Colour family: night blues (SLAP aqua, DELAY sky, PLATE cobalt).

- **MAIN:** the three lines as chain blocks (lit = on; tap to switch), each line's main controls, Mix, Input and Output.
- **ROUTES:** what each line feeds (DIRECT, PLATE) and its trims (a trim dims while its route is off), and PLATE (decay, pre-delay, plate level, as on MAIN; each line's MUTE and SOLO are on its own page). A line that is on but feeds nothing shows its chain block armed; "DRY IN" by the PLATE meter while no line feeds the plate (it then takes the dry signal). Mix, Input and Output in column 4, as on MAIN.
- **SLAP / DELAY:** TEMPO SYNC first, then TIME (or SYNC ON) and NOTE VALUE (or SYNC OFF), repeats (feedback, wow, damping), tape speed and high-pass, level, the line's MUTE and SOLO, and OUTPUT on the bottom-right Q-Link (as on MAIN; it stays lit while the line is off). DELAY adds PING-PONG. The live strip shows the line's time over a picture of its repeats, then each line's level.
- **PLATE:** decay and pre-delay, low and high decay, damping, high-pass and chorus, level, MUTE and SOLO, and OUTPUT.
- **Header:** the IN / OUT meters, the METERS switch, the page's line switch (SLAP ON), and a pink tag that names a solo or mute (SLAP SOLO, DELAY MUTE +1); tap it to clear them all.
- **Q-Links:** MUTE and SOLO are touch only, so a stray knob turn never replaces what you hear; so are the feeds' DIRECT and PLATE (a pair of keys is touch only on both sides).

### Screen map

<!-- screen-map:start -->
The skin's pages, generated from the skin (`ui/make_skin.py --update-readme`). Each panel is one Q-Link
column: row 1 is the top knob of that column. A panel marked IN dims while that switch is off.

**MAIN**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| SLAP | FEEDBACK (`Slap Fbk`) | TIME (`Slap Time`) | SLAP LEVEL (`Slap Level`) |
| DELAY | FEEDBACK (`Delay Fbk`) | NOTE VALUE (`Delay Div`) | DELAY LEVEL (`Delay Level`) |
| PLATE | DECAY (`Plate RT`) | PRE-DELAY (`Pre-Delay`) | PLATE LEVEL (`Plate Level`) |
| MIX · LEVEL | MIX (`Echo Mix`) | INPUT (`Echo Input`) | OUTPUT (`Echo Output`) |

**MAIN** · ROUTES

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| SLAP FEEDS | DIRECT · PLATE (`Slap>Out`, `Slap>Plate`) | DIRECT TRIM (`Send Out`) | PLATE TRIM (`Send Plate`) |
| DELAY FEEDS | DIRECT · PLATE (`Delay>Out`, `Delay>Plate`) | DIRECT TRIM (`DOut Trim`) | PLATE TRIM (`DPlate Trim`) |
| PLATE | DECAY (`Plate RT`) | PRE-DELAY (`Pre-Delay`) | PLATE LEVEL (`Plate Level`) |
| MIX · LEVEL | MIX (`Echo Mix`) | INPUT (`Echo Input`) | OUTPUT (`Echo Output`) |

**SLAP**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| TIME | TEMPO SYNC (`Slap Sync`) | TIME (`Slap Time`) | NOTE VALUE (`Slap Div`) |
| REPEATS | FEEDBACK (`Slap Fbk`) | WOW (`Slap Mod`) | DAMPING (`Slap Damp`) |
| TAPE · FILTER | SLAP SPEED (`Tape Speed`) | HIGH-PASS (`Slap HP`) | – |
| LEVEL | SLAP LEVEL (`Slap Level`) | MUTE · SOLO (`Slap Mute`, `Slap Solo`) | OUTPUT (`Echo Output`) |

**DELAY**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| TIME | TEMPO SYNC (`Delay Sync`) | TIME (`Delay Time`) | NOTE VALUE (`Delay Div`) |
| REPEATS | FEEDBACK (`Delay Fbk`) | WOW (`Delay Mod`) | DAMPING (`Delay Damp`) |
| TAPE · STEREO | DELAY SPEED (`Delay Tape`) | HIGH-PASS (`Delay HP`) | PING-PONG (`Delay Ping`) |
| LEVEL | DELAY LEVEL (`Delay Level`) | MUTE · SOLO (`Delay Mute`, `Delay Solo`) | OUTPUT (`Echo Output`) |

**PLATE**

| Panel | Row 1 | Row 2 | Row 3 |
|---|---|---|---|
| TIME | DECAY (`Plate RT`) | PRE-DELAY (`Pre-Delay`) | – |
| DECAY SHAPE | LOW DECAY (`RT Low`) | HIGH DECAY (`RT High`) | – |
| TONE | DAMPING (`Plate Damp`) | HIGH-PASS (`Plate HP`) | CHORUS (`Plate Mod`) |
| LEVEL | PLATE LEVEL (`Plate Level`) | MUTE · SOLO (`Plate Mute`, `Plate Solo`) | OUTPUT (`Echo Output`) |
<!-- screen-map:end -->

## Parameters

| # | Name | Range | Default | What it does |
|---|---|---|---|---|
| 0 | Echo Output | -12 … +12 dB | 0.0 dB | Output level (parameter 0: the host nudges it on load, harmless). |
| 1 | Echo Mix | 0 … 100 % | 50 % | Wet against dry; 100 % on a return track. Make-up gain follows Mix. |
| 2 | Echo Input | -12 … +12 dB | 0.0 dB | Level into all three lines; above +6 dB it also lowers the output clipper's threshold. |
| 3 | Slap On | Off / On | On | SLAP line power (MAIN's first chain block). |
| 4 | Slap Time | 1 … 5000 ms | 229 ms | Slap delay when Sync is off. |
| 5 | Slap Sync | Off / On | Off | Slap time from the tempo (Slap Div). |
| 6 | Slap Div | 1/16T … 1 bar | 1/8 | Slap note value when synced. |
| 7 | Tape Speed | 7.5 / 15 / 30 ips | 15 ips | Slap tape tone; chosen while Sync is off it also sets Slap Time to that speed's head gap (332 / 166 / 83 ms). |
| 8 | Slap Fbk | 0 … 100 % | 17.7 % | Slap repeats. |
| 9 | Slap HP | Off, 16 … 350 Hz | Off | High-pass on the slap. |
| 10 | Slap Damp | Off, 21 … 3 kHz | Off | Low-pass on the slap (right = darker). |
| 11 | Slap Level | -inf … +10 dB | 0.0 dB | Slap level. |
| 12 | Slap Mod | Off … 100 % | Off | Wow on the slap's delay. |
| 13 | Slap>Plate | Off / On | Off | The slap feeds the plate. |
| 14 | Slap>Out | Off / On | On | The slap goes to the output directly. |
| 15 | Send Plate | -inf … +10 dB | 0.0 dB | PLATE TRIM: the slap's level into the plate. |
| 16 | Send Out | -inf … +10 dB | 0.0 dB | DIRECT TRIM: the slap's direct level. |
| 17 | Slap Mute | Off / On | Off | Mutes the slap (header tag). |
| 18 | Slap Solo | Off / On | Off | Solos the slap (header tag). |
| 19 | Delay On | Off / On | Off | DELAY line power (Off at Init). |
| 20 | Delay Time | 1 … 5000 ms | 375 ms | Delay time when Sync is off. |
| 21 | Delay Sync | Off / On | On | Delay time from the tempo (On at Init). |
| 22 | Delay Div | 1/16T … 1 bar | 1/4 | Delay note value when synced (1/4 at Init). |
| 23 | Delay Tape | 7.5 / 15 / 30 ips | 15 ips | Delay tape tone (tone only; never moves Delay Time). |
| 24 | Delay Fbk | 0 … 100 % | 35.0 % | Delay repeats. |
| 25 | Delay HP | Off, 16 … 350 Hz | Off | High-pass on the delay. |
| 26 | Delay Damp | Off, 21 … 3 kHz | Off | Low-pass on the delay (right = darker). |
| 27 | Delay Level | -inf … +10 dB | 0.0 dB | Delay level. |
| 28 | Delay Mod | Off … 100 % | Off | Wow on the delay's time. |
| 29 | Delay Ping | Off / On | Off | Ping-pong: the mono input starts on the left and each side's repeat feeds the other. |
| 30 | Delay>Plate | Off / On | Off | The delay feeds the plate. |
| 31 | Delay>Out | Off / On | On | The delay goes to the output directly. |
| 32 | DPlate Trim | -inf … +10 dB | 0.0 dB | PLATE TRIM: the delay's level into the plate. |
| 33 | DOut Trim | -inf … +10 dB | 0.0 dB | DIRECT TRIM: the delay's direct level. |
| 34 | Delay Mute | Off / On | Off | Mutes the delay (header tag). |
| 35 | Delay Solo | Off / On | Off | Solos the delay (header tag). |
| 36 | Plate On | Off / On | On | PLATE line power. |
| 37 | Pre-Delay | 0 … 1000 ms | 150 ms | Time before the plate starts. |
| 38 | Plate RT | 0.1 … 20 s | 2.0 s | Plate decay (DECAY). |
| 39 | RT Low | ×0.25 / ×1 / ×4 | x0.25 | Low-frequency decay against DECAY. |
| 40 | RT High | ×0.25 / ×1 / ×4 | x1 | High-frequency decay against DECAY. |
| 41 | Plate HP | Off, 16 … 500 Hz | Off | High-pass on the plate. |
| 42 | Plate Damp | Off, 21 … 1 kHz | Off | Low-pass on the plate (right = darker). |
| 43 | Plate Level | -inf … +10 dB | 0.0 dB | Plate level (also re-voices the plate). |
| 44 | Plate Mod | Off … 100 % | Off | Chorus on the plate (CHORUS). |
| 45 | Plate Mute | Off / On | Off | Mutes the plate (header tag). |
| 46 | Plate Solo | Off / On | Off | Solos the plate (header tag). |
| 47 | Echo | Off / On | On | The whole effect's power (On; the MPC's own insert switch is the usual bypass). |
| 48 | Echo Time | read-out | 229 ms | The slap time in use (the synced value when Sync is on). |
| 49 | Delay Now | read-out | 375 ms | The delay time in use. |
| 50 | Slap Meter | read-out | -inf dB | Slap level. |
| 51 | Delay Meter | read-out | -inf dB | Delay level. |
| 52 | Plate Meter | read-out | -inf dB | Plate level. |
| 53 | Echo Clip | read-out | 0.0 dB | Output clipper gain reduction. |
| 54 | Meters | Off / On | On | The live displays (they cost the MPC some screen-thread CPU). |
| 55 | In Level | read-out | -inf dB | Input level. |
| 56 | In Hold | read-out | -inf dB | Input peak hold. |
| 57 | Out Level | read-out | -inf dB | Output level. |
| 58 | Out Hold | read-out | -inf dB | Output peak hold. |
| 59 | Monitor | read-out | - | The header tag: which solo or mute is on. |
| 60 | Monitor Off | Off / On | Off | Momentary: every solo and mute off (tap the header tag). |
| 61 | Anim | read-out, 0–15 | 0 | Added in 1.0.1: the frame of the art windows' animation; stays at 0 since 1.1.0. |
| 62 | Scene | read-out, 0–19 | 16 | Added in 1.1.0: the frame every window shows: 0–7 LOOP while audio plays, 8–15 HIT on a transient, 16–19 REST after 2 s of silence; stepped from the input's level while METERS is on. |

Parameter order, ids and names are permanent once Athanor ships (projects store them). All but the last nine come from the shared ECHO binding (`plugins/AuxioxModules/params/echo_params.h`).

## Programs

| # | Name | What it sets |
|---|---|---|
| 0 | Init | A slap into a 2 s plate, half wet (DELAY off). |
| 1 | Return | Wet only, all three lines, both delays into the plate: for a return track. |
| 2 | Slapback | A 110 ms slap at 7.5 ips, no plate. |
| 3 | Dub Delay | Ping-pong 1/8D delay, dark and wobbly, into a 3.5 s plate; no slap. |
| 4 | Tape Echoes | Slap and ping-pong delay, both with wow, into a 4 s chorused plate. |
| 5 | Plate Only | A 1.6 s plate with a short pre-delay. |
| 6 | Long Plate | An 8 s plate, filtered and chorused. |

## Release notes

What changed for players, version by version (the release pages on GitHub carry these notes; the detailed development log is under [Status](#status)).

### 1.4.2

First public release, and the first for desktop DAWs: VST3, AU and a standalone app on macOS, with the MPC's own screens and the same sound as the MPC build. Program 4 is now called Tape Echoes (same settings and sound).

## Build and test

```
python3 tools/build.py plugins/Athanor
.sdk-tools/host_sim plugins/Athanor/build/native/athanor.dylib test --wav plugins/Athanor/build/test.wav
c++ -std=c++17 -O2 -Iframework -Iplugins/Athanor/src plugins/Athanor/tests/acceptance_test.cpp -o plugins/Athanor/build/acceptance_test && plugins/Athanor/build/acceptance_test
PY=.sdk-tools/punchline-skin-env/bin/python3; $PY plugins/Athanor/ui/make_skin.py [--preview DIR] [--update-readme]
```

The acceptance test checks the DELAY line (its time, tempo sync, ping-pong, bounded feedback, line power, the plate feed), stability under random settings at 44.1, 48 and 96 kHz, the binding's ids and names, that Scene (#62) is appended last as a read-only display, sleeps (16–19) on silence, wakes with audio and stands still with METERS off while Anim (#61) stays at 0 (the scene clock itself: `plugins/AuxioxModules/tests/scene_clock_test.cpp`), and CPU. The classic ECHO (DELAY off) was checked bit-exact against its output before the slap moved onto the shared engine.

## Status

- **1.0.0:** first version. Built and tested on the computer; installed on an MPC One, where all five pages draw (the 4 × 3 grid, the live time read-outs: 1/4 at the project tempo reads 706 ms). Not yet listened to on the device.
- **1.0.0, pixel look (2026-11-28):** only the screens changed: the sound, parameters, saved projects and the MPC Sample knobs are the same. The screens now have 8-bit knobs and violet (the suite's purple plugin) instead of the Auxiox violet for lit controls, meters and menus, and Athanor's world (violet mountains at dusk, the furnace tower and a hooded star-gazer) behind every page and in the free columns. Images in memory: 52 MB → 36 MB; on disk: 7.9 MB → 0.8 MB, so the plugin opens faster. Installed on the MPC One, where all 5 pages draw as designed with all four suite plugins open at once (2026-11-28). The panels are frosted dark glass over the world.
- **1.0.1 (2026-11-29):** the art windows come alive. A new read-only parameter, **Anim** (#61, appended last), steps 8 times a second while METERS is on, and small film strips in the windows of SLAP, DELAY and PLATE follow it: the star-gazer's lantern, the furnace tower's fire, lit slits and the smoke now rising from its roof, a Jack Russell beside the tower wagging its tail, and twinkling stars. Each window frames a different one. A strip runs only while METERS and its panel's module are on; otherwise the still page shows. The sound, the other parameters, saved projects and the MPC Sample knobs are unchanged. About 1.2 MB of images in memory. Validate 0 / 0, host_sim 20 / 20, acceptance 26 / 26. Installed on the MPC One (2026-11-29); its pages were seen on the device in critique 9's captures.
- SLAP, DELAY and PLATE borrow the ECHO emblem until they get their own drawings.
- **1.0.2 (2026-11-29), critique 8:** the programs: **Dub Delay** is now program 1, right after Init. The rest are the screens: TEMPO SYNC heads each TIME panel (DELAY's default page opens on a live NOTE VALUE, not a dead knob); ROUTES gives its MUTE · SOLO column to a window onto Athanor's world; an armed chain block for a line that feeds nothing; DRY IN while the plate takes the dry signal; OUT CLIP (was ECHO CLIP); SLAP, DELAY and PLATE emblems of their own; SLAP in periwinkle, apart from the violet accent and the monitor pink; MUTE | SOLO labels that fit. Knob FX: Time, Fbk and Mix (knob 3), Decay, PreDly and Damp on SHIFT. Validate 0 errors and 1 spacing warning (ROUTES' free column), host_sim 20 / 20, acceptance 26 / 26. Verified on the MPC One (2026-11-29): all pages captured for critique 9.
- **1.0.3 (2026-11-29), critique 9:** only the screens changed. The windows: one emblem a page; the tower whole and once a page (PLATE had shown it in two windows); a window with nothing whole to frame shows the sky; no view repeated on another page. The TIME stand-in reads SYNC ON (with SYNC OFF under NOTE VALUE). An armed choice (its module off, e.g. DELAY's 15 IPS) is outlined in dim cream, not the accent. Unused images no longer ship. Validate 0 errors and 1 spacing warning, host_sim 20 / 20, acceptance 26 / 26. Installed and verified on the MPC One (2026-11-29): all pages captured.
- **1.0.4 (2026-11-29), critique 10:** only the screens changed. The windows: the star-gazer only in the ROUTES free column, whole (it had all but vanished, cut off, in the one-row windows); one-row windows show the tower or the sky, no view repeated on another page (SLAP and PLATE had shared one); emblems toned under the values. Scales, ticks and DRY IN larger. Validate 0 errors and 1 spacing warning, host_sim 20 / 20, acceptance 26 / 26. Installed and verified on the MPC One (2026-11-29): all pages captured.
- **1.0.5 (2026-11-29), critique 11:** only the screens changed. The strip's SLAP, DELAY and PLATE levels each dim with their own line (the DELAY page had greyed the live SLAP and PLATE while DELAY was off). A bipolar ring lights its first dot as soon as the value leaves zero. MAIN's chain makes room for a window with the Jack Russell under the violet sky, moving while METERS is on. Windows with nothing to frame are clear panes; the world's brightest stars stay under the values. Validate 0 errors and 1 known spacing warning, host_sim 20 / 20, acceptance 26 / 26. Installed on the MPC One (2026-11-29).
- **1.0.6 (2026-11-29), critique 12:** only the screens changed. MAIN's SLAP and DELAY columns do the same jobs row by row: FEEDBACK, then the line's time, then its level (SLAP had led with TIME). SLAP's and PLATE's bare windows show far props (a comet, a crag), and filter glyphs at Off draw a dim line.
- **1.0.7 (2026-11-29), critique 13:** only the screens changed. The far props (a comet, a crag) are larger and rim-lit, and move a little.
- **1.1.0 (2026-11-29), the 8-bit pass:** the windows react to the sound. A new read-only parameter, **Scene** (#62, appended last; the scene clock in `plugins/AuxioxModules/params/display_publisher.h`), is the frame every window's film strip shows: 0–7 loop at 6 frames a second while audio plays; 8–15 play once at 8 frames a second on a transient (a new hit restarts them only from frame 11 on, so a kick every half second gives one bark per kick, not a stutter); 16–19 loop at 2 frames a second once the input has been silent for 2 s (where a freshly loaded Athanor starts). It listens to the input as it arrives (the echoes' tails do not count), only while METERS is on; Anim stays at 0. The sound, the other parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 30 / 30, scene_clock_test 65 / 65. **Screens:** every window is a scene with a job (`AuxioxModules/ui/stories.py`), moved by Scene: MAIN, the Jack Russell (asleep in silence, ears up and a bark on a hit); ROUTES, the star-gazer and the Jack Russell under the tower (the lantern lifted on a hit); SLAP, the Jack Russell barking at a cliff and its echo coming back, and the tower throwing sparks; DELAY, a lantern whose light leaps from crag to crag and back, fainter each time (the repeats, ping-pong); PLATE, a meteor shower, an aurora that brightens, the moon behind drifting cloud. The Jack Russell is redrawn (it had read as a mouse): folded ears tipping forward, a tan head with a white blaze, a saddle spot, standing alert. The star-gazer is larger and rim-lit; the module emblems left the windows. The value glyphs are 8-bit (18 x 11 art px, 72 x 44). Images 38.8 MB decoded (36.3 before). All four suite plugins together: about 271 MB (258 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-29, files verified); on the device the dog sleeps while the music is stopped (the user, 2026-11-30).
- **1.2.0 (2026-11-30), the boxes pass (screens only):** the chrome turns 8-bit to match the art (`plugins/AuxioxModules/ui/retro.py`). Panels, windows and the strip are pixel windows with stepped corners, an ink outline and light from above; each panel title sits on a dark header plate with a rule in its module's colour. Switches are raised keys that press in when on, with a square lamp. Every meter lights in whole LED blocks, level meters hot near the top. The SLAP repeats are columns of LED blocks. Captions and switch words are in Silkscreen; titles, the page row and the wordmark badge in Press Start 2P (both SIL OFL). Live values, and the small numbers on scales, stay in Titillium to match what the MPC draws. The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 30 / 30, scene_clock_test 65 / 65. Images 38.8 MB decoded, unchanged; 0.57 MB on disk (0.85 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked page by page on the device the same day (fixed in 1.2.1).
- **1.2.1 (2026-11-30), the boxes pass checked on the device (screens only):** all pages captured on the MPC One; fixed: the header's OUT and the strip's DRY IN are in the pixel face like IN and PLATE beside them (both had fallen back to Titillium), and DRY IN sits a full space after PLATE. The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 30 / 30, scene_clock_test 65 / 65. Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked on the device with music playing: every fix shows as built.
- **1.3.0 (2026-11-30), knob windows (screens only):** a window follows a knob on its page, so the picture shows what the knob does; the scene clock (loop, hit, rest) runs on top. PLATE's first window follows DECAY (`Plate RT`, #38): a comet whose tail is the reverb's tail, a stub at 0.10 s and half the sky at 20 s; on a hit the meteor trails grow and linger with it. Shown at the PLATE level while PLATE is on. The knob is drawn in 5 levels (`AuxioxModules/ui/stories.py` KNOBS; the kit shows the level the knob is in). The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 30 / 30, scene_clock_test 65 / 65. Images 41.5 MB decoded (38.9 before); all four suite plugins 281.5 MB (271.9 before). Built and tested on the computer; installed on the MPC One (drive 1, 2026-11-30, files verified) and checked on the device with music playing (the knob window shows its level).
- **1.4.0 (2026-11-30), critique 14 (screens only):** more of every page answers the Q-Links (54 of 60 slots act, 48 before), and the bottom-right Q-Link is the output. ROUTES' free column holds PLATE (DECAY, PRE-DELAY, PLATE LEVEL), as on MAIN. SLAP, DELAY and PLATE end their LEVEL panel on OUTPUT, the same Q-Link as on MAIN and ROUTES, and it stays lit while the line is off. PLATE's TONE leads with DAMPING; CHORUS moves to row 3. A chosen segment is now filled with the plugin's colour under its word, the other choices' words muted, and it keeps that look, in grey, while its module is off (a chosen key had differed from its neighbours by a 2 px outline). The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 30 / 30, scene_clock_test 65 / 65; the validator's Q-Link spacing warning is gone. Images 39.5 MB decoded (41.5 before); all four suite plugins 271.3 MB (281.5 before). Built and tested on the computer. Installed on the MPC One (drive 1, 2026-11-30, files verified) and checked page by page on the device with music playing.
- **1.4.1 (2026-11-30), critique 15 (screens only):** a chosen segment's face is a lighter violet, about 2:1 above its neighbours (1.4.0's was a hue change only, 1.05:1), with its word drawn exactly over the muted one. The feeds' DIRECT and PLATE on ROUTES are both touch only (DIRECT had been on a knob, PLATE not). PLATE's comet keeps its tail while the music is stopped. The sound, the parameters, saved projects and the MPC Sample knobs are unchanged. host_sim 20 / 20, acceptance 30 / 30, scene_clock_test 65 / 65. Images 39.5 MB decoded; all four suite plugins 268.8 MB (271.3 before). Built and tested on the computer. Installed on the MPC One (drive 1, 2026-11-30, files verified). Checked on the device with music playing.
- **1.4.2 (2026-12-11):** program 4 is now **Tape Echoes** (it was named after another company's product). Its settings and sound are unchanged, and so are the parameters, saved projects and the MPC Sample knobs; a project that used the program keeps its values.

## Licence

MIT. The DSP is Auxiox's own (`plugins/AuxioxModules/dsp/echo.h`). The screen text is rendered from Titillium Web, Silkscreen and Press Start 2P (each under the SIL Open Font License 1.1, with its licence in `plugins/AuxioxModules/ui/fonts/`), and only the rendered images ship.

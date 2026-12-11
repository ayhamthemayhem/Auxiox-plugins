---
name: Auxiox MPC Plugins
description: The touch-screen design of Auxiox effect plugins on Akai MPC hardware (the suite: Azoth, Calcinator, Athanor, Adept; the retired Punchline and Patina; the shared module pages).
colors:
  auxiox-violet: "#a020f0"
  violet-tint: "#d8b4fe"
  violet-shade: "#6b21a8"
  violet-deep: "#581c87"
  reduction-violet: "#c4a0fa"
  violet-mist: "#f3e8ff"
  arc-violet: "#ae45f4"
  monitor-magenta: "#ff3d9a"
  hue-lime: "#9cd62e"
  hue-lime-light: "#cef678"
  hue-amber: "#f5a524"
  hue-amber-light: "#ffd480"
  hue-mint: "#34e0b8"
  hue-mint-light: "#a0f8de"
  hue-aqua: "#2aa6e0"
  hue-aqua-light: "#8cd6f8"
  hue-indigo: "#6858f5"
  hue-indigo-light: "#b4acff"
  hue-green: "#46c850"
  hue-green-light: "#a0f0a0"
  knob-off-arc: "#786e80"
  hue-ember: "#ff623a"
  hue-ember-light: "#ffb092"
  hue-cream: "#d6cab6"
  marble-violet-light: "#cd96ff"
  marble-deep-violet: "#2e105c"
  marble-violet: "#7022cc"
  marble-edge: "#281238"
  cream: "#f4ecdb"
  nameplate: "#f8f1e2"
  nameplate-floor: "#e2d6be"
  nameplate-engrave: "#c4b498"
  bakelite-cream: "#f0e6d0"
  cream-shade: "#ccc0a6"
  knurl-dark: "#141210"
  knurl-light: "#403a34"
  scale-ink: "#96928a"
  pointer-ink: "#221e1a"
  skirt-marker: "#f6f0e2"
  ink: "#120d18"
  page: "#16101c"
  page-floor: "#0e0a13"
  header-glaze: "#18111e"
  header-glaze-floor: "#0e0a13"
  panel: "#281f2f"
  panel-floor: "#1e1824"
  panel-edge: "#564862"
  panel-bottom: "#08060b"
  well: "#0d0a11"
  well-edge: "#382e42"
  window-smoke: "#1e1528"
  outline: "#50445c"
  neutral-edge: "#eee4ce"
  armed-edge: "#82768c"
  push-face: "#9680aa"
  push-edge: "#786a84"
  glyph-line: "#cec2d6"
  glyph-ghost: "#584c64"
  text-muted: "#c4b8cc"
  text-dim: "#a4989f"
  text-off: "#857c8c"
  azoth-lime: "#a6d93a"
  verdigris: "#3cc48e"
  azoth-mint: "#3fd9c4"
  calcinator-cinder: "#fa562c"
  calcinator-ember: "#ff5038"
  calcinator-flame: "#ff8a2c"
  calcinator-rust: "#c65428"
  calcinator-ash: "#a87860"
  athanor-violet: "#a020f0"
  athanor-periwinkle: "#7c9cff"
  athanor-lavender: "#b292fa"
  athanor-indigo: "#7c68f8"
  adept-cream: "#e8dec4"
  adept-gold: "#f0c840"
  adept-brass: "#dab03c"
  adept-pale: "#f6e284"
  adept-bronze: "#c4963a"
typography:
  wordmark:
    fontFamily: "Titillium Web"
    fontSize: "28px"
    fontWeight: 700
    letterSpacing: "0.06em"
  headline:
    fontFamily: "Titillium Web"
    fontSize: "22px"
    fontWeight: 600
    letterSpacing: "0.06em"
  title:
    fontFamily: "Titillium Web"
    fontSize: "18px"
    fontWeight: 600
    letterSpacing: "0.06em"
  value-large:
    fontFamily: "Titillium Web"
    fontSize: "30px"
    fontWeight: 400
    lineHeight: 1.525
  readout:
    fontFamily: "Titillium Web"
    fontSize: "27.5px"
    fontWeight: 600
    lineHeight: 1.525
  value-small:
    fontFamily: "Titillium Web"
    fontSize: "22px"
    fontWeight: 400
    lineHeight: 1.525
  button:
    fontFamily: "Titillium Web"
    fontSize: "16px"
    fontWeight: 600
    letterSpacing: "0.06em"
  label:
    fontFamily: "Titillium Web"
    fontSize: "15px"
    fontWeight: 600
    letterSpacing: "0.06em"
  micro:
    fontFamily: "Titillium Web"
    fontSize: "12px"
    fontWeight: 400
rounded:
  none: "0px"
  control: "3px"
  window: "4px"
  plate: "5px"
  well: "6px"
  knob: "50%"
spacing:
  label-inset: "5px"
  gutter: "16px"
  title-height: "44px"
  q-badge-clearance: "52px"
  header: "60px"
  live-strip: "88px"
  suite-row-large: "138px"
  suite-row: "137px"
components:
  panel:
    backgroundColor: "{colors.panel}"
    rounded: "{rounded.none}"
    width: "300px"
    height: "456px"
    padding: "6px 16px"
  live-strip:
    backgroundColor: "{colors.well}"
    rounded: "{rounded.well}"
    width: "1248px"
    height: "88px"
  nameplate:
    backgroundColor: "{colors.nameplate}"
    textColor: "{colors.ink}"
    typography: "{typography.wordmark}"
    rounded: "{rounded.plate}"
    height: "40px"
  art-window:
    backgroundColor: "{colors.window-smoke}"
    rounded: "{rounded.well}"
    width: "268px"
  knob-large:
    backgroundColor: "{colors.bakelite-cream}"
    rounded: "{rounded.knob}"
    size: "112px"
  knob-small:
    backgroundColor: "{colors.bakelite-cream}"
    rounded: "{rounded.knob}"
    size: "60px"
  glyph:
    textColor: "{colors.glyph-line}"
    width: "70px"
    height: "36px"
  toggle:
    backgroundColor: "{colors.panel}"
    textColor: "{colors.cream}"
    typography: "{typography.button}"
    rounded: "{rounded.control}"
    width: "268px"
    height: "46px"
  toggle-on:
    backgroundColor: "{colors.auxiox-violet}"
    textColor: "{colors.cream}"
    typography: "{typography.button}"
    rounded: "{rounded.control}"
    height: "46px"
  toggle-monitor:
    backgroundColor: "{colors.monitor-magenta}"
    textColor: "{colors.cream}"
    typography: "{typography.button}"
    rounded: "{rounded.control}"
    height: "46px"
  toggle-armed:
    backgroundColor: "{colors.panel}"
    textColor: "{colors.text-dim}"
    typography: "{typography.button}"
    rounded: "{rounded.control}"
    height: "46px"
  segment:
    backgroundColor: "{colors.panel}"
    textColor: "{colors.cream}"
    typography: "{typography.button}"
    rounded: "{rounded.control}"
    height: "46px"
  segment-selected:
    backgroundColor: "{colors.neutral-edge}"
    textColor: "{colors.cream}"
    typography: "{typography.button}"
    rounded: "{rounded.control}"
    height: "46px"
  push-key:
    backgroundColor: "{colors.push-face}"
    textColor: "{colors.cream}"
    typography: "{typography.button}"
    rounded: "{rounded.control}"
    width: "268px"
    height: "46px"
  power-switch:
    backgroundColor: "{colors.panel}"
    textColor: "{colors.cream}"
    rounded: "{rounded.control}"
    width: "180px"
    height: "44px"
  power-switch-on:
    backgroundColor: "{colors.auxiox-violet}"
    textColor: "{colors.cream}"
    rounded: "{rounded.control}"
    width: "180px"
    height: "44px"
  monitor-tag:
    backgroundColor: "{colors.monitor-magenta}"
    textColor: "{colors.page}"
    typography: "{typography.label}"
    rounded: "{rounded.control}"
    width: "172px"
    height: "30px"
  chain-block:
    backgroundColor: "{colors.panel}"
    textColor: "{colors.text-dim}"
    typography: "{typography.button}"
    rounded: "{rounded.control}"
    height: "46px"
  chain-block-on:
    backgroundColor: "{colors.auxiox-violet}"
    textColor: "{colors.cream}"
    typography: "{typography.button}"
    rounded: "{rounded.control}"
    height: "46px"
---

# Design System: Auxiox MPC Plugins

<!-- impeccable:design-map -->
Name: Auxiox MPC Plugins
Colors: primary: auxiox-violet #a020f0; secondary: monitor-magenta #ff3d9a; tertiary: hue-lime #9cd62e; neutral: cream #f4ecdb; primary: violet-tint #d8b4fe; primary: violet-shade #6b21a8 (+71 more in the sidecar)
Fonts: Titillium Web (wordmark, headline, title, value-large, readout, value-small, button, label, micro); the suite's baked words since 1.2.0: Silkscreen (captions, switch words) and Press Start 2P (titles, page row, wordmark badge)
Spacing: label-inset 5px, gutter 16px, title-height 44px, q-badge-clearance 52px, header 60px, live-strip 88px, suite-row-large 138px, suite-row 137px
Radius: none 0px, control 3px, window 4px, plate 5px, well 6px, knob 50%
North Star: the suite: "A window onto the plugin's world" (pixel look, 2026-11-28; every window a story since the 8-bit pass, 2026-11-29). The marble look ("The Smoked Console in Poured Paint") belonged to the retired Punchline and Patina, deleted 2026-11-29
Rules:
- The Accent Rule (suite). In Azoth, Calcinator, Athanor and Adept the plugin's accent (verdigris, ember-red cinder, violet, gold) means on or measured, in place of violet. Violet-band colours are turned to the family's hue when saved. Calcinator's accent is a red cinder (hue 12), clear of the MPC's own orange Q-Link frame (hue 30); Athanor's SLAP is periwinkle, apart from its violet accent and the monitor pink (critique 8). An armed switch (on, its module off) draws a cream outline as seen under the cover; only a toggle's hollow LED keeps a trace of the accent (critique 9). Light greys keep their brightness when the hue turns (Azoth's darker verdigris had dimmed every caption).
- The Suite Contract (critiques 8 and 9). MAIN's column 4 is the final level, OUTPUT on the bottom-right Q-Link, in all four; in Azoth, Calcinator and Athanor it is MIX · LEVEL as MIX, INPUT, OUTPUT, so INPUT is always column 4 row 2 (Adept, the mastering chain, has INPUT first in FILTER · INPUT and LIMIT · OUTPUT last); a key with a level panel keeps it in column 4 on all its pages, while band pages (CONS EQ, EQ HIGH, ENHANCE) run in frequency order; a page's header switch is always its key's module (a section's IN sits in a panel, or in the strip on DIST EQ); the bottom-right Q-Link is a level or a control, never an on/off toggle (critique 10: VINYL LEVEL and TAPE LEVEL end on OUTPUT and PLAYBACK, their links touch only); "MIX · LEVEL" names only global panels, and stays lit while a module is off; Knob FX knob 3 is Mix (Adept: Output).
- The Bottom-Right-Is-The-Output Rule (critique 14, 1.4.0). On every page the bottom-right Q-Link is what leaves: the module's output trim (COMP OUTPUT, ENH OUTPUT, HARM OUTPUT, DIST, CONS and VINYL OUTPUT, TAPE's PLAYBACK) or the plugin's OUTPUT where the module has none (Athanor's line pages end their LEVEL panel on it, Azoth's OUTS carries its plugin's MIX · LEVEL in column 4). Only the band pages (Adept EQ LOW, EQ HIGH and ENHANCE, Calcinator CONS EQ) end on a band. Every Calcinator key's level panel reads <MODULE> AMOUNT / INPUT / OUTPUT (critique 15: DIST, CONS, TAPE and VINYL AMOUNT; plain AMOUNT is MAIN's global one); TAPE's and VINYL's LINK live in the strip's last cell, as DIST EQ's EQ IN.
- The Q-Link Floor Rule (critique 14, 1.4.0). At least 9 of a page's 12 Q-Links act. A column a page cannot fill takes the panel that holds that column on its key's first page, or MAIN's (SHAPE on DETECTOR, MID · HIGH on EXCITER, STEREO · HQ on DYN, STEREO on SPLITS, PLATE on ROUTES, COMP on LIMIT, MID on EQ HIGH, WOW on PLATTER), so a knob does one job in that column across the key (critique 15: EQ HIGH had taken MAIN's LIMIT · OUTPUT, so its column-4 knob drove the limiter); the art keeps the free rows, MAIN's strip window and the graph's corners. Below the floor only where the module has fewer controls (Azoth OUTS: 5, beside its response graph over columns 2 and 3), the turntable holds a column (PLATTER: 7) or a row is touch only (ENHANCE's SOLO | BYPASS: 8). A pair of keys side by side is touch only on both sides (critique 15: MID IN, DIRECT and PRE EQ IN had been on a knob, their partners not): 312 of 372.
- The Chosen-Segment Rule (critique 14, 1.4.0; toned in critique 15, 1.4.1; was The Selection-Is-Not-Violet Rule). A chosen segment's face is the accent's light shade toned to luminance 0.14 in the family's hue and nearly opaque (about 2:1 above its unchosen neighbours whatever the hue; its cream word about 5.7:1), under its cream word, inside its cream Neutral Edge; the chosen word is placed exactly over its muted twin (half-up rounding: 1.4.0 had drawn it 1 px off in 12 keys); the unchosen words are muted (caption cream). While its row is off the fill turns grey and sits under the cover with the rest: the same cue, veiled (it had flipped: the chosen key lost its face and the unchosen kept their bevel). A lit switch stays brighter and carries a lamp; a push key is rounder with a deeper lip, so RANDOMIZE | BACK never reads as a segment.
- The Dark Glass Rule (suite). Panels are frosted dark glass over the plugin's pixel world, with their brighter masses at a luminance of 0.025 or less, so values keep their contrast.
- The Story Window Rule (suite, the 8-bit pass 2026-11-29, replacing the Living Window Rule and the Window Plan). Every window is a scene with a job (AuxioxModules/ui/stories.py, its PLAN): MAIN's strip window is the plugin's dog; a free column was the stage (the character, its dog, its landmark: retired in 1.4.0, when the free columns became controls; Azoth's alchemist lives on in EXCITER's tall window); a panel's window is one subject at work (a frog that leaps, a bark and its echo, a lantern's light leaping crag to crag). Scenes only: no emblem roundels in windows. One subject a page; a plugin's second stage faces the other way. Windows move with the plugin's Scene clock (auxiox::SceneClock, 20 frames): 0-7 LOOP while sound plays, 8-15 HIT on a transient, 16-19 REST after 2 s of silence (the dog sleeps); still while METERS or the module is off. Smoke keeps a window's brighter 5 % at FREE_P95 so values stay brightest. Image memory is the budget: what changes only between states is one image a state (RangedEnabling on Scene), what changes within a state is a 20-frame strip; no twinkling sky, no full-window sweep.
- The Pixel Glyph Rule (suite, 2026-11-29). Value glyphs are 8-bit (pixel_glyphs.py, 18 x 11 art px = 72 x 44, 17 frames): MIX a flask filling with the plugin's tincture; levels an LED staircase lit to the value; filters the band that passes, lightly dotted under a cream curve; THRESHOLD lights only the bars over its line; CEILING holds the peaks down; Off draws the shape dim and unfilled. Fills are dithered, a step under the drawing.
- The 8-bit Chrome Rule (suite, the boxes pass 1.2.0, 2026-11-30; retro.py). The chrome sits on a 2 px grid: pixel windows with stepped corners, an ink outline and light from above; a dark header plate under each panel title with a rule in the module colour; raised keys that press in, with square lamps; every meter in whole LED blocks with lit lenses and faint unlit blocks, hot at the top; baked words in Silkscreen and Press Start 2P, drawn hard-edged at whole multiples of their em. Live values, baked numbers under 16 px and mixed-case units (12 dB, 50 Hz) stay Titillium; a row of keys is in one face. A page row that does not fit in pixel type stays Titillium for the whole plugin.
- The Knob Window Rule (suite, 1.3.0; critiques 14 and 15). One window per plugin follows a knob on its page, beside that knob (DECAY comet tail, DRIVE flames, AIR GAIN kite, AIR fireflies at 0, 3, 8, 15 and 25), in 5 levels; level 0 is the knob at its minimum and is baked; while the knob does nothing (SAT OFF, MPC3000) the window is a grey still; in silence (REST) it keeps its level, dim and still (1.4.1: the fireflies had fallen to two, the kite to the sand, the flames to embers). A bound subject never appears unbound on another page.
- The Signal Rule. Auxiox Violet marks only what is on, active or measured: switches that turn something on, lit chain blocks, value arcs, the value part of glyphs, meters and bars, plus two small brand marks (the AUXIOX maker name, the current page's underline).
- The Violet-Is-No-Module Rule. Violet is never a module's hue.
- The Cream-Is-What-You-Read Rule. Cream is the colour of everything the player reads or turns: values and switch text, knob caps, the nameplate and the emblems.
- The One-Family-Per-Plugin Rule. In the suite (Azoth, Calcinator, Athanor, Adept) each plugin owns one colour family and its modules are shades of it.
- The Three-Row Grid Rule. Suite pages hold 4 panels of 3 rows (12 controls), larger knobs and text; the fourth Q-Link row stays free. A panel repeated on a key's second page keeps its column, so its Q-Links stay put; a gap takes the key's first page's panel in that column (The Q-Link Floor Rule).
- (+21 more)
Elevation:
- The art: the marble, toned with Ink in the gutters, glazed under the header.
- (+9 more)
Don't:
- Don't put sentences, notes, description strips, "how it works" panels or page hints on a screen.
- Don't draw boxes around values or divider lines between rows.
- Don't use marketing names or third-party product names anywhere on screen.
- Don't use Roboto: it drew nothing on the MPC One.
- Don't use the MPC's generic slider beside the vintage knobs.
- Don't give a module the violet hue, or use a module hue to mean a state.
- Don't fill a panel, switch or window with cream; cream is for what you read and turn.
- Don't put art behind a value or let a window open on a flat dark pool.
- Don't light a plain selection in violet, or leave a switch looking lit while its module is off.
- Don't draw a colour fill over text, or let anything violet show through a switched-off cover.
- Don't map a push key or a LISTEN, MUTE or SOLO to a Q-Link.
- Don't leave a control violet while its governor (a mode, a level at Off) leaves it without effect.
- Don't use OUTPUT for a route, or leave a trim live while its route is off.
- Don't show a value without its unit, or draw a stand-in that looks like a switch.
- Don't add a moving highlight to a knob, or scale a button image: the MPC draws images at their native size.
Map: AuxioxModules/ui/skin_kit.py
Map: AuxioxModules/ui
Full: docs/ui/design-language.md (read a section when you need its detail)

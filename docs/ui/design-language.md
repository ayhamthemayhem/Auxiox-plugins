# Auxiox suite: UI design language

This page sets out the visual and verbal language of the touch screens of the four Auxiox suite plugins (Adept, Athanor, Azoth, Calcinator) as they stand at version 1.4.1 (2026-11-30). It is written so that a designer or an agent can build a new screen that belongs with the others, and so that a desktop port can reproduce the same look.

Every value here comes from the code in [`AuxioxModules/ui/`](../../AuxioxModules/ui/) or from the design documents. Where an older design document and the code disagree, this page follows the code; [section 16](#16-where-the-older-design-docs-differ-from-the-code) lists the differences.

Related pages:
- [skin-pipeline.md](skin-pipeline.md): how the screens are generated, and the hardware limits that shape them.
- [porting-the-ui.md](porting-the-ui.md): how to rebuild the same editor on a desktop.
- Each plugin's pages and columns: [Adept](../plugins/adept.md#screens), [Athanor](../plugins/athanor.md#screens), [Azoth](../plugins/azoth.md#screens), [Calcinator](../plugins/calcinator.md#screens).

Sources: [`PRODUCT.md`](../../PRODUCT.md), [`DESIGN.md`](../../DESIGN.md) (the rule map), and the kit: [`skin_kit.py`](../../AuxioxModules/ui/skin_kit.py), [`retro.py`](../../AuxioxModules/ui/retro.py), [`stories.py`](../../AuxioxModules/ui/stories.py), [`pixel_art.py`](../../AuxioxModules/ui/pixel_art.py), [`pixel_glyphs.py`](../../AuxioxModules/ui/pixel_glyphs.py), [`pages.py`](../../AuxioxModules/ui/pages.py), [`knob_styles.py`](../../AuxioxModules/ui/knob_styles.py), [`art.py`](../../AuxioxModules/ui/art.py), [`ornaments.py`](../../AuxioxModules/ui/ornaments.py).

---

## 1. Product intent

From [`PRODUCT.md`](../../PRODUCT.md):

- **Who:** standalone MPC beatmakers (sampling, drums, hip-hop, lo-fi) working on the MPC's touch screen and its 16 Q-Link knobs in the middle of a session; and sound designers and mixers who want precise, technical control and readable values.
- **What:** four effect plugins, each with one job in a signal chain:
  - **Azoth:** drum punch and character (transient shaper → harmonic enhancer → MPC2000 / MPC3000 output stage).
  - **Calcinator:** retro colour, the path a record took (distortion → console → tape → vinyl).
  - **Athanor:** room, delay and space (tape slap → tape delay → plate reverb), for a return track.
  - **Adept:** EQ and master (filter → EQ → bus compressor → enhancer and width → limiter).
- **Positioning:** built for the MPC itself, not a desktop plugin squeezed onto a small screen. Each panel is one Q-Link column. One shared module library (`AuxioxModules/`), so a fix or a new look reaches every plugin at its next build. Free.
- **North Star (suite):** "A window onto the plugin's world." Each plugin stands in its own 8-bit pixel landscape with a landmark, a character and a dog ([DESIGN.md](../../DESIGN.md)).
- **Voice:** technical, clear and brief. Screens carry labels and values only. Explanations live in each plugin's README.

Product principles (quoted from [`PRODUCT.md`](../../PRODUCT.md)):
1. **Hardware first.** Design for the MPC screen and its Q-Links: one coherent set of controls per column, readable at arm's length.
2. **Labels and values, not explanations.** If a screen needs a sentence, the control or its name is wrong.
3. **Write once, share everywhere.** Modules, parameter bindings and pages live in the shared library.
4. **Never break a user's project.** Ids, order, Knob FX mapping and latency stay fixed. Changes are additive.
5. **Light on the MPC.** Audio and screen share a slow ARM device, so live displays earn their CPU cost.

## 2. Design principles

These are the ideas every rule below serves.

- **The world is behind glass; the values are in front.** Each page stands in the plugin's pixel world. Panels are frosted dark glass over it, and art never outshines a value (The Dark Glass Rule, The Quiet World Rule).
- **Colour means state.** The plugin's accent means "on or measured". Magenta means "what you hear is not the mix". Cream is what you read and turn. A module's own shade only says where you are (The Accent Rule, The Signal Rule, The Cream-Is-What-You-Read Rule).
- **Off looks off.** A module or section that is out dims everything it governs, once, the same way on every page (The Off-Looks-Off Rule, The Dim-Once Rule).
- **One panel, one Q-Link column, one job.** A knob does the same job in its column across a key's pages (The Three-Row Grid Rule, The Q-Link Floor Rule).
- **Everything on a pixel grid.** Worlds, knobs and glyphs sit on a 4 px grid; the chrome on a 2 px grid; baked words in pixel faces at whole multiples of their em (The 8-bit Chrome Rule).
- **Every window has a job.** A window is a small scene that reacts to the sound (The Story Window Rule).
- **Image memory is the budget.** The MPC holds every decoded image of every open plugin; motion is cut into the smallest pieces that move ([skin-pipeline.md, image memory](skin-pipeline.md#9-image-memory-budget)).

## 3. Pictures

The committed page backgrounds show the chrome, the world, the windows' stills and the baked words of each page (knobs, values, titles and states are separate images laid over them on the MPC):

| Plugin | Page background |
|---|---|
| Adept MAIN (chain strip with the dog window, four panels) | [`Adept/skins/bg_main.png`](../../Adept/skins/bg_main.png) |
| Athanor SLAP (the bark-and-cliff story window in column 3) | [`Athanor/skins/bg_slap.png`](../../Athanor/skins/bg_slap.png) |
| Azoth OUTS (response graph over columns 2 and 3, corner windows) | [`Azoth/skins/bg_outs.png`](../../Azoth/skins/bg_outs.png) |
| Calcinator CONSOLE (anvil and salamander windows) | [`Calcinator/skins/bg_console.png`](../../Calcinator/skins/bg_console.png) |
| Calcinator PLATTER (the pixel turntable in column 3) | [`Calcinator/skins/bg_platter.png`](../../Calcinator/skins/bg_platter.png) |

Single components, as shipped film strips: a large knob [`Adept/skins/knob_l_uni.png`](../../Adept/skins/knob_l_uni.png) (33 frames of 120 × 120 px), a glyph [`Athanor/skins/gl_level.png`](../../Athanor/skins/gl_level.png) (the level staircase, 17 frames of 72 × 44 px), the header tag [`Calcinator/skins/monitor_tag.png`](../../Calcinator/skins/monitor_tag.png).

Complete renders (background plus every control at demo values, with the MPC's header and function keys sketched in) come from `make_skin.py --preview DIR`; see [skin-pipeline.md, previews](skin-pipeline.md#8-previews). The design reviews' renders and device captures are not kept in the repository.

## 4. The screen and its grid

### 4.1 The MPC screen

- The MPC One's screen is 1280 × 800 px. The plugin area is **1280 × 628 px**. The MPC draws its own header above it and its function keys below it ([`PRODUCT.md`](../../PRODUCT.md); the previews place the plugin area at y 110 of the 1280 × 800 screen).
- The MPC One shows **six function keys** under the screen. Pressing a key again opens its next sub-page; the MPC shows one dot per sub-page under the key.
- When a Q-Link column is active, the MPC draws an orange rectangle round it with a "Q" badge over its top-left corner. Panel titles therefore start **52 px** in (The Q-Badge Rule). A panel draws no outline of its own.
- Images are drawn at their stored size, 1:1. Nothing is scaled ([skin-pipeline.md](skin-pipeline.md#10-hardware-constraints-learned-on-the-mpc-one)).

### 4.2 The page layout

All boxes are (x, y, w, h) in the 1280 × 628 plugin area (`skin_kit.py`).

| Element | Box | Notes |
|---|---|---|
| Header | 0, 0, 1280, 60 | Glazed over the world (top `(24, 17, 30)` at α 196 to bottom `(14, 10, 19)` at α 222). A 2 px rule in the page module's base colour at y 58 to 59; cream `#d6cab6` on MAIN. |
| Nameplate | 16, 10, *w*, 40 | *w* = wordmark width + 30 px: ADEPT 150, ATHANOR 198, AZOTH 150, CALCINATOR 190. |
| AUXIOX maker name | plate end + 12, 20, 90, 26 | Violet tint, turned to the family (section 6.4). |
| Page row | from 34 px after AUXIOX to x 594 | Starts at x 282 (Adept, Azoth), 322 (Calcinator), 330 (Athanor). |
| Monitor tag | 606, 15, 172, 30 | Its tap area is 606, 8, 172, 44. |
| IN / OUT meters | 816, 14 and 816, 36, each 154 × 10 | Captions right-aligned in 40 px just before them. |
| METERS switch | 984, 8, 90, 44 | |
| Power switch | 1084, 8, 180, 44 | Names its module (TAPE ON / TAPE OFF). |
| Live strip | 16, 68, 1248, 88 | A recessed well. Cells sit over the four panels, divided by dashed lines. |
| MAIN's dog window | 956, 72, 300, 80 | The strip's right end, over column 4. |
| Panels | x 16, 332, 648, 964; y 164; 300 × 456 | 16 px gutters where the world shows. |
| Panel title | x + 52, y + 6, 240 × 33 | On a 40 px header plate. |
| Response graph (Azoth OUTS) | panel x 332 to 948, y 68 to 620; plot 388, 118, 524 × 432 | Replaces the strip over columns 2 and 3. Its corners above columns 1 and 4 are windows (300 × 88). |

### 4.3 The Three-Row Grid

The suite uses `skin_kit.use_grid(3)`: four panels of three rows, 12 controls a page (The Three-Row Grid Rule). Rows start under the 44 px title band, at y 208.

| Row | Top (y) | Height | Q-Links | Holds |
|---|---|---|---|---|
| 1 | 208 | 138 | 13, 14, 15, 16 | A large knob (the panel's main control), or a small control centred in the slot |
| 2 | 346 | 137 | 9, 10, 11, 12 | A small knob, a switch or a segment row |
| 3 | 483 | 137 | 5, 6, 7, 8 | A small knob, a switch or a segment row |
| (none) | | | 1, 2, 3, 4 | The fourth Q-Link row is free on every page |

Inside a row (panel x = *x*, row top = *y*):

| Row kind | Parts |
|---|---|
| Large knob | Knob 120 px at (*x* + 12, *y* + 9). Caption at (*x* + 145, *y* + 30). Value label at (*x* + 140, *y* + 58), 160 × 52, label height 46. A long unit takes the compact value: (*x* + 140, *y* + 60), 160 × 48, label height 38. |
| Small knob | Knob 76 px at (*x* + 20, *y* + 30). Caption at (*x* + 111, *y* + 34). Value label at (*x* + 106, *y* + 60), 194 × 44, label height 34. Glyph 72 × 44 at (*x* + 212, *y* + 60), ending 16 px from the panel's right edge. |
| Switch or segment row | Caption at (*x* + 16, *y* + 24), 268 × 26. Keys 52 px tall at *y* + 58. A row without a caption centres its keys at *y* + 42. |
| Key widths | One key 268 px. A pair: 131 px at *x* + 16 and *x* + 153. Segments from *x* + 16: 2 choices 131 px (gap 6), 3 choices 86 px (gap 5), 4 choices 63 px (gap 5). |
| Empty slot | A window at (*x* + 16, slot top + 8), 268 wide, slot height − 16 tall. Consecutive empty slots merge into one window. |

Rules:
- Put row *r* of a panel in slot *r*, so the control a Q-Link edits sits on that knob's row.
- Give the 120 px knob only to a panel's main control, and only in the first slot (the kit refuses a large knob elsewhere). A panel of peers (bands, crossovers) or of secondary settings uses small knobs only (The Earned-Hero Rule).
- Keep one coherent set per panel. Never split a set across panels (The Column-of-Four Rule).
- Do not draw boxes round values or divider lines between rows.

## 5. Pages and keys

| Plugin | Keys in signal order (pages) | Pages |
|---|---|---|
| Adept | MAIN · EQ (LOW, HIGH) · COMP · ENHANCE (ENHANCE, AIR) · LIMIT | 7 |
| Athanor | MAIN (MAIN, ROUTES) · SLAP · DELAY · PLATE | 5 |
| Azoth | MAIN · SHAPER (SHAPER, DETECTOR) · HARMONICS (HARMONICS, EXCITER) · OUTS | 6 |
| Calcinator | MAIN · DISTORT (DIST, DYN, EQ, OSC, RANGE) · CONSOLE (CONSOLE, CONS EQ, SPLITS) · TAPE · VINYL (VINYL, PLAYBACK, PLATTER) | 13 |

The contents of each page are in the per-plugin docs ([Adept](../plugins/adept.md#screens), [Athanor](../plugins/athanor.md#screens), [Azoth](../plugins/azoth.md#screens), [Calcinator](../plugins/calcinator.md#screens)).

Rules:
- Order the keys by the signal chain, MAIN first. Use at most six keys (the kit warns above six).
- A key with several pages cycles through them on each press. The header's page row names all of that key's pages: the current one cream and underlined in the accent's light (its own width, 3 px), the others Text Dim. Where the pages do not start with the module's name, the module leads in Text Muted followed by "›" (Adept: `EQ ›  LOW  HIGH`).
- The current page name never dims, even while its module is off.
- MAIN shows the signal chain in the strip (one block per module, each block that module's power switch), the plugin's dog in the strip's right end, and four panels: each module's signature controls and the plugin's final level in column 4.
- Every module page has a live display in its strip. No strip shows text only (The Strip-Earns-Its-Place Rule).
- A panel repeated on another page of the same key keeps its column and rows, so its Q-Links stay put.
- **The Suite Contract:** MAIN's column 4 is the plugin's final level, with OUTPUT on the bottom-right Q-Link. In Azoth, Calcinator and Athanor it is MIX · LEVEL: MIX, INPUT, OUTPUT, so INPUT is always column 4, row 2. Adept, the mastering chain, puts INPUT first (FILTER · INPUT) and LIMIT · OUTPUT last. A key with a level panel keeps it in column 4 on all its pages; band pages run in frequency order instead. A page's header switch is always its key's module.

## 6. Colour

### 6.1 What colour means

| Colour | Means | Rule |
|---|---|---|
| The plugin's accent | On, active or measured: lit switches, lit chain blocks, knob rings, the value part of glyphs, meters and bars; plus the AUXIOX mark and the current page's underline | The Accent Rule, The Signal Rule |
| Monitor magenta `#ff3d9a` | What you hear is not the mix: LISTEN, SOLO, MUTE, STOP, fade-outs, the header tag, meters above 0 dB | The Magenta-Is-A-Warning Rule |
| Cream `#f4ecdb` | Everything you read or turn: values, switch words, knob pointers, the nameplate | The Cream-Is-What-You-Read Rule |
| The module's shade | Where you are: panel titles, the header plate's rule, the header rule | The One-Family-Per-Plugin Rule |
| Grey | Off, or without effect | The Off-Looks-Off Rule, The Lit-Means-Effect Rule |

Rules:
- Never use a module's shade to mean a state, and never use the accent as decoration on an idle control.
- Never fill a panel, a switch or a window with cream.
- A plain selection (a chosen segment, a lit BYPASS) is not "on": it uses the cream Neutral Edge and the Chosen-Segment face (section 11.2), never the lit accent fill.
- The MPC's focus frame round a touched control is neutral: Neutral Edge `#eee4ce` at α `a6` over a cream wash at α `0a`, inset 2 px, 1 px thick.

### 6.2 Base palette

The kit draws everything in the brand's violet palette, then turns the violet band to the plugin's family as it saves (section 6.4). "Turned" below means the colour lies in that band and changes per plugin; the value shown is the brand value (Athanor keeps it as is).

| Name (DESIGN.md token) | Hex | In code | Role | Turned |
|---|---|---|---|---|
| cream | `#f4ecdb` | `TEXT`, `CREAM` | Values, switch words, lit names, knob pointers, peak hold | no |
| text-muted | `#c4b8cc` | `MUTED` | Captions, unchosen segment words, a leading module name in the page row, AMT 0 | yes |
| text-dim | `#a4989f` | `DIM`, `VALUE_OFF` | Scale numbers, other page names, the values of a module that is off, stand-in words | no |
| text-off | `#857c8c` | `OFF_TEXT` | Titles and captions of a module that is off, stand-in captions | yes |
| (switch text under a cover) | `#a29a96` | `OFF_SWITCH_TEXT` | A switch's word while its module is off; the armed outline | no |
| ink | `#120d18` | `INK`, `BG` | Page base under the art, the wordmark | yes |
| page / page-floor | `#16101c` / `#0e0a13` | `PAGE_RGB` | Page colour; the monitor tag's text | yes |
| panel / panel-floor | `#281f2f` / `#1e1824` | `PANEL_RGB` | The off cover's gradient | yes |
| well | `#0d0a11` | `WELL_RGB`, `retro.LED_BED` | The live strip, LED meter beds | yes |
| frame outline | `#08060b` | `retro.OUTLINE` | The 2 px ink outline of every 8-bit frame | yes |
| bevel light | `#fff4e6` | `retro.LIGHT` | Frame and key bevels (at low alpha) | no |
| monitor-magenta | `#ff3d9a` | `OVER` | Monitor states, meters past 0 dB | no |
| (meter hot pink) | `#ff8cc4` | | IN / OUT meters just past 0 dB | no |
| auxiox-violet | `#a020f0` | `ACCENT` | The accent, drawn in violet | yes (to the family accent) |
| violet-tint | `#d8b4fe` | `ACCENT_LIGHT` | Lit outlines, AUXIOX, the current page's underline, DRY IN | yes |
| violet-shade / violet-deep | `#6b21a8` / `#581c87` | | Low ends of level bars and IN / OUT meters | yes |
| reduction-violet / violet-mist | `#c4a0fa` / `#f3e8ff` | | Gain-reduction bars (cutting reads lighter than level) | yes |
| neutral-edge | `#eee4ce` | `retro.NEUTRAL_EDGE` | A chosen segment's outline, the focus frame | no |
| armed-edge | `#82768c` | `retro.ARMED_EDGE` | Mixed into the accent for an armed lamp | yes |
| outline (unlit key edge) | `#50445c` | `retro.UNLIT_EDGE` | A raised key's outline | yes |
| push-face | `#9680aa` | | A push key's face (α 60) | yes |
| glyph line / glyph dim | `#cec2d6` / `#584c64` | | A glyph's drawing and its always-drawn range | yes |
| glyph grey twins | `#786e80` line, `#84788e` value, `#3c3446` ghost | `OFF_GLYPH` | Glyphs of a row that is off | yes |
| knob grey twin | ring `#706876`, unlit dots `#2e2a34`, cap `#28252c`, pointer `#968e96` | `pixel_art.OFF_*` | Knobs of a row that is off | yes |

### 6.3 The four families

Each plugin owns one colour family; its modules are shades of it (The One-Family-Per-Plugin Rule). In code: `skin_kit.FAMILIES` and `HUES`, switched on by `use_family(name)`.

| Plugin | Family | Accent: base / light | Deep band | Modules: base / light |
|---|---|---|---|---|
| Azoth | Verdigris | `VERDIGRIS` `#3cc48e` / `#a0e8c8` | `#0e2e26` | SHAPER `#a6d93a` / `#d6f296`; HARMONICS `#3cc48e` / `#a0e8c8`; OUTS `#3fd9c4` / `#a6f0e6` |
| Calcinator | Ember to ash | `CA_CINDER` `#fa562c` / `#ffaa88` | `#3a140c` | DISTORT `#ff5038` / `#ffaa96`; CONSOLE `#ff8a2c` / `#ffc48c`; TAPE `#c65428` / `#eca27a`; VINYL `#a87860` / `#dec2b2` |
| Athanor | Dusk furnace (the suite's violet plugin) | `AT_VIOLET` `#a020f0` / `#cd96ff` | `#180a2c` | SLAP `#7c9cff` / `#beceff` (periwinkle); DELAY `#b292fa` / `#dac8fe` (lavender); PLATE `#7c68f8` / `#bab0fe` (indigo); ROOM `#bc6cc4` / `#e2b4e8` (defined, no module yet) |
| Adept | Gold on charcoal | `AD_GOLD` `#f0c840` / `#fae496` | `#1e1c1a` | FILTER `#e8dec4` / `#f8f2e2`; EQ `#f0c840` / `#fae496`; COMP `#dab03c` / `#f0d68c`; ENHANCE `#f6e284` / `#fcf2c4`; LIMIT `#c4963a` / `#eace8c` |

- A page or panel that is no module's (MAIN's header, MIX · LEVEL and similar) takes cream: base `#d6cab6`, light `#f4ecdb`.
- The deep band tints the glass, the knob caps (cap = deep mixed 7 % toward white; unlit ring dots = deep mixed 24 % toward the accent) and the windows' smoke (deep mixed 35 % toward `(12, 11, 12)`).
- Calcinator's accent is a red cinder (hue 12) so it stays clear of the MPC's own orange Q-Link frame (hue 30). Athanor's SLAP is periwinkle, apart from its violet accent and the monitor pink (DESIGN.md).
- Never give a module the accent violet; never let a family come near magenta.

### 6.4 How re-hueing works

The kit draws with the brand palette and turns colours as it saves (`skin_kit.use_pixel_look`, `rehue_rgb`, `rehue_image`):

1. `REHUE = (hue shift, saturation scale, value scale)` maps the brand violet `#a020f0` exactly onto the family's accent base. For Athanor, whose accent lies in the band, `REHUE` is `None` and nothing turns.
2. Only colours in the violet band turn. `VIOLET_BAND = (0.66, 0.70, 0.86, 0.90)` on a 0..1 hue scale (238° to 324°): full weight from 0.70 to 0.86, ramping in from 0.66 and out to 0.90. Cream, the module shades and the monitor magenta lie outside it and stay exactly as drawn.
3. When the family accent is darker than the violet (value scale under 1, Azoth), light greys keep their brightness (`grey_keep`: full keep from value 0.45 and saturation 0.30 down), so captions do not dim.
4. The turn is applied to every saved PNG (`save_pil` → `rehue_image`, through Pillow's 8-bit HSV), to every `ffRRGGBB` colour in `TUI.json` (`rehue_hex`, in floating point), and to the previews.

`REHUE` per plugin: Adept (−0.6404, 0.8462, 1.0), Azoth (−0.3354, 0.8006, 0.8167), Calcinator (−0.7353, 0.9508, 1.0417), Athanor `None`.

Results in the shipped skins:

| | Adept | Athanor | Azoth | Calcinator |
|---|---|---|---|---|
| Page base (`TUI.json` background colour) | `#18140f` | `#120d18` | `#0c1410` | `#190f0e` |
| Lit outline (`wide_on.png`) | `#fee7bf` | `#d8b4fe` | `#c3fede` | `#ffbeb9` |
| Lit fill, top band (`wide_fill.png`) | `#f0c940` α 116 | `#a020f0` α 116 | `#3cc48c` α 116 | `#fa582c` α 116 |
| Raised key outline (`wide_off.png`) | `#5c5548` | `#50445c` | `#415249` | `#604b48` |
| Chosen segment face (`seg3_sel_fill.png`) | `#726754` | `#75608a` | `#536f60` | `#83605d` |
| Text Muted (float turn) | `#ccc8bb` | `#c4b8cc` | `#bcccc5` | `#d5c4c1` |
| Text Off (float turn) | `#8c887e` | `#857c8c` | `#7f8c86` | `#928482` |

Image values can differ from the float turn by 1 or 2 units per channel (Pillow's 8-bit HSV). The scenery (`pixel_art.WORLDS`) is drawn outside the violet band for the three non-violet families, so the turn does not touch it.

### 6.5 Light and contrast limits

| Limit | Value | Where |
|---|---|---|
| Glass panels: brighter 5 % of pixels | relative luminance ≤ 0.025 | `GLASS_P95`; the world under a panel is blurred 7 px (`GLASS_BLUR`) and smoked at α ≥ 170 (`GLASS_MIN`) with the family's muted deep tone, plus a white sheen α 9 → 0 over the top 120 px |
| Windows: brighter 5 % | ≤ 0.30 | `FREE_P95`; the smoke is found on a window's still and kept for every frame |
| Sun and moon | luminance ≤ 0.42 | `pixel_art.ORB_MAX` |
| Any world highlight | luma folded from 190 into 190..218 | `pixel_art.cap_light` |
| Chosen segment face | luminance 0.14 (0.10 grey while its row is off) | `SEL_L`, `SEL_L_OFF` |
| Resulting contrast on the glass | cream above 11:1, Text Dim above 4.5:1, an off module's captions about 3.5:1 | comment on `GLASS_P95` |

Rules: Text Dim (`#a4989f`) is the darkest text allowed for anything live; Text Off is only for controls that are off. Put no art behind a value.

## 7. Type

### 7.1 Three faces

All three are SIL Open Font License faces, bundled in [`AuxioxModules/ui/fonts/`](../../AuxioxModules/ui/fonts/) with their licences (`OFL.txt`, `Silkscreen-OFL.txt`, `PressStart2P-OFL.txt`).

| Face | Size | Drawn by | Used for |
|---|---|---|---|
| Titillium Web Regular / SemiBold / Bold | any | The MPC (live labels) and the kit (baked) | Live values and read-outs (the MPC draws them, in its own fonts only); baked numbers and scales under 16 px em that start with a digit or a sign (`-60`, `0 dB`, `+12`); mixed-case text (units: `12 dB`, `50 Hz`, `3 kHz`); any text or key row that does not fit its pixel face; the chain's "›" |
| Silkscreen Regular | 16 px | Kit | Captions, switch and segment words, strip captions, IN / OUT, AUXIOX, chain block names, AMT 0, stand-in words, page rows that need em 16 to 17 |
| Silkscreen Bold | 16 px | Kit | Dark text on a colour: the monitor tag |
| Press Start 2P | 16 px | Kit | Panel titles, page rows at em 18 to 22, CALCINATOR's wordmark |
| Press Start 2P | 24 px | Kit | The wordmark badge (ADEPT, ATHANOR, AZOTH) |

Live values can only use Titillium Web, Roboto or Nexa on the MPC, and Roboto drew nothing on the MPC One. Use Titillium Web for every live value.

### 7.2 Which face a baked word gets

`retro.role_for` and `retro.pick` decide, from the text and the em size the kit asks for:

1. No letters (a number, a scale) → Titillium.
2. Any lower case (`12 dB`) → Titillium (Silkscreen has no lower case).
3. Em under 16 and starts with a digit or a sign → Titillium.
4. Em 26 or more → `mark` (Press Start 2P 24). Em 18 to 25 → `title` (Press Start 2P 16). Bold → `word` (Silkscreen Bold 16). Otherwise → `caption` (Silkscreen 16).
5. If the face lacks a character or the text does not fit its box, fall back: mark → title → word → caption → Titillium.

Rules:
- The pixel faces never scale and are never shrunk. A word too wide for its face goes Titillium (shrunk to fit like any Titillium text), never a smaller pixel size (`skin_kit.fit_face`).
- A row of keys is in one face: pixel when every choice fits its pixel face, else all Titillium at one size, kept 5 px clear of the bevel (`pixel_fits`).
- The page row is pixel while every page row of the plugin fits at em 16 with 12 px gaps; otherwise every page row and AUXIOX of that plugin stay Titillium (`page_style`). In 1.4.1 all four plugins are pixel. A row too long first shrinks its em from 22 toward 16, then its gaps from 22 toward 12, never its type below that (Calcinator's five DISTORT pages use em 16 and 16 px gaps, so Silkscreen).
- A wordmark whose plate would exceed 200 px (`MARK_MAX`) takes em 18, which is the 16 px title face (CALCINATOR).
- Titillium uppercase text gets 0.06 em letter spacing (`tracking`).

### 7.3 Pixel rendering and half-up rounding

- Pixel faces are drawn hard-edged (Pillow `fontmode "1"`, no smoothing) at whole multiples of their 8 px em, so a font pixel is 2 screen px (16 px faces) or 3 px (24 px), on whole pixels.
- Text is centred on its capitals' height.
- Positions round **half up** (`math.floor(x + 0.5)`) in both `retro.draw` and `skin_kit.draw_text`. Python's `round()` rounds halves to even; that had put 12 chosen-segment words 1 px off their muted twins (critique 15). Any port must round the same way.
- In titles and the wordmark, " · " is a drawn square dot of 2 font px (4 px in a title, 6 px in the badge) in a gap of 24 px (title) or 36 px (badge). A title one cell too long takes the tighter 16 px gap (`retro.SEP_TIGHT`) and may run to the plate's inner edge.

### 7.4 Sizes

Titillium sizes are given as the MPC's label height; the em is height ÷ 1.525 (`LINE_EM`). The MPC insets label text 5 px from each side (`LABEL_INSET`).

| Text | Face | Size |
|---|---|---|
| Large knob value | Titillium Regular, cream | label height 46 (about 30 px em); compact 38 |
| Small knob value | Titillium Regular, cream | label height 34 (about 22 px em) |
| Strip read-outs (GAIN REDUCTION, TAPE LEVEL, CUTOFF) | Titillium SemiBold | label height 42 (about 27.5 px em) |
| Strip cell values | Titillium SemiBold | label height 26 |
| Header power switch word | Titillium SemiBold | label height 24 |
| Scales, ticks | Titillium SemiBold | 13 px em (`SCALE_EM`) |
| Captions, switch words, strip captions | Silkscreen | 16 px (asked for at em 13 to 17: the face does not scale) |
| Panel titles | Press Start 2P | 16 px (asked for at em 18), in the module's light shade |
| Wordmark | Press Start 2P | 24 px, or 16 px above a 200 px plate; ink on the cream plate |

## 8. The 8-bit chrome

The boxes pass (1.2.0, `retro.py`, switched on with the pixel look) gives the chrome the grain of the art (The 8-bit Chrome Rule).

### 8.1 Grids

- **Art grid: 4 px** (`pixel_art.PX`). Worlds, windows, dogs, knobs and glyphs are drawn at art resolution and enlarged 4× with nearest-neighbour.
- **Chrome grid: 2 px** (`retro.G`). Frames, keys, lamps, meters and dividers.
- Every image is stored at the size it is shown.

### 8.2 Frames

| Frame | Construction (`retro.py`) |
|---|---|
| Panel | The glass through a stepped shape: corners cut 2 grid cells off the first row and 1 off the next (`CUTS = (2, 1)`, a 4 px step). A 2 px ink outline `#08060b`. Bevel: light `#fff4e6` at α 44 along the top and α 22 along the left; black at α 130 along the bottom and α 90 along the right. A soft drop shadow under it (black α 190, 4 px down, blur 6). |
| Well (the strip, bar beds) | Fill, then black α 150 along the top and α 90 along the left, light α 22 along the bottom, the ink outline, and a light lip α 30 one grid cell below the hole. |
| Story window | The picture through the stepped shape, black α 150 along the top (plus α 70 one row lower) and α 80 along the left, the ink outline, a light lip α 34 below. |
| Nameplate | Flat cream enamel `#f6eedc` with a darker lip `#d6c8ac` 4 px deep along the bottom, a light top row `#fffcf4`, an engraved inner line `#c8b89c` 4 px in, the ink outline, and its shadow 4 px down (black α 150). |
| Dividers | Dashed vertical lines in the strip: 2 px dashes, 2 px apart, `(64, 54, 76)` turned. |

### 8.3 Header plates

Every panel title sits on a 40 px plate (`retro.PLATE_H`): the module's base colour mixed 84 % into ink at α 214, closed by a 2 px rule in the module's base colour (α 230) and 2 px of shade (black α 120). The plate replaces the old title underline. The response graph's panel has one too.

### 8.4 Keys and lamps

| State | Look (`retro.button`) |
|---|---|
| Off | A raised key: almost clear warm face (`(255, 236, 214)` α 14), light α 52 top and α 26 left, a 4 px dark lip (black α 140) along the bottom, edge `#50445c` (turned), lamp off. |
| On | Pressed in: shade along the top and left, the edge colour along the bottom. Outline in the accent's light. The accent fill is its own image under the word (four flat bands, α 116, 102, 88, 74, top to bottom). Lamp lit. |
| Monitor | As On, in magenta; outline magenta mixed 55 % toward white. |
| Neutral (a plain selection, a lit BYPASS) | Cream outline `#eee4ce`; a faint cream fill `(255, 240, 214)` α 46, except a segment, whose face is the chosen fill (section 11.2). |
| Armed (on, its module off) | Not pressed. Outline in cream as seen under the cover (`#a29a96`), a faint fill, a hollow lamp in the accent dimmed (accent mixed 45 % toward `#82768c`). |

- **Lamp:** a 10 px square (`retro.LAMP`) with 2 px stepped corners, centred 18 px from the key's left edge. Off: a dark lens `#62566e` (turned) with a shaded bottom row and a faint glint. On: a white core with a 2 × 2 glint inside two stepped glow squares of the accent (14 px at α 150, 18 px at α 60): a glow drawn in pixels, not blurred. Armed: a hollow ring.
- **Push keys** (momentary: RANDOMIZE, BACK): rounder corners (`PUSH_CUTS = (3, 2, 1)`) and a lip twice as deep (`PUSH_LIP = 4`, 8 px): a key cap you press, not a choice. The face (`(150, 128, 170)` α 60, turned) and lip are drawn into the page under the word; the key image is only its edge (`(120, 106, 132)`). It lights and sinks only while held.
- **Header power switch:** 180 × 44, a lamp key whose accent fill is a 2-frame film strip under the live word.
- **Chain blocks (MAIN):** 56 px tall (`CHAIN_H`), 26 px apart with a dim "›" between. A 28 px module emblem at the left in place of a lamp, the module name in Silkscreen. On: lit accent key, cream name, cream emblem with its module colour. Off: raised key, grey emblem, Text Dim name.

### 8.5 LED-block meters

Every bar lights in whole blocks, never a sliver (`retro.level_bar_strip` and friends).

- Blocks 8 px wide on bars 200 px or wider, 4 px on narrower bars, 2 px apart, centred.
- A lit block is its colour with a light top row (mixed 38 % toward white) and a dark bottom row (32 % toward black): a lens.
- An unlit block keeps a trace of its colour: 14 % of it over `#221c2a` (turned), or over the neutral `#1e1a1c` for a warm colour such as the magenta, so the family turn never makes olive.
- Level meters ramp from the low colour to the high colour and run hot at the top (the high colour mixed 62 % toward `(255, 240, 236)`).
- Gain-reduction bars run from reduction violet to violet mist (turned), not hot.
- The tape VU's blocks past 0 VU light in magenta, with a 2 px tick at 0 VU on the bed.
- The header IN / OUT meters (the MPC's Meter widget) use 4 px blocks over −60..+6 dB: violet deep → accent (at 55 %) → accent light (just under 0 dB) → `#ff8cc4` → magenta (`#ff3d9a`) at +6 dB, with a 2 px tick at 0 dB.
- Bipolar meters (Azoth's punch meter, Calcinator's DYNAMICS) light outward from a cream centre line.
- Athanor's echo repeats are columns of 4 px blocks, each column's top block the brightest.

### 8.6 The header

From left to right: the nameplate, AUXIOX, the page row, the monitor tag, IN / OUT meters, METERS, the module's power switch (absent on MAIN, where the chain blocks switch modules). See [4.2](#42-the-page-layout) for the boxes and [11.6](#116-the-monitor-tag) for the tag.

## 9. Knobs and glyphs

### 9.1 Knob film strips

Pixel knobs (`pixel_art.knob_strip`, `knob_style="pixel"`):

| | Large | Small |
|---|---|---|
| Size on screen | 120 × 120 px | 76 × 76 px |
| Art pixels | 30 × 30 | 19 × 19 |
| LED dots in the ring | 15 | 11 |
| Strip | 33 frames, 120 × 3960 px | 33 frames, 76 × 2508 px |

- 33 frames, value steps of 1/32 (`KNOB_FRAMES`). An odd count gives a bipolar knob an exact centre frame.
- The ring is a row of 2 × 2 art-pixel dots over 270°, from 7:30 to 4:30. Lit dots are the accent; unlit dots are the deep tone mixed 24 % toward the accent.
- A dark cap (the deep tone mixed 7 % toward white), lit from the top left (mixed 16 % toward cream), shaded at the bottom right, with a 1 art-px outline `(12, 9, 14)`. A cream pointer.
- Light never moves: only the pointer and the ring change between frames (The Fixed-Light Rule).
- The value is text beside the knob, never inside it.
- A knob whose double-tap opens a list carries a list mark after its caption: three bars, 14 × 11 px, in Text Muted.

### 9.2 Ring laws

A knob's empty state must be the DSP's "no effect", and its centre the parameter's neutral (critiques 12 and 13).

| Law | Strip | Use for |
|---|---|---|
| Plain | `knob_*_uni` | Fills from the minimum. The default. |
| Bipolar | `knob_*_bi` | Lights from a zero dot at 12 o'clock (accent light mixed with cream). The dot next to zero lights as soon as the value leaves zero, then the half ring fills in proportion. The kit refuses a bipolar ring on a parameter whose default is not the centre of its range (`definition_for`, `BIPOLAR_OFF_CENTRE` for exceptions). |
| Reverse | `knob_*_rev` | Fills from the top end down: empty at an Off that is the maximum (Adept's HIGH CUT, CUTOFF at Open). |
| Position | `knob_*_pos` | One dot at the value, never empty: a control that acts at every setting (CEILING, Adept's THRESHOLD). |
| Grey twin | `knob_*_off` | The same law in grey (ring `#706876`, unlit dots `#2e2a34`, cap `#28252c`, pointer `#968e96`): shown, at the same position, while the row's module or section is off. |
| Stand-in | `ghost_l`, `ghost_s` | The middle frame, desaturated, at 32 % opacity: shown while the control does not apply in the current mode. |

### 9.3 Glyphs

Every small knob's row ends in a live glyph of what the control does (The Pixel Glyph Rule, `pixel_glyphs.py`):

- 18 × 11 art pixels, 72 × 44 px on screen, 17 frames (steps of 1/16), bound to the knob's own parameter.
- Colours: the drawing in glyph line (`#cec2d6`, turned), the part the value sets in the accent mixed 25 % toward its light, the range in glyph dim (`#584c64`, turned). Fills are a checker dither of the lit colour and its deep shade (mixed 45 % toward black), a step under the drawing.
- Kinds: `level` (an LED staircase lit to the value), `blend` (MIX: a flask filling with the plugin's tincture), `decay`, `rise`, `hp`, `lp`, `lp_rev`, `bell`, `q`, `peak`, `shelf_lo`, `shelf_up`, `bell_hz`, `shelf_hz`, `shelf_lo_hz`, `xover`, `sens`, `thresh` (lights only the bars over its line), `ceiling` (holds the peaks down), `drive`, `curve`, `rate`, `depth`, `width` (two speakers moving apart), `noise`, `steps`, `tilt`, `delay`.
- At Off (a filter open, a wobble at zero), a glyph draws its shape dim and unfilled: named, not acting.
- Which kind a parameter gets: an override by name (`skin_kit.GLYPHS`, then `GLYPHS_PIXEL` for EQ bands), then by caption (HIGH SHELF, LOW SHELF), then the first word of the parameter's name that matches `GLYPH_RULES`; otherwise `level`.
- A row that dims on its own gets grey twins (`gl_<kind>_off.png`, line `#786e80`, value `#84788e`, ghost `#3c3446`), one per way its chain can be off, drawn over the cover.
- On MAIN, a module's Amount row shows that module's 40 px emblem in place of a glyph (with a grey twin).

## 10. Q-Links

The MPC's 16 Q-Link knobs work as four columns of four. Panel *n* is Q-Link column *n*; row *r* is knob row *r*. The kit writes the map as **Q-Link number = 13 + column − 4 × row** (columns and rows from 0), so the top row is Q-Links 13 to 16 and Q-Links 1 to 4 (the fourth row) stay free on every page.

Rules:
- **The Q-Link Floor Rule:** at least 9 of a page's 12 Q-Links act. A column a page cannot fill takes the panel that holds that column on its key's first page, or MAIN's, so a knob does one job in its column across the key. Below the floor only where the module has fewer controls (Azoth OUTS: 5, beside its graph), the turntable holds a column (Calcinator PLATTER: 7), or a row is touch only (Adept ENHANCE: 8). In 1.4.1, 312 of 372 Q-Links act (31 pages).
- **The Bottom-Right-Is-The-Output Rule:** the bottom-right Q-Link (column 4, row 3) is what leaves the page: the module's output trim, or the plugin's OUTPUT where the module has none. Only band pages (Adept EQ LOW, EQ HIGH, ENHANCE; Calcinator CONS EQ) end on a band. It is never an on/off toggle.
- **Touch only:** a push key, a monitor toggle (LISTEN, SOLO, MUTE, STOP, a monitor segment) and both keys of a side-by-side pair get no Q-Link (The Push-Has-No-Q-Link Rule; critique 15). Mark any other row `{"qlink": False}` when a stray turn would do harm. The chain blocks and the monitor tag do not select a Q-Link when touched.
- **Mode first:** a mode switch comes before the controls it governs (The Mode-First Rule).
- Keep a parameter shown on two pages of a key on the same row on both.
- Do not put anything important in a panel's top-left 52 px: the MPC's Q badge covers it.

## 11. Switches, power and enable

### 11.1 Switch tones

| Tone | For | Lit look |
|---|---|---|
| `on` (default) | Something running: a module, a section IN, a link, 4× OVERSAMPLING | Accent fill under a cream word, accent-light outline, lamp lit |
| `monitor` | LISTEN, SOLO, MUTE, STOP | Magenta |
| `neutral` | A plain selection: a band's BYPASS | Cream outline, faint cream fill |

A switch says what it does in its own word (COMP IN, LISTEN, LINK TO DRIVE). Give it a caption above only when the word alone would be ambiguous; a switch without a caption sits in the middle of its row.

### 11.2 The Chosen-Segment Rule

- A chosen segment's face is the accent's light shade, turned to the family's hue, toned to luminance 0.14, and nearly opaque (the key's four bands with alpha × 3: 255, 255, 255, 222). It sits under its word, inside the cream Neutral Edge outline (`sel_fill`, `sel_face`, `SEL_L`, `SEL_ALPHA`).
- The chosen word is cream, in its own image placed exactly over its muted twin (half-up rounding). The other words are Text Muted.
- While a switch of the row's chain is off, the face turns grey (`(150, 140, 160)` toned to luminance 0.10) and sits under the module's cover with the words: the same cue, veiled.
- A choice that turns something on can light in the accent (`{"active": [...]}`), or in magenta with `"monitor": True` (Calcinator's LISTEN: MUSIC, NOISE, POPS).

### 11.3 The Fill-Under-Text Rule

A lit switch's colour fill is its own image under the switch's word, shown while the switch is on and its chain is lit. The key image above it is outline, light and lamp only. A fill drawn over the text had turned it lavender, so ON read dimmer than OFF.

### 11.4 Lit and dimmed: modules and sections that are off

While a module is off (its power switch, or a chain block on MAIN):

- **Cover:** a copy of the panel's own gradient at 40 % (`VEIL_ALPHA`) lies over the panel's text, glyphs and windows and under its controls, so captions fall to Text Off. The strip gets the well colour at 32 % (`STRIP_VEIL_ALPHA`); on Athanor each strip cell dims with its own line.
- **Twins:** knobs show their grey twin at the same position, values turn Text Dim, lit switches and chosen segments show armed, glyphs show grey twins.
- **Dim once:** anything that has its own grey twin, or is already inactive (a stand-in), sits over the cover, not under it, so nothing is dimmed twice and nothing coloured shows through a cover (The Dim-Once Rule).
- **Titles:** panel titles fall to Text Off. A MAIN panel naming several modules dims only when all of them are off.
- **Windows:** a window's motion stops and its still dims under the cover.
- **What stays lit:** the current page name; panels of global controls (MIX · LEVEL); the power switch, which says OFF by name (TAPE OFF).
- **MAIN:** a module's row (its Amount, its signature controls) dims on its own. A module that is on at Amount 0 shows AMT 0 under its chain block (Calcinator). An Athanor line that is on but feeds nothing shows its chain block armed.

Sections: an IN switch is a power switch for what it governs (The Section-Switch Rule). Its panels or rows fall back exactly as a module that is off; the switch itself stays readable over its own section's cover. A panel governed from another panel says so while the section is out: its title reads `<TITLE> · OUT`, or a whole replacement (POST EQ · OUT, PRE EQ · OUT).

Governors (The Lit-Means-Effect Rule): a row that a mode or a knob leaves without effect turns grey like a section that is out, and stays usable. A two-way switch governs by its on step; a 3-way mode or a knob counts as on above its first step (step 0 of 1001 for a knob, `GOV_STEPS`). `GOV_TOP` marks a governor whose Off is its top step (Adept's HIGH CUT, CUTOFF); `GOV_INV` marks a two-way governor whose second choice is the off one (Adept's band BYPASS).

### 11.5 Stand-ins

When a control does not apply in the current mode, its row keeps its shape (The Mode-First Rule):

- A knob row: the ghost knob (32 % opacity), the caption in Text Off, and a short word in Text Dim where the value would be.
- A switch or segment row: the caption in Text Off and the word alone in Text Dim (no dashed outline in the pixel look).
- The words follow one grammar: `<SWITCH> ON` / `<SWITCH> OFF` or `<MODE> ONLY`: SYNC ON, SYNC OFF, MPC2000 ONLY, NOTE ONLY, FREQ ONLY, LIMIT ONLY, MID / SIDE ONLY.
- A stand-in can only follow a switch or a choice (the MPC shows and hides by choice index), never a continuous knob.

### 11.6 The monitor tag

A 172 × 30 tag in the header names whatever changes the whole output, on every page: its first source in chain order, then "+1", "+2" for the others (VINYL LISTEN +2). Solid magenta in the 8-bit stepped shape, page-colour text in Silkscreen Bold (or Regular, or Titillium Bold: one face for every state). Empty when nothing is soloed or muted. Tapping it (a 44 px tall area) clears every listen, solo, mute and stop; it shows a white frame while held.

## 12. Worlds, windows, dogs and the Scene clock

### 12.1 The worlds

`pixel_art.WORLDS`: each plugin's world is drawn at art resolution (320 × 157 art px for the page) and enlarged 4×, behind every page and in every window.

| Plugin | Landscape | Sky light | Landmark | Character | Dog |
|---|---|---|---|---|---|
| Azoth | Verdigris marsh by night | Moon | Alembic tower | Alchemist with a flask | Husky |
| Calcinator | Ember wasteland, falling ash | Sun | Bottle kiln | Fire salamander | German Shepherd × dachshund |
| Athanor | Violet mountains at dusk | Moon | Furnace tower | Hooded star-gazer with a lantern | Jack Russell |
| Adept | Gold dunes at sunset | Sun | Temple | Robed sage with a staff and orb | Windhund (blue-grey sighthound, gold collar) |

The glass panels frost a calm version of the world (sky and land only: no landmark, figure or sun), so no shape ever sits behind a value.

### 12.2 Window kinds

| Kind | Where | Story |
|---|---|---|
| Spot | MAIN's strip window (956, 72, 300, 80) | The plugin's dog (`stories.s_spot`) |
| Story | A panel's empty slot, a graph corner, Calcinator's VINYL strip | One subject at work (`stories.PLAN`) |
| Stage | A free column | Retired in 1.4.0, when the free columns became controls (The Q-Link Floor Rule); Azoth's alchemist lives on in EXCITER's tall window |

Rules (The Story Window Rule):
- Every window is a scene with a job. Scenes only: no emblem roundels in windows (emblems stay on chain blocks and MAIN amount rows).
- One subject a page.
- A window shows its still (scene frame 0, baked into the page) while METERS or its module is off; nothing then redraws.
- Keep motion in one place inside the window, at least 8 px from its edge (`MOTION_INSET`): no twinkling sky, no full-window sweep.
- A bound subject (the kite, the salamander, the comet, the fireflies) appears only on its own page, beside its knob, never unbound elsewhere.

### 12.3 The Scene clock

Each plugin writes a read-only `Scene` parameter, 0 to 19 (`auxiox::SceneClock` in [`AuxioxModules/params/display_publisher.h`](../../AuxioxModules/params/display_publisher.h)), that picks the frame of every window's motion:

| Frames | State | Rate | When |
|---|---|---|---|
| 0–7 | LOOP | 6 fps (a 1.33 s loop) | Sound is playing |
| 8–15 | HIT | 8 fps, once, then back to LOOP where it left off | A transient (an onset restarts HIT only from frame 11 on) |
| 16–19 | REST | 2 fps (a 2 s loop) | The input has been below −60 dBFS for more than 2 s; the first block at or above −50 dBFS leaves it |

- An onset is a block input peak above −34 dBFS and more than twice (+6 dB) a slow follower of recent block peaks (rise 0.2 s, fall 0.4 s), at least 0.12 s after the previous onset. The detector reads the input before any processing.
- The clock runs only while METERS is on, writes only when the frame changes, and starts in REST (default 16, the dog asleep).
- The older `Anim` parameter (16 frames stepped at 8 Hz, 1.0.1) is kept in each plugin's parameter list at 0 and no longer stepped.

### 12.4 How windows move

`skin_kit.story_motion` draws each window at all 20 frames and splits what moves by how it moves, to save image memory:

- Pixels that change only between states (a pose: the dog lying down) become one still image per state (`mp_<hash>.png`), shown while Scene is in that state's range.
- Pixels that change within a state (a wag, a flicker, sparks) become small film strips of all 20 frames (`mo_<hash>.png`), bound to Scene and drawn over the poses. Moving parts closer than 4 px share a strip (`STORY_JOIN`); at most 16 strips per window (`STORY_MAX`).
- Both are shown only while METERS and the window's module (and section) are on.

### 12.5 Knob windows

One window per plugin also follows a knob on its page, beside that knob, so the picture says what the knob does (The Knob Window Rule; `stories.KNOBS`):

| Plugin, page | Knob (parameter) | Picture | Gate |
|---|---|---|---|
| Athanor PLATE | DECAY (`Plate RT`) | A comet whose tail is the reverb's tail | |
| Calcinator CONSOLE | DRIVE (`Cons Drive`) | The salamander's flames, embers to a blaze | MODEL IRON or VALVE (`Cons Sat` choices 0, 1) |
| Adept AIR | E GAIN (`Enh E Gain`) | A kite, on the sand at Off, higher with the gain | Its minimum (Off) is a level of its own |
| Azoth MAIN and OUTS | AIR (`Outs Air`) | Fireflies: 0, 3, 8, 15, 25 | MODEL MPC2000 (`Outs Model` choice 0) |

- Five levels (`KNOB_LEVELS`) over the knob's 101 steps (`KNOB_STEPS`). Level 0 (the knob at its minimum) is baked into the page; each higher level is an overlay of what differs (`ko_<hash>.png`) with its own motion.
- While the gate fails (the knob does nothing: SAT OFF, MPC3000), the window is level 0's still in grey (`kg_<hash>.png`, tone 0.85), without motion.
- In REST a knob window keeps its level, dim and still.
- A level's change stays inside the window's 8 px edge.

### 12.6 The dogs

`stories.DOGS`, `WORLD_DOG`: one breed-true dog per world, drawn facing left, outlined in the world's ink and rim-lit.

| Plugin | Breed | Marks |
|---|---|---|
| Athanor | Jack Russell | Standing alert, folded ears tipping forward, tan head, white blaze, saddle spot |
| Azoth | Husky | Sitting, erect ears, dark cap, ice-blue eye, white ruff, sickle tail |
| Calcinator | German Shepherd × dachshund | Long and low, tall ears, black saddle over tan |
| Adept | Windhund | Blue-grey, narrow head, rose ears, deep chest, tucked waist, gold collar |

Poses: LOOP wags (the tail shears about its root), blinks and flicks an ear; HIT lifts the head, perks the ears and barks (a ring in front of the muzzle); REST lies down with two drifting z's.

### 12.7 The windows in 1.4.1

| Plugin | Page | Windows (story) |
|---|---|---|
| Adept | MAIN | dog spot |
| | EQ | heat shimmer in three bands; the temple's fire bowl |
| | EQ HIGH | the sage's staff orb; an obelisk |
| | COMP | the temple's fire bowl |
| | AIR | the kite (E GAIN) |
| | LIMIT | an obelisk; the staff orb |
| Athanor | MAIN | dog spot |
| | SLAP | the Jack Russell barks at a cliff, one ring comes back |
| | PLATE | the comet (DECAY); aurora over the peaks |
| Azoth | MAIN | dog spot; fireflies (AIR) |
| | EXCITER | the alembic boiling (tall window, two rows) |
| | OUTS | the husky howls at the moon; fireflies (AIR, top-left corner); a flask over a burner (top-right corner) |
| Calcinator | MAIN | dog spot; the bottle kiln |
| | DYNAMICS | bellows; a brazier |
| | OSC | a grindstone |
| | CONSOLE | hot iron on an anvil; the salamander (DRIVE) |
| | SPLITS | a grindstone; a brazier |
| | VINYL | embers (strip); a gramophone; the dog by a campfire |
| | PLAYBACK | embers (strip); a windmill (tall window) |
| | PLATTER | embers (strip); the dog by a campfire; the pixel turntable in column 3 |

Pages not listed have no window: every slot holds a control.

## 13. Naming and copy

Rules:
- **No sentences on a screen.** No notes, description strips, "how it works" panels or page hints. Explanations go in the plugin's README (The No-Sentence Rule).
- **Caption and value.** Every control is a short, uppercase, technical caption and a cream value. Units live in the value (`3.0 ms`, `+6.0 dB`), never in the caption. A caption names what the knob changes (2ND HARMONIC, not AMOUNT, over a knob that raises a harmonic) (The Caption-and-Value Rule).
- **Technical names, never marketing words** ("Magic", "Densify", "Magnitude" were removed). No third-party product or company names, on screen or anywhere else (PRODUCT.md).
- **"Off" means silent, and only that.** A control whose neutral point is the modelled machine says so in words: MODEL (a record model's own wow and flutter), NOMINAL (a tape machine's own wow and flutter), with a bipolar ring empty at that point.
- **One name, one meaning** (The One-Name-One-Meaning Rule). Plain INPUT and OUTPUT name only the plugin's own level. A module's trims name their stage: DIST INPUT, CONS OUTPUT, VINYL OUTPUT, HARM INPUT, HARM OUTPUT, ENH INPUT, ENH OUTPUT. MUTE and SOLO name their line where the title does not. OUTPUT is never a route. A stand-in repeats its switch's name.
- **Switches say what they do:** a section's switch is `<SECTION> IN` (BASS IN, EXCITER IN, RUMBLE IN); a module's own switch is the header's `<MODULE> ON` / `<MODULE> OFF`.
- **Punctuation:** " · " joins two groups (MIX · LEVEL); "–" is a range of modules; "›" is only the header's "module › its pages" (The Navigation-Arrow Rule).
- **Titles** name what the panel's main control does (MIX · OUTPUT over a MIX knob), and name a borrowed control (HIGH LIMIT · STEREO). "MIX · LEVEL" names only global mix and level panels.
- **Abbreviate only where the full word does not fit,** and ask the user before renaming: the renames forced by the pixel faces were made with the user's OK (1.2.1: XOVER · ATTACK for CROSSOVER, POST EQ · OUT and PRE EQ · OUT; 1.4.0: AMT 0 for AMOUNT 0, EQ for DIST EQ in Calcinator's page row, CONICAL because SPHERICAL was a letter too wide, POPS because CRACKLE did not fit its 63 px key, FOLLOW: OFF / R / L, FREQ ONLY). The README and docs keep the full name (DIST EQ). Other short forms on screen: the stage prefixes DIST, CONS, HARM, ENH; the page names DIST and DYN; M / S INPUT; SPIN-DOWN TC.
- **Wordmarks** are the plugin names in capitals: AZOTH, CALCINATOR, ATHANOR, ADEPT. The maker name is AUXIOX.

## 14. Don'ts

From [`DESIGN.md`](../../DESIGN.md) and the code:
- Don't put sentences, notes, description strips, "how it works" panels or page hints on a screen.
- Don't draw boxes round values or divider lines between rows.
- Don't use marketing names or third-party product names anywhere on screen.
- Don't use Roboto (it drew nothing on the MPC One), the Plotter widget (it draws nothing), or the MPC's generic slider beside the pixel knobs.
- Don't give a module the accent violet, or use a module's shade to mean a state.
- Don't fill a panel, a switch or a window with cream.
- Don't put art behind a value, or let art outshine a value.
- Don't light a plain selection in the accent, or leave a switch looking lit while its module is off.
- Don't draw a colour fill over text, or let anything coloured show through a cover.
- Don't map a push key, or a LISTEN, MUTE, SOLO or STOP, to a Q-Link; don't put an on/off toggle on the bottom-right Q-Link.
- Don't leave a control lit while its governor leaves it without effect.
- Don't use OUTPUT for a route, or leave a trim live while its route is off.
- Don't show a value without its unit, or draw a stand-in that looks like a switch.
- Don't add a moving highlight to a knob, scale an image, or store an image smaller than it is shown.
- Don't shrink a pixel face, or mix faces within one row of keys.

## 15. Checklist for a new screen

1. Define the page in the plugin's `ui/make_skin.py` (format in [skin-pipeline.md](skin-pipeline.md#5-the-page-definition-format)): four panels of up to three rows, one coherent set each, row *r* on Q-Link row *r*.
2. Column 4 holds the level panel the key already uses; the bottom-right control is what leaves the page.
3. At least 9 of 12 Q-Links act; fill a missing column with the panel that holds it on the key's first page, or MAIN's.
4. Give the large knob only to a panel's main control. Choose each knob's ring law from what the DSP does at its ends.
5. Name every control with a short technical caption; mark modes before what they govern, with stand-ins.
6. Give every switch its chain: module power, section IN, governors; check the page with every module on and off (`--preview-power on|off`).
7. Plan each empty slot's window in `stories.PLAN` (one subject a page, scenes only).
8. Regenerate, read the warnings, look at the previews, state the change in image memory, validate, then check on the MPC after a power cycle ([skin-pipeline.md](skin-pipeline.md#3-regenerating-the-skins)).

## 16. Where the older design docs differ from the code

The maintainers' longer design notes (kept privately) predate parts of the code. Where they differ, the code is what ships:

- The longer design notes list Athanor's colours as the phase-1 night blues (athanor-aqua `#2cc6e6`, sky, cobalt, steel) and its deep band as `#0c1c3e`; the code uses violet (`AT_VIOLET`, periwinkle, lavender, indigo, plum) and `#180a2c`. [`DESIGN.md`](../../DESIGN.md) matches the code, but omits ROOM's plum.
- They describe the motion as `Anim` stepped through 16 frames at 8 Hz; since 1.1.0 the `Scene` clock (20 frames) moves the windows and `Anim` stays at 0.
- They say Calcinator keeps its page row and AUXIOX in Titillium; since 1.4.0 (DIST EQ shown as EQ) every page row of all four plugins is in pixel faces.
- They keep the marble look's components and Punchline and Patina's layout, keys and image budget (208 MB); [`DESIGN.md`](../../DESIGN.md)'s component tokens (knob-large 112 px, knob-small 60 px, 46 px switches, 70 × 36 glyphs) are also the four-row values. The suite uses 120 / 76 px knobs, 52 px keys and 72 × 44 glyphs.
- [`plugins/Athanor/ui/make_skin.py`](../../Athanor/ui/make_skin.py)'s docstring calls SLAP orchid; the code uses periwinkle (`AT_PERIWINKLE`, critique 8).

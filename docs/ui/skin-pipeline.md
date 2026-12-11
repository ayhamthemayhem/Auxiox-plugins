# The skin pipeline: how the screens are generated

The MPC draws a plugin's touch screens from a folder of data: `TUI.json` (the pages and their widgets), `Q-Links.json` (which parameter each Q-Link knob turns on each page) and the PNG images they name. In this suite nobody edits those files by hand. Each plugin's `ui/make_skin.py` describes its pages in Python, and the shared kit in [`AuxioxModules/ui/`](../../AuxioxModules/ui/) turns that description into the folder, drawing every image with Pillow.

This page explains the pipeline, the page definition format, the checks, the image memory budget and the hardware limits that shaped the kit. The visual rules the kit implements are in [design-language.md](design-language.md); rebuilding the same screens on a desktop is in [porting-the-ui.md](porting-the-ui.md). The MPC's skin format itself is documented in the SDK at `docs/ui-reference.md` ([on GitHub](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md)); where that document and the MPC One's behaviour differ, [section 10](#10-hardware-constraints-learned-on-the-mpc-one) records what the device did.

---

## 1. Overview

```mermaid
flowchart LR
    PJ["build/params.json<br/>(from a native build:<br/>names, indices, choices)"] --> MS
    MS["&lt;Name&gt;/ui/make_skin.py<br/>CHAIN, pages, TABS"] --> KIT
    subgraph KIT["AuxioxModules/ui/"]
        SK["skin_kit.py<br/>layout, states, JSON, rendering"]
        SK --- RE["retro.py<br/>8-bit chrome, pixel type"]
        SK --- ST["stories.py<br/>windows, dogs, knob windows"]
        SK --- PA["pixel_art.py<br/>worlds, knobs"]
        SK --- PG["pixel_glyphs.py<br/>value glyphs"]
        SK --- OR["ornaments.py, art.py,<br/>knob_styles.py, pages.py"]
        SK --- FO["fonts/ (OFL)"]
    end
    SDKT["SDK tools/gen_ui.py (JSON shapes)<br/>tools/make_ui_kit.py (PNG writer)"] --> SK
    KIT --> SKINS["&lt;Name&gt;/skins/<br/>TUI.json, Q-Links.json, *.png<br/>(committed)"]
    SKINS -->|"tools/build.py copies verbatim"| OUT["build/Auxiox - VST - &lt;Name&gt;/<br/>Plugin Skins/"]
    OUT --> VAL["tools/validate.py"]
```

- The skins are generated, then committed. A build does not need Python with Pillow: the SDK's `tools/build.py` copies `skins/` verbatim into the output folder's `Plugin Skins/` ("copying hand-written skins/ -> Plugin Skins/ (gen_ui.py not run)") and never regenerates them.
- The kit finds the SDK by path: `skin_kit.SDK` is three folders above `AuxioxModules/ui/`, and it imports the SDK's `tools/gen_ui.py` and `tools/make_ui_kit.py` from there. This repository must therefore sit at `<SDK>/plugins/` for the generator to run.
- Regeneration is deterministic. On 2026-11-30 all four plugins regenerated into a scratch folder byte for byte identical to the committed `skins/`, in 2 to 5 seconds each on a Mac (Python 3.13.7, Pillow 13.0.0).

## 2. The files

| File | Role |
|---|---|
| `<Name>/ui/make_skin.py` | The plugin's screens: its chain, its monitor-tag sources, its panels and pages (`TABS`), and a `__main__` block that configures and runs the kit. |
| [`skin_kit.py`](../../AuxioxModules/ui/skin_kit.py) | The engine. Grid and families (`use_grid`, `use_family`, `use_pixel_look`), parameter loading, the header, the live strips, panels and rows, states and twins, the window plan and motion, the JSON, every image, the previews, the README screen map, the command line. |
| [`retro.py`](../../AuxioxModules/ui/retro.py) | The 8-bit chrome: stepped frames, header plates, keys and lamps, LED-block meters, the pixel type (faces, fallback, separators, half-up placement). `art.py`'s drawing functions hand over to it (`art.RETRO`). |
| [`stories.py`](../../AuxioxModules/ui/stories.py) | Every window's scene at each of the 20 Scene frames (`PLAN`, `STAGES`), the dogs (`DOGS`, `WORLD_DOG`) and the knob windows (`KNOBS`, `KNOB_LEVELS`, `knob_levels`). |
| [`pixel_art.py`](../../AuxioxModules/ui/pixel_art.py) | Pixel knobs (`knob_strip`, 33 frames), the four worlds (`WORLDS`, `scene`, `vignette`), the highlight cap (`cap_light`). Everything is drawn on a 4 px art grid and enlarged with nearest-neighbour. |
| [`pixel_glyphs.py`](../../AuxioxModules/ui/pixel_glyphs.py) | The 8-bit value glyphs (18 × 11 art px, 72 × 44 on screen, 17 frames). |
| [`ornaments.py`](../../AuxioxModules/ui/ornaments.py) | Module emblems (chain blocks, MAIN amount rows); hands glyphs to `pixel_glyphs.py` in the suite. |
| [`art.py`](../../AuxioxModules/ui/art.py) | Buttons, meters, the transient-shape picture, ghosts, gradients and the retired marble; in the suite most calls hand over to `retro.py`. |
| [`knob_styles.py`](../../AuxioxModules/ui/knob_styles.py) | Knob strips by style (`classic`, `studio`, `metal`, `vintage`, `pixel`); the suite uses `pixel`. |
| [`pages.py`](../../AuxioxModules/ui/pages.py) | Shared module pages from the retired Punchline and Patina, and the screen-text rules in its docstring. Azoth borrows `pages.outs()` for its OUTS page; the other suite pages are written in each `make_skin.py`. |
| [`fonts/`](../../AuxioxModules/ui/fonts/) | Titillium Web (Regular, SemiBold, Bold), Silkscreen (Regular, Bold), Press Start 2P, with their SIL Open Font License texts. |
| SDK `tools/gen_ui.py`, `tools/make_ui_kit.py` | The JSON building blocks (entries, overlays, actions, the duplicate `"version"` keys the firmware expects) and the PNG writer used for the OUTS curves. |
| `<Name>/build/params.json` | Not committed (`build/` is ignored). Written by the SDK build's host-simulator dump; the kit's only source for parameter names, indices, defaults and choices. |

## 3. Regenerating the skins

You need any Python 3 with Pillow. [getting-started.md](../getting-started.md) shows how to make one (`.sdk-tools/skin-env`); the `make_skin.py` docstrings name `.sdk-tools/punchline-skin-env`, the environment that built 1.4.1 (Python 3.13.7, Pillow 13.0.0). Without Pillow, `make_skin.py` stops with "make_skin: needs Pillow".

From the SDK root, for a plugin `<P>`:

```sh
python3 tools/build.py plugins/<P> --target native          # 1. writes plugins/<P>/build/params.json
PY=.sdk-tools/skin-env/bin/python3                          #    any Python 3 with Pillow
$PY plugins/<P>/ui/make_skin.py                             # 2. rewrites plugins/<P>/skins/
$PY plugins/<P>/ui/make_skin.py --update-readme             # 3. refreshes the README's screen map
python3 tools/build.py plugins/<P>                          # 4. copies skins/ into Plugin Skins/, validates
.sdk-tools/host_sim plugins/<P>/build/native/<slug>.dylib test   # 5. the usual host test (.so on Linux)
```

- Step 1 is needed whenever the parameter list may have changed: the kit reads names and indices from `build/params.json` and checks them (`check_params`).
- Step 2 starts clean: it deletes every PNG, `TUI.json` and `Q-Links.json` in the output folder first, then writes the new set. In the pixel look it then deletes every PNG that `TUI.json` does not name, so only used images ship.
- Step 3 rewrites the block between `<!-- screen-map:start -->` and `<!-- screen-map:end -->` in `<P>/README.md` (every page, panel and caption with its parameter). Each plugin's README has the markers. You can combine it with step 2.
- The repository's `AGENTS.md` makes regeneration and the README update a rule after any screen change: edit `make_skin.py` or `AuxioxModules/ui/`, never the files in `skins/`.
- `tools/check_all.sh` builds and tests every plugin but does not regenerate skins.

### Command-line flags (`skin_kit.main`)

| Flag | Does |
|---|---|
| `--out DIR` | Write the skin to `DIR` instead of `<P>/skins/`. Use it to try a change without touching the committed skin. |
| `--preview DIR` | Also render a PNG preview of every page into `DIR` ([section 8](#8-previews)). |
| `--preview-power on\|off` | Previews with every module switched on, or off. |
| `--update-readme` | Rewrite the README's screen map. |
| `--no-meter` | Leave out the live displays (the strip shows the chain instead). An experiment flag. |
| `--test` | Add a TEST page of fixed-text label experiments (hardware checks only). |
| `--knob-style STYLE` | Override the knob artwork for this run (`classic`, `studio`, `metal`, `vintage`). An experiment flag; the suite's look expects `pixel`. |

To try a change safely: `$PY plugins/<P>/ui/make_skin.py --out /tmp/<p>-skin --preview /tmp/<p>-previews`, then compare with the committed skin (`diff -rq plugins/<P>/skins /tmp/<p>-skin`).

## 4. What a `make_skin.py` holds

Each of the four follows the same shape (see [`Athanor/ui/make_skin.py`](../../Athanor/ui/make_skin.py), the shortest):

```python
CHAIN = [("SLAP", "Slap On", {"routes": [...]}), ("DELAY", "Delay On", ...), ("PLATE", "Plate On")]
MONITOR_SOURCES = ["SLAP SOLO", "SLAP MUTE", ...]      # in the order of the plugin's Monitor tag code
MAIN = {"name": "MAIN", "title": "MAIN", "strip": "chain", "panels": [...]}
...
TABS = [MAIN, ROUTES, SLAP, DELAY, PLATE]

if __name__ == "__main__":
    kit.use_grid(3)                                    # the suite's 4 x 3 grid
    kit.use_family("ATHANOR")                          # its colour family
    params, choices = kit.load_params(PROJECT, powers={c[1]: c[0] for c in CHAIN})
    kit.configure(project=PROJECT, wordmark="ATHANOR", params=params, choices=choices, tabs=TABS, chain=CHAIN,
                  knob_style="pixel", monitor_sources=MONITOR_SOURCES, demo={...}, description="...")
    kit.main()
```

- `use_grid(3)` must come before anything is built: it rewrites the row geometry in place (three rows of 138 / 137 / 137 px, 120 and 76 px knobs, 52 px keys).
- `use_family(name)` selects the family in `skin_kit.FAMILIES` (module shades, main hue, deep band).
- `configure(..., knob_style="pixel")` in a plugin with a family switches on the whole pixel look (`use_pixel_look`: pixel knobs, worlds, stories, the accent turn, 8-bit glyphs, and `use_retro` for the chrome).
- `CHAIN` is `[(block name, power parameter[, Amount parameter][, {"routes": [...]}])]` in signal order. The block names are the modules' names for colours and emblems. An Amount parameter adds the AMT 0 cue under the block (Calcinator); `routes` draws the block armed while the line is on but every route is off (Athanor).
- `load_params(project, powers=...)` reads `build/params.json`. Each bool parameter named in `powers` gets the words `<NAME> OFF` / `<NAME> ON` (or a tuple of its own words, such as Calcinator's `("EQ OUT", "EQ IN")` and `("LINK OFF", "LINK ON")`); `Meters` reads `OFF` / `ON`; other bools `Off` / `On`. These words become `TUI.json`'s `replacementStrings`, which the MPC shows in value labels.
- Optional settings before `configure`: `kit.GOV_TOP` (governors whose Off is their top step: Adept's `High Cut`, `Filter`), `kit.GOV_INV` (two-way governors whose second choice is the off one: Adept's `Enh A Bypass` … `Enh E Bypass`), `kit.GRAPH` (Azoth's plot box, `(388, 118, 524, 432)`).
- `demo={...}` gives preview values (`{"Monitor": (0.0, "-")}` keeps the header tag empty).

## 5. The page definition format

### 5.1 A page (tab)

| Key | Meaning |
|---|---|
| `name` | Unique page name; also names its images (`bg_<name>.png`, `txt_<name>_NN.png`, lower case, spaces as `_`). |
| `key` | The function key it belongs to (default: `name`). Pages with the same key are its sub-pages, in `TABS` order. |
| `short` | Its name in the header's page row (default: `name`). |
| `title` | A descriptive title kept in the source; the kit does not draw it (the header shows the page row). |
| `power` | The module's power parameter: the header's power switch, and the switch every panel, strip and window of the page dims with. |
| `switch` | Puts a different parameter in the header switch while keeping `power` for dimming (supported by the kit; no suite page uses it now). |
| `strip` | The live display: a kind name or a dict with `"kind"` ([5.5](#55-strips)). |
| `echo` | Athanor's strip details: `{"line": (caption, time read-out, feedback parameter) or None, "cells": [...], "powers": [...], "clip": "OUT CLIP", "dry": {...}}`. |
| `strip_switch`, `strip_switch_caption` | A touch-only switch in the strip's last cell, under an optional caption, with an armed twin while the module is off (Calcinator: DIST EQ's EQ IN, TAPE's LINK REC / PLAY, VINYL's LINK IN / OUT). |
| `deck` | The parameter the turntable's label follows (`"Platter"`); a `"deck"` entry in `panels` places it. |
| `graph` | `True` for the OUTS response graph; `"graph"` entries in `panels` mark the columns it spans. |
| `chain` | Overrides the plugin's `CHAIN` for this page's chain strip (rarely needed). |
| `panels` | Up to four entries, one per Q-Link column ([5.2](#52-a-panel)). |

The kit adds `fn` (key index, sub-page index) and `pages` (the page row) itself (`assign_keys`).

### 5.2 A panel

An entry of `panels` is one of:
- a panel dict (below);
- `None`: a free column, drawn as a window onto the world (none of the 1.4.1 pages uses one: The Q-Link Floor Rule fills every column);
- `"graph"`: a column the response graph spans;
- `"deck"`: the column that holds the turntable.

| Key | Meaning |
|---|---|
| `title` | The panel title (uppercase; " · " between groups). |
| `controls` | Up to three rows (the grid's row count), in slot order; `None` leaves an empty slot, which becomes a window. |
| `power` | The module power this panel dims with (default: the page's). `"power": None` makes a panel always live (MIX · LEVEL). |
| `section` | A section's IN parameter (or a governor) that dims the whole panel. A row of the panel whose parameter is that switch is drawn above the section's cover, so it stays readable. |
| `title_powers` | For a MAIN panel without its own power: the modules its title names; the title dims only when all are off. |
| `out` | Suffix for the title while the section is off and its switch lives elsewhere (default `" · OUT"`; `""` for none). |
| `out_title` | The whole title while that section is off (Calcinator: `"PRE EQ · OUT"`, `"POST EQ · OUT"`). |

### 5.3 A row (control)

| Tuple | Draws |
|---|---|
| `("knobL", param, caption[, opts])` | Large knob (first slot only). |
| `("knobLMenu", param, caption[, opts])` | Large knob whose double tap opens a list. |
| `("knobS", param, caption[, opts])` | Small knob, caption, value and glyph. |
| `("knobSMenu", param, caption[, opts])` | Small knob with a list on double tap (list mark after the caption). |
| `("seg", param, caption[, opts])` | 2 to 4 segment keys for a choice parameter (`caption` may be `None`). |
| `("button", param, caption, text[, opts])` | One lamp key for a bool parameter; `caption=None` centres it in its row. |
| `("push", param, None, text)` | A momentary key (`ResetOnGestureEnd`); no Q-Link. |
| `("buttons2", (p1, t1), (p2, t2), caption[, opts])` | Two half-width bool keys. The right-hand key is always touch only. |
| `("pushes2", (p1, t1), (p2, t2))` | Two half-width momentary keys (Calcinator's RANDOMIZE \| BACK). |

### 5.4 Row options

| Option | Effect |
|---|---|
| `"bipolar": True` | Bipolar ring (zero at 12 o'clock). The kit stops with an error if the parameter's default is not the centre of its range, unless it is listed in `BIPOLAR_OFF_CENTRE`. |
| `"reverse": True` | Reverse ring: empty at an Off that is the maximum. |
| `"position": True` | Position ring: one dot at the value. |
| `"compact": True` | Large knob with the smaller value label (a long unit such as `1020 nWb/m`). |
| `"visible": (param, index or [indices]), "otherwise": "WORD"` | Show the row only while `param` is at those choices; otherwise a stand-in with `WORD`. |
| `"labels": [...]` | Segment words (default: the choice names in capitals). |
| `"order": [...]` | The choice shown at each segment position. |
| `"active": [...]`, `"monitor": True` | Segment choices that light in the accent (or magenta) instead of the neutral chosen face. |
| `"tone": "on" \| "monitor" \| "neutral"` | A key's tone; `"tones": [...]` for each key of a pair. |
| `"power": param` | The row's own module (MAIN rows): it dims on its own. |
| `"section": param` | The row's own section or governor. |
| `"qlink": False` | Touch only: no Q-Link. |

Q-Links are assigned automatically: row *r* of column *c* goes to Q-Link `13 + c − 4 × r`, except a push key, a monitor-toned key or segment (unless `"qlink": True`), a row with `"qlink": False`, and the right-hand key of a pair.

### 5.5 Strips

| `strip` | Shows |
|---|---|
| `"chain"` | MAIN: one block per `CHAIN` module (its power switch), "›" between, AMT 0 cues, and the dog window at the right end. |
| `"shaper"` | Azoth's transient-shape picture, hit lamp, GAIN read-out and bipolar punch meter. |
| `"activity"` | One level or gain-reduction cell over each panel (Azoth HARMONICS: BASS, EXCITER, MID COMP, CLIPPER). |
| `"echo"` | Athanor: the line's time read-out over its repeats picture, then one level cell per line (each dims with its own line), OUT CLIP, DRY IN. |
| `{"kind": "comp", "gr": param, "bar": word, "out": param, "bar_by": (mode, words)}` | A gain-reduction read-out and a wide bar (0 to 20 dB); optional OUTPUT read-out; the bar's name may follow a mode (Adept LIMIT: CLIPPING / LIMITING). |
| `{"kind": "levels", "in": param, "out": param}` | INPUT LEVEL and OUTPUT LEVEL, each over two columns (−60 to 0 dB). |
| `"tape"` | Calcinator: TAPE LEVEL read-out and the VU bar (−30 to +12 VU, magenta past 0). |
| `"vinyl"` | Calcinator: PLATTER and CRACKLE cells, then a window. |
| `"distort"` | Calcinator: input and output levels, DYNAMICS gain, the oscillator's frequency (or a strip switch). |
| `"filter"` | A cutoff read-out and pass-band bar (retired plugins; no suite page). |

A module page without a strip gets a build note ("page … has no live display").

## 6. How the kit builds a page

`build_tab` runs, for each page:

1. **Header** (`build_header`): nameplate, AUXIOX, page row, monitor tag and its clear button, IN / OUT meters, METERS, the power switch.
2. **Strip** (`build_strip`), its cover and its read-outs' dim twins.
3. **Panels** (`build_panel`), one per column: each row's control and its twins, caption, value label, glyph and stand-ins; empty slots become windows; the covers; the title (lit and dim images).
4. **Graph** or **deck** where the page has one.
5. **Window plan** (`plan_windows` → `plan_stories`): each window gets its story from `stories.PLAN`, or its knob window from `stories.KNOBS`.
6. **Motion** (`window_motion` → `story_motion`): pose images and film strips ([design-language.md, 12.4](design-language.md#124-how-windows-move)).
7. **JSON:** the page's entries, then `qlinkBoundsData`: one rectangle per panel column (x, 164, 300, 456), or one frame round the whole graph for its columns.

Then `render_assets` draws every image, and `render_background` composes each `bg_<page>.png`: the world, the ink tone over it (α 150, about 59 %), the header glaze and rule, the strip's well, the panels (glass, frame, plate), the windows' stills, the nameplate, push-key faces and dividers, and finally every fixed word that is always visible.

**Text never uses the MPC's "Text" labels** ([section 10](#10-hardware-constraints-learned-on-the-mpc-one)). Fixed text that is always shown is baked into the background; text that depends on a state (titles, captions of rows that can hide, lit switch words, the current page name) gets its own small image with visibility conditions. Only live values are MPC Label widgets.

**Z-order.** Inside a page, text and pictures come first (drawn underneath), then the controls. Covers lie over the text and under the controls; grey twins and stand-ins lie over the covers (`Scene.above_veil`), so nothing is dimmed twice. A label on top of a button takes its touches on the MPC, so nothing that is text sits above a control, and key images are see-through where their word shows.

### 6.1 Visibility conditions the kit writes

| Handle | Meaning | Written by |
|---|---|---|
| `IndexedEnabling/<i>/<n>/Parameter <k>` | Parameter *k*, quantised to *n* steps, is at step *i* | `visible_handle`, `on_vis`, `power_vis` (switches), `step_range` (one step) |
| `RangedEnabling/<a>/<b>/<n>/Parameter <k>` | Its step is in *a*..*b* | `power_vis` for governors (`1/1000/1001` for a knob, `1/n-1/n` for a mode; `0/n-2/n` for `GOV_TOP`), Scene ranges (`0/7/20`, `8/15/20`, `16/19/20`), knob-window levels (101 steps) |
| `ResetOnGestureEnd/Parameter <k>` | A momentary binding: the value returns when the touch ends | Push keys, the header tag's clear |

- A list of handles must all hold (AND). The MPC has no OR, so the kit writes one twin per way a chain of switches can be off (`off_cases`: the first off; the first on and the second off; …) and one title image per case for a title naming several modules (`any_power_text`).
- A one-step range is always written as `IndexedEnabling` (`step_range`), because the MPC One never shows an entry under `RangedEnabling/a/a/n`.

## 7. The generated files

### 7.1 `TUI.json`

`pageData` holds `componentDefinitions` (the shared components below, plus three overlays: `knob overlay`, `knob overlay bipolar`, `menu overlay`), `replacementStrings` (the choice and switch words per parameter), and `tabs`. Each tab has `tabName` (the function key's name), `fnKeyIndex`, `fnKeySubIndex`, a `componentDefinition` (background colour and `bg_<page>.png`, then `componentsData`, the ordered entries) and `qlinkBoundsData`.

Every entry has absolute bounds `"x y w h"` and may carry `additionalInvalidatingHandles` (its visibility conditions). Component instances remap the definition's `Data` handle to `Parameter <k>` (or to `ResetOnGestureEnd/Parameter <k>`). Colours are `AARRGGBB` strings, turned to the family when the pixel look is on. The file contains duplicate `"version"` keys by design (from `gen_ui.py`); read it with a parser where the last key wins.

| Component | Contents |
|---|---|
| `plKnobL`, `plKnobLBi`, `plKnobLRev`, `plKnobLPos`, `plKnobLC`, `plKnobLMenu`; `plKnobS`, `plKnobSBi`, `plKnobSRev`, `plKnobSPos`, `plKnobSMenu`; each with a `…U` twin | Focus frame, value label, film-strip knob (33 frames). `U` twins use the grey strip and a Text Dim value. |
| `plButton`, `plButtonC`, `plButtonHalf`, `plButtonHalfC`, `plButtonHalfR`, `plButtonHalfCR` (+ `M` monitor, `N` neutral, `U` armed) | A lamp key: `C` centred (no caption), `Half` 131 px, `R` touch only. |
| `plSeg<n>[a<active>[M]][o<order>][U]` | A segment group: one button per choice (`buttonId` = choice, `numButtonsInGroup` = *n*). |
| `plButtonPush`, `plPushHalf` | Momentary keys. |
| `plPower`, `plPowerU` | The header power switch (a 2-frame fill strip, a live word, the key) and its armed twin. |
| `plMeters`, `plClear`, `plChain<i>[A]` | METERS, the tag's clear button, chain blocks (and armed blocks). |

Actions: touching a control selects its Q-Link column (`Mouse Down → Q-Link`); double tap or Enter shows its overlay. Touch-only components only show the overlay on Enter.

### 7.2 `Q-Links.json`

Version 4. `Screen Mode Q-Links.map` has one entry per page: `{"Tab": key + 1, "SubTab": sub-page + 1, "Bank Direction": "Column", "Q-Links": {"Q-Link 1": index or -1, …, "Q-Link 16": …}}`. `Program Mode Q-Links` maps Q-Link *n* to parameter *n* − 1. In 1.4.1 the 31 pages map 312 of their 372 Q-Links in rows 1 to 3 (13 to 16, 9 to 12, 5 to 8), and Q-Links 1 to 4 are −1 on every page.

### 7.3 Images

| Name | Size, frames | What |
|---|---|---|
| `bg_<page>.png` | 1280 × 628 | The page background (section 6). |
| `knob_{l,s}_{uni,bi,rev,pos}.png`, `…_off.png` | 120 or 76 px wide, 33 frames | Knob strips and their grey twins. |
| `ghost_{l,s}.png` | 120 or 76 px | Stand-in knobs. |
| `gl_<kind>.png`, `gl_<kind>_off.png` | 72 × 44, 17 frames | Glyphs and their grey twins. |
| `em_<module>_40.png`, `…_off.png` | 40 px | MAIN amount-row emblems. |
| `txt_<page>_<NN>.png` | box size | Text that has its own image. |
| `wide_*`, `half_*`, `seg<n>_*`, `push_*`, `pushh_*`, `power_*`, `mtr_*`, `chain_<i>_*` | 268 / 131 / 86 / 63 × 52; power 180 × 44; METERS 90 × 44; chain blocks 56 px tall | Keys: `_off`, `_on` (outline and lamp), `_fill` (under the word), `_mon_*`, `_neu_on`, `_armed`, `_sel` (chosen outline), `_sel_fill` and `_sel_fill_off` (chosen faces); `power_fill.png` is a 2-frame strip. |
| `io_off.png`, `io_lit.png` | 154 × 10 | The header Meter widget's images. |
| `act_<kind>_<frames>.png`, `lvl_wide.png`, `gr_bar.png`, `vu_bar.png`, `dyn_bar.png`, `punch_meter.png`, `punch_hold.png`, `hit_led.png`, `repeats.png`, `repeats_off.png`, `vinyl_<n>.png`, `shape_att_<s>.png`, `shape_sus_<s>.png` | see [porting-the-ui.md, 9](porting-the-ui.md#9-meters-and-read-outs) | Live strips. |
| `monitor_tag.png`, `clear_on.png`, `clear_off.png` | 172 × 30, 1 + *n*² frames; 172 × 44 | The header tag and its clear button. |
| `amount0.png` | 90 × 16, 101 frames | The AMT 0 cue (frame 0 only). |
| `deck_label.png`, `deck_arc.png` | 21 frames | Calcinator's turntable label and speed arc. |
| `curve_2000.png`, `curve_3000.png`, `graph_grid.png`, `graph_flat.png` | 524 wide; MPC2000 11 frames | Azoth's OUTS graph. |
| `veil.png`, `veil_<w>.png`, `strip_veil.png`, `strip_veil_c<n>.png`, `window_veil_<w>x<h>.png` | | Covers for modules that are off. |
| `dry_cover.png`, `list_mark.png` | | A patch of Athanor's page paint (hides DRY IN), the list mark. |
| `mo_<hash>.png` | 20 frames | Motion strips, bound to Scene. |
| `mp_<hash>.png` | | Pose images, one per Scene state. |
| `ko_<hash>.png`, `kg_<hash>.png` | | Knob-window level overlays and gated grey stills. |

Motion, pose and overlay images are named by a hash of their pixels, so identical pieces are shared between pages.

## 8. Previews

`--preview DIR` writes `preview_<page>.png` for every page (Azoth's OUTS twice: `_mpc2000` and `_mpc3000`), 1280 × 800 like the MPC screen (`render_preview`):

- the plugin area at y 110, built from the skin's own images, every visibility condition evaluated against the preview values;
- value labels drawn with Titillium Web at label height ÷ 1.525, inset 5 px, as the MPC draws them;
- the values: `params.json` defaults, the kit's demo values (meters mid-scale, Scene at frame 5), the plugin's `demo`, and with `--preview-power on|off` every module switched on or off;
- the MPC's own parts sketched in: a grey "MPC screen header" note above, the function keys below (six slots 213 px apart, 180 px wide, the current key underlined in red), and the orange Q-Link frame and "Q" badge on the first panel.

A preview approximates the MPC. It is the reference for layout and colour, not a capture of the device. Keep previews out of the plugin folders (use a scratch folder).

## 9. Image memory budget

The MPC decodes every image of every open plugin into memory, so the suite's budget is decoded size, not file size. Count it as width × height × 4 bytes for each PNG in `skins/` (MB = 10⁶ bytes); this is how the plan's totals were counted.

| Plugin | PNG files | Decoded | On disk | Largest parts |
|---|---|---|---|---|
| Adept | 318 | 63.1 MB | 0.69 MB | 7 backgrounds 22.5 MB, knob strips 19.8 MB, glyphs 6.5 MB |
| Athanor | 213 | 39.5 MB | 0.59 MB | 5 backgrounds 16.1 MB, knob strips 6.1 MB, motion 5.2 MB |
| Azoth | 294 | 76.5 MB | 1.64 MB | 6 backgrounds 19.3 MB, knob strips 12.2 MB, shape picture 11.1 MB, motion 7.7 MB, curves 6.9 MB |
| Calcinator | 462 | 89.7 MB | 1.29 MB | 13 backgrounds 41.8 MB, knob strips 10.7 MB, text images 7.8 MB, motion 7.5 MB |
| **All four** | 1287 | **268.8 MB** | 4.21 MB | |

Each page background costs 3.2 MB (1280 × 628 × 4).

History:
- The retired Punchline and Patina together used about 208 MB and drew every page on the MPC One with both open. `skin_kit.py` records that with 127-frame knobs they needed 227 MB and the second plugin lost captions on the MPC One (2026-11-28); knobs went to 101 frames.
- The four suite plugins with 33-frame pixel knobs: about 246 MB; every page (32 at the time) drew with all four open, after a power cycle (2026-11-28).
- The 8-bit pass (1.1.0): about 271 MB. Knob windows (1.3.0): 281.5 MB, installed and checked on the device. 1.4.0: 271.3 MB. 1.4.1: 268.8 MB.
- No hard limit has been determined.

Rules:
- State the decoded cost of every change that adds images, and check the result on the MPC with the plugins open, after a power cycle.
- Prefer what the kit already does to save memory: 33-frame knobs, 17-frame glyphs (grey twins included), one pose image per Scene state for what changes only between states, 20-frame strips only for what changes within a state, motion confined to small boxes (`STORY_JOIN` 4 px, at most `STORY_MAX` 16 strips a window, 8 px clear of the window's edge), shared hash-named pieces, and no unused images (the pixel look prunes them).
- Keep every film strip at most 16384 px tall ([section 10](#10-hardware-constraints-learned-on-the-mpc-one)).

## 10. Hardware constraints learned on the MPC One

Tested on an MPC One with MPC OS 3.10.1, seen through Akai's MPC Remote Screen Viewer (`skin_kit.py` docstring, [`PRODUCT.md`](../../PRODUCT.md)). Each one shapes the kit:

| What the MPC One does | What the pipeline does |
|---|---|
| A Label of type `"Text"` draws only when its handle resolves to a real parameter; with `"Invalid"`, or an unmapped `"Data"` at tab level, it draws nothing. | Bakes all fixed text into images (section 6). Only live values are Labels. |
| Live text uses the MPC's own fonts only: Titillium Web, Roboto, Nexa. Roboto drew nothing. | Live values in Titillium Web; pixel faces only in baked images. |
| A Label's `height` is the font's line height (1.525 × em for Titillium Web), and the MPC insets label text 5 px on each side. | `LINE_EM = 1.525`, `LABEL_INSET = 5`; the kit sizes and places every value with them. |
| The MPC draws a "Q" badge over the top-left corner of the active Q-Link column. | Panel titles start 52 px in (`TITLE_X`). |
| A label lying on top of a button took its touches. | Text and labels sit under the controls; key images are see-through where their word shows. |
| **Images are drawn 1:1**, at their stored size from the entry's top-left corner, never scaled (a 148 × 108 image in 592 × 432 bounds, and a 30 px knob strip in 120 px bounds, both drew small in the corner; 2026-11-28). | Every image is stored at the size it is shown; pixel art is enlarged in the kit (`pixel_art.enlarge`, nearest-neighbour). |
| **`animated` film strips do not cycle.** The strip shows the frame its handle selects (on Adept EQ HIGH, six captures over 6.7 s were byte-identical, and the character matched the strip's frame 15, the frame its `Meters` handle selects while METERS is on; 2026-11-28). | The plugin steps a read-only parameter itself and binds the strips to it. First `Anim` (`auxiox::FrameClock`: 16 frames at 8 Hz while METERS is on; Adept 1.0.1, measured at 8.0 fps on the device); since 1.1.0 `Scene` (`auxiox::SceneClock`: 20 frames, LOOP / HIT / REST). `Anim` stays in the parameter list at 0. |
| **The Plotter widget draws nothing.** | Every live display is a film strip bound to a read-out (bars, the shape picture, the OUTS curves). |
| **A one-step `RangedEnabling` never holds** (`RangedEnabling/a/a/n`): Azoth's MODEL gate `0/0/2` hid every firefly level, and Calcinator's SAT OFF `2/2/3` failed the same way (2026-11-30). Multi-step ranges work (knob governors at 1001 steps, Scene, knob-window levels at 101). | `step_range` writes a single step as `IndexedEnabling`; Azoth and Calcinator 1.3.1 fixed it. |
| Visibility conditions only AND. | One twin per way a chain can be off (`off_cases`); one title image per case (`any_power_text`). |
| A `Meter` written in another key order has blanked whole pages on some MPCs. | `meter_data` writes version 3 with every key in the documented order, including `peakHoldSize` and `peakHoldColour`. |
| Knob strips taller than 16384 px have drifted on some MPC OS versions. | 33-frame knobs (120 × 3960 at most); every strip stays under the limit. |
| Screen redraws cost the MPC's CPU. | Read-outs publish at most 25 times a second, only when they moved a visible step, at most 8 notifications per update (`auxiox::DisplayPublisher`); the Scene clock writes only on a frame change; METERS switches live displays and motion off. |
| Image memory is shared by every open plugin. | The budget in [section 9](#9-image-memory-budget). |
| After several install-and-app-restart rounds, the MPC One stops drawing some images (captions, page words, small fills) in whichever plugin, until it is switched off and on (2026-11-28). | Before judging a missing image on the device, power-cycle it and look again. |

The SDK's `docs/ui-reference.md` ([on GitHub](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md)) describes every widget and handle. Its upstream text may still say that `animated` cycles through the frames and that images are scaled to their bounds; trust the device findings above.

## 11. Checks

### 11.1 The kit's own checks

Errors (the run stops): `build/params.json` missing; two parameters with one name; a parameter name, index or choice count that differs from `params.json` (`check_params`); a bipolar ring on an off-centre default; a control too tall for its slot (a large knob outside the first slot); a panel with more rows than the grid; an unknown control kind or component; a knob window whose parameter or gate is missing; a README without screen-map markers (`--update-readme`).

Warnings (the run goes on; read them): a page row too wide for the header; more than six keys; a baked text wider than its box; a window without a story in `stories.PLAN`; a motion strip that does not match the finished page under it (a seam); a knob level that changes pixels inside a window's 8 px edge. Notes: a module page without a live display.

### 11.2 The SDK validator

`tools/build.py` runs the SDK's `tools/validate.py` as its last step; run it alone with `python3 tools/validate.py plugins/<P>` (it reads `build/<folder>` and `build/params.json`; `--strict` makes warnings fatal). For skins it checks the structure of `TUI.json` and `Q-Links.json`, that every parameter handle and Q-Link value is in range (or −1), the tab count (at most 32), that every named image is present, and that each Q-Link group rectangle encloses its controls with an even gap (a warning).

Results on the committed 1.4.1 builds (2026-11-30): Adept, Athanor and Calcinator 0 errors, 0 warnings; Azoth 0 errors and 2 warnings, both on OUTS, where the graph's columns 2 and 3 share one rectangle round the whole graph ("sits unevenly around its controls").

### 11.3 After the checks

Look at the previews with every module on and off, then on the MPC itself after a power cycle. Installs happen only when the user asks for them (the SDK's `AGENTS.md`).

## 12. Where to change things

| To change | Edit |
|---|---|
| A page's layout, captions, rows, strip | `<P>/ui/make_skin.py` |
| A colour family, a module shade | `skin_kit.FAMILIES`, `HUES` |
| Grid geometry | `skin_kit.use_grid` |
| Frames, keys, lamps, meters, pixel faces | `retro.py` (`CUTS`, `PLATE_H`, `LAMP`, `FACES`, `SEP`) |
| Knob artwork, worlds | `pixel_art.py` |
| A glyph, or which glyph a parameter gets | `pixel_glyphs.py`; `skin_kit.GLYPHS`, `GLYPHS_PIXEL`, `GLYPH_RULES` |
| A window's story, a dog, a knob window | `stories.py` (`PLAN`, `DOGS`, `KNOBS`) |
| Governor behaviour | `GOV_TOP`, `GOV_INV` in `make_skin.py`; `skin_kit.power_vis` |

A change in `AuxioxModules/ui/` reaches all four plugins: regenerate all four, compare their previews and image totals, and bump each changed plugin's version (`plugin.json` and `info.version` in the `.cpp`) with a README changelog entry, as `AGENTS.md` requires.

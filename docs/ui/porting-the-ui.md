# Porting the UI: the same editor on the desktop

This page explains how to rebuild the suite's MPC screens as a desktop editor (VST3, AU, CLAP or standalone) that looks the same: the same pages, pixels, colours, states and moving windows. It is framework-neutral; JUCE is the worked example.

It assumes the audio side is ported as [../porting.md](../porting.md) recommends: the desktop processor holds an instance of the plugin's own `mpc::Plugin` class (`<Name>/src/<Name>.cpp`, compiled without the MPC entry point) and forwards host calls to it. The editor then reads everything the MPC screen reads from that instance.

Related pages: [design-language.md](design-language.md) (the rules the screens follow) and [skin-pipeline.md](skin-pipeline.md) (how the screen files are generated). The MPC's skin format is documented in the SDK at `docs/ui-reference.md` ([on GitHub](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md)).

---

## 1. What "the same editor" means

- The plugin area is **1280 × 628 px** at 1×, one page at a time, built from the same PNGs that ship to the MPC ([`<Name>/skins/`](../../Adept/skins/)).
- Every image is shown at an **integer** scale with nearest-neighbour sampling, so the 4 px art grid and the 2 px chrome grid stay sharp ([section 8](#8-integer-pixel-scaling)).
- Live values are drawn in Titillium Web, the same text the MPC shows.
- States follow the same parameters: covers, grey twins, armed keys, stand-ins, chosen segments.
- Meters and windows move from the same read-outs: the level and gain-reduction values and the `Scene` clock the plugin class already computes.

The MPC draws some parts itself (its header, the function keys, the Q-Link frame, overlays). Those are not in the skin files and must be designed or re-implemented ([section 12](#12-what-must-be-re-implemented)).

## 2. Two routes

| Route | How | When |
|---|---|---|
| **A. A skin player** (recommended) | The editor reads `TUI.json`, `Q-Links.json` and the PNGs, and builds its widgets from them at start-up (or a build step converts them to the framework's own data). | Exactly the shipped look, every state included, and every future regeneration of the skins carries over for free. |
| **B. A new kit backend** | Add a second output to `skin_kit.py` that writes a layout for the desktop framework. Does not exist yet. | Only if the player cannot express something; it duplicates the kit's state logic. |

The rest of this page describes route A. Its inputs are exactly the folder `tools/build.py` copies into `Plugin Skins/`, so the player can also read a built plugin folder.

## 3. Concept map

| MPC skin concept | Desktop editor concept | Notes |
|---|---|---|
| A tab (`tabName`, `fnKeyIndex`, `fnKeySubIndex`) | A page in a tab bar; pages sharing a key are its sub-pages | The MPC cycles a key's sub-pages on each press and shows one dot per sub-page. |
| `backgroundData` (`bg_<page>.png` over a colour) | The page's background image | Already holds every always-visible baked word, the chrome and the windows' stills. |
| `componentsData`, in order | Child widgets in z-order | Earlier entries are drawn underneath. Do not reorder. |
| `Image`, `imageType: "Regular"` | A static image | With `additionalInvalidatingHandles`: shown only while every condition holds. |
| `Image`, `imageType: "FilmStrip"`, `handleName: "Parameter k"` | An image strip whose frame follows parameter *k* | Frame = round(normalised value × (frames − 1)) ([5](#5-visibility-conditions-and-frames)). Used for meters, glyphs, motion, fills. |
| `Label`, type `"Value"` | A text label showing parameter *k*'s value text | Titillium Web; [6](#6-parameters-attachments-and-value-text). |
| `Meter` (version 3) | A custom level meter with peak hold | Re-implement with `io_off.png` / `io_lit.png` ([12](#12-what-must-be-re-implemented)). |
| A component instance (`plKnobL`, `plButton…`, `plSeg…`) with `Data → Parameter k` | A composite widget attached to parameter *k* | Its definition in `localComponentDefinitions` lists the children (focus frame, value label, knob strip or keys) with bounds relative to the instance. |
| `Knob`, `knobType: "FilmStrip"`, 33 frames | An image-strip rotary control | Mouse drag sets the value; the frame follows it. |
| `Button` (`onImage`, `offImage`, `buttonId`, `numButtonsInGroup`) | A toggle (group of 1) or one key of a radio group (segments) | `buttonId` is the choice index; `numButtonsInGroup` the number of choices. |
| A handle `ResetOnGestureEnd/Parameter k` | A momentary button | Sets the parameter while held, back when released (push keys, the header tag's clear). |
| `Focus`, `whenVisible: "WhenFocussed"` | Keyboard-focus or selection ring | Background `0af4ecdb`, outline `a6eee4ce`, inset 2, 1 px. |
| Actions: `Mouse Down → Q-Link` | Nothing, or "select this control" | On the MPC a touch selects the control's Q-Link column. |
| Actions: `Double Click` / `Enter Pressed → Show Overlay` | Double-click: a value entry or a list | `knob overlay` / `knob overlay bipolar`: the MPC's fine-adjust overlay; `menu overlay`: a list of choices. |
| `replacementStrings` | The value text of choice and switch parameters | E.g. `TAPE OFF` / `TAPE ON` for a power switch. |
| `Q-Links.json` | Controller mapping, MIDI learn | [7](#7-q-links-midi-learn-and-controller-pages). |
| `qlinkBoundsData` | Optional "active column" frame | One rectangle per panel column. |
| Read-out parameters (meters, `Monitor`, `Scene`, `Anim`) | Values the editor polls from the plugin instance | Not host-automatable ([../porting.md](../porting.md)). |
| The MPC's header, function keys, Q badge | Not in the skin | Design them for the desktop ([12](#12-what-must-be-re-implemented)). |

## 4. Reading the skin files

- **JSON.** `TUI.json` contains duplicate `"version"` keys by design (they come from the SDK's `tools/gen_ui.py`). Use a parser that keeps the last value of a duplicate key, as the SDK's validator does (`load_json_last_wins`).
- **Layout.** `pageData.tabs[]` in order. Each tab's `componentDefinition.componentsData[]` is its entry list; each entry has `componentData` (`name`, `type`, `data`), `handle remapping` and `bounds` (`"x y w h"`, absolute in the 1280 × 628 area, plus optional `additionalInvalidatingHandles`).
- **Definitions.** `pageData.componentDefinitions.localComponentDefinitions[]` maps a definition name (`type` of an instance entry) to its `componentsData` (children with bounds relative to the instance) and `actions`.
- **Handles.** `Parameter k` is parameter index *k* of the plugin class (the same index as in `build/params.json` and in `numParams()` order). Inside a definition, `Data` is remapped by the instance to its parameter.
- **Colours** are `AARRGGBB` strings, already turned to the plugin's colour family. `"colour": "0"` means none.
- **Images** are relative to the skin folder, stored at the size they are shown.
- **Q-Links.json:** `Screen Mode Q-Links.map[]` has one entry per page (`Tab` = key + 1, `SubTab` = sub-page + 1); `Q-Links` maps `"Q-Link 1"` … `"Q-Link 16"` to a parameter index or −1.

## 5. Visibility conditions and frames

The kit writes only two condition forms ([skin-pipeline.md, 6.1](skin-pipeline.md#61-visibility-conditions-the-kit-writes)). Evaluate them exactly:

```
step(k, n)                         = floor(normalised(k) × (n − 1) + 0.5)
IndexedEnabling/i/n/Parameter k    holds while step(k, n) == i
RangedEnabling/a/b/n/Parameter k   holds while a ≤ step(k, n) ≤ b
```

- An entry is shown only while **every** handle in its `additionalInvalidatingHandles` holds (AND). There is no OR: the kit already wrote one entry per case.
- Re-evaluate whenever a parameter changes, and for read-outs on every poll (`Scene` and the governors' knobs change visibility too).
- Film-strip frame = `floor(normalised(k) × (frames − 1) + 0.5)`, clamped to the strip. The kit's previews use rounding; the plugin's `SceneClock` nudges each written value one float step up where needed so that rounding and truncating hosts show the same frame (`SceneClock::normalised`). Use rounding.
- Choices and switches quantise the same way as the plugin class: a choice is `lround(n × (count − 1))`, a bool is on at `n ≥ 0.5` ([../porting.md](../porting.md)).
- A frame is one horizontal slice of the strip: frame height = image height ÷ `numFrames`, frame 0 at the top.

## 6. Parameters, attachments and value text

- **Controls.** Attach each knob, key and segment group to its host parameter the usual way (in JUCE, an attachment to the processor's parameter). Every host change must reach the plugin class (`setNormalised`), and every editor change must go through the host parameter so automation records it.
- **Read-outs.** These parameters are written by the plugin's `process()` for the screen and are not host-automatable:

| Plugin | Read-out parameters |
|---|---|
| Adept | Filter Hz, Comp GR, Limit GR, In Level, In Hold, Out Level, Out Hold, Enh In Lvl, Enh Out Lvl, Monitor, Anim, Scene |
| Athanor | Echo Time, Delay Now, Slap Meter, Delay Meter, Plate Meter, Echo Clip, In Level, In Hold, Out Level, Out Hold, Monitor, Anim, Scene |
| Azoth | Gain Meter, Gain Hold, Hit, In Level, In Hold, Out Level, Out Hold, Bass Level, Exc Level, Mid GR, Clip GR, Monitor, Anim, Scene |
| Calcinator | In Level, In Hold, Out Level, Out Hold, Dist In Lvl, Dist Out Lvl, Dyn Gain, Osc Freq, Cons In Lvl, Cons Out Lvl, Tape VU, Platter, Click Rate, Monitor, Anim, Scene |

  Poll them from the plugin instance on an editor timer: `getNormalised(i)` for frames and conditions, `get(i)` for plain values. The class stores every value in an atomic and documents its accessors as safe from any thread. With no VST2 host attached, the class's `notifyHostParameterChanged` does nothing (it calls the host only when one is set), so the read-outs are simply stored for the editor to read.
- **`Meters`** (a normal parameter) stays: with METERS off, the plugin rests its meters and stops the Scene clock, and the skin hides the motion. Keep that, so the desktop looks the same in both states.
- **Value text.** A `Value` label shows:
  - for a parameter with a `replacementStrings` entry (choices and switches): the string at its step;
  - otherwise the plugin's own display text, `displayText(i)` on the plugin class (its `formatValue`, falling back to the parameter's default formatting). The suite puts units inside that text and leaves each parameter's `unit` empty (`params.json`: Output reads `0.0 dB`).
- **Fonts and placement.** Draw values in Titillium Web (bundled in [`AuxioxModules/ui/fonts/`](../../AuxioxModules/ui/fonts/), SIL OFL) at em = label `height` ÷ 1.525, inset 5 px left and right, with the label's `justification` (`left`, `right`, `horizontallyCentred`; always `verticallyCentred`), `style` (Regular or SemiBold) and `colour` from its `textStyle`. Centre the line box vertically in the label's bounds.
- **Overlays.** On double-click, offer what the MPC overlays offer: a fine-adjust or typed value for `knob overlay` and `knob overlay bipolar`, and a list of the choices for `menu overlay` (the knobs drawn with a list mark).
- **Momentary parameters:** `Monitor Off` (the header tag's clear), the push keys (Calcinator's `Dist Random`, `Dist Back`). Set to on while the mouse is down, back to off on release.

## 7. Q-Links, MIDI learn and controller pages

The Q-Links are the MPC's 16 knobs in four columns of four. A desktop host has no Q-Links; offer MIDI learn instead, with the Q-Link maps as an optional default:

- `Q-Links.json` gives, for every page, which parameter each knob turns: Q-Link `13 + column − 4 × row` (columns and rows from 0), so a page's 12 controls map to Q-Links 13 to 16 (row 1), 9 to 12 (row 2) and 5 to 8 (row 3). Q-Links 1 to 4 are free on every page.
- A "controller page" mode can follow the editor's current page: knob *n* of a 4 × 3 or 4 × 4 controller turns the parameter `Q-Link n` names on that page.
- Respect the touch-only rule: push keys, monitor keys (LISTEN, SOLO, MUTE, STOP) and paired keys have no Q-Link (−1 in the map); keep them out of any default mapping.
- [../porting.md](../porting.md) also suggests the MPC Sample's Knob FX mapping (`plugin.json`: 3 + 3 knobs) as a default for quick controls.
- The MPC frames the active column in orange with a "Q" badge; that frame is the MPC's, not the skin's. A desktop port may draw it while a controller page is active, using `qlinkBoundsData` (one rectangle per column). The previews draw it in `(255, 140, 0)` with a 38 px dark badge.

## 8. Integer pixel scaling

The art is drawn on a 4 px grid and the chrome on a 2 px grid; the pixel faces are drawn at 2 or 3 px per font pixel. Any non-integer resampling breaks those grids.

Rules:
- Show the 1280 × 628 area at an integer scale *k* (1, 2, 3 …): window 1280*k* × 628*k* plus whatever navigation you add.
- Sample every image with nearest-neighbour. No smoothing, no mipmaps.
- On a high-density display the physical scale is *k* × the display's scale factor. Prefer a *k* that makes that product an integer; at a fractional product (for example 150 % on Windows) pixels become uneven. Choosing the largest integer physical scale that fits, and centring the page, keeps it sharp (a suggestion: not determined which hosts allow it).
- Draw live text as vector text at the scaled size, so values stay crisp at any *k*.
- The baked words in the images are pixel faces, which upscale cleanly. Baked Titillium text (scale numbers, mixed-case units such as `12 dB`, any word that fell back) and anti-aliased parts (the OUTS curves) are hard-edged but blocky at 2× and above. The kit has no option to render at a higher resolution; doing so would need work in `skin_kit.py` (not determined).
- Mouse coordinates: divide by *k* before hit-testing against the skin's bounds.

## 9. Meters and read-outs

On the MPC the plugin publishes read-outs through `auxiox::DisplayPublisher` ([`AuxioxModules/params/display_publisher.h`](../../AuxioxModules/params/display_publisher.h)): at most 25 updates a second, only after a value moved a visible step, at most 8 notifications per update, and every meter set to its rest value once while METERS is off. On the desktop the editor polls instead; a 25 to 30 Hz timer matches the MPC's pace.

The live strips are film strips bound to parameters; reuse them as they are:

| Image | Frame size | Frames | Bound to |
|---|---|---|---|
| `act_level_61.png` | 268 × 14 | 61 | Athanor Slap / Delay / Plate Meter; Azoth Bass Level, Exc Level; Calcinator Dist In Lvl, Dist Out Lvl |
| `act_gr_25.png` | 268 × 14 | 25 | Azoth Mid GR |
| `act_gr_49.png` | 268 × 14 | 49 | Azoth Clip GR; Athanor Echo Clip (OUT CLIP) |
| `lvl_wide.png` | 584 × 14 | 61 | Adept In / Out Level (EQ pages), Enh In / Out Lvl; Calcinator Cons In / Out Lvl |
| `gr_bar.png` | 900 × 18 | 41 | Adept Comp GR, Limit GR (0 to 20 dB, 0.5 dB steps) |
| `vu_bar.png` | 584 × 18 | 85 | Calcinator Tape VU (−30 to +12 VU, 0.5 VU steps) |
| `dyn_bar.png` | 268 × 14 | 81 | Calcinator Dyn Gain |
| `punch_meter.png`, `punch_hold.png` | 532 × 18 | 81 | Azoth Gain Meter, Gain Hold |
| `hit_led.png` | 44 × 44 | 8 | Azoth Hit |
| `shape_att_<s>.png`, `shape_sus_<s>.png` | 120 × 56, 284 × 56 | 41 | Azoth Attack, Sustain (one strip per shape choice, shown by condition) |
| `repeats.png`, `repeats_off.png` | 268 × 50 | 21 | Athanor Slap Fbk / Delay Fbk (controls, not read-outs) |
| `vinyl_0.png`, `vinyl_1.png` | 268 × 14 | 51, 61 | Calcinator Platter, Click Rate |
| `deck_label.png`, `deck_arc.png` | 88 px, 152 px | 21 | Calcinator Platter |
| `monitor_tag.png` | 172 × 30 | 1 + *n*² | Monitor (Adept 5 frames, Athanor 37, Azoth 2, Calcinator 10) |
| `amount0.png` | 90 × 16 | 101 | Calcinator's module Amounts (frame 0 shows AMT 0) |
| `power_fill.png` | 180 × 44 | 2 | The power switch's parameter (the header's, or a strip switch's) |
| `curve_2000.png` | 524 wide | 11 | Azoth Outs Air (0 to 100 % in 10 % steps) |

Read-out numbers (GAIN REDUCTION, TAPE LEVEL, a line's time, the oscillator's frequency) are `Value` labels on read-out parameters: draw their value text as in [section 6](#6-parameters-attachments-and-value-text).

The header's IN / OUT meters are the MPC's own `Meter` widget, version 3: `peakHandle` and `rmsHandle` on In Level (Out Level), `peakHoldHandle` on In Hold (Out Hold), direction Right, `peakHoldSize` 2, `peakHoldColour` `fff4ecdb`. Re-implement it: draw `io_off.png`, then `io_lit.png` cropped to the level's width, then a 2 px cream (`#f4ecdb`) bar at the hold position. The previews approximate it the same way (`render_preview`, with a near-white hold bar). The level and hold parameters span −60 to +6 dB.

## 10. Animation: the Scene clock in the editor

On the MPC, film strips cannot animate themselves (the MPC One ignores `animated`), so the plugin class steps a read-only `Scene` parameter and every window's strips and pose images are bound to it ([design-language.md, 12.3](design-language.md#123-the-scene-clock)). `Anim`, the older 8 Hz clock, is kept in the parameter list at 0 and drives nothing since 1.1.0.

On the desktop:
- **Keep the clock in the DSP.** With the wrap route, `auxiox::SceneClock` already runs inside the plugin's `process()`: it reads the block's input peak, detects onsets and silence, and writes `Scene` (0 to 19). The editor only polls it. Do not move onset detection into the editor: it depends on per-block peaks, and an editor-side detector would react differently.
- **Drive the redraws from an editor timer** instead of host notifications. HIT runs at 8 fps, LOOP at 6 and REST at 2, so poll at least 8 times a second (30 Hz is comfortable), and repaint only the windows whose frame or pose changed.
- **Apply the same conditions.** Each motion strip (`mo_*`) is shown under METERS on and its window's module (and section) on; each pose image (`mp_*`) also under its Scene range (`0/7`, `8/15` or `16/19` of 20); knob-window overlays (`ko_*`) under their knob's level range and gate; gated stills (`kg_*`) under the failing gate. Read them from `TUI.json` like any condition.
- **The still.** With METERS off the clock does not run and every strip is hidden, so the window shows its baked still (frame 0 of LOOP) in the page background. With audio stopped for 2 s the clock goes to REST (the dog sleeps), as on the MPC.
- **Do not expose `Scene` or `Anim` to host automation**, and keep them in the parameter list so later indices do not shift ([../porting.md](../porting.md)).

## 11. What can be reused as-is

| Images | Reuse | Notes |
|---|---|---|
| `bg_<page>.png` | Yes | The page: world, header glaze, chrome, plates, windows' stills, every always-visible baked word. |
| `knob_*.png`, `ghost_*.png` | Yes | 33-frame strips; grey twins `_off`; stand-ins. |
| `gl_*.png` | Yes | 17-frame glyph strips and their grey twins, bound to the knob's own parameter. |
| `wide_*`, `half_*`, `seg*`, `push*`, `power_*`, `mtr_*`, `chain_*`, `clear_*` | Yes | Key images by state; fills and chosen faces are separate images under the words. |
| `txt_<page>_<NN>.png` | Yes | Titles, conditional captions, lit words, the current page name: show them under their conditions. |
| Meter strips (section 9), `io_off.png`, `io_lit.png` | Yes | The IN / OUT meter widget itself is re-implemented. |
| `mo_*`, `mp_*`, `ko_*`, `kg_*` | Yes | Motion, poses, knob levels, gated stills. |
| `monitor_tag.png`, `amount0.png`, `deck_*.png`, `curve_*.png`, `graph_*.png` | Yes | |
| `veil*.png`, `strip_veil*.png`, `window_veil_*.png`, `dry_cover.png`, `list_mark.png`, `em_*.png` | Yes | Covers, patches and marks, under their conditions. |
| The fonts | Yes | Titillium Web for live text; the pixel faces are already baked. |

Everything is already turned to the plugin's family; do not re-colour.

## 12. What must be re-implemented

These are drawn or handled by the MPC itself, not by the skin's images:

- **The widget runtime:** the entry tree, z-order, visibility conditions, film-strip frames, button groups, momentary buttons, and hit-testing. Make text and image entries transparent to the mouse, so only component instances (knobs, keys) take clicks, within their bounds. (On the MPC a label lying over a button took its touches; that is why the kit puts all text underneath the controls.)
- **Knob behaviour:** dragging (the skin sets no drag orientation), double-click overlays, and fine adjustment.
- **Value labels:** the text, in Titillium Web, from the plugin's display text or `replacementStrings` (section 6).
- **The IN / OUT `Meter` widget** (section 9).
- **The focus frame** (`WhenFocussed`) for the selected or keyboard-focused control.
- **The overlays:** the knob overlay (unipolar and bipolar) and the menu overlay (a list of choices).
- **Page navigation:** the MPC's function keys and sub-page dots are outside the 1280 × 628 area (the previews sketch six key slots, 213 px apart and 180 px wide, below the plugin area). The header's baked page row names the current key's pages; a desktop port needs its own key bar or tab bar. **The suite's desktop port has one (2026-12-05):** `make_skin.py --desktop-chrome DIR` (`skin_kit.render_desktop_chrome`) draws a 68 px bar under the page: a recessed well with the MPC's key slots (x 16 + 213·i, 180 × 46), each key a `retro.button` with its lamp, raised or pressed and lit for the current key, its name in the pixel face, and one 3 G dot per sub-page under the word. The editor is 1280 × 696 at 1×. See [../../desktop/](../../desktop/README.md).
- **The Q-Link column frame and badge** (optional, section 7).
- **The MPC's own header** above the plugin area: not needed on the desktop.
- **Graphs.** The MPC skin has no live graph widget (the Plotter draws nothing on the MPC). The OUTS response graph is pre-rendered: `curve_2000.png` holds 11 frames for Outs Air 0 to 100 % in 10 % steps, `curve_3000.png` one image, with grid lines and a flat 0 dB line as separate images shown by condition. Reuse them for the same look (AIR then moves in 10 % steps, as on the MPC), or draw a continuous curve. The kit computes the curves from the same tables as the output stage (`skin_kit.py`: `CURVE2000`, `AIR`, `TILT`, `CURVE3000`, `BELLS2000`, `BELLS3000`, `response_2000`, `response_3000`; DSP: [`AuxioxModules/dsp/output_colour.h`](../../AuxioxModules/dsp/output_colour.h)); a continuous curve is new work and must match the plot box (`GRAPH = (388, 118, 524, 432)` on Azoth's OUTS) and its scales (MPC2000 +4 to −6 dB in 2 dB steps; MPC3000 +4 to −16 dB in 4 dB steps; 20 Hz to 20 kHz, log).

## 13. A JUCE sketch

A sketch of route A, not tested code. Names in `juce::` are JUCE classes; the rest are the port's own.

**Model.** Parse `TUI.json` once (check that your parser keeps the last of duplicate keys) into pages of entries: `{type, bounds, conditions[], image, frames, paramIndex, label style, definition}`.

**Conditions.**

```cpp
struct Condition { int param, lo, hi, steps; };       // IndexedEnabling: lo == hi

static int stepOf (float normalised, int steps)
{
    return (int) std::floor (normalised * (float) (steps - 1) + 0.5f);   // half up, like the kit
}

bool holds (const std::vector<Condition>& all, const mpc::Plugin& core)
{
    for (const auto& c : all)
    {
        const int s = stepOf (core.getNormalised (c.param), c.steps);
        if (s < c.lo || s > c.hi) return false;                          // every condition must hold
    }
    return true;
}
```

**A film strip** (meters, glyphs, motion, and the knob face):

```cpp
void FilmStrip::paint (juce::Graphics& g)
{
    if (! holds (conditions, core)) return;
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);   // nearest neighbour
    const int fh = strip.getHeight() / frames;
    const int f  = juce::jlimit (0, frames - 1, stepOf (core.getNormalised (param), frames));
    g.drawImage (strip, 0, 0, getWidth(), getHeight(), 0, f * fh, strip.getWidth(), fh);
}
```

**A knob** is a component that paints its strip frame and its value label, and attaches to the host parameter with `juce::ParameterAttachment` (drag → `beginGesture` / `setValueAsPartOfGesture` / `endGesture`; double-click → a value entry or, for list knobs, a `juce::PopupMenu` of the choice labels).

**Keys and segments:** components with `onImage` / `offImage`, attached the same way; a segment group sets choice `buttonId` of `numButtonsInGroup`. Momentary keys set the value on mouse down and reset it on mouse up.

**Read-outs and the Scene clock:** the editor is a `juce::Timer` (`startTimerHz (30)`): each tick, compare the read-out parameters' normalised values with the last ones and `repaint()` only the components bound to a value that changed, or whose conditions changed.

**Scale:** lay the page out at 1280 × 628 in a content component and give it `setTransform (juce::AffineTransform::scale ((float) k))` with an integer *k*; images drawn with low resampling quality stay pixel-exact, and text is rendered at the scaled size.

**Read-outs not automatable:** declare them with `juce::AudioParameterFloatAttributes().withAutomatable (false)` (JUCE 7 or later) or keep them as plain values outside the host's parameter list, as [../porting.md](../porting.md) describes.

## 14. Checking the port

- Render the kit's previews ([skin-pipeline.md, 8](skin-pipeline.md#8-previews)) and compare each desktop page at 1× with its preview: everything except the live text, meters and windows should match pixel for pixel when the parameters are at the preview's values (`params.json` defaults and the kit's demo values; `--preview-power on|off` for the all-on and all-off states).
- Switch each module and section off and on: covers, grey twins, armed keys and title states must follow, and the page name must stay lit.
- Turn every governor (CEILING MODE, a band's BYPASS, HIGH CUT at Off, a mode with stand-ins) and check the rows grey or swap to their stand-ins.
- With audio: meters move; the windows LOOP while audio plays, HIT on transients, and REST (the dog asleep) after 2 s of silence; with METERS off everything is still.
- At 2×, check a lamp, a stepped corner and a Silkscreen caption: every edge should land on whole pixels.

## 15. Not determined

- Which desktop hosts let an editor pick an integer physical scale on fractional-scale displays.
- ~~A desktop key bar or tab bar in the suite's style~~: designed and built (section 12, page navigation).
- Rendering the images at 2× natively: the kit has no option for it.
- Mouse drag behaviour and sensitivity for the knobs: the MPC skin does not set them.

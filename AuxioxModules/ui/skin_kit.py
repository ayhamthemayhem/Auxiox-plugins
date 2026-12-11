#!/usr/bin/env python3
"""skin_kit.py - the Auxiox skin engine, shared by every Auxiox plugin (Punchline, Patina, ...).

A plugin's ui/make_skin.py configures it (parameters, wordmark, tabs) and calls main():

    import skin_kit as kit, pages
    kit.configure(project=PROJECT_DIR, wordmark="PUNCHLINE", params=PARAMS, choices=CHOICES,
                  tabs=[pages.shaper(), pages.comp(), ...])
    kit.main()

Module pages (the tab layouts) live in pages.py beside this file, once per module, so every plugin
that hosts a module shows the same page. Graphics come from art.py; fonts from fonts/ (OFL).
The notes below come from Punchline, where this engine started.

Writes plugins/Punchline/skins/ (TUI.json, Q-Links.json and the PNGs they use).
tools/build.py copies skins/ verbatim into "Plugin Skins/" (gen_ui.py is not run).

    PY=.sdk-tools/punchline-skin-env/bin/python3        # any Python 3 with Pillow
    $PY plugins/Punchline/ui/make_skin.py                # all tabs
    $PY plugins/Punchline/ui/make_skin.py --no-meter     # without the live gain display
    $PY plugins/Punchline/ui/make_skin.py --test         # add the TEST tab (label experiments for the hardware)
    $PY plugins/Punchline/ui/make_skin.py --preview DIR  # also render PNG previews of every tab
then rebuild:  python3 tools/build.py plugins/Punchline
(Pillow: python3 -m venv .sdk-tools/punchline-skin-env && .sdk-tools/punchline-skin-env/bin/pip install Pillow)

Design (2026-11-28, "smoked console on poured paint"): every page sits on a liquid-marble background
in its module's colour (HUES / MODULE_HUE: lime, amber, ember, aqua, mint, indigo, cream; MAIN uses
the Auxiox violet art). The panels are smoked plum lacquer over it, type is cream, the wordmark
sits on a cream nameplate. The art shows only where the console has nothing to say: the gutters, the
header glaze and "art windows" in empty slots and columns (under a plum smoke, with the module's
emblem once a page). Each small knob's row ends in a live glyph of what the control does
(ornaments.py). Violet (#a020f0) still marks only what is on or measured.

Hardware lessons (MPC One, MPC OS 3.10.1, seen through Akai's MPC Remote Screen Viewer, 2026-11-27):
  * Fixed text: a Label of type "Text" draws only when its handleName resolves to a real
    parameter ("Parameter 0", or "Data" remapped to one). With "Invalid", or an unmapped "Data"
    at tab level, it draws NOTHING (the SDK reference says the handle is ignored; it is not).
    A "Name" label with "WithName[TEXT]/Parameter 0" also works. Punchline draws its fixed text
    into the images instead, in Titillium Web (SIL Open Font License, ui/fonts/): text that is
    always shown goes into the tab background, text that depends on a setting (and panel titles
    and notes) gets its own small image. Only parameter values are Label widgets.
  * The MPC insets label text 5 px from the left and right of the label's box.
  * The MPC draws a "Q" badge over the top-left corner of the active Q-Link group's rectangle,
    so panel titles start TITLE_X px in.
  * A Label's "height" is the font's line height (ascent + descent = 1.525 em for Titillium Web),
    not its em size. Baked text sizes here are em sizes.
  * Touch: a label lying on top of a button took the touches. Text and labels sit UNDER the
    controls, and the button graphics are see-through where their caption shows through.
  * Live values: the plugin writes the shaper's gain into "Gain Meter" and notifies the host
    (audioMasterAutomate). A Value label and a film-strip Image bound to it redraw as it changes;
    the Plotter widget drew nothing at all, so the gain display is a film-strip bar.

Layout (2026-11-27, critique 2): every tab has a header (wordmark, where you are: the key's name or
its pages with the current one lit, the magenta monitor tag that clears on a tap, IN / OUT meters, the
Meters switch, the module's power switch), a live area under it (the module's own display; on MAIN
the signal chain, whose blocks are the modules' power switches) and up to four panels. A panel is
one Q-Link column of four controls (hardware knobs 13/9/5/1, 14/10/6/2, ...), so the MPC's Q-Link
rectangle wraps exactly one panel, and row r of a panel always sits in knob row r's slot.

While a page's module is off, every caption and label on its panels falls back under a cover
(veil.png), values turn grey and lit switches show "armed" (a twin of each control, bound to the
power switch), and the header's page name dims. Colour means state: violet = on (running), hot
magenta = a monitor state (listen / solo / mute / stop: what you hear is not the mix), a cream
outline = a plain selection (a segment choice, a bypass). A module's own hue only says where you are.

Adding a module: give it a page in pages.py: "panels" is a list of {"title", "controls"[, "power"]
[, "title_powers": [...]: the modules a MAIN panel's title names; it dims when all are off]}
(None for a free column, a window onto the art, so a panel repeated on a second page keeps its column),
each control one of (or None for an empty slot)
    ("knobL", param, caption)               large knob (first slot only)
    ("knobLMenu", param, caption)           large knob whose double-tap opens a list
    ("knobS", param, caption)               small knob
    ("knobSMenu", param, caption)           small knob whose double-tap opens a list (list mark after the caption)
    ("seg", param, caption)                 2-4 segment buttons for a choice parameter
    ("button", param, caption, text)        one lit button for a bool parameter (caption None: no caption,
                                            the button sits in the middle of its row)
    ("push", param, None, text)             a momentary button (ResetOnGestureEnd): a raised key, no LED
    ("buttons2", (p1, t1), (p2, t2), caption)  two half-width bool buttons (only p1 gets a Q-Link; caption may be None)
optionally with a dict as the last element: {"bipolar": True}, {"visible": (param, index), "otherwise":
"SHORT TEXT"}, {"labels": [...]}, {"order": [...]} (segment positions), {"active": [...], "monitor": bool}
(segment choices lit in colour), {"tone": "monitor" | "neutral"} (buttons), {"power": param} (the row
dims with that module: MAIN pages). The screen carries labels and values only, no sentences
(explanations go in the plugin's README).

The JSON building blocks (entries, overlays, actions, the duplicate "version" keys) come from
tools/gen_ui.py and the raster code from tools/make_ui_kit.py, so the files keep the exact
shapes the MPC firmware expects. Text is rendered with Pillow.
"""

import argparse
import contextlib
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))           # plugins/AuxioxModules/ui
SDK = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
PROJECT = None                                               # the plugin project; set by configure()
sys.path.insert(0, os.path.join(SDK, "tools"))

import gen_ui as G        # noqa: E402  (JSON shapes)
import make_ui_kit as K   # noqa: E402  (PNG writer, used for the OUTS curves)
sys.path.insert(0, HERE)
import art                # noqa: E402  (Pillow graphics: knobs, buttons, meters, the shape picture)
import ornaments          # noqa: E402  (module emblems and control glyphs)
import knob_styles        # noqa: E402  (knob film strips in several styles)
import pixel_art          # noqa: E402  (8-bit knobs and scenes, the suite's pixel style)

# --------------------------------------------------------------------------------------------
# Plugin configuration (set by configure() from the plugin's make_skin.py)
# --------------------------------------------------------------------------------------------
PARAMS = {}      # parameter name -> index (must match the plugin's C++; checked against build/params.json)
CHOICES = {}     # discrete parameters: the labels the MPC shows for each step (replacementStrings)
TABS = []        # the tabs, in key order (see pages.py)
WORDMARK = "AUXIOX"
DESCRIPTION = "Auxiox skin"
DEMO = {}        # extra preview values: name -> (normalised, text)
CHAIN = []       # the plugin's signal chain: [(block name, power switch)], shown on the MAIN page
KNOB_STYLE = "classic"   # knob artwork, from knob_styles.py: classic, studio, metal, vintage, pixel
MONITOR_SOURCES = []     # the header tag's texts, in the plugin's tag-code order (monitor::tagCode in C++)
PREVIEW_POWER = None     # --preview-power on / off: every module switched on / off in the previews


def configure(project, wordmark, params, choices, tabs, description=None, demo=None, chain=None,
              knob_style=None, monitor_sources=None, **_old):
    """`chain`: the modules in signal order, [(name, power parameter)], shown on the MAIN page (lit
    blocks = modules that are on; tap one to switch it). `monitor_sources`: the header tag's texts
    ("VINYL LISTEN", ...) in the order of the plugin's Monitor tag code."""
    global PROJECT, PARAMS, CHOICES, TABS, WORDMARK, DESCRIPTION, CHAIN, KNOB_STYLE, MONITOR_SOURCES
    MONITOR_SOURCES = [m.upper() for m in (monitor_sources or [])]
    if knob_style == "pixel" and FAMILY:
        use_pixel_look()
    elif knob_style:
        set_knob_style(knob_style)
    PROJECT = project
    PARAMS = dict(params)
    CHOICES = dict(choices)
    TABS = list(tabs)
    WORDMARK = wordmark
    CHAIN = list(chain or [])
    DESCRIPTION = description or "Generate the %s skin (Auxiox style)." % wordmark.title()
    if demo:
        DEMO.update(demo)


def set_knob_style(style):
    """The knob artwork. Pixel knobs (2026-11-28) step in 1/32 (33 frames: a bipolar centre frame), which
    also cuts their image memory to a third; the other styles keep 101 frames."""
    global KNOB_STYLE, FRAMES
    KNOB_STYLE = style
    FRAMES = pixel_art.KNOB_FRAMES if style == "pixel" else 101


PIXEL = False            # the suite's pixel look (use_pixel_look)
STORIES = False          # the 8-bit pass (2026-11-29): every window is a story of its own (stories.py), moved by "Scene"
RETRO = False            # the boxes pass (2026-11-30, 1.2.0): 8-bit frames, switches, LED-block meters and pixel type (retro.py); on with the pixel look
REHUE = None             # (hue shift, saturation scale, value scale) turning violet UI colours to the plugin's own
VIOLET_BAND = (0.66, 0.70, 0.86, 0.90)   # hues (0..1) of the brand violet and its plum greys: ramp in, full, ramp out


def use_pixel_look():
    """The suite's pixel look (2026-11-28): 8-bit knobs, the plugin's world (pixel_art.scene)
    behind every page and in every free column, and the plugin's own accent instead of the brand violet.

    The violet is not swapped colour by colour: every UI colour whose hue lies in the violet band (the
    accent, its shades, the plum panels and greys) is turned to the family's hue as it is saved, keeping its
    saturation and brightness in proportion, so the accent lands exactly on the family's accent and a plum
    grey becomes a grey of the family's hue. Cream, the module hues and the monitor magenta lie outside the
    band and stay. A violet family (Athanor) keeps the brand violet."""
    global PIXEL, REHUE, CHAIN_H, SCALE_EM, MAIN_WINDOW, STORIES
    import colorsys
    PIXEL = True
    STORIES = True
    CHAIN_H = 56            # the chain blocks: 6.6 mm tall (critique 8)
    MAIN_WINDOW = True      # MAIN's chain makes room for a window onto the world over column 4 (critique 11)
    ornaments.OFF_DIM = True   # a filter glyph at Off is dim, not a lit accent line (critique 12)
    ornaments.PIXEL_GLYPHS = True   # the 8-bit glyphs (pixel_glyphs.py, the 8-bit pass 2026-11-29): 18 x 11 art px
    ornaments.GLYPH_SIZE = (72, 44)
    ornaments.GLYPH_FRAMES = 17     # an 18-column pixel glyph has about 18 states: 17 frames (steps of 1/16) show them all
    SCALE_EM = 13           # scales and ticks: 0.97 mm capitals had been too small at arm's length (critique 10)
    set_knob_style("pixel")
    _ART.clear()
    src = colorsys.rgb_to_hsv(*(v / 255.0 for v in rgb4("ffa020f0")[:3]))
    tgt = colorsys.rgb_to_hsv(*(v / 255.0 for v in HUES[MAIN_HUE][0][:3]))
    REHUE = None if band_weight(tgt[0]) > 0 else (tgt[0] - src[0], tgt[1] / src[1], tgt[2] / src[2])
    # Everything is still drawn in the brand's colours and turned as a whole when saved (save_pil, the
    # TUI.json colours in main(), the previews): turning some colours early would leave violet-to-gold blends.
    use_retro()             # the boxes pass (1.2.0): 8-bit frames, keys, LED-block meters and pixel type


def use_retro():
    """The 8-bit chrome (retro.py, 2026-11-30): panels, wells and windows as pixel frames (stepped corners, an ink
    outline, a bevel, a header plate under each panel title), switches as bevel keys with square lamps, meters as
    LED blocks, and the baked words in pixel faces. Live values stay Titillium (the MPC draws them)."""
    global RETRO
    RETRO = True
    art.RETRO = True


def band_weight(h):
    a, b, c, d = VIOLET_BAND
    if b <= h <= c:
        return 1.0
    if a < h < b:
        return (h - a) / (b - a)
    if c < h < d:
        return (d - h) / (d - c)
    return 0.0


GREY_KEEP = ((0.30, 0.45), (0.45, 0.30))   # (value from, to), (saturation from, to): the greys a turn keeps as bright


def grey_keep(v, s):
    """How much of its brightness a colour keeps when its family's accent is darker than the violet (0..1): the
    light greys of text keep it all (critique 9: Azoth's verdigris scaled every caption by 0.82, and the captions
    of a module that is off fell to 2.8:1); the accent, its shades and the dark panels follow the accent."""
    (v0, v1), (s0, s1) = GREY_KEEP
    return min(1.0, max(0.0, (v - v0) / (v1 - v0))) * min(1.0, max(0.0, (s - s0) / (s1 - s0)))


def rehue_rgb(c):
    """One colour turned from the violet band to the family's hue (unchanged outside the band)."""
    import colorsys
    if REHUE is None:
        return tuple(c)
    h, s, v = colorsys.rgb_to_hsv(*(x / 255.0 for x in c[:3]))
    w = band_weight(h)
    if w <= 0.0:
        return tuple(c)
    dh, ks, kv = REHUE
    if kv < 1.0:
        kv += (1.0 - kv) * grey_keep(v, s)
    t = colorsys.hsv_to_rgb((h + dh) % 1.0, min(1.0, s * ks), min(1.0, v * kv))
    out = tuple(int(round(c[i] + (t[i] * 255.0 - c[i]) * w)) for i in range(3))
    return out + tuple(c[3:])


def rehue_hex(argb):
    if REHUE is None or len(argb) != 8:
        return argb
    a, rgb = argb[:2], rgba(argb)
    r, g_, b = rehue_rgb(rgb[:3])
    return "%s%02x%02x%02x" % (a, r, g_, b)


def rehue_image(img):
    """Every pixel in the violet band turned to the family's hue (alpha kept; pixels outside the band are
    left exactly as they were)."""
    from PIL import Image
    if REHUE is None:
        return img
    dh, ks, kv = REHUE
    alpha = img.getchannel("A") if img.mode == "RGBA" else None
    rgb = img.convert("RGB")
    h, s, v = rgb.convert("HSV").split()
    mask = h.point([int(round(255 * band_weight(i / 255.0))) for i in range(256)])
    if not mask.getbbox():
        return img
    v2 = v.point([min(255, int(round(i * kv))) for i in range(256)])
    if kv < 1.0:            # the light greys of text keep their brightness (grey_keep)
        from PIL import ImageChops
        (v0, v1), (s0, s1) = GREY_KEEP
        keep = ImageChops.multiply(v.point([int(round(255 * min(1.0, max(0.0, (i / 255.0 - v0) / (v1 - v0))))) for i in range(256)]),
                                   s.point([int(round(255 * min(1.0, max(0.0, (i / 255.0 - s0) / (s1 - s0))))) for i in range(256)]))
        v2 = Image.composite(v, v2, keep)
    turned = Image.merge("HSV", (h.point([int(round(((i / 255.0 + dh) % 1.0) * 255)) % 256 for i in range(256)]),
                                 s.point([min(255, int(round(i * ks))) for i in range(256)]),
                                 v2)).convert("RGB")
    out = Image.composite(turned, rgb, mask)
    if alpha is not None:
        out.putalpha(alpha)
    return out


def knob_accent():
    """The knobs' value colour: the brand violet, or with pixel knobs in a suite plugin its family's own hue
    (2026-11-28: each plugin's knobs and lit controls take its accent)."""
    if KNOB_STYLE == "pixel" and FAMILY:
        base, light = HUES[MAIN_HUE]
        return base, light
    return rgb4(ACCENT), rgb4(ACCENT_LIGHT)


# Screen text for choice labels that the C++ keeps compact (its bindings allow 8 characters): the
# skin's replacementStrings show them as words.
CHOICE_TEXT = {"SoftFold": "Soft Fold", "WideSat": "Wide Sat", "SineFold": "Sine Fold", "HardClip": "Hard Clip",
               "SqrFold": "Sqr Fold", "OctFuzz": "Oct Fuzz"}


PARAM_DEFAULT = {}    # parameter name -> its normalised default (load_params), for the ring check in definition_for
BIPOLAR_OFF_CENTRE = set()   # bipolar knobs whose centre is their neutral point but whose default is not (none yet)


def load_params(project, powers=()):
    """Parameter names -> indices and the discrete parameters' labels, from the plugin's own
    build/params.json (the C++ is the single source of truth; run a native build first).
    Power switches show OFF / ON in capitals; with powers = {param: module name} they name their
    module ("TAPE OFF" / "TAPE ON"), so the header switch says what it switches."""
    path = os.path.join(project, "build", "params.json")
    if not os.path.isfile(path):
        raise SystemExit("make_skin: build/params.json is missing; run: python3 tools/build.py %s --target native"
                         % os.path.relpath(project, SDK))
    with open(path, "r", encoding="utf-8") as f:
        ps = json.load(f)["params"]
    params = {p["name"]: p["index"] for p in ps}
    PARAM_DEFAULT.clear()
    PARAM_DEFAULT.update({p["name"]: p.get("default") for p in ps})
    if len(params) != len(ps):
        raise SystemExit("make_skin: two parameters share a name; names must be unique")
    choices = {}
    for p in ps:
        if p["kind"] == "choice":
            choices[p["name"]] = [CHOICE_TEXT.get(c, c) for c in p["choices"]]
        elif p["kind"] == "bool":
            if isinstance(powers, dict) and isinstance(powers.get(p["name"]), tuple):   # a section's own words ("EQ IN")
                choices[p["name"]] = list(powers[p["name"]])
            elif isinstance(powers, dict) and p["name"] in powers:
                choices[p["name"]] = ["%s OFF" % powers[p["name"]], "%s ON" % powers[p["name"]]]
            else:
                choices[p["name"]] = ["OFF", "ON"] if p["name"] in powers or p["name"] == "Meters" else ["Off", "On"]
    return params, choices


# --------------------------------------------------------------------------------------------
# Brand
# --------------------------------------------------------------------------------------------
# Smoked plum and cream (2026-11-28, "liquid marble" redesign): every page sits on a poured-paint
# marble in its module's colour; the panels are smoked plum lacquer over it, the type is cream.
# Violet stays the colour of what is on or measured; hot magenta is a monitor state; each module
# has its own hue (HUES / MODULE_HUE) for its page art, titles and emblem: where you are.
BG = "ff120d18"          # page (under the art)
HEADER = "ff140f1a"
PANEL = "ff281f2f"       # rack module (top of its gradient)
BORDER = "ff40354a"
DIVIDER = "ff2e2636"
TEXT = "fff4ecdb"        # cream: values and lit names
MUTED = "ffc4b8cc"       # captions (8:1 on the panels)
DIM = "ffa4989f"         # secondary text: at least 4.5:1 on the panels (WCAG AA)
OFF_TEXT = "ff857c8c"    # a switched-off module's titles and captions: about 4:1 (critique 7: 2.8-2.9:1 was unreadable at arm's length)
VALUE_OFF = DIM          # a switched-off module's values: still readable, no longer cream
OVER = "ffff3d9a"        # hot magenta: meters above 0, the header's monitor tag and lit monitor switches
VEIL_ALPHA = 0.40        # a switched-off module's panel cover: captions fall to OFF_TEXT, cream switch text to about 5:1
STRIP_VEIL_ALPHA = 0.32  # the live strip's cover: lighter, because the well is darker than a panel (same resulting contrast)
OFF_SWITCH_TEXT = "ffa29a96"   # a switch's text while its own module is off (MAIN rows): cream as seen under the cover
WINDOW_MEAN = 0.085      # an art window's mean relative luminance at most (0.09 with its emblem): its smoke thickens until it gets there
OFF_GLYPH = ((120, 110, 128, 255), (132, 120, 142, 255), (60, 52, 70, 255))   # grey twins: line, value, ghost
OFF_GLYPH_FRAMES = 17    # a grey glyph twin follows its knob in steps of 1/16 (half the lit strip's frames: image memory)
WINDOW_VEIL = 102        # ink over an art window outside a panel while its module is off (the OUTS corner): as dark as a panel's window under its cover, never a flat pool
INK = (18, 13, 24, 255)
PAGE_RGB = ((22, 16, 28, 255), (14, 10, 19, 255))
HEADER_RGB = ((24, 17, 30, 196), (14, 10, 19, 222), (62, 50, 74, 255))   # top, bottom (over the art), rule
PANEL_RGB = ((40, 31, 47, 255), (30, 24, 36, 255))
PANEL_ALPHA = 234        # smoked: a trace of the marble shows through
PANEL_EDGE = ((86, 72, 98, 255), (8, 6, 11, 255))                         # top highlight, bottom edge
WELL_RGB = ((13, 10, 17, 255), (56, 46, 66, 255), (4, 3, 6, 255))         # fill, edge, top shadow
ACCENT = "ffa020f0"      # accent-500
ACCENT_LIGHT = "ffd8b4fe"  # accent-300
CREAM = (244, 236, 219, 255)
EMBLEM_INK = (226, 218, 200, 255)   # a window's emblem in the pixel look: cream a step under the values (luminance 0.70)
# The palette of the reference art (violet, lime, amber, mint, aqua, indigo, ember; magenta is kept
# for monitor states): (base, light) per hue.
HUES = {"VIOLET": ((160, 32, 240, 255), (205, 150, 255, 255)), "LIME": ((156, 214, 46, 255), (206, 246, 120, 255)),
        "AMBER": ((245, 165, 36, 255), (255, 212, 128, 255)), "MINT": ((52, 224, 184, 255), (160, 248, 222, 255)),
        "AQUA": ((42, 166, 224, 255), (140, 214, 248, 255)), "INDIGO": ((104, 88, 245, 255), (180, 172, 255, 255)),
        "EMBER": ((255, 98, 58, 255), (255, 176, 146, 255)),
        "CREAM": ((214, 202, 182, 255), (244, 236, 219, 255)), "GREEN": ((70, 200, 80, 255), (160, 240, 160, 255))}
# A module keeps its hue in every plugin that hosts it.
MODULE_HUE = {"SHAPER": "LIME", "COMP": "AMBER", "HARMONICS": "EMBER", "OUTS": "AQUA", "ECHO": "MINT",
              "FILTER": "CREAM", "CONSOLE": "AQUA", "DISTORT": "EMBER", "TAPE": "AMBER", "ENHANCE": "LIME",
              "VINYL": "GREEN"}
# Violet is never a module's hue (it means "on"): a page that is no module's (MAIN) has cream titles
# and rule over the brand's violet art; FILTER, which has no page, is cream.
# The marble's bands, low to high: ink, deep violet, violet, a bridge, the hue, its light.
BRIDGE = {"MINT": (34, 150, 178), "AQUA": (60, 84, 206), "INDIGO": (70, 58, 190), "VIOLET": (186, 120, 246),
          "LIME": None, "AMBER": (198, 92, 26), "EMBER": (150, 28, 44), "CREAM": (150, 128, 170)}
MARBLE_SEED = {"VIOLET": 5, "LIME": 3, "AMBER": 21, "MINT": 11, "AQUA": 17, "INDIGO": 29, "EMBER": 8, "CREAM": 13, "GREEN": 19}
ART_TONE = 150           # ink over the page art in the gutters and header (about 59 %): the frame never outshines a value
WINDOW_SMOKE = 118       # plum smoke over an art window, so cream values stay the brightest marks
FONT = "Titillium Web"   # the MPC's own UI font; used by the value labels and baked into the images
REG, EMPH = "Regular", "SemiBold"
PLAIN = "SemiBold Plain"   # SemiBold that stays Titillium in the 8-bit chrome (a page row too long for the pixel faces)

SCREEN_W, SCREEN_H = 1280, 628
HEADER_H = 60
STRIP = (16, 68, 1248, 88)            # the live area under the header
PANEL_X = [16, 332, 648, 964]
PANEL_Y, PANEL_W, PANEL_H = 164, 300, 456   # 44 title + 412: a large knob and three small ones
TITLE_H = 44
TITLE_X = 52                         # panel titles start here: the MPC draws its "Q" badge in a Q-Link group's top-left corner
LABEL_INSET = 5                      # the MPC draws label text 5 px in from the left and right of its box
# Row heights: one large knob (136) and three 92 px rows fill a panel exactly (44 + 136 + 3 x 92 =
# 456), so rows line up across panels; switch rows take a full 92 px slot too.
ROW_H = {"knobL": 136, "knobLMenu": 136, "knobS": 92, "knobSMenu": 92, "seg": 92, "button": 92, "push": 92,
         "buttons2": 92, "pushes2": 92}
# Rows are anchored to their knob's slot (2026-11-27, critique 2): row r of every panel sits at the same
# height on every page, so the control a Q-Link edits is always on that knob's row. A short control in
# the tall first slot is centred in it; unused slots stay empty panel.
SLOT_Y = [0, 136, 228, 320]          # from the top of the rows (PANEL_Y + TITLE_H)
SLOT_H = [136, 92, 92, 92]
BTN_Y, BTN_H = 36, 46                # buttons inside a 92 px row, under a caption
BTN_YC = (92 - 46) // 2              # a button without a caption: centred in its row
CAP_Y = 8                            # a switch row's caption, from the top of its row
CAP_SIZE = 15                        # a row's caption (px)
SCALE_EM = 12                        # the strips' scales, ticks and IN / OUT (px); 13 in the pixel look (critique 10)
BTN_TEXT = 16                        # a switch's or a segment's word (px)
GRID_ROWS = 4                        # rows per panel: 4 (Punchline, Patina) or 3 (the Auxiox suite: use_grid)
SEG_W = {2: 131, 3: 86, 4: 63}       # button widths; the row is 268 px wide
SEG_GAP = {2: 6, 3: 5, 4: 5}
# Knob strips: 101 frames, one per 1 %. Image memory is shared by every plugin open on the MPC: at 127 frames
# Patina + Punchline needed 227 MB, and on the MPC One the second plugin lost captions (2026-11-28).
FRAMES = 101
GRAPH =(388, 118, 840, 432)         # OUTS response graph (x, y, w, h): its panel is the page's live display
GRAPH_TOP = 68                       # the graph panel starts at the live area's top (it replaces the strip)
# dB scale per model (top, bottom, grid step): the MPC2000 curve is gentle, the MPC3000 rolls off hard.
GRAPH_SCALE = {"2000": (4.0, -6.0, 2.0), "3000": (4.0, -16.0, 4.0)}
AIR_FRAMES = 11                      # curve frames for Outs Air 0, 10, ..., 100 %
POWER = (180, 44)                    # wide enough for "HARMONICS OFF": the switch names its module
METER_DB = 40.0                      # the Gain Meter parameter spans -40..+40 dB (kMeterRangeDb in Punchline.cpp)
METER_FRAMES = 81                    # punch meter film strips: one frame per dB
METER_SHOWN_DB = 24.0                # the punch meter shows -24..+24 dB and pins beyond
# SHAPER live area: shape picture | hit light, punch value, punch meter
SHAPE_BOX = (28, 92, 404, 56)        # the picture (x, y, w, h)
SHAPE_SPLIT = 120                    # px: attack part | sustain part
SHAPE_FRAMES = 41                    # Attack / Sustain in steps of 5 %
HIT_LED = (468, 84, 44, 44)
HIT_FRAMES = 8
PUNCH_BAR = (700, 98, 532, 18)
# Header: input / output meters (the MPC's Meter widget) and the Meters switch
IO_LEVEL_DB = (-60.0, 6.0)           # In / Out Level parameter range
IO_METER_W = 154
IO_METERS = {"IN": (816, 14, IO_METER_W, 10, "In Level", "In Hold"), "OUT": (816, 36, IO_METER_W, 10, "Out Level", "Out Hold")}
METERS_BTN = (984, 8, 90, 44)        # 44 px tall: a full touch target
# DENSIFY live area: one activity meter above each panel: (caption, parameter, frames, colour kind)
ACTIVITY = [("BASS", "Bass Level", 61, "level"), ("EXCITER", "Exc Level", 61, "level"),
            ("MID COMP", "Mid GR", 25, "gr"), ("CLIPPER", "Clip GR", 49, "gr")]
ACT_BAR = (16, 116, 268, 14)         # relative to the panel's x; y absolute
# ECHO live area (both ECHO tabs): the delay time with the repeats picture, then slap, plate and clipper
ECHO_ACT = [None, ("SLAP", "Slap Meter", 61, "level"), ("PLATE", "Plate Meter", 61, "level"),
            ("ECHO CLIP", "Echo Clip", 49, "gr")]
REPEATS = (16, 100, 268, 50)         # relative to the panel's x; y absolute
REPEAT_FRAMES = 21                   # Slap Fbk 0, 5, ..., 100 %
# COMP and FILTER live areas: a read-out above panel 1, a wide bar above panels 2-4
WIDE_BAR = (348, 100, 900, 18)
TAPE_BAR = (348, 100, 584, 18)       # TAPE's VU over columns 2-3: column 4's cell holds LINK REC / PLAY (critique 15)
GR_FRAMES = 41                       # Comp GR 0..20 dB in 0.5 dB steps
PASS_FRAMES = 51                     # Filter knob 0..10 in steps of 0.2
FILTER_HZ = (15.625, 21357.44)       # the knob's cutoff range (exponential, so linear in the knob)
FONT_DIR = os.path.join(HERE, "fonts")
FONT_FILES = {"Regular": "TitilliumWeb-Regular.ttf", "SemiBold": "TitilliumWeb-SemiBold.ttf", "Bold": "TitilliumWeb-Bold.ttf",
              PLAIN: "TitilliumWeb-SemiBold.ttf"}
LINE_EM = 1.525                      # Titillium Web line height / em: a Label "height" h draws at h / 1.525 em

TEST_TAB = {"name": "TEST", "title": "HARDWARE TEST  ·  TEMPORARY", "test": True}


# --------------------------------------------------------------------------------------------
# Small helpers
# --------------------------------------------------------------------------------------------
def rgba(argb):
    return K.parse_argb(argb)


def argb(c):
    """(r, g, b[, a]) -> the MPC's "AARRGGBB"."""
    return "%02x%02x%02x%02x" % ((c[3] if len(c) > 3 else 255), c[0], c[1], c[2])


def handle(param):
    return "Parameter %d" % PARAMS[param]


def label_data(label_type, colour, size, style=REG, just="left verticallyCentred", text=None, handle_name="Data", font=FONT):
    pairs = [("version", 1),
             ("textStyle", G.obj(("version", 1),
                                 ("font", G.obj(("version", 1), ("name", font), ("style", style), ("height", float(size)))),
                                 ("colour", colour), ("justification", just), ("case", "Original"))),
             ("type", label_type), ("handleName", handle_name)]
    if text is not None:
        pairs.append(("text", text))
    return G.Obj(pairs)


def bounds(x, y, w, h):
    return "%d %d %d %d" % (x, y, w, h)


def focus_entry(w, h):
    data = G.obj(("version", 1), ("backgroundColour", "0af4ecdb"), ("outlineColour", "a6eee4ce"),   # neutral: violet means on
                 ("backgroundInset", 2.0), ("outlineThickness", 1.0))
    return G.entry("focus", "Focus", data, bounds(0, 0, w, h), "No", "Show", "WhenFocussed")


def button_data_h(on_image, off_image, button_id, group_size, handle_name):
    return G.obj(("version", 2), ("onImage", on_image), ("offImage", off_image), ("buttonId", button_id),
                 ("numButtonsInGroup", group_size), ("handleName", handle_name), ("gestureBehaviour", "Instant"))


# --------------------------------------------------------------------------------------------
# Component definitions (shared by every instance; "Data" is remapped per instance).
# Inside a definition, a label that shares space with a button comes BEFORE it (underneath).
# --------------------------------------------------------------------------------------------
KNOB_L = {"size": (300, 136), "knob": (18, 12, 112), "value": (141, 54, 159, 52, 46, REG), "cap": 28}   # box 5 px left of the caption:
KNOB_S = {"size": (300, 92), "knob": (24, 16, 60), "value": (95, 42, 205, 40, 34, REG), "cap": 16}      # the MPC insets label text 5 px
KNOB_LC = {"size": (300, 136), "knob": (18, 12, 112), "value": (141, 56, 159, 48, 38, REG), "cap": 28}  # large knob, compact value (a long unit)


CHAIN_FRAMES = 2                     # chain strip blocks: off, on


def seg_layout(n):
    w, gap = SEG_W[n], SEG_GAP[n]
    return [(16 + i * (w + gap), BTN_Y, w, BTN_H) for i in range(n)]


def knob_definition(geo, image, overlay, value_colour=TEXT):
    w, h = geo["size"]
    kx, ky, ks = geo["knob"]
    vx, vy, vw, vh, vs, vst = geo["value"]
    children = [focus_entry(w, h),
                G.entry("value", "Label", label_data("Value", value_colour, vs, vst), bounds(vx, vy, vw, vh), "No", "Show", "Always"),
                G.entry("knob", "Knob", G.knob_filmstrip_data(image, FRAMES), bounds(kx, ky, ks, ks), "No", "Show", "Always")]
    return G.component_definition(G.control_actions(overlay), children, "00000000")


TOUCH_ONLY = [G.action("Enter Pressed", "Show Overlay", "Data", "menu overlay")]   # no Q-Link select on touch

# Switch tones (2026-11-27, critique 2): violet means "on" (a module, a section IN, a link); magenta means a
# monitor state (listen, solo, mute, stop: what you hear is not the mix); warm white means a plain
# selection (a segment choice, a bypass). A switched-off module shows every lit switch "armed": a grey
# outline, no colour, so it reads as ready rather than running.
TONE_IMAGE = {"on": "wide", "monitor": "wide_mon", "neutral": "wide_neu"}


def seg_definition(n, active=(), unpowered=False, order=None, monitor=False):
    """2-4 segments. Selected: cream outline, or violet (magenta with monitor=True) for the `active` choices;
    grey "armed" when unpowered. order: the choice shown at each position (default 0..n-1)."""
    children = [focus_entry(300, ROW_H["seg"])]
    order = list(order or range(n))
    for p, (x, y, w, h) in enumerate(seg_layout(n)):
        i = order[p]
        if unpowered:
            on = "seg%d_armed.png" % n
        elif i in active:
            on = "seg%d_%s.png" % (n, "mon" if monitor else "on")
        else:
            on = "seg%d_sel.png" % n
        children.append(G.entry("seg %d" % i, "Button", G.button_data(on, "seg%d_off.png" % n, i, n),
                                bounds(x, y, w, h), "No", "Show", "Always"))
    return G.component_definition(G.control_actions("menu overlay", double_click=False), children, "00000000")


def button_definition(width, image, y=None, qlink=True, unpowered=False):
    y = BTN_Y if y is None else y
    children = [focus_entry(width + 32, ROW_H["button"]),
                G.entry("button", "Button", G.button_data(image + ("_armed.png" if unpowered else "_on.png"),
                                                          image.split("_")[0] + "_off.png", 1, 1),
                        bounds(16, y, width, BTN_H), "No", "Show", "Always")]
    acts = G.control_actions("menu overlay", double_click=False) if qlink else TOUCH_ONLY
    return G.component_definition(acts, children, "00000000")


def half_button_definition(y=None, qlink=True, image="half", unpowered=False):
    """A 131 px bool button; its instance is exactly the button's column, so two sit side by side
    without overlapping (overlapping instances would steal each other's touches). The right-hand one
    of a pair has no Q-Link (its column's knob edits the left one), so a touch does not select one."""
    y = BTN_Y if y is None else y
    children = [focus_entry(131, ROW_H["buttons2"]),
                G.entry("button", "Button", G.button_data(image + ("_armed.png" if unpowered else "_on.png"), "half_off.png", 1, 1),
                        bounds(0, y, 131, BTN_H), "No", "Show", "Always")]
    acts = G.control_actions("menu overlay", double_click=False) if qlink else TOUCH_ONLY
    return G.component_definition(acts, children, "00000000")


def push_half_definition():
    """A 131 px momentary key (ResetOnGestureEnd, bound by its instance), one of a pair: RANDOMIZE | BACK
    (critique 8). Touch only: a knob turned through it would fire it."""
    children = [focus_entry(131, ROW_H["pushes2"]),
                G.entry("button", "Button", G.button_data("pushh_on.png", "pushh_off.png", 1, 1),
                        bounds(0, BTN_YC, 131, BTN_H), "No", "Show", "Always")]
    return G.component_definition(TOUCH_ONLY, children, "00000000")


def chain_definition(i, w, h, armed=False):
    """A signal-chain block: the module's power switch, with its name in the images. Touch only. armed: the
    same switch drawn armed while on (a line that feeds nothing)."""
    children = [focus_entry(w, h),
                G.entry("button", "Button", G.button_data("chain_%d_%s.png" % (i, "armed" if armed else "on"), "chain_%d_off.png" % i, 1, 1),
                        bounds(0, 0, w, h), "No", "Show", "Always")]
    return G.component_definition(TOUCH_ONLY, children, "00000000")


def clear_definition():
    """The header tag's clear: a see-through momentary button over the tag (ResetOnGestureEnd), lit
    only while it is held. Touch only, no focus frame."""
    x, y, w, h = CLEAR_BOX
    tx, ty, tw, th = MONITOR_TAG
    child = G.entry("button", "Button", G.button_data("clear_on.png", "clear_off.png", 1, 1),
                    bounds(0, 0, w, h), "No", "Show", "Always")         # the whole 44 px box takes the tap
    return G.component_definition(TOUCH_ONLY, [child], "00000000")


def power_definition(armed=False):
    """The header's module switch, which names its module ("TAPE ON"). Its violet fill is a 2-frame
    film strip under the label (frame 1 while on), so the label stays cream (Fill-Under-Text).
    armed=True: its twin while the switch's module is off (a section's IN in a strip, critique 9): no fill,
    the label in cream as seen under a cover, and "on" drawn armed (cream outline, hollow LED)."""
    w, h = POWER
    fill = G.obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", "power_fill.png"),
                 ("numFrames", 2), ("handleName", "Data"))
    children = [focus_entry(w, h)]
    if not armed:
        children.append(G.entry("fill", "Image", fill, bounds(0, 0, w, h), "No", "Show", "Always"))
    children += [G.entry("value", "Label", label_data("Value", OFF_SWITCH_TEXT if armed else TEXT, 24, EMPH,
                                                      "horizontallyCentred verticallyCentred"),
                         bounds(28, 0, w - 34, h), "No", "Show", "Always"),
                 G.entry("button", "Button", G.button_data("power_armed.png" if armed else "power_on.png", "power_off.png", 1, 1),
                         bounds(0, 0, w, h), "No", "Show", "Always")]
    acts = [G.action("Enter Pressed", "Show Overlay", "Data", "menu overlay")]
    return G.component_definition(acts, children, "00000000")


def meters_definition():
    """The header's Meters switch: a small lit button; its caption is in the background underneath."""
    w, h = METERS_BTN[2], METERS_BTN[3]
    children = [focus_entry(w, h),
                G.entry("button", "Button", G.button_data("mtr_on.png", "mtr_off.png", 1, 1), bounds(0, 0, w, h),
                        "No", "Show", "Always")]
    acts = [G.action("Enter Pressed", "Show Overlay", "Data", "menu overlay")]
    return G.component_definition(acts, children, "00000000")


def test_text_definition():
    """TEST tab, variant 4: a "Text" label inside a component (its "Data" is remapped by the instance)."""
    child = G.entry("text", "Label", label_data("Text", TEXT, 34, REG, "left verticallyCentred", "HELLO 4"),
                    bounds(0, 0, TEST_BOX_W, TEST_ROW_H), "No", "Show", "Always")
    return G.component_definition([], [child], "00000000")


def _knob_defs():
    out = {}
    for name, geo, tag, overlay in (("plKnobL", KNOB_L, "l_uni", "knob overlay"), ("plKnobLBi", KNOB_L, "l_bi", "knob overlay bipolar"),
                                    ("plKnobLC", KNOB_LC, "l_uni", "knob overlay"),
                                    ("plKnobS", KNOB_S, "s_uni", "knob overlay"), ("plKnobSBi", KNOB_S, "s_bi", "knob overlay bipolar"),
                                    ("plKnobSMenu", KNOB_S, "s_uni", "menu overlay"), ("plKnobLMenu", KNOB_L, "l_uni", "menu overlay"),
                                    ("plKnobLRev", KNOB_L, "l_rev", "knob overlay"), ("plKnobSRev", KNOB_S, "s_rev", "knob overlay"),
                                    ("plKnobLPos", KNOB_L, "l_pos", "knob overlay"), ("plKnobSPos", KNOB_S, "s_pos", "knob overlay")):
        out[name] = (lambda g=geo, t=tag, o=overlay: knob_definition(g, "knob_%s.png" % t, o))
        out[name + "U"] = (lambda g=geo, t=tag, o=overlay: knob_definition(g, "knob_%s_off.png" % t, o, VALUE_OFF))
    return out


def _button_defs():
    out = {}
    for tone, img in TONE_IMAGE.items():
        sfx = {"on": "", "monitor": "M", "neutral": "N"}[tone]
        half = img.replace("wide", "half")
        out["plButton" + sfx] = (lambda i=img: button_definition(268, i))
        out["plButtonC" + sfx] = (lambda i=img: button_definition(268, i, BTN_YC))
        out["plButtonHalf" + sfx] = (lambda i=half: half_button_definition(BTN_Y, True, i))
        out["plButtonHalfC" + sfx] = (lambda i=half: half_button_definition(BTN_YC, True, i))
        out["plButtonHalfR" + sfx] = (lambda i=half: half_button_definition(BTN_Y, False, i))
        out["plButtonHalfCR" + sfx] = (lambda i=half: half_button_definition(BTN_YC, False, i))
    for name in list(out):     # unpowered: every tone lights "armed"
        b = name
        if b.startswith("plButtonHalf"):
            y = BTN_YC if b[12:].startswith("C") else BTN_Y
            out[b + "U"] = (lambda y=y, q=("R" not in b[12:]): half_button_definition(y, q, "half", True))
        else:
            y = BTN_YC if b.startswith("plButtonC") else BTN_Y
            out[b + "U"] = (lambda y=y: button_definition(268, "wide", y, True, True))
    return out


DEFINITIONS = {
    "plButtonPush": lambda: button_definition(268, "push", BTN_YC),
    "plPushHalf": push_half_definition,
    "plPower": power_definition,
    "plPowerU": lambda: power_definition(armed=True),
    "plMeters": meters_definition,
    "plClear": clear_definition,
    "plTestText": test_text_definition,
}
DEFINITIONS.update(_knob_defs())
DEFINITIONS.update(_button_defs())


def use_grid(rows):
    """The panel grid. 4 rows (Punchline, Patina): a large knob over three 92 px rows. 3 rows (the Auxiox
    suite, 2026-11-28): a large knob over two 137 px rows, larger knobs (120 and
    76 px), captions and switches, and the fourth Q-Link row (knobs 1-4) left free. Call it before
    building; the geometry dicts change in place, so every definition follows."""
    global GRID_ROWS, BTN_Y, BTN_H, BTN_YC, CAP_Y, CAP_SIZE, BTN_TEXT
    if rows == 3:
        slots_y, slots_h, large, small = [0, 138, 275], [138, 137, 137], 138, 137
        BTN_H, CAP_Y, CAP_SIZE, BTN_TEXT = 52, 24, 16, 17
        BTN_Y = CAP_Y + 26 + 8                    # under the caption; caption and switch centred in the row
        KNOB_L.update(size=(300, large), knob=(12, 9, 120), value=(140, 58, 160, 52, 46, REG), cap=30)
        KNOB_LC.update(size=(300, large), knob=(12, 9, 120), value=(140, 60, 160, 48, 38, REG), cap=30)
        KNOB_S.update(size=(300, small), knob=(20, 30, 76), value=(106, 60, 194, 44, 34, REG), cap=34)
    elif rows == 4:
        slots_y, slots_h, large, small = [0, 136, 228, 320], [136, 92, 92, 92], 136, 92
        BTN_H, CAP_Y, CAP_SIZE, BTN_TEXT, BTN_Y = 46, 8, 15, 16, 36
        KNOB_L.update(size=(300, large), knob=(18, 12, 112), value=(141, 54, 159, 52, 46, REG), cap=28)
        KNOB_LC.update(size=(300, large), knob=(18, 12, 112), value=(141, 56, 159, 48, 38, REG), cap=28)
        KNOB_S.update(size=(300, small), knob=(24, 16, 60), value=(95, 42, 205, 40, 34, REG), cap=16)
    else:
        raise SystemExit("make_skin: use_grid takes 3 or 4 rows, not %r" % rows)
    GRID_ROWS = rows
    BTN_YC = (small - BTN_H) // 2                 # a switch without a caption: centred in its row
    SLOT_Y[:], SLOT_H[:] = slots_y, slots_h
    for k in ROW_H:
        ROW_H[k] = large if k.startswith("knobL") else small
    DEFINITIONS.update(_knob_defs())              # rebuilt: the armed button twins bind their row offset
    DEFINITIONS.update(_button_defs())


# Colour families (2026-11-28): each suite plugin owns one family for its marble,
# titles, emblems and header, and its modules are shades of it, so you know the plugin at a glance and the
# module by its shade. Violet (on) and magenta (monitor) stay outside every family.
FAMILIES = {
    "AZOTH": {"main": "VERDIGRIS", "deep": (14, 46, 38),            # verdigris: the alchemist's metals
              "modules": {"SHAPER": "AZ_LIME", "HARMONICS": "VERDIGRIS", "OUTS": "AZ_MINT"}},
    "CALCINATOR": {"main": "CA_CINDER", "deep": (58, 20, 12),        # ember to ash: burning down to ash
                   "modules": {"DISTORT": "CA_EMBER", "CONSOLE": "CA_FLAME", "TAPE": "CA_RUST", "VINYL": "CA_ASH"}},
    "ATHANOR": {"main": "AT_VIOLET", "deep": (24, 10, 44),           # dusk furnace: violet, the suite's purple plugin
                "modules": {"SLAP": "AT_PERIWINKLE", "DELAY": "AT_LAVENDER", "PLATE": "AT_INDIGO", "ROOM": "AT_PLUM"}},
    "ADEPT": {"main": "AD_GOLD", "deep": (30, 28, 26),               # gold on charcoal: the finished work
              "modules": {"FILTER": "AD_CREAM", "EQ": "AD_GOLD", "COMP": "AD_BRASS", "ENHANCE": "AD_PALE", "LIMIT": "AD_BRONZE"}},
}
HUES.update({
    "AZ_LIME": ((166, 217, 58, 255), (214, 242, 150, 255)), "VERDIGRIS": ((60, 196, 142, 255), (160, 232, 200, 255)),
    "AZ_MINT": ((63, 217, 196, 255), (166, 240, 230, 255)),
    "CA_EMBER": ((255, 80, 56, 255), (255, 170, 150, 255)), "CA_FLAME": ((255, 138, 44, 255), (255, 196, 140, 255)),
    "CA_RUST": ((198, 84, 40, 255), (236, 162, 122, 255)), "CA_ASH": ((168, 120, 96, 255), (222, 194, 178, 255)),
    "AT_AQUA": ((44, 198, 230, 255), (150, 228, 244, 255)), "AT_SKY": ((62, 156, 242, 255), (160, 204, 250, 255)),
    "AT_COBALT": ((74, 114, 230, 255), (166, 186, 246, 255)), "AT_STEEL": ((90, 134, 184, 255), (180, 204, 228, 255)),
    "AD_CREAM": ((232, 222, 196, 255), (248, 242, 226, 255)), "AD_GOLD": ((240, 200, 64, 255), (250, 228, 150, 255)),
    "AD_BRASS": ((218, 176, 60, 255), (240, 214, 140, 255)), "AD_PALE": ((246, 226, 132, 255), (252, 242, 196, 255)),
    "AD_BRONZE": ((196, 150, 58, 255), (234, 206, 140, 255)),
    "AT_VIOLET": ((160, 32, 240, 255), (205, 150, 255, 255)), "AT_ORCHID": ((222, 128, 240, 255), (242, 196, 250, 255)),
    "AT_LAVENDER": ((178, 146, 250, 255), (218, 200, 254, 255)), "AT_INDIGO": ((124, 104, 248, 255), (186, 176, 254, 255)),
    "AT_PLUM": ((188, 108, 196, 255), (226, 180, 232, 255)),
    # critique 8: SLAP in a cool periwinkle, apart from the violet accent and the monitor pink; Calcinator's accent
    # a redder cinder (hue 12) clear of the MPC's orange Q-Link frame (hue 30)
    "AT_PERIWINKLE": ((124, 156, 255, 255), (190, 206, 255, 255)),
    "CA_CINDER": ((250, 86, 44, 255), (255, 170, 136, 255)),
})
MARBLE_SEED.update({"AZ_LIME": 3, "VERDIGRIS": 31, "AZ_MINT": 11, "CA_EMBER": 8, "CA_FLAME": 21, "CA_RUST": 37,
                    "CA_ASH": 43, "AT_AQUA": 17, "AT_SKY": 47, "AT_COBALT": 29, "AT_STEEL": 53, "AD_CREAM": 13,
                    "AD_GOLD": 59, "AD_BRASS": 61, "AD_PALE": 67, "AD_BRONZE": 71, "AT_VIOLET": 5, "AT_ORCHID": 73,
                    "AT_LAVENDER": 79, "AT_INDIGO": 83, "AT_PLUM": 89, "AT_PERIWINKLE": 97, "CA_CINDER": 101})
MAIN_HUE = "VIOLET"      # a page that is no module's (MAIN): the brand's violet marble, or the plugin's family
DEEP_BAND = (46, 16, 92)  # the marble's deep band: deep violet, or the family's own deep tone
FAMILY = None


def use_family(name):
    """Paints a suite plugin in its colour family: its modules take the family's shades, MAIN takes the
    family's main hue, and the marble's deep band is the family's own instead of deep violet."""
    global MAIN_HUE, DEEP_BAND, FAMILY
    fam = FAMILIES[name]
    FAMILY = name
    MODULE_HUE.update(fam["modules"])
    MAIN_HUE, DEEP_BAND = fam["main"], fam["deep"]
    _ART.clear()
SEG_SPECS = {}       # segment definition name -> (n, active, unpowered, order, monitor), registered by definition_for


def definition(name):
    """A component definition by name, including the per-instance families (chain blocks, segments)."""
    if name in DEFINITIONS:
        return DEFINITIONS[name]()
    if name.startswith("plChain"):
        armed = name.endswith("A")
        i = int(name[7:-1] if armed else name[7:])
        _x, _y, w, h = chain_boxes(len(CHAIN))[i]
        return chain_definition(i, w, h, armed)
    if name in SEG_SPECS:
        n, active, unpowered, order, monitor = SEG_SPECS[name]
        return seg_definition(n, active, unpowered, order, monitor)
    raise SystemExit("make_skin: unknown component definition %r" % name)


def seg_name(param, opts, unpowered=False):
    """The segment definition for a control: plSeg<n>[a<active>][o<order>][M][U], registered in SEG_SPECS."""
    n = len(CHOICES[param])
    active = tuple(opts.get("active", ()))
    order = tuple(opts.get("order") or range(n))
    monitor = bool(opts.get("monitor"))
    name = "plSeg%d" % n
    if active:
        name += "a" + "".join(str(i) for i in active) + ("M" if monitor else "")
    if order != tuple(range(n)):
        name += "o" + "".join(str(i) for i in order)
    if unpowered:
        name = "plSeg%d" % n + ("o" + "".join(str(i) for i in order) if order != tuple(range(n)) else "") + "U"
    SEG_SPECS[name] = (n, () if unpowered else active, unpowered, order, monitor)
    return name


def definition_for(kind, param, opts):
    if kind in ("knobL", "knobS"):
        if kind == "knobL" and opts.get("compact"):
            return "plKnobLC"
        if opts.get("reverse"):      # the ring fills down from the top: empty at an Off maximum (HIGH CUT)
            return "plKnobLRev" if kind == "knobL" else "plKnobSRev"
        if opts.get("position"):     # one dot at the value, never empty: a control that acts at every setting (CEILING)
            return "plKnobLPos" if kind == "knobL" else "plKnobSPos"
        if PIXEL and opts.get("bipolar") and param not in BIPOLAR_OFF_CENTRE:
            d = PARAM_DEFAULT.get(param)
            if d is not None and abs(d - 0.5) > 0.01:     # critique 13: a centred ring on an off-centre range put DRIVE's
                raise SystemExit("make_skin: %r has a bipolar ring, but its default (%.3f) is not the centre of its range: "
                                 "its zero mark would sit off its neutral value. Use a plain, reverse or position ring, or "
                                 "add it to BIPOLAR_OFF_CENTRE if its centre really is neutral" % (param, d))   # zero at -4 dB
        return ("plKnobL" if kind == "knobL" else "plKnobS") + ("Bi" if opts.get("bipolar") else "")
    if kind == "knobSMenu":
        return "plKnobSMenu"
    if kind == "knobLMenu":
        return "plKnobLMenu"
    if kind == "push":
        return "plButtonPush"
    if kind == "seg":
        return seg_name(param, opts)
    if kind == "button":
        return ("plButton" if opts.get("caption") else "plButtonC") + tone_suffix(opts)
    raise SystemExit("unknown control kind %r" % kind)


def tone_suffix(opts):
    return {"on": "", "monitor": "M", "neutral": "N"}[opts.get("tone") or "on"]


def unpowered_name(defname, param, opts):
    """The switched-off twin of a control's definition, or None (push buttons have no lasting state)."""
    if defname == "plButtonPush":
        return None
    if defname.startswith("plSeg"):
        return seg_name(param, opts, unpowered=True)
    if defname.startswith("plButton"):
        base = defname
        for sfx in ("M", "N"):
            if base.endswith(sfx):
                base = base[:-1]
        return base + "U"
    return defname + "U"


# --------------------------------------------------------------------------------------------
# Tabs
# --------------------------------------------------------------------------------------------
class Scene:
    """Collects a tab's entries: text and labels first (drawn underneath, never in the way of a
    touch), then controls and displays. Fixed text is never a Label (the MPC does not draw "Text"
    labels): it is baked into the tab background, or, when it has a visibility handle, into its
    own image that carries the handle. Also records draw operations for --preview."""

    def __init__(self, slug):
        self.slug = slug
        self.labels, self.items = [], []
        self.ops_labels, self.ops_items = [], []
        self.used_defs = []
        self.baked = []          # (text, box, em, colour, style, just, glow): drawn into bg_<slug>.png
        self.decor = []          # background drawing operations: ("window" | "vline" | "shape", rect)
        self.motion_checks = []  # (strip, box, the still under it): checked against the finished page
        self.crop_plan = {}      # the pixel look's window plan (plan_windows)
        self.covers = {}         # image name -> box: a patch of the finished page saved as that image (render_background)
        self.plates = {}         # column -> its module's (base, light): the panel's header plate (the 8-bit chrome)
        self.windows = []        # value-window images for controls that can be hidden
        self.text_images = []    # (file, text, (w, h), em, colour, style, just)
        self.emblems = set()     # (module, size): emblem images this tab uses
        self.marked = set()      # modules whose emblem this tab already shows in an art window
        self.held, self.held_ops = [], []   # drawn over the panel's switched-off cover (see above_veil)
        self.strip_power = None  # while the live strip is built: its module's power (read-outs get a dim twin)
        self.strip_dims = []     # the dim twins, drawn over the strip's cover

    @contextlib.contextmanager
    def above_veil(self):
        """Entries made inside go over the panel's switched-off cover instead of under it (released by
        release_held() after the covers). The Dim-Once rule (critique 5): a grey twin or a stand-in is
        already dimmed, so the cover must not dim it a second time."""
        saved = (self.labels, self.ops_labels)
        self.labels, self.ops_labels = self.held, self.held_ops
        try:
            yield
        finally:
            self.labels, self.ops_labels = saved

    def release_held(self):
        self.labels += self.held
        self.ops_labels += self.held_ops
        self.held, self.held_ops = [], []

    @property
    def entries(self):
        return self.labels + self.items

    @property
    def ops(self):
        return self.ops_labels + self.ops_items

    def text(self, name, text, x, y, w, h, size, colour, style=REG, just="left verticallyCentred", visible=None,
             own_image=False, glow=False, underline=None, fit=False, underline_w=28):
        """Fixed text in the box (x, y, w, h), `size` = em size in pixels. own_image=True gives it its own
        image entry even when it is always visible (panel titles: they belong to the Q-Link group).
        glow=True (background text only) puts a soft accent glow behind it. underline = an ARGB colour:
        a 28 x 3 px bar along the image's bottom (panel titles). fit=True shrinks the text to the box."""
        if fit:     # left-aligned text needs no margin on its right (a title's "PRE EQ · BELL · OUT" fills its box)
            size, style = fit_face(text, size, style, w, pad=0 if just.startswith("left") else 4)
        if visible is None and not own_image and underline is None:
            self.baked.append((text, (x, y, w, h), size, colour, style, just, glow))
            return
        fname = "txt_%s_%02d.png" % (self.slug, len(self.text_images) + 1)
        self.text_images.append((fname, text, (w, h), size, colour, style, just, (underline, underline_w) if underline else None))
        img = G.obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", fname))
        if isinstance(visible, (list, tuple)):
            visible = [v for v in visible if v] or None
        inv = (list(visible) if isinstance(visible, list) else [visible]) if visible else None
        self.labels.append(G.entry(name, "Image", img, bounds(x, y, w, h), "No", "Show", "Always", invalidating=inv))
        self.ops_labels.append(("textimg", fname, (x, y), visible))

    def image(self, name, fname, x, y, w, h, visible=None):
        """A fixed image (a ghost knob, an emblem) under the controls, shown while `visible` holds
        (one IndexedEnabling handle or a list of them)."""
        if isinstance(visible, (list, tuple)):
            visible = [v for v in visible if v] or None
        inv = (list(visible) if isinstance(visible, list) else [visible]) if visible else None
        img = G.obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", fname))
        self.labels.append(G.entry(name, "Image", img, bounds(x, y, w, h), "No", "Show", "Always", invalidating=inv))
        self.ops_labels.append(("textimg", fname, (x, y), visible))

    def anim(self, name, image, frames, box, visible=(), param="Meters", animated=True):
        """A character's animation strip, among the labels (under a module's cover). It shows the frame
        `param` selects: the MPC One ignores `animated` (2026-11-28), so a plugin that steps a frame clock
        (an "Anim" display parameter) names it as `param` with animated=False; the older builds keep
        `animated` with Meters, and show one still frame."""
        visible = [v for v in visible if v]
        pairs = [("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image),
                 ("numFrames", frames), ("handleName", handle(param))]
        if animated:
            pairs.append(("animated", True))
        data = G.obj(*pairs)
        self.labels.append(G.entry(name, "Image", data, bounds(*box), "No", "Show", "Always", invalidating=visible or None))
        self.ops_labels.append(("anim", image, frames, box, tuple(visible)))

    def strip_under(self, name, image, param, frames, box, visible=()):
        """A film strip that belongs to the panel's drawing (a control's glyph): among the labels, so
        it sits under the switched-off cover and never takes a touch."""
        visible = [v for v in visible if v]
        data = G.obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image),
                     ("numFrames", frames), ("handleName", handle(param)))
        self.labels.append(G.entry(name, "Image", data, bounds(*box), "No", "Show", "Always", invalidating=visible or None))
        self.ops_labels.append(("strip", image, param, frames, box, tuple(visible)))

    def value_text(self, name, param, x, y, w, h, size, style=REG, just="left verticallyCentred", colour=TEXT, visible=None):
        """A live read-out. Inside the live strip of a module with a power switch: cream while the module
        is on, and a Text Dim twin over the strip's cover while it is off (release_strip_dims)."""
        if self.strip_power and visible is None:
            self.value_text(name, param, x, y, w, h, size, style, just, colour, [power_vis(self.strip_power, True)])
            self.strip_dims.append((name + " off", param, x, y, w, h, size, style, just, VALUE_OFF,
                                    [power_vis(self.strip_power, False)]))
            return
        if isinstance(visible, (list, tuple)):
            visible = [v for v in visible if v] or None
        inv = (list(visible) if isinstance(visible, list) else [visible]) if visible else None
        self.labels.append(G.entry(name, "Label", label_data("Value", colour, size, style, just, handle_name=handle(param)),
                                   bounds(x, y, w, h), "No", "Show", "Always", invalidating=inv))
        self.ops_labels.append(("value", param, (x, y, w, h), size, style, just, colour, visible))

    def release_strip_dims(self):
        dims, self.strip_dims = self.strip_dims, []
        for args in dims:
            self.value_text(*args)

    def window(self, rect, visible=None):
        """A value window behind a knob's read-out: in the background, or (for a control that can be hidden)
        an image entry that hides with it."""
        if visible is None:
            self.decor.append(("window", rect))
            return
        x, y, w, h = rect
        fname = "win_%dx%d.png" % (w, h)
        if fname not in self.windows:
            self.windows.append(fname)
        img = G.obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", fname))
        self.labels.append(G.entry("window %d %d" % (x, y), "Image", img, bounds(*rect), "No", "Show", "Always",
                                   invalidating=[visible]))
        self.ops_labels.append(("textimg", fname, (x, y), visible))

    def strip(self, name, image, param, frames, box, visible=()):
        """A film-strip image whose frame follows `param` (a display the plugin writes, or a control)."""
        data = G.obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image),
                     ("numFrames", frames), ("handleName", handle(param)))
        self.items.append(G.entry(name, "Image", data, bounds(*box), "No", "Show", "Always",
                                  invalidating=list(visible) or None))
        self.ops_items.append(("strip", image, param, frames, box, tuple(visible)))

    def instance(self, defname, param, x, y, w, h, visible=None, handle_name=None):
        """A component instance; handle_name overrides the parameter handle (e.g. ResetOnGestureEnd/...).
        visible: one IndexedEnabling handle or a list of them (all must hold)."""
        if defname not in self.used_defs:
            self.used_defs.append(defname)
        if isinstance(visible, (list, tuple)):
            visible = [v for v in visible if v] or None
        inv = (list(visible) if isinstance(visible, list) else [visible]) if visible else None
        self.items.append(G.entry(param, defname, G.obj(("version", 1), ("handleName", "Data")), bounds(x, y, w, h),
                                  "Yes", "Hide", "Always", remap=[("Data", handle_name or handle(param))], invalidating=inv))
        self.ops_items.append(("instance", defname, param, (x, y, w, h), visible))

    def item(self, entry, op):
        self.items.append(entry)
        self.ops_items.append(op)


def visible_handle(vis):
    if not vis:
        return None
    param, index = vis
    return "IndexedEnabling/%d/%d/%s" % (index, len(CHOICES[param]), handle(param))


def meter_data(level, hold):
    """The MPC's Meter widget, version 3, every key in the documented order (a Meter written any other
    way has blanked whole pages on some MPCs)."""
    return G.obj(("version", 3), ("direction", "Right"), ("invert", False), ("inactiveImage", "io_off.png"),
                 ("peakImage", "io_lit.png"), ("rmsImage", "io_lit.png"), ("peakHandle", handle(level)),
                 ("rmsHandle", handle(level)), ("peakHoldHandle", handle(hold)), ("peakHoldSize", 2),
                 ("peakHoldColour", "fff4ecdb"))


MONITOR_TAG = (606, 15, 172, 30)     # the header's monitor tag (x, y, w, h): "VINYL LISTEN +2"
CLEAR_BOX = (606, 8, 172, 44)        # its tap-to-clear button: a full 44 px touch target around it
PAGE_ROW_END, PAGE_ROW_GAP = 594, 22  # the page row ends before the monitor tag
PAGE_EM = 22


def module_of(tab):
    """A page's module name, from the signal chain (its power switch), or None."""
    for c in CHAIN:
        if c[1] == tab.get("power"):
            return c[0]
    return None


def module_of_power(power):
    for c in CHAIN:
        if c[1] == power:
            return c[0]
    return None


def hue_of(module):
    """A module's (base, light) colours; cream for a page or panel that is no module's (MAIN)."""
    return HUES[MODULE_HUE.get(module or "", "CREAM")]


def hue_name(module):
    return MODULE_HUE.get(module or "", MAIN_HUE)


def panel_module(tab, panel):
    """The module a panel belongs to: its own power switch's, else the page's."""
    return module_of_power(panel.get("power")) if panel.get("power") else module_of(tab)


_ART = {}


def page_art(hue, window=False):
    """The page's marble in a hue's colours (cached: every page of a module shares one). window=True: the
    same pour for the art windows, leaning on the hue's base and shade instead of its pale light band, so a
    window smoked down to WINDOW_MEAN stays coloured (critique 7)."""
    if PIXEL:                    # the pixel look: every page of the plugin stands in its world
        key = ("PIXEL", FAMILY)
        if key not in _ART:
            _ART[key] = pixel_art.enlarge(pixel_art.scene(FAMILY, SCREEN_W // pixel_art.PX, SCREEN_H // pixel_art.PX))
        return _ART[key].copy()
    key = (hue, window)
    if key not in _ART:
        base, light = HUES[hue]
        # The module's own hue owns its art (about 78 %): ink, deep violet, its shade, its base, its light.
        bands = [INK[:3], DEEP_BAND, art._mix(base, INK, 0.5)[:3], base[:3], light[:3]]
        weights = [0.10, 0.12, 0.22, 0.40, 0.16] if window else [0.10, 0.12, 0.13, 0.40, 0.25]
        if hue == "VIOLET":
            bands = [INK[:3], (40, 14, 84), (96, 30, 184), (150, 60, 236), (190, 122, 250), (232, 150, 236)]
            weights = None
        elif hue == "CREAM":     # FILTER: warm cream over umber (critique 7: the shade band mixed to grey)
            bands = [INK[:3], (58, 30, 22), (122, 76, 42), (186, 138, 88), light[:3]]
        bands[-1] = art._mix(bands[-1], CREAM[:3], 0.22)          # the light band leans toward cream
        img = art.marble(SCREEN_W, SCREEN_H, bands, MARBLE_SEED[hue], edge=(40, 18, 56), weights=weights)
        _ART[key] = art.print_grain(img)
    return _ART[key].copy()


def page_row(tab):
    """The header's "where am I": [(text, kind)] with kind "cur" (this page), "page" (another page of
    this key) or "lead" (a module name before its pages, when the pages do not start with it):
    "ECHO ›  SLAP  PLATE", "TAPE  ECHO ›  SLAP  PLATE"."""
    key = tab.get("key", tab["name"])
    pages = tab.get("pages")
    if not pages:
        return [(key, "cur")]
    row, last = [], None
    for i, (short, module) in enumerate(pages):
        if module and module != last and module != short and not module.startswith(short):   # "DIST" is DISTORT itself
            row.append((module + " ›", "lead"))
        row.append((short, "cur" if i == tab["fn"][1] else "page"))
        last = module
    return row


def row_width(row, em=PAGE_EM, gap=PAGE_ROW_GAP, style=EMPH):
    return sum(measure(t, em, style) + 2 for t, _k in row) + gap * (len(row) - 1)


_PAGE_STYLE = []


def page_style():
    """The page row's face: the pixel face while every page row of the plugin fits in it (at the smallest size and
    gap), else Titillium for all of them, so a plugin never changes faces from page to page (Calcinator's five DISTORT
    pages need about 384 px in Silkscreen; its header has about 270)."""
    if not _PAGE_STYLE:
        fits = all(page_row_x(EMPH) + row_width(page_row(t), 16, 12) <= PAGE_ROW_END for t in TABS if not t.get("test"))
        _PAGE_STYLE.append(EMPH if fits or not RETRO else PLAIN)
    return _PAGE_STYLE[0]


MARK_MAX = 200                       # the 8-bit wordmark's plate at most (px): a longer name takes the 2 px badge


def wordmark_em():
    """The wordmark's size: 28 (in the 8-bit chrome, Press Start 2P at 3 px pixels) while its plate stays within
    MARK_MAX, else 18 (the face at 2 px pixels: CALCINATOR)."""
    if RETRO and measure(WORDMARK, 28, "Bold") + 30 > MARK_MAX:
        return 18
    return 28


PLATE = (16, 10, 40)                 # the wordmark's cream nameplate: x, y, height (its width follows the name)


def plate_width():
    return int(measure(WORDMARK, wordmark_em(), "Bold")) + 30


def page_row_x(style=None):
    """The page row starts after the nameplate and AUXIOX (in the page row's face: page_style)."""
    maker_end = PLATE[0] + plate_width() + 12 + measure("AUXIOX", 16, style or page_style())
    return int(maker_end + 34)


def build_header(scene, tab, meter):
    """Wordmark and maker; where you are (the key's name, or its pages with the current one lit and
    underlined, led by the module's name where the pages do not start with it); the monitor tag (tap
    to clear); IN / OUT meters; the Meters switch; the module's power switch, which names its module."""
    px_, py_, ph_ = PLATE
    pw_ = plate_width()
    scene.decor.append(("plate", (px_, py_, pw_, ph_)))
    scene.text("brand", WORDMARK, px_, py_, pw_, ph_, wordmark_em(), argb(INK), "Bold", "horizontallyCentred verticallyCentred")
    scene.text("maker", "AUXIOX", px_ + pw_ + 12, 20, 90, 26, 16, ACCENT_LIGHT, page_style())
    row = page_row(tab)
    x0 = page_row_x()
    em = PAGE_EM
    ps = page_style()
    while em > 16 and x0 + row_width(row, em, style=ps) > PAGE_ROW_END:
        em -= 1
    gap = PAGE_ROW_GAP
    while gap > 12 and x0 + row_width(row, em, gap, ps) > PAGE_ROW_END:   # five pages on one key (Calcinator's DISTORT,
        gap -= 1                                                           # critique 9): the names closer, never smaller
    if x0 + row_width(row, em, gap, ps) > PAGE_ROW_END:
        print("make_skin: WARNING: page row of %s is %d px too wide" % (tab["name"], x0 + row_width(row, em, gap, ps) - PAGE_ROW_END))
    x = x0
    for i, (name, kind) in enumerate(row):
        w = int(measure(name, em, ps)) + 2
        if kind == "cur" and len(row) > 1:      # the current page of several: lit and underlined, also while off
            scene.text("page %d" % i, name, x, 12, w + 4, 38, em, TEXT, ps, underline=ACCENT_LIGHT, underline_w=w)
        else:
            scene.text("page %d" % i, name, x, 12, w + 4, 36, em, TEXT if kind == "cur" else (MUTED if kind == "lead" else DIM), ps)
        x += w + gap
    if "Monitor" in PARAMS and MONITOR_SOURCES:
        n = len(MONITOR_SOURCES)
        scene.strip("monitor tag", "monitor_tag.png", "Monitor", 1 + n * n, MONITOR_TAG)
        if "Monitor Off" in PARAMS:
            scene.instance("plClear", "Monitor Off", *CLEAR_BOX, handle_name="ResetOnGestureEnd/%s" % handle("Monitor Off"))
    if meter:
        for cap, (x, y, w, h, level, hold) in IO_METERS.items():
            lw = 40 if RETRO else 32     # 8-bit: OUT is 34 px in Silkscreen (it had gone Titillium beside a pixel IN)
            scene.text("io " + cap, cap, x - 4 - lw, y - 5, lw, h + 10, SCALE_EM, DIM, EMPH, "right verticallyCentred")
            scene.item(G.entry("meter " + cap, "Meter", meter_data(level, hold), bounds(x, y, w, h), "No", "Show", "Always"),
                       ("meter", (x, y, w, h), level, hold))
        bx, by, bw, bh = METERS_BTN
        scene.image("meters fill", "mtr_fill.png", bx, by, bw, bh, on_vis("Meters"))   # lit fill under the caption
        scene.text("meters caption", "METERS", bx + 26, by, bw - 30, bh, 13, TEXT, EMPH, "horizontallyCentred verticallyCentred",
                   own_image=True)
        scene.instance("plMeters", "Meters", bx, by, bw, bh)
    if tab.get("power"):     # tab "switch": a page whose own switch is a section's (Calcinator's DIST EQ: EQ IN, critique 8)
        scene.instance("plPower", tab.get("switch", tab["power"]), SCREEN_W - 16 - POWER[0], 8, POWER[0], POWER[1])


def punch_x(db):
    """x of `db` on the punch meter (tab coordinates)."""
    bx, _by, bw, _bh = PUNCH_BAR
    return int(round(bx + 1 + (db + METER_SHOWN_DB) / (2.0 * METER_SHOWN_DB) * (bw - 2)))


def build_shaper_strip(scene, meter):
    x, y, w, h = STRIP
    sx, sy, sw, sh = SHAPE_BOX
    # Shape picture: the plain hit is in the background; the shaped one follows Attack / Sustain and
    # their shapes, while the SHAPER is on.
    scene.text("shape caption", "SHAPE", sx, y + 4, 160, 20, 13, MUTED, EMPH)
    scene.decor.append(("shape", SHAPE_BOX))
    on = "IndexedEnabling/1/2/%s" % handle("Shaper")
    for s in range(3):
        scene.strip("shape att %d" % s, "shape_att_%d.png" % s, "Attack", SHAPE_FRAMES, (sx, sy, SHAPE_SPLIT, sh),
                    [visible_handle(("Att Shape", s)), on])
        scene.strip("shape sus %d" % s, "shape_sus_%d.png" % s, "Sustain", SHAPE_FRAMES,
                    (sx + SHAPE_SPLIT, sy, sw - SHAPE_SPLIT, sh), [visible_handle(("Sus Shape", s)), on])
    scene.decor.append(("vline", (x + 440, y + 10, 1, h - 20)))
    if not meter:
        return
    # Hit light, punch value, punch meter with its peak marker.
    lx, ly, lw, lh = HIT_LED
    scene.strip("hit", "hit_led.png", "Hit", HIT_FRAMES, HIT_LED)
    scene.text("hit caption", "HIT", lx - 4, ly + lh + 2, lw + 8, 18, SCALE_EM, DIM, EMPH, "horizontallyCentred verticallyCentred")
    scene.text("punch caption", "GAIN", 532, y + 4, 150, 20, 13, MUTED, EMPH)
    scene.value_text("punch value", "Gain Meter", 532 - LABEL_INSET, y + 26, 170, 46, 42, EMPH)
    bx, by, bw, bh = PUNCH_BAR
    scene.text("cut", "CUT", bx, y + 4, 120, 20, SCALE_EM, DIM, EMPH)
    scene.text("boost", "BOOST", bx + bw - 120, y + 4, 120, 20, SCALE_EM, DIM, EMPH, "right verticallyCentred")
    for db in range(-24, 25, 6):
        scene.text("db %d" % db, "0" if db == 0 else "%+d" % db, punch_x(db) - 24, by + bh + 4, 48, 18, 12,
                   MUTED if db == 0 else DIM, EMPH if db == 0 else REG, "horizontallyCentred verticallyCentred")
    scene.strip("punch", "punch_meter.png", "Gain Meter", METER_FRAMES, PUNCH_BAR)
    scene.strip("punch hold", "punch_hold.png", "Gain Hold", METER_FRAMES, PUNCH_BAR)


def activity_cell(scene, col, cap, param, frames, kind, scale=None, image=None):
    """One live cell above a panel: caption, value read-out, segmented bar with its scale."""
    x, y, w, h = STRIP
    px = PANEL_X[col]
    if col > 0:
        scene.decor.append(("vline", (px - 8, y + 10, 1, h - 20)))
    scene.text("act %d" % col, cap, px + 16, y + 6, 160, 20, 13, MUTED, EMPH)
    scene.value_text("act value %d" % col, param, px + 130, y + 2, 154 + LABEL_INSET, 30, 26, EMPH, "right verticallyCentred")
    ax, ay, aw, ah = ACT_BAR
    scene.strip("act bar %d" % col, image or "act_%s_%d.png" % (kind, frames), param, frames, (px + ax, ay, aw, ah))
    lo, hi = scale or (("-60", "0 dB") if kind == "level" else ("0", "-%s dB" % ("6" if frames == 25 else "24")))
    scene.text("act lo %d" % col, lo, px + ax, ay + ah + 2, 60, 18, SCALE_EM, DIM, EMPH)
    scene.text("act hi %d" % col, hi, px + ax + aw - 60, ay + ah + 2, 60, 18, SCALE_EM, DIM, EMPH, "right verticallyCentred")


def strip_text(scene, tab):
    """A skin built without live displays (--no-meter): the strip shows the signal chain instead."""
    build_chain_strip(scene, tab, False)


def build_activity_strip(scene, tab, meter):
    if not meter:
        strip_text(scene, tab)
        return
    for col, (cap, param, frames, kind) in enumerate(ACTIVITY):
        activity_cell(scene, col, cap, param, frames, kind)


ECHO_CLIP = ("ECHO CLIP", "Echo Clip", 49, "gr")


def echo_line(tab):
    """The echo strip's first cell: (caption, time read-out, feedback control) of the line the page shows,
    or None for the clipper there. tab["echo"] = {"line": ..., "cells": [...]} (Athanor); default: ECHO's."""
    return (tab.get("echo") or {}).get("line", ("DELAY", "Echo Time", "Slap Fbk"))


def echo_cells(tab):
    """The echo strip's other three cells: (caption, parameter, frames, kind)."""
    return (tab.get("echo") or {}).get("cells") or [c for c in ECHO_ACT if c]


def build_echo_strip(scene, tab, meter):
    """ECHO: the delay time in use (the synced value when Sync is on) over the repeats picture,
    which follows Feedback; then the slap, plate and clipper activity. Athanor names its own line and
    cells per page (echo_line / echo_cells): each line's time and repeats, the three lines' levels."""
    if not meter:
        strip_text(scene, tab)
        return
    x, y, w, h = STRIP
    px = PANEL_X[0]
    line = echo_line(tab)
    if line is None:
        clip = (tab.get("echo") or {}).get("clip")      # Athanor names its clipper OUT CLIP (critique 8)
        activity_cell(scene, 0, *((clip,) + ECHO_CLIP[1:] if clip else ECHO_CLIP))
    else:
        cap, time_param, fb_param = line
        scene.text("delay cap", cap, px + 16, y + 6, 160, 20, 13, MUTED, EMPH)
        scene.value_text("delay value", time_param, px + 130, y + 2, 154 + LABEL_INSET, 30, 26, EMPH, "right verticallyCentred")
        rx, ry, rw, rh = REPEATS
        box = (px + rx, ry, rw, rh)
        pw = tab.get("power")
        if pw:     # bound to a control, not a meter, so it keeps its shape while ECHO is off: violet on, a grey twin off
            scene.strip("repeats", "repeats.png", fb_param, REPEAT_FRAMES, box, [power_vis(pw, True)])
            scene.strip("repeats off", "repeats_off.png", fb_param, REPEAT_FRAMES, box, [power_vis(pw, False)])
        else:
            scene.strip("repeats", "repeats.png", fb_param, REPEAT_FRAMES, box)
    powers = (tab.get("echo") or {}).get("powers")      # each level cell's own line switch (Athanor, critique 11)
    for col, (cap, param, frames, kind) in enumerate(echo_cells(tab), 1):
        if powers:
            scene.strip_power = powers[col - 1]
        activity_cell(scene, col, cap, param, frames, kind)
    if powers:
        scene.strip_power = None
    dry = (tab.get("echo") or {}).get("dry")
    if dry:     # {"cell": n, "power": the plate's switch, "feeds": [(line switch, its route to the plate), ...]}
        box = (PANEL_X[dry["cell"]] + 80, y + 6, 70, 20) if RETRO else (PANEL_X[dry["cell"]] + 74, y + 6, 58, 20)   # 8-bit:
        # DRY IN in Silkscreen like PLATE beside it, a full space after it (device check 2026-11-30)   # 8-bit: DRY IN in Silkscreen, as PLATE beside it
        scene.text("dry in", "DRY IN", *box, 14 if PIXEL else 13, ACCENT_LIGHT, EMPH, visible=[power_vis(dry["power"], True)])
        for i, (line_on, route) in enumerate(dry["feeds"]):     # a line feeds the plate: the strip's own paint covers it
            scene.image("dry cover %d" % i, "dry_cover.png", *box, [power_vis(line_on, True), power_vis(route, True)])
        scene.covers["dry_cover.png"] = box


def wide_bar_scale(scene, name, ticks, bar=None):
    """Labels under the wide bar: (fraction 0..1, text)."""
    bx, by, bw, bh = bar or WIDE_BAR
    for i, (frac, txt) in enumerate(ticks):
        x = bx + frac * bw
        just = "left verticallyCentred" if frac <= 0.0 else ("right verticallyCentred" if frac >= 1.0 else "horizontallyCentred verticallyCentred")
        lx = x if frac <= 0.0 else (x - 60 if frac >= 1.0 else x - 30)
        scene.text("%s tick %d" % (name, i), txt, int(lx), by + bh + 4, 60, 18, SCALE_EM, DIM, EMPH, just)


def build_comp_strip(scene, tab, meter):
    """COMP: the gain reduction, as a number and as a wide bar (0 at the left, 20 dB at the right).
    Another 0..20 dB gain reduction (LIMIT) uses it too: tab["strip"] = {"kind": "comp", "gr": param, "bar": word}."""
    if not meter:
        strip_text(scene, tab)
        return
    spec = tab["strip"] if isinstance(tab.get("strip"), dict) else {}
    gr, bar = spec.get("gr", "Comp GR"), spec.get("bar", "COMPRESSION")
    x, y, w, h = STRIP
    px = PANEL_X[0]
    scene.text("gr cap", "GAIN REDUCTION", px + 16, y + 4, 220, 20, 13, MUTED, EMPH)
    scene.value_text("gr value", gr, px + 16 - LABEL_INSET, y + 24, 268, 46, 42, EMPH)
    scene.decor.append(("vline", (PANEL_X[1] - 8, y + 10, 1, h - 20)))
    bx, by, bw, bh = WIDE_BAR
    if spec.get("bar_by"):      # the bar's name follows a mode (Adept: CLIPPING | LIMITING, critique 11)
        mode, words = spec["bar_by"]
        for i, word in enumerate(words):
            scene.text("gr bar cap %d" % i, word, bx, y + 6, 200, 20, SCALE_EM, DIM, EMPH,
                       visible=[visible_handle((mode, i))])
    else:
        scene.text("gr bar cap", bar, bx, y + 6, 200, 20, SCALE_EM, DIM, EMPH)
    if spec.get("out"):      # the level leaving the plugin, at the bar's right end (Adept's LIMIT, critique 8)
        scene.text("out cap", "OUTPUT", bx + bw - 250, y + 6, 100, 20, SCALE_EM, MUTED, EMPH, "right verticallyCentred")
        scene.value_text("out value", spec["out"], bx + bw - 140, y, 140 + LABEL_INSET, 30, 24, EMPH, "right verticallyCentred")
    scene.strip("gr bar", "gr_bar.png", gr, GR_FRAMES, WIDE_BAR)
    wide_bar_scale(scene, "gr", [(db / 20.0, "0 dB" if db == 0 else "-%d" % db) for db in (0, 2, 4, 6, 8, 10, 12, 15, 20)])


def build_filter_strip(scene, tab, meter):
    """FILTER: the cutoff in Hz, and the pass band as a bar that follows the knob (always shown:
    it is bound to the control itself, not to a meter)."""
    x, y, w, h = STRIP
    px = PANEL_X[0]
    scene.text("hz cap", "CUTOFF", px + 16, y + 4, 220, 20, 13, MUTED, EMPH)
    scene.value_text("hz value", "Filter Hz", px + 16 - LABEL_INSET, y + 24, 268, 46, 42, EMPH)
    scene.decor.append(("vline", (PANEL_X[1] - 8, y + 10, 1, h - 20)))
    bx, by, bw, bh = WIDE_BAR
    scene.text("pass cap", "PASS BAND", bx, y + 6, 200, 20, SCALE_EM, DIM, EMPH)
    scene.text("open cap", "OPEN", bx + bw - 200, y + 6, 200, 20, SCALE_EM, DIM, EMPH, "right verticallyCentred")
    scene.strip("pass bar", "pass_bar.png", "Filter", PASS_FRAMES, WIDE_BAR)
    lo, hi = FILTER_HZ
    def frac(hz):
        return math.log(hz / lo) / math.log(hi / lo)
    wide_bar_scale(scene, "hz", [(frac(f), t) for f, t in ((20, "20"), (50, "50"), (100, "100"), (200, "200"), (500, "500"),
                                                          (1000, "1k"), (2000, "2k"), (5000, "5k"), (10000, "10k"), (20000, "20k"))])


CHAIN_GAP = 26
CHAIN_H = 46
AMOUNT0 = (90, 16)                   # "AMT 0" under a chain block whose module Amount is 0 (w, h)
AMOUNT0_TEXT = "AMT 0"               # 1.4.0, the user's OK: "AMOUNT 0" was 94 px in its 90 px box, so it fell to Titillium
AMOUNT0_FRAMES = 101                 # a 0..100 % Amount: frame 0 shows the cue, the rest are empty


def chain_of(tab):
    return tab.get("chain") or CHAIN


MAIN_WINDOW = False      # the pixel look: MAIN's strip ends in a window onto the world (main_window_rect)


def main_window_rect():
    """MAIN's window onto the world (critique 11: the page opened most had shown the least of the world): the
    strip's right end, over column 4, 80 px tall so each plugin's dog (52..72 px) fits whole."""
    x, y, w, h = STRIP
    x0 = PANEL_X[3] - 8
    return (x0, y + 4, x + w - PANEL_X[3], h - 8)


def chain_boxes(n):
    x, y, w, h = STRIP
    right = main_window_rect()[0] - 16 if MAIN_WINDOW else x + w - 16
    bw = (right - (x + 16) - (n - 1) * CHAIN_GAP) // n
    return [(x + 16 + i * (bw + CHAIN_GAP), y + (h - CHAIN_H) // 2, bw, CHAIN_H) for i in range(n)]


def build_chain_strip(scene, tab, meter):
    """The signal chain: one block per module, lit while the module is on. Each block is that module's
    power switch (tap to switch it, from any page). The page's own module is underlined."""
    chain = chain_of(tab)
    if not chain:
        return
    if MAIN_WINDOW:     # the plugin's dog under its sky, moving with the frame clock while METERS is on (no power)
        scene.decor.append(("vignette", main_window_rect(), None, None, ()))
    boxes = chain_boxes(len(chain))
    for i, (link, box) in enumerate(zip(chain, boxes)):
        name, power = link[0], link[1]
        scene.instance("plChain%d" % i, power, *box)        # tap a block: that module on / off
        if tab.get("power") == power:
            scene.decor.append(("current", box))
        extra = link[-1] if isinstance(link[-1], dict) else {}
        if extra.get("routes") and all(r in PARAMS for r in extra["routes"]):
            # a line that is on but feeds nothing (all its routes off) shows its block armed: on, but silent
            # (critique 8). A second block on the same switch, over the first while that holds, so a tap still switches it.
            scene.instance("plChain%dA" % i, power, *box, visible=[power_vis(power, True)] + [power_vis(r, False) for r in extra["routes"]])
        if len(link) > 2 and isinstance(link[2], str) and link[2] in PARAMS:   # the module's Amount: "AMOUNT 0" under the block at 0 %
            bx, by, bw, bh = box
            aw, ah = AMOUNT0
            scene.strip("amount0 %d" % i, "amount0.png", link[2], AMOUNT0_FRAMES, (bx + (bw - aw) // 2, by + bh + 3, aw, ah))
        if i:
            bx, by, bw, bh = box
            scene.text("chain arrow %d" % i, "\u203a", bx - CHAIN_GAP, by, CHAIN_GAP, bh, 26, DIM, EMPH,
                       "horizontallyCentred verticallyCentred")


TAPE_VU = (-30.0, 12.0)              # the Tape VU parameter's range
VU_FRAMES = 85                       # 0.5 VU steps
VINYL_CELLS = [("PLATTER", "Platter", 51, (0.0, 100.0), ("0", "100 %")),
               ("CRACKLE", "Click Rate", 61, (0.0, 60.0), ("0", "60 /s"))]


def build_tape_strip(scene, tab, meter):
    """TAPE: the level going onto the tape, in VU (0 VU = a sine peaking at -18 dBFS), as a read-out
    and a VU bar that turns magenta above 0."""
    if not meter:
        strip_text(scene, tab)
        return
    x, y, w, h = STRIP
    px = PANEL_X[0]
    scene.text("vu cap", "TAPE LEVEL", px + 16, y + 4, 220, 20, 13, MUTED, EMPH)
    scene.value_text("vu value", "Tape VU", px + 16 - LABEL_INSET, y + 24, 268, 46, 42, EMPH)
    scene.decor.append(("vline", (PANEL_X[1] - 8, y + 10, 1, h - 20)))
    bar = TAPE_BAR if tab.get("strip_switch") else WIDE_BAR
    bx, by, bw, bh = bar
    scene.text("vu bar cap", "VU", bx, y + 6, 200, 20, SCALE_EM, DIM, EMPH)
    scene.strip("vu bar", "vu_bar.png", "Tape VU", VU_FRAMES, bar)
    lo, hi = TAPE_VU
    wide_bar_scale(scene, "vu", [((v - lo) / (hi - lo), ("0 VU" if v == 0 else "%+d" % v))
                                 for v in ((-30, -20, -10, -5, 0, 3, 6, 12) if bar is TAPE_BAR else
                                           (-30, -20, -10, -7, -5, -3, 0, 3, 6, 12))], bar)
    if tab.get("strip_switch"):
        strip_switch_cell(scene, tab, 3)


def build_vinyl_strip(scene, tab, meter):
    """VINYL: the platter speed (it drops when STOP spins it down) and the crackle rate."""
    if not meter:
        strip_text(scene, tab)
        return
    for col, (cap, param, frames, _rng, scale) in enumerate(VINYL_CELLS):
        activity_cell(scene, col, cap, param, frames, "level", scale, "vinyl_%d.png" % col)
    end = PANEL_X[3] - 16 if tab.get("strip_switch") else STRIP[0] + STRIP[2]   # LINK IN / OUT in column 4's cell (critique 15)
    art_slot(scene, (PANEL_X[len(VINYL_CELLS)] - 8, STRIP[1] + 8, end - PANEL_X[len(VINYL_CELLS)], STRIP[3] - 16),
             module_of(tab), powers=[tab.get("power")])
    if tab.get("strip_switch"):
        strip_switch_cell(scene, tab, 3)


LEVEL_SCALE = [(-60, "-60"), (-48, "-48"), (-36, "-36"), (-24, "-24"), (-18, "-18"), (-12, "-12"), (-6, "-6"), (0, "0 dB")]
WIDE_CELL_BAR = 584                  # a two-panel cell's bar (the levels strip)


def wide_level_cell(scene, i, cap, param):
    """Half of the levels strip: caption, read-out and a long level bar over two panels (-60..0 dB)."""
    x, y, w, h = STRIP
    x0 = PANEL_X[2 * i]
    if i:
        scene.decor.append(("vline", (x0 - 8, y + 10, 1, h - 20)))
    scene.text("lvl cap %d" % i, cap, x0 + 16, y + 6, 200, 20, 13, MUTED, EMPH)
    scene.value_text("lvl value %d" % i, param, x0 + 316, y + 2, 300 + LABEL_INSET - 16, 30, 26, EMPH, "right verticallyCentred")
    ax, ay, aw, ah = ACT_BAR
    scene.strip("lvl bar %d" % i, "lvl_wide.png", param, 61, (x0 + ax, ay, WIDE_CELL_BAR, ah))
    for db, t in LEVEL_SCALE:
        fx = x0 + ax + (db + 60) / 60.0 * WIDE_CELL_BAR
        just = "left verticallyCentred" if db == -60 else ("right verticallyCentred" if db == 0 else "horizontallyCentred verticallyCentred")
        lx = fx if db == -60 else (fx - 60 if db == 0 else fx - 30)
        scene.text("lvl tick %d %d" % (i, db), t, int(lx), ay + ah + 2, 60, 18, SCALE_EM, DIM, EMPH, just)


def build_levels_strip(scene, tab, meter):
    """CONSOLE / ENHANCE: the level going into the module and coming out of it (its INPUT and OUTPUT
    trims act on these), so a trim or a drive change shows at once."""
    if not meter:
        strip_text(scene, tab)
        return
    spec = tab["strip"]
    wide_level_cell(scene, 0, "INPUT LEVEL", spec["in"])
    wide_level_cell(scene, 1, "OUTPUT LEVEL", spec["out"])


def strip_switch_cell(scene, tab, col):
    """A touch-only switch in the strip's cell over column `col` (tab "strip_switch"): DIST EQ's EQ IN (critique 9), TAPE's
    and VINYL's LINK (critique 15: they had held row 1 of the level panel, where the hand expects AMOUNT), under an
    optional caption (tab "strip_switch_caption"). Lit, or armed while the page's module is off."""
    x, y, w, h = STRIP
    px = PANEL_X[col]
    scene.decor.append(("vline", (px - 8, y + 10, 1, h - 20)))
    sy = y + (h - POWER[1]) // 2
    if tab.get("strip_switch_caption"):
        scene.text("switch cap", tab["strip_switch_caption"], px + 16, y + 4, 268, 20, 13, MUTED, EMPH)
        sy = y + 32
    box = (px + 16, sy, POWER[0], POWER[1])
    scene.instance("plPower", tab["strip_switch"], *box, visible=power_vis(tab["power"], True))
    scene.instance("plPowerU", tab["strip_switch"], *box, visible=power_vis(tab["power"], False))   # armed twin


def build_distort_strip(scene, tab, meter):
    """DISTORT: level in and out, the dynamics section's gain (boost right, cut left) and the frequency
    the oscillator is following."""
    if not meter:
        strip_text(scene, tab)
        return
    activity_cell(scene, 0, "INPUT LEVEL", "Dist In Lvl", 61, "level")
    activity_cell(scene, 1, "OUTPUT LEVEL", "Dist Out Lvl", 61, "level")
    activity_cell(scene, 2, "DYNAMICS", "Dyn Gain", METER_FRAMES, "dyn", ("-24", "+24 dB"), "dyn_bar.png")
    x, y, w, h = STRIP
    px = PANEL_X[3]
    if tab.get("strip_switch"):    # a section's IN in the last cell, touch only (Calcinator's DIST EQ, critique 9): the
        strip_switch_cell(scene, tab, 3)                      # header switch stays the module's on every page
        return
    scene.decor.append(("vline", (px - 8, y + 10, 1, h - 20)))
    scene.text("osc cap", "OSCILLATOR", px + 16, y + 4, 220, 20, 13, MUTED, EMPH)
    box = (px + 16 - LABEL_INSET, y + 24, 268, 46)
    if PIXEL and scene.strip_power and "Osc Blend" in PARAMS:   # its frequency means nothing while BLEND is Off (critique 10)
        sp = scene.strip_power
        scene.value_text("osc value", "Osc Freq", *box, 42, EMPH, visible=[power_vis(sp, True), power_vis("Osc Blend", True)])
        scene.strip_dims.append(("osc value off", "Osc Freq") + box + (42, EMPH, "left verticallyCentred", VALUE_OFF,
                                                                    [power_vis(sp, False)]))
        scene.strip_dims.append(("osc value idle", "Osc Freq") + box + (42, EMPH, "left verticallyCentred", VALUE_OFF,
                                                                     [power_vis(sp, True), power_vis("Osc Blend", False)]))
        return
    scene.value_text("osc value", "Osc Freq", *box, 42, EMPH)


def build_strip(scene, tab, meter):
    """The live area: the module's own display; the signal chain on MAIN."""
    kind = tab.get("strip")
    if isinstance(kind, dict):
        kind = kind["kind"]
    if kind == "levels":
        build_levels_strip(scene, tab, meter)
    elif kind == "distort":
        build_distort_strip(scene, tab, meter)
    elif kind == "chain":
        build_chain_strip(scene, tab, meter)
    elif kind is None and not tab.get("graph"):
        print("make_skin: NOTE: page %s has no live display" % tab["name"])
    elif kind == "shaper":
        build_shaper_strip(scene, meter)
    elif kind == "activity":
        build_activity_strip(scene, tab, meter)
    elif kind == "echo":
        build_echo_strip(scene, tab, meter)
    elif kind == "comp":
        build_comp_strip(scene, tab, meter)
    elif kind == "filter":
        build_filter_strip(scene, tab, meter)
    elif kind == "tape":
        build_tape_strip(scene, tab, meter)
    elif kind == "vinyl":
        build_vinyl_strip(scene, tab, meter)


GOV_STEPS = 1001   # a knob that governs a row (TAPE DELAY LEVEL, CRACKLE): step 0 of 1001 is its "Off" minimum
GOV_TOP = set()    # governors whose "Off" is their maximum instead (Adept's HIGH CUT), set by a plugin's make_skin
GOV_INV = set()    # two-way governors whose second choice is the "off" one (Adept's band BYPASS), set by a plugin's make_skin


def power_vis(power, on):
    """Holds while a module or section switch is on (or off). A governor that is no switch counts as on above
    its first step: a 3-way mode (CEILING MODE: OFF | CLIP | LIMIT), or a knob whose minimum reads Off
    (critique 7: rows a knob or a mode leaves without effect turn grey, like a section that is out). A bipolar
    knob's Off is its minimum too (WOW DEPTH: -50 is Off, 0 % the model's own depth)."""
    n = len(CHOICES[power]) if power in CHOICES else GOV_STEPS
    if n == 2:
        idx = 1 if on else 0
        if power in GOV_INV:     # a switch whose "on" silences what it governs (a band's BYPASS, critique 13)
            idx = 1 - idx
        return "IndexedEnabling/%d/2/%s" % (idx, handle(power))
    if power in GOV_TOP:      # Off at the top step: on below it
        return "RangedEnabling/0/%d/%d/%s" % (n - 2, n, handle(power)) if on else "IndexedEnabling/%d/%d/%s" % (n - 1, n, handle(power))
    return "RangedEnabling/1/%d/%d/%s" % (n - 1, n, handle(power)) if on else "IndexedEnabling/0/%d/%s" % (n, handle(power))


def on_vis(param, index=1, n=2):
    """Holds while `param` is at choice `index` of `n` (a bool switch: on)."""
    return "IndexedEnabling/%d/%d/%s" % (index, n, handle(param))


FILL_TONES = ("on", "monitor")       # a neutral selection keeps its light cream fill in the button image
SEG_OFF_TEXT = MUTED                 # a segment's unchosen words (critique 14: every word had been cream, the choice only a
                                     # 2 px outline and a face 1.3:1 lighter)


def sel_fill(scene, name, param, n, box, vis, chain, index):
    """A chosen segment's face (critique 14), its own image UNDER its word like a lit switch's fill: the accent, lighter
    than a lit switch's, while its chain is lit; grey while a switch of its chain is off (the accent is for what
    sounds, critique 9), under the module's cover when it is the module's."""
    scene.image(name + " on", "seg%d_sel_fill.png" % n, *box, visible=[vis, on_vis(param, index, n)] + lit_case(chain))
    for i, case in enumerate(off_cases(chain)):
        scene.image("%s off %d" % (name, i), "seg%d_sel_fill_off.png" % n, *box, visible=[vis, on_vis(param, index, n)] + case)


def lit_fill(scene, name, param, stem, tone, box, vis, chain, index=1, n=2):
    """The Fill-Under-Text rule (critique 5): a lit switch's colour fill is its own image UNDER the
    switch's caption, shown while the switch is on (choice `index` of `n`) and its chain is lit; the
    button image above it is outline, top light and LED only. A fill drawn over the caption tinted it
    lavender (5.2-6.1:1), so ON read dimmer than OFF (11-13:1)."""
    tone = tone or "on"
    if tone not in FILL_TONES:
        return
    fname = "%s%s_fill.png" % (stem, "_mon" if tone == "monitor" else "")
    scene.image(name, fname, *box, visible=[vis, on_vis(param, index, n)] + lit_case(chain))


def lit_dim_text(scene, name, text, box, size, lit_colour, power, style=EMPH, underline=None, underline_w=28, visible=None):
    """Text that dims while its module is off (two images, one per power state); always lit when
    there is no power switch. visible: a further condition for both."""
    x, y, w, h = box
    if not power:
        scene.text(name, text, x, y, w, h, size, lit_colour, style, own_image=True, underline=underline,
                   underline_w=underline_w, visible=visible)
        return
    scene.text(name + " on", text, x, y, w, h, size, lit_colour, style, visible=[visible, power_vis(power, True)],
               underline=underline, underline_w=underline_w)
    scene.text(name + " off", text, x, y, w, h, size, OFF_TEXT, style, visible=[visible, power_vis(power, False)],
               underline=OFF_TEXT if underline else None, underline_w=underline_w)


def any_power_text(scene, name, text, box, size, lit_colour, powers, style=EMPH, underline=None):
    """Text naming several modules (a MAIN panel whose rows each belong to a module): lit while any of
    them is on, dim when all are off. IndexedEnabling handles only AND, so one image per case: the
    first module on; the first off and the second on; ...; all off."""
    x, y, w, h = box
    for i, pw in enumerate(powers):
        vis = [power_vis(q, False) for q in powers[:i]] + [power_vis(pw, True)]
        scene.text("%s on %d" % (name, i), text, x, y, w, h, size, lit_colour, style, visible=vis, underline=underline)
    scene.text(name + " off", text, x, y, w, h, size, OFF_TEXT, style, visible=[power_vis(q, False) for q in powers],
               underline=OFF_TEXT if underline else None)


def title_powers(panel):
    """The modules a panel without its own power switch names: its "title_powers", else, when every
    row belongs to a module, those rows' modules (in order)."""
    if panel.get("power"):
        return []
    if panel.get("title_powers"):
        return list(panel["title_powers"])
    rows = [c for c in panel["controls"] if c]
    opts = [c[-1] if isinstance(c[-1], dict) else {} for c in rows]
    if rows and all(o.get("power") for o in opts):
        out = []
        for o in opts:
            if o["power"] not in out:
                out.append(o["power"])
        return out
    return []


def shown_indices(opts):
    """The choice indices of opts["visible"] = (param, index or [indices]) for which the control shows."""
    vi = opts["visible"][1]
    return list(vi) if isinstance(vi, (list, tuple)) else [vi]


def ghost_row(scene, kind, param, caption, opts, px, y, h, row_text):
    """While a row's control is hidden (it does not apply in the current mode), the row keeps its
    shape: a faded, grey knob or an empty switch outline, the dimmed caption and a short word where
    the value would be (SYNCED, FADE OFF, MID / SIDE ONLY)."""
    vp = opts["visible"][0]
    shown = shown_indices(opts)
    for other in range(len(CHOICES[vp])):
        if other in shown:
            continue
        vis = visible_handle((vp, other))
        word = opts.get("otherwise", "-")
        if kind in ("knobL", "knobLMenu", "knobS", "knobSMenu"):
            large = kind in ("knobL", "knobLMenu")
            geo = KNOB_L if large else KNOB_S
            kx, ky, ks = geo["knob"]
            vx, vy, vw, vh, vs, _vst = geo["value"]
            scene.image("ghost %s %d" % (param, other), "ghost_%s.png" % ("l" if large else "s"), px + kx, y + ky, ks, ks, vis)
            scene.text("ghost cap %s %d" % (param, other), caption, px + vx + LABEL_INSET, y + geo["cap"],
                       vw - LABEL_INSET, 26, CAP_SIZE, OFF_TEXT, EMPH, visible=vis)
            row_text("ghost val %s %d" % (param, other), word, (px + vx + LABEL_INSET, y + vy, vw - LABEL_INSET, vh),
                     20 if large else 17, DIM, vis, fit=True)
            continue
        by = BTN_Y if caption else BTN_YC          # a switch or segment row: its outline, empty
        if caption:
            scene.text("ghost cap %s %d" % (param, other), caption, px + 16, y + CAP_Y, 268, 26, CAP_SIZE, OFF_TEXT, EMPH, visible=vis)
        if PIXEL:      # the word alone where the value would be, as a knob's stand-in (critique 9: the dashed outline
            row_text("ghost val %s %d" % (param, other), word, (px + 16 + LABEL_INSET, y + by, 268 - LABEL_INSET, BTN_H),
                     17, DIM, vis, fit=True)      # read as a disabled switch under the switch that governs it)
            continue
        scene.image("ghost btn %s %d" % (param, other), "ghost_btn.png", px + 16, y + by, 268, BTN_H, vis)
        row_text("ghost val %s %d" % (param, other), word, (px + 16, y + by, 268, BTN_H), BTN_TEXT, OFF_TEXT, vis, fit=True,
                 just="horizontallyCentred verticallyCentred")     # a dashed outline in Text Off: not a switch


# Glyphs (2026-11-28): a small knob's row carries a drawing of what the control does, to the right of
# its value (the widest value of any small knob is about 100 px; the glyph starts 114 px after it).
# GLYPHS overrides the rules below by parameter name; None = no glyph (note and division lists).
GLYPHS = {"Filter": "lp", "Sustain": "level", "Bass Freq": "bell", "Osc Low Hz": "rate", "Osc High Hz": "rate",
          "Slap Div": None, "Osc Lo Note": None, "Osc Hi Note": None, "Fade Time": "decay", "Exciter": "level",
          "Presence": "level", "Dist Var": "noise",
          # Athanor's DELAY line: its names all start with "Delay", which the rules below would read as a delay
          "Delay Div": None, "Delay Mod": "depth", "Delay HP": "hp", "Delay Damp": "lp_rev", "Delay Level": "level",
          "DPlate Trim": "level", "DOut Trim": "level", "Delay Fbk": "decay",
          # Adept's EQ: band gains named by band, cuts by their filter
          "Low Cut": "hp", "High Cut": "lp", "Low Shelf": "shelf", "High Shelf": "shelf", "Low Mid": "bell",
          "Mid": "bell", "High Mid": "bell", "LS Freq": "shelf", "HS Freq": "shelf"}
GLYPH_PIXEL = {"mix": "blend"}      # the pixel look's own glyphs (critique 8: a sine wave did not depict a blend)
# Rules: the first word of the parameter's name that starts with a key decides (so "Duration" is not
# a "ratio" and "Pre-Delay" is a delay).
GLYPH_RULES = [("xover", "xover"), ("width", "width"), ("damp", "lp_rev"), ("hp", "hp"), ("hpf", "hp"), ("lp", "lp"),
               ("lpf", "lp"), ("crackle", "noise"),
               ("sens", "sens"), ("thresh", "thresh"), ("ceiling", "ceiling"), ("drive", "drive"), ("ratio", "curve"),
               ("rate", "rate"), ("speed", "rate"), ("dpth", "depth"), ("depth", "depth"), ("mod", "depth"),
               ("noise", "noise"), ("oct", "steps"), ("tone", "tilt"), ("delay", "delay"),
               ("time", "delay"), ("duration", "decay"), ("release", "decay"), ("attack", "rise"), ("mix", "mix"),
               ("blend", "mix"), ("q", "q"), ("freq", "bell"), ("hz", "bell")]
GLYPH_CAPTIONS = [("HIGH SHELF", "shelf"), ("LOW SHELF", "shelf")]
EMBLEM_ROW = 40          # a module's emblem on its MAIN amount row


# The suite's EQ glyphs (critique 11): a band's gain draws its own sign and side (a centred peak, a low
# shelf, a boost-only shelf for a 0..+dB gain); a band's frequency draws the band either way, since its
# glyph cannot know the gain. Pixel look only, so Punchline and Patina stay as they are.
GLYPHS_PIXEL = {"Mid": "peak", "Low Mid": "peak", "High Mid": "peak", "LS Freq": "shelf_lo_hz", "HS Freq": "shelf_hz"}


def glyph_kind(param, caption, bipolar=False):
    kind = _glyph_kind(param, caption)
    if not PIXEL:
        return kind
    if param in GLYPHS_PIXEL:
        kind = GLYPHS_PIXEL[param]
    elif kind == "bell" and param not in GLYPHS:        # an EQ band's frequency (the "freq" / "hz" rule)
        kind = "bell_hz"
    if kind == "shelf":
        low = "LOW SHELF" in (caption or "") or param.lower().startswith("low shelf")
        kind = ("shelf_lo" if low else "shelf") if bipolar else ("shelf_lo" if low else "shelf_up")
    return GLYPH_PIXEL.get(kind, kind)


def _glyph_kind(param, caption):
    if param in GLYPHS:
        return GLYPHS[param]
    for text, kind in GLYPH_CAPTIONS:
        if caption and text in caption:
            return kind
    words = param.lower().replace("-", " ").replace("/", " ").split()
    for key, kind in GLYPH_RULES:
        if any(w == key or (len(key) > 2 and w.startswith(key)) for w in words):
            return kind
    return "level"


def glyph_row(scene, param, caption, px, y, vis, chain, bipolar=False):
    """The right-hand end of a small knob's row: the control's glyph, or, on a module's MAIN amount
    row, that module's emblem in its colour. chain: the switches the row lives under (its module, its
    section, or its own module on MAIN). Lit while all are on; otherwise a grey twin (same position),
    drawn over the panel's cover so it is dimmed once (critique 5: violet glyphs had stayed violet
    under the cover of a module that was off)."""
    amount_of = {c[2]: c[0] for c in CHAIN if len(c) > 2 and isinstance(c[2], str)}
    tag = "" if vis is None else " %s" % vis.split("/")[1]
    if param in amount_of:
        mod, size = amount_of[param], EMBLEM_ROW
        x, yy = px + PANEL_W - 16 - size, y + KNOB_S["size"][1] // 2 - size // 2
        stem = "em_%s_%d" % (mod.lower(), size)
        scene.emblems.add((mod, size))
        scene.image("emblem %s%s" % (param, tag), stem + ".png", x, yy, size, size, [vis] + lit_case(chain))
        with scene.above_veil():
            for i, case in enumerate(off_cases(chain)):
                scene.image("emblem %s off %d%s" % (param, i, tag), stem + "_off.png", x, yy, size, size, [vis] + case)
        return
    kind = glyph_kind(param, caption, bipolar)
    if not kind:
        return
    gw, gh = ornaments.GLYPH_SIZE
    box = (px + PANEL_W - 16 - gw, y + KNOB_S["value"][1] + KNOB_S["value"][3] // 2 - gh // 2, gw, gh)   # on the value's line
    scene.strip_under("glyph %s%s" % (param, tag), "gl_%s.png" % kind, param, ornaments.GLYPH_FRAMES, box,
                      [vis] + lit_case(chain))
    with scene.above_veil():
        for i, case in enumerate(off_cases(chain)):
            scene.strip_under("glyph %s off %d%s" % (param, i, tag), "gl_%s_off.png" % kind, param, OFF_GLYPH_FRAMES,
                              box, [vis] + case)


def art_slot(scene, rect, module, kind="art", powers=None):
    """A window onto the module's art where a page has nothing to show; the module's emblem in the
    first one of the page. powers: the switches that keep it lit (its animation, window_motion, runs only
    while they are on)."""
    mark = module if module and module not in scene.marked else None
    if mark:
        scene.marked.add(mark)
    scene.decor.append((kind, rect, module, mark, tuple(p for p in (powers or ()) if p)))


DECK_LABEL = 150                     # the deck's record label (px), a film strip bound to the platter speed
DECK_FRAMES = 21                     # speed 0, 5, ..., 100 %
DECK_R = (194, 182, 78)              # platter rim, record, label well (radius, px)
DECK_ARC = (206, 6)                  # the speed arc: its centre radius and width (px), outside the rim
DECK_ARC_BOX = DECK_ARC[0] + DECK_ARC[1] // 2 + 8   # the arc's film strip: a square from the platter's centre up and left
DECK_SMOKE = 168                     # smoke (the module's colour deep in ink) over the deck window's paint: the record leads


def deck_centre(rect):
    x, y, w, h = rect
    return x + w // 2, y + h // 2


def deck_geom(rect):
    """(rim, record, label well) radii, label size, (arc radius, arc width), arc box. The marble look: the
    constants (two columns). The pixel look (critique 8): sized to its one column, on the 4 px grid."""
    if not PIXEL:
        return DECK_R, DECK_LABEL, DECK_ARC, DECK_ARC_BOX
    P = pixel_art.PX
    x, y, w, h = rect
    rim = (min(w, h) - 24 - 2 * 16) // 2 // P * P
    rec, well = rim - 2 * P, int(rim * 0.42) // P * P
    label = (2 * well - 2 * P) // P * P
    arc = (rim + 3 * P, 2 * P)
    return (rim, rec, well), label, arc, arc[0] + arc[1] // 2 + 8


def build_deck(scene, tab, rect):
    """PLATTER (critique 5): the columns without a panel hold the turntable instead of a poster. The
    platter and the record are drawn into the page; the record's label is a film strip bound to the
    platter speed read-out (tab "deck"): sharp when stopped, trailing when it turns, so STOP and its
    spin-down are seen. It sits under the art panel's switched-off cover (VINYL off: speed 0, dimmed)."""
    scene.decor.append(("deck", rect, module_of(tab)))
    cx, cy = deck_centre(rect)
    _radii, L, _arc, B = deck_geom(rect)
    scene.deck_rect = rect
    scene.strip_under("deck label", "deck_label.png", tab["deck"], DECK_FRAMES, (cx - L // 2, cy - L // 2, L, L))
    # B: the platter speed as a violet arc from 9 to 12 o'clock (measured: the Signal rule)
    scene.strip_under("deck arc", "deck_arc.png", tab["deck"], DECK_FRAMES, (cx - B, cy - B, B + 8, B + 8))


def deck_arc_strip(accent, accent_light):
    """The platter speed, DECK_FRAMES frames for 0..100 %: a violet arc over the track from 9 o'clock
    clockwise to 12 o'clock at full speed, with a soft glow (frame 0: empty)."""
    from PIL import Image, ImageDraw
    ar, aw = DECK_ARC
    B = DECK_ARC_BOX
    S = 4
    N = (B + 8) * S
    c = B * S                                        # the platter's centre, in the frame (its lower right)
    frames = []
    for i in range(DECK_FRAMES):
        sp = i / (DECK_FRAMES - 1.0)
        img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
        if sp > 0.0:
            box = [c - ar * S, c - ar * S, c + ar * S, c + ar * S]
            halo = Image.new("RGBA", (N, N), (0, 0, 0, 0))
            ImageDraw.Draw(halo).arc(box, 180, 180 + 90 * sp, fill=accent[:3] + (150,), width=(aw + 6) * S)
            img = Image.alpha_composite(img, art.glow(halo, 4 * S))
            d = ImageDraw.Draw(img)
            d.arc(box, 180, 180 + 90 * sp, fill=art._mix(accent, accent_light, 0.25), width=aw * S)
        frames.append(img.resize((B + 8, B + 8), Image.LANCZOS))
    return art._stack(frames)


def _px_disc(img, cx, cy, r, col, ring=False):
    """A pixel disc (or a one-pixel ring) on the art grid."""
    pxl = img.load()
    for yy in range(int(cy - r - 1), int(cy + r + 2)):
        for xx in range(int(cx - r - 1), int(cx + r + 2)):
            d = math.hypot(xx + 0.5 - cx, yy + 0.5 - cy)
            if (abs(d - r) < 0.55 if ring else d <= r) and 0 <= xx < img.width and 0 <= yy < img.height:
                pxl[xx, yy] = col


def draw_deck_pixel(bg, rect, paint, module=None):
    """The pixel look's turntable (critique 8: the smooth one clashed with the 8-bit world), in one column:
    drawn on the 4 px art grid. A dithered shadow, the speed arc's track and ticks, the platter with a ring of
    strobe dots, the record with its grooves and a dithered sheen, the label's well."""
    from PIL import Image
    x, y, w, h = rect
    panel_bg(bg, x, y, w, h)
    recessed(bg, paint, (x + 12, y + 12, w - 24, h - 24), DECK_SMOKE, smoke_tint(module))
    P = pixel_art.PX
    (rim, rec, well), _L, (ar, aw), _B = deck_geom(rect)
    R, Rr, Rw, Ra = rim // P, rec // P, well // P, ar // P
    N = 2 * (Ra + 4)
    c = N / 2.0
    lay = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    lp = lay.load()
    for yy in range(N):              # the shadow: dithered, offset down
        for xx in range(N):
            d = math.hypot(xx + 0.5 - c, yy + 0.5 - c - 2)
            if R < d <= R + 2 and pixel_art.BAYER4[yy % 4][xx % 4] < 8:
                lp[xx, yy] = (0, 0, 0, 170)
    for k in range(64):              # the speed arc's track, 9 to 12 o'clock, and its five ticks
        a = math.radians(180 + 90 * k / 63.0)
        for rr in (Ra, Ra - 1):
            lp[int(c + rr * math.cos(a)), int(c + rr * math.sin(a))] = (36, 30, 42, 255)
    for k in range(5):
        a = math.radians(180 + 22.5 * k)
        lp[int(c + (Ra + 2) * math.cos(a)), int(c + (Ra + 2) * math.sin(a))] = (150, 140, 156, 255)
    _px_disc(lay, c, c, R, (44, 40, 50, 255))                       # the platter
    _px_disc(lay, c, c, R, (92, 84, 100, 255), ring=True)
    for k in range(48):                                               # its strobe dots
        a = 2 * math.pi * k / 48.0
        lp[int(c + (R - 1.5) * math.cos(a)), int(c + (R - 1.5) * math.sin(a))] = (214, 204, 186, 255) if k % 2 else (150, 142, 132, 255)
    _px_disc(lay, c, c, Rr, (15, 13, 18, 255))                      # the record
    for i, rr in enumerate(range(Rr - 1, Rw + 1, -1)):             # its grooves, a band gap 0.62 of the way in
        gap = abs(rr - (Rw + (Rr - Rw) * 0.62)) < 0.6
        _px_disc(lay, c, c, rr, (11, 9, 14, 255) if gap else ((27, 24, 31, 255) if i % 2 else (21, 19, 25, 255)), ring=True)
    _px_disc(lay, c, c, Rr, (40, 35, 46, 255), ring=True)           # the lead-in edge
    _px_disc(lay, c, c, Rw + 0.5, (10, 8, 12, 255))                 # the label's well
    for yy in range(N):              # a dithered sheen in two opposite wedges
        for xx in range(N):
            dx, dy = xx + 0.5 - c, yy + 0.5 - c
            d = math.hypot(dx, dy)
            ang = math.degrees(math.atan2(dy, dx)) % 360
            if Rw + 2 < d < Rr - 1 and (300 < ang < 334 or 120 < ang < 154) and pixel_art.BAYER4[yy % 4][xx % 4] < 5:
                r_, g_, b_, a_ = lp[xx, yy]
                lp[xx, yy] = (min(255, r_ + 22), min(255, g_ + 20), min(255, b_ + 18), a_)
    big = pixel_art.enlarge(lay)
    cx, cy = deck_centre(rect)
    bg.alpha_composite(big, (int(cx - big.width / 2), int(cy - big.height / 2)))


def deck_label_strip_pixel(rect, paper, ring, ink):
    """The pixel look's record label (critique 8): DECK_FRAMES frames for speed 0..100 %, on the art grid. A paper
    disc, its ring, an ink wedge; turning, the wedge leaves a fading dithered trail over speed x 300 degrees."""
    from PIL import Image
    _radii, L, _arc, _B = deck_geom(rect)
    P = pixel_art.PX
    n = L // P
    c = n / 2.0
    frames = []
    for i in range(DECK_FRAMES):
        sp = i / (DECK_FRAMES - 1.0)
        img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
        _px_disc(img, c, c, c - 0.5, paper)
        _px_disc(img, c, c, c - 2.0, ring, ring=True)
        px_ = img.load()
        span = 300.0 * sp
        for yy in range(n):
            for xx in range(n):
                dx, dy = xx + 0.5 - c, yy + 0.5 - c
                d = math.hypot(dx, dy)
                if not (1.5 < d < c - 3.0):
                    continue
                ang = (math.degrees(math.atan2(dy, dx)) + 90) % 360     # 0 at 12 o'clock, clockwise
                if ang <= 40:
                    px_[xx, yy] = ink
                elif span > 0 and 360 - ang <= span:   # the trail behind the wedge, fading
                    t = (360 - ang) / span
                    if pixel_art.BAYER4[yy % 4][xx % 4] < 16 * (1.0 - t) ** 1.2:
                        px_[xx, yy] = ink
        _px_disc(img, c, c, 1.2, (214, 206, 190, 255))                 # the spindle
        frames.append(img)
    strip = Image.new("RGBA", (n, n * DECK_FRAMES), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        strip.paste(f, (0, i * n))
    return pixel_art.enlarge(strip)


def deck_arc_strip_pixel(rect, accent, accent_light):
    """The pixel look's speed arc: 9 LED dots from 9 to 12 o'clock, lit to the platter speed (frame 0: none)."""
    from PIL import Image
    _radii, _L, (ar, aw), B = deck_geom(rect)
    P = pixel_art.PX
    n = -(-(B + 8) // P)
    c = B / P
    frames = []
    for i in range(DECK_FRAMES):
        sp = i / (DECK_FRAMES - 1.0)
        img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
        px_ = img.load()
        for k in range(9):
            a = math.radians(180 + 90 * k / 8.0)
            lit = sp > 0 and k <= sp * 8 + 1e-6
            x0, y0 = int(round(c + (ar / P - 0.5) * math.cos(a))), int(round(c + (ar / P - 0.5) * math.sin(a)))
            for yy in (y0 - 1, y0):
                for xx in (x0 - 1, x0):
                    if 0 <= xx < n and 0 <= yy < n:
                        px_[xx, yy] = tuple(accent[:3]) + (255,) if lit else (60, 52, 70, 255)
        frames.append(img)
    strip = Image.new("RGBA", (n, n * DECK_FRAMES), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        strip.paste(f, (0, i * n))
    return pixel_art.enlarge(strip).crop((0, 0, B + 8, (B + 8) * DECK_FRAMES)) if (B + 8) % P else pixel_art.enlarge(strip)


def draw_deck(bg, rect, paint, module=None):
    """The deck's static part: a panel holding a recessed window of the module's paint under a heavy
    smoke, the platter with two rings of strobe dots, and the record with its grooves and a sheen."""
    from PIL import Image, ImageDraw, ImageFilter
    if PIXEL:
        return draw_deck_pixel(bg, rect, paint, module)
    x, y, w, h = rect
    panel_bg(bg, x, y, w, h)
    recessed(bg, paint, (x + 12, y + 12, w - 24, h - 24), DECK_SMOKE, smoke_tint(module))
    cx, cy = deck_centre(rect)
    rim, rec, well_r = DECK_R
    Q = 2                                            # drawn twice as large, then scaled down
    pad = 24
    N = 2 * (rim + pad)
    lay = Image.new("RGBA", (N * Q, N * Q), (0, 0, 0, 0))
    c = N * Q / 2.0

    def disc(d, r, **kw):
        d.ellipse([c - r * Q, c - r * Q, c + r * Q, c + r * Q], **kw)

    sh = Image.new("RGBA", lay.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse([c - rim * Q, c - rim * Q + 8 * Q, c + rim * Q, c + rim * Q + 8 * Q], fill=(0, 0, 0, 200))
    lay.alpha_composite(sh.filter(ImageFilter.GaussianBlur(9 * Q)))
    d = ImageDraw.Draw(lay)
    ar, aw = DECK_ARC                                # the speed arc's track (9 to 12 o'clock) and its ticks
    track = [c - ar * Q, c - ar * Q, c + ar * Q, c + ar * Q]
    d.arc(track, 180, 270, fill=(10, 8, 13, 255), width=(aw + 4) * Q)
    d.arc(track, 180, 270, fill=(36, 30, 42, 255), width=aw * Q)
    for k in range(5):
        a = math.radians(180 + 22.5 * k)
        r0, r1 = (ar + 2) * Q, (ar + (9 if k in (0, 4) else 6)) * Q      # PIL strokes an arc inward from its box: its outer edge is ar
        d.line([(c + r0 * math.cos(a), c + r0 * math.sin(a)), (c + r1 * math.cos(a), c + r1 * math.sin(a))],
               fill=(150, 140, 156, 255), width=Q)
    disc(d, rim, fill=(44, 40, 50, 255), outline=(92, 84, 100, 255), width=Q)
    for ring, (rr, n, dot, col) in enumerate(((rim - 4.5, 96, 1.7, (214, 204, 186, 210)), (rim - 9.5, 96, 1.5, (150, 142, 132, 190)))):
        for k in range(n):
            a = 2 * math.pi * (k + 0.5 * ring) / n
            px_, py_ = c + rr * Q * math.cos(a), c + rr * Q * math.sin(a)
            d.ellipse([px_ - dot * Q, py_ - dot * Q, px_ + dot * Q, py_ + dot * Q], fill=col)
    disc(d, rec, fill=(15, 13, 18, 255))
    r = rec - 4.0
    k = 0
    while r > well_r + 8:                            # grooves, a band gap a third of the way in
        gap = abs(r - (well_r + (rec - well_r) * 0.62)) < 2.0
        disc(d, r, outline=(11, 9, 14, 255) if gap else ((27, 24, 31, 255) if k % 2 else (21, 19, 25, 255)), width=Q)
        r -= 2.5
        k += 1
    disc(d, rec - 1.5, outline=(34, 30, 38, 255), width=2 * Q)          # the lead-in edge
    disc(d, well_r + 2, fill=(10, 8, 12, 255))                           # the label's well
    sheen = Image.new("RGBA", lay.size, (0, 0, 0, 0))
    ds = ImageDraw.Draw(sheen)
    box = [c - rec * Q, c - rec * Q, c + rec * Q, c + rec * Q]
    for a0 in (-62, 118):
        ds.pieslice(box, a0, a0 + 34, fill=(255, 246, 230, 30))
    ring_mask = Image.new("L", lay.size, 0)
    dm = ImageDraw.Draw(ring_mask)
    dm.ellipse(box, fill=255)
    dm.ellipse([c - (well_r + 6) * Q, c - (well_r + 6) * Q, c + (well_r + 6) * Q, c + (well_r + 6) * Q], fill=0)
    sheen = sheen.filter(ImageFilter.GaussianBlur(10 * Q))
    sheen.putalpha(Image.composite(sheen.getchannel("A"), Image.new("L", lay.size, 0), ring_mask))
    lay.alpha_composite(sheen)
    lay = lay.resize((N, N), Image.LANCZOS)
    bg.alpha_composite(lay, (cx - N // 2, cy - N // 2))


def slot_y(row, h):
    """The top of a control of height h in slot `row` (centred in the slot)."""
    if h > SLOT_H[row]:
        raise SystemExit("make_skin: a %d px control does not fit slot %d (%d px): large knobs go in the first slot"
                         % (h, row, SLOT_H[row]))
    return PANEL_Y + TITLE_H + SLOT_Y[row] + (SLOT_H[row] - h) // 2


def lit_case(chain):
    """IndexedEnabling handles that hold while every switch of a chain is on."""
    return [power_vis(p, True) for p in chain]


def off_cases(chain):
    """One handle list per way a chain can be off (IndexedEnabling only ANDs): the first switch off;
    the first on and the second off; ... Exactly one holds whenever the chain is off."""
    return [[power_vis(q, True) for q in chain[:i]] + [power_vis(chain[i], False)] for i in range(len(chain))]


def chain_text(scene, name, text, box, size, lit_colour, chain, style=EMPH, underline=None, last_out=None):
    """Text lit while every switch of `chain` is on (a panel title under its module and section switch),
    dim otherwise; always lit with no chain. last_out: the text while only the chain's last switch is
    off (a panel whose IN switch lives in another panel says so: "COMPRESSOR · OUT")."""
    x, y, w, h = box
    if not chain:
        scene.text(name, text, x, y, w, h, size, lit_colour, style, own_image=True, underline=underline)
        return
    scene.text(name + " on", text, x, y, w, h, size, lit_colour, style, visible=lit_case(chain), underline=underline)
    for i, case in enumerate(off_cases(chain)):
        t = last_out if (last_out and i == len(chain) - 1) else text
        scene.text("%s off %d" % (name, i), t, x, y, w, h, size, OFF_TEXT, style, visible=case,
                   underline=OFF_TEXT if underline else None, fit=t is not text)


def panel_module_of(panel, power):
    """The module a panel shows: its own power switch's, else the page's, else (a MAIN panel) the one
    module all its switched rows belong to."""
    if panel.get("power") or power:
        return module_of_power(panel.get("power") or power)
    rows = [c for c in panel["controls"] if c]
    powers = {(c[-1] if isinstance(c[-1], dict) else {}).get("power") for c in rows} - {None}
    return module_of_power(powers.pop()) if len(powers) == 1 else None


def build_panel(scene, col, panel, qlinks, power=None):
    """One Q-Link column: up to four rows, row r in knob slot r (None = an empty slot). Each control:
    its knob or buttons, a short caption, and its live value as plain text.

    A panel is live while its chain of switches is on: the module's power (panel "power", else the
    page's) and, for a section, its IN switch (panel "section": the switch's parameter; it may govern
    several panels). While any is off, a cover dims every caption and label, knobs show their grey
    twin (same position), values turn grey and lit switches show "armed". The section's own switch is
    drawn above the section's cover, so it stays readable while its section is out. A row can name its
    own section ({"section": ...}: one row of a panel) or its own module ({"power": ...}: MAIN pages)."""
    px = PANEL_X[col]
    ppower = panel.get("power", power)
    section = panel.get("section")
    pchain = [p for p in (ppower, section) if p]

    def build_row(row, ctl):
        kind = ctl[0]
        opts = ctl[-1] if isinstance(ctl[-1], dict) else {}
        vis = None if not opts.get("visible") or isinstance(opts["visible"][1], (list, tuple)) else visible_handle(opts["visible"])
        h = ROW_H[kind]
        y = slot_y(row, h)
        own2 = None
        if "power" in opts:                      # a MAIN row: its own module
            own, rchain = opts["power"], [opts["power"]]
            if PIXEL and opts.get("section"):    # and a governor within it (RESONANCE under CUTOFF, critique 13)
                own2 = opts["section"]
                rchain = rchain + [own2]
        elif opts.get("section"):                # one row of the panel: its own section switch
            own, rchain = opts["section"], pchain + [opts["section"]]
        elif PIXEL and section and ctl[0] in ("knobL", "knobS") and ctl[1] == section:
            own, rchain = None, [p for p in pchain if p != section]   # a governor knob inside the section it governs
            # (RANGE's BLEND, critique 12) is its own control: lit at Off, as it is on OSC, never its own grey twin
        else:
            own, rchain = None, pchain
        if own == ppower:
            own = None

        def row_text(name, text, box, size, colour, visible=vis, fit=False, style=EMPH, just="left verticallyCentred",
                     own_image=False):
            x, yy, w, hh = box
            V = [v for v in (visible if isinstance(visible, list) else [visible]) if v]   # a list: a chosen segment's word
            if own and own2:       # two switches: lit while both are on, dim while either is off
                if fit:
                    size, style = fit_face(text, size, style, w)
                scene.text(name + " on", text, x, yy, w, hh, size, colour, style, just,
                           visible=V + lit_case([own, own2]))
                with scene.above_veil():
                    for i, case in enumerate(off_cases([own, own2])):
                        scene.text("%s off %d" % (name, i), text, x, yy, w, hh, size,
                                   OFF_SWITCH_TEXT if colour == TEXT else OFF_TEXT, style, just, visible=V + case)
            elif own:
                if fit:
                    size, style = fit_face(text, size, style, w)
                scene.text(name + " on", text, x, yy, w, hh, size, colour, style, just, visible=V + [power_vis(own, True)])
                with scene.above_veil():   # already dim: the module's cover must not dim it again (critique 7)
                    scene.text(name + " off", text, x, yy, w, hh, size, OFF_SWITCH_TEXT if colour == TEXT else OFF_TEXT, style,
                               just, visible=V + [power_vis(own, False)])
            else:
                scene.text(name, text, x, yy, w, hh, size, colour, style, just, visible=V or None, fit=fit,
                           own_image=own_image)

        def place(defname, param, box, vis=vis, handle_name=None):
            """The control, and its switched-off twin whenever a switch of its chain is off."""
            chain = [p for p in rchain if p != param]
            twin = unpowered_name(defname, param, opts) if chain else None
            if not twin:
                scene.instance(defname, param, *box, visible=vis, handle_name=handle_name)
                return
            scene.instance(defname, param, *box, visible=[vis] + lit_case(chain), handle_name=handle_name)
            for case in off_cases(chain):
                scene.instance(twin, param, *box, visible=[vis] + case, handle_name=handle_name)

        if kind == "buttons2":
            (p1, t1), (p2, t2), caption = ctl[1], ctl[2], ctl[3]
            by = BTN_Y if caption else BTN_YC
            tones = opts.get("tones") or [opts.get("tone")] * 2
            if caption:
                row_text("cap %s" % p1, caption, (px + 16, y + CAP_Y, 268, 26), CAP_SIZE, MUTED)
            for i, (p, t) in enumerate(((p1, t1), (p2, t2))):
                bx = 16 + i * 137
                lit_fill(scene, "%s fill" % p, p, "half", tones[i], (px + bx, y + by, 131, BTN_H), vis,
                         [q for q in rchain if q != p])
                row_text("%s text" % p, t, (px + bx + 26, y + by, 131 - 30, BTN_H), BTN_TEXT, TEXT, fit=True,
                         just="horizontallyCentred verticallyCentred",          # clear of the LED
                         own_image=(tones[i] or "on") in FILL_TONES)            # over its fill, not baked under it
                d = ("plButtonHalf" if caption else "plButtonHalfC") + ("R" if i else "") + tone_suffix({"tone": tones[i]})
                place(d, p, (px + bx, y, 131, h))
            if (tones[0] != "monitor" or opts.get("qlink")) and opts.get("qlink", True) is not False:   # SOLO, MUTE: touch
                qlinks[13 + col - 4 * row] = PARAMS[p1]          # only (critique 7); {"qlink": False}: a pair touch only, as its
                                                                 # right-hand key always is (critique 15: half a pair on a knob)
            return
        if kind == "pushes2":           # two momentary keys side by side (RANDOMIZE | BACK): no Q-Link, no lasting state
            for i, (p, t) in enumerate((ctl[1], ctl[2])):
                bx = 16 + i * 137
                scene.decor.append(("pushface", (px + bx, y + BTN_YC, 131, BTN_H)))
                row_text("%s text" % p, t, (px + bx, y + BTN_YC, 131, BTN_H), BTN_TEXT, TEXT, fit=True,
                         just="horizontallyCentred verticallyCentred")
                scene.instance("plPushHalf", p, px + bx, y, 131, h, visible=vis, handle_name="ResetOnGestureEnd/%s" % handle(p))
            return
        param, caption = ctl[1], ctl[2]
        if kind == "button":
            opts = dict(opts, caption=bool(caption))
        hn = "ResetOnGestureEnd/%s" % handle(param) if kind == "push" else None
        if opts.get("visible"):    # one copy per choice it shows for (IndexedEnabling takes one index)
            passes = [visible_handle((opts["visible"][0], i)) for i in shown_indices(opts)]
        else:
            passes = [None]
        for vis in passes:
            def vtext(name, text, box, size, colour, fit=False, just="left verticallyCentred", vis=vis, own_image=False,
                      style=EMPH, when=None):
                row_text(name + ("" if vis is None else " %s" % vis.split("/")[1]), text, box, size, colour,
                         [vis, when] if when else vis, fit, style, just, own_image)

            place(definition_for(kind, param, opts), param, (px, y, PANEL_W, h), vis=vis, handle_name=hn)
            if kind in ("knobL", "knobLMenu", "knobS", "knobSMenu"):
                geo = KNOB_L if kind in ("knobL", "knobLMenu") else KNOB_S
                vx, vw = geo["value"][0] + LABEL_INSET, geo["value"][2] - LABEL_INSET
                cy = y + geo["cap"]
                vtext("cap %s" % param, caption, (px + vx, cy, vw, 26), CAP_SIZE, MUTED)
                if kind.endswith("Menu"):        # double-tap opens the list: a small list mark after the caption
                    cw = measure(caption, CAP_SIZE, EMPH)
                    scene.image("list %s" % param, "list_mark.png", int(px + vx + cw + 10), cy + 8, 14, 11, vis)
                if geo is KNOB_S:
                    glyph_row(scene, param, caption, px, y, vis, [p for p in rchain if p != param],
                              bool(opts.get("bipolar")))
            elif caption:
                vtext("cap %s" % param, caption, (px + 16, y + CAP_Y, 268, 26), CAP_SIZE, MUTED)
            fchain = [p for p in rchain if p != param]
            if kind == "seg":
                labels = opts.get("labels") or [c.upper() for c in CHOICES[param]]
                n = len(CHOICES[param])
                order = list(opts.get("order") or range(n))
                boxes = seg_layout(n)
                for p, (bx, by, bw, bh) in enumerate(boxes):       # violet / magenta choices: their fill under the text
                    tag = "" if vis is None else " " + vis.split("/")[1]
                    if order[p] in opts.get("active", ()):
                        lit_fill(scene, "%s fill %d%s" % (param, p, tag), param,
                                 "seg%d" % n, "monitor" if opts.get("monitor") else "on", (px + bx, y + by, bw, bh),
                                 vis, fchain, order[p], n)
                    elif RETRO:      # critique 14: the chosen choice's face filled (its word cream over it, the others muted)
                        sel_fill(scene, "%s sel %d%s" % (param, p, tag), param, n, (px + bx, y + by, bw, bh), vis, fchain,
                                 order[p])
                sstyle = EMPH        # one face for the row: pixel when every choice fits its pixel face, else all Titillium
                if RETRO and not all(pixel_fits(labels[order[p]], BTN_TEXT, EMPH, b[2]) for p, b in enumerate(boxes)):
                    sstyle = PLAIN   # (device check 2026-11-30: "3 kHz | 1.5 kHz | 750 Hz | OFF" had mixed faces)
                pad = 6 if sstyle == PLAIN else 0     # Titillium keys: 5 px clear of the bevel each side
                size = min(fit_size(labels[order[p]], BTN_TEXT, sstyle, b[2] - pad) for p, b in enumerate(boxes))   # one size for the row
                for p, (bx, by, bw, bh) in enumerate(boxes):
                    if RETRO:        # critique 14: every word muted, and the chosen one cream over its fill (an image of its
                        vtext("%s seg %d" % (param, p), labels[order[p]], (px + bx, y + by, bw, bh), size, SEG_OFF_TEXT,
                              just="horizontallyCentred verticallyCentred", style=sstyle)     # own, shown while chosen)
                        vtext("%s segc %d" % (param, p), labels[order[p]], (px + bx, y + by, bw, bh), size, TEXT,
                              just="horizontallyCentred verticallyCentred", own_image=True, style=sstyle,
                              when=on_vis(param, order[p], n))
                        continue
                    vtext("%s seg %d" % (param, p), labels[order[p]], (px + bx, y + by, bw, bh), size, TEXT,
                          just="horizontallyCentred verticallyCentred", own_image=order[p] in opts.get("active", ()),
                          style=sstyle)
            elif kind in ("button", "push"):
                ty = BTN_Y if (kind == "button" and caption) else BTN_YC
                if kind == "push":           # its raised face is drawn under the text (Fill-Under-Text); the key image is its edge
                    scene.decor.append(("pushface", (px + 16, y + ty, 268, BTN_H)))
                if kind == "button":
                    lit_fill(scene, "%s fill%s" % (param, "" if vis is None else " " + vis.split("/")[1]), param, "wide",
                             opts.get("tone"), (px + 16, y + ty, 268, BTN_H), vis, fchain)
                vtext("%s text" % param, ctl[3], (px + 16, y + ty, 268, BTN_H), BTN_TEXT, TEXT, fit=True,
                      just="horizontallyCentred verticallyCentred",
                      own_image=kind == "button" and (opts.get("tone") or "on") in FILL_TONES)
        if opts.get("visible"):
            with scene.above_veil():     # a stand-in is already dimmed: the module's cover must not dim it again
                ghost_row(scene, kind, param, caption, opts, px, y, h, row_text)
        # Q-Link column `col`, row `row` from the top: hardware knob 13 + col - 4 * row. A push button
        # (RANDOMIZE) gets none: a knob turned through it would fire it, with no way back (critique 5).
        # Nor does a monitor toggle (LISTEN, a band SOLO, the vinyl LISTEN choice): a stray turn would
        # replace what you hear (critique 7). {"qlink": True} keeps one on its knob (PLATTER STOP).
        monitor = opts.get("tone") == "monitor" or opts.get("monitor")
        if kind != "push" and (not monitor or opts.get("qlink")) and opts.get("qlink", True) is not False:   # {"qlink": False}: touch only
            qlinks[13 + col - 4 * row] = PARAMS[param]

    if len(panel["controls"]) > GRID_ROWS:
        raise SystemExit("make_skin: panel %r has %d rows; this grid has %d" % (panel["title"], len(panel["controls"]), GRID_ROWS))
    rows = [(r, c) for r, c in enumerate(panel["controls"]) if c is not None]
    switch_rows = [(r, c) for r, c in rows if section and c[0] != "buttons2" and c[1] == section]
    for r, c in rows:
        if (r, c) not in switch_rows:
            build_row(r, c)
    module = panel_module_of(panel, power)
    scene.plates[col] = hue_of(module)
    controls = list(panel["controls"]) + [None] * (GRID_ROWS - len(panel["controls"]))
    row = 0
    while row < GRID_ROWS:      # empty slots (runs of them merge): a window onto the module's art, its emblem once a page
        if controls[row] is not None:
            row += 1
            continue
        end = row
        while end + 1 < GRID_ROWS and controls[end + 1] is None:
            end += 1
        top = PANEL_Y + TITLE_H + SLOT_Y[row]
        bottom = PANEL_Y + TITLE_H + SLOT_Y[end] + SLOT_H[end]
        art_slot(scene, (px + 16, top + 8, PANEL_W - 32, bottom - top - 16), module, powers=pchain)
        row = end + 1
    # The switched-off covers (over the panel's text, under its controls): the section's first, then
    # its own switch (readable while the section is out), then the module's.
    cases = list(zip(pchain, off_cases(pchain)))
    for i, (p, case) in enumerate(cases):
        if p == section:
            scene.image("veil %d s" % col, "veil.png", px + 2, PANEL_Y + 3, PANEL_W - 4, PANEL_H - 6, case)
    for r, c in switch_rows:
        build_row(r, c)
    for i, (p, case) in enumerate(cases):
        if p != section:
            scene.image("veil %d" % col, "veil.png", px + 2, PANEL_Y + 3, PANEL_W - 4, PANEL_H - 6, case)
    scene.release_held()      # grey glyph twins and stand-ins: over the covers (dimmed once)
    base, light = hue_of(module)
    tbox = (px + TITLE_X, PANEL_Y + 6, PANEL_W - TITLE_X - (8 if RETRO else 16), 33)   # 8-bit: to the plate's inner edge
    tp = title_powers(panel)
    if tp:            # names several modules (MAIN): dims when all of them are off
        any_power_text(scene, "title %s" % panel["title"], panel["title"], tbox, 18, argb(light), tp,
                       underline=None if RETRO else argb(base))     # the 8-bit chrome: the header plate's rule instead
    else:     # a section switch that lives in another panel (COMPRESSOR IN): the title says OUT while it is off
        out = (panel.get("out_title") or panel["title"] + panel.get("out", " · OUT")) if section and not switch_rows else None
        # "out_title": the whole text while the section is off (POST EQ · OUT, 1.2.1); "out": the
        # governor's own word (critique 11: RANGE greyed with no reason on the page; its titles read · BLEND OFF)
        chain_text(scene, "title %s" % panel["title"], panel["title"], tbox, 18, argb(light), pchain,
                   underline=None if RETRO else argb(base), last_out=out)


def fit_size(text, size, style, w):
    while size > 11 and measure(text, size, style) > w - 4:
        size -= 0.5
    return size


def pixel_fits(text, size, style, w):
    """In the 8-bit chrome: is `text` drawn in its own pixel face in a box w wide (False: Titillium)?"""
    import retro
    role = retro.role_for(text, size, style)
    return bool(role) and retro.covers(role, text) and retro.fits(role, text, w - 4)


def fit_face(text, size, style, w, pad=4):
    """The (size, style) that fits `text` in a box w wide. The pixel faces do not scale, so in the 8-bit chrome a
    word that is too wide for its face is not shrunk (that changed nothing, then each word of a row fell back on
    its own: device check 2026-11-30): it goes Titillium (PLAIN), shrunk to fit like any other text."""
    if RETRO and style != PLAIN:
        import retro
        if retro.pick(text, size, style, w - pad):    # its face or a smaller pixel one (a stand-in: "MPC2000 ONLY")
            return size, style
        if retro.role_for(text, size, style):
            style = PLAIN
    return fit_size(text, size, style, w), style


def graph_cols(tab):
    """The columns the response graph spans: its "graph" entries in the page's panels, else every column after
    the panels (the graph to the screen's edge, as before critique 14)."""
    panels = tab.get("panels", [])
    cols = [i for i, p in enumerate(panels) if p == "graph"]
    return cols or list(range(len(panels), 4))


def graph_free_cols(tab):
    """The columns beside the graph: a panel's, with a window above it where the graph has no strip."""
    return [c for c in range(4) if c not in graph_cols(tab)]


def graph_span(tab):
    """The graph panel's x and width (from its first column to its last column's edge)."""
    cols = graph_cols(tab)
    return PANEL_X[cols[0]], PANEL_X[cols[-1]] + PANEL_W - PANEL_X[cols[0]]


def build_graph(scene, tab):
    gx, gy, gw, gh = GRAPH
    base, light = hue_of(module_of(tab))
    chain = [tab["power"]] if tab.get("power") else []
    scene.plates["graph"] = (base, light)     # the 8-bit chrome: its header plate, as every panel's (device check 2026-11-30)
    chain_text(scene, "graph title", "RESPONSE", (PANEL_X[1] + 16, GRAPH_TOP + 6, 400, 33), 18, argb(light), chain,
               underline=None if RETRO else argb(base))
    for model, key in ((0, "2000"), (1, "3000")):
        top, bottom, step = GRAPH_SCALE[key]
        vis = visible_handle(("Outs Model", model))
        db = top
        while db >= bottom - 1e-9:
            y = gy + (top - db) / (top - bottom) * (gh - 1)
            scene.text("db %s %g" % (key, db), ("%+g" % db) if abs(db) > 1e-9 else "0 dB", gx - 56, int(round(y)) - 11, 48, 22, 14,
                       MUTED if abs(db) < 1e-9 else DIM, EMPH, "right verticallyCentred", visible=vis)
            db -= step
    for hz, txt in ((20, "20"), (100, "100"), (1000, "1k"), (10000, "10k"), (20000, "20k")):
        x = gx + math.log10(hz / 20.0) / 3.0 * gw
        scene.text("hz %d" % hz, txt, int(x) - 30, gy + gh + 8, 60, 22, 14, DIM, EMPH, "horizontallyCentred verticallyCentred")
    vis2000 = visible_handle(("Outs Model", 0))
    vis3000 = visible_handle(("Outs Model", 1))
    on = lit_case(chain)
    # MPC2000: the grid lines are 1 px images under the curve, so its 11-frame strip keeps only the rows the curves use
    top, bottom, step = GRAPH_SCALE["2000"]
    db = top
    while db >= bottom - 1e-9:
        if abs(db) > 1e-9:
            yy = gy + int(round((top - db) / (top - bottom) * (gh - 1)))
            data = G.obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", "graph_grid.png"))
            scene.item(G.entry("grid 2000 %g" % db, "Image", data, bounds(gx + 1, yy, gw - 2, 1), "No", "Show", "Always",
                               invalidating=[vis2000]),
                       ("textimg", "graph_grid.png", (gx + 1, yy), [vis2000]))
        db -= step
    c0, c1 = curve_rows()
    strip = G.obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", "curve_2000.png"),
                  ("numFrames", AIR_FRAMES), ("handleName", handle("Outs Air")))
    scene.item(G.entry("curve 2000", "Image", strip, bounds(gx, gy + c0, gw, c1 - c0), "No", "Show", "Always",
                       invalidating=[vis2000] + on),
               ("curve", "curve_2000.png", (gx, gy + c0, gw, c1 - c0), [vis2000] + on))
    img = G.obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", "curve_3000.png"))
    scene.item(G.entry("curve 3000", "Image", img, bounds(gx, gy, gw, gh), "No", "Show", "Always", invalidating=[vis3000] + on),
               ("curve", "curve_3000.png", (gx, gy, gw, gh), [vis3000] + on))
    # (critique 14: no MPC2000 / MPC3000 legend: the MODEL switch beside the graph already says which curve this is)
    if chain:       # OUTS off (bypassed): the true response, a flat grey line at 0 dB on the model's grid
        off = power_vis(chain[0], False)

        def line_img(name, fname, y, h):
            data = G.obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", fname))
            for vis, key in ((vis2000, "2000"), (vis3000, "3000")):
                top, bottom, _step = GRAPH_SCALE[key]
                scene.item(G.entry("%s %s" % (name, key), "Image", data, bounds(gx + 1, y(top, bottom), gw - 2, h), "No", "Show",
                                   "Always", invalidating=[vis, off]),
                           ("textimg", fname, (gx + 1, y(top, bottom)), [vis, off]))

        def grid_y(db):
            return lambda top, bottom: gy + int(round((top - db) / (top - bottom) * (gh - 1)))

        for key in ("3000",):         # the MPC2000 grid is always drawn (above)
            top, bottom, step = GRAPH_SCALE[key]
            vis = vis3000
            db = top
            while db >= bottom - 1e-9:
                if abs(db) > 1e-9:
                    yy = grid_y(db)(top, bottom)
                    data = G.obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", "graph_grid.png"))
                    scene.item(G.entry("grid %s %g" % (key, db), "Image", data, bounds(gx + 1, yy, gw - 2, 1), "No", "Show",
                                       "Always", invalidating=[vis, off]),
                               ("textimg", "graph_grid.png", (gx + 1, yy), [vis, off]))
                db -= step
        line_img("flat", "graph_flat.png", lambda top, bottom: grid_y(0.0)(top, bottom) - 1, 3)


# ---- the temporary TEST tab: which forms of a fixed-text Label does the MPC draw? ----------
TEST_ROWS = ['Label "Text", handleName "Invalid"',
             'Label "Text", handleName "Parameter 0"',
             'Label "Name", handle "WithName[HELLO 3]/Parameter 0"',
             'Label "Text" inside a component (Data remapped)',
             'Label "Value", handle "Parameter 0" (draws: control)']
TEST_BOX_X, TEST_BOX_W, TEST_ROW_H = 660, 560, 48


def test_row_y(i):
    return PANEL_Y + 56 + i * 76


def build_test(scene):
    x0 = PANEL_X[0]
    scene.text("test intro", "Temporary. Which boxes on the right show a word? Take a viewer screenshot of this tab.",
               STRIP[0] + 16, STRIP[1] + 10, STRIP[2] - 32, 28, 17, MUTED)
    scene.text("test intro 2", "Everything else on this screen is drawn into the images, so it always shows.",
               STRIP[0] + 16, STRIP[1] + 40, STRIP[2] - 32, 28, 17, DIM)
    scene.text("t title", "TEXT LABEL TEST", x0 + 16, PANEL_Y + 6, 600, 30, 18, ACCENT_LIGHT, EMPH)
    for i, desc in enumerate(TEST_ROWS):
        y = test_row_y(i)
        scene.text("n%d" % i, str(i + 1), x0 + 16, y, 40, TEST_ROW_H, 26, ACCENT_LIGHT, EMPH)
        scene.text("d%d" % i, desc, x0 + 64, y, TEST_BOX_X - x0 - 88, TEST_ROW_H, 17, MUTED)
        box = (TEST_BOX_X + 8, y, TEST_BOX_W - 16, TEST_ROW_H)
        word = "HELLO %d" % (i + 1)
        if i == 3:
            scene.instance("plTestText", "Output", TEST_BOX_X, y, TEST_BOX_W, TEST_ROW_H)
            continue
        if i == 0:
            data = label_data("Text", TEXT, 34, REG, "left verticallyCentred", word, handle_name="Invalid")
        elif i == 1:
            data = label_data("Text", TEXT, 34, REG, "left verticallyCentred", word, handle_name=handle("Output"))
        elif i == 2:
            data = label_data("Name", TEXT, 34, REG, handle_name="WithName[%s]/%s" % (word, handle("Output")))
        else:
            data = label_data("Value", TEXT, 34, REG, handle_name=handle("Output"))
        scene.labels.append(G.entry("test label %d" % (i + 1), "Label", data, bounds(*box), "No", "Show", "Always"))


def build_tab(ti, tab, meter):
    scene = Scene(tab["name"].lower().replace(" ", "_"))
    qlinks = {}
    build_header(scene, tab, meter)
    if tab.get("test"):
        build_test(scene)
        rects = []
    else:
        if tab.get("deck") and tab["deck"] in PARAMS:   # the deck's record label is the page's emblem
            scene.marked.add(module_of(tab))
        dims = tab.get("power") and tab.get("strip") and tab.get("strip") != "chain"   # the strip dims with its module
        cell_pw = (tab.get("echo") or {}).get("powers") if tab.get("strip") == "echo" else None
        if cell_pw and meter:   # critique 11: each cell dims with its own line, not with the page (Athanor's DELAY
            line_pw = tab.get("power") if echo_line(tab) is not None else None   # page greyed live SLAP and PLATE);
            scene.strip_power = line_pw     # cell 0 is the page's line (the global OUT CLIP never dims)
            build_strip(scene, tab, meter)
            scene.strip_power = None
            for col, pw in enumerate([line_pw] + list(cell_pw)):
                if pw:
                    cx, cw = strip_cell_span(col)
                    scene.image("strip veil %d" % col, "strip_veil_c%d.png" % col, cx, STRIP[1] + 2, cw, STRIP[3] - 4,
                                power_vis(pw, False))
            scene.release_strip_dims()
            dims = False
        else:
            scene.strip_power = tab["power"] if dims else None
            build_strip(scene, tab, meter)
            scene.strip_power = None
        if dims:
            x, y, w, h = STRIP
            scene.image("strip veil", "strip_veil.png", x + 2, y + 2, w - 4, h - 4, power_vis(tab["power"], False))
            scene.release_strip_dims()          # its read-outs in Text Dim, over the cover (dimmed once)
        for col, panel in enumerate(tab["panels"]):
            if panel == "deck":     # the turntable in this one column (the pixel look, critique 8: LEVEL keeps column 4)
                build_deck(scene, tab, (PANEL_X[col], PANEL_Y, PANEL_W, PANEL_H))
                if tab.get("power"):    # dimmed with its module, like every window of a module that is off
                    scene.image("deck veil", "veil.png", PANEL_X[col] + 2, PANEL_Y + 3, PANEL_W - 4, PANEL_H - 6,
                                power_vis(tab["power"], False))
                continue
            if panel == "graph":    # a column the response graph spans (critique 14: OUTS' MIX · LEVEL in column 4)
                continue
            if panel is None:   # a column left free between panels (so a repeated panel keeps its column): art
                x0 = PANEL_X[col]
                art_slot(scene, (x0, PANEL_Y, PANEL_W, PANEL_H), module_of(tab), "artpanel", powers=[tab.get("power")])
                if tab.get("power"):
                    scene.image("art veil %d" % col, "veil.png", x0 + 2, PANEL_Y + 3, PANEL_W - 4, PANEL_H - 6,
                                power_vis(tab["power"], False))
                continue
            build_panel(scene, col, panel, qlinks, tab.get("power"))
        n = len(tab["panels"])
        if not tab.get("graph") and n < 4:   # columns without a panel: one art panel across them, a window onto the art
            x0, x1 = PANEL_X[n], PANEL_X[3] + PANEL_W
            if tab.get("deck") and tab["deck"] in PARAMS:
                build_deck(scene, tab, (x0, PANEL_Y, x1 - x0, PANEL_H))
            else:
                art_slot(scene, (x0, PANEL_Y, x1 - x0, PANEL_H), module_of(tab), "artpanel", powers=[tab.get("power")])
            if tab.get("power"):
                vname = "veil.png" if x1 - x0 == PANEL_W else "veil_%d.png" % (x1 - x0)
                scene.image("art veil", vname, x0 + 2, PANEL_Y + 3, x1 - x0 - 4, PANEL_H - 6, power_vis(tab["power"], False))
        if tab.get("graph"):
            build_graph(scene, tab)
            x, y, w, h = STRIP     # the corners the graph leaves above the panels beside it: windows onto the art
            for col in graph_free_cols(tab):
                corner = (PANEL_X[col], y, PANEL_W, PANEL_Y - y - 8)
                scene.decor.append(("art", corner, module_of(tab), None, (tab["power"],) if tab.get("power") else ()))
                if tab.get("power"):   # dims with OUTS, like every other window of a module that is off
                    scene.image("corner veil %d" % col, "window_veil_%dx%d.png" % corner[2:], *corner,
                                visible=power_vis(tab["power"], False))
        rects = [bounds(PANEL_X[c], PANEL_Y, PANEL_W, PANEL_H) for c in range(len(tab["panels"]))]
        if tab.get("graph") and "graph" in tab["panels"]:   # the graph's columns: one frame round the whole graph (critique 14)
            gx0, gw0 = graph_span(tab)
            for c in graph_cols(tab):
                rects[c] = bounds(gx0, GRAPH_TOP, gw0, PANEL_Y + PANEL_H - GRAPH_TOP)
        plan_windows(scene, tab)
        window_motion(scene, tab)
    comp = G.component_definition([], scene.entries, BG, bg_image="bg_%s.png" % tab["name"].lower().replace(" ", "_"))
    key, sub = tab["fn"]
    tab_obj = G.obj(("version", 1), ("tabName", tab.get("key", tab["name"])), ("fnKeyIndex", key), ("fnKeySubIndex", sub),
                    ("componentDefinition", comp), ("qlinkBoundsData", rects))
    return tab_obj, qlinks, scene


def assign_keys(tabs):
    """Function keys: tabs with the same "key" share one (pages = sub-tabs, cycled by pressing it
    again). The MPC shows 6 keys under the screen."""
    keys = []
    for tab in tabs:
        k = tab.get("key", tab["name"])
        if k not in keys:
            keys.append(k)
    for tab in tabs:
        k = tab.get("key", tab["name"])
        pages = [t for t in tabs if t.get("key", t["name"]) == k]
        tab["fn"] = (keys.index(k), pages.index(tab))
        if len(pages) > 1:
            tab["pages"] = [(p.get("short", p["name"]), module_of(p)) for p in pages]
    if len(keys) > 6:
        print("make_skin: WARNING: %d function keys; the MPC shows 6" % len(keys))
    return keys


def build_files(tabs, meter):
    assign_keys(tabs)
    tab_objs, qmaps, scenes, used = [], [], [], []
    for ti, tab in enumerate(tabs):
        t, q, s = build_tab(ti, tab, meter)
        tab_objs.append(t)
        qmaps.append(q)
        scenes.append(s)
        for d in s.used_defs:
            if d not in used:
                used.append(d)
    defs = [(name, definition(name)) for name in used]
    defs.append(("knob overlay", G.overlay_component("KnobOverlay", G.knob_overlay_data(False), BG)))
    defs.append(("knob overlay bipolar", G.overlay_component("KnobOverlay", G.knob_overlay_data(True), BG)))
    defs.append(("menu overlay", G.overlay_component("MenuOverlay", G.menu_overlay_data(), BG)))
    replacements = [G.obj(("key", handle(p)), ("value", list(CHOICES[p]))) for p in sorted(CHOICES, key=lambda n: PARAMS[n])]
    page_data = G.obj(
        ("version", 1),
        ("componentDefinitions", G.obj(("version", 2), ("importFiles", []),
                                       ("localComponentDefinitions", [G.obj(("key", k), ("value", v)) for k, v in defs]))),
        ("replacementStrings", replacements),
        ("info", G.obj(("version", 1), ("type", "CompleteDescription"))),
        ("tabs", tab_objs))
    tui = G.obj(("pageData", page_data))

    entries = []
    for tab, q in zip(tabs, qmaps):
        qmap = G.Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))
        key, sub = tab["fn"]
        entries.append(G.obj(("Tab", key + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap)))
    program = G.Obj(("Q-Link %d" % n, n - 1) for n in range(1, 17))
    qlinks = G.obj(("version", 4), ("info", G.obj(("version", 1), ("type", "CompleteDescription"))),
                   ("Screen Mode Q-Links", G.obj(("version", 4), ("map", entries))),
                   ("Program Mode Q-Links", program))
    return tui, qlinks, scenes


# --------------------------------------------------------------------------------------------
# Graphics
# --------------------------------------------------------------------------------------------
class Img:
    """Fast RGBA canvas for big flat images (axis-aligned rectangles, straight alpha)."""

    def __init__(self, w, h, colour=(0, 0, 0, 0)):
        self.w, self.h = w, h
        self.buf = bytearray(bytes(colour) * (w * h))

    def blend(self, i, c, cov=1.0):
        a = c[3] / 255.0 * cov
        if a <= 0.0:
            return
        o = i * 4
        da = self.buf[o + 3] / 255.0
        oa = a + da * (1.0 - a)
        for k in range(3):
            self.buf[o + k] = int(round((c[k] * a + self.buf[o + k] * da * (1.0 - a)) / oa))
        self.buf[o + 3] = int(round(oa * 255.0))

    def rect(self, x, y, w, h, c):
        x0, y0, x1, y1 = max(0, x), max(0, y), min(self.w, x + w), min(self.h, y + h)
        if x1 <= x0 or y1 <= y0:
            return
        if c[3] == 255:
            row = bytes(c) * (x1 - x0)
            for yy in range(y0, y1):
                s = (yy * self.w + x0) * 4
                self.buf[s:s + len(row)] = row
        else:
            for yy in range(y0, y1):
                for xx in range(x0, x1):
                    self.blend(yy * self.w + xx, c)

    def frame(self, x, y, w, h, c, t=1):
        self.rect(x, y, w, t, c)
        self.rect(x, y + h - t, w, t, c)
        self.rect(x, y, t, h, c)
        self.rect(x + w - t, y, t, h, c)

    def rows(self):
        return [bytes(self.buf[y * self.w * 4:(y + 1) * self.w * 4]) for y in range(self.h)]


def write_png(path, w, rows):
    K.write_png(path, w, rows)
    if REHUE is not None:
        from PIL import Image
        save_pil(Image.open(path).convert("RGBA"), path)


# ---- text (Pillow + Titillium Web) ----
_FONTS = {}


def ttf(em, style):
    from PIL import ImageFont
    key = (round(em * 4.0) / 4.0, style)
    if key not in _FONTS:
        _FONTS[key] = ImageFont.truetype(os.path.join(FONT_DIR, FONT_FILES.get(style, FONT_FILES["Regular"])), key[0])
    return _FONTS[key]


def tracking(text, em):
    """Auxiox headings are uppercase with wide letter-spacing: 0.06 em for all-caps text."""
    return 0.06 * em if text.upper() == text and any(c.isalpha() for c in text) else 0.0


def text_width(text, f, track):
    return f.getlength(text) if not track else sum(f.getlength(c) for c in text) + track * (len(text) - 1)


def measure(text, em, style):
    """A baked text's width in the face draw_text will draw it in (a pixel face in the 8-bit chrome)."""
    if RETRO and style != PLAIN:
        import retro
        role = retro.pick(text, em, style)
        if role:
            return retro.measure(role, text)
    return text_width(text, ttf(em, style), tracking(text, em))


def draw_text(draw, text, box, em, fill, style, just, warn=True, mpc=False):
    """One line, laid out like an MPC label: the line box centred vertically, aligned per `just`. mpc=True: text
    the MPC itself draws (a value label, its own header and keys, in the previews): always Titillium."""
    x, y, w, h = box
    if RETRO and not mpc and style != PLAIN:
        import retro
        role = retro.pick(text, em, style, w + 0.5)
        if role:
            retro.draw(draw, role, text, box, fill, just)
            return
    f = ttf(em, style)
    track = tracking(text, em)
    width = text_width(text, f, track)
    if warn and width > w + 0.5:
        print("make_skin: WARNING: text %r is %d px wide in a %d px box" % (text, width, w))
    if "horizontallyCentred" in just:
        tx = x + (w - width) / 2.0
    elif just.startswith("right"):
        tx = x + w - width
    else:
        tx = x
    tx = math.floor(tx + 0.5)        # whole pixels, half up: the same word in a key and in its own image lands alike
    ty = y + h / 2.0
    if not track:
        draw.text((tx, ty), text, font=f, fill=fill, anchor="lm")
        return
    for c in text:
        draw.text((tx, ty), c, font=f, fill=fill, anchor="lm")
        tx += f.getlength(c) + track


def save_pil(img, path):
    if REHUE is not None:
        img = rehue_image(img)
    img.save(path, optimize=True)


def text_image(path, text, size, em, colour, style, just, underline=None):
    """Text on a transparent image (straight alpha, as the MPC expects). underline: (ARGB colour,
    width) for a bar 3 px tall along the bottom (the text then sits in the rows above it)."""
    from PIL import Image, ImageDraw
    w, h = size
    th = h - 4 if underline else h
    mask = Image.new("L", (w, h), 0)
    draw_text(ImageDraw.Draw(mask), text, (0, 0, w, th), em, 255, style, just)
    r, g, b, a = rgba(colour)
    out = Image.new("RGBA", (w, h), (r, g, b, 0))
    out.putalpha(mask if a == 255 else mask.point(lambda v: v * a // 255))
    if underline:
        colour_u, uw = underline
        ImageDraw.Draw(out).rectangle([0, h - 3, int(uw) - 1, h - 1], fill=rgb4(colour_u))
    save_pil(out, path)


def rgb4(argb):
    return tuple(rgba(argb))


def panel_bg(bg, x, y, w, h, title_x=None, plate=None):
    """A rack module: it stands off the page (a soft shadow below it, offset 4 px, blur 6 px), with a
    lit top edge and a dark bottom edge, lit from above like the knobs. No outline: the MPC draws the
    Q-Link rectangle around the active one. title_x: bake the title underline (titles that are not
    their own images)."""
    from PIL import Image, ImageDraw, ImageFilter
    sh = Image.new("RGBA", bg.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).rectangle([x + 2, y + 4, x + w - 3, y + h + 3], fill=(0, 0, 0, 190))
    bg.alpha_composite(sh.filter(ImageFilter.GaussianBlur(6)))
    if RETRO:                    # a pixel window (retro.panel); plate = the module's (base, light): its header plate
        import retro
        retro.panel(bg, x, y, w, h, glass_fill(x, y, w, h),
                    (art._mix(plate[0], INK, 0.84)[:3] + (214,), plate[0][:3] + (230,)) if plate else None)
        return
    if PIXEL:                    # dark glass: the world shows through, frosted; a lit rim along the top and sides
        bg.paste(glass_fill(x, y, w, h), (x, y))
        rim = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        dr = ImageDraw.Draw(rim)
        dr.line([(0, 0), (w - 1, 0)], fill=(255, 255, 255, 46))
        dr.line([(0, 1), (w - 1, 1)], fill=(255, 255, 255, 12))
        dr.line([(0, 1), (0, h - 2)], fill=(255, 255, 255, 14))
        dr.line([(w - 1, 1), (w - 1, h - 2)], fill=(255, 255, 255, 8))
        dr.line([(0, h - 1), (w - 1, h - 1)], fill=(0, 0, 0, 200))
        bg.alpha_composite(rim, (x, y))
        d = ImageDraw.Draw(bg)
    else:
        bg.alpha_composite(art.vgradient(w, h, PANEL_RGB[0][:3] + (PANEL_ALPHA,), PANEL_RGB[1][:3] + (PANEL_ALPHA + 8,)), (x, y))
        d = ImageDraw.Draw(bg)
        d.line([(x, y), (x + w - 1, y)], fill=PANEL_EDGE[0])
        d.line([(x, y + 1), (x + w - 1, y + 1)], fill=art._mix(PANEL_EDGE[0], PANEL_RGB[0], 0.6))
        d.line([(x, y + h - 1), (x + w - 1, y + h - 1)], fill=PANEL_EDGE[1])
    if title_x is not None:
        d.rectangle([x + title_x, y + 36, x + title_x + 27, y + 38], fill=rgb4(ACCENT))


def well(bg, x, y, w, h, radius=4, fill=None):
    """A recessed area: dark fill, a shadow along the top, a faint lit edge along the bottom."""
    if RETRO:
        import retro
        retro.well(bg, x, y, w, h, tuple(fill or WELL_RGB[0]))
        return
    from PIL import ImageDraw
    d = ImageDraw.Draw(bg)
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius, fill=fill or WELL_RGB[0], outline=WELL_RGB[1])
    d.line([(x + radius, y + 1), (x + w - 1 - radius, y + 1)], fill=WELL_RGB[2], width=2)
    d.line([(x + radius, y + h - 1), (x + w - 1 - radius, y + h - 1)], fill=(60, 50, 70, 255))


def draw_window(d, x, y, w, h):
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], 4, fill=(22, 22, 22, 255), outline=(48, 48, 48, 255))
    d.line([(x + 4, y + 1), (x + w - 5, y + 1)], fill=(10, 10, 10, 255))


_SHOWN = set()    # the subjects a page's windows already show (plan_windows; reset for each page)
SUBJECTS = (("hero", 90.0), ("dog", 70.0), ("landmark", 55.0), ("orb", 35.0))   # what a small window frames, and its weight
                                                                                    # (above any liveliness: the character first)
HERO_MIN_H = 200   # the character only in windows this tall (two rows), whole with its feet (critique 10: the one-row
                   # windows had cut it below the knee, and Athanor's star-gazer had all but vanished in them)
BODY = {"landmark": "landmark body"}   # LAYOUT's key for a subject's whole extent, where that is more than a window must frame
CURRENT_PLAN = {}  # rect -> (crop x, crop y, nothing framed?): the page being drawn (window_motion, render_background)
_SMOKE_MEMO = {}   # (family, rect, crop, smoke, tint) -> alpha: every moment of a window keeps its still's smoke
_CROPS = []        # (family, page, key, w, h, crop x, crop y, subject): the windows planned so far (critique 9)
_PROPS_USED = []   # (family, page, prop): the far props planned so far (critique 12: least-used first, never twice a page)
CURRENT_PROPS = {} # rect -> (prop, seed): the page being drawn


def plan_windows(scene, tab):
    """The pixel look's window plan for one page (critiques 8 and 9). A small art window either frames one subject
    of the plugin's world whole (its character, its dog, its landmark, its sun or moon), each once a page, or
    keeps clear of them all: no window shows part of a subject, or a subject another window already shows (critique
    9: the kiln and the tower had shown in two windows of one page). A free column already shows the whole world,
    so a page that has one frames none again. One emblem a page, on its first module window (critique 9: two
    identical roundels side by side read as filler); a window with nothing to frame shows the sky (sky_crop).
    The plan remembers the plugin's other pages: never a view another page of the same key shows, and rarely one
    any page shows. Planned once, before anything is drawn, so every moment of the window (window_motion) and its
    still (render_background) use the same crop."""
    _SHOWN.clear()
    scene.crop_plan = {}
    scene.prop_plan = {}
    scene.story_plan = {}
    scene.story_knobs = {}
    if not PIXEL:
        return
    if STORIES:
        plan_stories(scene, tab)
        return
    page, key = tab["name"], tab.get("key", tab["name"])
    _CROPS[:] = [c for c in _CROPS if not (c[0] == FAMILY and c[1] == page)]   # planning a page again replaces it
    _PROPS_USED[:] = [u for u in _PROPS_USED if not (u[0] == FAMILY and u[1] == page)]
    if any(item[0] == "artpanel" for item in scene.decor):
        _SHOWN.update(name for name, _w in SUBJECTS)
    emblem = False
    for i, item in enumerate(scene.decor):
        if item[0] != "art":
            continue
        x, y, w, h = rect = item[1]
        mark = item[3]
        if mark and emblem:              # one emblem a page: a later module's window shows the world instead
            scene.decor[i] = item = tuple(item[:3]) + (None,) + tuple(item[4:])
            mark = None
        has = bool(mark and mark.upper() in MODULE_HUE)
        emblem = emblem or has
        D = min(h - 18, w - 18, 66 if h < 200 else 92)
        avoid = (x + w // 2 - D // 2 - 4, y + h // 2 - D // 2 - 4, x + w // 2 + D // 2 + 4, y + h // 2 + D // 2 + 4) \
            if has else None
        cx, cy, empty, subject = pixel_crop(x, y, w, h, avoid, page, key)
        scene.crop_plan[rect] = (cx, cy, empty)
        _CROPS.append((FAMILY, page, key, w, h, cx, cy, subject))
        props = pixel_art.PROPS.get(FAMILY)
        if empty and not has and props:      # nothing of its own to frame: a far prop of the world (critique 12)
            here = {u[2] for u in _PROPS_USED if u[0] == FAMILY and u[1] == page}
            free = [p for p in props if p not in here] or list(props)
            prop = min(free, key=lambda p: (sum(1 for u in _PROPS_USED if u[0] == FAMILY and u[2] == p), props.index(p)))
            _PROPS_USED.append((FAMILY, page, prop))
            scene.prop_plan[rect] = (prop, (x * 7 + y * 13 + len(_PROPS_USED) * 31) % 997)


def story_rect(item):
    """A window's picture rect and its kind for stories.py: a free column's inner rect ("stage"), MAIN's strip window
    ("spot"), a panel's window ("story"). None: not a window."""
    kind, (rx, ry, rw, rh) = item[0], item[1]
    if kind == "artpanel":
        return (rx + 12, ry + 12, rw - 24, rh - 24), "stage"
    if kind == "vignette":
        return (rx, ry, rw, rh), "spot"
    if kind == "art":
        return (rx, ry, rw, rh), "story"
    return None, None


def plan_stories(scene, tab):
    """The 8-bit pass's window plan (2026-11-29): each window gets its story from stories.PLAN (scenes only: no
    emblem roundels in windows; a module's emblem stays on its chain block and MAIN amount row)."""
    import stories
    n = 0
    for i, item in enumerate(scene.decor):
        rect, kind = story_rect(item)
        if rect is None:
            continue
        if item[0] == "art" and len(item) > 3 and item[3]:
            scene.decor[i] = item = tuple(item[:3]) + (None,) + tuple(item[4:])
        fn = stories.story_for(FAMILY, tab["name"], kind, n)
        if kind == "story":
            n += 1
        if fn is None:
            print("make_skin: WARNING: %s %s window %s has no story (stories.PLAN)" % (FAMILY, tab["name"], rect))
            continue
        spec = stories.knob_for(FAMILY, tab["name"], fn)
        if spec:          # a knob window (1.3.0): the page bakes level 0; the smoke is found on the brightest level
            if spec["param"] not in PARAMS or (spec.get("gate") and spec["gate"][0] not in CHOICES):
                raise SystemExit("make_skin: %s %s: knob window parameter %r not found" % (FAMILY, tab["name"], spec))
            warm_story_smoke(rect, stories.at_level(fn, 1.0))
            scene.story_knobs[tuple(rect)] = (fn, spec)
            fn = stories.at_level(fn, 0.0)
        scene.story_plan[tuple(rect)] = (fn, kind)


def warm_story_smoke(rect, fn):
    """Find a window's smoke on `fn`'s still (a knob window: its brightest level), before anything draws it."""
    import stories
    x, y, w, h = rect
    Pp = pixel_art.PX
    aw, ah = -(-w // Pp), -(-h // Pp)
    key = ("STORY", FAMILY, tuple(rect), getattr(fn, "__name__", "story"))
    if key not in _SMOKE_MEMO:
        free_smoke(pixel_art.enlarge(fn(FAMILY, aw, ah, stories.STILL)).crop((0, 0, w, h)), key)


def story_window(bg, rect, fn, f):
    """A window showing its story at scene frame f: the picture at the window's size under the family's smoke (just
    thick enough that its brighter 5 % stay at FREE_P95, found on the still and kept for every frame, so values stay
    the brightest marks), set into the page like any window."""
    from PIL import Image, ImageDraw
    import stories
    x, y, w, h = rect
    Pp = pixel_art.PX
    aw, ah = -(-w // Pp), -(-h // Pp)
    key = ("STORY", FAMILY, tuple(rect), getattr(fn, "__name__", "story"))
    if key not in _SMOKE_MEMO:
        free_smoke(pixel_art.enlarge(fn(FAMILY, aw, ah, stories.STILL)).crop((0, 0, w, h)), key)
    tint, alpha = _SMOKE_MEMO[key]
    pic = pixel_art.enlarge(fn(FAMILY, aw, ah, f)).crop((0, 0, w, h))
    if alpha:
        pic.alpha_composite(Image.new("RGBA", (w, h), tint + (alpha,)))
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], 6, fill=255)
    sunk(bg, pic, rect, mask)          # (the 8-bit chrome draws its own stepped shape)


def pixel_crop(x, y, w, h, avoid=None, page=None, key=None):
    """One window's crop of the plugin's world: (x, y, nothing framed?, subject). For each subject the page does not
    show yet, a few crops that frame it whole (centred, and to either side of the emblem), scored on liveliness and
    the subject's weight. Out: a crop that touches another subject without framing it whole, shows one the page
    already shows, puts one under the emblem or repeats what another page of the key shows; a view another page
    shows costs, and so does the subject the plugin's other windows of this size framed most. None fits: the sky."""
    from PIL import ImageStat
    P = pixel_art.PX
    small = _ART.setdefault(("PIXEL SMALL", FAMILY), page_world(None).resize((SCREEN_W // P, SCREEN_H // P)))
    lay = pixel_art.LAYOUT[(FAMILY, SCREEN_W // P, SCREEN_H // P, 0)]
    W, H = SCREEN_W, SCREEN_H
    need, body = {}, {}
    for name, _weight in SUBJECTS:
        b = lay.get(name)
        if b:
            need[name] = tuple(v * P for v in b)      # whole: the character's feet too (critique 10)
            body[name] = tuple(v * P for v in (lay.get(BODY.get(name, name)) or lay[name]))
    short = h < HERO_MIN_H
    others = [c for c in _CROPS if c[0] == FAMILY and c[1] != page and c[3] == w and c[4] == h]

    def clamp(cx, cy):
        return min(max(0, int(cx)), W - w), min(max(0, int(cy)), H - h)

    def hits(b, cx, cy):
        return b[0] < cx + w and b[2] > cx and b[1] < cy + h and b[3] > cy

    def holds(b, cx, cy):
        return b[0] >= cx and b[1] >= cy and b[2] <= cx + w and b[3] <= cy + h

    def repeat(cx, cy):
        """2: a view another page of this key shows; 1: one another page shows; 0: new."""
        r = 0
        for c in others:
            if abs(c[5] - cx) < w // 3 and abs(c[6] - cy) < h // 2:
                r = max(r, 2 if c[2] == key else 1)
        return r

    def score(cx, cy, subject):
        c = small.crop((cx // P, cy // P, (cx + w) // P, (cy + h) // P))
        light = ImageStat.Stat(c.convert("L"))
        sc = light.stddev[0] + 0.5 * light.mean[0] + 0.2 * sum(ImageStat.Stat(c.convert("RGB")).stddev) / 3.0
        for name, weight in SUBJECTS:
            if name not in need or not hits(body[name], cx, cy):
                continue
            if name in _SHOWN or not holds(need[name], cx, cy) or (name == "hero" and short):
                return None                 # each subject whole, once a page; no character in a short window
            if avoid:                       # where the window's emblem will sit, as seen through the crop
                b, e = body[name], (cx + avoid[0] - x, cy + avoid[1] - y, cx + avoid[2] - x, cy + avoid[3] - y)
                if b[0] < e[2] and b[2] > e[0] and b[1] < e[3] and b[3] > e[1]:
                    return None             # never under the window's emblem
            sc += weight
        r = repeat(cx, cy)
        if r == 2:
            return None                     # never the view another page of the key shows
        return sc - 160.0 * r - min(60.0, 20.0 * sum(1 for c in others if c[7] == subject))   # critique 10: -80 still let one view repeat on three pages

    best, best_score, best_subject = None, 0.0, None
    for name, _weight in SUBJECTS:
        if name in _SHOWN or name not in need or (name == "hero" and short):
            continue
        bx0, by0, bx1, by1 = need[name]
        if bx1 - bx0 > w - 8 or by1 - by0 > h - 8:
            continue                        # too big for this window
        for fx in (0.5, 0.0, 1.0, 0.15, 0.85, 0.3, 0.7):   # the subject centred, flush left or right of an emblem, between
            for fy in (0.5, 0.2, 0.8):
                cx, cy = clamp(bx0 - fx * (w - (bx1 - bx0)), by0 - fy * (h - (by1 - by0)))
                if not holds(need[name], cx, cy):
                    continue
                sc = score(cx, cy, name)
                if sc is not None and sc > best_score:
                    best, best_score, best_subject = (cx, cy), sc, name
    if best is not None:
        cx, cy = best
        _SHOWN.update(n for n in need if hits(body[n], cx, cy))
        return cx, cy, False, best_subject
    cx, cy = sky_crop(small, w, h, list(body.values()), avoid is not None, others, page, key)
    return cx, cy, True, None


def sky_crop(small, w, h, bodies, emblem, others, page, key):
    """A window with nothing whole left to frame (critique 9: an emblem had repeated over bare ground): the
    plugin's sky, clear of every subject, with the far land at its foot where the world leaves room (critique 10:
    an empty dark sky had looked the same on every page). Calm behind an emblem; otherwise the liveliest stretch
    (stars, glow, smoke drifting), which twinkles with the world. As unlike the plugin's other sky windows of this
    size as the world allows: they differ in what they show, not only in where they were cut. Tried in steps, each
    looser than the last, and never touching a subject: the far land at the foot and no view another page of the
    key shows; then higher in the sky; then a sibling page's view, last."""
    from PIL import ImageChops, ImageStat
    P = pixel_art.PX
    W = SCREEN_W
    horizon = int((SCREEN_H // P) * (0.6 if pixel_art.WORLDS[FAMILY]["terrain"] == "peaks" else 0.64)) * P
    mine = [c for c in _CROPS if c[0] == FAMILY and c[1] == page]
    skies = [c for c in others if c[7] is None]

    def thumb(cx, cy):
        return small.crop((cx // P, cy // P, (cx + w) // P, (cy + h) // P)).convert("L")
    seen = [thumb(c[5], c[6]) for c in skies] + [thumb(c[5], c[6]) for c in mine if c[3] == w and c[4] == h]
    for land, siblings in ((True, False), (False, False), (False, True)):
        best, best_score = None, -1e9
        for cy in range(0, max(1, horizon - h // 8 + 1), 8):
            foot = cy + h - horizon         # how far the window reaches below the horizon
            if land and (foot < h // 8 or foot > (h * 3) // 5):
                continue
            for cx in range(0, W - w + 1, 16):
                if any(bx[0] < cx + w and bx[2] > cx and bx[1] < cy + h and bx[3] > cy for bx in bodies):
                    continue
                if any(abs(c[5] - cx) < max(w, c[3]) // 2 and abs(c[6] - cy) < max(h, c[4]) // 2 for c in mine):
                    continue
                rep = 0
                for c in others:
                    if abs(c[5] - cx) < w // 3 and abs(c[6] - cy) < h // 2:
                        rep = max(rep, 2 if c[2] == key else 1)
                if rep == 2 and not siblings:
                    continue
                t = thumb(cx, cy)
                light = ImageStat.Stat(t)
                sc = -0.5 * light.stddev[0] if emblem else light.stddev[0] + 0.4 * light.mean[0]
                if seen:                    # unlike the other sky windows: the least different one counts
                    sc += 1.5 * min(ImageStat.Stat(ImageChops.difference(t, o)).mean[0] for o in seen)
                sc += (12.0 if 0 <= foot <= h // 2 else 0.0) - 30.0 * rep
                # critique 11: a uniform sky (Adept) let six windows share one band; each window of a size its own height
                sc -= 25.0 * sum(1 for c in skies + [m for m in mine if m[3] == w and m[4] == h and m[7] is None]
                                 if abs(c[6] - cy) < 12)
                if sc > best_score:
                    best, best_score = (cx, cy), sc
        if best:
            return best
    return 0, 0      # the top of the sky: clear of every subject in every world


def essential(b, part):
    """The part of a subject a window must frame (art px): a character's head and hands (its top three
    quarters: the hem may pass under the window's edge); the dog, the landmark's top and the orb whole."""
    if not b or part != "hero":
        return b
    return (b[0], b[1], b[2], b[1] + int(0.75 * (b[3] - b[1])))


def lively_crop(src, x, y, w, h, where=False):
    """The part of the art a window shows: of a few nearby crops, the one with the most going on
    (contrast and colour), so no window opens onto a flat dark pool. where=True: (crop, (x, y))."""
    from PIL import ImageStat
    best, best_score, at = None, -1.0, (x, y)
    W, H = src.size
    for dx in (0, -160, 160, -320, 320):
        for dy in (0, -120, 120):
            cx, cy = min(max(0, x + dx), W - w), min(max(0, y + dy), H - h)
            c = src.crop((cx, cy, cx + w, cy + h))
            st = ImageStat.Stat(c.convert("RGB"))
            light = ImageStat.Stat(c.convert("L"))
            score = light.stddev[0] + 0.5 * light.mean[0] + 0.2 * sum(st.stddev) / 3.0 - (8 if (dx or dy) else 0)
            if score > best_score:
                best, best_score, at = c, score, (cx, cy)
    return (best, at) if where else best


_LIN = [int(round(255 * ((v / 255.0) / 12.92 if v <= 10 else ((v / 255.0 + 0.055) / 1.055) ** 2.4))) for v in range(256)]


def mean_luminance(img):
    """Mean relative luminance (0..1) of an RGB(A) image."""
    from PIL import ImageStat
    m = ImageStat.Stat(img.convert("RGB").point(_LIN * 3)).mean
    return (0.2126 * m[0] + 0.7152 * m[1] + 0.0722 * m[2]) / 255.0


PLUM_SMOKE = (30, 21, 40)


def smoke_tint(module):
    """A window's smoke: the module's own colour deep in ink, so a window darkened to WINDOW_MEAN keeps its
    hue (critique 7: plum smoke turned lime and green windows olive and grey, saturation 0.22-0.36)."""
    if not module or module.upper() not in MODULE_HUE:
        return PLUM_SMOKE
    base = (150, 96, 52) if MODULE_HUE[module.upper()] == "CREAM" else hue_of(module)[0][:3]   # cream smokes umber
    return art._mix(base, INK, 0.80)[:3]


def smoke_for(win, smoke, tint=PLUM_SMOKE):
    """The smoke over an art window: at least `smoke`, thicker until the window's mean luminance is at most
    WINDOW_MEAN (critique 6: lime and green windows reached 0.18, the brightest masses on their pages)."""
    from PIL import Image
    lo, hi = smoke, 240
    def lum(a):
        t = win.copy()
        t.alpha_composite(Image.new("RGBA", win.size, tuple(tint) + (a,)))
        return mean_luminance(t)
    if lum(lo) <= WINDOW_MEAN:
        return lo
    for _ in range(8):
        mid = (lo + hi) // 2
        if lum(mid) <= WINDOW_MEAN:
            hi = mid
        else:
            lo = mid + 1
    return hi


def recessed(bg, paint, rect, smoke, tint=PLUM_SMOKE, bare=False):
    """A recessed window onto the paint under a smoke (alpha `smoke`, colour `tint`), with an inner shadow.
    In the pixel look the page's window plan (CURRENT_PLAN) picks the crop, and every moment of the window keeps
    its still's smoke. Returns True when the plan made it an emblem tile. bare: no emblem will sit on it; a bare
    window the plan left empty (the sky) is no display, so it has no well (no inner shadow, outline or lip): a
    clear pane in the glass (critique 11: empty wells had read as dead read-outs)."""
    from PIL import Image, ImageDraw, ImageFilter
    x, y, w, h = rect
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], 6, fill=255)
    plan = CURRENT_PLAN.get(tuple(rect)) if PIXEL else None
    tile = False
    if plan:
        cx, cy, tile = plan
        win = paint.crop((cx, cy, cx + w, cy + h))
        key = (FAMILY, x, y, w, h, cx, cy, smoke, tuple(tint))
        if key not in _SMOKE_MEMO:
            _SMOKE_MEMO[key] = smoke_for(win, smoke, tint)
        alpha = _SMOKE_MEMO[key]
    else:
        win = lively_crop(paint, x, y, w, h)
        alpha = smoke_for(win, smoke, tint)
    win.alpha_composite(Image.new("RGBA", (w, h), tuple(tint) + (alpha,)))
    if PIXEL and plan and tile and bare:      # the frost stops at a clean edge: a pane, not a sunken display
        bg.paste(win, (x, y), mask)
        return tile
    sunk(bg, win, rect, mask)
    return tile


def sunk(bg, win, rect, mask):
    """A window's picture set into the page: pasted through its rounded mask, an inner shadow, a dark rim
    and a light lip below."""
    from PIL import Image, ImageDraw, ImageFilter
    x, y, w, h = rect
    if RETRO:
        import retro
        retro.sunk(bg, win, rect)
        return
    bg.paste(win, (x, y), mask)
    shade = Image.new("RGBA", (w + 24, h + 24), (0, 0, 0, 190))
    ImageDraw.Draw(shade).rounded_rectangle([12, 15, w + 11, h + 13], 6, fill=(0, 0, 0, 0))
    shade = shade.filter(ImageFilter.GaussianBlur(5)).crop((12, 12, w + 12, h + 12))
    clear = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    clear.paste(shade, (0, 0), mask)
    bg.alpha_composite(clear, (x, y))
    d = ImageDraw.Draw(bg)
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], 6, outline=(6, 4, 9, 255), width=1)
    d.line([(x + 6, y + h), (x + w - 7, y + h)], fill=PANEL_EDGE[0])


def prop_window(bg, rect, plan, tint_module, t=None):
    """A window with a far prop (critique 12): pixel_art.prop_vignette at the window's size under the windows'
    smoke (the still's at every moment), set into the page like any window with a subject."""
    from PIL import Image, ImageDraw
    x, y, w, h = rect
    P = pixel_art.PX
    prop, seed = plan
    aw, ah = -(-w // P), -(-h // P)
    tint = smoke_tint(tint_module)
    key = ("prop", FAMILY, tuple(rect), prop, seed)
    if key not in _SMOKE_MEMO:
        still = pixel_art.enlarge(pixel_art.prop_vignette(FAMILY, aw, ah, prop, seed)).crop((0, 0, w, h))
        _SMOKE_MEMO[key] = smoke_for(still, WINDOW_SMOKE, tint)
    win = pixel_art.enlarge(pixel_art.prop_vignette(FAMILY, aw, ah, prop, seed, t)).crop((0, 0, w, h))
    win.alpha_composite(Image.new("RGBA", (w, h), tuple(tint) + (_SMOKE_MEMO[key],)))
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], 6, fill=255)
    sunk(bg, win, rect, mask)


def vignette_window(bg, rect, t=None):
    """MAIN's window (critique 11): pixel_art.vignette at the window's size, under the windows' smoke (the still's
    smoke at every moment, so the moving strips meet it without a seam), set into the strip like any window."""
    from PIL import Image, ImageDraw
    x, y, w, h = rect
    P = pixel_art.PX
    tint = smoke_tint(None)
    key = ("vignette", FAMILY, tuple(rect))
    if key not in _SMOKE_MEMO:
        _SMOKE_MEMO[key] = smoke_for(pixel_art.enlarge(pixel_art.vignette(FAMILY, w // P, h // P)), WINDOW_SMOKE, tint)
    win = pixel_art.enlarge(pixel_art.vignette(FAMILY, w // P, h // P, t))
    win.alpha_composite(Image.new("RGBA", (w, h), tuple(tint) + (_SMOKE_MEMO[key],)))
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], 6, fill=255)
    sunk(bg, win, rect, mask)


_FREE_VIEWS = {}   # (family, page, column x) -> view: the free columns planned so far


def scene_view(tab, rx):
    """Which view of the plugin's world a free column shows: each page and column its own, and no two of a plugin
    alike (critique 9: DETECTOR and EXCITER had shown the same view): the views differ in their land, where the sun
    or moon stands (view % 3) and which way the world faces (an even view is mirrored: free_scene)."""
    k = (FAMILY, tab["name"], rx)
    if k not in _FREE_VIEWS:
        views = [v for kk, v in _FREE_VIEWS.items() if kk[0] == FAMILY]

        def clash(v):       # a second view faces the other way with its sun or moon elsewhere; later ones differ in one
            if len(views) == 1:
                return v % 2 == views[0] % 2 or v % 3 == views[0] % 3
            return v % 6 in {u % 6 for u in views} and len(views) < 6
        v = sum(ord(ch) for ch in tab["name"]) % 5 + 1 + rx // 300
        while views and clash(v):
            v += 1
        _FREE_VIEWS[k] = v
    return _FREE_VIEWS[k]


FREE_ORB = (0.5, 0.33, 0.67)   # where a free column's sun or moon stands, by view % 3 (after any mirroring)


def free_scene(w, h, v, t=None):
    """A free column's view v of the plugin's world (scene_view) at moment t: an even view faces the other way,
    and the sun or moon stands at FREE_ORB[v % 3] of the width (critique 10: mirrored views had kept it centred,
    so two free columns read as one picture flipped)."""
    from PIL import Image
    mirror = v % 2 == 0
    at = FREE_ORB[v % 3]
    pic = pixel_art.scene(FAMILY, w, h, variant=v, t=t, orb_at=1.0 - at if mirror else at)
    return pic.transpose(Image.FLIP_LEFT_RIGHT) if mirror else pic


def motion_on():
    """The pixel look's windows move when the plugin steps a frame clock ("Scene" since the 8-bit pass, before it
    "Anim", 2026-11-29)."""
    return PIXEL and ("Scene" in PARAMS if STORIES else "Anim" in PARAMS)


MOTION_INSET = 8      # px kept clear inside a window's edge (its rounded corners, outline and shading)
MOTION_JOIN = 16      # px: moving parts closer than this share one strip
MOTION_MAX = 8        # strips per window at most (the nearest ones merge)
MOTION = {}           # strip file name -> image (saved by render_assets)
_WORLD_T = {}


def page_world(t):
    """The plugin's page-wide world at moment t of its loop (None: still), at screen size (cached)."""
    key = (FAMILY, t)
    if key not in _WORLD_T:
        _WORLD_T[key] = pixel_art.enlarge(pixel_art.scene(FAMILY, SCREEN_W // pixel_art.PX, SCREEN_H // pixel_art.PX, t=t))
    return _WORLD_T[key]


def motion_window(canvas, tab, item, t):
    """Draw one of the page's windows onto the world at moment t; returns its picture's rect (None: not one)."""
    kind, rect = item[0], item[1]
    if kind == "artpanel":
        rx, ry, rw, rh = rect
        inner = (rx + 12, ry + 12, rw - 24, rh - 24)
        scene_window(canvas, inner, lambda w, h, v=scene_view(tab, rx): free_scene(w, h, v, t),
                     key=(inner, scene_view(tab, rx)))
        return inner
    if kind == "art":
        art_window(canvas, page_world(t), rect, item[3], item[2], t)
        return rect
    if kind == "vignette":
        vignette_window(canvas, rect, t)
        return rect
    return None


def motion_boxes(mask, region, join_px=None, most=None):
    """The rects (screen px) around what moves: mask is the window's change mask (L, 255 = moved) over
    region; parts closer than MOTION_JOIN share a rect, and at most MOTION_MAX rects remain."""
    from PIL import Image, ImageFilter
    rx, ry, rw, rh = region
    C = pixel_art.PX
    cells = mask.resize((-(-rw // C), -(-rh // C)), Image.BOX).point(lambda v: 255 if v else 0).filter(ImageFilter.MaxFilter(3))
    cw, ch = cells.size
    px = cells.load()
    seen, boxes = set(), []
    for y0 in range(ch):
        for x0 in range(cw):
            if px[x0, y0] and (x0, y0) not in seen:
                stack, b = [(x0, y0)], [x0, y0, x0, y0]
                seen.add((x0, y0))
                while stack:
                    x, y = stack.pop()
                    b = [min(b[0], x), min(b[1], y), max(b[2], x), max(b[3], y)]
                    for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                        if 0 <= nx < cw and 0 <= ny < ch and px[nx, ny] and (nx, ny) not in seen:
                            seen.add((nx, ny))
                            stack.append((nx, ny))
                boxes.append([rx + b[0] * C, ry + b[1] * C, min(rx + rw, rx + (b[2] + 1) * C), min(ry + rh, ry + (b[3] + 1) * C)])

    def gap(p, q):
        return max(p[0] - q[2], q[0] - p[2], p[1] - q[3], q[1] - p[3], 0)

    def join(p, q):
        return [min(p[0], q[0]), min(p[1], q[1]), max(p[2], q[2]), max(p[3], q[3])]

    merged = True
    while merged:
        merged = False
        for i in range(len(boxes)):
            for j in range(i + 1, len(boxes)):
                if gap(boxes[i], boxes[j]) < (MOTION_JOIN if join_px is None else join_px):
                    boxes[i] = join(boxes[i], boxes.pop(j))
                    merged = True
                    break
            if merged:
                break
    while len(boxes) > (MOTION_MAX if most is None else most):
        i, j = min(((i, j) for i in range(len(boxes)) for j in range(i + 1, len(boxes))),
                   key=lambda ij: gap(boxes[ij[0]], boxes[ij[1]]))
        boxes[i] = join(boxes[i], boxes.pop(j))
    return [(x0, y0, x1 - x0, y1 - y0) for x0, y0, x1, y1 in boxes]


def window_motion(scene, tab):
    """The pixel look's living windows (2026-11-29): every window onto the world (free columns and the art
    windows in panels) is drawn at FRAMES_ANIM moments of its loop; what moves (the character, smoke, fires,
    the dog, twinkling stars) becomes small film strips over the still page, bound to the plugin's frame
    clock ("Anim", stepped by the plugin 8 times a second: the MPC ignores `animated`). A strip shows while
    METERS and the window's own switches are on; otherwise the still page shows, and nothing redraws."""
    if not motion_on():
        return
    if STORIES:
        story_motion(scene, tab)
        return
    global CURRENT_PLAN, CURRENT_PROPS
    CURRENT_PLAN = scene.crop_plan
    CURRENT_PROPS = getattr(scene, "prop_plan", {})
    import hashlib
    from PIL import Image, ImageChops
    n = pixel_art.FRAMES_ANIM
    base = page_world(None).copy()
    k = 0
    for item in list(scene.decor):
        if item[0] not in ("artpanel", "art", "vignette"):
            continue
        still = base.copy()
        inner = motion_window(still, tab, item, None)
        if inner is None:
            continue
        x, y, w, h = inner
        ins = MOTION_INSET
        region = (x + ins, y + ins, w - 2 * ins, h - 2 * ins)
        if region[2] < 8 or region[3] < 8:
            continue
        crop = (region[0], region[1], region[0] + region[2], region[1] + region[3])
        s0 = still.crop(crop)
        frames, mask = [], Image.new("L", s0.size, 0)
        for f in range(n):
            canvas = base.copy()
            motion_window(canvas, tab, item, f / float(n))
            fr = canvas.crop(crop)
            frames.append(fr)
            moved = ImageChops.difference(fr.convert("RGB"), s0.convert("RGB")).convert("L").point(lambda v: 255 if v > 6 else 0)
            mask = ImageChops.lighter(mask, moved)
        if not mask.getbbox():
            continue
        powers = item[4] if len(item) > 4 else ((tab["power"],) if tab.get("power") else ())
        vis = [power_vis("Meters", True)] + [power_vis(p, True) for p in powers]
        for bx, by, bw, bh in motion_boxes(mask, region):
            lx, ly = bx - region[0], by - region[1]
            strip = Image.new("RGBA", (bw, bh * n), (0, 0, 0, 0))
            for f, fr in enumerate(frames):
                strip.paste(fr.crop((lx, ly, lx + bw, ly + bh)), (0, bh * f))
            name = "mo_%s.png" % hashlib.md5(strip.tobytes() + repr(strip.size).encode()).hexdigest()[:10]
            MOTION[name] = strip
            scene.anim("motion %d" % k, name, n, (bx, by, bw, bh), vis, param="Anim", animated=False)
            scene.motion_checks.append((name, (bx, by, bw, bh), s0.crop((lx, ly, lx + bw, ly + bh))))
            k += 1


STORY_JOIN = 4          # px: a story's moving parts share a strip only when this close (image memory: 20 frames a strip)
STORY_MAX = 16          # strips per story window at most


def story_motion(scene, tab):
    """The 8-bit pass's living windows: every story window drawn at each of stories.FRAMES scene frames (loop 0-7,
    hit 8-15, rest 16-19), shown while METERS and the window's own switches are on. What moves is split by how it
    moves, for image memory: pixels that change only between states (a pose: the dog lying down, the lantern lifted)
    become one still image per state, shown while the plugin's "Scene" clock (auxiox::SceneClock) is in that state's
    range (RangedEnabling); pixels that change within a state (a wag, a flicker, sparks) become small film strips of
    every frame, bound to Scene, drawn over them.

    A knob window (stories.KNOBS, 1.3.0) also follows a knob on its page: drawn at stories.KNOB_LEVELS values, the
    page bakes level 0; each higher level is a still overlay (what differs from level 0) shown while the knob is in
    that level's range, its module is on and its gate holds, with that level's own motion over it. While the gate fails
    (the knob does nothing then) the window is level 0's still in grey (gated_still, critique 14)."""
    import stories
    n = stories.FRAMES
    DEMO.setdefault("Scene", (5 / float(n - 1), "5"))      # previews: a loop frame (the strips show frame n // 4)
    base = page_world(None).copy()
    plan = getattr(scene, "story_plan", {})
    knobs = getattr(scene, "story_knobs", {})
    k = [0]
    for item in list(scene.decor):
        srect, _kind = story_rect(item)
        if srect is None or tuple(srect) not in plan:
            continue
        powers = item[4] if len(item) > 4 else ((tab["power"],) if tab.get("power") else ())
        on = [power_vis(p, True) for p in powers if p]
        vis = [power_vis("Meters", True)] + on
        if tuple(srect) not in knobs:
            story_window_motion(scene, tab, srect, plan[tuple(srect)][0], vis, base, k)
            continue
        fn, spec = knobs[tuple(srect)]
        knob_h = handle(spec["param"])
        gate_on = gate_off = None
        if spec.get("gate"):
            gp, ok = spec["gate"]
            gn = len(CHOICES[gp])
            bad = [c for c in range(gn) if c not in ok]
            gate_on = step_range(min(ok), max(ok), gn, handle(gp))
            gate_off = step_range(min(bad), max(bad), gn, handle(gp))
        level0 = stories.at_level(fn, 0.0)
        for i, (v, lo, hi) in enumerate(stories.knob_levels(spec)):
            rng = step_range(lo, hi, stories.KNOB_STEPS, knob_h)
            gate = [gate_on] if gate_on else []
            if i == 0:
                story_window_motion(scene, tab, srect, level0, vis + gate + [rng], base, k)
                if gate_off:     # critique 14: the knob does nothing here: a grey still, not level 0 (which read as
                    gated_still(scene, srect, level0, on + [gate_off], base, k)   # "at its minimum")
                continue
            fn_i = stories.at_level(fn, v)
            under = knob_overlay(scene, tab, srect, fn_i, level0, on + gate + [rng], base, k)
            story_window_motion(scene, tab, srect, fn_i, vis + gate + [rng], base, k, under=under)


def step_range(lo, hi, n, h):
    """Holds while `h`'s step (of n) is in lo..hi. One step is IndexedEnabling: the MPC One never shows an entry under
    RangedEnabling/a/a/n (device check of 1.3.0, 2026-11-30: Azoth's MODEL gate 0/0/2 hid every firefly level)."""
    return "IndexedEnabling/%d/%d/%s" % (lo, n, h) if lo == hi else "RangedEnabling/%d/%d/%d/%s" % (lo, hi, n, h)


def gated_still(scene, srect, fn0, conds, base, k):
    """A knob window while its gate fails (critique 14): level 0's still in grey, without motion, as an inert control
    goes grey: "this knob does nothing now", apart from level 0 ("at its minimum") and from the module's off veil."""
    import hashlib
    import stories
    from PIL import Image, ImageOps
    x, y, w, h = srect
    ins = MOTION_INSET
    still = base.copy()
    story_window(still, srect, fn0, stories.STILL)
    grey = ImageOps.grayscale(still.crop((x + ins, y + ins, x + w - ins, y + h - ins)).convert("RGB"))
    grey = grey.point(lambda q: int(q * GATED_TONE))
    part = Image.merge("RGBA", (grey, grey, grey, Image.new("L", grey.size, 255)))
    name = "kg_%s.png" % hashlib.md5(part.tobytes() + repr(part.size).encode()).hexdigest()[:10]
    MOTION[name] = part
    scene.image("knob gated %d" % k[0], name, x + ins, y + ins, w - 2 * ins, h - 2 * ins, conds)
    k[0] += 1


GATED_TONE = 0.85        # the gated still's grey, a touch under the picture's own luminance


def knob_overlay(scene, tab, srect, fn, fn0, conds, base, k):
    """A knob level's still over the page's (level 0): what differs, cut into a few boxes, shown under `conds`.
    Returns [(image, (x, y))] for the motion checks."""
    import hashlib
    import stories
    from PIL import Image, ImageChops
    x, y, w, h = srect
    ins = MOTION_INSET
    region = (x + ins, y + ins, w - 2 * ins, h - 2 * ins)
    crop = (region[0], region[1], region[0] + region[2], region[1] + region[3])
    still, still0 = base.copy(), base.copy()
    story_window(still, srect, fn, stories.STILL)
    story_window(still0, srect, fn0, stories.STILL)
    whole = ImageChops.difference(still.crop((x, y, x + w, y + h)).convert("RGB"),
                                  still0.crop((x, y, x + w, y + h)).convert("RGB")).getbbox()
    if whole and not (whole[0] >= ins and whole[1] >= ins and whole[2] <= w - ins and whole[3] <= h - ins):
        print("make_skin: WARNING: %s knob level of %s differs inside the window's edge %s" % (tab["name"], fn.__name__, whole))
    a, b = still.crop(crop), still0.crop(crop)
    mask = ImageChops.difference(a.convert("RGB"), b.convert("RGB")).convert("L").point(lambda q: 255 if q else 0)
    out = []
    if not mask.getbbox():
        return out
    for bx, by, bw, bh in motion_boxes(mask, region, join_px=STORY_JOIN, most=STORY_MAX):
        lx, ly = bx - region[0], by - region[1]
        part = a.crop((lx, ly, lx + bw, ly + bh))
        name = "ko_%s.png" % hashlib.md5(part.tobytes() + repr(part.size).encode()).hexdigest()[:10]
        MOTION[name] = part
        scene.image("knob %d" % k[0], name, bx, by, bw, bh, conds)
        k[0] += 1
        out.append((part, (bx, by)))
    return out


def story_window_motion(scene, tab, srect, fn, vis, base, k, under=None):
    """One story window's motion (story_motion): pose images a state and film strips on Scene, shown under `vis`.
    under: the knob level's overlays the page shows beneath (for the motion checks)."""
    import hashlib
    import stories
    from PIL import Image, ImageChops
    n = stories.FRAMES
    groups = ((0, stories.LOOP_N), (stories.LOOP_N, stories.LOOP_N + stories.HIT_N), (stories.LOOP_N + stories.HIT_N, n))
    still = base.copy()
    story_window(still, srect, fn, stories.STILL)
    x, y, w, h = srect
    ins = MOTION_INSET
    region = (x + ins, y + ins, w - 2 * ins, h - 2 * ins)
    if region[2] < 8 or region[3] < 8:
        return
    crop = (region[0], region[1], region[0] + region[2], region[1] + region[3])
    s0 = still.crop(crop)
    frames = []
    for f in range(n):
        canvas = base.copy()
        story_window(canvas, srect, fn, f)
        frames.append(canvas.crop(crop))

    def diff(a, b):
        return ImageChops.difference(a.convert("RGB"), b.convert("RGB")).convert("L").point(lambda v: 255 if v > 6 else 0)
    moved = Image.new("L", s0.size, 0)
    fine = Image.new("L", s0.size, 0)          # changes within a state
    for f, fr in enumerate(frames):
        moved = ImageChops.lighter(moved, diff(fr, s0))
    for g0, g1 in groups:
        for f in range(g0 + 1, g1):
            fine = ImageChops.lighter(fine, diff(frames[f], frames[g0]))
    if not moved.getbbox():
        return
    pose = ImageChops.subtract(moved, fine)
    scene_h = handle("Scene")
    if pose.getbbox():                          # one still image a state, under the strips
        for bx, by, bw, bh in motion_boxes(pose, region, join_px=STORY_JOIN, most=STORY_MAX):
            lx, ly = bx - region[0], by - region[1]
            for g0, g1 in groups:
                part = frames[g0].crop((lx, ly, lx + bw, ly + bh))
                if not ImageChops.difference(part.convert("RGB"), s0.crop((lx, ly, lx + bw, ly + bh)).convert("RGB")).getbbox():
                    continue                    # this state looks like the still here: the page shows it
                name = "mp_%s.png" % hashlib.md5(part.tobytes() + repr(part.size).encode()).hexdigest()[:10]
                MOTION[name] = part
                rng = "RangedEnabling/%d/%d/%d/%s" % (g0, g1 - 1, n, scene_h)
                scene.image("pose %d" % k[0], name, bx, by, bw, bh, vis + [rng])
                k[0] += 1
    if fine.getbbox():
        for bx, by, bw, bh in motion_boxes(fine, region, join_px=STORY_JOIN, most=STORY_MAX):
            lx, ly = bx - region[0], by - region[1]
            strip = Image.new("RGBA", (bw, bh * n), (0, 0, 0, 0))
            for f, fr in enumerate(frames):
                strip.paste(fr.crop((lx, ly, lx + bw, ly + bh)), (0, bh * f))
            name = "mo_%s.png" % hashlib.md5(strip.tobytes() + repr(strip.size).encode()).hexdigest()[:10]
            MOTION[name] = strip
            if os.environ.get("AUX_MOTION_LOG"):
                print("MOTION|%s|%s|%s|%dx%d|%.2f MB" % (FAMILY, tab["name"], getattr(fn, "__name__", "?"), bw, bh,
                                                         bw * bh * n * 4 / 1e6))
            scene.anim("motion %d" % k[0], name, n, (bx, by, bw, bh), vis, param="Scene", animated=False)
            scene.motion_checks.append((name, (bx, by, bw, bh), s0.crop((lx, ly, lx + bw, ly + bh)), under or ()))
            k[0] += 1

GLASS_BLUR = 7           # the frost (px): the world behind a panel reads as light and colour, never as shapes behind a value
GLASS_P95 = 0.025        # the glass's brighter masses (95th percentile luminance) at most: cream values stay above 11:1,
                         # DIM values above 4.5:1 and a switched-off module's captions about 3.5:1
GLASS_MIN = 170          # the smoke's alpha at least: dark glass, even over the darkest sky


def glass_fill(x, y, w, h):
    """A panel of dark smoked glass over the plugin's world (the pixel look, 2026-11-28): the world behind it,
    frosted, under the family's deep tone, thick enough that its brighter masses stay at GLASS_P95."""
    from PIL import Image, ImageFilter
    key = ("GLASS", FAMILY)
    if key not in _ART:      # the calm world: sky and land without the sun, landmark or figures (critique 8)
        calm = pixel_art.enlarge(pixel_art.scene(FAMILY, SCREEN_W // pixel_art.PX, SCREEN_H // pixel_art.PX, calm=True))
        _ART[key] = calm.filter(ImageFilter.GaussianBlur(GLASS_BLUR))
    frost = _ART[key].crop((x, y, x + w, y + h))
    tint = art._mix(FAMILIES[FAMILY]["deep"], (12, 11, 12), 0.35)[:3]   # the family's deep tone, muted: glass, not paint

    def p95(a):
        t = frost.copy()
        t.alpha_composite(Image.new("RGBA", (w, h), tint + (a,)))
        hist = t.convert("L").histogram()
        total, acc = float(sum(hist)), 0
        for v, n in enumerate(hist):
            acc += n
            if acc >= 0.95 * total:
                return _LIN[v] / 255.0
        return 1.0
    lo, hi = GLASS_MIN, 252
    if p95(lo) > GLASS_P95:
        for _ in range(8):
            mid = (lo + hi) // 2
            if p95(mid) <= GLASS_P95:
                hi = mid
            else:
                lo = mid + 1
        lo = hi
    frost.alpha_composite(Image.new("RGBA", (w, h), tint + (lo,)))
    sheen = art.vgradient(w, min(h, 120), (255, 255, 255, 9), (255, 255, 255, 0))   # light on the glass from above
    frost.alpha_composite(sheen, (0, 0))
    return frost


FREE_P95 = 0.30          # a free column's brighter masses (95th percentile luminance) at most: the values stay brightest


def free_smoke(pic, key):
    """The smoke over a free column's scene (critique 8: Adept's sun had been the brightest thing on its page):
    the family's muted deep tone, just thick enough that the scene's brighter masses stay at FREE_P95. Found
    on the still and kept for every moment (key)."""
    from PIL import Image
    if key in _SMOKE_MEMO:
        return _SMOKE_MEMO[key]
    tint = art._mix(FAMILIES[FAMILY]["deep"], (12, 11, 12), 0.35)[:3]

    def p95(a):
        t = pic.copy()
        t.alpha_composite(Image.new("RGBA", pic.size, tint + (a,)))
        hist = t.convert("L").histogram()
        total, acc = float(sum(hist)), 0
        for v, n in enumerate(hist):
            acc += n
            if acc >= 0.95 * total:
                return _LIN[v] / 255.0
        return 1.0
    lo, hi = 0, 200
    if p95(lo) > FREE_P95:
        for _ in range(8):
            mid = (lo + hi) // 2
            if p95(mid) <= FREE_P95:
                hi = mid
            else:
                lo = mid + 1
        lo = hi
    _SMOKE_MEMO[key] = (tint, lo)
    return tint, lo


def scene_window(bg, rect, make, key=None):
    """A recessed window showing a pixel scene, make(w, h) in art pixels, enlarged here with hard edges.
    Drawn into the page background: the MPC draws an Image at its stored size and never scales it (MPC One,
    2026-11-28: a quarter-size scene and a quarter-size knob strip both showed small in their boxes' corners)."""
    from PIL import Image, ImageDraw, ImageFilter
    x, y, w, h = rect
    P = pixel_art.PX
    pic = pixel_art.enlarge(make(-(-w // P), -(-h // P))).crop((0, 0, w, h))
    if PIXEL and key is not None:        # the free column's smoke (FREE_P95), the same at every moment
        tint, alpha = free_smoke(pic, ("FREE", FAMILY) + tuple(key))
        if alpha:
            pic.alpha_composite(Image.new("RGBA", (w, h), tint + (alpha,)))
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], 6, fill=255)
    bg.paste(pic, (x, y), mask)
    shade = Image.new("RGBA", (w + 24, h + 24), (0, 0, 0, 150))
    ImageDraw.Draw(shade).rounded_rectangle([12, 15, w + 11, h + 13], 6, fill=(0, 0, 0, 0))
    shade = shade.filter(ImageFilter.GaussianBlur(5)).crop((12, 12, w + 12, h + 12))
    clear = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    clear.paste(shade, (0, 0), mask)
    bg.alpha_composite(clear, (x, y))
    d = ImageDraw.Draw(bg)
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], 6, outline=(6, 4, 9, 255), width=1)
    d.line([(x + 6, y + h), (x + w - 7, y + h)], fill=PANEL_EDGE[0])


def art_window(bg, vivid, rect, module, hue_module=None, t=None):
    """An empty slot: a recessed window onto the page's marble at full colour, and the module's
    emblem on a dark enamel roundel ringed in its colour (no emblem on a page that is no module's).
    hue_module: whose colour tints the smoke (module is None on a page's later windows: no emblem).
    In the pixel look a window the plan gave a far prop shows it (prop_window); t: the moment of its loop."""
    from PIL import Image, ImageDraw
    x, y, w, h = rect
    if PIXEL and tuple(rect) in CURRENT_PROPS:
        prop_window(bg, rect, CURRENT_PROPS[tuple(rect)], hue_module or module, t)
        return
    D = min(h - 18, w - 18, 66 if h < 200 else 92)
    recessed(bg, vivid, rect, WINDOW_SMOKE, smoke_tint(hue_module or module),   # the plan's crop (the sky if empty)
             bare=not (module and module.upper() in MODULE_HUE))
    if not (module and module.upper() in MODULE_HUE):
        return
    base, light = hue_of(module)
    cx, cy = x + w // 2, y + h // 2
    disc = Image.new("RGBA", (D * 4, D * 4), (0, 0, 0, 0))
    dd = ImageDraw.Draw(disc)
    dd.ellipse([0, 10, D * 4 - 1, D * 4 - 1], fill=(0, 0, 0, 110))
    dd.ellipse([0, 0, D * 4 - 1, D * 4 - 9], fill=INK[:3] + (238,), outline=base, width=9)
    dd.ellipse([18, 18, D * 4 - 19, D * 4 - 27], outline=(255, 255, 255, 26), width=3)
    disc = disc.resize((D, D), Image.LANCZOS)
    E = int(D * 0.62)
    if PIXEL:      # never brighter than a value (critique 10: its scaled-down lines overshot cream): a dimmer cream, clamped
        mark = ornaments.emblem(module, E, EMBLEM_INK, base)
        r, g, b, a = mark.split()
        mark = Image.merge("RGBA", [ch.point([min(v, EMBLEM_INK[i]) for v in range(256)]) for i, ch in enumerate((r, g, b))] + [a])
        disc.alpha_composite(mark, (D // 2 - E // 2, D // 2 - E // 2 - 1))
        # The roundel and its emblem turned to the family's hue here, then folded under the values: turned only at save,
        # a violet-band ring had come out bright gold (critique 11: Adept AIR's roundel at luminance 0.94, over the values)
        bg.alpha_composite(pixel_art.cap_light(rehue_image(disc)), (cx - D // 2, cy - D // 2))
        return
    bg.alpha_composite(disc, (cx - D // 2, cy - D // 2))
    bg.alpha_composite(ornaments.emblem(module, E, CREAM, base), (cx - E // 2, cy - E // 2 - 1))


def nameplate(bg, rect):
    """The wordmark's cream enamel plate: a slight top light, an engraved inner line, a drop shadow."""
    from PIL import Image, ImageDraw, ImageFilter
    if RETRO:
        import retro
        retro.nameplate(bg, rect)
        return
    x, y, w, h = rect
    sh = Image.new("RGBA", (w + 20, h + 20), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([10, 13, w + 9, h + 11], 5, fill=(0, 0, 0, 170))
    bg.alpha_composite(sh.filter(ImageFilter.GaussianBlur(4)), (x - 10, y - 10))
    face = art.vgradient(w, h, (248, 241, 226, 255), (226, 214, 190, 255))
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], 5, fill=255)
    bg.paste(face, (x, y), mask)
    d = ImageDraw.Draw(bg)
    d.rounded_rectangle([x + 3, y + 3, x + w - 4, y + h - 4], 3, outline=(196, 180, 152, 255), width=1)
    d.line([(x + 5, y + 1), (x + w - 6, y + 1)], fill=(255, 252, 244, 255))


def render_background(tab, meter, out_dir, scene):
    from PIL import Image, ImageDraw
    global CURRENT_PLAN, CURRENT_PROPS
    CURRENT_PLAN = getattr(scene, "crop_plan", {})
    CURRENT_PROPS = getattr(scene, "prop_plan", {})
    module = module_of(tab)
    hue = hue_name(module)
    base, light = hue_of(module)
    vivid = page_art(hue)
    bg = vivid.copy()
    bg.alpha_composite(Image.new("RGBA", bg.size, INK[:3] + (ART_TONE,)))   # the frame: the art, toned so the panels lead
    bg.alpha_composite(art.vgradient(SCREEN_W, HEADER_H, HEADER_RGB[0], HEADER_RGB[1]), (0, 0))
    d = ImageDraw.Draw(bg)
    d.rectangle([0, HEADER_H - 2, SCREEN_W, HEADER_H - 1], fill=base)
    x, y, w, h = STRIP
    if not tab.get("graph"):
        well(bg, x, y, w, h, radius=6)
    if tab.get("test"):
        panel_bg(bg, PANEL_X[0], PANEL_Y, SCREEN_W - 32, PANEL_H, title_x=16)
        for i in range(len(TEST_ROWS)):
            d.rectangle([TEST_BOX_X, test_row_y(i), TEST_BOX_X + TEST_BOX_W - 1, test_row_y(i) + TEST_ROW_H - 1],
                        outline=(74, 74, 74, 255))
    else:
        for col, panel in enumerate(tab["panels"]):
            if panel is not None and panel not in ("deck", "graph"):    # a free column, the deck and the graph are drawn
                panel_bg(bg, PANEL_X[col], PANEL_Y, PANEL_W, PANEL_H, plate=scene.plates.get(col))   # by their own decor
        if tab.get("graph"):
            gx0, gw0 = graph_span(tab)
            panel_bg(bg, gx0, GRAPH_TOP, gw0, PANEL_Y + PANEL_H - GRAPH_TOP, plate=scene.plates.get("graph"))
            gx, gy, gw, gh = GRAPH
            well(bg, gx - 1, gy - 1, gw + 2, gh + 2, radius=2, fill=(16, 12, 20, 255))
            for hz in (20, 30, 40, 50, 60, 70, 80, 90, 100, 200, 300, 400, 500, 600, 700, 800, 900,
                       1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000, 20000):
                xx = gx + int(round(math.log10(hz / 20.0) / 3.0 * (gw - 1)))
                d.line([(xx, gy), (xx, gy + gh - 1)], fill=(62, 52, 72, 255) if hz in (100, 1000, 10000) else (40, 33, 48, 255))
    plan = getattr(scene, "story_plan", {}) if STORIES else {}
    for item in scene.decor:
        kind, (rx, ry, rw, rh) = item[0], item[1]
        srect, _skind = story_rect(item) if plan else (None, None)
        if srect is not None and tuple(srect) in plan:
            if kind == "artpanel":
                panel_bg(bg, rx, ry, rw, rh)
            import stories
            story_window(bg, srect, plan[tuple(srect)][0], stories.STILL)
            d = ImageDraw.Draw(bg)
            continue
        if kind == "plate":
            nameplate(bg, (rx, ry, rw, rh))
            d = ImageDraw.Draw(bg)
        elif kind == "artpanel" and PIXEL:    # a column without a panel: a window onto the plugin's world
            panel_bg(bg, rx, ry, rw, rh)
            scene_window(bg, (rx + 12, ry + 12, rw - 24, rh - 24),
                         lambda w, h, v=scene_view(tab, rx): free_scene(w, h, v),
                         key=((rx + 12, ry + 12, rw - 24, rh - 24), scene_view(tab, rx)))
            d = ImageDraw.Draw(bg)
        elif kind == "artpanel":          # a column without a panel: the panel, all window
            panel_bg(bg, rx, ry, rw, rh)
            art_window(bg, page_art(hue_name(item[2]), window=True) if item[2] else vivid, (rx + 12, ry + 12, rw - 24, rh - 24), item[3], item[2])
            d = ImageDraw.Draw(bg)
        elif kind == "vignette":          # MAIN's window: the dog under its sky (critique 11)
            vignette_window(bg, (rx, ry, rw, rh))
            d = ImageDraw.Draw(bg)
        elif kind == "art":               # a window onto its own module's art
            art_window(bg, page_art(hue_name(item[2]), window=True) if item[2] else vivid, (rx, ry, rw, rh), item[3], item[2])
            d = ImageDraw.Draw(bg)
        elif kind == "pushface":          # a push key's raised face, under its text
            bg.alpha_composite(art.push_button(rw, rh, False, rgb4(ACCENT), rgb4(ACCENT_LIGHT), part="face"), (rx, ry))
            d = ImageDraw.Draw(bg)
        elif kind == "deck":              # PLATTER's turntable (its label is a film strip)
            draw_deck(bg, (rx, ry, rw, rh), page_art(hue_name(item[2]), window=True) if item[2] else vivid, item[2])
            d = ImageDraw.Draw(bg)
        elif kind == "window":
            draw_window(d, rx, ry, rw, rh)
        elif kind == "vline" and RETRO:
            import retro
            retro.dashed_vline(bg, rx, ry, rh, (64, 54, 76, 255))
        elif kind == "vline":
            d.line([(rx, ry), (rx, ry + rh - 1)], fill=(56, 46, 66, 255))
        elif kind == "hline":
            d.rectangle([rx, ry, rx + rw - 1, ry + rh - 1], fill=rgb4(ACCENT_LIGHT))
        elif kind == "current":
            d.rectangle([rx + 12, ry + rh + 6, rx + rw - 13, ry + rh + 8], fill=rgb4(ACCENT_LIGHT))
        elif kind == "shape":
            well(bg, rx - 4, ry - 2, rw + 8, rh + 4, radius=3, fill=(10, 8, 14, 255))
            mid = ry + int(round((art.TOP_DB - 0.0) / (art.TOP_DB - art.BOTTOM_DB) * (rh - 1)))
            d.line([(rx, mid), (rx + rw - 1, mid)], fill=(40, 32, 48, 255))
            bg.alpha_composite(art.shape_base(rw, rh, (128, 116, 140, 255), (56, 46, 66, 255)), (rx, ry))
            sx = rx + SHAPE_SPLIT
            for yy in range(ry, ry + rh, 4):
                d.line([(sx, yy), (sx, yy + 1)], fill=(60, 50, 70, 255))
    if tab.get("strip") == "filter" or (meter and tab.get("strip") in ("comp", "tape")):   # the wide bar's well
        bx, by, bw, bh = TAPE_BAR if (tab.get("strip") == "tape" and tab.get("strip_switch")) else WIDE_BAR
        well(bg, bx - 2, by - 2, bw + 4, bh + 4, radius=3, fill=(10, 8, 14, 255))
    if meter and tab.get("strip") == "shaper":
        bx, by, bw, bh = PUNCH_BAR
        for db in range(-24, 25, 6):
            d.line([(punch_x(db), by + bh), (punch_x(db), by + bh + 3)], fill=(128, 116, 140, 255) if db == 0 else (70, 60, 80, 255))
    # text (with an accent glow behind the flagged ones)
    from PIL import Image
    for text, box, em, colour, style, just, halo in scene.baked:
        if halo:
            mask = Image.new("L", bg.size, 0)
            draw_text(ImageDraw.Draw(mask), text, box, em, 255, style, just, warn=False)
            tint = Image.new("RGBA", bg.size, rgb4(ACCENT)[:3] + (0,))
            tint.putalpha(art.glow(mask, 7).point(lambda v: min(255, v * 2)))
            bg.alpha_composite(tint)
    d = ImageDraw.Draw(bg)
    for text, box, em, colour, style, just, halo in scene.baked:
        draw_text(d, text, box, em, rgba(colour), style, just)
    for cname, (cx, cy, cw, ch) in scene.covers.items():       # the page's own paint, to cover a cue (DRY IN)
        save_pil(bg.crop((cx, cy, cx + cw, cy + ch)), os.path.join(out_dir, cname))
    from PIL import ImageChops
    for check in scene.motion_checks:     # a strip covers exactly its still: no seams
        mname, (bx, by, bw, bh), under = check[:3]
        page = bg
        if len(check) > 3 and check[3]:      # a knob level: the page shows its overlays beneath
            page = bg.copy()
            for part, xy in check[3]:
                page.alpha_composite(part.convert("RGBA"), xy)
        off = ImageChops.difference(page.crop((bx, by, bx + bw, by + bh)).convert("RGB"), under.convert("RGB")).getbbox()
        if off:
            print("make_skin: WARNING: %s (%s at %d,%d): the finished page differs under it in %s" % (mname, tab["name"], bx, by, off))
    name = "bg_%s.png" % tab["name"].lower().replace(" ", "_")
    save_pil(bg, os.path.join(out_dir, name))
    return name


# ---- OUTS response curves (same formulas as src/modules/output_colour.h) ----
CURVE2000 = [(0, 0), (100, -0.02), (1000, 0), (1600, -0.02), (2000, -0.04), (2500, -0.07), (3150, -0.11), (4000, -0.18),
             (5000, -0.28), (6300, -0.43), (8000, -0.62), (10000, -0.84), (12500, -1.04), (14000, -1.11), (16000, -1.20),
             (18000, -1.47), (19000, -1.71), (20000, -1.12), (21000, -0.38), (21500, 0.12), (22050, 0.12), (96000, 0.12)]
AIR = [(0, 0), (3000, 0), (3200, 0.2), (4000, 1.1), (5000, 2.5), (6300, 3.2), (8000, 3.8), (10000, 3.7), (12500, 4.4),
       (14000, 5.0), (16000, 5.5), (18000, 5.5), (19000, 4.8), (20000, 3.4), (22050, 0), (96000, 0)]
TILT = [(0, 0), (5000, 0), (6300, 0), (8000, -0.5), (10000, -0.4), (12500, -0.8), (16000, -1.1), (18000, -1.2),
        (20000, -1.0), (22050, 0), (96000, 0)]
CURVE3000 = [(0, 0), (3000, -0.06), (5150, -0.3), (7150, -0.66), (9000, -1.07), (11250, -1.72), (13250, -2.45),
             (15000, -3.28), (16500, -4.38), (17500, -5.33), (18500, -7.1), (19500, -10.67), (20500, -16.8), (21500, -20.5),
             (22050, -21.5), (96000, -21.5)]
BELLS2000 = [(56, 1.40, 2.15), (111, 1.80, 1.80), (212, 2.20, 4.00), (645, 1.29, 1.18), (1959, 1.69, 0.664)]
BELLS3000 = [(145, 2.03, 2.37), (204, -1.39, 1.91), (508, 1.46, 4.12), (863, 1.87, 1.36), (3336, 0.36, 0.96),
             (6238, 1.18, 2.29), (7918, 1.68, 4.44)]


def interp(table, f):
    if f <= table[0][0]:
        return table[0][1]
    for (f0, d0), (f1, d1) in zip(table, table[1:]):
        if f <= f1:
            return d0 + (d1 - d0) * (f - f0) / (f1 - f0)
    return table[-1][1]


def design_fir(db_of_f, sr=44100.0, M=31, K_=1024):
    H = [10 ** (db_of_f((k + 0.5) / (2.0 * K_) * sr) / 20.0) for k in range(K_)]
    taps = []
    for n in range(0, M + 1):
        acc = sum(H[k] * math.cos(math.pi * (k + 0.5) * n / K_) for k in range(K_))
        taps.append(acc / K_ * (0.5 + 0.5 * math.cos(math.pi * n / (M + 1))))
    return taps


def fir_db(taps, f, sr=44100.0):
    w = 2 * math.pi * f / sr
    re = taps[0] + sum(2.0 * taps[n] * math.cos(w * n) for n in range(1, len(taps)))
    return 20 * math.log10(max(abs(re), 1e-12))


def bell_db(f0, gain, q, f, sr=44100.0):
    A, w0 = 10 ** (gain / 40.0), 2 * math.pi * f0 / sr
    alpha = math.sin(w0) / (2 * q)
    b = (1 + alpha * A, -2 * math.cos(w0), 1 - alpha * A)
    a = (1 + alpha / A, -2 * math.cos(w0), 1 - alpha / A)
    z = complex(math.cos(2 * math.pi * f / sr), -math.sin(2 * math.pi * f / sr))
    return 20 * math.log10(abs((b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)))


def hp_db(fc, f, sr=44100.0):
    k = math.tan(math.pi * fc / sr)
    g, a1 = 1 / (1 + k), (k - 1) / (k + 1)
    z = complex(math.cos(2 * math.pi * f / sr), -math.sin(2 * math.pi * f / sr))
    return 20 * math.log10(abs(g * (1 - z) / (1 + a1 * z)))


def response_2000(air, freqs):
    taps = design_fir(lambda f: interp(CURVE2000, f) * (1 - 0.13 * min(1.0, max(0.0, (f - 1000) / 4000.0)))
                      + air * interp(AIR, f) + interp(TILT, f))
    return [fir_db(taps, f) + sum(bell_db(*b, f) for b in BELLS2000) + hp_db(7.3, f) - 1.2 for f in freqs]


def response_3000(freqs):
    taps = design_fir(lambda f: interp(CURVE3000, f))
    return [fir_db(taps, f) + sum(bell_db(*b, f) for b in BELLS3000) + 0.2 for f in freqs]


def graph_freqs():
    gw = GRAPH[2]
    return [20.0 * 10 ** (3.0 * (x + 0.5) / gw) for x in range(gw)]


def curve_rows():
    """The graph rows [c0, c1) that the MPC2000 curves, their fill and the 0 dB line use: its strip keeps only these."""
    gh = GRAPH[3]
    top, bottom, _step = GRAPH_SCALE["2000"]
    freqs = graph_freqs()
    ys = [(top - 0.0) / (top - bottom) * (gh - 1)]
    for i in range(AIR_FRAMES):
        ys.extend(min(gh - 1.0, max(0.0, (top - d) / (top - bottom) * (gh - 1)))
                  for d in response_2000(i / (AIR_FRAMES - 1.0), freqs))
    return max(0, int(min(ys)) - 4), min(gh, int(max(ys)) + 5)     # the 3 px line reaches 1.6 px past y, plus AA


def curve_frame(dbs, w, h, scale, grid=True):
    """One frame: the dB grid of this scale (only its 0 dB line when grid is False), the curve (3 px,
    anti-aliased) and a soft fill to 0 dB, on transparent."""
    top, bottom, step = scale
    img = Img(w, h)
    db = top
    while db >= bottom - 1e-9:
        yy = int(round((top - db) / (top - bottom) * (h - 1)))
        if grid or abs(db) < 1e-9:
            img.rect(1, yy, w - 2, 1, rgba("ff4e4258" if abs(db) < 1e-9 else "ff2e2636"))
        db -= step
    ys = [min(h - 1.0, max(0.0, (top - d) / (top - bottom) * (h - 1))) for d in dbs]
    y0 = (top - 0.0) / (top - bottom) * (h - 1)
    accent = rgba(ACCENT)
    fill = K.with_alpha(accent, 46)
    for x in range(w):
        y = ys[x]
        lo, hi = (y, y0) if y < y0 else (y0, y)
        for yy in range(int(lo) + 1, int(hi)):
            img.blend(yy * w + x, fill)
        prev = ys[x - 1] if x else y
        a, b = min(prev, y) - 1.6, max(prev, y) + 1.6
        for yy in range(max(0, int(a)), min(h, int(b) + 2)):
            cov = min(yy + 1.0, b) - max(float(yy), a)
            if cov > 0:
                img.blend(yy * w + x, accent, min(1.0, cov))
    return img


def render_curves(out_dir):
    gx, gy, gw, gh = GRAPH
    freqs = graph_freqs()
    c0, c1 = curve_rows()
    rows = []
    for i in range(AIR_FRAMES):
        rows.extend(curve_frame(response_2000(i / (AIR_FRAMES - 1.0), freqs), gw, gh, GRAPH_SCALE["2000"],
                                grid=False).rows()[c0:c1])
    write_png(os.path.join(out_dir, "curve_2000.png"), gw, rows)
    write_png(os.path.join(out_dir, "curve_3000.png"), gw, curve_frame(response_3000(freqs), gw, gh, GRAPH_SCALE["3000"]).rows())


SEL_L = 0.14            # a chosen segment's face: the accent's light shade toned to this luminance, nearly opaque, so it
SEL_L_OFF = 0.10        # stands about 2:1 above its unchosen neighbours whatever the hue (critique 15: the accent wash had
SEL_ALPHA = 3.0         # given 1.25:1, Athanor's violet 1.05:1) and its cream word keeps about 5:1; grey while its row is off


def tone(colour, lum):
    """`colour` with its hue kept and its relative luminance set to `lum` (in linear light)."""
    def lin(c):
        c /= 255.0
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

    def srgb(v):
        v = max(0.0, min(1.0, v))
        return int(round(255 * (v * 12.92 if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055)))
    r, g, b = (lin(float(c)) for c in colour[:3])
    k = lum / max(1e-6, 0.2126 * r + 0.7152 * g + 0.0722 * b)
    return (srgb(r * k), srgb(g * k), srgb(b * k), 255)


def sel_face(w, h, colour, lum):
    """A chosen segment's face: the key's four flat bands in `colour` toned to `lum`, nearly opaque."""
    return scaled_alpha(art.button_fill(w, h, tone(colour, lum)), SEL_ALPHA)


def scaled_alpha(img, k):
    """An image with its alpha times k."""
    img = img.copy()
    img.putalpha(img.split()[3].point(lambda a: min(255, int(round(a * k)))))
    return img


def armed_button(w, h, accent, led=True):
    """A switch that is on while its module is off: "armed". The marble look: a grey outline and a hollow grey LED.
    The pixel look (critique 8: armed and off differed only by an outline's weight): a cream outline as seen under
    the cover and, on a switch, a hollow LED ring in the plugin's dimmed accent, so armed reads as "set, waiting"
    next to off's dark filled LED (critique 9: the accent itself stays for what sounds)."""
    from PIL import ImageDraw
    if RETRO:
        import retro
        return retro.armed(w, h, rgba(OFF_SWITCH_TEXT), art._mix(accent, (130, 118, 140, 255), 0.45), led)
    img = art.button(w, h, True, accent, accent, led=led, tone="armed")
    if not PIXEL:
        return img
    dim = art._mix(accent, (130, 118, 140, 255), 0.45)
    d = ImageDraw.Draw(img)
    # the outline in cream as seen under the module's cover, never the accent (critique 9: an off module's selected
    # segment wore the accent, which means "sounding"); a switch keeps its hollow accent LED: set, waiting
    d.rounded_rectangle([1, 1, w - 2, h - 2], 3, outline=rgba(OFF_SWITCH_TEXT), width=2)
    if led:
        cy = h // 2
        d.ellipse([18 - 5, cy - 5, 18 + 5, cy + 5], outline=dim, width=2)
    return img


def chain_block_images(name, w, h, accent, accent_light, armed=False):
    """A chain block's button images: off (outlined, grey emblem, dim name) and on (lit violet: the
    module runs; its emblem in the module's own colour, cream name). armed=True: (off, armed): on but
    silent, a grey outline, a grey emblem and a dim name."""
    from PIL import ImageDraw
    out = []
    base, _light = hue_of(name)
    for on in (False, True):
        img = art.button(w, h, on, accent, accent_light, led=False, tone="armed" if (armed and on) else None)
        if armed and on:
            on = False          # the emblem and name as off: it does not sound
        E = 28
        mark = ornaments.emblem(name, E, CREAM if on else (120, 110, 128, 255), base if on else (96, 86, 106, 255))
        img.alpha_composite(mark, (9, (h - E) // 2))
        draw_text(ImageDraw.Draw(img), name, (E + 12, 0, w - E - 18, h), 17, rgba(TEXT) if on else rgba(DIM), EMPH,
                  "horizontallyCentred verticallyCentred")
        out.append(img)
    return out


def monitor_tag_strip():
    """The header tag: frame k is the tag for code k (the plugin's Monitor read-out): empty for 0,
    then source (k - 1) mod n with "+m" for m = (k - 1) div n further states. Solid magenta with dark
    text: a warning that what you hear is not the mix. Tap it to clear (Monitor Off)."""
    from PIL import Image, ImageDraw
    w, h = MONITOR_TAG[2], MONITOR_TAG[3]
    n = len(MONITOR_SOURCES)
    texts = [MONITOR_SOURCES[(k - 1) % n] + (" +%d" % ((k - 1) // n) if (k - 1) // n else "") for k in range(1, 1 + n * n)]
    role = None       # one face for every state of the tag: Silkscreen Bold, else Regular, else Titillium (device check
    if RETRO:         # 2026-11-30: "DISTORT LISTEN" and "DISTORT LISTEN +1" had been drawn in different faces)
        import retro
        role = next((r for r in ("word", "caption") if all(retro.covers(r, t) and retro.fits(r, t, w - 14) for t in texts)),
                    None)
    frames = []
    for k in range(1 + n * n):
        img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        if k:
            d = ImageDraw.Draw(img)
            if RETRO:
                import retro
                retro.paint(img, retro.corner_mask(w, h), rgb4(OVER))
            else:
                d.rounded_rectangle([0, 0, w - 1, h - 1], 3, fill=rgb4(OVER))
            words = texts[k - 1]
            if role:
                retro.draw(d, role, words, (7, 0, w - 14, h), PAGE_RGB[0], "horizontallyCentred verticallyCentred")
            else:
                em = 14
                while em > 10 and text_width(words, ttf(em, "Bold"), tracking(words, em)) > w - 14:
                    em -= 0.5
                draw_text(d, words, (7, 0, w - 14, h), em, PAGE_RGB[0], "Bold", "horizontallyCentred verticallyCentred",
                          mpc=True)      # Titillium (mpc=True: no pixel face) for every state
        frames.append(img)
    return art._stack(frames)


def amount0_strip():
    """Frame 0: "AMOUNT 0" (the module is on but contributes nothing); frames 1..100: empty."""
    from PIL import Image, ImageDraw
    w, h = AMOUNT0
    frames = [Image.new("RGBA", (w, h), (0, 0, 0, 0)) for _ in range(AMOUNT0_FRAMES)]
    draw_text(ImageDraw.Draw(frames[0]), AMOUNT0_TEXT, (0, 0, w, h), 12, rgba(MUTED), EMPH, "horizontallyCentred verticallyCentred")
    return art._stack(frames)


def strip_veil_image():
    """A switched-off module's live-strip cover: the well colour, part see-through, over the strip's
    captions and meters (their bars rest at their floor anyway). The same strength as the panel cover,
    so a page that is off is dimmed one way; read-outs get Text Dim twins over it, and a display bound
    to a control (the echo repeats) gets a grey twin."""
    from PIL import Image, ImageDraw
    x, y, w, h = STRIP
    img = Image.new("RGBA", (w - 4, h - 4), (0, 0, 0, 0))
    ImageDraw.Draw(img).rounded_rectangle([0, 0, w - 5, h - 5], 5, fill=WELL_RGB[0][:3] + (int(round(255 * STRIP_VEIL_ALPHA)),))
    return img


def strip_cell_span(col):
    """One cell of the live strip, between its dividers (x, width): its own cover's place."""
    x, y, w, h = STRIP
    x0 = x + 2 if col == 0 else PANEL_X[col] - 7
    x1 = x + w - 2 if col == 3 else PANEL_X[col + 1] - 9
    return x0, x1 - x0


def strip_cell_veil_image(col):
    """The strip's cover cut to one cell, so a cell dims with its own line (critique 11)."""
    x0, cw = strip_cell_span(col)
    return strip_veil_image().crop((x0 - STRIP[0] - 2, 0, x0 - STRIP[0] - 2 + cw, STRIP[3] - 4))


def veil_image(width=PANEL_W):
    """A switched-off module's panel cover: the panel's own gradient, part see-through, so the panel
    looks the same and only the text on it falls back."""
    p = art.vgradient(width - 4, PANEL_H - 6, PANEL_RGB[0], PANEL_RGB[1])
    p.putalpha(int(round(255 * VEIL_ALPHA)))
    return p


def list_mark():
    """Three short lines: this knob opens a list on double-tap."""
    from PIL import Image, ImageDraw
    img = Image.new("RGBA", (14, 11), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    for i in range(3):
        d.rectangle([0, i * 4, 13 if i != 1 else 10, i * 4 + 2], fill=rgb4(MUTED))
    return img


def render_assets(out_dir, tabs, meter, scenes):
    os.makedirs(out_dir, exist_ok=True)
    for name in os.listdir(out_dir):        # start clean: no stale images from earlier designs
        if name.endswith(".png") or name in ("TUI.json", "Q-Links.json"):
            os.remove(os.path.join(out_dir, name))
    A, AL = rgb4(ACCENT), rgb4(ACCENT_LIGHT)

    def save(name, img):
        save_pil(img, os.path.join(out_dir, name))

    used = {d for sc in scenes for d in sc.used_defs}
    KL, KS = KNOB_L["knob"][2], KNOB_S["knob"][2]
    KA, KAL = knob_accent()
    deep = FAMILIES[FAMILY]["deep"] if FAMILY else INK[:3]
    for name, size, bi in (("knob_l_uni.png", KL, False), ("knob_l_bi.png", KL, True),
                           ("knob_s_uni.png", KS, False), ("knob_s_bi.png", KS, True)):
        save(name, knob_styles.knob_strip(KNOB_STYLE, size, FRAMES, bi, KA, KAL, deep=deep))
    for tag, size in (("l_rev", KL), ("s_rev", KS), ("l_pos", KL), ("s_pos", KS)):
        if ("plKnob%s%s" % (tag[0].upper(), tag[2:].capitalize())) in used:
            save("knob_%s.png" % tag, knob_styles.knob_strip(KNOB_STYLE, size, FRAMES, False, KA, KAL, deep=deep,
                                                             **({"reverse": True} if tag.endswith("rev") else {"position": True})))
    for name in sorted({op[1] for sc in scenes for op in sc.ops_labels if op[0] == "anim"}):
        if name in MOTION:
            save(name, MOTION[name])
        elif name == "hero_anim.png":
            save(name, pixel_art.hero_strip(FAMILY))
    for name in sorted({op[1] for sc in scenes for op in sc.ops_labels if op[0] == "textimg" and op[1] in MOTION}):
        save(name, MOTION[name])            # the stories' still poses (story_motion)
    off_tags = set()      # the grey twins (switched-off modules and sections) that some page uses
    for d in used:
        if d.startswith("plKnob") and d.endswith("U"):
            base = d[:-1]
            off_tags.add(("l" if base.startswith("plKnobL") else "s") +
                         ("_bi" if base.endswith("Bi") else "_rev" if base.endswith("Rev") else "_pos" if base.endswith("Pos") else "_uni"))
    for tag in sorted(off_tags):
        size = KL if tag.startswith("l") else KS
        save("knob_%s_off.png" % tag, knob_styles.knob_strip(KNOB_STYLE, size, FRAMES, tag.endswith("bi"), KA, KAL, off=True, deep=deep,
                                                             **({"reverse": True} if tag.endswith("rev") else
                                                                {"position": True} if tag.endswith("pos") else {})))
    PK = rgb4(OVER)
    for n in (2, 3, 4):     # segments: off, selected (cream outline), active (violet / magenta), armed (module off)
        specs = [SEG_SPECS[d] for d in used if d in SEG_SPECS and SEG_SPECS[d][0] == n]
        if not specs:
            continue
        save("seg%d_off.png" % n, art.button(SEG_W[n], BTN_H, False, A, AL))
        save("seg%d_sel.png" % n, art.button(SEG_W[n], BTN_H, True, A, AL, tone="neutral", fill=not RETRO))
        if RETRO:            # the chosen face, under the word (sel_fill): critique 14, toned in critique 15
            save("seg%d_sel_fill.png" % n, sel_face(SEG_W[n], BTN_H, rehue_rgb(AL), SEL_L))   # toned in the family's hue
            # (toned before the save's re-hue, a green or gold came out brighter than SEL_L: words fell to 4.1:1)
            save("seg%d_sel_fill_off.png" % n, sel_face(SEG_W[n], BTN_H, (150, 140, 160, 255), SEL_L_OFF))
        if any(sp[1] and not sp[4] for sp in specs):      # lit choices: outline here, the fill under the text
            save("seg%d_on.png" % n, art.button(SEG_W[n], BTN_H, True, A, AL, fill=False))
            save("seg%d_fill.png" % n, art.button_fill(SEG_W[n], BTN_H, A))
        if any(sp[1] and sp[4] for sp in specs):
            save("seg%d_mon.png" % n, art.button(SEG_W[n], BTN_H, True, PK, PK, tone="monitor", fill=False))
            save("seg%d_mon_fill.png" % n, art.button_fill(SEG_W[n], BTN_H, PK))
        if any(sp[2] for sp in specs):
            save("seg%d_armed.png" % n, armed_button(SEG_W[n], BTN_H, A, led=False))
    for img, (w, h) in (("wide", (268, BTN_H)), ("half", (131, BTN_H))):   # bool buttons, by tone
        family = "plButtonHalf" if img == "half" else "plButton"
        mine = [d for d in used if d.startswith(family) and (img == "half" or not d.startswith("plButtonHalf"))
                and d != "plButtonPush"]
        if not mine:
            continue
        save(img + "_off.png", art.button(w, h, False, A, AL, led=True))
        tones = {d.rstrip("U")[-1] if d.rstrip("U")[-1] in "MN" else "" for d in mine if not d.endswith("U")}
        if "" in tones:          # violet and magenta: outline and LED here, the fill under the caption (lit_fill)
            save(img + "_on.png", art.button(w, h, True, A, AL, led=True, fill=False))
            save(img + "_fill.png", art.button_fill(w, h, A))
        if "M" in tones:
            save(img + "_mon_on.png", art.button(w, h, True, PK, PK, led=True, tone="monitor", fill=False))
            save(img + "_mon_fill.png", art.button_fill(w, h, PK))
        if "N" in tones:
            save(img + "_neu_on.png", art.button(w, h, True, A, AL, led=True, tone="neutral"))
        if any(d.endswith("U") for d in mine):
            save(img + "_armed.png", armed_button(w, h, A, led=True))
    if "plButtonPush" in used:
        save("push_on.png", art.push_button(268, BTN_H, True, A, AL))
        save("push_off.png", art.push_button(268, BTN_H, False, A, AL, part="edge"))
    if "plPushHalf" in used:
        save("pushh_on.png", art.push_button(131, BTN_H, True, A, AL))
        save("pushh_off.png", art.push_button(131, BTN_H, False, A, AL, part="edge"))
    for name, (w, h), d in (("power", POWER, "plPower"), ("mtr", METERS_BTN[2:], "plMeters")):
        if d in used:
            save(name + "_on.png", art.button(w, h, True, A, AL, led=True, fill=False))
            save(name + "_off.png", art.button(w, h, False, A, AL, led=True))
    if "plPowerU" in used:       # its armed twin's "on" (a section's IN while its module is off)
        save("power_armed.png", armed_button(POWER[0], POWER[1], A, led=True))
    if "plPower" in used:        # the power switch's fill: a 2-frame strip under its label (frame 1: on)
        from PIL import Image
        save("power_fill.png", art._stack([Image.new("RGBA", POWER, (0, 0, 0, 0)), art.button_fill(POWER[0], POWER[1], A)]))
    if "plMeters" in used:
        save("mtr_fill.png", art.button_fill(METERS_BTN[2], METERS_BTN[3], A))
    if "plClear" in used:
        from PIL import Image, ImageDraw
        cw, ch = CLEAR_BOX[2], CLEAR_BOX[3]
        ty = MONITOR_TAG[1] - CLEAR_BOX[1]
        save("clear_off.png", Image.new("RGBA", (cw, ch), (0, 0, 0, 0)))
        held = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))
        ImageDraw.Draw(held).rounded_rectangle([0, ty, cw - 1, ty + MONITOR_TAG[3] - 1], 3, fill=INK[:3] + (110,),
                                               outline=(255, 255, 255, 200), width=2)
        save("clear_on.png", held)
    item_imgs = {op[1] for sc in scenes for op in sc.ops_items if op[0] == "textimg"}
    if "graph_grid.png" in item_imgs:      # the graph's grid lines (MPC2000 always, MPC3000 while OUTS is off)
        from PIL import Image
        save("graph_grid.png", Image.new("RGBA", (GRAPH[2] - 2, 1), rgba("ff2e2636")))
    if "graph_flat.png" in item_imgs:      # OUTS off: the flat 0 dB response, in off grey
        from PIL import Image, ImageDraw
        flat = Image.new("RGBA", (GRAPH[2] - 2, 3), (0, 0, 0, 0))
        ImageDraw.Draw(flat).rectangle([0, 0, GRAPH[2] - 3, 2], fill=OFF_GLYPH[1])
        save("graph_flat.png", flat)
    for vname in sorted({op[1] for sc in scenes for op in sc.ops_labels
                         if op[0] == "textimg" and op[1].startswith("window_veil_")}):
        from PIL import Image, ImageDraw
        ww, wh = (int(v) for v in vname[12:-4].split("x"))     # a window of a module that is off: smoke over it
        img = Image.new("RGBA", (ww, wh), (0, 0, 0, 0))
        ImageDraw.Draw(img).rounded_rectangle([0, 0, ww - 1, wh - 1], 6, fill=INK[:3] + (WINDOW_VEIL,))
        save(vname, img)
    for vname in sorted({op[1] for sc in scenes for op in sc.ops_labels if op[0] == "textimg" and op[1].startswith("veil")}):
        save(vname, veil_image(PANEL_W if vname == "veil.png" else int(vname[5:-4])))
    if any(op[0] == "textimg" and op[1] == "strip_veil.png" for sc in scenes for op in sc.ops_labels):
        save("strip_veil.png", strip_veil_image())
    for vname in sorted({op[1] for sc in scenes for op in sc.ops_labels if op[0] == "textimg"
                         and op[1].startswith("strip_veil_c")}):
        save(vname, strip_cell_veil_image(int(vname[len("strip_veil_c"):-4])))
    if "amount0.png" in {op[1] for sc in scenes for op in sc.ops_items if op[0] == "strip"}:
        save("amount0.png", amount0_strip())
    if any(op[0] == "textimg" and op[1] == "list_mark.png" for sc in scenes for op in sc.ops_labels):
        save("list_mark.png", list_mark())
    if any(d.startswith("plChain") for d in used):
        for i, (link, box) in enumerate(zip(CHAIN, chain_boxes(len(CHAIN)))):
            off, on = chain_block_images(link[0], box[2], box[3], A, AL)
            save("chain_%d_off.png" % i, off)
            save("chain_%d_on.png" % i, on)
            if "plChain%dA" % i in used:
                save("chain_%d_armed.png" % i, chain_block_images(link[0], box[2], box[3], A, AL, armed=True)[1])
    if any(op[0] == "textimg" and op[1] == "ghost_btn.png" for sc in scenes for op in sc.ops_labels):
        save("ghost_btn.png", art.ghost_outline(268, BTN_H))
    if any(op[0] == "textimg" and op[1] in ("ghost_l.png", "ghost_s.png") for sc in scenes for op in sc.ops_labels):
        from PIL import Image
        for tag, size in (("l", KL), ("s", KS)):
            strip = Image.open(os.path.join(out_dir, "knob_%s_uni.png" % tag))
            fr = FRAMES // 2
            save("ghost_%s.png" % tag, art.ghost(strip.crop((0, fr * size, size, (fr + 1) * size))))
    if "Monitor" in PARAMS and MONITOR_SOURCES:
        save("monitor_tag.png", monitor_tag_strip())
    # Glyphs (lit, and grey for rows that dim on their own) and emblems
    arc = art._mix(A, AL, 0.25)
    gl_line, gl_dim = (206, 194, 214, 255), (88, 76, 100, 255)
    for name in sorted({op[1] for sc in scenes for op in sc.ops_labels if op[0] == "strip" and op[1].startswith("gl_")}):
        kind = name[3:-4]
        if kind.endswith("_off"):
            save(name, ornaments.glyph_strip(kind[:-4], *OFF_GLYPH, frames=OFF_GLYPH_FRAMES))
        else:
            save(name, ornaments.glyph_strip(kind, gl_line, arc, gl_dim))
    for mod, size in sorted({e for sc in scenes for e in sc.emblems}):
        base, _light = hue_of(mod)
        save("em_%s_%d.png" % (mod.lower(), size), ornaments.emblem(mod, size, CREAM, base))
        save("em_%s_%d_off.png" % (mod.lower(), size), ornaments.emblem(mod, size, (112, 102, 120, 255), (90, 80, 98, 255)))
    strips = {op[1] for sc in scenes for op in sc.ops_items if op[0] == "strip"}
    if "lvl_wide.png" in strips:
        save("lvl_wide.png", art.level_bar_strip(WIDE_CELL_BAR, ACT_BAR[3], 61, ((107, 33, 168, 255), A), hot=True))
    if "dyn_bar.png" in strips:
        save("dyn_bar.png", art.punch_meter_strip(ACT_BAR[2], ACT_BAR[3], METER_FRAMES, METER_DB, METER_SHOWN_DB,
                                                  ((126, 34, 206, 255), (240, 171, 252, 255)), (AL, (243, 232, 255, 255))))
    if "act_level_61.png" in strips and not (meter and any(t.get("strip") in ("activity", "echo") for t in tabs)):
        save("act_level_61.png", art.level_bar_strip(ACT_BAR[2], ACT_BAR[3], 61, ((107, 33, 168, 255), A), hot=True))
    if meter:
        zero = (0.0 - IO_LEVEL_DB[0]) / (IO_LEVEL_DB[1] - IO_LEVEL_DB[0])
        off, lit = art.io_meter_images(IO_METER_W, 10, zero, [(0.0, (88, 28, 135, 255)), (0.55, A), (zero - 0.02, AL),
                                                         (zero + 0.01, (255, 140, 196, 255)), (1.0, rgb4(OVER))])
        save("io_off.png", off)
        save("io_lit.png", lit)
    if any(t.get("strip") == "shaper" for t in tabs):
        sx, sy, sw, sh = SHAPE_BOX
        attacks, sustains = art.shape_strips(sw, sh, SHAPE_SPLIT, SHAPE_FRAMES, A, AL)
        for s in range(3):
            save("shape_att_%d.png" % s, attacks[s])
            save("shape_sus_%d.png" % s, sustains[s])
        if meter:
            bx, by, bw, bh = PUNCH_BAR
            save("punch_meter.png", art.punch_meter_strip(bw, bh, METER_FRAMES, METER_DB, METER_SHOWN_DB,
                                                          ((126, 34, 206, 255), (240, 171, 252, 255)), (AL, (243, 232, 255, 255))))
            save("punch_hold.png", art.punch_hold_strip(bw, bh, METER_FRAMES, METER_DB, METER_SHOWN_DB))
            save("hit_led.png", art.hit_led_strip(HIT_LED[2], HIT_FRAMES, A, AL))
    if meter and any(t.get("strip") in ("activity", "echo") for t in tabs):
        ax, ay, aw, ah = ACT_BAR
        cells = ([c for c in ACTIVITY] if any(t.get("strip") == "activity" for t in tabs) else []) + \
                [c for t in tabs if t.get("strip") == "echo" for c in echo_cells(t)] + \
                ([ECHO_CLIP] if any(t.get("strip") == "echo" and echo_line(t) is None for t in tabs) else [])
        for frames, kind in sorted({(c[2], c[3]) for c in cells}):
            colours = ((107, 33, 168, 255), A) if kind == "level" else ((196, 160, 250, 255), (243, 232, 255, 255))
            save("act_%s_%d.png" % (kind, frames), art.level_bar_strip(aw, ah, frames, colours, hot=kind == "level"))
    if meter and any(t.get("strip") == "echo" and echo_line(t) is not None for t in tabs):
        rx, ry, rw, rh = REPEATS
        save("repeats.png", art.repeats_strip(rw, rh, REPEAT_FRAMES, A, AL))
        if "repeats_off.png" in strips:      # ECHO off: the same pattern in the grey twins' colours
            save("repeats_off.png", art.repeats_strip(rw, rh, REPEAT_FRAMES, OFF_GLYPH[0], OFF_GLYPH[1]))
    if "deck_label.png" in {op[1] for sc in scenes for op in sc.ops_labels if op[0] == "strip"}:
        deck_tab = next(t for t in tabs if t.get("deck"))
        base, light = hue_of(module_of(deck_tab))
        deck_scene = next(sc for t, sc in zip(tabs, scenes) if t.get("deck"))
        if PIXEL:
            rect = deck_scene.deck_rect
            save("deck_label.png", deck_label_strip_pixel(rect, art._mix(base, INK, 0.45), light, CREAM))
            save("deck_arc.png", deck_arc_strip_pixel(rect, rgb4(ACCENT), rgb4(ACCENT_LIGHT)))
    if "deck_label.png" in {op[1] for sc in scenes for op in sc.ops_labels if op[0] == "strip"} and not PIXEL:
        save("deck_label.png", ornaments.record_label_strip(DECK_LABEL, DECK_FRAMES, art._mix(base, INK, 0.45), light, CREAM,
                                                            WORDMARK if len(WORDMARK) <= 7 else "AUXIOX",
                                                            os.path.join(FONT_DIR, FONT_FILES["Bold"])))
        save("deck_arc.png", deck_arc_strip(rgb4(ACCENT), rgb4(ACCENT_LIGHT)))
    bx, by, bw, bh = WIDE_BAR
    if meter and any(t.get("strip") == "comp" for t in tabs):
        save("gr_bar.png", art.level_bar_strip(bw, bh, GR_FRAMES, ((196, 160, 250, 255), (243, 232, 255, 255))))
    if any(t.get("strip") == "filter" for t in tabs):
        save("pass_bar.png", art.level_bar_strip(bw, bh, PASS_FRAMES, ((88, 28, 135, 255), AL)))
    if meter and any(t.get("strip") == "tape" for t in tabs):
        lo, hi = TAPE_VU
        if any(t.get("strip") == "tape" and t.get("strip_switch") for t in tabs):
            bw = TAPE_BAR[2]
        save("vu_bar.png", art.level_bar_strip(bw, bh, VU_FRAMES, ((107, 33, 168, 255), A),
                                               over=((0.0 - lo) / (hi - lo), rgb4(OVER))))
    if meter and any(t.get("strip") == "vinyl" for t in tabs):
        ax, ay, aw, ah = ACT_BAR
        vb, vl = hue_of("VINYL")     # critique 14: in VINYL's own ash, not the accent (the platter's 100 % is its normal
        for col, (_cap, _param, frames, _rng, _scale) in enumerate(VINYL_CELLS):     # speed: a full accent bar read as hot)
            save("vinyl_%d.png" % col, art.level_bar_strip(aw, ah, frames, (art._mix(vb, (13, 10, 17, 255), 0.35), vl)))
    for tab, scene in zip(tabs, scenes):
        render_background(tab, meter, out_dir, scene)
        for fname, text, size, em, colour, style, just, underline in scene.text_images:
            text_image(os.path.join(out_dir, fname), text, size, em, colour, style, just, underline)
        for fname in scene.windows:
            from PIL import Image, ImageDraw
            w, h = (int(v) for v in fname[4:-4].split("x"))
            img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
            draw_window(ImageDraw.Draw(img), 0, 0, w, h)
            save(fname, img)
    if any(t.get("graph") for t in tabs):
        render_curves(out_dir)


# --------------------------------------------------------------------------------------------
# Checks
# --------------------------------------------------------------------------------------------
def check_params():
    path = os.path.join(PROJECT, "build", "params.json")
    if not os.path.isfile(path):
        print("make_skin: NOTE: build/params.json not found; run a native build first to check parameter names.")
        return
    with open(path, "r", encoding="utf-8") as f:
        params = json.load(f)["params"]
    by_name = {p["name"]: p for p in params}
    for name, idx in PARAMS.items():
        p = by_name.get(name)
        if p is None or p["index"] != idx:
            raise SystemExit("make_skin: parameter %r is index %s in the plugin, %d here" % (name, p and p["index"], idx))
        if name in CHOICES and p.get("choices") and len(p["choices"]) != len(CHOICES[name]):
            raise SystemExit("make_skin: %r has %d choices in the plugin, %d here" % (name, len(p["choices"]), len(CHOICES[name])))


# --------------------------------------------------------------------------------------------
# Preview (optional, Pillow): approximates the MPC rendering (Helvetica Neue for Titillium Web)
# --------------------------------------------------------------------------------------------
def render_preview(tabs, scenes, skin_dir, out_dir):
    """Approximates the MPC screen: the skin's own images, plus the value labels drawn the way the
    MPC draws them (Titillium Web at height / 1.525 em)."""
    from PIL import Image, ImageDraw
    with open(os.path.join(PROJECT, "build", "params.json"), "r", encoding="utf-8") as f:
        params = {p["index"]: p for p in json.load(f)["params"]}
    def io(db):
        return (db - IO_LEVEL_DB[0]) / (IO_LEVEL_DB[1] - IO_LEVEL_DB[0])
    demo = {"Attack": (0.70, "+40 %"), "Sustain": (0.40, "-20 %"), "Gain Meter": ((9.7 + METER_DB) / (2 * METER_DB), "+9.7 dB"),
            "Gain Hold": ((14.0 + METER_DB) / (2 * METER_DB), "+14.0 dB"), "Hit": (6 / 7.0, "86 %"),
            "In Level": (io(-9.0), "-9.0 dB"), "In Hold": (io(-4.0), "-4.0 dB"),
            "Out Level": (io(-6.5), "-6.5 dB"), "Out Hold": (io(-1.5), "-1.5 dB"),
            "Bass Level": (42 / 60.0, "-18.0 dB"), "Exc Level": (48 / 60.0, "-12.0 dB"),
            "Mid GR": (2.5 / 6.0, "-2.5 dB"), "Clip GR": (4.0 / 24.0, "-4.0 dB"), "Meters": (1.0, "ON"),
            "Bass Amount": (0.62, "62 %"), "Exciter": (0.55, "55 %"), "Mid Comp": (0.4, "40 %"), "Clip Drive": (0.25, "+6.0 dB"),
            "Harmonics": (1.0, "ON"), "Bass Freq": (6 / 13.0, "G#1 52 Hz"),
            "Echo": (1.0, "ON"), "Echo Time": (229 / 5000.0, "229 ms"), "Slap Meter": (44 / 60.0, "-16.0 dB"),
            "Plate Meter": (38 / 60.0, "-22.0 dB"), "Echo Clip": (1.5 / 24.0, "-1.5 dB"), "Slap Fbk": (0.35, "35.0 %"),
            "Plate Mod": (0.3, "30 %"), "Plate RT": (math.log(2.4 / 0.1) / math.log(200.0), "2.4 s"),
            "Comp": (1.0, "ON"), "Comp GR": (4.5 / 20.0, "-4.5 dB"), "Filter On": (1.0, "ON"),
            "Filter": (0.62, "1.38 kHz"), "Filter Hz": (0.5, "1.38 kHz"),
            "Tape VU": ((-3.0 - TAPE_VU[0]) / (TAPE_VU[1] - TAPE_VU[0]), "-3.0 VU"), "Platter": (1.0, "100 %"),
            "Click Rate": (14 / 60.0, "14 /s"), "Cons In Lvl": (42 / 60.0, "-18.0 dB"), "Cons Out Lvl": (47 / 60.0, "-13.0 dB"),
            "Dist In Lvl": (44 / 60.0, "-16.0 dB"), "Dist Out Lvl": (50 / 60.0, "-10.0 dB"), "Dyn Gain": ((3.5 + METER_DB) / (2 * METER_DB), "+3.5 dB"),
            "Osc Freq": (0.01, "110 Hz"), "Enh In Lvl": (45 / 60.0, "-15.0 dB"), "Enh Out Lvl": (48 / 60.0, "-12.0 dB")}
    demo.update(DEMO)   # the plugin's own preview values
    by_index = {i: n for n, i in PARAMS.items()}
    preview_model = [0]

    powers = {c[1] for c in CHAIN} | {t.get("power") for t in tabs if t.get("power")} | \
             {pn.get("power") for t in tabs for pn in t.get("panels", []) if isinstance(pn, dict) and pn.get("power")}

    def value_of(param):
        p = params[PARAMS[param]]
        if PREVIEW_POWER and param in powers:
            on = PREVIEW_POWER == "on"
            return (1.0 if on else 0.0), CHOICES.get(param, ["OFF", "ON"])[1 if on else 0]
        if PREVIEW_POWER == "off" and param == "Monitor":     # the plugin never tags a module that is off
            return 0.0, "-"
        if PREVIEW_POWER == "off" and not p.get("automatable", True):   # every read-out rests while its module is off
            return p["default"], p["display"]
        if param in demo:
            return demo[param]
        if param == "Outs Model":
            return float(preview_model[0]), CHOICES[param][preview_model[0]]
        norm = p["default"]
        text = p["display"]
        if param in CHOICES:
            text = CHOICES[param][int(round(norm * (len(CHOICES[param]) - 1)))]
        return norm, text

    def label(dr, text, b, height, style, just="left verticallyCentred", colour=TEXT):
        x, y, w, h = b      # the MPC insets label text 5 px from the left and right
        draw_text(dr, text, (x + LABEL_INSET, y, w - 2 * LABEL_INSET, h), height / LINE_EM, rgba(colour), style, just, warn=False,
                  mpc=True)

    def paste(im, name, xy, crop=None):
        src = Image.open(os.path.join(skin_dir, name)).convert("RGBA")
        if crop:
            src = src.crop(crop)
        im.alpha_composite(src, xy)

    os.makedirs(out_dir, exist_ok=True)
    for tab, scene in zip(tabs, scenes):
        for model in ((0, 1) if tab.get("graph") else (0,)):
            preview_model[0] = model
            im = Image.open(os.path.join(skin_dir, "bg_%s.png" % tab["name"].lower().replace(" ", "_"))).convert("RGBA")
            dr = ImageDraw.Draw(im)

            def visible(v):
                """Evaluates IndexedEnabling handles against the demo values (a list: all must hold)."""
                if not v:
                    return True
                for hdl in ([v] if isinstance(v, str) else v):
                    if hdl.startswith("RangedEnabling/"):
                        _, lo, hi, n, rest = hdl.split("/", 4)
                    else:
                        _, lo, n, rest = hdl.split("/", 3)
                        hi = lo
                    norm = value_of(by_index[int(rest.split()[-1])])[0]
                    if not int(lo) <= int(round(norm * (int(n) - 1))) <= int(hi):
                        return False
                return True

            for op in scene.ops:   # text and labels first, then controls, as on the MPC
                kind = op[0]
                if kind == "textimg":
                    _, fname, xy, vis = op
                    if visible(vis):
                        paste(im, fname, xy)
                elif kind == "anim":
                    _, image, frames, (x, y, w, h), vis = op
                    if visible(list(vis)):
                        fr = frames // 4      # a frame with the light up
                        paste(im, image, (x, y), (0, fr * h, w, (fr + 1) * h))
                elif kind == "value":
                    _, param, b, size, style, just, colour, vis = op
                    if visible(vis):
                        label(dr, value_of(param)[1], b, size, style, just, colour)
                elif kind == "strip":
                    _, image, param, frames, (x, y, w, h), vis = op
                    if visible(list(vis)):
                        fr = int(round(value_of(param)[0] * (frames - 1)))
                        paste(im, image, (x, y), (0, fr * h, w, (fr + 1) * h))
                elif kind == "meter":
                    _, (x, y, w, h), level, hold = op
                    paste(im, "io_off.png", (x, y))
                    lw = int(round(value_of(level)[0] * w))
                    if lw > 0:
                        paste(im, "io_lit.png", (x, y), (0, 0, lw, h))
                    hx = x + int(round(value_of(hold)[0] * (w - 2)))
                    dr.rectangle([hx, y, hx + 1, y + h - 1], fill=(245, 245, 245, 255))
                elif kind == "instance":
                    _, defname, param, (x, y, w, h), vis = op
                    if not visible(vis) or defname == "plTestText":
                        continue
                    if defname == "plMeters":
                        paste(im, "mtr_%s.png" % ("on" if value_of(param)[0] >= 0.5 else "off"), (x, y))
                        continue
                    norm, text = value_of(param)
                    if defname == "plClear":
                        continue
                    if defname.startswith("plKnob"):
                        base = defname[:-1] if defname.endswith("U") else defname
                        geo = KNOB_LC if base == "plKnobLC" else (KNOB_L if base.startswith("plKnobL") else KNOB_S)
                        kx, ky, ks = geo["knob"]
                        strip = "knob_%s_%s%s.png" % ("s" if geo is KNOB_S else "l",
                                                      "bi" if base.endswith("Bi") else "rev" if base.endswith("Rev") else
                                                      "pos" if base.endswith("Pos") else "uni",
                                                      "_off" if defname.endswith("U") else "")
                        fr = int(round(norm * (FRAMES - 1)))
                        vx, vy, vw, vh, vs, vst = geo["value"]
                        label(dr, text, (x + vx, y + vy, vw, vh), vs, vst, colour=VALUE_OFF if defname.endswith("U") else TEXT)
                        paste(im, strip, (x + kx, y + ky), (0, fr * ks, ks, (fr + 1) * ks))
                    elif defname in SEG_SPECS:
                        n, active, unpowered, order, monitor = SEG_SPECS[defname]
                        sel = int(round(norm * (n - 1)))
                        for p, (bx, by, bw, bh) in enumerate(seg_layout(n)):
                            i = order[p]
                            if i != sel:
                                img = "seg%d_off.png" % n
                            elif unpowered:
                                img = "seg%d_armed.png" % n
                            elif i in active:
                                img = "seg%d_%s.png" % (n, "mon" if monitor else "on")
                            else:
                                img = "seg%d_sel.png" % n
                            paste(im, img, (x + bx, y + by))
                    elif defname == "plButtonPush":
                        paste(im, "push_%s.png" % ("on" if norm >= 0.5 else "off"), (x + 16, y + BTN_YC))
                    elif defname == "plPushHalf":
                        paste(im, "pushh_%s.png" % ("on" if norm >= 0.5 else "off"), (x, y + BTN_YC))
                    elif defname.startswith("plButton"):
                        half = defname.startswith("plButtonHalf")
                        rest = defname[12:] if half else defname[8:]
                        armed = rest.endswith("U")
                        rest = rest.rstrip("U")
                        tone = {"M": "_mon", "N": "_neu"}.get(rest[-1:], "") if rest else ""
                        stem = "half" if half else "wide"
                        img = (stem + "_off.png") if norm < 0.5 else (stem + ("_armed.png" if armed else tone + "_on.png"))
                        centred = rest.startswith("C")
                        paste(im, img, (x if half else x + 16, y + (BTN_YC if centred else BTN_Y)))
                    elif defname.startswith("plChain"):
                        ci = defname[7:].rstrip("A")
                        paste(im, "chain_%d_%s.png" % (int(ci), ("armed" if defname.endswith("A") else "on") if norm >= 0.5 else "off"), (x, y))
                    elif defname in ("plPower", "plPowerU"):
                        on, armed = norm >= 0.5, defname == "plPowerU"
                        if on and not armed:
                            paste(im, "power_fill.png", (x, y), (0, h, w, 2 * h))
                        label(dr, CHOICES[param][1 if on else 0], (x + 28, y, w - 34, h), 24, EMPH, "horizontallyCentred verticallyCentred",
                              OFF_SWITCH_TEXT if armed else TEXT)
                        paste(im, "power_%s.png" % (("armed" if armed else "on") if on else "off"), (x, y))
                elif kind == "curve":
                    _, image, (gx, gy, gw, gh), vis = op
                    if not visible(vis):
                        continue
                    src = Image.open(os.path.join(skin_dir, image)).convert("RGBA")
                    if src.height > gh:
                        fr = (AIR_FRAMES - 1) // 2
                        src = src.crop((0, fr * gh, gw, (fr + 1) * gh))
                    im.alpha_composite(src, (gx, gy))
            dr = ImageDraw.Draw(im)
            if tab.get("panels"):   # the MPC's Q-Link group highlight on the first panel: orange frame and "Q" badge
                orange = (255, 140, 0, 255)
                x0, y0 = PANEL_X[0], PANEL_Y
                dr.rectangle([x0, y0, x0 + PANEL_W - 1, y0 + PANEL_H - 1], outline=orange)
                dr.rectangle([x0, y0, x0 + 37, y0 + 37], fill=(38, 38, 38, 255))
                draw_text(dr, "Q", (x0, y0, 38, 38), 20, orange, "Bold", "horizontallyCentred verticallyCentred", warn=False, mpc=True)
            full = Image.new("RGBA", (1280, 800), (0, 0, 0, 255))
            full.alpha_composite(im, (0, 110))
            fd = ImageDraw.Draw(full)
            draw_text(fd, "MPC screen header (drawn by the MPC)", (24, 30, 600, 40), 20, (110, 110, 110, 255), REG, "left", warn=False,
                      mpc=True)
            keys = []
            for t in tabs:
                k = t.get("key", t["name"])
                if k not in keys:
                    keys.append(k)
            for i, k in enumerate(keys):     # the MPC's 6 key slots: 213 px apart, 180 px wide
                bx = 16 + i * 213
                on = k == tab.get("key", tab["name"])
                if on:
                    fd.rectangle([bx, 738, bx + 180, 742], fill=(230, 30, 60, 255))
                draw_text(fd, k, (bx, 748, 180, 44), 20, rgba(TEXT), REG, "horizontallyCentred verticallyCentred", warn=False, mpc=True)
            suffix = "" if not tab.get("graph") else ("_mpc2000" if model == 0 else "_mpc3000")
            path = os.path.join(out_dir, "preview_%s%s.png" % (tab["name"].lower().replace(" ", "_"), suffix))
            (rehue_image(full.convert("RGB")) if REHUE is not None else full.convert("RGB")).save(path)   # its labels too
            print("make_skin: preview", path)


# --------------------------------------------------------------------------------------------
# Desktop chrome: what the MPC draws itself under its screen (the function keys), drawn by the kit for
# the desktop editor (plugins/desktop/), in the same 8-bit keys, faces and family colours as the skin.
# The desktop shows the skin's 1280 x 628 pages unchanged, with this bar of page keys below them.
# --------------------------------------------------------------------------------------------
DESKTOP_BAR_H = 68                      # the bar under the 1280 x 628 page: the editor is 1280 x 696 at 1x
DESKTOP_KEY = (16, 213, 11, 180, BTN_H) # first key x, pitch (the MPC's six key slots), y, width, height
DESKTOP_DOT = 6                         # a sub-page dot: 3 G square


def render_desktop_chrome(tabs, out_dir):
    """Writes the desktop's page-key bar into out_dir: keybar.png (the bar: page ink and a recessed well),
    key_<i>_off.png / key_<i>_on.png (each key raised or pressed with its lamp lit, its name baked in the pixel
    face), dot_off.png / dot_on.png (one per sub-page), and chrome.json (the layout, the pages under each key,
    and the family's colours for what the editor draws itself: value entry and menus)."""
    from PIL import Image, ImageDraw
    os.makedirs(out_dir, exist_ok=True)
    for name in os.listdir(out_dir):          # start clean, as render_assets does
        if name.endswith(".png") or name == "chrome.json":
            os.remove(os.path.join(out_dir, name))
    A, AL = rgb4(ACCENT), rgb4(ACCENT_LIGHT)
    x0, pitch, ky, kw, kh = DESKTOP_KEY

    keys = []                                 # in fnKeyIndex order: the order a key first appears in TABS
    for t in tabs:
        if t.get("test"):
            continue
        k = t.get("key", t["name"])
        if k not in [e["key"] for e in keys]:
            keys.append({"key": k, "pages": []})
        next(e for e in keys if e["key"] == k)["pages"].append(t["name"])

    bar = Image.new("RGBA", (1280, DESKTOP_BAR_H), INK)
    well(bar, 16, 6, 1248, DESKTOP_BAR_H - 12)
    save_pil(bar, os.path.join(out_dir, "keybar.png"))
    for i, entry in enumerate(keys):
        for on in (False, True):
            img = art.button(kw, kh, on, A, AL, led=True)
            draw_text(ImageDraw.Draw(img), entry["key"], (30, 0, kw - 36, kh), BTN_TEXT, rgb4(TEXT if on else MUTED), EMPH,
                      "horizontallyCentred verticallyCentred")
            save_pil(img, os.path.join(out_dir, "key_%d_%s.png" % (i, "on" if on else "off")))
        entry.update({"x": x0 + i * pitch, "y": ky, "w": kw, "h": kh,
                      "off": "key_%d_off.png" % i, "on": "key_%d_on.png" % i})
    for on, colour in ((False, (98, 86, 110, 255)), (True, AL)):
        save_pil(Image.new("RGBA", (DESKTOP_DOT, DESKTOP_DOT), colour), os.path.join(out_dir, "dot_%s.png" % ("on" if on else "off")))

    def turned(argb):        # an ARGB colour as the skin shows it (the family's hue)
        return rehue_hex(argb) if REHUE is not None else argb
    # Sub-page dots: a row centred under the key's word (the word's box is x 30 .. w - 6), 3 G above the lip.
    dot = {"size": DESKTOP_DOT, "pitch": DESKTOP_DOT + 4, "centreX": 30 + (kw - 36) // 2, "y": kh - DESKTOP_DOT - 6,
           "off": "dot_off.png", "on": "dot_on.png"}
    chrome = {"version": 1, "width": 1280, "pageHeight": 628, "barHeight": DESKTOP_BAR_H, "bar": "keybar.png",
              "keys": keys, "dot": dot,
              "colours": {"ink": turned("ff%02x%02x%02x" % INK[:3]), "accent": turned(ACCENT), "accentLight": turned(ACCENT_LIGHT),
                          "text": TEXT, "muted": MUTED, "dim": DIM, "well": turned("ff%02x%02x%02x" % WELL_RGB[0][:3])}}
    with open(os.path.join(out_dir, "chrome.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(chrome, f, indent=2)
        f.write("\n")
    print("make_skin: desktop chrome in %s (%d keys: %s)" % (out_dir, len(keys), ", ".join(e["key"] for e in keys)))


# --------------------------------------------------------------------------------------------
# README screen map: every page, panel and caption with the parameter it sets (the screen carries no
# explanations, so the README must lead from a caption to its parameter's description).
# --------------------------------------------------------------------------------------------
SCREEN_MAP_START, SCREEN_MAP_END = "<!-- screen-map:start -->", "<!-- screen-map:end -->"


def screen_map(tabs):
    def cell(ctl):
        if ctl is None:
            return "–"
        if ctl[0] == "buttons2":
            (p1, t1), (p2, t2) = ctl[1], ctl[2]
            cap = ctl[3] + ": " if ctl[3] else ""
            return "%s%s · %s (`%s`, `%s`)" % (cap, t1, t2, p1, p2)
        if ctl[0] == "pushes2":      # two half-width push keys (critique 10: the README had printed the tuple)
            (p1, t1), (p2, t2) = ctl[1], ctl[2]
            return "%s · %s (`%s`, `%s`)" % (t1, t2, p1, p2)
        kind, param, caption = ctl[0], ctl[1], ctl[2]
        if kind in ("button", "push"):
            return "%s (`%s`)" % (ctl[3], param)
        return "%s (`%s`)" % (caption, param)
    out = ["The skin's pages, generated from the skin (`ui/make_skin.py --update-readme`). Each panel is one Q-Link",
           "column: row 1 is the top knob of that column. A panel marked IN dims while that switch is off.", ""]
    for tab in tabs:
        if tab.get("test"):
            continue
        key, short = tab.get("key", tab["name"]), tab.get("short", tab["name"])
        out.append("**%s**%s" % (key, "" if short == key else " · %s" % short))
        out.append("")
        out.append("| Panel | " + " | ".join("Row %d" % (r + 1) for r in range(GRID_ROWS)) + " |")
        out.append("|---|" + "---|" * GRID_ROWS)
        for i, panel in enumerate(tab.get("panels", [])):
            if panel == "deck":
                out.append("| (turntable) | " + " | ".join("–" for _ in range(GRID_ROWS)) + " |")
                continue
            if panel == "graph":     # the response graph's columns: one row for all of them
                if i == graph_cols(tab)[0]:
                    out.append("| RESPONSE | the output stage's frequency response |" + " |" * (GRID_ROWS - 1))
                continue
            if panel is None:   # a free column (art), so the next panel keeps its Q-Link column
                out.append("| (free) | " + " | ".join("–" for _ in range(GRID_ROWS)) + " |")
                continue
            rows = list(panel["controls"]) + [None] * (GRID_ROWS - len(panel["controls"]))
            name = panel["title"] + (" (IN: `%s`)" % panel["section"] if panel.get("section") else "")
            out.append("| %s | %s |" % (name, " | ".join(cell(c) for c in rows)))
        if tab.get("graph") and "graph" not in tab.get("panels", []):
            out.append("| RESPONSE | the output stage's frequency response |" + " |" * (GRID_ROWS - 1))
        out.append("")
    return "\n".join(out)


def update_readme(tabs):
    path = os.path.join(PROJECT, "README.md")
    with open(path, "r", encoding="utf-8") as f:
        text = f.read()
    if SCREEN_MAP_START not in text or SCREEN_MAP_END not in text:
        raise SystemExit("make_skin: README.md has no %s ... %s markers" % (SCREEN_MAP_START, SCREEN_MAP_END))
    head, rest = text.split(SCREEN_MAP_START, 1)
    _old, tail = rest.split(SCREEN_MAP_END, 1)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(head + SCREEN_MAP_START + "\n" + screen_map(tabs) + SCREEN_MAP_END + tail)
    print("make_skin: screen map written to", path)


# --------------------------------------------------------------------------------------------
def main(argv=None):
    ap = argparse.ArgumentParser(description=DESCRIPTION)
    ap.add_argument("--out", default=os.path.join(PROJECT, "skins"), help="output folder (default: the project's skins/)")
    ap.add_argument("--no-meter", action="store_true", help="leave out the experimental live gain display")
    ap.add_argument("--test", action="store_true", help="add the TEST tab (text-label variants, for hardware checks)")
    ap.add_argument("--preview", metavar="DIR", help="also write preview PNGs of every tab to DIR (needs Pillow)")
    ap.add_argument("--knob-style", help="override the knob artwork (classic, studio, metal, vintage) for this run")
    ap.add_argument("--preview-power", choices=("on", "off"), help="previews with every module switched on / off")
    ap.add_argument("--update-readme", action="store_true", help="rewrite the README's screen map (between its markers)")
    ap.add_argument("--desktop-chrome", metavar="DIR", help="only write the desktop editor's page-key bar to DIR "
                    "(plugins/desktop/chrome/<Name>); the skin is not regenerated")
    args = ap.parse_args(argv)
    global PREVIEW_POWER
    if args.knob_style:
        set_knob_style(args.knob_style)
    PREVIEW_POWER = args.preview_power

    try:
        import PIL  # noqa: F401
    except ImportError:
        raise SystemExit("make_skin: needs Pillow (text is drawn into the images). Run it with "
                         ".sdk-tools/punchline-skin-env/bin/python3; see the top of this file.")
    check_params()
    if args.desktop_chrome:
        render_desktop_chrome(TABS, args.desktop_chrome)
        return
    meter = not args.no_meter
    tabs = TABS + ([TEST_TAB] if args.test else [])
    tui, qlinks, scenes = build_files(tabs, meter)
    render_assets(args.out, tabs, meter, scenes)
    text = G.dump_json(tui)
    if REHUE is not None:        # colours bound before use_pixel_look (default arguments): turned here too
        import re
        text = re.sub(r'"(ff[0-9a-f]{6})"', lambda m: '"%s"' % rehue_hex(m.group(1)), text)
    with open(os.path.join(args.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(text + "\n")
    with open(os.path.join(args.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(G.dump_json(qlinks) + "\n")
    print("make_skin: wrote %s (%d tabs: %s)" % (args.out, len(tabs), ", ".join(t["name"] for t in tabs)))
    if args.preview:
        render_preview(tabs, scenes, args.out, args.preview)
    if PIXEL:        # only the images TUI.json uses ship (critique 9: unused ghost and knob strips had shipped)
        for name in sorted(os.listdir(args.out)):
            if name.endswith(".png") and '"%s"' % name not in text:
                os.remove(os.path.join(args.out, name))
    if args.update_readme:
        update_readme(TABS)


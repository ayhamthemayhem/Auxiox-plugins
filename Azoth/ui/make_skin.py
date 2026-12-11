#!/usr/bin/env python3
"""make_skin.py - Azoth's touch UI, built with the shared Auxiox skin kit.

Writes plugins/Azoth/skins/ (TUI.json, Q-Links.json and the PNGs they use).
tools/build.py copies skins/ verbatim into "Plugin Skins/".

    python3 tools/build.py plugins/Azoth --target native     # first: writes build/params.json
    PY=.sdk-tools/punchline-skin-env/bin/python3        # any Python 3 with Pillow
    $PY plugins/Azoth/ui/make_skin.py                    # all tabs
    $PY plugins/Azoth/ui/make_skin.py --preview DIR [--preview-power on|off]
then rebuild:  python3 tools/build.py plugins/Azoth

Azoth is a suite plugin: the 4 x 3 grid (skin_kit.use_grid(3)) and the verdigris
colour family (skin_kit.use_family("AZOTH")): SHAPER lime, HARMONICS verdigris, OUTS mint.
The pixel look (knob_style="pixel"): 8-bit knobs, the family's accent instead of the brand violet, and
Azoth's world (a verdigris marsh by night, the alembic tower, the alchemist) behind every page and in every free column.

Keys, in signal order:
    MAIN | SHAPER (SHAPER, DETECTOR) | HARMONICS (HARMONICS, EXCITER) | OUTS
MAIN shows the chain (a lit block = a module that is on; tap one to switch it), each module's main controls
and MIX · LEVEL. A panel repeated on a key's second page keeps its column (MIX · LEVEL on both SHAPER pages,
CLIPPER on both HARMONICS pages), so its Q-Links stay put. The header's pink tag shows the detector LISTEN
from any page; tap it to clear it.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(os.path.dirname(PROJECT), "AuxioxModules", "ui"))

import skin_kit as kit    # noqa: E402
import pages              # noqa: E402

BI = {"bipolar": True}
MONITOR = {"tone": "monitor"}

# (block name, its power switch) in signal order, shown on MAIN
CHAIN = [("SHAPER", "Shaper"), ("HARMONICS", "Harmonics"), ("OUTS", "Outs")]
# The header tag's texts, in the order of Azoth's Monitor code (kSourceName in src/Azoth.cpp)
MONITOR_SOURCES = ["SHAPER LISTEN"]

# The whole chain's mix and trims: column 4 of MAIN and of the SHAPER page (Q-Link column 4 there too).
MIX_LEVEL = {"title": "MIX · LEVEL", "power": None, "controls": [   # always live: the title stays lit, also on a module's
    # page while that module is off (critique 14: on SHAPER and DETECTOR it had dimmed with SHAPER)
    ("knobL", "Mix", "MIX"),
    ("knobS", "Input", "INPUT", BI),
    ("knobS", "Output", "OUTPUT", BI)]}

MAIN = {
    "name": "MAIN", "title": "MAIN", "strip": "chain",
    "panels": [
        {"title": "SHAPER", "power": "Shaper", "controls": [
            ("knobL", "Attack", "ATTACK AMOUNT", BI),         # as on SHAPER: the ATTACK panel's AMOUNT
            ("knobS", "Sustain", "SUSTAIN AMOUNT", BI),
            ("knobS", "Sus Duration", "SUSTAIN DURATION")]},
        {"title": "HARMONICS", "power": "Harmonics", "controls": [
            ("knobL", "Bass Amount", "BASS"),
            ("knobS", "Exciter", "EXCITER"),
            ("knobS", "Clip Drive", "CLIP DRIVE")]},
        {"title": "OUTS", "power": "Outs", "controls": [
            ("knobL", "Outs Air", "AIR", {"visible": ("Outs Model", 0), "otherwise": "MPC2000 ONLY"}),
            ("seg", "Outs Model", "MODEL")]},
        MIX_LEVEL,
    ],
}

SHAPE = {"title": "SHAPE", "controls": [                       # how the gain follows the hit: peers, small only; column 3 of
    ("seg", "Att Shape", "ATTACK SHAPE"),                         # both SHAPER pages (critique 14: DETECTOR's had been a stage)
    ("seg", "Sus Shape", "SUSTAIN SHAPE"),
    ("knobS", "Ratio Exp", "RATIO EXPONENT")]}

SHAPER = {
    "name": "SHAPER", "key": "SHAPER", "short": "SHAPER", "title": "TRANSIENT SHAPER", "power": "Shaper",
    "strip": "shaper",
    "panels": [
        {"title": "ATTACK", "controls": [
            ("knobL", "Attack", "AMOUNT", BI),
            ("knobS", "Att Sens", "SENSITIVITY"),
            ("knobS", "Att Duration", "DURATION")]},
        {"title": "SUSTAIN", "controls": [
            ("knobL", "Sustain", "AMOUNT", BI),
            ("knobS", "Sus Sens", "SENSITIVITY"),
            ("knobS", "Sus Duration", "DURATION")]},
        SHAPE,
        MIX_LEVEL,
    ],
}

DETECTOR = {
    "name": "DETECTOR", "key": "SHAPER", "short": "DETECTOR", "title": "SHAPER  ·  DETECTOR", "power": "Shaper",
    "strip": "shaper",
    "panels": [
        {"title": "DETECTOR", "controls": [                    # secondary settings: small knobs only
            ("knobS", "Det HPF", "HIGH-PASS"),
            ("knobS", "Det LPF", "LOW-PASS"),
            ("button", "Det Listen", None, "LISTEN", MONITOR)]},
        {"title": "TRIM · CEILING", "controls": [              # the shaper's level into its ceiling, then the ceiling
            ("knobS", "Shaper Trim", "TRIM", BI),
            ("seg", "Ceil Mode", "CEILING MODE"),               # the mode first, then what it governs
            ("knobS", "Ceiling", "CEILING", {"section": "Ceil Mode", "position": True})]},   # grey at MODE OFF; a dot at the
            # ceiling, which clamps at every setting (critique 13: the fill had been empty at -24 dB, its hardest)
        SHAPE,                                                 # SHAPER's column 3 (critique 14: not a stage)
        MIX_LEVEL,
    ],
}

CLIPPER = {"title": "CLIPPER", "controls": [                 # column 4 of both HARMONICS pages
    ("knobL", "Clip Drive", "DRIVE"),
    ("seg", "Clip Mode", "MODE"),
    ("knobS", "Harm Output", "HARM OUTPUT")]}

MID_HIGH = {"title": "MID · HIGH", "controls": [              # column 3 of both HARMONICS pages (critique 14)
    ("knobL", "Mid Comp", "MID COMP", {"section": "Mid In"}),
    ("knobS", "High Shelf", "HIGH SHELF", {"section": "High In"}),
    ("buttons2", ("Mid In", "MID IN"), ("High In", "HIGH IN"), None, {"qlink": False})]}   # both touch only (critique 15)

HARMONICS = {
    "name": "HARMONICS", "key": "HARMONICS", "short": "HARMONICS", "title": "HARMONIC ENHANCER", "power": "Harmonics",
    "strip": "activity",                                       # BASS, EXCITER, MID COMP, CLIPPER over their panels
    "panels": [
        {"title": "BASS", "section": "Bass In", "controls": [
            ("knobL", "Bass Amount", "AMOUNT"),
            ("knobSMenu", "Bass Freq", "FREQUENCY"),
            ("button", "Bass In", None, "BASS IN")]},           # each section's IN on row 3
        {"title": "EXCITER", "section": "Exciter In", "controls": [
            ("knobL", "Exciter", "AMOUNT"),
            ("knobS", "Presence", "PRESENCE"),
            ("button", "Exciter In", None, "EXCITER IN")]},
        MID_HIGH,
        CLIPPER,
    ],
}

EXCITER = {
    "name": "EXCITER", "key": "HARMONICS", "short": "EXCITER", "title": "HARMONICS  ·  EXCITER", "power": "Harmonics",
    "strip": "activity",
    "panels": [
        {"title": "HARMONICS", "controls": [                  # HARMONICS' own input (critique 8: "INPUT" read as the plugin's)
            ("knobL", "Harm Input", "HARM INPUT", BI)]},    # critique 10: plain INPUT read as the plugin's
        {"title": "EXCITER", "section": "Exciter In", "controls": [   # column 2, as on HARMONICS; AMOUNT on the same row
            ("knobL", "Exciter", "AMOUNT"),
            ("knobS", "Exc Attack", "ATTACK"),
            ("knobS", "Exc Width", "WIDTH")]},
        MID_HIGH,                                              # HARMONICS' column 3 (critique 14: not a stage)
        CLIPPER,
    ],
}

# OUTS (critique 14): AIR · MODEL, the response graph over columns 2 and 3, and MIX · LEVEL in column 4, so the
# bottom-right Q-Link is OUTPUT here too (the graph had run to the screen's edge, and 10 of 12 Q-Links did nothing)
OUTS = dict(pages.outs(), panels=[pages.outs()["panels"][0], "graph", "graph", MIX_LEVEL])
GRAPH = (388, 118, 524, 432)        # its plot: from column 2's dB scale to column 3's edge

TABS = [MAIN, SHAPER, DETECTOR, HARMONICS, EXCITER, OUTS]


if __name__ == "__main__":
    # Parameter names and indices come from build/params.json (run a native build first).
    kit.use_grid(3)
    kit.use_family("AZOTH")
    kit.GRAPH = GRAPH
    params, choices = kit.load_params(PROJECT, powers={p: n for n, p in CHAIN})   # "SHAPER ON" / "SHAPER OFF"
    kit.configure(project=PROJECT, wordmark="AZOTH", params=params, choices=choices, tabs=TABS, chain=CHAIN,
                  knob_style="pixel", monitor_sources=MONITOR_SOURCES,
                  demo={"Monitor": (0.0, "-")},
                  description="Generate Azoth's MPC skin (Auxiox style).")
    kit.main()

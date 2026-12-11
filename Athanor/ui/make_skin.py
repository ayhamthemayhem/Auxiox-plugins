#!/usr/bin/env python3
"""make_skin.py - Athanor's touch UI, built with the shared Auxiox skin kit.

Writes plugins/Athanor/skins/ (TUI.json, Q-Links.json and the PNGs they use).
tools/build.py copies skins/ verbatim into "Plugin Skins/".

    python3 tools/build.py plugins/Athanor --target native   # first: writes build/params.json
    PY=.sdk-tools/punchline-skin-env/bin/python3        # any Python 3 with Pillow
    $PY plugins/Athanor/ui/make_skin.py                  # all tabs
    $PY plugins/Athanor/ui/make_skin.py --preview DIR [--preview-power on|off]
then rebuild:  python3 tools/build.py plugins/Athanor

Athanor is a suite plugin: the 4 x 3 grid (skin_kit.use_grid(3)) and the dusk
furnace colour family (skin_kit.use_family("ATHANOR")), the suite's violet plugin: SLAP orchid, DELAY lavender,
PLATE indigo. The pixel look (knob_style="pixel"): 8-bit knobs, and Athanor's world (violet mountains at dusk,
the furnace tower, the star-gazer) behind every page and in every free column.

Keys, in signal order:
    MAIN (MAIN, ROUTES) | SLAP | DELAY | PLATE
MAIN shows the three lines (a lit block = a line that is on; tap one to switch it), each line's main
controls and the output; press MAIN again for ROUTES (what each line feeds, and its trims). The header's
pink tag shows a solo or mute from any page; tap it to clear them.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(os.path.dirname(PROJECT), "AuxioxModules", "ui"))

import skin_kit as kit    # noqa: E402

BI = {"bipolar": True}
MONITOR = {"tone": "monitor"}

# (block name, its power switch) in signal order, shown on MAIN
# A line that is on but feeds nothing (DIRECT and PLATE both off) shows its block armed: on, but silent (critique 8)
CHAIN = [("SLAP", "Slap On", {"routes": ["Slap>Out", "Slap>Plate"]}), ("DELAY", "Delay On", {"routes": ["Delay>Out", "Delay>Plate"]}),
         ("PLATE", "Plate On")]
# The plate takes the dry signal while no line feeds it: "DRY IN" by the PLATE meter (critique 8)
DRY = {"cell": 3, "power": "Plate On", "feeds": [("Slap On", "Slap>Plate"), ("Delay On", "Delay>Plate")]}
# The header tag's texts, in the order of Athanor's Monitor code (kSourceName in src/Athanor.cpp)
MONITOR_SOURCES = ["SLAP SOLO", "SLAP MUTE", "DELAY SOLO", "DELAY MUTE", "PLATE SOLO", "PLATE MUTE"]

LEVELS = [("SLAP", "Slap Meter", 61, "level"), ("DELAY", "Delay Meter", 61, "level"), ("PLATE", "Plate Meter", 61, "level")]
LEVEL_POWERS = ["Slap On", "Delay On", "Plate On"]   # each level cell dims with its own line, not the page (critique 11)

PLATE_MAIN = {"title": "PLATE", "power": "Plate On", "controls": [   # column 3 of MAIN and ROUTES (critique 14)
    ("knobL", "Plate RT", "DECAY"),
    ("knobS", "Pre-Delay", "PRE-DELAY"),
    ("knobS", "Plate Level", "PLATE LEVEL")]}


def line_level(line, power):
    """Column 4 of a line's page (critique 14): the line's level, its MUTE and SOLO (touch only), and the plugin's
    OUTPUT on the bottom-right Q-Link, as on MAIN and ROUTES. The panel has no power of its own: the line's rows dim
    with the line, OUTPUT stays live."""
    return {"title": "LEVEL", "power": None, "controls": [
        ("knobL", "%s Level" % line.capitalize(), "%s LEVEL" % line, {"power": power}),
        ("buttons2", ("%s Mute" % line.capitalize(), "MUTE"), ("%s Solo" % line.capitalize(), "SOLO"), None,
         dict(MONITOR, power=power)),                                           # the title names the line
        ("knobS", "Echo Output", "OUTPUT", BI)]}


MAIN = {
    "name": "MAIN", "title": "MAIN", "strip": "chain",
    "panels": [
        # SLAP and DELAY give each row the same job (critique 12: SLAP's knob 1 had been its TIME, DELAY's its FEEDBACK):
        # FEEDBACK (the line's character, always live), then the line's time, then its level
        {"title": "SLAP", "power": "Slap On", "controls": [
            ("knobL", "Slap Fbk", "FEEDBACK"),
            ("knobS", "Slap Time", "TIME", {"visible": ("Slap Sync", 0), "otherwise": "SYNC ON"}),
            ("knobS", "Slap Level", "SLAP LEVEL")]},
        {"title": "DELAY", "power": "Delay On", "controls": [
            ("knobL", "Delay Fbk", "FEEDBACK"),
            ("knobSMenu", "Delay Div", "NOTE VALUE", {"visible": ("Delay Sync", 1), "otherwise": "SYNC OFF"}),
            ("knobS", "Delay Level", "DELAY LEVEL")]},
        PLATE_MAIN,
        {"title": "MIX · LEVEL", "controls": [          # always live: the title stays lit
            ("knobL", "Echo Mix", "MIX"),
            ("knobS", "Echo Input", "INPUT", BI),
            ("knobS", "Echo Output", "OUTPUT", BI)]},
    ],
}

ROUTES = {
    "name": "ROUTES", "key": "MAIN", "short": "ROUTES", "title": "ROUTES", "strip": "echo",
    "echo": {"line": None, "cells": LEVELS, "powers": LEVEL_POWERS, "clip": "OUT CLIP", "dry": DRY},
    "panels": [
        {"title": "SLAP FEEDS", "power": "Slap On", "controls": [
            ("buttons2", ("Slap>Out", "DIRECT"), ("Slap>Plate", "PLATE"), None, {"qlink": False}),   # the title says SLAP
            # FEEDS; both touch only, like every pair (critique 15: DIRECT had been on a knob and PLATE not)
            ("knobS", "Send Out", "DIRECT TRIM", {"section": "Slap>Out"}),
            ("knobS", "Send Plate", "PLATE TRIM", {"section": "Slap>Plate"})]},
        {"title": "DELAY FEEDS", "power": "Delay On", "controls": [
            ("buttons2", ("Delay>Out", "DIRECT"), ("Delay>Plate", "PLATE"), None, {"qlink": False}),
            ("knobS", "DOut Trim", "DIRECT TRIM", {"section": "Delay>Out"}),
            ("knobS", "DPlate Trim", "PLATE TRIM", {"section": "Delay>Plate"})]},
        PLATE_MAIN,      # critique 14: MAIN's column 3 (the plate the lines feed), not a stage; each line's MUTE and
                         # SOLO live on its own page
        {"title": "MIX · LEVEL", "controls": [
            ("knobL", "Echo Mix", "MIX"),
            ("knobS", "Echo Input", "INPUT", BI),
            ("knobS", "Echo Output", "OUTPUT", BI)]},
    ],
}

SLAP = {
    "name": "SLAP", "title": "SLAP", "power": "Slap On", "strip": "echo",
    "echo": {"line": ("SLAP", "Echo Time", "Slap Fbk"), "cells": LEVELS, "powers": LEVEL_POWERS, "dry": DRY},
    "panels": [
        {"title": "TIME", "controls": [                          # the mode first, then the two it chooses between (critique 8)
            ("button", "Slap Sync", None, "TEMPO SYNC"),
            ("knobS", "Slap Time", "TIME", {"visible": ("Slap Sync", 0), "otherwise": "SYNC ON"}),
            ("knobSMenu", "Slap Div", "NOTE VALUE", {"visible": ("Slap Sync", 1), "otherwise": "SYNC OFF"})]},
        {"title": "REPEATS", "controls": [
            ("knobL", "Slap Fbk", "FEEDBACK"),
            ("knobS", "Slap Mod", "WOW"),
            ("knobS", "Slap Damp", "DAMPING")]},
        {"title": "TAPE · FILTER", "controls": [
            ("seg", "Tape Speed", "SLAP SPEED", {"labels": ["7.5 IPS", "15 IPS", "30 IPS"]}),
            ("knobS", "Slap HP", "HIGH-PASS")]},
        line_level("SLAP", "Slap On"),
    ],
}

DELAY = {
    "name": "DELAY", "title": "DELAY", "power": "Delay On", "strip": "echo",
    "echo": {"line": ("DELAY", "Delay Now", "Delay Fbk"), "cells": LEVELS, "powers": LEVEL_POWERS, "dry": DRY},
    "panels": [
        {"title": "TIME", "controls": [                          # the mode first: synced at Init, NOTE VALUE is live (critique 8)
            ("button", "Delay Sync", None, "TEMPO SYNC"),
            ("knobS", "Delay Time", "TIME", {"visible": ("Delay Sync", 0), "otherwise": "SYNC ON"}),
            ("knobSMenu", "Delay Div", "NOTE VALUE", {"visible": ("Delay Sync", 1), "otherwise": "SYNC OFF"})]},
        {"title": "REPEATS", "controls": [
            ("knobL", "Delay Fbk", "FEEDBACK"),
            ("knobS", "Delay Mod", "WOW"),
            ("knobS", "Delay Damp", "DAMPING")]},
        {"title": "TAPE · STEREO", "controls": [
            ("seg", "Delay Tape", "DELAY SPEED", {"labels": ["7.5 IPS", "15 IPS", "30 IPS"]}),
            ("knobS", "Delay HP", "HIGH-PASS"),
            ("button", "Delay Ping", None, "PING-PONG")]},
        line_level("DELAY", "Delay On"),
    ],
}

PLATE = {
    "name": "PLATE", "title": "PLATE", "power": "Plate On", "strip": "echo",
    "echo": {"line": None, "cells": LEVELS, "powers": LEVEL_POWERS, "clip": "OUT CLIP", "dry": DRY},
    "panels": [
        {"title": "TIME", "controls": [
            ("knobL", "Plate RT", "DECAY"),
            ("knobS", "Pre-Delay", "PRE-DELAY")]},
        {"title": "DECAY SHAPE", "controls": [
            ("seg", "RT Low", "LOW DECAY", {"labels": ["×0.25", "×1", "×4"]}),
            ("seg", "RT High", "HIGH DECAY", {"labels": ["×0.25", "×1", "×4"]})]},
        {"title": "TONE", "controls": [                       # critique 14: a tone control leads (the large knob had
            ("knobL", "Plate Damp", "DAMPING"),                # been CHORUS)
            ("knobS", "Plate HP", "HIGH-PASS"),
            ("knobS", "Plate Mod", "CHORUS")]},
        line_level("PLATE", "Plate On"),
    ],
}

TABS = [MAIN, ROUTES, SLAP, DELAY, PLATE]


if __name__ == "__main__":
    # Parameter names and indices come from build/params.json (run a native build first).
    kit.use_grid(3)
    kit.use_family("ATHANOR")
    params, choices = kit.load_params(PROJECT, powers={c[1]: c[0] for c in CHAIN})   # "SLAP ON" / "SLAP OFF"
    kit.configure(project=PROJECT, wordmark="ATHANOR", params=params, choices=choices, tabs=TABS, chain=CHAIN,
                  knob_style="pixel", monitor_sources=MONITOR_SOURCES,
                  demo={"Monitor": (0.0, "-"), "Delay On": (1.0, "DELAY ON")},
                  description="Generate Athanor's MPC skin (Auxiox style).")
    kit.main()

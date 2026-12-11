#!/usr/bin/env python3
"""make_skin.py - Adept's touch UI, built with the shared Auxiox skin kit.

Writes plugins/Adept/skins/ (TUI.json, Q-Links.json and the PNGs they use).
tools/build.py copies skins/ verbatim into "Plugin Skins/".

    python3 tools/build.py plugins/Adept --target native     # first: writes build/params.json
    PY=.sdk-tools/punchline-skin-env/bin/python3        # any Python 3 with Pillow
    $PY plugins/Adept/ui/make_skin.py                    # all tabs
    $PY plugins/Adept/ui/make_skin.py --preview DIR [--preview-power on|off]
then rebuild:  python3 tools/build.py plugins/Adept

Adept is a suite plugin: the 4 x 3 grid (skin_kit.use_grid(3)) and the gold-on-charcoal
colour family (skin_kit.use_family("ADEPT")): FILTER cream, EQ gold, COMP brass, ENHANCE pale gold, LIMIT bronze.
The pixel look (knob_style="pixel"): 8-bit knobs, the family's accent instead of the brand violet, and
Adept's world (gold dunes at sunset, a temple, the sage) behind every page and in every free column.

Keys, in signal order:
    MAIN | EQ (LOW, HIGH) | COMP | ENHANCE (ENHANCE, AIR) | LIMIT
MAIN shows the chain (a lit block = a module that is on; tap one to switch it), the FILTER with INPUT, the EQ's
tone (low shelf, mid, high shelf), COMP's main controls and LIMIT's drive and ceiling with the OUTPUT. FILTER has
no page of its own: its two controls are on MAIN. LIMIT is the finishing page (critique 8): LIMITER, COMP's AUTO
FADE, and MAIN's COMP and LIMIT · OUTPUT on the same Q-Links as on MAIN (critique 14). COMP ends on COMP OUTPUT:
the bottom-right Q-Link is the output (critique 14). EQ HIGH repeats MID in column 4 (critique 15). Adept is the suite's mastering chain, so INPUT
comes first (FILTER · INPUT) and LIMIT · OUTPUT last; the other three end MAIN with MIX · LEVEL (MIX, INPUT,
OUTPUT). The EQ and ENHANCE pages run their bands in frequency order. The header's pink tag shows COMP's AUTO
FADE OUT or an ENHANCE solo from any page; tap it to clear them.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(os.path.dirname(PROJECT), "AuxioxModules", "ui"))

import skin_kit as kit    # noqa: E402
import pixel_art          # noqa: E402

BI = {"bipolar": True}
MONITOR = {"tone": "monitor"}
SOLO_BYPASS = {"tones": ["monitor", "neutral"]}     # a band's [SOLO | BYPASS] pair: touch only (SOLO is a monitor), neither is on a Q-Link
SLOPES = {"labels": ["12 dB", "24 dB", "48 dB"]}

# (block name, its power switch) in signal order, shown on MAIN
CHAIN = [("FILTER", "Filter On"), ("EQ", "EQ On"), ("COMP", "Comp"), ("ENHANCE", "Enh On"), ("LIMIT", "Limit On")]
# The header tag's texts, in the order of Adept's Monitor code (kSourceName in src/Adept.cpp)
MONITOR_SOURCES = ["COMP FADE OUT", "ENHANCE SOLO"]
LEVELS = {"kind": "levels", "in": "In Level", "out": "Out Level"}

LIMIT_OUTPUT = {"title": "LIMIT · OUTPUT", "power": None, "controls": [       # column 4 of MAIN and LIMIT
    ("knobL", "Lim Drive", "DRIVE", {"power": "Limit On"}),
    ("knobS", "Lim Ceiling", "CEILING", {"power": "Limit On", "position": True}),  # a dot at the ceiling: it clamps at every setting (critique 12)
    ("knobS", "Output", "OUTPUT")]}                      # after the ceiling: it only turns down
COMP_MAIN = {"title": "COMP", "power": "Comp", "controls": [   # column 3 of MAIN and LIMIT (critique 14)
    ("knobL", "Comp Thresh", "THRESHOLD", {"position": True}),   # compresses at every setting (critique 13)
    ("knobS", "Comp Makeup", "MAKEUP"),
    ("knobS", "Comp Mix", "MIX")]}
MAIN = {
    "name": "MAIN", "title": "MAIN", "strip": "chain",
    "panels": [
        {"title": "FILTER · INPUT", "controls": [
            ("knobL", "Filter", "CUTOFF", {"power": "Filter On", "reverse": True}),   # empty at Open: flat (critique 13)
            ("seg", "Resonance", "RESONANCE", {"labels": ["NONE", "MED", "HIGH", "MAX"], "power": "Filter On",
                                                "section": "Filter"}),   # no effect at Open (filter.h: Q is 1 there)
            ("knobS", "Input", "INPUT", BI)]},
        {"title": "EQ", "power": "EQ On", "controls": [         # the EQ's tone: peers, small knobs
            ("knobS", "Low Shelf", "LOW SHELF", BI),
            ("knobS", "Mid", "MID", BI),
            ("knobS", "High Shelf", "HIGH SHELF", BI)]},
        COMP_MAIN,
        LIMIT_OUTPUT,                                            # the end of the chain: the same as LIMIT's column 4
    ],
}

# ---- EQ: low to high, across two pages -----------------------------------------------------------------
MID_BAND = {"title": "MID", "controls": [                     # column 4 of both EQ pages (critique 15: EQ HIGH's had been
    ("knobL", "Mid", "GAIN", BI),                             # LIMIT · OUTPUT, so the same knob drove the master limiter)
    ("knobS", "Mid Freq", "FREQUENCY"),
    ("knobS", "Mid Q", "Q")]}
EQ = [
    {"name": "EQ", "key": "EQ", "short": "LOW", "title": "EQ  ·  LOW", "power": "EQ On", "strip": LEVELS, "panels": [
        {"title": "LOW CUT", "controls": [
            ("knobL", "Low Cut", "FREQUENCY"),
            ("seg", "LC Slope", "SLOPE", dict(SLOPES, section="Low Cut"))]},   # grey while LOW CUT is Off
        {"title": "LOW SHELF", "controls": [
            ("knobL", "Low Shelf", "GAIN", BI),
            ("knobS", "LS Freq", "FREQUENCY")]},
        {"title": "LOW MID", "controls": [
            ("knobL", "Low Mid", "GAIN", BI),
            ("knobS", "LM Freq", "FREQUENCY"),
            ("knobS", "LM Q", "Q")]},
        MID_BAND]},
    {"name": "EQ HIGH", "key": "EQ", "short": "HIGH", "title": "EQ  ·  HIGH", "power": "EQ On", "strip": LEVELS, "panels": [
        {"title": "HIGH MID", "controls": [
            ("knobL", "High Mid", "GAIN", BI),
            ("knobS", "HM Freq", "FREQUENCY"),
            ("knobS", "HM Q", "Q")]},
        {"title": "HIGH SHELF", "controls": [
            ("knobL", "High Shelf", "GAIN", BI),
            ("knobS", "HS Freq", "FREQUENCY")]},
        {"title": "HIGH CUT", "controls": [                    # Off is its top step: the ring fills down as it cuts (critique 8)
            ("knobL", "High Cut", "FREQUENCY", {"reverse": True}),
            ("seg", "HC Slope", "SLOPE", dict(SLOPES, section="High Cut"))]},   # grey while HIGH CUT is Off
        MID_BAND]},           # critique 15: EQ LOW's column 4, so that knob does one job across the EQ key
]

# ---- COMP ----------------------------------------------------------------------------------------------
# COMPRESSOR IN, a second gate inside COMP, is off the screen and always In (critique 8; Adept 1.0.3 ignores it)
FADE = ("seg", "Fade", "AUTO FADE", {"labels": ["OFF", "OUT", "IN"], "active": [1], "monitor": True})   # OUT holds it silent
MAKEUP = {"title": "MAKEUP · MIX", "controls": [               # column 4, COMP's level (critique 14): its output trim on
    ("knobL", "Comp Makeup", "MAKEUP"),                       # the bottom-right Q-Link, as every page's output; AUTO FADE
    ("knobS", "Comp Mix", "MIX"),                             # lives on LIMIT, the finishing page, alone (critique 14:
    ("knobS", "Comp Trim", "COMP OUTPUT", BI)]}               # in two places it read as two fades)
AUTO_FADE = {"title": "COMP · AUTO FADE", "power": "Comp", "controls": [   # the fade is COMP's: it dims with COMP
    FADE,
    ("knobS", "Fade Time", "FADE TIME", {"visible": ("Fade", [1, 2]), "otherwise": "FADE OFF"})]}

COMP = [
    {"name": "COMP", "key": "COMP", "short": "COMP", "title": "BUS COMPRESSOR", "power": "Comp", "strip": "comp", "panels": [
        {"title": "COMPRESSOR", "controls": [
            ("knobL", "Comp Thresh", "THRESHOLD", {"position": True}),   # compresses at every setting (critique 13)
            ("knobSMenu", "Comp Attack", "ATTACK"),
            ("knobSMenu", "Comp Release", "RELEASE")]},
        {"title": "RATIO · SIDECHAIN", "controls": [
            ("seg", "Comp Ratio", "RATIO"),
            ("knobS", "SC HPF", "HIGH-PASS")]},
        {"title": "SATURATION", "controls": [
            ("knobL", "Comp Sat", "2ND HARMONIC"),            # raises the 2nd harmonic (and the ripple), in dB
            ("button", "Comp Noise", None, "NOISE + HUM"),
            ("seg", "Hum Freq", "HUM", {"labels": ["50 Hz", "60 Hz"], "visible": ("Comp Noise", 1),
                                        "otherwise": "NOISE + HUM OFF", "qlink": False})]},   # touch only (critique 12:
            # the bottom-right Q-Link had changed it while it was hidden; a mains frequency is set once, not played)
        MAKEUP]},
]     # AUTO FADE moved to LIMIT, the finishing page (critique 8)

# ---- ENHANCE: one band per column ----------------------------------------------------------------------
def band(letter, name):
    return {"title": "%s · %s" % (letter, name), "controls": [
        ("knobL", "Enh %s Gain" % letter, "GAIN", {"section": "Enh %s Bypass" % letter}),   # BYPASS silences both
        ("knobS", "Enh %s Width" % letter, "WIDTH", dict(BI, section="Enh %s Bypass" % letter)),   # x1.00 at the centre
        ("buttons2", ("Enh %s Solo" % letter, "SOLO"), ("Enh %s Bypass" % letter, "BYPASS"), None, SOLO_BYPASS)]}


ENH_STRIP = {"kind": "levels", "in": "Enh In Lvl", "out": "Enh Out Lvl"}
ENHANCE = [
    {"name": "ENHANCE", "key": "ENHANCE", "short": "ENHANCE", "title": "ENHANCER", "power": "Enh On", "strip": ENH_STRIP,
     "panels": [band("A", "LOW"), band("B", "LOW MID"), band("C", "MID"), band("D", "PRESENCE")]},
    {"name": "AIR", "key": "ENHANCE", "short": "AIR", "title": "ENHANCER  ·  AIR", "power": "Enh On", "strip": ENH_STRIP,
     "panels": [
        band("E", "AIR"),
        {"title": "XOVER · ATTACK", "controls": [   # XOVER: CROSSOVER is a cell too long for the 8-bit title face (1.2.1, the user's OK)
            None,                                   # critique 14: the kite (E GAIN's window) beside its knob, on its row
            ("knobS", "Enh Xover 4", "PRESENCE | AIR"),   # AIR's own lower edge, next to the AIR band
            ("knobS", "Enh Attack", "ATTACK")]},
        {"title": "CROSSOVER", "controls": [
            ("knobS", "Enh Xover 1", "LOW | LOW MID"),
            ("knobS", "Enh Xover 2", "LOW MID | MID"),
            ("knobS", "Enh Xover 3", "MID | PRESENCE")]},
        {"title": "LEVEL", "controls": [
            ("knobS", "Enh Dry", "DRY"),
            ("knobS", "Enh Input", "ENH INPUT", BI),
            ("knobS", "Enh Output", "ENH OUTPUT", BI)]}]},
]

# ---- LIMIT ---------------------------------------------------------------------------------------------
# LIMIT, the finishing page (critique 8): the mode and its release, COMP's AUTO FADE, Adept's world, and in column 4
# the same LIMIT · OUTPUT as MAIN's (DRIVE, CEILING, OUTPUT on the same Q-Links); the strip shows the level leaving.
LIMIT = {
    "name": "LIMIT", "key": "LIMIT", "short": "LIMIT", "title": "LIMITER", "power": "Limit On",
    "strip": {"kind": "comp", "gr": "Limit GR", "bar": "LIMITING", "out": "Out Level",
              "bar_by": ("Lim Mode", ["CLIPPING", "LIMITING"])},     # the bar says what MODE does (critique 11)
    "panels": [
        {"title": "LIMITER", "controls": [
            ("seg", "Lim Mode", "MODE", {"labels": ["CLIP", "LIMIT"]}),     # the mode before the RELEASE it governs
            ("knobS", "Lim Release", "RELEASE", {"visible": ("Lim Mode", 1), "otherwise": "LIMIT ONLY"})]},
        AUTO_FADE,
        COMP_MAIN,                                          # critique 14: MAIN's column 3, not a stage (the Q-Link floor)
        LIMIT_OUTPUT,
    ],
}

TABS = [MAIN] + EQ + COMP + ENHANCE + [LIMIT]


if __name__ == "__main__":
    # Parameter names and indices come from build/params.json (run a native build first).
    kit.use_grid(3)
    kit.use_family("ADEPT")
    kit.GOV_TOP.add("High Cut")      # HIGH CUT is Off at its top step: SLOPE greys there
    kit.GOV_TOP.add("Filter")        # CUTOFF is Open (flat) at its top step: RESONANCE greys there (critique 13)
    kit.GOV_INV.update("Enh %s Bypass" % b for b in "ABCDE")   # a band's BYPASS greys its GAIN and WIDTH (critique 13)
    params, choices = kit.load_params(PROJECT, powers={p: n for n, p in CHAIN})   # "LIMIT ON" / "LIMIT OFF"
    kit.configure(project=PROJECT, wordmark="ADEPT", params=params, choices=choices, tabs=TABS, chain=CHAIN,
                  knob_style="pixel", monitor_sources=MONITOR_SOURCES,
                  demo={"Monitor": (0.0, "-")},
                  description="Generate Adept's MPC skin (Auxiox style).")
    kit.main()

#!/usr/bin/env python3
"""make_skin.py - Calcinator's touch UI, built with the shared Auxiox skin kit.

Writes plugins/Calcinator/skins/ (TUI.json, Q-Links.json and the PNGs they use).
tools/build.py copies skins/ verbatim into "Plugin Skins/".

    python3 tools/build.py plugins/Calcinator --target native   # first: writes build/params.json
    PY=.sdk-tools/punchline-skin-env/bin/python3          # any Python 3 with Pillow
    $PY plugins/Calcinator/ui/make_skin.py                 # all tabs
    $PY plugins/Calcinator/ui/make_skin.py --preview DIR [--preview-power on|off]
then rebuild:  python3 tools/build.py plugins/Calcinator

Calcinator is a suite plugin: the 4 x 3 grid (skin_kit.use_grid(3)) and the ember-to-ash
colour family (skin_kit.use_family("CALCINATOR")): DISTORT ember, CONSOLE flame, TAPE rust, VINYL ash.
The pixel look (knob_style="pixel"): 8-bit knobs, the family's accent instead of the brand violet, and
Calcinator's world (an ember wasteland, the bottle kiln, the fire salamander) behind every page and in every free column.

Keys, in signal order:
    MAIN | DISTORT (DIST, DYN, DIST EQ, OSC, RANGE) | CONSOLE (CONSOLE, CONS EQ, SPLITS) | TAPE |
    VINYL (VINYL, PLAYBACK, PLATTER)
DISTORT's level-following oscillator (OSC, RANGE) is part of DISTORT's key (critique 8: five keys).
MAIN shows the chain (a lit block = a module that is on; tap one to switch it; "AMT 0" under a block whose
Amount is 0), AMOUNT and WIDTH, each module's Amount, and MIX · LEVEL (MIX, INPUT, OUTPUT) last, as in every
suite plugin. A module's level panel (DISTORT LEVEL, CONSOLE LEVEL, VINYL's LEVEL) sits in column 4 of every page
of its key that has one, so its Q-Links stay put; CONS EQ's four EQ panels run in signal order instead. DIST EQ's
EQ IN is a touch switch in the strip; the header's switch is DISTORT's on all five DISTORT pages. The header's pink tag
shows DISTORT's LISTEN, VINYL's LISTEN or STOP from any page; tap it to clear them.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(os.path.dirname(PROJECT), "AuxioxModules", "ui"))

import skin_kit as kit    # noqa: E402

BI = {"bipolar": True}
DYN = {"section": "Dyn Amount"}      # rows DYNAMICS' AMOUNT governs: grey while it is Off (critique 10: the DSP bypasses them)
OSC = {"section": "Osc Blend"}       # rows the oscillator's BLEND governs: grey while it is Off (critique 10)
MONITOR = {"tone": "monitor"}

# (block name, power switch, module Amount) in signal order; "AMT 0" shows under a block at 0 %
CHAIN = [("DISTORT", "Dist On", "Dist Amt"), ("CONSOLE", "Console On", "Console Amt"), ("TAPE", "Tape On", "Tape Amt"),
         ("VINYL", "Vinyl On", "Vinyl Amt")]
# The header tag's texts, in the order of Calcinator's Monitor code (kSourceName in src/Calcinator.cpp)
MONITOR_SOURCES = ["DISTORT LISTEN", "VINYL LISTEN", "VINYL STOP"]


def amount(param, name, power):
    return ("knobS", param, name, {"power": power})


# MAIN reads left to right like the chain (critique 8): the plugin's own AMOUNT first (Knob FX knob 1, top-left like
# Azoth's ATTACK AMOUNT), the modules with one signature control each, and the suite's master column last: MIX · LEVEL
# as MIX, INPUT, OUTPUT, the same Q-Links as Azoth's and Athanor's (critique 9: INPUT had sat top-left here).
MAIN = {
    "name": "MAIN", "title": "MAIN", "strip": "chain",
    "panels": [
        {"title": "AMOUNT · WIDTH", "controls": [             # always live: the title stays lit
            ("knobL", "Amount", "AMOUNT"),                    # scales every module's Amount
            ("knobS", "Width", "WIDTH", BI)]},              # 100 % (as is) at the centre (critique 11)
        {"title": "DISTORT · CONSOLE", "controls": [          # the modules' Amounts: peers, small knobs
            amount("Dist Amt", "DISTORT", "Dist On"),
            amount("Console Amt", "CONSOLE", "Console On"),
            ("knobS", "Dist Drive", "DISTORT DRIVE", {"power": "Dist On"})]},   # a fill from -24 dB (critique 13)
        {"title": "TAPE · VINYL", "controls": [
            amount("Tape Amt", "TAPE", "Tape On"),
            amount("Vinyl Amt", "VINYL", "Vinyl On"),
            ("knobS", "Crackle", "CRACKLE", {"power": "Vinyl On"})]},
        {"title": "MIX · LEVEL", "controls": [                # always live: the title stays lit
            ("knobL", "Mix", "MIX"),
            ("knobS", "Input", "INPUT", BI),
            ("knobS", "Output", "OUTPUT", BI)]},
    ],
}

# ---- DISTORT -------------------------------------------------------------------------------------------
# Column 4 of every DISTORT page: the module's AMOUNT (the same control as MAIN's), its input and output. DIST
# MIX, a second crossfade in series with AMOUNT, is off the screen (critique 8; its parameter stays).
DIST_LEVEL = {"title": "DISTORT LEVEL", "controls": [         # every key's level panel: its AMOUNT, INPUT, OUTPUT (critique 15;
    ("knobL", "Dist Amt", "DIST AMOUNT"),                        # the module amounts named, the user's OK: plain AMOUNT is MAIN's)
    ("knobS", "Dist Input", "DIST INPUT", BI),
    ("knobS", "Dist Output", "DIST OUTPUT", BI)]}


STEREO_HQ = {"title": "STEREO · HQ", "controls": [          # column 3 of DIST and DYN (critique 14: DYN's had been a stage)
    ("seg", "Dist Stereo", "PROCESS", {"labels": ["STEREO", "MID", "SIDE"]}),   # the mode first
    ("knobS", "Dist M/S In", "M / S INPUT", {"bipolar": True, "visible": ("Dist Stereo", [1, 2]),
                                              "otherwise": "MID / SIDE ONLY"}),
    ("button", "Dist HQ", None, "4× OVERSAMPLING")]}


def distort_page(name, short, title, panels, key="DISTORT"):
    return {"name": name, "key": key, "short": short, "title": title, "power": "Dist On", "strip": "distort",
            "panels": panels}


PITCH, FREQ = ("Osc Mode", 0), ("Osc Mode", 1)

DISTORT = [
    distort_page("DISTORT", "DIST", "DISTORTION", [          # five pages on one key: short names fit the header
        {"title": "CHARACTER", "controls": [
            ("knobL", "Dist Drive", "DRIVE"),       # a fill: -24..+16 dB has no centre zero (critique 13: its zero mark sat at -4 dB)
            ("knobS", "Dist Var", "VARIATION"),
            ("button", "Var Link", None, "LINK TO DRIVE")]},
        {"title": "SHAPE", "controls": [
            ("knobLMenu", "Dist Curve", "CURVE"),
            ("knobS", "Dist Tone", "TONE"),
            ("pushes2", ("Dist Random", "RANDOMIZE"), ("Dist Back", "BACK"))]},   # BACK: the curve before (critique 8)
        STEREO_HQ,
        DIST_LEVEL]),
    distort_page("DYNAMICS", "DYN", "DISTORTION  ·  DYNAMICS", [
        {"title": "DYNAMICS", "controls": [
            ("knobL", "Dyn Amount", "AMOUNT"),
            ("knobS", "Dyn Thresh", "THRESHOLD", DYN)]},        # reads the LAW it is set for
        {"title": "RESPONSE", "controls": [
            ("seg", "Dyn Mode", "LAW", dict(DYN, labels=["DYN", "RIDER"])),
            ("seg", "Dyn Dir", "DIRECTION", DYN)]},
        STEREO_HQ,                                              # DIST's column 3 (critique 14: not a stage)
        DIST_LEVEL]),
    distort_page("OSC", "OSC", "DISTORTION  ·  OSCILLATOR", [
        {"title": "OSCILLATOR", "controls": [
            ("knobL", "Osc Blend", "BLEND"),
            ("knobS", "Osc Level", "LEVEL", OSC),
            ("seg", "Osc Type", "SOURCE", OSC)]},
        {"title": "FOLLOWER", "controls": [                     # what the oscillator follows: small knobs only
            ("knobS", "Dist SC HP", "HIGH-PASS", OSC),
            ("knobS", "Dist SC LP", "LOW-PASS", OSC),
            ("button", "Dist Listen", None, "LISTEN", MONITOR)]},
        {"title": "SPEED · STEREO", "section": "Osc Blend", "out": "", "controls": [   # all of it waits on BLEND: dims whole
            ("knobS", "Osc Speed", "SPEED"),                                              # (critique 12), as RANGE's limits do
            ("seg", "Osc Stereo", "FOLLOW", {"labels": ["OFF", "R", "L"]})]},   # the parameter's own Off / Follow R / Follow L
            # (1.4.0, the user's OK: FOLLOW R did not fit its 86 px key in the pixel face)
        DIST_LEVEL]),
    distort_page("RANGE", "RANGE", "DISTORTION  ·  OSCILLATOR RANGE", [
        # Every panel here waits on BLEND, so BLEND is here too, on OSC's Q-Link (critique 12: the cure had been a page
        # back, and the titles had read "· BLEND OFF"); the limits dim as sections of it, their titles plain
        {"title": "BLEND · RANGE", "section": "Osc Blend", "controls": [
            ("knobL", "Osc Blend", "BLEND"),
            ("seg", "Osc Mode", "RANGE", {"labels": ["NOTE", "FREQ"]}),   # the mode before the limits' controls it picks
            # (FREQ: 1.4.0, the user's OK; "HZ" in capitals broke the unit rule)
            ("button", "Osc Link", None, "LINK LOW / HIGH")]},
        {"title": "LOW LIMIT", "section": "Osc Blend", "out": "", "controls": [
            ("knobS", "Osc Low Hz", "FREQUENCY", dict(visible=FREQ, otherwise="FREQ ONLY")),
            ("knobSMenu", "Osc Lo Note", "NOTE", dict(visible=PITCH, otherwise="NOTE ONLY")),
            ("knobS", "Osc Lo Oct", "OCTAVE", dict(visible=PITCH, otherwise="NOTE ONLY"))]},
        {"title": "HIGH LIMIT", "section": "Osc Blend", "out": "", "controls": [
            ("knobS", "Osc High Hz", "FREQUENCY", dict(visible=FREQ, otherwise="FREQ ONLY")),
            ("knobSMenu", "Osc Hi Note", "NOTE", dict(visible=PITCH, otherwise="NOTE ONLY")),
            ("knobS", "Osc Hi Oct", "OCTAVE", dict(visible=PITCH, otherwise="NOTE ONLY"))]},
        DIST_LEVEL]),
    dict(distort_page("DIST EQ", "EQ", "DISTORTION  ·  EQ", [   # the header says EQ (1.4.0, the user's OK: "DIST EQ" made the
                                                                # DISTORT row 32 px too long for the pixel face); critique 9's
                                                                # "no two pages named EQ" holds in the docs and README (DIST EQ)
        {"title": "EQ · LOW", "section": "Dist EQ On", "controls": [
            ("knobL", "Dist Low dB", "GAIN", BI),
            ("knobS", "Dist Low Hz", "FREQUENCY"),
            ("knobS", "Dist Low Q", "Q")]},
        {"title": "EQ · MID", "section": "Dist EQ On", "controls": [
            ("knobL", "Dist Mid dB", "GAIN", BI),
            ("knobS", "Dist Mid Hz", "FREQUENCY"),
            ("knobS", "Dist Mid Q", "Q")]},
        {"title": "EQ · HIGH", "section": "Dist EQ On", "controls": [
            ("knobL", "Dist High dB", "GAIN", BI),
            ("knobS", "Dist High Hz", "FREQUENCY"),
            ("knobS", "Dist High Q", "Q")]},
        DIST_LEVEL]), strip_switch="Dist EQ On"),   # the bands' IN, touch only, in the strip's last cell; the header's
                                                     # switch stays DISTORT's on every DISTORT page (critique 9)
]

# ---- CONSOLE -------------------------------------------------------------------------------------------
CONS_LEVEL = {"title": "CONSOLE LEVEL", "controls": [        # column 4 of CONSOLE's pages: its AMOUNT (CONS MIX is off the screen)
    ("knobL", "Console Amt", "CONS AMOUNT"),
    ("knobS", "Cons Input", "CONS INPUT", BI),
    ("knobS", "Cons Output", "CONS OUTPUT", BI)]}
COMPANDER = {"title": "COMPANDER", "controls": [              # column 2 of CONSOLE and SPLITS
    ("knobL", "Cons Ratio", "RATIO"),
    ("knobS", "Cons Blend", "BLEND"),
    ("button", "Cons Flip", None, "INVERT RESIDUAL")]}
CONS_STRIP = {"kind": "levels", "in": "Cons In Lvl", "out": "Cons Out Lvl"}
CONS_STEREO = {"title": "STEREO", "controls": [               # first: the console encodes M / S before anything; column 1
    ("seg", "Cons Stereo", "PROCESS", {"labels": ["STEREO", "MID", "SIDE"]}),   # of CONSOLE and SPLITS (critique 14)
    ("knobS", "Cons M/S In", "M / S INPUT", {"bipolar": True, "visible": ("Cons Stereo", [1, 2]),
                                              "otherwise": "MID / SIDE ONLY"})]}

CONSOLE = [
    {"name": "CONSOLE", "key": "CONSOLE", "short": "CONSOLE", "title": "CONSOLE", "power": "Console On",
     "strip": CONS_STRIP, "panels": [
        CONS_STEREO,
        COMPANDER,
        {"title": "SATURATION", "controls": [
            ("knobL", "Cons Drive", "DRIVE", {"visible": ("Cons Sat", [0, 1]), "otherwise": "SAT OFF"}),
            ("seg", "Cons Sat", "MODEL", {"labels": ["IRON", "VALVE", "OFF"]})]},
        CONS_LEVEL]},
    {"name": "CONS EQ", "key": "CONSOLE", "short": "CONS EQ", "title": "CONSOLE  ·  EQ", "power": "Console On",
     "strip": CONS_STRIP, "panels": [
        {"title": "PRE EQ · BELL", "section": "Pre EQ On", "out_title": "PRE EQ · OUT", "controls": [   # 1.2.1: as POST's
            ("knobL", "Pre Bell", "GAIN", BI),
            ("knobS", "Pre Freq", "FREQUENCY"),
            ("knobS", "Pre Q", "Q")]},
        {"title": "PRE EQ · SHELVES", "section": "Pre EQ On", "controls": [
            ("knobS", "Pre Low", "LOW SHELF", BI),
            ("knobS", "Pre High", "HIGH SHELF", BI),
            ("button", "Pre EQ On", None, "PRE EQ IN", {"qlink": False})]},   # touch only, as POST EQ IN (critique 15)
        {"title": "POST EQ · BELL", "section": "Post EQ On", "out_title": "POST EQ · OUT", "controls": [   # 1.2.1: POST EQ · BELL
        # · OUT is a cell too long for the 8-bit title face (the user's OK)
            ("knobL", "Post Bell", "GAIN", BI),
            ("knobS", "Post Freq", "FREQUENCY"),
            ("knobS", "Post Q", "Q")]},
        {"title": "POST EQ · SHELVES", "section": "Post EQ On", "controls": [
            ("knobS", "Post Low", "LOW SHELF", BI),
            ("knobS", "Post High", "HIGH SHELF", BI),
            ("button", "Post EQ On", None, "POST EQ IN", {"qlink": False})]}]},   # never a toggle on Q8 (critique 10)
    {"name": "SPLITS", "key": "CONSOLE", "short": "SPLITS", "title": "CONSOLE  ·  COMPANDER SPLITS", "power": "Console On",
     "strip": CONS_STRIP, "panels": [
        CONS_STEREO,                                            # CONSOLE's column 1 (critique 14: not a stage)
        COMPANDER,
        {"title": "SPLITS", "controls": [                       # where the compander's bands split
            ("seg", "Cons HP Band", "HIGH SPLIT", {"labels": ["3 kHz", "1.5 kHz", "750 Hz", "OFF"]}),
            ("seg", "Cons LP Band", "LOW SPLIT", {"labels": ["80 Hz", "160 Hz", "380 Hz", "OFF"]})]},
        CONS_LEVEL]},
]

# ---- TAPE ----------------------------------------------------------------------------------------------
TAPE = {
    "name": "TAPE", "key": "TAPE", "short": "TAPE", "title": "TAPE MACHINE", "power": "Tape On", "strip": "tape",
    "strip_switch": "Tape Link IO", "strip_switch_caption": "REC / PLAY",
    "panels": [
        {"title": "FLUX · BIAS", "controls": [                  # the tape itself
            ("knobL", "Tape Flux", "FLUX", {"compact": True}),   # "1020 nWb/m": the compact value fits
            ("seg", "Tape Bias", "BIAS"),
            ("seg", "Tape EQ", "EQ STANDARD")]},
        {"title": "TRANSPORT", "controls": [
            ("knobL", "Tape Wow", "WOW & FLUTTER", BI),        # NOMINAL (50) at the centre (critique 11)
            ("seg", "Tape IPS", "SPEED", {"labels": ["7.5 IPS", "15 IPS"]}),
            ("seg", "Tape Monitor", "MONITOR", {"qlink": False})]},     # what you hear: touch only (critique 8)
        {"title": "NOISE · THD", "controls": [
            ("knobL", "Tape Noise", "HISS"),
            ("seg", "Tape Mains", "HUM", {"labels": ["60 Hz", "50 Hz"], "order": [1, 0]}),   # 50 | 60
            ("button", "Tape THD", None, "ELECTRONICS THD", {"qlink": False})]},   # touch only (critique 10)
        {"title": "TAPE LEVEL", "controls": [               # column 4, the level: AMOUNT, in (RECORD) and out (PLAYBACK) on
            ("knobL", "Tape Amt", "TAPE AMOUNT"),             # the bottom-right Q-Link (critique 10); LINK REC / PLAY in the
            ("knobS", "Record Lvl", "RECORD", BI),           # strip (critique 15)
            ("knobS", "Playback Lvl", "PLAYBACK", BI)]},
    ],
}

# ---- VINYL ---------------------------------------------------------------------------------------------
VINYL_LEVEL = {"title": "VINYL LEVEL", "controls": [        # column 4 of all three VINYL pages: AMOUNT, INPUT, OUTPUT on the
    ("knobL", "Vinyl Amt", "VINYL AMOUNT"),                   # bottom-right Q-Link; LINK IN / OUT in the strip (critique 15)
    ("knobS", "Vinyl Input", "VINYL INPUT", BI),
    ("knobS", "Vinyl Output", "VINYL OUTPUT", BI)]}

WOW = {"title": "WOW", "controls": [                          # column 2 of VINYL and PLATTER (critique 14: the platter's wow)
    ("knobL", "Wow Depth", "DEPTH", BI),
    ("knobS", "Wow Rate", "RATE", {"section": "Wow Depth", "bipolar": True})]}        # grey at DEPTH Off (-50); 0 % is the model's depth

VINYL = [
    {"name": "VINYL", "key": "VINYL", "short": "VINYL", "title": "VINYL", "power": "Vinyl On", "strip": "vinyl", "strip_switch": "Vinyl Link", "strip_switch_caption": "IN / OUT",
     "panels": [
        {"title": "SURFACE", "controls": [
            ("knobL", "Crackle", "CRACKLE"),
            ("knobS", "Crackle Rate", "DENSITY", {"section": "Crackle"}),   # grey while CRACKLE is Off
            ("knobS", "Vinyl Noise", "NOISE")]},
        WOW,
        {"title": "FLUTTER", "controls": [
            ("knobL", "Flutter Dpth", "DEPTH", BI),
            ("knobS", "Flutter Rate", "RATE", {"section": "Flutter Dpth", "bipolar": True})]},   # grey at DEPTH Off
        VINYL_LEVEL]},
    {"name": "PLAYBACK", "key": "VINYL", "short": "PLAYBACK", "title": "VINYL  ·  PLAYBACK", "power": "Vinyl On",
     "strip": "vinyl", "strip_switch": "Vinyl Link", "strip_switch_caption": "IN / OUT", "panels": [
        {"title": "PLAYBACK", "controls": [
            ("knobL", "Tonearm", "ARM POSITION"),
            ("seg", "Cartridge", "CARTRIDGE", {"labels": ["MM", "MC", "CONICAL"]}),   # DJ is the TURNTABLE's word; a conical tip
            # is a spherical one (1.4.0, the user's OK: SPHERICAL was a letter too wide for the pixel face)
            ("seg", "Disc Type", "DISC")]},
        {"title": "PREAMP", "controls": [                       # a phono preamp's rumble filter is part of it (critique 14:
            ("knobL", "Vinyl Drive", "DRIVE"),                  # PREAMP had held one knob, RUMBLE FILTER sat on PLATTER)
            ("knobS", "Rumble Freq", "HIGH-PASS", {"section": "Rumble HPF"}),   # grey while RUMBLE IN is off
            ("button", "Rumble HPF", None, "RUMBLE IN")]},
        {"title": "LISTEN", "controls": [                       # the title names it: no caption repeating it
            ("seg", "Vinyl Mon", None, {"labels": ["ALL", "MUSIC", "NOISE", "POPS"], "active": [1, 2, 3],   # POPS: 1.4.0,
                                        # the user's OK (CRACKLE did not fit its 63 px key in the pixel face)
                                        "monitor": True})]},
        VINYL_LEVEL]},
    {"name": "PLATTER", "key": "VINYL", "short": "PLATTER", "title": "VINYL  ·  PLATTER", "power": "Vinyl On",
     "strip": "vinyl", "strip_switch": "Vinyl Link", "strip_switch_caption": "IN / OUT",
     "deck": "Platter",      # column 3 holds the turntable; its label turns with the platter speed
     "panels": [
        {"title": "PLATTER", "controls": [
            ("knobL", "Spin-Down", "SPIN-DOWN TC"),       # a time constant: -43 dB at 5 x this
            ("button", "Vinyl Stop", None, "STOP", {"tone": "monitor"}),   # touch only: a stray turn stopped the record (critique 8)
            ("seg", "Turntable", "TURNTABLE")]},
        WOW,                                                    # VINYL's column 2: the platter's wow (critique 14)
        "deck",
        VINYL_LEVEL]},
]

TABS = [MAIN] + [DISTORT[0], DISTORT[1], DISTORT[4], DISTORT[2], DISTORT[3]] + CONSOLE + [TAPE] + VINYL


if __name__ == "__main__":
    # Parameter names and indices come from build/params.json (run a native build first).
    kit.use_grid(3)
    kit.use_family("CALCINATOR")
    params, choices = kit.load_params(PROJECT, powers=dict({c[1]: c[0] for c in CHAIN}, **{"Dist EQ On": ("EQ OUT", "EQ IN"),
                                       "Tape Link IO": ("LINK OFF", "LINK ON"), "Vinyl Link": ("LINK OFF", "LINK ON")}))   # "TAPE ON"; a section: "EQ IN"
    kit.configure(project=PROJECT, wordmark="CALCINATOR", params=params, choices=choices, tabs=TABS, chain=CHAIN,
                  knob_style="pixel", monitor_sources=MONITOR_SOURCES,
                  demo={"Monitor": (0.0, "-")},
                  description="Generate Calcinator's MPC skin (Auxiox style).")
    kit.main()

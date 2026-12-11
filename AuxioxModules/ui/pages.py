"""pages.py - one page layout per Auxiox module, shared by every plugin that hosts the module.

Each function returns a tab for skin_kit (see the control kinds in skin_kit's notes). Parameters
are referenced by their names, which come from the shared C++ bindings (AuxioxModules/params), so
a page works in any plugin that declares the module's fields.

Screen text rules (2026-11-27 redesign, critique 2):
  * No sentences, notes or "how it works" panels on screen. Explanations belong in the README.
  * Captions are short technical nouns (DRIVE, ATTACK, HIGH-PASS); units live in the value.
  * A button says what it does in its own text ("IN", "LINK TO DRIVE"); it gets a caption above it
    only when its text alone would be ambiguous (pass None for no caption). A section's switch is
    always IN ("COMP IN", "EQ IN"), in the panel it governs; a module's own switch is the header's
    ON / OFF.
  * Panel titles name the group, never repeat the first caption. Punctuation: "A · B" joins two
    groups, "A–D" or "CONSOLE – ECHO" is a range, "›" is only the header's "module › pages".
  * Row r of a panel is Q-Link knob row r: list the controls in slot order, None for an empty slot.
    A parameter that appears on two pages of a key sits on the same row on both.
  * The large knob is earned: a panel's main control gets it; a panel of peers (bands, crossovers)
    or of secondary settings (detector, sidechain, chorus, dry) uses small knobs only.
  * A mode switch comes before the controls it governs, and a control that does not apply in the
    current mode gets a stand-in: {"visible": (param, index or [indices]), "otherwise": "FADE OFF"}.
  * Switch tones: "on" violet (default: something running), "monitor" magenta (a listen / solo / mute /
    stop), "neutral" warm white (a bypass). Segment choices light warm white; {"active": [...]} lights
    those choices violet (magenta with "monitor": True). {"order": [...]} shows the choices in another order.
  * Every module page has a live display ("strip"); the signal chain lives on MAIN.
  * A section's IN switch governs its panels: {"section": param} on each panel it governs (or on one
    row), so their text, knobs and switches fall back while it is out, as for a module that is off.
  * Panel titles name what the panel's main control does ("MIX · OUTPUT", not "LEVEL · CEILING"
    over a MIX knob); "–" is a range of modules, "›" is only navigation (the header).
"""

BIPOLAR = {"bipolar": True}
MONITOR = {"tone": "monitor"}
NEUTRAL = {"tone": "neutral"}
SOLO_BYPASS = {"tones": ["monitor", "neutral"]}     # a band's [SOLO | BYPASS] pair: only SOLO is on the Q-Link


def shaper():
    return {
        "name": "SHAPER", "title": "TRANSIENT SHAPER", "power": "Shaper", "strip": "shaper",
        "panels": [
            {"title": "ATTACK", "controls": [
                ("knobL", "Attack", "AMOUNT", BIPOLAR),
                ("knobS", "Att Sens", "SENSITIVITY"),
                ("knobS", "Att Duration", "DURATION"),
                ("seg", "Att Shape", "SHAPE")]},
            {"title": "SUSTAIN", "controls": [
                ("knobL", "Sustain", "AMOUNT", BIPOLAR),
                ("knobS", "Sus Sens", "SENSITIVITY"),
                ("knobS", "Sus Duration", "DURATION"),
                ("seg", "Sus Shape", "SHAPE")]},
            {"title": "MIX · OUTPUT", "controls": [
                ("knobL", "Mix", "MIX"),
                ("knobS", "Output", "OUTPUT", BIPOLAR),
                ("seg", "Ceil Mode", "CEILING MODE"),                     # the mode first, then what it governs
                ("knobS", "Ceiling", "CEILING", {"section": "Ceil Mode"})]},  # grey while CEILING MODE is OFF
            {"title": "DETECTOR", "controls": [
                ("knobS", "Det HPF", "HIGH-PASS"),
                ("knobS", "Det LPF", "LOW-PASS"),
                ("knobS", "Ratio Exp", "RATIO EXPONENT"),
                ("button", "Det Listen", None, "LISTEN", MONITOR)]},
        ],
    }


def comp():
    return {
        "name": "COMP", "title": "BUS COMPRESSOR", "power": "Comp", "strip": "comp",
        "panels": [
            {"title": "COMPRESSOR", "section": "Comp In", "controls": [
                ("knobL", "Comp Thresh", "THRESHOLD"),
                ("knobSMenu", "Comp Attack", "ATTACK"),
                ("knobSMenu", "Comp Release", "RELEASE"),
                ("seg", "Comp Ratio", "RATIO")]},
            {"title": "MAKEUP · COMPRESSOR", "controls": [     # names the COMPRESSOR IN switch it carries
                ("knobL", "Comp Makeup", "MAKEUP", {"section": "Comp In"}),   # COMPRESSOR IN off: no makeup
                ("knobS", "Comp Mix", "MIX"),
                ("knobS", "Comp Trim", "TRIM", BIPOLAR),
                ("button", "Comp In", None, "COMPRESSOR IN")]},
            {"title": "SIDECHAIN · FADE", "controls": [
                ("knobS", "SC HPF", "HIGH-PASS"),
                ("seg", "Fade", "AUTO FADE", {"labels": ["OFF", "OUT", "IN"], "active": [1], "monitor": True}),   # OUT holds the output silent
                ("knobS", "Fade Time", "FADE TIME", {"visible": ("Fade", [1, 2]), "otherwise": "FADE OFF"})]},
            {"title": "SATURATION", "controls": [
                ("knobL", "Comp Sat", "2ND HARMONIC"),        # raises the 2nd harmonic (and the ripple), in dB
                ("button", "Comp Noise", None, "NOISE + HUM"),
                ("seg", "Hum Freq", "HUM", {"labels": ["50 Hz", "60 Hz"], "visible": ("Comp Noise", 1), "otherwise": "NOISE + HUM OFF"})]},
        ],
    }


def harmonics():
    """Bass harmonics, exciter, band tone and a clip / limit stage (dsp/densify.h)."""
    return {
        "name": "HARMONICS", "title": "HARMONIC ENHANCER", "power": "Harmonics", "strip": "activity",
        "panels": [
            {"title": "BASS", "section": "Bass In", "controls": [
                ("knobL", "Bass Amount", "AMOUNT"),
                ("knobSMenu", "Bass Freq", "FREQUENCY"),
                None,
                ("button", "Bass In", None, "BASS IN")]},             # IN on row 4, as on EXCITER
            {"title": "EXCITER", "section": "Exciter In", "controls": [
                ("knobL", "Exciter", "AMOUNT"),
                ("knobS", "Exc Attack", "ATTACK"),
                ("knobS", "Exc Width", "WIDTH"),
                ("button", "Exciter In", None, "EXCITER IN")]},
            {"title": "MID · HIGH", "controls": [
                ("knobL", "Mid Comp", "MID COMP", {"section": "Mid In"}),
                ("knobS", "Presence", "EXCITER PRESENCE", {"section": "Exciter In"}),   # governed by EXCITER IN, next door
                ("knobS", "High Shelf", "HIGH SHELF", {"section": "High In"}),
                ("buttons2", ("Mid In", "MID IN"), ("High In", "HIGH IN"), None)]},
            {"title": "CLIPPER", "controls": [
                ("knobL", "Clip Drive", "DRIVE"),
                ("knobS", "Harm Input", "INPUT", BIPOLAR),
                ("knobS", "Harm Output", "OUTPUT"),
                ("seg", "Clip Mode", "MODE")]},
        ],
    }


def densify(plugin="Punchline"):
    """The old name of harmonics(), kept so existing make_skin scripts still run."""
    return harmonics()


def outs(plugin="Punchline"):
    return {
        "name": "OUTS", "title": "MPC OUTPUT STAGE", "power": "Outs",   # the response graph is its live display
        "panels": [
            {"title": "AIR · MODEL", "controls": [          # titles name their controls
                ("knobL", "Outs Air", "AIR", {"visible": ("Outs Model", 0), "otherwise": "MPC2000 ONLY"}),
                ("seg", "Outs Model", "MODEL")]},
        ],
        "graph": True,
    }


def echo_slap():
    return {
        "name": "SLAP", "key": "ECHO", "short": "SLAP", "title": "ECHO  ·  SLAP", "power": "Echo", "strip": "echo",
        "panels": [
            {"title": "DELAY", "controls": [
                ("knobL", "Slap Time", "TIME", {"visible": ("Slap Sync", 0), "otherwise": "SYNCED"}),
                ("button", "Slap Sync", None, "TEMPO SYNC"),            # the mode, between the two it chooses
                ("knobSMenu", "Slap Div", "NOTE VALUE", {"visible": ("Slap Sync", 1), "otherwise": "SYNC OFF"}),
                ("seg", "Tape Speed", "SLAP SPEED", {"labels": ["7.5 IPS", "15 IPS", "30 IPS"]})]},
            {"title": "REPEATS", "controls": [
                ("knobL", "Slap Fbk", "FEEDBACK"),
                ("knobS", "Slap Mod", "WOW"),
                ("knobS", "Slap HP", "HIGH-PASS"),
                ("knobS", "Slap Damp", "DAMPING")]},
            {"title": "ROUTING", "controls": [
                ("knobL", "Slap Level", "SLAP LEVEL"),
                ("knobS", "Send Out", "DIRECT TRIM", {"section": "Slap>Out"}),      # acts only while SLAP FEEDS DIRECT
                ("knobS", "Send Plate", "PLATE TRIM", {"section": "Slap>Plate"}),   # acts only while SLAP FEEDS PLATE
                ("buttons2", ("Slap>Out", "DIRECT"), ("Slap>Plate", "PLATE"), "SLAP FEEDS")]},
            {"title": "MIX · LEVEL", "controls": [
                ("knobL", "Echo Mix", "MIX"),
                ("knobS", "Echo Input", "INPUT", BIPOLAR),
                ("knobS", "Echo Output", "OUTPUT", BIPOLAR),
                ("buttons2", ("Slap Mute", "SLAP MUTE"), ("Slap Solo", "SLAP SOLO"), None, MONITOR)]},
        ],
    }


def echo_plate():
    return {
        "name": "PLATE", "key": "ECHO", "short": "PLATE", "title": "ECHO  ·  PLATE", "power": "Echo", "strip": "echo",
        "panels": [
            {"title": "TIME", "controls": [
                ("knobL", "Plate RT", "DECAY"),
                ("knobS", "Pre-Delay", "PRE-DELAY"),
                ("seg", "RT Low", "LOW DECAY", {"labels": ["×0.25", "×1", "×4"]}),
                ("seg", "RT High", "HIGH DECAY", {"labels": ["×0.25", "×1", "×4"]})]},
            {"title": "TONE", "controls": [
                ("knobS", "Plate Mod", "CHORUS"),
                ("knobS", "Plate HP", "HIGH-PASS"),
                ("knobS", "Plate Damp", "DAMPING")]},
            {"title": "LEVEL · FEED", "controls": [     # rows 3 and 4 as on SLAP's ROUTING
                ("knobL", "Plate Level", "PLATE LEVEL"),
                None,
                ("knobS", "Send Plate", "PLATE TRIM", {"section": "Slap>Plate"}),
                ("button", "Slap>Plate", None, "SLAP FEEDS PLATE")]},
            {"title": "MIX · LEVEL", "controls": [
                ("knobL", "Echo Mix", "MIX"),
                ("knobS", "Echo Input", "INPUT", BIPOLAR),
                ("knobS", "Echo Output", "OUTPUT", BIPOLAR),
                ("buttons2", ("Plate Mute", "PLATE MUTE"), ("Plate Solo", "PLATE SOLO"), None, MONITOR)]},
        ],
    }


def filter_():
    return {
        "name": "FILTER", "title": "RESONANT FILTER", "power": "Filter On", "strip": "filter",
        "panels": [
            {"title": "FILTER", "controls": [
                ("knobL", "Filter", "CUTOFF"),
                ("seg", "Resonance", "RESONANCE", {"labels": ["NONE", "MED", "HIGH", "MAX"]})]},
        ],
    }


def echo():
    """ECHO: one function key, two pages (sub-tabs)."""
    return [echo_slap(), echo_plate()]


# --------------------------------------------------------------------------------------------
# ENHANCE: five-band parallel harmonic enhancer (dsp/enhancer.h, params/enhancer_params.h)
# --------------------------------------------------------------------------------------------
def enhance_bands():
    return {
        "name": "ENHANCE", "key": "ENHANCE", "short": "ENHANCE", "title": "ENHANCER", "power": "Enh On",
        "strip": {"kind": "levels", "in": "Enh In Lvl", "out": "Enh Out Lvl"},
        "panels": [
            {"title": "GAIN A–D", "controls": [
                ("knobS", "Enh A Gain", "A  ·  LOW"),
                ("knobS", "Enh B Gain", "B  ·  LOW MID"),
                ("knobS", "Enh C Gain", "C  ·  MID"),
                ("knobS", "Enh D Gain", "D  ·  PRESENCE")]},
            {"title": "GAIN E · ATTACK", "controls": [
                ("knobS", "Enh E Gain", "E  ·  AIR"),
                ("knobS", "Enh Attack", "ATTACK")]},
            {"title": "CROSSOVER", "controls": [
                ("knobS", "Enh Xover 1", "LOW | LOW MID"),
                ("knobS", "Enh Xover 2", "LOW MID | MID"),
                ("knobS", "Enh Xover 3", "MID | PRESENCE"),
                ("knobS", "Enh Xover 4", "PRESENCE | AIR")]},
            {"title": "LEVEL", "controls": [
                ("knobS", "Enh Dry", "DRY"),
                ("knobS", "Enh Input", "INPUT", BIPOLAR),
                ("knobS", "Enh Output", "OUTPUT", BIPOLAR)]},
        ],
    }


def enhance_stereo():
    return {
        "name": "STEREO", "key": "ENHANCE", "short": "STEREO", "title": "ENHANCER  ·  STEREO", "power": "Enh On",
        "strip": {"kind": "levels", "in": "Enh In Lvl", "out": "Enh Out Lvl"},
        "panels": [
            {"title": "WIDTH A–D", "controls": [
                ("knobS", "Enh A Width", "A  ·  LOW"),
                ("knobS", "Enh B Width", "B  ·  LOW MID"),
                ("knobS", "Enh C Width", "C  ·  MID"),
                ("knobS", "Enh D Width", "D  ·  PRESENCE")]},
            {"title": "SOLO · BYPASS", "controls": [
                ("buttons2", ("Enh A Solo", "SOLO"), ("Enh A Bypass", "BYPASS"), "A  ·  LOW", SOLO_BYPASS),
                ("buttons2", ("Enh B Solo", "SOLO"), ("Enh B Bypass", "BYPASS"), "B  ·  LOW MID", SOLO_BYPASS),
                ("buttons2", ("Enh C Solo", "SOLO"), ("Enh C Bypass", "BYPASS"), "C  ·  MID", SOLO_BYPASS),
                ("buttons2", ("Enh D Solo", "SOLO"), ("Enh D Bypass", "BYPASS"), "D  ·  PRESENCE", SOLO_BYPASS)]},
            {"title": "E · AIR", "controls": [         # the band named once, as on WIDTH A–D and SOLO · BYPASS
                ("knobS", "Enh E Width", "WIDTH"),
                ("buttons2", ("Enh E Solo", "SOLO"), ("Enh E Bypass", "BYPASS"), None, SOLO_BYPASS)]},
        ],
    }


def enhance():
    """ENHANCE: one key, two pages."""
    return [enhance_bands(), enhance_stereo()]


# --------------------------------------------------------------------------------------------
# TAPE: two-track tape machine with tape echo (dsp/tape.h, params/tape_params.h)
# --------------------------------------------------------------------------------------------
def tape():
    """TAPE: one key, one page (L/R Spread is automatable, not on the page)."""
    return [{
        "name": "TAPE", "key": "TAPE", "short": "TAPE", "title": "TAPE MACHINE", "power": "Tape On", "strip": "tape",
        "panels": [
            {"title": "LEVELS", "controls": [
                ("knobL", "Tape Flux", "FLUX", {"compact": True}),   # "1020 nWb/m": the compact value fits
                ("knobS", "Record Lvl", "RECORD", BIPOLAR),
                ("knobS", "Playback Lvl", "PLAYBACK", BIPOLAR),
                ("button", "Tape Link IO", None, "LINK REC / PLAY")]},
            {"title": "TRANSPORT", "controls": [
                ("knobL", "Tape Wow", "WOW & FLUTTER"),
                ("seg", "Tape IPS", "SPEED", {"labels": ["7.5 IPS", "15 IPS"]}),
                ("seg", "Tape Bias", "BIAS"),
                ("seg", "Tape Monitor", "MONITOR")]},
            {"title": "NOISE · EQ", "controls": [
                ("knobL", "Tape Noise", "HISS"),
                ("seg", "Tape EQ", "EQ STANDARD"),
                ("seg", "Tape Mains", "HUM", {"labels": ["60 Hz", "50 Hz"], "order": [1, 0]}),   # 50 | 60, as on COMP
                ("button", "Tape THD", None, "ELECTRONICS THD")]},
            {"title": "TAPE DELAY", "controls": [
                ("knobL", "TapeDly Lvl", "LEVEL"),
                ("knobS", "TapeDly Time", "TIME", {"section": "TapeDly Lvl"}),       # grey while LEVEL is Off
                ("knobS", "TapeDly LP", "LOW-PASS", {"section": "TapeDly Lvl"}),
                ("seg", "TapeDly Type", "MODE", {"section": "TapeDly Lvl"})]},
        ],
    }]


# --------------------------------------------------------------------------------------------
# CONSOLE: console saturator with a two-stage multiband compander (dsp/console.h, params/console_params.h)
# --------------------------------------------------------------------------------------------
def console_main():
    return {
        "name": "CONSOLE", "short": "CONSOLE", "title": "CONSOLE", "power": "Console On",
        "strip": {"kind": "levels", "in": "Cons In Lvl", "out": "Cons Out Lvl"},
        "panels": [
            {"title": "SATURATION", "controls": [
                ("knobL", "Cons Drive", "DRIVE", {"visible": ("Cons Sat", [0, 1]), "otherwise": "SAT OFF"}),
                ("seg", "Cons Sat", "MODEL", {"labels": ["IRON", "VALVE", "OFF"]})]},
            {"title": "COMPANDER", "controls": [
                ("knobL", "Cons Ratio", "RATIO"),
                ("knobS", "Cons Blend", "BLEND"),
                ("seg", "Cons HP Band", "HIGH SPLIT", {"labels": ["3 kHz", "1.5 kHz", "750 Hz", "OFF"]}),
                ("seg", "Cons LP Band", "LOW SPLIT", {"labels": ["80 Hz", "160 Hz", "380 Hz", "OFF"]})]},
            {"title": "STEREO", "controls": [
                ("seg", "Cons Stereo", "PROCESS", {"labels": ["STEREO", "MID", "SIDE"]}),
                ("knobS", "Cons M/S In", "M / S INPUT", {"bipolar": True, "visible": ("Cons Stereo", [1, 2]),
                                                          "otherwise": "MID / SIDE ONLY"}),
                ("button", "Cons Flip", None, "INVERT RESIDUAL")]},
            {"title": "MIX · LEVEL", "controls": [     # MIX, INPUT, OUTPUT in column 4, as on every module page
                ("knobL", "Cons Mix", "MIX"),
                ("knobS", "Cons Input", "INPUT", BIPOLAR),
                ("knobS", "Cons Output", "OUTPUT", BIPOLAR)]},
        ],
    }


def console_eq():
    return {
        "name": "CONS EQ", "short": "EQ", "title": "CONSOLE  ·  EQ", "power": "Console On",
        "strip": {"kind": "levels", "in": "Cons In Lvl", "out": "Cons Out Lvl"},
        "panels": [
            {"title": "PRE EQ · BELL", "section": "Pre EQ On", "controls": [
                ("knobL", "Pre Bell", "GAIN", BIPOLAR),
                ("knobS", "Pre Freq", "FREQUENCY"),
                ("knobS", "Pre Q", "Q"),
                ("button", "Pre EQ On", None, "PRE EQ IN")]},
            {"title": "PRE EQ · SHELVES", "section": "Pre EQ On", "controls": [
                ("knobS", "Pre Low", "LOW SHELF", BIPOLAR),
                ("knobS", "Pre High", "HIGH SHELF", BIPOLAR)]},
            {"title": "POST EQ · BELL", "section": "Post EQ On", "controls": [
                ("knobL", "Post Bell", "GAIN", BIPOLAR),
                ("knobS", "Post Freq", "FREQUENCY"),
                ("knobS", "Post Q", "Q"),
                ("button", "Post EQ On", None, "POST EQ IN")]},
            {"title": "POST EQ · SHELVES", "section": "Post EQ On", "controls": [
                ("knobS", "Post Low", "LOW SHELF", BIPOLAR),
                ("knobS", "Post High", "HIGH SHELF", BIPOLAR)]},
        ],
    }


def console():
    """CONSOLE: two pages (they share a key with ENHANCE in Patina)."""
    return [console_main(), console_eq()]


# --------------------------------------------------------------------------------------------
# DISTORT: character distortion (dsp/distortion.h, params/distortion_params.h)
# --------------------------------------------------------------------------------------------
def distort_main():
    return {
        "name": "DISTORT", "key": "DISTORT", "short": "DISTORT", "title": "DISTORTION", "power": "Dist On", "strip": "distort",
        "panels": [
            {"title": "CHARACTER", "controls": [
                ("knobL", "Dist Drive", "DRIVE", BIPOLAR),
                ("knobS", "Dist Var", "VARIATION"),
                ("button", "Var Link", None, "LINK TO DRIVE"),
                ("push", "Dist Random", None, "RANDOMIZE")]},
            {"title": "SHAPE", "controls": [
                ("knobLMenu", "Dist Curve", "CURVE"),
                ("knobS", "Dist Tone", "TONE"),
                ("button", "Dist HQ", None, "4\u00d7 OVERSAMPLING")]},
            {"title": "DYNAMICS", "controls": [
                ("knobL", "Dyn Amount", "AMOUNT"),
                ("knobS", "Dyn Thresh", "THRESHOLD"),
                ("seg", "Dyn Dir", "DIRECTION"),
                ("seg", "Dyn Mode", "MODE")]},
            {"title": "OUTPUT", "controls": [
                ("knobL", "Dist Mix", "MIX"),
                ("knobS", "Dist Input", "INPUT", BIPOLAR),
                ("knobS", "Dist Output", "OUTPUT", BIPOLAR)]},
        ],
    }


def distort_osc():
    pitch, freq = ("Osc Mode", 0), ("Osc Mode", 1)
    return {
        "name": "OSC", "key": "DISTORT", "short": "OSC", "title": "DISTORTION  ·  OSCILLATOR", "power": "Dist On", "strip": "distort",
        "panels": [
            {"title": "OSCILLATOR", "controls": [
                ("knobL", "Osc Blend", "BLEND"),
                ("knobS", "Osc Level", "LEVEL"),
                ("seg", "Osc Type", "SOURCE"),
                ("seg", "Osc Mode", "RANGE", {"labels": ["NOTE", "HZ"]})]},
            {"title": "LOW LIMIT", "controls": [
                ("knobS", "Osc Low Hz", "FREQUENCY", {"visible": freq, "otherwise": "BY NOTE"}),
                ("knobSMenu", "Osc Lo Note", "NOTE", {"visible": pitch, "otherwise": "BY HZ"}),
                ("knobS", "Osc Lo Oct", "OCTAVE", {"visible": pitch, "otherwise": "BY HZ"}),
                ("button", "Osc Link", None, "LINK LOW / HIGH")]},
            {"title": "HIGH LIMIT · STEREO", "controls": [
                ("knobS", "Osc High Hz", "FREQUENCY", {"visible": freq, "otherwise": "BY NOTE"}),
                ("knobSMenu", "Osc Hi Note", "NOTE", {"visible": pitch, "otherwise": "BY HZ"}),
                ("knobS", "Osc Hi Oct", "OCTAVE", {"visible": pitch, "otherwise": "BY HZ"}),
                ("seg", "Osc Stereo", "STEREO", {"labels": ["FREE", "FOLLOW R", "FOLLOW L"]})]},
            {"title": "DETECTOR", "controls": [
                ("knobS", "Osc Speed", "SPEED"),
                ("knobS", "Dist SC HP", "HIGH-PASS"),
                ("knobS", "Dist SC LP", "LOW-PASS"),
                ("button", "Dist Listen", None, "LISTEN", MONITOR)]},
        ],
    }


def distort_feedback():
    """The old name of distort_osc()."""
    return distort_osc()


def distort_eq():
    return {
        "name": "DIST EQ", "key": "DISTORT", "short": "EQ", "title": "DISTORTION  ·  EQ", "power": "Dist On", "strip": "distort",
        "panels": [
            {"title": "EQ · LOW", "section": "Dist EQ On", "controls": [
                ("knobL", "Dist Low dB", "GAIN", BIPOLAR),
                ("knobS", "Dist Low Hz", "FREQUENCY"),
                ("knobS", "Dist Low Q", "Q"),
                ("button", "Dist EQ On", None, "EQ IN")]},
            {"title": "EQ · MID", "section": "Dist EQ On", "controls": [
                ("knobL", "Dist Mid dB", "GAIN", BIPOLAR),
                ("knobS", "Dist Mid Hz", "FREQUENCY"),
                ("knobS", "Dist Mid Q", "Q")]},
            {"title": "EQ · HIGH", "section": "Dist EQ On", "controls": [
                ("knobL", "Dist High dB", "GAIN", BIPOLAR),
                ("knobS", "Dist High Hz", "FREQUENCY"),
                ("knobS", "Dist High Q", "Q")]},
            {"title": "STEREO", "controls": [
                ("seg", "Dist Stereo", "PROCESS", {"labels": ["STEREO", "MID", "SIDE"]}),
                ("knobS", "Dist M/S In", "M / S INPUT", {"bipolar": True, "visible": ("Dist Stereo", [1, 2]),
                                                          "otherwise": "MID / SIDE ONLY"})]},
        ],
    }


def distort():
    """DISTORT: one key, three pages."""
    return [distort_main(), distort_osc(), distort_eq()]


# --------------------------------------------------------------------------------------------
# VINYL: record emulation (dsp/vinyl.h, params/vinyl_params.h)
# --------------------------------------------------------------------------------------------
def vinyl_main():
    return {
        "name": "VINYL", "key": "VINYL", "short": "VINYL", "title": "VINYL", "power": "Vinyl On", "strip": "vinyl",
        "panels": [
            {"title": "PLAYBACK", "controls": [
                ("knobL", "Tonearm", "ARM POSITION"),
                ("seg", "Cartridge", "CARTRIDGE", {"labels": ["MM", "MC", "SPHERICAL"]}),   # DJ is the TURNTABLE's word
                ("seg", "Disc Type", "DISC"),
                ("seg", "Turntable", "TURNTABLE")]},
            {"title": "SURFACE", "controls": [
                ("knobL", "Crackle", "CRACKLE"),
                ("knobS", "Crackle Rate", "DENSITY", {"section": "Crackle"}),   # grey while CRACKLE is Off
                ("knobS", "Vinyl Noise", "NOISE"),
                ("seg", "Vinyl Mon", "LISTEN", {"labels": ["ALL", "MUSIC", "NOISE", "CRACKLE"], "active": [1, 2, 3],
                                                "monitor": True})]},
            {"title": "PITCH", "controls": [
                ("knobL", "Wow Depth", "WOW DEPTH", BIPOLAR),
                ("knobS", "Wow Rate", "WOW RATE", {"section": "Wow Depth"}),           # grey at WOW DEPTH Off
                ("knobS", "Flutter Dpth", "FLUTTER DEPTH", BIPOLAR),
                ("knobS", "Flutter Rate", "FLUTTER RATE", {"section": "Flutter Dpth"})]},
            {"title": "DRIVE · LEVEL", "controls": [
                ("knobL", "Vinyl Drive", "DRIVE"),
                ("knobS", "Vinyl Input", "INPUT", BIPOLAR),
                ("knobS", "Vinyl Output", "OUTPUT", BIPOLAR),
                ("button", "Vinyl Link", None, "LINK IN / OUT")]},
        ],
    }


def vinyl_platter():
    return {
        "name": "PLATTER", "key": "VINYL", "short": "PLATTER", "title": "VINYL  ·  PLATTER", "power": "Vinyl On", "strip": "vinyl",
        "deck": "Platter",      # the empty columns hold the turntable; its label turns with the platter speed
        "panels": [
            {"title": "PLATTER", "controls": [
                ("knobL", "Spin-Down", "SPIN-DOWN TC"),       # a time constant: -43 dB at 5 x this
                ("button", "Vinyl Stop", None, "STOP", {"tone": "monitor", "qlink": True})]},   # the one monitor on a knob
            {"title": "RUMBLE FILTER", "section": "Rumble HPF", "controls": [
                ("knobL", "Rumble Freq", "HIGH-PASS"),
                ("button", "Rumble HPF", None, "RUMBLE IN")]},
        ],
    }


def vinyl():
    """VINYL: one key, two pages."""
    return [vinyl_main(), vinyl_platter()]

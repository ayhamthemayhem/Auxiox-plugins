"""retro.py - the Auxiox suite's 8-bit chrome (the boxes pass, 2026-11-30).

The worlds and knobs went 8-bit first (2026-11-28/29); this gives the chrome the same grain:

  - frames: panels, wells and story windows with stepped corners, an ink outline, a bevel lit from above
    and, on a panel, a header plate under its title (an old game's menu window). The glass stays inside;
  - switches: raised keys when off, pressed in with a lit square lamp when on;
  - meters: LED blocks. Whole blocks light, never a sliver; the unlit ones keep a trace of their colour, and
    a level meter's top blocks run hot;
  - type: the words baked into the images (captions, titles, switch words, the wordmark) in pixel faces.
    Live values stay Titillium Web: the MPC draws them, in its own fonts only. Numbers in scales stay
    Titillium too, so every number on a page reads the same way.

Everything sits on a 2 px chrome grid (G), half the worlds' 4 px art grid: fine enough for 10 px capitals.
skin_kit.use_retro() switches it on. art.py's drawing functions hand over to the ones here (art.RETRO), so
every caller gets the new look without knowing about it.

Fonts (SIL Open Font License 1.1, licences beside them in fonts/): Silkscreen (Jason Kottke) for captions and
switch words, Press Start 2P (Cody "CodeMan38" Boisclair) for titles and the wordmark.
"""

import math
import os

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

G = 2                      # the chrome's pixel (screen px)
CUTS = (2, 1)              # a corner's steps, in G: 2 G off its first row, 1 G off the next (a 4 px stepped corner)
OUTLINE = (8, 6, 11, 255)  # the frames' ink

LIGHT = (255, 244, 230)    # bevel light (warm, like the knobs' rim light)
SHADE = (0, 0, 0)


def _alpha(c, a):
    return tuple(c[:3]) + (int(max(0, min(255, a))),)


def _mix(a, b, t):
    return tuple(int(round(a[k] + (b[k] - a[k]) * t)) for k in range(3)) + (int(round(a[3] + (b[3] - a[3]) * t)) if len(a) > 3 and len(b) > 3 else 255,)


def _stack(frames):
    w, h = frames[0].size
    out = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        out.paste(f, (0, i * h))
    return out


# ---------------------------------------------------------------------------------------------
# Masks: a stepped rectangle and its bands
# ---------------------------------------------------------------------------------------------
def corner_mask(w, h, cuts=CUTS, g=G):
    """The frame's shape: a rectangle with stepped corners (255 inside)."""
    m = Image.new("L", (w, h), 255)
    d = ImageDraw.Draw(m)
    for i, c in enumerate(cuts):
        y0, y1, cw = i * g, i * g + g - 1, c * g
        for xa, xb in ((0, cw - 1), (w - cw, w - 1)):
            d.rectangle([xa, y0, xb, y1], fill=0)
            d.rectangle([xa, h - 1 - y1, xb, h - 1 - y0], fill=0)
    return m


def _shift(mask, dx, dy):
    out = Image.new("L", mask.size, 0)
    out.paste(mask, (dx, dy))
    return out


def _erode(mask, n):
    w, h = mask.size
    pad = Image.new("L", (w + 2 * n, h + 2 * n), 0)
    pad.paste(mask, (n, n))
    for _ in range(n):
        pad = pad.filter(ImageFilter.MinFilter(3))
    return pad.crop((n, n, n + w, n + h))


def bands(mask, g=G, lip=1):
    """(inner, outline, top, left, bottom, right): the outline is the shape's outer g px; inside it, a band g px
    deep along each side (the bottom one lip * g: a raised key's depth)."""
    inner = _erode(mask, g)
    outline = ImageChops.subtract(mask, inner)
    top = ImageChops.subtract(inner, _shift(inner, 0, g))
    left = ImageChops.subtract(inner, _shift(inner, g, 0))
    bottom = ImageChops.subtract(inner, _shift(inner, 0, -g * lip))
    right = ImageChops.subtract(inner, _shift(inner, -g, 0))
    return inner, outline, top, left, bottom, right


def paint(img, mask, colour, at=(0, 0)):
    """Lay `colour` over `img` through `mask` (alpha-composited; the colour's alpha scales the mask)."""
    if colour[3] <= 0:
        return
    layer = Image.new("RGBA", mask.size, tuple(colour[:3]) + (0,))
    layer.putalpha(mask if colour[3] >= 255 else mask.point(lambda v, a=colour[3]: v * a // 255))
    img.alpha_composite(layer, at)


def rect_mask(size, box):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).rectangle(box, fill=255)
    return m


def _and(a, b):
    return ImageChops.multiply(a, b)


# ---------------------------------------------------------------------------------------------
# Frames
# ---------------------------------------------------------------------------------------------
PLATE_H = 40               # a panel's header plate: its title's band (the title box is rows 6..38)


def panel(bg, x, y, w, h, glass, plate=None):
    """A pixel window: the glass through the stepped shape, an ink outline, light along the top and left, shade
    along the bottom and right. plate = (fill, rule): the header plate under the title, a rule of the module's
    colour under it and a row of ink below that (an engraved line)."""
    m = corner_mask(w, h)
    bg.paste(glass, (x, y), m)
    layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    inner, outline, top, left, bottom, right = bands(m)
    if plate:
        fill, rule = plate
        paint(layer, _and(inner, rect_mask((w, h), [0, 0, w - 1, PLATE_H - 1])), fill)
        paint(layer, _and(inner, rect_mask((w, h), [0, PLATE_H, w - 1, PLATE_H + G - 1])), rule)
        paint(layer, _and(inner, rect_mask((w, h), [0, PLATE_H + G, w - 1, PLATE_H + 2 * G - 1])), _alpha(SHADE, 120))
    paint(layer, top, _alpha(LIGHT, 44))
    paint(layer, left, _alpha(LIGHT, 22))
    paint(layer, bottom, _alpha(SHADE, 130))
    paint(layer, right, _alpha(SHADE, 90))
    paint(layer, outline, OUTLINE)
    bg.alpha_composite(layer, (x, y))


def well(bg, x, y, w, h, fill):
    """A recessed pixel area (the live strip, a bar's bed): shade along its top and left, a light lip below."""
    m = corner_mask(w, h)
    paint(bg, m, fill, (x, y))
    layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    inner, outline, top, left, bottom, right = bands(m)
    paint(layer, top, _alpha(SHADE, 150))
    paint(layer, left, _alpha(SHADE, 90))
    paint(layer, bottom, _alpha(LIGHT, 22))
    paint(layer, outline, OUTLINE)
    bg.alpha_composite(layer, (x, y))
    lip = Image.new("RGBA", (w, G), (0, 0, 0, 0))     # the page's light catching the edge below the hole
    paint(lip, rect_mask((w, G), [2 * G, 0, w - 1 - 2 * G, G - 1]), _alpha(LIGHT, 30))
    bg.alpha_composite(lip, (x, y + h))


def sunk(bg, pic, rect):
    """A story window set into its panel: the picture through the stepped shape, a hard inner shadow along its
    top (2 G) and left (1 G), an ink outline and a light lip under it."""
    x, y, w, h = rect
    m = corner_mask(w, h)
    bg.paste(pic, (x, y), m)
    layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    inner, outline, top, left, bottom, right = bands(m)
    paint(layer, top, _alpha(SHADE, 150))
    paint(layer, ImageChops.subtract(_shift(top, 0, G), outline), _alpha(SHADE, 70))
    paint(layer, left, _alpha(SHADE, 80))
    paint(layer, outline, OUTLINE)
    bg.alpha_composite(layer, (x, y))
    lip = Image.new("RGBA", (w, G), (0, 0, 0, 0))
    paint(lip, rect_mask((w, G), [2 * G, 0, w - 1 - 2 * G, G - 1]), _alpha(LIGHT, 34))
    bg.alpha_composite(lip, (x, y + h))


def nameplate(bg, rect):
    """The wordmark's cream plate, as an 8-bit badge: flat enamel, a 2 G lip of darker cream along its bottom,
    a light row along its top, an ink outline and an engraved inner line."""
    x, y, w, h = rect
    sh = Image.new("RGBA", (w, h), (0, 0, 0, 0))       # its shadow: the plate's shape, 2 G down, in ink
    paint(sh, corner_mask(w, h), (0, 0, 0, 150))
    bg.alpha_composite(sh, (x, y + 2 * G))
    m = corner_mask(w, h)
    plate = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    inner, outline, top, left, bottom, right = bands(m, lip=2)
    paint(plate, inner, (246, 238, 220, 255))
    paint(plate, bottom, (214, 200, 172, 255))
    paint(plate, top, (255, 252, 244, 255))
    engraved = _erode(inner, 2 * G)
    paint(plate, ImageChops.subtract(engraved, _erode(engraved, G // 2 or 1)), (200, 184, 156, 255))
    paint(plate, outline, OUTLINE)
    bg.paste(plate, (x, y), m)


def dashed_vline(bg, x, y, h, colour):
    """A divider: 2 px dashes, 2 px apart."""
    d = ImageDraw.Draw(bg)
    for yy in range(y, y + h, 2 * G):
        d.rectangle([x, yy, x + G - 1, min(y + h - 1, yy + G - 1)], fill=colour)


# ---------------------------------------------------------------------------------------------
# Switches
# ---------------------------------------------------------------------------------------------
UNLIT_FACE = (255, 236, 214, 14)        # a raised key's face: warm, almost clear (its word is drawn under it)
UNLIT_EDGE = (80, 68, 92, 255)
NEUTRAL_EDGE = (238, 228, 206, 255)
NEUTRAL_FILL = (255, 240, 214, 46)
ARMED_EDGE = (130, 118, 140, 255)
LAMP_OFF = (98, 86, 110, 255)
LAMP = 10                                # a switch's lamp: 5 G square, its corners stepped


def lamp(img, cx, cy, state, accent, core=(255, 255, 255, 255)):
    """A square pixel lamp centred on (cx, cy). state: "off" (a dark lens with a glint), "on" (a white core in
    two stepped rings of the accent: a glow drawn in pixels, not blurred), "armed" (a hollow ring)."""
    x0, y0 = cx - LAMP // 2, cy - LAMP // 2
    if state == "on":
        for size, a in ((LAMP + 4 * G, 60), (LAMP + 2 * G, 150)):
            o = (size - LAMP) // 2
            paint(img, corner_mask(size, size, (2, 1) if size > LAMP + 2 * G else (1,)), _alpha(accent, a), (x0 - o, y0 - o))
        m = corner_mask(LAMP, LAMP, (1,))
        paint(img, m, core, (x0, y0))
        paint(img, rect_mask((LAMP, LAMP), [G, G, 2 * G - 1, 2 * G - 1]), (255, 255, 255, 255), (x0, y0))
    elif state == "armed":
        m = corner_mask(LAMP, LAMP, (1,))
        paint(img, ImageChops.subtract(m, _erode(m, G)), accent, (x0, y0))
    else:
        m = corner_mask(LAMP, LAMP, (1,))
        paint(img, m, LAMP_OFF, (x0, y0))
        paint(img, ImageChops.subtract(m, _shift(m, 0, -G)), _alpha(SHADE, 90), (x0, y0))
        paint(img, rect_mask((LAMP, LAMP), [G, G, 2 * G - 1, 2 * G - 1]), (255, 255, 255, 50), (x0, y0))


def button_fill(w, h, accent):
    """A lit switch's colour, laid UNDER its word (the word stays cream): the accent in four flat bands, light
    at the top (a pixel gradient), through the key's stepped shape."""
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    m = corner_mask(w, h)
    band = max(G, (h // 4) // G * G)
    for i in range(4):
        y0 = i * band
        y1 = h - 1 if i == 3 else y0 + band - 1
        paint(img, _and(m, rect_mask((w, h), [0, y0, w - 1, y1])), _alpha(accent, 116 - 14 * i))
    return img


def button(w, h, on, accent, accent_light, led=False, neutral=False, tone=None, fill=True):
    """art.button's 8-bit twin (same arguments). Off: a raised key (light top and left, a 2 G dark lip). On:
    pressed in (shade along its top and left, its edge colour along the bottom), the outline in the edge colour
    and the lamp lit. tone: "on" (accent), "monitor" (pass the magenta as accent), "neutral" (a plain selection,
    cream), "armed" (on, but its module is off: a grey outline and a hollow lamp)."""
    tone = tone or ("neutral" if neutral else "on")
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    m = corner_mask(w, h)
    if not on:
        inner, outline, top, left, bottom, right = bands(m, lip=2)
        paint(img, inner, UNLIT_FACE)
        paint(img, top, _alpha(LIGHT, 52))
        paint(img, left, _alpha(LIGHT, 26))
        paint(img, bottom, _alpha(SHADE, 140))
        paint(img, right, _alpha(SHADE, 90))
        paint(img, outline, UNLIT_EDGE)
    else:
        inner, outline, top, left, bottom, right = bands(m)
        if tone == "neutral":
            edge = NEUTRAL_EDGE
            if fill:          # a segment's choice has its fill under its word instead (critique 14: sel_fill)
                paint(img, inner, NEUTRAL_FILL)
        elif tone == "armed":
            edge = ARMED_EDGE
            paint(img, inner, (255, 240, 222, 14))
        else:
            edge = _mix(accent, (255, 255, 255, 255), 0.55) if tone == "monitor" else accent_light
            if fill:
                img.alpha_composite(button_fill(w, h, accent))
        if tone != "armed":
            paint(img, top, _alpha(SHADE, 130))
            paint(img, ImageChops.subtract(_shift(top, 0, G), outline), _alpha(SHADE, 50))
            paint(img, left, _alpha(SHADE, 80))
            paint(img, bottom, _alpha(edge, 70))
        paint(img, outline, edge)
    if led:
        state = "off" if not on else ("armed" if tone == "armed" else "on")
        lamp(img, 18, h // 2, state, ARMED_EDGE if tone == "armed" else accent,
             (255, 248, 238, 255) if tone == "neutral" else (255, 255, 255, 255))
    return img


PUSH_CUTS = (3, 2, 1)     # a momentary key's corners: rounder than a switch's or a segment's (critique 14: RANDOMIZE | BACK
PUSH_LIP = 4              # read as a two-way segment), and a deeper lip: a key cap you press, not a choice you make


def push_button(w, h, pressed, accent, accent_light, part="all"):
    """A momentary key: raised (a plum face and a 2 G lip), and pressed in and lit while held. part (at rest):
    "face" = the face and lip, drawn into the page under the key's word; "edge" = the outline and the light."""
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    m = corner_mask(w, h, PUSH_CUTS)
    if pressed:
        return button(w, h, True, accent, accent_light, fill=True)
    inner, outline, top, left, bottom, right = bands(m, lip=PUSH_LIP)
    if part != "edge":
        paint(img, inner, (150, 128, 170, 60))
        paint(img, bottom, (8, 7, 6, 170))
    if part == "face":
        return img
    paint(img, top, _alpha(LIGHT, 110))
    paint(img, left, _alpha(LIGHT, 40))
    paint(img, outline, (120, 106, 132, 255))
    return img


# ---------------------------------------------------------------------------------------------
# Meters: LED blocks
# ---------------------------------------------------------------------------------------------
LED_BED = (13, 10, 17, 255)
LED_OFF = (34, 28, 42, 255)            # an unlit block of a cool colour: plum (turned to the family's grey with the rest)
LED_OFF_WARM = (30, 26, 28, 255)       # of a warm one (the magenta past 0 dB): neutral, so a plum-magenta blend never
                                       # lands in the band a family's colour turn moves (it went olive in Calcinator)


def led_slots(w, block, gap, margin=G):
    """(x0, x1) of each block across w px, centred."""
    pitch = block + gap
    n = (w - 2 * margin + gap) // pitch
    used = n * pitch - gap
    x0 = (w - used) // 2
    return [(x0 + k * pitch, x0 + k * pitch + block - 1) for k in range(n)]


def led(d, x0, y0, x1, y1, colour, lit):
    """One block: lit, its colour with a light top row and a dark bottom row (a lens); unlit, the bed's grey
    with a trace of its colour (a real LED's tint when off)."""
    if lit:
        d.rectangle([x0, y0, x1, y1], fill=colour)
        d.rectangle([x0, y0, x1, y0 + G - 1], fill=_mix(colour, (255, 255, 255, 255), 0.38))
        d.rectangle([x0, y1 - G + 1, x1, y1], fill=_mix(colour, (0, 0, 0, 255), 0.32))
    else:
        c = _mix(LED_OFF if colour[2] >= colour[0] else LED_OFF_WARM, colour, 0.14)
        d.rectangle([x0, y0, x1, y1], fill=c)
        d.rectangle([x0, y0, x1, y0 + G - 1], fill=_mix(c, (255, 255, 255, 255), 0.06))


def ramp(colours, t):
    """A colour along 2 or 3 stops."""
    if len(colours) == 2:
        return _mix(colours[0], colours[1], t)
    if t <= 0.5:
        return _mix(colours[0], colours[1], t / 0.5)
    return _mix(colours[1], colours[2], (t - 0.5) / 0.5)


def hot_ramp(colours):
    """A level meter's stops: its two colours, then cream-hot at the top (the last blocks before 0 dB)."""
    return (colours[0], colours[1], _mix(colours[1], (255, 240, 236, 255), 0.62))


def block_geometry(w, h):
    """(block, gap) for a bar w x h: wide bars get 8 px blocks, narrow ones 4 px."""
    return (8, G) if w >= 200 else (4, G)


def level_bar_strip(w, h, frames, colours, segment=6, over=None, hot=True):
    """art.level_bar_strip's 8-bit twin: whole LED blocks light from the left (frame 0: none). colours = (low,
    high): the blocks ramp from one to the other, a level meter's top blocks running hot (hot=True); over =
    (fraction, colour): blocks past the fraction light in that colour, and a tick marks it on the bed."""
    block, gap = block_geometry(w, h)
    slots = led_slots(w, block, gap)
    n = len(slots)
    y0, y1 = G, h - 1 - G
    stops = hot_ramp(colours) if hot and not over else colours
    cols = []
    for k, (x0, x1) in enumerate(slots):
        if over and x0 >= over[0] * (w - 1):
            cols.append(over[1])
        else:
            cols.append(ramp(stops, k / max(1, n - 1)))
    bed = Image.new("RGBA", (w, h), LED_BED)
    d = ImageDraw.Draw(bed)
    for (x0, x1), c in zip(slots, cols):
        led(d, x0, y0, x1, y1, c, False)
    if over:
        ox = int(round(over[0] * (w - 1)))
        ox -= ox % G
        d.rectangle([ox - G, 0, ox - 1, h - 1], fill=(128, 116, 140, 255))
    out = []
    for i in range(frames):
        lit_n = int(round(i / (frames - 1.0) * n))
        f = bed.copy()
        df = ImageDraw.Draw(f)
        for k in range(lit_n):
            x0, x1 = slots[k]
            led(df, x0, y0, x1, y1, cols[k], True)
        out.append(f)
    return _stack(out)


def io_meter_images(w, h, zero_frac, stops):
    """The MPC Meter widget's two images as LED blocks: the bed (unlit blocks, the ones past 0 dB tinted hot,
    a tick at 0 dB) and every block lit (the widget shows the lit image up to the level)."""
    block, gap = 4, G
    slots = led_slots(w, block, gap, margin=0)
    zx = zero_frac * (w - 1)

    def colour_at(x):
        f = x / float(w - 1)
        for (a, ca), (b, cb) in zip(stops, stops[1:]):
            if a <= f <= b:
                return _mix(ca, cb, (f - a) / max(1e-6, b - a))
        return stops[-1][1]
    off = Image.new("RGBA", (w, h), (24, 19, 30, 255))
    lit = Image.new("RGBA", (w, h), (24, 19, 30, 255))
    do, dl = ImageDraw.Draw(off), ImageDraw.Draw(lit)
    for x0, x1 in slots:
        c = colour_at((x0 + x1) / 2.0)
        led(do, x0, 0, x1, h - 1, c, False)
        led(dl, x0, 0, x1, h - 1, c, True)
    zgap = min(slots, key=lambda s: abs(s[0] - zx))[0] - G     # the gap before the first block past 0 dB
    for img in (off, lit):
        ImageDraw.Draw(img).rectangle([zgap, 0, zgap + G - 1, h - 1], fill=(150, 138, 160, 255) if img is off else (18, 13, 24, 255))
    return off, lit


def repeats_strip(w, h, frames, accent, accent_light, trim_db=-12.0, floor_db=-48.0, count=10):
    """art.repeats_strip's 8-bit twin: the dry hit and its echoes as columns of LED blocks (each next echo lower
    by the feedback), every column's top block the brightest; unlit blocks stay faintly in place."""
    import math
    block_h, gap = 4, G
    rows = (h - 2 * G) // (block_h + gap)
    step = (w - 8) / float(count)
    cw = max(2 * G, int(step * 0.5) // G * G)
    base_y = h - 1 - G
    out = []
    grey = (110, 104, 116, 255)
    for i in range(frames):
        fb = i / (frames - 1.0)
        f = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(f)
        d.rectangle([2, h - G, w - 3, h - 1], fill=(44, 40, 50, 255))
        for k in range(count):
            x = int(round(4 + k * step)) // G * G
            if k == 0:
                frac = 1.0
            elif k > 1 and fb <= 0.0:
                frac = 0.0
            else:
                db = trim_db + (20.0 * math.log10(fb) * (k - 1) if k > 1 else 0.0)
                frac = max(0.0, (db - floor_db) / (0.0 - floor_db))
            n_lit = int(round(frac * rows))
            for r in range(rows):
                y1 = base_y - G - r * (block_h + gap)
                y0 = y1 - block_h + 1
                if r < n_lit:
                    if k == 0:
                        c = grey
                    else:
                        c = accent_light if r == n_lit - 1 else _mix(accent, accent_light, 0.25 * r / max(1, rows - 1))
                    d.rectangle([x, y0, x + cw - 1, y1], fill=c)
                    d.rectangle([x, y0, x + cw - 1, y0 + G - 1], fill=_mix(c, (255, 255, 255, 255), 0.35))
                else:
                    d.rectangle([x, y0, x + cw - 1, y1], fill=(255, 255, 255, 12))
        out.append(f)
    return _stack(out)


# ---------------------------------------------------------------------------------------------
# Type
# ---------------------------------------------------------------------------------------------
FONT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fonts")
FACES = {                      # role -> (file, size: a whole multiple of the face's 8 px em, so every font pixel is G or 3 px)
    "caption": ("Silkscreen-Regular.ttf", 16),
    "word": ("Silkscreen-Bold.ttf", 16),
    "title": ("PressStart2P-Regular.ttf", 16),
    "mark": ("PressStart2P-Regular.ttf", 24),
}
FALLBACK = {"mark": "title", "title": "word", "word": "caption", "caption": None}
_FONTS, _NOTDEF = {}, {}


def face(role):
    if role not in _FONTS:
        f, size = FACES[role]
        _FONTS[role] = ImageFont.truetype(os.path.join(FONT_DIR, f), size)
    return _FONTS[role]


def _glyph(font, c):
    im = Image.new("L", (40, 40), 0)
    ImageDraw.Draw(im).text((4, 4), c, font=font, fill=255)
    return im.tobytes()


def covers(role, text):
    """Does the face draw every character (not its .notdef box)?"""
    font = face(role)
    if role not in _NOTDEF:
        _NOTDEF[role] = _glyph(font, "￿")
    return all(c == " " or _glyph(font, c) != _NOTDEF[role] for c in set(text))


def role_for(text, em, style):
    """The pixel face for a baked text, or None for Titillium: numbers (a scale's -60, 0 dB, +12) stay Titillium like
    the live values beside them; words take a face by size: the wordmark, titles and the page row, captions and
    switch words (Silkscreen), dark-on-colour tags (Silkscreen Bold)."""
    if not any(c.isalpha() for c in text):
        return None
    if text != text.upper():   # Silkscreen draws lower case as capitals: "12 dB", "50 Hz", "3 kHz" keep their units'
        return None            # case in Titillium (device check 2026-11-30: SLOPE read "12 DB")
    if em < 16 and (text.lstrip()[:1].isdigit() or text.lstrip()[:1] in "+-−×"):   # a scale or a number ("0 dB",
        return None                                                                    # "+12"); "SLAP MUTE +1" is words
    if em >= 26:
        return "mark"
    if em >= 18:
        return "title"
    if style == "Bold":        # (Silkscreen's bold closes up at 16 px: WOW turned to blobs; it is kept for dark-on-colour tags)
        return "word"
    return "caption"


def pick(text, em, style, width=None):
    """The face to draw `text` in: its role's, or the next smaller one that covers its characters and fits
    `width`; None (Titillium) when none does."""
    role = role_for(text, em, style)
    while role:
        if covers(role, text) and (width is None or fits(role, text, width)):
            return role
        role = FALLBACK[role]
    return None


def fits(role, text, width):
    """Does `text` fit `width` in the role's face, with the tighter separator if it needs it?"""
    return measure(role, text, sep_for(role, text, width)) <= width


SEP = {"title": 24, "mark": 36}   # " · " in Press Start 2P: its own spaces are a whole cell each (48 px at 16); a dot
                                  # of 2 font px with 10 px either side instead ("COMP · AUTO FADE" fits a title box)
SEP_TIGHT = {"title": 16}         # 6 px either side, for a title that is a cell too long ("DISTORT · CONSOLE",
                                  # "POST EQ · SHELVES", "RATIO · SIDECHAIN": device check 2026-11-30)


def _parts(role, text):
    return text.split(" · ") if role in SEP and " · " in text else [text]


def sep_for(role, text, width=None):
    """The separator's width: the usual one, or the tighter one when that is what makes `text` fit."""
    sep = SEP.get(role, 0)
    if width is not None and role in SEP_TIGHT and measure(role, text, sep) > width:
        return SEP_TIGHT[role]
    return sep


def measure(role, text, sep=None):
    parts = _parts(role, text)
    return sum(face(role).getlength(p) for p in parts) + (SEP.get(role, 0) if sep is None else sep) * (len(parts) - 1)


def draw(draw_obj, role, text, box, fill, just):
    """One line in a pixel face, on whole pixels and without smoothing: centred on its capitals' height."""
    x, y, w, h = box
    font = face(role)
    sep = sep_for(role, text, w + 0.5)
    width = measure(role, text, sep)
    if "horizontallyCentred" in just:
        tx = x + (w - width) / 2.0
    elif just.startswith("right"):
        tx = x + w - width
    else:
        tx = x
    l, t, r, b = font.getbbox("H")
    # half up, never round(): Python rounds a half to even, so a word centred in a key at x 169 landed 1 px from the same
    # word centred in its own image at x 0 (critique 15: a chosen segment's cream word over its muted twin, a pink fringe)
    ty = int(math.floor(y + (h - (b - t)) / 2.0 - t + 0.5))
    tx = int(math.floor(tx + 0.5))
    mode = draw_obj.fontmode
    draw_obj.fontmode = "1"
    parts = _parts(role, text)
    dot = FACES[role][1] // 8 * 2           # 2 font px
    for i, part in enumerate(parts):
        if i:
            cx, cy = tx + sep // 2, ty + (t + b) // 2
            draw_obj.rectangle([cx - dot // 2, cy - dot // 2, cx - dot // 2 + dot - 1, cy - dot // 2 + dot - 1], fill=fill)
            tx += sep
        draw_obj.text((tx, ty), part, font=font, fill=fill)
        tx += int(round(font.getlength(part)))
    draw_obj.fontmode = mode


def armed(w, h, edge, lamp_colour, led=True):
    """A switch that is on while its module is off: its outline in `edge` (cream as seen under the module's
    cover), not pressed, and a hollow lamp in `lamp_colour` (the plugin's dimmed accent): set, waiting."""
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    m = corner_mask(w, h)
    inner, outline, top, left, bottom, right = bands(m)
    paint(img, inner, (255, 240, 222, 14))
    paint(img, outline, edge)
    if led:
        lamp(img, 18, h // 2, "armed", lamp_colour)
    return img


def punch_slots(w, h):
    """A bipolar meter's blocks, outward from its centre line: (left, right), nearest the centre first."""
    block, gap = block_geometry(w, h)
    pitch = block + gap
    c = w // 2
    n = (c - 2 * G) // pitch
    right = [(c + G + k * pitch, c + G + k * pitch + block - 1) for k in range(n)]
    left = [(c - G - k * pitch - block, c - G - k * pitch - 1) for k in range(n)]
    return left, right


def punch_meter_strip(w, h, frames, range_db, shown_db, boost, cut):
    """art.punch_meter_strip's 8-bit twin: frame i is -range_db + 2 * range_db * i / (frames - 1) dB; whole blocks
    light from the centre line out to the value (boost right, cut left), pinned at +-shown_db."""
    left, right = punch_slots(w, h)
    n = len(right)
    y0, y1 = G, h - 1 - G
    bed = Image.new("RGBA", (w, h), LED_BED)
    d = ImageDraw.Draw(bed)
    for k in range(n):
        t = k / max(1, n - 1)
        led(d, right[k][0], y0, right[k][1], y1, _mix(boost[0], boost[1], t), False)
        led(d, left[k][0], y0, left[k][1], y1, _mix(cut[0], cut[1], t), False)
    out = []
    for i in range(frames):
        db = -range_db + 2.0 * range_db * i / (frames - 1.0)
        shown = max(-shown_db, min(shown_db, db))
        lit_n = int(round(abs(shown) / shown_db * n))
        f = bed.copy()
        df = ImageDraw.Draw(f)
        side, cols = (right, boost) if shown > 0 else (left, cut)
        for k in range(lit_n):
            led(df, side[k][0], y0, side[k][1], y1, _mix(cols[0], cols[1], k / max(1, n - 1)), True)
        df.rectangle([w // 2 - G // 2, 0, w // 2 - G // 2 + G - 1, h - 1], fill=(240, 232, 216, 255))
        out.append(f)
    return _stack(out)


def punch_hold_strip(w, h, frames, range_db, shown_db):
    """The held value: a cream bar, G wide, at the outer edge of its block."""
    left, right = punch_slots(w, h)
    n = len(right)
    out = []
    for i in range(frames):
        db = -range_db + 2.0 * range_db * i / (frames - 1.0)
        shown = max(-shown_db, min(shown_db, db))
        f = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        m = int(round(abs(shown) / shown_db * n))
        if m > 0:
            x = right[m - 1][1] + 1 if shown > 0 else left[m - 1][0] - G
            ImageDraw.Draw(f).rectangle([x, 0, x + G - 1, h - 1], fill=(255, 255, 255, 255))
        out.append(f)
    return _stack(out)

"""ornaments.py - the Auxiox skins' drawn marks (Pillow only): module emblems and control glyphs.

Emblems: one line drawing per module (SHAPER, COMP, ...), in one stroke weight, used where a
module needs a face without words: its blocks in the MAIN signal chain, the art windows that fill a
panel's empty slots, and the module rows on Patina's MAIN page.

Glyphs: a small live drawing beside a small knob's value that shows what the control does to the
sound (a decay that lengthens, a high-pass corner that moves, a transfer curve that bends). Each is
a film strip of GLYPH_FRAMES frames bound to the knob's own parameter, so it moves with the knob.
The drawing is cream; the part that the value sets is in the knob-arc violet (the Signal rule:
violet marks what is on or measured).

Every function returns a Pillow RGBA image at its final pixel size; shapes are drawn SS times
larger and scaled down.
"""

import math

from PIL import Image, ImageDraw

SS = 4
OFF_DIM = False            # the suite (skin_kit.use_pixel_look): a filter glyph at Off draws its flat line dim
GLYPH_FRAMES = 33          # value steps of 1/32
GLYPH_SIZE = (70, 36)


def _mix(a, b, t):
    return tuple(int(round(a[k] + (b[k] - a[k]) * t)) for k in range(len(a)))


def _a(c, alpha):
    return (c[0], c[1], c[2], int(alpha))


def _canvas(w, h):
    return Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))


def _down(img, w, h):
    return img.resize((w, h), Image.LANCZOS)


def _stack(frames):
    w, h = frames[0].size
    strip = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        strip.paste(f, (0, i * h))
    return strip


# ---------------------------------------------------------------------------------------------
# Emblems
# ---------------------------------------------------------------------------------------------
# Athanor's lines came from ECHO; SLAP, DELAY and PLATE have their own drawings since critique 8 (2026-11-29)
EMBLEM_ALIAS = {"ROOM": "ECHO"}


def emblem(name, size, ink, accent, weight=0.07):
    """The module's mark, `size` px square: `ink` lines (cream, or grey when off) with `accent`
    (the module's colour) on the one part that names it. Unknown names draw nothing."""
    S = size * SS
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    lw = max(SS, int(round(S * weight)))

    def P(x, y):
        return (x * S, y * S)

    def line(pts, col=ink, width=lw):
        d.line([P(*p) for p in pts], fill=col, width=width, joint="curve")
        for p in (pts[0], pts[-1]):            # round caps
            cx, cy = P(*p)
            r = width / 2.0
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=col)

    def circle(cx, cy, r, outline=ink, fill=None, width=lw):
        d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], outline=outline, fill=fill, width=width)

    n = name.upper()
    n = EMBLEM_ALIAS.get(n, n)      # the suite's split modules borrow a drawing until they get their own
    if n == "SHAPER":                       # a transient: flat, a sharp rise, a long decay
        pts = [(0.08, 0.74), (0.28, 0.74), (0.31, 0.18)]
        pts += [(0.31 + 0.6 * t, 0.18 + 0.56 * (1 - math.exp(-4.0 * t)) / (1 - math.exp(-4.0))) for t in
                [i / 24.0 for i in range(1, 25)]]
        fill = [(0.31, 0.74)] + pts[2:] + [(0.91, 0.74)]
        d.polygon([P(*p) for p in fill], fill=_a(accent, 150))
        line(pts)
        line([(0.08, 0.86), (0.92, 0.86)], width=max(SS, lw // 2))
    elif n == "COMP":                       # a VU meter: scale arc, the accent over-range, the needle
        cx, cy, r = 0.5, 0.78, 0.40
        d.arc([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], 210, 300, fill=ink, width=lw)
        d.arc([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], 300, 330, fill=accent, width=lw)
        for deg in (215, 240, 265, 290, 315):
            a = math.radians(deg)
            line([(cx + math.cos(a) * (r - 0.1), cy + math.sin(a) * (r - 0.1)),
                  (cx + math.cos(a) * (r - 0.04), cy + math.sin(a) * (r - 0.04))], width=max(SS, lw // 2))
        a = math.radians(282)
        line([(cx, cy), (cx + math.cos(a) * (r + 0.02), cy + math.sin(a) * (r + 0.02))])
        circle(cx, cy, 0.06, outline=ink, fill=ink)
    elif n in ("HARMONICS",):               # a harmonic series: the fundamental and its overtones
        xs = [0.18, 0.34, 0.50, 0.66, 0.82]
        hs = [0.62, 0.44, 0.32, 0.24, 0.17]
        for i, (x, hh) in enumerate(zip(xs, hs)):
            line([(x, 0.82), (x, 0.82 - hh)], col=accent if i == 0 else ink)
            circle(x, 0.82 - hh, 0.045, outline=accent if i == 0 else ink, fill=accent if i == 0 else ink, width=1)
    elif n == "OUTS":                       # a converter's stepped sine over the smooth one
        smooth = [(0.08 + 0.84 * t, 0.5 - 0.3 * math.sin(2 * math.pi * t)) for t in [i / 40.0 for i in range(41)]]
        line(smooth, col=_a(accent, 255), width=max(SS, lw // 2))
        steps = []
        for i in range(10):
            t0, t1 = i / 10.0, (i + 1) / 10.0
            y = 0.5 - 0.3 * math.sin(2 * math.pi * (t0 + 0.05))
            steps += [(0.08 + 0.84 * t0, y), (0.08 + 0.84 * t1, y)]
        line(steps)
    elif n == "ECHO":                       # one hit and two copies of it, the same height, fading
        for i, x0 in enumerate((0.08, 0.38, 0.68)):
            top = 0.22
            pts = [(x0, 0.82), (x0 + 0.02, top)]
            pts += [(x0 + 0.02 + 0.22 * t, top + (0.82 - top) * (1 - math.exp(-3.5 * t)) / (1 - math.exp(-3.5)))
                    for t in [k / 12.0 for k in range(1, 13)]]
            if i == 0:
                d.polygon([P(*p) for p in pts + [(x0 + 0.24, 0.82)]], fill=_a(accent, 170))
            line(pts, col=_a(ink, (255, 150, 80)[i]))
        line([(0.05, 0.9), (0.95, 0.9)], width=max(SS, lw // 2))
    elif n == "SLAP":                       # a hit and one quick copy of it, then nothing: slapback
        for i, (x0, top) in enumerate(((0.1, 0.18), (0.4, 0.42))):
            pts = [(x0, 0.82), (x0 + 0.02, top)]
            pts += [(x0 + 0.02 + 0.2 * t, top + (0.82 - top) * (1 - math.exp(-4.0 * t)) / (1 - math.exp(-4.0)))
                    for t in [k / 12.0 for k in range(1, 13)]]
            if i == 0:
                d.polygon([P(*p) for p in pts + [(x0 + 0.22, 0.82)]], fill=_a(accent, 170))
            line(pts, col=_a(ink, (255, 190)[i]))
        line([(0.68, 0.82), (0.92, 0.82)], width=max(SS, lw // 2))
        line([(0.05, 0.9), (0.95, 0.9)], width=max(SS, lw // 2))
    elif n == "DELAY":                      # a hit and its repeats, left and right in turn, dying away: ping-pong
        line([(0.06, 0.5), (0.94, 0.5)], width=max(SS, lw // 2))
        for i, x in enumerate((0.14, 0.32, 0.5, 0.68, 0.86)):
            hh = 0.36 * (0.72 ** i)
            y1 = 0.5 - hh if i % 2 == 0 else 0.5 + hh
            line([(x, 0.5), (x, y1)], col=accent if i == 0 else _a(ink, int(255 - 30 * i)))
            circle(x, y1, 0.04, outline=accent if i == 0 else ink, fill=accent if i == 0 else ink, width=1)
    elif n == "PLATE":                      # a hanging plate and its dense, smooth tail
        d.polygon([P(0.12, 0.12), P(0.46, 0.18), P(0.46, 0.5), P(0.12, 0.44)], outline=accent, fill=_a(accent, 90))
        line([(0.12, 0.12), (0.46, 0.18), (0.46, 0.5), (0.12, 0.44), (0.12, 0.12)], col=accent, width=max(SS, lw // 2))
        tail = [(0.52 + 0.4 * t, 0.86 - 0.62 * math.exp(-3.2 * t)) for t in [k / 24.0 for k in range(25)]]
        d.polygon([P(*p) for p in [(0.52, 0.86)] + tail + [(0.92, 0.86)]], fill=_a(ink, 60))
        line([(0.52, 0.86), (0.52, 0.24)] + tail)
        for k in range(1, 6):                 # the tail's density: many reflections
            x = 0.52 + 0.4 * k / 6.0
            line([(x, 0.86), (x, 0.86 - 0.62 * math.exp(-3.2 * k / 6.0))], width=max(SS, lw // 3))
        line([(0.06, 0.9), (0.94, 0.9)], width=max(SS, lw // 2))
    elif n == "FILTER":                     # a low-pass with its resonance peak
        pts = []
        for i in range(41):
            x = i / 40.0
            f = 10 ** (x * 2.0 - 1.4)            # cutoff at x ~ 0.7
            mag = 1.0 / math.sqrt((1 - f * f) ** 2 + (f / 1.6) ** 2)
            db = max(-24.0, 20 * math.log10(mag))
            pts.append((0.08 + 0.84 * x, 0.5 - db / 24.0 * 0.38))
        line(pts)
        peak = max(pts, key=lambda p: -p[1])
        circle(peak[0], peak[1], 0.055, outline=accent, fill=accent, width=1)
    elif n == "CONSOLE":                    # three channel faders at different levels
        for x, y in ((0.26, 0.38), (0.5, 0.6), (0.74, 0.3)):
            line([(x, 0.14), (x, 0.86)], width=max(SS, lw // 2))
            d.rounded_rectangle([(x - 0.09) * S, (y - 0.06) * S, (x + 0.09) * S, (y + 0.06) * S], int(0.02 * S),
                                fill=accent if x == 0.5 else ink)
    elif n == "DISTORT":                    # a sine clipped flat
        pts = [(0.08 + 0.84 * t, 0.5 - max(-0.2, min(0.2, 0.36 * math.sin(2 * math.pi * t)))) for t in
               [i / 60.0 for i in range(61)]]
        for y in (0.3, 0.7):
            line([(0.08, y), (0.92, y)], col=accent, width=max(SS, lw // 2))
        line(pts)
    elif n == "TAPE":                       # two reels and the tape between them
        for cx in (0.28, 0.72):
            circle(cx, 0.42, 0.19)
            circle(cx, 0.42, 0.045, outline=accent, fill=accent, width=1)
        line([(0.28, 0.61), (0.42, 0.8), (0.58, 0.8), (0.72, 0.61)])
        d.rectangle([0.45 * S, 0.76 * S, 0.55 * S, 0.88 * S], fill=accent)
    elif n == "ENHANCE":                    # the spectrum split into bands, one lifted
        centres = [0.2, 0.4, 0.6, 0.8]
        for i, c in enumerate(centres):
            gain = 0.62 if i == 2 else 0.36
            pts = [(0.06 + 0.88 * t, 0.84 - gain * math.exp(-(((0.06 + 0.88 * t) - c) / 0.085) ** 2))
                   for t in [k / 40.0 for k in range(41)]]
            if i == 2:
                d.polygon([P(*p) for p in pts], fill=_a(accent, 170))
            line(pts, col=accent if i == 2 else ink, width=lw if i == 2 else max(SS, int(lw * 0.7)))
        line([(0.06, 0.88), (0.94, 0.88)], width=max(SS, lw // 2))
    elif n == "EQ":                         # an EQ curve: a low cut, a lifted bell, a high shelf
        pts = []
        for i in range(61):
            x = i / 60.0
            y = 0.62
            y += 0.22 * math.exp(-((x - 0.04) / 0.07) ** 2)                 # the low cut's roll-off
            y -= 0.26 * math.exp(-((x - 0.5) / 0.11) ** 2)                  # the lifted bell
            y -= 0.12 / (1.0 + math.exp(-(x - 0.8) / 0.04))                 # the high shelf
            pts.append((0.08 + 0.84 * x, y))
        bump = [p for p in pts if 0.3 <= (p[0] - 0.08) / 0.84 <= 0.7]
        d.polygon([P(*p) for p in bump + [(bump[-1][0], 0.62), (bump[0][0], 0.62)]], fill=_a(accent, 150))
        line(pts)
        line([(0.08, 0.86), (0.92, 0.86)], width=max(SS, lw // 2))
    elif n == "LIMIT":                      # peaks of different heights pressed under one ceiling
        line([(0.08, 0.24), (0.92, 0.24)], col=accent, width=max(SS, lw // 2))
        for x, h in ((0.2, 0.5), (0.36, 0.6), (0.52, 0.6), (0.68, 0.42), (0.84, 0.6)):
            line([(x, 0.84), (x, 0.84 - h)])
        line([(0.08, 0.84), (0.92, 0.84)], width=max(SS, lw // 2))
    elif n == "VINYL":                      # a record, its label and the tonearm
        circle(0.44, 0.54, 0.36)
        circle(0.44, 0.54, 0.23, width=max(SS, lw // 2))
        circle(0.44, 0.54, 0.12, outline=accent, fill=accent, width=1)
        line([(0.9, 0.1), (0.86, 0.46), (0.62, 0.66)])
        circle(0.9, 0.1, 0.05, outline=ink, fill=ink, width=1)
    return _down(img, size, size)


# ---------------------------------------------------------------------------------------------
# The record label of the PLATTER page's deck (2026-11-28, critique 5): a film strip bound to the
# platter speed read-out. Frame 0 (stopped): the label's print is sharp. As the speed rises the print
# smears around the spindle, until at full speed it is a set of rings: spinning, at a glance.
# ---------------------------------------------------------------------------------------------
def record_label_print(size, word, font_path):
    """The label's print as a coverage mask (L, SS x size): `word` across the top, a bar and a dot below
    (asymmetric, so a spin shows)."""
    from PIL import ImageFont
    S = size * SS
    mask = Image.new("L", (S, S), 0)
    d = ImageDraw.Draw(mask)
    c = S / 2.0
    f = ImageFont.truetype(font_path, int(S * 0.13))
    track = S * 0.13 * 0.12
    width = sum(f.getlength(ch) for ch in word) + track * (len(word) - 1)
    x = c - width / 2.0
    for ch in word:
        d.text((x, S * 0.30), ch, font=f, fill=255, anchor="lm")
        x += f.getlength(ch) + track
    d.rounded_rectangle([c - S * 0.24, S * 0.66, c + S * 0.06, S * 0.70], S * 0.02, fill=255)
    d.ellipse([c + S * 0.14, S * 0.64, c + S * 0.22, S * 0.72], fill=255)
    return mask


def record_label_strip(size, frames, paper, ring, ink, word, font_path, spindle=(214, 206, 190, 255)):
    """`frames` frames, speed 0..1. Stopped: the print is sharp. Turning: the print at its place plus a
    trail behind it that fades over speed x 300 degrees, so a faster platter draws a longer trail and
    full speed reads as rings."""
    from PIL import ImageChops
    S = size * SS
    c = S / 2.0
    printed = record_label_print(size, word, font_path)
    disc = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    dd = ImageDraw.Draw(disc)
    dd.ellipse([0, 0, S - 1, S - 1], fill=_a(paper, 255))
    dd.ellipse([S * 0.07, S * 0.07, S * 0.93, S * 0.93], outline=_a(ring, 255), width=int(S * 0.018))
    out = []
    for i in range(frames):
        speed = i / (frames - 1.0)
        cover = printed
        if speed > 0.0:
            n = int(round(4 + 56 * speed))
            span = 300.0 * speed
            for k in range(1, n):
                t = k / (n - 1.0)
                trail = printed.rotate(span * t, resample=Image.BICUBIC, center=(c, c))
                cover = ImageChops.lighter(cover, trail.point(lambda v, w=(1.0 - t) ** 1.1: int(v * w)))   # full strength (critique 6)
        frame = disc.copy()
        layer = Image.new("RGBA", (S, S), _a(ink, 0))
        layer.putalpha(cover)
        frame.alpha_composite(layer)
        d = ImageDraw.Draw(frame)
        r = S * 0.045
        d.ellipse([c - r * 1.9, c - r * 1.9, c + r * 1.9, c + r * 1.9], fill=(24, 20, 28, 255))
        d.ellipse([c - r, c - r, c + r, c + r], fill=spindle)
        out.append(_down(frame, size, size))
    return _stack(out)


# ---------------------------------------------------------------------------------------------
# Glyphs: one drawing per kind, frame = the control's value 0..1
# ---------------------------------------------------------------------------------------------
def _db_curve(fn, w, h, pad):
    """Points of a frequency response fn(x 0..1) -> dB (0 at the middle line, +-12 dB = half height)."""
    pts = []
    for i in range(61):
        x = i / 60.0
        db = max(-12.0, min(12.0, fn(x)))
        pts.append((pad + x * (w - 2 * pad), h / 2.0 - db / 12.0 * (h / 2.0 - pad)))
    return pts


def _hp_db(x, fc, order=2):
    f = 10 ** ((x - fc) * 2.2)
    return 10 * order * math.log10(f ** 2 / (1 + f ** 2)) if f > 0 else -24.0


def glyph_frame(kind, v, w, h, line, lit, dim):
    """One frame of a glyph at value v (0..1)."""
    S = SS
    W, H = w * S, h * S
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    pad = 3 * S
    lw = int(1.6 * S)

    def poly(pts, col, width=lw):
        d.line(pts, fill=col, width=width, joint="curve")

    def base_line():
        d.line([(pad, H / 2.0), (W - pad, H / 2.0)], fill=dim, width=S)

    v = max(0.0, min(1.0, v))
    if kind == "level":                     # a gain wedge filled to the value (a setting, not a meter)
        x0, x1, yb = pad, W - pad, H - pad
        top = pad + S
        wedge = [(x0, yb), (x1, yb), (x1, top)]
        d.polygon(wedge, fill=_a(dim, 110))
        if v > 0.004:
            xv = x0 + v * (x1 - x0)
            yv = yb - (yb - top) * v
            d.polygon([(x0, yb), (xv, yb), (xv, yv)], fill=_a(lit, 150))
            d.line([(x0, yb), (xv, yv)], fill=lit, width=lw)
            d.line([(xv, yb), (xv, yv - 2 * S)], fill=line, width=int(1.4 * S))   # the setting's mark
        d.line([(x0, yb), (x1, top)], fill=_a(line, 120), width=S)
    elif kind == "mix":                     # the dry wave fades as the wet one grows
        for amp, col, ph in ((1 - v, line, 0.0), (v, lit, 0.5)):
            if amp < 0.02:
                continue
            pts = [(pad + t * (W - 2 * pad), H / 2.0 - amp * (H / 2.0 - pad) * math.sin(2 * math.pi * (2 * t + ph)))
                   for t in [i / 60.0 for i in range(61)]]
            poly(pts, col)
        if v < 0.02 or v > 0.98:
            base_line()
    elif kind == "blend":                   # a crossfader: the dry line falls as the wet line rises, filled to the value
        x0, x1, top, yb = pad, W - pad, pad + S, H - pad
        d.line([(x0, top), (x1, yb)], fill=_a(line, 150), width=S)               # dry
        d.line([(x0, yb), (x1, top)], fill=_a(dim, 200), width=S)                # wet, its full course
        xv = x0 + v * (x1 - x0)
        if v > 0.004:
            yv = yb - (yb - top) * v
            d.polygon([(x0, yb), (xv, yv), (xv, yb)], fill=_a(lit, 120))
            d.line([(x0, yb), (xv, yv)], fill=lit, width=lw)
        d.line([(xv, top - S), (xv, yb)], fill=line, width=int(1.4 * S))          # the setting's mark
    elif kind in ("decay", "rise"):         # an envelope whose time constant follows the value
        tau = 0.04 + 0.9 * v ** 1.3
        pts = []
        for i in range(61):
            t = i / 60.0
            y = math.exp(-t / tau) if kind == "decay" else 1 - math.exp(-t / tau)
            pts.append((pad + t * (W - 2 * pad), H - pad - y * (H - 2 * pad)))
        if kind == "decay":
            pts = [(pad, H - pad)] + pts
        d.polygon(pts + [(W - pad, H - pad)], fill=_a(lit, 70))
        poly(pts, lit)
        d.line([(pad, H - pad), (W - pad, H - pad)], fill=dim, width=S)
    elif kind in ("hp", "lp", "lp_rev"):    # a filter's response; its corner follows the value
        off = (kind == "hp" and v < 0.02) or (kind == "lp" and v > 0.98) or (kind == "lp_rev" and v < 0.02)
        ghost_fc = 0.5
        gfn = (lambda x: _hp_db(x, ghost_fc)) if kind == "hp" else (lambda x: _hp_db(1 - x, 1 - ghost_fc))
        poly(_db_curve(gfn, W, H, pad), _a(dim, 200), width=S)          # the filter's shape, always named
        if off:     # Off: a flat line, dim in the suite (critique 12: a lit accent line had read as active)
            poly([(pad, H / 2.0), (W - pad, H / 2.0)], dim if OFF_DIM else lit, width=int(1.3 * S))
        else:
            fc = v if kind != "lp_rev" else 1.0 - v * 0.92
            fn = (lambda x: _hp_db(x, fc)) if kind == "hp" else (lambda x: _hp_db(1 - x, 1 - fc))
            pts = _db_curve(fn, W, H, pad)
            poly(pts, lit)
            cx = pad + fc * (W - 2 * pad)
            d.line([(cx, pad), (cx, H - pad)], fill=dim, width=S)
    elif kind in ("bell", "q"):             # a peak: where (bell) or how narrow (q)
        fc = v if kind == "bell" else 0.5
        bw = 0.16 if kind == "bell" else 0.42 * (1 - v) ** 1.6 + 0.03
        base_line()
        pts = _db_curve(lambda x: 10.0 * math.exp(-((x - fc) / bw) ** 2), W, H, pad)
        poly(pts, lit)
    elif kind == "shelf":                   # a high shelf: its gain follows the value (centre = 0 dB)
        g = (v - 0.5) * 2 * 10.0
        base_line()
        for gg in (8.0, -8.0):                  # the shelf's range, always named
            poly(_db_curve(lambda x, gg=gg: gg / (1 + math.exp(-(x - 0.6) * 14)), W, H, pad), _a(dim, 170), width=S)
        pts = _db_curve(lambda x: g / (1 + math.exp(-(x - 0.6) * 14)), W, H, pad)
        poly(pts, lit)
    # The suite's EQ glyphs (critique 11): a band's gain draws its own sign and side; a band's frequency
    # draws where it sits, either sign, since the glyph cannot know its gain.
    elif kind in ("peak", "shelf_lo", "shelf_up"):   # gain: a centred bell, a low shelf, a boost-only high shelf
        g = v * 10.0 if kind == "shelf_up" else (v - 0.5) * 2 * 10.0
        if kind == "peak":
            shape = lambda x, gg: gg * math.exp(-((x - 0.5) / 0.16) ** 2)
        elif kind == "shelf_lo":
            shape = lambda x, gg: gg / (1 + math.exp((x - 0.4) * 14))
        else:
            shape = lambda x, gg: gg / (1 + math.exp(-(x - 0.6) * 14))
        base_line()
        for gg in ((10.0,) if kind == "shelf_up" else (8.0, -8.0)):   # the band's range, always named
            poly(_db_curve(lambda x, gg=gg: shape(x, gg), W, H, pad), _a(dim, 170), width=S)
        poly(_db_curve(lambda x: shape(x, g), W, H, pad), lit)
    elif kind in ("bell_hz", "shelf_hz", "shelf_lo_hz"):   # frequency: the band either way, its centre or corner at the value
        fc = 0.12 + 0.76 * v
        if kind == "bell_hz":
            shape = lambda x, gg: gg * math.exp(-((x - fc) / 0.14) ** 2)
        elif kind == "shelf_hz":
            shape = lambda x, gg: gg / (1 + math.exp(-(x - fc) * 14))
        else:
            shape = lambda x, gg: gg / (1 + math.exp((x - fc) * 14))
        base_line()
        for gg in (7.0, -7.0):
            poly(_db_curve(lambda x, gg=gg: shape(x, gg), W, H, pad), lit)
        cx = pad + fc * (W - 2 * pad)
        d.line([(cx, pad), (cx, H - pad)], fill=dim, width=S)
    elif kind == "xover":                   # two bands crossing over at the value
        fc = v
        lo = _db_curve(lambda x: _hp_db(1 - x, 1 - fc) + 6, W, H, pad)
        hi = _db_curve(lambda x: _hp_db(x, fc) + 6, W, H, pad)
        poly(lo, line)
        poly(hi, lit)
    elif kind in ("sens", "thresh", "ceiling"):   # a hit's waveform against a level line
        level = (1 - v) if kind == "sens" else v
        if kind == "ceiling":
            level = 0.18 + 0.8 * v
        ly = H - pad - level * (H - 2 * pad)
        pts = []
        for i in range(81):
            t = i / 80.0
            env = math.exp(-t * 3.2) if t > 0.06 else t / 0.06
            y = env * abs(math.sin(2 * math.pi * 7 * t))
            yy = H - pad - y * (H - 2 * pad)
            if kind == "ceiling":
                yy = max(yy, ly)
            pts.append((pad + t * (W - 2 * pad), yy))
        poly(pts, line, width=int(1.2 * S))
        if kind != "ceiling":               # the part that triggers, lit
            seg = []
            for p in pts:
                if p[1] <= ly:
                    seg.append(p)
                elif seg:
                    if len(seg) > 1:
                        poly(seg, lit, width=int(1.4 * S))
                    seg = []
            if len(seg) > 1:
                poly(seg, lit, width=int(1.4 * S))
        for x in range(int(pad), int(W - pad), 5 * S):
            d.line([(x, ly), (min(W - pad, x + 3 * S), ly)], fill=lit, width=S + S // 2)
    elif kind in ("drive", "curve"):        # a transfer curve bending with the value
        k = 0.05 + 5.0 * v if kind == "drive" else 0.4 + 3.6 * v
        d.line([(pad, H - pad), (W - pad, pad)], fill=dim, width=S)
        pts = []
        for i in range(61):
            x = i / 60.0
            if kind == "drive":
                xx = x * 2 - 1
                y = (math.tanh(k * xx) / math.tanh(k) + 1) / 2
            else:
                y = x ** k
            pts.append((pad + x * (W - 2 * pad), H - pad - y * (H - 2 * pad)))
        poly(pts, lit)
    elif kind in ("rate", "depth"):         # a modulating wave: faster (rate) or deeper (depth)
        cycles = 1 + 6.0 * v if kind == "rate" else 2.5
        amp = 0.85 if kind == "rate" else v
        base_line()
        if kind == "depth":                     # the full swing, always named
            poly([(pad + t * (W - 2 * pad), H / 2.0 - 0.85 * (H / 2.0 - pad) * math.sin(2 * math.pi * cycles * t))
                  for t in [i / 90.0 for i in range(91)]], _a(dim, 170), width=S)
        if amp > 0.02:
            pts = [(pad + t * (W - 2 * pad), H / 2.0 - amp * (H / 2.0 - pad) * math.sin(2 * math.pi * cycles * t))
                   for t in [i / 90.0 for i in range(91)]]
            poly(pts, lit)
    elif kind == "width":                   # the stereo field opening
        cx, cy = W / 2.0, H - pad
        ang = math.radians(4 + 70 * v)
        r = H - 2 * pad
        d.pieslice([cx - r, cy - r, cx + r, cy + r], -90 - math.degrees(ang), -90 + math.degrees(ang), fill=_a(lit, 70))
        for s in (-1, 1):
            d.line([(cx, cy), (cx + s * math.sin(ang) * r, cy - math.cos(ang) * r)], fill=lit, width=lw)
        d.line([(cx - r, cy), (cx + r, cy)], fill=dim, width=S)
    elif kind == "noise":                   # specks: as many as the value asks for
        import random
        rnd = random.Random(7)
        pts = [(rnd.uniform(pad, W - pad), rnd.uniform(pad, H - pad), rnd.random()) for _ in range(60)]
        for x, y, r in pts:
            on = r < v
            rad = 1.3 * S if on else 0.8 * S
            d.ellipse([x - rad, y - rad, x + rad, y + rad], fill=lit if on else dim)
    elif kind == "steps":                   # octaves: a staircase lit to the value
        n = 9
        sw = (W - 2 * pad) / float(n)
        cur = int(round(v * (n - 1)))
        for i in range(n):
            hh = (H - 2 * pad) * (i + 1) / n
            d.rectangle([pad + i * sw + S, H - pad - hh, pad + (i + 1) * sw - S, H - pad], fill=lit if i == cur else dim)
    elif kind == "tilt":                    # a tone tilt pivoting at the middle
        s = (v - 0.5) * 2
        base_line()
        poly([(pad, H / 2.0 + s * (H / 2.0 - pad)), (W - pad, H / 2.0 - s * (H / 2.0 - pad))], lit)
        d.ellipse([W / 2.0 - 2 * S, H / 2.0 - 2 * S, W / 2.0 + 2 * S, H / 2.0 + 2 * S], fill=line)
    elif kind == "delay":                   # the dry hit and its delayed copy
        x0 = pad + 2 * S
        x1 = x0 + 3 * S + v * (W - 2 * pad - 8 * S)
        d.line([(pad, H - pad), (W - pad, H - pad)], fill=dim, width=S)
        d.rectangle([x0 - S, pad, x0 + S, H - pad], fill=line)
        d.rectangle([x1 - S, pad + (H - 2 * pad) * 0.35, x1 + S, H - pad], fill=lit)
    return _down(img, w, h)


GLYPH_KINDS = ("level", "mix", "blend", "decay", "rise", "hp", "lp", "lp_rev", "bell", "q", "shelf", "xover", "sens", "thresh",
               "ceiling", "drive", "curve", "rate", "depth", "width", "noise", "steps", "tilt", "delay",
               "peak", "shelf_lo", "shelf_up", "bell_hz", "shelf_hz", "shelf_lo_hz")


PIXEL_GLYPHS = False       # the suite (skin_kit.use_pixel_look): the 8-bit glyphs of pixel_glyphs.py, 72 x 44


def glyph_strip(kind, line, lit, dim, frames=None, size=None):
    frames = frames or GLYPH_FRAMES
    if PIXEL_GLYPHS:
        import pixel_glyphs
        return pixel_glyphs.strip(kind, line, lit, dim, frames)
    w, h = size or GLYPH_SIZE
    return _stack([glyph_frame(kind, i / float(frames - 1), w, h, line, lit, dim) for i in range(frames)])

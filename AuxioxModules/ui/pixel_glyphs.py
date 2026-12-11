"""pixel_glyphs.py - the suite's 8-bit value glyphs (the 8-bit pass, 2026-11-29).

A glyph is the small live drawing beside a small knob's value (ornaments.py has the marble look's). Here it is
18 x 11 art pixels on the knobs' 4 px grid (72 x 44 on screen), one colour per pixel: the drawing in `line`, the
part the value sets in `lit` (the plugin's accent), the range in `dim`. Fills are a checker dither of the accent
and its deep shade, as an 8-bit screen would draw them. A control at Off (a filter open, a wobble at zero) draws
its shape dim and unfilled: named, not acting. MIX is a flask filling with the plugin's tincture; levels an LED
staircase lit to the value; filters the band that passes; THRESHOLD lights only the bars over its line; CEILING
holds the peaks down."""
import math
import random

from PIL import Image

GW, GH = 18, 11
PX = 4


def _rgba(c, a=255):
    return (c[0], c[1], c[2], a)


def _mix(a, b, t):
    return tuple(int(round(a[k] + (b[k] - a[k]) * t)) for k in range(3))


class Canvas:
    def __init__(self, line, lit, dim):
        self.img = Image.new("RGBA", (GW, GH), (0, 0, 0, 0))
        self.px = self.img.load()
        self.line, self.lit, self.dim = line, lit, dim
        self.deep = _mix(lit, (0, 0, 0), 0.45)          # the lit fill's dither partner

    def put(self, x, y, c):
        x, y = int(x), int(y)
        if 0 <= x < GW and 0 <= y < GH:
            self.px[x, y] = _rgba(c)

    def get(self, x, y):
        return self.px[int(x), int(y)][3] > 0 if 0 <= x < GW and 0 <= y < GH else False

    def col(self, x, y0, y1, c):
        a, b = sorted((int(round(y0)), int(round(y1))))
        for y in range(a, b + 1):
            self.put(x, y, c)

    def fill_col(self, x, ytop, ybot, c, sparse=False):
        """A dithered fill, a step under the drawing: every other pixel of c (a checker), or one in four (sparse,
        for a filter's passband, the widest fills)."""
        for y in range(int(ytop), int(ybot) + 1):
            if (sparse and x % 2 == 0 and y % 2 == 0) or (not sparse and (x + y) % 2 == 0):
                self.put(x, y, c)

    def curve(self, ys, c, skip_flat=None):
        """A connected pixel line through one y per column (None = no pixel)."""
        prev = None
        for x, y in enumerate(ys):
            if y is None:
                prev = None
                continue
            y = int(round(max(0, min(GH - 1, y))))
            if prev is not None and abs(y - prev) > 1:
                self.col(x, prev + (1 if y > prev else -1), y, c)
            self.put(x, y, c)
            prev = y

    def dashed(self, y, c, step=2):
        for x in range(0, GW, step):
            self.put(x, y, c)


def _db_ys(fn, top=1, bot=GH - 2, rng=12.0):
    """y per column for a response fn(x in 0..1) in dB, 0 dB at the middle."""
    mid = (top + bot) / 2.0
    half = (bot - top) / 2.0
    return [mid - max(-rng, min(rng, fn(x / (GW - 1.0)))) / rng * half for x in range(GW)]


def _hp_db(x, fc):
    f = 10 ** (x * 3)
    f0 = 10 ** (fc * 3)
    r = f / f0
    return 20 * math.log10(r ** 2 / math.sqrt(1 + r ** 4)) + 0.0


def frame(kind, v, line, lit, dim):
    c = Canvas(line, lit, dim)
    v = max(0.0, min(1.0, v))
    if kind == "level":                     # a stepped ramp filled to the value; the setting's column topped cream
        n = int(round(v * GW))
        for x in range(GW):
            h = 2 + (x // 2) * (GH - 2) / ((GW - 1) // 2)
            top = GH - 1 - int(round(h)) + 1
            if x < n:
                c.fill_col(x, top, GH - 1, lit)
                c.put(x, top, lit)
            else:
                c.put(x, top, dim)
                c.put(x, GH - 1, dim)
        if n > 0:
            x = n - 1
            h = 2 + (x // 2) * (GH - 2) / ((GW - 1) // 2)
            c.col(x, GH - 1 - int(round(h)), GH - 1 - int(round(h)) + 1, line)
    elif kind in ("blend", "mix"):          # a flask filling with the plugin's tincture (dry glass, wet colour)
        ox = 5
        rows = ["...lll...", "...l.l...", "...l.l...", "..l...l..", ".l.....l.", ".l.....l.", "l.......l",
                "l.......l", "l.......l", "l.......l", ".lllllll."]
        inside = []
        for y, r in enumerate(rows):
            xs = [i for i, k in enumerate(r) if k == "l"]
            for i in xs:
                c.put(ox + i, y, line)
            if y >= 3 and y < len(rows) - 1 and len(xs) == 2:
                inside.append((y, xs[0] + 1, xs[1] - 1))
        steps = len(inside) * 2                      # a full row or a half (dithered) row per step
        k = int(round(v * steps))
        for j, (y, a, b) in enumerate(reversed(inside)):
            fullrows, half = k // 2, k % 2
            if j < fullrows:
                for x in range(a, b + 1):
                    c.put(ox + x, y, lit if (x + y) % 2 == 0 else c.deep)
            elif j == fullrows and half:
                for x in range(a, b + 1):
                    if (x + y) % 2 == 0:
                        c.put(ox + x, y, lit)
        if k == 0:
            c.put(ox + 4, 9, dim)
    elif kind in ("decay", "rise"):         # an envelope whose time follows the value, filled under the curve
        tau = 0.05 + 0.9 * v ** 1.3
        ys = []
        for x in range(GW):
            t = x / (GW - 1.0)
            e = math.exp(-t / tau) if kind == "decay" else 1 - math.exp(-t / tau)
            ys.append(GH - 1 - e * (GH - 2))
        for x, y in enumerate(ys):
            if GH - 1 - y >= 1:
                c.fill_col(x, round(y) + 1, GH - 2, lit, sparse=True)
        c.curve(ys, lit)
        for x in range(GW):
            c.put(x, GH - 1, dim)
    elif kind in ("hp", "lp", "lp_rev"):    # a filter's response, its corner at the value; Off = a flat dim line
        off = (kind == "hp" and v < 0.02) or (kind == "lp" and v > 0.98) or (kind == "lp_rev" and v < 0.02)
        gfn = (lambda x: _hp_db(x, 0.5)) if kind == "hp" else (lambda x: _hp_db(1 - x, 0.5))
        if off:      # Off: the filter's shape, dim and unfilled (named, not acting)
            c.curve(_db_ys(lambda x: gfn(x) + 6, top=1, bot=GH - 2, rng=6), dim)
        else:
            fc = v if kind != "lp_rev" else 1.0 - v * 0.92
            fn = (lambda x: _hp_db(x, fc)) if kind == "hp" else (lambda x: _hp_db(1 - x, 1 - fc))
            ys = _db_ys(lambda x: fn(x) + 6, top=1, bot=GH - 2, rng=6)
            for x, y in enumerate(ys):              # the band that passes, lightly filled
                c.fill_col(x, round(y) + 1, GH - 1, lit, sparse=True) if y < GH - 2 else None
            c.curve(ys, line)
            cx = int(round(fc * (GW - 1)))
            c.put(cx, 0, line)
    elif kind in ("bell", "q", "peak", "shelf", "shelf_lo", "shelf_up", "bell_hz", "shelf_hz", "shelf_lo_hz"):
        if kind in ("bell", "q"):
            fc = v if kind == "bell" else 0.5
            bw = 0.16 if kind == "bell" else 0.42 * (1 - v) ** 1.6 + 0.04
            shapes = [lambda x: 10.0 * math.exp(-((x - fc) / bw) ** 2)]
        elif kind in ("peak", "shelf_lo", "shelf_up", "shelf"):
            g = v * 10.0 if kind == "shelf_up" else (v - 0.5) * 2 * 10.0
            if kind == "peak":
                sh = lambda x, gg: gg * math.exp(-((x - 0.5) / 0.18) ** 2)
            elif kind == "shelf_lo":
                sh = lambda x, gg: gg / (1 + math.exp((x - 0.4) * 14))
            else:
                sh = lambda x, gg: gg / (1 + math.exp(-(x - 0.6) * 14))
            shapes = [lambda x: sh(x, g)]
        else:
            fc = 0.12 + 0.76 * v
            if kind == "bell_hz":
                sh = lambda x, gg: gg * math.exp(-((x - fc) / 0.14) ** 2)
            elif kind == "shelf_hz":
                sh = lambda x, gg: gg / (1 + math.exp(-(x - fc) * 14))
            else:
                sh = lambda x, gg: gg / (1 + math.exp((x - fc) * 14))
            shapes = [lambda x: sh(x, 10.0), lambda x: sh(x, -10.0)]
        mid = (1 + GH - 2) / 2.0
        for x in range(GW):
            if x % 2 == 1:
                c.put(x, round(mid), dim)
        for fn in shapes:
            ys = _db_ys(fn)
            for x, y in enumerate(ys):                # the boost or cut, filled toward 0 dB
                if abs(y - mid) >= 1.5:
                    a, b = sorted((round(y), round(mid)))
                    for yy in range(a, b + 1):
                        if (x + yy) % 2 == 0:
                            c.put(x, yy, lit)
            c.curve(ys, line if kind not in ("bell_hz", "shelf_hz", "shelf_lo_hz") else lit)
        if kind in ("bell_hz", "shelf_hz", "shelf_lo_hz"):
            cx = int(round(fc * (GW - 1)))
            c.put(cx, 0, line)
            c.put(cx, GH - 1, line)
    elif kind == "xover":
        fc = v
        lo = _db_ys(lambda x: _hp_db(1 - x, 1 - fc) + 6, rng=8)
        hi = _db_ys(lambda x: _hp_db(x, fc) + 6, rng=8)
        c.curve(lo, line)
        c.curve(hi, lit)
    elif kind in ("sens", "thresh", "ceiling"):   # a drum hit as pixel bars against the level line
        level = (1 - v) if kind == "sens" else v
        if kind == "ceiling":
            level = 0.2 + 0.78 * v
        ly = int(round(GH - 1 - level * (GH - 2)))
        for x in range(GW):
            t = x / (GW - 1.0)
            env = math.exp(-t * 2.6) if x > 0 else 0.55
            amp = env * (0.65 + 0.35 * abs(math.sin(x * 1.7)))
            top = int(round(GH - 1 - amp * (GH - 2)))
            if kind == "ceiling":
                top = max(top, ly + 1)
            if x % 2 == 0:                             # one bar per two columns
                for y in range(top, GH):
                    over = y <= ly if kind != "ceiling" else False
                    c.put(x, y, lit if over else line if y == top else dim)
                if kind == "ceiling" and amp * (GH - 2) > GH - 1 - (ly + 1):
                    c.put(x, top, lit)                 # a bar the ceiling held down
        c.dashed(ly, lit if kind != "ceiling" else line, 2)
    elif kind in ("drive", "curve"):        # a transfer curve bending with the value
        k = 0.05 + 5.0 * v if kind == "drive" else 0.4 + 3.6 * v
        for x in range(GW):
            if x % 2 == 0:
                c.put(x, GH - 1 - x * (GH - 1) / (GW - 1.0), dim)
        ys = []
        for x in range(GW):
            u = x / (GW - 1.0)
            y = (math.tanh(k * (u * 2 - 1)) / math.tanh(k) + 1) / 2 if kind == "drive" else u ** k
            ys.append(GH - 1 - y * (GH - 1))
        c.curve(ys, lit)
    elif kind in ("rate", "depth"):         # a wobble: faster (rate) or deeper (depth)
        cycles = 1 + 3.0 * v if kind == "rate" else 2
        amp = 0.9 if kind == "rate" else v
        mid = (GH - 1) / 2.0
        ys = [mid - amp * mid * math.sin(2 * math.pi * cycles * x / (GW - 1.0)) for x in range(GW)]
        if amp < 0.06:     # Off: the wobble's shape, dim (named, not acting)
            c.curve([mid - 0.6 * mid * math.sin(2 * math.pi * cycles * x / (GW - 1.0)) for x in range(GW)], dim)
        else:
            c.curve(ys, lit)
    elif kind == "width":                   # two speakers moving apart; the field between them lit
        half = 1 + int(round(v * 6))
        cx = GW // 2
        for s in (-1, 1):
            x0 = cx + s * half - (2 if s < 0 else 0)
            for y in range(3, 8):
                for x in range(x0, x0 + 2):
                    c.put(x, y, line)
            c.put(x0 + (1 if s < 0 else 0) - s * 0, 5, (20, 18, 22))
        for x in range(cx - half + 1, cx + half - 1):
            for y in range(4, 7):
                if (x + y) % 2 == 0:
                    c.put(x, y, lit)
        for x in range(GW):
            c.put(x, GH - 1, dim)
    elif kind == "noise":                   # specks: as many as the value asks for
        rnd = random.Random(7)
        pts = [(rnd.randrange(GW), rnd.randrange(GH), rnd.random()) for _ in range(40)]
        for x, y, r in pts:
            c.put(x, y, lit if r < v else dim if (x + y) % 3 == 0 else (0, 0, 0))
        img = c.img
        px = img.load()
        for y in range(GH):
            for x in range(GW):
                if px[x, y][:3] == (0, 0, 0):
                    px[x, y] = (0, 0, 0, 0)
    elif kind == "steps":
        n = 6
        cur = int(round(v * (n - 1)))
        for i in range(n):
            hgt = 2 + i * (GH - 3) // (n - 1)
            for x in range(i * 3, i * 3 + 2):
                c.col(x, GH - 1 - hgt + 1, GH - 1, lit if i == cur else dim)
    elif kind == "tilt":
        s = (v - 0.5) * 2
        mid = (GH - 1) / 2.0
        c.curve([mid + s * mid * (1 - 2 * x / (GW - 1.0)) for x in range(GW)], lit)
        c.put(GW // 2, round(mid), line)
    elif kind == "delay":                   # the dry hit and its echo, further away with the value
        for x in range(GW):
            c.put(x, GH - 1, dim)
        c.col(1, 1, GH - 1, line)
        c.col(2, 1, GH - 1, line)
        x1 = 4 + int(round(v * (GW - 6)))
        c.col(x1, 4, GH - 1, lit)
        c.col(x1 + 1, 4, GH - 1, lit)
    return c.img


KINDS = ("level", "blend", "decay", "rise", "hp", "lp", "lp_rev", "bell", "q", "peak", "shelf_lo", "shelf_up",
         "bell_hz", "shelf_hz", "xover", "sens", "thresh", "ceiling", "drive", "curve", "rate", "depth", "width",
         "noise", "steps", "tilt", "delay")


def enlarge(img, k=PX):
    return img.resize((img.width * k, img.height * k), Image.NEAREST)


def strip(kind, line, lit, dim, frames):
    """The glyph's film strip: `frames` frames of 72 x 44 px, value 0..1 top to bottom."""
    w, h = GW * PX, GH * PX
    out = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    for i in range(frames):
        out.paste(enlarge(frame(kind, i / float(frames - 1), line[:3], lit[:3], dim[:3])), (0, h * i))
    return out

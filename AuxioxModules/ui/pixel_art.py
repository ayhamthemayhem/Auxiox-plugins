"""pixel_art.py - 8-bit art for the Auxiox suite (Pillow only), 2026-11-28.

Everything is drawn on a coarse grid and enlarged here with nearest-neighbour, so edges stay hard and the
PNGs pack small: flat colour compresses about 100 times better than the vintage knob's photographic
texture, which made up most of each plugin's bytes. Store images at full size: the MPC draws an Image or a
knob strip at its stored size and does not scale it (MPC One, 2026-11-28).

    knob_strip()   a knob film strip: a segmented value ring in the plugin's accent, a dark cap lit from
                   the top left, a cream pointer
    scene()        a plugin's world at art resolution: a dithered sky, its sun, the land, a landmark and
                   the plugin's character

PX screen pixels per art pixel: a 120 px knob is 30 art pixels, a 76 px knob 19.
"""

import math
import random

from PIL import Image

PX = 4
KNOB_FRAMES = 33          # odd, so a bipolar knob has an exact centre frame; steps of 1/32
OUTLINE = (12, 9, 14, 255)
CREAM = (244, 236, 219, 255)
OFF_RING = (112, 104, 118, 255)        # the switched-off twin: grey lit segments
OFF_RING_DIM = (46, 42, 52, 255)
OFF_BODY = (40, 37, 44, 255)
OFF_POINTER = (150, 142, 150, 255)

BAYER4 = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))


def rgba(c):
    return tuple(c[:3]) + (255,)


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3)) + (255,)


def enlarge(img, k=PX):
    return img.resize((img.width * k, img.height * k), Image.NEAREST)


# ---- knobs --------------------------------------------------------------------------------------
def knob_frame(n, v, bipolar, ring_on, ring_off, body, pointer, marker=CREAM, reverse=False, position=False):
    """One frame, n x n art pixels. The value ring is a row of 2 x 2 LED dots over 270 degrees (15 on
    a large knob, 11 on a small one: odd, so a bipolar knob has a dot at 12 o'clock, its zero mark).
    A dot lights once the value reaches it; a knob at its minimum (or a bipolar one at zero) shows none.
    reverse: the ring fills from the top end down to the value, so a knob whose Off is its maximum (a high
    cut) shows none at Off and more as it cuts deeper (critique 8). position: one lit dot at the value, never none
    (a ceiling acts at every setting: critique 12)."""
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    px = img.load()
    c = (n - 1) / 2.0
    dots = 15 if n >= 24 else 11
    r_dot = n / 2.0 - 1.6                     # the dots' centre line
    r_body = r_dot - (3.0 if n >= 24 else 2.4)
    a = -135.0 + 270.0 * v                    # the pointer's angle
    a_ring = a                                # the angle the ring lights to
    if bipolar and abs(v - 0.5) > 1e-6:       # critique 11: the dot next to zero lights as soon as the value leaves
        step = 270.0 / (dots - 1)             # zero, so a small cut or boost (+2.2 dB) shows; the rest of the half
        a_ring = math.copysign(step + abs(a) * (135.0 - step) / 135.0, a)   # ring fills in proportion to the end dot
    for y in range(n):
        for x in range(n):
            dx, dy = x - c, y - c
            d = math.hypot(dx, dy)
            if d <= r_body:
                if d > r_body - 1.0:
                    col = OUTLINE
                elif dx + dy < -r_body * 0.5:
                    col = mix(body, CREAM, 0.16)          # lit from the top left
                elif dx + dy > r_body * 0.7:
                    col = mix(body, OUTLINE, 0.5)
                else:
                    col = body
                px[x, y] = col
    for k in range(dots):
        ang = -135.0 + 270.0 * k / (dots - 1)
        if bipolar:
            centre = k == (dots - 1) // 2
            lit = (0.0 < ang <= a_ring + 1e-6) or (a_ring - 1e-6 <= ang < 0.0)
        elif position:      # one dot, the nearest to the value (critique 12: CEILING acts at every setting, so never empty)
            centre = False
            lit = k == int(round(v * (dots - 1)))
        elif reverse:
            centre = False
            lit = v < 1.0 - 1e-6 and ang >= a - 1e-6
        else:
            centre = False
            lit = v > 1e-6 and ang <= a + 1e-6
        col = marker if centre else (ring_on if lit else ring_off)
        rad = math.radians(ang)
        x0 = int(round(c + math.sin(rad) * r_dot - 0.5))
        y0 = int(round(c - math.cos(rad) * r_dot - 0.5))
        for yy in (y0, y0 + 1):
            for xx in (x0, x0 + 1):
                if 0 <= xx < n and 0 <= yy < n:
                    px[xx, yy] = col
    rad = math.radians(a)
    steps = int(r_body * 4)
    for i in range(steps + 1):
        r = 1.0 + (r_body - 2.0) * i / steps
        x, y = int(round(c + math.sin(rad) * r)), int(round(c - math.cos(rad) * r))
        px[x, y] = pointer
    return img


def knob_strip(size, frames, bipolar, accent, accent_light, off=False, deep=(30, 28, 26), scale=PX, reverse=False, position=False):
    """A film strip of `frames` frames, `size` screen pixels square, enlarged here (the MPC shows it 1:1;
    scale=1 gives the art-resolution strip, for previews and sheets)."""
    n = size // PX
    if off:
        ring_on, ring_off, body, pointer, marker = OFF_RING, OFF_RING_DIM, OFF_BODY, OFF_POINTER, OFF_POINTER
    else:
        ring_on = rgba(accent)
        ring_off = mix(deep, accent, 0.24)
        body = mix(deep, (255, 255, 255), 0.07)
        pointer, marker = CREAM, mix(accent_light, CREAM, 0.5)
    strip = Image.new("RGBA", (n, n * frames), (0, 0, 0, 0))
    for i in range(frames):
        strip.paste(knob_frame(n, i / float(frames - 1), bipolar, ring_on, ring_off, body, pointer, marker, reverse, position),
                    (0, i * n))
    return enlarge(strip, scale) if scale != 1 else strip


# ---- scenes -------------------------------------------------------------------------------------
# One world per plugin (2026-11-28): its family's colours, a sky with its sun or moon,
# its land, a landmark and its character. The suite's non-Athanor palettes stay out of the violet hues
# (skin_kit turns violet UI colours to the plugin's own hue, and must not touch the scenery).
WORLDS = {
    "ADEPT": {   # gold dunes at sunset, a temple, the robed sage: the finished work
        "sky": [(20, 16, 14), (38, 26, 28), (76, 44, 40), (136, 80, 46), (206, 134, 58), (246, 196, 104)],
        "orb": "sun", "orb_col": (255, 232, 160), "stars": (250, 236, 200), "particles": "stars",
        "terrain": "dunes", "land": [(178, 124, 56), (138, 92, 44), (98, 66, 36), (58, 42, 30)],
        "rim": (252, 214, 120), "ink": (20, 14, 12), "landmark": "temple", "hero": "sage",
        "robe": (112, 58, 34), "trim": (240, 200, 64), "skin": (226, 170, 120), "beard": (240, 232, 214),
        "staff": (122, 86, 52), "glow": (255, 236, 150), "seed": 7, "dog": "sighthound",
    },
    "AZOTH": {   # a verdigris marsh by night, the alembic tower, the alchemist with a flask of mercury
        "sky": [(6, 16, 15), (10, 28, 26), (16, 44, 40), (26, 70, 60), (44, 106, 88), (92, 162, 130)],
        "orb": "moon", "orb_col": (222, 246, 232), "stars": (196, 240, 222), "particles": "stars",
        "terrain": "marsh", "land": [(34, 76, 60), (24, 58, 46), (16, 40, 32), (9, 24, 19)],
        "water": (14, 40, 36), "rim": (112, 196, 156), "ink": (6, 14, 12), "landmark": "alembic", "hero": "alchemist",
        "robe": (34, 104, 80), "trim": (160, 232, 200), "skin": (214, 168, 128), "hat": (18, 58, 44),
        "glow": (226, 250, 242), "seed": 11, "dog": "husky",
    },
    "CALCINATOR": {   # an ember wasteland, the bottle kiln and its smoke, ash falling, the fire salamander
        "sky": [(14, 8, 7), (34, 12, 9), (66, 20, 13), (112, 34, 18), (176, 64, 24), (236, 122, 50)],
        "orb": "sun", "orb_col": (236, 92, 42), "stars": (128, 116, 110), "particles": "ash",
        "terrain": "ash", "land": [(86, 64, 56), (62, 46, 40), (42, 32, 28), (24, 18, 16)],
        "crack": ((255, 112, 40), (255, 190, 90)), "rim": (255, 140, 70), "ink": (12, 8, 7),
        "landmark": "kiln", "hero": "salamander", "smoke": (92, 80, 76),
        "body": (214, 70, 32), "belly": (255, 188, 72), "flame": ((255, 224, 110), (255, 136, 40)),
        "glow": (255, 200, 110), "seed": 23, "dog": "shepherd",
    },
    "ATHANOR": {   # violet mountains at dusk, the furnace tower, the hooded star-gazer with a lantern
        "sky": [(12, 8, 26), (26, 12, 50), (52, 22, 88), (92, 36, 126), (150, 62, 156), (212, 108, 168)],
        "orb": "moon", "orb_col": (255, 216, 228), "stars": (255, 236, 250), "particles": "stars",
        "terrain": "peaks", "land": [(104, 52, 136), (76, 36, 104), (50, 24, 76), (28, 14, 46)],
        "rim": (200, 132, 218), "ink": (10, 6, 18), "landmark": "tower", "hero": "stargazer",
        "robe": (62, 30, 96), "trim": (204, 156, 242), "fire": ((255, 150, 60), (255, 220, 130)),
        "glow": (255, 206, 120), "seed": 31, "dog": "jackrussell", "smoke": (150, 118, 172),
    },
}


def _put(px, size, x, y, c):
    if 0 <= x < size[0] and 0 <= y < size[1]:
        px[x, y] = rgba(c)


def _twinkle(j, t):
    """A bright star's brightness at time t (0..1): each its own phase, one or two pulses a loop."""
    return 0.5 + 0.5 * math.sin(2 * math.pi * ((1 + j % 2) * t + j * 0.618))


def _sky(img, horizon, world, rnd, t=None):
    px = img.load()
    w, h = img.size
    bands = world["sky"]
    k = len(bands) - 1
    for y in range(h):                   # down to the bottom: the land's dips must never show bare canvas
        f = min(1.0, y / float(horizon)) ** 1.25 * k
        i = min(k - 1, int(f))
        frac = f - i
        for x in range(w):
            px[x, y] = rgba(bands[i + 1] if frac * 16.0 > BAYER4[y % 4][x % 4] + 0.5 else bands[i])
    if world["particles"] == "ash":      # falling ash, a few embers among it
        for _ in range(int(w * horizon / 70)):
            x, y = rnd.randrange(w), rnd.randrange(horizon)
            px[x, y] = mix(px[x, y], world["stars"], rnd.choice((0.5, 0.75)))
        for _ in range(max(2, w // 30)):
            x, y = rnd.randrange(w), rnd.randrange(int(horizon * 0.8))
            px[x, y] = rgba(world["crack"][1])
        return
    for _ in range(int(w * horizon / 150)):
        x, y = rnd.randrange(w), rnd.randrange(int(horizon * 0.6))
        px[x, y] = mix(bands[0], world["stars"], rnd.choice((0.5, 0.75, 1.0)))
    for j in range(max(2, w // 45)):     # a few bright ones, as crosses; animated (t), they twinkle
        x, y = rnd.randrange(2, w - 2), rnd.randrange(2, max(3, int(horizon * 0.42)))
        b = 1.0 if t is None else _twinkle(j, t)
        if b < 0.2:                      # nearly out: a dim point
            px[x, y] = mix(px[x, y], world["stars"], 0.6)
            continue
        for ddx, ddy in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1)):
            if (ddx or ddy) and b < 0.5:
                continue
            px[x + ddx, y + ddy] = rgba(world["stars"]) if (ddx or ddy) or t is None or b < 0.85 else (255, 255, 255, 255)


_LINEAR = [((v / 255.0) / 12.92 if v <= 10 else ((v / 255.0 + 0.055) / 1.055) ** 2.4) for v in range(256)]
ORB_MAX = 0.42            # the sun's or moon's relative luminance at most: cream values (0.83) stay the brightest marks


def luminance(c):
    return 0.2126 * _LINEAR[c[0]] + 0.7152 * _LINEAR[c[1]] + 0.0722 * _LINEAR[c[2]]


def orb_colour(world):
    """The sun's or moon's colour, toned toward the sky until it is no brighter than ORB_MAX (critique 8)."""
    colour = world["orb_col"]
    t = 0.0
    while luminance(mix(colour, world["sky"][-2], t)) > ORB_MAX and t < 1.0:
        t += 0.05
    return mix(colour, world["sky"][-2], t)[:3]


def _orb(img, cx, cy, r, world, horizon):
    """The sun (cut by retro stripes in its lower half) or the moon (two craters), with a dithered glow."""
    px = img.load()
    w, _h = img.size
    colour, glow = orb_colour(world), world["sky"][-1]
    sun = world["orb"] == "sun"
    crater = mix(colour, world["sky"][-2], 0.28)
    for y in range(max(0, cy - r - 4), min(horizon + 1, cy + r + 5)):
        for x in range(max(0, cx - r - 4), min(w, cx + r + 5)):
            d = math.hypot(x - cx, y - cy)
            if d <= r:
                below = y - cy
                if sun and below >= 2 and (below % 4 == 0 or (below > r * 0.55 and below % 4 == 1)):
                    continue
                c = rgba(colour)
                if not sun and (math.hypot(x - cx + r * 0.35, y - cy + r * 0.2) < r * 0.24 or
                                math.hypot(x - cx - r * 0.3, y - cy - r * 0.38) < r * 0.16):
                    c = crater
                px[x, y] = c
            elif d <= r + 4 and BAYER4[y % 4][x % 4] < (r + 4 - d) * 3:
                px[x, y] = mix(px[x, y], glow, 0.45 if sun else 0.3)


def _ridge(w, base, amp, rnd, peaks=False):
    if peaks:                            # mountains: sharp summits from summed triangle waves
        out = []
        p1, p2 = rnd.uniform(0, 40), rnd.uniform(0, 40)
        for x in range(w):
            t1 = abs(((x + p1) / 23.0) % 2 - 1)
            t2 = abs(((x + p2) / 11.0) % 2 - 1)
            out.append(int(round(base - amp * 2.2 * (1 - t1) - amp * 0.8 * (1 - t2) + amp)))
        return out
    p1, p2, f1, f2 = rnd.uniform(0, 6.3), rnd.uniform(0, 6.3), rnd.uniform(0.035, 0.06), rnd.uniform(0.09, 0.14)
    return [int(round(base + amp * math.sin(x * f1 + p1) + amp * 0.35 * math.sin(x * f2 + p2))) for x in range(w)]


def _fill_land(img, ridge, colour, rim, orb_x, snow=None):
    px = img.load()
    w, h = img.size
    for x in range(w):
        top = max(0, ridge[x])
        for y in range(top, h):
            px[x, y] = rgba(colour)
        slope = ridge[min(w - 1, x + 1)] - ridge[max(0, x - 1)]
        facing = (slope > 0) if x < orb_x else (slope < 0)    # the crest catches the light on its near side
        if top < h and (facing or slope == 0):
            px[x, top] = mix(colour, rim, 0.55)
            if snow and top + 1 < h and facing:
                px[x, top + 1] = mix(colour, rim, 0.25)


def _cracks(img, ridge, colours, rnd, count):
    """Ember cracks in the ash: short glowing zigzags below a ridge."""
    px = img.load()
    w, h = img.size
    for _ in range(count):
        x = rnd.randrange(2, w - 2)
        y = ridge[x] + rnd.randrange(2, 6)
        for _step in range(rnd.randrange(3, 7)):
            if 0 <= x < w and 0 <= y < h:
                px[x, y] = rgba(colours[0])
                if rnd.random() < 0.3:
                    px[x, y] = rgba(colours[1])
            x += rnd.choice((-1, 1, 1))
            y += rnd.choice((0, 0, 1))


def _water(img, top, bottom, world, orb_x, rnd):
    """Still marsh water with the moon's broken reflection and reeds along its far bank."""
    px = img.load()
    w, h = img.size
    water, glint = world["water"], world["orb_col"]
    for y in range(top, min(h, bottom)):
        for x in range(w):
            px[x, y] = rgba(water)
            if abs(x - orb_x) < 7 - (y - top) // 3 and (y + x // 3) % 3 == 0:
                px[x, y] = mix(water, glint, 0.55)
            elif rnd.random() < 0.012:
                px[x, y] = mix(water, world["rim"], 0.4)
    for x in range(0, w, 1):             # reeds and cattails
        if rnd.random() < 0.22:
            hgt = rnd.randrange(2, 6)
            for y in range(top - hgt, top + 1):
                _put(px, img.size, x, y, world["land"][2])
            if rnd.random() < 0.3:
                _put(px, img.size, x, top - hgt - 1, (90, 60, 36))


# ---- landmarks ----
# Animated (t in 0..1, one loop), smoke billows outward along its path, fires and windows flicker; still
# (t None), each is drawn exactly as before the animation existed (2026-11-29).
def _smoke(img, path, colour, sky, t, size, density):
    """Smoke along a path (art pixels, from the chimney up): growing dithered puffs fading into the sky. Animated,
    its thicker puffs travel outward along the path and sway, ten steps a loop."""
    px = img.load()
    n = len(path)
    for i, (sx, sy) in enumerate(path):
        r = 1 + i * size // n
        d = density - i // 3
        if t is not None:
            d = d * (0.4 + 0.6 * (0.5 + 0.5 * math.sin(2 * math.pi * (t - i / 10.0))))
            sx += int(round(math.sin(2 * math.pi * (t + i / 12.0)) * 1.4 * i / n))
        for y in range(sy - r, sy + r + 1):
            for x in range(sx - r, sx + r + 1):
                if math.hypot(x - sx, y - sy) <= r and BAYER4[y % 4][x % 4] < d:
                    _put(px, img.size, x, y, mix(colour, sky, i / float(n)))


def _flicker(t, x, y, k=3):
    """A fire pixel's flicker at time t: -1..1, each pixel its own phase (0 when still)."""
    return 0.0 if t is None else _wave(t, k, (x * 0.37 + y * 0.21) % 1.0)


def _temple(img, x0, ground, world):
    """A small temple: three steps, five columns, a pediment."""
    px = img.load()
    colour, lit = mix(world["land"][2], world["ink"], 0.35), world["rim"]
    w = 23
    for st in range(3):
        for x in range(x0 + st, x0 + w - st):
            _put(px, img.size, x, ground - st, colour)
    top = ground - 2 - 9
    for col in range(5):
        cx = x0 + 3 + col * 4
        for y in range(top, ground - 2):
            _put(px, img.size, cx, y, colour)
            _put(px, img.size, cx + 1, y, mix(colour, lit, 0.35))
    for x in range(x0 + 1, x0 + w - 1):
        _put(px, img.size, x, top - 1, colour)
        _put(px, img.size, x, top - 2, colour)
    for i in range(6):
        for x in range(x0 + 2 + i * 2, x0 + w - 2 - i * 2):
            _put(px, img.size, x, top - 3 - i, colour)
    _put(px, img.size, x0 + w // 2, top - 9, mix(colour, lit, 0.8))
    return w


def _alembic(img, x0, ground, world, t=None):
    """The alchemist's tower: a domed body with a lit window, a pipe arching to a glowing flask. Animated, the
    window flickers and steam bubbles rise from the flask."""
    px = img.load()
    dark, lit, glow = mix(world["land"][3], world["ink"], 0.3), world["rim"], world["glow"]
    for y in range(ground - 20, ground + 1):                 # the tower
        for x in range(x0, x0 + 9):
            _put(px, img.size, x, y, dark)
    for y in range(ground - 26, ground - 19):                # its dome
        for x in range(x0, x0 + 9):
            if math.hypot(x - (x0 + 4), (y - (ground - 20)) * 1.15) <= 4.6:
                _put(px, img.size, x, y, dark)
    _put(px, img.size, x0 + 4, ground - 27, lit)
    for y in range(ground - 15, ground - 11):                # a lit window
        for x in range(x0 + 3, x0 + 6):
            _put(px, img.size, x, y, mix(glow, (230, 220, 120), 0.4 + 0.3 * _flicker(t, x, y, 2)))
    for i in range(12):                                      # the pipe, arching down to the flask
        x = x0 + 8 + i
        y = ground - 22 + int(round(0.09 * i * i))
        _put(px, img.size, x, y, dark)
    fx, fy = x0 + 20, ground - 4                             # the flask, glowing
    for y in range(fy - 4, fy + 4):
        for x in range(fx - 4, fx + 5):
            d = math.hypot(x - fx, y - fy)
            if d <= 3.6:
                _put(px, img.size, x, y, dark if d > 2.6 else (glow if y >= fy - 1 else mix(glow, dark, 0.5)))
    for y in range(fy - 8, fy - 3):
        _put(px, img.size, fx, y, dark)
    if t is not None:                                        # steam: bubbles rising from the flask's neck
        for b in range(3):
            u = (t + b / 3.0) % 1.0
            bx = fx + int(round(math.sin(2 * math.pi * (u + b * 0.3))))
            by = fy - 9 - int(u * 8)
            _put(px, img.size, bx, by, mix(glow, world["sky"][3], u * 0.8))
            if u > 0.5:                                      # higher up, a wisp beside it
                _put(px, img.size, bx + 1, by + 1, mix(glow, world["sky"][3], 0.5 + u * 0.4))
    return 25


def _kiln(img, x0, ground, world, rnd, t=None):
    """A bottle kiln: a bulb narrowing to a chimney, a glowing arched door, smoke drifting away. Animated, the
    smoke billows and the door's fire flickers (its random path is drawn the same either way)."""
    px = img.load()
    dark = mix(world["land"][3], world["ink"], 0.4)
    cx = x0 + 8
    for y in range(ground - 24, ground + 1):
        u = (ground - y) / 24.0          # (it was named t, and hid the animation's t: the kiln's smoke never moved)
        half = int(round(8 - 7.5 * u * u)) if u < 0.85 else 2
        for x in range(cx - half, cx + half + 1):
            _put(px, img.size, x, y, dark)
    for y in range(ground - 6, ground + 1):                  # the door
        for x in range(cx - 2, cx + 3):
            if y > ground - 5 or abs(x - cx) < 2:
                edge = abs(x - cx) == 2 or y == ground - 5
                f = _flicker(t, x, y)
                c = world["crack"][0] if edge else (world["crack"][1] if f < 0.45 else (255, 236, 170))
                _put(px, img.size, x, y, world["crack"][0] if not edge and f < -0.7 else c)
    sx, sy = cx, ground - 26                                  # smoke, billowing as it drifts
    path = []
    for i in range(30):
        sx += rnd.choice((0, 1, 1))
        sy -= rnd.choice((0, 1, 1))
        path.append((sx, sy))
    _smoke(img, path, world["smoke"], world["sky"][2], t, 6, 13)
    return 17


def _tower(img, x0, ground, world, t=None):
    """The athanor: a tall furnace tower, a cone roof, lit slit windows, the fire at its door, smoke rising from
    its top (2026-11-29). Animated, the smoke billows and the fires flicker."""
    px = img.load()
    dark = mix(world["land"][3], world["ink"], 0.35)
    lit = world["rim"]
    for y in range(ground - 30, ground + 1):
        half = 3 + (y - (ground - 30)) // 12
        for x in range(x0 + 4 - half, x0 + 5 + half):
            _put(px, img.size, x, y, dark)
        _put(px, img.size, x0 + 5 + half, y, mix(dark, lit, 0.3))
    for i in range(7):                                       # the cone
        for x in range(x0 + 4 - (6 - i) // 1, x0 + 5 + (6 - i)):
            if abs(x - (x0 + 4)) <= (6 - i) * 0.8:
                _put(px, img.size, x, ground - 31 - i, dark)
    _put(px, img.size, x0 + 4, ground - 38, lit)
    for wy in (ground - 25, ground - 17):                    # slit windows
        f = _flicker(t, x0, wy, 2)
        _put(px, img.size, x0 + 4, wy, world["fire"][1] if f > -0.5 else world["fire"][0])
        _put(px, img.size, x0 + 4, wy + 1, world["fire"][0] if f < 0.6 else world["fire"][1])
    for y in range(ground - 5, ground + 1):                  # the furnace door
        for x in range(x0 + 2, x0 + 7):
            if y > ground - 4 or 3 <= x - x0 <= 5:
                inner = 3 <= x - x0 <= 5 and y > ground - 3
                f = _flicker(t, x, y)
                c = world["fire"][1] if inner else world["fire"][0]
                if inner and f > 0.5:
                    c = (255, 246, 200)
                elif inner and f < -0.7:
                    c = world["fire"][0]
                _put(px, img.size, x, y, c)
    path = [(x0 + 4 + int(round(i * 0.45 + 0.8 * math.sin(i * 0.45))), ground - 40 - int(i * 0.85)) for i in range(22)]
    _smoke(img, path, world["smoke"], world["sky"][2], t, 4, 12)
    return 11


# ---- characters (drawn small, outlined in the world's ink) ----
# Each character is drawn at a time t in 0..1 (one loop of its animation) or, t=None, in its still pose:
# the smallest one (lowest flames, eyes open, no glow), so that every animated frame, drawn whole over the
# still character baked into the page, covers it completely.
FRAMES_ANIM = 16          # one loop of a character's animation
HERO_MARGIN = 8           # art pixels around a character (left, top, right) for its glow and sparks


def _blink(t):
    return t is not None and int(t * FRAMES_ANIM) == 13


def _wave(t, k=1, phase=0.0):
    """A loop-continuous wave in -1..1 (k whole cycles per loop)."""
    return math.sin(2 * math.pi * (k * t + phase))


def _outline(spr, ink):
    w, h = spr.size
    src, out = spr.load(), spr.copy()
    dst = out.load()
    for y in range(h):
        for x in range(w):
            if src[x, y][3] == 0:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h and src[nx, ny][3] > 0:
                        dst[x, y] = rgba(ink)
                        break
    return out


def _robe(px, cx, top, bottom, robe, trim, ink, flare=4):
    shade, lit = mix(robe, ink, 0.35), mix(robe, trim, 0.25)
    for y in range(top, bottom + 1):
        half = 3 + (y - top) * flare // max(1, bottom - top)
        for x in range(cx - half, cx + half + 1):
            px[x, y] = shade if x <= cx - half + 1 else (lit if x >= cx + half - 1 else rgba(robe))
        if y > top + 2:
            px[cx, y] = rgba(trim)
    for x in range(cx - 3 - flare, cx + 4 + flare):
        px[x, bottom] = rgba(trim)


def sage(world, t=None):
    """Adept: a hooded sage with a white beard and a staff crowned by an orb that pulses (18 x 30)."""
    spr = Image.new("RGBA", (18, 30), (0, 0, 0, 0))
    px = spr.load()
    robe, ink = world["robe"], world["ink"]
    cx = 7
    _robe(px, cx, 11, 28, robe, world["trim"], ink)
    for y in range(3, 12):                  # the hood
        for x in range(cx - 4, cx + 5):
            if math.hypot(x - cx, (y - 7) * 1.1) <= 4.6:
                px[x, y] = rgba(robe) if x > cx - 3 else mix(robe, ink, 0.35)
    for y in range(6, 10):
        for x in range(cx - 2, cx + 3):
            px[x, y] = rgba(world["skin"])
    eye = mix(world["skin"], ink, 0.45) if _blink(t) else rgba(ink)
    px[cx - 1, 7] = eye
    px[cx + 1, 7] = eye
    for i, y in enumerate(range(9, 15)):    # the beard
        half = max(0, 2 - i // 2)
        for x in range(cx - half, cx + half + 1):
            px[x, y] = rgba(world["beard"])
    sx = cx + 6                             # the staff
    for y in range(4, 29):
        px[sx, y] = rgba(world["staff"])
    for x in range(cx + 3, sx):
        px[x, 15] = mix(robe, ink, 0.35)
    px[sx - 1, 15] = rgba(world["skin"])
    orb = world["glow"] if t is None else mix(world["glow"], (255, 255, 255), 0.25 + 0.25 * _wave(t))
    for y in range(0, 4):                   # its orb
        for x in range(sx - 2, sx + 3):
            if math.hypot(x - sx, y - 1.5) <= 1.9:
                px[x, y] = rgba(orb)
    px[sx, 1] = (255, 255, 255, 255)
    return _outline(spr, ink)


def alchemist(world, t=None):
    """Azoth: an alchemist in a tall pointed hat, holding up a flask of glowing mercury (18 x 32)."""
    spr = Image.new("RGBA", (18, 32), (0, 0, 0, 0))
    px = spr.load()
    robe, ink, hat = world["robe"], world["ink"], world["hat"]
    cx = 8
    _robe(px, cx, 14, 30, robe, world["trim"], ink, flare=5)
    for i in range(9):                      # the pointed hat, its tip bent back
        half = i // 2
        for x in range(cx - half, cx + half + 1):
            px[x - (1 if i < 3 else 0), 1 + i] = rgba(hat)
    for x in range(cx - 6, cx + 7):         # its brim
        px[x, 10] = rgba(hat)
    px[cx + 1, 3] = rgba(world["trim"])     # a star on the hat
    for y in range(11, 14):                 # the face
        for x in range(cx - 2, cx + 3):
            px[x, y] = rgba(world["skin"])
    eye = mix(world["skin"], ink, 0.45) if _blink(t) else rgba(ink)
    px[cx - 1, 12] = eye
    px[cx + 1, 12] = eye
    for x in range(cx + 2, cx + 7):         # the arm raised forward
        px[x, 17 - (x - cx - 2) // 2] = mix(robe, ink, 0.35)
    fx, fy = cx + 7, 11                     # the flask in hand, its mercury swirling
    liquid = world["glow"] if t is None else mix(world["glow"], (255, 255, 255), 0.2 + 0.2 * _wave(t, 2))
    px[fx, fy + 4] = rgba(world["skin"])
    for y in range(fy - 2, fy + 4):
        for x in range(fx - 2, fx + 3):
            if math.hypot(x - fx, (y - fy - 1) * 1.1) <= 2.4:
                px[min(17, x), y] = rgba(liquid)
    px[fx, fy - 3] = rgba(world["glow"])
    shine = (fx, fy) if t is None else (fx + (1 if _wave(t) > 0.3 else -1 if _wave(t) < -0.3 else 0), fy + 1)
    px[min(17, shine[0]), shine[1]] = (255, 255, 255, 255)
    return _outline(spr, ink)


def salamander(world, t=None):
    """Calcinator: a fire salamander on a rock, flames dancing along its back (28 x 16)."""
    spr = Image.new("RGBA", (28, 16), (0, 0, 0, 0))
    px = spr.load()
    body, belly, ink = world["body"], world["belly"], world["ink"]
    rock = mix(world["land"][3], world["rim"], 0.12)
    for y in range(11, 16):                 # the rock
        for x in range(3 + (15 - y), 24 - (15 - y) // 2):
            px[x, y] = rgba(rock) if (x + y) % 5 else mix(rock, world["rim"], 0.25)
    for x in range(4, 22):                  # the body: head at the left, tail curling off the right
        y0 = 9 if x < 18 else 9 - (x - 18) // 2
        px[x, y0] = rgba(body)
        px[x, y0 + 1] = rgba(belly) if 6 < x < 17 else rgba(body)
        if 5 < x < 16:
            px[x, y0 - 1] = rgba(body)
    for x in (22, 23, 24):                  # the tail's curl
        px[x, 6 - (x - 22)] = rgba(body)
    px[24, 3] = rgba(body)
    for y in range(7, 11):                  # the head
        for x in range(1, 6):
            if math.hypot(x - 3, (y - 9) * 1.2) <= 2.3:
                px[x, y] = rgba(body)
    px[2, 8] = rgba(ink) if not _blink(t) else rgba(body)
    px[3, 8] = (255, 255, 255, 255) if not _blink(t) else rgba(body)
    for x in (6, 15):                       # legs
        px[x, 11] = rgba(body)
        px[x - 1, 12] = rgba(body)
    for x in (8, 11, 14):                   # spots
        px[x, 8] = rgba(belly)
    for i, x in enumerate(range(6, 17)):    # the flames along the back: never lower than the still pose
        low = 2 + (1 if i % 3 == 1 else 0)
        hgt = low if t is None else low + max(0, int(round(1.2 + 1.6 * _wave(t, 2, i * 0.27) + 0.6 * _wave(t, 3, i * 0.13))))
        for y in range(max(0, 8 - hgt), 8):
            tip = y <= 8 - hgt + 1
            px[x, y] = rgba(world["flame"][1] if tip else world["flame"][0])
    return _outline(spr, ink)


def stargazer(world, t=None):
    """Athanor: a hooded star-gazer in a long cloak, a lantern held out on a pole (20 x 30)."""
    spr = Image.new("RGBA", (20, 30), (0, 0, 0, 0))
    px = spr.load()
    robe, ink = world["robe"], world["ink"]
    cx = 7
    _robe(px, cx, 10, 28, robe, world["trim"], ink, flare=5)
    for y in range(2, 11):                  # the hood, tipped back to look up
        for x in range(cx - 4, cx + 5):
            if math.hypot(x - cx, (y - 6) * 1.05) <= 4.4:
                px[x, y] = rgba(robe) if x > cx - 3 else mix(robe, ink, 0.35)
    px[cx - 3, 1] = rgba(robe)
    for y in range(5, 8):                   # the shadowed face, two eyes catching the light
        for x in range(cx, cx + 4):
            px[x, y] = mix(robe, ink, 0.7)
    if not _blink(t):
        px[cx + 1, 5] = rgba(world["trim"])
        px[cx + 3, 5] = rgba(world["trim"])
    for x in range(cx + 3, cx + 10):        # the pole
        px[x, 14 - (x - cx - 3) // 3] = rgba(world["land"][0])
    lx, ly = cx + 11, 14                    # the lantern, its flame flickering
    flame = world["glow"] if t is None else mix(world["glow"], (255, 255, 255), 0.15 + 0.2 * _wave(t, 3) + 0.1 * _wave(t, 5, 0.3))
    for y in range(ly, ly + 5):
        for x in range(lx - 2, lx + 1):
            px[x, y] = rgba(flame) if 0 < y - ly < 4 else rgba(world["land"][1])
    px[lx - 1, ly + 2] = (255, 255, 255, 255)
    px[lx - 1, ly - 1] = rgba(world["land"][1])
    return _outline(spr, ink)


HEROES = {"sage": sage, "alchemist": alchemist, "salamander": salamander, "stargazer": stargazer}


# ---- the dogs (2026-11-29, the user's request) ----
# One per world, sitting beside its landmark, facing it: Calcinator a German Shepherd x dachshund, Azoth a
# husky, Adept a Windhund (a slender fawn sighthound), Athanor a Jack Russell. Animated, each wags its tail
# (four wags a loop) and flicks its back ear now and then. Grids: one key per art pixel ("." clear),
# outlined in the world's ink; "root" is where the tail starts, "tk" its colour.
DOGS = {
    "shepherd": dict(
        pal={"k": (58, 46, 42), "t": (212, 142, 70), "d": (160, 100, 48), "n": (16, 12, 10), "m": (66, 48, 40)},
        grid=["....k..k..........",
              "....kk.kk.........",
              "....kkkkkk........",
              "...tkkkkkkk.......",
              "..ttnttkkkk.......",
              "nttttttttkk.......",
              ".mmmttttttk.......",
              "....mtttttkk......",
              ".....ttttkkkkk....",
              ".....tttkkkkkkkk..",
              ".....tttkkkkkkkkk.",
              ".....tt.tkkkkkkkk.",
              ".....tt.ttkkkkkkd.",
              "....ttt.ttttttttd."],
        root=(17, 12), tail="bushy", tk="k"),
    "husky": dict(
        pal={"g": (112, 120, 134), "h": (62, 68, 82), "w": (238, 240, 244), "n": (18, 16, 22), "e": (96, 190, 255)},
        grid=["....h..h..........",
              "....hh.hh.........",
              "....hhhhhh........",
              "...whhhhhhh.......",
              "..wwwehhhhh.......",
              "nwwwwwwwwhh.......",
              ".wwwwwwwwhg.......",
              "....wwwwwhgg......",
              ".....wwwwgggggg...",
              ".....wwwgggggggg..",
              ".....wwwggggggggg.",
              ".....ww.wwggggggg.",
              ".....ww.wwwgggggw.",
              "....www.wwwwwwwww."],
        root=(16, 9), tail="curl", tk="g"),
    "sighthound": dict(     # a blue-grey greyhound: a long narrow head, a rose ear, deep chest, tucked waist, thin legs
        pal={"f": (150, 156, 170), "d": (98, 104, 120), "n": (22, 18, 24), "c": (236, 236, 240), "e": (70, 74, 88)},
        grid=["......ee..........",
              "....fffee.........",
              "..ffffnff.........",
              "nffffffff.........",
              ".....ffff.........",
              "......fff.........",
              "......ffff........",
              ".....cffff........",
              ".....cfffff.......",
              ".....ccffffff.....",
              "......c...ffff....",
              "......c....fffd...",
              "......c....fffd...",
              "......c...ffffd...",
              "......c...fff.....",
              ".....cc..ffff....."],
        root=(13, 14), tail="thin", tk="d"),
    "jackrussell": dict(
        pal={"w": (244, 240, 232), "b": (180, 102, 46), "n": (18, 12, 10)},
        grid=["...bb..bb....",
              "..bbbbbbbb...",
              "..bbbnbbbb...",
              "nwwwwbbbb....",
              ".wwwwwwbb....",
              "...wwwwwww...",
              "...wwwwwwwww.",
              "...wwwwwwwbbw",
              "...ww.wwwwwww",
              "...ww.wwwwww.",
              "..www.wwwwww."],
        root=(12, 6), tail="stub", tk="w"),
}
DOG_PAD = (1, 2)          # art pixels left of and above the grid on the dog's canvas (outline, the ear's flick)


def _tail(kind, t):
    """The tail's pixels from its root, at time t (None: still, at rest)."""
    a = 0.0 if t is None else math.sin(2 * math.pi * 4 * t)
    if kind == "bushy":                     # hangs low behind and sweeps
        pts = []
        for i in range(1, 5):
            y = int(round(-0.2 * i + a * 0.45 * i))
            pts += [(i, y), (i, y + 1)] if i > 1 else [(i, y)]
        return pts
    if kind == "curl":                      # curled up over the hip, swaying
        k = int(round(a))
        return [(1, 0), (2, -1), (2 + k, -2), (2 + k, -3), (1 + k, -4), (k, -4)]
    if kind == "thin":                      # long and thin along the ground, its tip lifting
        k = int(round(1 + a))
        return [(1, 0), (2, 1), (3, 1), (4, 1), (5, 1 - k)]
    k = int(round(a))                       # "stub": short and upright, flicking
    return [(1, 0), (1 + max(0, k), -1), (1 + k, -2)]


def dog(world, t=None):
    """The world's dog, sitting, facing left, on a canvas with room for its tail and ears: (sprite, feet row)."""
    d = DOGS[world["dog"]]
    grid = d["grid"]
    H, W = len(grid), max(len(r) for r in grid)
    ox, oy = DOG_PAD
    spr = Image.new("RGBA", (W + 8, H + 4), (0, 0, 0, 0))
    px = spr.load()
    flick = t is not None and int(t * FRAMES_ANIM) in (9, 10)
    for y, row in enumerate(grid):
        for x, k in enumerate(row):
            if k != ".":
                lift = 1 if flick and y <= 1 and x >= 7 else 0     # the back ear twitches up
                px[x + ox, y + oy - lift] = rgba(d["pal"][k])
    rx, ry = d["root"]
    for dx, dy in _tail(d["tail"], t):
        x, y = rx + dx + ox, ry + dy + oy
        if 0 < x < spr.width - 1 and 0 < y < spr.height - 1:
            px[x, y] = rgba(d["pal"][d["tk"]])
    lit = [(x, y) for y in range(1, spr.height) for x in range(spr.width) if px[x, y][3] and not px[x, y - 1][3]]
    for x, y in lit:      # the sky's light on its back, head and ears: a dark coat stands off dark ground
        px[x, y] = mix(px[x, y], world["rim"], 0.5)
    return _outline(spr, world["ink"]), oy + H - 1

# Each character's light (in its own pixels) and its glow: base radius, how far it breathes, flicker
LIGHTS = {"sage": (13, 1, 5.0, 1.2, 0.0), "alchemist": (15, 12, 5.0, 1.0, 0.0),
          "salamander": (11, 4, 5.5, 1.0, 0.8), "stargazer": (17, 16, 5.5, 1.0, 0.9)}


def _halo(img, cx, cy, r, colour):
    """A dithered glow around a light, mixed into the picture."""
    px = img.load()
    for y in range(int(cy - r), int(cy + r) + 1):
        for x in range(int(cx - r), int(cx + r) + 1):
            d = math.hypot(x - cx, y - cy)
            if 0 <= x < img.size[0] and 0 <= y < img.size[1] and d <= r and BAYER4[y % 4][x % 4] < (r - d) * 4:
                px[x, y] = mix(px[x, y], colour, 0.35)


def _halo_layer(img, cx, cy, r, colour, alpha=96):
    """The same glow as see-through pixels on a transparent layer (an animation frame over the page)."""
    px = img.load()
    for y in range(int(cy - r), int(cy + r) + 1):
        for x in range(int(cx - r), int(cx + r) + 1):
            d = math.hypot(x - cx, y - cy)
            if 0 <= x < img.size[0] and 0 <= y < img.size[1] and d <= r and BAYER4[y % 4][x % 4] < (r - d) * 4:
                px[x, y] = tuple(colour[:3]) + (alpha,)


def _light_radius(hero, t):
    _x, _y, r, breathe, flicker = LIGHTS[hero]
    if t is None:
        return r
    return r + breathe * _wave(t) + flicker * 0.5 * _wave(t, 3, 0.2) + flicker * 0.3 * _wave(t, 7, 0.6)


def hero_strip(family, frames=FRAMES_ANIM):
    """The character's animation: `frames` frames, each the whole character at time t with its glow (and
    the alchemist's bubbles, the sage's spark) on a transparent layer, HERO_MARGIN art pixels around it
    (none below). Enlarged to screen pixels; place it at (hero x - HERO_MARGIN, hero y - HERO_MARGIN)."""
    world = WORLDS[family]
    f0 = hero_frame(family, 0.0)
    W, H = f0.size
    strip = Image.new("RGBA", (W, H * frames), (0, 0, 0, 0))
    for k in range(frames):
        strip.paste(hero_frame(family, k / float(frames)), (0, H * k))
    return enlarge(strip)


def hero_frame(family, t):
    """One frame of the character at time t (art pixels): it, its glow and its particles on a transparent
    layer, HERO_MARGIN art pixels around it (none below); place it at (hero x - HERO_MARGIN, hero y - HERO_MARGIN)."""
    world = WORLDS[family]
    name = world["hero"]
    still = HEROES[name](world)
    M = HERO_MARGIN
    W, H = still.width + 2 * M, still.height + M
    lx, ly = LIGHTS[name][:2]
    k = int(round(t * FRAMES_ANIM))
    f = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    _halo_layer(f, M + lx, M + ly, _light_radius(name, t), world["glow"])
    fp = f.load()
    if name == "alchemist":             # mercury bubbles rising from the flask
        for b in range(3):
            u = (t + b / 3.0) % 1.0
            bx, by = M + 15 + (1 if (b + k // 4) % 2 else 0), M + 8 - int(u * 10)
            if 0 <= by < H:
                fp[bx, by] = tuple(world["glow"][:3]) + (int(230 * (1 - u)) + 25,)
    elif name == "sage":                # a spark circling the orb
        a = 2 * math.pi * t
        fp[int(round(M + lx + 3.4 * math.cos(a))), int(round(M + ly + 3.4 * math.sin(a)))] = (255, 255, 255, 230)
    elif name == "salamander":          # embers lifting off the flames
        for b in range(2):
            u = (t * 2 + b * 0.5) % 1.0
            ex, ey = M + 8 + b * 6 + int(2 * _wave(u)), M + 3 - int(u * 8)
            if 0 <= ey < H:
                fp[ex, ey] = tuple(world["flame"][0][:3]) + (int(220 * (1 - u)) + 35,)
    f.alpha_composite(HEROES[name](world, t), (M, 0 + M))
    return f


LAYOUT = {}       # (family, w, h, variant) -> {"hero": bbox, "dog": bbox or None} in art pixels (set by compose)


def compose(family, w, h, variant=0, glow=True, t=None, calm=False, orb_at=None):
    """The plugin's world, w x h art pixels, and where its character stands: (picture, (x, y)). glow=False
    leaves the character's light unlit. t (0..1): the world at that moment of its loop (the character with its
    light and particles, smoke, fires, twinkling stars, the dog's tail); None: the still world. Every t draws
    the same land: the random choices are made the same way whatever t is. calm=True: only the sky and the
    land, without the sun or moon, the landmark, the dog or the character (the source of the glass panels:
    critique 8, their glows had shown through behind values)."""
    world = WORLDS[family]
    rnd = random.Random(world["seed"] * 1000 + variant)
    img = Image.new("RGBA", (w, h), (0, 0, 0, 255))
    shapes = Image.new("RGBA", (w, h), (0, 0, 0, 0)) if calm else img    # calm: the shapes go nowhere
    horizon = int(h * (0.6 if world["terrain"] == "peaks" else 0.64))
    narrow = w < 110
    orb_x = int(w * (orb_at if orb_at is not None else (0.5 if narrow else 0.56 + 0.08 * ((variant % 3) - 1))))
    orb_r = max(6, int(min(h, w * 1.2) * (0.13 if world["orb"] == "moon" else 0.17)))
    orb_y = horizon - orb_r // 3 if world["orb"] == "sun" else int(horizon * 0.42)
    _sky(img, horizon, world, rnd, t)
    _orb(shapes, orb_x, orb_y, orb_r, world, horizon)
    land, rim = world["land"], world["rim"]
    peaks = world["terrain"] == "peaks"
    far = _ridge(w, horizon + (-6 if peaks else 1), 5 if peaks else 3, rnd, peaks)
    _fill_land(img, far, land[0], rim, orb_x, snow=peaks)
    lx = 2 if narrow else int(w * 0.12)
    ground = min(far[lx:lx + 24]) + 1 if not peaks else max(far[lx:lx + 12]) + 3
    mid = _ridge(w, horizon + int(h * 0.12), 4, rnd, peaks)
    lm = world["landmark"]
    lw, lm_box, lm_body = 0, None, None     # lm_box: what a window must frame of it; lm_body: all of it
    if lm == "temple":
        lw = _temple(shapes, lx, ground, world)
        lm_box = lm_body = (lx - 1, ground - 21, lx + lw + 1, ground)
    elif lm == "kiln":
        gk = horizon + int(h * 0.12) - 1
        lw = _kiln(shapes, lx, gk, world, rnd, t)
        lm_box = (lx - 1, gk - 34, lx + lw + 6, gk - 10)          # its chimney and the smoke leaving it
        lm_body = (lx - 1, gk - 34, lx + lw + 6, gk)
    elif lm == "tower":
        gt = horizon + int(h * 0.12) - 2
        lw = _tower(shapes, lx, gt, world, t)
        lm_box = (lx - 1, gt - 46, lx + lw + 4, gt - 22)          # its roof and the smoke leaving it
        lm_body = (lx - 1, gt - 46, lx + lw + 4, gt)
    _fill_land(img, mid, land[1], rim, orb_x)
    bank = None
    if world["terrain"] == "marsh":
        _water(img, horizon + int(h * 0.1), horizon + int(h * 0.19), world, orb_x, rnd)
        bank = horizon + int(h * 0.1) - 1
        lw = _alembic(shapes, lx, bank, world, t)
        lm_box = lm_body = (lx - 1, bank - 28, lx + lw + 1, bank + 1)
    if world["terrain"] == "ash":
        _cracks(img, mid, world["crack"], rnd, max(3, w // 22))
    near = _ridge(w, horizon + int(h * 0.24), 5, rnd)
    name = world["hero"]
    hero = HEROES[name](world)
    M = HERO_MARGIN
    hx = max(M, min(int(w * 0.74), w - hero.width - M))   # room for its glow inside the picture
    front_dog, dog_box = None, None
    if "dog" in world:                     # the dog sits beside the landmark, on its ground, clear of the character;
        spr, feet = dog(world, t)          # where that is too narrow, in front of the landmark on the near ground
        ox = DOG_PAD[0]
        dx = lx + lw + 1 - ox
        if dx + spr.width - 3 <= hx - 1 and dx + spr.width <= w:
            gy = bank if bank is not None else min(mid[min(w - 1, dx + ox + 5)], mid[min(w - 1, dx + ox + 12)])
            shapes.alpha_composite(spr, (dx, gy - feet))
            b = spr.getbbox()
            dog_box = (dx + b[0], gy - feet + b[1], dx + b[2], gy - feet + b[3])
        elif max(0, lx - ox) + spr.width - 3 <= hx - 1:
            front_dog = (spr, feet, max(0, lx - ox))
    _fill_land(img, near, land[2], rim, orb_x)
    if front_dog:
        spr, feet, dx = front_dog
        gy = min(near[min(w - 1, dx + DOG_PAD[0] + 5)], near[min(w - 1, dx + DOG_PAD[0] + 12)])
        shapes.alpha_composite(spr, (dx, gy - feet))
        b = spr.getbbox()
        dog_box = (dx + b[0], gy - feet + b[1], dx + b[2], gy - feet + b[3])
    if world["terrain"] == "ash":
        _cracks(img, near, world["crack"], rnd, max(3, w // 18))
    gnd = min(near[hx:hx + hero.width])
    hy = max(M, gnd - hero.height + (2 if name != "salamander" else 4))
    if calm:
        pass
    elif t is not None:                    # the character at time t: its light, particles and pose
        img.alpha_composite(hero_frame(family, t), (hx - M, hy - M))
    else:
        if glow:
            _halo(img, hx + LIGHTS[name][0], hy + LIGHTS[name][1], _light_radius(name, None), world["glow"])
        img.alpha_composite(hero, (hx, hy))
    front = _ridge(w, h - max(3, int(h * 0.05)), 2, rnd)
    _fill_land(img, front, land[3], rim, orb_x)
    if not calm:
        LAYOUT[(family, w, h, variant)] = {"hero": (hx - 1, hy - 1, hx + hero.width + 1, hy + hero.height + 1), "dog": dog_box,
                                           "landmark": lm_box, "landmark body": lm_body,
                                           "orb": (orb_x - orb_r - 2, orb_y - orb_r - 2, orb_x + orb_r + 3,
                                                   min(orb_y + orb_r + 3, horizon + 1))}
    return img, (hx, hy)


def scene(family, w, h, variant=0, glow=True, t=None, calm=False, orb_at=None):
    """The plugin's world, w x h art pixels (enlarge() it). variant: another view of the same world (its
    land and stars move; the landmark and the character stay). t: that moment of its animation (compose). orb_at: where
    the sun or moon stands (a fraction of the width), else the view's own place."""
    return cap_light(compose(family, w, h, variant, glow, t, calm, orb_at)[0])


def vignette(family, w, h, t=None):
    """A low window's own view of the world, w x h art pixels (critique 11: MAIN had shown none of the world, and
    the dog, sitting against its landmark, could never be framed whole in a crop): the plugin's dog on its ground
    under its sky, the far land behind. t: that moment of the loop (the tail wags, the stars twinkle)."""
    world = WORLDS[family]
    rnd = random.Random(world["seed"] * 1000 + 911)
    img = Image.new("RGBA", (w, h), (0, 0, 0, 255))
    spr, feet = dog(world, t)
    b = spr.getbbox()
    ground = h - 2                                         # the dog's feet, a little above the window's floor
    horizon = max(3, ground - (b[3] - b[1]) // 2)          # the far land at the dog's shoulder
    peaks = world["terrain"] == "peaks"
    orb_x = int(w * 0.82)
    _sky(img, horizon, world, rnd, t)
    far = _ridge(w, horizon + (-2 if peaks else 0), 2 if peaks else 1, rnd, peaks)
    _fill_land(img, far, world["land"][0], world["rim"], orb_x, snow=peaks)
    mid = _ridge(w, ground - 1, 1, rnd)
    _fill_land(img, mid, world["land"][1], world["rim"], orb_x)
    dx = int(w * 0.3) - (b[0] + b[2]) // 2
    img.alpha_composite(spr, (dx, ground - feet))
    near = _ridge(w, h - 1, 0, rnd)
    _fill_land(img, near, world["land"][2], world["rim"], orb_x)
    return cap_light(img)


# Far props (critiques 12 and 13): what a window with no subject of its own shows, so no window is a bare swatch of
# land. Each is a dark body rim-lit on top like the dogs (critique 13: the first ones were land-coloured smudges, 1.16:1
# against their ground), 10-15 art pixels tall (a one-row strip window is 18), set in the window's left or right third,
# and has one small motion: a sway, a flicker or a glint. A page never shows one twice (skin_kit.plan_windows), and
# Calcinator, with the most such windows, has eight, so none repeats across its pages. Device check after critique 13:
# the reeds' one-pixel diagonal stems merged with their ink outline into a checkered blob, so they are upright cattails
# with a gap between stems; the crucible was the brazier's twin (a glowing bowl on legs) on PLATTER, so that slot is a
# grindstone throwing sparks.
PROPS = {"AZOTH": ("reeds", "heron", "menhir", "lilypads"),
         "CALCINATOR": ("cairn", "cart", "deadtree", "anvil", "bellows", "amphora", "grindstone", "brazier"),
         "ATHANOR": ("comet", "crag", "cairn", "menhir"), "ADEPT": ("obelisk", "palm", "ruin", "cairn")}
SKY_PROPS = ("comet",)          # props that stand in the sky, not on the ground
_PROP_ROWS = {
    "reeds": ("..l..........", ".dm......l...", ".dm.....dm...", ".dm..l..dm...", ".dm.dm..dm...", "..l.dm..dm...",
              "..l.dm...l..l", "..l.dm...l.dm", "..l..l...l.dm", "..l..l...l.dm", "..l..l...l..l", "..l..l...l..l",
              ".ll..l...l..l", ".ll.ll..ll.ll", "llllllllllll."),
    "heron": ("...ddl.....", "rrdlGld....", "...dll.....", "....dl.....", "....dl.....", "....dll....", "...dlllll..",
              "..dlllllll.", "..dllllldd.", "...dllldd..", "....dd.....", "....m.m....", "....m.m....", "....m.m....",
              "...mm.mm..."),
    "menhir": ("..ll...", ".llll..", ".llml..", ".lFml..", "llFmmd.", "llmFmd.", "llFmmd.", "lmmmmd.", "lmmFmd.",
               "lmmmmdd", "lmmmmdd", "llmmmdd", "lmmmddd", "ddddddd"),
    "lilypads": ("......G........", "...............", "..G........G...", "...r.....r.....", "..rgr...rgr....",
                 "...m.....m.....", ".wwwmw.wwmww...", "wwmmmmwwmmmmww."),
    "cairn": ("....lG....", "...lmmd...", "....dd....", "..llmmmd..", "..lmmmdd..", "...dddd...", ".llmmmmmd.",
              ".lmmmmmdd.", "..ddddddd.", "llmmmmmmdd", "lmmmmmmmdd", "dddddddddd"),
    "cart": ("....dddd..........", "...dmlmmd.........", "..dm.l.md...llllll", "..dllGlld.lmmmmmmd",
             "..dm.l.md.lmmmmmd.", "...dmlmmd.dd...dd.", "....dddd..d.....d."),
    "deadtree": ("d.........d", ".d..d...dd.", "..d.d..d...", "d..dd.d..d.", ".d..ddd.d..", "..d..dd.d..",
                 "...d.dddd..", "....ddd....", ".....dd....", ".....dd....", ".....ddl...", ".....ddl...",
                 "....dddl...", "...ddddll..", "..dFdFdlll."),
    "anvil": ("......G..G.....", "....G..F.......", "rrrrrrrrrrr....", "lllllllllllld..", ".....lmmd......",
              "....lmmmd......", "...lmmmmmd.....", "..dddddddd.....", "..ddddddddd...."),
    "bellows": ("..............l", "............ll.", "dddddddddddl...", "dlllllllllld...", "dlmmmmmmmmld...",
                "dlmmmmmmmmd....", "dlllllllld.....", "dddddddd.......", "..d....d....F.."),
    "amphora": ("...lll...", "..d...d..", "...lml...", "...lmd...", "..lmmmd..", ".lmmmmmd.", "lmmGmmmdd", "lmmmmmmdd",
                "lmmmmmmdd", ".lmmmmdd.", "..lmmdd..", "...ddd...", "..ddddd.."),
    "grindstone": ("....llll.....", "..llmmmmd....", ".lmmmmmmmd...", ".lmmGmmmmd...", "lmmmdddmmmd..",
                   "lmmmdlldmmdll", "lmmmdddmmmd.l", ".lmmmmmmmdFl.", ".lmmmmmmmd.F.", "..dmmmmmd..F.",
                   "...dd.dd.....", "..dl...ld....", ".dl.....ld...", "dd.......dd.."),
    "brazier": ("....F......", "...FgF..F..", "..FgggF.g..", "..gggggF...", ".ddddddddd.", ".dmmmmmmmd.",
                "..dmmmmmd..", "...ddddd...", "....d.d....", "...d...d...", "..d.....d.."),
    "crag": (".....G......", ".....s......", "....ssl.....", "....slm.....", "...slmmd....", "...lmmmd..s.",
             "..slmmmdd.sl", "..lmmmmmd.lm", ".slmmmmmddlm", ".lmmmmmmmdmm", "slmmmmmmmmdm", "lmmmmmmmmmmd",
             "lmmmmmmmmmmd", "lmmmmmmmmmmd", "dddddddddddd"),
    "obelisk": ("..G...", "..l...", ".lld..", ".lmd..", ".lmd..", ".lmd..", ".lmd..", ".lmd..", ".lmd..", ".lmd..",
                ".lmdd.", ".lmmd.", "llmmdd", "lmmmdd", "dddddd"),
    "palm": ("...ll...ll...", "..l..ll.l..l.", ".l....lml...l", "l...llmmll...", "...l..m..l...", "..l...m...l..",
             "......m......", ".....m.......", ".....m.......", ".....m.......", "....m........", "....m........",
             "....m........", "...mm........", "..mmmm......."),
    "ruin": ("llllll......", "lmmmmmd.....", ".dd..dd.....", ".lm..lm.....", ".lm..lm..l..", ".lm..lm..lm.",
             ".lm..lm..lm.", ".lm..lm..lm.", ".lm..lm..lm.", ".lm..lm.llmm", "llmmllmmlmmm", "dddddddddddd"),
}
_PROP_SWAY = {"reeds": 6, "palm": 4}      # the top rows that sway with the frame


def prop_sprite(world, name, t=None, phase=0):
    """One far prop at moment t (None: its still), outlined in the world's ink and rim-lit on top. Keys: d m l the
    body, dark to light (darker than the land, so it stands off it); r rim; g glow; s spark; w water; G a glint that
    shows on two frames of eight; F a flicker between glow and ember."""
    land, rim, glow, ink = world["land"], world["rim"], world["glow"], world["ink"]
    k = None if t is None else int(round(t * FRAMES_ANIM)) % FRAMES_ANIM
    if name == "comet":                    # a light in the sky: its tail flickers, no ink outline
        rows = ["..........gs", ".........sgg", "......rrsg..", "...rrr..s...", ".rr.........", "r..........."]
        if k is not None and k % 3 == 1:
            rows[3] = "...rr...s..."
        elif k is not None and k % 3 == 2:
            rows[4] = "..r........."
        pal = {"g": glow, "s": mix(rim, (255, 255, 255), 0.3), "r": rim}
        h, w = len(rows), max(len(r) for r in rows)
        spr = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        for y, row in enumerate(rows):
            for x, c in enumerate(row):
                if c != ".":
                    spr.putpixel((x, y), rgba(pal[c]))
        return spr
    rows = list(_PROP_ROWS[name])
    sway = _PROP_SWAY.get(name, 0)
    shift = 0 if k is None else (0, 1, 1, 0, 0, -1, -1, 0)[(k + phase) % 8]
    glint = k is not None and (k + phase) % 8 in (0, 1)
    flick = k is None or (k + phase) % 2 == 0
    pal = {"d": mix(ink, land[2], 0.5), "m": land[2], "l": mix(land[2], land[1], 0.6), "r": rim, "g": glow,
           "s": mix(rim, (255, 255, 255), 0.3), "w": mix(world.get("water", land[2]), rim, 0.25)}
    h, w = len(rows), max(len(r) for r in rows) + 2
    spr = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    px = spr.load()
    for y, row in enumerate(rows):
        dx = 1 + (shift if y < sway else 0)
        for x, c in enumerate(row):
            if c == ".":
                continue
            if c == "G":
                if not glint:
                    continue
                col = pal["s"]
            elif c == "F":
                col = glow if flick else mix(glow, land[2], 0.45)
            else:
                col = pal[c]
            if 0 <= x + dx < w:
                px[x + dx, y] = rgba(col)
    lit = [(x, y) for y in range(h) for x in range(w) if px[x, y][3] and (y == 0 or not px[x, y - 1][3])]
    for x, y in lit:                       # the sky's light on its top edges, as on the dogs
        px[x, y] = mix(px[x, y], rim, 0.45)
    return _outline(spr, ink)


def prop_vignette(family, w, h, name, seed=0, t=None):
    """A window with no subject of its own: the plugin's sky and land with one far prop, w x h art pixels. seed varies
    the land and the side the prop stands on (left or right third), so two windows with props never match."""
    world = WORLDS[family]
    rnd = random.Random(world["seed"] * 1000 + 503 + seed)
    img = Image.new("RGBA", (w, h), (0, 0, 0, 255))
    spr = prop_sprite(world, name, t, phase=seed % 8)
    sky = name in SKY_PROPS
    ground = h - 2
    horizon = max(3, min(h - 4, ground - (spr.height * 2) // 3)) if not sky else max(3, int(h * 0.7))
    peaks = world["terrain"] == "peaks"
    left = seed % 2 == 0
    orb_x = int(w * (0.8 if left else 0.2))           # the light on the other side of the prop
    _sky(img, horizon, world, rnd, t)
    side = (0.12 + 0.12 * rnd.random()) if left else (0.76 + 0.12 * rnd.random())
    sx = int((w - spr.width) * side)
    if sky:
        img.alpha_composite(spr, (sx, max(1, int(horizon * 0.25))))
    far = _ridge(w, horizon + (-2 if peaks else 0), 2 if peaks else 1, rnd, peaks)
    _fill_land(img, far, world["land"][0], world["rim"], orb_x, snow=peaks)
    mid = _ridge(w, ground - 1, 1, rnd)
    _fill_land(img, mid, world["land"][1], world["rim"], orb_x)
    if not sky:
        img.alpha_composite(spr, (sx, ground - spr.height + 1))
    near = _ridge(w, h - 1, 0, rnd)
    _fill_land(img, near, world["land"][2], world["rim"], orb_x)
    return cap_light(img)


CAP_KNEE, CAP_LUMA = 190, 218   # luma (0..255): the world's brightest pixel stays a step under the cream values


def cap_light(img, knee=CAP_KNEE, top=CAP_LUMA):
    """Never brighter than a value (critique 11: the campfire's sparks and the stars' twinkle were pure white, over
    the cream values): luma above the knee is folded into knee..top, so a highlight keeps its shading and hue."""
    lum = img.convert("L")
    if lum.getextrema()[1] <= knee:
        return img
    out = img.copy()
    p, lp = out.load(), lum.load()
    k = (top - knee) / float(255 - knee)
    for y in range(out.height):
        for x in range(out.width):
            l = lp[x, y]
            if l > knee:
                s = (knee + (l - knee) * k) / float(l)
                c = p[x, y]
                p[x, y] = (int(c[0] * s), int(c[1] * s), int(c[2] * s)) + tuple(c[3:])
    return out

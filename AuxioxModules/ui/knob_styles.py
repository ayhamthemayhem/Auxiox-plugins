"""knob_styles.py - knob film strips for the Auxiox skins, in several styles (Pillow only).

Every style returns a vertical film strip: `frames` square frames of `size` px, stacked top to
bottom (frame 0 = minimum), which is what the MPC's FilmStrip knob expects. The sweep is 270
degrees; a bipolar knob lights from 12 o'clock. Lighting is fixed (light from above): only the
pointer and the value marks change from frame to frame, so the knob never looks like it wobbles.

Keep strips at or under 16384 px tall (127 frames x 129 px): taller strips have drifted on some
MPC OS versions.

Styles:
    classic   the 2.x knob (art.knob_strip): dark cap, accent value arc
    studio    a refined classic: drop shadow, machined rim, satin cap, short pointer, glowing arc
    metal     brushed aluminium cap on a dark knurled skirt, a ring of LED dots for the value
    vintage   cream cap on a dark knurled skirt, printed scale, skirt marker, accent arc (3:1)
    pixel     8-bit: a ring of LED dots in the accent, a dark cap, a cream pointer (pixel_art.py)
"""

import math

from PIL import Image, ImageDraw, ImageFilter

import art
import pixel_art

SS = art.SS
STYLES = ("classic", "studio", "metal", "vintage", "pixel")


def _layer(S):
    return Image.new("RGBA", (S, S), (0, 0, 0, 0))


def _disc_mask(S, cx, cy, r):
    m = Image.new("L", (S, S), 0)
    ImageDraw.Draw(m).ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)
    return m


def _paste_disc(base, src, cx, cy, r):
    base.paste(src, (0, 0), _disc_mask(base.size[0], cx, cy, r))


def _shadow(S, c, r, dy, blur, alpha):
    sh = _layer(S)
    ImageDraw.Draw(sh).ellipse([c - r, c - r + dy, c + r, c + r + dy], fill=(0, 0, 0, alpha))
    return sh.filter(ImageFilter.GaussianBlur(blur))


def _polar(c, r, deg):
    """Point at `deg` degrees clockwise from 12 o'clock."""
    a = math.radians(deg)
    return c + math.sin(a) * r, c - math.cos(a) * r


def _value_span(v, bipolar):
    a = -135.0 + 270.0 * v
    if bipolar:
        return min(0.0, a), max(0.0, a), abs(v - 0.5) > 0.004
    return -135.0, a, v > 0.004


def _knurl(S, c, r_out, r_in, ridges, dark, light):
    """A knurled skirt: alternating ridges, lit from above."""
    img = _layer(S)
    d = ImageDraw.Draw(img)
    for k in range(ridges):
        a0 = 360.0 * k / ridges
        a1 = a0 + 360.0 / ridges * 0.5
        mid = math.radians((a0 + a1) / 2.0)
        lift = 0.5 + 0.5 * (-math.cos(mid))          # brighter at the top
        col = art._mix(dark, light, 0.35 + 0.65 * lift)
        d.pieslice([c - r_out, c - r_out, c + r_out, c + r_out], a0 - 90, a1 - 90, fill=col)
    ring = _layer(S)
    ImageDraw.Draw(ring).ellipse([c - r_out, c - r_out, c + r_out, c + r_out], fill=dark)
    ring = Image.alpha_composite(ring, img)
    hole = _disc_mask(S, c, c, r_in)
    ring.putalpha(Image.composite(Image.new("L", (S, S), 0), ring.getchannel("A"), hole))
    return ring


def _brushed_cap(S, c, r, top, bottom):
    """Brushed metal: fixed anisotropic sheen (two bright lobes), fine concentric brushing."""
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    px = img.load()
    r2 = r * r
    x0, x1 = int(c - r) - 1, int(c + r) + 2
    for y in range(max(0, x0), min(S, x1)):
        dy = y + 0.5 - c
        for x in range(max(0, x0), min(S, x1)):
            dx = x + 0.5 - c
            d2 = dx * dx + dy * dy
            if d2 > r2:
                continue
            th = math.atan2(dy, dx)
            rr = math.sqrt(d2)
            base = top + (bottom - top) * ((dy / r) * 0.5 + 0.5)
            sheen = 38.0 * math.cos(2.0 * (th + math.radians(55))) ** 2 * (0.4 + 0.6 * rr / r)
            brush = 5.0 * math.sin(rr * 0.9 / SS) + 3.0 * math.sin(rr * 2.3 / SS + 1.3)
            g = max(0.0, min(255.0, base + sheen + brush))
            px[x, y] = (int(g), int(g), int(min(255.0, g + 4)), 255)
    return img


# ---------------------------------------------------------------------------------------------
def studio(size, frames, bipolar, accent, accent_light):
    S, c = size * SS, size * SS / 2.0
    t = max(2.0, size * 0.06) * SS                  # arc thickness
    r_arc = S / 2.0 - t / 2.0 - 2.0 * SS
    r_cap = r_arc - t / 2.0 - size * 0.085 * SS
    box = [c - r_arc, c - r_arc, c + r_arc, c + r_arc]

    base = _layer(S)
    ImageDraw.Draw(base).arc(box, 135, 45, fill=(38, 38, 40, 255), width=int(t))
    if bipolar:
        x, y = _polar(c, r_arc + t * 0.9, 0)
        ImageDraw.Draw(base).ellipse([x - 0.9 * SS, y - 0.9 * SS, x + 0.9 * SS, y + 0.9 * SS], fill=(120, 120, 120, 255))
    base = Image.alpha_composite(base, _shadow(S, c, r_cap, 2.2 * SS, 2.6 * SS, 170))
    _paste_disc(base, art.vgradient(S, S, (98, 98, 100, 255), (16, 16, 18, 255)), c, c, r_cap)        # machined rim
    _paste_disc(base, art.vgradient(S, S, (24, 24, 26, 255), (52, 52, 54, 255)), c, c, r_cap - 1.4 * SS)
    _paste_disc(base, art.vgradient(S, S, (50, 50, 53, 255), (30, 30, 32, 255)), c, c, r_cap - 3.0 * SS)  # satin cap
    hl = _layer(S)
    rc = r_cap - 3.0 * SS
    ImageDraw.Draw(hl).ellipse([c - rc * 0.75, c - rc * 0.98, c + rc * 0.75, c - rc * 0.1], fill=(255, 255, 255, 20))
    base = Image.alpha_composite(base, hl.filter(ImageFilter.GaussianBlur(5 * SS)))

    out = []
    for i in range(frames):
        v = i / (frames - 1.0)
        lo, hi, show = _value_span(v, bipolar)
        a = -135.0 + 270.0 * v
        f = base.copy()
        if show:
            lit = _layer(S)
            ImageDraw.Draw(lit).arc(box, lo - 90.0, hi - 90.0, fill=accent, width=int(t))
            f = Image.alpha_composite(f, lit.filter(ImageFilter.GaussianBlur(2.5 * SS)))
            f = Image.alpha_composite(f, lit)
            tx, ty = _polar(c, r_arc, a)
            ImageDraw.Draw(f).ellipse([tx - t * 0.45, ty - t * 0.45, tx + t * 0.45, ty + t * 0.45], fill=accent_light)
        pw = max(2.2, size * 0.042) * SS
        p0, p1 = _polar(c, rc * 0.48, a), _polar(c, rc * 0.9, a)
        d = ImageDraw.Draw(f)
        d.line([p0, p1], fill=(242, 242, 242, 255), width=int(pw))
        for x, y in (p0, p1):
            d.ellipse([x - pw / 2, y - pw / 2, x + pw / 2, y + pw / 2], fill=(242, 242, 242, 255))
        out.append(art._down(f, size, size))
    return art._stack(out)


# ---------------------------------------------------------------------------------------------
def metal(size, frames, bipolar, accent, accent_light):
    S, c = size * SS, size * SS / 2.0
    n = 21 if size >= 90 else 15                     # LED dots over 270 degrees
    dot = max(1.6, size * 0.028) * SS
    r_led = S / 2.0 - dot - 2.0 * SS
    r_sk = r_led - dot - size * 0.05 * SS
    r_cap = r_sk * 0.74
    angles = [-135.0 + 270.0 * k / (n - 1) for k in range(n)]

    base = _layer(S)
    d = ImageDraw.Draw(base)
    for ang in angles:
        x, y = _polar(c, r_led, ang)
        d.ellipse([x - dot, y - dot, x + dot, y + dot], fill=(46, 46, 48, 255))
    base = Image.alpha_composite(base, _shadow(S, c, r_sk, 2.5 * SS, 3.0 * SS, 190))
    base = Image.alpha_composite(base, _knurl(S, c, r_sk, r_cap - 1.0 * SS, 60 if size >= 90 else 40,
                                              (22, 22, 24, 255), (70, 70, 74, 255)))
    _paste_disc(base, art.vgradient(S, S, (235, 235, 238, 255), (90, 90, 94, 255)), c, c, r_cap)     # bevel
    base = Image.alpha_composite(base, _brushed_cap(S, c, r_cap - 1.2 * SS, 176.0, 128.0))

    out = []
    for i in range(frames):
        v = i / (frames - 1.0)
        a = -135.0 + 270.0 * v
        lo, hi, show = _value_span(v, bipolar)
        f = base.copy()
        lit = _layer(S)
        dl = ImageDraw.Draw(lit)
        step = 270.0 / (n - 1)
        # the anchor dot (the start, or 12 o'clock on a bipolar knob) is fully lit as soon as the value leaves it
        lo_x = lo - step / 2 if (not bipolar or lo == 0.0) else lo
        hi_x = hi + step / 2 if (bipolar and hi == 0.0) else hi
        for k, ang in enumerate(angles):
            if not show:
                level = 0.0
            else:
                level = max(0.0, min(1.0, (min(hi_x, ang + step / 2) - max(lo_x, ang - step / 2)) / step))
            if level <= 0.02:
                continue
            x, y = _polar(c, r_led, ang)
            col = accent_light if abs(ang - a) < step / 2 else accent
            dl.ellipse([x - dot, y - dot, x + dot, y + dot], fill=art._alpha(col, 255 * level))
        if show:
            f = Image.alpha_composite(f, lit.filter(ImageFilter.GaussianBlur(2.2 * SS)))
            f = Image.alpha_composite(f, lit)
        # engraved pointer: a dark groove with a light lower edge
        pw = max(2.0, size * 0.04) * SS
        p0, p1 = _polar(c, r_cap * 0.3, a), _polar(c, r_cap * 0.92, a)
        dd = ImageDraw.Draw(f)
        dd.line([(p0[0], p0[1] + 0.8 * SS), (p1[0], p1[1] + 0.8 * SS)], fill=(235, 235, 235, 200), width=int(pw))
        dd.line([p0, p1], fill=(28, 28, 30, 255), width=int(pw))
        for x, y in (p0, p1):
            dd.ellipse([x - pw / 2, y - pw / 2, x + pw / 2, y + pw / 2], fill=(28, 28, 30, 255))
        out.append(art._down(f, size, size))
    return art._stack(out)


# ---------------------------------------------------------------------------------------------
OFF_ARC = (120, 110, 128, 255)       # a switched-off knob: its value arc in grey (the position is still a setting)


def vintage(size, frames, bipolar, accent, accent_light, off=False):
    """off=True: the knob of a module or section that is off: grey arc without glow, shaded cream cap."""
    S, c = size * SS, size * SS / 2.0
    tick_out = S / 2.0 - 1.5 * SS
    tick_len = max(3.0, size * 0.06) * SS
    arc_t = max(1.8, size * 0.036) * SS              # 4 px on the large knob: the value reads at arm's length
    r_arc = tick_out - tick_len - arc_t / 2.0 - 1.0 * SS
    arc_c = OFF_ARC if off else art._mix(accent, accent_light, 0.25)   # a step lighter than the accent: 3:1 against the panel
    r_sk = r_arc - arc_t / 2.0 - size * 0.035 * SS
    r_cap = r_sk * 0.70
    box = [c - r_arc, c - r_arc, c + r_arc, c + r_arc]

    base = _layer(S)
    d = ImageDraw.Draw(base)
    nt = 11
    for k in range(nt):
        ang = -135.0 + 270.0 * k / (nt - 1)
        major = k in (0, nt - 1) or (bipolar and k == nt // 2)
        r0 = tick_out - tick_len * (1.0 if major else 0.65)
        d.line([_polar(c, r0, ang), _polar(c, tick_out, ang)], fill=(150, 146, 138, 255) if major else (104, 102, 98, 255),
               width=int(max(1.2, size * 0.018) * SS))
    d.arc(box, 135, 45, fill=(40, 38, 36, 255), width=int(arc_t))
    base = Image.alpha_composite(base, _shadow(S, c, r_sk, 2.6 * SS, 3.0 * SS, 200))
    base = Image.alpha_composite(base, _knurl(S, c, r_sk, r_cap - 0.5 * SS, 48 if size >= 90 else 32,
                                              (20, 18, 16, 255), (64, 58, 52, 255)))
    bevel = ((196, 188, 172, 255), (110, 102, 88, 255)) if off else ((255, 250, 238, 255), (150, 138, 116, 255))
    face = ((170, 162, 146, 255), (140, 132, 116, 255)) if off else ((240, 230, 208, 255), (204, 192, 166, 255))
    _paste_disc(base, art.vgradient(S, S, *bevel), c, c, r_cap)   # cream bevel (shaded when off)
    _paste_disc(base, art.vgradient(S, S, *face), c, c, r_cap - 1.6 * SS)
    hl = _layer(S)
    rc = r_cap - 1.6 * SS
    ImageDraw.Draw(hl).ellipse([c - rc * 0.7, c - rc * 0.92, c + rc * 0.7, c - rc * 0.15], fill=(255, 255, 255, 60))
    base = Image.alpha_composite(base, hl.filter(ImageFilter.GaussianBlur(4 * SS)))

    out = []
    for i in range(frames):
        v = i / (frames - 1.0)
        a = -135.0 + 270.0 * v
        lo, hi, show = _value_span(v, bipolar)
        f = base.copy()
        if show:
            lit = _layer(S)
            ImageDraw.Draw(lit).arc(box, lo - 90.0, hi - 90.0, fill=arc_c, width=int(arc_t))
            if not off:
                f = Image.alpha_composite(f, lit.filter(ImageFilter.GaussianBlur(1.6 * SS)))
            f = Image.alpha_composite(f, lit)
        dd = ImageDraw.Draw(f)
        # skirt marker (light) and cap pointer (dark), both turning with the value
        mw = max(2.0, size * 0.04) * SS
        dd.line([_polar(c, r_cap + 1.5 * SS, a), _polar(c, r_sk - 1.0 * SS, a)], fill=(170, 162, 150, 255) if off else (246, 240, 226, 255),
                width=int(mw))
        pw = max(2.0, size * 0.038) * SS
        p0, p1 = _polar(c, rc * 0.18, a), _polar(c, rc * 0.86, a)
        dd.line([p0, p1], fill=(34, 30, 26, 255), width=int(pw))
        for x, y in (p0, p1):
            dd.ellipse([x - pw / 2, y - pw / 2, x + pw / 2, y + pw / 2], fill=(34, 30, 26, 255))
        out.append(art._down(f, size, size))
    return art._stack(out)


def knob_strip(style, size, frames, bipolar, accent, accent_light, off=False, deep=None, reverse=False, position=False):
    """off=True: the switched-off twin (grey arc, shaded cap). Styles other than vintage draw their
    off twin with a grey accent. deep: the plugin family's deep tone (pixel knobs' cap and unlit dots)."""
    if style == "pixel":
        return pixel_art.knob_strip(size, frames, bipolar, accent, accent_light, off=off, reverse=reverse, position=position,
                                    **({"deep": deep} if deep else {}))
    if off and style != "vintage":
        accent = accent_light = vintage.__globals__["OFF_ARC"]
    if style == "classic":
        return art.knob_strip(size, frames, bipolar, accent, accent_light)
    fn = {"studio": studio, "metal": metal, "vintage": vintage}.get(style)
    if fn is None:
        raise SystemExit("unknown knob style %r (one of %s)" % (style, ", ".join(STYLES)))
    if size * frames > 16384:
        print("knob_styles: WARNING: %d x %d strip is taller than 16384 px" % (size, size * frames))
    if style == "vintage":
        return fn(size, frames, bipolar, accent, accent_light, off=off)
    return fn(size, frames, bipolar, accent, accent_light)

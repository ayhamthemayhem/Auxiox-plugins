"""art.py - Punchline's skin graphics (Pillow): knobs, buttons, meters, the shape picture.

Used by make_skin.py. Every function returns a Pillow RGBA image at its final pixel size
(film strips are stacked vertically, one frame under the other). Lighting is fixed: on a knob
only the pointer and the value arc change between frames (moving highlights look fake).

Colours are passed as (r, g, b, a) tuples. Anti-aliasing: shapes are drawn SS times larger and
scaled down.
"""

import math

from PIL import Image, ImageDraw, ImageFilter

SS = 4  # supersampling factor
RETRO = False  # the 8-bit chrome (retro.py, skin_kit.use_retro): switches and meters hand over to their pixel twins


def _mix(a, b, t):
    return tuple(int(round(a[k] + (b[k] - a[k]) * t)) for k in range(len(a)))


def _alpha(c, a):
    return (c[0], c[1], c[2], int(a))


def _stack(frames):
    w, h = frames[0].size
    strip = Image.new("RGBA", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        strip.paste(f, (0, i * h))
    return strip


def _down(img, w, h):
    return img.resize((w, h), Image.LANCZOS)


def vgradient(w, h, top, bottom):
    """A vertical gradient image."""
    img = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(img)
    for y in range(h):
        d.line([(0, y), (w, y)], fill=_mix(top, bottom, y / max(1, h - 1)))
    return img


def hgradient(w, h, stops):
    """A horizontal gradient through stops [(position 0..1, colour), ...]."""
    img = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(img)
    for x in range(w):
        t = x / max(1, w - 1)
        for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
            if p0 <= t <= p1:
                d.line([(x, 0), (x, h)], fill=_mix(c0, c1, (t - p0) / max(1e-9, p1 - p0)))
                break
    return img


def glow(layer, radius):
    """A soft glow from a layer's own pixels (blurred copy)."""
    return layer.filter(ImageFilter.GaussianBlur(radius))


# ---------------------------------------------------------------------------------------------
# Knobs
# ---------------------------------------------------------------------------------------------
def knob_strip(size, frames, bipolar, accent, accent_light):
    """A knob film strip. 270 degree sweep; unipolar arcs start bottom-left, bipolar ones at the top."""
    S = size * SS
    c = S / 2.0
    t = size * 0.075 * SS                       # ring thickness
    r_out = S / 2.0 - 3.0 * SS
    r_mid = r_out - t / 2.0
    r_face = r_out - t - size * 0.07 * SS

    # Fixed parts: track and face (the same in every frame).
    base = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(base)
    box = [c - r_mid, c - r_mid, c + r_mid, c + r_mid]
    d.arc(box, 135, 45, fill=(44, 44, 44, 255), width=int(t))
    if bipolar:
        d.line([(c, c - r_out - 1 * SS), (c, c - r_out + t + 1 * SS)], fill=(90, 90, 90, 255), width=int(1.6 * SS))
    # face: bevel ring lit from above, then the face itself
    ring = vgradient(S, S, (70, 70, 70, 255), (18, 18, 18, 255))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).ellipse([c - r_face, c - r_face, c + r_face, c + r_face], fill=255)
    base.paste(ring, (0, 0), mask)
    inner = r_face - 1.6 * SS
    face = vgradient(S, S, (40, 40, 40, 255), (24, 24, 24, 255))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).ellipse([c - inner, c - inner, c + inner, c + inner], fill=255)
    base.paste(face, (0, 0), mask)
    # a soft highlight in the upper part of the face (fixed light)
    hl = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(hl).ellipse([c - inner * 0.7, c - inner * 0.95, c + inner * 0.7, c - inner * 0.05], fill=(255, 255, 255, 14))
    base = Image.alpha_composite(base, glow(hl, 6 * SS))

    out = []
    for i in range(frames):
        v = i / (frames - 1.0)
        a = -135.0 + 270.0 * v                  # degrees from 12 o'clock, clockwise
        f = base.copy()
        lit = Image.new("RGBA", (S, S), (0, 0, 0, 0))
        dl = ImageDraw.Draw(lit)
        if bipolar:
            lo, hi = (min(0.0, a), max(0.0, a))
            show = abs(v - 0.5) > 0.004
        else:
            lo, hi = -135.0, a
            show = v > 0.004
        if show:
            dl.arc(box, lo - 90.0, hi - 90.0, fill=accent, width=int(t))
            f = Image.alpha_composite(f, glow(lit, 3.0 * SS))
            f = Image.alpha_composite(f, lit)
            # bright tip at the value end
            tip = Image.new("RGBA", (S, S), (0, 0, 0, 0))
            ta = math.radians(a)
            tx, ty = c + math.sin(ta) * r_mid, c - math.cos(ta) * r_mid
            ImageDraw.Draw(tip).ellipse([tx - t * 0.42, ty - t * 0.42, tx + t * 0.42, ty + t * 0.42], fill=accent_light)
            f = Image.alpha_composite(f, tip)
        # pointer
        pa = math.radians(a)
        p0, p1 = r_face * 0.22, r_face * 0.78
        pw = max(2.4, size * 0.045) * SS
        dp = ImageDraw.Draw(f)
        dp.line([(c + math.sin(pa) * p0, c - math.cos(pa) * p0), (c + math.sin(pa) * p1, c - math.cos(pa) * p1)],
                fill=(245, 245, 245, 255), width=int(pw))
        for px, py in ((c + math.sin(pa) * p0, c - math.cos(pa) * p0), (c + math.sin(pa) * p1, c - math.cos(pa) * p1)):
            dp.ellipse([px - pw / 2, py - pw / 2, px + pw / 2, py + pw / 2], fill=(245, 245, 245, 255))
        out.append(_down(f, size, size))
    return _stack(out)


# ---------------------------------------------------------------------------------------------
# Buttons and lights
# ---------------------------------------------------------------------------------------------
UNLIT_FILL = (255, 236, 214, 12)       # warm, almost clear
UNLIT_EDGE = (80, 68, 92, 255)
PUSH_FACE = ((150, 128, 170, 70), (120, 100, 140, 40))   # a momentary key: plum, raised
NEUTRAL_EDGE = (238, 228, 206, 255)    # a plain selection (a segment choice, a bypass): lit, but not violet
NEUTRAL_FILL = (255, 240, 214, 46)     # strong enough that selected differs from unlit by more than its outline
ARMED_EDGE = (130, 118, 140, 255)      # a lit switch of a module that is off: ready, not running


def button_fill(w, h, accent):
    """A lit switch's colour fill on its own (2026-11-28, critique 5): it sits UNDER the switch's caption,
    so the caption stays cream (a fill drawn over it turned it lavender, and ON read dimmer than OFF).
    The button image above it is then drawn with fill=False: outline, top light and LED only."""
    if RETRO:
        import retro
        return retro.button_fill(w, h, accent)
    W, H = w * SS, h * SS
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    mask = Image.new("L", (W, H), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, H - 1], 3 * SS, fill=255)
    img.paste(vgradient(W, H, _alpha(accent, 112), _alpha(accent, 72)), (0, 0), mask)
    return _down(img, w, h)


def button(w, h, on, accent, accent_light, led=False, neutral=False, tone=None, fill=True):
    """See-through button: its caption is drawn in the background underneath and shows through.
    tone (when on): "on" violet (a module, a section IN, a link: running), "monitor" (pass the magenta as
    accent: a listen / solo / mute / stop), "neutral" warm white (a plain selection), "armed" a grey
    outline (on, but its module is off). fill=False (violet and magenta tones): no colour fill, because
    the skin draws button_fill() under the caption instead, so the caption is not tinted."""
    if RETRO:
        import retro
        return retro.button(w, h, on, accent, accent_light, led, neutral, tone, fill)
    tone = tone or ("neutral" if neutral else "on")
    W, H = w * SS, h * SS
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    r = 3 * SS
    d = ImageDraw.Draw(img)
    if on and tone == "neutral":
        d.rounded_rectangle([0, 0, W - 1, H - 1], r, fill=NEUTRAL_FILL)
        d.rounded_rectangle([SS, SS, W - 1 - SS, H - 1 - SS], r, outline=NEUTRAL_EDGE, width=2 * SS)
        d.line([(r, 3 * SS), (W - r, 3 * SS)], fill=(255, 248, 238, 60), width=SS)
    elif on and tone == "armed":
        d.rounded_rectangle([0, 0, W - 1, H - 1], r, fill=(255, 240, 222, 14))
        d.rounded_rectangle([SS, SS, W - 1 - SS, H - 1 - SS], r, outline=ARMED_EDGE, width=2 * SS)
    elif on:
        edge = _mix(accent, (255, 255, 255, 255), 0.55) if tone == "monitor" else accent_light
        if fill:
            lit = vgradient(W, H, _alpha(accent, 112), _alpha(accent, 72))
            mask = Image.new("L", (W, H), 0)
            ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, H - 1], r, fill=255)
            img.paste(lit, (0, 0), mask)
        d = ImageDraw.Draw(img)
        d.rounded_rectangle([SS, SS, W - 1 - SS, H - 1 - SS], r, outline=edge, width=2 * SS)
        d.line([(r, 3 * SS), (W - r, 3 * SS)], fill=_alpha(edge, 110), width=SS)
    else:
        d.rounded_rectangle([0, 0, W - 1, H - 1], r, fill=UNLIT_FILL, outline=UNLIT_EDGE, width=SS)
        d.line([(r, SS), (W - r, SS)], fill=(255, 240, 222, 20), width=SS)
    if led:
        cx, cy = 18 * SS, H / 2.0
        if on and tone == "armed":
            ImageDraw.Draw(img).ellipse([cx - 4 * SS, cy - 4 * SS, cx + 4 * SS, cy + 4 * SS], outline=ARMED_EDGE, width=int(1.5 * SS))
        elif on:
            core = (255, 248, 238, 255) if tone == "neutral" else (255, 255, 255, 255)
            halo = Image.new("RGBA", (W, H), (0, 0, 0, 0))
            ImageDraw.Draw(halo).ellipse([cx - 7 * SS, cy - 7 * SS, cx + 7 * SS, cy + 7 * SS], fill=(255, 255, 255, 120))
            img = Image.alpha_composite(img, glow(halo, 4 * SS))
            ImageDraw.Draw(img).ellipse([cx - 4 * SS, cy - 4 * SS, cx + 4 * SS, cy + 4 * SS], fill=core)
        else:
            ImageDraw.Draw(img).ellipse([cx - 4 * SS, cy - 4 * SS, cx + 4 * SS, cy + 4 * SS], fill=(98, 86, 110, 255))
    return _down(img, w, h)


def push_button(w, h, pressed, accent, accent_light, part="all"):
    """A momentary button (RANDOMIZE): a raised key, lit from above (a light top edge, a dark lower
    lip), with no LED, so it reads as "press" rather than as a switch with a state. Held: pressed in,
    violet. part (at rest): "face" = the lip and the raised face, drawn into the page UNDER the key's
    text; "edge" = the outline and top light only, the key image over the text (Fill-Under-Text:
    a face drawn over the text dimmed it to 3.6:1 while its module was off)."""
    if RETRO:
        import retro
        return retro.push_button(w, h, pressed, accent, accent_light, part)
    W, H = w * SS, h * SS
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    r = 3 * SS
    if pressed:
        fill = vgradient(W, H, _alpha(accent, 72), _alpha(accent, 112))
        mask = Image.new("L", (W, H), 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, H - 1], r, fill=255)
        img.paste(fill, (0, 0), mask)
        d = ImageDraw.Draw(img)
        d.rounded_rectangle([SS, SS, W - 1 - SS, H - 1 - SS], r, outline=accent_light, width=2 * SS)
        d.line([(r, 2 * SS), (W - r, 2 * SS)], fill=(0, 0, 0, 120), width=2 * SS)       # pressed in: shadow on top
        return _down(img, w, h)
    if part != "edge":
        face = vgradient(W, H - 3 * SS, *PUSH_FACE)
        mask = Image.new("L", (W, H - 3 * SS), 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, H - 3 * SS - 1], r, fill=255)
        lip = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        ImageDraw.Draw(lip).rounded_rectangle([0, 3 * SS, W - 1, H - 1], r, fill=(8, 7, 6, 170))
        img = Image.alpha_composite(img, lip)
        img.paste(face, (0, 0), mask)
    if part == "face":
        return _down(img, w, h)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([0, 0, W - 1, H - 3 * SS - 1], r, outline=(120, 106, 132, 255), width=SS)
    d.line([(r, SS), (W - r, SS)], fill=(255, 246, 234, 110), width=SS)
    return _down(img, w, h)


def power_button(w, h, on, accent, accent_light):
    """A power switch: the button with the standard power symbol, lit (white on accent) when on."""
    base = button(w, h, on, accent, accent_light)
    W, H = w * SS, h * SS
    sym = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(sym)
    cx, cy, r = W / 2.0, H / 2.0 + 1 * SS, 9 * SS
    col = (255, 255, 255, 255) if on else (120, 120, 120, 255)
    d.arc([cx - r, cy - r, cx + r, cy + r], start=-50, end=230, fill=col, width=int(2.2 * SS))
    d.line([(cx, cy - r - 2 * SS), (cx, cy - 1 * SS)], fill=col, width=int(2.2 * SS))
    if on:
        sym = Image.alpha_composite(glow(sym, 3 * SS), sym)
    return Image.alpha_composite(base, _down(sym, w, h))


def hit_led_strip(size, frames, accent, accent_light):
    """A round light that brightens and glows over the frames (frame 0: off)."""
    S = size * SS
    c = S / 2.0
    lens = size * 0.24 * SS
    out = []
    for i in range(frames):
        k = i / (frames - 1.0)
        f = Image.new("RGBA", (S, S), (0, 0, 0, 0))
        if k > 0:
            halo = Image.new("RGBA", (S, S), (0, 0, 0, 0))
            rr = lens * (1.2 + 0.9 * k)
            ImageDraw.Draw(halo).ellipse([c - rr, c - rr, c + rr, c + rr], fill=_alpha(accent, 200 * k))
            f = Image.alpha_composite(f, glow(halo, size * 0.12 * SS))
        d = ImageDraw.Draw(f)
        d.ellipse([c - lens - 2 * SS, c - lens - 2 * SS, c + lens + 2 * SS, c + lens + 2 * SS], fill=(58, 58, 58, 255))
        core = _mix((34, 34, 34, 255), _mix(accent, (255, 255, 255, 255), 0.35 + 0.45 * k), min(1.0, k * 1.4))
        d.ellipse([c - lens, c - lens, c + lens, c + lens], fill=core)
        d.ellipse([c - lens * 0.45, c - lens * 0.75, c + lens * 0.2, c - lens * 0.25], fill=(255, 255, 255, int(40 + 90 * k)))
        out.append(_down(f, size, size))
    return _stack(out)


# ---------------------------------------------------------------------------------------------
# Meters
# ---------------------------------------------------------------------------------------------
def punch_segments(w, shown_db):
    """Segment boxes (x0, x1) of the bipolar punch meter, one per dB from -shown_db to +shown_db."""
    n = int(2 * shown_db)
    step = (w - 2) / n
    return [(1 + round(k * step), 1 + round((k + 1) * step) - 2) for k in range(n)]


def punch_meter_strip(w, h, frames, range_db, shown_db, boost, cut):
    """Bipolar segmented meter: frame i is -range_db + 2*range_db*i/(frames-1) dB; lit segments run
    from the centre to the value (boost right, cut left) and glow; pins at +-shown_db."""
    if RETRO:
        import retro
        return retro.punch_meter_strip(w, h, frames, range_db, shown_db, boost, cut)
    segs = punch_segments(w, shown_db)
    n = len(segs)
    half = n // 2
    track = Image.new("RGBA", (w, h), (14, 11, 18, 255))
    d = ImageDraw.Draw(track)
    for x0, x1 in segs:
        d.rectangle([x0, 2, x1, h - 3], fill=(34, 28, 42, 255))
        d.line([(x0, 2), (x1, 2)], fill=(46, 38, 56, 255))
    out = []
    for i in range(frames):
        db = -range_db + 2.0 * range_db * i / (frames - 1.0)
        shown = max(-shown_db, min(shown_db, db))
        lit_n = int(round(abs(shown)))
        lit = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        dl = ImageDraw.Draw(lit)
        for j in range(lit_n):
            k = half + j if shown > 0 else half - 1 - j
            x0, x1 = segs[k]
            t = j / max(1, half - 1)
            col = _mix(boost[0], boost[1], t) if shown > 0 else _mix(cut[0], cut[1], t)
            dl.rectangle([x0, 2, x1, h - 3], fill=col)
        f = Image.alpha_composite(track, glow(lit, 2.5))
        f = Image.alpha_composite(f, lit)
        ImageDraw.Draw(f).line([(w // 2, 0), (w // 2, h - 1)], fill=(240, 232, 216, 255))
        out.append(f)
    return _stack(out)


def punch_hold_strip(w, h, frames, range_db, shown_db):
    """Transparent strip with a bright marker at the held value's outer segment edge."""
    if RETRO:
        import retro
        return retro.punch_hold_strip(w, h, frames, range_db, shown_db)
    segs = punch_segments(w, shown_db)
    half = len(segs) // 2
    out = []
    for i in range(frames):
        db = -range_db + 2.0 * range_db * i / (frames - 1.0)
        shown = max(-shown_db, min(shown_db, db))
        f = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        m = int(round(abs(shown)))
        if m > 0:
            k = half + m - 1 if shown > 0 else half - m
            x0, x1 = segs[k]
            x = x1 if shown > 0 else x0
            layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
            ImageDraw.Draw(layer).rectangle([x - 1, 0, x + 1, h - 1], fill=(255, 255, 255, 255))
            f = Image.alpha_composite(f, glow(layer, 2.0))
            f = Image.alpha_composite(f, layer)
        out.append(f)
    return _stack(out)


def level_bar_strip(w, h, frames, colours, segment=6, over=None, hot=False):
    """A horizontal segmented bar that fills from the left over the frames (frame 0: empty).
    over = (fraction, colour): segments past that point light in that colour (a meter's red zone)."""
    if RETRO:                    # hot: a level meter (its top blocks run hot in the 8-bit look)
        import retro
        return retro.level_bar_strip(w, h, frames, colours, segment, over, hot)
    track = Image.new("RGBA", (w, h), (13, 10, 17, 255))
    d = ImageDraw.Draw(track)
    xs = list(range(1, w - 1, segment))
    for x in xs:
        d.rectangle([x, 2, min(w - 2, x + segment - 3), h - 3], fill=(34, 28, 42, 255))
    if over:
        ox = int(round(over[0] * (w - 1)))
        d.line([(ox, 0), (ox, h - 1)], fill=(128, 116, 140, 255))
    out = []
    for i in range(frames):
        frac = i / (frames - 1.0)
        lit = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        dl = ImageDraw.Draw(lit)
        edge = 1 + frac * (w - 2)
        for x in xs:
            if x + segment - 3 <= edge or (frac > 0 and x <= edge):
                c = over[1] if over and x >= over[0] * (w - 1) else _mix(colours[0], colours[1], x / w)
                dl.rectangle([x, 2, min(w - 2, x + segment - 3), h - 3], fill=c)
        f = Image.alpha_composite(track, glow(lit, 2.0))
        out.append(Image.alpha_composite(f, lit))
    return _stack(out)


def repeats_strip(w, h, frames, accent, accent_light, trim_db=-12.0, floor_db=-48.0, count=10):
    """The slap's echo pattern for Slap Fbk 0..100 % (frame 0: no feedback): the dry hit in grey,
    then the echoes, the first at the tape stage's -12 dB, each next one lower by the feedback."""
    if RETRO:
        import retro
        return retro.repeats_strip(w, h, frames, accent, accent_light, trim_db, floor_db, count)
    out = []
    step = (w - 8) / float(count)
    bar = max(4, int(step * 0.42))
    for i in range(frames):
        fb = i / (frames - 1.0)
        lit = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = ImageDraw.Draw(lit)
        grey = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        dg = ImageDraw.Draw(grey)
        for k in range(count):
            x = int(round(4 + k * step))
            if k == 0:
                frac = 1.0
            else:
                if k > 1 and fb <= 0.0:
                    break
                db = trim_db + (20.0 * math.log10(fb) * (k - 1) if k > 1 else 0.0)
                frac = (db - floor_db) / (0.0 - floor_db)
                if frac <= 0.0:
                    break
            top = int(round((h - 3) - frac * (h - 6)))
            if k == 0:
                dg.rectangle([x, top, x + bar - 1, h - 3], fill=(92, 92, 92, 255))
            else:
                d.rectangle([x, top, x + bar - 1, h - 3], fill=_mix(accent, accent_light, min(1.0, frac * 1.4)))
        f = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(f).line([(2, h - 2), (w - 3, h - 2)], fill=(44, 44, 44, 255))
        f = Image.alpha_composite(f, grey)
        f = Image.alpha_composite(f, glow(lit, 2.5))
        out.append(Image.alpha_composite(f, lit))
    return _stack(out)


def io_meter_images(w, h, zero_frac, stops):
    """The MPC Meter widget's images: unlit track (with a 0 dB tick) and the fully lit bar."""
    if RETRO:
        import retro
        return retro.io_meter_images(w, h, zero_frac, stops)
    off = Image.new("RGBA", (w, h), (24, 19, 30, 255))
    d = ImageDraw.Draw(off)
    for k in range(1, 11):                       # a tick every 6 dB
        x = int(round(zero_frac * (w - 1) * (1 - k * 6 / 60.0)))
        if x > 0:
            d.line([(x, 0), (x, h - 1)], fill=(46, 38, 56, 255))
    zx = int(round(zero_frac * (w - 1)))
    d.line([(zx, 0), (zx, h - 1)], fill=(128, 116, 140, 255))
    lit = hgradient(w, h, stops)
    ImageDraw.Draw(lit).line([(zx, 0), (zx, h - 1)], fill=(18, 13, 24, 255))
    return off, lit


# ---------------------------------------------------------------------------------------------
# The SHAPER shape picture: a drum hit before (grey, baked into the background) and after
# shaping (accent, two film strips: the attack part follows Attack, the sustain part Sustain;
# one strip per shape, shown with that shape's visibility handle). Illustrative, not a plot of
# the DSP: it shows direction and character, at a glance.
# ---------------------------------------------------------------------------------------------
TOP_DB, BOTTOM_DB = 20.0, -34.0


def _hit_db(t):
    """The un-shaped hit, in dB, over t = 0..1 (fast rise, then a steady decay)."""
    if t < 0.02:
        return -34.0 + 34.0 * (t / 0.02)
    return -30.0 * ((t - 0.02) / 0.98) ** 0.8


def attack_gain_db(t, amount, shape):
    """Attack boost or cut (dB) at t; amount -100..100; shape 0 Sharp, 1 Medium, 2 Round."""
    if shape == 2:                          # Round: one smooth, later swell (no separate onset)
        u = min(1.0, max(0.0, t / 0.28))
        w = math.sin(math.pi * u) ** 1.5 if u < 1.0 else 0.0
    elif t < 0.02:
        w = t / 0.02
    elif shape == 0:
        w = math.exp(-(t - 0.02) / 0.035)
    else:
        w = math.exp(-(t - 0.02) / 0.07)
    return amount / 100.0 * 19.0 * w      # drawn larger than life, so small settings still show


def sustain_gain_db(u, amount, shape):
    """Sustain boost or cut (dB) at u = 0..1 across the tail; shape 0 Linear, 1 Curved, 2 Soft."""
    if shape == 0:
        w = u
    elif shape == 1:
        w = 1.0 - (1.0 - u) ** 3
    else:
        w = u * u * (3.0 - 2.0 * u)
    return amount / 100.0 * (18.0 if amount > 0 else 24.0) * w


def _y(db, h):
    db = max(BOTTOM_DB, min(TOP_DB, db))
    return (TOP_DB - db) / (TOP_DB - BOTTOM_DB) * (h - 1)


def shape_base(w, h, line, fill):
    """The un-shaped hit (for the background)."""
    S = SS
    img = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    pts = [(x * S, _y(_hit_db(x / (w - 1.0)), h) * S) for x in range(w)]
    d.polygon(pts + [((w - 1) * S, (h - 1) * S), (0, (h - 1) * S)], fill=fill)
    d.line(pts, fill=line, width=int(1.5 * S))
    return _down(img, w, h)


def shape_strips(w, h, split, frames, accent, accent_light):
    """Returns ([attack strip per shape], [sustain strip per shape]); strip frames follow -100..100."""
    S = SS
    t_split = split / (w - 1.0)

    def render(x_from, x_to, gain_of):
        W = x_to - x_from
        out = []
        for i in range(frames):
            amount = -100.0 + 200.0 * i / (frames - 1.0)
            pts, base = [], []
            for x in range(x_from, x_to + 1):
                t = x / (w - 1.0)
                db0 = _hit_db(t)
                pts.append(((x - x_from) * S, _y(db0 + gain_of(t, amount), h) * S))
                base.append(((x - x_from) * S, _y(db0, h) * S))
            img = Image.new("RGBA", (W * S + S, h * S), (0, 0, 0, 0))
            d = ImageDraw.Draw(img)
            if abs(amount) > 1e-6:
                d.polygon(pts + base[::-1], fill=_alpha(accent, 90))
            line = Image.new("RGBA", img.size, (0, 0, 0, 0))
            ImageDraw.Draw(line).line(pts, fill=accent_light, width=int(2.5 * S))
            img = Image.alpha_composite(img, glow(line, 2 * S))
            img = Image.alpha_composite(img, line)
            out.append(_down(img.crop((0, 0, W * S, h * S)), W, h))
        return _stack(out)

    attacks = [render(0, split, lambda t, a, s=s: attack_gain_db(t, a, s)) for s in range(3)]
    sustains = [render(split, w, lambda t, a, s=s: sustain_gain_db(max(0.0, (t - t_split) / (1.0 - t_split)), a, s))
                for s in range(3)]
    return attacks, sustains


def ghost(img, alpha=0.32):
    """A control's stand-in while it is hidden: the same image, desaturated and faded."""
    g = img.convert("LA").convert("RGBA")
    a = g.getchannel("A").point(lambda v: int(v * alpha))
    g.putalpha(a)
    return g



def ghost_outline(w, h, dash=6, gap=5):
    """A switch or segment row that does not apply in the current mode: a dashed, half-transparent
    outline with no LED, so a stand-in never looks like (or outranks) a real switch."""
    W, H = w * SS, h * SS
    solid = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(solid).rounded_rectangle([0, 0, W - 1, H - 1], 3 * SS, outline=UNLIT_EDGE[:3] + (130,), width=SS)
    mask = Image.new("L", (W, H), 0)
    dm = ImageDraw.Draw(mask)
    step = (dash + gap) * SS
    for x0 in range(0, W, step):                       # dashes along the top and bottom edges
        dm.rectangle([x0, 0, x0 + dash * SS - 1, H - 1], fill=255)
    side = Image.new("L", (W, H), 0)
    ds = ImageDraw.Draw(side)
    for y0 in range(0, H, step):                       # and along the sides
        ds.rectangle([0, y0, W - 1, y0 + dash * SS - 1], fill=255)
    edge = Image.new("L", (W, H), 0)
    ImageDraw.Draw(edge).rectangle([4 * SS, 0, W - 1 - 4 * SS, H - 1], fill=255)    # top / bottom runs
    keep = Image.composite(mask, side, edge)
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    out.paste(solid, (0, 0), keep)
    return _down(out, w, h)


# ---------------------------------------------------------------------------------------------
# Liquid marble (the page art behind the panels) - pure Python + Pillow, no numpy
# ---------------------------------------------------------------------------------------------
def _hash2(ix, iy, seed):
    n = (ix * 374761393 + iy * 668265263 + seed * 2246822519) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0


def _vnoise(x, y, seed):
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = x - ix, y - iy
    ux, uy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a, b = _hash2(ix, iy, seed), _hash2(ix + 1, iy, seed)
    c, d = _hash2(ix, iy + 1, seed), _hash2(ix + 1, iy + 1, seed)
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy


def _fbm(x, y, seed, octaves=4):
    v, amp, tot = 0.0, 0.5, 0.0
    for o in range(octaves):
        v += amp * _vnoise(x, y, seed + o * 17)
        tot += amp
        x, y = x * 2.03 + 1.7, y * 2.03 - 3.1
        amp *= 0.5
    return v / tot


_FIELDS = {}


def marble_field(w, h, seed, scale=1.7, warp=2.8, step=4):
    """A domain-warped noise field: a list of w * h floats in 0..1 (row by row), computed at 1/step
    resolution and upscaled bicubically in float, so band edges stay smooth. Cached per (size, seed)."""
    key = (w, h, seed, scale, warp, step)
    if key in _FIELDS:
        return _FIELDS[key]
    lw, lh = w // step + 4, h // step + 4
    vals = []
    aspect = w / float(h)
    for j in range(lh):
        for i in range(lw):
            px, py = i / float(lw) * scale * aspect, j / float(lh) * scale
            qx = _fbm(px, py, seed, 3)
            qy = _fbm(px + 5.2, py + 1.3, seed, 3)
            rx = _fbm(px + warp * qx + 1.7, py + warp * qy + 9.2, seed + 7, 3)
            ry = _fbm(px + warp * qx + 8.3, py + warp * qy + 2.8, seed + 7, 3)
            vals.append(_fbm(px + warp * rx, py + warp * ry, seed + 13, 3))
    lo, hi = min(vals), max(vals)
    img = Image.new("F", (lw, lh))
    img.putdata([(v - lo) / (hi - lo) for v in vals])
    big = img.resize((lw * step, lh * step), Image.BICUBIC).crop((2 * step, 2 * step, 2 * step + w, 2 * step + h))
    field = list(big.getdata())
    _FIELDS[key] = field
    return field


def marble(w, h, bands, seed, edge=(10, 6, 18), edge_w=0.045, soft=0.006, weights=None):
    """Liquid marble: the warped field cut into nested colour bands (bands: colours from the
    field's low end to its high end), each edge traced by a thin dark line, like poured paint.
    weights: each band's share of the area (the field is equalised first, so a share is exact)."""
    field = equalised_field(w, h, seed)
    n = len(bands)
    weights = weights or [1.0] * n
    tot = float(sum(weights))
    cuts = [0.0]
    for wt in weights:
        cuts.append(cuts[-1] + wt / tot)
    N = 4096
    lut = []
    b = 0
    for k in range(N):
        t = k / (N - 1.0)
        while b < n - 1 and t > cuts[b + 1]:
            b += 1
        span = cuts[b + 1] - cuts[b]
        frac = (t - cuts[b]) / span if span > 0 else 0.5
        col = bands[b]
        lo_edge = frac * span * n if b > 0 else 1.0          # distance to the band's boundaries, in "equal band" units
        hi_edge = (1.0 - frac) * span * n if b < n - 1 else 1.0
        dist = min(lo_edge, hi_edge)
        if dist < edge_w:
            k2 = max(0.0, (dist - soft) / (edge_w - soft)) if dist > soft else 0.0
            col = _mix(edge, col, k2 * k2)
        lut.append(tuple(col[:3]))
    img = Image.new("RGB", (w, h))
    img.putdata([lut[int(v * (N - 1)) if 0.0 <= v <= 1.0 else (0 if v < 0 else N - 1)] for v in field])
    return img.convert("RGBA")


_EQ = {}


def equalised_field(w, h, seed):
    """The marble field with its values replaced by their rank (0..1): every value is equally common,
    so band weights are area shares."""
    key = (w, h, seed)
    if key not in _EQ:
        field = marble_field(w, h, seed)
        order = sorted(range(len(field)), key=field.__getitem__)
        out = [0.0] * len(field)
        n = float(len(field) - 1)
        for rank, i in enumerate(order):
            out[i] = rank / n
        _EQ[key] = out
    return _EQ[key]


def print_grain(img, cell=3, alpha=0.05):
    """A fine print screen over the art: a regular dot grid that darkens the paint by `alpha` in the
    dots (an offset-print feel). Regular, so the PNG still compresses well."""
    w, h = img.size
    tile = Image.new("L", (cell * 2, cell * 2), 255)
    d = ImageDraw.Draw(tile)
    for (ox, oy) in ((0, 0), (cell, cell)):
        d.point([(ox, oy), (ox + 1, oy)], fill=int(255 * (1 - alpha)))
    screen = Image.new("L", (w, h))
    for yy in range(0, h, tile.size[1]):
        for xx in range(0, w, tile.size[0]):
            screen.paste(tile, (xx, yy))
    rgb = img.convert("RGB")
    r, g, b = rgb.split()
    from PIL import ImageChops
    out = Image.merge("RGB", [ImageChops.multiply(c, screen) for c in (r, g, b)])
    return out.convert("RGBA")

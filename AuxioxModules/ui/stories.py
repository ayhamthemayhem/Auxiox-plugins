"""stories.py - the suite's living windows (the 8-bit pass, 2026-11-29).

Every window onto a plugin's world is its own small scene with a job, drawn here in art pixels (pixel_art.PX
screen pixels each) and moved by the plugin's "Scene" display parameter (auxiox::SceneClock), 20 frames:

    0-7    LOOP   sound is playing: the scene's idle loop, 6 frames a second
    8-15   HIT    a transient: the scene's hit (a bark, a leap, a flare), once, 8 frames a second
    16-19  REST   the input has been silent 2 s: the world rests and the dog sleeps, 2 frames a second

While METERS or its module is off a window shows its still (frame STILL), baked into the page. Kinds of window:
"spot" (MAIN's strip window: the plugin's dog), "stage" (a free column: the character, the dog and the page's
story) and "story" (a panel's window: one subject at work). PLAN says which story each window of each page shows.

Image memory is the budget: a window's film strip is the box around everything that moves in any of its 20
frames, so each story keeps its motion in one place (no twinkling sky, no sweep across the whole window).
"""

import math
import random

from PIL import Image

import pixel_art as P

FRAMES = 20
LOOP_N, HIT_N, REST_N = 8, 8, 4
STILL = 0
CREAM = (244, 236, 219)


def state(f):
    """("loop", k 0..7) / ("hit", k 0..7) / ("rest", k 0..3) for frame f (None: the still)."""
    if f is None:
        f = STILL
    if f < LOOP_N:
        return "loop", f
    if f < LOOP_N + HIT_N:
        return "hit", f - LOOP_N
    return "rest", f - LOOP_N - HIT_N


def wave(k, n, cycles=1, phase=0.0):
    return math.sin(2 * math.pi * (cycles * k / float(n) + phase))


def put(img, x, y, c, a=1.0):
    x, y = int(round(x)), int(round(y))
    if 0 <= x < img.width and 0 <= y < img.height:
        px = img.load()
        px[x, y] = P.mix(px[x, y], c, a) if a < 1.0 else P.rgba(c)


def rect(img, x0, y0, x1, y1, c, a=1.0):
    for y in range(int(y0), int(y1) + 1):
        for x in range(int(x0), int(x1) + 1):
            put(img, x, y, c, a)


def disc(img, cx, cy, r, c, a=1.0, squash=1.0):
    for y in range(int(cy - r) - 1, int(cy + r) + 2):
        for x in range(int(cx - r) - 1, int(cx + r) + 2):
            if math.hypot(x - cx, (y - cy) / squash) <= r:
                put(img, x, y, c, a)


def arc(img, cx, cy, r, a0, a1, c, alpha=1.0, squash=0.9):
    """A connected pixel arc from angle a0 to a1 (degrees, counter-clockwise, 0 = right)."""
    steps = max(8, int(abs(a1 - a0) * max(1, r) / 20))
    last = None
    for i in range(steps + 1):
        a = math.radians(a0 + (a1 - a0) * i / float(steps))
        p = (int(round(cx + r * math.cos(a))), int(round(cy - r * math.sin(a) * squash)))
        if p != last:
            put(img, p[0], p[1], c, alpha)
            last = p


def line(img, x0, y0, x1, y1, c, a=1.0):
    n = int(max(abs(x1 - x0), abs(y1 - y0))) + 1
    for i in range(n + 1):
        u = i / float(n)
        put(img, x0 + (x1 - x0) * u, y0 + (y1 - y0) * u, c, a)


def halo(img, cx, cy, r, c, strength=0.35):
    """A dithered glow around a light (the kit's glow, mixed into the picture)."""
    for y in range(int(cy - r), int(cy + r) + 1):
        for x in range(int(cx - r), int(cx + r) + 1):
            d = math.hypot(x - cx, y - cy)
            if d <= r and P.BAYER4[y % 4][x % 4] < (r - d) * 4:
                put(img, x, y, c, strength)


def sparks(img, x, y, k, c, n=6, seed=1, spread=1.0, rise=1.0, life=6):
    """A burst of sparks from (x, y) at hit frame k: they fly out, fall a little and fade."""
    rnd = random.Random(seed)
    if k >= life:
        return
    for i in range(n):
        ang = math.radians(rnd.uniform(25, 155))
        sp = rnd.uniform(1.0, 1.9) * spread
        u = k + 1
        sx = x + math.cos(ang) * sp * u
        sy = y - math.sin(ang) * sp * u * rise + 0.18 * u * u
        fade = 1.0 - k / float(life)
        put(img, sx, sy, c, min(1.0, 0.35 + fade))
        if k < life - 2:
            put(img, sx - math.cos(ang) * 0.8, sy + math.sin(ang) * 0.8, c, 0.4 * fade)


# ---- sprites from text grids ----

def grid_image(grid, pal):
    H, W = len(grid), max(len(r) for r in grid)
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    px = img.load()
    for y, row in enumerate(grid):
        for x, k in enumerate(row):
            if k not in ". ":
                px[x, y] = P.rgba(pal[k])
    return img


def finish(img, world, rim=0.5, pad=1):
    """Outline in the world's ink and the sky's light on top edges (a dark coat stands off dark ground)."""
    out = Image.new("RGBA", (img.width + 2 * pad, img.height + 2 * pad), (0, 0, 0, 0))
    out.alpha_composite(img, (pad, pad))
    px = out.load()
    if rim:
        lit = [(x, y) for y in range(1, out.height) for x in range(out.width) if px[x, y][3] and not px[x, y - 1][3]]
        for x, y in lit:
            px[x, y] = P.mix(px[x, y], world["rim"], rim)
    return P._outline(out, world["ink"])


def sprite(grid, pal, world, rim=0.45):
    return finish(grid_image(grid, pal), world, rim)


def flip(img):
    return img.transpose(Image.FLIP_LEFT_RIGHT)


def place(img, spr, x, feet_y):
    """Composite a sprite with its bottom row at feet_y; returns its top-left."""
    b = spr.getbbox() or (0, 0, spr.width, spr.height)
    y = feet_y - (b[3] - 1)
    img.alpha_composite(spr, (int(x), int(y)))
    return int(x), int(y)


def _shift_box(img, box, dx, dy):
    x0, y0, x1, y1 = box
    part = img.crop((x0, y0, x1, y1))
    img.alpha_composite(part, (x0 + dx, y0 + dy))


# ---- the dogs ----
# Grids face left; one key per art pixel. "tail": the box the tail fills and its root (it wags by shearing about the
# root); "head": the box that lifts when the dog is alert; "ears": the box that flicks; "mouth": the pixels that open
# on a bark; "eye", "lid": the eye's key and the colour it closes to. Poses: stand (or sit) and lie (asleep).

DOGS = {
    "jackrussell": dict(     # Athanor: standing alert, folded ears tipping forward, tan head, white blaze, saddle spot
        pal={"w": (244, 240, 232), "s": (196, 190, 184), "b": (200, 120, 54), "d": (120, 62, 28),
             "n": (18, 12, 10), "e": (24, 16, 12), "p": (232, 120, 130)},
        stand=[".....bbbbbb...............",
               "....bbbbbddd..............",
               "...bbbbbdddbb.........w...",
               "..bbbebbddbbb........ww...",
               ".wwbbbbbbdbbbb.......ww...",
               "wwwwbbbbbbbbbb.......w....",
               "nwwwwwbbbbbbbw......ww....",
               ".wwwwwwwbbbwwwwbbbbwww....",
               "..swwwwwwwwwwwwbbbbbwww...",
               "......wwwwwwwwwwwbbwwww...",
               ".......wwwwwwwwwwwwwwww...",
               ".......wwwwwwwwwwwwwwws...",
               "........wwsw......wwsws...",
               "........ww.s......ww..s...",
               "........ww.s.....ww...s...",
               "........ww.s.....ww...s...",
               "........ww.s.....ww...s...",
               ".......www.ss...www..ss..."],
        lie=["......bbbbb...............",
             ".....bbbbdddd.............",
             "....bbbbbbddbb.....w......",
             "...wbbbbbbbdbbb..bbbbw....",
             "..wwbbddbbbbbbwwwbbbbbww..",
             ".nwwwwbbbbbbwwwwwwwbbwwwww",
             "wwwwwwwwwwwwwwwwwwwwwwwwws",
             "wwwwwwwwwwwwwwwwwwwwwwwwss",
             ".ssss......sssssssssssss.."],
        tail=((20, 2, 24, 7), (21, 7)), head=(0, 0, 14, 7), ears=(5, 0, 12, 3), mouth=[(1, 6), (2, 6), (3, 6)],
        tongue=(2, 7), eye="e", lid="b"),
    "husky": dict(           # Azoth: sitting; erect ears, the dark cap, an ice-blue eye, a white ruff, the sickle tail
        pal={"g": (108, 116, 132), "h": (62, 68, 82), "k": (40, 44, 54), "w": (238, 240, 244), "s": (186, 192, 204),
             "i": (222, 196, 202), "e": (110, 200, 255), "n": (16, 14, 20), "p": (232, 120, 130)},
        stand=[".......k..k...........",
               "......kik.kik.........",
               "......kiikkiik........",
               ".....khhhhhhhhk.......",
               "....khwwhhhhhhhk......",
               "...wwwewhhhhhhhh......",
               "..wwwwwwwhhhhhhh......",
               "nwwwwwwwwwhhhhhg......",
               ".swwwwwwwwwhhhgg......",
               "...swwwwwwwwhggg..gg..",
               "....wwwwwwwwgggg.gggg.",
               "....wwwwwwwggggg.ggwgg",
               "....swwwwwwgggggg.gwwg",
               ".....wwwwwwgggggg..wwg",
               ".....wwwwwwggggggg.wwg",
               ".....wwwwwwgggggggg.wg",
               ".....wwwwwsggggggggwwg",
               ".....wwwwwsgggggggggw.",
               ".....ww.wwsgggggggggg.",
               ".....ww.wwswwggggggggg",
               ".....ww.wwswwwwgggggg.",
               "....www.wwwwwwwwwwwww.",
               "...wwww.wwwwwwwwwwwwww"],
        lie=["......k..k..............",
             ".....kikkik.............",
             "....khhhhhhk......gggg..",
             "...wwhhhhhhhggggggggggg.",
             "..wwwwwhhhhgggggggggggwg",
             "nwwwwwwwhhggggggggggggww",
             "wwwwwwwwwwwgggggggggggw.",
             "wwwwwwwwwwwwwwwgggggwww.",
             ".sssss..ssssswwwwwwwww.."],
        tail=((16, 8, 22, 17), (17, 17)), head=(0, 0, 16, 9), ears=(5, 0, 14, 3), mouth=[(1, 8), (2, 8)],
        tongue=(2, 9), eye="e", lid="w"),
    "shepherd": dict(        # Calcinator: German Shepherd x dachshund; long and low, tall ears, a black saddle over tan
        pal={"k": (44, 36, 34), "j": (82, 66, 60), "t": (210, 140, 68), "d": (150, 92, 44), "n": (14, 10, 8),
             "e": (40, 26, 16), "p": (232, 120, 130)},
        stand=[".....k..k......................",
               ".....kk.kk.....................",
               ".....kjkkjk....................",
               ".....kjkkjk....................",
               "....ttkkkkkk...................",
               "...ttettkkkkk..................",
               ".kktttttttkkkkkkkkkkkkkkkkk....",
               "nkkkttttttkkkkkkkkkkkkkkkkkkk..",
               ".ddtttttttkkkkkkkkkkkkkkkkkkkk.",
               "...tttttttttkkkkkkkkkkkkkkkt.kk",
               ".....tttttttttkkkkkkkkkkkttt.kk",
               ".....tttttttttttttttttttttt..kd",
               "......tttddtttttttttdtttttd..kd",
               "......ttt.d.........ttt.dd..kd.",
               "......ttt.dd........tt...d..d..",
               ".....tttt.ddd......ttt..ddd...."],
        lie=["....k..k.....................",
             "....kjkkjk...................",
             "...tkkkkkk........kkkkkk.....",
             "..tttttkkkkkkkkkkkkkkkkkkkk..",
             "nkttttttkkkkkkkkkkkkkkkkkkkk.",
             ".kttttttttkkkkkkkkkkkkkkkkkkd",
             "ttttttttttttttttttttttttttdkk",
             "tttttdddtttttttttttttttttdkk.",
             "..............dddddddd......."],
        tail=((27, 7, 31, 15), (28, 8)), head=(0, 0, 13, 9), ears=(4, 0, 11, 4), mouth=[(1, 8), (2, 8)],
        tongue=(2, 9), eye="e", lid="t"),
    "sighthound": dict(      # Adept: a blue-grey Windhund; narrow head, rose ears, deep chest, tucked waist, gold collar
        pal={"f": (150, 156, 172), "d": (98, 104, 122), "c": (236, 236, 240), "n": (20, 16, 24), "e": (20, 16, 24),
             "o": (240, 200, 64), "r": (110, 116, 134), "p": (232, 120, 130)},
        stand=["....fffrr.....................",
               "..fffffffrr...................",
               "nfffefffff....................",
               ".fffffffff....................",
               "...dddddfff...................",
               "........ffo...................",
               ".........ffo..................",
               ".........ffo..................",
               ".........cfffff...............",
               "........ccffffffffffff........",
               "........cccfffffffffffffff....",
               "........cccffffffffffffffff...",
               ".........ccffffff.....fffffr..",
               ".........cccfff.......ffffd.r.",
               "..........ccff........ff.d..r.",
               "..........cf.d.......ff..d..r.",
               "..........cf.d.......f...d.r..",
               "..........cf.d.......f...dd...",
               "..........cf.d.......f....d...",
               "..........cf.d.......f....d...",
               ".........ccf.dd.....ff....dd.."],
        lie=["................ffff.......",
             "...rr.........ffffffff.....",
             ".fffffr.....ffffffffffff...",
             "nffffffoooffffffffffffffd..",
             "..ddffffcfffffffffffffffdd.",
             "cccccccccffffffffffffffd.dr",
             "..........ddddddddddddd..r."],
        tail=((26, 11, 30, 17), (27, 12)), head=(0, 0, 12, 5), ears=(6, 0, 12, 2), mouth=[(1, 3), (2, 3)],
        tongue=(2, 4), eye="e", lid="f"),
}
WORLD_DOG = {"ATHANOR": "jackrussell", "AZOTH": "husky", "CALCINATOR": "shepherd", "ADEPT": "sighthound"}
DOG_TOP = 3        # rows of room above a dog's grid on its canvas (a lifted head, ears)


def dog_sprite(family, pose="stand", wag=0, blink=False, flick=False, bark=False, alert=False):
    """The plugin's dog (art px, outlined, rim-lit), facing left. wag: -1 / 0 / 1, the tail's sweep; alert: head up
    a pixel and ears up two; bark: the mouth open."""
    world = P.WORLDS[family]
    d = DOGS[WORLD_DOG[family]]
    pal = dict(d["pal"])
    if blink:
        pal[d["eye"]] = pal[d["lid"]]
    img = grid_image(d[pose], pal)
    canvas = Image.new("RGBA", (img.width + 4, img.height + DOG_TOP), (0, 0, 0, 0))
    canvas.alpha_composite(img, (0, DOG_TOP))
    oy = DOG_TOP
    if pose != "lie":
        (tx0, ty0, tx1, ty1), (rx, ry) = d["tail"]
        if wag:
            tail = canvas.crop((tx0, ty0 + oy, tx1, ty1 + oy))
            px = canvas.load()
            for y in range(ty0 + oy, ty1 + oy):
                for x in range(tx0, tx1):
                    px[x, y] = (0, 0, 0, 0)
            tp = tail.load()
            for y in range(tail.height):
                lever = (ry - (ty0 + y)) / float(max(1, ry - ty0))
                dx = int(round(wag * 1.6 * max(0.0, lever)))
                for x in range(tail.width):
                    if tp[x, y][3] and 0 <= tx0 + x + dx < canvas.width:
                        px[tx0 + x + dx, ty0 + y + oy] = tp[x, y]
        if alert or bark:
            hx0, hy0, hx1, hy1 = d["head"]
            _shift_box(canvas, (hx0, hy0 + oy, hx1, hy1 + oy), 0, -1)
            ex0, ey0, ex1, ey1 = d["ears"]
            _shift_box(canvas, (ex0, ey0 + oy - 1, ex1, ey1 + oy - 1), 0, -1)
        elif flick:
            ex0, ey0, ex1, ey1 = d["ears"]
            _shift_box(canvas, (ex0 + (ex1 - ex0) // 2, ey0 + oy, ex1, ey1 + oy), 0, -1)
        if bark:
            px = canvas.load()
            for x, y in d["mouth"]:
                px[x, y + oy - 1] = P.rgba(pal["n"])
            tx, ty = d["tongue"]
            px[tx, ty + oy - 1] = P.rgba(pal["p"])
    return finish(canvas, world)


def dog_at(family, f, bark_frames=(0, 1, 4)):
    """The dog at scene frame f: the loop wags (and blinks, flicks an ear), a hit barks with ears up, rest sleeps."""
    st, k = state(f)
    if st == "rest":
        return dog_sprite(family, "lie")
    if st == "hit":
        return dog_sprite(family, "stand", alert=True, bark=k in bark_frames, wag=1 if k % 2 else -1)
    return dog_sprite(family, "stand", wag=1 if k % 2 else -1, blink=k == 6, flick=k == 3)


def zzz(img, x, y, k, colour=CREAM):
    """Sleep: two z's drifting up from (x, y) at rest frame k (0..3)."""
    big = ["ccc", "..c", ".c.", "ccc"]
    small = ["cc", ".c", "cc"]
    for i, (glyph, lag) in enumerate(((big, 0), (small, 2))):
        u = ((k + lag) % 4) / 4.0
        ox, oy = x + i * 4 + int(2 * u), y - int(round(u * 5)) - i * 3
        for yy, row in enumerate(glyph):
            for xx, ch in enumerate(row):
                if ch == "c":
                    put(img, ox + xx, oy + yy, colour, 0.9 - 0.5 * u)


# ---- backdrops ----

def backdrop(family, w, h, horizon, seed, ground_rows=4, peaks=None, orb=None, far_amp=2, stars=True):
    """A window's own view (still sky: the stars hold still, so only the story moves): the world's sky, its sun or
    moon (orb = (x, y, r)), far land at the horizon and a near ground band. Returns (picture, near ridge)."""
    world = P.WORLDS[family]
    rnd = random.Random(world["seed"] * 1000 + seed)
    img = Image.new("RGBA", (w, h), (0, 0, 0, 255))
    P._sky(img, horizon, world, rnd, None)
    if orb:
        P._orb(img, orb[0], orb[1], orb[2], world, horizon)
    pk = world["terrain"] == "peaks" if peaks is None else peaks
    far = P._ridge(w, horizon + (-2 if pk else 0), far_amp + (2 if pk else 0), rnd, pk)
    P._fill_land(img, far, world["land"][0], world["rim"], w // 2, snow=pk)
    near = P._ridge(w, h - ground_rows, 1, rnd)
    P._fill_land(img, near, world["land"][1], world["rim"], w // 2)
    return img, near


def front(img, family, seed, rows=2, amp=0, shade=2):
    world = P.WORLDS[family]
    rnd = random.Random(world["seed"] * 1000 + seed + 5)
    ridge = P._ridge(img.width, img.height - rows, amp, rnd)
    P._fill_land(img, ridge, world["land"][shade], world["rim"], img.width // 2)
    return ridge


def water(img, family, top, bottom, seed, orb_x=None, k=None):
    """Still water (Azoth's marsh) from row top to bottom, the moon's path on it when orb_x is set; k: its ripple."""
    world = P.WORLDS[family]
    rnd = random.Random(world["seed"] * 1000 + seed)
    P._water(img, top, bottom, world, orb_x if orb_x is not None else img.width // 2, rnd)


# ---- the characters, close (the 8-bit pass: about 44 art px tall, facing left) ----
# Each returns (sprite, light point in sprite px or None). pose: "idle" (k: loop frame), "hit" (k: hit frame),
# "rest". Drawn procedurally: hood or hat, face, robe with folds and a lit edge, hands, and what they hold.

def _robe_big(px, cx, top, bottom, robe, trim, ink, w0=5, w1=11, lean=0):
    shade, deep, lit = P.mix(robe, ink, 0.3), P.mix(robe, ink, 0.5), P.mix(robe, trim, 0.22)
    for y in range(top, bottom + 1):
        u = (y - top) / float(max(1, bottom - top))
        half = int(round(w0 + (w1 - w0) * u * u ** 0.2))
        c0 = cx - half + int(round(lean * (1 - u)))
        for x in range(c0, cx + half + 1):
            rel = (x - c0) / float(max(1, 2 * half))
            col = P.rgba(robe)
            if rel < 0.22:
                col = shade
            if x == c0:
                col = deep
            if rel > 0.86:
                col = lit
            if y > top + (bottom - top) // 2 and (x - cx) % 4 == 0 and 0.2 < rel < 0.86:
                col = shade                       # the folds
            px[x, y] = col
    for x in range(cx - w1, cx + w1 + 1):         # the hem's trim
        if px[x, bottom][3]:
            px[x, bottom] = P.rgba(trim)


def _hood(px, cx, cy, r, robe, ink, tip=None):
    for y in range(int(cy - r) - 1, int(cy + r) + 2):
        for x in range(int(cx - r) - 1, int(cx + r) + 2):
            d = math.hypot(x - cx, (y - cy) * 1.05)
            if d <= r:
                px[x, y] = P.mix(robe, ink, 0.3) if x < cx - r * 0.45 else P.rgba(robe)
    if tip:
        for i, (x, y) in enumerate(tip):
            px[x, y] = P.rgba(robe)


def stargazer(family, pose="idle", k=0):
    """Athanor: the hooded star-gazer, a lantern held out on a pole (26 x 46). Hit: the lantern lifted high; rest:
    head bowed, the lantern set down."""
    world = P.WORLDS[family]
    robe, ink, trim = world["robe"], world["ink"], world["trim"]
    spr = Image.new("RGBA", (30, 48), (0, 0, 0, 0))
    px = spr.load()
    cx = 19
    bow = 1 if pose == "rest" else 0
    _robe_big(px, cx, 13, 45, robe, trim, ink, 5, 10)
    _hood(px, cx, 7.5 + bow, 6.3, robe, ink, tip=[(cx + 3, 1 + bow), (cx + 4, 0 + bow), (cx + 2, 1 + bow)])
    for y in range(6 + bow, 12 + bow):              # the face in the hood's shadow
        for x in range(cx - 5, cx):
            if math.hypot(x - (cx - 2.5), (y - (8.6 + bow)) * 1.2) <= 2.9:
                px[x, y] = P.mix(robe, ink, 0.78)
    if pose != "rest" and k != 6:
        px[cx - 4, 8 + bow] = P.rgba(trim)
        px[cx - 2, 8 + bow] = P.rgba(trim)
    else:
        px[cx - 4, 9] = P.mix(trim, ink, 0.6)
        px[cx - 2, 9] = P.mix(trim, ink, 0.6)
    pole = P.mix(world["land"][0], ink, 0.2)
    if pose == "hit":
        hand, tipx = (cx - 9, 15), (cx - 15, 3)
    elif pose == "rest":
        hand, tipx = (cx - 7, 28), (cx - 13, 38)
    else:
        hand, tipx = (cx - 9, 19), (cx - 16, 11)
    sh = (cx - 4, 16)
    for i in range(7):                              # the sleeve to the hand
        u = i / 6.0
        x, y = sh[0] + (hand[0] - sh[0]) * u, sh[1] + (hand[1] - sh[1]) * u
        px[int(round(x)), int(round(y))] = P.mix(robe, ink, 0.25)
        px[int(round(x)), int(round(y)) + 1] = P.mix(robe, ink, 0.4)
    n = max(abs(tipx[0] - hand[0]), abs(tipx[1] - hand[1]))
    for i in range(n + 1):                          # the pole
        u = i / float(n)
        px[int(round(hand[0] + (tipx[0] - hand[0]) * u)), int(round(hand[1] + (tipx[1] - hand[1]) * u))] = P.rgba(pole)
    px[hand[0], hand[1]] = P.mix(robe, CREAM, 0.4)
    lx, ly = tipx[0], tipx[1] + 1                   # the lantern, hanging from the pole's tip
    fire = world["glow"] if pose != "rest" else P.mix(world["glow"], ink, 0.45)[:3]
    for y in range(ly, ly + 6):
        for x in range(lx - 2, lx + 1):
            frame = y in (ly, ly + 5) or x in (lx - 2, lx)
            px[x, y] = P.rgba(world["land"][1]) if frame else P.rgba(fire)
    if pose != "rest":
        px[lx - 1, ly + 2] = (255, 248, 220, 255)
    return finish(spr, world, 0.55), (lx, ly + 4)


def sage(family, pose="idle", k=0):
    """Adept: the robed sage, white-bearded, his staff's orb at hand (26 x 46). Hit: the staff raised, the orb
    flaring; rest: eyes closed, the orb dim."""
    world = P.WORLDS[family]
    robe, ink, trim = world["robe"], world["ink"], world["trim"]
    spr = Image.new("RGBA", (28, 48), (0, 0, 0, 0))
    px = spr.load()
    cx = 16
    _robe_big(px, cx, 12, 45, robe, trim, ink, 5, 10)
    for y in range(24, 26):                         # a sash
        for x in range(cx - 6, cx + 7):
            if px[x, y][3]:
                px[x, y] = P.mix(trim, ink, 0.25)
    _hood(px, cx, 7, 6.0, robe, ink)
    skin = world["skin"]
    for y in range(5, 11):                          # the face
        for x in range(cx - 4, cx + 1):
            if math.hypot(x - (cx - 1.5), (y - 7.6) * 1.1) <= 2.8:
                px[x, y] = P.rgba(skin)
    if pose == "rest" or k == 6:
        px[cx - 3, 7] = P.mix(skin, ink, 0.5)
        px[cx - 1, 7] = P.mix(skin, ink, 0.5)
    else:
        px[cx - 3, 7] = P.rgba(ink)
        px[cx - 1, 7] = P.rgba(ink)
    px[cx - 5, 8] = P.rgba(skin)                    # the nose
    for i, y in enumerate(range(9, 22)):            # the beard, long and white
        half = max(0, 3 - i // 4)
        for x in range(cx - 2 - half, cx - 1 + half):
            px[x, y] = P.rgba(world["beard"]) if (x + y) % 5 else P.mix(world["beard"], ink, 0.15)
    lift = -3 if pose == "hit" else 0
    sx = cx - 9
    for y in range(4 + lift, 46 + min(0, lift)):    # the staff
        px[sx, y] = P.rgba(world["staff"])
    for x in range(sx + 1, cx - 3):                 # the hand on it
        px[x, 19 + lift] = P.mix(robe, ink, 0.3)
    px[sx + 1, 19 + lift] = P.rgba(skin)
    px[sx + 1, 20 + lift] = P.rgba(skin)
    oc = world["glow"] if pose != "rest" else P.mix(world["glow"], ink, 0.5)[:3]
    oy = 2 + lift
    for y in range(oy - 2, oy + 3):                 # the orb
        for x in range(sx - 2, sx + 3):
            if math.hypot(x - sx, y - oy) <= 2.3:
                px[x, y] = P.rgba(oc)
    if pose != "rest":
        px[sx - 1, oy - 1] = (255, 255, 255, 255)
    return finish(spr, world, 0.55), (sx + 2, oy + 2)


def alchemist(family, pose="idle", k=0):
    """Azoth: the alchemist in a tall pointed hat, a flask of mercury held up (26 x 48). Hit: the flask raised high;
    rest: the hat's tip drooping, eyes closed, the flask at the chest."""
    world = P.WORLDS[family]
    robe, ink, trim, hat = world["robe"], world["ink"], world["trim"], world["hat"]
    spr = Image.new("RGBA", (30, 50), (0, 0, 0, 0))
    px = spr.load()
    cx = 18
    _robe_big(px, cx, 20, 47, robe, trim, ink, 5, 10)
    droop = pose == "rest"
    for i in range(13):                             # the hat, its tip bent back (drooping forward asleep)
        half = i // 3
        bend = (2 if i < 3 else 1 if i < 6 else 0) * (-1 if droop else 1)
        for x in range(cx - half, cx + half + 1):
            px[x + bend, 1 + i] = P.rgba(hat) if x > cx - half else P.mix(hat, ink, 0.3)
    for x in range(cx - 8, cx + 9):                 # its brim
        px[x, 14] = P.rgba(hat)
        if abs(x - cx) < 7:
            px[x, 15] = P.mix(hat, ink, 0.35)
    px[cx + (1 if not droop else -1), 6] = P.rgba(trim)   # the star on it
    px[cx + (1 if not droop else -1), 5] = P.mix(trim, ink, 0.3)
    skin = world["skin"]
    for y in range(16, 21):                         # the face
        for x in range(cx - 4, cx + 1):
            px[x, y] = P.rgba(skin)
    px[cx - 5, 18] = P.rgba(skin)
    if droop or k == 6:
        px[cx - 3, 17] = P.mix(skin, ink, 0.5)
        px[cx - 1, 17] = P.mix(skin, ink, 0.5)
    else:
        px[cx - 3, 17] = P.rgba(ink)
        px[cx - 1, 17] = P.rgba(ink)
    for x in range(cx - 4, cx + 1):                 # a short grey beard
        px[x, 20] = P.mix(CREAM, ink, 0.3)
    px[cx - 3, 21] = P.mix(CREAM, ink, 0.3)
    if pose == "hit":
        hand, fl = (cx - 9, 16), (cx - 11, 9)
    elif pose == "rest":
        hand, fl = (cx - 6, 29), (cx - 7, 26)
    else:
        hand, fl = (cx - 9, 21), (cx - 11, 15)
    sh = (cx - 4, 24)
    for i in range(7):
        u = i / 6.0
        x, y = int(round(sh[0] + (hand[0] - sh[0]) * u)), int(round(sh[1] + (hand[1] - sh[1]) * u))
        px[x, y] = P.mix(robe, ink, 0.25)
        px[x, y + 1] = P.mix(robe, ink, 0.4)
    px[hand[0], hand[1]] = P.rgba(skin)
    fx, fy = fl
    glow = world["glow"] if pose != "rest" else P.mix(world["glow"], ink, 0.4)[:3]
    for y in range(fy - 2, fy + 4):                 # the flask: a round belly and a neck
        for x in range(fx - 3, fx + 4):
            d = math.hypot(x - fx, (y - fy - 1) * 1.1)
            if d <= 3.0:
                px[x, y] = P.rgba(glow) if d < 2.2 else P.mix(glow, ink, 0.35)
    for y in range(fy - 5, fy - 2):
        px[fx, y] = P.mix(CREAM, ink, 0.2)
    if pose != "rest":
        px[fx - 1, fy] = (255, 255, 255, 255)
    return finish(spr, world, 0.55), (fx + 2, fy + 3)


def salamander(family, pose="idle", k=0, heat=None):
    """Calcinator: the fire salamander on its rock, flames along its back (40 x 22). Hit: the flames flare tall and
    its mouth opens; rest: eyes closed, the flames down to embers."""
    world = P.WORLDS[family]
    body, belly, ink = world["body"], world["belly"], world["ink"]
    spr = Image.new("RGBA", (42, 26), (0, 0, 0, 0))
    px = spr.load()
    rock = P.mix(world["land"][3], world["rim"], 0.14)
    for y in range(17, 26):                         # the rock
        for x in range(5 + (25 - y) // 1, 36 - (25 - y) // 2):
            px[x, y] = rock if (x * 2 + y * 3) % 7 else P.mix(rock, world["rim"], 0.3)
    base = 15
    for x in range(6, 33):                          # the body, its back arched
        top = base - int(round(2.2 * math.sin(math.pi * (x - 6) / 26.0)))
        for y in range(top, base + 3):
            px[x, y] = P.rgba(body) if y < base + 1 else P.rgba(belly)
    for i, x in enumerate(range(33, 40)):           # the tail, curling up
        y = base + 1 - int(round(i * 0.9 + 0.2 * i * i))
        px[x, y] = P.rgba(body)
        px[x, y + 1] = P.rgba(body)
    for y in range(11, 18):                         # the head
        for x in range(1, 9):
            if math.hypot(x - 4.5, (y - 14.5) * 1.25) <= 4.0:
                px[x, y] = P.rgba(body)
    open_mouth = pose == "hit" and k in (0, 1, 2)
    if open_mouth:
        for x in range(1, 5):
            px[x, 16] = P.rgba(ink)
        px[2, 17] = P.rgba(world["flame"][1])
    if pose == "rest" or k == 6:
        px[3, 13] = P.mix(body, ink, 0.5)
        px[4, 13] = P.mix(body, ink, 0.5)
    else:
        px[3, 13] = P.rgba(ink)
        px[4, 13] = (255, 255, 255, 255)
    for x in (8, 12, 17, 22, 27, 31):               # spots
        px[x, base - 1 if 9 < x < 30 else base] = P.rgba(belly)
    for lx in (9, 26):                              # legs
        px[lx, base + 3] = P.rgba(body)
        px[lx - 1, base + 4] = P.rgba(body)
        px[lx - 2, base + 4] = P.rgba(body)
    for i, x in enumerate(range(9, 31)):            # the flames along its back
        top = base - int(round(2.2 * math.sin(math.pi * (x - 6) / 26.0)))
        if pose == "rest" and heat is None:
            hgt = 1 if i % 3 == 0 else 0
        else:                           # (a knob window at rest keeps its heat, steady: critique 15)
            low = 2 + (1 if i % 3 == 1 else 0)
            ph = wave(k, 8, 1, i * 0.27) if pose == "idle" else 0.0
            hgt = low + max(0, int(round(1.0 + 1.4 * ph)))
            if pose == "hit":           # held tall while the hit lasts (a pose: image memory)
                hgt = low + max(0, 4 - (i % 3) - (2 if i % 5 == 2 else 0))
            if heat is not None:        # the knob's heat (0..1): embers at none, a blaze at full (knob windows, 1.3)
                heat_now = heat * (0.8 if pose == "rest" else 1.0)
                hgt = int(round(hgt * (0.2 + 1.3 * heat_now))) - int(round(heat_now * (2.2 * ((i * 7) % 5) / 4.0)))
                hgt = max(hgt, 1 if heat >= 0.08 else 0)    # tongues of different heights, never a flat block
                if heat < 0.08:
                    hgt = 1 if i % 3 == 0 else 0
        for y in range(top - hgt, top):
            tip = y <= top - hgt + 1
            px[x, y] = P.rgba(world["flame"][1] if tip else world["flame"][0])
    return finish(spr, world, 0.35), (21, 9)


HEROES = {"ATHANOR": stargazer, "ADEPT": sage, "AZOTH": alchemist, "CALCINATOR": salamander}


def hero_at(family, f, **kw):
    st, k = state(f)
    pose = {"loop": "idle", "hit": "hit", "rest": "rest"}[st]
    return HEROES[family](family, pose, k, **kw)


def hero_light(img, family, at, f, base=5.0):
    """The character's light: a dithered glow that flickers in the loop, swells on a hit and dims at rest."""
    st, k = state(f)
    world = P.WORLDS[family]
    r = base * 0.5 if st == "rest" else (base + 4 if st == "hit" else base)   # steady within a state (image memory)
    halo(img, at[0], at[1], r, world["glow"], 0.24)


# ---- the stories ----
# Each draws a whole window: story(family, w, h, f, seed) -> picture (art px). Its comment names what it shows in each
# state: loop / hit / rest.

def s_spot(family, w, h, f, seed=911):
    """MAIN's dog spot: asleep in silence; awake (wag, blink) while sound plays; ears up and a bark on a hit. A dog
    taller than the window stands behind the near ground with its head 2 px under the top."""
    st, k = state(f)
    img, _near = backdrop(family, w, h, max(4, h // 2 - 1), seed, ground_rows=4, orb=(int(w * 0.84), h // 3, 3))
    still = dog_sprite(family, "stand")
    sb = still.getbbox()
    dx = int(w * 0.24) - still.width // 2
    if st == "rest":
        spr = dog_sprite(family, "lie")
        place(img, spr, dx, h - 3)
        front(img, family, seed, rows=2)
        b = spr.getbbox()
        zzz(img, dx + 5, h - 3 - (b[3] - b[1]) - 2, k)
        return P.cap_light(img)
    spr = dog_at(family, f)
    y = 2 - sb[1]                                   # the still pose's head 2 px under the top
    img.alpha_composite(spr, (dx, y))
    front(img, family, seed, rows=2)
    if st == "hit" and k < 5:                       # the bark: a ring in front of the muzzle
        arc(img, dx - 1, y + sb[1] + 7, 2 + k, 125, 235, CREAM, 0.9 - 0.15 * k)
    return P.cap_light(img)


# Athanor -------------------------------------------------------------------------------------------------------

def _cliff(img, family, x1, top):
    """A rock face from the left edge to x1, lit on its right face."""
    world = P.WORLDS[family]
    rock, lit, ink = world["land"][1], world["rim"], world["ink"]
    for y in range(top, img.height):
        edge = x1 + int(round(1.6 * math.sin(y * 0.7))) + (y - top) // 10
        for x in range(0, edge + 1):
            c = P.mix(rock, ink, 0.3) if (x * 3 + y * 5) % 11 == 0 else P.rgba(rock)
            if x >= edge - 1:
                c = P.mix(rock, lit, 0.45)
            if x == edge:
                c = P.rgba(ink)
            if 0 <= x < img.width:
                img.load()[x, y] = c
    for x in range(0, x1 + 1):
        put(img, x, top, P.mix(lit, (255, 255, 255), 0.2))


def s_bark_cliff(family, w, h, f, seed=377):
    """Athanor SLAP: the Jack Russell barks at a cliff and one ring comes back. Loop: it waits, wagging; hit: the bark
    rings out (frames 0-3), strikes the cliff (4) and the echo returns, smaller (5-7), ears up; rest: asleep."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, _near = backdrop(family, w, h, int(h * 0.56), seed, ground_rows=4)
    cx1 = 9
    _cliff(img, family, cx1, 2)
    dx = int(w * 0.52)
    if st == "rest":
        spr = dog_sprite(family, "lie")
        place(img, spr, dx, h - 2)
        b = spr.getbbox()
        zzz(img, dx + 5, h - 2 - (b[3] - b[1]) - 2, k)
        front(img, family, seed, rows=1)
        return P.cap_light(img)
    spr = dog_at(family, f, bark_frames=(0, 1))
    still = dog_sprite(family, "stand")
    sb = still.getbbox()
    y = h - 1 - (sb[3] - 1)
    img.alpha_composite(spr, (dx, y))
    mouth = (dx + 1, y + sb[1] + 7)
    if st == "hit":
        span = mouth[0] - cx1 - 2
        if k <= 3:
            r = 3 + k * span / 3.6
            arc(img, mouth[0], mouth[1], r, 135, 225, CREAM, 0.95)
            arc(img, mouth[0], mouth[1], max(1, r - 3), 140, 220, CREAM, 0.45)
        elif k == 4:
            for yy in range(mouth[1] - 6, mouth[1] + 7):
                put(img, cx1 + 1 + int(round(1.6 * math.sin(yy * 0.7))), yy, CREAM, 0.7)
        else:
            r = 3 + (k - 5) * span / 3.2
            arc(img, cx1 + 1, mouth[1], r, -40, 40, world["trim"], 0.85)
    front(img, family, seed, rows=1)
    return P.cap_light(img)


def s_tower(family, w, h, f, seed=401):
    """Athanor: the furnace tower's top, its smoke rising. Loop: the smoke drifts; hit: sparks burst from the
    chimney and its slits flare; rest: the smoke thins and stops."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, _near = backdrop(family, w, h, int(h * 0.7), seed, ground_rows=3)
    tx = int(w * 0.62)
    t = None if st == "rest" else (k / 8.0 if st == "loop" else 0.5 + k / 16.0)
    P._tower(img, tx, h + 13, world, t)
    if st == "hit":
        sparks(img, tx + 4, h + 13 - 40, k, world["fire"][1], n=7, seed=seed, spread=1.1, rise=1.3)
        if k < 3:
            halo(img, tx + 4, h + 13 - 40, 4 - k, world["fire"][1], 0.5)
    return P.cap_light(img)


def _crag(img, family, x_peak, top, side, slope=0.55):
    """A crag at the window's edge rising to `top` at x_peak; side +1: the crag fills to the left of its face (its
    lit face looks right), -1: to the right. Its face is rim-lit all the way down so it reads against a dark sky."""
    world = P.WORLDS[family]
    rock = P.mix(world["land"][1], world["ink"], 0.15)[:3]
    face = P.mix(rock, world["rim"], 0.6)[:3]
    for y in range(top, img.height):
        edge = x_peak + side * (int((y - top) * slope) + (1 if (y * 7) % 5 == 0 else 0))
        xs = range(0, edge + 1) if side > 0 else range(edge, img.width)
        for x in xs:
            put(img, x, y, rock)
        put(img, edge, y, face)
        put(img, edge - side, y, P.mix(rock, face, 0.4)[:3])


def s_beacon(family, w, h, f, seed=433):
    """Athanor DELAY: a lantern on a post between two crags. Loop: it flickers; hit: its light leaps left to the crag,
    back right, and left again, fainter each time (the repeats, ping-pong); rest: it burns low."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.62), seed, ground_rows=4)
    _crag(img, family, 5, 3, +1)
    _crag(img, family, w - 7, 5, -1)
    bx, by = w // 2, h - 5
    post = P.mix(world["land"][0], world["ink"], 0.3)
    for y in range(by - 12, by + 1):
        put(img, bx, y, post)
    for y in range(by - 17, by - 11):               # the lantern
        for x in range(bx - 2, bx + 3):
            edge = x in (bx - 2, bx + 2) or y in (by - 17, by - 12)
            fire = world["glow"] if st != "rest" else P.mix(world["glow"], world["ink"], 0.5)[:3]
            put(img, x, y, world["land"][1] if edge else fire)
    lc = (bx, by - 14)
    if st == "loop":
        halo(img, lc[0], lc[1], 4.0 + 0.8 * wave(k, 8) + 0.4 * wave(k, 8, 3), world["glow"])
        put(img, lc[0], lc[1], (255, 248, 220))
    elif st == "hit":
        halo(img, lc[0], lc[1], 5.0, world["glow"])
        put(img, lc[0], lc[1], (255, 248, 220))
        legs = [(lc[0], 10), (10, w - 11), (w - 11, 14)]     # out to the left crag, across to the right, back left
        seg, u = (0, k / 2.0) if k < 2 else ((1, (k - 2) / 3.0) if k < 5 else (2, (k - 5) / 2.0))
        a, b = legs[seg]
        x = a + (b - a) * min(1.0, u)
        strength = [1.0, 0.7, 0.45][seg]
        y = lc[1] - int(round(3 * math.sin(math.pi * min(1.0, u))))
        halo(img, x, y, 3.5, world["glow"], 0.45 * strength)
        disc(img, x, y, 1.6, world["glow"], strength)
        put(img, x, y, (255, 248, 220), strength)
        trail = -1 if b < a else 1
        for i in range(1, 6):
            put(img, x - trail * (i + 1.5), y, world["glow"], strength * (0.75 - 0.12 * i))
        if (seg, u) in ((0, 1.0),) or (seg == 1 and u >= 1.0) or k in (2, 5):
            hitx = 9 if k == 2 else w - 10
            for yy in range(lc[1] - 6, lc[1] + 7):
                put(img, hitx, yy, world["glow"], 0.75 * strength * (1 - abs(yy - lc[1]) / 8.0))
    return P.cap_light(img)


def s_meteors(family, w, h, f, seed=455, v=None):
    """Athanor PLATE: the night sky over the peaks. Loop: three bright stars pulse; hit: a meteor shower, three
    long trails that linger (the tail of a reverb); rest: the stars alone. v (0..1, the knob windows: DECAY): a comet
    whose tail is the reverb's, short to long, its head glinting in the loop and dim at rest; the shower's trails
    grow and linger with it."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.8), seed, ground_rows=2)
    stars = [(int(w * 0.18), 5), (int(w * 0.5), 3), (int(w * 0.8), 7)]
    for i, (sx, sy) in enumerate(stars):
        on = st == "loop" and (k + i * 3) % 8 < 3
        c = world["stars"]
        put(img, sx, sy, c)
        if on:
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                put(img, sx + dx, sy + dy, c, 0.6)
    if v is not None:
        _comet(img, world, w, h, st, k, v)
    if st == "hit":
        n, last, held = (10, 5, 4) if v is None else (4 + int(round(12 * v)), 3 + int(round(4 * v)), 2 + int(round(4 * v)))
        for i, (x0, y0, delay) in enumerate(((w - 6, 2, 0), (w - 16, 1, 1), (w - 2, 8, 2))):
            u = k - delay
            if u < 0 or u > last:
                continue
            hx, hy = x0 - u * 3.2, y0 + u * 1.4
            for j in range(0, n):
                a = max(0.0, 1.0 - j / float(n)) * (1.0 if u < held else 0.5)
                put(img, hx + j * 1.0, hy - j * 0.44, CREAM if j < 3 else world["trim"], a)
    return P.cap_light(img)


def _comet(img, world, w, h, st, k, v):
    """A comet low in the sky, its tail streaming up to the right: 2 art px at no decay, half the window at the
    longest (the reverb's tail). Its head glints in the loop; at rest it fades. Only the head moves within a state."""
    hx, hy = int(w * 0.22), int(h * 0.42)
    length = 2 + int(round(v * w * 0.56))
    dim = 0.45 if st == "rest" else 1.0
    tail = P.mix(CREAM, world["trim"], 0.45)[:3]
    if st != "rest":
        halo(img, hx, hy, 3.5, CREAM, 0.22)
    for j in range(length, 0, -1):              # far end first: the head's pixels on top
        fade = (1.0 - j / float(length + 1)) ** 0.9
        x, y = hx + j, hy - j * 0.26
        put(img, x, y, CREAM if j < 4 else tail, min(1.0, 1.05 * fade) * dim)
        if j < length * 0.45:                   # the coma: a second row near the head
            put(img, x, y + 1, tail, 0.55 * fade * dim)
    for dx, dy in ((0, 0), (0, 1), (-1, 0), (-1, 1)):    # the head, 2 x 2
        put(img, hx + dx, hy + dy, (255, 255, 255), dim)
    if st == "loop" and k in (2, 3, 6):         # the head glints
        for dx, dy in ((-1, 0), (0, -1), (-1, 1)):
            put(img, hx + dx, hy + dy, (255, 246, 220), 0.7)


def s_aurora(family, w, h, f, seed=467):
    """Athanor PLATE: curtains of light over the peaks. Loop: they ripple slowly; hit: a bright wave runs through
    them and fades (a bloom); rest: a faint glow."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.78), seed, ground_rows=2)
    top_c, low_c = (200, 170, 255), (110, 150, 255)
    ph = 0.3
    flare = [int(w * 0.22), int(w * 0.5), int(w * 0.76)]
    for x in range(1, w - 1):
        b = 0.5 + 0.5 * math.sin(x * 0.45 + 2 * math.pi * ph) * (0.6 + 0.4 * math.sin(x * 0.13 + 1.0))
        if st == "rest":
            b *= 0.35
        if st == "hit":
            b = min(1.0, b + 0.35)
        if st == "loop" and abs(x - flare[(k // 3) % 3]) <= 1:       # one streak at a time brightens
            b = min(1.0, b + 0.5 * (1 - abs(x - flare[(k // 3) % 3]) / 2.0))
        if b < 0.35 or (x % 2 and b < 0.7):
            continue
        y0 = 2 + int(round(2 * math.sin(x * 0.2 + 2 * math.pi * ph)))
        n = int(5 + 9 * b)
        for i in range(n):
            u = i / float(n)
            put(img, x, y0 + i, P.mix(top_c, low_c, u)[:3], (0.85 - 0.75 * u) * (0.5 + 0.5 * b))
    return P.cap_light(img)


def s_moon(family, w, h, f, seed=479):
    """Athanor PLATE: the moon and a drifting cloud bank. Loop: a cloud slides across its face; hit: a ring of light
    spreads round the moon and fades; rest: the cloud covers it."""
    st, k = state(f)
    world = P.WORLDS[family]
    mx, my, r = int(w * 0.55), int(h * 0.38), 6
    img, near = backdrop(family, w, h, int(h * 0.8), seed, ground_rows=2, orb=(mx, my, r))
    if st == "hit":                                 # a ring of light round the moon, held while the hit lasts
        arc(img, mx, my, r + 3, 0, 360, world["orb_col"], 0.55, squash=1.0)
        arc(img, mx, my, r + 5, 0, 360, world["orb_col"], 0.25, squash=1.0)
    cloud = P.mix(world["sky"][1], world["ink"], 0.1)[:3]
    lit = P.mix(world["sky"][3], world["rim"], 0.4)[:3]
    cxs = [mx - 14 + k * 2] if st == "loop" else ([mx - 4] if st == "rest" else [mx - 14])
    for cx in cxs:
        for (ox, oy, rad) in ((0, 0, 3.2), (4, -1, 3.8), (8, 0, 3.0), (11, 1, 2.4)):
            for y in range(int(my + 2 + oy - rad), int(my + 2 + oy + rad) + 1):
                for x in range(int(cx + ox - rad), int(cx + ox + rad) + 1):
                    if math.hypot(x - cx - ox, (y - my - 2 - oy) * 1.4) <= rad:
                        put(img, x, y, cloud)
            put(img, cx + ox, my + 2 + oy - int(rad / 1.4), lit)
    return P.cap_light(img)


def s_stage(family, w, h, f, seed=503, story=None, landmark=True, mirror=False):
    """A free column: the plugin's character (close, about 44 px), its dog and its landmark, under its sky. The
    character's light flickers in the loop and swells on a hit; at rest it dims and the dog sleeps. `story` adds the
    page's own subject (a frog, sparks, a sand wave)."""
    st, k = state(f)
    world = P.WORLDS[family]
    horizon = int(h * 0.5)
    orb = (int(w * 0.62), int(horizon * 0.42), 6) if world["orb"] == "moon" else (int(w * 0.55), horizon - 3, 8)
    img, near = backdrop(family, w, h, horizon, seed, ground_rows=30, orb=orb)
    lm = world["landmark"] if landmark else None
    gx = 3
    if lm == "tower":           # still: a stage's motion is its character, its dog and its story (image memory)
        P._tower(img, gx, horizon + 14, world, None)
    elif lm == "kiln":
        P._kiln(img, gx, horizon + 12, world, random.Random(seed), None)
    elif lm == "temple":
        P._temple(img, gx, horizon + 6, world)
    if world["terrain"] == "marsh":
        water(img, family, horizon + 6, horizon + 15, seed, orb_x=orb[0])
        if landmark:
            P._alembic(img, gx, horizon + 5, world, None)
    mid = front(img, family, seed, rows=24, amp=2, shade=1)
    hero, light = hero_at(family, f)
    hx = w - hero.width - 1 + (4 if family == "CALCINATOR" else 0)    # the salamander's tail may leave the frame: clear of the dog
    feet = h - 6
    if story:
        story(img, family, w, h, f, near=mid)
    if light:
        hb = hero.getbbox()
        hero_light(img, family, (hx + light[0], feet - (hb[3] - 1) + light[1]), f)
    place(img, hero, hx, feet)
    dog = dog_at(family, f) if st != "rest" else dog_sprite(family, "lie")
    dxp = 2
    _x, dy = place(img, dog, dxp, h - 3)
    if st == "rest":
        zzz(img, dxp + 6, dy - 2, k)
    elif st == "hit" and k < 4:
        b = dog.getbbox()
        arc(img, dxp - 1, dy + b[1] + 7, 2 + k, 125, 235, CREAM, 0.85 - 0.18 * k)
    front(img, family, seed + 3, rows=2, shade=3)
    return P.cap_light(flip(img) if mirror else img)


def stage_with(story, landmark=True, mirror=False):
    def fn(family, w, h, f, seed=503):
        return s_stage(family, w, h, f, seed, story, landmark, mirror)
    fn.__name__ = "stage_" + (story.__name__ if story else "plain")
    return fn


def st_lantern_rings(img, family, w, h, f, near=None):
    """ROUTES: on a hit, rings of lantern light spread over the land."""
    st, k = state(f)
    world = P.WORLDS[family]
    if st == "hit":
        cx, cy = w - 26, h - 40
        for j in range(2):
            r = 3 + (k - j * 2) * 3
            if r > 3:
                arc(img, cx, cy, r, 100, 260, world["glow"], 0.5 * (1 - k / 9.0), squash=0.5)


# Azoth ---------------------------------------------------------------------------------------------------------

FROG = {"pal": {"g": (84, 170, 96), "G": (170, 220, 120), "d": (40, 96, 58), "y": (232, 220, 110), "n": (12, 16, 12)},
        "sit": [".yy.....yy.",
                "ynyy...yyny",
                ".ggggggggg.",
                "ggGGGGGGGgg",
                "gGgggggggGg",
                ".dg.....gd.",
                "dd.......dd"],
        "jump": [".yy.....yy.",
                 "ynyy...yyny",
                 ".ggggggggg.",
                 "ggGGGGGGGgg",
                 ".ggggggggg.",
                 "..g.....g..",
                 ".g.......g.",
                 "d.........d"]}


def _pad(img, family, cx, y, wpad=8):
    world = P.WORLDS[family]
    pc, pl = (40, 112, 70), (70, 150, 92)
    for x in range(cx - wpad, cx + wpad + 1):
        for yy in (y, y + 1):
            if not (yy == y + 1 and abs(x - cx) > wpad - 2) and not (x == cx + 2 and yy == y):
                put(img, x, yy, pc if yy == y + 1 else pl)


def st_frog(img, family, w, h, f, near=None):
    """DETECTOR: a frog on a lily pad in the marsh. Loop: its throat pulses; hit: it leaps (the transient) and lands,
    ripples spreading (the sustain); rest: it sits still."""
    st, k = state(f)
    world = P.WORLDS[family]
    py = h - 16
    cx = w // 2 - 6
    _pad(img, family, cx, py, 8)
    _pad(img, family, cx + 14, py + 5, 5)
    sit = sprite(FROG["sit"], FROG["pal"], world)
    jump = sprite(FROG["jump"], FROG["pal"], world)
    if st == "hit":
        hop = [0, 6, 10, 11, 9, 5, 0, 0][k]
        spr = jump if 0 < k < 6 else sit
        place(img, spr, cx - 6 + k, py - hop)
        if k >= 5:
            for j, rr in enumerate(((k - 5) * 3 + 3, (k - 5) * 3)):
                if rr > 0:
                    arc(img, cx + 2, py + 1, rr, 0, 360, CREAM, 0.5 - 0.15 * j, squash=0.3)
    else:
        place(img, sit, cx - 6, py)
        if st == "loop" and k % 4 < 2:
            put(img, cx - 2, py - 2, FROG["pal"]["G"])
            put(img, cx - 1, py - 2, FROG["pal"]["G"])


def st_alembic_boil(img, family, w, h, f, near=None):
    """EXCITER: on a hit, sparks fountain from the alembic's flask (harmonics boiling over)."""
    st, k = state(f)
    world = P.WORLDS[family]
    if st == "hit":
        fx, fy = 3 + 20, int(h * 0.5) + 5 - 12
        sparks(img, fx, fy, k, world["glow"], n=8, seed=7, spread=1.0, rise=1.5)


def s_fireflies(family, w, h, f, seed=521, v=None):
    """Azoth OUTS and MAIN: fireflies over the marsh water. Loop: they blink in turn; hit: all flash at once and
    scatter a little; rest: two glow dimly. v (0..1, the knob windows: AIR): how many there are and how bright, from
    one dim firefly to a swarm."""
    st, k = state(f)
    world = P.WORLDS[family]
    horizon = int(h * 0.45)
    img, near = backdrop(family, w, h, horizon, seed, ground_rows=2, orb=(int(w * 0.8), horizon // 2, 3))
    water(img, family, horizon + 2, h - 1, seed, orb_x=int(w * 0.8))
    rnd = random.Random(seed)
    homes = [(rnd.randrange(6, w - 6), rnd.randrange(3, h - 6)) for _ in range(7)]
    duty, dim, glow = 3, 0.5, False
    if v is not None:   # critique 14: a step you can see: 0, 3, 8, 15, 25 flies, each lit one with a glow round it
        homes = homes + [(rnd.randrange(4, w - 4), rnd.randrange(3, h - 5)) for _ in range(18)]   # glows clear of the edge
        homes = homes[:FIREFLIES[min(len(FIREFLIES) - 1, int(round(v * (len(FIREFLIES) - 1))))]]
        duty, dim, glow = 4 + int(round(2 * v)), 0.45 + 0.25 * v, True
    lime = (200, 255, 140)
    for i, (x, y) in enumerate(homes):
        if st == "rest":
            if v is not None:       # a knob window keeps its level at rest, dim and still (critique 15: it fell to two)
                put(img, x, y, lime, 0.3 + 0.15 * v)
            elif i < 2:
                put(img, x, y, lime, 0.4)
            continue
        if st == "hit":
            u = min(1.0, k / 4.0)
            ang = rnd.uniform(0, 2 * math.pi)
            xx, yy = x + math.cos(ang) * 2 * u, y + math.sin(ang) * 2 * u
            a = 1.0 if k < 5 else 0.6
            put(img, xx, yy, (255, 255, 220), a)
            if k < 4:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    put(img, xx + dx, yy + dy, lime, 0.6 * a)
            continue
        on = (k + i * 3) % 8 < duty
        xx = x + (1 if (k // 2 + i) % 2 else 0)
        put(img, xx, y, lime if on else P.mix(world["sky"][2], lime, 0.3)[:3], 1.0 if on else dim)
        if on and glow:
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                put(img, xx + dx, y + dy, lime, 0.4)
        elif on:
            put(img, x, y + 1, lime, 0.35)
    return P.cap_light(img)


FIREFLIES = (0, 3, 8, 15, 25)     # the AIR knob window's flies at its five levels (critique 14)


def s_howl(family, w, h, f, seed=541):
    """Azoth OUTS: the husky on a mound under the moon. Loop: it sits, wagging; hit: it howls, notes of sound rising;
    rest: curled asleep."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.55), seed, ground_rows=4, orb=(int(w * 0.78), 7, 5))
    dx = int(w * 0.22)
    if st == "rest":
        spr = dog_sprite(family, "lie")
        place(img, spr, dx, h - 2)
        b = spr.getbbox()
        zzz(img, dx + 5, h - 2 - (b[3] - b[1]) - 2, k)
        return P.cap_light(img)
    spr = dog_at(family, f, bark_frames=(0, 1, 2, 3, 4, 5))
    still = dog_sprite(family, "stand")
    sb = still.getbbox()
    y = 3 - sb[1]
    img.alpha_composite(spr, (dx, y))
    front(img, family, seed, rows=1)
    if st == "hit":
        for j in range(3):
            u = k - j * 2
            if 0 <= u < 6:
                arc(img, dx + 2, y + sb[1] + 2 - u * 1.5, 2 + u, 60, 150, CREAM, 0.8 - 0.12 * u)
    return P.cap_light(img)


def s_flask(family, w, h, f, seed=557):
    """Azoth EXCITER: a round flask on a tripod over a burner, its coil running to a receiver. Loop: bubbles rise;
    hit: it boils, the liquor surging up the neck and sparks leaving it; rest: the burner out, the liquor still."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.62), seed, ground_rows=6)
    glass, glow, ink = (170, 230, 210), world["glow"], world["ink"]
    fx, fy, r = int(w * 0.42), h - 22, 8
    metal = P.mix(world["land"][3], (150, 150, 140), 0.4)[:3]
    for i in range(10):                             # the tripod
        put(img, fx - 6 + i * 0.3, fy + r + i, metal)
        put(img, fx + 6 - i * 0.3, fy + r + i, metal)
    line(img, fx - 7, fy + r + 1, fx + 7, fy + r + 1, metal)
    if st != "rest":                                # the burner's flame
        for i in range(3):
            hgt = 3 + (1 if (k + i) % 3 == 0 else 0) + (3 if st == "hit" and k < 5 else 0)
            for y in range(hgt):
                put(img, fx - 1 + i, fy + r + 8 - y, (255, 200, 90) if y < hgt - 1 else (255, 240, 180))
    else:
        put(img, fx, fy + r + 8, (120, 160, 220))
    level = fy - 2 if st != "hit" else fy - 2 - min(6, k * 2) + (k - 3 if k > 3 else 0)
    for y in range(fy - r, fy + r + 1):             # the flask's belly: glass, the liquor below its level
        for x in range(fx - r, fx + r + 1):
            d = math.hypot(x - fx, y - fy)
            if d <= r:
                c = glass if d > r - 1 else (glow if y >= level else P.mix(glass, world["sky"][2], 0.7)[:3])
                put(img, x, y, c, 0.9 if d > r - 1 else 1.0)
    for y in range(fy - r - 10, fy - r + 1):        # its neck
        put(img, fx - 1, y, glass)
        put(img, fx + 1, y, glass)
        if y >= level:
            put(img, fx, y, glow)
    for i in range(16):                             # the coil to the receiver
        put(img, fx + 1 + i, fy - r - 10 + int(0.05 * i * i), glass, 0.8)
    rx, ry = fx + 18, h - 12
    disc(img, rx, ry, 4, glass, 0.85)
    disc(img, rx, ry + 1, 2.6, P.mix(glow, ink, 0.2)[:3])
    put(img, fx - 3, fy - 3, (255, 255, 255))
    if st == "loop":
        for b in range(3):
            u = ((k + b * 3) % 8) / 8.0
            put(img, fx - 3 + b * 3, fy + r - 2 - u * (r + 2), (230, 255, 245), 0.9)
    elif st == "hit":
        for b in range(5):
            u = ((k * 2 + b * 2) % 8) / 8.0
            put(img, fx - 4 + b * 2, fy + r - 2 - u * (r * 2 + 6), (240, 255, 250))
        sparks(img, fx, fy - r - 11, k, glow, n=7, seed=seed, spread=0.9, rise=1.4)
    return P.cap_light(img)


# Calcinator ----------------------------------------------------------------------------------------------------

def _flame(img, x, y, hgt, world, k, i=0, width=3):
    """A flame `width` px wide and about `hgt` tall from (x, y) up: tapered to a tip, its edge columns lower,
    flickering by k; a pale core at its base."""
    if hgt <= 0:
        return
    mid = (width - 1) / 2.0
    for c in range(width):
        taper = 1.0 - abs(c - mid) / (mid + 1.0)
        hh = int(round(hgt * taper)) + (1 if (k + c + i) % 3 == 0 else 0)
        for yy in range(max(0, hh)):
            tip = yy >= hh - 2
            put(img, x + c, y - yy, world["flame"][1] if tip else world["flame"][0])
    core = max(1, hgt // 3)
    for yy in range(core):
        put(img, x + int(round(mid)), y - yy, (255, 236, 170))


def _blaze(img, x, y, hgt, world, k, width=7):
    """A big flame for a flare: several tongues of different heights side by side."""
    for j in range(0, width, 2):
        rel = abs(j - (width - 1) / 2.0) / ((width - 1) / 2.0 + 0.5)
        hh = int(round(hgt * (1.0 - 0.6 * rel))) - ((j + k) % 3)
        _flame(img, x + j - 1, y, hh, world, k, j, 3)


def s_kiln(family, w, h, f, seed=571):
    """Calcinator MAIN: the bottle kiln. Loop: its smoke billows and its door flickers; hit: flames burst from its
    neck with sparks; rest: the door glows low and the smoke stops."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.62), seed, ground_rows=4, orb=(int(w * 0.8), int(h * 0.62) - 2, 5))
    kx = int(w * 0.32)
    t = None if st == "rest" else (k / 8.0 if st == "loop" else 0.4)
    P._kiln(img, kx, h - 2, world, random.Random(seed), t)
    if st == "hit":
        top = (kx + 8, h - 2 - 26)
        _blaze(img, top[0] - 3, top[1], [5, 7, 6, 5, 4, 3, 2, 1][k], world, k, 5)
        sparks(img, top[0], top[1] - 4, k, world["flame"][1], n=7, seed=seed, rise=1.3)
    return P.cap_light(img)


BELLOWS = {"pal": {"w": (150, 96, 54), "W": (196, 132, 74), "l": (92, 56, 40), "L": (128, 80, 56), "m": (120, 120, 116),
                   "M": (176, 172, 164), "h": (110, 72, 44)},
           "open": ["WWWWWWWWWWWW........",
                    "wwwwwwwwwwwwW.......",
                    ".lLlLlLlLlLlww......",
                    "lLlLlLlLlLlLlwmmmmmm",
                    "lLlLlLlLlLlLlwMMMMMm",
                    ".lLlLlLlLlLlww......",
                    "wwwwwwwwwwwwW.......",
                    "WWWWWWWWWWWW........",
                    ".hh.................",
                    "hhh................."],
           "shut": ["....................",
                    "WWWWWWWWWWWWW.......",
                    "wwwwwwwwwwwwwW......",
                    "lLlLlLlLlLlLlwmmmmmm",
                    "lLlLlLlLlLlLlwMMMMMm",
                    "wwwwwwwwwwwwwW......",
                    "WWWWWWWWWWWWW.......",
                    "....................",
                    ".hh.................",
                    "hhh................."]}


def _fire(img, family, x, y, k, st, big=False):
    world = P.WORLDS[family]
    for i, dx in enumerate((-2, 0, 2)):
        if st == "rest":
            put(img, x + dx, y, world["crack"][0])
            continue
        hgt = 4 + (1 if (k + i) % 2 else 0) + (3 if big else 0) - abs(dx)
        _flame(img, x + dx - 1, y, hgt, world, k, i)
    for dx in range(-4, 5):
        put(img, x + dx, y + 1, P.mix(world["land"][3], world["crack"][0], 0.4)[:3])


def s_bellows(family, w, h, f, seed=587):
    """Calcinator: a pair of bellows feeding a small fire. Loop: they breathe slowly; hit: a hard squeeze, a puff of
    sparks into the fire, which flares; rest: still, the fire down to embers."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.62), seed, ground_rows=4)
    shut = (st == "loop" and k in (3, 4, 5)) or (st == "hit" and k in (0, 1, 2))
    spr = sprite(BELLOWS["shut" if shut else "open"], BELLOWS["pal"], world)
    bx = int(w * 0.18)
    place(img, spr, bx, h - 5)
    fx = bx + spr.width + 6
    _fire(img, family, fx, h - 4, k, st, big=st == "hit" and k < 5)
    if st == "hit":
        sparks(img, fx, h - 10, k, world["flame"][1], n=6, seed=seed, rise=1.2)
        if k < 3:
            for i in range(3):
                put(img, bx + spr.width + 1 + i + k, h - 9, CREAM, 0.6 - 0.15 * i)
    return P.cap_light(img)


BRAZIER = {"pal": {"i": (70, 60, 56), "I": (110, 96, 88), "c": (255, 112, 40)},
           "grid": ["IiiiiiiiiI",
                    ".iiiiiiii.",
                    "..iiiiii..",
                    "...i..i...",
                    "..i....i..",
                    ".i......i."]}


def s_brazier(family, w, h, f, seed=601):
    """Calcinator: a brazier burning on the ash plain. Loop: its fire flickers; hit: it flares tall, throwing sparks;
    rest: embers."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.6), seed, ground_rows=4)
    spr = sprite(BRAZIER["grid"], BRAZIER["pal"], world)
    bx = int(w * 0.6)
    _x, by = place(img, spr, bx, h - 3)
    top = by + 1
    if st == "rest":
        for x in range(bx + 2, bx + 10, 2):
            put(img, x, top, world["crack"][0])
    else:
        if st == "hit":
            _blaze(img, bx + 2, top, 4 + [6, 8, 6, 4, 3, 2, 1, 0][k], world, k, 7)
        else:
            for i, x in enumerate(range(bx + 2, bx + 10, 3)):
                _flame(img, x, top, 3 + (2 if (k + i) % 3 == 0 else 1), world, k, i)
        halo(img, bx + 6, top - 3, 6 if st == "loop" else 9, world["glow"], 0.25)
    if st == "hit":
        sparks(img, bx + 6, top - 8, k, world["flame"][1], n=8, seed=seed, rise=1.4)
    return P.cap_light(img)


def s_grindstone(family, w, h, f, seed=613):
    """Calcinator OSC: a grindstone on its frame. Loop: it turns (a spoke goes round); hit: a shower of sparks from
    the blade held to it; rest: it stands still."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.6), seed, ground_rows=4)
    cx, cy, r = int(w * 0.45), h - 13, 9
    stone, edge, wood = (150, 134, 120), (190, 176, 160), (110, 72, 44)
    for i in range(10):                             # the frame
        put(img, cx - 6 + i * 0.2, cy + 2 + i, wood)
        put(img, cx + 6 - i * 0.2, cy + 2 + i, wood)
    disc(img, cx, cy, r, stone)
    arc(img, cx, cy, r, 0, 360, edge, 1.0, squash=1.0)
    ang = 0.0 if st == "rest" else (k / 8.0 * 2 * math.pi * 0.5 if st == "loop" else k / 8.0 * 2 * math.pi)
    for j in range(2):                              # two spokes, turning
        a = ang + j * math.pi
        line(img, cx, cy, cx + math.cos(a) * (r - 2), cy + math.sin(a) * (r - 2), P.mix(stone, world["ink"], 0.4)[:3])
    disc(img, cx, cy, 1.2, wood)
    bx, by = cx + r + 1, cy - 3                     # the blade held to its rim
    line(img, bx, by, bx + 7, by - 4, (200, 200, 200))
    line(img, bx + 7, by - 4, bx + 11, by - 6, wood)
    if st == "hit" or (st == "loop" and k % 4 == 0):
        n = 9 if st == "hit" else 2
        kk = k if st == "hit" else 1
        rnd = random.Random(seed + kk)
        for i in range(n):
            u = (kk + 1) * rnd.uniform(0.8, 1.6)
            put(img, bx + u * 1.6, by + u * 0.5 - rnd.uniform(0, 2), world["flame"][1], 0.9)
    return P.cap_light(img)


ANVIL = {"pal": {"a": (70, 66, 70), "A": (120, 116, 122), "h": (255, 150, 60), "H": (255, 220, 140), "w": (110, 72, 44),
                 "s": (150, 146, 150)},
         "grid": ["AAAAAAAAAAAAAAA..",
                  "aaaaaaaaaaaaaaaaa",
                  "..aaaaaaaaaaa....",
                  "....aaaaaaa......",
                  "....aaaaaaa......",
                  "...aaaaaaaaa.....",
                  "..aaaaaaaaaaa...."]}


def s_anvil(family, w, h, f, seed=631):
    """Calcinator CONSOLE: hot iron on an anvil, a hammer on a trip arm. Loop: the iron glows, the hammer held up; hit:
    the hammer falls, sparks fly, and it rises again; rest: the iron cold, the hammer resting."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.62), seed, ground_rows=4)
    spr = sprite(ANVIL["grid"], ANVIL["pal"], world)
    ax = int(w * 0.3)
    _x, ay = place(img, spr, ax, h - 3)
    hot = (255, 150, 60) if st != "rest" else (120, 80, 70)
    glowk = 0.5 + 0.5 * wave(k, 8) if st == "loop" else 1.0
    for x in range(ax + 5, ax + 11):
        put(img, x, ay, P.mix(hot, (255, 230, 150), 0.3 * glowk)[:3] if st != "rest" else hot)
    px_, py_ = ax + 30, ay - 12                     # the trip arm's pivot post
    wood = ANVIL["pal"]["w"]
    for y in range(py_, h - 2):
        put(img, px_, y, wood)
    ang = {"loop": 0.45, "rest": -0.05}.get(st, None)
    if st == "hit":
        ang = [-0.05, 0.0, 0.1, 0.2, 0.3, 0.38, 0.42, 0.45][k]
    hx = px_ - 20 * math.cos(ang)
    hy = py_ - 20 * math.sin(ang)
    line(img, px_, py_, hx, hy, wood)
    rect(img, hx - 2, hy - 1, hx + 2, hy + 2, ANVIL["pal"]["s"])
    if st == "hit" and k < 6:
        sparks(img, ax + 8, ay - 1, k, world["flame"][1], n=9, seed=seed, spread=1.2, rise=1.1)
    return P.cap_light(img)


def s_salamander(family, w, h, f, seed=647, v=None):
    """Calcinator: the salamander on its rock. Loop: the flames along its back dance; hit: they flare and its mouth
    opens; rest: embers, eyes closed. v (0..1, the knob windows): the heat of its flames, from embers to a blaze
    (CONSOLE: saturation DRIVE)."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.5), seed, ground_rows=4, orb=(int(w * 0.85), int(h * 0.5) - 2, 4))
    spr, light = hero_at(family, f) if v is None else hero_at(family, f, heat=v)
    x = (w - spr.width) // 2
    feet = h - 1
    b = spr.getbbox()
    if light and st != "rest" and (v is None or v >= 0.08):
        hero_light(img, family, (x + light[0], feet - (b[3] - 1) + light[1]), f, base=6 if v is None else 3 + 3 * v)
    place(img, spr, x, feet)
    if st == "hit" and (v is None or v >= 0.08):
        sparks(img, x + 20, feet - (b[3] - b[1]) + 2, k, world["flame"][1], n=6 if v is None else 2 + int(round(7 * v)),
               seed=seed, rise=1.3 if v is None else 0.8 + 0.9 * v)
    return P.cap_light(img)


def s_embers(family, w, h, f, seed=661):
    """Calcinator VINYL strip: embers in the cracked ash. Loop: they pulse in turn (the crackle); hit: a row of pops,
    sparks jumping; rest: a dull glow."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.45), seed, ground_rows=7)
    P._cracks(img, near, world["crack"], random.Random(seed), max(3, w // 22))
    rnd = random.Random(seed + 1)
    spots = [(rnd.randrange(4, w - 4), rnd.randrange(h - 6, h - 1)) for _ in range(9)]
    for i, (x, y) in enumerate(spots):
        if st == "rest":
            put(img, x, y, world["crack"][0], 0.6)
        elif st == "loop":
            on = (k + i * 3) % 8 < 2
            put(img, x, y, world["crack"][1] if on else world["crack"][0])
            if on:
                put(img, x, y - 1, (255, 236, 170), 0.7)
        else:
            put(img, x, y, (255, 236, 170))
            if i % 2 == 0:
                sparks(img, x, y - 1, k, world["crack"][1], n=3, seed=seed + i, spread=0.6, rise=1.3, life=5)
    return P.cap_light(img)


GRAMOPHONE = {"pal": {"b": (120, 74, 42), "B": (160, 104, 60), "h": (214, 168, 80), "H": (250, 214, 130),
                      "k": (40, 30, 28), "r": (30, 24, 24)},
              "grid": ["..........hhh",
                       ".........hHHh",
                       "........hHHHh",
                       ".......hHHHh.",
                       "......hHHh...",
                       ".....hHh.....",
                       "....hh.......",
                       "...h.........",
                       "..rrrrrr.....",
                       "BBBBBBBBB....",
                       "bbbbbbbbb....",
                       "bbbkbbbbb....",
                       "bbbbbbbbb....",
                       ".b.....b....."]}
NOTE = ["..cc", "..c.", "..c.", "ccc.", "cc.."]


def _note(img, x, y, c, a=1.0):
    for yy, row in enumerate(NOTE):
        for xx, ch in enumerate(row):
            if ch == "c":
                put(img, x + xx, y + yy, c, a)


def s_gramophone(family, w, h, f, seed=677):
    """Calcinator VINYL: a gramophone on the ash plain. Loop: a note drifts from its horn; hit: a burst of notes;
    rest: silent."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.62), seed, ground_rows=4)
    spr = sprite(GRAMOPHONE["grid"], GRAMOPHONE["pal"], world)
    gx = int(w * 0.25)
    _x, gy = place(img, spr, gx, h - 3)
    mouth = (gx + spr.width - 2, gy + 1)
    if st == "loop":
        u = k / 8.0
        _note(img, mouth[0] + 2 + u * 10, mouth[1] - u * 6, CREAM, 0.9 - 0.5 * u)
    elif st == "hit":
        for j in range(3):
            u = (k - j) / 6.0
            if 0 <= u <= 1:
                _note(img, mouth[0] + 2 + u * 14, mouth[1] + 2 - u * 9 - j * 3 + (j - 1) * 2, CREAM, 1.0 - 0.6 * u)
    return P.cap_light(img)


def s_campfire_dog(family, w, h, f, seed=691):
    """Calcinator: the dog by a campfire. Loop: the fire flickers, the dog wags; hit: the fire pops and the dog's ears
    go up; rest: embers, the dog asleep."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.55), seed, ground_rows=4)
    fx = int(w * 0.18)
    _fire(img, family, fx, h - 4, k, st, big=st == "hit" and k < 3)
    if st == "hit":
        sparks(img, fx, h - 9, k, world["flame"][1], n=5, seed=seed, rise=1.4)
    if st != "rest":
        halo(img, fx, h - 7, 6 + (2 if st == "hit" and k < 3 else 0), world["glow"], 0.22)
    dx = int(w * 0.42)
    if st == "rest":
        spr = dog_sprite(family, "lie")
        _x, dy = place(img, spr, dx, h - 2)
        zzz(img, dx + 5, dy - 2, k)
    else:
        spr = dog_at(family, f, bark_frames=(1,))
        place(img, spr, dx, h - 2)
    return P.cap_light(img)


def _sails(img, cx, cy, r, ang, c, edge):
    for j in range(4):
        a = ang + j * math.pi / 2
        for i in range(2, r + 1):
            x, y = cx + math.cos(a) * i, cy + math.sin(a) * i
            put(img, x, y, edge)
            for s in (1, 2):                        # the sail's cloth beside its spar
                put(img, x + math.cos(a + math.pi / 2) * s, y + math.sin(a + math.pi / 2) * s, c)


def s_windmill(family, w, h, f, seed=709):
    """Calcinator PLAYBACK (the tape's speed): a windmill on the ash plain. Loop: its sails turn steadily; hit: a gust
    spins them fast and lifts the dust; rest: they stand still."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.55), seed, ground_rows=4, orb=(int(w * 0.78), int(h * 0.55) - 3, 6))
    mx = int(w * 0.4)
    body = P.mix(world["land"][3], world["ink"], 0.2)[:3]
    for y in range(h - 30, h - 2):                  # the tower, tapering
        half = 3 + (y - (h - 30)) // 9
        for x in range(mx - half, mx + half + 1):
            put(img, x, y, body)
        put(img, mx + half, y, P.mix(body, world["rim"], 0.35)[:3])
    for i in range(4):                              # its cap
        for x in range(mx - 4 + i, mx + 5 - i):
            put(img, x, h - 31 - i, body)
    put(img, mx, h - 12, world["crack"][1])          # a lit door
    put(img, mx, h - 11, world["crack"][0])
    hub = (mx, h - 30)
    step = 0.0 if st == "rest" else (k / 8.0 * (math.pi / 2) if st == "loop" else k / 8.0 * math.pi * 2)
    _sails(img, hub[0], hub[1], 13, step + 0.3, (200, 184, 160), (110, 80, 60))
    disc(img, hub[0], hub[1], 1.2, (90, 70, 60))
    return P.cap_light(img)


def st_kiln_flare(img, family, w, h, f, near=None):
    """DYNAMICS: on a hit, the kiln's neck flares and throws sparks."""
    st, k = state(f)
    world = P.WORLDS[family]
    if st == "hit":
        top = (3 + 8, int(h * 0.5) + 12 - 26)
        _blaze(img, top[0] - 3, top[1], [5, 7, 6, 5, 4, 3, 2, 1][k], world, k, 5)
        sparks(img, top[0], top[1] - 4, k, world["flame"][1], n=8, seed=11, rise=1.3)


def st_forge(img, family, w, h, f, near=None):
    """SPLITS: an anvil in the middle ground, the trip hammer falling on a hit."""
    st, k = state(f)
    world = P.WORLDS[family]
    spr = sprite(ANVIL["grid"], ANVIL["pal"], world)
    ax, ay0 = w // 2 - 6, int(h * 0.66)
    _x, ay = place(img, spr, ax, ay0)
    hot = (255, 150, 60) if st != "rest" else (120, 80, 70)
    for x in range(ax + 5, ax + 11):
        put(img, x, ay, hot)
    px_, py_ = ax + 26, ay - 10
    wood = ANVIL["pal"]["w"]
    for y in range(py_, ay0 + 1):
        put(img, px_, y, wood)
    ang = {"loop": 0.45, "rest": -0.05}.get(st, None)
    if st == "hit":
        ang = [-0.05, 0.0, 0.1, 0.2, 0.3, 0.38, 0.42, 0.45][k]
    hx, hy = px_ - 17 * math.cos(ang), py_ - 17 * math.sin(ang)
    line(img, px_, py_, hx, hy, wood)
    rect(img, hx - 2, hy - 1, hx + 2, hy + 2, ANVIL["pal"]["s"])
    if st == "hit" and k < 6:
        sparks(img, ax + 8, ay - 1, k, world["flame"][1], n=9, seed=5, spread=1.2, rise=1.1)


# Adept ---------------------------------------------------------------------------------------------------------

def s_shimmer(family, w, h, f, seed=727):
    """Adept EQ: heat shimmer in three bands over the dunes (low, mid, high). Loop: the bands waver; hit: a bright
    ripple runs through them; rest: still air."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.42), seed, ground_rows=10, orb=(int(w * 0.7), int(h * 0.42) - 2, 6))
    bands = [(h - 6, (255, 220, 140)), (int(h * 0.62), (255, 236, 180)), (int(h * 0.42) - 4, (255, 246, 210))]
    if st == "rest":
        return P.cap_light(img)
    for j, (by, c) in enumerate(bands):
        for x in range(int(w * 0.38) - j * 3, int(w * 0.96)):     # over the sun's stretch of dunes (image memory)
            ph = (k / 8.0) if st == "loop" else 0.25
            y = by + int(round(1.0 * math.sin(x * (0.35 + 0.15 * j) + 2 * math.pi * ph + j)))
            a = 0.42 + 0.12 * j
            if st == "hit":
                a += 0.3
            if (x // 3 + j) % 3:
                put(img, x, y, c, min(0.95, a))
    return P.cap_light(img)


def s_temple(family, w, h, f, seed=743):
    """Adept EQ: the temple, a fire bowl on its steps. Loop: the fire flickers; hit: it flares and throws sparks;
    rest: unlit."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.58), seed, ground_rows=3, orb=(int(w * 0.82), int(h * 0.58) - 2, 5))
    tx = int(w * 0.2)
    P._temple(img, tx, h - 3, world)
    bx, by = tx + 28, h - 4
    bowl = P.mix(world["land"][3], world["ink"], 0.3)[:3]
    rect(img, bx - 2, by - 1, bx + 2, by - 1, bowl)
    put(img, bx, by, bowl)
    rect(img, bx - 1, by + 1, bx + 1, by + 1, bowl)
    if st != "rest":
        for i in range(3):
            hgt = 2 + (1 if (k + i) % 2 else 0) + ([6, 7, 5, 4, 3, 2, 1, 0][k] if st == "hit" else 0) - abs(i - 1)
            for yy in range(max(1, hgt)):
                put(img, bx - 1 + i, by - 2 - yy, (255, 236, 160) if yy >= hgt - 1 else (255, 170, 60))
        halo(img, bx, by - 4, 5 if st == "loop" else 8, world["glow"], 0.25)
    if st == "hit":
        sparks(img, bx, by - 8, k, (255, 220, 120), n=6, seed=seed, rise=1.3)
    return P.cap_light(img)


def s_kite(family, w, h, f, seed=761, v=None):
    """Adept AIR: a kite on the wind above the dunes, its string to the ground. Loop: it bobs, its tail fluttering; hit:
    a gust lifts it high, the tail whipping; rest: it lies on the sand. v (0..1, the knob windows: the AIR band's
    GAIN): the wind, so the kite's height: on the sand at Off, low on a breeze, high in a strong wind."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.66), seed, ground_rows=4)
    anchor = (4, h - 4)
    calm = (st == "rest" and v is None) or (v is not None and v < 0.04)   # a knob window keeps its height at rest (critique 15)
    if calm:                # (a knob window: 2 art px higher, clear of the window's edge, which its levels cannot cover)
        kx, ky = int(w * 0.55), h - 6 if v is None else h - 8
    elif v is None:         # high on a gust (the hit), else riding steady: only its tail moves (image memory)
        kx = int(w * 0.62)
        ky = int(h * 0.36) - (7 if st == "hit" else 0)
    else:
        kx = int(w * (0.5 + 0.14 * v))
        ky = int(round(h * 0.72 - v * h * 0.44)) - (int(round(2 + 3 * v)) if st == "hit" else 0)
        ky = max(ky, 6)                             # its whole diamond stays in the window
    sag = (4 if v is None else int(round(6 - 4 * v))) if not calm else 0
    for i in range(41):                             # the string, sagging
        u = i / 40.0
        x = anchor[0] + (kx - anchor[0]) * u
        y = anchor[1] + (ky + 4 - anchor[1]) * u + sag * math.sin(math.pi * u)
        if v is not None:                           # never under the sand (nor into the window's edge)
            y = min(y, anchor[1])
        if i % 2 == 0:
            put(img, x, y, CREAM, 0.6)
    red, gold = (230, 90, 60), (250, 210, 100)
    for y in range(-4, 5):                          # the kite: a diamond in two colours
        half = 3 - abs(y) * 3 // 4
        for x in range(-half, half + 1):
            put(img, kx + x, ky + y, red if (x < 0) == (y < 0) else gold)
    line(img, kx - 3, ky, kx + 3, ky, (120, 70, 40))
    line(img, kx, ky - 4, kx, ky + 4, (120, 70, 40))
    if not calm:                                    # its tail, fluttering
        for i in range(1, 9):
            ph = 0.0 if st == "rest" else ((k / 8.0) if st == "loop" else k / 4.0)   # at rest: still
            tx = kx + i * 0.9
            ty = ky + 4 + i * 1.0 + 1.3 * math.sin(i * 0.9 + 2 * math.pi * ph) * (1.6 if st == "hit" else 1.0)
            if v is not None:                       # a low kite's tail trails over the sand, not into it
                ty = min(ty, h - 6)
            put(img, tx, ty, CREAM if i % 3 else red)
    return P.cap_light(img)


def s_obelisk(family, w, h, f, seed=779):
    """Adept LIMIT: an obelisk on the dunes. Loop: its gilded tip glints; hit: a wave of sand rolls in from the right
    and breaks against it, no further (the ceiling); rest: calm."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.6), seed, ground_rows=4, orb=(int(w * 0.2), int(h * 0.6) - 2, 5))
    ox = int(w * 0.4)
    stone = P.mix(world["land"][3], world["ink"], 0.2)[:3]
    for y in range(4, h - 2):
        half = 1 + (y - 4) // 10
        for x in range(ox - half, ox + half + 1):
            put(img, x, y, stone)
        put(img, ox + half, y, P.mix(stone, world["rim"], 0.4)[:3])
    put(img, ox, 3, (255, 232, 150))
    if st == "loop" and k in (2, 3):
        for dx, dy in ((1, 0), (-1, 0), (0, -1)):
            put(img, ox + dx, 3 + dy, (255, 246, 210), 0.8)
    if st == "hit":
        sand = (252, 222, 150)
        frontx = w - 2 - k * 6
        frontx = max(ox + 3, frontx)
        crest = 5 if frontx > ox + 3 else 7 - (k - 4)
        for x in range(int(frontx), w):
            hgt = max(1, crest - int((x - frontx) * 0.18))
            for y in range(h - 3 - hgt, h - 2):
                put(img, x, y, sand if y > h - 3 - hgt else P.mix(sand, world["ink"], 0.35)[:3])
        if frontx <= ox + 3:
            sparks(img, ox + 3, h - 6, k - 4, sand, n=5, seed=seed, spread=0.7, rise=1.2, life=4)
    return P.cap_light(img)


def s_orb(family, w, h, f, seed=797):
    """Adept COMP: the head of the sage's staff, its orb close up. Loop: it pulses gently; hit: it is squeezed narrow
    (compressed) and springs back; rest: dim."""
    st, k = state(f)
    world = P.WORLDS[family]
    img, near = backdrop(family, w, h, int(h * 0.7), seed, ground_rows=2)
    cx, cy = w // 2, h // 2 - 2
    staff = world["staff"]
    for y in range(cy + 6, h):
        put(img, cx, y, staff)
        put(img, cx + 1, y, P.mix(staff, world["ink"], 0.3)[:3])
    for i in range(4):                              # the claws holding it
        put(img, cx - 4 + i, cy + 6 - i // 2, staff)
        put(img, cx + 5 - i, cy + 6 - i // 2, staff)
    if st == "rest":
        r, sq, glow = 4.5, 1.0, P.mix(world["glow"], world["ink"], 0.5)[:3]
    elif st == "hit":
        sq = [0.55, 0.65, 0.8, 1.15, 1.05, 1.0, 1.0, 1.0][k]
        r, glow = 4.5, world["glow"]
        pass
    else:
        r, sq, glow = 4.5 + 0.4 * wave(k, 8), 1.0, world["glow"]
    if st != "rest":
        halo(img, cx, cy, r + 4, world["glow"], 0.3)
    for y in range(int(cy - r / sq) - 1, int(cy + r / sq) + 2):
        for x in range(int(cx - r * sq) - 1, int(cx + r * sq) + 2):
            if math.hypot((x - cx) / sq, (y - cy) * sq) <= r:
                put(img, x, y, glow)
    put(img, cx - 1, cy - 2, (255, 255, 255))
    return P.cap_light(img)


def st_orb_rings(img, family, w, h, f, near=None):
    """EQ HIGH: on a hit, rings of the orb's light spread over the dunes."""
    st, k = state(f)
    world = P.WORLDS[family]
    if st == "hit":
        cx, cy = w - 18, h - 46
        r = 4 + k * 3
        arc(img, cx, cy, r, 0, 360, world["glow"], 0.45 * (1 - k / 9.0), squash=0.8)


def st_gate_storm(img, family, w, h, f, near=None):
    """LIMIT: two pillars of a gate in the middle ground; on a hit a wave of sand rolls in from the right and stops
    at them (the limit)."""
    st, k = state(f)
    world = P.WORLDS[family]
    stone = P.mix(world["land"][3], world["ink"], 0.2)[:3]
    lit = P.mix(stone, world["rim"], 0.45)[:3]
    gx, gy = w // 2 - 10, h - 30
    for px_ in (gx, gx + 9):                        # the pillars and their lintel
        rect(img, px_, gy - 22, px_ + 2, gy, stone)
        for y in range(gy - 22, gy + 1):
            put(img, px_ + 2, y, lit)
    rect(img, gx - 2, gy - 25, gx + 13, gy - 23, stone)
    rect(img, gx - 2, gy - 25, gx + 13, gy - 25, lit)
    if st == "loop":
        rnd = random.Random(k)
        for i in range(5):
            put(img, w - 2 - rnd.randrange(0, 20), gy - rnd.randrange(0, 18), (236, 200, 130), 0.6)
    if st == "hit":
        sand = (252, 222, 150)
        frontx = max(gx + 13, w - 2 - k * 6)
        crest = 10 if frontx > gx + 13 else max(2, 12 - (k - 3) * 2)
        for x in range(int(frontx), w):
            hgt = max(1, crest - int((x - frontx) * 0.3))
            for y in range(gy - hgt, gy + 1):
                put(img, x, y, sand if y > gy - hgt else P.mix(sand, world["ink"], 0.35)[:3])
        if frontx <= gx + 13:
            sparks(img, gx + 13, gy - crest, k - 3, sand, n=6, seed=3, spread=0.8, rise=1.2, life=5)


# ---- the plan: which story each window of each page shows ----
# Keyed by (family, page); the page's windows, in the order the kit lists them (skin_kit.decor), each get one story.
# One subject a page; a page's own module's story in its first window; the free column is the stage.

STAGES = {
    ("ATHANOR", "ROUTES"): None,
    ("AZOTH", "DETECTOR"): st_frog,
    ("AZOTH", "EXCITER"): st_alembic_boil,
    ("CALCINATOR", "DYNAMICS"): st_kiln_flare,
    ("CALCINATOR", "SPLITS"): st_forge,
    ("ADEPT", "EQ HIGH"): None,
    ("ADEPT", "LIMIT"): st_gate_storm,
}

MIRROR = {("AZOTH", "EXCITER"), ("CALCINATOR", "SPLITS"), ("ADEPT", "LIMIT")}   # a plugin's second stage faces the other way
NO_LANDMARK = {("ADEPT", "LIMIT")}      # the gate is that stage's landmark

# Critique 14 (1.4.0): the free columns became controls, so the stages are gone; a bound subject (the kite, the
# salamander, the comet, the fireflies) shows only on its own page, beside its knob, and never unbound elsewhere.
# Azoth's alchemist keeps a home in EXCITER's tall window (HARM INPUT's two free rows).
PLAN = {
    ("ATHANOR", "SLAP"): [s_bark_cliff, s_tower],
    ("ATHANOR", "DELAY"): [s_beacon],
    ("ATHANOR", "PLATE"): [s_meteors, s_aurora, s_moon],
    ("AZOTH", "MAIN"): [s_fireflies],
    ("AZOTH", "EXCITER"): [stage_with(st_alembic_boil, mirror=True)],
    ("AZOTH", "OUTS"): [s_howl, s_fireflies, s_flask],
    ("CALCINATOR", "MAIN"): [s_kiln],
    ("CALCINATOR", "DYNAMICS"): [s_bellows, s_brazier],
    ("CALCINATOR", "OSC"): [s_grindstone],
    ("CALCINATOR", "CONSOLE"): [s_anvil, s_salamander],
    ("CALCINATOR", "SPLITS"): [s_grindstone, s_brazier],
    ("CALCINATOR", "VINYL"): [s_embers, s_gramophone, s_campfire_dog],
    ("CALCINATOR", "PLAYBACK"): [s_embers, s_windmill],
    ("CALCINATOR", "PLATTER"): [s_embers, s_campfire_dog],
    ("ADEPT", "EQ"): [s_shimmer, s_temple],
    ("ADEPT", "EQ HIGH"): [s_orb, s_obelisk],
    ("ADEPT", "COMP"): [s_temple],
    ("ADEPT", "AIR"): [s_kite],
    ("ADEPT", "LIMIT"): [s_obelisk, s_orb],
}


# ---- knob windows (1.3.0, 2026-11-30): a window that also follows a knob on its page ----
# Keyed by (family, page, story). The story takes v (0..1, the knob's normalised value) and is drawn at KNOB_LEVELS
# values; the kit shows the level the knob is in (RangedEnabling, KNOB_STEPS steps) and runs the Scene clock on it.
# "gate": (parameter, its choices in which the knob acts); outside them, and while the window's module is off, the
# window shows level 0 (the knob does nothing then). "off": the knob's minimum reads Off and is a level of its own.

KNOB_LEVELS = 5
KNOB_STEPS = 101
KNOBS = {
    ("ATHANOR", "PLATE", "s_meteors"): {"param": "Plate RT"},
    ("CALCINATOR", "CONSOLE", "s_salamander"): {"param": "Cons Drive", "gate": ("Cons Sat", (0, 1))},
    ("ADEPT", "AIR", "s_kite"): {"param": "Enh E Gain", "off": True},
    ("AZOTH", "MAIN", "s_fireflies"): {"param": "Outs Air", "gate": ("Outs Model", (0,))},
    ("AZOTH", "OUTS", "s_fireflies"): {"param": "Outs Air", "gate": ("Outs Model", (0,))},
}


def knob_for(family, page, fn):
    return KNOBS.get((family, page, getattr(fn, "__name__", "")))


def at_level(fn, v):
    """The story drawn at the knob value v, under the story's own name (one smoke for every level)."""
    def drawn(family, w, h, f, *seed):
        return fn(family, w, h, f, *seed, v=v)
    drawn.__name__ = fn.__name__
    return drawn


def knob_levels(spec):
    """[(v, first step, last step)] for the knob's KNOB_LEVELS levels: level i drawn at i / (n - 1) and shown while the
    knob's step (of KNOB_STEPS) is nearest it; with "off", step 0 alone is level 0."""
    n, top = KNOB_LEVELS, KNOB_STEPS - 1
    out = []
    for i in range(n):
        lo = 0 if i == 0 else int(math.ceil((i - 0.5) / (n - 1) * top))
        hi = top if i == n - 1 else int(math.ceil((i + 0.5) / (n - 1) * top)) - 1
        out.append([i / float(n - 1), lo, hi])
    if spec.get("off"):
        out[0][2], out[1][1] = 0, 1
    return [tuple(o) for o in out]


def story_for(family, page, kind, index):
    """The story function for a page's window: kind "spot" / "stage" / "story" (index: its place among the page's
    story windows). None: no plan (the kit falls back to the still world)."""
    if kind == "spot":
        return s_spot
    if kind == "stage":
        return stage_with(STAGES.get((family, page)), landmark=(family, page) not in NO_LANDMARK,
                          mirror=(family, page) in MIRROR)
    plan = PLAN.get((family, page), [])
    return plan[index] if index < len(plan) else None


def draw(fn, family, w, h, f, seed=0):
    """A window's picture at frame f, w x h art px."""
    return fn(family, w, h, f) if not seed else fn(family, w, h, f, seed)

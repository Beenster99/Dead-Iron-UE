"""Cab interior kit (Docs/CabInteriors.md): the pieces a 1970s military cab is fitted with, in the rebuild's
rugged style (flat plate, hard edges; round only where the real thing is round: dials, knobs, rims, nuts).

Every function adds solids to a kit_shapes.Part in the design frame of vehicle.json (metres, glTF: x her
left, y up, z forward). A place on the dash is given as (c, n, a): its point, the dash's outward normal, and
the dash's "across" (unit, square to n). up = n x a ... worked out by `frame()`.

Text is stamped in a 3x5 block font as raised strokes (no textures: a plate reads in any light), sized by
its letter height. Nothing here copies a real maker's mark, wording or layout: plates, labels and the INOP
stickers carry the game's own short words.
"""
import math
import random

import bmesh
from mathutils import Vector

# 3x5 block letters: rows top to bottom, "1" a raised cell.
FONT = {
    "A": ("010", "101", "111", "101", "101"), "B": ("110", "101", "110", "101", "110"),
    "C": ("011", "100", "100", "100", "011"), "D": ("110", "101", "101", "101", "110"),
    "E": ("111", "100", "110", "100", "111"), "F": ("111", "100", "110", "100", "100"),
    "G": ("011", "100", "101", "101", "011"), "H": ("101", "101", "111", "101", "101"),
    "I": ("111", "010", "010", "010", "111"), "J": ("001", "001", "001", "101", "010"),
    "K": ("101", "101", "110", "101", "101"), "L": ("100", "100", "100", "100", "111"),
    "M": ("101", "111", "111", "101", "101"), "N": ("110", "101", "101", "101", "101"),
    "O": ("010", "101", "101", "101", "010"), "P": ("110", "101", "110", "100", "100"),
    "Q": ("010", "101", "101", "110", "011"), "R": ("110", "101", "110", "101", "101"),
    "S": ("011", "100", "010", "001", "110"), "T": ("111", "010", "010", "010", "010"),
    "U": ("101", "101", "101", "101", "111"), "V": ("101", "101", "101", "101", "010"),
    "W": ("101", "101", "111", "111", "101"), "X": ("101", "101", "010", "101", "101"),
    "Y": ("101", "101", "010", "010", "010"), "Z": ("111", "001", "010", "100", "111"),
    "0": ("111", "101", "101", "101", "111"), "1": ("010", "110", "010", "010", "111"),
    "2": ("110", "001", "010", "100", "111"), "3": ("110", "001", "010", "001", "110"),
    "4": ("101", "101", "111", "001", "001"), "5": ("111", "100", "110", "001", "110"),
    "6": ("011", "100", "111", "101", "111"), "7": ("111", "001", "010", "010", "010"),
    "8": ("111", "101", "111", "101", "111"), "9": ("111", "101", "111", "001", "110"),
    "-": ("000", "000", "111", "000", "000"), "/": ("001", "001", "010", "100", "100"),
    ".": ("000", "000", "000", "000", "010"), " ": ("000", "000", "000", "000", "000"),
}


def frame(n, a):
    """Unit (across, up, out) for a dash place: a made square to n, up = n x a."""
    n = Vector(n).normalized()
    a = Vector(a)
    a = (a - n * a.dot(n)).normalized()
    u = n.cross(a).normalized()
    return a, u, n


def text_width(s, h):
    cell = h / 5.0
    return max(0.0, (len(s) * 4 - 1) * cell)


def text(P, c, n, a, s, h, tag, depth=0.0006):
    """Raised block letters centred on c (on a face whose outward normal is n, reading along a), h high."""
    ax, up, n = frame(n, a)
    cell = h / 5.0
    x0 = -text_width(s, h) / 2
    c = Vector(c)
    for k, ch in enumerate(s.upper()):
        rows = FONT.get(ch, FONT[" "])
        for r, row in enumerate(rows):
            # (runs of raised cells in a row as one stroke: fewer solids)
            col = 0
            while col < 3:
                if row[col] != "1":
                    col += 1
                    continue
                e = col
                while e + 1 < 3 and row[e + 1] == "1":
                    e += 1
                cx = x0 + (k * 4 + (col + e + 1) / 2.0) * cell
                cy = (2 - r) * cell
                P.obox(c + ax * cx + up * cy + n * (depth / 2), ax, up, n, ((e - col + 1) * cell / 2 * 0.96, cell / 2 * 0.96, depth / 2), tag, 0.0)
                col = e + 1


def plate(P, c, n, a, w, h, tag, lines=(), ink="black_metal", rivets=True, t=0.0012, rivet_tag="raw_steel", line_h=None):
    """A riveted data plate w x h standing t proud of the face at c, with its lines of text stamped on it."""
    ax, up, n = frame(n, a)
    c = Vector(c)
    P.obox(c + n * (t / 2 - 0.0004), ax, up, n, (w / 2, h / 2, t / 2 + 0.0004), tag, 0.0004)
    if rivets:
        for sx in (-1, 1):
            for sy in (-1, 1):
                P.rivet(c + ax * sx * (w / 2 - 0.004) + up * sy * (h / 2 - 0.004) + n * t, n, rivet_tag, r=0.0018, h=0.0012)
    if lines:
        k = len(lines)
        lh = line_h or min(h * 0.62 / k, 0.006)
        gap = (h - 0.006 - k * lh) / max(1, k)
        y = h / 2 - 0.003 - gap / 2 - lh / 2
        for s in lines:
            if s:
                hh = min(lh, (w - 0.012) / max(1, len(s) * 4 - 1) * 5)
                text(P, c + up * y + n * t, n, ax, s, hh, ink)
            y -= lh + gap


def shift_pattern(P, c, n, a, w, h, tag, gears, rev_left=True, ink="black_metal"):
    """A gear-shift plate: the gate drawn as raised strokes, numbers at the slot ends."""
    ax, up, n = frame(n, a)
    c = Vector(c)
    t = 0.0012
    P.obox(c + n * (t / 2 - 0.0004), ax, up, n, (w / 2, h / 2, t / 2 + 0.0004), tag, 0.0004)
    for sx in (-1, 1):
        for sy in (-1, 1):
            P.rivet(c + ax * sx * (w / 2 - 0.004) + up * sy * (h / 2 - 0.004) + n * t, n, "raw_steel", r=0.0018, h=0.0012)
    planes = (gears + 1) // 2 + 1
    xs = [(-0.5 + (i + 0.5) / planes) * (w - 0.016) for i in range(planes)]
    sw, sh = 0.0012, h * 0.28
    f = c + n * t
    P.obox(f + n * 0.0003, ax, up, n, ((xs[-1] - xs[0]) / 2 + sw, sw / 2, 0.0003), ink, 0.0)   # crossway
    P.obox(f + ax * ((xs[0] + xs[-1]) / 2) + n * 0.0003, ax, up, n, (0.0001, 0.0001, 0.0003), ink, 0.0)
    labels = ["R"] + [str(g) for g in range(1, gears + 1)]
    for i, x in enumerate(xs):
        slots = [(1, labels[0])] if i == 0 else [(1, labels[2 * i - 1])] + ([(-1, labels[2 * i])] if 2 * i < len(labels) else [])
        if i == 0:
            slots = [(1 if rev_left else -1, "R")]
        for (d, lab) in slots:
            P.obox(f + ax * x + up * (d * sh / 2) + n * 0.0003, ax, up, n, (sw / 2, sh / 2, 0.0003), ink, 0.0)
            text(P, f + ax * x + up * d * (sh + 0.005), n, ax, lab, 0.0045, ink)
    return P


def ring(P, c, n, ro, ri, h, tag, n_seg=32):
    """A flat-faced turned ring (a dial rim, a bush): one swept solid, so no seams."""
    P.sweep_ring(Vector(c) - Vector(n).normalized() * (h / 2), n, [(ri, 0.0), (ro, 0.0), (ro, h), (ri, h)], tag, n=n_seg)


def bezel(P, c, n, r, style, tag, screws_tag="raw_steel"):
    """A dial's bezel round the game's dial face (Data/Dash/dash.json: the face 9 mm out, its needle
    10.5 mm): c is Data/Fix/works.json's dash point, 4 mm out of the dash. style: 'ring' (a turned rim),
    'flange' (a square flange screwed to the panel, US), 'deep' (a deep pot with a chrome ring, Soviet)."""
    c, n = Vector(c), Vector(n).normalized()
    back = c - n * 0.006            # into the dash a little: it sits on it
    if style == "flange":
        a = Vector((1, 0, 0))
        ax, up, n = frame(n, a)
        h = r + 0.009
        for (sx, sy, w_, h_) in ((0, 1, h, 0.005), (0, -1, h, 0.005), (1, 0, 0.005, h), (-1, 0, 0.005, h)):
            P.obox(back + ax * sx * (h - 0.005) + up * sy * (h - 0.005) + n * 0.0075, ax, up, n, (w_, h_, 0.0075), tag, 0.0008)
        ring(P, back + n * 0.0085, n, r + 0.004, r, 0.017, tag)
        for sx in (-1, 1):
            for sy in (-1, 1):
                P.cyl(back + ax * sx * (h - 0.005) + up * sy * (h - 0.005) + n * 0.0155, n, 0.0022, 0.002, screws_tag, n=8)
    elif style == "deep":
        ring(P, back + n * 0.008, n, r + 0.006, r + 0.001, 0.016, "black_metal")
        ring(P, back + n * 0.0165, n, r + 0.005, r, 0.004, tag)
    else:
        ring(P, back + n * 0.0085, n, r + 0.0045, r, 0.017, tag)
        ring(P, back + n * 0.016, n, r + 0.0025, r - 0.0005, 0.003, tag)


def lamp(P, c, n, a, r, lens, body="chrome", square=False):
    """A warning lamp: a round (or square) lens in its bezel."""
    c, n = Vector(c), Vector(n).normalized()
    if square:
        ax, up, n = frame(n, a)
        P.obox(c + n * 0.003, ax, up, n, (r + 0.003, r + 0.003, 0.004), body, 0.0006)
        P.obox(c + n * 0.0075, ax, up, n, (r, r, 0.001), lens, 0.0004)
    else:
        P.cyl(c + n * 0.003, n, r + 0.003, 0.008, body, n=14)
        P.cyl(c + n * 0.0075, n, r, 0.003, lens, n=14, r2=r * 0.7)


def toggle_base(P, c, n, a, tag="chrome", guard=False, guard_tag="raw_steel"):
    """The fixed part of a toggle switch: its threaded bush and nut (and a pair of guard ears)."""
    c, n = Vector(c), Vector(n).normalized()
    P.cyl(c + n * 0.002, n, 0.0085, 0.004, tag, n=6, bevel=0.0004)        # the hex nut
    P.cyl(c + n * 0.0055, n, 0.006, 0.004, tag, n=12)                       # the bush
    if guard:
        ax, up, n = frame(n, a)
        for s in (-1, 1):
            P.obox(c + ax * s * 0.011 + n * 0.012, ax, up, n, (0.0012, 0.007, 0.012), guard_tag, 0.0004)


def toggle_bat(P, c, n, a, length=0.022, tag="chrome", style="bat"):
    """The moving part of a toggle (its own lever mesh): stands out of the bush along n at rest."""
    c, n = Vector(c), Vector(n).normalized()
    ax, up, n = frame(n, a)
    if style == "tumbler":          # a long flat tumbler (Soviet)
        P.obox(c + n * (0.006 + length / 2), ax, up, n, (0.0035, 0.0015, length / 2), tag, 0.0006)
        P.obox(c + n * (0.006 + length - 0.003), ax, up, n, (0.0045, 0.0022, 0.003), tag, 0.0006)
    else:
        P.cyl(c + n * 0.006, n, 0.0022, length, tag, n=10, r2=0.0016, centred=False)
        P.cyl(c + n * (0.006 + length), n, 0.0032, 0.004, tag, n=10)


def rotary_knob(P, c, n, a, r, tag, pointer_tag="label_white", style="bar"):
    """A rotary switch's knob (its own lever mesh, turning about n): a fluted round knob with a pointer
    ('round'), or a bar knob ('bar': a flat bakelite bar across a round boss), with a lock lever ('lock')."""
    c, n = Vector(c), Vector(n).normalized()
    ax, up, n = frame(n, a)
    P.cyl(c + n * 0.0005, n, 0.004, 0.006, "raw_steel", n=10, centred=False)        # its spindle
    if style == "round":
        P.cyl(c + n * 0.004, n, r, 0.014, tag, n=20, r2=r * 0.92, centred=False)
        for k in range(10):
            t = 2 * math.pi * k / 10
            d = ax * math.cos(t) + up * math.sin(t)
            P.obox(c + d * r + n * 0.011, d, n.cross(d), n, (0.0008, 0.0012, 0.006), tag, 0.0)
        P.obox(c + up * (r * 0.55) + n * 0.0182, ax, up, n, (0.0009, r * 0.4, 0.0003), pointer_tag, 0.0)
    else:
        P.cyl(c + n * 0.004, n, r * 0.62, 0.008, tag, n=16, centred=False)
        P.obox(c + n * 0.016, ax, up, n, (0.0045, r, 0.0055), tag, 0.0012)
        P.obox(c + up * (r - 0.004) + n * 0.0217, ax, up, n, (0.0011, 0.0035, 0.0003), pointer_tag, 0.0)
        if style == "lock":
            P.obox(c + ax * (r * 0.9) + n * 0.007, ax, up, n, (r * 0.55, 0.003, 0.0015), "raw_steel", 0.0005)


def pull_knob(P, c, n, a, r, tag, style="knob", shaft_tag="chrome"):
    """A pull knob or button (its own lever mesh, sliding along n): 'knob' (a round knob on a chrome
    shaft), 'tee' (a T-handle), 'button' (a starter's push button in a rubber boot)."""
    c, n = Vector(c), Vector(n).normalized()
    ax, up, n = frame(n, a)
    if style == "button":
        P.cyl(c + n * 0.0005, n, r, 0.008, tag, n=16, r2=r * 0.85, centred=False)
        return
    P.cyl(c - n * 0.01, n, 0.0028, 0.022, shaft_tag, n=10, centred=False)
    if style == "tee":
        P.obox(c + n * 0.016, ax, up, n, (r * 1.6, 0.0055, 0.0055), tag, 0.0015)
    else:
        P.cyl(c + n * 0.011, n, r, 0.012, tag, n=18, r2=r * 0.85, centred=False)


def bush(P, c, n, r, tag="chrome", depth=0.004):
    """The fixed collar a knob slides or turns in."""
    c, n = Vector(c), Vector(n).normalized()
    P.cyl(c + n * (depth / 2 - 0.002), n, r, depth + 0.002, tag, n=14)


def key_isolator(P, c, n, a, tag="knob_red"):
    """A battery master switch's removable key (its own lever mesh, turning about n): a red T key."""
    c, n = Vector(c), Vector(n).normalized()
    ax, up, n = frame(n, a)
    P.cyl(c, n, 0.004, 0.012, "raw_steel", n=10, centred=False)
    P.obox(c + n * 0.021, ax, up, n, (0.006, 0.019, 0.009), tag, 0.0015)


def arc(P, c, u, v, prof, t0, t1, tag, step=math.radians(9)):
    """A closed (r, along) profile turned about c from angle t0 to t1 in the plane of unit u, v (along = u x v),
    capped at both ends: one solid."""
    c, u, v = Vector(c), Vector(u), Vector(v)
    ax = u.cross(v).normalized()
    n = max(1, int(math.ceil((t1 - t0) / step)))
    bm = bmesh.new()
    rings = []
    for i in range(n + 1):
        t = t0 + (t1 - t0) * i / n
        d = u * math.cos(t) + v * math.sin(t)
        rings.append([bm.verts.new(c + d * r + ax * a) for (r, a) in prof])
    m = len(prof)
    for i in range(n):
        A, B = rings[i], rings[i + 1]
        for k in range(m):
            bm.faces.new((A[k], A[(k + 1) % m], B[(k + 1) % m], B[k]))
    bm.faces.new(rings[0])
    bm.faces.new(list(reversed(rings[-1])))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return P._add(bm, tag, 0.0)


def worn_patch(P, c, n, a, r, tag="raw_steel", seed=0, t=0.0003):
    """Paint rubbed through to the steel by fingers round a switch: an irregular flat patch on the face."""
    rnd = random.Random(seed)
    ax, up, n = frame(n, a)
    pts = []
    for k in range(11):
        th = 2 * math.pi * k / 11
        rr = r * (0.7 + 0.45 * rnd.random())
        q = Vector(c) + (ax * math.cos(th) + up * math.sin(th) * 0.8) * rr
        pts += [q - n * 0.0002, q + n * t]
    P.hull(pts, tag, 0.0)


def chips(P, c, n, a, w, h, tag="raw_steel", seed=0, k=4):
    """Chipped paint on a panel's front edges: small slivers of bare steel along them."""
    rnd = random.Random(seed)
    ax, up, n = frame(n, a)
    c = Vector(c)
    for _ in range(k):
        side = rnd.choice(((1, 0), (-1, 0), (0, 1), (0, -1)))
        L = 0.004 + 0.01 * rnd.random()
        along = (rnd.random() - 0.5) * (h if side[0] else w) * 0.8
        if side[0]:
            q = c + ax * side[0] * (w / 2 - 0.0012) + up * along
            P.obox(q + n * 0.0002, ax, up, n, (0.0014, L / 2, 0.0004), tag, 0.0)
        else:
            q = c + up * side[1] * (h / 2 - 0.0012) + ax * along
            P.obox(q + n * 0.0002, ax, up, n, (L / 2, 0.0014, 0.0004), tag, 0.0)


def sticker(P, c, n, a, w, h, tag, word, seed=0, ink="black_metal"):
    """An INOP sticker, a little skew and lifting at one corner, its print in ink."""
    rnd = random.Random(seed)
    ax, up, n = frame(n, a)
    tilt = math.radians(rnd.uniform(-5, 5))
    ax, up = ax * math.cos(tilt) + up * math.sin(tilt), up * math.cos(tilt) - ax * math.sin(tilt)
    c = Vector(c)
    lift = rnd.choice(((1, 1), (-1, 1), (1, -1), (-1, -1)))
    pts = []
    for sx in (-1, 1):
        for sy in (-1, 1):
            q = c + ax * sx * w / 2 + up * sy * h / 2
            up_off = 0.0012 if (sx, sy) == lift else 0.0
            pts += [q - n * 0.0002, q + n * (0.0004 + up_off)]
    P.hull(pts, tag, 0.0)
    text(P, c + n * 0.0004, n, ax, word, h * 0.55, ink, depth=0.0003)


def wheel(P, centre, face, radius, spokes, rim_tag, spoke_tag, hub_tag, style="flat", rim_t=0.014, twelve=None, worn_tag=None):
    """A steering wheel round `centre`, facing the driver along `face`: a faceted round rim (a real round
    thing), spokes and a hub with its horn push. style: 'flat' (pressed steel spokes), 'rod' (triple spring
    rods per spoke), 'dish' (spokes stepped back to the hub)."""
    c, f = Vector(centre), Vector(face).normalized()
    up = Vector(twelve) if twelve is not None else Vector((0, 1, 0))
    up = (up - f * up.dot(f)).normalized()
    ac = up.cross(f).normalized()
    h = rim_t / 2
    prof = [(radius + h * math.cos(math.pi * (k + 0.5) / 4), h * 1.08 * math.sin(math.pi * (k + 0.5) / 4)) for k in range(8)]
    if worn_tag:
        # Hand wear (the person, 7 Dec: "wear and tear?"): the rim polished where hands hold it, at ten to two
        # and a quarter to three, in its own worn surface; the rest as made.
        for (a0, a1, is_worn) in ((40, 140, False), (140, 205, True), (205, 335, False), (335, 400, True)):
            arc(P, c, ac, up, prof, math.radians(a0), math.radians(a1), worn_tag if is_worn else rim_tag)
    else:
        P.sweep_ring(c, f, prof, rim_tag, n=40)
    dish = 0.035 if style == "dish" else 0.012
    hub = c - f * dish
    P.cyl(hub - f * 0.03, f, 0.03, 0.05, spoke_tag, n=16, centred=False)                  # hub boss onto the column
    P.cyl(hub + f * 0.019, f, 0.026, 0.008, hub_tag, n=16, centred=False)                 # horn push
    if style in ("flat", "dish"):
        P.cyl(hub + f * 0.017, f, 0.035, 0.004, spoke_tag, n=16, centred=False)
    angles = {2: (0, 180), 3: (0, 180, 270), 4: (45, 135, 225, 315)}[spokes]
    for deg in angles:
        t = math.radians(deg)
        d = ac * math.cos(t) + up * math.sin(t)
        a = hub + d * 0.028 + f * 0.012
        b = c + d * (radius - rim_t * 0.3)
        side = f.cross(d).normalized()
        if style == "rod":
            for k in (-1, 0, 1):
                P.beam(a + side * k * 0.007, b + side * k * 0.007, 0.004, 0.004, spoke_tag, up=f, bevel=0.0008)
        else:
            P.beam(a, b, 0.024 if spokes > 2 else 0.032, 0.004, spoke_tag, up=f, bevel=0.0012)
            P.beam(a + f * 0.002, b + f * 0.002, 0.006, 0.006, spoke_tag, up=f, bevel=0.0012)


def gaiter(P, c, up, w, h, tag="rubber"):
    """A square rubber boot round a lever where it goes through the floor (flat-sided: rugged), c on the floor."""
    c, up = Vector(c), Vector(up).normalized()
    a = Vector((1, 0, 0))
    a = (a - up * a.dot(up)).normalized()
    b = up.cross(a)
    pts = []
    for (s, y) in ((w, -0.004), (w * 0.82, h * 0.35), (w * 0.5, h * 0.75), (w * 0.32, h)):
        for sx in (-1, 1):
            for sz in (-1, 1):
                pts.append(c + a * sx * s / 2 + b * sz * s / 2 + up * y)
    P.hull(pts, tag, 0.002)
    P.obox(c + up * 0.002, a, up, b, (w / 2 + 0.008, 0.002, w / 2 + 0.008), "raw_steel", 0.0006)   # its clamp ring plate


def gauge(P, c, n, a, r, name, bezel_style, bezel_tag, needle_deg=-60.0):
    """A dial the game doesn't drive yet (an air pressure gauge): its own face with ticks, a needle at rest,
    its name, and the style's bezel. c is on the dash face."""
    c = Vector(c)
    ax, up, n = frame(n, a)
    P.cyl(c + n * 0.002, n, r + 0.001, 0.005, "bakelite", n=28)                  # the case's face
    f = c + n * 0.0045
    for k in range(11):
        t = math.radians(225 - 27 * k)
        d = ax * math.cos(t) + up * math.sin(t)
        long_ = k % 5 == 0
        P.obox(f + d * (r * (0.8 if long_ else 0.85)), d, n.cross(d), n, ((0.11 if long_ else 0.07) * r, 0.0008, 0.0003), "label_white", 0.0)
    t = math.radians(225 + needle_deg)
    d = ax * math.cos(t) + up * math.sin(t)
    P.obox(f + d * (r * 0.35) + n * 0.0008, d, n.cross(d), n, (r * 0.42, 0.0009, 0.0003), "label_white", 0.0)
    P.cyl(f + n * 0.0008, n, 0.003, 0.002, "chrome", n=10)
    text(P, f - up * (r * 0.42), n, ax, name, r * 0.22, "label_white", depth=0.0003)
    bezel(P, c + n * 0.004, n, r, bezel_style, bezel_tag)

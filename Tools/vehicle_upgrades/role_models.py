"""
Vehicle upgrades stage V5, part C: ground, crew and workshop kits (Docs/VehicleUpgrades.md "V5 role
kits: ground, crew and workshop"). The models, made by Tools/vehicle_upgrades/upgrades.py for each kind
that takes them, from her own parts.

Each model function takes (m, u, p) (her vehicle.json, the upgrade's row, the point it bolts to) and
gives a dict, as running.py's do (upgrades.py place_from):
    model      the place's Model, in its frame (its pivot at the point's place)
    bolts      its fixings, in that frame
    on         the parts it hangs on (none here: each bolts to her frame or floor)
    beams      for one with lamps: each lamp's place in that frame, in the order of the row's `beams`
    controls   for one worked from her cab: each control's place on her (vehicle.json's frame), in the
               order of the row's `controls`
Each is drawn about its own box in the point (its row's offset), out of boxes, every face at least 2 mm
from any other face of the same model that looks the same way (nothing z-fights; the tool checks).
"""
import json
import math
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
Model = None   # (upgrades.py's, handed in when it loads this)
G = 0.002      # what one piece stands clear of the next


def _off(u):
    return u.get('offset') or [0, 0, 0]


class _At:
    """Boxes drawn about the upgrade's own place in its point (its offset), with its bolts."""

    def __init__(self, u):
        self.md = Model()
        self.o = _off(u)
        self.bolts = []

    def box(self, surface, lo, hi):
        o = self.o
        self.md.box(surface, tuple(a + b for a, b in zip(lo, o)), tuple(a + b for a, b in zip(hi, o)))

    def tube(self, surface, c, y0, y1, r_out, r_in, n=32):
        o = self.o
        self.md.tube(surface, (c[0] + o[0], c[1] + o[2]), y0 + o[1], y1 + o[1], r_out, r_in, n)

    def bolt(self, x, y, z):
        self.bolts.append([round(float(v), 4) + 0.0 for v in (x + self.o[0], y + self.o[1], z + self.o[2])])

    def at(self, x, y, z):
        return (x + self.o[0], y + self.o[1], z + self.o[2])


# ---- her cab's switches for the blade and the spade -------------------------------------------------

def _cab_switches(m):
    """Her seat (Data/Vehicles/cabs.json, her design frame: x right, -z forward) and its controls."""
    cabs = json.load(open(os.path.join(ROOT, 'Data', 'Vehicles', 'cabs.json')))
    return cabs.get(m['kind'])


def switch_at(m, k):
    """Where her k-th added switch goes (vehicle.json's frame): beside her headlamps switch on her dash,
    stepping across towards her middle 10 cm at a time, then down, clear (9 cm) of every control she has."""
    seat = _cab_switches(m)
    if not seat:
        return None
    ctl = seat.get('controls', [])
    lamps = next((c for c in ctl if c['id'] == 'lamps'), ctl[0] if ctl else None)
    if lamps is None:
        return None
    lx, ly, lz = lamps['at']
    toward = -1 if lx > 0 else 1   # (towards her middle)
    taken = [np.array(c['at'], float) for c in ctl]
    found = []
    for dy in (0.0, -0.08, -0.16, 0.08):
        for i in range(1, 8):
            p = np.array((lx + toward * 0.1 * i, ly + dy, lz), float)
            if all(np.linalg.norm(p - t) > 0.09 for t in taken + found):
                found.append(p)
                if len(found) > k:
                    d = found[k]
                    return [round(-float(d[0]), 4) + 0.0, round(float(d[1]), 4) + 0.0, round(-float(d[2]), 4) + 0.0]
    return None


# ---- ground: the dozer blade and the recovery spade -----------------------------------------------

def dozer_blade(m, u, p):
    """A push blade ahead of her on two push arms back to her front frame, drawn raised (the game lowers
    it 0.28 m when its switch is down). Its moldboard is stepped back as it rises (the curl that rolls
    the spoil forward), a hardened cutting edge along its foot, end plates at each side."""
    d = _At(u)
    W = p['size'][0]
    h = W / 2
    hi = h - 0.034           # (the moldboard between the end plates)
    # Cutting edge and moldboard, rising and stepping back.
    d.box('raw_steel', (-hi, -0.15, 0.124), (hi, -0.072, 0.172))
    d.box('paint_frame', (-hi, -0.07, 0.10), (hi, 0.12, 0.14))
    d.box('paint_frame', (-hi, 0.122, 0.064), (hi, 0.30, 0.104))
    d.box('paint_frame', (-hi, 0.302, 0.022), (hi, 0.43, 0.062))
    # End plates (taller and deeper than the board, so their faces are never the board's).
    for s in (-1, 1):
        x0, x1 = (h - 0.032, h) if s > 0 else (-h, -h + 0.032)
        d.box('paint_frame', (x0, -0.146, -0.06), (x1, 0.44, 0.176))
    # Ribs behind the board.
    for x in np.linspace(-hi + 0.2, hi - 0.2, 5):
        d.box('paint_frame', (x - 0.02, -0.06, -0.05), (x + 0.02, 0.40, 0.018))
    # Push arms back to her frame (the front of her chassis or hull), and their rams.
    back = _frame_front(m) - p['at'][2] - _off(u)[2]
    up = max(0.17, _frame_low(m) - p['at'][1] - _off(u)[1] + 0.04)   # (the brackets up to her frame)
    for s in (-1, 1):
        x = s * W * 0.3
        d.box('paint_frame', (x - 0.06, -0.06, back + 0.03), (x + 0.06, 0.06, -0.052))
        d.box('black_metal', (x - 0.035, 0.08, back + 0.06), (x + 0.035, 0.15, -0.06))
        d.box('raw_steel', (x - 0.022, 0.092, -0.058), (x + 0.022, 0.138, 0.016))
        d.box('paint_frame', (x - 0.09, -0.09, back), (x + 0.09, up, back + 0.028))
        for dx in (-0.05, 0.05):
            for y in (-0.05, up - 0.04):
                d.bolt(x + dx, y, back + 0.03)
    controls = [switch_at(m, 0)]
    return {'model': d.md, 'bolts': d.bolts, 'on': [], 'controls': [c for c in controls if c]}


def recovery_spade(m, u, p):
    """A hinged spade behind her tail, drawn raised; its switch lets it down (0.35 m) to dig its teeth in
    and hold her against a winch's pull (Sim/VehicleUpgrades/GroundKit)."""
    d = _At(u)
    W = p['size'][0]
    h = W / 2
    # The blade of the spade and its teeth, behind her (-z).
    d.box('paint_frame', (-h + 0.03, -0.05, -0.26), (h - 0.03, 0.40, -0.21))
    for x in np.linspace(-h + 0.15, h - 0.15, 6):
        d.box('raw_steel', (x - 0.05, -0.18, -0.252), (x + 0.05, -0.052, -0.218))
    # Stiffeners on its face toward her.
    for x in np.linspace(-h + 0.2, h - 0.2, 4):
        d.box('paint_frame', (x - 0.025, -0.03, -0.208), (x + 0.025, 0.38, -0.12))
    # Arms forward to her tail, a cross tube at the hinge, rams above.
    fwd = _tail(m) - p['at'][2] - _off(u)[2]
    for s in (-1, 1):
        x = s * (h - 0.12)
        d.box('paint_frame', (x - 0.07, 0.0, -0.118), (x + 0.07, 0.12, fwd - 0.03))
        d.box('black_metal', (x - 0.04, 0.16, -0.1), (x + 0.04, 0.24, fwd - 0.05))
        d.box('paint_frame', (x - 0.1, -0.03, fwd - 0.028), (x + 0.1, 0.27, fwd))
        for dx in (-0.06, 0.06):
            for y in (0.0, 0.22):
                d.bolt(x + dx, y, fwd - 0.03)
    d.box('raw_steel', (-h + 0.2, 0.03, -0.11), (h - 0.2, 0.09, -0.05))
    return {'model': d.md, 'bolts': d.bolts, 'on': [], 'controls': [c for c in [switch_at(m, 1)] if c]}


def _frame_front(m):
    """Her front frame's z (vehicle.json): the back of her bumper, or a hull's front."""
    for pid in ('bumper', 'drawbar'):
        b = next((q for q in m['parts'] if q['id'] == pid), None)
        if b:
            return b['bounds']['min'][2]
    f = next(q for q in m['parts'] if q['id'] in ('fixed', 'shell'))
    return f['bounds']['max'][2]


def _frame_low(m):
    """The bottom of her bumper (her frame's front), or a hull's floor."""
    b = next((q for q in m['parts'] if q['id'] in ('bumper', 'drawbar')), None)
    if b:
        return b['bounds']['min'][1]
    f = next(q for q in m['parts'] if q['id'] in ('fixed', 'shell'))
    return f['bounds']['min'][1]


def _tail(m):
    f = next(q for q in m['parts'] if q['id'] in ('fixed', 'shell'))
    return f['bounds']['min'][2]


# ---- the Ranger's bed: canvas tilt, hard body ----------------------------------------------------

def canvas_tilt(m, u, p):
    """Five steel hoops over her bed in stake pockets, the canvas's front panel, the back flap rolled up and
    strapped (the sheet over the hoops is cloth: Cloth/DICloth). (Her load stacks to the hoops under it: Sim/Cargo, the floor's `high`.)"""
    d = _At(u)
    W, H, L = p['size']
    h, top, base = W / 2, H / 2 - 0.02, -H / 2 + 0.02
    zs = np.linspace(-L / 2 + 0.06, L / 2 - 0.06, 5)
    for z in zs:
        for s in (-1, 1):
            x0, x1 = (h - 0.05, h - 0.02) if s > 0 else (-h + 0.02, -h + 0.05)
            d.box('raw_steel', (x0, base, z - 0.015), (x1, top - 0.04, z + 0.015))
        d.box('raw_steel', (-h + 0.02, top - 0.038, z - 0.015), (h - 0.02, top - 0.008, z + 0.015))
    # The sheet's top and sides, from the top to 0.4 m over her floor, are Chaos Cloth (Cloth/DICloth, made in the
    # editor: Docs/Authoring/cloth_canvas_tilt.py), over these hoops. Its front panel against her headboard stays.
    d.box('paint', (-h + 0.018, base + 0.4, L / 2 - 0.016), (h - 0.018, top - 0.008, L / 2 - 0.008))
    # The back flap rolled up under the top, and its two straps.
    d.box('paint', (-h + 0.05, top - 0.17, -L / 2 + 0.01), (h - 0.05, top - 0.044, -L / 2 + 0.12))
    for x in (-h * 0.5, h * 0.5):
        d.box('black_metal', (x - 0.02, top - 0.19, -L / 2 + 0.0), (x + 0.02, top - 0.042, -L / 2 + 0.006))
    for z in zs[::2]:
        for s in (-1, 1):
            d.bolt(s * (h - 0.035), base + 0.02, z)
    return {'model': d.md, 'bolts': d.bolts, 'on': []}


def hard_body(m, u, p):
    """A steel box body on her bed: walls, a roof, two rear doors and a locker each side low down. (Her load
    stacks to its roof inside, and its lockers carry a strap and a shovel more.)"""
    d = _At(u)
    W, H, L = p['size']
    h, top, base = W / 2, H / 2 - 0.02, -H / 2 + 0.02
    t = 0.03
    for s in (-1, 1):
        x0, x1 = (h - t, h) if s > 0 else (-h, -h + t)
        d.box('paint', (x0, base, -L / 2 + 0.06), (x1, top - 0.034, L / 2 - 0.06))
        # Lockers, standing out of the wall low down.
        xo0, xo1 = (h + G, h + 0.04) if s > 0 else (-h - 0.04, -h - G)
        d.box('paint', (xo0, base + 0.05, -0.6), (xo1, base + 0.4, 0.3))
        d.box('raw_steel', ((xo1 + G) if s > 0 else (xo0 - 0.014), base + 0.2, -0.17), ((xo1 + 0.014) if s > 0 else (xo0 - G), base + 0.25, -0.13))
    # Corner posts at the ends (round the walls' ends).
    for s in (-1, 1):
        for e in (-1, 1):
            x0, x1 = (h - 0.06, h + 0.012) if s > 0 else (-h - 0.012, -h + 0.06)
            z0, z1 = (L / 2 - 0.058, L / 2) if e > 0 else (-L / 2, -L / 2 + 0.058)
            d.box('paint_frame', (x0, base - 0.004, z0), (x1, top - 0.03, z1))
    d.box('paint', (-h - 0.014, top - 0.03, -L / 2 - 0.006), (h + 0.014, top, L / 2 + 0.006))
    d.box('paint', (-h + t + G, base, L / 2 - 0.05), (h - t - G, top - 0.034, L / 2 - 0.02))
    # Two rear doors with a gap between, their handle and hinges.
    for s in (-1, 1):
        x0, x1 = (0.006, h - 0.062) if s > 0 else (-h + 0.062, -0.006)
        d.box('paint', (x0, base + 0.01, -L / 2 + 0.02), (x1, top - 0.04, -L / 2 + 0.05))
        hx = s * (h - 0.07)
        for y in (base + 0.25, top - 0.3):
            d.box('raw_steel', (hx - 0.02, y, -L / 2 + 0.004), (hx + 0.02, y + 0.08, -L / 2 + 0.018))
    d.box('raw_steel', (0.02, base + 0.8, -L / 2 + 0.006), (0.04, base + 1.0, -L / 2 + 0.018))
    for z in (-L / 2 + 0.2, 0, L / 2 - 0.2):
        for s in (-1, 1):
            d.bolt(s * (h - 0.015), base + 0.02, z)
    return {'model': d.md, 'bolts': d.bolts, 'on': []}


# ---- lamps: the spotlight ring and the searchlight ------------------------------------------------

def _round_lamp(d, x, y, z, face, r=0.07, depth=0.09):
    """A lamp on a post: its body and its lens looking along `face` ((x, z) unit: ahead, behind, out)."""
    fx, fz = face
    if fx == 0:
        s = 1 if fz > 0 else -1
        d.box('black_metal', (x - r, y - r, z - s * depth / 2 - depth / 2), (x + r, y + r, z - s * depth / 2 + depth / 2))
        z1 = z + (G if s > 0 else -G)
        d.box('lamp_lens', (x - r + 0.01, y - r + 0.01, min(z1, z1 + s * 0.01)), (x + r - 0.01, y + r - 0.01, max(z1, z1 + s * 0.01)))
    else:
        s = 1 if fx > 0 else -1
        d.box('black_metal', (x - s * depth / 2 - depth / 2, y - r, z - r), (x - s * depth / 2 + depth / 2, y + r, z + r))
        x1 = x + (G if s > 0 else -G)
        d.box('lamp_lens', (min(x1, x1 + s * 0.01), y - r + 0.01, z - r + 0.01), (max(x1, x1 + s * 0.01), y + r - 0.01, z + r - 0.01))
    return d.at(x + fx * 0.012, y, z + fz * 0.012)


def spotlight_ring(m, u, p):
    """A tube ring round her cab roof's rim on four short posts, a lamp at the middle of each side looking
    out (ahead, behind, left and right), on her work lamps switch: the whole ground round her lit."""
    d = _At(u)
    W, _, L = p['size']
    h, l = W / 2 - 0.06, L / 2 - 0.05
    y = 0.0   # (the ring's middle: its lane is the slab at the top of her roof's box)
    base = -_off(u)[1]   # (her roof's top)
    d.box('paint', (-h, y - 0.004, l - 0.03), (h, y + 0.004, l))
    d.box('paint', (-h, y - 0.0045, -l), (h, y + 0.0045, -l + 0.03))
    d.box('paint', (h - 0.03, y - 0.005, -l + 0.032), (h, y + 0.005, l - 0.032))
    d.box('paint', (-h, y - 0.0055, -l + 0.032), (-h + 0.03, y + 0.0055, l - 0.032))
    for sx in (-1, 1):
        for sz in (-1, 1):
            x, z = sx * (h - 0.015), sz * (l - 0.015)
            d.box('black_metal', (x - 0.012, base + G, z - 0.012), (x + 0.012, y - 0.006, z + 0.012))
            d.box('black_metal', (x - 0.04, base + G - 0.006, z - 0.04), (x + 0.04, base + G - 0.001, z + 0.04))
            d.bolt(x, base, z)
    ly = y + 0.085
    beams = [_round_lamp(d, 0, ly, l - 0.015 + 0.05, (0, 1)),
             _round_lamp(d, 0, ly, -l + 0.015 - 0.05, (0, -1)),
             _round_lamp(d, h - 0.015 + 0.05, ly, 0, (1, 0)),
             _round_lamp(d, -h + 0.015 - 0.05, ly, 0, (-1, 0))]
    for (x, z) in ((0, l - 0.015), (0, -l + 0.015), (h - 0.015, 0), (-h + 0.015, 0)):
        d.box('black_metal', (x - 0.01, y + 0.008, z - 0.01), (x + 0.01, ly - 0.07, z + 0.01))
    return {'model': d.md, 'bolts': d.bolts, 'on': [], 'beams': beams}


def _turned(md, tmp):
    """tmp's pieces turned a quarter about x into md: its up (y) becomes ahead (z)."""
    for pn, (sf, tris) in enumerate(tmp.pieces):
        if pn in tmp.normals:
            md.normals[len(md.pieces)] = [tuple((x, -z, y) for (x, y, z) in n) for n in tmp.normals[pn]]
        md.pieces.append((sf, [tuple((x, -z, y) for (x, y, z) in t) for t in tris]))


def _round_z(md, surface, cx, cy, z0, z1, r_out, r_in=0.0, n=32):
    """A round piece lying along z (ahead) about (cx, cy), from z0 to z1 (Model.tube, turned)."""
    t = Model()
    t.tube(surface, (cx, -cy), z0, z1, r_out, r_in, n)
    _turned(md, t)


_HER = {}


def _her_tris(m):
    """Her own drawn triangles (vehicle.json's frame), once per kind."""
    if m['kind'] not in _HER:
        import cab_models
        _HER[m['kind']] = cab_models.her_triangles(m, m['kind'], os.path.join(ROOT, 'Data', 'Vehicles'))
    return _HER[m['kind']]


def top_under(m, pts, y_lo, y_hi):
    """The highest of her surfaces straight under any of pts ((x, z), vehicle.json's frame) between y_lo
    and y_hi, or None: what a roof kit's foot stands on (her roof's skin, not its box)."""
    T = _her_tris(m)
    if not len(T):
        return None
    best = None
    for x, z in pts:
        a, b, c = T[:, 0], T[:, 1], T[:, 2]
        d = (b[:, 2] - c[:, 2]) * (a[:, 0] - c[:, 0]) + (c[:, 0] - b[:, 0]) * (a[:, 2] - c[:, 2])
        ok = np.abs(d) > 1e-12
        d = np.where(ok, d, 1.0)
        l1 = ((b[:, 2] - c[:, 2]) * (x - c[:, 0]) + (c[:, 0] - b[:, 0]) * (z - c[:, 2])) / d
        l2 = ((c[:, 2] - a[:, 2]) * (x - c[:, 0]) + (a[:, 0] - c[:, 0]) * (z - c[:, 2])) / d
        l3 = 1 - l1 - l2
        hit = ok & (l1 >= -1e-9) & (l2 >= -1e-9) & (l3 >= -1e-9)
        y = l1 * a[:, 1] + l2 * b[:, 1] + l3 * c[:, 1]
        y = y[hit & (y >= y_lo) & (y <= y_hi)]
        if len(y):
            best = float(y.max()) if best is None else max(best, float(y.max()))
    return best


def _foot(m, p, d, xz, r):
    """Where a roof kit's foot at (x, z) in its place stands (its frame's y): on her roof's skin under the
    foot's round (r) where there is one within 25 cm of the point's top, else on the point's top."""
    o = d.o
    cx, cz = p['at'][0] + o[0] + xz[0], p['at'][2] + o[2] + xz[1]
    # (Over its whole round: its middle, rings at a third, two thirds and all of r, and a little past its rim.)
    ring = [(cx, cz)] + [(cx + rr * math.cos(k * math.pi / 8), cz + rr * math.sin(k * math.pi / 8))
                         for rr in (r / 3, 2 * r / 3, r, r + 0.01) for k in range(16)]
    y = top_under(m, ring, p['at'][1] - 0.25, p['at'][1] + 0.25)
    # (And over any corner of hers standing inside its round: a rib or lip the straight-down looks pass between.)
    V = _her_tris(m).reshape(-1, 3)
    if len(V):
        V = V[(np.hypot(V[:, 0] - cx, V[:, 2] - cz) < r + 0.01) & (np.abs(V[:, 1] - p['at'][1]) < 0.25)]
        if len(V):
            y = max(float(V[:, 1].max()), y if y is not None else -1e9)
    return (y if y is not None else p['at'][1]) - p['at'][1] - o[1]


def searchlight(m, u, p):
    """A big round lamp on a yoke on a turntable on its roof: a narrow beam that reaches far, on its own
    switch, turned to wherever its driver looks (Vehicle/DITruckLamps). Three pieces: the turntable's
    foot, bolted down (the place); the yoke, turning about the upright (moving "yoke"); the lamp, turning
    with the yoke and tipping about its trunnions (moving "head"). The yoke's arms stand clear of the lamp
    at every tip from 20 degrees down to 15 up."""
    d = _At(u)
    o = d.o
    base = _foot(m, p, d, (0.0, 0.0), 0.1)
    d.tube('black_metal', (0.0, 0.0), base + G, base + 0.02, 0.1, 0.0)
    # (Its post holds the lamp clear over a roof lamp bar ahead of it, 28 cm tall, so the bar never shades its beam.)
    d.tube('raw_steel', (0.0, 0.0), base + 0.022, base + 0.2, 0.03, 0.0)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        d.bolt(0.07 * math.cos(a), base + 0.02, 0.07 * math.sin(a))
    piv = base + 0.202                       # (the yoke's turntable, on the post's top)
    yoke = Model()
    yoke.tube('black_metal', (0.0, 0.0), 0.0, 0.016, 0.06, 0.0)
    yoke.box('black_metal', (-0.096, 0.018, -0.028), (0.096, 0.03, 0.028))
    for s in (-1, 1):
        yoke.box('black_metal', (min(s * 0.078, s * 0.094), 0.032, -0.024), (max(s * 0.078, s * 0.094), 0.17, 0.024))
        yoke.box('raw_steel', (min(s * 0.096, s * 0.108), 0.145, -0.012), (max(s * 0.096, s * 0.108), 0.165, 0.012))
    trun = 0.155                              # (the trunnions over the turntable)
    head = Model()
    _round_z(head, 'paint', 0.0, 0.0, -0.1, 0.075, 0.07)
    _round_z(head, 'black_metal', 0.0, 0.0, -0.112, -0.102, 0.062)
    _round_z(head, 'black_metal', 0.0, 0.0, 0.077, 0.09, 0.074, 0.06)
    _round_z(head, 'lamp_lens', 0.0, 0.0, 0.073, 0.084, 0.0595)
    head.box('raw_steel', (-0.058, 0.072, 0.0), (0.058, 0.08, 0.1))
    for s in (-1, 1):
        head.box('raw_steel', (min(s * 0.066, s * 0.0765), -0.008, -0.008), (max(s * 0.066, s * 0.0765), 0.008, 0.008))
    at = p['at']
    yoke_at = [round(at[i] + o[i] + (piv if i == 1 else 0.0), 4) for i in range(3)]
    head_at = [round(yoke_at[i] + (trun if i == 1 else 0.0), 4) for i in range(3)]
    beam = (o[0], o[1] + piv + trun, o[2] + 0.086)
    return {'model': d.md, 'bolts': d.bolts, 'on': [], 'beams': [beam],
            'moving': [('yoke', yoke, yoke_at), ('head', head, head_at)],
            'controls': [c for c in [switch_at(m, 2)] if c],
            'search': {'yoke': 'yoke', 'head': 'head', 'tilt': [-20, 15]}}


# ---- amber beacons -----------------------------------------------------------------------------

def amber_beacons(m, u, p):
    """Two rotating amber beacons, one on each of its roof's back corners (the row's `boxes`), each a
    round foot bolted down, a motor drum and an amber dome; on their own switch. Inside each dome a lamp
    and mirror go round (the game turns the beam: Vehicle/DITruckLamps)."""
    d = _At(u)
    beams = []
    for b in u['boxes']:
        bx, bz = b['offset'][0] - d.o[0], b['offset'][2] - d.o[2]
        base = _foot(m, p, d, (bx, bz), 0.07)
        d.tube('black_metal', (bx, bz), base + G, base + 0.012, 0.07, 0.0)
        d.tube('black_metal', (bx, bz), base + 0.014, base + 0.05, 0.058, 0.0)
        d.tube('lamp_amber', (bx, bz), base + 0.052, base + 0.142, 0.055, 0.0)
        d.tube('lamp_amber', (bx, bz), base + 0.144, base + 0.156, 0.04, 0.0)
        for k in range(3):
            a = math.pi / 6 + k * 2 * math.pi / 3
            d.bolt(bx + 0.064 * math.cos(a), base + 0.012, bz + 0.064 * math.sin(a))
        beams.append(d.at(bx, base + 0.097, bz))
    return {'model': d.md, 'bolts': d.bolts, 'on': [], 'beams': beams, 'controls': [c for c in [switch_at(m, 3)] if c]}


# ---- the Scout's roll cage ------------------------------------------------------------------------

def roll_cage(m, u, p):
    """A bolted-in steel cage hugging her cab's inside: two hoops (behind the seats and at the screen), rails
    along the roof line joining them, diagonals. It takes a knock on her roof (Sim/VehicleUpgrades
    RecoveryGear, the zone "roof") instead of her roof panels, and is bent by it."""
    d = _At(u)
    W, H, L = p['size']
    h, top, base = W / 2 - 0.04, H / 2 - 0.04, -H / 2 + 0.02
    t = 0.022
    for z in (-L / 2 + 0.05, L / 2 - 0.05):
        for s in (-1, 1):
            x = s * (h - t)
            d.box('paint', (x - t, base, z - t), (x + t, top - 0.05, z + t))
            d.box('black_metal', (x - 0.05, base - 0.008, z - 0.05), (x + 0.05, base - 0.002, z + 0.05))
            d.bolt(x, base - 0.01, z)
        d.box('paint', (-h, top - 0.048, z - t), (h, top, z + t))
    for s in (-1, 1):
        x = s * (h - t)
        d.box('paint', (x - t + 0.002, top - 0.044, -L / 2 + 0.074), (x + t - 0.002, top - 0.004, L / 2 - 0.074))
    # A diagonal down the back hoop, in short steps.
    z = -L / 2 + 0.05
    n = 6
    for i in range(n):
        a, b = i / n, (i + 1) / n
        x0, x1 = -h + 0.05 + a * (2 * h - 0.1), -h + 0.05 + b * (2 * h - 0.1)
        y0, y1 = base + 0.05 + (1 - b) * (top - base - 0.15), base + 0.05 + (1 - a) * (top - base - 0.15)
        d.box('black_metal', (x0, y0, z + t + G), (x1, y1 if i else y1, z + t + 0.03))
    return {'model': d.md, 'bolts': d.bolts, 'on': []}


# ---- the Wayfarer's parts store --------------------------------------------------------------------

def parts_store(m, u, p):
    """Racking along both sides of her load space, three shelves high with lips, and a drawer unit across
    her front: parts and kit stack up to its top shelf instead of loose on her floor."""
    d = _At(u)
    W, H, L = u['size']
    h, base = W / 2, -H / 2 + 0.01
    for s in (-1, 1):
        x0, x1 = (h - 0.32, h) if s > 0 else (-h, -h + 0.32)
        for z in (-L / 2, L / 2 - 0.03):
            for xx in ((x0, x0 + 0.03), (x1 - 0.03, x1)):
                d.box('paint_frame', (xx[0], base, z), (xx[1], H / 2 - 0.01, z + 0.03))
        for k, y in enumerate(np.linspace(base + 0.2, H / 2 - 0.08, 3)):
            d.box('raw_steel', (x0 + 0.032, y, -L / 2 + 0.032), (x1 - 0.032, y + 0.02, L / 2 - 0.032))
            lip = (x0 + 0.032, x0 + 0.042) if s > 0 else (x1 - 0.042, x1 - 0.032)
            d.box('raw_steel', (lip[0], y + 0.022, -L / 2 + 0.034), (lip[1], y + 0.07, L / 2 - 0.034))
        for z in (-L / 2 + 0.015, L / 2 - 0.015):
            d.bolt((x0 + x1) / 2, base, z)
    d.box('paint', (-h + 0.33, base, L / 2 - 0.4), (h - 0.33, base + 0.5, L / 2 - 0.05))
    for i, y in enumerate(np.linspace(base + 0.05, base + 0.4, 4)):
        d.box('raw_steel', (-0.08, y + 0.03, L / 2 - 0.052 - 0.012 - G), (0.08, y + 0.05, L / 2 - 0.052 + 0.0 - G))
    return {'model': d.md, 'bolts': d.bolts, 'on': []}


# ---- the box trailer's workshop fit-out --------------------------------------------------------------

def workshop_fit_out(m, u, p):
    """The box trailer as a mobile workshop: a bench across her front with a vice on it, shelving down one
    side, and a field press (a small frame press with a bottle jack) at her back on her other side, where
    a bent part is laid and pumped straight away from the shed (Repair: a press like the shed's)."""
    d = _At(u)
    W, H, L = u['size']
    h, base = W / 2, -H / 2 + 0.01
    # The bench across her front, its legs, the vice on its left.
    bz0, bz1 = L / 2 - 0.55, L / 2 - 0.02
    d.box('paint', (-h + 0.02, base + 0.82, bz0), (h - 0.02, base + 0.86, bz1))
    for x in (-h + 0.05, h - 0.09):
        for z in (bz0 + 0.03, bz1 - 0.07):
            d.box('paint_frame', (x, base, z), (x + 0.04, base + 0.818, z + 0.04))
    d.box('paint_frame', (-h + 0.092, base + 0.25, bz0 + 0.035), (h - 0.092, base + 0.28, bz0 + 0.065))
    vx = -h + 0.25
    d.box('paint_engine', (vx - 0.09, base + 0.862, bz0 + 0.02), (vx + 0.09, base + 0.96, bz0 + 0.24))
    d.box('raw_steel', (vx - 0.1, base + 0.9, bz0 - 0.02), (vx + 0.1, base + 1.0, bz0 + 0.018))
    d.box('raw_steel', (vx - 0.012, base + 0.93, bz0 - 0.2), (vx + 0.012, base + 0.954, bz0 - 0.022))
    for x, z in ((vx - 0.07, bz0 + 0.05), (vx + 0.07, bz0 + 0.05), (vx - 0.07, bz0 + 0.2), (vx + 0.07, bz0 + 0.2)):
        d.bolt(x, base + 0.862, z)
    # Shelving down her right side, behind the bench.
    sx0, sx1 = -h, -h + 0.3
    sz0, sz1 = -L / 2 + 0.95, bz0 - 0.05
    for z in (sz0, sz1 - 0.03):
        for xx in ((sx0, sx0 + 0.03), (sx1 - 0.03, sx1)):
            d.box('paint_frame', (xx[0], base, z), (xx[1], base + 0.98, z + 0.03))
    for y in (base + 0.3, base + 0.6, base + 0.9):
        d.box('raw_steel', (sx0 + 0.032, y, sz0 + 0.032), (sx1 - 0.032, y + 0.02, sz1 - 0.032))
    for z in (sz0 + 0.015, sz1 - 0.015):
        d.bolt(sx0 + 0.015, base, z)
    # The field press at her back on her left: two uprights, a cross head, the bed, the bottle jack.
    px0, px1 = h - 0.75, h - 0.03
    pz0, pz1 = -L / 2 + 0.05, -L / 2 + 0.45
    for x in (px0, px1 - 0.06):
        d.box('paint_engine', (x, base, pz0), (x + 0.06, base + 0.98, pz0 + 0.06))
        d.box('paint_engine', (x - 0.03, base, pz0 - 0.002 + 0.064), (x + 0.09, base + 0.04, pz1))
        d.bolt(x + 0.03, base + 0.04, pz1 - 0.05)
    d.box('paint_engine', (px0 + 0.062, base + 0.86, pz0 + 0.002), (px1 - 0.062, base + 0.95, pz0 + 0.058))
    d.box('raw_steel', (px0 + 0.062, base + 0.36, pz0 - 0.04), (px1 - 0.062, base + 0.42, pz0 + 0.1))
    d.box('paint_trim', ((px0 + px1) / 2 - 0.06, base + 0.66, pz0 + 0.004), ((px0 + px1) / 2 + 0.06, base + 0.858, pz0 + 0.056))
    d.box('raw_steel', ((px0 + px1) / 2 - 0.02, base + 0.5, pz0 + 0.01), ((px0 + px1) / 2 + 0.02, base + 0.658, pz0 + 0.05))
    d.box('raw_steel', ((px0 + px1) / 2 + 0.062, base + 0.72, pz0 + 0.02), ((px0 + px1) / 2 + 0.3, base + 0.74, pz0 + 0.04))
    # The generator, strapped down on her left between the press and the bench: a frame of tube round a
    # box engine and tank (the game's generator stands there: DIVehicleUpgradeSubsystem, Lights' power).
    gx0, gx1 = h - 0.52, h - 0.05
    gz0, gz1 = 0.3, 0.7
    gy = base + 0.45
    for x in (gx0, gx1 - 0.03):
        for z in (gz0, gz1 - 0.03):
            d.box('paint_frame', (x, base, z), (x + 0.03, gy, z + 0.03))
    for z in (gz0, gz1 - 0.03):
        d.box('paint_frame', (gx0 + 0.032, gy - 0.03, z + 0.002), (gx1 - 0.032, gy, z + 0.028))
    d.box('paint_engine', (gx0 + 0.04, base + 0.04, gz0 + 0.04), (gx1 - 0.04, base + 0.3, gz1 - 0.04))
    d.box('paint', (gx0 + 0.06, base + 0.302, gz0 + 0.06), (gx1 - 0.06, base + 0.4, gz1 - 0.2))
    d.box('raw_steel', (gx0 + 0.1, base + 0.402, gz0 + 0.1), (gx0 + 0.16, base + 0.43, gz0 + 0.16))
    for x, z in ((gx0 + 0.015, gz0 + 0.015), (gx1 - 0.015, gz1 - 0.015)):
        d.bolt(x, base, z)
    return {'model': d.md, 'bolts': d.bolts, 'on': [],
            # Where the press's bed is (the game's field press stands there: DIVehicleUpgradeSubsystem).
            'press': d.at((px0 + px1) / 2, base + 0.42, pz0 + 0.03),
            # Where the generator stands (its foot's middle).
            'generator': d.at((gx0 + gx1) / 2, base, (gz0 + gz1) / 2)}


# ---- the Wayfarer's tea stove ------------------------------------------------------------------------

def tea_stove(m, u, p):
    """A paraffin stove in a steel box bolted to her floor, a kettle on it: sit by it and wait out the night
    anywhere (as the shed's stove)."""
    d = _At(u)
    W, H, L = u['size']
    w, l, base = W / 2, L / 2, -H / 2 + 0.002
    d.box('paint', (-w, base, -l), (w, base + 0.22, l))
    d.box('raw_steel', (-w + 0.02, base + 0.222, -l + 0.02), (w - 0.02, base + 0.232, l - 0.02))
    d.box('black_metal', (-0.05, base + 0.234, -0.05), (0.05, base + 0.3, 0.05))
    d.box('raw_steel', (-0.06, base + 0.302, -0.06), (0.06, base + 0.31, 0.06))
    d.box('black_metal', (0.06 + G, base + 0.27, -0.008), (0.12, base + 0.282, 0.008))
    for x, z in ((-w + 0.03, -l + 0.03), (w - 0.03, l - 0.03)):
        d.bolt(x, base, z)
    return {'model': d.md, 'bolts': d.bolts, 'on': []}


# ---- the Scout's long-range wireless -----------------------------------------------------------------

def long_range_wireless(m, u, p):
    """A tall whip aerial on a sprung base at her roof's back corner, its lead into her wireless set: the
    strength of a caller's signal says roughly how far off they are, as well as which way."""
    d = _At(u)
    W, H, L = u['size']
    w, base = W / 2, -H / 2 + 0.002
    d.box('paint', (-w, base, -w), (w, base + 0.04, w))
    d.box('black_metal', (-0.025, base + 0.042, -0.025), (0.025, base + 0.14, 0.025))
    d.box('raw_steel', (-0.006, base + 0.142, -0.006), (0.006, base + 1.4, 0.006))
    for x, z in ((-w + 0.015, -w + 0.015), (w - 0.015, w - 0.015)):
        d.bolt(x, base, z)
    return {'model': d.md, 'bolts': d.bolts, 'on': []}


MODELS = {'dozerBlade': dozer_blade, 'recoverySpade': recovery_spade, 'canvasTilt': canvas_tilt, 'hardBody': hard_body,
          'spotlightRing': spotlight_ring, 'searchlight': searchlight, 'amberBeacons': amber_beacons, 'rollCage': roll_cage, 'partsStore': parts_store,
          'workshopFitOut': workshop_fit_out, 'teaStove': tea_stove, 'longRangeWireless': long_range_wireless}

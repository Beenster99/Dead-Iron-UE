"""
Vehicle upgrades, stage V4 (cab, lights and air): the models of the lamp sets, the air horns, the
onboard compressor and the tyre pressure kit, and where her cab's console is (the "cab" fitting point).
Used by Tools/vehicle_upgrades/upgrades.py (Docs/VehicleUpgrades.md).

Every model is made in the upgrade part's own frame (vehicle.json's: metres, y up, x her left, z forward;
its pivot at the point plus the upgrade's offset), from her own parts' bounds, as round and square
pieces in the trucks' style. Pieces that sit on something stand 2 mm clear of it and no two faces share
a plane (no z-fighting); Tools/vehicle_upgrades/clearance.py checks nothing cuts into her.
"""
import json
import math
import os

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
GAP = 0.002   # what a piece stands clear of what it sits on

# The variant being tried (upgrades.py tries each of variants(id) until one cuts into nothing of her):
# spread moves a pair of lamps in (-) or out (+) from her middle; the tool moves the whole by move.
VARIANT = {}


def variants(uid):
    """The ways an upgrade may sit on its point, the plainest first: {'spread': m, 'move': (x, y, z)}."""
    def grid(spreads, xs, ys, zs):
        out = [{'spread': sp, 'move': (x, y, z)} for sp in spreads for x in xs for y in ys for z in zs]
        return sorted(out, key=lambda v: abs(v['spread']) + sum(abs(c) for c in v['move']))
    if uid in ('spotLamps', 'floodLamps'):
        return grid([0, -0.04, -0.08, -0.12, 0.04, -0.16, -0.2, 0.08, 0.12], [0], [0, 0.03, 0.06, 0.1], [0, -0.03, 0.03, -0.06, 0.06])
    if uid == 'roofLampBar':
        return grid([0, -0.1, -0.2], [0], [0, 0.02, 0.05], [0, -0.05, -0.1, 0.05, -0.2, -0.3])
    if uid == 'workLamps':
        return grid([0, -0.1, -0.2, -0.3], [0], [0, -0.1, 0.1, 0.2, -0.2, 0.3, -0.3, -0.4], [0, -0.05, -0.1, -0.15, -0.2, -0.3, -0.4])
    if uid == 'compressor':
        # (Along her bed's floor towards her middle and her tail; upgrades.py stands it on her floor there.)
        return grid([0], [round(x, 2) for x in np.arange(0, 0.71, 0.05)], [0], [round(-z, 2) for z in np.arange(0, 1.01, 0.05)])
    if uid == 'airHorns':
        return grid([0], [0, 0.1, 0.2, 0.3, 0.45], [0, 0.03, 0.08], [0, -0.2, -0.4, 0.2, -0.6])
    if uid == 'tyrePressureKit' or uid in GAUGES or uid == 'heaterDemister':
        # (On her console each keeps across to its own lane: it moves only up, down, forward and back.)
        return grid([0], [0], [0, 0.02, -0.02, 0.04, -0.04], [0, -0.02, 0.02, -0.04, 0.04])
    if uid == 'wirelessSet':
        return grid([0], [0, -0.05, -0.1, -0.15, -0.2], [0, 0.02, 0.05], [0, -0.1, 0.1, -0.2, 0.2, -0.3])
    if uid == 'lockers':
        return grid([0], [round(-x, 2) for x in np.arange(0, 0.71, 0.05)], [0], [round(-z, 2) for z in np.arange(0, 1.01, 0.05)])
    if uid == 'roofRack':
        return grid([0], [0], [0, 0.02, 0.04, 0.07, 0.1], [0, -0.1, 0.1, -0.2])
    return [{'spread': 0, 'move': (0, 0, 0)}]


def _spread():
    return VARIANT.get('spread', 0.0)


# ---- pieces ------------------------------------------------------------------------------------------

def rot(yaw=0.0, pitch=0.0):
    """Turned Yaw degrees about y (from +z, her forward, towards +x, her left), then tipped Pitch
    degrees about x (positive: the front goes down)."""
    a, b = math.radians(yaw), math.radians(pitch)
    Ry = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
    Rx = np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]])
    return Ry @ Rx


def _orient(tri, out):
    a, b, c = (np.array(v, float) for v in tri)
    n = np.cross(b - a, c - a)
    return tri if np.dot(n, out) >= 0 else (tri[0], tri[2], tri[1])


def _put(md, surface, tris, R, o):
    R = np.eye(3) if R is None else R
    o = np.array(o, float)
    md.pieces.append((surface, [tuple(tuple(R @ np.array(v, float) + o) for v in t) for t in tris]))


def ring_pts(r, z, n, phase=0.0):
    return [(r * math.cos(phase + 2 * math.pi * i / n), r * math.sin(phase + 2 * math.pi * i / n), z) for i in range(n)]


def cyl(md, surface, r, z0, z1, n=16, R=None, o=(0, 0, 0), r1=None):
    """A closed round piece along its own z from z0 to z1 (r at z0, r1 at z1: a cone if they differ)."""
    r1 = r if r1 is None else r1
    a, b = ring_pts(r, z0, n), ring_pts(r1, z1, n)
    tris = []
    for i in range(n):
        j = (i + 1) % n
        mid = np.array([(a[i][0] + a[j][0]) / 2, (a[i][1] + a[j][1]) / 2, 0])
        tris += [_orient((a[i], a[j], b[j]), mid), _orient((a[i], b[j], b[i]), mid)]
        tris += [_orient(((0, 0, z0), a[j], a[i]), (0, 0, -1)), _orient(((0, 0, z1), b[i], b[j]), (0, 0, 1))]
    _put(md, surface, tris, R, o)


def tube(md, surface, r_in, r_out, z0, z1, n=16, R=None, o=(0, 0, 0)):
    """A ring (a lamp's bezel): round outside and in, open through, along its own z."""
    oa, ob = ring_pts(r_out, z0, n), ring_pts(r_out, z1, n)
    ia, ib = ring_pts(r_in, z0, n), ring_pts(r_in, z1, n)
    tris = []
    for i in range(n):
        j = (i + 1) % n
        rad = np.array([(oa[i][0] + oa[j][0]) / 2, (oa[i][1] + oa[j][1]) / 2, 0])
        tris += [_orient((oa[i], oa[j], ob[j]), rad), _orient((oa[i], ob[j], ob[i]), rad)]
        tris += [_orient((ia[i], ia[j], ib[j]), -rad), _orient((ia[i], ib[j], ib[i]), -rad)]
        tris += [_orient((oa[i], ia[i], ia[j]), (0, 0, -1)), _orient((oa[i], ia[j], oa[j]), (0, 0, -1))]
        tris += [_orient((ob[i], ib[i], ib[j]), (0, 0, 1)), _orient((ob[i], ib[j], ob[j]), (0, 0, 1))]
    _put(md, surface, tris, R, o)


def block(md, surface, lo, hi, R=None, o=(0, 0, 0)):
    """A box (its own frame), turned by R and moved to o."""
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    c = np.array([(x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2])
    q = [((x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)),
         ((x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)),
         ((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)),
         ((x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)),
         ((x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)),
         ((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1))]
    tris = []
    for a, b, cc, d in q:
        f = (np.array(a) + np.array(b) + np.array(cc) + np.array(d)) / 4 - c
        tris += [_orient((a, b, cc), f), _orient((a, cc, d), f)]
    _put(md, surface, tris, R, o)


def round_lamp(md, r, depth, R, o, lens='lamp_lens'):
    """A round lamp shining along its own +z from o: a black pot, a bright bezel round its front and the
    glass sunk 4 mm inside the bezel; its lugs either side."""
    cyl(md, 'black_metal', r, -depth, 0, 20, R, o)
    tube(md, 'raw_steel', r - 0.012, r + 0.005, -0.006, 0.014, 20, R, o)
    cyl(md, lens, r - 0.009, 0.004, 0.010, 20, R, o)
    # (Lugs on the pot's sides, for its stirrup.)
    for s in (-1, 1):
        block(md, 'black_metal', (s * r - 0.012 if s > 0 else -r - 0.014, -0.014, -depth * 0.7), (r + 0.014 if s > 0 else -r + 0.012, 0.014, -depth * 0.3), R, o)


def square_lamp(md, w, h, depth, R, o, lens='lamp_lens'):
    """A square lamp (a flood or work lamp) shining along its own +z: a black box, a bright frame round
    its front and the glass sunk 4 mm inside it."""
    block(md, 'black_metal', (-w / 2, -h / 2, -depth), (w / 2, h / 2, 0), R, o)
    t = 0.014
    for lo, hi in (((-w / 2 - 0.004, h / 2 - t, -0.006), (w / 2 + 0.004, h / 2 + 0.004, 0.014)),
                   ((-w / 2 - 0.004, -h / 2 - 0.004, -0.006), (w / 2 + 0.004, -h / 2 + t, 0.014)),
                   ((-w / 2 - 0.004, -h / 2 + t + GAP, -0.006), (-w / 2 + t, h / 2 - t - GAP, 0.014)),
                   ((w / 2 - t, -h / 2 + t + GAP, -0.006), (w / 2 + 0.004, h / 2 - t - GAP, 0.014))):
        block(md, 'raw_steel', lo, hi, R, o)
    block(md, lens, (-w / 2 + t + GAP + 0.001, -h / 2 + t + GAP + 0.001, 0.004), (w / 2 - t - GAP - 0.001, h / 2 - t - GAP - 0.001, 0.010), R, o)


# ---- where things are on her --------------------------------------------------------------------------

def _part(m, pid):
    for p in m['parts']:
        if p['id'] == pid:
            return p
    return None


def _bounds(p):
    return np.array(p['bounds']['min'], float), np.array(p['bounds']['max'], float)


def _front_part(m):
    return _part(m, 'bumper') or _part(m, 'drawbar')


def _bumper_top(m, at):
    """Her bumper's top and its front-to-back middle, in the part's frame (at: its pivot)."""
    lo, hi = _bounds(_front_part(m))
    return hi[1] - at[1], (lo[2] + hi[2]) / 2 - at[2], hi[0] - lo[0], hi[2] - lo[2]


def _stirrup(md, x, base_y, top_y, z, w=0.05):
    """A painted stirrup from the bumper's top (2 mm clear) up to a lamp's lugs, and its two bolts."""
    block(md, 'paint_frame', (x - w / 2, base_y + GAP, z - 0.05), (x + w / 2, base_y + GAP + 0.008, z + 0.05))
    block(md, 'paint_frame', (x - 0.009, base_y + GAP + 0.008 + GAP, z - 0.012), (x + 0.009, top_y, z + 0.012))
    return [(x - w / 2 + 0.01, base_y + GAP + 0.012, z - 0.035), (x + w / 2 - 0.01, base_y + GAP + 0.012, z + 0.035)]


def spot_lamps(m, u, p, at):
    """Two round long-range lamps on stirrups on her bumper's top, outboard of her winch's fairlead."""
    md = _new()
    top, zc, w, depth = _bumper_top(m, at)
    r, d = 0.085, 0.11
    xs = _lamp_xs(m, w, outer=True)
    bolts = []
    cy = top + GAP + 0.008 + GAP + 0.06 + r
    for x in xs:
        bolts += _stirrup(md, x, top, cy - 0.014, zc)
        round_lamp(md, r, d, None, (x, cy, zc + d / 2))
    return md, bolts, [_front_part(m)['id']]


def flood_lamps(m, u, p, at):
    """Two square wide-angle lamps on stirrups on her bumper's top, inboard of the spot lamps' places."""
    md = _new()
    top, zc, w, depth = _bumper_top(m, at)
    lw, lh, d = 0.17, 0.12, 0.09
    xs = _lamp_xs(m, w, outer=False)
    bolts = []
    cy = top + GAP + 0.008 + GAP + 0.05 + lh / 2
    for x in xs:
        bolts += _stirrup(md, x, top, cy - lh / 2 - GAP, zc)
        square_lamp(md, lw, lh, d, None, (x, cy, zc + d / 2))
    return md, bolts, [_front_part(m)['id']]


def _lamp_xs(m, w, outer):
    """Where her bumper's two pairs of lamps stand across her (x, her left +): the spot lamps outboard,
    the floods inboard, both clear of her middle (the winch's fairlead and a bullbar's centre)."""
    half = w / 2
    x = half - 0.19 if outer else half - 0.47
    x = max(x, 0.32 if outer else 0.2)
    if not outer:
        x = min(x, half - 0.47)
    x = max(0.12, x + _spread())
    return (x, -x)


def roof_bar(m, u, p, at):
    """A lamp bar across her roof's front edge on two feet: two long-range lamps in the middle and a
    wide-angle lamp either end, turned out."""
    md = _new()
    roof = _part(m, 'roof')
    if roof:
        lo, hi = _bounds(roof)
        z = hi[2] - at[2] - 0.16
        y0 = hi[1] - at[1]
        w = hi[0] - lo[0]
    else:   # (a kind with no roof part: across her top)
        z, y0, w = 0.6, 0.0, 1.6
    half = min(0.62, w / 2 - 0.12) + _spread()
    bolts = []
    for s in (-1, 1):
        x = s * (half - 0.14)
        block(md, 'paint_frame', (x - 0.04, y0 + GAP, z - 0.06), (x + 0.04, y0 + GAP + 0.008, z + 0.06))
        block(md, 'paint_frame', (x - 0.012, y0 + GAP + 0.008 + GAP, z - 0.012), (x + 0.012, y0 + 0.09, z + 0.012))
        bolts += [(x - 0.028, y0 + GAP + 0.012, z - 0.045), (x + 0.028, y0 + GAP + 0.012, z + 0.045)]
    yb = y0 + 0.09 + GAP
    block(md, 'black_metal', (-half, yb, z - 0.05), (half, yb + 0.03, z + 0.03))
    r, d = 0.07, 0.09
    cy = yb + 0.03 + GAP + r
    for x in (-0.17, 0.17):
        round_lamp(md, r, d, None, (x, cy, z + 0.01))
        block(md, 'black_metal', (x - 0.03, yb + 0.03 + GAP, z - 0.04), (x + 0.03, cy - r + 0.004, z - 0.01))
    for s in (-1, 1):
        x = s * (half - 0.08)
        square_lamp(md, 0.12, 0.1, 0.08, rot(yaw=s * 30), (x, cy - 0.01, z - 0.005))
        block(md, 'black_metal', (x - 0.025, yb + 0.03 + GAP, z - 0.045), (x + 0.025, cy - 0.06 - 0.008, z - 0.005))
    return md, bolts, [roof['id']] if roof else []


def roof_beams(m, u, p, at):
    roof = _part(m, 'roof')
    if roof:
        lo, hi = _bounds(roof)
        z, y0, w = hi[2] - at[2] - 0.16, hi[1] - at[1], hi[0] - lo[0]
    else:
        z, y0, w = 0.6, 0.0, 1.6
    half = min(0.62, w / 2 - 0.12) + _spread()
    cy = y0 + 0.09 + GAP + 0.03 + GAP + 0.07
    return {'centre': [(x, cy, z + 0.03) for x in (-0.17, 0.17)], 'ends': [(s * (half - 0.08), cy - 0.01, z + 0.02) for s in (-1, 1)]}


def work_lamps(m, u, p, at):
    """Two square work lamps on a painted bar across her chassis rear, facing back and tipped down to
    light the ground behind her."""
    md = _new()
    half = min(0.55, p['size'][0] / 2 - 0.12) + _spread()
    lo_z = -0.004
    # (The bar stands 2 mm behind her chassis' end, on two brackets.)
    block(md, 'paint_frame', (-half - 0.04, 0.10, lo_z - 0.05), (half + 0.04, 0.14, lo_z - GAP))
    bolts = [(s * half * 0.6, 0.12, lo_z - GAP - 0.004) for s in (-1, 1)]
    for s in (-1, 1):
        x = s * half
        block(md, 'paint_frame', (x - 0.012, 0.14 + GAP, lo_z - 0.04), (x + 0.012, 0.21, lo_z - 0.015))
        square_lamp(md, 0.15, 0.11, 0.08, rot(yaw=180, pitch=40), (x, 0.27, lo_z - 0.08))
    return md, bolts, []


def work_beams(m, u, p, at):
    half = min(0.55, p['size'][0] / 2 - 0.12) + _spread()
    return [(s * half, 0.27, -0.004 - 0.09) for s in (-1, 1)]


def air_horns(m, u, p, at):
    """Two bright trumpets on a painted base on her roof's right front, their bells forward, and the
    air valve between them."""
    md = _new()
    roof = _part(m, 'roof')
    if roof:
        lo, hi = _bounds(roof)
        y0 = hi[1] - at[1]
        x = lo[0] - at[0] + 0.24     # (her right: glTF -x)
        z = hi[2] - at[2] - 0.5
    else:
        y0, x, z = 0.0, -0.6, 0.0
    block(md, 'paint_frame', (x - 0.09, y0 + GAP, z - 0.2), (x + 0.09, y0 + GAP + 0.012, z + 0.2))
    bolts = [(x + sx * 0.06, y0 + GAP + 0.016, z + sz * 0.16) for sx in (-1, 1) for sz in (-1, 1)]
    for sx, ln in ((-1, 0.46), (1, 0.36)):
        xx = x + sx * 0.045
        y = y0 + GAP + 0.012 + GAP + 0.04
        block(md, 'black_metal', (xx - 0.012, y0 + GAP + 0.012 + GAP, z - 0.1), (xx + 0.012, y - 0.03, z - 0.07))
        cyl(md, 'raw_steel', 0.014, -0.17, ln - 0.25, 12, None, (xx, y, z), r1=0.03)
        cyl(md, 'raw_steel', 0.03, ln - 0.25 + 0.0005, ln - 0.18, 14, None, (xx, y, z), r1=0.055)
    block(md, 'black_metal', (x - 0.022, y0 + GAP + 0.012 + GAP, z - 0.2 + 0.01), (x + 0.022, y0 + 0.07, z - 0.13))
    return md, bolts, [roof['id']] if roof else []


def compressor(m, u, p, at):
    """A compressor and its air tank on a base plate at the front corner of her bed, on her right behind
    the cab: the tank along her on two saddles, the twin-cylinder pump and its motor on top."""
    md = _new()
    L, W = 0.5, 0.34
    block(md, 'paint_frame', (-W / 2, 0.002, -L / 2), (W / 2, 0.014, L / 2))
    bolts = [(sx * (W / 2 - 0.03), 0.016, sz * (L / 2 - 0.04)) for sx in (-1, 1) for sz in (-1, 1)]
    r, ty = 0.09, 0.014 + GAP + 0.03 + 0.09
    for z in (-0.15, 0.15):
        block(md, 'paint_frame', (-0.07, 0.014 + GAP, z - 0.02), (0.07, ty - r * 0.6, z + 0.02))
    cyl(md, 'paint_engine', r, -0.22, 0.22, 20, None, (0, ty, 0))
    top = ty + r + GAP
    block(md, 'paint_frame', (-0.08, top - 0.02, -0.17), (0.08, top, 0.05))
    block(md, 'paint_engine', (-0.06, top + GAP, -0.14), (0.06, top + 0.07, 0.0))
    for z in (-0.105, -0.035):
        cyl(md, 'paint_engine', 0.03, 0, 0.08, 14, rot(pitch=-90), (0, top + 0.07 + GAP, z))
        block(md, 'raw_steel', (-0.04, top + 0.15 + 2 * GAP, z - 0.035), (0.04, top + 0.17, z + 0.035))
    cyl(md, 'black_metal', 0.055, 0.0, 0.11, 18, None, (0, top + 0.06, 0.0 + GAP))
    cyl(md, 'raw_steel', 0.01, 0.0, 0.12, 10, rot(pitch=-90), (0.05, ty + r * 0.7, 0.12))
    return md, bolts, []


# ---- part 2: gauges, the heater and demister, the wireless set, lockers and the roof rack ----------------

GAUGES = {'tiltGauge': 'tilt', 'oilTempGauge': 'oilTemp', 'wadeGauge': 'wade'}
GAUGE_R = 0.021     # a gauge's face (m)
POD_R, POD_D = 0.026, 0.04


def gauge_pod(m, u, p, at):
    """A small round gauge in a painted pot on a bracket, its face to the driver (her back, -z): the face
    itself is drawn by the game (Sim/Dash), 2 mm proud of the pot's front; a bright bezel stands 8 mm
    proud of that front so the face and needle sit inside it."""
    md = _new()
    face_z = -POD_D / 2
    cyl(md, 'paint_trim', POD_R, face_z, POD_D / 2, 20)
    tube(md, 'raw_steel', GAUGE_R + 0.0008, POD_R + 0.002, face_z - 0.008, face_z - GAP, 20)
    # (A bracket behind it up to what it hangs from, and its bolts.)
    block(md, 'black_metal', (-0.012, -0.012, POD_D / 2 + GAP), (0.012, 0.012, POD_D / 2 + 0.006))
    bolts = [(0.0, 0.0, POD_D / 2 + 0.008)]
    hang_from(md, p, u, 2 * POD_R + 0.01, 2 * POD_R, POD_D)
    return md, bolts, []


def heater(m, u, p, at):
    """A heater and demister: a painted box with its fan's grille to the driver, a duct up off its top to
    her screen, and its switch on its face."""
    md = _new()
    w, h, d = 0.07, 0.1, 0.08
    block(md, 'paint_trim', (-w / 2, -h / 2, -d / 2), (w / 2, h / 2, d / 2))
    tube(md, 'raw_steel', 0.022, 0.028, -d / 2 - 0.006, -d / 2 - GAP, 16, None, (0, -0.01, 0))
    for i in range(3):
        block(md, 'raw_steel', (-0.021, -0.012 - 0.002 + (i - 1) * 0.01, -d / 2 - 0.004), (0.021, -0.012 + 0.002 + (i - 1) * 0.01, -d / 2 - GAP))
    # (The duct: a flat tube up off its top, forward to her screen.)
    block(md, 'rubber', (-0.025, h / 2 + GAP, -0.01), (0.025, h / 2 + 0.03, 0.03))
    # (Its switch: a toggle on a plate at the top of its face.)
    block(md, 'raw_steel', (-0.012, 0.028, -d / 2 - 0.004), (0.012, 0.044, -d / 2 - GAP))
    cyl(md, 'black_metal', 0.003, 0, 0.014, 8, rot(yaw=180), (0, 0.036, -d / 2 - 0.004 - GAP))
    bolts = [(sx * (w / 2 - 0.012), sy * (h / 2 - 0.015), d / 2 + 0.002) for sx in (-1, 1) for sy in (-1, 1)]
    hang_from(md, p, u, w, h, d)
    return md, bolts, []


def wireless(m, u, p, at):
    """A wireless set's direction-finding aerial on her roof: the set in a weatherproof box on a base
    plate, a mast, and a loop on top that turns to find a caller."""
    md = _new()
    block(md, 'paint_frame', (-0.1, 0.002, -0.14), (0.1, 0.014, 0.14))
    bolts = [(sx * 0.08, 0.016, sz * 0.12) for sx in (-1, 1) for sz in (-1, 1)]
    block(md, 'paint_trim', (-0.08, 0.014 + GAP, -0.11), (0.08, 0.1, 0.06))
    block(md, 'black_metal', (-0.03, 0.1 + GAP, -0.06), (0.03, 0.115, 0.0))
    cyl(md, 'raw_steel', 0.012, 0.0, 0.32, 10, rot(pitch=-90), (0, 0.014 + GAP, 0.1))
    # (The loop: a ring of short round lengths in her length's plane, on the mast's top.)
    cy, r, n = 0.014 + 0.32 + 0.12, 0.11, 16
    for i in range(n):
        a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        p0 = np.array([0.0, cy + r * math.sin(a0), 0.1 + r * math.cos(a0)])
        p1 = np.array([0.0, cy + r * math.sin(a1), 0.1 + r * math.cos(a1)])
        d = p1 - p0
        L = float(np.linalg.norm(d))
        pitch = -math.degrees(math.atan2(d[1], d[2]))
        cyl(md, 'raw_steel', 0.009, -0.004, L + 0.004, 8, rot(pitch=pitch), tuple(p0))
    return md, bolts, []


def lockers(m, u, p, at):
    """A steel kit locker standing on her bed floor, front corner on her left: a box, its lid on a hinge
    along the back with a hasp at the front, and lifting handles at the ends."""
    md = _new()
    L, W, H = 0.5, 0.3, 0.3
    block(md, 'paint_frame', (-W / 2, 0.002, -L / 2), (W / 2, 0.002 + H, L / 2))
    block(md, 'paint_frame', (-W / 2 - 0.006, 0.002 + H + GAP, -L / 2 - 0.006), (W / 2 + 0.006, 0.002 + H + 0.016, L / 2 + 0.006))
    cyl(md, 'raw_steel', 0.006, -L / 2 + 0.03, L / 2 - 0.03, 10, None, (-W / 2 - 0.006 - 0.006, 0.002 + H + 0.004, 0))
    block(md, 'raw_steel', (W / 2 + GAP, 0.002 + H - 0.05, -0.02), (W / 2 + 0.012, 0.002 + H + 0.01, 0.02))
    for sz in (-1, 1):
        block(md, 'black_metal', (-0.05, 0.002 + H - 0.08, sz * (L / 2 + GAP)), (0.05, 0.002 + H - 0.06, sz * (L / 2 + 0.025)))
    bolts = [(sx * (W / 2 - 0.04), 0.004, sz * (L / 2 - 0.05)) for sx in (-1, 1) for sz in (-1, 1)]
    return md, bolts, []


def roof_rack(m, u, p, at):
    """A roof rack: a frame of square tube with slats across, on four feet on her roof, sized to her roof
    and kept clear of what else goes up there (the lamp bar ahead, the horns and the stack on her right,
    the aerial on her left)."""
    md = _new()
    W, L = 0.8, min(1.0, p['size'][2] - 0.6)
    z0 = -0.2 - L / 2 + 0.1
    z1 = z0 + L
    hi = 0.12
    t = 0.025
    for sx in (-1, 1):
        block(md, 'black_metal', (sx * W / 2 - t / 2, hi - t, z0), (sx * W / 2 + t / 2, hi, z1))
    for z in (z0 + t / 2, z1 - t / 2):
        block(md, 'black_metal', (-W / 2 + t / 2 + GAP, hi - t, z - t / 2), (W / 2 - t / 2 - GAP, hi, z + t / 2))
    n = max(2, int((L - 0.1) / 0.18))
    for i in range(1, n):
        z = z0 + L * i / n
        block(md, 'paint_trim', (-W / 2 + t / 2 + GAP, hi - t + 0.004, z - 0.03), (W / 2 - t / 2 - GAP, hi - 0.004, z + 0.03))
    for sx in (-1, 1):
        for z in (z0 + 0.06, z1 - 0.06):
            block(md, 'black_metal', (sx * W / 2 - 0.02, 0.002, z - 0.03), (sx * W / 2 + 0.02, hi - t - GAP, z + 0.03))
    bolts = [(sx * W / 2, 0.004, z) for sx in (-1, 1) for z in (z0 + 0.06, z1 - 0.06)]
    return md, bolts, []


def gauges(m, u, p, at):
    """Each gauge's face on the part (m from its pivot): (dial, place, radius). Its row names the dial."""
    return [(g['dial'], (0.0, 0.0, -POD_D / 2), GAUGE_R) for g in u.get('gauges', [])]


# Where a V4 model is made about, from its point (vehicle.json's frame), when it is not the point itself.
def shift(m, u, p):
    """The compressor goes to the front corner of her bed on her right (the bed point is its middle); the
    tyre kit's panel sits right of the console's middle, its gauge nearer the driver's eye."""
    if u['id'] == 'compressor':
        return (-(p['size'][0] / 2 - 0.26), 0.0, p['size'][2] / 2 - 0.34)
    if u['id'] == 'lockers':
        return ((p['size'][0] / 2 - 0.22), 0.0, p['size'][2] / 2 - 0.34)
    if p['type'] == 'cab':
        # (On her console each keeps to its lane: the tyre kit's panel right of the middle, the gauges and
        # the heater left of it.)
        return tuple(u.get('offset') or (0.0, 0.0, 0.0))
    if u['id'] == 'wirelessSet':
        return (min(0.55, p['size'][0] / 2 - 0.18), 0.0, -0.15)
    return (0.0, 0.0, 0.0)


def tyre_kit(m, u, p, at):
    """The tyre pressure kit's panel on her cab's console: a black box with its pressure gauge and the
    three-way valve lever (DOWN / HOLD / UP), its face to the driver."""
    md = _new()
    w, h, d = 0.16, 0.09, 0.05
    block(md, 'black_metal', (-w / 2, -h / 2, -d / 2), (w / 2, h / 2, d / 2))
    # (The face is the back, -z: the driver sits behind it.)
    cyl(md, 'raw_steel', 0.028, 0, 0.008, 18, rot(yaw=180), (0.035, 0, -d / 2 - GAP))
    cyl(md, 'paint_trim', 0.022, 0.008, 0.011, 18, rot(yaw=180), (0.035, 0, -d / 2 - GAP))
    block(md, 'raw_steel', (-0.05, -0.012, -d / 2 - GAP - 0.012), (-0.02, 0.012, -d / 2 - GAP))
    cyl(md, 'raw_steel', 0.005, 0, 0.05, 8, rot(yaw=180), (-0.035, 0, -d / 2 - GAP - 0.012))
    cyl(md, 'black_metal', 0.011, 0.05, 0.075, 10, rot(yaw=180), (-0.035, 0, -d / 2 - GAP - 0.012))
    bolts = [(sx * (w / 2 - 0.015), sy * (h / 2 - 0.015), d / 2 + 0.002) for sx in (-1, 1) for sy in (-1, 1)]
    hang_from(md, p, u, w, h, d)
    return md, bolts, []


def hang_from(md, p, u, w, h, d):
    """Two straps from a console piece (w x h x d about its middle) up to her roof's lining, or down to
    what it stands on, stopping 2 mm short (p['mount']: from the console's middle; its shift moves it)."""
    mount = p.get('mount')
    if mount is None:
        return
    dy = mount - shift(None, u, p)[1]
    for sx in (-1, 1):
        x = sx * (w / 2 - 0.02)
        if dy > 0:
            block(md, 'black_metal', (x - 0.008, h / 2 + GAP, -0.006), (x + 0.008, dy - GAP, 0.006))
        else:
            block(md, 'black_metal', (x - 0.008, dy + GAP, -0.006), (x + 0.008, -h / 2 - GAP, 0.006))


_new = None


def models(Model):
    """The V4 models by upgrade id (upgrades.py MODELS)."""
    global _new
    _new = Model
    return {'spotLamps': spot_lamps, 'floodLamps': flood_lamps, 'roofLampBar': roof_bar, 'workLamps': work_lamps,
            'airHorns': air_horns, 'compressor': compressor, 'tyrePressureKit': tyre_kit,
            'tiltGauge': gauge_pod, 'oilTempGauge': gauge_pod, 'wadeGauge': gauge_pod, 'heaterDemister': heater,
            'wirelessSet': wireless, 'lockers': lockers, 'roofRack': roof_rack}


def beams(m, u, p, at):
    """Each lamp's place on the part (m from its pivot) for the upgrade's beams, in their order."""
    uid = u['id']
    if uid in ('spotLamps', 'floodLamps'):
        top, zc, w, depth = _bumper_top(m, at)
        outer = uid == 'spotLamps'
        xs = _lamp_xs(m, w, outer)
        cy = top + GAP + 0.008 + GAP + (0.06 + 0.085 if outer else 0.05 + 0.06)
        dz = (0.11 if outer else 0.09) / 2 + 0.012
        return [(x, cy, zc + dz) for x in xs]
    if uid == 'roofLampBar':
        b = roof_beams(m, u, p, at)
        return b['centre'] + b['ends']
    if uid == 'workLamps':
        return work_beams(m, u, p, at)
    return []


def controls(m, u, p, at):
    """Each of the upgrade's cab controls' place on the part (m from its pivot)."""
    if u['id'] == 'tyrePressureKit':
        return [(-0.035, 0.0, -0.025 - GAP - 0.012 - 0.065)]
    if u['id'] == 'heaterDemister':
        return [(0.0, 0.036, -0.04 - 0.012)]
    return []


# ---- her cab's console (the "cab" point) ---------------------------------------------------------------

def read_glb(path):
    """Every triangle of a part's .glb (n x 3 x 3, its own frame)."""
    d = open(path, 'rb').read()
    jl = int.from_bytes(d[12:16], 'little')
    g = json.loads(d[20:20 + jl])
    bin_at = 20 + jl + 8
    out = []
    for mesh in g.get('meshes', []):
        for pr in mesh['primitives']:
            pa = g['accessors'][pr['attributes']['POSITION']]
            pv = g['bufferViews'][pa['bufferView']]
            P = np.frombuffer(d, np.float32, pa['count'] * 3, bin_at + pv.get('byteOffset', 0) + pa.get('byteOffset', 0)).reshape(-1, 3)
            if 'indices' in pr:
                ia = g['accessors'][pr['indices']]
                iv = g['bufferViews'][ia['bufferView']]
                dt = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32}[ia['componentType']]
                I = np.frombuffer(d, dt, ia['count'], bin_at + iv.get('byteOffset', 0) + ia.get('byteOffset', 0)).astype(np.int64)
            else:
                I = np.arange(len(P))
            out.append(P[I.reshape(-1, 3)].astype(float))
    return np.concatenate(out) if out else np.zeros((0, 3, 3))


def her_parts(m, kind, out_dir, skip=()):
    """Her drawn parts' triangles in vehicle.json's frame, by part (not the parts left off her, nor upgrades)."""
    out = {}
    for p in m['parts']:
        if p.get('leftOff') or p.get('upgrade') or p['id'] in skip:
            continue
        f = os.path.join(out_dir, kind, p['file'])
        if os.path.isfile(f):
            T = read_glb(f)
            if len(T):
                out[p['id']] = T + np.array(p['pivot'], float)
            # (Her own moving meshes, the Drover's crane (Tools/vehicles/drover_crane.py): where drawn, about their pivots.)
            for r in p.get('moving', []):
                g = os.path.join(out_dir, kind, r['file'])
                if os.path.isfile(g):
                    R = read_glb(g)
                    if len(R):
                        out[p['id'] + ':' + r['name']] = R + np.array(r['pivot'], float)
    return out


def her_triangles(m, kind, out_dir, skip=()):
    """Her drawn parts' triangles in vehicle.json's frame (not the parts left off her, nor upgrades)."""
    tris = []
    for p in m['parts']:
        if p.get('leftOff') or p.get('upgrade') or p['id'] in skip:
            continue
        f = os.path.join(out_dir, kind, p['file'])
        if os.path.isfile(f):
            T = read_glb(f)
            if len(T):
                tris.append(T + np.array(p['pivot'], float))
            for r in p.get('moving', []):
                g = os.path.join(out_dir, kind, r['file'])
                if os.path.isfile(g):
                    R = read_glb(g)
                    if len(R):
                        tris.append(R + np.array(r['pivot'], float))
    return np.concatenate(tris) if tris else np.zeros((0, 3, 3))


def _tri_box(T, lo, hi):
    """Which triangles (n x 3 x 3) cut the box lo..hi (separating axes)."""
    c = (lo + hi) / 2
    e = (hi - lo) / 2
    V = T - c
    hit = np.ones(len(T), bool)
    for a in range(3):
        hit &= ~((V[:, :, a].min(1) > e[a]) | (V[:, :, a].max(1) < -e[a]))
    if not hit.any():
        return hit
    V = V[hit]
    idx = np.nonzero(hit)[0]
    E = [V[:, 1] - V[:, 0], V[:, 2] - V[:, 1], V[:, 0] - V[:, 2]]
    ok = np.ones(len(V), bool)
    N = np.cross(E[0], E[1])
    axes = [N] + [np.cross(np.eye(3)[i][None, :].repeat(len(V), 0), Ej) for i in range(3) for Ej in E]
    for ax in axes:
        p = np.einsum('nij,nj->ni', V, ax)
        r = np.abs(ax) @ e
        sep = (p.min(1) > r) | (p.max(1) < -r)
        ok &= ~sep
    out = np.zeros(len(T), bool)
    out[idx[ok]] = True
    return out


def _sees(eye, at, T):
    """Whether nothing of T stands between eye and at (Moller-Trumbore on the segment)."""
    d = at - eye
    L = np.linalg.norm(d)
    d = d / L
    e1 = T[:, 1] - T[:, 0]
    e2 = T[:, 2] - T[:, 0]
    pv = np.cross(d[None, :], e2)
    det = np.einsum('ij,ij->i', e1, pv)
    ok = np.abs(det) > 1e-12
    inv = np.where(ok, 1.0 / np.where(ok, det, 1), 0)
    tv = eye[None, :] - T[:, 0]
    uu = np.einsum('ij,ij->i', tv, pv) * inv
    qv = np.cross(tv, e1)
    vv = np.einsum('j,ij->i', d, qv) * inv
    tt = np.einsum('ij,ij->i', e2, qv) * inv
    hit = ok & (uu >= 0) & (vv >= 0) & (uu + vv <= 1) & (tt > 0.02) & (tt < L - 0.06)
    return not hit.any()


def _in_view(eye, at, half, deg=12.0):
    """Whether any of the box at +- half is within deg of straight ahead of the eye (+z)."""
    g = np.linspace(-1, 1, 7)
    P = np.array([[a, b, c] for a in g for b in g for c in g]) * half + at - eye
    P = P[P[:, 2] > 0]
    return bool(len(P)) and bool((np.degrees(np.arctan2(np.hypot(P[:, 0], P[:, 1]), P[:, 2])) < deg).any())


CONSOLE = (0.5, 0.12, 0.10)   # the console's room: across, up, along (m)


def console(m, kind, out_dir, cabs):
    """Her cab's console: a place clear of all her meshes (the box CONSOLE, 2 cm round it), in the driver's
    sight, ahead of her eye and a little above it, nearest her middle; vehicle.json's frame. None if she
    has no seat (a trailer, the Sixty)."""
    seat = cabs.get(kind)
    if not seat:
        return None
    ex, ey, ez = seat['eye']
    eye = np.array([-ex, ey, -ez])     # (cabs.json is her design frame: x right, -z forward)
    T = her_triangles(m, kind, out_dir)
    pad = 0.02
    half = np.array(CONSOLE) / 2 + pad
    lo, hi = T.min(1), T.max(1)
    near = T[((lo < eye + 2.0) & (hi > eye - 2.0)).all(1)]
    best = None
    for up in (0.16, 0.12, 0.2, 0.08, 0.24, 0.04, 0.28, 0.0):
        for ahead in (0.5, 0.45, 0.55, 0.4, 0.6, 0.35, 0.65, 0.7):
            for over in np.linspace(0, 1, 11):
                # (From in front of her driver towards her middle.)
                x = eye[0] * (1 - over)
                at = np.array([x, eye[1] + up, eye[2] + ahead])
                # (Out of the way of her road: no part of it within 12 degrees of straight ahead.)
                if _in_view(eye, at, half):
                    continue
                if _tri_box(near, at - half, at + half).any():
                    continue
                if not _sees(eye, at, near):
                    continue
                best = at
                break
            if best is not None:
                break
        if best is not None:
            break
    return best


def _first_hit(T, at, d):
    """How far along d from at the first of triangles T is, or None."""
    e1 = T[:, 1] - T[:, 0]
    e2 = T[:, 2] - T[:, 0]
    pv = np.cross(d[None, :], e2)
    det = np.einsum('ij,ij->i', e1, pv)
    ok = np.abs(det) > 1e-12
    inv = np.where(ok, 1.0 / np.where(ok, det, 1), 0)
    tv = at[None, :] - T[:, 0]
    uu = np.einsum('ij,ij->i', tv, pv) * inv
    qv = np.cross(tv, e1)
    vv = np.einsum('j,ij->i', d, qv) * inv
    tt = np.einsum('ij,ij->i', e2, qv) * inv
    hit = ok & (uu >= 0) & (vv >= 0) & (uu + vv <= 1) & (tt > 0)
    return float(tt[hit].min()) if hit.any() else None


# What stands on her floor (the compressor on her bed): its base's half size across and along.
STANDS = {'compressor': (0.15, 0.22), 'lockers': (0.13, 0.22)}


def floor_under(T, x, y, z, half):
    """The height of the highest of her floor under a footprint (half: across, along) at x, z, looking down
    from y; None if nothing is under it within 1.5 m."""
    best = None
    for dx in (-half[0], 0.0, half[0]):
        for dz in (-half[1], 0.0, half[1]):
            t = _first_hit(T, np.array([x + dx, y, z + dz]), np.array([0.0, -1.0, 0.0]))
            if t is not None and t < 1.5:
                best = max(best if best is not None else -1e9, y - t)
    return best


def mount_of(m, kind, out_dir, at):
    """How far up (+) or down (-) from the console's middle the nearest of her is that it can hang from
    or stand on (m): straight up to her roof's lining first, else down; None if nothing within 0.6 m."""
    if at is None:
        return None
    T = her_triangles(m, kind, out_dir)
    lo, hi = T.min(1), T.max(1)
    near = T[(lo[:, 0] < at[0] + 0.4) & (hi[:, 0] > at[0] - 0.4) & (lo[:, 2] < at[2] + 0.4) & (hi[:, 2] > at[2] - 0.4)]

    def first(d):
        e1 = near[:, 1] - near[:, 0]
        e2 = near[:, 2] - near[:, 0]
        pv = np.cross(d[None, :], e2)
        det = np.einsum('ij,ij->i', e1, pv)
        ok = np.abs(det) > 1e-12
        inv = np.where(ok, 1.0 / np.where(ok, det, 1), 0)
        tv = at[None, :] - near[:, 0]
        uu = np.einsum('ij,ij->i', tv, pv) * inv
        qv = np.cross(tv, e1)
        vv = np.einsum('j,ij->i', d, qv) * inv
        tt = np.einsum('ij,ij->i', e2, qv) * inv
        hit = ok & (uu >= 0) & (vv >= 0) & (uu + vv <= 1) & (tt > 0)
        return tt[hit].min() if hit.any() else None

    up, down = first(np.array([0.0, 1.0, 0.0])), first(np.array([0.0, -1.0, 0.0]))
    if up is not None and up <= 0.6:
        return round(float(up), 4)
    if down is not None and down <= 0.6:
        return -round(float(down), 4)
    return None

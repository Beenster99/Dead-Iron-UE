"""The Kilbrannan box trailer, made in Blender from a script (kind `boxtrailer`).

A steel box trailer for the cars and trucks to tow across the estate with equipment in: a twin-axle
chassis on leaf springs, an A-frame drawbar with a ball coupling and a jockey wheel, a plank floor
with lashing rings, a steel box with pressed ribs, a crowned roof, two rear barn doors on three
hinges each with lock bars, tandem mudguards and rear lamp clusters. An original design in the
manner of the 1960s British ones (no real maker's name or shape).

It is drawn the way Dead Iron draws its trucks (Tools/vehicles, Docs/VEHICLES.md), so it sits with
them: built from boxes, beams and turned pieces in real metres; flat panels; no two visible faces of
different pieces on one plane (checked below, as the vehicles' exporter checks); separate parts 2 mm
apart; box UVs at 1 m a unit; vertex colours for the two-tone shading (darker inside the box); one
material per surface tag, so `M_DIVehiclePaint` and blasting, priming and spraying act on the
`paint*` slots and leave the bare ones (raw_steel, black_metal, rubber, wood, lamp_*) alone.

Every part that comes off is its own mesh with its origin at its pivot (hinge, hub or grip), and its
fixings, mass, what it hangs on (`on`) and what is in its way (`under`) are written to vehicle.json
for the workshop's teardown (Sim/Workshop/PartsRegister reads them).

Run it (Blender 4.2 or later, or the `bpy` module from pip on Python 3.11):

    blender -b --python Tools/vehicles/blender/box_trailer.py -- [--render <png>]
    python3.11 Tools/vehicles/blender/box_trailer.py [--render <png>]     (with `pip install bpy`)

It writes Data/Vehicles/boxtrailer/ (parts/*.glb, vehicle.json, boxtrailer_assembled.glb) and fails
if it finds a face that would z-fight. The design frame is Dead Iron's: x right, y up from the
ground, -z forward, origin on the ground midway between the axles. vehicle.json is in glTF's frame
like the other kinds' (x left, y up, z forward).
"""
import json
import math
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(ROOT, "Data", "Vehicles", "boxtrailer")
KIND = "boxtrailer"
NAME = "Kilbrannan box trailer"

# ---------------------------------------------------------------------------------------------
# The numbers (design frame, metres). Data/Sim/Vehicles/boxtrailer.json carries the same wheels,
# axles, hitch and jockey: change both together.

R = 0.30            # tyre radius (a 10 in. rim)
TW = 0.165          # tyre width
HT = 0.84           # half track (wheel centres)
AXZ = (-0.40, 0.40) # the tandem axles (front, rear)
BALL = (0.0, 0.50, -2.95)   # the ball coupling's socket: the sim's trailer.pivot
JOCKEY = (0.22, -2.45)      # the jockey wheel's (x, z); its wheel stands on the ground at rest

FLOOR_TOP = 0.645
BOX_X = 0.70        # inside half width of the box
SKIN = 0.02         # panel thickness
BOX_Z = 1.50        # inside half length
TOP = 1.94          # top of the side and front panels (under their top rails)
POST_TOP = 1.98
GAP = 0.002         # between separate parts

TAGS = {
    # tag: (finish, paintable, colour, metallic, roughness): the vehicles' own (Data/Vehicles/index.json);
    # colours as the Ranger's, the trim (the rims) a pale grey.
    "paint": ("paint", True, (0.1001, 0.117, 0.0629), 0, 0.75),
    "paint_frame": ("paint", True, (0.0252, 0.0273, 0.0284), 0, 0.7),
    "paint_trim": ("paint", True, (0.33, 0.33, 0.31), 0, 0.6),
    "raw_steel": ("cat_raw_steel", False, (0.2582, 0.2789, 0.2961), 1, 0.55),
    "black_metal": ("cat_black_metal", False, (0.0075, 0.008, 0.0086), 0.6, 0.6),
    "rubber": ("cat_rubber", False, (0.0137, 0.0144, 0.0152), 0, 0.9),
    "wood": ("wood", False, (0.2747, 0.2542, 0.2016), 0, 0.85),
    "lamp_red": ("lens_red", False, (0.2705, 0.0242, 0.016), 0, 0.1),
    "lamp_amber": ("lens_amber", False, (0.5841, 0.2346, 0.016), 0, 0.1),
}

INSIDE_SHADE = 0.72  # Dead Iron's two-tone: inner panels darker


# ---------------------------------------------------------------------------------------------
# Small vector helpers (tuples).

def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def length(a): return math.sqrt(dot(a, a))
def norm(a):
    l = length(a)
    return (a[0] / l, a[1] / l, a[2] / l) if l > 0 else (0.0, 0.0, 0.0)


# ---------------------------------------------------------------------------------------------
# Pieces: a closed solid of one surface tag. Its faces are polygons (lists of vertex indices into
# its own vertex list). `smooth` pieces share vertices round a turned surface (smooth shading);
# boxes and beams have their own vertices per face (flat).

class Piece:
    def __init__(self, tag, verts, faces, smooth=False, shade=None):
        self.tag = tag
        self.verts = verts
        self.faces = faces
        self.smooth = smooth
        self.shade = shade  # None: by the inside rule; else a fixed vertex colour
        self.orient()

    def orient(self):
        # Turn every face outward: a closed solid's signed volume is positive with its faces wound
        # anticlockwise seen from outside.
        vol = 0.0
        for f in self.faces:
            a = self.verts[f[0]]
            for i in range(1, len(f) - 1):
                vol += dot(a, cross(self.verts[f[i]], self.verts[f[i + 1]]))
        if vol < 0:
            self.faces = [list(reversed(f)) for f in self.faces]


def box(tag, lo, hi, **kw):
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    return hexa(tag, v, **kw)


def hexa(tag, v, **kw):
    """Eight corners (the box order above: bottom ring at one end, then the other) as six quads."""
    quads = [[0, 3, 2, 1], [4, 5, 6, 7], [0, 1, 5, 4], [2, 3, 7, 6], [1, 2, 6, 5], [0, 4, 7, 3]]
    verts, faces = [], []
    for q in quads:  # (own vertices per face: flat)
        faces.append([len(verts) + i for i in range(4)])
        verts += [v[i] for i in q]
    return Piece(tag, verts, faces, **kw)


def beam(tag, p0, p1, w, h, up=(0, 1, 0), w1=None, h1=None, **kw):
    """A straight bar from p0 to p1, w wide and h deep (tapering to w1, h1 at p1)."""
    d = norm(sub(p1, p0))
    s = norm(cross(d, up))
    u = cross(s, d)
    w1 = w if w1 is None else w1
    h1 = h if h1 is None else h1

    def ring(p, ww, hh):
        return [add(add(p, mul(s, -ww / 2)), mul(u, -hh / 2)), add(add(p, mul(s, ww / 2)), mul(u, -hh / 2)),
                add(add(p, mul(s, ww / 2)), mul(u, hh / 2)), add(add(p, mul(s, -ww / 2)), mul(u, hh / 2))]

    return hexa(tag, ring(p0, w, h) + ring(p1, w1, h1), **kw)


def turned(tag, centre, axis, profile, n=24, sharp=True, phase=0.0, **kw):
    """A solid turned about `axis` through `centre` from a closed profile of (along, radius) points.
    Each profile segment is its own band (sharp corners between bands, smooth round)."""
    ax = norm(axis)
    ref = (0, 1, 0) if abs(ax[1]) < 0.9 else (1, 0, 0)
    e1 = norm(cross(ax, ref))
    e2 = cross(ax, e1)
    verts, faces = [], []

    def at(a, r, k):
        t = phase + 2 * math.pi * k / n
        return add(add(centre, mul(ax, a)), add(mul(e1, r * math.cos(t)), mul(e2, r * math.sin(t))))

    m = len(profile)
    for j in range(m):
        (a0, r0), (a1, r1) = profile[j], profile[(j + 1) % m]
        base = len(verts)
        for k in range(n):
            verts.append(at(a0, r0, k))
            verts.append(at(a1, r1, k))
        for k in range(n):
            k1 = (k + 1) % n
            i0, i1, i2, i3 = base + 2 * k, base + 2 * k + 1, base + 2 * k1 + 1, base + 2 * k1
            if r0 < 1e-9 and r1 < 1e-9:
                continue
            if r0 < 1e-9:
                faces.append([i0, i1, i2])
            elif r1 < 1e-9:
                faces.append([i0, i1, i3])
            else:
                faces.append([i0, i1, i2, i3])
    return Piece(tag, verts, faces, smooth=True, **kw)


def rod(tag, p0, p1, r, n=12, **kw):
    """A round bar from p0 to p1."""
    L = length(sub(p1, p0))
    return turned(tag, p0, sub(p1, p0), [(0, 0), (0, r), (L, r), (L, 0)], n=n, **kw)


def strip(tag, top, thick, z0, z1, **kw):
    """A thin curved sheet: a polyline `top` of (x, y) points, `thick` deep, from z0 to z1: one closed
    prism per segment (their shared walls are inside the sheet, back to back)."""
    verts, faces = [], []
    for (xa, ya), (xb, yb) in zip(top, top[1:]):
        pc = hexa(tag, [(xa, ya - thick, z0), (xb, yb - thick, z0), (xb, yb, z0), (xa, ya, z0),
                        (xa, ya - thick, z1), (xb, yb - thick, z1), (xb, yb, z1), (xa, ya, z1)])
        base = len(verts)
        verts += pc.verts
        faces += [[base + i for i in f] for f in pc.faces]
    p = Piece(tag, verts, faces, **kw)
    p.faces = faces  # (each prism already faces out)
    return p


# ---------------------------------------------------------------------------------------------
# The parts.

class Part:
    def __init__(self, pid, group, label, pivot=(0, 0, 0), **info):
        self.id = pid
        self.group = group
        self.label = label
        self.pivot = pivot          # design frame
        self.pieces = []
        self.info = info            # fixing, mass, bolts (design, absolute), grip, on, under, hinge, ...

    def add(self, *ps):
        self.pieces.extend(ps)
        return self


def inside_box(p):
    return abs(p[0]) < BOX_X - 0.004 and abs(p[2]) < BOX_Z + 0.04 and FLOOR_TOP - 0.01 < p[1] < POST_TOP


def side(s):
    """Her left (s = -1, design -x) or right (s = +1)."""
    return "L" if s < 0 else "R"


def mirror_x(s, lo, hi):
    """A box given for the right side (+x), placed on side s."""
    if s > 0:
        return lo, hi
    return (-hi[0], lo[1], lo[2]), (-lo[0], hi[1], hi[2])


def build():
    parts = []
    P = lambda *a, **k: parts.append(Part(*a, **k)) or parts[-1]

    # -- the shell: chassis, corner posts, headers, sill, light bar, spring hangers (stays on) --
    shell = P("shell", "shell", "Chassis and box frame (stays on)")
    for s in (-1, 1):
        lo, hi = mirror_x(s, (0.50, 0.50, -1.55), (0.56, 0.62, 1.50))
        shell.add(box("paint_frame", lo, hi))                            # main rails
        for zc in (-1.55, 1.50):                                         # corner posts
            lo, hi = mirror_x(s, (BOX_X, 0.56, zc), (BOX_X + 0.05, POST_TOP, zc + 0.05))
            shell.add(box("paint", lo, hi))
        for az in AXZ:                                                   # spring hangers
            for dz in (-0.32, 0.32):
                lo, hi = mirror_x(s, (0.506, 0.385, az + dz - 0.015), (0.549, 0.506, az + dz + 0.015))
                shell.add(box("paint_frame", lo, hi))
        lo, hi = mirror_x(s, (0.508, 0.405, 1.455), (0.548, 0.506, 1.497))  # light bar brackets
        shell.add(box("paint_frame", lo, hi))
        lo, hi = mirror_x(s, (0.56, 0.535, -0.60), (BOX_X - 0.002, 0.60, -0.56))  # outriggers under the box
        shell.add(box("paint_frame", lo, hi))
        lo, hi = mirror_x(s, (0.56, 0.535, 0.56), (BOX_X - 0.002, 0.60, 0.60))
        shell.add(box("paint_frame", lo, hi))
    for zc in (-1.45, -0.75, 0.0, 0.75, 1.42):                           # cross members
        shell.add(box("paint_frame", (-0.51, 0.51, zc - 0.025), (0.51, 0.60, zc + 0.025)))
    shell.add(box("paint", (-0.73, 1.935, -1.545), (0.73, 1.975, -1.505)))  # front header
    shell.add(box("paint", (-0.73, 1.935, 1.505), (0.73, 1.975, 1.545)))    # rear header
    shell.add(box("paint", (-0.73, 0.565, 1.505), (0.73, 0.598, 1.545)))    # rear sill
    shell.add(box("paint_frame", (-0.72, 0.40, 1.50), (0.72, 0.50, 1.53)))  # rear light bar
    parts_shell = shell

    # -- running gear: two beam axles with stub hubs and brake drums, four leaf springs --
    for i, az in enumerate(AXZ):
        ax = P("axle%d" % i, "running", "Axle %d" % i, pivot=(0, R, az))
        ax.add(box("paint_frame", (-0.76, R - 0.025, az - 0.025), (0.76, R + 0.025, az + 0.025)))
        for s in (-1, 1):
            ax.add(turned("black_metal", (s * HT, R, az), (s, 0, 0), [(-0.08, 0.02), (-0.08, 0.09), (-0.043, 0.09), (-0.043, 0.02)], n=20))
            ax.add(rod("raw_steel", (s * 0.70, R, az), (s * 0.762, R, az), 0.03))
    for i, az in enumerate(AXZ):
        for s in (-1, 1):
            k = 2 * i + (0 if s < 0 else 1)
            sp = P("spring%d" % k, "running", "Spring %d" % k, pivot=(s * 0.53, 0.36, az))
            x = s * 0.53
            # The main leaf, eyes at the hangers; then two shorter flat leaves under it.
            pts = [(-0.32, 0.40), (-0.24, 0.372), (-0.12, 0.352), (0.12, 0.352), (0.24, 0.372), (0.32, 0.40)]
            for (z0, y0), (z1, y1) in zip(pts, pts[1:]):
                sp.add(beam("black_metal", (x, y0, az + z0), (x, y1, az + z1), 0.045, 0.007))
            sp.add(box("black_metal", (x - 0.021, 0.3415, az - 0.23), (x + 0.021, 0.3485, az + 0.23)))
            sp.add(box("black_metal", (x - 0.0195, 0.334, az - 0.15), (x + 0.0195, 0.3412, az + 0.15)))
            for dz in (-0.32, 0.32):
                sp.add(rod("black_metal", (x - 0.024, 0.40, az + dz), (x + 0.024, 0.40, az + dz), 0.013, n=10))
            for dz in (-0.04, 0.04):  # U-bolts
                for dx in (-0.028, 0.028):
                    sp.add(rod("raw_steel", (x + dx, 0.268, az + dz), (x + dx, 0.36, az + dz), 0.006, n=6))
            sp.add(box("raw_steel", (x - 0.034, 0.356, az - 0.05), (x + 0.034, 0.366, az + 0.05)))

    # -- the wheels: tyre, steel rim and disc, hub cap, four nuts --
    names = ["Front left wheel", "Front right wheel", "Rear left wheel", "Rear right wheel"]
    for i, az in enumerate(AXZ):
        for s in (-1, 1):
            k = 2 * i + (0 if s < 0 else 1)
            hub = (s * HT, R, az)
            out = (s, 0, 0)  # outward along the axle
            # Its nuts, in its own (glTF) frame from the hub, for the spanner: glTF x is design -x.
            bolts = []
            for j in range(4):
                t = math.pi / 4 + j * math.pi / 2
                bolts.append((s * (HT + 0.03), R + 0.055 * math.sin(t), az + 0.055 * math.cos(t)))
            w = P("wheel%d" % k, "part", names[k], pivot=hub, fixing="bolts", drawn="wheel", mass=16,
                  bolts=bolts, side="left" if s < 0 else "right", wheel=k)
            tread = [(-0.055, 0.30), (-0.02, 0.30), (-0.02, 0.294), (-0.012, 0.294), (-0.012, 0.30),
                     (0.012, 0.30), (0.012, 0.294), (0.02, 0.294), (0.02, 0.30), (0.055, 0.30)]
            tyre = [(0.075, 0.13), (0.0825, 0.17), (0.0825, 0.25), (0.072, 0.285)] + list(reversed([(a, r) for a, r in tread])) + \
                   [(-0.072, 0.285), (-0.0825, 0.25), (-0.0825, 0.17), (-0.075, 0.13)]
            w.add(turned("rubber", hub, out, tyre, n=36))
            w.add(turned("paint_trim", hub, out, [(-0.07, 0.12), (-0.07, 0.145), (-0.062, 0.145), (-0.062, 0.128),
                                                  (0.062, 0.128), (0.062, 0.145), (0.07, 0.145), (0.07, 0.12)], n=36))
            w.add(turned("paint_trim", hub, out, [(0.010, 0.035), (0.010, 0.1215), (0.022, 0.1215), (0.022, 0.035)], n=36))
            w.add(turned("raw_steel", hub, out, [(0.015, 0.0), (0.015, 0.036), (0.040, 0.036), (0.050, 0.022), (0.050, 0.0)], n=20))
            for b in bolts:
                c = (s * (HT + 0.022), b[1], b[2])
                w.add(turned("black_metal", c, out, [(0, 0), (0, 0.011), (0.013, 0.011), (0.013, 0)], n=6))

    # -- the floor: planks on the chassis, lashing rings --
    fl = P("floor", "part", "Plank floor", pivot=(0, FLOOR_TOP, 0), fixing="bolts", mass=55,
           bolts=[(x, FLOOR_TOP, z) for x in (-0.53, 0.53) for z in (-1.2, 0.0, 1.2)],
           under=["sideL", "sideR", "front", "doorL", "doorR"])
    n_planks = 7
    pw = (2 * BOX_X - 2 * GAP) / n_planks
    for j in range(n_planks):
        x0 = -BOX_X + GAP + j * pw
        fl.add(box("wood", (x0 + 0.0015, 0.622, -BOX_Z + GAP), (x0 + pw - 0.0015, FLOOR_TOP, BOX_Z - GAP)))
    for x in (-0.60, 0.60):
        for z in (-1.30, 0.0, 1.30):
            fl.add(box("raw_steel", (x - 0.035, 0.643, z - 0.012), (x + 0.035, 0.650, z + 0.012)))
            fl.add(beam("raw_steel", (x - 0.03, 0.648, z), (x, 0.69, z), 0.010, 0.010, up=(0, 0, 1)))
            fl.add(beam("raw_steel", (x + 0.03, 0.648, z), (x, 0.69, z), 0.0101, 0.0101, up=(0, 0, 1)))

    # -- the box sides: panel, top rail, three pressed ribs --
    for s in (-1, 1):
        sd = P("side" + side(s), "part", ("Left" if s < 0 else "Right") + " side panel",
               pivot=(s * (BOX_X + SKIN / 2), 1.25, 0), fixing="bolts", mass=40,
               bolts=[(s * (BOX_X + SKIN), y, z) for y in (0.60, 1.90) for z in (-1.40, 0.0, 1.40)],
               under=["roof", "wing" + side(s), "door" + side(s)])
        lo, hi = mirror_x(s, (BOX_X, 0.58, -BOX_Z + GAP), (BOX_X + SKIN, TOP, BOX_Z - GAP))
        sd.add(box("paint", lo, hi))
        lo, hi = mirror_x(s, (BOX_X - 0.002, 1.928, -BOX_Z + 0.006), (BOX_X + 0.035, 1.962, BOX_Z - 0.006))
        sd.add(box("paint", lo, hi))
        for zc in (-0.75, 0.0, 0.75):
            lo, hi = mirror_x(s, (BOX_X + 0.015, 0.60, zc - 0.02), (BOX_X + 0.035, 1.925, zc + 0.02))
            sd.add(box("paint", lo, hi))

    # -- the front panel: between the front posts, three ribs across --
    fr = P("front", "part", "Front panel", pivot=(0, 1.25, -1.52), fixing="bolts", mass=25,
           bolts=[(x, y, -1.53) for x in (-0.66, 0.66) for y in (0.65, 1.88)], under=["roof"])
    fr.add(box("paint", (-BOX_X + GAP, 0.58, -1.53), (BOX_X - GAP, 1.928, -1.51)))
    for yc in (0.9, 1.3, 1.7):
        fr.add(box("paint", (-0.66, yc - 0.02, -1.545), (0.66, yc + 0.02, -1.525)))

    # -- the roof: a crowned sheet with drip rails --
    rf = P("roof", "part", "Roof", pivot=(0, 2.0, 0), fixing="bolts", mass=30,
           bolts=[(x, 1.99, z) for x in (-0.73, 0.73) for z in (-1.4, 0.0, 1.4)])
    top = []
    for j in range(11):
        x = -0.77 + 1.54 * j / 10
        top.append((x, 1.986 + 0.03 * (1 - (x / 0.77) ** 2)))
    rf.add(strip("paint", top, 0.004, -1.575, 1.575))
    for s in (-1, 1):
        lo, hi = mirror_x(s, (0.756, 1.962, -1.57), (0.772, 1.980, 1.57))
        rf.add(box("paint", lo, hi))

    # -- the rear doors: barn doors on three hinges each at the posts' outer edge --
    for s in (-1, 1):
        hx = s * 0.758
        pivot = (hx, 1.27, 1.578)
        dr = P("door" + side(s), "part", ("Left" if s < 0 else "Right") + " rear door", pivot=pivot,
               fixing="bolts", drawn="door", mass=17,
               bolts=[(hx, y, 1.578) for y in (0.75, 1.27, 1.80)],
               grip=(s * 0.10, 1.10, 1.60), on=["side" + side(s)],
               # glTF frame, right-handed: the free edge swings back, then round onto her side.
               hinge={"axis": [0, 1, 0], "openDeg": -250 if s < 0 else 250})
        lo, hi = mirror_x(s, (GAP, 0.60, 1.552), (0.750, 1.94, 1.572))
        dr.add(box("paint", lo, hi))
        for yc in (0.85, 1.25, 1.65):
            lo, hi = mirror_x(s, (0.03, yc - 0.022, 1.567), (0.72, yc + 0.022, 1.582))
            dr.add(box("paint", lo, hi))
        for yc in (0.75, 1.27, 1.80):  # hinges
            lo, hi = mirror_x(s, (0.60, yc - 0.03, 1.568), (0.748, yc + 0.03, 1.578))
            dr.add(box("black_metal", lo, hi))
            dr.add(rod("black_metal", (hx, yc - 0.045, 1.578), (hx, yc + 0.045, 1.578), 0.012, n=10))
        # The lock bar, its guides, and its handle.
        lx = s * 0.17
        dr.add(rod("raw_steel", (lx, 0.58, 1.594), (lx, 1.96, 1.594), 0.011, n=10))
        for yc in (0.70, 1.80):
            lo, hi = mirror_x(s, (0.145, yc - 0.02, 1.583), (0.195, yc + 0.02, 1.605))
            dr.add(box("black_metal", lo, hi))
        dr.add(beam("raw_steel", (lx, 1.10, 1.594), (s * 0.06, 1.10, 1.64), 0.022, 0.022))
        if s > 0:  # the right door's strip over the meeting edges
            dr.add(box("paint", (-0.028, 0.61, 1.574), (0.03, 1.93, 1.580)))

    # -- tandem mudguards, on brackets off the box sides --
    for s in (-1, 1):
        wg = P("wing" + side(s), "part", ("Left" if s < 0 else "Right") + " mudguard", pivot=(s * 0.84, 0.69, 0),
               fixing="bolts", mass=6, bolts=[(s * 0.723, 0.66, z) for z in (-0.3, 0.3)], on=["side" + side(s)])
        lo, hi = mirror_x(s, (0.738, 0.690, -0.62), (0.95, 0.694, 0.62))
        wg.add(box("paint", lo, hi))
        for e in (-1, 1):
            p0 = (s * 0.844, 0.692, e * 0.618)
            p1 = (s * 0.844, 0.47, e * 0.86)
            wg.add(beam("paint", p0, p1, 0.212, 0.004, up=(0, 1, 0)))
        lo, hi = mirror_x(s, (0.945, 0.64, -0.62), (0.949, 0.691, 0.62))
        wg.add(box("paint", lo, hi))
        for z in (-0.3, 0.3):
            lo, hi = mirror_x(s, (0.722, 0.62, z - 0.02), (0.740, 0.6895, z + 0.02))
            wg.add(box("paint", lo, hi))

    # -- rear lamp clusters on the light bar --
    for s in (-1, 1):
        lp = P("lamp" + side(s), "part", ("Left" if s < 0 else "Right") + " rear lamp", pivot=(s * 0.59, 0.45, 1.55),
               fixing="screws", mass=1.5, bolts=[(s * 0.50, 0.45, 1.532), (s * 0.68, 0.45, 1.532)])
        lo, hi = mirror_x(s, (0.48, 0.41, 1.532), (0.70, 0.49, 1.57))
        lp.add(box("black_metal", lo, hi))
        lo, hi = mirror_x(s, (0.58, 0.42, 1.566), (0.69, 0.48, 1.578))
        lp.add(box("lamp_red", lo, hi))
        lo, hi = mirror_x(s, (0.49, 0.42, 1.566), (0.57, 0.48, 1.578))
        lp.add(box("lamp_amber", lo, hi))

    # -- the A-frame drawbar --
    db = P("drawbar", "part", "Drawbar", pivot=(0, 0.55, -2.2), fixing="bolts", mass=28,
           bolts=[(s * 0.53, 0.56, -1.552) for s in (-1, 1)] + [(s * 0.53, 0.52, -1.552) for s in (-1, 1)],
           under=["hitch", "jockey"])
    for s in (-1, 1):
        db.add(beam("paint_frame", (s * 0.53, 0.56, -1.552), (s * 0.045, 0.535, -2.70), 0.05, 0.07))
        db.add(box("paint_frame", (s * 0.53 - 0.04, 0.515, -1.565), (s * 0.53 + 0.04, 0.605, -1.552)))
    db.add(beam("paint_frame", (-0.33, 0.552, -2.03), (0.33, 0.552, -2.03), 0.045, 0.045))
    db.add(box("paint_frame", (-0.075, 0.50, -2.782), (0.075, 0.566, -2.62)))

    # -- the ball coupling's head, on the drawbar's nose --
    hz = BALL[2]
    hc = P("hitch", "part", "Ball coupling", pivot=BALL, fixing="bolts", mass=5,
           bolts=[(x, 0.57, z) for x in (-0.03, 0.03) for z in (-2.70, -2.76)], on=["drawbar"],
           grip=(0, 0.60, -2.90))
    hc.add(beam("paint_frame", (0, 0.525, -2.62), (0, 0.522, -3.01), 0.09, 0.085, w1=0.07, h1=0.07))
    hc.add(turned("black_metal", (0, 0.454, hz), (0, 1, 0), [(0, 0), (0, 0.036), (0.03, 0.036), (0.03, 0)], n=16))
    hc.add(beam("raw_steel", (0, 0.570, -2.80), (0, 0.60, -3.00), 0.02, 0.012))
    hc.add(box("black_metal", (-0.018, 0.592, -3.03), (0.018, 0.618, -2.99)))

    # -- the jockey wheel: clamp, tube, fork, small wheel, winding handle --
    jx, jz = JOCKEY
    # (Its clamp's one bolt, on her right of the clamp: a spanner takes it off, not a hand at her drawbar.)
    jk = P("jockey", "part", "Jockey wheel", pivot=(jx, 0.55, jz), fixing="bolts", mass=7,
           bolts=[(jx + 0.04, 0.545, jz)], grip=(jx, 0.74, jz), on=["drawbar"])
    jk.add(box("black_metal", (jx - 0.07, 0.50, jz - 0.04), (jx + 0.04, 0.585, jz + 0.04)))
    jk.add(rod("paint_frame", (jx, 0.14, jz), (jx, 0.73, jz), 0.028, n=12))
    jk.add(beam("raw_steel", (jx, 0.735, jz), (jx + 0.10, 0.735, jz), 0.015, 0.015))
    jk.add(rod("black_metal", (jx + 0.10, 0.735, jz), (jx + 0.10, 0.79, jz), 0.012, n=8))
    for e in (-1, 1):
        jk.add(box("paint_frame", (jx + e * 0.032 - 0.004, 0.07, jz - 0.02), (jx + e * 0.032 + 0.004, 0.15, jz + 0.02)))
    jk.add(turned("rubber", (jx, 0.08, jz), (1, 0, 0), [(-0.024, 0.035), (-0.024, 0.07), (-0.015, 0.08),
                                                         (0.015, 0.08), (0.024, 0.07), (0.024, 0.035)], n=20))
    jk.add(turned("black_metal", (jx, 0.08, jz), (1, 0, 0), [(-0.026, 0.0), (-0.026, 0.036), (0.026, 0.036), (0.026, 0.0)], n=12))
    return parts


# ---------------------------------------------------------------------------------------------
# Z-fighting: every pair of same-facing faces of different pieces on one plane that overlap.

def face_poly(piece, f):
    return [piece.verts[i] for i in f]


def face_normal(pts):
    n = (0.0, 0.0, 0.0)
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        n = add(n, ((a[1] - b[1]) * (a[2] + b[2]), (a[2] - b[2]) * (a[0] + b[0]), (a[0] - b[0]) * (a[1] + b[1])))
    return n


def clip(subject, clipper):
    """Sutherland-Hodgman, both convex, anticlockwise in 2D."""
    out = subject
    for i in range(len(clipper)):
        a, b = clipper[i], clipper[(i + 1) % len(clipper)]
        inp, out = out, []
        if not inp:
            break
        side_ = lambda p: (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
        for j in range(len(inp)):
            p, q = inp[j], inp[(j + 1) % len(inp)]
            sp, sq = side_(p), side_(q)
            if sp >= 0:
                out.append(p)
            if (sp >= 0) != (sq >= 0):
                t = sp / (sp - sq)
                out.append((p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])))
    return out


def area2(poly):
    return 0.5 * sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))


def z_fighting(parts, min_area=1e-4, tol=5e-4):
    faces = []
    for pi, part in enumerate(parts):
        for ki, piece in enumerate(part.pieces):
            for f in piece.faces:
                pts = face_poly(piece, f)
                n = face_normal(pts)
                a = length(n) / 2
                if a < min_area:
                    continue
                n = norm(n)
                faces.append(((pi, ki), n, dot(n, pts[0]), pts, a))
    bins = {}
    for i, (_, n, d, _, _) in enumerate(faces):
        key = (round(n[0], 2), round(n[1], 2), round(n[2], 2), round(d / tol))
        bins.setdefault(key, []).append(i)
    found = []
    for key, idx in bins.items():
        cand = list(idx)
        for dd in (-1, 1):
            cand_other = bins.get((key[0], key[1], key[2], key[3] + dd), [])
            cand += [j for j in cand_other if j > max(idx)]
        for a_ in range(len(idx)):
            i = idx[a_]
            for j in cand:
                if j <= i:
                    continue
                (pa, n1, d1, p1, _), (pb, n2, d2, p2, _) = faces[i], faces[j]
                if pa == pb or dot(n1, n2) < 0.9995 or abs(d1 - d2) > tol:
                    continue
                ax = max(range(3), key=lambda k: abs(n1[k]))
                u, v = [k for k in range(3) if k != ax]
                flip = n1[ax] < 0
                pr = lambda pts: [(p[u], p[v]) if not flip else (p[v], p[u]) for p in pts]
                A, B = pr(p1), pr(p2)
                if area2(A) < 0: A = A[::-1]
                if area2(B) < 0: B = B[::-1]
                ov = clip(A, B)
                if len(ov) >= 3:
                    ar = abs(area2(ov)) / abs(n1[ax])
                    if ar >= min_area:
                        found.append((parts[pa[0]].id, pa[1], parts[pb[0]].id, pb[1], ar, p1[0]))
    return found


# ---------------------------------------------------------------------------------------------
# Into Blender, and out as glTF.

def to_blender(p):
    # design (x right, y up, z back) -> glTF (-x, y, -z) -> Blender (x, -z, y) of glTF = (-x, z, y) of design
    return (-p[0], p[2], p[1])


def to_gltf(p):
    return [round(-p[0], 4), round(p[1], 4), round(-p[2], 4)]


def to_ue(p):
    g = to_gltf(p)
    return [round(g[2] * 100, 4), round(-g[0] * 100, 4), round(g[1] * 100, 4)]


def material(tag):
    m = bpy.data.materials.get(tag)
    if m:
        return m
    finish, paintable, col, metal, rough = TAGS[tag]
    m = bpy.data.materials.new(tag)
    if not m.node_tree:
        m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (col[0], col[1], col[2], 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    return m


def make_object(part, offset):
    """One Blender object for a part, its origin at its pivot (design `offset` taken off)."""
    verts, faces, tags, smooth, cols, uvs = [], [], [], [], [], []
    tag_list = sorted({pc.tag for pc in part.pieces})
    for pc in part.pieces:
        base = len(verts)
        verts += [to_blender(sub(v, offset)) for v in pc.verts]
        for f in pc.faces:
            faces.append([base + i for i in f])
            tags.append(tag_list.index(pc.tag))
            smooth.append(pc.smooth)
            pts = [pc.verts[i] for i in f]
            n = norm(face_normal(pts))
            c = mul(add(pts[0], pts[len(pts) // 2]), 0.5)
            shade = 1.0
            if pc.shade is not None:
                shade = pc.shade
            elif inside_box(add(c, mul(n, 0.012))) and inside_box(sub(c, mul(n, 0.003))):
                shade = INSIDE_SHADE
            cols.append(shade)
            # Box UVs, 1 m a unit, on the face's main axis (design frame, so neighbours tile on).
            ax = max(range(3), key=lambda k: abs(n[k]))
            uu, vv = [k for k in range(3) if k != ax]
            uvs.append([(p[uu], p[vv]) for p in pts])
    me = bpy.data.meshes.new(part.id)
    me.from_pydata(verts, [], faces)
    me.update()
    for t in tag_list:
        me.materials.append(material(t))
    me.polygons.foreach_set("material_index", tags)
    me.polygons.foreach_set("use_smooth", smooth)
    me.uv_layers.new(name="UVMap")
    me.color_attributes.new(name="Col", type="BYTE_COLOR", domain="CORNER")
    # (Fetched again after both are made: adding a layer moves the others' data.)
    uv = me.uv_layers["UVMap"]
    ca = me.color_attributes["Col"]
    flat_uv, flat_col = [], []
    for pi_, poly in enumerate(me.polygons):
        for k in range(poly.loop_total):
            flat_uv += uvs[pi_][k]
            s = cols[pi_]
            flat_col += (s, s, s, 1.0)
    uv.data.foreach_set("uv", flat_uv)
    ca.data.foreach_set("color", flat_col)
    me.color_attributes.active_color = ca
    me.validate()
    ob = bpy.data.objects.new(part.id, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def export(objs, path):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    kw = dict(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=True,
              export_materials="EXPORT", export_texcoords=True, export_normals=True, export_cameras=False,
              export_lights=False, export_extras=False)
    try:
        bpy.ops.export_scene.gltf(export_vertex_color="ACTIVE", **kw)
    except TypeError:  # (older Blender: export_colors)
        bpy.ops.export_scene.gltf(export_colors=True, **kw)


def bounds(part):
    pts = [to_gltf(v) for pc in part.pieces for v in pc.verts]
    return {"min": [round(min(p[k] for p in pts), 4) for k in range(3)], "max": [round(max(p[k] for p in pts), 4) for k in range(3)]}


def triangles(part):
    return sum(len(f) - 2 for pc in part.pieces for f in pc.faces)


def local_gltf(part, p):
    """A design-frame point as an offset from the part's pivot, in glTF axes (the part's own frame)."""
    return [round(v, 4) for v in to_gltf(sub(p, part.pivot))]


def surfaces(part):
    out = []
    for t in sorted({pc.tag for pc in part.pieces}):
        finish, paintable, col, metal, rough = TAGS[t]
        out.append({"tag": t, "finish": finish, "paintable": paintable, "color": list(col), "metallic": metal, "roughness": rough})
    return out


def entry(part):
    e = {"id": part.id, "group": part.group, "label": part.label, "file": "parts/%s.glb" % part.id,
         "triangles": triangles(part), "pivot": to_gltf(part.pivot), "pivotUE": to_ue(part.pivot),
         "bounds": bounds(part), "surfaces": surfaces(part)}
    if part.group == "part":
        i = part.info
        e.update({"fixing": i.get("fixing", "bolts"), "drawn": i.get("drawn", "body"), "mass": i.get("mass", 0),
                  "grip": local_gltf(part, i["grip"]) if "grip" in i else [0, 0, 0],
                  "bolts": [local_gltf(part, b) for b in i.get("bolts", [])],
                  "on": i.get("on", []), "under": i.get("under", []), "open": False, "addon": False})
        if "hinge" in i:
            e["hinge"] = i["hinge"]
        if "side" in i:
            e["side"] = i["side"]
        if "wheel" in i:
            e["wheel"] = i["wheel"]
    return e


def render(path, objs):
    """A look at her from behind and to one side, for the record (Cycles on the CPU)."""
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 48
    sc.render.resolution_x, sc.render.resolution_y = 1600, 1000
    sc.render.filepath = path
    world = bpy.data.worlds.new("sky")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.70, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.8
    sc.world = world
    ground = bpy.data.meshes.new("ground")
    ground.from_pydata([(-20, -20, 0), (20, -20, 0), (20, 20, 0), (-20, 20, 0)], [], [(0, 1, 2, 3)])
    g = bpy.data.objects.new("ground", ground)
    gm = bpy.data.materials.new("groundmat")
    gm.use_nodes = True
    gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.20, 0.22, 0.15, 1)
    ground.materials.append(gm)
    sc.collection.objects.link(g)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.5
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(35))
    sc.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = 40
    sc.collection.objects.link(cam)
    sc.camera = cam
    # Two looks (Blender frame: design (-x, z, y)): from behind and to her right with her doors
    # open, then from ahead and to her left at the coupling and jockey wheel.
    def shot(loc, target, suffix):
        cam.location = loc
        d = sub(target, loc)
        cam.rotation_euler = (math.atan2(math.hypot(d[0], d[1]), -d[2]), 0, math.atan2(d[1], d[0]) - math.pi / 2)
        sc.render.filepath = path.replace(".png", suffix + ".png")
        bpy.ops.render.render(write_still=True)

    shot((-4.6, 5.2, 2.6), (0, -0.6, 1.0), "_rear")
    for pid in ("doorL", "doorR"):
        o = bpy.data.objects[pid]
        deg = -110 if pid == "doorL" else 110
        # (The hinge axis is glTF +y, which is Blender +z.)
        o.rotation_euler = (0, 0, math.radians(deg))
    shot((-3.6, 5.6, 2.2), (0, 0.6, 0.9), "_open")
    for pid in ("doorL", "doorR"):
        bpy.data.objects[pid].rotation_euler = (0, 0, 0)
    shot((3.2, -6.2, 1.9), (0, -2.0, 0.7), "_front")


def main(argv):
    render_to = None
    if "--render" in argv:
        render_to = argv[argv.index("--render") + 1]
    parts = build()
    fights = z_fighting(parts)
    for f in fights:
        print("z-fighting: %s piece %d with %s piece %d, %.2f cm2 near %s" % (f[0], f[1], f[2], f[3], f[4] * 1e4, tuple(round(c, 3) for c in f[5])))
    if fights:
        print("FAILED: %d faces would z-fight" % len(fights))
        sys.exit(1)

    bpy.ops.wm.read_factory_settings(use_empty=True)
    os.makedirs(os.path.join(OUT, "parts"), exist_ok=True)
    objs = {}
    for p in parts:
        ob = make_object(p, p.pivot)
        objs[p.id] = ob
        export([ob], os.path.join(OUT, "parts", p.id + ".glb"))
    # The assembled look-at mesh: every part at its pivot.
    for p in parts:
        objs[p.id].location = to_blender(p.pivot)
    export(list(objs.values()), os.path.join(OUT, KIND + "_assembled.glb"))

    mass = round(sum(p.info.get("mass", 0) for p in parts if p.group == "part"))
    wheels = [to_gltf((s * HT, R, az)) for az in AXZ for s in (-1, 1)]
    manifest = {
        "kind": KIND,
        "name": NAME,
        "source": "Dead Iron UE, Tools/vehicles/blender/box_trailer.py (made in Blender from a script; an original design)",
        "frame": "glTF: metres, y up, x left, z forward (the vehicle faces +z). Origin on the ground midway between the axles. pivotUE is the same point in Unreal (cm, x forward, y right, z up).",
        "wheels": wheels,
        "wheelRadius": R,
        "wheelWidth": TW,
        "mass": 600,
        "partsMass": mass,
        "hitch": {"ball": to_gltf(BALL), "jockey": to_gltf((JOCKEY[0], 0.0, JOCKEY[1]))},
        "load": {"floor": FLOOR_TOP, "inside": [round(2 * BOX_X, 3), round(TOP - FLOOR_TOP, 3), round(2 * BOX_Z, 3)],
                 "doors": ["doorL", "doorR"]},
        "triangles": sum(triangles(p) for p in parts),
        "zFighting": {"found": len(fights), "foundArea": 0, "afterFix": 0, "afterFixArea": 0},
        "parts": [entry(p) for p in parts],
    }
    with open(os.path.join(OUT, "vehicle.json"), "w") as f:
        json.dump(manifest, f, indent=1)
        f.write("\n")
    # Listed in the vehicles' index with the others (export_vehicles.py lists every kind folder it finds
    # with a vehicle.json, so a later export keeps her).
    index_path = os.path.join(os.path.dirname(OUT), "index.json")
    if os.path.isfile(index_path):
        index = json.load(open(index_path))
        index["kinds"]["boxtrailer"] = {"name": manifest["name"], "manifest": "boxtrailer/vehicle.json",
                                        "assembled": "boxtrailer/boxtrailer_assembled.glb", "parts": len(manifest["parts"]),
                                        "triangles": manifest["triangles"], "zFighting": manifest["zFighting"]}
        index["kinds"] = dict(sorted(index["kinds"].items()))
        with open(index_path, "w") as f:
            json.dump(index, f, indent=1)
            f.write("\n")
    print("boxtrailer: %d parts, %d triangles, parts %d kg, no z-fighting" % (len(parts), manifest["triangles"], mass))
    if render_to:
        render(os.path.abspath(render_to), list(objs.values()))


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)

"""The Lochaber Scout rebuilt in Blender (the vehicle rebuild's pilot, stage B1; Docs/ScoutRebuild.md).

Its body, cab and fittings are made here from script, part by part, each to the place, pivot and outline of
the part it replaces (Data/Vehicles/scout/vehicle.json), in the raw industrial style: flat plate, folded sheet,
box and channel section, hard chamfered edges, rivets, bolts and weld seams; round only where the real thing is
round. Its roof is back at Dead Iron's height (it was raised 18 cm for the player in #271, raise_cab.py); the
seat is lowered and the player made smaller to fit under it (Docs/Avatar.md).

    python3 Tools/vehicles/rebuild/blender/scout.py [--render DIR]     (the `bpy` module from pip, 4.2+)
    blender -b --python Tools/vehicles/rebuild/blender/scout.py -- [--render DIR]
    python3 Tools/vehicles/rebuild/scout_roof.py     (then: the roof's upgrades, points, changes, vehicle.json)

Writes Data/Vehicles/scout/parts/<partId>.glb (origin at the part's pivot, glTF frame: x left, y up,
z forward, one material per surface tag named as the tag). --render DIR also saves the whole truck as a
.blend there for pictures.
"""
import json
import math
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
import bmesh  # noqa: E402
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_shapes as kit  # noqa: E402
import kit_running as kr  # noqa: E402
import kit_refine as kf  # noqa: E402
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from scout_adds import BODY_ADDS  # noqa: E402
from kit_shapes import Part  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
OLD = os.path.join(ROOT, "Data", "Vehicles", "scout", "vehicle.json")
OUT = os.path.join(ROOT, "Data", "Vehicles", "scout")

RAISE_CUT, RAISE_UP = 1.55, 0.18   # what raise_cab.py did to her (undone here)

OLDV = json.load(open(OLD))
PARTS = {p["id"]: p for p in OLDV["parts"]}


def tags(pid):
    base = [s["tag"] for s in PARTS[pid]["surfaces"]]
    return base + [t for t in BODY_ADDS.get(pid, []) if t not in base]


def pivot(pid):
    """The part's pivot: kept as it is (the lock, Docs/VehicleRebuild.md), the roof's too; the roof's mesh is
    built at its original height, 18 cm under the pivot raise_cab.py moved."""
    return list(PARTS[pid]["pivot"])


def mirror_x(fn):
    """Build the left part with fn(part, s) where s = +1 for the left, -1 for the right."""
    def both(left, right):
        out = []
        for pid, s in ((left, 1.0), (right, -1.0)):
            P = Part(pid, pivot(pid), tags(pid))
            fn(P, s)
            out.append(P)
        return out
    return both


# ---------------------------------------------------------------------------------------------------------
# Roof: a pressed steel panel, flat top with transverse stiffening ribs, chamfered all round (flat facets,
# no curves), a skirt down to the cab's top rails, a drip rail, rivets along its seam, and the two box-section
# hoops over it (Dead Iron's paint_frame bars at the B and C pillars) on foot plates bolted to the gutters.
# ---------------------------------------------------------------------------------------------------------
def slab(P, quad, n, t, tag, bevel=0.0):
    """A plate of thickness t behind the face quad (points) along -n."""
    n = Vector(n).normalized()
    pts = [Vector(q) for q in quad] + [Vector(q) - n * t for q in quad]
    return P.hull(pts, tag, bevel)


def build_roof():
    P = Part("roof", pivot("roof"), tags("roof"))
    T = 0.0025
    top, ch, skirt = 1.95, 1.915, 1.80
    xi, xo = 0.765, 0.80
    zf_i, zf_o, zb_i, zb_o = 0.495, 0.53, -1.775, -1.81
    # Top sheet and its four chamfer facets and corner facets.
    slab(P, [(-xi, top, zb_i), (xi, top, zb_i), (xi, top, zf_i), (-xi, top, zf_i)], (0, 1, 0), T, "paint")
    for s in (1, -1):
        slab(P, [(s * xi, top, zb_i), (s * xi, top, zf_i), (s * xo, ch, zf_i), (s * xo, ch, zb_i)], (s, 1, 0), T, "paint")
    slab(P, [(-xi, top, zf_i), (xi, top, zf_i), (xi, ch, zf_o), (-xi, ch, zf_o)], (0, 1, 1), T, "paint")
    slab(P, [(-xi, top, zb_i), (xi, top, zb_i), (xi, ch, zb_o), (-xi, ch, zb_o)], (0, 1, -1), T, "paint")
    for sx in (1, -1):
        for (zi, zo, sz) in ((zf_i, zf_o, 1), (zb_i, zb_o, -1)):
            P.hull([(sx * xi, top, zi), (sx * xo, ch, zi), (sx * xi, ch, zo), (sx * xo, ch, zo),
                    (sx * xi, top - T, zi - sz * T), (sx * (xo - T), ch - T, zi), (sx * xi, ch - T, zo - sz * T), (sx * (xo - T), ch - T, zo - sz * T)], "paint", 0.0)
    # Skirts down to the cab's top rails, with a pressed step at the drip line.
    for s in (1, -1):
        slab(P, [(s * xo, ch, zb_o), (s * xo, ch, zf_o), (s * xo, skirt, zf_o), (s * xo, skirt, zb_o)], (s, 0, 0), T, "paint")
    for (z, s) in ((zf_o, 1), (zb_o, -1)):
        slab(P, [(-xo, ch, z), (xo, ch, z), (xo, skirt, z), (-xo, skirt, z)], (0, 0, s), T, "paint")
    # Drip rail: an L strip round the sides and front, with its lip turned up.
    for s in (1, -1):
        P.box((s * xo, 1.828, zb_o), (s * (xo + 0.014), 1.831, zf_o), "paint", 0.0008)
        P.box((s * (xo + 0.011), 1.831, zb_o), (s * (xo + 0.014), 1.843, zf_o), "paint", 0.0008)
    P.box((-xo, 1.828, zf_o), (xo, 1.831, zf_o + 0.014), "paint", 0.0008)
    P.box((-xo, 1.831, zf_o + 0.011), (xo, 1.843, zf_o + 0.014), "paint", 0.0008)
    # Transverse ribs pressed up in the top (flat-topped, sloped sides).
    for z in (-1.56, -1.05, -0.62, -0.30, 0.25):
        P.prism([(z - 0.026, top - 0.001), (z - 0.016, top + 0.0055), (z + 0.016, top + 0.0055), (z + 0.026, top - 0.001)], "x", -0.70, 0.70, "paint", 0.0008)
    # Rivets along the skirt's foot and along the front and back.
    for s in (1, -1):
        P.rivets((s * (xo + 0.0005), 1.812, zb_o + 0.03), (s * (xo + 0.0005), 1.812, zf_o - 0.03), 0.075, (s, 0, 0), "paint")
    P.rivets((-xo + 0.03, 1.812, zf_o + 0.0005), (xo - 0.03, 1.812, zf_o + 0.0005), 0.075, (0, 0, 1), "paint")
    P.rivets((-xo + 0.03, 1.812, zb_o - 0.0005), (xo - 0.03, 1.812, zb_o - 0.0005), 0.075, (0, 0, -1), "paint")
    # The two hoops: 40 x 25 box section over the top, chamfered corners, legs on bolted feet at the gutters.
    for zc in (0.0, -1.25):
        w = 0.024
        P.box((-0.776, top + 0.0005, zc - w), (0.776, top + 0.026, zc + w), "paint_frame")
        for s in (1, -1):
            P.beam((s * 0.770, top + 0.013, zc), (s * 0.812, top - 0.03, zc), 0.026, 0.048, "paint_frame", up=(0, 0, 1))
            P.box((s * 0.801, 1.815, zc - w), (s * 0.821, top - 0.026, zc + w), "paint_frame")
            P.box((s * 0.798, 1.808, zc - 0.034), (s * 0.824, 1.815, zc + 0.034), "paint_frame", 0.001)
            for dz in (-0.022, 0.022):
                P.bolt((s * 0.811, 1.815, zc + dz), (0, 1, 0), "paint_frame", s=0.011, h=0.005, stud=0)
            P.weld((s * 0.801, 1.8155, zc - w), (s * 0.821, 1.8155, zc - w), "paint_frame", w=0.005, h=0.0025, n=(0, 1, -1))
            P.weld((s * 0.801, 1.8155, zc + w), (s * 0.821, 1.8155, zc + w), "paint_frame", w=0.005, h=0.0025, n=(0, 1, 1))
        for x in (-0.6, -0.3, 0.0, 0.3, 0.6):
            P.bolt((x, top + 0.026, zc), (0, 1, 0), "paint_frame", s=0.012, h=0.005, stud=0)
    # Inside: two roof bows under the skin (painted), clear of the driver's head.
    for zc in (-0.02, -1.25):
        P.box((-0.79, top - 0.034, zc - 0.012), (0.79, top - T, zc + 0.012), "paint")
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Body sides: the rear tub's outer skin with a faceted wheel arch (flat-topped, 45 degree corners), its arch
# edge folded in, a swage line, the belt capping, pillars and rails round the side windows (two panes with a
# divider), the gutter, sills as channel, rivet lines at every seam, and the rear lamps on a bolted bracket.
# ---------------------------------------------------------------------------------------------------------
def build_side(P, s):
    X = lambda x: s * x  # noqa: E731
    sk0, sk1 = 0.831, 0.834
    za, zb = -1.54, -0.74      # arch ends
    arch = [(za, 0.86), (za + 0.2, 1.06), (zb - 0.2, 1.06), (zb, 0.86)]
    # Outer skin: behind the arch, over it, in front of it (to the B post).
    P.prism([(-1.797, 0.603), (za, 0.603), (za, 1.235), (-1.797, 1.235)], "x", X(sk0), X(sk1), "paint", 0.0012)
    P.prism([(za, 1.235), (za, 0.86), (za + 0.2, 1.06), (zb - 0.2, 1.06), (zb, 0.86), (zb, 1.235)], "x", X(sk0), X(sk1), "paint", 0.0012)
    P.prism([(zb, 0.60), (-0.42, 0.60), (-0.42, 1.235), (zb, 1.235)], "x", X(sk0), X(sk1), "paint", 0.0012)
    # Arch edge folded inward (45 mm return) and the arch's inner liner.
    pts = [(za, 0.603)] + arch + [(zb, 0.60)]
    for (z0, y0), (z1, y1) in zip(pts[:-1], pts[1:]):
        d = Vector((0, y1 - y0, z1 - z0)).normalized()
        nrm = Vector((0, d.z, -d.y))   # into the arch opening's material side
        P.hull([(X(sk1), y0, z0), (X(sk1), y1, z1), (X(0.79), y0, z0), (X(0.79), y1, z1),
                (X(sk1), y0 + nrm.y * 0.002, z0 + nrm.z * 0.002), (X(sk1), y1 + nrm.y * 0.002, z1 + nrm.z * 0.002),
                (X(0.79), y0 + nrm.y * 0.002, z0 + nrm.z * 0.002), (X(0.79), y1 + nrm.y * 0.002, z1 + nrm.z * 0.002)], "paint", 0.0)
    # Bottom edges and top edge folded in (sheet returns, seen from underneath and inside).
    P.box((X(0.79), 0.603, -1.797), (X(sk1), 0.606, za), "paint", 0.0)
    P.box((X(0.79), 0.600, zb), (X(sk1), 0.603, -0.42), "paint", 0.0)
    # Swage line along the side, pressed out 4 mm.
    for (z0, z1) in ((-1.79, za - 0.004), (zb + 0.004, -0.426)):
        P.hull([(X(sk1), 0.998, z0), (X(sk1 + 0.004), 1.004, z0), (X(sk1 + 0.004), 1.020, z0), (X(sk1), 1.026, z0),
                (X(sk1), 0.998, z1), (X(sk1 + 0.004), 1.004, z1), (X(sk1 + 0.004), 1.020, z1), (X(sk1), 1.026, z1)], "paint", 0.0)
    # Belt capping: a top-hat strip along the waist, riveted.
    P.box((X(0.775), 1.228, -1.795), (X(0.812), 1.252, -0.424), "paint", 0.002)
    P.rivets((X(0.795), 1.252, -1.77), (X(0.795), 1.252, -0.45), 0.09, (0, 1, 0), "paint", r=0.004)
    P.rivets((X(0.8125), 1.240, -1.77), (X(0.8125), 1.240, -0.45), 0.09, (s, 0, 0), "paint", r=0.004)
    # Sills: channel section, open side in, with drain slots implied by gaps (two lengths).
    for (z0, z1) in ((-0.74, 0.70), (-1.797, -1.54)):
        P.box((X(0.725), 0.555, z0), (X(0.775), 0.559, z1), "paint", 0.001)
        P.box((X(0.771), 0.555, z0), (X(0.775), 0.600, z1), "paint", 0.001)
        P.box((X(0.725), 0.596, z0), (X(0.775), 0.600, z1), "paint", 0.001)
        for z in [z0 + 0.04 + i * 0.12 for i in range(int((z1 - z0 - 0.06) / 0.12) + 1)]:
            P.bolt((X(0.775), 0.578, z), (s, 0, 0), "paint", s=0.011, h=0.005, stud=0)
    # Front (hinge) post: box section to the scuttle, carrying the door's hinges and the mirror's foot.
    P.box((X(0.764), 0.60, 0.46), (X(0.833), 1.235, 0.50), "paint")
    P.box((X(0.78), 1.235, 0.46), (X(0.799), 1.36, 0.50), "paint")
    P.weld((X(0.78), 1.236, 0.46), (X(0.78), 1.236, 0.50), "paint", w=0.005, h=0.002, n=(-s, 1, 0))
    # B and C pillars, window rails, the top rail and the gutter.
    P.box((X(0.772), 1.242, -0.50), (X(0.788), 1.796, -0.42), "paint")
    P.box((X(0.772), 1.244, -1.797), (X(0.788), 1.796, -1.68), "paint")
    P.box((X(0.770), 1.24, -1.795), (X(0.790), 1.307, -0.422), "paint")
    P.box((X(0.770), 1.72, -1.795), (X(0.790), 1.798, 0.50), "paint")
    P.box((X(0.790), 1.788, -1.808), (X(0.800), 1.808, 0.48), "paint", 0.001)
    P.box((X(0.800), 1.788, -1.808), (X(0.825), 1.792, 0.48), "paint", 0.001)
    P.box((X(0.821), 1.792, -1.808), (X(0.825), 1.800, 0.48), "paint", 0.001)
    # Window divider and the glass: two panes, 4 mm, in the rails.
    P.box((X(0.774), 1.307, -1.105), (X(0.786), 1.72, -1.075), "paint")
    for (z0, z1) in ((-1.68, -1.105), (-1.075, -0.50)):
        P.box((X(0.778), 1.307, z0), (X(0.782), 1.72, z1), "glass", 0.0005)
        for (q0, q1) in (((1.307, z0), (1.314, z1)), ((1.713, z0), (1.72, z1)), ((1.314, z0), (1.713, z0 + 0.007)), ((1.314, z1 - 0.007), (1.713, z1))):
            P.box((X(0.776), q0[0], q0[1]), (X(0.7915), q1[0], q1[1]), "rubber", 0.0008)        # the seal round the pane
    # Rivet lines: pillar seams and the corners.
    for z in (-1.79, -1.70, -0.49, -0.43):
        P.rivets((X(sk1 + 0.0003), 0.63, z), (X(sk1 + 0.0003), 1.21, z), 0.065, (s, 0, 0), "paint")
    for z in (-1.74, -0.46):
        P.rivets((X(0.7883), 1.33, z), (X(0.7883), 1.70, z), 0.08, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(0.7903), 1.76, -1.78), (X(0.7903), 1.76, 0.48), 0.09, (s, 0, 0), "paint", r=0.0038)
    # Rear corner: a lamp bracket plate bolted to the tub's rear edge, the two round lamps on it.
    P.box((X(0.70), 0.90, -1.810), (X(0.834), 1.16, -1.8025), "paint", 0.0012)
    P.box((X(0.826), 0.90, -1.8025), (X(0.834), 1.16, -1.797), "paint", 0.0008)
    for y in (0.915, 1.145):
        P.bolt((X(0.815), y, -1.810), (0, 0, -1), "paint", s=0.011, h=0.005, stud=0)
    for (y, t) in ((0.98, "lamp_red"), (1.08, "lamp_amber")):
        P.cyl((X(0.70), y, -1.811), (0, 0, -1), 0.038, 0.003, "rubber", n=32, bevel=0.0008)                    # gasket
        P.cyl((X(0.70), y, -1.8135), (0, 0, -1), 0.034, 0.008, "chrome", n=32, bevel=0.0015)
        P.cyl((X(0.70), y, -1.8215), (0, 0, -1), 0.030, 0.0055, t, n=24, bevel=0.0012)
        for k in range(5):
            P.box((X(0.70) - 0.022, y - 0.022 + k * 0.011, -1.8272), (X(0.70) + 0.022, y - 0.019 + k * 0.011, -1.8268), t, 0.0)


# ---------------------------------------------------------------------------------------------------------
# Doors: a box door (outer skin, folded rim, inner panel with a canvas trim card), a window frame of folded
# section with two sliding panes in their channels, two hinges (leaves, knuckles and pin) bolted to the post,
# the pull handle with its lock, the inside pull bar.
# ---------------------------------------------------------------------------------------------------------
def build_door(P, s):
    X = lambda x: s * x  # noqa: E731
    z0, z1 = -0.412, 0.452
    # Lower box: outer skin, rim, inner panel.
    P.box((X(0.829), 0.61, z0), (X(0.833), 1.235, z1), "paint", 0.0015)
    P.box((X(0.768), 0.61, z0), (X(0.829), 0.614, z1), "paint", 0.001)
    P.box((X(0.768), 1.231, z0), (X(0.829), 1.235, z1), "paint", 0.001)
    P.box((X(0.768), 0.614, z0), (X(0.829), 1.231, z0 + 0.004), "paint", 0.001)
    P.box((X(0.768), 0.614, z1 - 0.004), (X(0.829), 1.231, z1), "paint", 0.001)
    P.box((X(0.768), 0.614, z0 + 0.004), (X(0.772), 1.231, z1 - 0.004), "paint", 0.001)
    # Two pressed horizontal stiffening ribs on the skin.
    for y in (0.80, 1.06):
        P.hull([(X(0.833), y - 0.018, z0 + 0.04), (X(0.836), y - 0.012, z0 + 0.04), (X(0.836), y + 0.012, z0 + 0.04), (X(0.833), y + 0.018, z0 + 0.04),
                (X(0.833), y - 0.018, z1 - 0.04), (X(0.836), y - 0.012, z1 - 0.04), (X(0.836), y + 0.012, z1 - 0.04), (X(0.833), y + 0.018, z1 - 0.04)], "paint", 0.0)
    # Trim card inside (canvas over board) with its edge studs.
    P.box((X(0.765), 0.72, -0.362), (X(0.768), 1.18, 0.402), "canvas", 0.002)
    for (y, z) in ((0.74, -0.34), (0.74, 0.38), (1.16, -0.34), (1.16, 0.38), (0.74, 0.02), (1.16, 0.02)):
        P.cyl((X(0.7645), y, z), (-s, 0, 0), 0.006, 0.002, "raw_steel", n=10, bevel=0.0005)
    # Waist capping.
    P.box((X(0.775), 1.23, -0.41), (X(0.81), 1.252, 0.45), "paint", 0.002)
    P.rivets((X(0.7925), 1.252, -0.39), (X(0.7925), 1.252, 0.43), 0.1, (0, 1, 0), "paint", r=0.0038)
    # Window frame: posts, the centre post and the top rail, with the glass channels as folded section.
    P.box((X(0.772), 1.24, 0.412), (X(0.793), 1.713, 0.452), "paint")
    P.box((X(0.772), 1.24, -0.412), (X(0.793), 1.713, -0.372), "paint")
    P.box((X(0.772), 1.24, 0.005), (X(0.793), 1.713, 0.035), "paint")
    P.box((X(0.770), 1.675, -0.41), (X(0.795), 1.715, 0.45), "paint")
    for (zz0, zz1) in ((-0.372, 0.005), (0.035, 0.412)):
        P.box((X(0.776), 1.252, zz0), (X(0.792), 1.258, zz1), "paint_frame", 0.0008)
        P.box((X(0.776), 1.669, zz0), (X(0.792), 1.675, zz1), "paint_frame", 0.0008)
    # The panes: both in the back half (the front slid back over the rear: the opening Dead Iron drew).
    P.box((X(0.786), 1.258, -0.372), (X(0.790), 1.669, 0.02), "glass", 0.0005)
    P.box((X(0.778), 1.258, -0.36), (X(0.782), 1.669, 0.005), "glass", 0.0005)
    P.box((X(0.776), 1.40, 0.0), (X(0.792), 1.43, 0.022), "raw_steel", 0.001)   # catch on the slider
    # Hinges: leaf on the door, leaf on the post, the knuckles (round) and pin.
    for (y0, y1) in ((0.84, 0.90), (1.12, 1.18)):
        P.box((X(0.830), y0, 0.402), (X(0.836), y1, 0.47), "raw_steel", 0.001)
        P.box((X(0.836), y0, 0.47), (X(0.842), y1, 0.492), "raw_steel", 0.001)
        P.cyl((X(0.8415), (y0 + y1) / 2, 0.486), (0, 1, 0), 0.0075, y1 - y0, "raw_steel", n=12)
        P.cyl((X(0.8415), (y0 + y1) / 2, 0.486), (0, 1, 0), 0.0035, y1 - y0 + 0.012, "raw_steel", n=8)
        for y in (y0 + 0.015, y1 - 0.015):
            P.bolt((X(0.836), y, 0.42), (s, 0, 0), "raw_steel", s=0.010, h=0.004, stud=0, washer=False)
            P.bolt((X(0.836), y, 0.45), (s, 0, 0), "raw_steel", s=0.010, h=0.004, stud=0, washer=False)
    # Outside handle: the escutcheon plate with its four screws, the chrome pull on two feet, and the lock
    # barrel (chrome, its keyhole slot) in its own round plate.
    P.box((X(0.833), 1.095, -0.368), (X(0.836), 1.135, -0.246), "raw_steel", 0.001)
    for (y, z) in ((1.101, -0.362), (1.129, -0.362), (1.101, -0.252), (1.129, -0.252)):
        P.cyl((X(0.8365), y, z), (s, 0, 0), 0.0032, 0.0014, "raw_steel", n=10, bevel=0.0004)
    P.beam((X(0.8475), 1.115, -0.352), (X(0.8475), 1.115, -0.268), 0.014, 0.006, "chrome", up=(s, 0, 0))
    for z in (-0.350, -0.270):
        P.box((X(0.835), 1.108, z - 0.006), (X(0.8485), 1.122, z + 0.006), "chrome", 0.0015)
    P.cyl((X(0.8345), 1.115, -0.225), (s, 0, 0), 0.014, 0.003, "raw_steel", n=20, bevel=0.0006)
    P.cyl((X(0.8375), 1.115, -0.225), (s, 0, 0), 0.009, 0.005, "chrome", n=20, bevel=0.001)
    P.box((X(0.8398), 1.110, -0.2258), (X(0.8405), 1.120, -0.2242), "paint_frame", 0.0)                       # keyhole
    # Rubber round the window: the seal in each opening against the panes, and the draught strip along the waist.
    for (zz0, zz1) in ((-0.372, 0.005), (0.035, 0.412)):
        for (q0, q1) in (((1.258, zz0), (1.264, zz1)), ((1.663, zz0), (1.669, zz1)), ((1.264, zz0), (1.663, zz0 + 0.006)), ((1.264, zz1 - 0.006), (1.663, zz1))):
            P.box((X(0.782), q0[0], q0[1]), (X(0.7945), q1[0], q1[1]), "rubber", 0.0008)
    P.box((X(0.793), 1.252, -0.41), (X(0.797), 1.262, 0.45), "rubber", 0.001)
    # Rubber door seal on the shut face (seen with the door open).
    P.box((X(0.775), 0.62, z0 - 0.003), (X(0.785), 1.225, z0), "rubber", 0.001)
    # Inside pull bar on two posts.
    P.box((X(0.721), 1.091, -0.125), (X(0.739), 1.109, 0.159), "paint_frame", 0.002)
    for z in (-0.107, 0.141):
        P.box((X(0.739), 1.093, z - 0.008), (X(0.765), 1.107, z + 0.008), "paint_frame", 0.001)
    # Rivets round the door skin's edge.
    P.rivets((X(0.8333), 0.63, z0 + 0.012), (X(0.8333), 1.215, z0 + 0.012), 0.07, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(0.8333), 0.63, z1 - 0.012), (X(0.8333), 1.215, z1 - 0.012), 0.07, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(0.8333), 0.625, z0 + 0.03), (X(0.8333), 0.625, z1 - 0.03), 0.07, (s, 0, 0), "paint", r=0.0038)


# ---------------------------------------------------------------------------------------------------------
# Tail door: box door with its glass in a folded frame, three strap hinges on her left edge, the handle and
# latch, and the spare wheel on a bolted carrier (a real tyre with blocks of tread, the rim, the clamp).
# ---------------------------------------------------------------------------------------------------------
def build_tailgate():
    P = Part("tailgate", pivot("tailgate"), tags("tailgate"))
    zo, zi = -1.80, -1.78
    xw = 0.796
    P.box((-xw, 0.60, zo), (xw, 0.604, zi), "paint", 0.001)
    P.box((-xw, 0.604, zo), (xw, 1.24, zo + 0.003), "paint", 0.0012)
    P.box((-xw, 0.604, zi - 0.003), (xw, 1.24, zi), "paint", 0.001)
    for x in (-xw, xw - 0.004):
        P.box((x, 0.604, zo), (x + 0.004, 1.80, zi), "paint", 0.001)
    # Upper frame round the glass, top rail, mid rail.
    P.box((-0.786, 1.24, zo), (0.786, 1.31, zi), "paint")
    P.box((-0.786, 1.72, zo), (0.786, 1.80, zi), "paint")
    for s in (1, -1):
        P.box((s * 0.56, 1.31, zo), (s * 0.786, 1.72, zi), "paint")
    P.box((-0.56, 1.31, -1.792), (0.56, 1.72, -1.788), "glass", 0.0005)
    for (a, b) in (((-0.565, 1.305), (0.565, 1.305)), ((-0.565, 1.725), (0.565, 1.725))):
        P.box((a[0], a[1] - 0.007, -1.804), (b[0], b[1] + 0.007, -1.7875), "rubber", 0.0008)
    for x in (-0.565, 0.565):
        P.box((x - 0.007, 1.305, -1.804), (x + 0.007, 1.725, -1.7875), "rubber", 0.0008)
    # Pressed panels in the lower door and a centre seam.
    P.box((-0.012, 0.60, -1.808), (0.012, 1.24, zo), "paint", 0.001)
    for s in (1, -1):
        P.hull([(s * 0.05, 0.66, zo), (s * 0.74, 0.66, zo), (s * 0.05, 1.19, zo), (s * 0.74, 1.19, zo),
                (s * 0.06, 0.67, zo - 0.004), (s * 0.73, 0.67, zo - 0.004), (s * 0.06, 1.18, zo - 0.004), (s * 0.73, 1.18, zo - 0.004)], "paint", 0.0)
    P.rivets((-0.77, 0.625, zo - 0.0003), (0.77, 0.625, zo - 0.0003), 0.08, (0, 0, -1), "paint", r=0.0038)
    P.rivets((-0.77, 1.275, zo - 0.0003), (0.77, 1.275, zo - 0.0003), 0.08, (0, 0, -1), "paint", r=0.0038)
    # Three strap hinges on her left edge (the pivot's side).
    for y in (0.72, 1.12, 1.62):
        P.box((0.62, y - 0.025, zo - 0.006), (0.80, y + 0.025, zo), "raw_steel", 0.0012)
        P.cyl((0.800, y, zo - 0.006), (0, 1, 0), 0.009, 0.05, "raw_steel", n=12)
        for x in (0.66, 0.72):
            P.bolt((x, y, zo - 0.006), (0, 0, -1), "raw_steel", s=0.010, h=0.004, stud=0, washer=False)
    # Handle and latch on the right.
    P.box((-0.75, 1.10, -1.803), (-0.70, 1.18, zo), "raw_steel", 0.001)
    P.beam((-0.725, 1.115, -1.812), (-0.725, 1.165, -1.812), 0.014, 0.005, "raw_steel", up=(0, 0, -1))
    P.cyl((-0.725, 1.195, -1.803), (0, 0, -1), 0.008, 0.008, "raw_steel", n=12, centred=False)
    # Spare wheel carrier: a channel bracket bolted through the door, the hub plate and its five studs. The spare
    # itself is a part of its own (spareWheel, Tools/vehicles/spare_wheel.py: the person, 7 Dec 2026, it comes off
    # and goes on as a road wheel), bolted on these studs.
    wc = Vector(PARTS["spareWheel"]["pivot"])
    P.box((-0.51, 0.79, -1.837), (-0.09, 0.83, zo), "paint", 0.002)
    P.box((-0.51, 1.17, -1.837), (-0.09, 1.21, zo), "paint", 0.002)
    P.box((-0.34, 0.66, -1.84), (-0.26, 1.00, zo), "paint_frame", 0.002)
    for x in (-0.48, -0.12):
        for y in (0.81, 1.19):
            P.bolt((x, y, -1.837), (0, 0, -1), "raw_steel", s=0.012, h=0.005)
    P.cyl((wc.x, wc.y, -1.845), (0, 0, -1), 0.105, 0.012, "paint", n=48, centred=False)
    for b in PARTS["spareWheel"]["bolts"]:
        st = wc + Vector(b)
        P.cyl((st.x, st.y, -1.857), (0, 0, -1), 0.0075, (-1.857 - st.z) + 0.012, "raw_steel", n=16, centred=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Front wings: a flat top plate with a turned-down outer edge, the outer skin with its faceted arch, the
# front plate carrying the side lamp and indicator in steel bezels, bolts along the inner edge.
# ---------------------------------------------------------------------------------------------------------
def build_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    P.box((X(0.50), 0.975, 0.502), (X(0.838), 0.979, 1.717), "paint", 0.0015)
    P.box((X(0.834), 0.94, 0.51), (X(0.848), 1.006, 1.71), "paint", 0.002)     # outer edge capping (folded box)
    # Outer skin with arch: wheel at z 1.14, r 0.4.
    za, zb, top, c = 0.67, 1.62, 0.92, 0.05     # Dead Iron's box arch, its corners cut at 45 degrees
    P.prism([(0.504, 0.6), (za, 0.6), (za, top - c), (za + c, top), (zb - c, top), (zb, top - c), (zb, 0.6), (1.715, 0.6), (1.715, 0.996), (0.504, 0.996)],
             "x", X(0.836), X(0.840), "paint", 0.0012)
    for (z0, y0), (z1, y1) in zip([(za, 0.6), (za, top - c), (za + c, top), (zb - c, top), (zb, top - c)],
                                  [(za, top - c), (za + c, top), (zb - c, top), (zb, top - c), (zb, 0.6)]):
        P.hull([(X(0.840), y0, z0), (X(0.840), y1, z1), (X(0.80), y0, z0), (X(0.80), y1, z1),
                (X(0.840), y0 - 0.003, z0), (X(0.840), y1 - 0.003, z1), (X(0.80), y0 - 0.003, z0), (X(0.80), y1 - 0.003, z1)], "paint", 0.0)
    # Front plate with the lamp holes' bezels.
    P.box((X(0.502), 0.62, 1.70), (X(0.836), 0.994, 1.72), "paint", 0.0015)
    for (y, t) in ((0.78, "lamp_amber"), (0.90, "lamp_lens")):
        P.cyl((X(0.67), y, 1.7195), (0, 0, 1), 0.043, 0.003, "rubber", n=32, bevel=0.0008, centred=False)      # gasket
        P.cyl((X(0.67), y, 1.722), (0, 0, 1), 0.040, 0.006, "chrome", n=32, bevel=0.0012, centred=False)
        P.cyl((X(0.67), y, 1.727), (0, 0, 1), 0.031, 0.008, "chrome", n=32, bevel=0.0008, centred=False)
        P.cyl((X(0.67), y, 1.728), (0, 0, 1), 0.029, 0.0185, t, n=24, bevel=0.002, centred=False)
        for k in range(4):
            P.box((X(0.67) - 0.02, y - 0.012 + k * 0.008, 1.7465), (X(0.67) + 0.02, y - 0.010 + k * 0.008, 1.7475), t, 0.0)
        for t2 in (0.6, 3.74):
            P.cyl((X(0.67) + 0.036 * math.cos(t2), y + 0.036 * math.sin(t2), 1.728), (0, 0, 1), 0.0035, 0.003, "raw_steel", n=6, centred=False)
    # Bolts along the inner edge (to the inner wing) and rivets along the outer seam.
    for z in [0.56 + 0.14 * i for i in range(9)]:
        P.bolt((X(0.52), 0.979, z), (0, 1, 0), "paint", s=0.011, h=0.0045, stud=0)
    P.rivets((X(0.8483), 0.975, 0.54), (X(0.8483), 0.975, 1.68), 0.08, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(0.82), 0.96, 1.7203), (X(0.52), 0.96, 1.7203), 0.07, (0, 0, 1), "paint", r=0.0038)


def build_inner_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    za, zb, top, c = 0.67, 1.62, 0.92, 0.03     # Dead Iron's box arch, its corners cut at 45 degrees
    P.prism([(0.502, 0.6), (za, 0.6), (za, top - c), (za + c, top), (zb - c, top), (zb, top - c), (zb, 0.6), (1.70, 0.6), (1.70, 1.075), (0.502, 1.075)],
            "x", X(0.47), X(0.474), "paint", 0.0012)
    P.box((X(0.474), 0.6, 1.696), (X(0.50), 1.071, 1.70), "paint", 0.001)     # front edge folded out to the wing
    P.box((X(0.474), 0.6, 0.502), (X(0.50), 1.071, 0.506), "paint", 0.001)    # back edge, to the bulkhead
    # Top flange turned out to carry the wing, and a pressed stiffener.
    P.box((X(0.474), 1.071, 0.502), (X(0.50), 1.075, 1.70), "paint", 0.001)
    P.hull([(X(0.474), 0.70, 0.56), (X(0.479), 0.705, 0.56), (X(0.479), 0.725, 0.56), (X(0.474), 0.73, 0.56),
            (X(0.474), 0.70, 0.66), (X(0.479), 0.705, 0.66), (X(0.479), 0.725, 0.66), (X(0.474), 0.73, 0.66)], "paint", 0.0)
    for z in [0.53 + 0.1 * i for i in range(12)]:
        P.rivet((X(0.487), 1.075, z), (0, 1, 0), "paint", r=0.0038)


# ---------------------------------------------------------------------------------------------------------
# Bonnet: flat top skin with two pressed ribs, skirts turned down all round, a hat-section brace frame under
# it, the hinges at the back, rubber buffers at the front corners, and the two catches.
# ---------------------------------------------------------------------------------------------------------
def build_lid():
    P = Part("lid", pivot("lid"), tags("lid"))
    x = 0.485
    P.box((-x, 1.166, 0.52), (x, 1.17, 1.66), "paint", 0.0015)
    P.hull([(-x, 1.17, 1.66), (x, 1.17, 1.66), (-x, 1.166, 1.66), (x, 1.166, 1.66),
            (-x, 1.12, 1.70), (x, 1.12, 1.70), (-x, 1.116, 1.696), (x, 1.116, 1.696)], "paint", 0.0)
    # The front skirt turned down from the nose onto the grille panel's top (it stood 3.6 cm proud of it).
    P.box((-x, 1.08, 1.696), (x, 1.12, 1.70), "paint", 0.001)
    for s in (1, -1):
        P.box((s * (x - 0.004), 1.08, 0.52), (s * x, 1.166, 1.66), "paint", 0.001)
        P.hull([(s * 0.43 - 0.009, 1.17, 0.62), (s * 0.43 - 0.006, 1.179, 0.62), (s * 0.43 + 0.006, 1.179, 0.62), (s * 0.43 + 0.009, 1.17, 0.62),
                (s * 0.43 - 0.009, 1.17, 1.64), (s * 0.43 - 0.006, 1.179, 1.64), (s * 0.43 + 0.006, 1.179, 1.64), (s * 0.43 + 0.009, 1.17, 1.64)], "paint", 0.0)
    P.box((-x, 1.08, 0.52), (x, 1.166, 0.524), "paint", 0.001)
    # Underside brace: perimeter and an X of hat section.
    for (a, b) in (((-0.44, 0.58), (0.44, 1.60)), ((0.44, 0.58), (-0.44, 1.60))):
        P.beam((a[0], 1.152, a[1]), (b[0], 1.152, b[1]), 0.035, 0.014, "paint")
    for z in (0.58, 1.60):
        P.box((-0.46, 1.145, z - 0.02), (0.46, 1.166, z + 0.02), "paint")
    # Hinges and their bolts.
    for s in (1, -1):
        P.box((s * 0.32, 1.17, 0.52), (s * 0.38, 1.174, 0.60), "raw_steel", 0.001)
        P.cyl((s * 0.35, 1.178, 0.528), (1, 0, 0), 0.008, 0.06, "raw_steel", n=12)
        for z in (0.55, 0.585):
            P.bolt((s * 0.335, 1.174, z), (0, 1, 0), "raw_steel", s=0.009, h=0.004, stud=0, washer=False)
            P.bolt((s * 0.365, 1.174, z), (0, 1, 0), "raw_steel", s=0.009, h=0.004, stud=0, washer=False)
        # Rubber buffers on brackets at the front corners.
        P.box((s * 0.485, 1.09, 1.53), (s * 0.505, 1.13, 1.58), "rubber", 0.003)
        # Catches.
        P.box((s * 0.25, 1.17, 1.60), (s * 0.31, 1.176, 1.65), "raw_steel", 0.001)
        P.cyl((s * 0.28, 1.181, 1.625), (0, 1, 0), 0.01, 0.01, "raw_steel", n=12)
    P.rivets((-0.46, 1.1703, 0.53), (0.46, 1.1703, 0.53), 0.08, (0, 1, 0), "paint", r=0.0035)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Grille panel: the front plate with the headlamp apertures and their black bowls, the centre surround,
# three flat bars, the woven mesh behind, and the starting-handle hole.
# ---------------------------------------------------------------------------------------------------------
def build_grille():
    P = Part("grille", pivot("grille"), tags("grille"))
    # Front plate in strips round the lamp holes and the centre opening (no booleans: plates meet).
    P.box((-0.5, 0.62, 1.70), (0.5, 0.66, 1.72), "paint", 0.0015)
    P.box((-0.5, 1.05, 1.70), (0.5, 1.08, 1.72), "paint", 0.0015)
    for s in (1, -1):
        P.box((s * 0.472, 0.66, 1.70), (s * 0.5, 1.05, 1.72), "paint", 0.0015)
        P.box((s * 0.245, 0.66, 1.70), (s * 0.472, 0.848, 1.72), "paint", 0.0015)
        # Around the round lamp hole (r 0.10, under the lamp's bezel): a plate of 32 sectors out to the
        # rectangle between the centre surround, the side strip, the bottom strip and the top strip.
        c = Vector((s * 0.36, 0.96, 1.71))
        xa, xb = sorted((s * 0.245, s * 0.472))
        ya, yb = 0.848, 1.05
        n = 32
        for k in range(n):
            pts = []
            for t in (2 * math.pi * k / n, 2 * math.pi * (k + 1) / n):
                d = Vector((math.cos(t), math.sin(t), 0))
                lim = min([((xb if d.x > 0 else xa) - c.x) / d.x if abs(d.x) > 1e-6 else 9, ((yb if d.y > 0 else ya) - c.y) / d.y if abs(d.y) > 1e-6 else 9])
                r_in = min(0.10, lim)
                for zz in (1.70, 1.72):
                    pts += [Vector((c.x + d.x * r_in, c.y + d.y * r_in, zz)), Vector((c.x + d.x * lim, c.y + d.y * lim, zz))]
            if max((p - Vector((c.x, c.y, p.z))).length for p in pts) > 0.1005:
                P.hull(pts, "paint", 0.0)
        P.tube(Vector((s * 0.36, 0.96, 1.724)), (0, 0, 1), 0.112, 0.104, 0.004, "black_metal", n=32)
        P.tube(Vector((s * 0.36, 0.96, 1.7015)), (0, 0, 1), 0.1005, 0.021, 0.003, "black_metal", n=32)   # the bowl's back, round the bulb
    # Centre surround, three flat bars, and the mesh behind.
    P.box((-0.245, 0.66, 1.72), (-0.21, 1.05, 1.734), "paint", 0.0015)
    P.box((0.21, 0.66, 1.72), (0.245, 1.05, 1.734), "paint", 0.0015)
    P.box((-0.245, 0.66, 1.72), (0.245, 0.68, 1.734), "paint", 0.0015)
    P.box((-0.245, 1.03, 1.72), (0.245, 1.05, 1.734), "paint", 0.0015)
    for x in (-0.09, 0.0, 0.09):
        P.box((x - 0.008, 0.68, 1.726), (x + 0.008, 1.03, 1.732), "paint", 0.0015)
    P.mesh_grid(-0.21, 0.21, 0.68, 1.03, 1.7205, 0.018, 0.0022, "black_metal", depth=0.002)
    # Starting-handle hole: a round boss.
    P.tube(Vector((0.0, 0.64, 1.7235)), (0, 0, 1), 0.022, 0.012, 0.003, "black_metal", n=16)
    for (x, y) in ((-0.48, 0.64), (0.48, 0.64), (-0.48, 1.065), (0.48, 1.065), (-0.23, 1.065), (0.23, 1.065), (-0.23, 0.64), (0.23, 0.64)):
        P.bolt((x, y, 1.72), (0, 0, 1), "paint", s=0.011, h=0.0045, stud=0)
    return [P]


def build_lamp(P, s):
    c = Vector(pivot(P.id))
    zb = 1.726
    # Steel bezel: a stepped ring (round: the lamp is round), the lens with flat flutes, three screws.
    P.sweep_ring(Vector((c.x, c.y, zb)), (0, 0, 1), [(0.111, 0.0), (0.111, 0.014), (0.104, 0.030), (0.086, 0.030), (0.086, 0.024), (0.097, 0.012), (0.097, 0.0)], "chrome", n=48)
    P.cyl(Vector((c.x, c.y, zb + 0.004)), (0, 0, 1), 0.088, 0.008, "lamp_lens", n=40, bevel=0.0015, centred=False)
    for k in range(9):
        x = -0.072 + 0.018 * k
        h = math.sqrt(max(0.0, 0.083 ** 2 - x ** 2))
        P.box((c.x + x - 0.007, c.y - h, zb + 0.0118), (c.x + x + 0.007, c.y + h, zb + 0.0128), "lamp_lens", 0.0)
    for k in range(3):
        t = 2 * math.pi * k / 3 + math.pi / 2
        P.cyl(Vector((c.x + 0.104 * math.cos(t), c.y + 0.104 * math.sin(t), zb + 0.0255)), (0, 0, 1), 0.004, 0.003, "raw_steel", n=8, centred=False)


# ---------------------------------------------------------------------------------------------------------
# Scuttle (the bulkhead top in front of the screen): the top plate, two vent flaps propped slightly open on
# their hinges, the mesh in each vent, and its rivet line.
# ---------------------------------------------------------------------------------------------------------
def build_scuttle():
    P = Part("scuttle", pivot("scuttle"), tags("scuttle"))
    P.box((-0.798, 1.276, 0.44), (0.798, 1.28, 0.56), "paint", 0.0015)
    P.box((-0.798, 1.19, 0.556), (0.798, 1.276, 0.56), "paint", 0.001)
    # The rain lip over the vents, folded down from the front plate onto the bonnet (Dead Iron's lip, 0.598).
    P.box((-0.485, 1.219, 0.56), (0.485, 1.223, 0.598), "paint", 0.001)
    P.box((-0.798, 1.19, 0.44), (0.798, 1.276, 0.444), "paint", 0.001)
    for s in (1, -1):
        P.mesh_grid(min(s * 0.12, s * 0.48), max(s * 0.12, s * 0.48), 1.205, 1.26, 0.5605, 0.012, 0.0018, "black_metal", depth=0.0015)
        x0, x1 = min(s * 0.115, s * 0.485), max(s * 0.115, s * 0.485)
        # Flap: a flat plate, hinged on its top edge, open 15 degrees.
        a = math.radians(15)
        top = 1.275
        P.hull([(x, top, 0.565) for x in (x0, x1)] + [(x, top - 0.056 * math.cos(a), 0.565 + 0.056 * math.sin(a)) for x in (x0, x1)]
               + [(x, top, 0.568) for x in (x0, x1)] + [(x, top - 0.056 * math.cos(a), 0.568 + 0.056 * math.sin(a)) for x in (x0, x1)], "paint", 0.0012)
        P.cyl(((x0 + x1) / 2, top, 0.5655), (1, 0, 0), 0.004, x1 - x0, "paint", n=8)
        P.box(((x0 + x1) / 2 - 0.004, 1.235, 0.56), ((x0 + x1) / 2 + 0.004, 1.262, 0.578), "black_metal", 0.001)
    P.rivets((-0.78, 1.28, 0.452), (0.78, 1.28, 0.452), 0.07, (0, 1, 0), "paint", r=0.0036)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Windscreen frame (fold-flat): side posts, centre post and rails in box section, the glazing beads, the two
# wiper motors on the top rail and their arms and blades, the clamp brackets, rivets.
# ---------------------------------------------------------------------------------------------------------
def build_screen_frame():
    P = Part("screenFrame", pivot("screenFrame"), tags("screenFrame"))
    for s in (1, -1):
        P.box((s * 0.72, 1.278, 0.426), (s * 0.78, 1.802, 0.524), "paint")
    P.box((-0.025, 1.298, 0.43), (0.025, 1.782, 0.52), "paint")
    P.box((-0.778, 1.27, 0.478), (0.778, 1.33, 0.522), "paint")
    P.box((-0.778, 1.75, 0.428), (0.778, 1.80, 0.472), "paint")
    # Rubber glazing seals round each pane, front and back.
    for s in (1, -1):
        xa, xb = (0.025, 0.72) if s > 0 else (-0.72, -0.025)
        for z in (0.448, 0.498):
            P.box((xa, 1.33, z), (xb, 1.338, z + 0.006), "rubber", 0.0008)
            P.box((xa, 1.742, z), (xb, 1.75, z + 0.006), "rubber", 0.0008)
            P.box((xa, 1.338, z), (xa + 0.008, 1.742, z + 0.006), "rubber", 0.0008)
            P.box((xb - 0.008, 1.338, z), (xb, 1.742, z + 0.006), "rubber", 0.0008)
        # The inner lip of the seal, down onto the glass (4 mm round the pane's edge).
        for (p0, p1) in (((xa, 1.338), (xb, 1.342)), ((xa, 1.738), (xb, 1.742)), ((xa, 1.342), (xa + 0.004, 1.738)), ((xb - 0.004, 1.342), (xb, 1.738))):
            P.box((p0[0], p0[1], 0.4772), (p1[0], p1[1], 0.4985), "rubber", 0.0)
        # Wiper: the motor on the top rail, its chrome spindle and nut, the sprung arm cranked down to the
        # glass, the blade's steel holder on its pivot clip and the rubber blade on the glass.
        P.box((s * 0.58, 1.802, 0.43), (s * 0.66, 1.84, 0.48), "paint_frame", 0.003)
        for y in (1.812, 1.83):
            P.bolt((s * 0.62 + 0.03, y, 0.48), (0, 0, 1), "paint_frame", s=0.008, h=0.003, stud=0, washer=False)
            P.bolt((s * 0.62 - 0.03, y, 0.48), (0, 0, 1), "paint_frame", s=0.008, h=0.003, stud=0, washer=False)
        P.cyl((s * 0.62, 1.80, 0.493), (0, 0, 1), 0.007, 0.034, "chrome", n=16)
        P.cyl((s * 0.62, 1.80, 0.511), (0, 0, 1), 0.011, 0.005, "chrome", n=6, bevel=0.0008)
        P.box((s * 0.62 - 0.009, 1.775, 0.503), (s * 0.62 + 0.009, 1.808, 0.509), "chrome", 0.0015)           # the arm's head
        P.beam((s * 0.62, 1.778, 0.506), (s * 0.644, 1.60, 0.4965), 0.008, 0.004, "chrome", up=(0, 0, 1))
        P.box((s * 0.644 - 0.007, 1.588, 0.492), (s * 0.644 + 0.007, 1.606, 0.4995), "chrome", 0.001)         # pivot clip
        P.box((s * 0.644 - 0.0045, 1.45, 0.4865), (s * 0.644 + 0.0045, 1.736, 0.4925), "paint_frame", 0.001)  # blade holder
        for y in (1.47, 1.716):
            P.box((s * 0.644 - 0.006, y - 0.006, 0.485), (s * 0.644 + 0.006, y + 0.006, 0.4935), "paint_frame", 0.0008)   # claws
        P.box((s * 0.644 - 0.0015, 1.445, 0.4772), (s * 0.644 + 0.0015, 1.741, 0.4868), "rubber", 0.0)        # the blade
        # Hinge brackets at the foot of each post, bolted.
        P.box((s * 0.725, 1.27, 0.524), (s * 0.775, 1.30, 0.530), "paint", 0.001)
        for y in (1.279, 1.292):
            P.bolt((s * 0.74, y, 0.530), (0, 0, 1), "paint", s=0.009, h=0.004, stud=0, washer=False)
            P.bolt((s * 0.76, y, 0.530), (0, 0, 1), "paint", s=0.009, h=0.004, stud=0, washer=False)
        P.rivets((s * 0.75, 1.36, 0.5243), (s * 0.75, 1.72, 0.5243), 0.06, (0, 0, 1), "paint", r=0.0035)
    P.rivets((-0.7, 1.80, 0.45), (0.7, 1.80, 0.45), 0.1, (0, 1, 0), "paint", r=0.0035)
    return [P]


def build_screen():
    P = Part("screen", pivot("screen"), tags("screen"))
    for (xa, xb) in ((0.025, 0.72), (-0.72, -0.025)):
        P.box((xa, 1.33, 0.473), (xb, 1.75, 0.477), "glass", 0.0005)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Front bumper: a C-channel (open side back) with its ends cut at 45 degrees and capped, the two bolts where
# vehicle.json has them, and a weld at each cap.
# ---------------------------------------------------------------------------------------------------------
def build_bumper():
    P = Part("bumper", pivot("bumper"), tags("bumper"))
    t = 0.005
    x0 = 0.86
    F = 1.895     # the web's face (the bolt heads stand 5 mm proud of it, to Dead Iron's 1.90)
    P.box((-x0 + 0.03, 0.50, F - t), (x0 - 0.03, 0.60, F), "paint_frame", 0.0018)
    for y0 in (0.50, 0.60 - t):
        P.box((-x0 + 0.03, y0, 1.855), (x0 - 0.03, y0 + t, F), "paint_frame", 0.0015)
    for s in (1, -1):
        P.hull([(s * (x0 - 0.03), y, F) for y in (0.50, 0.60)] + [(s * x0, y, 1.87) for y in (0.50, 0.60)]
               + [(s * (x0 - 0.03 - t * 0.7), y, F - t) for y in (0.50, 0.60)] + [(s * (x0 - t * 0.7), y, 1.87 - t * 0.7) for y in (0.50, 0.60)], "paint_frame", 0.0015)
        P.hull([(s * x0, y, 1.87) for y in (0.50, 0.60)] + [(s * x0, y, 1.855) for y in (0.50, 0.60)]
               + [(s * (x0 - t), y, 1.87) for y in (0.50, 0.60)] + [(s * (x0 - t), y, 1.855) for y in (0.50, 0.60)], "paint_frame", 0.0012)
        P.weld((s * (x0 - 0.03), 0.6, F), (s * x0, 0.6, 1.87), "paint_frame", w=0.006, h=0.0025)
        P.weld((s * (x0 - 0.03), 0.5, F), (s * x0, 0.5, 1.87), "paint_frame", w=0.006, h=0.0025, n=(0, -1, 0))
    piv = Vector(pivot("bumper"))
    for b in PARTS["bumper"].get("bolts", []):
        c = piv + Vector(b)
        P.bolt((c.x, c.y, F), (0, 0, 1), "paint_frame", s=0.016, h=0.0032, stud=0, washer=False)
    for x in (-0.6, 0.6):
        P.bolt((x, 0.55, F), (0, 0, 1), "paint_frame", s=0.016, h=0.0032, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Rear-view mirrors: rectangular heads (the person, 2 Dec: "make rear view mirrors rectangular again (remember
# rugged and industrial)"): a pressed steel back with flat chamfered edges, the glass in a steel rim, a flat-bar
# arm cranked out from a foot plate bolted to the screen post (bolts where mirrors.json has them).
# ---------------------------------------------------------------------------------------------------------
def build_mirror(P, s):
    X = lambda x: s * x  # noqa: E731
    piv = Vector(pivot(P.id))
    hc = Vector((X(1.0), 1.42, 0.466))
    hw, hh = 0.074, 0.074
    # Back shell: a shallow box, the back face pressed in a step (flat facets).
    P.hull([Vector((hc.x + sx * hw, hc.y + sy * hh, z)) for sx in (-1, 1) for sy in (-1, 1) for z in (0.4495, 0.476)]
           + [Vector((hc.x + sx * (hw - 0.014), hc.y + sy * (hh - 0.014), 0.483)) for sx in (-1, 1) for sy in (-1, 1)], "paint_frame", 0.002)
    # Rim and glass, facing her back.
    P.box((hc.x - hw, hc.y - hh, 0.4465), (hc.x + hw, hc.y - hh + 0.006, 0.4495), "raw_steel", 0.0005)
    P.box((hc.x - hw, hc.y + hh - 0.006, 0.4465), (hc.x + hw, hc.y + hh, 0.4495), "raw_steel", 0.0005)
    P.box((hc.x - hw, hc.y - hh, 0.4465), (hc.x - hw + 0.006, hc.y + hh, 0.4495), "raw_steel", 0.0005)
    P.box((hc.x + hw - 0.006, hc.y - hh, 0.4465), (hc.x + hw, hc.y + hh, 0.4495), "raw_steel", 0.0005)
    P.box((hc.x - hw + 0.006, hc.y - hh + 0.006, 0.4475), (hc.x + hw - 0.006, hc.y + hh - 0.006, 0.4495), "raw_steel", 0.0)
    # Foot plate on the post, its two bolts (mirrors.json), the cranked arm, the clamp boss at the head.
    bolts = [piv + Vector(b) for b in PARTS[P.id]["bolts"]]
    fx0, fx1 = X(0.7986), X(0.806)
    P.box((fx0, 1.293, 0.445), (fx1, 1.353, 0.475), "black_metal", 0.0012)
    for b in bolts:
        P.bolt((fx1, b.y, b.z), (s, 0, 0), "black_metal", s=0.010, h=0.004, stud=0, washer=True)
    a = Vector((X(0.806), 1.323, 0.462))
    k = Vector((X(0.905), 1.35, 0.462))
    e = Vector((hc.x - s * 0.02, hc.y - 0.035, 0.478))
    P.beam(a, k, 0.022, 0.008, "paint_frame", up=(0, 0, 1))
    P.beam(k, e, 0.022, 0.008, "paint_frame", up=(0, 0, 1))
    P.cyl(k, (0, 0, 1), 0.012, 0.012, "paint_frame", n=12)
    P.cyl(e + Vector((0, 0, 0.0)), (0, 0, 1), 0.012, 0.012, "paint_frame", n=12)
    P.bolt(e + Vector((0, 0, 0.006)), (0, 0, 1), "raw_steel", s=0.009, h=0.004, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Cab shell: the tub that stays on: bulkhead, dash, rear wheel boxes, seat boxes and the gearbox tunnel, in
# folded and riveted sheet. The driver's seat box is lower than Dead Iron's, so a man sits under the roof at
# its original height.
# ---------------------------------------------------------------------------------------------------------
DRIVER_SEAT_TOP = 0.88    # the driver's seat box's top (Dead Iron's 0.94), the cushion's top 0.98 (its 1.04)


def build_shell():
    P = Part("shell", pivot("shell"), tags("shell"))
    # Bulkhead with its top flange, and the dash panel (sloped) with a lip.
    P.box((-0.8, 0.62, 0.50), (0.8, 1.24, 0.503), "paint", 0.001)
    P.box((-0.8, 1.20, 0.503), (0.8, 1.24, 0.52), "paint", 0.001)
    P.box((-0.76, 1.008, 0.420), (0.76, 1.267, 0.424), "paint", 0.001)          # the dash's face
    P.box((-0.76, 1.263, 0.424), (0.76, 1.267, 0.447), "paint", 0.001)          # its top return
    P.box((-0.76, 1.008, 0.424), (0.76, 1.012, 0.447), "paint", 0.001)          # its bottom return
    P.box((0.20, 0.75, 0.42), (0.28, 0.85, 0.50), "paint", 0.0015)              # the pedal box's mount on the bulkhead
    P.box((-0.77, 0.996, 0.30), (0.77, 1.0, 0.49), "paint", 0.001)          # parcel shelf under the dash
    P.box((-0.77, 0.98, 0.30), (0.77, 1.0, 0.304), "paint", 0.001)          # its lip
    for x in (-0.76, -0.38, 0.0, 0.38, 0.76):
        P.box((x - 0.002, 1.0, 0.44), (x + 0.002, 1.008, 0.49), "paint", 0.0) if abs(x) < 0.77 else None
    # Rear wheel boxes in the load bay: folded boxes with riveted seams.
    for s in (1, -1):
        x0, x1 = s * 0.462, s * 0.78
        P.box((x0, 0.662, -1.56), (x1, 0.97, -1.556), "paint", 0.001)
        P.box((x0, 0.662, -0.724), (x1, 0.97, -0.72), "paint", 0.001)
        P.box((x0, 0.966, -1.556), (x1, 0.97, -0.724), "paint", 0.001)
        P.box((s * 0.46, 0.66, -1.558), (s * 0.464, 0.968, -0.722), "paint", 0.001)
        P.rivets((s * 0.4598, 0.68, -1.54), (s * 0.4598, 0.68, -0.74), 0.07, (-s, 0, 0), "paint", r=0.0035)
        P.rivets((s * 0.47, 0.9703, -1.54), (s * 0.47, 0.9703, -0.74), 0.07, (0, 1, 0), "paint", r=0.0035)
        # Seat boxes (front): a lidded box, the lid's lip, louvres on the riser.
        sx0, sx1 = (0.17, 0.59) if s > 0 else (-0.71, -0.29)
        SEAT_TOP = DRIVER_SEAT_TOP if s > 0 else 0.94   # (the passenger's as Dead Iron had it)
        P.box((sx0, 0.662, -0.58), (sx1, SEAT_TOP, -0.576), "paint", 0.001)
        P.box((sx0, 0.662, -0.124), (sx1, SEAT_TOP, -0.12), "paint", 0.001)
        P.box((sx0, 0.662, -0.576), (sx0 + 0.004, SEAT_TOP, -0.124), "paint", 0.001)
        P.box((sx1 - 0.004, 0.662, -0.576), (sx1, SEAT_TOP, -0.124), "paint", 0.001)
        P.box((sx0 - 0.004, SEAT_TOP - 0.004, -0.584), (sx1 + 0.004, SEAT_TOP, -0.116), "paint", 0.0012)
        for k in range(4):
            y = 0.70 + 0.035 * k
            P.hull([((sx0 + 0.05), y, -0.12), ((sx1 - 0.05), y, -0.12), ((sx0 + 0.05), y + 0.012, -0.112), ((sx1 - 0.05), y + 0.012, -0.112),
                    ((sx0 + 0.05), y + 0.004, -0.12), ((sx1 - 0.05), y + 0.004, -0.12), ((sx0 + 0.05), y + 0.016, -0.114), ((sx1 - 0.05), y + 0.016, -0.114)], "paint", 0.0)
    # Gearbox tunnel: a folded cover, bolted down.
    P.hull([(-0.32, 0.66, z) for z in (-0.5, 0.5)] + [(0.13, 0.66, z) for z in (-0.5, 0.5)]
           + [(-0.28, 0.74, z) for z in (-0.5, 0.5)] + [(0.09, 0.74, z) for z in (-0.5, 0.5)], "paint", 0.002)
    for (x, z) in ((-0.10, -0.45), (-0.10, 0.45)):
        P.bolt((x, 0.74, z), (0, 1, 0), "paint", s=0.01, h=0.004, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Seats: built into the rebuilt `fixed` (Dead Iron drew its seats there): steel tube frames on the seat boxes,
# canvas cushions and backs in flat-faced pleated panels (no curves: flat pleats with chamfered welts), the
# rear bench seats along the tub. The driver's cushion top is 0.98 m (Dead Iron's 1.04).
# ---------------------------------------------------------------------------------------------------------
def seat(P, x0, x1, z0, z1, ytop, back=True, back_z=None, back_top=None):
    # Cushion: base pad with four pleats on top.
    P.box((x0, ytop - 0.085, z0), (x1, ytop - 0.012, z1), "canvas", 0.008)
    n = 4
    w = (z1 - z0 - 0.02) / n
    for k in range(n):
        za = z0 + 0.01 + k * w
        P.hull([(x0 + 0.012, ytop - 0.014, za + 0.004), (x1 - 0.012, ytop - 0.014, za + 0.004), (x0 + 0.012, ytop - 0.014, za + w - 0.004), (x1 - 0.012, ytop - 0.014, za + w - 0.004),
                (x0 + 0.02, ytop, za + 0.012), (x1 - 0.02, ytop, za + 0.012), (x0 + 0.02, ytop, za + w - 0.012), (x1 - 0.02, ytop, za + w - 0.012)], "canvas", 0.002)
    # Frame under it: tube rails (round: real tube).
    for x in (x0 + 0.015, x1 - 0.015):
        P.cyl(((x), ytop - 0.095, (z0 + z1) / 2), (0, 0, 1), 0.011, z1 - z0 - 0.01, "paint_frame", n=10)
    if back:
        bz = back_z if back_z is not None else z0 - 0.06
        bt = back_top if back_top is not None else ytop + 0.47
        P.box((x0, ytop + 0.01, bz), (x1, bt, bz + 0.085), "canvas", 0.008)
        nb = 4
        h = (bt - ytop - 0.04) / nb
        for k in range(nb):
            ya = ytop + 0.03 + k * h
            P.hull([(x0 + 0.012, ya + 0.004, bz + 0.085), (x1 - 0.012, ya + 0.004, bz + 0.085), (x0 + 0.012, ya + h - 0.004, bz + 0.085), (x1 - 0.012, ya + h - 0.004, bz + 0.085),
                    (x0 + 0.02, ya + 0.012, bz + 0.098), (x1 - 0.02, ya + 0.012, bz + 0.098), (x0 + 0.02, ya + h - 0.012, bz + 0.098), (x1 - 0.02, ya + h - 0.012, bz + 0.098)], "canvas", 0.002)
        for x in (x0 + 0.02, x1 - 0.02):
            P.cyl((x, (ytop - 0.1 + bt) / 2, bz - 0.012), (0, 1, 0), 0.011, bt - ytop + 0.08, "paint_frame", n=10)
        P.cyl(((x0 + x1) / 2, bt - 0.02, bz - 0.012), (1, 0, 0), 0.011, x1 - x0 - 0.02, "paint_frame", n=10)


def build_fixed_extra(P):
    # Front seats: the driver's (her right? no: x > 0 is her left; Dead Iron's wheel is on the left) and the
    # passenger's, on the lowered seat boxes.
    for (x0, x1, top) in ((0.17, 0.59, DRIVER_SEAT_TOP), (-0.71, -0.29, 0.94)):
        seat(P, x0, x1, -0.58, -0.10, top + 0.10, back=True, back_z=-0.70, back_top=1.47 if top < 0.9 else 1.513)
    # Rear benches along the tub sides, over the wheel boxes, with their backs on the sides.
    for s in (1, -1):
        x0, x1 = sorted((s * 0.46, s * 0.77))
        seat(P, x0, x1, -1.74, -0.52, 1.02, back=False)
        P.box((min(s * 0.79, s * 0.831), 1.06, -1.70), (max(s * 0.79, s * 0.831), 1.22, -0.56), "canvas", 0.006)
    # Floor mats: rubber with raised ribs.
    for (x0, x1) in ((0.41, 0.75), (-0.75, -0.41)):
        P.box((x0, 0.66, -0.08), (x1, 0.665, 0.30), "rubber", 0.001)
        for k in range(9):
            z = -0.06 + 0.04 * k
            P.box((x0 + 0.02, 0.665, z), (x1 - 0.02, 0.669, z + 0.012), "rubber", 0.0008)


# ---------------------------------------------------------------------------------------------------------
# Round 2 (Docs/ScoutRebuild.md): the running gear and what hung in the air on Dead Iron's Scout.
# ---------------------------------------------------------------------------------------------------------
def build_chassis_extra(P):
    """In `fixed`: the chassis rails run on to the bumper's back (they stopped 15 mm short, so the front end hung
    in the air), and a damper turret on each rail for each damper's top eye (it hung free over the rail)."""
    for s in (1, -1):
        x0, x1 = sorted((s * 0.265, s * 0.335))
        P.box((x0, 0.42, 1.832), (x1, 0.54, 1.857), "paint_frame", 0.0015)
        # Dumb-iron gusset under the bumper's back, out to its bracket.
        xa, xb = sorted((s * 0.335, s * 0.445))
        P.box((xa, 0.50, 1.80), (xb, 0.54, 1.857), "paint_frame", 0.0015)
        for zc in (1.29, -0.99):
            xa, xb = sorted((s * 0.2915, s * 0.2995))
            # Turret: a folded plate up from the rail's top, a stiffening flange, and the eye's pin.
            P.box((xa, 0.538, zc - 0.032), (xb, 0.812, zc + 0.032), "paint_frame", 0.0012)
            xc, xd = sorted((s * 0.2995, s * 0.335))
            P.box((xc, 0.538, zc - 0.032), (xd, 0.546, zc + 0.032), "paint_frame", 0.0012)
            P.hull([(s * 0.2995, 0.546, zc - 0.006), (s * 0.2995, 0.546, zc + 0.006), (s * 0.333, 0.546, zc - 0.006), (s * 0.333, 0.546, zc + 0.006),
                    (s * 0.2995, 0.70, zc - 0.006), (s * 0.2995, 0.70, zc + 0.006)], "paint_frame", 0.0)
            P.cyl((s * 0.268, 0.7857, zc), (1, 0, 0), 0.0055, 0.07, "raw_steel", n=10)
            P.bolt((s * 0.2995, 0.7857, zc), (s, 0, 0), "raw_steel", s=0.013, h=0.006, washer=True, stud=0.0)
            for y in (0.60, 0.66):
                P.weld((s * 0.2995, y, zc - 0.032), (s * 0.2995, y + 0.05, zc - 0.032), "paint_frame", w=0.005, h=0.002, n=(0, 0, -1))


def build_damper(P, s):
    """A telescopic damper: lower body, dust shroud over the rod, rubber-bushed eyes at its two fixings."""
    piv = Vector(P.pivot)
    x, z = piv.x, piv.z
    y0, y1 = piv.y, piv.y + 0.315          # its two eyes (vehicle.json bolts)
    for y in (y0, y1):
        P.tube((x, y, z), (1, 0, 0), 0.0205, 0.0115, 0.034, "raw_steel", n=14)
        P.tube((x, y, z), (1, 0, 0), 0.0115, 0.006, 0.040, "rubber", n=12)
        P.cyl((x, y, z), (1, 0, 0), 0.006, 0.050, "raw_steel", n=8)
    P.cyl((x, y0 + 0.016, z), (0, 1, 0), 0.0215, 0.20, "black_metal", n=16, centred=False)        # body
    P.cyl((x, y0 + 0.012, z), (0, 1, 0), 0.016, 0.012, "black_metal", n=12, centred=False)        # its neck to the eye
    P.cyl((x, y0 + 0.205, z), (0, 1, 0), 0.0235, 0.008, "black_metal", n=16, centred=False)       # seal cap
    P.cyl((x, y0 + 0.20, z), (0, 1, 0), 0.0075, 0.10, "raw_steel", n=10, centred=False)           # rod
    P.cyl((x, y0 + 0.17, z), (0, 1, 0), 0.0265, 0.13, "black_metal", n=16, centred=False)         # shroud
    P.cyl((x, y1 - 0.016 - 0.012, z), (0, 1, 0), 0.016, 0.012, "black_metal", n=12, centred=False)  # its neck to the eye
    for y in (y0 + 0.03, y0 + 0.19):
        P.weld((x - 0.0215, y, z - 0.012), (x - 0.0215, y, z + 0.012), "black_metal", w=0.004, h=0.0015, n=(-1, 0, 0))


SCOUT_RIM = 0.21


def build_spare():
    """The spare wheel on the tail door's carrier: the same wheel as the road wheels, its outer face looking back,
    its inner face on the carrier's hub plate."""
    P = Part("spareWheel", pivot("spareWheel"), tags("spareWheel"))
    piv = Vector(P.pivot)
    lo, hi = PARTS["wheel1"]["bounds"]["min"], PARTS["wheel1"]["bounds"]["max"]
    tyre_r = (hi[1] - lo[1]) / 2
    width = hi[0] - lo[0] + 0.006
    studs = [tuple(piv + Vector(b)) for b in PARTS["spareWheel"]["bolts"]]
    # (hub_face: the carrier's hub plate, 13.5 cm in from its middle: the wheel's centre sits on it.)
    kr.build_wheel(P, tuple(piv), -1, tyre_r, width, rim_r=SCOUT_RIM, studs=studs, axis=(0, 0, -1), hub_face=-0.135)
    return [P]


def build_wheel(P, s):
    """The shared wheel (kit_running: a truly round 96-segment tyre with chevron lugs, sidewall ribs and lettering,
    the flanged rim with its lock ring, the dished disc with hand holes, studs at the hub's fixings, hub cap and
    brass valve), plus the Scout's spigot back to the brake drum's face, so the wheel bears on it."""
    piv = Vector(P.pivot)
    lo, hi = PARTS[P.id]["bounds"]["min"], PARTS[P.id]["bounds"]["max"]
    tyre_r = (hi[1] - lo[1]) / 2
    width = hi[0] - lo[0] + 0.006          # the locked box is 4 mm wider each side than the listed bounds
    studs = [tuple(piv + Vector(b)) for b in PARTS[P.id]["bolts"]]
    # (Rim 0.21 m, Dead Iron's own for the Scout: the person, build 26, "make the wheels smaller again as they
    # were previously": the 0.255 rim of the first rebuild made a thin tyre on a big wheel, like a street car.)
    kr.build_wheel(P, tuple(piv), s, tyre_r, width, rim_r=SCOUT_RIM, studs=studs)
    cx, cy, cz = piv
    xa, xb = sorted((0.5965 * s, cx + s * 0.075))
    P.cyl(((xa + xb) / 2, cy, cz), (1, 0, 0), 0.062, xb - xa, "black_metal", n=48)


# ---------------------------------------------------------------------------------------------------------
# More detail on the body (the person, 2 Dec 2026 17:49: "headlight lenses, chrome edhes, trim lights, rubber
# around windows, windscreen wipers, more detailed grills, nozzles for windscreen cleaning, door handle detail,
# rivets ... under window vents that flap, side steps with grippers"). Added to the parts the builders above
# made; each piece sits on (or in) the part it belongs to.
# ---------------------------------------------------------------------------------------------------------
def body_detail(P):
    pid = P.id
    s = -1 if pid.endswith("R") else 1
    if pid in ("lampL", "lampR"):
        # Headlamp: the rubber seal under the chrome bezel, the reflector bowl and bulb behind the fluted lens.
        c = Vector(pivot(pid))
        P.tube((c.x, c.y, 1.7275), (0, 0, 1), 0.1145, 0.108, 0.003, "rubber", n=48)
        P.cyl((c.x, c.y, 1.706), (0, 0, 1), 0.03, 0.0235, "chrome", n=40, bevel=0.0, r2=0.086, centred=False)
    elif pid == "scuttle":
        # Washer jets on the scuttle (a chrome base and a twin-jet head), and three hinge knuckles on each flap.
        for x in (-0.30, 0.30):
            P.cyl((x, 1.28, 0.538), (0, 1, 0), 0.009, 0.004, "chrome", n=16, bevel=0.001, centred=False)
            P.cyl((x, 1.284, 0.538), (0, 1, 0), 0.006, 0.006, "chrome", n=12, bevel=0.0015, centred=False)
            for dx in (-0.003, 0.003):
                P.cyl((x + dx, 1.2875, 0.5335), (0, 0.4, -1), 0.0012, 0.004, "black_metal", n=6, bevel=0.0)
        for sx in (1, -1):
            for x in (sx * 0.16, sx * 0.30, sx * 0.44):
                P.cyl((x, 1.275, 0.5665), (1, 0, 0), 0.0055, 0.03, "black_metal", n=10)
    elif pid == "grille":
        # Louvre slats behind the mesh (depth in the opening), a chrome maker's plate riveted to the top bar,
        # and the surround's fixing screws.
        for k in range(9):
            y = 0.70 + k * 0.039
            P.hull([(-0.208, y, 1.703), (0.208, y, 1.703), (-0.208, y + 0.004, 1.703), (0.208, y + 0.004, 1.703),
                    (-0.208, y + 0.018, 1.719), (0.208, y + 0.018, 1.719), (-0.208, y + 0.022, 1.719), (0.208, y + 0.022, 1.719)], "black_metal", 0.0)
        P.box((-0.06, 1.052, 1.72), (0.06, 1.076, 1.7225), "chrome", 0.0006)
        for x in (-0.052, 0.052):
            P.cyl((x, 1.064, 1.7225), (0, 0, 1), 0.0028, 0.0012, "chrome", n=8, bevel=0.0003, centred=False)
        for k in range(5):
            P.box((-0.04 + k * 0.018, 1.058, 1.7225), (-0.032 + k * 0.018, 1.070, 1.7232), "chrome", 0.0)      # raised letters (blocks)
        for x in (-0.2275, 0.2275):
            for y in (0.75, 0.855, 0.96):
                P.bolt((x, y, 1.734), (0, 0, 1), "paint", s=0.009, h=0.0035, stud=0, washer=False)
    elif pid == "bumper":
        # Chrome over-riders bolted to the bumper's face.
        for x in (-0.49, 0.49):
            P.hull([(x - 0.028, 0.485, 1.895), (x + 0.028, 0.485, 1.895), (x - 0.028, 0.615, 1.895), (x + 0.028, 0.615, 1.895),
                    (x - 0.02, 0.50, 1.921), (x + 0.02, 0.50, 1.921), (x - 0.02, 0.60, 1.921), (x + 0.02, 0.60, 1.921)], "chrome", 0.002)
            for y in (0.52, 0.58):
                P.bolt((x, y, 1.921), (0, 0, 1), "chrome", s=0.012, h=0.005, stud=0, washer=True)
    elif pid in ("sideL", "sideR"):
        X = lambda x: s * x  # noqa: E731
        # Side step: a grip-tread plate bolted on top of the running board under the door (the board on its
        # two outriggers is in `fixed`, top at 0.53): rows of raised grip teeth, a folded front lip with a
        # rubber edge strip, and its fixing bolts.
        z0, z1, yt = -0.415, 0.555, 0.534
        P.box((X(0.705), 0.5295, z0), (X(0.903), yt, z1), "black_metal", 0.001)
        P.box((X(0.9), 0.497, z0), (X(0.904), 0.5295, z1), "black_metal", 0.001)                               # folded lip
        P.box((X(0.904), 0.50, z0 + 0.01), (X(0.908), 0.53, z1 - 0.01), "rubber", 0.001)
        for i in range(7):
            x = 0.725 + i * 0.026
            for k in range(30):
                z = z0 + 0.022 + k * 0.0314 + (0.0157 if i % 2 else 0.0)
                P.hull([(X(x - 0.006), yt, z - 0.006), (X(x + 0.006), yt, z - 0.006), (X(x - 0.006), yt, z + 0.006), (X(x + 0.006), yt, z + 0.006),
                        (X(x - 0.002), yt + 0.004, z - 0.002), (X(x + 0.002), yt + 0.004, z - 0.002), (X(x - 0.002), yt + 0.004, z + 0.002), (X(x + 0.002), yt + 0.004, z + 0.002)], "raw_steel", 0.0)
        for z in (-0.30, 0.30):
            for x in (0.738, 0.868):
                P.bolt((X(x), yt, z), (0, 1, 0), "raw_steel", s=0.012, h=0.005, washer=True, stud=0)


ROOF_TOP = 1.951        # the rebuilt roof's top skin (build_roof)
ROLL_CAGE_MAIN_Z = -0.79   # the roll cage's main hoop, just behind the front seats' backs (-0.712)
# The rear work lamps on the roof's back edge (lens centres; each faces back, tipped 30 degrees down).
WORK_LAMP_XS = (-0.5, 0.5)
WORK_LAMP_Y, WORK_LAMP_Z = ROOF_TOP + 0.115, -1.77
WORK_LAMP_AXIS = (0.0, -math.sin(math.radians(30)), -math.cos(math.radians(30)))
BUMPER_FACE, BUMPER_TOP = 1.90, 0.6024


def old_box(pid):
    """The old upgrade's box; one that stood on the raised roof comes down to stand on the new roof."""
    b = PARTS[pid]["bounds"]
    lo, hi = list(b["min"]), list(b["max"])
    if lo[1] >= 2.10:
        drop = lo[1] - ROOF_TOP
        lo[1] -= drop
        hi[1] -= drop
    return lo, hi


def bolt_points(pid):
    piv = Vector(pivot(pid))
    drop = 0.0
    if PARTS[pid]["bounds"]["min"][1] >= 2.10:
        drop = PARTS[pid]["bounds"]["min"][1] - ROOF_TOP
    return [piv + Vector(b) - Vector((0, drop, 0)) for b in PARTS[pid].get("bolts", [])]


def build_upgrades():
    """The Scout's add-ons rebuilt with the shared kit (kit_upgrades.py): the roof rack raised on clamps with
    tie-down posts, the roof lamp bar, the winches with cable wound on, the lamps, the oil cooler, the bullbar.
    Each stands on what it bolts to (the person: nothing hangs in the air)."""
    import kit_upgrades as ku
    out = []
    P = Part("upg_roofRack", pivot("upg_roofRack"), tags("upg_roofRack") + ["raw_steel", "rubber"])
    lo, hi = old_box("upg_roofRack")
    bp = bolt_points("upg_roofRack")
    ku.roof_rack(P, lo, hi, ROOF_TOP, feet_x=sorted({round(b.x, 4) for b in bp}), feet_z=sorted({round(b.z, 4) for b in bp}), pad="rubber")
    out.append(P)
    P = Part("upg_roofLampBar", pivot("upg_roofLampBar"), tags("upg_roofLampBar") + ["chrome", "rubber"])
    lo, hi = old_box("upg_roofLampBar")
    ku.lamp_bar(P, lo, hi, ROOF_TOP, n_lamps=4)
    out.append(P)
    for pid in ("upg_winchElectric", "upg_winchUprated"):
        P = Part(pid, pivot(pid), tags(pid))
        lo, hi = old_box(pid)
        ku.winch(P, lo, hi, BUMPER_FACE, (0.50, 0.60), direction=1)
        out.append(P)
    for pid in ("upg_cableLong", "upg_ropeSynthetic"):
        # The longer cable (or the rope) as a hank coiled loosely and tied, hung on a bracket on the winch frame.
        P = Part(pid, pivot(pid), tags(pid))
        lo, hi = old_box(pid)
        yc = (lo[1] + hi[1]) / 2 + 0.006
        dd = 0.009 if pid == "upg_cableLong" else 0.012
        r = (hi[1] - lo[1]) / 2 - dd
        ku.hank(P, (0.0, yc, lo[2] + 0.004 + dd * 2.2), (0, 0, 1), r, dd, loops=5,
                tag="raw_steel", tie=ku.pick(P, "black_metal", "rubber", "paint_frame"))
        P.box((-0.025, lo[1] + 0.002, lo[2]), (0.025, lo[1] + 0.014, hi[2] - 0.002), "paint_frame", 0.002)
        out.append(P)
    P = Part("upg_capstan", pivot("upg_capstan"), tags("upg_capstan"))
    lo, hi = old_box("upg_capstan")
    P.box((lo[0] + 0.02, 0.50, BUMPER_FACE), (hi[0] - 0.02, 0.60, BUMPER_FACE + 0.012), "paint_frame", 0.002)
    P.box((lo[0] + 0.02, lo[1], BUMPER_FACE), (hi[0] - 0.02, lo[1] + 0.012, hi[2] - 0.01), "paint_frame", 0.002)
    for x in (lo[0] + 0.02, hi[0] - 0.032):
        P.box((x, lo[1], BUMPER_FACE), (x + 0.012, 0.60, BUMPER_FACE + 0.06), "paint_frame", 0.002)
    zc = (BUMPER_FACE + hi[2]) / 2 + 0.02
    P.cyl((0.0, lo[1] + 0.012 + 0.11, zc), (0, 1, 0), 0.055, 0.22, "raw_steel", n=40, r2=0.065)
    for k in range(4):
        P.cyl((0.0, lo[1] + 0.03 + k * 0.05, zc), (0, 1, 0), 0.062 + 0.003 * k, 0.006, "raw_steel", n=40)
    P.cyl((0.0, lo[1] + 0.012 + 0.225, zc), (0, 1, 0), 0.08, 0.012, "raw_steel", n=40)
    for x in (lo[0] + 0.05, hi[0] - 0.05):
        P.bolt((x, 0.55, BUMPER_FACE + 0.012), (0, 0, 1), "raw_steel", s=0.016, h=0.008, washer=True, stud=0.006)
    out.append(P)
    for pid, n in (("upg_spotLamps", 2), ("upg_floodLamps", 2)):
        P = Part(pid, pivot(pid), tags(pid) + ["chrome"])
        lo, hi = old_box(pid)
        ku.front_lamps(P, lo, hi, BUMPER_TOP, 1.878, n=n)
        out.append(P)
    # Work lamps on the roof's back edge, facing back and tipped down (the person, 15 Dec 2026: "the rear
    # worklamps on the scout should be mounted on the roof facing rearwards not half way through the spare
    # wheel"; they were on the tail door, where the spare wheel stands). Each square lamp stands on its
    # U-bracket on a foot plate bolted through the roof's top skin, behind the rear hoop and inboard of the
    # amber beacons; their lead runs in clips across the roof between them.
    P = Part("upg_workLamps", pivot("upg_workLamps"), tags("upg_workLamps") + ["chrome"])
    for x in WORK_LAMP_XS:
        ku.square_lamp(P, (x, WORK_LAMP_Y, WORK_LAMP_Z), WORK_LAMP_AXIS, 0.15, 0.11, 0.08, "black_metal",
                       "lamp_lens", "chrome", bracket=(x, ROOF_TOP, 0.0), bolt="raw_steel")
        P.box((x - 0.145, ROOF_TOP, -1.752), (x + 0.145, ROOF_TOP + 0.004, -1.712), "paint_frame", 0.001)
        for dx in (-0.125, 0.125):
            P.bolt((x + dx, ROOF_TOP + 0.004, -1.732), (0, 1, 0), "raw_steel", s=0.011, h=0.005, washer=True, stud=0.0)
    P.cyl((0.0, ROOF_TOP + 0.008, -1.70), (1, 0, 0), 0.006, 2 * WORK_LAMP_XS[1] - 0.06, "black_metal", n=10)
    for x in (-0.25, 0.0, 0.25):
        P.box((x - 0.008, ROOF_TOP, -1.712), (x + 0.008, ROOF_TOP + 0.016, -1.688), "paint_frame", 0.001)
    out.append(P)
    P = Part("upg_rearWinch", pivot("upg_rearWinch"), tags("upg_rearWinch"))
    lo, hi = old_box("upg_rearWinch")
    ku.winch(P, lo, hi, hi[2], (0.42, 0.54), direction=-1)
    out.append(P)
    # Oil cooler: a finned core in a frame, standing on two legs bolted to the bumper's top, hoses back.
    P = Part("upg_oilCooler", pivot("upg_oilCooler"), tags("upg_oilCooler"))
    lo, hi = old_box("upg_oilCooler")
    ku.oil_cooler(P, lo, hi, BUMPER_TOP)
    out.append(P)
    # Bull bar: round tube on two plates bolted to the bumper's face.
    P = Part("upg_bullbar", pivot("upg_bullbar"), tags("upg_bullbar"))
    lo, hi = old_box("upg_bullbar")
    ku.bullbar(P, lo, hi, BUMPER_FACE, [tuple(b) for b in bolt_points("upg_bullbar")])
    out.append(P)
    # Roll cage: round tube on six foot plates bolted to the body, its top under the new roof's bows; the main
    # hoop and its cross brace stand behind the front seats (their back frames at z -0.712), the rear hoop open
    # (the person, 15 Dec 2026: no cross brace at the back, it goes behind the driver and passenger).
    P = Part("upg_rollCage", pivot("upg_rollCage"), tags("upg_rollCage") + ["raw_steel"])
    lo, hi = old_box("upg_rollCage")
    ku.roll_cage(P, lo, hi, (0.99, 1.027), hi[1] - 0.04, main_z=ROLL_CAGE_MAIN_Z)
    out.append(P)
    return out


def engine_detail(P):
    """Detail on the engine bay's plain parts (the person, 2 Dec 2026 17:49: "more details in everything"), added
    to the old mesh where it is: the radiator's finned core, tank seams and side straps; the block's webs, core
    plugs and timing cover bolts; the head's port bosses; the rocker cover's ribs and flange; the sump's fins and
    drain plug; the air cleaner's bands and wing nut."""
    pid = P.id
    if pid == "radiator":
        for (z, n) in ((1.66, 1), (1.60, -1)):
            for k in range(41):
                y = 0.61 + k * 0.0095
                P.box((-0.292, y, z), (0.292, y + 0.003, z + n * 0.0025), "black_metal", 0.0)
            for k in range(15):
                x = -0.28 + k * 0.04
                P.box((x - 0.004, 0.603, z), (x + 0.004, 0.997, z + n * 0.0035), "black_metal", 0.0)
        for y in (0.994, 0.597):
            P.box((-0.323, y, 1.582), (0.323, y + 0.007, 1.678), "paint_engine", 0.001)
        for s in (-1, 1):
            x0, x1 = sorted((s * 0.299, s * 0.3185))
            P.box((x0, 0.6, 1.59), (x1, 1.0, 1.67), "paint_engine", 0.0015)
            for y in (0.65, 0.8, 0.95):
                P.bolt((s * 0.3185, y, 1.63), (s, 0, 0), "paint_engine", s=0.011, h=0.005, washer=True, stud=0)
        # Overflow pipe from the filler neck down the right side strap.
        P.cyl((-0.16, 1.049, 1.60), (1, 0, 0), 0.004, 0.32, "black_metal", n=10)
        P.cyl((-0.322, 0.85, 1.60), (0, 1, 0), 0.004, 0.4, "black_metal", n=10)
    elif pid == "engine":
        for s in (-1, 1):
            if s > 0:           # (the left side carries the pad for the oil pump and distributor)
                for z in (0.84, 1.01, 1.18, 1.35):
                    P.box((0.129, 0.655, z - 0.006), (0.136, 0.885, z + 0.006), "paint_engine", 0.001)
                for z in (0.925, 1.095, 1.265):
                    P.cyl((0.131, 0.83, z), (1, 0, 0), 0.017, 0.006, "raw_steel", n=24, bevel=0.001)
            x0, x1 = sorted((s * 0.129, s * 0.137))
            P.box((x0, 0.64, 0.745), (x1, 0.652, 1.415), "paint_engine", 0.001)       # the sump flange
        for (x, y) in ((-0.135, 0.62), (-0.135, 0.74), (-0.135, 0.86), (0.135, 0.62), (0.135, 0.74), (0.135, 0.86), (-0.05, 0.615), (0.05, 0.615), (-0.05, 0.865), (0.05, 0.865)):
            P.bolt((x, y, 1.46), (0, 0, 1), "raw_steel", s=0.011, h=0.005, washer=False, stud=0)
    elif pid == "cylinderHead":
        for s in (-1, 1):
            for z in (0.84, 1.0, 1.16, 1.32):
                x0, x1 = sorted((s * 0.119, s * 0.128))
                P.box((x0, 0.912, z - 0.032), (x1, 0.968, z + 0.032), "paint_engine", 0.002)
    elif pid == "rockerCover":
        P.box((-0.095, 0.98, 0.765), (0.095, 0.989, 1.395), "paint_engine", 0.0015)
        for x in (-0.05, -0.025, 0.025, 0.05):
            P.box((x - 0.004, 1.039, 0.81), (x + 0.004, 1.0435, 1.35), "paint_engine", 0.0015)
    elif pid == "sump":
        for s in (-1, 1):
            for k in range(6):
                z = 0.775 + k * 0.038
                x0, x1 = sorted((s * 0.109, s * 0.116))
                P.box((x0, 0.48, z - 0.004), (x1, 0.625, z + 0.004), "paint_engine", 0.001)
        P.bolt((0.0, 0.46, 0.87), (0, -1, 0), "paint_engine", s=0.022, h=0.01, washer=True, stud=0)
    elif pid == "carburettor":
        for z in (1.15, 1.25):
            P.tube((0.22, 0.8, z), (0, 0, 1), 0.068, 0.0645, 0.012, "raw_steel", n=32)
            P.bolt((0.22, 0.868, z), (0, 1, 0), "raw_steel", s=0.008, h=0.006, washer=False, stud=0)
        P.cyl((0.22, 0.8, 1.29), (0, 0, 1), 0.012, 0.006, "raw_steel", n=16, centred=False, bevel=0.001)
        P.box((0.2, 0.797, 1.296), (0.24, 0.803, 1.302), "raw_steel", 0.001)


def carry_engine(pid):
    """Dead Iron's engine block with a pad cast on its left side for the oil pump, relief valve and distributor
    (they were bolted to nothing: the block's side is 5 cm in from them)."""
    ob = import_old(pid)
    P = Part(pid, pivot(pid), tags(pid))
    P.box((-0.181, 0.595, 1.045), (-0.128, 0.895, 1.215), "paint_engine", 0.004)
    for (y, z) in ((0.61, 1.06), (0.61, 1.20), (0.88, 1.06), (0.88, 1.20)):
        P.bolt((-0.181, y, z), (-1, 0, 0), "raw_steel", s=0.010, h=0.004, washer=False, stud=0)
    engine_detail(P)
    pad = P.build()
    pad.location = (0, 0, 0)
    for o in bpy.context.scene.objects:
        o.select_set(o in (ob, pad))
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.join()
    return ob


# ---------------------------------------------------------------------------------------------------------
# Parts carried over and changed (not modelled anew this round): `fixed` without Dead Iron's flat seats (the
# new seats added), `fixtures` with its roof-height pieces lowered with the roof and the six loose bars that
# floated over the roof taken off. Read from Data/Vehicles/scout and rewritten here so the rebuilt look is whole.
# ---------------------------------------------------------------------------------------------------------
def import_old(pid):
    path = os.path.join(ROOT, "Data", "Vehicles", "scout", "parts", pid + ".glb")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    obs = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    assert len(obs) == 1, (pid, obs)
    ob = obs[0]
    for o in [o for o in bpy.data.objects if o not in before and o is not ob]:
        bpy.data.objects.remove(o)
    ob.parent = None
    ob.location = (0, 0, 0)
    ob.rotation_mode = "XYZ"
    ob.rotation_euler = (0, 0, 0)
    ob.scale = (1, 1, 1)
    return ob


def components(bm):
    seen, out = set(), []
    for f in bm.faces:
        if f.index in seen:
            continue
        stack, comp = [f], []
        seen.add(f.index)
        while stack:
            g = stack.pop()
            comp.append(g)
            for e in g.edges:
                for h in e.link_faces:
                    if h.index not in seen:
                        seen.add(h.index)
                        stack.append(h)
        out.append(comp)
    return out


def d_of(v, piv):
    """Blender local point (part frame) to the design frame (absolute)."""
    return Vector((v.x + piv[0], v.z + piv[1], -v.y + piv[2]))


def carry_fixed():
    """Dead Iron's `fixed` with its six flat seat pieces taken out (the new seats go in)."""
    ob = import_old("fixed")
    piv = PARTS["fixed"]["pivot"]
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    mats = [m.name.split(".")[0] for m in me.materials]
    drop = []
    for comp in components(bm):
        tag = mats[comp[0].material_index]
        if tag != "canvas":
            continue
        drop += comp
    bmesh.ops.delete(bm, geom=list(set(drop)), context="FACES")
    # Dead Iron's flat rubber mats under the driver's and passenger's feet (the new ribbed ones replace them).
    bm.faces.ensure_lookup_table()
    drop = []
    for comp in components(bm):
        if mats[comp[0].material_index] != "rubber":
            continue
        ys = [d_of(v.co, piv).y for f in comp for v in f.verts]
        xs = [abs(d_of(v.co, piv).x) for f in comp for v in f.verts]
        if max(ys) < 0.667 and min(ys) > 0.655 and min(xs) > 0.4:
            drop += comp
    bmesh.ops.delete(bm, geom=list(set(drop)), context="FACES")
    bm.to_mesh(me)
    bm.free()
    return ob, len([1 for _ in range(1)])


def carry_fixtures():
    """Dead Iron's `fixtures`, unraised (raise_cab stretched it over 1.55 m), without the six bars that hung in
    the air over the roof."""
    ob = import_old("fixtures")
    piv = PARTS["fixtures"]["pivot"]
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    for v in bm.verts:
        d = d_of(v.co, piv)
        if d.y > RAISE_CUT + RAISE_UP / 2:
            v.co.z -= RAISE_UP
    bm.faces.ensure_lookup_table()
    mats = [m.name.split(".")[0] for m in me.materials]
    drop = []
    for comp in components(bm):
        ys = [d_of(v.co, piv).y for f in comp for v in f.verts]
        if mats[comp[0].material_index].split(".")[0] == "black_metal" and min(ys) > 1.95:
            drop += comp
            continue
        ps = [d_of(v.co, piv) for f in comp for v in f.verts]
        if all(-0.476 < p.x < 0.126 and 1.074 < p.y < 1.244 and 0.385 < p.z < 0.427 for p in ps):
            drop += comp     # (inside the switch panel: hidden, and touching nothing)
    bmesh.ops.delete(bm, geom=list(set(drop)), context="FACES")
    bm.to_mesh(me)
    bm.free()
    return ob


# ---------------------------------------------------------------------------------------------------------
# Finishing each part's mesh: UVs (box-projected, metres, the same texel density on every part), the rust
# boxes Dead Iron gave every piece (TEXCOORD_1 and _2: Docs/Condition.md), and the surface's colour (COLOR_0).
# ---------------------------------------------------------------------------------------------------------
def colours(pid):
    return {s["tag"]: s.get("color", [0.5, 0.5, 0.5]) for s in PARTS[pid]["surfaces"]}


def tag_materials(ob):
    """One slot per surface tag, each material named exactly as its tag (an imported part's materials come
    in as 'paint.001' where 'paint' is already taken)."""
    me = ob.data
    bases = [m.name.split(".")[0] for m in me.materials]
    order = list(dict.fromkeys(bases))
    remap = [order.index(b) for b in bases]
    idx = [remap[p.material_index] for p in me.polygons]
    me.materials.clear()
    for t in order:
        m = bpy.data.materials.get(t)
        if m is None:
            m = bpy.data.materials.new(t)
            if m.name != t:   # (an imported 'paint' renamed: take the name back)
                bpy.data.materials[t].name = t + "_old"
                m.name = t
        me.materials.append(m)
    for p, i in zip(me.polygons, idx):
        p.material_index = i


def finish_mesh(ob, pid):
    tag_materials(ob)
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    for name in list(me.uv_layers.keys()):
        pass
    uv0 = bm.loops.layers.uv.get("UVMap") or bm.loops.layers.uv.new("UVMap")
    uv1 = bm.loops.layers.uv.get("Rust1") or bm.loops.layers.uv.new("Rust1")
    uv2 = bm.loops.layers.uv.get("Rust2") or bm.loops.layers.uv.new("Rust2")
    for f in bm.faces:
        n = f.normal
        ax = max(range(3), key=lambda i: abs(n[i]))
        for lo in f.loops:
            p = lo.vert.co
            u, v = {0: (p.y, p.z), 1: (p.x, p.z), 2: (p.x, p.y)}[ax]
            lo[uv0].uv = (u, v)
    # Rust boxes per piece: distances to the piece's edges along its two longest ways.
    cols = colours(pid)
    mats = [m.name.split(".")[0] for m in me.materials]
    col = bm.loops.layers.float_color.get("Color") or bm.loops.layers.float_color.new("Color")
    bm.faces.ensure_lookup_table()
    for comp in components(bm):
        vs = {v for f in comp for v in f.verts}
        mn = Vector((min(v.co.x for v in vs), min(v.co.y for v in vs), min(v.co.z for v in vs)))
        mx = Vector((max(v.co.x for v in vs), max(v.co.y for v in vs), max(v.co.z for v in vs)))
        ext = mx - mn
        order = sorted(range(3), key=lambda i: -ext[i])
        A, B, C = order
        lying = C == 2     # thinnest way is Blender's z (design y): a piece lying flat
        c = cols.get(mats[comp[0].material_index], [0.5, 0.5, 0.5])
        for f in comp:
            for lo in f.loops:
                p = lo.vert.co
                loA, hiA, loB, hiB = p[A] - mn[A], mx[A] - p[A], p[B] - mn[B], mx[B] - p[B]
                if lying:
                    loB = -1.0 - loB
                lo[uv1].uv = (loA, hiA)
                lo[uv2].uv = (loB, hiB)
                lo[col] = (c[0], c[1], c[2], 1.0)
    bm.to_mesh(me)
    bm.free()
    me.uv_layers.active = me.uv_layers["UVMap"]
    for poly in me.polygons:
        poly.use_smooth = True
    me.set_sharp_from_angle(angle=math.radians(35))
    if "Color" in me.color_attributes:
        me.color_attributes.active_color = me.color_attributes["Color"]


def export(ob, pid, outdir):
    for o in bpy.context.scene.objects:
        o.select_set(False)
    loc = ob.location.copy()
    ob.location = (0, 0, 0)
    ob.name = pid
    ob.data.name = pid
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    path = os.path.join(outdir, pid + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, use_selection=True, export_format="GLB", export_yup=True, export_apply=True,
                              export_materials="EXPORT", export_vertex_color="ACTIVE", export_texcoords=True, export_normals=True,
                              export_extras=False, export_cameras=False, export_lights=False, export_animations=False)
    ob.location = loc
    return path


def stats(ob):
    me = ob.data
    me.calc_loop_triangles()
    ps = [v.co for v in me.vertices]
    mn = [min(p[i] for p in ps) for i in range(3)]
    mx = [max(p[i] for p in ps) for i in range(3)]
    # Blender local (x, y, z) -> design offset (x, z, -y)
    dmn = [mn[0], mn[2], -mx[1]]
    dmx = [mx[0], mx[2], -mn[1]]
    return len(me.loop_triangles), dmn, dmx


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    render = argv[argv.index("--render") + 1] if "--render" in argv else None
    only = set(argv[argv.index("--only") + 1].split(",")) if "--only" in argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []
    parts += build_roof()
    parts += mirror_x(build_side)("sideL", "sideR")
    parts += mirror_x(build_door)("doorL", "doorR")
    parts += build_tailgate()
    parts += build_spare()
    parts += mirror_x(build_wing)("wingL", "wingR")
    parts += mirror_x(build_inner_wing)("innerWingL", "innerWingR")
    parts += build_lid()
    parts += build_grille()
    parts += mirror_x(build_lamp)("lampL", "lampR")
    parts += build_scuttle()
    parts += build_screen_frame()
    parts += build_screen()
    parts += build_bumper()
    parts += mirror_x(build_mirror)("mirrorL", "mirrorR")
    parts += build_shell()
    parts += mirror_x(build_damper)("damper0", "damper1")
    parts += mirror_x(build_damper)("damper2", "damper3")
    parts += mirror_x(build_wheel)("wheel0", "wheel1")
    parts += mirror_x(build_wheel)("wheel2", "wheel3")
    parts += build_upgrades()
    objs = {}
    for P in parts:
        if only is None or P.id in only:
            body_detail(P)
            objs[P.id] = P.build()
    # fixed: Dead Iron's, without its flat seats and mats, joined with the new seats and mats.
    for pid in ("engine", "engineDiesel"):
        if only is None or pid in only:
            objs[pid] = carry_engine(pid)
    if only is not None and "fixed" not in only:
        fx = None
    else:
        fx, _ = carry_fixed()
    seats = Part("fixed", pivot("fixed"), tags("fixed"))
    build_fixed_extra(seats)
    build_chassis_extra(seats)
    if fx is not None:
        so = seats.build()
        so.location = (0, 0, 0)
        for o in bpy.context.scene.objects:
            o.select_set(o in (fx, so))
        bpy.context.view_layer.objects.active = fx
        bpy.ops.object.join()
        objs["fixed"] = fx
    if only is None or "fixtures" in only:
        objs["fixtures"] = carry_fixtures()
    # Every other part (the mechanical parts and the add-ons not modelled anew): the old mesh refined, its
    # round pieces turned truly round and its plates chamfered (kit_refine.py). Nothing moves.
    modelled = {P.id for P in parts} | {"engine", "engineDiesel", "fixed", "fixtures"}
    tally = {}
    for p in OLDV["parts"]:
        pid = p["id"]
        if pid in modelled or not p.get("file") or (only is not None and pid not in only):
            continue
        if pid.startswith("upg_") and p["bounds"]["min"][1] >= 1.5:
            continue        # stands on or under the roof: scout_roof.py moves it with the roof
        P = Part(pid, pivot(pid), tags(pid))
        kf.refine(P, os.path.join(ROOT, "Data", "Vehicles", "scout", p["file"]), tally)
        engine_detail(P)
        if P.pieces:
            objs[pid] = P.build()
    if tally:
        print("refined: %s" % tally)
    os.makedirs(os.path.join(OUT, "parts"), exist_ok=True)
    for pid, ob in objs.items():
        ob.location = (0, 0, 0)
        finish_mesh(ob, pid)
        export(ob, pid, os.path.join(OUT, "parts"))
        print("%-12s %6d triangles" % (pid, stats(ob)[0]))
    if render:
        for pid, ob in objs.items():
            p = pivot(pid)
            ob.location = kit.D(*p)
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(render, "scout_rebuild.blend"))


if __name__ == "__main__":
    main()

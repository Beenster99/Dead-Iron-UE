"""The Lomond Carrier rebuilt in Blender (the vehicle rebuild, stage B3; Docs/VehicleRebuild.md).

After the Scout pilot (blender/scout.py), the person, 2 Dec 2026: "the scout looks like a good start for the new way
to represent the vehicles. Its sufficiently more detailed but not so much different." So: every part keeps its
place, pivot and outline (Data/Vehicles/carrier/vehicle.json), in the raw industrial style: flat plate, folded
sheet, box and channel section, hard chamfered edges, rivets, bolts and weld seams; round only where the real thing
is round (wheels, lamps, hatch ring, pins, pipes). Nothing hangs in the air. Mirrors are rectangular.

    python3 Tools/vehicles/rebuild/blender/carrier.py [--render DIR]   (pip `bpy`, Python 3.13)
    python3 Tools/vehicles/rebuild/finish_vehicle.py carrier
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind carrier

The deck, its ramps (drawn by Haul/DITruckRamps from Data/Sim/Vehicles/carrier.json `deck`), the ramp control box
(`deck.control`, on its right side) and the winch box (Data/Fix/works.json `winchBox`, on its left side by the
tail) are not meshes of this truck: they stay where they were, and the rebuilt deck, kerb rails and beavertail
are at the same heights under them.
"""
import json
import math
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
import bmesh  # noqa: E402,F401
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_vehicle as kv  # noqa: E402
import kit_running as kr  # noqa: E402
from kit_vehicle import slab  # noqa: E402

T = kv.Truck("carrier")
DETAIL = "detail (the person, 2 Dec 2026 17:49: \"more details in everything and a more noticeable difference in materials\")"

# Surface tags a rebuilt part gains (changes.json addSurfaces): {part id: {tag}}.
ADDED = {}


def part(pid, *extra):
    """T.part with extra surface tags this part did not have (chrome bezels, rubber seals, lenses)."""
    P = T.part(pid)
    old = [x["tag"] for x in T.parts[pid]["surfaces"]]
    for t in extra:
        if t not in P.tags:
            P.tags.append(t)
        if t not in old:
            ADDED.setdefault(pid, set()).add(t)
    return P


def pair(left, right, fn, *extra):
    out = []
    for pid, s in ((left, 1.0), (right, -1.0)):
        P = part(pid, *extra)
        fn(P, s)
        out.append(P)
    return out


def quad_skin(P, pts, n, t, tag, bevel=0.0):
    return slab(P, pts, n, t, tag, bevel)


# ---------------------------------------------------------------------------------------------------------
# Cab roof: a pressed steel top, flat with chamfered facets round its edge, longitudinal pressed ribs, skirts
# down to the cab's top rails, an L drip rail riveted along each side, the round gunner's hatch (a real ring:
# round) with its bolted ring, lid, hinge and handle; inside, two roof bows, the dome light and the sun visor
# on its hangers.
# ---------------------------------------------------------------------------------------------------------
def build_roof():
    P = part("roof", "lamp_amber", "chrome")
    t = 0.003
    top, ch, skirt = 2.72, 2.695, 2.625
    xi, xo = 1.07, 1.10
    zf_i, zf_o, zb_i, zb_o = 1.37, 1.40, -0.15, -0.18
    slab(P, [(-xi, top, zb_i), (xi, top, zb_i), (xi, top, zf_i), (-xi, top, zf_i)], (0, 1, 0), t, "paint")
    for s in (1, -1):
        slab(P, [(s * xi, top, zb_i), (s * xi, top, zf_i), (s * xo, ch, zf_i), (s * xo, ch, zb_i)], (s, 1, 0), t, "paint")
    slab(P, [(-xi, top, zf_i), (xi, top, zf_i), (xi, ch, zf_o), (-xi, ch, zf_o)], (0, 1, 1), t, "paint")
    slab(P, [(-xi, top, zb_i), (xi, top, zb_i), (xi, ch, zb_o), (-xi, ch, zb_o)], (0, 1, -1), t, "paint")
    for sx in (1, -1):
        for (zi, zo) in ((zf_i, zf_o), (zb_i, zb_o)):
            P.hull([(sx * xi, top, zi), (sx * xo, ch, zi), (sx * xi, ch, zo), (sx * xo, ch, zo),
                    (sx * xi, top - t, zi), (sx * (xo - t), ch - t, zi), (sx * xi, ch - t, zo), (sx * (xo - t), ch - t, zo)], "paint", 0.0)
    for s in (1, -1):
        slab(P, [(s * xo, ch, zb_o), (s * xo, ch, zf_o), (s * xo, skirt, zf_o), (s * xo, skirt, zb_o)], (s, 0, 0), t, "paint")
    for (z, s) in ((zf_o, 1), (zb_o, -1)):
        slab(P, [(-xo, ch, z), (xo, ch, z), (xo, skirt, z), (-xo, skirt, z)], (0, 0, s), t, "paint")
    # Drip rails: L strip along each side, lip up, riveted, bolted where vehicle.json has the roof's bolts.
    for s in (1, -1):
        P.box((s * xo, 2.618, -0.17), (s * 1.13, 2.623, 1.39), "paint", 0.001)
        P.box((s * 1.124, 2.623, -0.17), (s * 1.13, 2.64, 1.39), "paint", 0.001)
        P.box((s * xo, 2.60, -0.17), (s * 1.106, 2.618, 1.39), "paint", 0.001)
        P.rivets((s * 1.1303, 2.632, -0.14), (s * 1.1303, 2.632, 1.36), 0.1, (s, 0, 0), "paint", r=0.004)
    for b in T.bolts("roof"):
        P.bolt((b.x, 2.61, b.z), (1 if b.x > 0 else -1, 0, 0), "paint_frame", s=0.012, h=0.005, stud=0)
    # Three amber marker lamps on the front skirt: a black housing, chrome rim, the lens.
    for x in (-0.25, 0.0, 0.25):
        P.box((x - 0.045, 2.632, 1.403), (x + 0.045, 2.688, 1.425), "black_metal", 0.003)
        P.box((x - 0.04, 2.637, 1.425), (x + 0.04, 2.683, 1.429), "chrome", 0.0012)
        P.box((x - 0.034, 2.642, 1.429), (x + 0.034, 2.678, 1.436), "lamp_amber", 0.002)
        for dx in (-0.036, 0.036):
            P.cyl((x + dx, 2.66, 1.429), (0, 0, 1), 0.0028, 0.0015, "chrome", n=10, centred=False, bevel=0.0003)
    # Pressed ribs along the top (where Dead Iron had them: clear of the hatch).
    for x in (0.72, 0.24, -0.90):
        P.prism([(x - 0.034, top - 0.001), (x - 0.022, top + 0.010), (x + 0.022, top + 0.010), (x + 0.034, top - 0.001)], "y", 0, 0, "paint") if False else None
        P.hull([(x + dx, y, z) for (dx, y) in ((-0.034, top - 0.001), (-0.022, top + 0.010), (0.022, top + 0.010), (0.034, top - 0.001)) for z in (-0.02, 1.17)], "paint", 0.001)
    # Rivets along the skirt's foot, front and back.
    for s in (1, -1):
        P.rivets((s * (xo + 0.0005), 2.65, zb_o + 0.04), (s * (xo + 0.0005), 2.65, zf_o - 0.04), 0.085, (s, 0, 0), "paint")
    P.rivets((-xo + 0.04, 2.65, zf_o + 0.0005), (xo - 0.04, 2.65, zf_o + 0.0005), 0.085, (0, 0, 1), "paint")
    P.rivets((-xo + 0.04, 2.65, zb_o - 0.0005), (xo - 0.04, 2.65, zb_o - 0.0005), 0.085, (0, 0, -1), "paint")
    # Hatch: the bolted ring through the roof, the lid (flat plate with a raised centre), hinge and handle.
    hc = Vector((-0.40, 0.0, 0.62))
    P.tube((hc.x, 2.727, hc.z), (0, 1, 0), 0.328, 0.292, 0.03, "paint", n=32)
    P.tube((hc.x, 2.739, hc.z), (0, 1, 0), 0.31, 0.296, 0.006, "paint_frame", n=32)
    for k in range(12):
        a = 2 * math.pi * (k + 0.5) / 12
        P.bolt((hc.x + 0.312 * math.cos(a), 2.742, hc.z + 0.312 * math.sin(a)), (0, 1, 0), "paint_frame", s=0.012, h=0.004, stud=0, washer=False)
    P.cyl((hc.x, 2.727, hc.z), (0, 1, 0), 0.290, 0.016, "paint", n=32, centred=False)
    P.cyl((hc.x, 2.743, hc.z), (0, 1, 0), 0.22, 0.009, "paint", n=32, centred=False, r2=0.205)
    P.box((hc.x - 0.08, 2.735, hc.z - 0.33), (hc.x + 0.08, 2.75, hc.z - 0.27), "paint_frame", 0.002)
    P.cyl((hc.x, 2.748, hc.z - 0.315), (1, 0, 0), 0.009, 0.16, "paint_frame", n=12)
    for x in (-0.47, -0.33):
        P.box((x - 0.01, 2.752, 0.49), (x + 0.01, 2.785, 0.51), "paint_frame", 0.002)
    P.box((-0.49, 2.78, 0.49), (-0.31, 2.80, 0.51), "paint_frame", 0.003)
    # Inside: roof bows, the dome light and the sun visor on two hangers.
    for z in (0.18, 1.06):
        P.box((-1.06, 2.68, z - 0.02), (1.06, top - t, z + 0.02), "paint", 0.002)
    P.box((-0.06, 2.62, 0.54), (0.06, top - t, 0.66), "black_metal", 0.002)
    P.box((-0.04, 2.60, 0.56), (0.04, 2.62, 0.64), "lamp_lens", 0.002)
    P.box((0.25, 2.590, 1.095), (0.75, 2.598, 1.225), "black_metal", 0.002)
    P.cyl((0.5, 2.606, 1.215), (1, 0, 0), 0.007, 0.5, "black_metal", n=10)
    for x in (0.28, 0.72):
        P.box((x - 0.01, 2.606, 1.205), (x + 0.01, top - t, 1.225), "black_metal", 0.001)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Cab sides: the frame round the door opening: the back post, the raked A pillar, the header and the sill, each
# folded sheet with its edge returns, rivets along the seams, the door's hinge leaves on the pillar, and the grab
# handle on its stand-offs.
# ---------------------------------------------------------------------------------------------------------
def build_cab_side(P, s):
    X = lambda x: s * x  # noqa: E731
    xi, xo = 1.065, 1.10
    # Back post (box section, a pressed rib up its face).
    P.box((X(xi), 1.122, -0.138), (X(xo), 2.62, 0.0), "paint", 0.003)
    P.box((X(xo), 1.20, -0.09), (X(xo + 0.003), 2.50, -0.05), "paint", 0.002)
    # A pillar: flat sheet in the cab's side, raked at the top to the screen.
    P.prism([(1.202, 1.122), (1.388, 1.122), (1.388, 2.07), (1.30, 2.62), (1.202, 2.62)], "x", X(xi), X(xo), "paint", 0.003)
    # Header over the door and the sill under it (channel, open side in).
    P.box((X(xi), 2.56, 0.0), (X(xo), 2.62, 1.202), "paint", 0.003)
    P.box((X(1.07), 1.09, 0.0), (X(1.105), 1.094, 1.202), "paint", 0.001)
    P.box((X(1.101), 1.094, 0.0), (X(1.105), 1.13, 1.202), "paint", 0.001)
    P.box((X(1.07), 1.126, 0.0), (X(1.105), 1.13, 1.202), "paint", 0.001)
    # Rivet lines down both posts and along the header.
    for z in (-0.12, -0.02, 1.225, 1.37):
        P.rivets((X(xo + 0.0003), 1.16, z), (X(xo + 0.0003), 2.04, z), 0.08, (s, 0, 0), "paint", r=0.0042)
    P.rivets((X(xo + 0.0003), 2.59, 0.03), (X(xo + 0.0003), 2.59, 1.17), 0.08, (s, 0, 0), "paint", r=0.0042)
    for b in T.bolts(P.id):
        P.bolt((X(xo), b.y, b.z), (s, 0, 0), "paint", s=0.013, h=0.006, stud=0)
    # Hinge leaves on the pillar for the door's two hinges.
    for (y0, y1) in ((1.315, 1.405), (1.795, 1.885)):
        P.box((X(xo), y0, 1.212), (X(xo + 0.005), y1, 1.29), "paint", 0.001)
        for y in (y0 + 0.02, y1 - 0.02):
            P.bolt((X(xo + 0.005), y, 1.255), (s, 0, 0), "paint", s=0.010, h=0.004, stud=0, washer=False)
    # Rubber seal round the door opening (on the posts, header and sill, where the door shuts).
    P.box((X(1.066), 1.13, -0.004), (X(1.099), 2.56, 0.004), "rubber", 0.0008)
    P.box((X(1.066), 1.13, 1.198), (X(1.099), 2.56, 1.206), "rubber", 0.0008)
    P.box((X(1.066), 2.552, 0.004), (X(1.099), 2.56, 1.198), "rubber", 0.0008)
    # Grab handle (round bar: a real bar) on two welded stand-offs.
    zc = 1.28
    P.cyl((X(1.15), 2.33, zc), (0, 1, 0), 0.011, 0.32, "paint_frame", n=10)
    for y in (2.18, 2.48):
        P.box((X(xo), y - 0.011, zc - 0.011), (X(1.15), y + 0.011, zc + 0.011), "paint_frame", 0.002)
        P.box((X(xo), y - 0.025, zc - 0.022), (X(xo + 0.005), y + 0.025, zc + 0.022), "paint_frame", 0.001)
        P.weld((X(xo + 0.005), y - 0.011, zc - 0.011), (X(xo + 0.005), y + 0.011, zc - 0.011), "paint_frame", w=0.005, h=0.002, n=(s, 0, -1))


# ---------------------------------------------------------------------------------------------------------
# Doors: a box door (outer skin, rim, inner panel) with two pressed ribs, the waist rail, the window frame
# (posts and top rail in folded section, the glass wound down as Dead Iron had it), the hinge leaves and knuckles,
# the outside handle and lock, and inside the trim card, pull bar and window winder.
# ---------------------------------------------------------------------------------------------------------
def build_door(P, s):
    X = lambda x: s * x  # noqa: E731
    z0, z1 = 0.008, 1.192
    xo, xi = 1.112, 1.07
    P.box((X(xo - 0.004), 1.13, z0), (X(xo), 1.95, z1), "paint", 0.0015)
    P.box((X(xi), 1.13, z0), (X(xo - 0.004), 1.134, z1), "paint", 0.001)
    P.box((X(xi), 1.134, z0), (X(xo - 0.004), 1.93, z0 + 0.004), "paint", 0.001)
    P.box((X(xi), 1.134, z1 - 0.004), (X(xo - 0.004), 1.93, z1), "paint", 0.001)
    P.box((X(xi), 1.134, z0 + 0.004), (X(xi + 0.004), 1.93, z1 - 0.004), "paint", 0.001)
    for (y, h) in ((1.585, 0.025), (1.33, 0.018)):
        P.hull([(X(xo), y - h, z0 + 0.06), (X(xo + 0.007), y - h * 0.6, z0 + 0.06), (X(xo + 0.007), y + h * 0.6, z0 + 0.06), (X(xo), y + h, z0 + 0.06),
                (X(xo), y - h, z1 - 0.06), (X(xo + 0.007), y - h * 0.6, z1 - 0.06), (X(xo + 0.007), y + h * 0.6, z1 - 0.06), (X(xo), y + h, z1 - 0.06)], "paint", 0.0)
    # Waist rail.
    P.box((X(1.08), 1.93, 0.01), (X(1.116), 1.962, 1.19), "paint", 0.002)
    P.rivets((X(1.1163), 1.946, 0.04), (X(1.1163), 1.946, 1.16), 0.09, (s, 0, 0), "paint", r=0.0038)
    # Window frame: posts and top rail, glass channels.
    P.box((X(1.072), 1.962, 1.155), (X(1.11), 2.558, 1.192), "paint", 0.002)
    P.box((X(1.072), 1.962, 0.008), (X(1.11), 2.558, 0.045), "paint", 0.002)
    P.box((X(1.07), 2.52, 0.01), (X(1.112), 2.56, 1.19), "paint", 0.002)
    for (za, zb) in ((0.045, 0.053), (1.147, 1.155)):
        P.box((X(1.082), 1.962, za), (X(1.094), 2.52, zb), "paint_frame", 0.0008)
    P.box((X(1.082), 2.512, 0.045), (X(1.094), 2.52, 1.155), "paint_frame", 0.0008)
    # The glass as Dead Iron had it: the driver's wound down, the passenger's up.
    P.box((X(1.086), 1.952, 0.045), (X(1.090), 2.01 if s > 0 else 2.512, 1.155), "glass", 0.0005)
    # Hinges: leaf on the door, knuckles (round) and pin; bolts where vehicle.json has the door's.
    for (y0, y1) in ((1.315, 1.405), (1.795, 1.885)):
        P.box((X(xo), y0, 1.10), (X(xo + 0.006), y1, 1.19), "paint", 0.001)
        P.box((X(1.1), y0, 1.19), (X(1.124), y1, 1.198), "paint", 0.001)
        P.cyl((X(1.119), (y0 + y1) / 2, 1.203), (0, 1, 0), 0.009, y1 - y0, "paint", n=12)
        P.cyl((X(1.119), (y0 + y1) / 2, 1.203), (0, 1, 0), 0.004, y1 - y0 + 0.014, "raw_steel", n=8)
    for b in T.bolts(P.id):
        P.bolt((X(xo + 0.006), b.y, b.z), (s, 0, 0), "paint", s=0.011, h=0.004, stud=0, washer=False)
    # Outside handle (chrome): escutcheon on four screws, a pull on two posts, the lock barrel with its keyhole.
    P.box((X(xo), 1.796, 0.066), (X(xo + 0.004), 1.834, 0.204), "chrome", 0.0012)
    for (y, z) in ((1.80, 0.072), (1.83, 0.072), (1.80, 0.198), (1.83, 0.198)):
        P.cyl((X(xo + 0.004), y, z), (s, 0, 0), 0.0028, 0.0015, "chrome", n=12, centred=False, bevel=0.0003)
    P.beam((X(1.130), 1.815, 0.085), (X(1.130), 1.815, 0.170), 0.016, 0.008, "chrome", up=(s, 0, 0))
    for z in (0.088, 0.167):
        P.box((X(xo + 0.004), 1.809, z - 0.006), (X(1.127), 1.821, z + 0.006), "chrome", 0.001)
    P.cyl((X(xo + 0.004), 1.815, 0.186), (s, 0, 0), 0.0095, 0.009, "chrome", n=24, centred=False, bevel=0.0008)
    P.box((X(xo + 0.0125), 1.8115, 0.1855), (X(xo + 0.0135), 1.8185, 0.1865), "rubber", 0.0)
    # Rubber seals: round the window opening in the frame, and round the door's inner edge where it shuts.
    P.box((X(1.074), 1.962, 0.045), (X(1.082), 2.512, 0.053), "rubber", 0.0008)
    P.box((X(1.074), 1.962, 1.147), (X(1.082), 2.512, 1.155), "rubber", 0.0008)
    P.box((X(1.074), 2.504, 0.053), (X(1.082), 2.512, 1.147), "rubber", 0.0008)
    P.box((X(1.074), 1.962, 0.053), (X(1.082), 1.970, 1.147), "rubber", 0.0008)
    P.box((X(1.066), 1.14, 0.012), (X(1.070), 1.15, 1.188), "rubber", 0.0008)
    P.box((X(1.066), 1.15, 0.012), (X(1.070), 2.55, 0.022), "rubber", 0.0008)
    P.box((X(1.066), 1.15, 1.178), (X(1.070), 2.55, 1.188), "rubber", 0.0008)
    # Inside: trim card on studs, pull bar on two posts, window winder.
    P.box((X(1.062), 1.23, 0.07), (X(xi), 1.87, 1.13), "canvas", 0.002)
    for (y, z) in ((1.25, 0.09), (1.25, 1.11), (1.85, 0.09), (1.85, 1.11), (1.25, 0.6), (1.85, 0.6)):
        P.cyl((X(1.0615), y, z), (-s, 0, 0), 0.006, 0.002, "raw_steel", n=10, bevel=0.0005)
    P.box((X(1.01), 1.69, 0.672), (X(1.03), 1.71, 0.958), "paint_frame", 0.003)
    for z in (0.69, 0.92):
        P.box((X(1.03), 1.692, z), (X(1.062), 1.708, z + 0.02), "paint_frame", 0.001)
    P.box((X(1.058), 1.522, 0.268), (X(1.062), 1.552, 0.298), "raw_steel", 0.001)
    # Inside lever on a chrome rose, under the window.
    P.cyl((X(1.062), 1.75, 0.16), (-s, 0, 0), 0.02, 0.004, "chrome", n=24, centred=False, bevel=0.0008)
    P.beam((X(1.052), 1.75, 0.16), (X(1.052), 1.75, 0.27), 0.014, 0.008, "chrome", up=(s, 0, 0))
    P.box((X(1.054), 1.744, 0.155), (X(1.062), 1.756, 0.165), "chrome", 0.001)
    P.beam((X(1.05), 1.537, 0.283), (X(1.05), 1.505, 0.245), 0.010, 0.008, "raw_steel", up=(s, 0, 0))
    P.cyl((X(1.04), 1.503, 0.243), (s, 0, 0), 0.008, 0.02, "raw_steel", n=10)
    # Rivets round the skin's edge.
    P.rivets((X(xo + 0.0003), 1.16, z0 + 0.016), (X(xo + 0.0003), 1.90, z0 + 0.016), 0.08, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(xo + 0.0003), 1.16, z1 - 0.016), (X(xo + 0.0003), 1.90, z1 - 0.016), 0.08, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(xo + 0.0003), 1.15, z0 + 0.05), (X(xo + 0.0003), 1.15, z1 - 0.05), 0.08, (s, 0, 0), "paint", r=0.0038)


# ---------------------------------------------------------------------------------------------------------
# Cab back: the panel in pieces round the rear window, pressed vertical stiffeners, the window's rubber-and-
# steel surround and glass, the two work lamps on bolted arms facing the deck, rivets and the cab bolts.
# ---------------------------------------------------------------------------------------------------------
def build_cab_back():
    P = part("cabBack", "rubber")
    zb, zf = -0.14, -0.105
    W, wx0, wy0, wy1 = 1.098, 0.50, 2.03, 2.47
    P.box((-W, 1.12, zb), (W, wy0, zb + 0.003), "paint", 0.0015)
    P.box((-W, wy1, zb), (W, 2.63, zb + 0.003), "paint", 0.0015)
    for s in (1, -1):
        P.box((s * wx0, wy0, zb), (s * W, wy1, zb + 0.003), "paint", 0.0015)
        P.box((s * (W - 0.004), 1.12, zb + 0.003), (s * W, 2.63, zf), "paint", 0.001)
    P.box((-W, 1.12, zb + 0.003), (W, 1.124, zf), "paint", 0.001)
    P.box((-W, 2.626, zb + 0.003), (W, 2.63, zf), "paint", 0.001)
    for x in (-0.82, -0.3, 0.3, 0.82):
        P.hull([(x + dx, y, z) for dx, z in ((-0.03, zb), (-0.018, zb - 0.007), (0.018, zb - 0.007), (0.03, zb)) for y in (1.18, 1.97)], "paint", 0.0)
    # Window surround (black) and glass.
    P.box((-wx0, 2.03, -0.148), (wx0, 2.055, -0.095), "black_metal", 0.002)
    P.box((-wx0, 2.445, -0.148), (wx0, 2.47, -0.095), "black_metal", 0.002)
    for s in (1, -1):
        P.box((s * 0.46, 2.055, -0.148), (s * wx0, 2.445, -0.095), "black_metal", 0.002)
    P.box((-0.46, 2.055, -0.124), (0.46, 2.445, -0.120), "glass", 0.0005)
    for (a, b) in (((-0.46, 2.055), (0.46, 2.067)), ((-0.46, 2.433), (0.46, 2.445)), ((-0.46, 2.067), (-0.448, 2.433)), ((0.448, 2.067), (0.46, 2.433))):
        P.box((a[0], a[1], -0.152), (b[0], b[1], -0.118), "rubber", 0.002)
    # Work lamps: square steel housing, lens, rim, on a cranked bolted arm.
    for s in (1, -1):
        x = s * 0.78
        P.box((x - 0.107, 2.418, -0.36), (x + 0.107, 2.582, -0.24), "black_metal", 0.004)
        P.box((x - 0.107, 2.418, -0.379), (x + 0.107, 2.582, -0.36), "black_metal", 0.002)
        P.box((x - 0.07, 2.431, -0.373), (x + 0.06, 2.536, -0.366), "raw_steel", 0.001)
        P.box((x - 0.06, 2.441, -0.374), (x + 0.05, 2.526, -0.372), "glass", 0.0005)
        for k in range(4):
            yy = 2.452 + 0.022 * k
            P.box((x - 0.06, yy, -0.3745), (x + 0.05, yy + 0.003, -0.3735), "raw_steel", 0.0)
        P.box((s * 0.766, 2.484, -0.264), (s * 0.798, 2.528, -0.148), "black_metal", 0.002)
        P.box((s * 0.75, 2.47, -0.148), (s * 0.814, 2.54, -0.14), "black_metal", 0.001)
        for yy in (2.48, 2.53):
            P.bolt((s * 0.782, yy, -0.148), (0, 0, -1), "raw_steel", s=0.010, h=0.004, stud=0, washer=False)
        P.cyl((x, 2.506, -0.24), (1, 0, 0), 0.008, 0.06, "raw_steel", n=10)
    # Rivets and the cab-back bolts.
    for x in (-1.07, 1.07):
        P.rivets((x, 1.16, zb - 0.0003), (x, 2.60, zb - 0.0003), 0.09, (0, 0, -1), "paint", r=0.004)
    P.rivets((-1.04, 2.60, zb - 0.0003), (1.04, 2.60, zb - 0.0003), 0.09, (0, 0, -1), "paint", r=0.004)
    for b in T.bolts("cabBack"):
        P.bolt((b.x, b.y, zb), (0, 0, -1), "raw_steel", s=0.014, h=0.006, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Headboard: two box-section posts on welded foot plates, the top rail, the guard sheet with pressed ribs and
# top-hat stiffeners, four square-tube bars over it to the top rail, gussets, welds and the bolts.
# ---------------------------------------------------------------------------------------------------------
def build_headboard():
    P = T.part("headboard")
    zb, zf = -0.40, -0.32
    for s in (1, -1):
        P.box((s * 1.12, 1.362, -0.398), (s * 1.198, 2.42, -0.322), "paint", 0.004)
        P.box((s * 1.105, 1.35, zb), (s * 1.198, 1.362, zf), "paint", 0.002)
        P.weld((s * 1.12, 1.363, -0.398), (s * 1.198, 1.363, -0.398), "paint", w=0.006, h=0.003, n=(0, 1, -1))
        P.prism([(-0.396, 1.362), (-0.396, 1.50), (-0.324, 1.362)], "x", s * 1.105, s * 1.112, "paint", 0.0)
    P.box((-1.196, 2.42, zb), (1.196, 2.50, zf), "paint", 0.004)
    P.box((-1.12, 1.35, -0.38), (1.12, 2.10, -0.377), "paint", 0.0015)
    P.box((-1.12, 2.075, -0.38), (1.12, 2.10, -0.345), "paint", 0.0015)
    for y in (1.55, 1.82):
        P.hull([(x, y + dy, z) for x in (-1.12, 1.12) for (dy, z) in ((-0.04, -0.377), (-0.025, -0.348), (0.025, -0.348), (0.04, -0.377))], "paint", 0.001)
    for x in (-0.80, -0.40, 0.0, 0.40, 0.80):
        P.hull([(x + dx, y, z) for (dx, z) in ((-0.03, -0.38), (-0.018, -0.386), (0.018, -0.386), (0.03, -0.38)) for y in (1.40, 2.04)], "paint", 0.0)
    for x in (-0.6, -0.2, 0.2, 0.6):
        P.box((x - 0.019, 2.10, -0.38), (x + 0.019, 2.42, -0.344), "paint_frame", 0.003)
        P.weld((x - 0.019, 2.101, -0.381), (x + 0.019, 2.101, -0.381), "paint_frame", w=0.005, h=0.002, n=(0, 1, -1))
        P.weld((x - 0.019, 2.419, -0.381), (x + 0.019, 2.419, -0.381), "paint_frame", w=0.005, h=0.002, n=(0, -1, -1))
    P.rivets((-1.08, 2.088, -0.3805), (1.08, 2.088, -0.3805), 0.1, (0, 0, -1), "paint", r=0.004)
    for b in T.bolts("headboard"):
        P.bolt((b.x, b.y, zb), (0, 0, -1), "paint", s=0.016, h=0.007, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Windscreen: the raked frame (posts and rails in box section), glazing beads, the two parked wipers on their
# motors, rivets and bolts; the glass halves in the same rake.
# ---------------------------------------------------------------------------------------------------------
RAKE = -0.1656     # dz / dy of the screen


def zf_screen(y):
    """The windscreen frame's front face (z) at height y."""
    return 1.393 + RAKE * (y - 2.045)


def raked_box(P, x0, x1, y0, y1, d0, d1, tag, bevel=0.002):
    """A box in the screen's rake: x from x0 to x1, y from y0 to y1, z from front face - d1 to front face - d0."""
    pts = []
    for x in (x0, x1):
        for y in (y0, y1):
            for d in (d0, d1):
                pts.append((x, y, zf_screen(y) - d))
    return P.hull(pts, tag, bevel)


def build_screen_frame():
    P = part("screenFrame", "rubber")
    for (x0, x1) in ((1.01, 1.096), (-1.096, -1.01), (-0.03, 0.03)):
        raked_box(P, x0, x1, 2.045, 2.635, 0.0, 0.06, "paint")
    raked_box(P, -1.092, 1.092, 2.05, 2.115, 0.003, 0.06, "paint")
    raked_box(P, -1.094, 1.094, 2.58, 2.64, 0.0, 0.06, "paint")
    for (x0, x1) in ((0.03, 1.01), (-1.01, -0.03)):
        raked_box(P, x0, x1, 2.115, 2.139, -0.004, 0.02, "paint", 0.001)
        raked_box(P, x0, x1, 2.556, 2.58, -0.004, 0.02, "paint", 0.001)
        # The rubber gasket round each pane, its lip over the glass.
        raked_box(P, x0, x1, 2.135, 2.147, -0.007, 0.046, "rubber", 0.0015)
        raked_box(P, x0, x1, 2.548, 2.560, -0.007, 0.046, "rubber", 0.0015)
        raked_box(P, x0, x0 + 0.012, 2.135, 2.560, -0.007, 0.046, "rubber", 0.0015)
        raked_box(P, x1 - 0.012, x1, 2.135, 2.560, -0.007, 0.046, "rubber", 0.0015)
    for s in (1, -1):
        # Wiper motor boss on the bottom rail, arm and blade parked along it.
        P.box((s * 0.141, 2.083, zf_screen(2.105) - 0.01), (s * 0.179, 2.127, zf_screen(2.105) + 0.015), "paint_frame", 0.003)
        P.cyl((s * 0.16, 2.12, zf_screen(2.12) + 0.006), (0, -RAKE, 1), 0.009, 0.018, "paint_frame", n=12)
        P.beam((s * 0.16, 2.135, zf_screen(2.135) + 0.004), (s * 0.60, 2.135, zf_screen(2.135) + 0.004), 0.012, 0.005, "paint_frame", up=(0, -RAKE, 1))
        # Blade: a steel carrier with its claws, the rubber squeegee on the glass; the arm's spring.
        P.box((s * 0.379, 2.150, zf_screen(2.150) + 0.004), (s * 0.861, 2.157, zf_screen(2.150) + 0.009), "rubber", 0.0005)
        P.box((s * 0.385, 2.146, zf_screen(2.146) + 0.009), (s * 0.855, 2.161, zf_screen(2.146) + 0.013), "black_metal", 0.001)
        for x in (0.42, 0.52, 0.62, 0.72, 0.82):
            P.box((s * x - 0.006, 2.144, zf_screen(2.144) + 0.007), (s * x + 0.006, 2.163, zf_screen(2.144) + 0.012), "black_metal", 0.0008)
        P.box((s * 0.58, 2.140, zf_screen(2.140) + 0.013), (s * 0.66, 2.176, zf_screen(2.140) + 0.016), "black_metal", 0.001)
        P.cyl((s * 0.26, 2.135, zf_screen(2.135) + 0.012), (1, 0, 0), 0.005, 0.12, "black_metal", n=10)
        P.rivets((s * 1.053, 2.15, zf_screen(2.15) + 0.0003), (s * 1.053, 2.53, zf_screen(2.53) + 0.0003), 0.08, (0, -RAKE, 1), "paint", r=0.0038)
    P.rivets((-0.98, 2.61, zf_screen(2.61) + 0.0003), (0.98, 2.61, zf_screen(2.61) + 0.0003), 0.1, (0, -RAKE, 1), "paint", r=0.0038)
    for b in T.bolts("screenFrame"):
        P.bolt((b.x, b.y, zf_screen(b.y)), (0, -RAKE, 1), "paint", s=0.012, h=0.005, stud=0, washer=False)
    return [P]


def build_screen(P, s):
    xa, xb = sorted((s * 0.03, s * 1.01))
    pts = [(x, y, zf_screen(y) - 0.041 + d) for x in (xa, xb) for y in (2.115, 2.58) for d in (0.0, 0.005)]
    P.hull(pts, "glass", 0.0005)


# ---------------------------------------------------------------------------------------------------------
# Scuttle: the cowl top under the screen (top plate, front and back returns, its rivet line), and the two
# louvred vent doors on the cab's front with their handles.
# ---------------------------------------------------------------------------------------------------------
def build_scuttle():
    P = part("scuttle", "brass", "rubber")
    P.box((-1.094, 2.066, 1.20), (1.094, 2.07, 1.44), "paint", 0.0015)
    P.box((-1.094, 2.01, 1.436), (1.094, 2.066, 1.44), "paint", 0.001)
    P.box((-1.094, 2.03, 1.20), (1.094, 2.066, 1.204), "paint", 0.001)
    P.rivets((-1.06, 2.07, 1.42), (1.06, 2.07, 1.42), 0.08, (0, 1, 0), "paint", r=0.0036)
    for b in T.bolts("scuttle"):
        P.bolt((b.x, 2.07, b.z), (0, 1, 0), "paint", s=0.012, h=0.005, stud=0)
    for s in (1, -1):
        x0, x1 = sorted((s * 0.72, s * 1.0))
        # The vent's frame on the cab front, the mesh in it, its rubber seal.
        P.box((x0, 1.62, 1.39), (x1, 1.632, 1.40), "paint", 0.001)
        P.box((x0, 1.848, 1.39), (x1, 1.86, 1.40), "paint", 0.001)
        P.box((x0, 1.632, 1.39), (x0 + 0.012, 1.848, 1.40), "paint", 0.001)
        P.box((x1 - 0.012, 1.632, 1.39), (x1, 1.848, 1.40), "paint", 0.001)
        P.mesh_grid(x0 + 0.012, x1 - 0.012, 1.632, 1.848, 1.391, 0.012, 0.0018, "paint_frame", depth=0.0015)
        P.box((x0 + 0.006, 1.626, 1.40), (x1 - 0.006, 1.854, 1.403), "rubber", 0.0008)
        # The flap: a flat plate hung on a hinge along its top, propped open 10 degrees on two stays.
        a = math.radians(10)
        top, L = 1.857, 0.23
        foot = (top - L * math.cos(a), 1.403 + L * math.sin(a))
        P.hull([(x, y, z) for x in (x0 + 0.004, x1 - 0.004) for (y, z) in ((top, 1.403), (foot[0], foot[1]), (top, 1.407), (foot[0], foot[1] + 0.004))], "paint", 0.0012)
        P.hull([(x, y, z) for x in (x0 + 0.004, x1 - 0.004) for (y, z) in ((foot[0], foot[1]), (foot[0], foot[1] + 0.004), (foot[0] - 0.012, foot[1] - 0.001), (foot[0] - 0.012, foot[1] + 0.003))], "paint", 0.0008)
        for k in range(4):
            xa = x0 + 0.02 + (x1 - x0 - 0.04) * k / 4
            P.cyl((xa + (x1 - x0 - 0.04) / 8, top + 0.004, 1.407), (1, 0, 0), 0.006, (x1 - x0 - 0.04) / 4 - 0.004, "paint", n=12)
        P.cyl(((x0 + x1) / 2, top + 0.004, 1.407), (1, 0, 0), 0.0025, x1 - x0 - 0.02, "brass", n=8)
        for x in (x0 + 0.03, x1 - 0.03):
            P.beam((x, 1.70, 1.40), (x, 1.70 + 0.03, 1.403 + (top - 1.73) * math.tan(a) - 0.001), 0.006, 0.004, "paint_frame", up=(1, 0, 0))
        xc = s * 0.86
        P.box((xc - 0.02, foot[0] + 0.01, foot[1] + 0.004), (xc + 0.02, foot[0] + 0.04, foot[1] + 0.009), "paint_frame", 0.001)
        P.box((xc - 0.012, foot[0] + 0.013, foot[1] + 0.009), (xc + 0.012, foot[0] + 0.037, foot[1] + 0.02), "paint_frame", 0.002)
        # Washer nozzle on the cowl top: a brass body on a rubber pad, its jet aimed up the glass; the hose under.
        xn = s * 0.42
        P.box((xn - 0.016, 2.07, 1.33), (xn + 0.016, 2.073, 1.36), "rubber", 0.0008)
        P.box((xn - 0.009, 2.073, 1.336), (xn + 0.009, 2.088, 1.354), "brass", 0.002)
        P.cyl((xn, 2.083, 1.336), (0, 0.5, -1), 0.0035, 0.012, "brass", n=10, centred=False)
        P.cyl((xn, 2.067, 1.345), (0, -1, 0), 0.004, 0.03, "rubber", n=10, centred=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Bonnet: the top in three flat facets (sheet with turned-down edges, transverse pressed ribs, a piano hinge down
# its centre), and the side panels (skin with two rows of pressed louvres, an inner stiffening frame, top hinge
# knuckles and the bottom catch).
# ---------------------------------------------------------------------------------------------------------
def build_bonnet_top():
    P = T.part("bonnetTop")
    t = 0.003
    B, F = 1.40, 2.96
    c = {B: (0.30, 1.91, 0.63, 1.81), F: (0.24, 1.87, 0.50, 1.75)}
    cb, cf = c[B], c[F]
    slab(P, [(-cb[0], cb[1], B), (cb[0], cb[1], B), (cf[0], cf[1], F), (-cf[0], cf[1], F)], (0, 1, 0), t, "paint")
    for s in (1, -1):
        slab(P, [(s * cb[0], cb[1], B), (s * cb[2], cb[3], B), (s * cf[2], cf[3], F), (s * cf[0], cf[1], F)], (s * 0.3, 1, 0), t, "paint")
        # Turned-down outer edge (to Dead Iron's 2.5 cm).
        slab(P, [(s * cb[2], cb[3], B), (s * cf[2], cf[3], F), (s * cf[2], cf[3] - 0.025, F), (s * cb[2], cb[3] - 0.025, B)], (s, 0, 0), t, "paint")
    for (z, (xi, yi, xo, yo), n) in ((B, cb, -1), (F, cf, 1)):
        slab(P, [(-xi, yi, z), (xi, yi, z), (xi, yi - 0.022, z), (-xi, yi - 0.022, z)], (0, 0, n), t, "paint")
        for s in (1, -1):
            slab(P, [(s * xi, yi, z), (s * xo, yo, z), (s * xo, yo - 0.022, z), (s * xi, yi - 0.022, z)], (0, 0, n), t, "paint")
    # Transverse pressed ribs on the side facets.
    for z in (1.70, 2.18, 2.66):
        f = (z - B) / (F - B)
        xi, yi = cb[0] + (cf[0] - cb[0]) * f, cb[1] + (cf[1] - cb[1]) * f
        xo, yo = cb[2] + (cf[2] - cb[2]) * f, cb[3] + (cf[3] - cb[3]) * f
        for s in (1, -1):
            a, b = Vector((s * (xi + 0.03), yi - (yi - yo) * 0.03 / (xo - xi) + 0.0005, z)), Vector((s * (xo - 0.03), yo + (yi - yo) * 0.03 / (xo - xi) + 0.0005, z))
            P.hull([a + Vector((0, 0, dz)) for dz in (-0.022, 0.022)] + [b + Vector((0, 0, dz)) for dz in (-0.022, 0.022)]
                   + [a + Vector((0, 0.006, dz)) for dz in (-0.012, 0.012)] + [b + Vector((0, 0.006, dz)) for dz in (-0.012, 0.012)], "paint", 0.0)
    # Piano hinge down the centre: two leaves and the knuckles (round) in turn.
    yb, yf = cb[1], cf[1]
    hy = lambda z: yb + (yf - yb) * (z - B) / (F - B) + 0.004  # noqa: E731
    for s in (1, -1):
        P.hull([(s * x, hy(z), z) for x in (0.002, 0.011) for z in (B + 0.002, F - 0.002)] + [(s * x, hy(z) + 0.002, z) for x in (0.002, 0.011) for z in (B + 0.002, F - 0.002)], "paint", 0.0)
    n = 13
    for k in range(n):
        za, zb_ = B + 0.01 + (F - B - 0.02) * k / n, B + 0.01 + (F - B - 0.02) * (k + 1) / n - 0.004
        P.cyl((0.0, hy((za + zb_) / 2) + 0.009, (za + zb_) / 2), (0, 0, 1), 0.0065, zb_ - za, "paint", n=10)
    # Hold-down tabs on the hinge (Dead Iron's three), each with a bolt.
    for z in (1.65, 2.18, 2.71):
        P.box((-0.05, hy(z) + 0.001, z - 0.03), (0.05, hy(z) + 0.006, z + 0.03), "paint", 0.001)
        for x in (-0.035, 0.035):
            P.bolt((x, hy(z) + 0.006, z), (0, 1, 0), "paint", s=0.009, h=0.003, stud=0, washer=False)
    # Rivets along the outer edges.
    for s in (1, -1):
        P.rivets((s * (cb[2] + 0.0003), cb[3] - 0.012, B + 0.04), (s * (cf[2] + 0.0003), cf[3] - 0.012, F - 0.04), 0.09, (s, 0, 0), "paint", r=0.0036)
    for b in T.bolts("bonnetTop"):
        P.bolt((b.x, b.y + 0.002, b.z), (b.x * 0.3, 1, 0), "paint", s=0.011, h=0.004, stud=0)
    return [P]


def build_bonnet_side(P, s):
    X = lambda x: s * x  # noqa: E731
    B, F = 1.412, 2.948
    xo = lambda z: 0.651 + (0.523 - 0.651) * (z - B) / (F - B)  # noqa: E731
    yt = lambda z: 1.806 + (1.746 - 1.806) * (z - B) / (F - B)  # noqa: E731
    y0 = 1.31
    t = 0.003
    P.hull([(X(xo(z) - d), y, z) for z in (B, F) for d in (0.0, t) for y in (y0, yt(z))], "paint", 0.0015)
    # Inner stiffening frame: top, bottom, ends (channel).
    for (ya, yb) in ((y0, y0 + 0.03), (None, None)):
        pass
    P.hull([(X(xo(z) - d), y, z) for z in (B, F) for d in (t, 0.022) for y in (y0, y0 + 0.004)], "paint", 0.0)
    P.hull([(X(xo(z) - d), y, z) for z in (B, F) for d in (t, 0.022) for y in (yt(z) - 0.004, yt(z))], "paint", 0.0)
    for z in (B, F - 0.004, (B + F) / 2):
        P.hull([(X(xo(zz) - d), y, zz) for zz in (z, z + 0.004) for d in (t, 0.022) for y in (y0, yt(zz))], "paint", 0.0)
    # Two rows of pressed louvres, the slot behind each (dark).
    for (za, zb) in ((2.19, 2.69), (1.65, 2.15)):
        for k in range(6):
            y = 1.40 + 0.045 * k
            pts, slot = [], []
            for z in (za, zb):
                x = xo(z)
                pts += [(X(x), y + 0.014, z), (X(x), y - 0.014, z), (X(x + 0.009), y - 0.012, z), (X(x + 0.004), y + 0.010, z)]
                slot += [(X(x + 0.0002), y - 0.010, z + (0.006 if z == za else -0.006)), (X(x + 0.0002), y + 0.008, z + (0.006 if z == za else -0.006)),
                         (X(x + 0.0012), y - 0.010, z + (0.006 if z == za else -0.006)), (X(x + 0.0012), y + 0.008, z + (0.006 if z == za else -0.006))]
            P.hull(pts, "paint", 0.0)
            P.hull(slot, "black_metal", 0.0)
    # Top hinge knuckles (round) along the top edge.
    for k in range(4):
        z = B + 0.15 + (F - B - 0.3) * k / 3
        P.cyl((X(xo(z) - 0.012), yt(z) + 0.004, z), (0, 0, 1), 0.007, 0.12, "paint", n=10)
        P.box((X(xo(z) - 0.02), yt(z) - 0.03, z - 0.06), (X(xo(z) - 0.004), yt(z), z + 0.06), "paint", 0.001)
    # Bottom catch: plate, toggle lever and its two pins.
    zc = 2.18
    x = xo(zc)
    P.box((X(x), 1.37, 2.082), (X(x + 0.004), 1.389, 2.279), "paint_frame", 0.001)
    P.box((X(x + 0.004), 1.374, 2.12), (X(x + 0.016), 1.386, 2.245), "paint_frame", 0.002)
    for z in (2.11, 2.25):
        P.cyl((X(x + 0.01), 1.38, z), (s, 0, 0), 0.008, 0.02, "paint_frame", n=10)
    for b in T.bolts(P.id):
        P.bolt((X(xo(b.z)), min(b.y, yt(b.z) - 0.015), b.z), (s, 0, 0), "paint", s=0.010, h=0.004, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Grille: the shroud (folded side cheeks and faceted top, as Dead Iron's outline), eight flat bars between top and
# bottom rails, the woven mesh behind, the starting-handle boss, the apron under it with a pressed rib, and bolts.
# ---------------------------------------------------------------------------------------------------------
def build_grille():
    P = part("grille", "chrome")
    z0, z1 = 2.96, 3.09
    for s in (1, -1):
        P.box((s * 0.47, 0.98, z0), (s * 0.5, 1.75, z1), "paint", 0.003)
        P.hull([(s * x, y, z) for (x, y) in ((0.5, 1.75), (0.3, 1.88), (0.30, 1.85), (0.47, 1.73)) for z in (z0, z1)], "paint", 0.002)
    P.box((-0.3, 1.85, z0), (0.3, 1.88, z1), "paint", 0.002)
    P.box((-0.47, 0.98, z0), (0.47, 1.005, z1), "paint", 0.002)
    # Front frame: top and bottom rails, side stiles.
    P.box((-0.45, 1.04, 3.092), (0.45, 1.075, 3.125), "paint", 0.003)
    P.box((-0.45, 1.78, 3.09), (0.45, 1.815, 3.125), "paint", 0.003)
    for s in (1, -1):
        P.box((s * 0.43, 1.005, 3.06), (s * 0.47, 1.85, 3.09), "paint", 0.002)
    for x in (0.054, 0.161, 0.269, 0.376):
        for s in (1, -1):
            P.box((s * x - 0.014, 1.075, 3.094), (s * x + 0.014, 1.78, 3.12), "paint", 0.002)
    P.mesh_grid(-0.43, 0.43, 1.075, 1.78, 3.09, 0.02, 0.0024, "black_metal", depth=0.0025)
    # Maker's badge (chrome) on the shroud's top: a plate with raised letter blocks, two screws.
    P.box((-0.13, 1.83, 3.09), (0.13, 1.872, 3.094), "chrome", 0.0012)
    for k in range(6):
        x = -0.10 + 0.04 * k
        P.box((x - 0.012, 1.838, 3.094), (x + 0.012, 1.864, 3.097), "chrome", 0.0006)
    for x in (-0.122, 0.122):
        P.cyl((x, 1.851, 3.094), (0, 0, 1), 0.003, 0.002, "chrome", n=10, centred=False, bevel=0.0003)
    P.tube((0.0, 1.01, 3.095), (0, 0, 1), 0.04, 0.022, 0.012, "black_metal", n=16)
    # Apron.
    P.box((-0.46, 0.72, 3.02), (0.46, 0.98, 3.025), "paint", 0.0015)
    P.box((-0.46, 0.72, 3.025), (0.46, 0.725, 3.06), "paint", 0.001)
    for s in (1, -1):
        P.box((s * 0.455, 0.725, 3.025), (s * 0.46, 0.98, 3.06), "paint", 0.001)
    P.hull([(x, y, z) for x in (-0.40, 0.40) for (y, z) in ((0.83, 3.017), (0.84, 3.012), (0.87, 3.012), (0.88, 3.017))], "paint", 0.0)
    P.rivets((-0.43, 0.74, 3.0253), (0.43, 0.74, 3.0253), 0.08, (0, 0, 1), "paint", r=0.0036)
    for b in T.bolts("grille"):
        P.bolt((b.x, b.y, z1), (0, 0, 1), "paint", s=0.013, h=0.005, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Headlamps: a round steel bucket and stepped bezel (round: the lamp is), fluted lens, the brush guard of flat bars
# in front, the mounting arms to the grille's cheek, and the pedestal with its bolted foot.
# ---------------------------------------------------------------------------------------------------------
def build_lamp(P, s):
    X = lambda x: s * x  # noqa: E731
    c = Vector((X(0.78), 1.52, 0.0))
    P.cyl((c.x, c.y, 2.88), (0, 0, 1), 0.112, 0.15, "paint", n=64, r2=0.118, centred=False, bevel=0.002)
    P.sweep_ring(Vector((c.x, c.y, 3.028)), (0, 0, 1), [(0.119, 0.0), (0.119, 0.010), (0.113, 0.022), (0.100, 0.022), (0.100, 0.017), (0.108, 0.008), (0.108, 0.0)], "chrome", n=64)
    P.sweep_ring(Vector((c.x, c.y, 3.024)), (0, 0, 1), [(0.110, 0.0), (0.1185, 0.0), (0.1185, 0.005), (0.110, 0.005)], "rubber", n=64)
    # Reflector bowl behind the lens (chrome), the bulb's collar at its centre.
    P.sweep_ring(Vector((c.x, c.y, 2.95)), (0, 0, 1), [(0.03, 0.0), (0.034, 0.0), (0.099, 0.084), (0.095, 0.086), (0.026, 0.004)], "chrome", n=64)
    P.cyl((c.x, c.y, 3.036), (0, 0, 1), 0.101, 0.012, "lamp_lens", n=64, centred=False, bevel=0.0015)
    for k in range(9):
        x = -0.08 + 0.02 * k
        h = math.sqrt(max(0.0, 0.096 ** 2 - x ** 2))
        P.box((c.x + x - 0.008, c.y - h, 3.0475), (c.x + x + 0.008, c.y + h, 3.0525), "lamp_lens", 0.0)
    # Guard: three horizontal bars and two posts on tabs off the bezel.
    for y in (1.465, 1.52, 1.575):
        P.box((X(0.66) if s > 0 else X(0.9), y - 0.006, 3.06), (X(0.9) if s > 0 else X(0.66), y + 0.006, 3.075), "paint_frame", 0.002)
    for x in (0.66, 0.9):
        P.box((X(x) - 0.006, 1.455, 3.062), (X(x) + 0.006, 1.585, 3.074), "paint_frame", 0.002)
        P.box((X(x) - 0.006, 1.514, 2.99), (X(x) + 0.006, 1.526, 3.068), "paint_frame", 0.001)
    # Arms to the grille cheek (flat bar, two), bolted at the cheek.
    for y in (1.509, 1.531):
        P.beam((X(0.48), y, 2.92), (X(0.69), y, 2.92), 0.016, 0.006, "paint", up=(0, 0, 1))
    P.box((X(0.48), 1.498, 2.902), (X(0.50), 1.542, 2.938), "paint", 0.001)
    P.box((X(0.66), 1.49, 2.90), (X(0.69), 1.55, 2.94), "paint", 0.001)
    # Pedestal from the bucket's underside to its foot, the foot bolted (vehicle.json's first screw).
    P.beam((c.x, 1.42, 2.93), (c.x, 1.304, 2.83), 0.04, 0.014, "paint", up=(0, 0.6, -0.8))
    P.box((c.x - 0.021, 1.289, 2.813), (c.x + 0.021, 1.30, 2.86), "paint", 0.001)
    for b in T.bolts(P.id):
        if b.y < 1.4:   # the foot's bolt: a cast boss from the foot plate up to its seat
            P.hull([(x, y, z) for x in (min(c.x, b.x) - 0.016, max(c.x, b.x) + 0.016) for y in (1.289, b.y)
                    for z in (2.813, b.z + 0.016)], "paint", 0.001)
        P.bolt(b, (0, 1, 0) if b.y < 1.4 else (0, 0, 1), "paint", s=0.010, h=0.004, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Front wings: a faceted arch of flat sheet (rear foot, the vertical back facet, the 45 degree corner, the flat top,
# the front slopes) with its outer lip turned down, rivets along the lip, the round side marker on its plinth, and
# the stay from the wing's nose to the frame.
# ---------------------------------------------------------------------------------------------------------
ARCH = [(1.07, 0.76), (1.31, 0.82), (1.31, 1.27), (1.51, 1.47), (2.49, 1.47), (2.77, 1.30), (2.87, 0.98)]


def build_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    t = 0.004
    for (z0, y0), (z1, y1) in zip(ARCH[:-1], ARCH[1:]):
        d = Vector((0, y1 - y0, z1 - z0)).normalized()
        n = Vector((0, d.z, -d.y))   # outward (up / back)
        if n.y < 0 or (abs(n.y) < 1e-6 and n.z > 0):
            n = -n
        if z0 == 1.31 and z1 == 1.31:
            n = Vector((0, 0, -1))
        pts = []
        for (z, y) in ((z0, y0), (z1, y1)):
            for x in (0.7, 1.22):
                pts += [(X(x), y, z), (X(x), y - n.y * t, z - n.z * t)]
        P.hull(pts, "paint", 0.0015)
        # The outer lip turned down 4 cm, its edge folded in.
        lip = []
        for (z, y) in ((z0, y0), (z1, y1)):
            for x in (1.198, 1.232):
                lip += [(X(x), y + n.y * 0.007, z + n.z * 0.007), (X(x), y - n.y * 0.045, z - n.z * 0.045)]
        P.hull(lip, "paint", 0.0015)
        P.rivets((X(1.2323), y0 - n.y * 0.02, z0 - n.z * 0.02), (X(1.2323), y1 - n.y * 0.02, z1 - n.z * 0.02), 0.075, (s, 0, 0), "paint", r=0.0038, ends=False)
    # Rear foot turned out.
    P.box((X(0.75), 0.707, 1.07), (X(1.232), 0.711, 1.11), "paint", 0.001)
    # Side marker on a stamped plinth.
    P.box((X(1.10), 1.46, 2.33), (X(1.14), 1.47, 2.37), "paint", 0.001)
    P.box((X(1.105), 1.47, 2.335), (X(1.135), 1.50, 2.365), "paint", 0.001)
    P.cyl((X(1.12), 1.50, 2.355), (0, 1, 0), 0.044, 0.006, "chrome", n=48, centred=False, bevel=0.0012)
    P.cyl((X(1.12), 1.506, 2.355), (0, 1, 0), 0.038, 0.034, "lamp_amber", n=48, centred=False, bevel=0.003, r2=0.03)
    # Stay from the wing's nose to the frame horn (flat bar with turned-over ends).
    P.beam((X(0.80), 1.00, 2.83), (X(0.46), 0.90, 3.10), 0.022, 0.008, "paint_frame", up=(0, 1, 0))
    P.box((X(0.792), 0.985, 2.822), (X(0.808), 1.011, 2.845), "paint_frame", 0.001)
    P.box((X(0.452), 0.889, 3.085), (X(0.468), 0.915, 3.108), "paint_frame", 0.001)
    for b in T.bolts(P.id):
        P.cyl(b, (0, -1, 0), 0.013, 0.03, "paint", n=24, centred=False, bevel=0.001)   # spacer down into the wing
        P.bolt(b, (0, 1, 0), "paint", s=0.011, h=0.004, stud=0, washer=False)


def build_inner_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    P.box((X(0.458), 0.98, 1.40), (X(0.462), 1.308, 2.96), "paint", 0.0015)
    P.box((X(0.462), 1.285, 1.40), (X(0.642), 1.289, 2.96), "paint", 0.0012)
    P.box((X(0.462), 0.98, 1.40), (X(0.482), 0.984, 2.96), "paint", 0.001)
    # The infill between the bonnet side and the wing: top plate, ends and its stiffening ribs.
    P.box((X(0.47), 1.466, 1.51), (X(0.71), 1.47, 2.49), "paint", 0.0012)
    P.box((X(0.47), 1.289, 1.51), (X(0.474), 1.466, 2.49), "paint", 0.001)
    for z in (1.51, 2.486):
        P.box((X(0.474), 1.289, z), (X(0.71), 1.466, z + 0.004), "paint", 0.001)
    for z in (1.80, 2.20):
        P.hull([(X(x), y, zz) for x in (0.49, 0.69) for (y, zz) in ((1.47, z - 0.02), (1.474, z - 0.01), (1.474, z + 0.01), (1.47, z + 0.02))], "paint", 0.0)
    for z in (1.6, 2.0, 2.4, 2.8):
        P.hull([(X(xx), y, zz) for (xx, y) in ((0.462, 1.0), (0.462, 1.27), (0.478, 1.27)) for zz in (z - 0.01, z + 0.01)], "paint", 0.0)
    for b in T.bolts(P.id):
        if abs(b.x) < 0.5:   # a welded boss from the plate out to the bolt's seat
            P.box((X(0.461), b.y - 0.016, b.z - 0.016), (b.x, b.y + 0.016, b.z + 0.016), "paint", 0.001)
        P.bolt(b, (s, 0, 0) if abs(b.x) < 0.5 else (0, 1, 0), "paint", s=0.011, h=0.004, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Front bumper: a heavy box of folded plate with chamfered ends, its top plate, the two bumperettes standing up in
# front (where the tow hooks hang), gussets, welds and its bolts.
# ---------------------------------------------------------------------------------------------------------
def build_bumper():
    P = T.part("bumper")
    for s in (1, -1):
        pass
    prof = [(-1.17, 3.24), (1.17, 3.24), (1.17, 3.30), (1.08, 3.37), (-1.08, 3.37), (-1.17, 3.30)]
    P.prism([(x, z) for (x, z) in prof], "y", 0.73, 0.734, "paint", 0.0015)
    P.prism([(x, z) for (x, z) in prof], "y", 0.946, 0.95, "paint", 0.0015)
    # Front web, back web, chamfered ends.
    P.box((-1.08, 0.734, 3.366), (1.08, 0.946, 3.37), "paint", 0.0015)
    P.box((-1.17, 0.734, 3.24), (1.17, 0.946, 3.244), "paint", 0.0015)
    for s in (1, -1):
        P.hull([(s * x, y, z) for (x, z) in ((1.08, 3.37), (1.17, 3.30), (1.08 - 0.004, 3.366), (1.17 - 0.004, 3.298)) for y in (0.734, 0.946)], "paint", 0.0012)
        P.box((s * 1.166, 0.734, 3.244), (s * 1.17, 0.946, 3.30), "paint", 0.0012)
        P.weld((s * 1.08, 0.95, 3.37), (s * 1.17, 0.95, 3.30), "paint", w=0.007, h=0.003)
        # Bumperette: box of plate standing proud of the face, its gusset and weld.
        x0, x1 = sorted((s * 0.47, s * 0.57))
        P.box((x0, 0.66, 3.37), (x1, 1.04, 3.42), "paint", 0.004)
        P.weld((x0, 0.951, 3.37), (x1, 0.951, 3.37), "paint", w=0.007, h=0.003, n=(0, 1, 1))
        P.prism([(3.37, 0.95), (3.37, 0.965), (3.25, 0.95)], "x", s * 0.515, s * 0.525, "paint", 0.0) if False else None
    # Top plate (Dead Iron's tread strip) with a raised anti-slip bar pattern.
    P.box((-1.12, 0.95, 3.25), (1.12, 0.958, 3.36), "paint", 0.0015)
    for k in range(22):
        x = -1.05 + 0.1 * k
        if abs(abs(x) - 0.52) < 0.07:
            continue
        P.box((x - 0.02, 0.958, 3.27 + (0.01 if k % 2 else 0.0)), (x + 0.02, 0.965, 3.33 + (0.01 if k % 2 else 0.0)), "paint", 0.001)
    for b in T.bolts("bumper"):
        z = 3.42 if abs(b.x) < 0.6 else 3.37 - (0.0 if abs(b.x) < 1.07 else 0.0)
        P.bolt((b.x, b.y, z), (0, 0, 1), "paint", s=0.019, h=0.008, stud=0.006)
    for x in (-0.95, -0.2, 0.2, 0.95):
        P.bolt((x, 0.80, 3.37), (0, 0, 1), "paint", s=0.016, h=0.006, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Mirrors: rectangular heads (the person, 2 Dec 2026), a pressed back with flat chamfered edges, the glass in a
# steel rim facing back, two arms of square tube to foot plates bolted to the A pillar (bolts as vehicle.json), and
# the diagonal brace.
# ---------------------------------------------------------------------------------------------------------
def build_mirror(P, s):
    X = lambda x: s * x  # noqa: E731
    hx0, hx1, hy0, hy1 = 1.335, 1.505, 2.056, 2.483
    zg = 1.329
    # Back shell (pressed: flat back stepped in).
    P.hull([(X(x), y, z) for x in (hx0, hx1) for y in (hy0, hy1) for z in (1.333, 1.362)]
           + [(X(x), y, 1.373) for x in (hx0 + 0.016, hx1 - 0.016) for y in (hy0 + 0.016, hy1 - 0.016)], "paint_frame", 0.003)
    # Rim and glass (facing its back).
    for (a, b) in (((hx0, hy0), (hx1, hy0 + 0.008)), ((hx0, hy1 - 0.008), (hx1, hy1)), ((hx0, hy0), (hx0 + 0.008, hy1)), ((hx1 - 0.008, hy0), (hx1, hy1))):
        P.box((X(a[0]), a[1], 1.327), (X(b[0]), b[1], 1.333), "paint_frame", 0.0008)
    P.box((X(hx0 + 0.008), hy0 + 0.008, 1.325), (X(hx1 - 0.008), hy1 - 0.008, zg), "raw_steel", 0.0)
    # Foot plates on the pillar with their bolts, the two arms, the brace.
    bolts = T.bolts(P.id)
    for (ya, yb) in ((2.081, 2.151), (2.388, 2.458)):
        P.box((X(1.098), ya, 1.325), (X(1.106), yb, 1.375), "black_metal", 0.001)
    for b in bolts:
        P.bolt((X(1.106), b.y, b.z), (s, 0, 0), "black_metal", s=0.010, h=0.004, stud=0.004, washer=True)
    for y in (2.116, 2.4235):
        P.beam((X(1.106), y, 1.35), (X(1.345), y, 1.35), 0.021, 0.021, "paint_frame", up=(0, 0, 1))
        P.weld((X(1.106), y - 0.0105, 1.3605), (X(1.106), y + 0.0105, 1.3605), "paint_frame", w=0.005, h=0.002, n=(s, 0, 1))
    P.beam((X(1.16), 2.127, 1.35), (X(1.32), 2.413, 1.35), 0.016, 0.014, "paint_frame", up=(0, 0, 1))
    for y in (2.116, 2.4235):
        P.box((X(1.325), y - 0.015, 1.335), (X(1.355), y + 0.015, 1.365), "paint_frame", 0.002)


# ---------------------------------------------------------------------------------------------------------
# Kerb rails: a rolled angle along the deck's edge and the outer rub rail in channel, stake pockets between them,
# the lashing rings on welded staples (round: rings are), rivets and the bolts.
# ---------------------------------------------------------------------------------------------------------
def build_kerb(P, s):
    X = lambda x: s * x  # noqa: E731
    z0, z1 = -6.0, -0.324
    # Kerb angle on the deck: the upstand and its foot.
    P.box((X(1.13), 1.35, z0), (X(1.2), 1.36, z1), "paint", 0.0015)
    P.box((X(1.19), 1.36, z0), (X(1.2), 1.44, z1), "paint", 0.0015)
    P.box((X(1.13), 1.43, z0), (X(1.2), 1.44, z1), "paint", 0.0015)
    P.box((X(1.13), 1.36, z0), (X(1.14), 1.43, z1), "paint", 0.0012)
    # Rub rail under the deck edge (channel, open side in).
    P.box((X(1.193), 1.13, z0), (X(1.2), 1.298, z1), "paint", 0.0015)
    P.box((X(1.18), 1.13, z0), (X(1.193), 1.136, z1), "paint", 0.001)
    P.box((X(1.18), 1.292, z0), (X(1.193), 1.298, z1), "paint", 0.001)
    # Stake pockets and the end caps.
    for z in [-0.6 - 0.6 * k for k in range(9)]:
        if any(abs(z - r) < 0.12 for r in (-1.2, -2.7, -4.2, -5.7)):
            continue
        P.box((X(1.2), 1.16, z - 0.035), (X(1.205), 1.29, z + 0.035), "paint", 0.0012) if False else None
        P.box((X(1.14), 1.4405, z - 0.035), (X(1.19), 1.4425, z + 0.035), "raw_steel", 0.0)
    for z in (z0, z1 - 0.006):
        P.box((X(1.13), 1.13, z), (X(1.2), 1.44, z + 0.006), "paint", 0.001)
    # Lashing rings on staples welded to the rub rail.
    for zc in (-1.2, -2.7, -4.2, -5.7):
        P.box((X(1.2), 1.262, zc - 0.03), (X(1.214), 1.282, zc + 0.03), "raw_steel", 0.002)
        P.weld((X(1.2), 1.282, zc - 0.03), (X(1.2), 1.282, zc + 0.03), "raw_steel", w=0.005, h=0.002, n=(s, 1, 0))
        P.tube((X(1.22), 1.23, zc), (1, 0, 0), 0.062, 0.050, 0.022, "raw_steel", n=20)
    P.rivets((X(1.2003), 1.214, -0.4), (X(1.2003), 1.214, -5.92), 0.15, (s, 0, 0), "paint", r=0.0045)
    for b in T.bolts(P.id):
        P.bolt((X(1.165), 1.44, b.z), (0, 1, 0), "paint", s=0.016, h=0.0035, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Mud flaps: ribbed rubber sheet in a steel clamp bar (as the flap's own rubber: the flap has no steel tag), bolted.
# ---------------------------------------------------------------------------------------------------------
def build_flap(P, s):
    X = lambda x: s * x  # noqa: E731
    x0, x1 = sorted((X(0.74), X(1.18)))
    P.box((x0, 0.5, -6.54), (x1, 1.26, -6.528), "rubber", 0.002)
    for k in range(6):
        y = 0.56 + 0.07 * k
        P.box((x0 + 0.02, y, -6.528), (x1 - 0.02, y + 0.012, -6.522), "rubber", 0.001)
    P.box((x0, 1.22, -6.54), (x1, 1.30, -6.52), "rubber", 0.002)
    for b in T.bolts(P.id):
        P.bolt((b.x, 1.26, -6.52), (0, 0, 1), "rubber", s=0.013, h=0.004, stud=0)


# ---------------------------------------------------------------------------------------------------------
# Shell (stays on with the body): the cab's front bulkhead with stiffeners, the dash top, the engine cover hump in
# folded plate, the fuel tank (flat sided with chamfered corners, as Dead Iron's), its straps and saddles to the
# frame, the two air tanks on brackets, and the beavertail's side skirts.
# ---------------------------------------------------------------------------------------------------------
def build_shell():
    P = T.part("shell")
    # Bulkhead and dash top.
    P.box((-1.098, 1.12, 1.35), (1.098, 2.05, 1.354), "paint", 0.0015)
    P.box((-1.098, 1.12, 1.386), (1.098, 2.05, 1.39), "paint", 0.0015)
    for x in (-1.096, -0.55, 0.55, 1.092):
        P.box((x, 1.12, 1.354), (x + 0.004, 2.05, 1.386), "paint", 0.001)
    P.box((-1.098, 1.12, 1.354), (1.098, 1.124, 1.386), "paint", 0.001)
    P.box((-1.065, 2.01, 1.24), (1.065, 2.05, 1.35), "paint", 0.002)
    P.rivets((-1.06, 1.60, 1.3503), (1.06, 1.60, 1.3503), 0.12, (0, 0, -1), "paint", r=0.004)
    # Engine cover hump: folded top, sides, the sloped front.
    P.box((-0.31, 1.246, 0.07), (0.27, 1.25, 0.93), "paint", 0.0015)
    for x in (-0.31, 0.266):
        P.box((x, 1.15, 0.07), (x + 0.004, 1.246, 0.93), "paint", 0.001)
    P.box((-0.31, 1.15, 0.07), (0.27, 1.246, 0.074), "paint", 0.001)
    P.box((-0.27, 1.15, 0.93), (0.25, 1.45, 1.35), "paint", 0.002)
    for (x, z) in ((-0.29, 0.1), (0.25, 0.1), (-0.29, 0.9), (0.25, 0.9)):
        P.bolt((x, 1.25, z), (0, 1, 0), "paint", s=0.011, h=0.004, stud=0, washer=False)
    # Fuel tank: octagonal flat-sided tank (the old one's section), end plates with seams, two straps, filler.
    c = Vector((0.86, 0.82, 0.0))
    r, ch = 0.27, 0.07

    def octa(rr, cc):
        return [(c.x + sx * rr, c.y + sy * (rr - cc)) for (sx, sy) in ((1, 1), (1, -1), (-1, -1), (-1, 1))] + \
               [(c.x + sx * (rr - cc), c.y + sy * rr) for (sx, sy) in ((1, 1), (1, -1), (-1, -1), (-1, 1))]
    pts = []
    for (rr, z) in ((r - 0.035, -1.255), (r, -1.215), (r, -0.345), (r - 0.035, -0.305)):
        pts += [(x, y, z) for (x, y) in octa(rr, ch)]
    P.hull(pts, "paint", 0.003)
    for z in (-1.215, -0.345):
        P.hull([(x, y, zz) for (x, y) in octa(r + 0.004, ch) for zz in (z - 0.004, z + 0.004)], "paint", 0.001)
    for z in (-1.0, -0.56):
        P.hull([(x, y, zz) for (x, y) in octa(r + 0.006, ch + 0.002) for zz in (z - 0.02, z + 0.02)], "paint", 0.001)
        P.box((0.59, 0.55, z - 0.02), (0.60, 1.09, z + 0.02), "paint", 0.001)
    P.box((1.0, 1.06, -0.565), (1.04, 1.10, -0.475), "paint", 0.002)
    P.cyl((1.02, 1.10, -0.52), (0, 1, 0), 0.045, 0.04, "paint", n=16, centred=False)
    # Saddle brackets from the tank to the frame rail (x 0.455).
    for z in (-1.0, -0.56):
        P.box((0.455, 0.98, z - 0.02), (0.59, 1.04, z + 0.02), "paint", 0.002)
        P.box((0.455, 0.70, z - 0.02), (0.475, 1.04, z + 0.02), "paint", 0.002)
        for y in (0.88, 1.01):
            P.bolt((0.455, y, z), (-1, 0, 0), "paint", s=0.012, h=0.005, stud=0.005)
    # Air tanks (round: they are) on strap brackets to the rails.
    for s in (1, -1):
        P.cyl((s * 0.78, 0.74, -1.22), (1, 0, 0), 0.095, 0.38, "paint", n=20)
        for x in (0.66, 0.90):
            P.box((s * x - 0.012, 0.64, -1.30), (s * x + 0.012, 0.84, -1.296), "paint", 0.001) if False else None
            P.hull([(s * x + dx, 0.74 + 0.1 * math.cos(a), -1.22 + 0.1 * math.sin(a)) for dx in (-0.012, 0.012) for a in [math.pi * k / 8 for k in range(9)]], "paint", 0.0)
        xa, xb = sorted((s * 0.455, s * 0.6))
        P.box((xa, 0.82, -1.245), (xb, 0.84, -1.195), "paint", 0.002)
    # Beavertail skirts.
    for s in (1, -1):
        x0, x1 = sorted((s * 1.132, s * 1.198))
        P.box((x0, 0.753, -7.3), (x1, 1.44, -5.912), "paint", 0.002) if False else None
        P.prism([(-7.3, 0.902), (-7.3, 0.98), (-5.912, 1.44), (-5.912, 1.29)], "x", s * 1.193, s * 1.198, "paint", 0.0015)
        P.prism([(-7.3, 0.753), (-7.3, 0.902), (-5.912, 1.29), (-5.912, 1.13)], "x", s * 1.193, s * 1.198, "paint", 0.0015)
        # Its inner plate and the folded top and bottom, a box section like Dead Iron's block.
        P.prism([(-7.3, 0.753), (-7.3, 0.98), (-5.912, 1.44), (-5.912, 1.13)], "x", s * 1.132, s * 1.137, "paint", 0.0015)
        for (ya, yb) in ((0.98, 1.44), (0.753, 1.13)):
            P.hull([(x, y + dy, z) for x in (s * 1.132, s * 1.198) for (y, z) in ((ya, -7.3), (yb, -5.912)) for dy in (-0.005, 0.0)], "paint", 0.001)
        P.box((s * 1.132, 0.753, -7.3), (s * 1.198, 0.759, -7.29), "paint", 0.001)
        P.rivets((s * 1.1983, 0.84, -7.25), (s * 1.1983, 1.26, -5.96), 0.12, (s, 0, 0), "paint", r=0.0045)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# `fixed`: Dead Iron's, with the deck, beavertail, cab floor and the flat seats and mats taken out; in their place the
# deck of steel plate (anti-slip bars welded across, an edge channel), the beavertail in plate on its own bearers,
# the cab floor in chequer plate, ribbed rubber mats and the seats (canvas over sprung frames, pleated in flat
# panels). Heights kept: deck top 1.35, beavertail as the rail, cab floor 1.15, cushions' tops 1.645.
# ---------------------------------------------------------------------------------------------------------
DECK_Z0, DECK_Z1 = -6.0, -0.32
BT_Z0, BT_Z1 = -7.3, -5.985
DECK_Y = 1.35


def bt_y(z):
    """The beavertail's top at z: from the deck's crest at 5.985 m behind the axle line down to the tail."""
    return 1.35 + (z - BT_Z1) * (1.35 - 0.98) / (BT_Z1 - BT_Z0)


def carry_fixed():
    ob = T.import_old("fixed")

    def keep(tag, pts):
        xs, ys, zs = [p.x for p in pts], [p.y for p in pts], [p.z for p in pts]
        mn, mx = (min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))
        if tag == "canvas":
            return False                                                   # the flat seats
        if tag == "rubber" and mn[1] > 1.14 and mx[1] < 1.16:
            return False                                                   # the flat mats
        if tag == "paint" and mx[0] - mn[0] > 2.3 and mn[1] > 1.29 and mx[1] < 1.36:
            return False                                                   # the deck slab
        if tag == "paint" and mx[0] - mn[0] > 2.3 and mn[2] < -7.2 and mx[2] < -5.9:
            return False                                                   # the beavertail slab
        if tag == "paint" and mx[0] - mn[0] > 2.1 and mn[1] > 1.10 and mx[1] < 1.16:
            return False                                                   # the cab floor slab
        if tag in ("paint", "paint_frame") and min(abs(x) for x in xs) > 0.44 and mx[1] < 1.0 and mn[2] > 0.1 and mx[2] < 1.1:
            return False                                                   # the cab steps
        if mn[0] > -0.35 and mx[0] < 0.35 and mn[1] > 1.34 and mx[1] < 2.0 and mn[2] > -0.90 and mx[2] < -0.41:
            return False                                                   # the deck winch
        if min(abs(x) for x in xs) > 0.46 and max(abs(x) for x in xs) < 0.58 and mn[1] > 0.83 and mx[1] < 0.91 and mn[2] > -1.40 and mx[2] < -1.26:
            return False                                                   # brackets that held nothing (the air tanks have their own)
        return True
    return T.drop_pieces(ob, "fixed", keep)


def seat(P, x0, x1, z0, z1, ytop, back_z0, back_z1, back_top):
    """A seat on its frame: the cushion (pleated flat panels), the back, the steel frame and its legs to the floor."""
    P.box((x0, ytop - 0.11, z0), (x1, ytop - 0.012, z1), "canvas", 0.01)
    n = 4
    w = (z1 - z0 - 0.02) / n
    for k in range(n):
        za = z0 + 0.01 + k * w
        P.hull([(x0 + 0.014, ytop - 0.014, za + 0.004), (x1 - 0.014, ytop - 0.014, za + 0.004), (x0 + 0.014, ytop - 0.014, za + w - 0.004), (x1 - 0.014, ytop - 0.014, za + w - 0.004),
                (x0 + 0.022, ytop, za + 0.012), (x1 - 0.022, ytop, za + 0.012), (x0 + 0.022, ytop, za + w - 0.012), (x1 - 0.022, ytop, za + w - 0.012)], "canvas", 0.002)
    P.box((x0, ytop + 0.002, back_z0), (x1, back_top, back_z1 - 0.012), "canvas", 0.01)
    nb = 4
    h = (back_top - ytop - 0.05) / nb
    for k in range(nb):
        ya = ytop + 0.03 + k * h
        P.hull([(x0 + 0.014, ya + 0.004, back_z1 - 0.012), (x1 - 0.014, ya + 0.004, back_z1 - 0.012), (x0 + 0.014, ya + h - 0.004, back_z1 - 0.012), (x1 - 0.014, ya + h - 0.004, back_z1 - 0.012),
                (x0 + 0.022, ya + 0.012, back_z1), (x1 - 0.022, ya + 0.012, back_z1), (x0 + 0.022, ya + h - 0.012, back_z1), (x1 - 0.022, ya + h - 0.012, back_z1)], "canvas", 0.002)
    # Frame (round tube: real tube) under the cushion and up the back, legs to the floor, a cross brace.
    for x in (x0 + 0.02, x1 - 0.02):
        zb = back_z0 - 0.012
        P.cyl((x, ytop - 0.12, (zb + z1 - 0.005) / 2), (0, 0, 1), 0.012, z1 - 0.005 - zb, "paint_frame", n=10)
        # The back's top bracket, bolted to the cab's back panel.
        P.box((x - 0.015, back_top - 0.06, -0.138), (x + 0.015, back_top - 0.03, zb), "paint_frame", 0.001)
        P.cyl((x, (ytop - 0.12 + back_top) / 2, back_z0 - 0.012), (0, 1, 0), 0.012, back_top - ytop + 0.12, "paint_frame", n=10)
        for z in (z0 + 0.03, z1 - 0.03):
            P.box((x - 0.012, 1.158, z - 0.012), (x + 0.012, ytop - 0.12, z + 0.012), "paint_frame", 0.002)
            P.box((x - 0.03, 1.15, z - 0.03), (x + 0.03, 1.158, z + 0.03), "paint_frame", 0.001)
    P.cyl(((x0 + x1) / 2, ytop - 0.12, z1 - 0.03), (1, 0, 0), 0.012, x1 - x0 - 0.04, "paint_frame", n=10)
    P.cyl(((x0 + x1) / 2, back_top - 0.02, back_z0 - 0.012), (1, 0, 0), 0.012, x1 - x0 - 0.04, "paint_frame", n=10)


def build_fixed_extra():
    P = part("fixed", "chrome")
    # Deck: 6 mm plate in four sheets (butt welds between), anti-slip bars welded across, an edge channel.
    t = 0.006
    sheets = [DECK_Z0 + (DECK_Z1 - DECK_Z0) * k / 4 for k in range(5)]
    for za, zb in zip(sheets[:-1], sheets[1:]):
        P.box((-1.13, DECK_Y - t, za + 0.002), (1.13, DECK_Y, zb - 0.002), "paint", 0.0015)
    for z in sheets[1:-1]:
        P.weld((-1.12, DECK_Y, z), (1.12, DECK_Y, z), "paint", w=0.008, h=0.0025)
    for k in range(int((DECK_Z1 - DECK_Z0) / 0.25)):
        z = DECK_Z0 + 0.15 + 0.25 * k
        for (xa, xb) in ((-1.05, -0.62), (-0.38, 0.38), (0.62, 1.05)):
            P.box((xa, DECK_Y, z - 0.008), (xb, DECK_Y + 0.006, z + 0.008), "paint", 0.0015)
    P.box((-1.13, 1.30, DECK_Z0), (1.13, DECK_Y - t, DECK_Z0 + 0.006), "paint", 0.001)
    P.box((-1.13, 1.30, DECK_Z1 - 0.006), (1.13, DECK_Y - t, DECK_Z1), "paint", 0.001)
    for s in (1, -1):
        x0, x1 = sorted((s * 1.13, s * 1.196))
        P.box((x0, 1.30, DECK_Z0), (x1, 1.306, DECK_Z1), "paint", 0.001)
        P.box((x0, DECK_Y - t, DECK_Z0), (x1, DECK_Y, DECK_Z1), "paint", 0.001)
    # Long bearers under the deck sheets (top-hat) between the crossmembers, over the frame rails.
    for x in (-0.80, 0.80):
        P.box((x - 0.04, 1.30, DECK_Z0 + 0.01), (x + 0.04, DECK_Y - t, DECK_Z1 - 0.01), "paint_frame", 0.002)
    # Beavertail: plate on the slope, bars across, its sole plate and bearers.
    for (za, zb) in ((BT_Z0, (BT_Z0 + BT_Z1) / 2), ((BT_Z0 + BT_Z1) / 2, BT_Z1)):
        P.hull([(x, bt_y(z) - d, z) for x in (-1.13, 1.13) for z in (za + 0.002, zb - 0.002) for d in (0.0, t)], "paint", 0.0015)
    P.weld((-1.12, bt_y((BT_Z0 + BT_Z1) / 2), (BT_Z0 + BT_Z1) / 2), (1.12, bt_y((BT_Z0 + BT_Z1) / 2), (BT_Z0 + BT_Z1) / 2), "paint", w=0.008, h=0.0025)
    P.hull([(x, y, z) for x in (-1.13, 1.13) for (y, z) in ((1.35, BT_Z1), (1.344, BT_Z1), (1.344, DECK_Z0), (1.35, DECK_Z0))], "paint", 0.0)
    for k in range(int((BT_Z1 - BT_Z0) / 0.12)):
        z = BT_Z0 + 0.08 + 0.12 * k
        for (xa, xb) in ((-1.05, -0.62), (-0.38, 0.38), (0.62, 1.05)):
            P.hull([(x, bt_y(zz) + dy, zz) for x in (xa, xb) for zz in (z - 0.01, z + 0.01) for dy in (-0.001, 0.012)], "paint", 0.001)
    for s in (1, -1):
        x0, x1 = sorted((s * 1.13, s * 1.194))
        P.hull([(x, bt_y(z) - d, z) for x in (x0, x1) for z in (BT_Z0, BT_Z1) for d in (0.0, t)], "paint", 0.001)
    for x in (-0.80, -0.42, 0.42, 0.80):
        P.hull([(x + dx, y, z) for dx in (-0.04, 0.04) for (y, z) in ((bt_y(BT_Z0) - t, BT_Z0 + 0.03), (bt_y(BT_Z1) - t, BT_Z1), (0.92, BT_Z0 + 0.03), (1.06, BT_Z1))], "paint_frame", 0.002)
    # Chrome rims round Dead Iron's tail and indicator lamps.
    for (x, r) in ((1.05, 0.054), (-1.05, 0.054), (0.92, 0.044), (-0.92, 0.044)):
        P.tube((x, 0.73, -7.31), (0, 0, 1), r + 0.006, r - 0.002, 0.012, "chrome", n=48)
    # The tail: a heavy plate across under the beavertail's end (Dead Iron's), stiffened.
    P.box((-1.194, 0.902, -7.3), (1.194, bt_y(BT_Z0), -7.292), "paint", 0.002)
    # Cab floor: chequer plate (raised diamonds in rows), its edge returns, bolted.
    P.box((-1.08, 1.144, -0.12), (1.08, 1.15, 1.37), "paint", 0.0015)
    P.box((-1.08, 1.11, -0.12), (1.08, 1.144, -0.116), "paint", 0.001)
    P.box((-1.08, 1.11, 1.366), (1.08, 1.144, 1.37), "paint", 0.001)
    for s in (1, -1):
        P.box((s * 1.076, 1.11, -0.116), (s * 1.08, 1.144, 1.366), "paint", 0.001)
    for i in range(int(2.0 / 0.06)):
        for j in range(int(1.42 / 0.06)):
            x, z = -1.0 + 0.06 * i + (0.03 if j % 2 else 0.0), -0.08 + 0.06 * j
            if abs(x) > 1.04 or (-0.32 < x < 0.28) or ((0.3 < x < 0.9 or -1.02 < x < -0.42) and 0.1 < z < 1.1):
                continue
            P.hull([(x, 1.15, z - 0.014), (x + 0.004, 1.15, z), (x, 1.15, z + 0.014), (x - 0.004, 1.15, z),
                    (x, 1.1525, z - 0.010), (x, 1.1525, z + 0.010)], "paint", 0.0)
    for (x, z) in ((-1.05, -0.09), (1.05, -0.09), (-1.05, 1.34), (1.05, 1.34), (0, -0.09), (0, 1.34)):
        P.bolt((x, 1.15, z), (0, 1, 0), "raw_steel", s=0.011, h=0.004, stud=0, washer=False)
    # Rubber mats with ribs where the old flat mats lay.
    for (x0, x1) in ((0.3, 0.9), (-1.02, -0.42)):
        P.box((x0, 1.15, 0.1), (x1, 1.154, 1.1), "rubber", 0.001)
        for k in range(16):
            z = 0.13 + 0.06 * k
            P.box((x0 + 0.02, 1.154, z), (x1 - 0.02, 1.158, z + 0.02), "rubber", 0.0008)
    # Seats: cushions' tops at Dead Iron's 1.645, backs as Dead Iron's.
    for (x0, x1) in ((0.25, 0.75), (-0.83, -0.33)):
        seat(P, x0, x1, 0.09, 0.56, 1.645, -0.056, 0.096, 2.213)
    build_steps(P)
    build_deck_winch(P)
    # The exhaust stack clamped to the cab's right A pillar (it stood off it), the rain cap's hinge lug.
    for y in (2.30, 2.56):
        zp = 1.388 - max(0.0, y - 2.07) * (0.088 / 0.55)
        P.tube((-1.16, y, 1.44), (0, 1, 0), 0.049, 0.042, 0.03, "raw_steel", n=16)
        P.box((-1.17, y - 0.015, zp - 0.01), (-1.096, y + 0.015, 1.40), "paint_frame", 0.002)
        P.bolt((-1.10, y, zp + 0.012), (-1, 0, 0), "raw_steel", s=0.010, h=0.004, stud=0, washer=False) if False else None
        P.bolt((-1.16, y, 1.396), (0, 0, -1), "raw_steel", s=0.010, h=0.004, stud=0.004, washer=False)
    P.box((-1.214, 2.985, 1.43), (-1.20, 3.022, 1.45), "raw_steel", 0.001)
    P.cyl((-1.207, 3.018, 1.44), (0, 0, 1), 0.005, 0.03, "raw_steel", n=8)
    # Engine mounts out to the frame rails, the pedal box's bracket to the bulkhead.
    for s in (1, -1):
        P.box((s * 0.325, 0.995, 2.47), (s * 0.35, 1.045, 2.57), "paint_frame", 0.002) if s > 0 else P.box((-0.35, 0.995, 2.47), (-0.325, 1.045, 2.57), "paint_frame", 0.002)
    P.box((0.478, 1.326, 1.232), (0.562, 1.394, 1.238), "paint_frame", 0.001)   # the plate on its back face
    P.box((0.50, 1.345, 1.236), (0.54, 1.375, 1.352), "paint_frame", 0.002)
    return P


def grating(P, x0, x1, y, z0, z1, tag, pitch=0.03):
    """A serrated grip-strut tread: bearing bars along z with teeth on top, cross bars, an edge frame."""
    xa, xb = sorted((x0, x1))
    n = max(2, int((xb - xa) / pitch))
    for i in range(n + 1):
        x = xa + (xb - xa) * i / n
        P.box((x - 0.0025, y - 0.03, z0), (x + 0.0025, y, z1), tag, 0.0006)
        k = int((z1 - z0) / 0.025)
        for j in range(k):
            z = z0 + 0.0125 + 0.025 * j
            P.hull([(x - 0.0025, y, z - 0.006), (x + 0.0025, y, z - 0.006), (x - 0.0025, y, z + 0.006), (x + 0.0025, y, z + 0.006),
                    (x - 0.002, y + 0.006, z - 0.002), (x + 0.002, y + 0.006, z - 0.002)], tag, 0.0)
    for z in (z0 + 0.1, (z0 + z1) / 2, z1 - 0.1):
        P.box((xa, y - 0.02, z - 0.004), (xb, y - 0.012, z + 0.004), tag, 0.0006)
    P.box((xa - 0.006, y - 0.03, z0 - 0.006), (xb + 0.006, y, z0), tag, 0.001)
    P.box((xa - 0.006, y - 0.03, z1), (xb + 0.006, y, z1 + 0.006), tag, 0.001)


def build_steps(P):
    """The cab steps each side: a grip-strut tread on two brackets from the frame rail, and a stirrup below it on
    flat-bar hangers with its own tread (Dead Iron's two steps, their places kept)."""
    for s in (1, -1):
        grating(P, s * 1.115, s * 1.395, 0.755, 0.19, 1.01, "paint")
        for z in (0.30, 0.90):
            xa, xb = sorted((s * 0.456, s * 1.354))
            P.box((xa, 0.70, z - 0.016), (xb, 0.725, z + 0.016), "paint_frame", 0.002)
            P.hull([(s * x, y, zz) for (x, y) in ((0.456, 0.725), (0.456, 0.966), (0.60, 0.725)) for zz in (z - 0.006, z + 0.006)], "paint_frame", 0.0)
            for y in (0.80, 0.92):
                P.bolt((s * 0.456, y, z), (-s, 0, 0), "paint_frame", s=0.014, h=0.006, stud=0.006)
        for z in (0.38, 0.82):
            P.box((s * 1.287, 0.406, z - 0.015), (s * 1.313, 0.725, z + 0.015), "paint_frame", 0.002)
            for y in (0.42, 0.71):
                P.bolt((s * 1.313, y, z), (s, 0, 0), "paint_frame", s=0.011, h=0.004, stud=0, washer=False)
        grating(P, s * 1.22, s * 1.38, 0.432, 0.40, 0.80, "paint")
        P.box((min(s * 1.287, s * 1.38), 0.40, 0.37), (max(s * 1.287, s * 1.38), 0.406, 0.83), "paint_frame", 0.001)


def build_deck_winch(P):
    """The deck winch behind the headboard: channel base on the deck, side plates, the drum (round) with its cable
    wound on in three layers and the end clamped to the flange, the gearbox and hydraulic motor, the band brake
    and its lever, bolts and welds. (Dead Iron's winch box, its place kept: x +-0.34, z -0.86 to -0.42.)"""
    zc, yc = -0.64, 1.72
    # Base: two channels across the deck, bolted down.
    for z in (-0.83, -0.45):
        P.box((-0.34, 1.35, z - 0.03), (0.34, 1.356, z + 0.03), "paint_frame", 0.001)
        P.box((-0.34, 1.356, z - 0.03), (0.34, 1.40, z - 0.024), "paint_frame", 0.001)
        P.box((-0.34, 1.356, z + 0.024), (0.34, 1.40, z + 0.03), "paint_frame", 0.001)
        for x in (-0.30, -0.1, 0.1, 0.30):
            P.bolt((x, 1.356, z), (0, 1, 0), "paint_frame", s=0.016, h=0.006, stud=0.006)
    # Side plates (with a stiffening flange) standing on the base.
    for s in (1, -1):
        x0, x1 = sorted((s * 0.30, s * 0.316))
        P.prism([(-0.86, 1.40), (-0.42, 1.40), (-0.47, 1.93), (-0.81, 1.93)], "x", x0, x1, "paint_frame", 0.002)
        P.prism([(-0.81, 1.93), (-0.47, 1.93), (-0.47, 1.96), (-0.81, 1.96)], "x", s * 0.30, s * 0.34, "paint_frame", 0.002)
        P.cyl((s * 0.32, yc, zc), (1, 0, 0), 0.05, 0.03, "paint_frame", n=20)
        for k in range(6):
            a = 2 * math.pi * k / 6
            P.bolt((s * 0.335, yc + 0.035 * math.cos(a), zc + 0.035 * math.sin(a)), (s, 0, 0), "paint_frame", s=0.010, h=0.004, stud=0, washer=False)
        P.weld((s * 0.308, 1.401, -0.85), (s * 0.308, 1.401, -0.43), "paint_frame", w=0.007, h=0.003)
    # Drum: barrel and flanges (round), the cable in three layers of turns, the free end clamped on the flange.
    P.cyl((0.0, yc, zc), (1, 0, 0), 0.095, 0.60, "paint_engine", n=32)
    for s in (1, -1):
        P.cyl((s * 0.285, yc, zc), (1, 0, 0), 0.17, 0.016, "paint_engine", n=40)
    rc = 0.0075
    for layer in range(3):
        r = 0.095 + rc + layer * 2 * rc * 0.92
        nturn = int(0.54 / (2 * rc))
        for k in range(nturn):
            x = -0.27 + rc + (k + (0.5 if layer % 2 else 0.0)) * 2 * rc
            if x > 0.27 - rc:
                continue
            prof = [(r + rc * math.cos(t), rc * math.sin(t)) for t in [2 * math.pi * j / 6 for j in range(6)]]
            P.sweep_ring(Vector((x, yc, zc)), (1, 0, 0), prof, "raw_steel", n=28)
    r_top = 0.095 + rc + 2 * 2 * rc * 0.92
    P.beam((0.24, yc + r_top, zc), (0.255, yc + 0.15, zc + 0.06), 0.015, 0.015, "raw_steel", up=(1, 0, 0))
    P.box((0.252, yc + 0.135, zc + 0.04), (0.277, yc + 0.165, zc + 0.08), "paint_engine", 0.002)
    P.bolt((0.252, yc + 0.15, zc + 0.06), (-1, 0, 0), "raw_steel", s=0.011, h=0.004, stud=0, washer=False)
    # Gearbox and hydraulic motor on the left plate, its pipes; the band brake lever on the right.
    P.box((0.316, 1.62, -0.74), (0.34, 1.82, -0.54), "paint_engine", 0.004)
    P.cyl((0.33, 1.58, -0.64), (0, 1, 0), 0.045, 0.08, "paint_engine", n=16)
    for z in (-0.665, -0.615):
        P.cyl((0.33, 1.47, z), (0, 1, 0), 0.008, 0.14, "raw_steel", n=8)
    P.box((-0.34, 1.80, -0.50), (-0.316, 1.83, -0.46), "paint_frame", 0.002)
    P.beam((-0.33, 1.815, -0.48), (-0.33, 1.95, -0.43), 0.012, 0.01, "paint_frame", up=(1, 0, 0))
    P.cyl((-0.33, 1.955, -0.428), (0, 1, 0), 0.014, 0.03, "black_metal", n=10)


def move_pieces(ob, pid, move):
    """Translate (or, for None, delete) the connected pieces of an imported part: move(tag, points) gives a
    design-frame offset, (0, 0, 0) to leave it, or None to take it off."""
    piv = T.pivot(pid)
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    mats = [m.name.split(".")[0] for m in me.materials]
    drop = []
    for comp in kv.components(bm):
        vs = list({v for f in comp for v in f.verts})
        d = move(mats[comp[0].material_index], [kv.d_of(v.co, piv) for v in vs])
        if d is None:
            drop += comp
        elif any(d):
            for v in vs:
                v.co.x += d[0]
                v.co.z += d[1]
                v.co.y -= d[2]
    bmesh.ops.delete(bm, geom=list(set(drop)), context="FACES")
    bm.to_mesh(me)
    bm.free()
    return ob


def dash_face_z(y):
    """The dash panel's face toward the driver (Dead Iron's sloped slab in `fixed`)."""
    return 1.144 + (y - 1.696) * (1.268 - 1.144) / (2.034 - 1.696)


def carry_fixtures():
    """Dead Iron's `fixtures` without the pieces that hung in the air and had nothing to hold (the cap over the
    exhaust stack, loose tie bars and catches over the deck)."""
    ob = T.import_old("fixtures")

    def move(tag, pts):
        mn = [min(p[i] for p in pts) for i in range(3)]
        mx = [max(p[i] for p in pts) for i in range(3)]
        # Little black fittings hovering over the right kerb rail with nothing to hold them: off.
        if tag == "black_metal" and mx[0] < -1.0 and mn[1] > 1.45 and mx[1] < 1.76 and -5.0 < mn[2] and mx[2] < -1.3:
            return None
        # Chocks and guides on the deck stood 2 cm over it: down onto the deck plate.
        if abs(mn[0]) < 1.12 and abs(mx[0]) < 1.12 and 1.355 < mn[1] < 1.47 and mx[1] < 1.5 and mn[2] > -6.0 and mx[2] < -0.32:
            return (0.0, 1.351 - 1.368, 0.0)   # their feet were at 1.368; loose faces on top go with them
        # Switches and gauges stood off the dash's face: back against it.
        if -1.05 < mn[0] and mx[0] < 1.05 and 1.70 < mn[1] and mx[1] < 1.96 and 1.10 < mn[2] and mx[2] < 1.24:
            yc = (mn[1] + mx[1]) / 2
            dz = dash_face_z(yc) - mx[2] + 0.002
            return (0.0, 0.0, dz) if dz > 0 else (0.0, 0.0, 0.0)
        return (0.0, 0.0, 0.0)
    return move_pieces(ob, "fixtures", move)


# ---------------------------------------------------------------------------------------------------------
# Wheels: the shared round wheel and tyre (kit_running), each at its old centre, radius and width.
# ---------------------------------------------------------------------------------------------------------
def build_wheels():
    out = []
    for i in range(6):
        pid = "wheel%d" % i
        P = T.part(pid)
        b = T.parts[pid]["bounds"]
        piv = T.pivot(pid)
        r = (b["max"][1] - b["min"][1]) / 2
        w = b["max"][0] - b["min"][0]
        sd = 1 if piv[0] > 0 else -1
        db = T.parts["drum%d" % i]["bounds"]
        face = (db["max"][0] if sd > 0 else -db["min"][0]) - 0.003 - sd * piv[0]   # the drum's outer face, along the axle
        kr.build_wheel(P, (piv[0], (b["max"][1] + b["min"][1]) / 2, piv[2]), sd, r, w - 0.004, studs=T.bolts(pid), hub_face=face)
        out.append(P)
    return out


# ---------------------------------------------------------------------------------------------------------
# Upgrades the shared kit covers (kit_upgrades.py): each stands on the face it bolts to.
# ---------------------------------------------------------------------------------------------------------
ROOF_TOP, BUMPER_FACE, BUMPER_TOP = 2.72, 3.37, 0.958
UPG_BUILT = ["upg_roofRack", "upg_roofLampBar", "upg_winchUprated", "upg_winchHeavy", "upg_winchElectric", "upg_cableLong",
             "upg_ropeSynthetic", "upg_spotLamps", "upg_floodLamps", "upg_workLamps", "upg_oilCooler", "upg_bullbar"]


def old_box(pid):
    b = T.parts[pid]["bounds"]
    return list(b["min"]), list(b["max"])


def build_upgrades():
    import kit_upgrades as ku
    out = []
    # Roof rack: raised over the hatch on clamps, each clamp on a spacer block bolted to the roof.
    P = part("upg_roofRack", "raw_steel", "rubber")
    lo, hi = old_box("upg_roofRack")
    bp = T.bolts("upg_roofRack")
    fx, fz = sorted({round(b.x, 4) for b in bp}), sorted({round(b.z, 4) for b in bp})
    ku.roof_rack(P, lo, hi, ROOF_TOP + 0.04, feet_x=fx, feet_z=fz, pad="rubber")
    for x in fx:
        for z in fz:
            P.box((x - 0.03, ROOF_TOP - 0.002, z - 0.04), (x + 0.03, ROOF_TOP + 0.041, z + 0.04), "black_metal", 0.003)
    out.append(P)
    P = part("upg_roofLampBar", "chrome", "rubber")
    lo, hi = old_box("upg_roofLampBar")
    ku.lamp_bar(P, lo, hi, ROOF_TOP - 0.002, n_lamps=4)
    out.append(P)
    # Winches: on a plate bolted to the bumper's face, between the bumperettes.
    for pid in ("upg_winchUprated", "upg_winchHeavy", "upg_winchElectric"):
        P = part(pid)
        lo, hi = old_box(pid)
        ku.winch(P, lo, hi, BUMPER_FACE, (0.74, 0.94), direction=1)
        out.append(P)
    # The longer cable (or the rope): a hank coiled and tied, hung on a bracket bolted to the bumper's top plate.
    for pid in ("upg_cableLong", "upg_ropeSynthetic"):
        P = part(pid)
        lo, hi = old_box(pid)
        dd = 0.009 if pid == "upg_cableLong" else 0.012
        r = (hi[1] - lo[1]) / 2 - dd
        yc = (lo[1] + hi[1]) / 2
        zc = hi[2] - dd * 2.2
        ku.hank(P, (0.0, yc, zc), (0, 0, 1), r, dd, loops=5, tag="raw_steel", tie=ku.pick(P, "black_metal", "rubber", "paint_frame"))
        P.box((-0.02, yc + r - dd, zc - 0.03), (0.02, yc + r - dd + 0.008, zc + 0.03), "paint_frame", 0.002)       # the hook plate under the hank's top
        P.box((-0.02, yc + r - dd, 3.34), (0.02, BUMPER_TOP + 0.006, 3.352), "paint_frame", 0.002)                 # up to the bumper's top
        P.box((-0.02, yc + r - dd, 3.34), (0.02, yc + r - dd + 0.008, zc + 0.03), "paint_frame", 0.002)            # out under the top plate
        P.box((-0.03, BUMPER_TOP - 0.002, 3.30), (0.03, BUMPER_TOP + 0.006, 3.352), "paint_frame", 0.002)
        P.bolt((0.0, BUMPER_TOP + 0.006, 3.32), (0, 1, 0), "raw_steel", s=0.012, h=0.006, washer=True, stud=0.0)
        out.append(P)
    for pid in ("upg_spotLamps", "upg_floodLamps"):
        P = part(pid, "chrome")
        lo, hi = old_box(pid)
        ku.front_lamps(P, lo, hi, BUMPER_TOP - 0.002, 3.305, n=2)
        out.append(P)
    # Work lamps at the tail: brackets on the tail bar, the lamps facing back, their cable between.
    P = part("upg_workLamps", "chrome")
    lo, hi = old_box("upg_workLamps")
    face = -7.343
    for x in (lo[0] + 0.08, hi[0] - 0.08):
        P.box((x - 0.04, 0.86, face - 0.008), (x + 0.04, 0.94, face + 0.006), "paint_frame", 0.002)
        for y in (0.872, 0.928):
            P.bolt((x, y, face - 0.008), (0, 0, -1), "raw_steel", s=0.011, h=0.005, washer=False, stud=0.0)
        P.beam((x, 0.90, face - 0.006), (x, 0.90, lo[2] + 0.085), 0.03, 0.008, "paint_frame")
        P.beam((x, 0.90, lo[2] + 0.1), (x, 1.03, lo[2] + 0.09), 0.03, 0.008, "paint_frame", up=(0, 0, 1))
        ku.round_lamp(P, (x, 1.09, lo[2] + 0.07), (0, 0, -1), 0.06, 0.06, "black_metal", "lamp_lens", "chrome")
    P.cyl((0.0, 0.87, face - 0.014), (1, 0, 0), 0.007, hi[0] - lo[0] - 0.16, "black_metal", n=10)
    out.append(P)
    # Oil cooler: on two legs to the grille guard's lower bar.
    P = part("upg_oilCooler")
    lo, hi = old_box("upg_oilCooler")
    ku.oil_cooler(P, lo, hi, 0.893)
    out.append(P)
    # Bull bar: its plates on spacer blocks from the bumper's face (the bolt points stay where the game has them).
    P = part("upg_bullbar")
    lo, hi = old_box("upg_bullbar")
    bp = [tuple(b) for b in T.bolts("upg_bullbar")]
    ku.bullbar(P, lo, hi, bp[0][2] - 0.01, bp)
    xm = sum(abs(b[0]) for b in bp) / len(bp)
    ym = sum(b[1] for b in bp) / len(bp)
    for sx in (1, -1):
        P.box((sx * xm - 0.05, ym - 0.06, BUMPER_FACE - 0.002), (sx * xm + 0.05, ym + 0.06, bp[0][2] - 0.009), "paint_frame", 0.002)
    out.append(P)
    return out


# Outline changes and pieces still in the air, each with its why (Data/VehiclesRebuild/carrier/changes.json).
BO = ["bounds", "outline"]
ALLOW = {
    "roof": (BO, DETAIL + ": three amber marker lamps on the front skirt, the drip rails' bolts, the hatch's bolted ring."),
    "bonnetL": (BO, DETAIL + ": a thin skin with pressed louvres and top hinge knuckles (Dead Iron's was a 2 cm slab, so less from above)."),
    "bonnetR": (BO, DETAIL + ": a thin skin with pressed louvres and top hinge knuckles (Dead Iron's was a 2 cm slab, so less from above)."),
    "bumper": (BO, DETAIL + ": bolt heads on the bumperettes, anti-slip bars on the top plate."),
    "cabBack": (BO, DETAIL + ": rubber window gasket, pressed stiffeners, work lamps with lenses on bolted arms."),
    "cabSideL": (BO, DETAIL + ": the door opening's rubber seal, hinge leaves on the pillar, the grab handle on stand-offs."),
    "cabSideR": (BO, DETAIL + ": the door opening's rubber seal, hinge leaves on the pillar, the grab handle on stand-offs."),
    "doorL": (BO, DETAIL + ": chrome handle, escutcheon and lock, hinge knuckles, window rubbers, the inside lever."),
    "doorR": (BO, DETAIL + ": chrome handle, escutcheon and lock, hinge knuckles, window rubbers, the inside lever."),
    "fixed": (BO, DETAIL + ": the deck winch rebuilt with its drum and the cable wound on, grip-strut cab steps, the deck in plate with "
                      "anti-slip bars and bearers, the beavertail's bearers, the exhaust stack clamped to the cab, chrome lamp rims."),
    "fixtures": (BO, "The person, 2 Dec 2026: nothing should hang in the air. Chocks set down onto the deck, switches back against the dash, "
                     "loose fittings over the right kerb rail taken off."),
    "flapL": (BO, DETAIL + ": ribs on the rubber, the clamp bar's bolt heads."),
    "flapR": (BO, DETAIL + ": ribs on the rubber, the clamp bar's bolt heads."),
    "grille": (BO, DETAIL + ": real slats and woven mesh with depth, a chrome maker's badge, bolt heads."),
    "headboard": (BO, DETAIL + ": pressed ribs on the guard sheet, welds, bolt heads."),
    "innerWingL": (BO, DETAIL + ": the infill between the bonnet side and the wing as a box of plate with ribs (Dead Iron's was a wedge)."),
    "innerWingR": (BO, DETAIL + ": the infill between the bonnet side and the wing as a box of plate with ribs (Dead Iron's was a wedge)."),
    "kerbL": (BO, DETAIL + ": lashing rings on welded staples, stake pocket plates, bolt heads."),
    "kerbR": (BO, DETAIL + ": lashing rings on welded staples, stake pocket plates, bolt heads."),
    "lampL": (BO, DETAIL + ": a round bucket, chrome bezel and reflector, rubber seal, fluted lens, the guard and its arms."),
    "lampR": (BO, DETAIL + ": a round bucket, chrome bezel and reflector, rubber seal, fluted lens, the guard and its arms."),
    "screenFrame": (BO, DETAIL + ": rubber gaskets round the panes, wipers with their blades and springs."),
    "screenL": (BO, "The glass sits in the frame's new rubber gasket (a few mm further back)."),
    "screenR": (BO, "The glass sits in the frame's new rubber gasket (a few mm further back)."),
    "scuttle": (BO, DETAIL + ": the vents under the windscreen are flaps on hinges propped open on stays (the person: \"under window vents that flap\"), brass washer nozzles on the cowl."),
    "shell": (BO, DETAIL + ": the fuel tank's straps and saddles to the frame, air tanks on brackets, the beavertail skirts as box section."),
    "wingL": (BO, DETAIL + ": the side marker in a chrome rim, the lip turned down, the stay's turned ends."),
    "wingR": (BO, DETAIL + ": the side marker in a chrome rim, the lip turned down, the stay's turned ends."),
    "_truck": (["outline"], DETAIL + ": marker lamps, mirrors' arms, steps and handles add to the outline; the silhouette and proportions are Dead Iron's."),
}
for _i in range(6):
    ALLOW["wheel%d" % _i] = (BO, "The person, 2 Dec 2026: \"the wheels and tyres need to be more realistic, more circular (not with edges)\": "
                                 "the shared round wheel (kit_running), its lugs a few mm inside Dead Iron's box at the shoulders.")
UPG_WHY = {
    "upg_roofRack": "roof bar mounting clamps, the rack raised above the roof, upright posts for strapping onto",
    "upg_roofLampBar": "a bar on clamp feet, round lamps with lenses and chrome rims",
    "upg_winchUprated": "a drum winch with the cable wound on, roller fairlead and hook",
    "upg_winchHeavy": "a drum winch with the cable wound on, roller fairlead and hook",
    "upg_winchElectric": "a drum winch with the cable wound on, roller fairlead and hook",
    "upg_cableLong": "the cable as a coiled, tied hank on a bracket bolted to the bumper",
    "upg_ropeSynthetic": "the rope as a coiled, tied hank on a bracket bolted to the bumper",
    "upg_spotLamps": "round lamps with lenses and chrome rims on feet bolted to the bumper",
    "upg_floodLamps": "round lamps with lenses and chrome rims on feet bolted to the bumper",
    "upg_workLamps": "round lamps with lenses and chrome rims on brackets bolted to the tail bar",
    "upg_oilCooler": "a finned core in a frame on legs, its hoses",
    "upg_bullbar": "round tube on plates bolted to the bumper's face",
}
for _pid, _w in UPG_WHY.items():
    ALLOW[_pid] = (BO, DETAIL + " (shared kit_upgrades): " + _w + ".")
UPGRADES_WHY = ("Upgrade meshes are rebuilt fleet-wide in the shared blender/kit_upgrades.py (Scout thread: roof bars on "
                "clamps, the winch with its cable, lamps, bullbar, brackets); the ones it does not cover yet are the old truck's "
                "and hang as they did there (the lock's floatingBefore).")

CARRIED = ["charging", "damper1", "damper2", "damper3", "damper4", "damper5", "glow0", "glow1", "glow2", "glow3", "glow4",
           "reliefValve"]
CARRIED_WHY = ("Running gear and engine pieces carried over unchanged from Dead Iron's Carrier in this round (they are "
               "working parts with their own sim, not body); they hung in the air there too (the lock's floatingBefore). "
               "To be seated on their brackets when the engine bay and running gear are rebuilt.")


BUILT_ALL = set()   # every part id a full run built (empty on an --only run)
BUILT = []          # the part ids the builders modelled anew
REFINE_WHY = ("The person, 2 Dec 2026 17:49: \"more circular (not with edges)\": Dead Iron's mesh refined (kit_refine.py), "
              "its round pieces turned truly round and its plates chamfered; nothing moves.")


# Nothing hangs in the air: the stays find_brackets.py found (carrier_brackets.json), from each loose piece of a
# refined part to the nearest of the truck: a round stay with a hex flange at each end, or a spacer boss where
# the gap is under 35 mm (as the Drover's and the Colossus's).
BRACKETS_FILE = os.path.join(HERE, "carrier_brackets.json")
BRACKETS = json.load(open(BRACKETS_FILE)) if os.path.exists(BRACKETS_FILE) else {}


def stays(P):
    import kit_upgrades as ku
    tag = ku.pick(P, "paint_frame", "black_metal", "raw_steel", "paint")
    for a, b in BRACKETS.get(P.id, []):
        a, b = Vector(a), Vector(b)
        L = (b - a).length
        if L < 1e-4:
            continue
        u = (b - a) / L
        if L < 0.035:
            P.cyl((a + b) / 2, u, 0.012, L + 0.01, tag, n=12)
            continue
        P.cyl((a + b) / 2, u, 0.011, L + 0.008, tag, n=12)
        for (q, d) in ((a, u), (b, -u)):
            P.cyl(q - d * 0.003, d, 0.024, 0.009, tag, n=6, centred=False)


def refine_ids(built):
    skip = built | {"fixed", "fixtures", "engine", "engineDiesel"}
    return [p["id"] for p in T.v["parts"] if p.get("file") and p["id"] not in skip]


def write_changes():
    import json
    v = T.v
    upg = sorted(p["id"] for p in v["parts"] if p["id"].startswith("upg_") and p["id"] not in UPG_BUILT)
    old_ch = os.path.join(T.out, "changes.json")
    if os.path.exists(old_ch):   # a run with --only builds some parts: keep what the others added
        for e in json.load(open(old_ch)).get("addSurfaces", []):
            if e["part"] not in ADDED:
                ADDED.setdefault(e["part"], set()).add(e["tag"])
        for pid in list(ADDED):
            if BUILT_ALL and pid not in BUILT_ALL:
                del ADDED[pid]
    for pid in refine_ids(set(BUILT)):
        ALLOW.setdefault(pid, (BO, REFINE_WHY))
    ch = {"kind": "carrier",
          "allow": [{"part": pid, "fields": f, "why": w} for pid, (f, w) in sorted(ALLOW.items())],
          "addSurfaces": [{"part": pid, "tag": t, "why": DETAIL} for pid in sorted(ADDED) for t in sorted(ADDED[pid])],
          "floating": []}
    with open(old_ch, "w") as f:
        json.dump(ch, f, indent=1)
        f.write("\n")


def finish():
    """Drop copies of old meshes a last run made (so finish_vehicle's count is true), then write vehicle.json."""
    import subprocess
    pd = os.path.join(T.out, "parts")
    for f in os.listdir(pd):
        old = os.path.join(T.old_dir, "parts", f)
        if os.path.exists(old) and open(old, "rb").read() == open(os.path.join(pd, f), "rb").read():
            os.remove(os.path.join(pd, f))
    subprocess.run(["python3", os.path.join(HERE, "..", "finish_vehicle.py"), "carrier"], check=True)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    render = argv[argv.index("--render") + 1] if "--render" in argv else None
    only = set(argv[argv.index("--only") + 1].split(",")) if "--only" in argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    builders = [
        lambda: build_roof(),
        lambda: pair("cabSideL", "cabSideR", build_cab_side, "rubber"),
        lambda: pair("doorL", "doorR", build_door, "rubber", "chrome"),
        lambda: build_cab_back(),
        lambda: build_headboard(),
        lambda: build_screen_frame(),
        lambda: pair("screenL", "screenR", build_screen),
        lambda: build_scuttle(),
        lambda: build_bonnet_top(),
        lambda: pair("bonnetL", "bonnetR", build_bonnet_side),
        lambda: build_grille(),
        lambda: pair("lampL", "lampR", build_lamp, "chrome", "rubber"),
        lambda: pair("wingL", "wingR", build_wing, "chrome"),
        lambda: pair("innerWingL", "innerWingR", build_inner_wing),
        lambda: build_bumper(),
        lambda: pair("mirrorL", "mirrorR", build_mirror),
        lambda: pair("kerbL", "kerbR", build_kerb),
        lambda: pair("flapL", "flapR", build_flap),
        lambda: build_shell(),
        lambda: build_wheels(),
        lambda: build_upgrades(),
    ]
    objs = {}
    for b in builders:
        for P in b():
            BUILT.append(P.id)
            if only and P.id not in only:
                continue
            objs[P.id] = P.build()
    if not only or "fixed" in only:
        fx = carry_fixed()
        ex = build_fixed_extra().build()
        ex.location = (0, 0, 0)
        objs["fixed"] = kv.join([fx, ex])
    if not only or "fixtures" in only:
        objs["fixtures"] = carry_fixtures()
    # Every other part (running gear, engine parts, the add-ons not modelled anew): Dead Iron's mesh refined, its
    # round pieces turned truly round and its plates chamfered (kit_refine.py). Nothing moves.
    import kit_refine as kf
    tally = {}
    for pid in refine_ids(set(BUILT)):
        if only and pid not in only and "refine" not in only:
            continue
        P = T.part(pid)
        kf.refine(P, os.path.join(T.old_dir, T.parts[pid]["file"]), tally)
        stays(P)
        if P.pieces:
            objs[pid] = P.build()
    if tally:
        print("refined: %s" % tally)
    T.write(objs)
    write_changes()
    finish()
    if render:
        T.save_blend(objs, os.path.join(render, "carrier_rebuild.blend"))


if __name__ == "__main__":
    main()

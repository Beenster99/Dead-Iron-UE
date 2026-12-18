# STAND-IN (new vehicles N0): a copy of ranger's build, to be replaced in N3.
"""The Tarbert Ranger rebuilt in Blender (vehicle rebuild stage B3; Docs/VehicleRebuild.md, the Scout's recipe).

Each body and cab part is made here from script to the place, pivot and outline of the part it replaces
(Data/Vehicles/gunner/vehicle.json), in the raw industrial style the person asked for: flat plate, folded
sheet, box and channel section, hard chamfered edges, rivets, bolts and weld seams; round only where the real
thing is round (lamp bowls, hinge knuckles, the roof hatch, bolts). "More detailed, but not much different":
every part keeps its silhouette within a centimetre.

    python3 Tools/vehicles/rebuild/blender/gunner.py [--only a,b] [--render DIR]
    python3 Tools/vehicles/rebuild/finish_vehicle.py gunner
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind gunner

Frame (design, glTF): metres, x the truck's left, y up, z forward; the origin on the ground between the axles.
"""
import math
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_refine as kf  # noqa: E402
import kit_running as kr  # noqa: E402
import kit_upgrades as ku  # noqa: E402
import kit_vehicle as kv  # noqa: E402
from kit_vehicle import slab  # noqa: E402

T = kv.Truck("gunner")


def V3(*a):
    return Vector(a)


def plate_x(P, x0, x1, poly, tag, bevel=0.0012):
    """A plate square to x (from x0 to x1) with outline poly of (z, y) points."""
    return P.prism(poly, "x", x0, x1, tag, bevel)


def strip_profile(P, pts, x0, x1, t, tag, centre=None, bevel=0.0008):
    """Folded sheet along a side profile pts [(z, y)...] (open polyline), from x0 to x1, t thick; each segment
    its own flat facet (no curves). The sheet's outer face is on the profile, its thickness toward `centre`
    ((z, y), e.g. the wheel's centre; default: straight down)."""
    for (z0, y0), (z1, y1) in zip(pts[:-1], pts[1:]):
        d = Vector((0, y1 - y0, z1 - z0))
        if d.length < 1e-6:
            continue
        d.normalize()
        n = Vector((0, d.z, -d.y))
        mid = Vector((0, (y0 + y1) / 2, (z0 + z1) / 2))
        towards = (Vector((0, centre[1], centre[0])) - mid) if centre else Vector((0, -1, 0))
        if n.dot(towards) > 0:
            n = -n
        q = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z1), (x0, y1, z1)]
        slab(P, q, (0, n.y, n.z), t, tag, bevel)


# ---------------------------------------------------------------------------------------------------------
# Cab roof: a pressed steel lid. Flat top with two longitudinal ribs pressed up, flat chamfer facets front and
# back, skirts down to the cab rails, drip gutters along both sides with their lips turned up, rivets at every
# seam, the round crew hatch (a real round hatch) on a bolted ring with its hinge and grab handle, and inside:
# a painted lining with two roof bows, the dome lamp and the sun visor.
# ---------------------------------------------------------------------------------------------------------
def build_roof():
    P = T.part("roof")
    t = 0.0025
    X = 1.10
    prof = [(-0.18, 2.62), (-0.17, 2.685), (-0.06, 2.72), (1.23, 2.72), (1.36, 2.685), (1.40, 2.62)]
    # Top and chamfer facets as one folded sheet, the side skirts closing each end.
    strip_profile(P, prof, -X, X, t, "paint", centre=(0.6, 2.4))
    for s in (1, -1):
        P.prism(prof + [(1.40, 2.62)], "x", s * X, s * (X - t), "paint", 0.0)
    # Lining under the top, set up 3 mm so it doesn't show as a slab from outside.
    P.box((-X + 0.01, 2.62, -0.165), (X - 0.01, 2.623, 1.385), "paint", 0.0)
    # Pressed ribs (flat-topped, sloped sides) along the top: clear of the hatch.
    for x in (-0.90, 0.24, 0.72):
        P.prism([(x - 0.03, 2.719), (x - 0.02, 2.7315), (x + 0.02, 2.7315), (x + 0.03, 2.719)], "z", -0.02, 1.17, "paint", 0.0)
    # Drip gutters: an L channel along each side, bolted through to the cab rail at the roof's bolts.
    for s in (1, -1):
        P.box((s * 1.10, 2.60, -0.17), (s * 1.13, 2.604, 1.39), "paint", 0.0008)
        P.box((s * 1.126, 2.604, -0.17), (s * 1.13, 2.64, 1.39), "paint", 0.0008)
        P.box((s * 1.10, 2.604, -0.17), (s * 1.104, 2.62, 1.39), "paint", 0.0008)
        for b in T.bolts("roof"):
            if b.x * s > 0:
                P.bolt((s * 1.113, 2.604, b.z), (0, 1, 0), "paint", s=0.012, h=0.005, stud=0.003)
        P.rivets((s * 1.0995, 2.66, -0.12), (s * 1.0995, 2.66, 1.34), 0.08, (s, 0, 0), "paint", r=0.004)
    # Rivets along the front and back folds of the top.
    P.rivets((-1.04, 2.7205, 1.20), (1.04, 2.7205, 1.20), 0.09, (0, 1, 0), "paint", r=0.0038)
    P.rivets((-1.04, 2.7205, -0.03), (1.04, 2.7205, -0.03), 0.09, (0, 1, 0), "paint", r=0.0038)
    # Crew hatch: a bolted ring, the lid (a round plate stepped twice), its hinge and grab handle.
    c = V3(-0.40, 2.72, 0.62)
    P.tube(c + V3(0, 0.0105, 0), (0, 1, 0), 0.325, 0.285, 0.021, "paint", n=24)
    for k in range(12):
        a = 2 * math.pi * (k + 0.5) / 12
        P.bolt(c + V3(0.305 * math.cos(a), 0.021, 0.305 * math.sin(a)), (0, 1, 0), "paint", s=0.011, h=0.004, stud=0)
    P.cyl(c + V3(0, 0.022, 0), (0, 1, 0), 0.292, 0.012, "paint", n=24, bevel=0.0015, centred=False)
    P.cyl(c + V3(0, 0.034, 0), (0, 1, 0), 0.24, 0.003, "paint", n=24, bevel=0.0008, centred=False)
    P.box((-0.50, 2.737, 0.30), (-0.30, 2.76, 0.34), "paint", 0.0015)            # hinge block
    P.cyl(V3(-0.40, 2.749, 0.32), (1, 0, 0), 0.010, 0.21, "raw_steel" if "raw_steel" in P.tags else "paint", n=10)
    for x in (-0.49, -0.33):
        P.box((x - 0.01, 2.755, 0.49), (x + 0.01, 2.79, 0.51), "paint_frame", 0.002)
    P.box((-0.49, 2.78, 0.49), (-0.31, 2.80, 0.51), "paint_frame", 0.002)
    # Inside: two roof bows (top hat), the dome lamp on its base, the sun visor on two hinges.
    for z in (0.10, 1.05):
        P.box((-1.08, 2.623, z - 0.025), (1.08, 2.638, z + 0.025), "paint", 0.0015)
    P.cyl(V3(0, 2.62, 0.60), (0, -1, 0), 0.04, 0.008, "paint", n=16, centred=False)
    P.cyl(V3(0, 2.612, 0.60), (0, -1, 0), 0.032, 0.012, "lamp_lens", n=16, centred=False, r2=0.02)
    P.box((0.25, 2.5875, 1.095), (0.75, 2.5935, 1.225), "black_metal", 0.0015)
    for x in (0.30, 0.70):
        P.box((x - 0.012, 2.592, 1.20), (x + 0.012, 2.614, 1.222), "black_metal", 0.001)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Cab sides: the rear (B) pillar and the front (A) pillar as folded box section with a flange round the door
# aperture, the top rail with its drip strip, the sill as an open channel, rivet lines on every seam, and the
# two welded stubs the mirror clamps to.
# ---------------------------------------------------------------------------------------------------------
def build_cab_side(P, s):
    X = lambda x: s * x  # noqa: E731
    xi, xo = 1.065, 1.10
    # B pillar: outer skin, inner skin, the rear return, the door-side flange.
    P.box((X(xo - 0.003), 1.122, -0.138), (X(xo), 2.62, 0.0), "paint", 0.001)
    P.box((X(xi), 1.122, -0.138), (X(xi + 0.003), 2.62, 0.0), "paint", 0.001)
    P.box((X(xi), 1.122, -0.138), (X(xo), 2.62, -0.135), "paint", 0.001)
    P.box((X(xi), 1.122, -0.003), (X(xo), 2.56, 0.0), "paint", 0.001)
    # Top rail over the door: box section.
    P.box((X(xi), 2.56, 0.0), (X(xo), 2.62, 1.20), "paint", 0.0015)
    P.box((X(xo), 2.585, 0.0), (X(xo + 0.0005), 2.595, 1.20), "paint", 0.0)       # pressed line along it
    # Sill: an open channel under the door, drain notches implied by gaps (three lengths).
    for (z0, z1) in ((0.0, 0.38), (0.41, 0.79), (0.82, 1.20)):
        P.box((X(1.07), 1.09, z0), (X(1.105), 1.094, z1), "paint", 0.0008)
        P.box((X(1.101), 1.09, z0), (X(1.105), 1.13, z1), "paint", 0.0008)
        P.box((X(1.07), 1.126, z0), (X(1.105), 1.13, z1), "paint", 0.0008)
    for z in (0.05, 0.60, 1.15):
        P.bolt((X(1.105), 1.11, z), (s, 0, 0), "paint", s=0.010, h=0.004, stud=0)
    # A pillar: the lower post (to the scuttle) and the screen post sloping back over it.
    P.box((X(xo - 0.003), 1.122, 1.202), (X(xo), 2.07, 1.388), "paint", 0.001)
    P.box((X(xi), 1.122, 1.202), (X(xi + 0.003), 2.07, 1.388), "paint", 0.001)
    P.box((X(xi), 1.122, 1.202), (X(xo), 2.07, 1.205), "paint", 0.001)
    P.box((X(xi), 1.122, 1.385), (X(xo), 2.01, 1.388), "paint", 0.001)
    P.prism([(1.202, 2.07), (1.388, 2.07), (1.388, 2.01), (1.300, 2.62), (1.202, 2.62)], "x", X(xi), X(xo), "paint", 0.0012)
    # Rivets: the pillars' outer seams.
    for z in (-0.125, -0.013, 1.215, 1.375):
        P.rivets((X(xo + 0.0003), 1.16, z), (X(xo + 0.0003), 2.0 if z > 1 else 2.52, z), 0.075, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(xo + 0.0003), 2.605, 0.04), (X(xo + 0.0003), 2.605, 1.16), 0.085, (s, 0, 0), "paint", r=0.0038)
    # Mirror stubs: a plate welded to the A pillar and a square stub out of it, at each clamp.
    P.beam((X(1.15), 2.18, 1.32), (X(1.15), 2.48, 1.27), 0.022, 0.016, "paint_frame", up=(1, 0, 0), bevel=0.0015)
    for (y, z) in ((2.18, 1.32), (2.48, 1.27)):
        P.box((X(1.10), y - 0.011, z - 0.011), (X(1.139), y + 0.011, z + 0.011), "paint_frame", 0.0015)
        P.box((X(1.139), y - 0.011, z - 0.011), (X(1.161), y + 0.011, z + 0.011), "paint_frame", 0.002)
        P.weld((X(1.1005), y - 0.011, z - 0.011), (X(1.1005), y - 0.011, z + 0.011), "paint_frame", w=0.005, h=0.002, n=(s, -1, 0))
        P.weld((X(1.1005), y + 0.011, z - 0.011), (X(1.1005), y + 0.011, z + 0.011), "paint_frame", w=0.005, h=0.002, n=(s, 1, 0))


# ---------------------------------------------------------------------------------------------------------
# Cab back: a flat steel panel with two pressed horizontal ribs below the window, a folded return at each edge,
# the rear window in a rubber-look (black) glazing strip all round, rivets round the edge.
# ---------------------------------------------------------------------------------------------------------
def build_cab_back():
    P = T.part("cabBack")
    z0, z1 = -0.14, -0.105
    zo = z0
    # Panel round the window: below, above, the two sides (3 mm skin at the back face, a 3 mm inner).
    for (x0, x1, y0, y1) in ((-1.098, 1.098, 1.12, 2.05), (-1.098, 1.098, 2.45, 2.63), (-1.098, -0.46, 2.05, 2.45), (0.46, 1.098, 2.05, 2.45)):
        P.box((x0, y0, zo), (x1, y1, zo + 0.003), "paint", 0.0)
        P.box((x0, y0, z1 - 0.003), (x1, y1, z1), "paint", 0.0)
    # Folded edges and window aperture returns.
    for s in (1, -1):
        P.box((s * 1.095, 1.12, z0), (s * 1.098, 2.63, z1), "paint", 0.0)
        P.box((s * 0.457, 2.05, z0), (s * 0.46, 2.45, z1), "paint", 0.0)
    P.box((-1.098, 1.12, z0), (1.098, 1.123, z1), "paint", 0.0)
    P.box((-1.098, 2.627, z0), (1.098, 2.63, z1), "paint", 0.0)
    # Pressed ribs below the window.
    for y in (1.45, 1.75):
        P.hull([(xx, yy, z0) for xx in (-0.95, 0.95) for yy in (y - 0.02, y + 0.02)] + [(xx, yy, z0 - 0.0035) for xx in (-0.93, 0.93) for yy in (y - 0.011, y + 0.011)], "paint", 0.0)
    # Glazing strip all round the window (black), the glass in it.
    P.box((-0.5, 2.03, -0.148), (0.5, 2.055, -0.095), "black_metal", 0.002)
    P.box((-0.5, 2.445, -0.148), (0.5, 2.47, -0.095), "black_metal", 0.002)
    for s in (1, -1):
        P.box((s * 0.455, 2.055, -0.148), (s * 0.5, 2.445, -0.095), "black_metal", 0.002)
    P.box((-0.46, 2.05, -0.124), (0.46, 2.45, -0.120), "glass", 0.0005)
    # Rubber seal in the black channel, lipped over the glass both sides.
    for zr in (-0.131, -0.120):
        P.box((-0.455, 2.055, zr), (0.455, 2.065, zr + 0.007), "rubber", 0.001)
        P.box((-0.455, 2.435, zr), (0.455, 2.445, zr + 0.007), "rubber", 0.001)
        for x in (-0.455, 0.445):
            P.box((x, 2.065, zr), (x + 0.01, 2.435, zr + 0.007), "rubber", 0.001)
    # Rivets round the outer edge (back face).
    P.rivets((-1.07, 1.15, z0), (1.07, 1.15, z0), 0.09, (0, 0, -1), "paint", r=0.0038)
    P.rivets((-1.07, 2.60, z0), (1.07, 2.60, z0), 0.09, (0, 0, -1), "paint", r=0.0038)
    for s in (1, -1):
        P.rivets((s * 1.07, 1.24, z0), (s * 1.07, 2.52, z0), 0.09, (0, 0, -1), "paint", r=0.0038)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Doors: a box door: outer skin with a pressed panel, inner skin, folded edges, the belt rail strip, the window
# frame of folded channel (window wound up), knuckle hinges with bolted leaves at the old bolts, the outer
# handle on an escutcheon with its lock barrel, the inside pull and the arm rest on two posts, the trim card.
# ---------------------------------------------------------------------------------------------------------
def build_door(P, s):
    X = lambda x: s * x  # noqa: E731
    xi, xo = 1.07, 1.112
    za, zb = 0.008, 1.192
    # Skins and edges.
    P.box((X(xo - 0.003), 1.13, za), (X(xo), 1.95, zb), "paint", 0.0012)
    P.box((X(xi), 1.13, za), (X(xi + 0.003), 1.95, zb), "paint", 0.0012)
    P.box((X(xi), 1.13, za), (X(xo), 1.133, zb), "paint", 0.0)
    P.box((X(xi), 1.13, za), (X(xo), 1.95, za + 0.003), "paint", 0.0)
    P.box((X(xi), 1.13, zb - 0.003), (X(xo), 1.95, zb), "paint", 0.0)
    # Pressed panel in the skin (below the belt), stepped out 3 mm with sloped edges.
    P.hull([(X(xo), y, z) for y in (1.20, 1.52) for z in (0.07, 1.13)] + [(X(xo + 0.003), y, z) for y in (1.215, 1.505) for z in (0.085, 1.115)], "paint", 0.0)
    # Belt rail strip.
    P.box((X(xo), 1.56, 0.05), (X(1.12), 1.61, 1.15), "paint", 0.0015)
    P.rivets((X(1.1203), 1.585, 0.07), (X(1.1203), 1.585, 1.13), 0.095, (s, 0, 0), "paint", r=0.0038)
    # Window frame: top rail, front and back posts, the bottom rail, channel lips.
    P.box((X(1.072), 2.52, 0.01), (X(1.11), 2.56, 1.19), "paint", 0.0015)
    P.box((X(1.072), 1.95, 0.008), (X(1.11), 2.558, 0.045), "paint", 0.0015)
    P.box((X(1.072), 1.95, 1.155), (X(1.11), 2.558, 1.192), "paint", 0.0015)
    P.box((X(1.08), 1.93, 0.01), (X(1.116), 1.962, 1.19), "paint", 0.0015)
    for (y0, y1, z0, z1) in ((2.515, 2.52, 0.045, 1.155), (1.962, 1.967, 0.045, 1.155)):
        P.box((X(1.075), y0, z0), (X(1.078), y1, z1), "paint", 0.0)
        P.box((X(1.098), y0, z0), (X(1.101), y1, z1), "paint", 0.0)
    gtop = 2.52     # (both wound up, as the Drover's and Surveyor's since the person's choice of 16 Dec 2026)
    P.box((X(1.0865), 1.95, 0.045), (X(1.0895), gtop, 1.155), "glass", 0.0005)
    # Rubber run channel in the frame (both sides of the glass) and the waist seals.
    for xx in (1.0835, 1.0895):
        P.box((X(xx), 1.962, 0.045), (X(xx + 0.003), 2.515, 0.052), "rubber", 0.0005)
        P.box((X(xx), 1.962, 1.148), (X(xx + 0.003), 2.515, 1.155), "rubber", 0.0005)
        P.box((X(xx), 2.508, 0.045), (X(xx + 0.003), 2.515, 1.155), "rubber", 0.0005)
    for xx in (1.077, 1.0965):
        P.box((X(xx), 1.958, 0.05), (X(xx + 0.006), 1.968, 1.15), "rubber", 0.001)
    # Door seal round the shut face.
    P.box((X(1.074), 1.135, 0.003), (X(1.108), 1.95, 0.008), "rubber", 0.001)
    P.box((X(1.074), 1.125, 0.012), (X(1.108), 1.13, 1.188), "rubber", 0.001)
    # Hinges: leaves bolted to the door at the old bolts, knuckles round (the pin is round).
    for y in (1.36, 1.84):
        P.box((X(1.10), y - 0.045, 1.10), (X(1.106), y + 0.045, 1.188), "paint", 0.0012)
        P.cyl((X(1.114), y, 1.196), (0, 1, 0), 0.0155, 0.09, "paint", n=12)
        P.cyl((X(1.114), y + 0.047, 1.196), (0, 1, 0), 0.006, 0.006, "paint", n=8)
        P.box((X(1.10), y - 0.045, 1.18), (X(1.128), y + 0.045, 1.188), "paint", 0.001)
        for dz in (-0.036, -0.071):
            for dy in (-0.022, 0.022):
                P.bolt((X(1.106), y + dy, 1.196 + dz), (s, 0, 0), "paint", s=0.009, h=0.004, stud=0, washer=False)
    # Outer handle: a chrome escutcheon with four screws, a pull of flat bar on two pillars, a sprung
    # trigger under it, and the lock barrel (chrome, with its keyhole) in its own bezel.
    P.box((X(1.112), 1.788, 0.062), (X(1.1155), 1.842, 0.272), "chrome", 0.0012)
    for (y, z) in ((1.796, 0.072), (1.834, 0.072), (1.796, 0.262), (1.834, 0.262)):
        P.cyl((X(1.1155), y, z), (s, 0, 0), 0.0032, 0.0012, "raw_steel", n=10, centred=False, bevel=0.0003)
        P.box((X(1.1166), y - 0.0025, z - 0.0004), (X(1.1168), y + 0.0025, z + 0.0004), "black_metal", 0.0)
    for z in (0.078, 0.188):
        P.box((X(1.1155), 1.802, z), (X(1.132), 1.828, z + 0.014), "chrome", 0.0015)
    P.box((X(1.128), 1.80, 0.074), (X(1.14), 1.83, 0.206), "chrome", 0.002)
    P.box((X(1.1155), 1.805, 0.096), (X(1.122), 1.825, 0.176), "black_metal", 0.001)      # the recess behind it
    P.box((X(1.118), 1.795, 0.11), (X(1.124), 1.802, 0.16), "chrome", 0.0008)              # trigger
    P.cyl((X(1.1155), 1.815, 0.236), (s, 0, 0), 0.012, 0.004, "chrome", n=32, centred=False, bevel=0.0006)
    P.cyl((X(1.1195), 1.815, 0.236), (s, 0, 0), 0.0085, 0.004, "chrome", n=32, centred=False, bevel=0.0006)
    P.box((X(1.1233), 1.809, 0.2352), (X(1.1237), 1.821, 0.2368), "black_metal", 0.0)       # keyhole
    P.cyl((X(1.1233), 1.8165, 0.236), (s, 0, 0), 0.0022, 0.0006, "black_metal", n=10, centred=False, bevel=0.0)
    # Inside: trim card (canvas over board), its edge strip, the pull handle and the arm rest on two posts.
    P.box((X(1.062), 1.23, 0.07), (X(1.07), 1.87, 1.13), "canvas", 0.003)
    for y in (1.40, 1.66):
        P.box((X(1.0615), y - 0.003, 0.09), (X(1.062), y + 0.003, 1.11), "canvas", 0.0)
    # Inside handle: a lever on a boss in a pressed dish, screwed through the inner skin.
    P.box((X(1.062), 1.494, 0.235), (X(1.065), 1.572, 0.325), "raw_steel", 0.0015)
    P.cyl((X(1.062), 1.533, 0.30), (-s, 0, 0), 0.016, 0.012, "raw_steel", n=32, centred=False, bevel=0.001)
    P.beam((X(1.044), 1.533, 0.30), (X(1.040), 1.515, 0.238), 0.014, 0.008, "raw_steel", up=(1, 0, 0), bevel=0.0015)
    P.box((X(1.032), 1.505, 0.235), (X(1.046), 1.522, 0.25), "raw_steel", 0.002)
    for (y, z) in ((1.50, 0.245), (1.566, 0.315)):
        P.cyl((X(1.062), y, z), (-s, 0, 0), 0.003, 0.0012, "raw_steel", n=10, centred=False, bevel=0.0003)
    # Grab handle: a round bar loop on two feet at the inner skin (Dead Iron's loop).
    P.cyl((X(1.02), 1.70, 0.815), (0, 0, 1), 0.0095, 0.25, "paint_frame", n=10)
    for z in (0.685, 0.945):
        P.cyl((X(1.04), 1.70, z), (1, 0, 0), 0.0095, 0.048, "paint_frame", n=10)
        P.box((X(1.058), 1.691, z - 0.014), (X(1.064), 1.709, z + 0.014), "paint_frame", 0.001)


# ---------------------------------------------------------------------------------------------------------
# Windscreen frame: two flat panes in a frame of folded channel: side posts, centre post, top and bottom
# rails, glazing beads round each pane, wiper motors' cover plates on the top rail and the two wipers.
# ---------------------------------------------------------------------------------------------------------
def build_screen_frame():
    P = T.part("screenFrame")
    for s in (1, -1):
        X = lambda x: s * x  # noqa: E731
        # Side post: channel sloping with the screen.
        P.hull([(X(1.01), 2.045, 1.330), (X(1.096), 2.045, 1.330), (X(1.01), 2.045, 1.393), (X(1.096), 2.045, 1.393),
                (X(1.01), 2.635, 1.237), (X(1.096), 2.635, 1.237), (X(1.01), 2.635, 1.30), (X(1.096), 2.635, 1.30)], "paint", 0.0015)
        # Glazing beads: bottom and top of each pane, riveted.
        P.box((X(0.03), 2.115, 1.358), (X(1.01), 2.139, 1.372), "paint", 0.0012)
        P.box((X(0.03), 2.556, 1.285), (X(1.01), 2.58, 1.299), "paint", 0.0012)
        P.rivets((X(0.08), 2.127, 1.372), (X(0.96), 2.127, 1.372), 0.12, (0, 0.2, 1), "paint", r=0.0035)
        P.rivets((X(0.08), 2.568, 1.299), (X(0.96), 2.568, 1.299), 0.12, (0, 0.2, 1), "paint", r=0.0035)
        # Rubber glazing seal round the pane: bottom, top, both sides (following the slope).
        xa, xb = sorted((X(0.03), X(1.01)))
        P.hull([(x, y, z) for x in (xa, xb) for (y, z) in ((2.139, 1.348), (2.139, 1.362), (2.148, 1.347), (2.148, 1.361))], "rubber", 0.001)
        P.hull([(x, y, z) for x in (xa, xb) for (y, z) in ((2.548, 1.284), (2.548, 1.298), (2.556, 1.283), (2.556, 1.297))], "rubber", 0.001)
        for x0 in (xa, xb - 0.009):
            P.hull([(x, y, z) for x in (x0, x0 + 0.009) for (y, z) in ((2.139, 1.348), (2.139, 1.362), (2.556, 1.283), (2.556, 1.297))], "rubber", 0.001)
        # Wiper: spindle boss, the arm (flat bar) out to the blade, the blade's carrier and rubber (black).
        P.cyl((X(0.16), 2.105, 1.384), (0, 0.13, 1), 0.019, 0.048, "paint_frame", n=12)
        P.beam((X(0.165), 2.118, 1.381), (X(0.60), 2.155, 1.381), 0.012, 0.022, "paint_frame", up=(0, 0, 1), bevel=0.001)
        P.beam((X(0.38), 2.141, 1.369), (X(0.86), 2.175, 1.365), 0.016, 0.016, "black_metal", up=(0, 0, 1), bevel=0.001)
        P.beam((X(0.385), 2.141, 1.359), (X(0.855), 2.175, 1.355), 0.004, 0.006, "black_metal", up=(0, 0, 1), bevel=0.0)
    # Centre post, bottom rail, top rail, the screen's bolts along the bottom.
    P.hull([(x, 2.045, z) for x in (-0.03, 0.03) for z in (1.33, 1.393)] + [(x, 2.635, z) for x in (-0.03, 0.03) for z in (1.237, 1.30)], "paint", 0.0015)
    P.box((-1.092, 2.05, 1.33), (1.092, 2.115, 1.39), "paint", 0.0015)
    P.box((-1.094, 2.58, 1.24), (1.094, 2.64, 1.30), "paint", 0.0015)
    for x in (-0.9, -0.3, 0.3, 0.9):
        P.bolt((x, 2.08, 1.39), (0, 0, 1), "paint", s=0.011, h=0.004, stud=0)
    return [P]


def build_screens():
    out = []
    for pid in ("screenL", "screenR"):
        P = T.part(pid)
        s = 1 if pid == "screenL" else -1
        x0, x1 = sorted((s * 0.03, s * 1.01))
        # A flat pane, 5 mm, laid in the frame's slope.
        P.hull([(x, 2.115, z) for x in (x0, x1) for z in (1.347, 1.352)] + [(x, 2.58, z) for x in (x0, x1) for z in (1.275, 1.280)], "glass", 0.0008)
        out.append(P)
    return out


# ---------------------------------------------------------------------------------------------------------
# Scuttle: the cowl panel between bonnet and screen (flat facets), its front lip, rivets, and the two side
# vents on the cab front: louvred plates on hinged flaps.
# ---------------------------------------------------------------------------------------------------------
def build_scuttle():
    P = T.part("scuttle")
    prof = [(1.20, 2.07), (1.41, 2.065), (1.44, 2.01), (1.35, 2.01), (1.20, 2.02)]
    P.prism(prof, "x", -1.094, 1.094, "paint", 0.0015)
    P.rivets((-1.04, 2.068, 1.24), (1.04, 2.068, 1.24), 0.10, (0, 1, 0), "paint", r=0.0038)
    P.rivets((-1.04, 2.066, 1.38), (1.04, 2.066, 1.38), 0.10, (0, 1, 0), "paint", r=0.0038)
    # Washer jets: a chrome body on a rubber pad, screwed down, with its black ball jet aimed at the glass.
    for x in (-0.42, 0.42):
        P.box((x - 0.012, 2.068, 1.29), (x + 0.012, 2.071, 1.33), "rubber", 0.0008)
        P.hull([(x + dx, 2.071, z) for dx in (-0.008, 0.008) for z in (1.293, 1.327)] + [(x + dx, 2.084, z) for dx in (-0.006, 0.006) for z in (1.298, 1.318)], "chrome", 0.0012)
        P.cyl((x, 2.084, 1.30), (0, 0.6, -0.8), 0.0045, 0.006, "black_metal", n=16, centred=False)
        P.cyl((x, 2.072, 1.325), (0, 1, 0), 0.0035, 0.002, "chrome", n=12, centred=False)
    # Flap vents on the cab front beside the bonnet: a frame, mesh behind, the flap hinged along its top and
    # propped open on two stays (the old vent plates and hinge blocks).
    import math
    for s in (1, -1):
        X = lambda x: s * x  # noqa: E731
        x0, x1 = sorted((X(0.72), X(1.0)))
        P.box((x0, 1.62, 1.39), (x1, 1.632, 1.393), "paint", 0.0008)
        P.box((x0, 1.848, 1.39), (x1, 1.86, 1.393), "paint", 0.0008)
        P.box((x0, 1.632, 1.39), (x0 + 0.012, 1.848, 1.393), "paint", 0.0008)
        P.box((x1 - 0.012, 1.632, 1.39), (x1, 1.848, 1.393), "paint", 0.0008)
        P.mesh_grid(x0 + 0.012, x1 - 0.012, 1.632, 1.848, 1.387, 0.014, 0.0025, "black_metal", depth=0.002)
        P.box((x0, 1.632, 1.383), (x1, 1.848, 1.385), "black_metal", 0.0)
        # The flap: 2 mm plate with folded edges and a pressed rib, opened 18 degrees on its hinge.
        a = math.radians(18)
        hy, hz = 1.858, 1.402
        L = 0.226

        def F(x, d, out=0.0):   # a point on the flap: d down from the hinge, `out` off its face
            return (x, hy - d * math.cos(a) + out * math.sin(a), hz + d * math.sin(a) + out * math.cos(a))
        P.hull([F(x, d, o) for x in (x0 + 0.004, x1 - 0.004) for d in (0.0, L) for o in (0.0, 0.002)], "paint", 0.0008)
        for xx in (x0 + 0.004, x1 - 0.016):
            P.hull([F(x, d, o) for x in (xx, xx + 0.012) for d in (0.0, L) for o in (-0.012, 0.0)], "paint", 0.0)
        P.hull([F(x, d, o) for x in (x0 + 0.004, x1 - 0.004) for d in (L - 0.012, L) for o in (-0.012, 0.0)], "paint", 0.0)
        P.hull([F(x, d, o) for x in (x0 + 0.04, x1 - 0.04) for d in (0.10, 0.125) for o in (0.002, 0.006)], "paint", 0.0)
        P.cyl(((x0 + x1) / 2, hy, hz + 0.004), (1, 0, 0), 0.0055, x1 - x0 - 0.01, "paint", n=24)
        for xx in (x0 + 0.06, x1 - 0.06):
            P.cyl((xx, hy, hz + 0.004), (1, 0, 0), 0.0062, 0.03, "paint", n=24)
        # Stays: flat bar from the frame's lower corners to the flap's bottom edge, a knob on each.
        for xx in (x0 + 0.008, x1 - 0.008):
            P.beam((xx, 1.64, 1.394), F(xx, L - 0.02, 0.0), 0.004, 0.012, "paint_frame", up=(0, 1, 0), bevel=0.0008)
            P.cyl(F(xx, L - 0.02, 0.006), (0, math.sin(a), math.cos(a)), 0.006, 0.008, "paint_frame", n=16)
        # Hinge blocks under the vent (the old ones).
        hx0, hx1 = sorted((X(0.84), X(0.88)))
        P.box((hx0, 1.60, 1.392), (hx1, 1.63, 1.41), "paint_frame", 0.0012)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Bonnet top: three flat facets (the centre flat and the two sloping shoulders) in 2.5 mm sheet, the centre
# hinge strip as a piano hinge, three pressed stiffeners, folded edges, rivets, and two braces underneath.
# ---------------------------------------------------------------------------------------------------------
def build_bonnet_top():
    P = T.part("bonnetTop")
    t = 0.0025
    zb, zf = 1.40, 2.96
    lip = 0.025          # the panel's folded edges go 25 mm down (Dead Iron's was a 25 mm slab)

    def y_c(z):  # centre top's height along z
        return 1.91 + (1.87 - 1.91) * (z - zb) / (zf - zb)

    def y_s(z):
        return 1.81 + (1.75 - 1.81) * (z - zb) / (zf - zb)

    def x_c(z):
        return 0.30 + (0.24 - 0.30) * (z - zb) / (zf - zb)

    def x_s(z):
        return 0.63 + (0.50 - 0.63) * (z - zb) / (zf - zb)

    slab(P, [(-x_c(zb), y_c(zb), zb), (x_c(zb), y_c(zb), zb), (x_c(zf), y_c(zf), zf), (-x_c(zf), y_c(zf), zf)], (0, 1, 0), t, "paint")
    # Front and back edges folded down, across the centre and both shoulders.
    for z, dz in ((zb, 1), (zf, -1)):
        pts = [(-x_s(z), y_s(z)), (-x_c(z), y_c(z)), (x_c(z), y_c(z)), (x_s(z), y_s(z))]
        for (xa, ya), (xb, yb) in zip(pts[:-1], pts[1:]):
            P.hull([(xa, ya, z), (xb, yb, z), (xa, ya - lip, z), (xb, yb - lip, z),
                    (xa, ya, z + dz * t), (xb, yb, z + dz * t), (xa, ya - lip, z + dz * t), (xb, yb - lip, z + dz * t)], "paint", 0.0)
    for s in (1, -1):
        q = [(s * x_c(zb), y_c(zb), zb), (s * x_s(zb), y_s(zb), zb), (s * x_s(zf), y_s(zf), zf), (s * x_c(zf), y_c(zf), zf)]
        a, b, c = (Vector(q[i]) for i in range(3))
        n = (b - a).cross(c - a)
        if n.y < 0:
            n = -n
        slab(P, q, n, t, "paint")
        # Folded lip down at the outer edge.
        P.hull([(s * x_s(z), y_s(z) - dy, z) for z in (zb, zf) for dy in (0.0, lip)] +
               [(s * (x_s(z) - t), y_s(z) - dy, z) for z in (zb, zf) for dy in (0.0, lip)], "paint", 0.0)
        # Rivets along the shoulder fold and the outer edge.
        P.rivets((s * x_c(zb + 0.05), y_c(zb + 0.05) + 0.0005, zb + 0.05), (s * x_c(zf - 0.05), y_c(zf - 0.05) + 0.0005, zf - 0.05), 0.10, (0, 1, 0), "paint", r=0.0036)
        P.rivets((s * (x_s(zb + 0.05) + 0.0003), y_s(zb + 0.05) - 0.012, zb + 0.05), (s * (x_s(zf - 0.05) + 0.0003), y_s(zf - 0.05) - 0.012, zf - 0.05), 0.10, (s, 0, 0), "paint", r=0.0036)
        # Lift handles near the back: a flat-bar staple on two welded feet.
        for z in (1.60,):
            xh = s * (x_c(z) + x_s(z)) / 2
            yh = (y_c(z) + y_s(z)) / 2
            for dz in (-0.05, 0.05):
                P.box((xh - 0.006, yh, z + dz - 0.006), (xh + 0.006, yh + 0.025, z + dz + 0.006), "paint", 0.001)
            P.box((xh - 0.006, yh + 0.02, z - 0.056), (xh + 0.006, yh + 0.03, z + 0.056), "paint", 0.0015)
    # Centre piano hinge: a strip, its knuckles (round pin).
    P.hull([(-0.011, y_c(zb), zb), (0.011, y_c(zb), zb), (-0.011, y_c(zf), zf), (0.011, y_c(zf), zf),
            (-0.011, y_c(zb) + 0.012, zb), (0.011, y_c(zb) + 0.012, zb), (-0.011, y_c(zf) + 0.012, zf), (0.011, y_c(zf) + 0.012, zf)], "paint", 0.0015)
    for k in range(12):
        z0 = zb + 0.02 + k * 0.128
        P.cyl((0, y_c(z0 + 0.05) + 0.012, z0 + 0.05), (0, (y_c(zf) - y_c(zb)) / (zf - zb), 1), 0.006, 0.09, "paint", n=8)
    # Stiffening straps across the centre flat.
    for (z, y) in ((2.71, 1.876), (2.18, 1.89), (1.65, 1.904)):
        P.box((-0.05, y, z - 0.03), (0.05, y + 0.012, z + 0.03), "paint", 0.002)
        for dx in (-0.035, 0.035):
            P.rivet((dx, y + 0.012, z), (0, 1, 0), "paint", r=0.0035)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Bonnet sides: hinged side panels, two banks of pressed louvres (each a hood over a black slot), a folded
# bottom edge, a stiffener, the hinge knuckles and the two catches.
# ---------------------------------------------------------------------------------------------------------
def build_bonnet_side(P, s):
    X = lambda x: s * x  # noqa: E731

    # The panel lies in a plane slanting in plan: outer face x 0.651 at z 1.412, 0.523 at z 2.948; its edges
    # are folded in 22 mm (Dead Iron's was a 22 mm slab).
    def xo(z):
        return 0.651 + (0.523 - 0.651) * (z - 1.412) / (2.948 - 1.412)

    def yt(z):
        return 1.806 + (1.746 - 1.806) * (z - 1.412) / (2.948 - 1.412)

    t, d = 0.0025, 0.022
    za, zb = 1.412, 2.948
    P.hull([(X(xo(z) - dx), y, z) for z in (za, zb) for dx in (0, t) for y in (1.31, yt(z))], "paint", 0.001)
    # Folded edges: bottom, top, front and back, 22 mm inward.
    P.hull([(X(xo(z) - dx), y, z) for z in (za, zb) for dx in (0, d) for y in (1.31, 1.313)], "paint", 0.0)
    P.hull([(X(xo(z) - dx), yt(z) - dy, z) for z in (za, zb) for dx in (0, d) for dy in (0, 0.003)], "paint", 0.0)
    for z, dz in ((za, 1), (zb, -1)):
        P.hull([(X(xo(z) - dx), y, z + dz * k) for dx in (0, d) for y in (1.31, yt(z)) for k in (0, t)], "paint", 0.0)
    # Louvres: two banks of six, each a hood pressed out over a slot with a duct behind it.
    for (z0, z1, xin, xout) in ((1.65, 2.15, 0.58, 0.640), (2.19, 2.69, 0.536, 0.595)):
        x0, x1 = xo(z0), xo(z1)
        for k in range(6):
            y = 1.40 + 0.045 * k
            # the slot's duct behind (black), back to Dead Iron's inner line
            P.hull([(X(x0 - 0.001), y - 0.008, z0 + 0.02), (X(x1 - 0.001), y - 0.008, z1 - 0.02), (X(x0 - 0.001), y + 0.004, z0 + 0.02), (X(x1 - 0.001), y + 0.004, z1 - 0.02),
                    (X(xin + 0.004), y - 0.008, z0 + 0.02), (X(xin + 0.004), y - 0.008, z1 - 0.02), (X(xin + 0.004), y + 0.004, z0 + 0.02), (X(xin + 0.004), y + 0.004, z1 - 0.02)], "black_metal", 0.0)
            # the hood, pressed out to Dead Iron's outer line, open at the bottom
            P.hull([(X(x0), y + 0.014, z0), (X(x1), y + 0.014, z1), (X(x0), y - 0.012, z0), (X(x1), y - 0.012, z1),
                    (X(xout), y - 0.010, z0 + 0.012), (X(xout), y - 0.010, z1 - 0.012),
                    (X(xout), y - 0.004, z0 + 0.012), (X(xout), y - 0.004, z1 - 0.012)], "paint", 0.0)
    # Stiffener along the top inside.
    P.hull([(X(xo(z) - dx), y, z) for z in (1.45, 2.90) for y in (1.70, 1.72) for dx in (t, t + 0.012)], "paint", 0.0)
    # Hinge knuckles at front and back (paint_frame), each on a bolted leaf.
    P.box((X(0.535), 1.32, 2.78), (X(0.551), 1.40, 2.82), "paint_frame", 0.0015)
    P.box((X(0.639), 1.32, 1.54), (X(0.655), 1.40, 1.58), "paint_frame", 0.0015)
    for (x, z) in ((0.543, 2.80), (0.647, 1.56)):
        P.cyl((X(x), 1.36, z), (0, 1, 0), 0.007, 0.084, "paint_frame", n=8)
    # Catch: a sprung flat bar on a bracket, its two pins.
    P.box((X(0.583), 1.37, 2.082), (X(0.62), 1.389, 2.279), "paint_frame", 0.0015)
    for z in (2.11, 2.25):
        P.cyl((X(0.626), 1.38, z), (s, 0, 0), 0.009, 0.018, "paint_frame", n=10)


# ---------------------------------------------------------------------------------------------------------
# Grille: a flat frame (chamfered top corners), eight flat bars welded top and bottom, woven mesh behind, a
# top and bottom rail, the badge plate, the lower apron with its stiffening fold, bolts at the old bolts.
# ---------------------------------------------------------------------------------------------------------
def build_grille():
    P = T.part("grille")
    # Frame: the outline less the opening, as four flat members (front face 13 cm deep box).
    P.prism([(-0.5, 0.98), (0.5, 0.98), (0.5, 1.07), (-0.5, 1.07)], "z", 2.96, 3.09, "paint", 0.002)
    P.prism([(-0.5, 1.75), (0.5, 1.75), (0.3, 1.88), (-0.3, 1.88)], "z", 2.96, 3.09, "paint", 0.002, convex=True)
    for s in (1, -1):
        P.box((s * 0.43, 1.07, 2.96), (s * 0.5, 1.75, 3.09), "paint", 0.002)
    # Mesh behind the bars.
    P.mesh_grid(-0.43, 0.43, 1.07, 1.78, 3.090, 0.025, 0.004, "black_metal", depth=0.003)
    # Bars, welded at each end.
    for x in (-0.376, -0.269, -0.161, -0.054, 0.054, 0.161, 0.269, 0.376):
        P.box((x - 0.014, 1.06, 3.094), (x + 0.014, 1.79, 3.118), "paint", 0.0015)
        for y in (1.075, 1.78):
            P.weld((x - 0.014, y, 3.118), (x + 0.014, y, 3.118), "paint", w=0.005, h=0.002, n=(0, 0, 1))
    # Rails top and bottom.
    P.box((-0.45, 1.04, 3.092), (0.45, 1.075, 3.125), "paint", 0.002)
    P.box((-0.45, 1.78, 3.09), (0.45, 1.815, 3.125), "paint", 0.002)
    # Badge plate with its four rivets.
    P.box((-0.04, 0.97, 3.085), (0.04, 1.05, 3.099), "black_metal", 0.002)
    P.box((-0.034, 0.976, 3.099), (0.034, 1.044, 3.102), "chrome", 0.0008)
    for k in range(3):
        P.box((-0.026, 0.988 + k * 0.018, 3.102), (0.026, 0.996 + k * 0.018, 3.1035), "black_metal", 0.0)
    for (x, y) in ((-0.03, 0.98), (0.03, 0.98), (-0.03, 1.04), (0.03, 1.04)):
        P.rivet((x, y, 3.099), (0, 0, 1), "black_metal", r=0.0035)
    # Lower apron with a folded bottom edge.
    P.box((-0.46, 0.72, 3.02), (0.46, 0.98, 3.024), "paint", 0.001)
    P.box((-0.46, 0.72, 3.024), (0.46, 0.725, 3.06), "paint", 0.001)
    P.box((-0.46, 0.975, 3.024), (0.46, 0.98, 3.06), "paint", 0.001)
    for s in (1, -1):
        P.box((s * 0.456, 0.725, 3.024), (s * 0.46, 0.975, 3.06), "paint", 0.001)
    # Bolts at the old bolts (on the frame face).
    for b in T.bolts("grille"):
        P.bolt((b.x, b.y, 3.09), (0, 0, 1), "paint", s=0.012, h=0.005, stud=0.003)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Headlamps: a round bowl (a real round lamp) faceted in flats, a stepped bezel ring, the fluted lens, the
# guard of welded flat bar in front, and the cranked bracket to the grille with its bolted foot on the wing.
# ---------------------------------------------------------------------------------------------------------
def build_lamp(P, s):
    X = lambda x: s * x  # noqa: E731
    c = V3(X(0.78), 1.52, 3.05)
    # Bowl (a real round lamp): stepped frustums back from the bezel to a short neck.
    P.cyl(c + V3(0, 0, -0.06), (0, 0, 1), 0.112, 0.042, "paint", n=64, r2=0.118, centred=False)
    P.cyl(c + V3(0, 0, -0.12), (0, 0, 1), 0.09, 0.06, "paint", n=64, r2=0.112, centred=False)
    P.cyl(c + V3(0, 0, -0.18), (0, 0, 1), 0.045, 0.06, "paint", n=48, r2=0.09, centred=False)
    P.cyl(c + V3(0, 0, -0.04), (0, 0, 1), 0.119, 0.012, "paint", n=64, centred=False)     # the bowl's rolled rim
    # Chrome bezel ring (two steps) on a rubber seal, the reflector bowl behind the lens, the bulb's shield,
    # the lens and its flutes.
    P.tube(c + V3(0, 0, -0.004), (0, 0, 1), 0.119, 0.103, 0.008, "chrome", n=64)
    P.tube(c + V3(0, 0, -0.011), (0, 0, 1), 0.121, 0.112, 0.006, "chrome", n=64)
    P.tube(c + V3(0, 0, -0.016), (0, 0, 1), 0.117, 0.101, 0.006, "rubber", n=64)
    P.sweep_ring(c + V3(0, 0, -0.09), (0, 0, 1), [(0.03, 0.0), (0.06, 0.03), (0.085, 0.055), (0.099, 0.078), (0.097, 0.078), (0.083, 0.057), (0.058, 0.033), (0.028, 0.003)], "chrome", n=48)
    P.cyl(c + V3(0, 0, -0.06), (0, 0, 1), 0.016, 0.03, "chrome", n=24, centred=False)
    P.cyl(c + V3(0, 0, -0.012), (0, 0, 1), 0.101, 0.006, "lamp_lens", n=64, centred=False, bevel=0.0008)
    for k in range(-3, 4):
        x = c.x + k * 0.025
        h = (0.1 ** 2 - (k * 0.025) ** 2) ** 0.5 * 0.9
        P.box((x - 0.009, c.y - h, c.z - 0.006), (x + 0.009, c.y + h, c.z - 0.0035), "lamp_lens", 0.0)
    # Guard: three horizontal flat bars, two uprights, their legs back to the bezel.
    xa, xb = sorted((X(0.66), X(0.90)))
    for y in (1.465, 1.52, 1.575):
        P.box((xa, y - 0.006, 3.06), (xb, y + 0.006, 3.075), "paint_frame", 0.0012)
    for x in (X(0.66), X(0.90)):
        P.box((x - 0.006, 1.455, 3.062), (x + 0.006, 1.585, 3.074), "paint_frame", 0.0012)
        P.box((x - 0.006, 1.514, 2.99), (x + 0.006, 1.526, 3.068), "paint_frame", 0.0012)
    # Bracket arm to the grille (flat bar) with its bolt.
    a0, a1 = sorted((X(0.48), X(0.70)))
    P.box((a0, 1.503, 2.902), (a1, 1.537, 2.935), "paint", 0.0015)
    P.bolt((X(0.52), 1.537, 2.918), (0, 1, 0), "paint", s=0.011, h=0.004, stud=0)
    # Post from the bowl's underside down and back to its foot on the wing.
    P.beam((X(0.78), 1.44, 2.935), (X(0.78), 1.30, 2.825), 0.03, 0.03, "paint", up=(0, 0.6, -0.8))
    P.box((X(0.755), 1.289, 2.813), (X(0.805), 1.30, 2.865), "paint", 0.001)


# ---------------------------------------------------------------------------------------------------------
# Front wings: flat-faceted (flat top, sloped front and back) in folded sheet, open underneath, the outer
# valance as a separate plate with its beaded edge, rivets along every fold, the side lamp on its plinth and
# the front stay down to the dumb iron.
# ---------------------------------------------------------------------------------------------------------
def build_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    prof = [(1.077, 0.731), (1.07, 0.76), (1.31, 0.82), (1.31, 1.27), (1.51, 1.47), (2.49, 1.47), (2.77, 1.30), (2.87, 0.98)]
    # Top sheet over the wheel (flat facets).
    strip_profile(P, prof, X(0.7), X(1.198), 0.0035, "paint", centre=(1.95, 0.93))
    # Inner edge: a folded lip down the inside.
    P.prism([(z, y) for (z, y) in prof[1:]] + [(z, max(0.735, y - 0.03)) for (z, y) in reversed(prof[1:])], "x", X(0.70), X(0.703), "paint", 0.0)
    # Outer valance (the old outer plate): its shape, 34 mm with a beaded edge.
    vprof = [(1.07, 0.767), (1.085, 0.707), (1.366, 0.801), (1.369, 1.259), (1.52, 1.416), (2.482, 1.416), (2.721, 1.269), (2.811, 0.969),
             (2.87, 0.987), (2.77, 1.307), (2.49, 1.477), (1.51, 1.477), (1.312, 1.277), (1.312, 0.827)]
    P.prism(vprof, "x", X(1.198), X(1.226), "paint", 0.0015)
    # Bead along the valance's outer face (a flat strip), and rivets.
    P.rivets((X(1.2263), 1.445, 1.55), (X(1.2263), 1.445, 2.45), 0.09, (s, 0, 0), "paint", r=0.004)
    P.rivets((X(1.2263), 1.06, 1.338), (X(1.2263), 1.25, 1.338), 0.07, (s, 0, 0), "paint", r=0.004)
    P.rivets((X(1.2), 1.4735, 1.56), (X(1.2), 1.4735, 2.44), 0.09, (0, 1, 0), "paint", r=0.0038)
    P.box((X(1.226), 1.41, 1.53), (X(1.232), 1.416, 2.47), "paint", 0.0)
    # Side lamp: a plinth (paint) and the amber lamp.
    P.box((X(1.105), 1.46, 2.33), (X(1.135), 1.50, 2.37), "paint", 0.0015)
    P.cyl((X(1.12), 1.48, 2.355), (0, 1, 0), 0.04, 0.012, "chrome", n=48, centred=False)
    P.cyl((X(1.12), 1.492, 2.355), (0, 1, 0), 0.034, 0.05, "lamp_amber", n=48, centred=False, r2=0.03)
    P.cyl((X(1.12), 1.542, 2.355), (0, 1, 0), 0.03, 0.012, "chrome", n=48, centred=False, r2=0.012)
    for k in range(4):
        P.box((X(1.12) - 0.0345, 1.50 + k * 0.011, 2.354), (X(1.12) + 0.0345, 1.503 + k * 0.011, 2.356), "lamp_amber", 0.0)
    # Front stay: a flat bar from the wing's nose down to the dumb iron, with a gusset.
    a0, a1 = sorted((X(0.452), X(0.808)))
    P.beam((X(0.79), 1.0, 2.83), (X(0.47), 0.9, 3.09), 0.04, 0.012, "paint_frame", up=(0, 1, 0))
    P.box((X(0.452) if s > 0 else X(0.476), 0.889, 3.06), (X(0.476) if s > 0 else X(0.452), 0.93, 3.108), "paint_frame", 0.0012)
    P.bolt((X(0.464), 0.926, 3.084), (0, 1, 0), "paint_frame", s=0.009, h=0.003, stud=0, washer=False)


def build_inner_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    # Vertical plate (24 mm: two skins and a folded edge), the tapered top flange, the sloped splash shelf.
    P.box((X(0.458), 0.98, 1.40), (X(0.461), 1.308, 2.96), "paint", 0.0)
    P.box((X(0.479), 0.98, 1.40), (X(0.482), 1.308, 2.96), "paint", 0.0)
    P.box((X(0.458), 0.98, 1.40), (X(0.482), 0.984, 2.96), "paint", 0.0)
    for z in (1.40, 2.957):
        P.box((X(0.458), 0.98, z), (X(0.482), 1.308, z + 0.003), "paint", 0.0)
    # Lightening pressings in the outer skin.
    for z in (1.70, 2.20, 2.70):
        P.hull([(X(0.482), y, zz) for y in (1.03, 1.25) for zz in (z - 0.15, z + 0.15)] + [(X(0.476), y, zz) for y in (1.05, 1.23) for zz in (z - 0.13, z + 0.13)], "paint", 0.0)
    # Top flange: tapered toward the front.
    P.hull([(X(0.46), y, 1.402) for y in (1.285, 1.31)] + [(X(0.46), y, 2.958) for y in (1.285, 1.31)]
           + [(X(0.642), y, 1.402) for y in (1.285, 1.31)] + [(X(0.512), y, 2.958) for y in (1.285, 1.31)], "paint", 0.0015)
    P.rivets((X(0.50), 1.31, 1.45), (X(0.50), 1.31, 2.91), 0.09, (0, 1, 0), "paint", r=0.0036)
    # Splash shelf: a plate sloping up to the wing, a turned-down edge, two gussets.
    P.hull([(X(0.47), y, z) for y in (1.285, 1.31) for z in (1.51, 2.49)] + [(X(0.71), y, z) for y in (1.445, 1.47) for z in (1.51, 2.49)], "paint", 0.0015)
    for z in (1.60, 2.40):
        P.hull([(X(0.482), 1.31, z - 0.003), (X(0.482), 1.31, z + 0.003), (X(0.69), 1.455, z - 0.003), (X(0.69), 1.455, z + 0.003),
                (X(0.482), 1.27, z - 0.003), (X(0.482), 1.27, z + 0.003)], "paint", 0.0)
    for z in (1.70, 2.00, 2.30):
        P.rivet((X(0.62), 1.4115, z), (-s * 0.55, 0.83, 0), "paint", r=0.0036)


# ---------------------------------------------------------------------------------------------------------
# Bumper: a pressed C-channel with its ends cut back at 45 degrees and welded closed, a top plate, the two
# dumb-iron uprights with gussets, bolts at the old bolts.
# ---------------------------------------------------------------------------------------------------------
def build_bumper():
    P = T.part("bumper")
    # Face, top and bottom flanges (open at the back), the angled end caps.
    P.prism([(-1.08, 3.37), (1.08, 3.37), (1.17, 3.30), (1.17, 3.24), (1.164, 3.24), (1.164, 3.298), (1.077, 3.364), (-1.077, 3.364), (-1.164, 3.298), (-1.164, 3.24), (-1.17, 3.24), (-1.17, 3.30)],
            "y", 0.73, 0.95, "paint", 0.0015)
    P.prism([(-1.08, 3.37), (1.08, 3.37), (1.17, 3.30), (1.17, 3.24), (-1.17, 3.24), (-1.17, 3.30)], "y", 0.73, 0.736, "paint", 0.0, convex=True)
    P.prism([(-1.08, 3.37), (1.08, 3.37), (1.17, 3.30), (1.17, 3.24), (-1.17, 3.24), (-1.17, 3.30)], "y", 0.944, 0.95, "paint", 0.0, convex=True)
    for s in (1, -1):
        P.weld((s * 1.08, 0.735, 3.37), (s * 1.08, 0.945, 3.37), "paint", w=0.006, h=0.0025, n=(s, 0, 1))
    # Top tread plate.
    P.box((-1.12, 0.95, 3.25), (1.12, 0.965, 3.36), "paint", 0.0015)
    # Dumb-iron uprights, with a gusset welded each side.
    for s in (1, -1):
        x0, x1 = sorted((s * 0.47, s * 0.57))
        P.box((x0, 0.66, 3.36), (x1, 1.04, 3.42), "paint", 0.002)
        P.weld((x0, 0.951, 3.37), (x0, 0.951, 3.415), "paint", w=0.006, h=0.0025, n=(-1, 1, 0))
        P.weld((x1, 0.951, 3.37), (x1, 0.951, 3.415), "paint", w=0.006, h=0.0025, n=(1, 1, 0))
        P.rivets((s * 0.52, 0.69, 3.42), (s * 0.52, 1.01, 3.42), 0.08, (0, 0, 1), "paint", r=0.0045)
    for b in T.bolts("bumper"):
        P.bolt((b.x, b.y, 3.37 if abs(b.x) > 0.6 else 3.4185), (0, 0, 1), "paint", s=0.016, h=0.0035 if abs(b.x) < 0.6 else 0.004, stud=0, washer=abs(b.x) > 0.6)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Mirrors: rectangular heads (the person, 2 Dec: rugged and industrial): a flat-bar frame round flat glass on
# a pressed back plate, two square-section arms and a diagonal brace, clamp blocks bolted to the A pillar's
# stubs at the old bolts.
# ---------------------------------------------------------------------------------------------------------
def build_mirror(P, s):
    X = lambda x: s * x  # noqa: E731
    xa, xb = sorted((X(1.335), X(1.505)))
    y0, y1 = 2.056, 2.483
    # Back plate, frame of flat bar, glass facing back (-z).
    P.box((xa + 0.006, y0 + 0.006, 1.335), (xb - 0.006, y1 - 0.006, 1.372), "paint_frame", 0.003)
    for (a, b, c, d) in ((xa, y0, xb, y0 + 0.012), (xa, y1 - 0.012, xb, y1), (xa, y0, xa + 0.012, y1), (xb - 0.012, y0, xb, y1)):
        P.box((a, b, 1.328), (c, d, 1.372), "paint_frame", 0.0015)
    P.box((X(1.347) if s > 0 else X(1.493), 2.068, 1.324), (X(1.493) if s > 0 else X(1.347), 2.471, 1.328), "raw_steel", 0.0005)
    # Clamp bosses on the head's back.
    for y in (2.116, 2.423):
        P.box((X(1.325) if s > 0 else X(1.355), y - 0.015, 1.335), (X(1.355) if s > 0 else X(1.325), y + 0.015, 1.365), "paint_frame", 0.002)
    # Arms: square bar from the clamps to the head, and a brace.
    for y in (2.116, 2.424):
        P.beam((X(1.10), y, 1.35), (X(1.345), y, 1.35), 0.022, 0.022, "paint_frame", up=(0, 1, 0), bevel=0.002)
    P.beam((X(1.162), 2.136, 1.35), (X(1.315), 2.423, 1.35), 0.016, 0.016, "paint_frame", up=(0, 0, 1), bevel=0.0015)
    # Clamp blocks on the cab's stubs, with their bolts.
    for (yc) in (2.116, 2.423):
        P.box((X(1.085) if s > 0 else X(1.106), yc - 0.035, 1.325), (X(1.106) if s > 0 else X(1.085), yc + 0.035, 1.375), "black_metal", 0.0015)
    for b in T.bolts(P.id):
        P.bolt((X(1.106), b.y, b.z), (s, 0, 0), "black_metal", s=0.010, h=0.004, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Bed sides: drop-sides of pressed sheet with three ribs, stakes in pockets, corner posts, the top capping,
# hinge knuckles along the bottom, the side ties, rivets everywhere they join.
# ---------------------------------------------------------------------------------------------------------
def build_bed_side(P, s):
    X = lambda x: s * x  # noqa: E731
    # Panel (outer skin 3 mm) and its pressed ribs.
    P.box((X(1.17), 1.482, -3.28), (X(1.173), 2.02, -0.34), "paint", 0.0)
    P.box((X(1.20), 1.482, -3.28), (X(1.205), 2.02, -0.34), "paint", 0.0)
    P.box((X(1.17), 1.482, -3.28), (X(1.205), 1.486, -0.34), "paint", 0.0)
    # Inner rails (the old three), top-hat section, bolted through the stakes.
    for (y0, y1) in ((1.57, 1.67), (1.70, 1.80), (1.83, 1.93)):
        P.hull([(X(1.12), y, z) for y in (y0, y1) for z in (-3.15, -0.52)] + [(X(1.095), y, z) for y in (y0 + 0.012, y1 - 0.012) for z in (-3.15, -0.52)], "paint", 0.002)
        for z in (-2.90, -1.81, -0.77):
            P.bolt((X(1.095), (y0 + y1) / 2, z), (-s, 0, 0), "paint", s=0.010, h=0.003, stud=0, washer=False)
    # Inner pressings (inside the bed) under the ribs were the old solid boxes; the top capping as a channel.
    P.box((X(1.164), 2.02, -3.28), (X(1.212), 2.024, -0.34), "paint", 0.0)
    P.box((X(1.164), 2.024, -3.28), (X(1.168), 2.04, -0.34), "paint", 0.0)
    P.box((X(1.208), 2.024, -3.28), (X(1.212), 2.04, -0.34), "paint", 0.0)
    P.box((X(1.164), 2.036, -3.28), (X(1.212), 2.04, -0.34), "paint", 0.0)
    # Inner stakes (the old three).
    for z in (-2.90, -1.81, -0.77):
        P.box((X(1.12), 1.53, z - 0.02), (X(1.17), 1.97, z + 0.02), "paint", 0.0015)
    # Corner posts: box section, with the tilt sockets (paint_frame).
    for (z0, z1, yt) in ((-3.348, -3.28, 2.06), (-0.338, -0.272, 2.40)):
        P.box((X(1.14), 1.422, z0), (X(1.22), yt, z1), "paint", 0.002)
        P.rivets((X(1.2203), 1.46, (z0 + z1) / 2), (X(1.2203), yt - 0.04, (z0 + z1) / 2), 0.08, (s, 0, 0), "paint", r=0.004)
    for z in (-3.265, -0.355):
        P.box((X(1.205), 1.90, z - 0.02), (X(1.23), 1.98, z + 0.02), "paint_frame", 0.0015)
    # Outer stakes and their pockets.
    for z in (-2.80, -1.81, -0.82):
        P.box((X(1.205), 1.482, z - 0.035), (X(1.216), 2.02, z + 0.035), "paint", 0.0012)
        P.box((X(1.216), 1.78, z - 0.03), (X(1.2495), 2.0, z + 0.03), "paint", 0.002)
        for y in (1.80, 1.98):
            P.bolt((X(1.2495), y, z), (s, 0, 0), "paint", s=0.010, h=0.0035, stud=0, washer=False)
        # Hinge knuckle (round pin) at the bottom.
        P.box((X(1.193), 1.455, z - 0.055), (X(1.227), 1.475, z + 0.055), "paint_frame", 0.0015)
        P.cyl((X(1.21), 1.48, z), (0, 0, 1), 0.0145, 0.11, "paint_frame", n=12)
        P.rivets((X(1.2163), 1.50, z), (X(1.2163), 1.76, z), 0.065, (s, 0, 0), "paint", r=0.0038)
    # Rivets along the top and bottom of the panel.
    P.rivets((X(1.2053), 1.50, -3.24), (X(1.2053), 1.50, -0.38), 0.10, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(1.2123), 2.03, -3.24), (X(1.2123), 2.03, -0.38), 0.10, (s, 0, 0), "paint", r=0.0038)


# ---------------------------------------------------------------------------------------------------------
# Tailgate: pressed panel with two ribs, a top capping, the two hinge straps with knuckles at the bottom,
# the drop chains' brackets and catches (raw steel) at each top corner.
# ---------------------------------------------------------------------------------------------------------
def build_tailgate():
    P = T.part("tailgate")
    P.box((-1.14, 1.482, -3.345), (1.14, 2.02, -3.342), "paint", 0.0)
    P.box((-1.14, 1.482, -3.313), (1.14, 2.02, -3.31), "paint", 0.0)
    for s in (1, -1):
        P.box((s * 1.137, 1.482, -3.345), (s * 1.14, 2.02, -3.31), "paint", 0.0)
    P.box((-1.14, 1.482, -3.345), (1.14, 1.486, -3.31), "paint", 0.0)
    for y in (1.62, 1.84):
        P.hull([(x, yy, -3.345) for x in (-1.06, 1.06) for yy in (y - 0.04, y + 0.04)] + [(x, yy, -3.3485) for x in (-1.04, 1.04) for yy in (y - 0.03, y + 0.03)], "paint", 0.0)
    # Top capping as a channel.
    P.box((-1.14, 2.02, -3.352), (1.14, 2.04, -3.348), "paint", 0.0)
    P.box((-1.14, 2.02, -3.308), (1.14, 2.04, -3.304), "paint", 0.0)
    P.box((-1.14, 2.036, -3.352), (1.14, 2.04, -3.304), "paint", 0.0)
    P.box((-1.14, 2.02, -3.352), (1.14, 2.024, -3.304), "paint", 0.0)
    for s in (1, -1):
        # Hinge straps (paint) with their bolts, the knuckles (paint_frame) and pins.
        x0, x1 = sorted((s * 0.565, s * 0.635))
        P.box((x0, 1.482, -3.356), (x1, 2.02, -3.345), "paint", 0.0012)
        for y in (1.55, 1.75, 1.95):
            P.bolt((s * 0.60, y, -3.356), (0, 0, -1), "paint", s=0.010, h=0.004, stud=0)
        k0, k1 = sorted((s * 0.545, s * 0.655))
        P.box((k0, 1.458, -3.37), (k1, 1.47, -3.33), "paint_frame", 0.001)
        P.cyl((s * 0.60, 1.475, -3.35), (1, 0, 0), 0.0165, 0.11, "paint_frame", n=12)
        # Over-centre catch (raw steel): the pivot boss, the lever up to the side's post, the link back.
        P.cyl((s * 1.09, 1.86, -3.32), (0, 0, 1), 0.009, 0.018, "raw_steel", n=10)
        P.beam((s * 1.09, 1.86, -3.31), (s * 1.17, 2.04, -3.31), 0.016, 0.008, "raw_steel", up=(0, 0, 1), bevel=0.001)
        P.beam((s * 1.09, 1.86, -3.305), (s * 0.95, 1.92, -3.305), 0.014, 0.008, "raw_steel", up=(0, 0, 1), bevel=0.001)
    P.rivets((-1.10, 1.50, -3.345), (1.10, 1.50, -3.345), 0.10, (0, 0, -1), "paint", r=0.0038)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Headboard: planked timber in a steel frame, two posts, the top capping, coach bolts through each plank.
# ---------------------------------------------------------------------------------------------------------
def build_headboard():
    P = T.part("headboard")
    for k in range(6):
        y0 = 1.47 + k * 0.15
        P.box((-1.14, y0 + 0.002, -0.32), (1.14, y0 + 0.148, -0.285), "wood", 0.003)
    for x in (-0.40, 0.40):
        P.box((x - 0.03, 1.47, -0.285), (x + 0.03, 2.37, -0.275), "paint", 0.0015)
        for k in range(6):
            P.bolt((x, 1.545 + k * 0.15, -0.275), (0, 0, 1), "paint", s=0.011, h=0.004, stud=0)
    P.box((-1.20, 2.37, -0.34), (1.20, 2.41, -0.27), "paint", 0.002)
    for s in (1, -1):
        for k in range(6):
            P.bolt((s * 1.10, 1.545 + k * 0.15, -0.32), (0, 0, -1), "paint", s=0.011, h=0.004, stud=0, washer=True)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Rear wings: mudguards of folded sheet (flat facets), open below, the outer valance plate, the stays.
# ---------------------------------------------------------------------------------------------------------
def build_rear_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    prof = [(-2.71, 0.90), (-2.53, 1.40), (-1.37, 1.40), (-1.19, 0.90)]
    strip_profile(P, prof, X(0.72), X(1.158), 0.003, "paint", centre=(-1.95, 0.96))
    vprof = [(-2.712, 0.915), (-2.653, 0.894), (-2.514, 1.349), (-1.386, 1.349), (-1.247, 0.894), (-1.188, 0.915), (-1.365, 1.407), (-2.535, 1.407)]
    P.prism(vprof, "x", X(1.158), X(1.192), "paint", 0.0015)
    P.rivets((X(1.1923), 1.38, -2.45), (X(1.1923), 1.38, -1.45), 0.09, (s, 0, 0), "paint", r=0.004)
    P.rivets((X(1.10), 1.4005, -2.48), (X(1.10), 1.4005, -1.42), 0.09, (0, 1, 0), "paint", r=0.0036)
    P.rivets((X(0.76), 1.4005, -2.48), (X(0.76), 1.4005, -1.42), 0.09, (0, 1, 0), "paint", r=0.0036)
    # Inner lip.
    for (z0, y0), (z1, y1) in zip(prof[:-1], prof[1:]):
        P.hull([(X(x), y, z) for x in (0.72, 0.723) for (z, y) in ((z0, y0), (z1, y1), (z0, max(0.905, y0 - 0.025)), (z1, max(0.905, y1 - 0.025)))], "paint", 0.0)


# ---------------------------------------------------------------------------------------------------------
# Seats (in `fixed`, as Dead Iron drew them): the same square tube frames, now with pleated canvas cushions
# and backs (flat pleats with chamfered welts), and ribbed rubber mats in place of the flat ones.
# ---------------------------------------------------------------------------------------------------------
def seat(P, x0, x1):
    # Cushion (y 1.52..1.645, z 0.09..0.56, chamfered top edges as Dead Iron's): base pad and four pleats.
    P.hull([(x, 1.52, z) for x in (x0, x1) for z in (0.09, 0.56)] + [(x, 1.61, z) for x in (x0, x1) for z in (0.09, 0.56)]
           + [(x, 1.628, z) for x in (x0 + 0.03, x1 - 0.03) for z in (0.09, 0.56)], "canvas", 0.006)
    w = (0.56 - 0.09 - 0.02) / 4
    for k in range(4):
        za = 0.10 + k * w
        P.hull([(x0 + 0.035, 1.627, za + 0.004), (x1 - 0.035, 1.627, za + 0.004), (x0 + 0.035, 1.627, za + w - 0.004), (x1 - 0.035, 1.627, za + w - 0.004),
                (x0 + 0.045, 1.645, za + 0.014), (x1 - 0.045, 1.645, za + 0.014), (x0 + 0.045, 1.645, za + w - 0.014), (x1 - 0.045, 1.645, za + w - 0.014)], "canvas", 0.002)
    # Welt round the cushion's top edge.
    for z in (0.092, 0.558):
        P.box((x0 + 0.01, 1.606, z - 0.006), (x1 - 0.01, 1.618, z + 0.006), "canvas", 0.002)

    # Back: reclined (Dead Iron's): its front face from (y 1.657, z 0.096) up to (y 2.213, z 0.023), 79 mm deep.
    def f(u, depth):     # point on the back's front face at height u (0..1), `depth` metres behind it
        y = 1.657 + (2.213 - 1.657) * u
        z = 0.096 + (0.023 - 0.096) * u
        return y - 0.01 * depth / 0.079, z - depth

    pts = []
    for u in (0.0, 1.0):
        for dep in (0.0, 0.079):
            y, z = f(u, dep)
            pts += [(x0, y, z), (x1, y, z)]
    P.hull(pts, "canvas", 0.006)
    nb = 5
    for k in range(nb):
        ua, ub = 0.03 + k * 0.94 / nb, 0.03 + (k + 1) * 0.94 / nb
        q = []
        for (u, dep, inset) in ((ua + 0.006, 0.019, 0.035), (ub - 0.006, 0.019, 0.035), (ua + 0.02, 0.0, 0.045), (ub - 0.02, 0.0, 0.045)):
            y, z = f(u, dep)
            q += [(x0 + inset, y, z), (x1 - inset, y, z)]
        P.hull(q, "canvas", 0.002)


def build_fixed():
    """Dead Iron's `fixed` without its flat seat pads and flat foot mats (the new ones go in)."""
    ob = T.import_old("fixed")

    def keep(tag, pts):
        if tag == "canvas":
            xs = [p.x for p in pts]
            ys = [p.y for p in pts]
            zs = [p.z for p in pts]
            if min(ys) > 1.5 and max(ys) < 2.22 and min(zs) > -0.06 and max(zs) < 0.57 and (min(xs) > 0.24 or max(xs) < -0.32):
                return False
        xs = [abs(p.x) for p in pts]
        ys = [p.y for p in pts]
        zs = [p.z for p in pts]
        if tag == "paint" and min(xs) > 1.10 and max(ys) < 0.76 and min(zs) > 0.17 and max(zs) < 1.03:
            return False     # the step treads (rebuilt with grip)
        if tag in ("lamp_red", "lamp_amber") and max(zs) < -3.3:
            return False     # the tail lamps (rebuilt in chrome housings)
        if tag == "rubber":
            zs = [p.z for p in pts]
            if min(ys) > 1.149 and max(ys) < 1.159 and min(zs) > 0.09 and max(zs) < 1.11:
                return False
        return True
    T.drop_pieces(ob, "fixed", keep)
    P = T.part("fixed")
    seat(P, 0.25, 0.75)
    seat(P, -0.83, -0.33)
    # Ribbed rubber mats (the old ones: y 1.15..1.158, z 0.1..1.1).
    for (x0, x1) in ((0.30, 0.90), (-1.02, -0.42)):
        P.box((x0, 1.15, 0.10), (x1, 1.154, 1.10), "rubber", 0.001)
        for k in range(24):
            z = 0.13 + 0.04 * k
            P.box((x0 + 0.02, 1.154, z), (x1 - 0.02, 1.158, z + 0.014), "rubber", 0.0008)
    chassis_fixings(P)
    damper_turrets(P)
    for s in (1, -1):
        step_tread(P, s, 1.11, 1.40, 0.725, 0.755, 0.18, 1.02)
        step_tread(P, s, 1.22, 1.38, 0.41, 0.43, 0.40, 0.80)
        tail_lamps(P, s)
    so = P.build()
    so.location = (0, 0, 0)
    return kv.join([ob, so])


def chassis_fixings(P):
    """Brackets for the pieces of `fixed` that hung in the air on the old Ranger: the exhaust stack's clamp and
    stay to the cab pillar, the engine mounts' brackets on the chassis rails, the air tank's hangers, the
    rear tool box's hangers, the steering column's floor plate."""
    # Exhaust: a reducer from the silencer into the stack, a clamp band round the stack, a stay to the pillar.
    P.cyl((-1.16, 2.13, 1.44), (0, 1, 0), 0.06, 0.06, "raw_steel", n=48, r2=0.044, centred=False)
    for y in (2.30, 2.62):
        P.tube((-1.16, y, 1.44), (0, 1, 0), 0.050, 0.042, 0.03, "paint_frame", n=48)
        P.box((-1.215, y - 0.015, 1.432), (-1.205, y + 0.015, 1.448), "paint_frame", 0.001)
        P.bolt((-1.215, y, 1.44), (-1, 0, 0), "paint_frame", s=0.009, h=0.004, stud=0.004, washer=False)
    P.box((-1.118, 2.285, 1.385), (-1.096, 2.315, 1.41), "paint_frame", 0.0012)
    P.beam((-1.098, 2.30, 1.37), (-1.112, 2.30, 1.43), 0.03, 0.008, "paint_frame", up=(0, 1, 0))
    P.box((-1.135, 2.60, 1.38), (-1.11, 2.64, 1.43), "paint_frame", 0.0012)     # top stay on the roof gutter
    for s in (1, -1):
        X = lambda x: s * x  # noqa: E731
        # Engine mounts: a bracket from each rubber mount out onto the rail's top flange, with a gusset.
        a0, a1 = sorted((X(0.29), X(0.455)))
        P.box((a0, 1.045, 2.46), (a1, 1.06, 2.58), "paint_frame", 0.0015)
        g0, g1 = sorted((X(0.33), X(0.345)))
        P.hull([(g0, 1.045, 2.515), (g1, 1.045, 2.515), (g0, 1.045, 2.525), (g1, 1.045, 2.525),
                (g1, 0.99, 2.515), (g1, 0.99, 2.525)], "paint_frame", 0.0)
        for z in (2.48, 2.56):
            P.bolt((X(0.40), 1.06, z), (0, 1, 0), "paint_frame", s=0.012, h=0.005, stud=0.004)
    # Air tank (left, under the bed): two hangers from its straps up to the rail's web.
    P.box((-0.80, 0.84, -1.24), (-0.455, 0.852, -1.20), "paint_frame", 0.0012)
    P.box((-0.47, 0.84, -1.24), (-0.455, 1.0, -1.20), "paint_frame", 0.0012)
    for y in (0.90, 0.97):
        P.bolt((-0.47, y, -1.22), (-1, 0, 0), "paint_frame", s=0.010, h=0.004, stud=0.004)
    # Rear tool box (right): two angle hangers from the rail's web out under the box.
    for z in (-3.15, -2.83):
        P.box((0.455, 0.95, z - 0.02), (0.47, 1.10, z + 0.02), "paint_frame", 0.0012)
        P.box((0.455, 0.95, z - 0.02), (0.60, 0.962, z + 0.02), "paint_frame", 0.0012)
        P.box((0.56, 0.74, z - 0.02), (0.572, 0.962, z + 0.02), "paint_frame", 0.0012)
        P.bolt((0.47, 1.05, z), (1, 0, 0), "paint_frame", s=0.010, h=0.004, stud=0.004)
    # Steering column: its rubber boot sits on a floor plate screwed to the toe board.
    P.box((0.45, 1.30, 1.15), (0.59, 1.322, 1.25), "rubber", 0.002)


def carry_with(pid, fn):
    """The old part's mesh as it was, with new pieces fn(P) added (a boss, a bracket) so it stops hanging in
    the air."""
    ob = T.import_old(pid)
    P = T.part(pid)
    fn(P)
    so = P.build()
    so.location = (0, 0, 0)
    return kv.join([ob, so])


def head_bosses(P):
    """Glow-plug bosses cast on the cylinder head's left side, under each of the six plugs."""
    for g in ("glow0", "glow1", "glow2", "glow3", "glow4", "glow5"):
        z = T.pivot(g)[2]
        P.hull([(x, y, z + dz) for x in (-0.168, -0.205) for y in (1.60, 1.641) for dz in (-0.017, 0.017)]
               + [(-0.168, 1.575, z + dz) for dz in (-0.012, 0.012)], "paint_engine", 0.002)
        P.cyl((-0.1966, 1.641, z), (0, 1, 0), 0.011, 0.002, "raw_steel", n=6, centred=False, bevel=0.0004)


def charging_lugs(P):
    """The dynamo's two mounting lugs out to the block, at its bolts, and the adjusting strap."""
    for b in T.bolts("charging"):
        P.box((-0.25, b.y - 0.014, b.z - 0.012), (-0.17, b.y + 0.014, b.z + 0.012), "paint_engine", 0.002)
        P.bolt((-0.25, b.y, b.z), (-1, 0, 0), "paint_frame", s=0.012, h=0.005, stud=0.006)
    P.cyl((-0.30, 1.30, 2.66), (0, 0, 1), 0.012, 0.06, "paint_frame", n=16, centred=False)   # the shaft out to its pulley
    P.cyl((-0.30, 1.30, 2.745), (0, 0, 1), 0.016, 0.008, "paint_frame", n=6, centred=False, bevel=0.001)   # pulley nut


def relief_boss(P):
    """The relief valve screws into a boss on the block's side."""
    P.cyl((-0.316, 1.1696, 1.932), (1, 0, 0), 0.016, 0.03, "raw_steel", n=6, centred=False, bevel=0.001)
    P.box((-0.29, 1.148, 1.91), (-0.178, 1.192, 1.954), "raw_steel", 0.003)     # the oil gallery's cast take-off
    for dy, dz in ((-0.014, -0.014), (0.014, 0.014)):
        P.bolt((-0.29, 1.1696 + dy, 1.932 + dz), (-1, 0, 0), "raw_steel", s=0.008, h=0.004)


def damper_turrets(P):
    """A turret on the chassis rail for each damper's top eye: two cheek plates and the pin through them."""
    for s in (1, -1):
        for z in (2.15, -1.75):
            x0, x1 = sorted((s * 0.385, s * 0.43))
            for dz in (-0.04, 0.03):
                P.box((x0, 1.055, z + dz), (x1, 1.17, z + dz + 0.01), "paint_frame", 0.0015)
            P.box((x0, 1.055, z - 0.04), (x1, 1.065, z + 0.04), "paint_frame", 0.0012)
            P.cyl((s * 0.407, 1.131, z), (0, 0, 1), 0.007, 0.1, "raw_steel", n=16)
            for dz in (-0.05, 0.05):
                P.cyl((s * 0.407, 1.131, z + dz), (0, 0, 1 if dz > 0 else -1), 0.012, 0.007, "raw_steel", n=6, bevel=0.0005)


def step_tread(P, s, xa, xb, y0, y1, z0, z1):
    """A step of chequer plate: folded edges all round, raised diamond grip on top, bolted to its brackets."""
    X = lambda x: s * x  # noqa: E731
    a, b = sorted((X(xa), X(xb)))
    t = 0.004
    P.box((a, y1 - t, z0), (b, y1, z1), "raw_steel", 0.001)
    P.box((a, y0, z0), (b, y1, z0 + t), "raw_steel", 0.0008)
    P.box((a, y0, z1 - t), (b, y1, z1), "raw_steel", 0.0008)
    P.box((a, y0, z0), (a + t, y1, z1), "raw_steel", 0.0008)
    P.box((b - t, y0, z0), (b, y1, z1), "raw_steel", 0.0008)
    pitch = 0.028
    nx, nz = int((b - a - 0.02) / pitch), int((z1 - z0 - 0.02) / pitch)
    for i in range(nx):
        for k in range(nz):
            cx = a + 0.01 + (i + 0.5) * (b - a - 0.02) / nx
            cz = z0 + 0.01 + (k + 0.5) * (z1 - z0 - 0.02) / nz
            ang = 1 if (i + k) % 2 else -1          # chequer: alternate the diamonds' lie
            L, W = 0.010, 0.0025
            pts = []
            for (u, v) in ((L, 0), (0, W), (-L, 0), (0, -W)):
                du, dv = (u + ang * v) * 0.7071, (v - ang * u) * 0.7071
                pts += [(cx + du, y1, cz + dv)]
            pts2 = [(x, y1 + 0.0018, z) for (x, _, z) in ((p[0] * 0.8 + cx * 0.2, 0, p[2] * 0.8 + cz * 0.2) for p in pts)]
            P.hull(pts + pts2, "raw_steel", 0.0)
    for z in (0.37, 0.83):          # bearers under the tread, on the hangers and brackets
        if z0 < z < z1:
            P.box((a + t, y0, z - 0.015), (b - t, y1 - t, z + 0.015), "raw_steel", 0.001)
    for z in (z0 + 0.06, z1 - 0.06):
        for x in (a + 0.04, b - 0.04):
            P.bolt((x, y1, z), (0, 1, 0), "raw_steel", s=0.010, h=0.003, stud=0, washer=False)


def tail_lamps(P, s):
    """Round tail and indicator lamps: chrome housings with rubber gaskets, fluted lenses, on the lamp plate."""
    X = lambda x: s * x  # noqa: E731
    for (x, r, tag) in ((1.0, 0.045, "lamp_red"), (0.9, 0.035, "lamp_amber")):
        c = V3(X(x), 0.95, -3.35)
        P.cyl(c, (0, 0, -1), r + 0.004, 0.004, "rubber", n=48, centred=False)
        P.cyl(c + V3(0, 0, -0.004), (0, 0, -1), r + 0.002, 0.016, "chrome", n=48, centred=False, r2=r + 0.001)
        P.cyl(c + V3(0, 0, -0.02), (0, 0, -1), r - 0.002, 0.005, tag, n=48, centred=False, r2=r - 0.006)
        for k in range(-2, 3):
            h = (r * r - (k * r / 3) ** 2) ** 0.5 * 0.85
            P.box((c.x + k * r / 3 - r / 8, c.y - h, -3.3755), (c.x + k * r / 3 + r / 8, c.y + h, -3.374), tag, 0.0)


def build_wheels():
    """The shared round wheel and tyre (kit_running), each at its old centre, radius and width, its disc sat on
    the brake drum's outer face."""
    out = []
    for i in range(4):
        pid = "wheel%d" % i
        P = T.part(pid)
        b = T.parts[pid]["bounds"]
        piv = T.pivot(pid)
        r = (b["max"][1] - b["min"][1]) / 2
        w = b["max"][0] - b["min"][0]
        sd = 1 if piv[0] > 0 else -1
        db = T.parts["drum%d" % i]["bounds"]
        face = (db["max"][0] if sd > 0 else -db["min"][0]) - 0.003 - sd * piv[0]
        kr.build_wheel(P, (piv[0], (b["max"][1] + b["min"][1]) / 2, piv[2]), sd, r, w - 0.004,
                       studs=T.bolts(pid), hub_face=face)
        out.append(P)
    return out


ROOF_TOP = 2.72          # the roof's flat top sheet
BUMPER_FACE = 3.37       # the bumper beam's front face
BUMPER_TOP = 0.965       # its tread plate


def old_box(pid):
    b = T.parts[pid]["bounds"]
    return list(b["min"]), list(b["max"])


def build_upgrades():
    """The Ranger's add-ons from the shared kit (kit_upgrades.py): the roof rack raised on clamps with tie-down
    posts, the roof lamp bar, the winches with cable wound on, the spot and flood lamps, the spare cable and
    rope as tied hanks. Each stands on what it bolts to."""
    out = []
    # Roof rack: on stanchions off the roof sheet so its frame clears the crew hatch's grab handle.
    P = T.part("upg_roofRack")
    lo, hi = old_box("upg_roofRack")
    base = ROOF_TOP + 0.045
    fx, fz = (-0.40, 0.40), (0.07, 0.985)
    for x in fx:
        for z in fz:
            P.box((x - 0.03, ROOF_TOP, z - 0.04), (x + 0.03, ROOF_TOP + 0.006, z + 0.04), "raw_steel", 0.001)
            P.box((x - 0.018, ROOF_TOP + 0.006, z - 0.022), (x + 0.018, base, z + 0.022), "black_metal", 0.002)
    ku.roof_rack(P, lo, hi, base, feet_x=fx, feet_z=fz, pad="rubber")
    out.append(P)
    P = T.part("upg_roofLampBar")
    lo, hi = old_box("upg_roofLampBar")
    ku.lamp_bar(P, lo, hi, ROOF_TOP, n_lamps=4)
    out.append(P)
    for pid in ("upg_winchElectric", "upg_winchUprated", "upg_winchHeavy"):
        P = T.part(pid)
        lo, hi = old_box(pid)
        ku.winch(P, lo, hi, BUMPER_FACE, (0.75, 0.93), direction=1)
        out.append(P)
    P = T.part("upg_rearWinch")
    lo, hi = old_box("upg_rearWinch")
    ku.winch(P, lo, hi, hi[2], (lo[1] + 0.02, hi[1] - 0.02), direction=-1)
    for sx in (1, -1):        # hangers up to the chassis' rear cross-member, bolted on its back face
        x0, x1 = sorted((sx * 0.26, sx * 0.32))
        P.box((x0, 0.56, -3.312), (x1, 0.95, -3.284), "paint_frame", 0.002)
        P.box((x0, 0.86, -3.312), (x1, 0.95, -3.30), "paint_frame", 0.002)
        for y in (0.88, 0.93):
            P.bolt((sx * 0.29, y, -3.312), (0, 0, -1), "raw_steel", s=0.014, h=0.007)
    out.append(P)
    for pid in ("upg_cableLong", "upg_ropeSynthetic"):
        # The longer cable (or the rope) as a hank coiled loosely and tied, hung on a bracket on the winch frame.
        P = T.part(pid)
        lo, hi = old_box(pid)
        yc = (lo[1] + hi[1]) / 2 + 0.006
        dd = 0.009 if pid == "upg_cableLong" else 0.012
        r = (hi[1] - lo[1]) / 2 - dd
        ku.hank(P, (0.0, yc, lo[2] + 0.004 + dd * 2.2), (0, 0, 1), r, dd, loops=5,
                tag="raw_steel", tie=ku.pick(P, "black_metal", "rubber", "paint_frame"))
        P.box((-0.025, lo[1] + 0.002, lo[2]), (0.025, lo[1] + 0.014, hi[2] - 0.002), "paint_frame", 0.002)
        out.append(P)
    for pid in ("upg_spotLamps", "upg_floodLamps"):
        P = T.part(pid)
        lo, hi = old_box(pid)
        ku.front_lamps(P, lo, hi, BUMPER_TOP, 3.305, n=2)
        out.append(P)
    # Bull bar: round tube on two plates bolted to the bumper beam's face.
    P = T.part("upg_bullbar")
    lo, hi = old_box("upg_bullbar")
    ku.bullbar(P, lo, hi, BUMPER_FACE, [tuple(b) for b in T.bolts("upg_bullbar")])
    out.append(P)
    return out


def refined_with(pid, fn):
    """The old add-on, refined (kit_refine: round pieces round, plates chamfered, nothing moved), with the
    bracket fn(P) that bolts it to the truck, so it no longer hangs in the air."""
    P = T.part(pid)
    kf.refine(P, os.path.join(T.old_dir, T.parts[pid]["file"]))
    fn(P)
    return P


def both(P, lo, hi, tag, bevel=0.0015):
    """A box and its mirror across the truck."""
    P.box(lo, hi, tag, bevel)
    P.box((-hi[0], lo[1], lo[2]), (-lo[0], hi[1], hi[2]), tag, bevel)


# The chassis: rails x 0.415..0.455, y 0.842..1.058, their bottom flange in to x 0.345; they end at z -3.298.
# The rear cross-member's back face is z -3.30 (x to 0.42, y 0.844..1.056).
def br_crawler(P):
    for z in (0.30, 0.55):
        P.box((-0.396, 0.45, z), (-0.35, 0.845, z + 0.01), "black_metal", 0.0015)
        P.bolt((-0.373, 0.80, z + (0.01 if z > 0.4 else 0)), (0, 0, 1 if z > 0.4 else -1), "raw_steel", s=0.012, h=0.006)


def br_overdrive(P):
    P.box((-0.42, 0.80, 0.40), (0.42, 0.845, 0.45), "black_metal", 0.002)        # a bearer between the rails
    for x in (-0.16, 0.03):
        P.box((x, 0.45, 0.40), (x + 0.01, 0.80, 0.45), "black_metal", 0.0015)
    for x in (-0.38, 0.38):
        P.bolt((x, 0.80, 0.425), (0, -1, 0), "raw_steel", s=0.012, h=0.006)


def br_battery(P):
    for z in (0.32, 0.55):
        P.box((0.35, 0.45, z), (0.385, 0.845, z + 0.01), "paint_frame", 0.0015)
        P.bolt((0.368, 0.80, z + (0.01 if z > 0.4 else 0)), (0, 0, 1 if z > 0.4 else -1), "raw_steel", s=0.012, h=0.006)


def br_tank(P):
    for z in (-0.50, 0.15):
        both(P, (0.35, 0.45, z), (0.396, 0.845, z + 0.012), "paint_frame")
        for sx in (1, -1):
            P.bolt((sx * 0.373, 0.80, z + 0.012), (0, 0, 1), "raw_steel", s=0.012, h=0.006)


def br_exhaust_brake(P):
    P.box((0.44, 0.55, -3.33), (0.60, 0.86, -3.292), "black_metal", 0.002)
    for y in (0.60, 0.80):
        P.bolt((0.48, y, -3.33), (0, 0, -1), "raw_steel", s=0.012, h=0.006)


def br_jerry(P):
    both(P, (0.345, 0.87, -3.56), (0.37, 0.90, -3.295), "paint_frame")
    for sx in (1, -1):
        P.bolt((sx * 0.37, 0.885, -3.33), (sx, 0, 0), "raw_steel", s=0.012, h=0.006)
    P.box((-0.02, 0.515, -3.686), (0.02, 0.61, -3.646), "paint_frame", 0.0015)      # the strap post's foot on the tray


def br_planks(P):
    both(P, (0.425, 0.88, -3.535), (0.60, 0.92, -3.515), "paint_frame")
    both(P, (0.425, 0.88, -3.535), (0.45, 0.92, -3.292), "paint_frame")
    for sx in (1, -1):
        P.bolt((sx * 0.45, 0.90, -3.33), (sx, 0, 0), "raw_steel", s=0.012, h=0.006)


def br_work_lamps(P):
    both(P, (0.425, 0.96, -3.70), (0.45, 0.99, -3.292), "paint_frame")
    both(P, (0.535, 0.99, -3.725), (0.565, 1.09, -3.69), "paint_frame")           # each lamp's stem on the bar
    for sx in (1, -1):
        P.bolt((sx * 0.45, 0.975, -3.33), (sx, 0, 0), "raw_steel", s=0.012, h=0.006)


def br_davit(P):
    P.box((0.425, 0.80, -3.90), (0.455, 0.86, -3.292), "paint_frame", 0.002)      # an outrigger off the rail's end
    P.box((0.425, 0.68, -3.90), (0.60, 0.86, -3.87), "paint_frame", 0.002)
    for z in (-3.33, -3.40):
        P.bolt((0.455, 0.83, z), (1, 0, 0), "raw_steel", s=0.012, h=0.006)


def br_legs(P):
    both(P, (0.44, 0.78, -0.22), (0.50, 0.845, 0.02), "paint_frame", 0.002)


def br_stack(P):
    P.box((-0.75, ROOF_TOP, 0.01), (-0.65, 2.812, 0.11), "paint_frame", 0.002)
    P.box((-0.765, ROOF_TOP, -0.005), (-0.635, ROOF_TOP + 0.006, 0.125), "paint_frame", 0.001)


def br_wireless(P):
    P.box((0.47, ROOF_TOP, 0.34), (0.63, 2.806, 0.66), "paint_frame", 0.003)
    for x in (0.49, 0.61):
        for z in (0.36, 0.64):
            P.bolt((x, ROOF_TOP + 0.02, z), (0, 0, 1 if z > 0.5 else -1), "raw_steel", s=0.010, h=0.004)


def br_ring(P):
    for z in (-0.14, 1.31):
        both(P, (1.03, 2.68, z), (1.08, 2.80, z + 0.05), "black_metal", 0.002)


def br_cooler(P):
    both(P, (0.17, 0.925, 3.37), (0.20, 0.945, 3.48), "paint_frame", 0.002)
    both(P, (0.17, 0.94, 3.45), (0.20, 1.05, 3.476), "paint_frame", 0.0015)


def br_chains(P):
    """Hooks from each side chain over the tyre's shoulder to the cross chains (the round tyre's walls curve in
    from where the old faceted one's were)."""
    c = Vector(T.pivot("wheel0"))
    for k in range(12):
        a = 2 * math.pi * (k + 0.5) / 12
        d = Vector((0, math.sin(a), math.cos(a)))
        for x0, x1 in ((0.758, 0.80), (1.142, 1.10)):
            P.beam((x0, c.y + d.y * 0.555, c.z + d.z * 0.555), (x1, c.y + d.y * 0.60, c.z + d.z * 0.60), 0.014, 0.008, "raw_steel")


BRACKETS = (("upg_tyreChains", br_chains), ("upg_crawlerBox", br_crawler), ("upg_overdrive", br_overdrive), ("upg_secondBattery", br_battery),
            ("upg_longRangeTank", br_tank), ("upg_exhaustBrake", br_exhaust_brake), ("upg_jerryRack", br_jerry),
            ("upg_plankMounts", br_planks), ("upg_workLamps", br_work_lamps), ("upg_partsDavit", br_davit),
            ("upg_stabiliserLegs", br_legs), ("upg_stackExhaust", br_stack), ("upg_wirelessSet", br_wireless),
            ("upg_spotlightRing", br_ring), ("upg_oilCooler", br_cooler))


def build_twin(P, s):
    """The outboard twin rear wheel: the shared round wheel on a spacer drum from the inner wheel's hub."""
    piv = Vector(T.pivot("wheel2"))
    piv.x *= s
    b = T.parts["wheel2"]["bounds"]
    r = (b["max"][1] - b["min"][1]) / 2
    kr.build_wheel(P, tuple(piv + Vector((s * 0.386, 0, 0))), s, r, 0.376, hub_face=-0.06, valve_tag="raw_steel")
    P.cyl(piv + Vector((s * 0.08, 0, 0)), (s, 0, 0), 0.11, 0.26, "black_metal", n=48, centred=False, bevel=0.003)


def build_brackets(only):
    out = [refined_with(pid, fn) for pid, fn in BRACKETS if not only or pid in only]
    if not only or "upg_airHorns" in only:
        P = T.part("upg_airHorns")
        lo, hi = old_box("upg_airHorns")
        ku.air_horns(P, lo, hi, ROOF_TOP)
        P.box((lo[0], ROOF_TOP, 0.78), (hi[0], ROOF_TOP + 0.002, 1.09), "paint_frame", 0.0005)     # a painted pad under the foot
        out.append(P)
    if not only or "upg_twinRears" in only:
        P = T.part("upg_twinRears")
        build_twin(P, 1.0)
        out.append(P)
        # The right-hand twin's mesh (vehicle.json onWheels: upg_twinRears_w3), its frame at wheel3's hub.
        W3 = kv.Part("upg_twinRears", T.pivot("wheel3"), T.tags("upg_twinRears"))
        build_twin(W3, -1.0)
        w3 = W3.build()
        w3.location = (0, 0, 0)
        kv.finish_mesh(w3, T.colours("upg_twinRears"))
        kv.export(w3, "upg_twinRears_w3", os.path.join(T.out, "parts"))
    return out


# Where `fixtures`' small pieces (dash switches, bed clips, a lamp base) stood a few millimetres off the
# surface behind them (Tools/vehicles/rebuild/find_brackets.py gunner fixtures): (on the piece, on the truck).
FIXTURE_SEATS = (
    ((-1.16, 3.016, 1.4033), (-1.16, 3.01, 1.4018)),
    ((-1.213, 1.769, -1.67), (-1.205, 1.7689, -1.6728)),
    ((-1.213, 1.769, -1.1433), (-1.205, 1.7689, -1.1436)),
    ((-1.213, 1.831, -1.67), (-1.205, 1.8299, -1.6728)),
    ((-1.213, 1.831, -1.1433), (-1.205, 1.8299, -1.1436)),
    ((-1.172, 1.085, -0.57), (-1.17, 1.1, -0.5718)),
    ((-1.033, 1.88, -0.6), (-1.025, 1.8805, -0.5968)),
    ((-0.3176, 1.8884, 1.2002), (-0.3191, 1.8848, 1.2069)),
    ((-0.2252, 1.9045, 1.2061), (-0.2249, 1.9009, 1.2128)),
    ((-0.092, 1.8885, 1.2003), (-0.0929, 1.8848, 1.2069)),
    ((0.0203, 1.8921, 1.2016), (0.0203, 1.8902, 1.2089)),
    ((0.1164, 1.8965, 1.2032), (0.1146, 1.8956, 1.2109)),
    ((1.033, 1.88, -0.76), (1.025, 1.8805, -0.7632)),
)


def fixture_seats(P):
    """A small round spacer seats each loose piece on the surface behind it."""
    for a, b in FIXTURE_SEATS:
        a, b = Vector(a), Vector(b)
        L = (b - a).length
        P.cyl((a + b) / 2, (b - a) / L, 0.008, L + 0.008, "black_metal", n=12, bevel=0.0008)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    render = argv[argv.index("--render") + 1] if "--render" in argv else None
    only = kv.only_arg()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []
    parts += build_roof()
    parts += T.pair("cabSideL", "cabSideR", build_cab_side)
    parts += build_cab_back()
    parts += T.pair("doorL", "doorR", build_door)
    parts += build_screen_frame()
    parts += build_screens()
    parts += build_scuttle()
    parts += build_bonnet_top()
    parts += T.pair("bonnetL", "bonnetR", build_bonnet_side)
    parts += build_grille()
    parts += T.pair("lampL", "lampR", build_lamp)
    parts += T.pair("wingL", "wingR", build_wing)
    parts += T.pair("innerWingL", "innerWingR", build_inner_wing)
    parts += build_bumper()
    parts += T.pair("mirrorL", "mirrorR", build_mirror)
    parts += T.pair("bedSideL", "bedSideR", build_bed_side)
    parts += build_tailgate()
    parts += build_headboard()
    parts += T.pair("rearWingL", "rearWingR", build_rear_wing)
    if not only or any(p.startswith("wheel") for p in only):
        parts += build_wheels()
    if not only or any(p.startswith("upg_") for p in only):
        parts += build_upgrades()
        parts += build_brackets(only)
    objs = {P.id: P.build() for P in parts if not only or P.id in only}
    if not only or "fixed" in only:
        objs["fixed"] = build_fixed()
    for pid, fn in (("cylinderHead", head_bosses), ("charging", charging_lugs), ("reliefValve", relief_boss),
                    ("fixtures", fixture_seats)):
        if not only or pid in only:
            objs[pid] = carry_with(pid, fn)
    T.write(objs, only)
    if render:
        T.save_blend(objs, os.path.join(render, "gunner_rebuild.blend"))


if __name__ == "__main__":
    main()

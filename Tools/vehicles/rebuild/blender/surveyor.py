"""The Carrick Surveyor rebuilt in Blender (vehicle rebuild stage B3; Docs/VehicleRebuild.md).

Its cab, front end, wheel guards and locker body are made here from script, part by part, each to the place,
pivot and outline of the part it replaces (Data/Vehicles/surveyor/vehicle.json), in the raw industrial style
the person passed on the Scout pilot ("more detailed, but not much different"): flat plate, folded sheet, box
and channel section, hard chamfered edges, rivets, bolts and weld seams; round only where the real thing is
round (lamps, the roof hatch, the snorkel's tube, hinge pins). Mirrors are rectangular. The cab is built
inside to the outside's standard: bulkhead, dash, tunnels, floor and seats.

    python3 Tools/vehicles/rebuild/blender/surveyor.py [--render DIR]     (the `bpy` module from pip)
    python3 Tools/vehicles/rebuild/surveyor_finish.py    (then: roof kit settled, changes, vehicle.json)

Writes Data/Vehicles/surveyor/parts/<partId>.glb (origin at the part's pivot, glTF frame: x its left,
y up, z forward, one material per surface tag named as the tag). The chassis, running gear, engine bay, crane
and upgrades are still the old meshes (round 2, as on the Scout).
"""
import json
import math
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
from mathutils import Vector  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_vehicle as kv  # noqa: E402
import kit_refine as kf  # noqa: E402
import kit_upgrades as ku  # noqa: E402
from kit_vehicle import slab  # noqa: E402

T = kv.Truck("surveyor")


def frame_box(P, x0, x1, y0, y1, z0, z1, w, tag, bevel=0.0015):
    """A rectangular frame (four bars of width w) in the plane x0..x1 (thin), round the opening y0..y1, z0..z1."""
    P.box((x0, y0, z0), (x1, y0 + w, z1), tag, bevel)
    P.box((x0, y1 - w, z0), (x1, y1, z1), tag, bevel)
    P.box((x0, y0 + w, z0), (x1, y1 - w, z0 + w), tag, bevel)
    P.box((x0, y0 + w, z1 - w), (x1, y1 - w, z1), tag, bevel)


def hinge_y(P, x, y0, y1, z, r, tag, n=3):
    """A hinge pin along y with n knuckles (real round)."""
    L = (y1 - y0) / (2 * n - 1)
    for k in range(n):
        a = y0 + 2 * k * L
        P.cyl((x, a + L / 2, z), (0, 1, 0), r, L * 0.96, tag, n=10)
    P.cyl((x, (y0 + y1) / 2, z), (0, 1, 0), r * 0.45, (y1 - y0) + 0.01, tag, n=8)


# ---------------------------------------------------------------------------------------------------------
# Roof: Dead Iron's outline (flat top, its front and back edges chamfered at 45 degrees), now a pressed steel
# panel: three raised ribs along it, a drip rail down each side, riveted seams at the front and back facets,
# the round crew hatch (a real round hatch: ring, lid, hinge, handle, its bolts), and inside the cab the
# headlining bows, the dome lamp in a square steel bezel and the driver's sun visor on its hinge.
# ---------------------------------------------------------------------------------------------------------
def build_roof():
    P = part("roof", "lamp_amber", "raw_steel")
    xs = 1.10
    prof = [(-0.18, 2.62), (1.40, 2.62), (1.40, 2.685), (1.23, 2.72), (-0.06, 2.72), (-0.17, 2.685)]
    slab(P, [(-xs, 2.72, -0.06), (xs, 2.72, -0.06), (xs, 2.72, 1.23), (-xs, 2.72, 1.23)], (0, 1, 0), 0.003, "paint")
    slab(P, [(-xs, 2.72, 1.23), (xs, 2.72, 1.23), (xs, 2.685, 1.36), (-xs, 2.685, 1.36)], (0, 0.13, 0.035), 0.003, "paint")
    slab(P, [(-xs, 2.685, -0.17), (xs, 2.685, -0.17), (xs, 2.72, -0.06), (-xs, 2.72, -0.06)], (0, 0.11, -0.035), 0.003, "paint")
    P.box((-xs, 2.62, 1.36), (xs, 2.685, 1.40), "paint", 0.002)
    P.box((-xs, 2.62, -0.18), (xs, 2.685, -0.17), "paint", 0.0015)
    P.prism(prof, "x", -xs, -xs + 0.004, "paint", 0.0015)
    P.prism(prof, "x", xs - 0.004, xs, "paint", 0.0015)
    P.box((-xs + 0.004, 2.62, -0.17), (xs - 0.004, 2.626, 1.36), "paint", 0.0)
    for x in (0.72, 0.24, -0.90):
        P.hull([(x + sx, 2.7195, z) for sx in (-0.032, 0.032) for z in (-0.02, 1.17)]
               + [(x + sx, 2.731, z) for sx in (-0.02, 0.02) for z in (0.0, 1.15)], "paint", 0.001)
    for s in (1, -1):
        P.box((s * xs, 2.60, -0.17), (s * (xs + 0.03), 2.606, 1.39), "paint", 0.0008)
        P.box((s * (xs + 0.024), 2.606, -0.17), (s * (xs + 0.03), 2.64, 1.39), "paint", 0.0008)
        P.rivets((s * (xs + 0.0005), 2.65, -0.12), (s * (xs + 0.0005), 2.65, 1.34), 0.08, (s, 0, 0), "paint", r=0.004)
    P.rivets((-1.04, 2.7215, 1.225), (1.04, 2.7215, 1.225), 0.09, (0, 1, 0), "paint", r=0.004)
    P.rivets((-1.04, 2.7215, -0.055), (1.04, 2.7215, -0.055), 0.09, (0, 1, 0), "paint", r=0.004)
    # Crew hatch (round): ring bolted down, the lid with a pressed cross, hinge, handle.
    hx, hz = -0.40, 0.62
    P.tube((hx, 2.735, hz), (0, 1, 0), 0.33, 0.29, 0.03, "paint", n=32)
    P.cyl((hx, 2.755, hz), (0, 1, 0), 0.30, 0.012, "paint", n=32, bevel=0.002)
    P.box((hx - 0.20, 2.761, hz - 0.018), (hx + 0.20, 2.768, hz + 0.018), "paint", 0.0015)
    P.box((hx - 0.018, 2.761, hz - 0.20), (hx + 0.018, 2.768, hz + 0.20), "paint", 0.0015)
    for k in range(12):
        t = 2 * math.pi * (k + 0.5) / 12
        P.bolt((hx + math.cos(t) * 0.31, 2.75, hz + math.sin(t) * 0.31), (0, 1, 0), "paint", s=0.011, h=0.004, stud=0, washer=False)
    P.box((hx + 0.29, 2.745, hz - 0.07), (hx + 0.36, 2.762, hz + 0.07), "paint_frame", 0.0015)
    P.cyl((hx + 0.335, 2.768, hz), (0, 0, 1), 0.009, 0.15, "paint_frame", n=10)
    for dz in (-0.08, 0.08):
        P.box((hx - 0.115, 2.761, hz + dz - 0.012), (hx - 0.085, 2.766, hz + dz + 0.012), "paint_frame", 0.0008)
        P.beam((hx - 0.10, 2.764, hz + dz), (hx - 0.10, 2.792, hz + dz), 0.014, 0.014, "paint_frame", up=(0, 0, 1))
    P.beam((hx - 0.10, 2.795, hz - 0.087), (hx - 0.10, 2.795, hz + 0.087), 0.014, 0.014, "paint_frame", up=(0, 1, 0))
    # Clearance lamps: three amber lamps across the front skirt in steel hoods.
    for x in (-0.25, 0.0, 0.25):
        P.box((x - 0.045, 2.632, 1.40), (x + 0.045, 2.676, 1.425), "paint", 0.002)
        P.box((x - 0.035, 2.638, 1.425), (x + 0.035, 2.668, 1.433), "lamp_amber", 0.003)
        P.box((x - 0.042, 2.67, 1.425), (x + 0.042, 2.676, 1.44), "paint", 0.001)
        for dx in (-0.038, 0.038):
            P.bolt((x + dx, 2.654, 1.425), (0, 0, 1), "raw_steel", s=0.006, h=0.002, stud=0, washer=False)
    # Mounting bosses for the roof kit (welded square blocks on a riveted doubler), one under each bolt.
    for (_, b, top) in roof_mounts():
        y0 = roof_y(b.z) - 0.002
        P.box((b.x - 0.045, y0, b.z - 0.045), (b.x + 0.045, y0 + 0.006, b.z + 0.045), "paint", 0.001)
        for dx in (-0.035, 0.035):
            for dz in (-0.035, 0.035):
                P.rivet((b.x + dx, y0 + 0.006, b.z + dz), (0, 1, 0), "paint", r=0.0035)
        P.box((b.x - 0.022, y0 + 0.006, b.z - 0.022), (b.x + 0.022, top, b.z + 0.022), "paint", 0.002)
        P.weld((b.x - 0.022, y0 + 0.0065, b.z - 0.023), (b.x + 0.022, y0 + 0.0065, b.z - 0.023), "paint", w=0.005, h=0.002, n=(0, 1, -1))
        P.weld((b.x - 0.022, y0 + 0.0065, b.z + 0.023), (b.x + 0.022, y0 + 0.0065, b.z + 0.023), "paint", w=0.005, h=0.002, n=(0, 1, 1))
    # Inside: bows, the dome lamp in a square bezel, the sun visor on its hinge.
    for z in (0.10, 0.62 - 0.40, 1.05):
        P.box((-1.06, 2.60, z - 0.02), (1.06, 2.62, z + 0.02), "paint", 0.001)
    P.box((-0.07, 2.606, 0.53), (0.07, 2.62, 0.67), "paint_frame", 0.0015)
    P.cyl((0, 2.602, 0.60), (0, 1, 0), 0.04, 0.008, "lamp_lens", n=24)
    P.box((0.25, 2.586, 1.10), (0.75, 2.594, 1.22), "black_metal", 0.002)
    for x in (0.30, 0.70):
        P.box((x - 0.012, 2.594, 1.205), (x + 0.012, 2.62, 1.225), "black_metal", 0.001)
    P.cyl((0.50, 2.594, 1.214), (1, 0, 0), 0.006, 0.46, "black_metal", n=8)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Cab sides: the A pillar (raked to the screen) and the B pillar with its top rail round the door opening, as
# folded box section (outer skin, returns into the opening, inner closing plate), the sill as a ribbed step,
# rivets down every seam, the body halves of the door hinges, and the two brackets the mirror bolts to.
# ---------------------------------------------------------------------------------------------------------
def build_cab_side(P, s):
    X = lambda x: s * x  # noqa: E731
    xo, xi = 1.10, 1.065
    a_prof = [(1.202, 1.122), (1.388, 1.122), (1.388, 2.07), (1.30, 2.62), (1.202, 2.62)]
    b_prof = [(-0.138, 1.122), (0.0, 1.122), (0.0, 2.56), (-0.138, 2.56)]
    rail = [(-0.138, 2.56), (1.202, 2.56), (1.202, 2.62), (-0.138, 2.62)]
    for prof in (a_prof, b_prof, rail):
        P.prism(prof, "x", min(X(xo), X(xo - 0.003)), max(X(xo), X(xo - 0.003)), "paint", 0.0015, convex=True)
        P.prism(prof, "x", min(X(xi), X(xi + 0.004)), max(X(xi), X(xi + 0.004)), "paint", 0.0012, convex=True)
    # Returns into the door opening (the pillars' faces), and the top rail's underside.
    P.box((X(xi), 1.122, 1.202), (X(xo), 2.56, 1.206), "paint", 0.001)
    P.box((X(xi), 1.122, -0.004), (X(xo), 2.56, 0.0), "paint", 0.001)
    P.box((X(xi), 2.56, -0.004), (X(xo), 2.564, 1.206), "paint", 0.001)
    # Rivets down the pillars' outer faces and along the rail.
    for z in (-0.11, -0.028):
        P.rivets((X(xo + 0.0005), 1.18, z), (X(xo + 0.0005), 2.58, z), 0.085, (s, 0, 0), "paint", r=0.0042)
    for z in (1.228, 1.362):
        P.rivets((X(xo + 0.0005), 1.18, z), (X(xo + 0.0005), 1.98 if z > 1.3 else 2.52, z), 0.085, (s, 0, 0), "paint", r=0.0042)
    P.rivets((X(xo + 0.0005), 2.59, 0.04), (X(xo + 0.0005), 2.59, 1.16), 0.085, (s, 0, 0), "paint", r=0.0042)
    # Sill: a pressed step (top plate with raised ribs), its front lip, bolted.
    P.box((X(1.07), 1.09, 0.0), (X(1.105), 1.122, 1.2), "paint", 0.002)
    for k in range(6):
        z = 0.08 + 0.2 * k
        P.box((X(1.075), 1.122, z), (X(1.10), 1.126, z + 0.07), "paint", 0.0008)
    for z in (0.05, 0.6, 1.15):
        P.bolt((X(1.105), 1.106, z), (s, 0, 0), "paint", s=0.011, h=0.004, stud=0, washer=False)
    # Body leaves of the door hinges on the A pillar (the door's own leaves and pins are the door's).
    for (y0, y1) in ((1.315, 1.405), (1.795, 1.885)):
        P.box((X(1.10), y0, 1.208), (X(1.106), y1, 1.25), "paint", 0.001)
        for y in (y0 + 0.022, y1 - 0.022):
            P.bolt((X(1.106), y, 1.232), (s, 0, 0), "paint", s=0.010, h=0.004, stud=0, washer=False)
    # Mirror brackets on the A pillar: foot plate bolted on, a box-section arm out to the mirror's arm.
    for (y, z) in ((2.18, 1.32), (2.48, 1.27)):
        P.box((X(1.10), y - 0.03, z - 0.03), (X(1.108), y + 0.03, z + 0.03), "paint_frame", 0.0012)
        P.box((X(1.108), y - 0.011, z - 0.011), (X(1.161), y + 0.011, z + 0.011), "paint_frame", 0.0012)
        for dy in (-0.019, 0.019):
            P.bolt((X(1.108), y + dy, z - 0.019), (s, 0, 0), "paint_frame", s=0.008, h=0.003, stud=0, washer=False)
            P.bolt((X(1.108), y + dy, z + 0.019), (s, 0, 0), "paint_frame", s=0.008, h=0.003, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Cab back: a riveted panel with three pressed vertical ribs, folded corner returns, the rear window in a
# black rubber-and-steel frame, and a grab handle either side.
# ---------------------------------------------------------------------------------------------------------
def build_cab_back():
    P = part("cabBack", "rubber", "lamp_red")
    z1 = -0.105
    xw, y0, y1 = 0.50, 2.03, 2.47
    zf = -0.137
    P.box((-1.098, 1.12, zf), (1.098, y0, zf + 0.003), "paint", 0.0015)
    P.box((-1.098, y1, zf), (1.098, 2.63, zf + 0.003), "paint", 0.0015)
    P.box((-1.098, y0, zf), (-xw, y1, zf + 0.003), "paint", 0.0015)
    P.box((xw, y0, zf), (1.098, y1, zf + 0.003), "paint", 0.0015)
    P.box((-1.098, 1.12, z1 - 0.003), (1.098, 2.63, z1), "paint", 0.0)
    for s in (1, -1):
        P.box((min(s * 1.094, s * 1.098), 1.12, zf), (max(s * 1.094, s * 1.098), 2.63, z1), "paint", 0.001)
    P.box((-1.098, 2.626, zf), (1.098, 2.63, z1), "paint", 0.001)
    P.box((-1.098, 1.12, zf), (1.098, 1.124, z1), "paint", 0.001)
    for x in (-0.80, 0.80):
        P.hull([(x + sx, y, zf) for sx in (-0.03, 0.03) for y in (1.20, 2.50)]
               + [(x + sx, y, zf - 0.008) for sx in (-0.018, 0.018) for y in (1.215, 2.485)], "paint", 0.001)
    P.hull([(sx, y, zf) for sx in (-0.30, 0.30) for y in (1.40, 1.46)]
           + [(sx, y, zf - 0.008) for sx in (-0.285, 0.285) for y in (1.412, 1.448)], "paint", 0.001)
    # Window: a steel retaining frame (black, screwed), the rubber seal with its lip, the glass.
    frame_box(P, -xw, xw, y0, y1, zf - 0.006, zf + 0.003, 0.018, "black_metal")
    for (x, y) in [(-xw + 0.009, yy) for yy in (y0 + 0.06, (y0 + y1) / 2, y1 - 0.06)] + [(xw - 0.009, yy) for yy in (y0 + 0.06, (y0 + y1) / 2, y1 - 0.06)] + [(xx, y0 + 0.009) for xx in (-0.3, 0.0, 0.3)] + [(xx, y1 - 0.009) for xx in (-0.3, 0.0, 0.3)]:
        P.bolt((x, y, zf - 0.006), (0, 0, -1), "black_metal", s=0.007, h=0.002, stud=0, washer=False)
    frame_box(P, -xw + 0.018, xw - 0.018, y0 + 0.018, y1 - 0.018, zf - 0.010, -0.110, 0.014, "rubber", 0.003)
    P.box((-xw + 0.03, y0 + 0.03, -0.122), (xw - 0.03, y1 - 0.03, -0.118), "glass", 0.0005)
    for x in (-1.075, 1.075):
        P.rivets((x, 1.15, zf - 0.0005), (x, 2.60, zf - 0.0005), 0.09, (0, 0, -1), "paint", r=0.0042)
    P.rivets((-1.05, 2.605, zf - 0.0005), (1.05, 2.605, zf - 0.0005), 0.09, (0, 0, -1), "paint", r=0.0042)
    P.rivets((-1.05, 1.145, zf - 0.0005), (1.05, 1.145, zf - 0.0005), 0.09, (0, 0, -1), "paint", r=0.0042)
    for x in (-0.62, 0.62):
        for y in (2.06, 2.36):
            P.box((x - 0.015, y - 0.015, zf - 0.006), (x + 0.015, y + 0.015, zf), "paint", 0.001)
            P.cyl((x, y, zf - 0.025), (0, 0, 1), 0.008, 0.04, "paint", n=8)
        P.cyl((x, 2.21, zf - 0.045), (0, 1, 0), 0.011, 0.33, "paint", n=12)
    # Rear clearance lamps high on the corners: red lenses in steel hoods.
    for x in (-0.98, 0.98):
        P.box((x - 0.04, 2.53, zf - 0.025), (x + 0.04, 2.59, zf), "paint", 0.002)
        P.box((x - 0.03, 2.538, zf - 0.031), (x + 0.03, 2.578, zf - 0.025), "lamp_red", 0.003)
        P.box((x - 0.04, 2.584, zf - 0.04), (x + 0.04, 2.59, zf - 0.025), "paint", 0.001)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Doors: a box door (outer skin, folded edges, inner panel with a canvas trim card), a pressed swage rib, the
# window frame in folded section with its glass wound up, two strap hinges with knuckles on the pin line
# (the pivot), the outside pull handle with its lock and escutcheon, the inside lever, armrest and winder.
# ---------------------------------------------------------------------------------------------------------
def build_door(P, s):
    X = lambda x: s * x  # noqa: E731
    xo, xi = 1.112, 1.07
    za, zb = 0.008, 1.192
    yb, yw, yt = 1.13, 1.95, 2.56

    def xs(a, b):
        return min(X(a), X(b)), max(X(a), X(b))
    lo, hi = xs(xo - 0.003, xo)
    P.box((lo, yb, za), (hi, yw, zb), "paint", 0.0015)
    a, b = xs(xi, xi + 0.003)
    P.box((a, yb, za), (b, yw, zb), "paint", 0.0012)
    a, b = xs(xi, xo)
    for (y0, y1) in ((yb, yb + 0.004), (yw - 0.004, yw)):
        P.box((a, y0, za), (b, y1, zb), "paint", 0.001)
    for z in (za, zb - 0.004):
        P.box((a, yb, z), (b, yw, z + 0.004), "paint", 0.001)
    # Pressed swage rib along the door, and a drain slot row along the bottom.
    P.hull([(X(xo), y, z) for y in (1.556, 1.614) for z in (0.05, 1.15)]
           + [(X(xo + 0.007), y, z) for y in (1.568, 1.602) for z in (0.06, 1.14)], "paint", 0.001)
    for k in range(5):
        z = 0.20 + k * 0.2
        a, b = xs(xo - 0.002, xo + 0.0005)
        P.box((a, yb + 0.014, z - 0.02), (b, yb + 0.02, z + 0.02), "black_metal", 0.0)
    # Window frame: folded channel posts and top rail, the waist capping in bright steel.
    a, b = xs(1.072, 1.11)
    for (z0, z1) in ((za, za + 0.037), (zb - 0.037, zb)):
        P.box((a, yw, z0), (b, 2.558, z1), "paint", 0.0015)
    a, b = xs(1.07, 1.112)
    P.box((a, 2.52, za), (b, yt, zb), "paint", 0.0015)
    a, b = xs(1.068, 1.116)
    P.box((a, 1.93, za + 0.002), (b, 1.962, zb - 0.002), "paint", 0.0015)
    a, b = xs(1.112, 1.118)
    P.box((a, 1.955, za + 0.004), (b, 1.962, zb - 0.004), "chrome", 0.001)
    # Rubber glazing channel round the window opening, and the felt at the waist.
    a, b = xs(1.080, 1.096)
    seal(P, a, b, 1.962, 2.52, za + 0.037, zb - 0.037, 0.010)
    # Glass: both wound up into the top channel (the person, 16 Dec 2026: the driver's wound down, as in Dead
    # Iron, read as a gap between the door and the windscreen pillar), a steel strip on its edge.
    gt = 2.513
    a, b = xs(1.086, 1.090)
    P.box((a, 1.962, 0.045), (b, gt, 1.155), "glass", 0.0005)
    a, b = xs(1.0855, 1.0905)
    P.box((a, gt - 0.002, 0.05), (b, gt + 0.003, 1.15), "raw_steel", 0.0005)
    # Rubber seal round the door's inner edge (meets the cab's aperture).
    a, b = xs(1.064, 1.070)
    seal(P, a, b, yb + 0.006, yt - 0.006, za + 0.006, zb - 0.006, 0.012)
    # Rivets round the frame and the panel.
    P.rivets((X(xo + 0.0005), 2.54, 0.06), (X(xo + 0.0005), 2.54, 1.14), 0.09, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(xo + 0.0005), 1.15, 0.03), (X(xo + 0.0005), 1.15, 1.17), 0.09, (s, 0, 0), "paint", r=0.0038)
    for z in (0.026, 1.174):
        P.rivets((X(xo + 0.0005), 1.20, z), (X(xo + 0.0005), 1.90, z), 0.09, (s, 0, 0), "paint", r=0.0038)
    # Strap hinges: leaves on the skin, knuckles on the pin line (the pivot), bolts where vehicle.json has them.
    piv = Vector(T.pivot(P.id))
    for (y0, y1) in ((1.315, 1.405), (1.795, 1.885)):
        a, b = xs(xo, 1.12)
        P.box((a, y0 + 0.012, 1.10), (b, y1 - 0.012, 1.19), "paint", 0.0012)
        hinge_y(P, piv.x, y0, y1, piv.z, 0.013, "paint", n=3)
        P.cyl((piv.x, y1 + 0.012, piv.z), (0, 1, 0), 0.009, 0.012, "raw_steel", n=10)
    for bt in T.bolts(P.id):
        P.bolt((X(1.12), bt.y, bt.z), (s, 0, 0), "paint", s=0.010, h=0.004, stud=0, washer=False)
    # Outside handle: a bright steel escutcheon, the pull handle on two pillars (a real round grip), the push
    # button and the lock barrel with its key slot.
    a, b = xs(xo, 1.1155)
    P.hull([(X(xo), y, z) for y in (1.785, 1.845) for z in (0.055, 0.25)] + [(X(1.1155), y, z) for y in (1.79, 1.84) for z in (0.06, 0.245)], "chrome", 0.001)
    for z in (0.064, 0.241):
        P.bolt((X(1.1155), 1.815, z), (s, 0, 0), "chrome", s=0.006, h=0.0015, stud=0, washer=False)
    P.hull([(X(1.1155), y, z) for y in (1.796, 1.834) for z in (0.09, 0.18)] + [(X(1.110), y, z) for y in (1.80, 1.83) for z in (0.095, 0.175)], "black_metal", 0.0)
    for z in (0.075, 0.195):
        a, b = xs(1.1155, 1.130)
        P.box((a, 1.806, z - 0.009), (b, 1.824, z + 0.009), "chrome", 0.002)
    P.cyl((X(1.134), 1.815, 0.135), (0, 0, 1), 0.0095, 0.15, "chrome", n=24, bevel=0.002)
    P.cyl((X(1.1155), 1.815, 0.228), (s, 0, 0), 0.010, 0.006, "chrome", n=24, centred=False)
    P.cyl((X(1.1215), 1.815, 0.228), (s, 0, 0), 0.008, 0.003, "chrome", n=24, centred=False, r2=0.007)
    a, b = xs(1.123, 1.1245)
    P.box((a, 1.809, 0.2265), (b, 1.821, 0.2295), "black_metal", 0.0)
    # Inside: canvas trim card with stitched welts, armrest on brackets, the door lever and the window winder.
    a, b = xs(1.062, 1.07)
    P.box((a, 1.23, 0.07), (b, 1.87, 1.13), "canvas", 0.004)
    a, b = xs(1.060, 1.062)
    for y in (1.40, 1.55, 1.70):
        P.box((a, y - 0.004, 0.09), (b, y + 0.004, 1.11), "canvas", 0.001)
    a, b = xs(1.01, 1.06)
    P.box((a, 1.69, 0.672), (b, 1.71, 0.958), "paint_frame", 0.003)
    a, b = xs(1.03, 1.062)
    for z in (0.70, 0.93):
        P.box((a, 1.65, z - 0.01), (b, 1.69, z + 0.01), "paint_frame", 0.001)
    a, b = xs(1.058, 1.062)
    P.box((a, 1.50, 0.24), (b, 1.565, 0.32), "raw_steel", 0.001)
    P.beam((X(1.045), 1.532, 0.25), (X(1.045), 1.532, 0.322), 0.018, 0.01, "raw_steel", up=(1, 0, 0))
    P.cyl((X(1.054), 1.532, 0.25), (1, 0, 0), 0.008, 0.02, "raw_steel", n=8)
    P.cyl((X(1.055), 1.80, 0.55), (1, 0, 0), 0.016, 0.014, "raw_steel", n=12)
    P.beam((X(1.045), 1.80, 0.55), (X(1.045), 1.74, 0.62), 0.014, 0.006, "raw_steel", up=(1, 0, 0))
    P.cyl((X(1.033), 1.74, 0.62), (1, 0, 0), 0.008, 0.03, "black_metal", n=10)


# ---------------------------------------------------------------------------------------------------------
# Scuttle: the cowl under the screen (top plate, front lip, end plates), and the two fresh-air vent flaps on
# the cab's front face: louvred plates in a frame, a hinge along the top, a turn-button latch.
# ---------------------------------------------------------------------------------------------------------
def build_scuttle():
    """Scuttle: the cowl under the screen (top plate, lip, end plates), the two windscreen washer jets on it
    (bright steel nozzles on their bosses, the rubber hose between), and the two fresh-air vents on the cab's
    front face: a louvred flap hung on a piano hinge along its top, propped open on its notched stay, the mesh
    and the opening behind it, and a turn-button latch."""
    P = part("scuttle", "black_metal", "raw_steel", "rubber", "chrome")
    prof = [(1.20, 2.02), (1.20, 2.07), (1.41, 2.065), (1.44, 2.01), (1.35, 2.01)]
    P.prism(prof, "x", -1.094, -1.090, "paint", 0.0012, convex=True)
    P.prism(prof, "x", 1.090, 1.094, "paint", 0.0012, convex=True)
    slab(P, [(-1.09, 2.07, 1.20), (1.09, 2.07, 1.20), (1.09, 2.065, 1.41), (-1.09, 2.065, 1.41)], (0, 1, 0), 0.003, "paint", 0.0012)
    slab(P, [(-1.09, 2.065, 1.41), (1.09, 2.065, 1.41), (1.09, 2.01, 1.44), (-1.09, 2.01, 1.44)], (0, 0.03, 0.055), 0.003, "paint", 0.0012)
    P.box((-1.09, 2.01, 1.35), (1.09, 2.014, 1.44), "paint", 0.001)
    P.rivets((-1.05, 2.0705, 1.25), (1.05, 2.0705, 1.25), 0.09, (0, 1, 0), "paint", r=0.004)
    # Washer jets: a boss, the bright nozzle aimed up the glass, the hose to the centre tee.
    for x in (-0.45, 0.45):
        P.box((x - 0.014, 2.068, 1.40 - 0.014), (x + 0.014, 2.074, 1.40 + 0.014), "black_metal", 0.002)
        P.cyl((x, 2.074, 1.40), (0, 1, 0), 0.007, 0.012, "chrome", n=16, centred=False)
        P.cyl((x, 2.086, 1.40), (0, 0.6, -1), 0.0035, 0.012, "chrome", n=12)
        P.cyl((x, 2.084, 1.40), (0, 1, 0), 0.0045, 0.004, "chrome", n=12)
    P.beam((-0.45, 2.073, 1.37), (0.45, 2.073, 1.37), 0.008, 0.006, "rubber", up=(0, 1, 0))
    for x in (-0.45, 0.45):
        P.beam((x, 2.073, 1.37), (x, 2.073, 1.388), 0.008, 0.006, "rubber", up=(0, 1, 0))
    P.box((-0.012, 2.07, 1.36), (0.012, 2.082, 1.38), "black_metal", 0.001)
    for s in (1, -1):
        x0, x1 = sorted((s * 0.72, s * 1.0))
        # The opening's frame on the face, the mesh behind, the dark opening.
        P.box((x0, 1.62, 1.39), (x1, 1.86, 1.393), "black_metal", 0.0)
        P.box((x0, 1.62, 1.393), (x0 + 0.018, 1.86, 1.402), "paint", 0.0012)
        P.box((x1 - 0.018, 1.62, 1.393), (x1, 1.86, 1.402), "paint", 0.0012)
        P.box((x0, 1.62, 1.393), (x1, 1.638, 1.402), "paint", 0.0012)
        P.box((x0, 1.842, 1.393), (x1, 1.86, 1.402), "paint", 0.0012)
        P.mesh_grid(x0 + 0.02, x1 - 0.02, 1.64, 1.84, 1.3935, 0.012, 0.0018, "black_metal", depth=0.0012)
        # The flap: hinged on a piano hinge along the top, propped open 22 degrees.
        hinge = Vector(((x0 + x1) / 2, 1.862, 1.405))
        ang = math.radians(22 if s < 0 else 0)
        dn = Vector((0, -math.cos(ang), math.sin(ang)))     # down the flap
        out = Vector((0, math.sin(ang), math.cos(ang)))     # its outer face
        L, half = 0.22, (x1 - x0) / 2 - 0.004
        P.cyl(hinge, (1, 0, 0), 0.006, 2 * half, "paint", n=10)
        corner = [hinge + Vector((dx, 0, 0)) + dn * d for dx in (-half, half) for d in (0.006, L)]
        P.hull(corner + [p + out * 0.003 for p in corner], "paint", 0.0012)
        for d in (0.006, L - 0.004):
            P.hull([hinge + Vector((dx, 0, 0)) + dn * dd + out * o for dx in (-half, half) for dd in (d, d + 0.004) for o in (0.003, 0.012)], "paint", 0.001)
        for k in range(6):
            d = 0.03 + k * 0.032
            P.hull([hinge + Vector((dx, 0, 0)) + dn * dd + out * o for dx in (-half + 0.02, half - 0.02) for (dd, o) in ((d, 0.003), (d + 0.022, 0.003), (d, 0.010))], "paint", 0.0)
        # The stay: a flat bar from the frame's foot to the flap's lower edge, notched.
        a = Vector((x0 + 0.03 if s > 0 else x1 - 0.03, 1.64, 1.402))
        b = hinge + Vector((a.x - hinge.x, 0, 0)) + dn * (L - 0.02) + out * 0.0
        P.beam(a, b, 0.012, 0.004, "raw_steel", up=(1, 0, 0))
        P.cyl(a, (1, 0, 0), 0.006, 0.014, "raw_steel", n=8)
        # Turn-button latch under it.
        P.box((s * 0.84, 1.60, 1.392), (s * 0.88, 1.63, 1.406), "paint_frame", 0.001)
        P.box((s * 0.855, 1.605, 1.406), (s * 0.865, 1.625, 1.41), "paint_frame", 0.0005)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Windscreen frame: side posts and centre post raked with the glass, box-section top and bottom rails, black
# rubber glazing round each pane, the wiper motors' spindles, the arms and blades parked along the bottom.
# ---------------------------------------------------------------------------------------------------------
def screen_z(y):
    """The windscreen's plane (z at height y): Dead Iron's raked glass, 2.115 m at 1.352, 2.58 m at 1.275."""
    return 1.352 + (y - 2.115) * (1.275 - 1.352) / (2.58 - 2.115)


def build_screen_frame():
    P = part("screenFrame", "rubber", "raw_steel", "chrome")
    up = Vector((0, 2.58 - 2.115, 1.275 - 1.352)).normalized()
    nrm = Vector((0, -up.z, up.y))
    for (xa, xb) in ((1.01, 1.096), (-1.096, -1.01), (-0.03, 0.03)):
        a = Vector(((xa + xb) / 2, 2.07, screen_z(2.07) + 0.012))
        b = Vector(((xa + xb) / 2, 2.62, screen_z(2.62) + 0.012))
        P.beam(a, b, xb - xa, 0.06, "paint", up=nrm)
    P.box((-1.094, 2.58, 1.24), (1.094, 2.64, 1.30), "paint")
    P.box((-1.092, 2.05, 1.33), (1.092, 2.115, 1.39), "paint")
    # Rubber glazing round each pane (a lipped seal standing a little proud of the glass).
    for (xa, xb) in ((0.03, 1.01), (-1.01, -0.03)):
        for (y, h) in ((2.115, 0.022), (2.556, 0.024)):
            c = Vector(((xa + xb) / 2, y + h / 2, screen_z(y + h / 2) + 0.004))
            P.obox(c, (1, 0, 0), up, nrm, ((xb - xa) / 2, h / 2, 0.006), "rubber", 0.002)
        for x in (xa + 0.009, xb - 0.009):
            c = Vector((x, 2.3475, screen_z(2.3475) + 0.004))
            P.obox(c, (1, 0, 0), up, nrm, (0.009, 0.2325, 0.006), "rubber", 0.002)
    P.rivets((-1.05, 2.61, 1.3005), (1.05, 2.61, 1.3005), 0.09, (0, 0, 1), "paint", r=0.0038)
    P.rivets((-1.05, 2.075, 1.3905), (1.05, 2.075, 1.3905), 0.09, (0, 0, 1), "paint", r=0.0038)
    # Wipers: the spindle housing on the bottom rail with its nut, a two-piece arm in black (the spring cover a
    # pressed channel), the bright steel blade carrier with its claws, and the rubber blade, parked along the glass's foot.
    for s in (1, -1):
        sp = Vector((s * 0.16, 2.100, 1.39))
        P.cyl(sp, (0, 0, 1), 0.022, 0.012, "paint_frame", n=16, centred=False)
        P.bolt(sp + Vector((0, 0, 0.012)), (0, 0, 1), "raw_steel", s=0.016, h=0.006, washer=False, stud=0.008)
        head = sp + Vector((s * 0.05, 0.012, 0.024))
        P.hull([sp + Vector((s * dx, dy, 0.020)) for dx in (-0.012, 0.012) for dy in (-0.012, 0.012)]
               + [head + Vector((s * dx, dy, 0)) for dx in (-0.01, 0.01) for dy in (-0.009, 0.009)], "paint_frame", 0.002)
        tip = Vector((s * 0.74, 2.158, screen_z(2.158) + 0.030))
        P.beam(head, tip, 0.010, 0.005, "black_metal", up=nrm)
        P.beam(head + Vector((0, 0, 0.004)), head.lerp(tip, 0.35) + Vector((0, 0, 0.004)), 0.016, 0.008, "black_metal", up=nrm)
        # Blade carrier (bright steel) with three claws, the rubber blade under it.
        cb = Vector((s * 0.60, 2.158, screen_z(2.158) + 0.020))
        P.obox(cb, (1, 0, 0), up, nrm, (0.235, 0.004, 0.003), "chrome", 0.001)
        for dx in (-0.16, 0.0, 0.16):
            P.obox(cb + Vector((dx, 0, 0)) - nrm * 0.004, (1, 0, 0), up, nrm, (0.012, 0.005, 0.004), "chrome", 0.0008)
        P.obox(cb - nrm * 0.010, (1, 0, 0), up, nrm, (0.24, 0.003, 0.005), "rubber", 0.001)
    return [P]


def build_screen(P, s):
    xa, xb = (0.03, 1.01) if s > 0 else (-1.01, -0.03)
    up = Vector((0, 2.58 - 2.115, 1.275 - 1.352)).normalized()
    nrm = Vector((0, -up.z, up.y))
    c = Vector(((xa + xb) / 2, 2.3475, screen_z(2.3475)))
    P.obox(c, (1, 0, 0), up, nrm, ((xb - xa) / 2, 0.2325, 0.003), "glass", 0.0005)


# ---------------------------------------------------------------------------------------------------------
# Bonnet top: Dead Iron's three-facet top (flat middle, sloped sides narrowing to the front), now pressed
# sheet: each facet a plate with its edge turned down, the centre piano hinge (real round knuckles), three
# hold-down straps across it, rivets along the facet seams.
# ---------------------------------------------------------------------------------------------------------
def build_bonnet_top():
    P = T.part("bonnetTop")
    t = 0.025
    # Facet corners (top surface): back z 1.4, front z 2.96.
    B = {"o": (0.63, 1.81), "i": (0.30, 1.91)}
    F = {"o": (0.50, 1.75), "i": (0.24, 1.87)}
    for s in (1, -1):
        P.hull([(s * B["o"][0], B["o"][1], 1.40), (s * B["i"][0], B["i"][1], 1.40), (s * F["o"][0], F["o"][1], 2.96), (s * F["i"][0], F["i"][1], 2.96),
                (s * B["o"][0], B["o"][1] - 0.004, 1.40), (s * B["i"][0], B["i"][1] - 0.004, 1.40), (s * F["o"][0], F["o"][1] - 0.004, 2.96), (s * F["i"][0], F["i"][1] - 0.004, 2.96)], "paint", 0.001)
        # Turned-down outer edge (a flange under the facet's outer edge).
        P.hull([(s * B["o"][0], B["o"][1] - 0.004, 1.40), (s * F["o"][0], F["o"][1] - 0.004, 2.96),
                (s * B["o"][0], B["o"][1] - t, 1.40), (s * F["o"][0], F["o"][1] - t, 2.96),
                (s * (B["o"][0] - 0.004), B["o"][1] - t, 1.40), (s * (F["o"][0] - 0.004), F["o"][1] - t, 2.96)], "paint", 0.0008)
        # Rivets along the seam between the facets.
        for k in range(1, 16):
            f = k / 16
            x = B["i"][0] + (F["i"][0] - B["i"][0]) * f
            y = B["i"][1] + (F["i"][1] - B["i"][1]) * f + 0.0005
            P.rivet((s * (x + 0.012), y - 0.004, 1.40 + 1.56 * f), (s * 0.3, 1, 0), "paint", r=0.0038)
    P.hull([(sx, y, z) for sx in (-0.30, 0.30) for (y, z) in ((1.91, 1.40), (1.906, 1.40))]
           + [(sx, y, 2.96) for sx in (-0.24, 0.24) for y in (1.87, 1.866)], "paint", 0.001)
    # Front and back turned-down lips.
    P.hull([(sx * 0.5, 1.75, 2.956) for sx in (-1, 1)] + [(sx * 0.24, 1.87, 2.956) for sx in (-1, 1)]
           + [(sx * 0.5, 1.725, 2.96) for sx in (-1, 1)] + [(sx * 0.24, 1.845, 2.96) for sx in (-1, 1)], "paint", 0.0008)
    # Centre piano hinge along the ridge: knuckles (real round) on a pin.
    n = 13
    for k in range(n):
        za = 1.402 + k * (1.556 / n)
        zc = za + 1.556 / n / 2
        yc = 1.91 + (1.87 - 1.91) * (zc - 1.40) / 1.56 + 0.007
        P.cyl((0, yc, zc), (0, 0, 1), 0.011, 1.556 / n * 0.92, "paint", n=10)
    # Hold-down straps across the top, each with two bolts.
    for z in (1.65, 2.18, 2.71):
        f = (z - 1.40) / 1.56
        y = 1.91 + (1.87 - 1.91) * f
        P.box((-0.05, y, z - 0.03), (0.05, y + 0.012, z + 0.03), "paint", 0.0015)
        for x in (-0.03, 0.03):
            P.bolt((x, y + 0.012, z), (0, 1, 0), "paint", s=0.010, h=0.004, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Bonnet sides: Dead Iron's tilted side panel (hinged along its top edge), now a pressed panel with a folded
# bottom edge, twelve rows of punched louvres in two banks (each a hood pressed out of the plate over a black
# slot), the two catches and their handle.
# ---------------------------------------------------------------------------------------------------------
def build_bonnet_side(P, s):
    X = lambda x: s * x  # noqa: E731
    # The panel's plane: through its top edge (x 0.63 at the back, 0.50 at the front, y 1.806) down to y 1.31.
    def px(z, y):
        top = 0.651 + (0.521 - 0.651) * (z - 1.412) / (2.948 - 1.412)
        return top - 0.02 * (1.806 - y) / 0.496
    def face(z, y, d=0.0):
        return Vector((X(px(z, y) + d), y, z))
    q = [face(1.412, 1.31), face(2.948, 1.31), face(2.948, 1.806), face(1.412, 1.806)]
    slab(P, q, (s, 0, 0), 0.003, "paint", 0.0012)
    # Folded bottom edge and front and back returns.
    P.hull([face(1.412, 1.31), face(2.948, 1.31), face(1.412, 1.31, -0.025), face(2.948, 1.31, -0.025),
            face(1.412, 1.314), face(2.948, 1.314), face(1.412, 1.314, -0.025), face(2.948, 1.314, -0.025)], "paint", 0.0008)
    for z in (1.412, 2.944):
        P.hull([face(z, 1.31), face(z, 1.806), face(z, 1.31, -0.02), face(z, 1.806, -0.02),
                face(z + 0.004, 1.31), face(z + 0.004, 1.806), face(z + 0.004, 1.31, -0.02), face(z + 0.004, 1.806, -0.02)], "paint", 0.0008)
    # Louvres: two banks of six (Dead Iron's twelve), each a pressed hood over a black slot.
    for (z0, z1, d) in ((1.65, 2.15, 0.0), (2.19, 2.69, 0.0)):
        for k in range(6):
            y = 1.386 + 0.045 * k
            P.hull([face(z0 + 0.02, y, -0.002), face(z1 - 0.02, y, -0.002), face(z0 + 0.02, y + 0.012, -0.002), face(z1 - 0.02, y + 0.012, -0.002),
                    face(z0 + 0.02, y, 0.0015), face(z1 - 0.02, y, 0.0015), face(z0 + 0.02, y + 0.012, 0.0015), face(z1 - 0.02, y + 0.012, 0.0015)], "black_metal", 0.0)
            P.hull([face(z0, y + 0.010, 0.0), face(z1, y + 0.010, 0.0), face(z0 + 0.01, y + 0.028, 0.0), face(z1 - 0.01, y + 0.028, 0.0),
                    face(z0 + 0.008, y + 0.002, 0.014), face(z1 - 0.008, y + 0.002, 0.014), face(z0 + 0.012, y + 0.010, 0.014), face(z1 - 0.012, y + 0.010, 0.014)], "paint", 0.0008)
    # Rivets along the top edge (the hinge line's stiffener).
    for k in range(1, 15):
        z = 1.44 + k * 0.1
        P.rivet(face(z, 1.785, 0.0005), (s, 0, 0), "paint", r=0.0038)
    # Catches: a hasp plate near each end, the T handle between them.
    for z in (1.56, 2.80):
        P.box((X(px(z, 1.36)), 1.32, z - 0.02), (X(px(z, 1.36) + 0.016), 1.40, z + 0.02), "paint_frame", 0.0012)
        P.bolt(face(z, 1.385, 0.016), (s, 0, 0), "paint_frame", s=0.009, h=0.003, stud=0, washer=False)
    for z in (2.11, 2.25):
        P.box((X(px(z, 1.38)), 1.37, z - 0.01), (X(px(z, 1.38) + 0.02), 1.39, z + 0.01), "paint_frame", 0.001)
    P.beam(face(2.09, 1.38, 0.02), face(2.27, 1.38, 0.02), 0.018, 0.012, "paint_frame", up=(s, 0, 0))


# ---------------------------------------------------------------------------------------------------------
# Grille: Dead Iron's front plate (its top corners cut off), now a frame in flat plate with a folded edge, the
# eight vertical bars in channel, the top and bottom bars, the woven mesh behind, the starting-handle hole in
# a ring, the apron under it, bolts all round.
# ---------------------------------------------------------------------------------------------------------
def build_grille():
    P = part("grille", "chrome")
    # The frame round the opening (x +-0.45, y 1.04 .. 1.815): outer plate pieces as prisms along z.
    P.prism([(-0.5, 0.98), (0.5, 0.98), (0.5, 1.04), (-0.5, 1.04)], "z", 3.06, 3.09, "paint", 0.002)
    P.prism([(0.45, 1.04), (0.5, 1.04), (0.5, 1.75), (0.45, 1.78)], "z", 3.06, 3.09, "paint", 0.002, convex=True)
    P.prism([(-0.5, 1.04), (-0.45, 1.04), (-0.45, 1.78), (-0.5, 1.75)], "z", 3.06, 3.09, "paint", 0.002, convex=True)
    P.prism([(-0.5, 1.75), (-0.45, 1.78), (0.45, 1.78), (0.5, 1.75), (0.3, 1.88), (-0.3, 1.88)], "z", 3.06, 3.09, "paint", 0.002, convex=True)
    # The shroud behind it back to the radiator (folded sides).
    for s in (1, -1):
        P.prism([(s * 0.49, 0.98), (s * 0.5, 0.98), (s * 0.5, 1.75), (s * 0.49, 1.75)], "z", 2.96, 3.06, "paint", 0.001, convex=True)
    P.prism([(-0.3, 1.87), (0.3, 1.87), (0.3, 1.88), (-0.3, 1.88)], "z", 2.96, 3.06, "paint", 0.001)
    # Bars: top, bottom and eight uprights in channel section (two flanges and a face).
    P.box((-0.45, 1.78, 3.09), (0.45, 1.815, 3.125), "paint", 0.002)
    P.box((-0.45, 1.04, 3.092), (0.45, 1.075, 3.125), "paint", 0.002)
    for x in (-0.376, -0.269, -0.161, -0.054, 0.054, 0.161, 0.269, 0.376):
        P.box((x - 0.014, 1.06, 3.115), (x + 0.014, 1.79, 3.12), "paint", 0.0012)
        for dx in (-0.012, 0.012):
            P.box((x + dx - 0.002, 1.06, 3.094), (x + dx + 0.002, 1.79, 3.115), "paint", 0.0006)
        for y in (1.06, 1.785):
            P.weld((x - 0.014, y, 3.12), (x + 0.014, y, 3.12), "paint", w=0.005, h=0.002, n=(0, 0, 1))
    # Woven mesh behind the bars.
    P.mesh_grid(-0.43, 0.43, 1.075, 1.78, 3.088, 0.03, 0.003, "black_metal", depth=0.002)
    # Starting-handle hole: a steel ring and the black bore.
    P.tube((0, 1.01, 3.095), (0, 0, 1), 0.045, 0.03, 0.02, "paint", n=16)
    P.cyl((0, 1.01, 3.09), (0, 0, 1), 0.031, 0.01, "black_metal", n=16)
    # Maker's plate on the top bar (bright, four rivets).
    P.box((-0.09, 1.784, 3.125), (0.09, 1.811, 3.129), "chrome", 0.001)
    for x in (-0.082, 0.082):
        for y in (1.789, 1.806):
            P.rivet((x, y, 3.129), (0, 0, 1), "chrome", r=0.0025, h=0.0015)
    # Bolts round the frame.
    for (x, y) in ((-0.475, 1.01), (0.475, 1.01), (-0.475, 1.40), (0.475, 1.40), (-0.475, 1.72), (0.475, 1.72), (-0.2, 1.85), (0.2, 1.85), (-0.25, 1.01), (0.25, 1.01)):
        P.bolt((x, y, 3.09), (0, 0, 1), "paint", s=0.012, h=0.004, stud=0, washer=False)
    # Apron under the grille, with a pressed rib.
    P.box((-0.46, 0.72, 3.02), (0.46, 0.98, 3.024), "paint", 0.0015)
    P.box((-0.46, 0.72, 3.024), (-0.456, 0.98, 3.06), "paint", 0.001)
    P.box((0.456, 0.72, 3.024), (0.46, 0.98, 3.06), "paint", 0.001)
    P.box((-0.46, 0.72, 3.024), (0.46, 0.724, 3.06), "paint", 0.001)
    P.hull([(sx, y, 3.024) for sx in (-0.40, 0.40) for y in (0.83, 0.87)] + [(sx, y, 3.032) for sx in (-0.39, 0.39) for y in (0.838, 0.862)], "paint", 0.001)
    for x in (-0.42, -0.14, 0.14, 0.42):
        P.bolt((x, 0.95, 3.024), (0, 0, 1), "paint", s=0.011, h=0.004, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Front wings: Dead Iron's faceted wing (flat top, sloped front and back) as a pressed top sheet with its outer
# edge turned down into a skirt and its inner edge flanged and bolted to the inner wing, the side marker lamp
# in a steel box on top, rivets along the skirt, the front stay to the dumb iron.
# ---------------------------------------------------------------------------------------------------------
WING_TOP = [(1.07, 0.76), (1.31, 1.27), (1.51, 1.47), (2.49, 1.47), (2.77, 1.30), (2.87, 0.98)]


def build_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    xi, xo = 0.70, 1.20
    pts = WING_TOP
    # Top sheet: one plate per facet (3 mm), and the inner flange.
    for (z0, y0), (z1, y1) in zip(pts[:-1], pts[1:]):
        d = Vector((0, y1 - y0, z1 - z0)).normalized()
        n = Vector((0, d.z, -d.y))       # up and outwards of the facet
        if n.y < 0:
            n = -n
        q = [(X(xi), y0, z0), (X(xo), y0, z0), (X(xo), y1, z1), (X(xi), y1, z1)]
        slab(P, q, n, 0.004, "paint", 0.0012)
        # Outer skirt down the turned edge: 3 cm deep, all round the arch.
        a, b = Vector((X(xo), y0, z0)), Vector((X(xo), y1, z1))
        P.hull([a, b, a - n * 0.03, b - n * 0.03, a + Vector((s * 0.004, 0, 0)), b + Vector((s * 0.004, 0, 0)),
                a - n * 0.03 + Vector((s * 0.004, 0, 0)), b - n * 0.03 + Vector((s * 0.004, 0, 0))], "paint", 0.0008)
        # Outer skin's pressed bead (the swage) 2 cm in from the edge.
        P.hull([Vector((X(xo - 0.02), y0, z0)) + n * 0.0005, Vector((X(xo - 0.02), y1, z1)) + n * 0.0005,
                Vector((X(xo - 0.032), y0, z0)) + n * 0.0005, Vector((X(xo - 0.032), y1, z1)) + n * 0.0005,
                Vector((X(xo - 0.026), y0, z0)) + n * 0.005, Vector((X(xo - 0.026), y1, z1)) + n * 0.005], "paint", 0.0)
        # Rivets along the skirt.
        k = max(1, int((b - a).length / 0.09))
        for i in range(k):
            c = a + (b - a) * ((i + 0.5) / k) - n * 0.016 + Vector((s * 0.0045, 0, 0))
            P.rivet(c, (s, 0, 0), "paint", r=0.0038)
    # The skirt's outer face plate (Dead Iron's 1.198..1.232): a deeper valance along the flat top.
    P.prism([(1.52, 1.40), (2.48, 1.40), (2.48, 1.477), (1.52, 1.477)], "x", min(X(1.204), X(1.232)), max(X(1.204), X(1.232)), "paint", 0.0015)
    # Inner flange, bolted to the inner wing.
    P.box((X(xi), 1.44, 1.51), (X(xi + 0.004), 1.47, 2.49), "paint", 0.001)
    for z in (1.6, 1.85, 2.1, 2.35):
        P.bolt((X(xi + 0.03), 1.47, z), (0, 1, 0), "paint", s=0.011, h=0.004, stud=0, washer=False)
    # Side marker lamp on the top: steel box, amber lens facing forward, two screws.
    P.box((X(1.08), 1.474, 2.315), (X(1.16), 1.56, 2.385), "paint", 0.002)
    P.box((X(1.09), 1.49, 2.385), (X(1.15), 1.55, 2.395), "lamp_amber", 0.001)
    P.box((X(1.085), 1.485, 2.385), (X(1.155), 1.49, 2.398), "paint", 0.0006)
    P.box((X(1.085), 1.55, 2.385), (X(1.155), 1.555, 2.398), "paint", 0.0006)
    P.box((X(1.105), 1.46, 2.33), (X(1.135), 1.474, 2.37), "paint", 0.001)
    for x in (1.095, 1.145):
        P.bolt((X(x), 1.56, 2.35), (0, 1, 0), "paint", s=0.008, h=0.003, stud=0, washer=False)
    # Front stay: flat bar from the wing's front down to the dumb iron, bolted at both ends.
    a = Vector((X(0.79), 1.005, 2.83))
    b = Vector((X(0.46), 0.90, 3.10))
    P.beam(a, b, 0.05, 0.008, "paint_frame", up=(s * 0.4, 1, 0))
    P.box((min(X(0.452), X(0.47)), 0.889, 3.07), (max(X(0.452), X(0.47)), 0.93, 3.108), "paint_frame", 0.001)
    P.bolt((X(0.79), 1.011, 2.84), (0, 1, 0), "paint_frame", s=0.010, h=0.004, stud=0, washer=False)


def build_inner_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    # Vertical inner panel (Dead Iron's), the shelf under the bonnet side, the sloped wing support, ribs, bolts.
    P.box((min(X(0.458), X(0.482)), 0.98, 1.40), (max(X(0.458), X(0.482)), 1.285, 2.96), "paint", 0.002)
    P.box((min(X(0.46), X(0.512)), 1.285, 1.402), (max(X(0.46), X(0.512)), 1.31, 2.958), "paint", 0.0015)
    P.hull([(X(0.46), 1.285, z) for z in (1.402, 2.958)] + [(X(0.46), 1.31, z) for z in (1.402, 2.958)]
           + [(X(0.642), 1.285, 1.402), (X(0.642), 1.31, 1.402), (X(0.512), 1.285, 2.958), (X(0.512), 1.31, 2.958)], "paint", 0.0015)
    P.hull([(X(0.47), y, z) for y in (1.285, 1.31) for z in (1.51, 2.49)] + [(X(0.71), y, z) for y in (1.445, 1.47) for z in (1.51, 2.49)], "paint", 0.0015)
    for z in (1.70, 2.18, 2.66):
        P.hull([(X(0.482), y, z + dz) for y in (1.00, 1.27) for dz in (-0.02, 0.02)]
               + [(X(0.49), y, z + dz) for y in (1.02, 1.25) for dz in (-0.012, 0.012)], "paint", 0.0008)
    P.rivets((X(0.4825), 1.27, 1.45), (X(0.4825), 1.27, 2.92), 0.09, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(0.4825), 1.00, 1.45), (X(0.4825), 1.00, 2.92), 0.09, (s, 0, 0), "paint", r=0.0038)


# ---------------------------------------------------------------------------------------------------------
# Headlamps: round lamps (a real round thing) in a faceted steel bowl with a rim, on a bolted stalk bracket
# from the grille's side, behind a square-bar guard cage welded to a foot plate.
# ---------------------------------------------------------------------------------------------------------
def build_lamp(P, s):
    """Headlamp: a round lamp in a faceted steel bowl, a bright steel bezel held by screws, the lens with its
    moulded vertical flutes and centre ring, the reflector seen through it; a stalk bracket bolted to the grille
    side, and a welded square-bar guard cage in front."""
    X = lambda x: s * x  # noqa: E731
    c = Vector((X(0.78), 1.52, 3.0))
    ax = Vector((0, 0, 1))
    P.cyl((c.x, c.y, 2.93), ax, 0.118, 0.115, "paint", n=16, r2=0.122, centred=False)
    P.cyl((c.x, c.y, 2.87), ax, 0.06, 0.06, "paint", n=16, r2=0.118, centred=False)
    # Reflector (bright steel) inside, then the lens and its flutes.
    P.cyl((c.x, c.y, 3.00), ax, 0.05, 0.044, "chrome", n=32, r2=0.104, centred=False)
    P.cyl((c.x, c.y, 3.00), ax, 0.012, 0.03, "lamp_lens", n=12, centred=False)
    P.cyl((c.x, c.y, 3.040), ax, 0.104, 0.006, "lamp_lens", n=32)
    for k in range(-4, 5):
        x = c.x + k * 0.021
        h = math.sqrt(max(0.0, 0.099 ** 2 - (k * 0.021) ** 2))
        P.hull([(x + dx, c.y + sy * h, z) for dx in (-0.009, 0.009) for sy in (-1, 1) for z in (3.043,)]
               + [(x, c.y + sy * h, 3.048) for sy in (-1, 1)], "lamp_lens", 0.0)
    P.tube((c.x, c.y, 3.047), ax, 0.028, 0.022, 0.004, "lamp_lens", n=24)
    # Bright steel bezel (rim) and its six screws.
    P.sweep_ring(c, ax, [(0.104, 0.030), (0.122, 0.030), (0.122, 0.037), (0.104, 0.037)], "rubber", n=64)
    P.sweep_ring(c, ax, [(0.100, 0.035), (0.126, 0.036), (0.130, 0.046), (0.120, 0.054), (0.102, 0.051)], "chrome", n=64)
    for k in range(6):
        t = 2 * math.pi * (k + 0.5) / 6
        P.bolt((c.x + math.cos(t) * 0.123, c.y + math.sin(t) * 0.123, 3.05), ax, "chrome", s=0.007, h=0.003, stud=0, washer=False)
    # Stalk bracket from the grille side, its foot bolted on.
    P.box((min(X(0.48), X(0.70)), 1.503, 2.902), (max(X(0.48), X(0.70)), 1.537, 2.935), "paint", 0.002)
    P.box((min(X(0.48), X(0.50)), 1.48, 2.89), (max(X(0.48), X(0.50)), 1.56, 2.95), "paint", 0.0015)
    for y in (1.49, 1.55):
        P.bolt((X(0.50), y, 2.92), (s, 0, 0), "paint", s=0.009, h=0.003, stud=0, washer=False)
    P.box((min(X(0.70), X(0.73)), 1.49, 2.88), (max(X(0.70), X(0.73)), 1.55, 2.94), "paint", 0.0015)
    # Guard cage: square bar round the lamp, three cross bars, feet to the bowl, welds.
    x0, x1 = sorted((X(0.66), X(0.90)))
    for y in (1.465, 1.52, 1.575):
        P.box((x0, y - 0.006, 3.06), (x1, y + 0.006, 3.075), "paint_frame", 0.001)
    for x in (x0 + 0.006, x1 - 0.006):
        P.box((x - 0.006, 1.455, 3.062), (x + 0.006, 1.585, 3.074), "paint_frame", 0.001)
        P.box((x - 0.009, 1.514, 2.99), (x + 0.009, 1.526, 3.068), "paint_frame", 0.001)
        for y in (1.465, 1.52, 1.575):
            P.weld((x - 0.008, y, 3.0755), (x + 0.008, y, 3.0755), "paint_frame", w=0.004, h=0.0015, n=(0, 0, 1))


# ---------------------------------------------------------------------------------------------------------
# Front bumper: Dead Iron's cranked beam (ends swept back) as a C-channel of 8 mm plate with its ends capped,
# the top deck plate with a raised tread pattern, the two upright brackets to the dumb irons, bolts and welds.
# ---------------------------------------------------------------------------------------------------------
def build_bumper():
    P = T.part("bumper")
    t = 0.008
    # Face plate in three facets (the middle and the two swept-back ends).
    for (xa, za), (xb, zb) in (((-1.08, 3.37), (1.08, 3.37)), ((1.08, 3.37), (1.17, 3.30)), ((-1.17, 3.30), (-1.08, 3.37))):
        d = Vector((xb - xa, 0, zb - za)).normalized()
        n = Vector((d.z, 0, -d.x))
        if n.z < 0:
            n = -n
        slab(P, [(xa, 0.73, za), (xb, 0.73, zb), (xb, 0.95, zb), (xa, 0.95, za)], n if n.length > 0 else (0, 0, 1), t, "paint", 0.002)
    for s in (1, -1):
        P.box((min(s * 1.17, s * 1.162), 0.73, 3.24), (max(s * 1.17, s * 1.162), 0.95, 3.30), "paint", 0.0015)    # end caps
        P.weld((s * 1.08, 0.95, 3.37), (s * 1.17, 0.95, 3.30), "paint", w=0.006, h=0.0025)
    # Flanges (top and bottom of the channel).
    P.hull([(sx, y, z) for sx in (-1.08, 1.08) for y in (0.73, 0.738) for z in (3.25, 3.362)] + [(sx, y, 3.25) for sx in (-1.165, 1.165) for y in (0.73, 0.738)], "paint", 0.0012)
    # Top deck plate, with its raised tread bars.
    P.box((-1.12, 0.95, 3.25), (1.12, 0.958, 3.362), "paint", 0.0015)
    for k in range(20):
        x = -1.05 + k * 0.11
        P.hull([(x + dx, 0.958, z) for dx in (-0.025, 0.025) for z in (3.27, 3.34)]
               + [(x + dx, 0.962, z) for dx in (-0.02, 0.02) for z in (3.275, 3.335)], "paint", 0.0) if abs(x) > 0.2 else None
    # Upright brackets to the dumb irons (Dead Iron's), as channel with a gusset, bolted.
    for s in (1, -1):
        x0, x1 = sorted((s * 0.47, s * 0.57))
        P.box((x0, 0.66, 3.36), (x1, 1.04, 3.368), "paint", 0.0015)
        P.box((x0, 0.66, 3.368), (x0 + 0.008, 1.04, 3.42), "paint", 0.001)
        P.box((x1 - 0.008, 0.66, 3.368), (x1, 1.04, 3.42), "paint", 0.001)
        for y in (0.79, 0.89):
            P.bolt(((x0 + x1) / 2, y, 3.37), (0, 0, 1), "paint", s=0.016, h=0.006, stud=0.006)
        P.weld((x0, 0.95, 3.37), (x1, 0.95, 3.37), "paint", w=0.006, h=0.0025, n=(0, 1, 1))
    # Mounting plates welded across the back of the channel, bolted to the ends of Dead Iron's chassis rails.
    for s in (1, -1):
        x0, x1 = sorted((s * 0.335, s * 0.465))
        P.box((x0, 0.738, 3.234), (x1, 0.95, 3.25), "paint", 0.0015)
        for y in (0.79, 0.90):
            for x in (x0 + 0.03, x1 - 0.03):
                P.bolt((x, y, 3.25), (0, 0, 1), "paint", s=0.014, h=0.005, stud=0.004, washer=False)
        P.weld((x0, 0.95, 3.25), (x1, 0.95, 3.25), "paint", w=0.006, h=0.0025, n=(0, 1, 1))
    # Stand-off pads welded to the face where the bull bar's plates bolt on (its bolts stand 6 cm off the face).
    for s in (1, -1):
        x0, x1 = sorted((s * 0.615, s * 0.745))
        P.box((x0, 0.77, 3.376), (x1, 0.93, 3.43), "paint", 0.002)
        P.weld((x0, 0.93, 3.378), (x1, 0.93, 3.378), "paint", w=0.006, h=0.0025, n=(0, 1, 1))
    # Bolts along the face.
    for x in (-0.95, -0.75, 0.75, 0.95):
        P.bolt((x, 0.84, 3.37), (0, 0, 1), "paint", s=0.016, h=0.005, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Rear-view mirrors: rectangular heads (the person, 2 Dec: "make rear view mirrors rectangular again (remember
# rugged and industrial)"): a pressed steel back with flat chamfered edges, the glass in a steel rim, and two
# flat-bar arms out from the cab's A-pillar brackets, clamped to the head's top and bottom.
# ---------------------------------------------------------------------------------------------------------
def build_mirror(P, s):
    X = lambda x: s * x  # noqa: E731
    hx, hy = 1.42, 2.27
    hw, hh = 0.083, 0.21
    xa, xb = min(X(hx - hw), X(hx + hw)), max(X(hx - hw), X(hx + hw))
    # Back shell: a shallow box, its back face pressed in a step.
    P.hull([(x, hy + sy * hh, z) for x in (xa, xb) for sy in (-1, 1) for z in (1.331, 1.366)]
           + [(x, hy + sy * (hh - 0.014), 1.373) for x in (xa + 0.014, xb - 0.014) for sy in (-1, 1)], "paint_frame", 0.002)
    # Rim and glass, facing back.
    P.box((xa, hy - hh, 1.327), (xb, hy - hh + 0.007, 1.331), "chrome", 0.0005)
    P.box((xa, hy + hh - 0.007, 1.327), (xb, hy + hh, 1.331), "chrome", 0.0005)
    P.box((xa, hy - hh, 1.327), (xa + 0.007, hy + hh, 1.331), "chrome", 0.0005)
    P.box((xb - 0.007, hy - hh, 1.327), (xb, hy + hh, 1.331), "chrome", 0.0005)
    P.box((xa + 0.007, hy - hh + 0.007, 1.329), (xb - 0.007, hy + hh - 0.007, 1.331), "raw_steel", 0.0)
    # Arms: flat bar from each A-pillar bracket (cabSide's, at 2.18 / 2.48) to a clamp on the head.
    for (y, z, yh) in ((2.18, 1.32, hy - hh + 0.04), (2.48, 1.27, hy + hh - 0.04)):
        a = Vector((X(1.161), y, z))
        b = Vector((X(hx - hw), yh, 1.35))
        P.box((min(X(1.155), X(1.175)), y - 0.012, z - 0.012), (max(X(1.155), X(1.175)), y + 0.012, z + 0.012), "black_metal", 0.001)
        P.beam(a + Vector((s * 0.01, 0, 0)), b, 0.022, 0.008, "paint_frame", up=(0, 1, 0))
        P.box((min(X(hx - hw - 0.012), X(hx - hw + 0.005)), yh - 0.014, 1.338), (max(X(hx - hw - 0.012), X(hx - hw + 0.005)), yh + 0.014, 1.362), "paint_frame", 0.001)
        P.bolt((X(1.175), y, z), (s, 0, 0), "black_metal", s=0.009, h=0.004, stud=0, washer=False)
        P.bolt((X(hx - hw - 0.012), yh, 1.35), (-s, 0, 0), "raw_steel", s=0.008, h=0.003, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Rear wheel guards over the tandem: a folded top sheet with two pressed ribs, an outer lip, the front apron,
# brackets up to the bed bolted where vehicle.json has them, and the rubber mudflap clamped under a steel bar.
# ---------------------------------------------------------------------------------------------------------
def build_guard(P, s):
    X = lambda x: s * x  # noqa: E731
    x0, x1 = sorted((X(0.74), X(1.20)))
    P.box((x0, 1.40, -3.98), (x1, 1.405, -1.36), "paint", 0.0015)
    P.box((min(X(1.195), X(1.20)), 1.33, -3.98), (max(X(1.195), X(1.20)), 1.405, -1.36), "paint", 0.0012)   # outer lip
    P.box((X(0.74), 1.33, -3.98), (X(0.745), 1.405, -1.36), "paint", 0.0012)                                # inner lip
    P.box((x0, 1.12, -1.364), (x1, 1.40, -1.36), "paint", 0.0012)                  # front apron
    P.box((x0, 1.12, -1.36), (x1, 1.126, -1.33), "paint", 0.0008)
    for xc in (0.86, 1.08):
        P.hull([(X(xc) + dx, 1.405, z) for dx in (-0.025, 0.025) for z in (-3.94, -1.40)]
               + [(X(xc) + dx, 1.412, z) for dx in (-0.016, 0.016) for z in (-3.93, -1.41)], "paint", 0.0008)
    P.rivets((X(1.2005), 1.37, -3.94), (X(1.2005), 1.37, -1.40), 0.09, (s, 0, 0), "paint", r=0.0038)
    # Brackets up to the bed's underside, at the bolt points.
    for b in T.bolts(P.id):
        P.box((b.x - 0.03, 1.405, b.z - 0.03), (b.x + 0.03, 1.43, b.z + 0.03), "paint", 0.0015)
        P.bolt((b.x, 1.405, b.z), (0, -1, 0), "paint", s=0.013, h=0.005, stud=0.005)
    # Mudflap: rubber sheet, its clamp bar and bolts.
    P.box((x0, 1.05, -4.01), (x1, 1.40, -3.983), "rubber", 0.003)
    P.box((x0 + 0.01, 1.355, -4.014), (x1 - 0.01, 1.395, -4.01), "paint", 0.001)
    for x in (0.80, 0.97, 1.14):
        P.bolt((X(x), 1.375, -4.014), (0, 0, -1), "paint", s=0.011, h=0.004, stud=0, washer=False)
    P.box((x0, 1.40, -4.01), (x1, 1.43, -3.98), "rubber", 0.002)


# ---------------------------------------------------------------------------------------------------------
# Locker body behind the cab: its lid (pressed with ribs, a drip edge, the hinges along the back and the stays),
# end walls with stiffening ribs, the centre divider, frames round the side door openings (the doors are the
# fixtures'), the hasps (raw steel), rivets.
# ---------------------------------------------------------------------------------------------------------
def build_lockers():
    P = part("lockers", "lamp_red")
    # Lid with a turned-down drip edge all round, and three ribs across it.
    P.box((-1.17, 2.316, -1.57), (1.17, 2.32, -0.34), "paint", 0.0015)
    for s in (1, -1):
        P.box((min(s * 1.166, s * 1.17), 2.28, -1.57), (max(s * 1.166, s * 1.17), 2.32, -0.34), "paint", 0.001)
    P.box((-1.17, 2.28, -0.344), (1.17, 2.32, -0.34), "paint", 0.001)
    P.box((-1.17, 2.28, -1.57), (1.17, 2.32, -1.566), "paint", 0.001)
    for z in (-1.25, -0.955, -0.66):
        P.hull([(sx, 2.32, z + dz) for sx in (-1.12, 1.12) for dz in (-0.03, 0.03)] + [(sx, 2.327, z + dz) for sx in (-1.10, 1.10) for dz in (-0.018, 0.018)], "paint", 0.001)
    P.box((-1.148, 2.26, -1.546), (1.148, 2.28, -0.364), "paint", 0.0015)          # the carcass's top
    # End walls (front and back) and the divider.
    for (z0, z1) in ((-0.40, -0.36), (-1.55, -1.51)):
        P.box((-1.15, 1.472, z0), (1.15, 2.26, z1), "paint", 0.0015)
        zf = z1 if z1 > -1.0 else z0
        n = 1 if z1 > -1.0 else -1
        for x in (-0.6, 0.0, 0.6):
            P.hull([(x + dx, y, zf) for dx in (-0.03, 0.03) for y in (1.52, 2.21)] + [(x + dx, y, zf + n * 0.007) for dx in (-0.018, 0.018) for y in (1.535, 2.195)], "paint", 0.001)
        P.rivets((-1.12, 2.24, zf + n * 0.0005), (1.12, 2.24, zf + n * 0.0005), 0.09, (0, 0, n), "paint", r=0.004)
        P.rivets((-1.12, 1.50, zf + n * 0.0005), (1.12, 1.50, zf + n * 0.0005), 0.09, (0, 0, n), "paint", r=0.004)
    P.box((-0.07, 1.47, -1.548), (0.07, 2.26, -0.362), "paint", 0.0015)
    # Frames round the side door openings (folded angle), the floor's edge.
    for s in (1, -1):
        x0, x1 = sorted((s * 1.13, s * 1.145))
        frame_box(P, x0, x1, 1.472, 2.26, -1.51, -0.40, 0.03, "paint")
        P.rivets((s * 1.1455, 2.245, -1.48), (s * 1.1455, 2.245, -0.43), 0.09, (s, 0, 0), "paint", r=0.0038)
        P.rivets((s * 1.1455, 1.487, -1.48), (s * 1.1455, 1.487, -0.43), 0.09, (s, 0, 0), "paint", r=0.0038)
    for x in (-1.08, 1.08):
        P.box((x - 0.035, 2.17, -1.556), (x + 0.035, 2.23, -1.55), "paint", 0.0015)
        P.box((x - 0.027, 2.178, -1.562), (x + 0.027, 2.222, -1.556), "lamp_red", 0.003)
    # Lid hinges along the back edge (black), the stays, the hasps (raw steel) on the back wall.
    for s in (1, -1):
        x0, x1 = sorted((s * 0.785, s * 1.015))
        P.box((x0, 2.32, -1.564), (x1, 2.326, -1.40), "black_metal", 0.001)
        P.cyl(((x0 + x1) / 2, 2.31, -1.562), (1, 0, 0), 0.01, x1 - x0, "black_metal", n=10)
        P.box((x0, 2.277, -1.566), (x1, 2.30, -1.556), "black_metal", 0.001)
        P.beam((s * 0.905, 2.33, -1.42), (s * 0.905, 2.44, -1.40), 0.03, 0.006, "black_metal", up=(0, 0, 1))
        P.box((s * 0.905 - 0.018, 2.258, -1.45), (s * 0.905 + 0.018, 2.278, -1.404), "black_metal", 0.001)
        # Hasp: staple plate and swinging strap, raw steel.
        P.box((s * 0.887 - 0.065, 2.278, -1.547), (s * 0.887 + 0.065, 2.29, -1.541), "raw_steel", 0.0008)
        P.box((s * 0.887 - 0.053, 2.29, -1.547), (s * 0.887 + 0.053, 2.393, -1.541), "raw_steel", 0.0008)
        P.cyl((s * 0.887, 2.35, -1.55), (0, 0, 1), 0.012, 0.006, "raw_steel", n=10)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Snorkel: a round intake tube (real round) out of the bonnet side through a square flange, an elbow made of
# straight mitred sections, up the A pillar to a square ram-air head with a mesh face, two stand-off clamps
# bolted to the cab front.
# ---------------------------------------------------------------------------------------------------------
def build_snorkel():
    P = T.part("snorkel")
    r = 0.04
    x0, xc, zc = 0.665, 0.98, 1.47
    # Flange on the bonnet side.
    P.box((0.65, 1.424, 1.39), (0.67, 1.576, 1.55), "black_metal", 0.002)
    for (y, z) in ((1.44, 1.405), (1.56, 1.405), (1.44, 1.535), (1.56, 1.535)):
        P.bolt((0.67, y, z), (1, 0, 0), "black_metal", s=0.009, h=0.004, stud=0, washer=False)
    # Horizontal run, the mitred elbow (three straight pieces), the riser.
    P.cyl(((x0 + 0.90) / 2 + 0.005, 1.50, zc), (1, 0, 0), r, 0.90 - x0, "black_metal", n=16)
    P.cyl((0.925, 1.515, zc), Vector((1, 0.6, 0)), r, 0.07, "black_metal", n=16)
    P.cyl((0.962, 1.555, zc), Vector((0.6, 1, 0)), r, 0.07, "black_metal", n=16)
    P.cyl((xc, 1.88, zc), (0, 1, 0), r, 0.68, "black_metal", n=16)
    # Rubber joiner bands (raised rings) on the riser.
    for y in (1.62, 2.14):
        P.cyl((xc, y, zc), (0, 1, 0), r + 0.004, 0.03, "black_metal", n=16)
    # Ram-air head: a square box with chamfered edges, forward-facing mesh, rain lip.
    P.box((xc - 0.055, 2.22, zc - 0.07), (xc + 0.055, 2.375, zc + 0.08), "black_metal", 0.006)
    P.box((xc - 0.06, 2.375, zc - 0.095), (xc + 0.06, 2.39, zc + 0.11), "black_metal", 0.003)
    P.box((xc - 0.06, 2.39, zc - 0.07), (xc + 0.06, 2.425, zc + 0.06), "black_metal", 0.004)
    P.mesh_grid(xc - 0.045, xc + 0.045, 2.235, 2.365, zc + 0.08, 0.014, 0.0025, "black_metal", depth=0.002)
    # Stand-off clamps to the cab front (z 1.39), at the bolt points.
    for y in (1.95, 2.12):
        P.tube((xc, y, zc), (0, 1, 0), r + 0.01, r, 0.025, "black_metal", n=16)
        P.box((xc - 0.012, y - 0.012, 1.39), (xc + 0.012, y + 0.012, zc - r - 0.006), "black_metal", 0.001)
        P.box((xc - 0.025, y - 0.025, 1.39), (xc + 0.025, y + 0.025, 1.396), "black_metal", 0.001)
        P.bolt((xc, y, 1.396), (0, 0, 1), "black_metal", s=0.009, h=0.004, stud=0, washer=False)
    for b in T.bolts("snorkel"):
        P.bolt((b.x, b.y, b.z), (1, 0, 0), "black_metal", s=0.009, h=0.004, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Cab shell (the tub that stays on): the bulkhead under the screen with its stiffener, the dash top with a
# crash roll in flat facets, the engine cover in the cab (a bolted box) and the gearbox tunnel. The crane's
# A-frame, the battery box, the steps and the rear lamp boxes Dead Iron also drew in it are carried over.
# ---------------------------------------------------------------------------------------------------------
def build_shell():
    P = T.part("shell")
    # Bulkhead: Dead Iron's plate (front face of the cab under the screen), its two vertical stiffeners inside.
    P.box((-1.098, 1.12, 1.386), (1.098, 2.05, 1.39), "paint", 0.0015)
    P.box((-1.098, 1.12, 1.35), (1.098, 2.05, 1.354), "paint", 0.0012)
    for x in (-1.094, 1.094):
        P.box((min(x, x + (0.004 if x < 0 else -0.004)), 1.12, 1.35), (max(x, x + (0.004 if x < 0 else -0.004)), 2.05, 1.39), "paint", 0.001)
    P.box((-1.098, 1.12, 1.35), (1.098, 1.124, 1.39), "paint", 0.001)
    for x in (-0.62, 0.62):
        P.hull([(x + dx, y, 1.35) for dx in (-0.025, 0.025) for y in (1.20, 1.98)] + [(x + dx, y, 1.342) for dx in (-0.015, 0.015) for y in (1.215, 1.965)], "paint", 0.001)
    P.rivets((-1.05, 2.03, 1.3905), (1.05, 2.03, 1.3905), 0.09, (0, 0, 1), "paint", r=0.0038)
    # Dash top: a shelf with a crash roll of flat facets along its edge.
    P.box((-1.065, 2.01, 1.26), (1.065, 2.05, 1.35), "paint", 0.0015)
    P.hull([(sx, y, z) for sx in (-1.065, 1.065) for (y, z) in ((2.01, 1.24), (2.05, 1.24), (2.025, 1.26), (2.05, 1.26), (2.0, 1.26))], "paint", 0.004)
    # Engine cover in the cab: a bolted box with its lid flange and two lifting handles.
    P.box((-0.27, 1.15, 0.93), (0.25, 1.45, 1.35), "paint", 0.004)
    P.box((-0.28, 1.44, 0.92), (0.26, 1.45, 1.35), "paint", 0.0015)
    for (x, z) in ((-0.25, 0.95), (0.23, 0.95), (-0.25, 1.32), (0.23, 1.32), (-0.01, 0.95)):
        P.bolt((x, 1.45, z), (0, 1, 0), "paint", s=0.010, h=0.004, stud=0, washer=False)
    for x in (-0.15, 0.13):
        P.cyl((x, 1.47, 1.14), (0, 0, 1), 0.007, 0.12, "paint", n=8)
        for z in (1.08, 1.20):
            P.box((x - 0.008, 1.45, z - 0.008), (x + 0.008, 1.47, z + 0.008), "paint", 0.0006)
    # Gearbox tunnel: a folded cover (sloped sides) bolted down.
    P.hull([(x, 1.15, z) for x in (-0.31, 0.27) for z in (0.07, 0.93)] + [(x, 1.25, z) for x in (-0.27, 0.23) for z in (0.07, 0.93)], "paint", 0.003)
    for (x, z) in ((-0.29, 0.10), (0.25, 0.10), (-0.29, 0.90), (0.25, 0.90)):
        P.bolt((x, 1.16, z), (0, 1, 0), "paint", s=0.010, h=0.004, stud=0, washer=False)
    ob = P.build()
    # Carried over: everything of Dead Iron's that is not the cab front, dash or tunnels.
    old = T.import_old("shell")

    def keep(tag, pts):
        zs = [p.z for p in pts]
        ys = [p.y for p in pts]
        return not (min(zs) > 0.0 and max(zs) < 1.40 and min(ys) > 1.10 and max(ys) < 2.06)
    T.drop_pieces(old, "shell", keep)
    return kv.join([ob, old])


# ---------------------------------------------------------------------------------------------------------
# Seats and floor, built into the rebuilt `fixed` (Dead Iron drew them there): steel tube frames on pressed
# pedestals, canvas cushions and backs in flat pleated panels (flat pleats with chamfered welts, no curves),
# at Dead Iron's heights (cushion top 1.645 m) so the seating is unchanged. The cab floor is now chequer plate.
# The rest of `fixed` (frame, bed, crane, dash panel, exhaust) is carried over for round 2.
# ---------------------------------------------------------------------------------------------------------
def seat(P, x0, x1, z0, z1, ytop, back_z0, back_z1, back_top):
    P.box((x0, ytop - 0.11, z0), (x1, ytop - 0.016, z1), "canvas", 0.008)
    n = 4
    w = (z1 - z0 - 0.02) / n
    for k in range(n):
        za = z0 + 0.01 + k * w
        P.hull([(x0 + 0.012, ytop - 0.018, za + 0.004), (x1 - 0.012, ytop - 0.018, za + 0.004), (x0 + 0.012, ytop - 0.018, za + w - 0.004), (x1 - 0.012, ytop - 0.018, za + w - 0.004),
                (x0 + 0.02, ytop, za + 0.012), (x1 - 0.02, ytop, za + 0.012), (x0 + 0.02, ytop, za + w - 0.012), (x1 - 0.02, ytop, za + w - 0.012)], "canvas", 0.002)
    yb = ytop + 0.002
    P.box((x0, yb, back_z0), (x1, back_top, back_z0 + 0.10), "canvas", 0.008)
    nb = 4
    h = (back_top - yb - 0.04) / nb
    for k in range(nb):
        ya = yb + 0.02 + k * h
        zf = back_z0 + 0.10
        P.hull([(x0 + 0.012, ya + 0.004, zf), (x1 - 0.012, ya + 0.004, zf), (x0 + 0.012, ya + h - 0.004, zf), (x1 - 0.012, ya + h - 0.004, zf),
                (x0 + 0.02, ya + 0.012, zf + 0.014), (x1 - 0.02, ya + 0.012, zf + 0.014), (x0 + 0.02, ya + h - 0.012, zf + 0.014), (x1 - 0.02, ya + h - 0.012, zf + 0.014)], "canvas", 0.002)
    # Frame: tube legs (real tube) down to the floor, a pan under the cushion, the back's tube frame.
    P.box((x0 + 0.01, ytop - 0.14, z0 + 0.01), (x1 - 0.01, ytop - 0.11, z1 - 0.01), "paint_frame", 0.002)
    for x in (x0 + 0.04, x1 - 0.04):
        for z in (z0 + 0.05, z1 - 0.05):
            P.cyl((x, (1.15 + ytop - 0.14) / 2, z), (0, 1, 0), 0.014, ytop - 0.14 - 1.15, "paint_frame", n=10)
            P.box((x - 0.03, 1.15, z - 0.03), (x + 0.03, 1.156, z + 0.03), "paint_frame", 0.001)
            P.bolt((x, 1.156, z), (0, 1, 0), "paint_frame", s=0.010, h=0.004, stud=0, washer=False)
    for x in (x0 + 0.015, x1 - 0.015):
        P.cyl((x, (ytop - 0.12 + back_top) / 2, back_z0 - 0.012), (0, 1, 0), 0.012, back_top - ytop + 0.12, "paint_frame", n=10)
    P.cyl(((x0 + x1) / 2, back_top - 0.02, back_z0 - 0.012), (1, 0, 0), 0.012, x1 - x0 - 0.02, "paint_frame", n=10)
    for x in (x0 + 0.015, x1 - 0.015):    # the back's frame bolted to the cushion pan by flat-bar stays
        P.box((x - 0.012, ytop - 0.135, back_z0 - 0.024), (x + 0.012, ytop - 0.115, z0 + 0.04), "paint_frame", 0.001)
        P.bolt((x, ytop - 0.115, z0 + 0.025), (0, 1, 0), "paint_frame", s=0.010, h=0.004, stud=0, washer=False)


def build_fixed_extra(P):
    build_steps(P)
    build_winch(P)
    build_tail_lamps(P)
    for (x0, x1) in ((0.25, 0.75), (-0.83, -0.33)):
        seat(P, x0, x1, 0.09, 0.56, 1.645, -0.056, 0.044, 2.213)
    # Chequer-plate floor over Dead Iron's floor plate (cab, from the back wall to the bulkhead).
    P.box((-1.08, 1.11, -0.12), (1.08, 1.15, 1.37), "paint", 0.002)
    for i in range(22):
        for j in range(15):
            x = -1.02 + i * 0.097
            z = -0.07 + j * 0.097 + (0.048 if i % 2 else 0.0)
            if z > 1.33:
                continue
            if -0.32 < x < 0.28 and z > 0.05:
                continue    # (under the tunnel and the engine cover)
            d = (0.022, 0.006) if (i + j) % 2 == 0 else (0.006, 0.022)
            P.hull([(x + sx * d[0], 1.15, z + sz * d[1]) for sx in (-1, 1) for sz in (-1, 1)]
                   + [(x + sx * d[0] * 0.7, 1.1535, z + sz * d[1] * 0.7) for sx in (-1, 1) for sz in (-1, 1)], "paint", 0.0)


def carry_fixed():
    """Dead Iron's `fixed` without its flat seats, their frames and its plain cab floor (rebuilt here)."""
    ob = T.import_old("fixed")

    def keep(tag, pts):
        xs = [p.x for p in pts]
        ys = [p.y for p in pts]
        zs = [p.z for p in pts]
        box = (min(xs), max(xs), min(ys), max(ys), min(zs), max(zs))
        if tag == "canvas":
            return False
        if tag == "paint_frame" and box[2] >= 1.14 and box[3] <= 2.22 and box[4] >= -0.04 and box[5] <= 0.56 and (box[1] < -0.3 or box[0] > 0.2):
            return False      # the seats' legs, pans and back frames
        if tag == "paint" and abs(box[0] + 1.08) < 0.002 and abs(box[3] - 1.15) < 0.002 and abs(box[5] - 1.37) < 0.002:
            return False      # the cab floor plate
        if tag == "paint" and ((abs(abs(box[0] + box[1]) - 2.51) < 0.01 and abs(box[3] - 0.755) < 0.002) or (abs(abs(box[0] + box[1]) - 2.60) < 0.01 and abs(box[3] - 0.43) < 0.002)):
            return False      # the two step treads each side
        if tag in ("lamp_red", "lamp_amber") and box[5] < -4.0:
            return False      # the tail and indicator lenses (rebuilt as lamps)
        if tag == "paint_engine" and abs(box[2] - 1.51) < 0.002 and abs(box[3] - 1.91) < 0.002 and abs(box[4] + 2.25) < 0.002:
            return False      # the winch drum
        return True
    T.drop_pieces(ob, "fixed", keep)
    return ob


def part(pid, *extra):
    """The old part's Part with extra surfaces it now uses (rubber seals, bright steel trim, marker lamps); the
    finishing step gives each extra surface the truck's own entry for that tag (finish_vehicle.add_surfaces)."""
    tags = T.tags(pid)
    return kv.Part(pid, T.pivot(pid), tags + [t for t in extra if t not in tags])


def pair(left, right, fn, *extra):
    out = []
    for pid, s in ((left, 1.0), (right, -1.0)):
        P = part(pid, *extra)
        fn(P, s)
        out.append(P)
    return out


def seal(P, x0, x1, y0, y1, z0, z1, w, tag="rubber", bevel=0.002):
    """A rubber seal round an opening (in the plane thin along whichever of x/z is thinnest)."""
    if abs(x1 - x0) < abs(z1 - z0):
        frame_box(P, x0, x1, y0, y1, z0, z1, w, tag, bevel)
    else:
        P.box((x0, y0, z0), (x1, y0 + w, z1), tag, bevel)
        P.box((x0, y1 - w, z0), (x1, y1, z1), tag, bevel)
        P.box((x0, y0 + w, z0), (x0 + w, y1 - w, z1), tag, bevel)
        P.box((x1 - w, y0 + w, z0), (x1, y1 - w, z1), tag, bevel)


def roof_mounts():
    """Where the roof kit bolts down: every roof upgrade's bolts stand at 2.80 m (the roof's fitting point),
    8 cm over the roof's skin, so the roof carries a welded mounting boss under each (they hung in the air)."""
    out = []
    for p in T.v["parts"]:
        if p["id"].startswith("upg_") and p["bounds"]["min"][1] > 2.79:
            for b in T.bolts(p["id"]):
                out.append((p["id"], b, p["bounds"]["min"][1] - 0.0005))
    return out


def roof_y(z):
    """The roof's top skin at z (flat 2.72 between its chamfers)."""
    if z > 1.23:
        return 2.72 - (z - 1.23) * 0.035 / 0.13
    if z < -0.06:
        return 2.72 - (-0.06 - z) * 0.035 / 0.11
    return 2.72


def build_wheel(P, s):
    """A wheel on its own pivot (the hub's centre): a round tyre (96 facets, smooth) with a military cross-country
    tread of staggered angled lugs that wrap over the shoulders, a sidewall rib and rim guard, on a pressed steel
    disc wheel: barrel, rolled flanges, a dished disc with five hand holes, the hub with its cap and centre nut,
    the four wheel studs where the wheel nuts go (the game draws the nuts), the brass valve."""
    c = Vector(T.pivot(P.id))
    ax = Vector((s, 0, 0))

    def W(r, t, a):
        return c + Vector((s * a, r * math.cos(t), r * math.sin(t)))
    # Tyre carcass: a turned profile, the shoulders rounded.
    prof = [(0.305, 0.170), (0.345, 0.176), (0.40, 0.182), (0.47, 0.185), (0.53, 0.181), (0.562, 0.172), (0.582, 0.156),
            (0.591, 0.134), (0.595, 0.10), (0.597, 0.05), (0.597, -0.05), (0.595, -0.10), (0.591, -0.134), (0.582, -0.156),
            (0.562, -0.172), (0.53, -0.181), (0.47, -0.185), (0.40, -0.182), (0.345, -0.176), (0.305, -0.170)]
    P.sweep_ring(c, ax, prof, "rubber", n=96)
    # Tread: 36 lugs a side, staggered, swept back from the centre to the shoulder, wrapping down it: the NDT
    # chevrons' points face the front on top of the tyre, on both sides (t runs forward over the top, so the
    # shoulder end is at t0 - 0.07; it was + 0.07, every tyre's points to the back, 20 Dec 2026).
    n = 36
    for k in (1, -1):
        for i in range(n):
            t0 = 2 * math.pi * (i + (0.5 if k < 0 else 0.0)) / n
            w = 0.05
            ts, tc = t0 - 0.07, t0
            pts = []
            for (t, a, rb, rt) in ((tc, -k * 0.012, 0.592, 0.612), (ts, k * 0.150, 0.586, 0.607)):
                for dt in (-w / 2, w / 2):
                    pts += [W(rb, t + dt, a), W(rt, t + dt * 0.85, a)]
            P.hull(pts, "rubber", 0.003)
            pts = []
            for (a, rb, rt) in ((k * 0.150, 0.586, 0.607), (k * 0.176, 0.556, 0.585), (k * 0.186, 0.50, 0.52)):
                for dt in (-w / 2, w / 2):
                    pts += [W(rb, ts + dt, a - k * 0.004), W(rt, ts + dt * 0.85, a)]
            P.hull(pts[:8], "rubber", 0.003)
            P.hull(pts[4:], "rubber", 0.002)
    # Sidewall rib and rim guard (outboard and inboard).
    for k in (1, -1):
        P.sweep_ring(c, ax, [(0.49, k * 0.183), (0.505, k * 0.183), (0.505, k * 0.190), (0.49, k * 0.190)], "rubber", n=96)
        P.sweep_ring(c, ax, [(0.33, k * 0.176), (0.36, k * 0.178), (0.36, k * 0.184), (0.33, k * 0.182)], "rubber", n=72)
    # Rim: barrel, rolled flanges both sides.
    P.tube(c, ax, 0.306, 0.294, 0.34, "paint", n=48)
    for k in (1, -1):
        P.sweep_ring(c, ax, [(0.294, k * 0.150), (0.318, k * 0.156), (0.336, k * 0.166), (0.338, k * 0.174), (0.330, k * 0.180), (0.312, k * 0.176), (0.294, k * 0.168)], "paint", n=48)
    # Lock ring on the outboard flange (a split ring: a gap at the bottom, its two lever notches).
    m = 48
    for i in range(m):
        if i in (0, m - 1):
            continue
        t0, t1 = 2 * math.pi * i / m - math.pi / 2, 2 * math.pi * (i + 1) / m - math.pi / 2
        P.hull([W(r, t, a) for r in (0.296, 0.312) for t in (t0, t1) for a in (0.158, 0.168)], "paint", 0.0)
    # Disc: flat outer band welded in the barrel, the dished middle with five hand holes, the flat hub face.
    P.sweep_ring(c, ax, [(0.250, 0.055), (0.296, 0.055), (0.296, 0.067), (0.250, 0.067)], "paint", n=48)
    P.sweep_ring(c, ax, [(0.112, 0.099), (0.180, 0.099), (0.180, 0.111), (0.112, 0.111)], "paint", n=48)
    m, holes = 60, 5
    for i in range(m):
        t0, t1 = 2 * math.pi * i / m, 2 * math.pi * (i + 1) / m
        f = (i + 0.5) / m * holes % 1.0
        hole = 0.25 < f < 0.75
        if hole:
            # the hole's rolled lip only (inner and outer edges)
            P.hull([W(r, t, a) for t in (t0, t1) for (r, a) in ((0.180, 0.099), (0.180, 0.111), (0.188, 0.095), (0.188, 0.107))], "paint", 0.0)
            P.hull([W(r, t, a) for t in (t0, t1) for (r, a) in ((0.242, 0.059), (0.242, 0.071), (0.250, 0.055), (0.250, 0.067))], "paint", 0.0)
        else:
            P.hull([W(r, t, a) for t in (t0, t1) for (r, a) in ((0.180, 0.099), (0.180, 0.111), (0.250, 0.055), (0.250, 0.067))], "paint", 0.0)
    for k in range(holes):     # the holes' side lips
        for e in (0.25, 0.75):
            t = 2 * math.pi * (k + e) / holes
            P.hull([W(r, t + dt, a) for dt in (-0.012, 0.012) for (r, a) in ((0.180, 0.105), (0.250, 0.061), (0.180, 0.095), (0.250, 0.051))], "paint", 0.0)
    # Weld beads where the disc meets the barrel (short runs).
    for k in range(12):
        t = 2 * math.pi * (k + 0.25) / 12
        P.weld(W(0.293, t, 0.067), W(0.293, t + 0.25, 0.067), "paint", w=0.006, h=0.0025, n=(s, 0, 0))
    # Hub: the boss behind the face, the cap and its centre nut, a grease nipple.
    P.cyl(W(0, 0, 0.088), ax, 0.112, 0.046, "paint", n=32, bevel=0.002)
    P.cyl(W(0, 0, 0.111), ax, 0.075, 0.03, "paint", n=24, bevel=0.003, centred=False)
    P.cyl(W(0, 0, 0.141), ax, 0.075, 0.006, "paint", n=24, bevel=0.0015, r2=0.068, centred=False)
    P.bolt(W(0, 0, 0.147), ax, "raw_steel", s=0.046, h=0.016, washer=False, stud=0.012)
    P.cyl(W(0.03, 0.8, 0.147), ax, 0.004, 0.012, "brass", n=8, centred=False)
    # Wheel studs at the bolt points (the game puts the 30 mm wheel nuts on them).
    for b in T.bolts(P.id):
        P.cyl(Vector((b.x, b.y, b.z)), ax, 0.011, 0.042, "raw_steel", n=12, centred=False)
        P.cyl(Vector((b.x, b.y, b.z)) + ax * 0.042, ax, 0.011, 0.003, "raw_steel", n=12, r2=0.008, centred=False)
    # Valve: brass stem out through the disc's flat band, with its cap.
    P.cyl(W(0.272, math.pi / 2 + 0.3, 0.067), ax, 0.005, 0.03, "brass", n=8, centred=False)
    P.cyl(W(0.272, math.pi / 2 + 0.3, 0.097), ax, 0.0065, 0.012, "brass", n=8, centred=False)
    # Inboard: the hub's barrel (dark) back through the disc onto Dead Iron's brake drum spigot (the wheel sits
    # on it), stepped down where it enters the drum.
    P.sweep_ring(c, ax, [(0.085, -0.157), (0.112, -0.157), (0.112, -0.05), (0.15, -0.05), (0.15, 0.07), (0.085, 0.07)], "black_metal", n=24)


def build_roof_rack():
    """The roof rack (upgrade): a box-section frame raised well clear of the roof on four legs, each leg a
    foot plate bolted to the roof's mounting boss (the bolt points), a gusset and a U-bolt clamp round the
    frame; timber slats across it, and upright posts at the corners and sides to strap a load to, each with
    a lashing eye."""
    P = part("upg_roofRack", "raw_steel")
    y0, y1 = 2.905, 2.935          # the frame's tube
    xa, za, zb = 0.42, 0.02, 1.0
    w = 0.03
    for x in (-xa + w / 2, xa - w / 2):
        P.box((x - w / 2, y0, za), (x + w / 2, y1, zb), "black_metal", 0.002)
    for z in (za + w / 2, zb - w / 2):
        P.box((-xa + w, y0, z - w / 2), (xa - w, y1, z + w / 2), "black_metal", 0.002)
        for x in (-xa + w, xa - w):
            P.weld((x, y1, z - w / 2), (x, y1, z + w / 2), "black_metal", w=0.005, h=0.002)
    # Slats (timber) on cross bearers.
    for z in (0.265, 0.51, 0.755):
        P.box((-xa + w, y0 - 0.002, z - 0.012), (xa - w, y0 + 0.012, z + 0.012), "black_metal", 0.0015)
        P.box((-xa + w + 0.005, y0 + 0.012, z - 0.03), (xa - w - 0.005, y0 + 0.032, z + 0.03), "paint_trim", 0.003)
        for x in (-0.3, 0.3):
            P.bolt((x, y0 + 0.032, z), (0, 1, 0), "raw_steel", s=0.008, h=0.003, stud=0, washer=False)
    # Upright posts with lashing eyes.
    for x in (-xa + w / 2, xa - w / 2):
        for z in (za + w / 2, 0.51, zb - w / 2):
            P.box((x - 0.011, y1, z - 0.011), (x + 0.011, 3.05, z + 0.011), "black_metal", 0.0015)
            P.tube((x, 3.05, z), (1, 0, 0), 0.02, 0.011, 0.012, "raw_steel", n=12)
            P.weld((x - 0.011, y1, z - 0.012), (x + 0.011, y1, z - 0.012), "black_metal", w=0.004, h=0.0015)
    # Legs at the bolt points.
    for b in T.bolts("upg_roofRack"):
        P.box((b.x - 0.035, 2.8022, b.z - 0.035), (b.x + 0.035, 2.8082, b.z + 0.035), "black_metal", 0.001)
        P.box((b.x - 0.012, 2.808, b.z - 0.012), (b.x + 0.012, y0, b.z + 0.012), "black_metal", 0.0015)
        sx = 1 if b.x > 0 else -1
        P.hull([(b.x - sx * 0.012, 2.808, b.z + dz) for dz in (-0.004, 0.004)] + [(b.x - sx * 0.05, 2.808, b.z + dz) for dz in (-0.004, 0.004)]
               + [(b.x - sx * 0.012, 2.86, b.z + dz) for dz in (-0.004, 0.004)], "black_metal", 0.001)
        for dx in (-0.024, 0.024):
            for dz in (-0.024, 0.024):
                P.bolt((b.x + dx, 2.8082, b.z + dz), (0, 1, 0), "raw_steel", s=0.010, h=0.004, stud=0.004, washer=True)
        # U-bolt clamp round the frame tube above the leg.
        xc = xa - w / 2 if b.x > 0 else -xa + w / 2
        for dz in (-0.022, 0.022):
            P.box((xc - 0.024, y1, b.z + dz - 0.004), (xc + 0.024, y1 + 0.008, b.z + dz + 0.004), "raw_steel", 0.001)
            for dx in (-0.021, 0.021):
                P.cyl((xc + dx, (y0 + y1) / 2 - 0.004, b.z + dz), (0, 1, 0), 0.004, 0.05, "raw_steel", n=8)
                P.bolt((xc + dx, y1 + 0.008, b.z + dz), (0, 1, 0), "raw_steel", s=0.008, h=0.004, stud=0.004, washer=False)
        P.box((xc - 0.024, y0 - 0.008, b.z - 0.03), (xc + 0.024, y0, b.z + 0.03), "black_metal", 0.001)
    return [P]


def grip_tread(P, x0, x1, y, z0, z1, tag="paint"):
    """A step tread in perforated grip strut: a 3 mm plate, its edges turned down, and rows of raised
    serrated diamonds (each with its dark punched hole)."""
    P.box((x0, y - 0.003, z0), (x1, y, z1), tag, 0.0012)
    for (a, b) in (((x0, y - 0.03, z0), (x1, y, z0 + 0.003)), ((x0, y - 0.03, z1 - 0.003), (x1, y, z1))):
        P.box(a, b, tag, 0.001)
    P.box((x0, y - 0.03, z0), (x0 + 0.003, y, z1), tag, 0.001)
    P.box((x1 - 0.003, y - 0.03, z0), (x1, y, z1), tag, 0.001)
    nx, nz = max(1, int((x1 - x0) / 0.032)), max(1, int((z1 - z0) / 0.032))
    for i in range(nx):
        for j in range(nz):
            x = x0 + (i + 0.5) * (x1 - x0) / nx
            z = z0 + (j + 0.5) * (z1 - z0) / nz + (0.008 if i % 2 else -0.008)
            if not (z0 + 0.012 < z < z1 - 0.012):
                continue
            d = 0.011
            P.hull([(x + d, y, z), (x - d, y, z), (x, y, z + d), (x, y, z - d),
                    (x + d * 0.55, y + 0.004, z), (x - d * 0.55, y + 0.004, z), (x, y + 0.004, z + d * 0.55), (x, y + 0.004, z - d * 0.55)], tag, 0.0)
            P.box((x - 0.003, y + 0.0035, z - 0.003), (x + 0.003, y + 0.0042, z + 0.003), "black_metal", 0.0)


def build_steps(P):
    """The cab steps on both sides (Dead Iron's two treads on their hangers): the treads in grip strut."""
    for s in (1, -1):
        x0, x1 = sorted((s * 1.11, s * 1.40))
        grip_tread(P, x0, x1, 0.755, 0.18, 1.02)
        x0, x1 = sorted((s * 1.22, s * 1.38))
        grip_tread(P, x0, x1, 0.43, 0.40, 0.80)


def build_winch(P):
    """The crane's winch: a drum (barrel and flanges with lightening holes) on a shaft in bolted bearing
    blocks on Dead Iron's side plates, the wire rope coiled on it in layers (the outer layer's wraps each
    modelled, a part-wound top layer leading off to the jib's sheave), the spur gear and pinion on one side
    and the band brake on the other."""
    c = Vector((0.0, 1.71, -2.05))
    ax = Vector((1, 0, 0))
    # Barrel, the coiled rope's inner layers (a solid core), flanges.
    P.cyl(c, ax, 0.09, 0.58, "paint_engine", n=32)
    P.cyl(c, ax, 0.170, 0.56, "black_metal", n=48, bevel=0.0)
    for x in (-0.29, 0.29):
        P.cyl(c + Vector((x, 0, 0)), ax, 0.205, 0.02, "paint_engine", n=48, bevel=0.002)
        P.cyl(c + Vector((x, 0, 0)), ax, 0.11, 0.032, "paint_engine", n=32, bevel=0.002)
        for k in range(6):
            t = 2 * math.pi * (k + 0.5) / 6
            P.cyl(c + Vector((x + (0.0105 if x > 0 else -0.0105), 0.15 * math.cos(t), 0.15 * math.sin(t))), ax, 0.022, 0.002, "black_metal", n=12)
        for k in range(12):
            t = 2 * math.pi * k / 12
            P.bolt(c + Vector((x + (0.016 if x > 0 else -0.016), 0.095 * math.cos(t), 0.095 * math.sin(t))), Vector((1 if x > 0 else -1, 0, 0)), "paint_engine", s=0.009, h=0.003, stud=0, washer=False)
    # Outer layer: each wrap of 15 mm rope, slightly helical (a tilted ring), and a part-wound top layer.
    rw = 0.0075
    prof = [(0.177 + rw * math.cos(2 * math.pi * k / 6), rw * math.sin(2 * math.pi * k / 6)) for k in range(6)]
    nwr = int(0.56 / (2 * rw))
    for i in range(nwr):
        x = -0.28 + rw + i * 2 * rw
        P.sweep_ring(c + Vector((x, 0, 0)), Vector((1, 0.012, 0)), prof, "black_metal", n=32)
    prof2 = [(0.177 + 2 * rw * 0.87 + rw * math.cos(2 * math.pi * k / 6), rw * math.sin(2 * math.pi * k / 6)) for k in range(6)]
    for i in range(int(nwr * 0.45)):
        x = -0.012 - i * 2 * rw
        P.sweep_ring(c + Vector((x, 0, 0)), Vector((1, -0.012, 0)), prof2, "black_metal", n=32)
    # Shaft and bearing blocks on the side plates (x 0.31..0.35), bolted.
    P.cyl(c, ax, 0.03, 0.82, "raw_steel", n=16)
    for x in (0.35, -0.35):
        sx = 1 if x > 0 else -1
        P.box((x if sx > 0 else x - 0.03, c.y - 0.06, c.z - 0.07), (x + 0.03 if sx > 0 else x, c.y + 0.06, c.z + 0.07), "paint_frame", 0.003)
        for dy in (-0.04, 0.04):
            for dz in (-0.05, 0.05):
                P.bolt((x + sx * 0.03, c.y + dy, c.z + dz), (sx, 0, 0), "raw_steel", s=0.012, h=0.005, stud=0.004)
    # Spur gear (36 teeth) outside the right plate, and the pinion it runs from, on its own bearing.
    g = c + Vector((-0.40, 0, 0))
    P.cyl(g, ax, 0.155, 0.03, "paint_engine", n=36, bevel=0.0015)
    for k in range(36):
        t = 2 * math.pi * k / 36
        d = Vector((0, math.cos(t), math.sin(t)))
        e = Vector((0, -math.sin(t), math.cos(t)))
        P.hull([g + Vector((dx, 0, 0)) + d * r + e * ww for dx in (-0.015, 0.015) for (r, ww) in ((0.150, -0.011), (0.150, 0.011), (0.172, -0.005), (0.172, 0.005))], "paint_engine", 0.0)
    P.cyl(g, ax, 0.05, 0.05, "paint_engine", n=16)
    pn = c + Vector((-0.40, -0.05, 0.215))
    P.cyl(pn, ax, 0.05, 0.03, "paint_engine", n=12)
    for k in range(12):
        t = 2 * math.pi * k / 12
        d = Vector((0, math.cos(t), math.sin(t)))
        e = Vector((0, -math.sin(t), math.cos(t)))
        P.hull([pn + Vector((dx, 0, 0)) + d * r + e * ww for dx in (-0.015, 0.015) for (r, ww) in ((0.046, -0.009), (0.046, 0.009), (0.064, -0.004), (0.064, 0.004))], "paint_engine", 0.0)
    P.cyl(pn + Vector((0.03, 0, 0)), ax, 0.018, 0.06, "raw_steel", n=12)
    P.box((-0.37, pn.y - 0.04, pn.z - 0.05), (-0.35, pn.y + 0.04, pn.z + 0.05), "paint_frame", 0.002)
    # Band brake on the left: drum, the band round it (black), its anchor and lever.
    bd = c + Vector((0.40, 0, 0))
    P.cyl(bd, ax, 0.12, 0.05, "raw_steel", n=32, bevel=0.002)
    P.tube(bd, ax, 0.128, 0.121, 0.045, "black_metal", n=32)
    P.box((0.375, bd.y - 0.16, bd.z - 0.02), (0.425, bd.y - 0.125, bd.z + 0.02), "paint_frame", 0.002)
    P.beam((0.40, bd.y - 0.14, bd.z), (0.40, bd.y - 0.22, bd.z + 0.25), 0.02, 0.012, "paint_frame", up=(1, 0, 0))
    P.cyl((0.40, bd.y - 0.22, bd.z + 0.25), (1, 0, 0), 0.014, 0.04, "black_metal", n=10)


def build_tail_lamps(P):
    """Tail and indicator lamps on Dead Iron's lamp boxes at the back: round lamps (a real round thing), each a
    rubber housing, a chrome bezel ring with its screws, and a lens with moulded rings; the stop/tail red, the
    indicator amber."""
    ax = Vector((0, 0, -1))
    for s in (1, -1):
        for (x, y, r, tag) in ((s * 1.0, 0.96, 0.048, "lamp_red"), (s * 0.90, 0.96, 0.038, "lamp_amber")):
            c = Vector((x, y, -4.03))
            P.cyl(c, ax, r + 0.012, 0.012, "rubber", n=48, centred=False, bevel=0.002)
            P.cyl(c + ax * 0.012, ax, r, 0.006, tag, n=48, centred=False, bevel=0.001)
            for k in (0.35, 0.7):
                P.tube(c + ax * 0.0185, ax, r * k + 0.003, r * k, 0.002, tag, n=32)
            P.sweep_ring(c, ax, [(r - 0.002, 0.010), (r + 0.010, 0.010), (r + 0.010, 0.016), (r + 0.004, 0.020), (r - 0.002, 0.019)], "chrome", n=64)
            for k in range(3):
                t = 2 * math.pi * (k + 0.25) / 3
                P.bolt(c + Vector((math.cos(t) * (r + 0.006), math.sin(t) * (r + 0.006), -0.017)), ax, "chrome", s=0.005, h=0.002, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Round 2: nothing hangs in the air. The add-ons the kit has (kit_upgrades) are built with it; the other add-ons
# and the engine bay and running gear pieces keep their refined old shape (kit_refine). Each then gets the stays
# find_brackets.py found for it (surveyor_brackets.json: from each loose piece to the nearest of the truck): a
# spacer boss where the gap is small, a round stay with a hex flange at each end, or, for the add-ons Dead Iron
# hangs behind the bed, a box-section arm with a bolted plate at each end.
# ---------------------------------------------------------------------------------------------------------
BRACKETS_FILE = os.path.join(HERE, "surveyor_brackets.json")
BRACKETS = json.load(open(BRACKETS_FILE)) if os.path.exists(BRACKETS_FILE) else {}
BUMPER_TOP, BULLBAR_FACE = 0.962, 3.43


def stays(P):
    tag = ku.pick(P, "paint_frame", "black_metal", "raw_steel", "paint")
    for a, b in BRACKETS.get(P.id, []):
        a, b = Vector(a), Vector(b)
        L = (b - a).length
        if L < 1e-4:
            continue
        u = (b - a) / L
        if L < 0.035:
            P.cyl((a + b) / 2, u, 0.012, L + 0.01, tag, n=12)
        elif L < 0.16:
            P.cyl((a + b) / 2, u, 0.011, L + 0.008, tag, n=12)
            for (q, d) in ((a, u), (b, -u)):
                P.cyl(q - d * 0.003, d, 0.024, 0.009, tag, n=6, centred=False)
        else:
            up = Vector((0, 1, 0)) if abs(u.y) < 0.9 else Vector((1, 0, 0))
            P.beam(a - u * 0.004, b + u * 0.004, 0.05, 0.05, tag, up=up)
            for (q, d) in ((a, u), (b, -u)):
                P.cyl(q - d * 0.004, d, 0.055, 0.010, tag, n=4, centred=False)


def _box(pid):
    b = T.parts[pid]["bounds"]
    return b["min"], b["max"]


KIT = {
    "upg_floodLamps": lambda P, lo, hi: ku.front_lamps(P, lo, hi, BUMPER_TOP, 3.31, n=2),
    "upg_spotLamps": lambda P, lo, hi: ku.front_lamps(P, lo, hi, BUMPER_TOP, 3.31, n=2),
    "upg_airHorns": lambda P, lo, hi: (ku.air_horns(P, lo, hi, lo[1] + 0.004),
                                       P.box((lo[0] + 0.01, lo[1], lo[2] + 0.02), (hi[0] - 0.01, lo[1] + 0.004, hi[2] - 0.02), "paint_frame", 0.001)),
    "upg_bullbar": lambda P, lo, hi: ku.bullbar(P, lo, hi, BULLBAR_FACE, [tuple(b) for b in T.bolts("upg_bullbar")]),
}
KIT_TAGS = {"upg_floodLamps": ("chrome",), "upg_spotLamps": ("chrome",), "upg_airHorns": ("chrome",)}
ROUND2 = list(KIT) + [
    "upg_cableLong", "upg_ropeSynthetic", "upg_winchElectric", "upg_winchHeavy", "upg_winchUprated", "upg_oilCooler",
    "upg_longRangeTank", "upg_jerryRack", "upg_plankMounts", "upg_secondBattery", "upg_workLamps",
    "upg_partsDavit", "upg_crawlerBox", "upg_overdrive", "upg_exhaustBrake", "upg_stabiliserLegs",
    "reliefValve", "charging", "shaft1"] + ["glow%d" % i for i in range(5)] + ["damper%d" % i for i in range(1, 6)]


def build_round2(only):
    out = []
    for pid in ROUND2:
        if only and pid not in only:
            continue
        P = part(pid, *KIT_TAGS.get(pid, ()))
        if pid in KIT:
            KIT[pid](P, *_box(pid))
        else:
            kf.refine(P, os.path.join(T.old_dir, T.parts[pid]["file"]))
        stays(P)
        out.append(P)
    return out


def with_stays(ob, pid):
    """An object carried over, with its part's stays joined on."""
    if not BRACKETS.get(pid):
        return ob
    P = part(pid)
    stays(P)
    so = P.build()
    so.location = (0, 0, 0)
    return kv.join([ob, so])


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    render = argv[argv.index("--render") + 1] if "--render" in argv else None
    only = argv[argv.index("--only") + 1].split(",") if "--only" in argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []
    parts += build_roof()
    parts += T.pair("cabSideL", "cabSideR", build_cab_side)
    parts += build_cab_back()
    parts += pair("doorL", "doorR", build_door, "rubber", "black_metal", "chrome")
    parts += build_scuttle()
    parts += build_screen_frame()
    parts += T.pair("screenL", "screenR", build_screen)
    parts += build_bonnet_top()
    parts += T.pair("bonnetL", "bonnetR", build_bonnet_side)
    parts += build_grille()
    parts += T.pair("wingL", "wingR", build_wing)
    parts += T.pair("innerWingL", "innerWingR", build_inner_wing)
    parts += pair("lampL", "lampR", build_lamp, "chrome", "rubber")
    parts += build_bumper()
    parts += pair("mirrorL", "mirrorR", build_mirror, "chrome")
    parts += T.pair("guardL", "guardR", build_guard)
    parts += build_lockers()
    parts += build_snorkel()
    parts += build_roof_rack()
    for (left, right) in (("wheel0", "wheel1"), ("wheel2", "wheel3"), ("wheel4", "wheel5")):
        parts += pair(left, right, build_wheel)
    parts += build_round2(only)
    objs = {}
    for P in parts:
        if only and P.id not in only:
            continue
        objs[P.id] = P.build()
    if not only or "shell" in only:
        objs["shell"] = build_shell()
    if not only or "fixed" in only:
        fx = carry_fixed()
        extra = part("fixed", "chrome")
        build_fixed_extra(extra)
        stays(extra)
        eo = extra.build()
        eo.location = (0, 0, 0)
        objs["fixed"] = kv.join([fx, eo])
    if (not only or "fixtures" in only) and BRACKETS.get("fixtures"):
        objs["fixtures"] = with_stays(T.import_old("fixtures"), "fixtures")
    T.write(objs)
    if render:
        T.save_blend(objs, os.path.join(render, "surveyor_rebuild.blend"))


if __name__ == "__main__":
    main()

"""The Wetherby Drover rebuilt in Blender (vehicle rebuild stage B3; Docs/VehicleRebuild.md, after the Scout pilot).

The six-wheeled recovery truck's flat-fronted cab and its fittings are made here from script, part by part, each to
the place, pivot and outline of the part it replaces (Data/Vehicles/drover/vehicle.json), in the raw industrial
style: flat plate, folded sheet, box and channel section, hard chamfered edges, rivets, bolts and weld seams; round
only where the real thing is round (lamps, the beacon, the roof hatch, the snorkel, hinge pins, bolt heads). The
silhouette and proportions are the old truck's ("more detailed, but not much different"). Mirrors are rectangular.
Its roof was never raised (no cabRaised), so the seats stay where they were.

    python3 Tools/vehicles/rebuild/blender/drover.py [--render DIR]     (pip bpy==5.3.0)
    python3 Tools/vehicles/rebuild/finish_vehicle.py drover
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind drover

Writes Data/Vehicles/drover/parts/<partId>.glb (origin at the part's pivot, glTF frame: x left, y up,
z forward, one material per surface tag named as the tag).
"""
import json
import math
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_vehicle as kv  # noqa: E402
import kit_running as kr  # noqa: E402
import kit_upgrades as ku  # noqa: E402
import kit_refine as kf  # noqa: E402
import kit_wheels as kw  # noqa: E402  (tread patterns and chains for the tyre upgrades)
from kit_vehicle import slab  # noqa: E402
import kit_shapes as ks  # noqa: E402
import drover_fitout as fo  # noqa: E402  (the 15 Dec 2026 fit-out: Tools/vehicles/rebuild/drover_fit.py)
import drover_fit as DF  # noqa: E402

# Surfaces a rebuilt part gains (changes.json addSurfaces; the person, 2 Dec 17:49: "rubber around windows",
# "chrome edges", "headlight lenses", "trim lights", "more detailed grills").
ADD = {
    "cabSideL": ["rubber"], "cabSideR": ["rubber"], "doorL": ["rubber", "chrome"], "doorR": ["rubber", "chrome"],
    "cabBack": ["rubber"], "screenFrame": ["rubber"], "lampL": ["chrome", "raw_steel", "rubber"], "lampR": ["chrome", "raw_steel", "rubber"],
    "grille": ["black_metal", "chrome"], "cabFront": ["chrome"], "roof": ["chrome"], "upg_roofRack": ["raw_steel"],
    "upg_roofLampBar": ["chrome"], "upg_floodLamps": ["chrome"], "upg_airHorns": ["chrome"],
}
NEW_COLOURS = {"rubber": [0.0137, 0.0144, 0.0152], "chrome": [0.78, 0.78, 0.8], "raw_steel": [0.2582, 0.2789, 0.2961],
               "black_metal": [0.0256, 0.0279, 0.0237]}


class Drover(kv.Truck):
    def part(self, pid):
        P = super().part(pid)
        P.tags += [t for t in ADD.get(pid, []) if t not in P.tags]
        return P

    def colours(self, pid):
        c = super().colours(pid)
        for t in ADD.get(pid, []):
            c.setdefault(t, NEW_COLOURS[t])
        return c


T = Drover("drover")


# ---------------------------------------------------------------------------------------------------------
# Cab front (under the screen): a flat skin with folded corners and flanges, two pressed ribs across it, two
# louvred vent panels, the indicators in square bezels, the wiper spindles, rivet lines at the seams.
# ---------------------------------------------------------------------------------------------------------
def build_cab_front():
    P = T.part("cabFront")
    F, B = 3.22, 3.217          # outer face, back of the 3 mm skin
    y0, y1 = 1.565, 2.495
    P.box((-1.196, y0, B), (1.196, y1, F), "paint", 0.0015)
    for s in (1, -1):
        # The folded corner: a 45 degree facet, then the return flange back to the cab side.
        P.hull([(s * 1.196, y, F) for y in (y0, y1)] + [(s * 1.217, y, 3.199) for y in (y0, y1)]
               + [(s * 1.196, y, B) for y in (y0, y1)] + [(s * 1.214, y, 3.199) for y in (y0, y1)], "paint", 0.0)
        P.box((s * 1.214, y0, 3.18), (s * 1.218, y1, 3.199), "paint", 0.0008)
        # Rivets down each folded corner.
        P.rivets((s * 1.19, y0 + 0.03, F), (s * 1.19, y1 - 0.03, F), 0.065, (0, 0, 1), "paint", r=0.0042)
    # Top and bottom flanges folded back.
    P.box((-1.214, y1, 3.18), (1.214, 2.5, F), "paint", 0.0008)
    P.box((-1.214, 1.56, 3.18), (1.214, y0, F), "paint", 0.0008)
    # Two pressed ribs across (top-hat, sloped sides), each with a rivet line under it.
    for (ya, yb) in ((1.78, 1.83), (2.20, 2.25)):
        P.hull([(x, y, z) for x in (-1.17, 1.17) for (y, z) in ((ya, F), (ya + 0.012, 3.229), (yb - 0.012, 3.229), (yb, F))], "paint", 0.0008)
        P.rivets((-1.14, ya - 0.018, F), (1.14, ya - 0.018, F), 0.08, (0, 0, 1), "paint", r=0.0038)
    P.rivets((-1.14, 1.595, F), (1.14, 1.595, F), 0.08, (0, 0, 1), "paint", r=0.0038)
    for s in (1, -1):
        # Fresh-air vent under the screen: a framed opening, a black mesh in it, and the flap over it hinged
        # along its top and propped open on a notched stay (it shuts flat when the stay is let down).
        xa, xb = sorted((s * 0.5, s * 1.02))
        P.box((xa, 1.90, F), (xb, 1.913, 3.229), "paint", 0.001)
        P.box((xa, 2.087, F), (xb, 2.10, 3.229), "paint", 0.001)
        P.box((xa, 1.913, F), (xa + 0.013, 2.087, 3.229), "paint", 0.001)
        P.box((xb - 0.013, 1.913, F), (xb, 2.087, 3.229), "paint", 0.001)
        P.box((xa + 0.013, 1.913, 3.209), (xb - 0.013, 2.087, 3.2142), "paint_frame", 0.0)    # the duct's dark back
        for k in range(16):
            x = xa + 0.02 + k * (xb - xa - 0.04) / 15
            P.box((x - 0.0012, 1.913, 3.214), (x + 0.0012, 2.087, 3.2165), "paint_frame", 0.0)
        for k in range(7):
            y = 1.918 + k * 0.0275
            P.box((xa + 0.013, y - 0.0012, 3.2165), (xb - 0.013, y + 0.0012, 3.219), "paint_frame", 0.0)
        a = math.radians(14)
        L, hy = 0.192, 2.096
        top = [(x, hy, 3.229) for x in (xa - 0.004, xb + 0.004)]
        bot = [(x, hy - L * math.cos(a), 3.229 + L * math.sin(a)) for x in (xa - 0.004, xb + 0.004)]
        P.hull(top + bot + [(x, y, z + 0.003) for (x, y, z) in top + bot], "paint", 0.0012)
        # Its pressed stiffening swage and the hinge (knuckles on a pin) along the top.
        P.hull([(x, hy - L * f * math.cos(a), 3.232 + L * f * math.sin(a) + dz) for x in (xa + 0.03, xb - 0.03) for f in (0.42, 0.58) for dz in (0.0, 0.0035)], "paint", 0.0)
        P.cyl(((xa + xb) / 2, hy + 0.001, 3.232), (1, 0, 0), 0.005, xb - xa - 0.01, "paint_frame", n=10)
        for x in (xa + 0.03, (xa + xb) / 2, xb - 0.03):
            P.box((x - 0.02, hy - 0.004, 3.229), (x + 0.02, hy + 0.006, 3.234), "paint_frame", 0.0006)
        # The stay: a flat bar from a bracket on the frame up to the flap's lower edge, with its knob.
        for x in (xa + 0.06, xb - 0.06):
            b0 = Vector((x, 1.915, 3.229))
            b1 = Vector((x, hy - (L - 0.01) * math.cos(a), 3.229 + (L - 0.01) * math.sin(a)))
            P.box((x - 0.008, 1.905, F), (x + 0.008, 1.92, 3.236), "paint_frame", 0.0006)
            P.beam(b0 + Vector((0, 0, 0.006)), b1, 0.006, 0.003, "paint_frame", up=(1, 0, 0))
        P.box(((xa + xb) / 2 - 0.02, hy - L * math.cos(a) + 0.004, 3.229 + L * math.sin(a) + 0.003),
              ((xa + xb) / 2 + 0.02, hy - L * math.cos(a) + 0.016, 3.229 + L * math.sin(a) + 0.012), "paint_frame", 0.002)
        for (x, y) in ((xa + 0.0065, 1.9065), (xb - 0.0065, 1.9065)):
            P.bolt((x, y, 3.229), (0, 0, 1), "paint", s=0.008, h=0.0012, stud=0, washer=False)
        # Screen washer jets on the top flange: a base, the nozzle ball, its jet aimed up the glass, the pipe.
        for x in (s * 0.32, s * 0.80):
            P.box((x - 0.012, 2.462, F), (x + 0.012, 2.484, 3.229), "paint_frame", 0.0015)
            P.cyl((x, 2.484, 3.2245), (0, 1, 0), 0.0055, 0.008, "paint_frame", n=10, centred=False)
            P.cyl((x, 2.494, 3.2245), (0, 0.6, -0.8), 0.0018, 0.012, "paint_frame", n=6)
        # Indicator: a square steel bezel plate, the round lens, two screws.
        c = Vector((s * 1.12, 2.34, F))
        P.box((c.x - 0.04, c.y - 0.04, F), (c.x + 0.04, c.y + 0.04, 3.226), "paint_frame", 0.0012)
        P.sweep_ring(Vector((c.x, c.y, 3.226)), (0, 0, 1), [(0.027, 0.0), (0.032, 0.0), (0.032, 0.004), (0.029, 0.0075), (0.026, 0.0075)], "chrome", n=48)
        P.cyl((c.x, c.y, 3.226), (0, 0, 1), 0.027, 0.0185, "lamp_amber", n=48, bevel=0.0015, centred=False)
        for k in range(3):
            P.box((c.x - 0.02, c.y - 0.014 + k * 0.014, 3.2442), (c.x + 0.02, c.y - 0.012 + k * 0.014, 3.2448), "lamp_amber", 0.0)
        for (dx, dy) in ((-0.033, 0.033), (0.033, -0.033)):
            P.cyl((c.x + dx, c.y + dy, 3.226), (0, 0, 1), 0.0035, 0.002, "paint_frame", n=6, centred=False)
        # Wiper spindle: a boss through the skin, its nut.
        P.cyl((s * 0.5, 2.46, F), (0, 0, 1), 0.017, 0.012, "paint_frame", n=16, centred=False)
        P.bolt((s * 0.5, 2.46, 3.232), (0, 0, 1), "paint_frame", s=0.016, h=0.006, stud=0.008, washer=False)
    for b in T.bolts("cabFront"):
        P.bolt((b.x, b.y, F), (0, 0, 1), "paint", s=0.012, h=0.004, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Cab sides: the rear quarter panel behind the door with a pressed swage, the front corner post and A pillar,
# the top rail with its gutter, the sill box, the small quarter window ahead of the door, the grab handle on
# bolted stand-offs, and rivet lines.
# ---------------------------------------------------------------------------------------------------------
def build_cab_side(P, s):
    X = lambda x: s * x  # noqa: E731
    O, I = 1.218, 1.215
    # Rear quarter panel: skin, folded back edge to the cab's back, folded door-shut edge.
    P.box((X(I), 1.565, 1.462), (X(O), 3.0, 1.918), "paint", 0.0012)
    P.hull([(X(O), y, 1.462) for y in (1.565, 3.0)] + [(X(1.205), y, 1.455) for y in (1.565, 3.0)]
           + [(X(I), y, 1.462) for y in (1.565, 3.0)] + [(X(1.203), y, 1.458) for y in (1.565, 3.0)], "paint", 0.0)
    P.box((X(1.187), 1.565, 1.455), (X(1.205), 3.0, 1.459), "paint", 0.0008)
    P.box((X(1.187), 1.565, 1.914), (X(I), 3.0, 1.918), "paint", 0.0008)
    # A pressed swage along it (the old raised strip), with a rivet line above and below.
    P.hull([(X(x), y, z) for z in (1.48, 1.89) for (x, y) in ((O, 2.06), (1.227, 2.068), (1.227, 2.102), (O, 2.11))], "paint", 0.0008)
    for y in (2.045, 2.125):
        P.rivets((X(O), y, 1.50), (X(O), y, 1.87), 0.075, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(O), 1.60, 1.475), (X(O), 2.96, 1.475), 0.07, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(O), 1.60, 1.90), (X(O), 2.96, 1.90), 0.07, (s, 0, 0), "paint", r=0.0038)
    # Front corner post under the quarter window, and the A pillar (box section).
    P.box((X(I), 1.565, 3.022), (X(O), 2.40, 3.198), "paint", 0.0012)
    P.box((X(1.187), 1.565, 3.022), (X(I), 2.40, 3.026), "paint", 0.0008)
    P.rivets((X(O), 1.60, 3.18), (X(O), 2.37, 3.18), 0.07, (s, 0, 0), "paint", r=0.0038)
    P.box((X(1.190), 2.40, 3.022), (X(1.217), 3.054, 3.078), "paint")
    P.box((X(1.190), 2.40, 3.02), (X(1.217), 2.42, 3.198), "paint", 0.0015)   # the window's sill
    # Quarter window: glass in a folded channel.
    P.box((X(1.204), 2.42, 3.078), (X(1.208), 2.99, 3.15), "glass", 0.0004)
    P.box((X(1.198), 2.42, 3.150), (X(1.214), 2.99, 3.156), "paint", 0.0008)
    P.box((X(1.198), 2.99, 3.078), (X(1.214), 3.0, 3.156), "paint", 0.0008)
    # Its rubber seal, a lipped strip round the glass.
    for (y0, y1, z0, z1) in ((2.42, 2.428, 3.078, 3.15), (2.982, 2.99, 3.078, 3.15), (2.42, 2.99, 3.078, 3.086), (2.42, 2.99, 3.142, 3.15)):
        P.box((X(1.2025), y0, z0), (X(1.2125), y1, z1), "rubber", 0.0015)
    # Top rail and the gutter (an L strip with its lip up) along it.
    P.box((X(1.188), 3.0, 1.456), (X(1.217), 3.056, 3.078), "paint")
    P.box((X(1.217), 3.0, 1.456), (X(1.226), 3.004, 3.078), "paint", 0.0006)
    P.box((X(1.223), 3.004, 1.456), (X(1.226), 3.016, 3.078), "paint", 0.0006)
    P.rivets((X(1.217), 3.03, 1.48), (X(1.217), 3.03, 3.05), 0.09, (s, 0, 0), "paint", r=0.0035)
    # Sill: a box with a step plate on it, bolted.
    P.box((X(1.19), 1.54, 1.456), (X(1.228), 1.565, 3.198), "paint", 0.0015)
    for z in [1.50 + 0.16 * i for i in range(11)]:
        P.bolt((X(1.228), 1.5525, z), (s, 0, 0), "paint", s=0.010, h=0.004, stud=0)
    # Grab handle (round bar: a real bar) on two stand-offs with bolted flanges.
    for y in (1.90, 2.80):
        P.box((X(O), y - 0.03, 1.825), (X(1.222), y + 0.03, 1.875), "raw_steel", 0.001)
        for dy in (-0.018, 0.018):
            P.bolt((X(1.222), y + dy, 1.85), (s, 0, 0), "raw_steel", s=0.008, h=0.003, stud=0, washer=False)
        P.cyl((X(1.25), y, 1.85), (s, 0, 0), 0.008, 0.056, "raw_steel", n=10)
    P.cyl((X(1.279), 2.35, 1.85), (0, 1, 0), 0.012, 0.93, "raw_steel", n=12)
    for b in T.bolts(P.id):
        P.bolt((X(O), b.y, b.z), (s, 0, 0), "paint", s=0.012, h=0.004, stud=0)


# ---------------------------------------------------------------------------------------------------------
# Doors: a box door (outer skin, folded rim, inner panel, canvas trim card), two pressed ribs, the waist rail,
# the window frame with glazing channels and the glass wound up, two hinges (leaves, knuckles, pin) at its
# front edge, the outside handle and lock, and the inside pull and release.
# ---------------------------------------------------------------------------------------------------------
def build_door(P, s):
    X = lambda x: s * x  # noqa: E731
    za, zb = 1.93, 3.010
    O = 1.22
    P.box((X(1.216), 1.59, za), (X(O), 2.40, zb), "paint", 0.0015)
    # The rim (3 cm deep box) and the inner panel.
    P.box((X(1.19), 1.59, za), (X(1.216), 1.594, zb), "paint", 0.0008)
    P.box((X(1.19), 1.594, za), (X(1.216), 2.37, za + 0.004), "paint", 0.0008)
    P.box((X(1.19), 1.594, zb - 0.004), (X(1.216), 2.37, zb), "paint", 0.0008)
    P.box((X(1.19), 1.594, za + 0.004), (X(1.194), 1.68, zb - 0.004), "paint", 0.0008)
    P.box((X(1.19), 2.32, za + 0.004), (X(1.194), 2.37, zb - 0.004), "paint", 0.0008)
    P.box((X(1.19), 1.68, za + 0.004), (X(1.194), 2.32, 1.998), "paint", 0.0008)
    P.box((X(1.19), 1.68, 2.942), (X(1.194), 2.32, zb - 0.004), "paint", 0.0008)
    # Two pressed ribs (as the old door's raised strips).
    for (ya, yb) in ((1.76, 1.80), (2.06, 2.11)):
        P.hull([(X(x), y, z) for z in (2.008, 2.932) for (x, y) in ((O, ya), (1.227, ya + 0.008), (1.227, yb - 0.008), (O, yb))], "paint", 0.0008)
    # Waist rail (box section) and its rivets.
    P.box((X(1.189), 2.37, 1.931), (X(1.223), 2.42, 3.009), "paint", 0.0015)
    P.rivets((X(1.223), 2.395, 1.96), (X(1.223), 2.395, 2.98), 0.085, (s, 0, 0), "paint", r=0.0036)
    # Window frame: rear and front posts, top rail, and the glazing channels.
    P.box((X(1.193), 2.42, 1.931), (X(1.217), 2.988, 1.977), "paint")
    P.box((X(1.193), 2.42, 2.963), (X(1.217), 2.988, 3.009), "paint")
    P.box((X(1.191), 2.942, 1.931), (X(1.219), 2.988, 3.009), "paint")
    # Rubber glazing channels round the opening (a U section the glass runs in), and the waist's wiper seals.
    for (y0, y1) in ((2.42, 2.428), (2.934, 2.942)):
        P.box((X(1.199), y0, 1.977), (X(1.215), y1, 2.963), "rubber", 0.0015)
    for (z0, z1) in ((1.977, 1.985), (2.955, 2.963)):
        P.box((X(1.199), 2.428, z0), (X(1.215), 2.934, z1), "rubber", 0.0015)
    for x in (1.2035, 1.2125):
        P.box((X(x - 0.0015), 2.414, 1.985), (X(x + 0.0015), 2.424, 2.955), "rubber", 0.0008)
    # The glass: both doors' wound up into the top channel (the person, 16 Dec 2026: the driver's wound down
    # read as a gap between the door and the windscreen pillar).
    P.box((X(1.206), 2.42, 1.985), (X(1.209), 2.938, 2.955), "glass", 0.0004)
    # Hinges: leaf on the door, knuckles and pin at the front edge.
    for (y0, y1) in ((1.80, 1.88), (2.25, 2.33)):
        P.box((X(O), y0, 2.914), (X(1.226), y1, 3.004), "paint", 0.001)
        P.cyl((X(1.236), (y0 + y1) / 2, 3.006), (0, 1, 0), 0.009, y1 - y0, "raw_steel", n=12)
        P.cyl((X(1.236), (y0 + y1) / 2, 3.006), (0, 1, 0), 0.004, y1 - y0 + 0.014, "raw_steel", n=8)
        for y in (y0 + 0.018, y1 - 0.018):
            for z in (2.93, 2.97):
                P.bolt((X(1.226), y, z), (s, 0, 0), "paint", s=0.010, h=0.004, stud=0, washer=False)
    # Outside handle: a pressed escutcheon with a finger recess, the bright pull on two pillars, the push
    # button of the latch, and the lock barrel with its keyway; two screws.
    P.box((X(O), 2.24, 1.998), (X(1.2235), 2.275, 2.152), "raw_steel", 0.0012)
    P.box((X(1.2205), 2.246, 2.02), (X(1.2236), 2.269, 2.12), "paint_frame", 0.0008)       # the dark recess
    P.beam((X(1.243), 2.2575, 2.016), (X(1.243), 2.2575, 2.124), 0.013, 0.007, "chrome", up=(s, 0, 0))
    for z in (2.016, 2.124):
        P.box((X(1.2235), 2.2515, z - 0.0065), (X(1.243), 2.2635, z + 0.0065), "chrome", 0.001)
    P.cyl((X(1.2235), 2.2575, 2.138), (s, 0, 0), 0.0075, 0.009, "chrome", n=16, centred=False)
    P.cyl((X(1.2325), 2.2575, 2.138), (s, 0, 0), 0.0055, 0.002, "chrome", n=16, centred=False)
    P.box((X(1.2343), 2.2565, 2.134), (X(1.2347), 2.2585, 2.142), "paint_frame", 0.0)        # keyway
    P.cyl((X(1.2235), 2.2575, 2.007), (s, 0, 0), 0.006, 0.006, "chrome", n=12, centred=False)
    for z in (2.004, 2.146):
        P.cyl((X(1.2235), 2.268, z), (s, 0, 0), 0.0025, 0.0015, "raw_steel", n=6, centred=False)
    # Trim card (canvas over board) with its studs.
    P.box((X(1.182), 1.68, 1.998), (X(1.19), 2.32, 2.942), "canvas", 0.002)
    for (y, z) in ((1.70, 2.02), (1.70, 2.92), (2.30, 2.02), (2.30, 2.92), (1.70, 2.47), (2.30, 2.47)):
        P.cyl((X(1.1815), y, z), (-s, 0, 0), 0.006, 0.002, "raw_steel", n=10, bevel=0.0005)
    # Inside pull bar on two posts, and the release lever.
    P.box((X(1.126), 2.150, 2.440), (X(1.144), 2.170, 2.764), "paint_frame", 0.002)
    for z in (2.462, 2.742):
        P.box((X(1.144), 2.152, z - 0.009), (X(1.182), 2.168, z + 0.009), "paint_frame", 0.001)
    P.box((X(1.178), 2.0, 2.205), (X(1.182), 2.04, 2.251), "raw_steel", 0.0008)
    P.beam((X(1.172), 2.02, 2.21), (X(1.172), 2.02, 2.248), 0.012, 0.008, "raw_steel", up=(s, 0, 0))
    # Rivets round the skin's edge.
    for z in (za + 0.012, zb - 0.012):
        P.rivets((X(O), 1.61, z), (X(O), 2.36, z), 0.07, (s, 0, 0), "paint", r=0.0036)
    P.rivets((X(O), 1.605, za + 0.03), (X(O), 1.605, zb - 0.03), 0.075, (s, 0, 0), "paint", r=0.0036)


# ---------------------------------------------------------------------------------------------------------
# Cab back: the back wall in strips round its window, vertical pressed ribs on the lower panel, a box-section
# frame inside, the glass in a folded bead, rivet lines.
# ---------------------------------------------------------------------------------------------------------
def build_cab_back():
    P = T.part("cabBack")
    O, I = 1.45, 1.453
    W = 1.216
    P.box((-W, 1.562, O), (W, 2.45, I), "paint", 0.0012)
    P.box((-W, 2.90, O), (W, 3.058, I), "paint", 0.0012)
    for s in (1, -1):
        xa, xb = sorted((s * 0.66, s * W))
        P.box((xa, 2.45, O), (xb, 2.90, I), "paint", 0.0012)
        # Vertical ribs pressed out of the lower panel.
        for x in (s * 0.32, s * 0.86):
            P.hull([(xx, y, z) for y in (1.60, 2.40) for (xx, z) in ((x - 0.025, O), (x - 0.015, 1.4465), (x + 0.015, 1.4465), (x + 0.025, O))], "paint", 0.0008)
    # Inside frame: box section round the edges and under the window.
    P.box((-W, 1.562, I), (W, 1.60, 1.485), "paint")
    P.box((-W, 3.02, I), (W, 3.058, 1.485), "paint")
    P.box((-0.70, 2.41, I), (0.70, 2.45, 1.485), "paint")
    for s in (1, -1):
        P.box((s * 1.176, 1.60, I), (s * W, 3.02, 1.485), "paint")
        P.box((s * 0.66, 2.45, I), (s * 0.70, 2.90, 1.485), "paint")
    P.box((-0.70, 2.90, I), (0.70, 2.94, 1.485), "paint")
    # The glass and its bead round the opening (outside).
    P.box((-0.662, 2.448, 1.466), (0.662, 2.902, 1.470), "glass", 0.0004)
    # The rubber glazing seal (H section, its lip round the glass) and its locking strip, bright steel.
    for (a, b) in (((-0.672, 2.44), (0.672, 2.452)), ((-0.672, 2.898), (0.672, 2.91))):
        P.box((a[0], a[1], 1.4465), (b[0], b[1], O), "rubber", 0.002)
    for x in (-0.672, 0.66):
        P.box((x, 2.452, 1.4465), (x + 0.012, 2.898, O), "rubber", 0.002)
    # Rivets: the outer edges, round the window.
    for s in (1, -1):
        P.rivets((s * 1.195, 1.59, O), (s * 1.195, 3.03, O), 0.07, (0, 0, -1), "paint", r=0.0038)
    P.rivets((-1.17, 1.585, O), (1.17, 1.585, O), 0.08, (0, 0, -1), "paint", r=0.0038)
    P.rivets((-1.17, 3.035, O), (1.17, 3.035, O), 0.08, (0, 0, -1), "paint", r=0.0038)
    P.rivets((-0.64, 2.43, O), (0.64, 2.43, O), 0.08, (0, 0, -1), "paint", r=0.0036)
    for b in T.bolts("cabBack"):
        P.bolt((b.x, b.y, O), (0, 0, -1), "paint", s=0.012, h=0.004, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Roof: an overhanging pressed roof plate with its edge turned down, the raised centre panel with chamfered
# facets and stiffening ribs, the round escape hatch (a real round hatch: faceted rings, hinge, handle), the
# amber beacon on its plinth with a wire guard, the dome lamp and sun visors inside, rivets.
# ---------------------------------------------------------------------------------------------------------
def build_roof():
    P = T.part("roof")
    top, bot = 3.08, 3.0775
    X0, Z0, Z1 = 1.24, 1.43, 3.108
    P.box((-X0 + 0.004, top - 0.003, Z0 + 0.004), (X0 - 0.004, top, Z1 - 0.004), "paint", 0.0015)
    # The edge turned down all round (a 16 mm lip).
    for s in (1, -1):
        P.box((s * (X0 - 0.004), 3.06, Z0), (s * X0, top, Z1), "paint", 0.0008)
    for z in (Z0, Z1 - 0.004):
        P.box((-X0, 3.06, z), (X0, top, z + 0.004), "paint", 0.0008)
    # Raised centre panel: flat top, 45 degree facets down to the plate.
    xi, xo, zi0, zi1, zo0, zo1 = 1.02, 1.06, 1.61, 2.90, 1.57, 2.94
    P.hull([(x, top, z) for x in (-xo, xo) for z in (zo0, zo1)] + [(x, 3.12, z) for x in (-xi, xi) for z in (zi0, zi1)], "paint", 0.0015)
    # Transverse stiffening ribs on it, clear of the hatch and beacon.
    for z in (1.70, 2.80):
        P.hull([(x, y, zz) for x in (-0.98, 0.98) for (y, zz) in ((3.12, z - 0.022), (3.126, z - 0.012), (3.126, z + 0.012), (3.12, z + 0.022))], "paint", 0.0006)
    # Rivets round the panel's foot and along the lip.
    for s in (1, -1):
        P.rivets((s * 1.075, top, 1.60), (s * 1.075, top, 2.91), 0.085, (0, 1, 0), "paint", r=0.004)
        P.rivets((s * X0, 3.07, Z0 + 0.05), (s * X0, 3.07, Z1 - 0.05), 0.09, (s, 0, 0), "paint", r=0.0035)
    for z in (1.555, 2.955):
        P.rivets((-1.03, top, z), (1.03, top, z), 0.085, (0, 1, 0), "paint", r=0.004)
    # Escape hatch at (-0.58, 2.25): a coaming ring and the lid (faceted: 16 flats), hinge at the back, handle.
    hc = Vector((-0.58, 3.12, 2.25))
    P.cyl((hc.x, 3.12, hc.z), (0, 1, 0), 0.30, 0.05, "paint", n=16, centred=False)
    P.cyl((hc.x, 3.165, hc.z), (0, 1, 0), 0.263, 0.03, "paint", n=16, centred=False)
    P.cyl((hc.x, 3.17, hc.z), (0, 1, 0), 0.272, 0.004, "paint", n=16, centred=False, bevel=0.0006)   # the lid's seam
    for k in range(8):
        t = 2 * math.pi * (k + 0.5) / 8
        P.bolt((hc.x + 0.285 * math.cos(t), 3.17, hc.z + 0.285 * math.sin(t)), (0, 1, 0), "paint", s=0.010, h=0.004, stud=0, washer=False)
    P.box((hc.x - 0.05, 3.15, hc.z - 0.31), (hc.x + 0.05, 3.172, hc.z - 0.26), "paint", 0.0012)  # hinge block
    P.cyl((hc.x, 3.162, hc.z - 0.29), (1, 0, 0), 0.010, 0.11, "paint", n=12)
    P.box((-0.66, 3.195, 2.21), (-0.50, 3.205, 2.29), "paint_frame", 0.001)
    for x in (-0.65, -0.51):
        P.box((x - 0.006, 3.205, 2.244), (x + 0.006, 3.22, 2.256), "paint_frame", 0.001)
    P.beam((-0.65, 3.215, 2.25), (-0.51, 3.215, 2.25), 0.016, 0.008, "paint_frame")
    # Beacon at (0.5, 1.75): a bolted plinth, the amber dome (round), its cap, a four-bar wire guard.
    bc = Vector((0.5, 3.12, 1.75))
    P.box((0.43, 3.12, 1.68), (0.57, 3.132, 1.82), "paint_frame", 0.0015)
    for (dx, dz) in ((-0.055, -0.055), (0.055, -0.055), (-0.055, 0.055), (0.055, 0.055)):
        P.bolt((bc.x + dx, 3.132, bc.z + dz), (0, 1, 0), "paint_frame", s=0.009, h=0.003, stud=0, washer=False)
    P.cyl((bc.x, 3.132, bc.z), (0, 1, 0), 0.052, 0.02, "paint_frame", n=20, centred=False)
    P.cyl((bc.x, 3.152, bc.z), (0, 1, 0), 0.045, 0.10, "lamp_amber", n=20, centred=False, r2=0.040)
    for k in range(6):
        t = 2 * math.pi * k / 6
        P.box((bc.x + 0.043 * math.cos(t) - 0.003, 3.16, bc.z + 0.043 * math.sin(t) - 0.003), (bc.x + 0.043 * math.cos(t) + 0.003, 3.245, bc.z + 0.043 * math.sin(t) + 0.003), "lamp_amber", 0.0)
    P.cyl((bc.x, 3.252, bc.z), (0, 1, 0), 0.042, 0.012, "paint_frame", n=20, centred=False)
    for k in range(4):
        t = 2 * math.pi * (k + 0.5) / 4
        a = Vector((bc.x + 0.062 * math.cos(t), 3.132, bc.z + 0.062 * math.sin(t)))
        P.beam(a, a + Vector((0, 0.135, 0)), 0.006, 0.006, "paint_frame", up=(1, 0, 0))
    P.tube(Vector((bc.x, 3.26, bc.z)), (0, 1, 0), 0.068, 0.058, 0.006, "paint_frame", n=16)
    P.tube(Vector((bc.x, 3.20, bc.z)), (0, 1, 0), 0.068, 0.062, 0.005, "paint_frame", n=16)
    # Marker lights along the roof's front edge: three amber in the middle, white clearance lamps at the
    # corners, each a lens in a bolted steel housing with a hood.
    for (x, t) in ((-0.16, "lamp_amber"), (0.0, "lamp_amber"), (0.16, "lamp_amber"), (-1.12, "lamp_lens"), (1.12, "lamp_lens")):
        P.box((x - 0.04, top, 3.0), (x + 0.04, 3.084, 3.05), "paint_frame", 0.0015)
        P.box((x - 0.034, 3.084, 3.006), (x + 0.034, 3.12, 3.044), "paint_frame", 0.002)
        P.box((x - 0.028, 3.089, 3.044), (x + 0.028, 3.115, 3.052), t, 0.002)
        P.box((x - 0.032, 3.086, 3.044), (x + 0.032, 3.089, 3.049), "chrome", 0.0006)
        P.box((x - 0.032, 3.115, 3.044), (x + 0.032, 3.118, 3.049), "chrome", 0.0006)
        for k in range(3):
            P.box((x - 0.024 + k * 0.018, 3.091, 3.052), (x - 0.018 + k * 0.018, 3.113, 3.0535), t, 0.0)
        P.box((x - 0.036, 3.118, 3.006), (x + 0.036, 3.122, 3.06), "paint_frame", 0.001)      # the hood
        for dx in (-0.03, 0.03):
            P.bolt((x + dx, 3.084, 3.008), (0, 1, 0), "paint_frame", s=0.007, h=0.003, stud=0, washer=False)
    # Inside: two roof bows, the dome lamp on a base plate, the sun visors on their hinge rods.
    for z in (1.80, 2.62):
        P.box((-1.18, 3.040, z - 0.015), (1.18, bot, z + 0.015), "paint")
    P.box((-0.05, 3.058, 2.15), (0.05, bot, 2.25), "paint_frame", 0.001)
    P.cyl((0.0, 3.045, 2.2), (0, 1, 0), 0.045, 0.013, "lamp_lens", n=16, centred=False)
    for s in (1, -1):
        xa, xb = sorted((s * 0.32, s * 0.84))
        P.box((xa, 2.972, 2.875), (xb, 2.986, 3.005), "black_metal", 0.004)
        P.cyl(((xa + xb) / 2, 2.995, 3.0), (1, 0, 0), 0.006, xb - xa - 0.02, "black_metal", n=8)
        for x in (xa + 0.02, xb - 0.02):
            P.box((x - 0.008, 2.995, 2.992), (x + 0.008, bot, 3.008), "black_metal", 0.001)
    for b in T.bolts("roof"):
        P.bolt((b.x, b.y, b.z), (1 if b.x > 0 else -1, 0, 0), "paint", s=0.012, h=0.004, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Windscreen frame: sloped box-section posts following the glass, the bottom and top rails, the sun peak over
# the screen with its front lip, gussets under it and rivets, glazing beads, and the two wipers parked.
# ---------------------------------------------------------------------------------------------------------
def screen_z(y):
    """The windscreen's plane (the glass leans back: z 3.195 at y 2.52, 3.085 at 3.0)."""
    return 3.195 + (y - 2.52) * (3.085 - 3.195) / (3.0 - 2.52)


def build_screen_frame():
    P = T.part("screenFrame")
    ya, yb = 2.476, 3.046

    def post(xa, xb, tag="paint"):
        pts = []
        for y in (ya, yb):
            zc = screen_z(y)
            pts += [(x, y, zc + dz) for x in (xa, xb) for dz in (-0.036, 0.036)]
        P.hull(pts, tag, 0.0025)
    for s in (1, -1):
        post(*sorted((s * 1.12, s * 1.212)))
    post(-0.034, 0.034)
    # Bottom rail (the screen's sill) and top rail.
    P.hull([(x, y, z) for x in (-1.212, 1.212) for (y, z) in ((2.476, 3.196), (2.476, 3.232), (2.52, 3.196), (2.52, 3.232))], "paint", 0.002)
    P.box((-1.212, 3.0, 3.052), (1.212, 3.066, 3.108), "paint")
    # Sun peak: a plate over the screen out to 3.33, its front lip turned down, three gussets, rivets.
    P.box((-1.236, 3.072, 3.054), (1.236, 3.076, 3.326), "paint", 0.0012)
    P.box((-1.236, 3.062, 3.322), (1.236, 3.076, 3.326), "paint", 0.0008)
    for s in (1, -1):
        P.box((s * 1.232, 3.062, 3.054), (s * 1.236, 3.072, 3.326), "paint", 0.0008)
    for x in (-0.9, 0.0, 0.9):
        P.hull([(xx, y, z) for xx in (x - 0.003, x + 0.003) for (y, z) in ((3.066, 3.108), (3.0715, 3.30), (3.040, 3.108))], "paint", 0.0)
    P.rivets((-1.2, 3.076, 3.30), (1.2, 3.076, 3.30), 0.09, (0, 1, 0), "paint", r=0.0036)
    P.rivets((-1.2, 3.076, 3.08), (1.2, 3.076, 3.08), 0.09, (0, 1, 0), "paint", r=0.0036)
    # Rubber glazing seals round each pane: a lipped strip standing just proud of the glass.
    up = (0, 0.23, 1)
    for (xa, xb) in ((0.034, 1.12), (-1.12, -0.034)):
        for y in (2.524, 2.988):
            a0, a1 = Vector((xa, y, screen_z(y) + 0.004)), Vector((xb, y, screen_z(y) + 0.004))
            P.beam(a0, a1, 0.010, 0.008, "rubber", up=(0, 1, 0))
        for x in (xa + 0.005, xb - 0.005):
            P.beam((x, 2.519, screen_z(2.519) + 0.004), (x, 2.993, screen_z(2.993) + 0.004), 0.010, 0.008, "rubber", up=up)
    # Wipers parked along the bottom of each pane: the spindle's cap, the arm (a pressed channel with its
    # spring and hook), and the blade: a steel yoke on three claws holding the rubber.
    for s in (1, -1):
        a = Vector((s * 0.5, 2.48, 3.238))
        b = Vector((s * 0.715, 2.553, screen_z(2.553) + 0.019))
        P.cyl(a, (0, 0, 1), 0.012, 0.01, "paint_frame", n=16)
        P.cyl(a + Vector((0, 0, 0.006)), (0, 0, 1), 0.008, 0.006, "paint_frame", n=12)
        P.beam(a, b, 0.012, 0.006, "paint_frame", up=up)
        P.beam(a + (b - a) * 0.12 + Vector((0, 0, 0.005)), a + (b - a) * 0.55 + Vector((0, 0, 0.005)), 0.005, 0.005, "paint_frame", up=up)
        y0 = 2.548
        zc = screen_z(y0)
        c0, c1 = Vector((s * 0.51, y0, zc + 0.016)), Vector((s * 0.92, y0, zc + 0.016))
        P.beam(c0, c1, 0.008, 0.006, "paint_frame", up=up)                        # the yoke
        for f in (0.0, 0.5, 1.0):
            p = c0 + (c1 - c0) * f
            P.box((p.x - 0.006, y0 - 0.006, zc + 0.006), (p.x + 0.006, y0 + 0.006, zc + 0.014), "paint_frame", 0.001)
        P.beam(Vector((c0.x, y0, zc + 0.0045)), Vector((c1.x, y0, zc + 0.0045)), 0.004, 0.007, "rubber", up=up)  # the rubber
        P.box((b.x - 0.008, b.y - 0.008, b.z - 0.004), (b.x + 0.008, b.y + 0.008, b.z + 0.003), "paint_frame", 0.001)
    for b in T.bolts("screenFrame"):
        P.bolt((b.x, b.y, screen_z(b.y) + 0.036 if b.y < 3.0 else 3.108), (0, 0.23, 1) if b.y < 3.0 else (0, 0, 1), "paint", s=0.011, h=0.004, stud=0)
    return [P]


def build_screen(P, s):
    X = lambda x: s * x  # noqa: E731
    pts = []
    for y in (2.52, 3.0):
        z = screen_z(y)
        pts += [(X(x), y, z + dz) for x in (0.035, 1.12) for dz in (-0.002, 0.002)]
    P.hull(pts, "glass", 0.0004)


# ---------------------------------------------------------------------------------------------------------
# Lower front panel (the grille): the fascia in flat plate round the louvred centre opening, folded corners
# and side returns, six pressed louvres in a framed opening with a centre bar, the side lamps and indicators
# in square bezels, bolts and rivets.
# ---------------------------------------------------------------------------------------------------------
def build_grille():
    P = T.part("grille")
    F, B = 3.24, 3.236
    P.box((-1.196, 1.46, B), (1.196, 1.54, F), "paint", 0.0012)
    P.box((-1.196, 0.94, 3.200), (1.196, 1.0, 3.238), "paint", 0.0015)
    for s in (1, -1):
        xa, xb = sorted((s * 0.52, s * 1.196))
        P.box((xa, 1.0, B), (xb, 1.46, F), "paint", 0.0012)
        # Folded corner and the side return back to the cab.
        P.hull([(s * 1.196, y, F) for y in (1.0, 1.54)] + [(s * 1.219, y, 3.218) for y in (1.0, 1.54)]
               + [(s * 1.196, y, B) for y in (1.0, 1.54)] + [(s * 1.215, y, 3.218) for y in (1.0, 1.54)], "paint", 0.0)
        P.box((s * 1.215, 1.0, 2.84), (s * 1.219, 1.54, 3.218), "paint", 0.0012)
        P.box((s * 1.187, 1.0, 2.84), (s * 1.215, 1.004, 3.2), "paint", 0.0008)
        P.box((s * 1.187, 1.536, 2.84), (s * 1.215, 1.54, 3.2), "paint", 0.0008)
        P.rivets((s * 1.219, 1.03, 2.87), (s * 1.219, 1.03, 3.19), 0.07, (s, 0, 0), "paint", r=0.0036)
        P.rivets((s * 1.219, 1.51, 2.87), (s * 1.219, 1.51, 3.19), 0.07, (s, 0, 0), "paint", r=0.0036)
        P.rivets((s * 1.19, 1.02, F), (s * 1.19, 1.52, F), 0.07, (0, 0, 1), "paint", r=0.0036)
        # Side lamp (white) over the indicator (amber), each in a square bezel with two screws.
        for (y, t) in ((1.30, "lamp_lens"), (1.12, "lamp_amber")):
            c = Vector((s * 1.10, y, F))
            P.box((c.x - 0.042, y - 0.042, F), (c.x + 0.042, y + 0.042, 3.246), "paint", 0.0012)
            P.sweep_ring(Vector((c.x, y, 3.246)), (0, 0, 1), [(0.028, 0.0), (0.033, 0.0), (0.033, 0.004), (0.030, 0.008), (0.027, 0.008)], "chrome", n=48)
            P.cyl((c.x, y, 3.246), (0, 0, 1), 0.028, 0.0175, t, n=48, bevel=0.0015, centred=False)
            for k in range(3):
                P.box((c.x - 0.02, y - 0.014 + k * 0.014, 3.2632), (c.x + 0.02, y - 0.012 + k * 0.014, 3.2638), t, 0.0)
            for (dx, dy) in ((-0.035, 0.035), (0.035, -0.035)):
                P.cyl((c.x + dx, y + dy, 3.246), (0, 0, 1), 0.0035, 0.002, "paint", n=6, centred=False)
    # The louvred opening: its frame (stiles, top and bottom), six pressed louvres, the centre bar.
    for s in (1, -1):
        xa, xb = sorted((s * 0.495, s * 0.545))
        P.box((xa, 1.0, F), (xb, 1.46, 3.255), "paint", 0.0015)
    P.box((-0.52, 1.0, 3.232), (0.52, 1.012, F), "paint", 0.001)
    P.box((-0.52, 1.448, 3.232), (0.52, 1.46, F), "paint", 0.001)
    for k in range(6):
        y = 1.05 + k * 0.074
        P.hull([(x, yy, z) for x in (-0.495, 0.495) for (yy, z) in ((y - 0.016, 3.232), (y + 0.012, 3.252), (y + 0.016, 3.247), (y - 0.012, 3.230))], "paint", 0.001)
    P.box((-0.03, 1.0, 3.232), (0.03, 1.46, 3.256), "paint", 0.0015)
    # Behind the louvres: a black woven mesh on its frame, the dark duct round it.
    P.mesh_grid(-0.494, 0.494, 1.012, 1.448, 3.2215, 0.012, 0.0018, "black_metal", depth=0.0016)
    P.box((-0.495, 1.012, 3.205), (0.495, 1.448, 3.208), "black_metal", 0.0)
    for y in (1.03, 1.43):
        P.bolt((0.0, y, 3.256), (0, 0, 1), "paint", s=0.010, h=0.004, stud=0, washer=False)
    # Bolts along the top and bottom of the fascia (the fitting bolts where vehicle.json has them).
    for b in T.bolts("grille"):
        P.bolt((b.x, b.y, F), (0, 0, 1), "paint", s=0.013, h=0.0045, stud=0)
    for x in (-0.9, -0.7, 0.7, 0.9):
        P.bolt((x, 1.50, F), (0, 0, 1), "paint", s=0.011, h=0.004, stud=0)
    P.rivets((-1.15, 0.97, 3.238), (1.15, 0.97, 3.238), 0.08, (0, 0, 1), "paint", r=0.0036)
    return [P]


def build_lamp(P, s):
    c = Vector(T.pivot(P.id))
    zb = 3.226
    # A round sealed-beam headlamp (round: the lamp is round): the painted body ring on the panel, the bright
    # steel rim (rolled lip, three screws), the reflector bowl behind clear glass with its bulb, and the lens's
    # flutes and centre spot.
    P.sweep_ring(Vector((c.x, c.y, zb)), (0, 0, 1), [(0.134, 0.0), (0.134, 0.012), (0.122, 0.016), (0.112, 0.016), (0.112, 0.0)], "paint", n=64)
    P.sweep_ring(Vector((c.x, c.y, zb)), (0, 0, 1), [(0.1125, 0.016), (0.1275, 0.016), (0.1275, 0.019), (0.1125, 0.019)], "rubber", n=64)    # the seal
    P.sweep_ring(Vector((c.x, c.y, zb)), (0, 0, 1), [(0.128, 0.016), (0.130, 0.024), (0.124, 0.034), (0.112, 0.037), (0.104, 0.034), (0.104, 0.030),
                                                     (0.114, 0.029), (0.118, 0.022), (0.114, 0.016)], "chrome", n=64)
    for k in range(3):
        t = 2 * math.pi * k / 3 + math.pi / 2
        P.cyl(Vector((c.x + 0.121 * math.cos(t), c.y + 0.121 * math.sin(t), zb + 0.024)), (0, 0, 1), 0.0042, 0.004, "chrome", n=8, centred=False)
    # Reflector: a bowl of rings stepping in (bright), the bulb in its holder.
    for k in range(5):
        r0, r1 = 0.104 - 0.018 * k, 0.104 - 0.018 * (k + 1)
        P.sweep_ring(Vector((c.x, c.y, zb)), (0, 0, 1), [(r1, 0.004 + 0.004 * k), (r0, 0.008 + 0.004 * k), (r0, 0.010 + 0.004 * k), (r1, 0.006 + 0.004 * k)], "chrome", n=48)
    P.cyl(Vector((c.x, c.y, zb + 0.006)), (0, 0, 1), 0.012, 0.012, "raw_steel", n=16, centred=False)
    P.cyl(Vector((c.x, c.y, zb + 0.018)), (0, 0, 1), 0.009, 0.012, "lamp_lens", n=16, centred=False)
    # The lens: clear glass, faceted flutes on its face, a plain centre spot.
    P.cyl(Vector((c.x, c.y, zb + 0.030)), (0, 0, 1), 0.106, 0.003, "lamp_lens", n=64, bevel=0.0006, centred=False)
    for k in range(11):
        x = -0.09 + 0.018 * k
        if abs(x) < 0.02:
            continue
        h = math.sqrt(max(0.0, 0.1 ** 2 - x ** 2))
        P.hull([(c.x + x + dx, c.y + yy, zb + 0.033 + dz) for yy in (-h, h) for (dx, dz) in ((-0.008, 0.0), (0.008, 0.0), (-0.004, 0.0018), (0.004, 0.0018))], "lamp_lens", 0.0)
    P.cyl(Vector((c.x, c.y, zb + 0.033)), (0, 0, 1), 0.022, 0.002, "lamp_lens", n=24, centred=False)


# ---------------------------------------------------------------------------------------------------------
# Front bumper: a heavy C-channel (web forward, flanges back to the frame), its ends cut at 45 degrees and
# capped, gussets inside, the fitting bolts on the web, welds at the caps.
# ---------------------------------------------------------------------------------------------------------
def build_bumper():
    P = T.part("bumper")
    BT = BUMPER_TOP       # its top, under the headlamps' lenses (was 1.12: it hid their bottom edge)
    t = 0.008
    x0 = 1.22
    F = 3.415
    P.box((-x0 + 0.06, 0.82, F - t), (x0 - 0.06, BT, F), "paint", 0.002)
    for y0 in (0.82, BT - t):
        P.box((-x0 + 0.06, y0, 3.30), (x0 - 0.06, y0 + t, F), "paint", 0.002)
    for s in (1, -1):
        # The chamfered end: a 45 degree web and the end cap.
        P.hull([(s * (x0 - 0.06), y, F) for y in (0.82, BT)] + [(s * x0, y, F - 0.06) for y in (0.82, BT)]
               + [(s * (x0 - 0.06 - t * 0.7), y, F - t) for y in (0.82, BT)] + [(s * (x0 - t * 0.7), y, F - 0.06 - t * 0.7) for y in (0.82, BT)], "paint", 0.002)
        for y0 in (0.82, BT - t):
            P.hull([(s * (x0 - 0.06), y, z) for y in (y0, y0 + t) for z in (3.30, F)] + [(s * x0, y, z) for y in (y0, y0 + t) for z in (3.30, F - 0.06)], "paint", 0.002)
        P.box((s * x0, 0.82, 3.30), (s * (x0 - t), BT, F - 0.06), "paint", 0.0015)
        P.weld((s * (x0 - 0.06), BT, F), (s * x0, BT, F - 0.06), "paint", w=0.008, h=0.003)
        P.weld((s * (x0 - 0.06), 0.82, F), (s * x0, 0.82, F - 0.06), "paint", w=0.008, h=0.003, n=(0, -1, 0))
        for x in (s * 0.30, s * 0.80):
            P.box((x - 0.005, 0.828, 3.31), (x + 0.005, BT - 0.008, F - t), "paint", 0.001)
            P.weld((x, 0.828, F - t), (x, BT - 0.008, F - t), "paint", w=0.006, h=0.0025, n=(0, 0, -1))
    for b in T.bolts("bumper"):
        P.bolt((b.x, b.y, F), (0, 0, 1), "paint", s=0.020, h=0.005, stud=0)
    for x in (-1.0, -0.15, 0.15, 1.0):
        for y in (0.88, 1.00):
            P.bolt((x, y, F), (0, 0, 1), "paint", s=0.016, h=0.004, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Front wings: the faceted arch (Dead Iron's own: flat facets, no curves) in 3 mm sheet, its outer and inner
# edges turned down, rivet lines, and two flat-bar stays down to the frame with bolted feet.
# ---------------------------------------------------------------------------------------------------------
WING = [(1.11, 1.02), (1.23, 1.38), (1.49, 1.50), (2.41, 1.50), (2.67, 1.38), (2.79, 1.02)]   # (z, top y)


def build_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    xi, xo, t = 0.744, 1.266, 0.003
    for (z0, y0), (z1, y1) in zip(WING[:-1], WING[1:]):
        d = Vector((0, y1 - y0, z1 - z0)).normalized()
        nrm = Vector((0, d.z, -d.y)) if z1 > z0 else Vector((0, -d.z, d.y))
        if nrm.y < 0:
            nrm = -nrm
        q = [(X(xi), y0, z0), (X(xo), y0, z0), (X(xo), y1, z1), (X(xi), y1, z1)]
        slab(P, q, nrm, t, "paint", 0.0)
        # The edges turned down: 30 mm outside, 20 mm inside.
        for (xa, xb, h) in ((xo - 0.003, xo + 0.003, 0.03), (xi - 0.003, xi + 0.001, 0.02)):
            P.hull([(X(x), y - hh, z) for x in (xa, xb) for (y, z) in ((y0, z0), (y1, z1)) for hh in (0.0, h)], "paint", 0.0)
        # Rivets along the outer lip.
        L = (Vector((0, y1, z1)) - Vector((0, y0, z0))).length
        k = max(1, int(L / 0.07))
        for i in range(1, k):
            f = i / k
            P.rivet((X(xo + 0.003), y0 + (y1 - y0) * f - 0.015, z0 + (z1 - z0) * f), (s, 0, 0), "paint", r=0.0036)
    # A pressed rib along the top facet.
    P.hull([(X(x), y, z) for z in (1.52, 2.38) for (x, y) in ((0.96, 1.50), (0.97, 1.505), (1.03, 1.505), (1.04, 1.50))], "paint", 0.0006)
    # Stays: a flat bar from the frame (x 0.47) up to the wing's underside, bolted at both ends.
    for z in (1.45, 2.45):
        ytop = 1.47 if z < 2 else 1.47
        P.beam((X(0.48), 0.995, z), (X(0.905), ytop - 0.012, z), 0.04, 0.008, "paint_frame", up=(0, 0, 1))
        P.box((X(0.468), 0.986, z - 0.02), (X(0.476), 1.04, z + 0.02), "paint_frame", 0.001)
        P.box((X(0.87), ytop - 0.012, z - 0.02), (X(0.914), ytop - 0.003, z + 0.02), "paint_frame", 0.001)
        P.bolt((X(0.476), 1.015, z), (s, 0, 0), "paint_frame", s=0.012, h=0.005, stud=0)
        P.bolt((X(0.892), ytop - 0.012, z), (0, -1, 0), "paint_frame", s=0.012, h=0.005, stud=0)


# ---------------------------------------------------------------------------------------------------------
# Rear-view mirrors: rectangular heads (the person, 2 Dec: "make rear view mirrors rectangular again (remember
# rugged and industrial)"): a pressed steel back, the glass in a steel rim, two tubular arms and a brace from
# foot plates bolted to the cab's front corner (the bolts where vehicle.json has them).
# ---------------------------------------------------------------------------------------------------------
def build_mirror(P, s):
    X = lambda x: s * x  # noqa: E731
    hx0, hx1, hy0, hy1 = 1.517, 1.683, 2.33, 2.83
    zb, zf = 3.149, 3.19
    P.hull([(X(x), y, z) for x in (hx0, hx1) for y in (hy0, hy1) for z in (zb + 0.004, zf - 0.008)]
           + [(X(x), y, zf) for x in (hx0 + 0.012, hx1 - 0.012) for y in (hy0 + 0.012, hy1 - 0.012)], "paint_frame", 0.002)
    # The rim round the glass (facing back) and the glass.
    P.box((X(hx0), hy0, zb - 0.002), (X(hx1), hy0 + 0.008, zb + 0.004), "paint_frame", 0.0006)
    P.box((X(hx0), hy1 - 0.008, zb - 0.002), (X(hx1), hy1, zb + 0.004), "paint_frame", 0.0006)
    P.box((X(hx0), hy0 + 0.008, zb - 0.002), (X(hx0 + 0.008), hy1 - 0.008, zb + 0.004), "paint_frame", 0.0006)
    P.box((X(hx1 - 0.008), hy0 + 0.008, zb - 0.002), (X(hx1), hy1 - 0.008, zb + 0.004), "paint_frame", 0.0006)
    P.box((X(hx0 + 0.008), hy0 + 0.008, 3.146), (X(hx1 - 0.008), hy1 - 0.008, zb + 0.002), "raw_steel", 0.0)
    # Foot plates (two, on the cab's front corner) and their bolts.
    for (ya, yb) in ((2.362, 2.432), (2.728, 2.798)):
        P.box((X(1.219), ya, 3.147), (X(1.227), yb, 3.193), "black_metal", 0.0012)
    for b in T.bolts(P.id):
        P.bolt((X(1.227), b.y, b.z), (s, 0, 0), "black_metal", s=0.010, h=0.004, stud=0, washer=True)
    # Arms: round tube (a real tube) out to the head's clamps; a diagonal brace between them.
    for y in (2.397, 2.763):
        P.cyl((X(1.227 + 0.149), y, 3.17), (s, 0, 0), 0.010, 0.298, "paint_frame", n=12)
        P.box((X(1.505), y - 0.015, 3.155), (X(1.535), y + 0.015, 3.185), "paint_frame", 0.002)
        P.bolt((X(1.52), y, 3.185), (0, 0, 1), "raw_steel", s=0.009, h=0.004, stud=0, washer=False)
    P.beam((X(1.28), 2.41, 3.17), (X(1.50), 2.755, 3.17), 0.012, 0.012, "paint_frame", up=(0, 0, 1))


# ---------------------------------------------------------------------------------------------------------
# Lockers (along the deck): a folded box (back, floor, top, end walls, two dividers), the door openings' seals
# (the doors are their own parts, lockerDoor*), the overhanging lid with its drip lip, rivets.
# ---------------------------------------------------------------------------------------------------------
def build_lockers(P, s):
    X = lambda x: s * x  # noqa: E731
    z0, z1 = -2.35, -0.05
    P.box((X(0.70), 1.50, z0), (X(0.73), 2.148, z1), "paint", 0.0015)          # back wall (a box section)
    P.box((X(0.704), 1.50, z0), (X(1.248), 1.53, z1), "paint", 0.0015)          # floor
    P.box((X(0.704), 2.12, z0), (X(1.248), 2.148, z1), "paint", 0.0015)         # top
    for (za, zb) in ((z0, z0 + 0.05), (-1.605, -1.555), (-0.845, -0.795), (z1 - 0.05, z1)):
        P.box((X(0.704), 1.53, za), (X(1.248), 2.12, zb), "paint", 0.0015)
    # The doors are parts of their own now (lockerDoor*: fo.build_locker_door, top-hinged, they open); here the
    # seals round each opening, the fixed hinge leaves, floor mats and the stays' catches.
    fo.locker_trim(P, s)
    # Lid: overhanging plate with a drip lip; rivets along it.
    P.box((X(0.68), 2.15, -2.37), (X(1.27), 2.19, -0.03), "paint", 0.002)
    P.box((X(1.266), 2.125, -2.37), (X(1.27), 2.15, -0.03), "paint", 0.0008)
    P.rivets((X(1.27), 2.17, -2.34), (X(1.27), 2.17, -0.06), 0.09, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(1.248), 1.515, -2.33), (X(1.248), 1.515, -0.07), 0.09, (s, 0, 0), "paint", r=0.0038)
    # At the back end, on the lid: the strap anchor (a black steel block bolted down) and its forged ring.
    xa, xb = sorted((X(0.851), X(1.089)))
    P.box((xa, 2.19, -2.353), (xb, 2.262, -2.147), "black_metal", 0.004)
    P.box((xa + 0.01, 2.262, -2.343), (xb - 0.01, 2.27, -2.157), "black_metal", 0.002)
    for x in (xa + 0.025, xb - 0.025):
        for z in (-2.33, -2.17):
            P.bolt((x, 2.27, z), (0, 1, 0), "black_metal", s=0.014, h=0.006, stud=0.006)
    P.box((X(0.952) - 0.02, 2.27, -2.312), (X(0.952) + 0.02, 2.29, -2.282), "raw_steel", 0.003)
    P.tube(Vector((X(0.952), 2.248, -2.297)), (0, 0, 1), 0.062, 0.048, 0.014, "raw_steel", n=20)
    for b in T.bolts(P.id):
        if b.y > 2.0:     # the two on the lid (the others are under the floor, out of sight)
            P.bolt((b.x, 2.19, b.z), (0, 1, 0), "paint", s=0.012, h=0.004, stud=0)


# ---------------------------------------------------------------------------------------------------------
# Mudflaps: a thick rubber sheet with moulded ribs and a clamp strip along its top.
# ---------------------------------------------------------------------------------------------------------
def build_flap(P, s):
    X = lambda x: s * x  # noqa: E731
    xa, xb = sorted((X(0.74), X(1.23)))
    P.box((xa, 0.5, -4.33), (xb, 1.45, -4.320), "rubber", 0.002)
    for k in range(6):
        x = xa + 0.05 + k * (xb - xa - 0.1) / 5
        P.box((x - 0.006, 0.54, -4.3205), (x + 0.006, 1.30, -4.312), "rubber", 0.002)
    P.box((xa, 1.33, -4.3205), (xb, 1.43, -4.312), "rubber", 0.002)
    for b in T.bolts(P.id):
        P.cyl((b.x, b.y, -4.312), (0, 0, 1), 0.011, 0.004, "rubber", n=10, centred=False)


# ---------------------------------------------------------------------------------------------------------
# Snorkel: a round pipe (a real pipe) on a bolted foot flange, two clamp bands with lugs, the mushroom head
# (faceted: 16 flats) with its rain skirt.
# ---------------------------------------------------------------------------------------------------------
def build_snorkel():
    P = T.part("snorkel")
    c = Vector((-0.5, 0.0, 1.05))
    P.cyl((c.x, 2.29, c.z), (0, 1, 0), 0.10, 0.02, "black_metal", n=16, centred=False)
    P.cyl((c.x, 2.31, c.z), (0, 1, 0), 0.075, 0.95, "black_metal", n=16, centred=False)
    for k in range(6):
        t = 2 * math.pi * (k + 0.5) / 6
        P.bolt((c.x + 0.088 * math.cos(t), 2.31, c.z + 0.088 * math.sin(t)), (0, 1, 0), "black_metal", s=0.012, h=0.005, stud=0.004)
    for y in (2.40, 2.98):
        P.cyl((c.x, y, c.z), (0, 1, 0), 0.081, 0.03, "black_metal", n=16)
        # A flat stay from the clamp band to the cab's back panel (under and over the window), with a foot
        # plate bolted to the panel: the pipe stood on nothing before.
        P.box((c.x - 0.02, y - 0.004, c.z + 0.07), (c.x + 0.02, y + 0.004, 1.4505), "black_metal", 0.001)
        P.box((c.x - 0.045, y - 0.03, 1.444), (c.x + 0.045, y + 0.03, 1.4505), "black_metal", 0.001)
        for dx in (-0.032, 0.032):
            P.bolt((c.x + dx, y + 0.015, 1.444), (0, 0, -1), "black_metal", s=0.010, h=0.004, stud=0.004, washer=False)
        P.box((c.x - 0.012, y - 0.015, c.z - 0.105), (c.x + 0.012, y + 0.015, c.z - 0.078), "black_metal", 0.001)
        P.bolt((c.x - 0.012, y, c.z - 0.092), (-1, 0, 0), "black_metal", s=0.010, h=0.004, stud=0.006, washer=False)
    P.cyl((c.x, 3.26, c.z), (0, 1, 0), 0.08, 0.02, "black_metal", n=16, centred=False)
    P.cyl((c.x, 3.28, c.z), (0, 1, 0), 0.14, 0.04, "black_metal", n=16, centred=False, r2=0.135)
    P.cyl((c.x, 3.32, c.z), (0, 1, 0), 0.135, 0.065, "black_metal", n=16, centred=False, r2=0.045)
    for k in range(8):
        t = 2 * math.pi * k / 8
        P.box((c.x + 0.09 * math.cos(t) - 0.006, 3.266, c.z + 0.09 * math.sin(t) - 0.006), (c.x + 0.09 * math.cos(t) + 0.006, 3.285, c.z + 0.09 * math.sin(t) + 0.006), "black_metal", 0.0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Seats (in `fixed`, as Dead Iron drew them): the cushions and backs of the two seats rebuilt as pleated canvas
# panels (flat pleats, chamfered welts), with headrests, on the old frames and in the same places.
# ---------------------------------------------------------------------------------------------------------
def seat(P, x0, x1):
    # Cushion: base pad and four pleats.
    P.box((x0, 1.952, 1.912), (x1, 2.075, 2.408), "canvas", 0.008)
    n, w = 4, (x1 - x0 - 0.02) / 4
    for k in range(n):
        xa = x0 + 0.01 + k * w
        P.hull([(xa + 0.004, 2.072, 1.925), (xa + w - 0.004, 2.072, 1.925), (xa + 0.004, 2.072, 2.395), (xa + w - 0.004, 2.072, 2.395),
                (xa + 0.012, 2.088, 1.935), (xa + w - 0.012, 2.088, 1.935), (xa + 0.012, 2.088, 2.385), (xa + w - 0.012, 2.088, 2.385)], "canvas", 0.002)
    # The cushion's steel pan and runners, standing on the seat box.
    xm = (x0 + x1) / 2
    P.box((xm - 0.16, 1.898, 2.0), (xm + 0.16, 1.954, 2.30), "black_metal", 0.004)
    for dx in (-0.13, 0.13):
        P.box((xm + dx - 0.012, 1.898, 1.995), (xm + dx + 0.012, 1.93, 2.305), "raw_steel", 0.002)
    # Back: a pad leaning on its frame, four horizontal pleats on the face.
    P.box((x0, 2.09, 1.754), (x1, 2.712, 1.905), "canvas", 0.008)
    h = (2.70 - 2.11) / 4
    for k in range(4):
        ya = 2.11 + k * h
        P.hull([(x0 + 0.012, ya + 0.004, 1.904), (x1 - 0.012, ya + 0.004, 1.904), (x0 + 0.012, ya + h - 0.004, 1.904), (x1 - 0.012, ya + h - 0.004, 1.904),
                (x0 + 0.02, ya + 0.012, 1.926), (x1 - 0.02, ya + 0.012, 1.926), (x0 + 0.02, ya + h - 0.012, 1.926), (x1 - 0.02, ya + h - 0.012, 1.926)], "canvas", 0.002)
    # Headrest on two posts.
    xm = (x0 + x1) / 2
    P.box((xm - 0.15, 2.735, 1.742), (xm + 0.15, 2.884, 1.840), "canvas", 0.008)
    for dx in (-0.09, 0.09):
        P.cyl((xm + dx, 2.725, 1.79), (0, 1, 0), 0.006, 0.03, "raw_steel", n=8)


# ---------------------------------------------------------------------------------------------------------
# Cab steps (in `fixed`): two channel stiles hung from the cab floor, two treads of serrated grip plate (rows of
# raised diamond teeth with drain slots between, the front edge folded down), bolted between the stiles.
# ---------------------------------------------------------------------------------------------------------
def is_old_step(tag, pts):
    if tag not in ("paint_frame", "raw_steel"):
        return False
    xs = [abs(p.x) for p in pts]
    return min(xs) > 0.975 and all(2.82 < p.z < 3.16 and p.y < 1.51 for p in pts)


def build_steps(S):
    for s in (1, -1):
        X = lambda x: s * x  # noqa: E731
        for zc in (2.84, 3.14):
            za, zb = zc - 0.016, zc + 0.016
            # Channel stile: web and two flanges, open towards the treads.
            zw = (za, za + 0.005) if zc < 3 else (zb - 0.005, zb)
            P0, P1 = sorted((X(1.234), X(1.266)))
            S.box((P0, 0.622, zw[0]), (P1, 1.5, zw[1]), "paint_frame", 0.001)
            for x in (1.234, 1.261):
                xa, xb = sorted((X(x), X(x + 0.005)))
                S.box((xa, 0.622, za), (xb, 1.5, zb), "paint_frame", 0.001)
            # Hanger plate at the top, bolted under the cab floor.
            S.box((P0 - 0.01, 1.488, za - 0.02), (P1 + 0.01, 1.5, zb + 0.02), "paint_frame", 0.0012)
        for y in (0.62, 1.08):
            xa, xb = sorted((X(0.98), X(1.27)))
            S.box((xa, y, 2.856), (xb, y + 0.004, 3.124), "raw_steel", 0.001)                     # the plate
            S.box((xa, y - 0.03, 3.120), (xb, y + 0.004, 3.124), "raw_steel", 0.001)              # front lip
            S.box((xa, y - 0.03, 2.856), (xb, y + 0.004, 2.860), "raw_steel", 0.001)              # back lip
            # Serrated teeth: diamonds in staggered rows, slots between the rows.
            n_x, n_z = 9, 8
            for i in range(n_x):
                for j in range(n_z):
                    x = xa + 0.018 + (xb - xa - 0.036) * (i + (0.5 if j % 2 else 0.0)) / n_x
                    if x > xb - 0.012:
                        continue
                    z = 2.872 + (3.108 - 2.872) * j / (n_z - 1)
                    S.hull([(x - 0.009, y + 0.004, z), (x + 0.009, y + 0.004, z), (x, y + 0.004, z - 0.009), (x, y + 0.004, z + 0.009),
                            (x - 0.004, y + 0.011, z), (x + 0.004, y + 0.011, z), (x, y + 0.011, z - 0.004), (x, y + 0.011, z + 0.004)], "raw_steel", 0.0)
            for j in range(n_z - 1):
                z = 2.872 + (3.108 - 2.872) * (j + 0.5) / (n_z - 1)
                S.box((xa + 0.02, y + 0.0035, z - 0.004), (xb - 0.02, y + 0.0045, z + 0.004), "paint_frame", 0.0)
            # Bolted to the stiles' webs through angle cleats.
            for zc in (2.84, 3.14):
                for x in (X(1.24), X(1.255)):
                    S.bolt((x, y + 0.004, zc + (0.022 if zc < 3 else -0.022)), (0, 1, 0), "raw_steel", s=0.010, h=0.004, stud=0, washer=False)


def build_fixtures():
    """Dead Iron's `fixtures` without the locker doors and their handles (the rebuilt lockers have their own)."""
    ob = T.import_old("fixtures")

    def keep(tag, pts):
        xs = [abs(p.x) for p in pts]
        door = tag == "paint" and min(xs) > 1.244 and max(xs) < 1.26 and all(1.55 < p.y < 2.13 and -2.31 < p.z < -0.09 for p in pts)
        handle = tag == "raw_steel" and min(xs) > 1.258 and max(xs) < 1.282 and all(1.80 < p.y < 1.85 for p in pts)
        return not (door or handle)
    ob = T.drop_pieces(ob, "fixtures", keep)
    S = T.part("fixtures")
    stays(S)
    if not S.pieces:
        return ob
    so = S.build()
    so.location = (0, 0, 0)
    return kv.join([ob, so])


def build_fixed():
    ob = T.import_old("fixed")
    T.drop_pieces(ob, "fixed", lambda tag, pts: tag != "canvas" and not is_old_step(tag, pts) and not is_old_drum(tag, pts))
    S = T.part("fixed")
    for (x0, x1) in ((-0.86, -0.34), (0.29, 0.81)):
        seat(S, x0, x1)
    build_steps(S)
    build_deck_winch(S)
    stays(S)
    so = S.build()
    so.location = (0, 0, 0)
    return kv.join([ob, so])


# ---------------------------------------------------------------------------------------------------------
# Wheels: a round mud tyre (96 sectors: it shades as a circle) with chevron lugs over the shoulders and moulded
# sidewalls, on a pressed steel disc wheel with hand holes, a bolted lock ring, the hub and its cap, the five
# wheel nuts where vehicle.json has them, the brass valve, two clip-on balance weights.
# ---------------------------------------------------------------------------------------------------------
TYRE_R, TYRE_W, RIM_R = 0.628, 0.412, 0.33


def build_wheel(P, s=None):
    """The shared round wheel (kit_running), on the brake drum's face (x 0.822)."""
    c = Vector(T.pivot(P.id))
    s = 1.0 if c.x > 0 else -1.0
    kr.build_wheel(P, tuple(c), s, TYRE_R, TYRE_W, rim_r=RIM_R, studs=[tuple(b) for b in T.bolts(P.id)], hub_face=0.822 - abs(c.x))


# ---------------------------------------------------------------------------------------------------------
# Cable wound on a drum: layers of turns (round: a real wire rope), each turn a ring of rope laid beside the last.
# ---------------------------------------------------------------------------------------------------------
def wind(P, c, x0, x1, r_core, d, layers, tag, n=40):
    """Rope of diameter d wound on a drum about x through c, between x0 and x1, `layers` deep."""
    k = int((x1 - x0) / d)
    for L in range(layers):
        R = r_core + d / 2 + L * d * 0.87
        off = (d / 2) * (L % 2)
        for i in range(k - (L % 2)):
            x = x0 + d / 2 + off + i * d
            prof = [(R + d / 2 * math.cos(2 * math.pi * j / 6), d / 2 * math.sin(2 * math.pi * j / 6)) for j in range(6)]
            P.sweep_ring(Vector((x, c.y, c.z)), (1, 0, 0), prof, tag, n=n)


# ---------------------------------------------------------------------------------------------------------
# Front winches (upgrades on the bumper): a base plate, two end frames with bearing bosses, the gearbox on one
# end and the clutch lever on the other, the drum with its flanges and the wire rope wound on it in layers, the
# rope's tail out to the front, tie rods, and the front tie plates carrying the fitting bolts.
# ---------------------------------------------------------------------------------------------------------
def build_winch(P):
    """The shared winch (kit_upgrades): wound drum, motor, gearbox, roller fairlead and hook, on a plate bolted
    to the bumper's face."""
    b = T.parts[P.id]["bounds"]
    ku.winch(P, b["min"], b["max"], 3.42, (0.82, 0.90), direction=1)


def build_fairlead(P, roller):
    """The longer cable (or the rope) as a hank coiled and tied, hung on a bracket on the winch (as the Scout's)."""
    b = T.parts[P.id]["bounds"]
    lo, hi = b["min"], b["max"]
    yc = (lo[1] + hi[1]) / 2 + 0.006
    dd = 0.009 if roller else 0.012
    r = (hi[1] - lo[1]) / 2 - dd
    ku.hank(P, (0.0, yc, lo[2] + 0.004 + dd * 2.2), (0, 0, 1), r, dd, loops=5, tag="raw_steel", tie="paint_frame")
    P.box((-0.025, lo[1] + 0.002, lo[2]), (0.025, lo[1] + 0.014, hi[2] - 0.002), "paint_frame", 0.002)


# ---------------------------------------------------------------------------------------------------------
# Roof rack (upgrade): raised on four legs bolted to the roof, the rack clamped onto them (the fitting bolts where
# vehicle.json has them), box-section rails, slats, and upright posts with strap loops for tying loads down.
# ---------------------------------------------------------------------------------------------------------
def build_roof_rack():
    """The shared rack (kit_upgrades) held well clear of the roof: four legs bolted to the roof panel carry its
    clamps, so the rails sit where vehicle.json has the fitting bolts (y 3.2785)."""
    P = T.part("upg_roofRack")
    b = T.parts["upg_roofRack"]["bounds"]
    bp = T.bolts("upg_roofRack")
    fx, fz = sorted({round(q.x, 4) for q in bp}), sorted({round(q.z, 4) for q in bp})
    base = bp[0].y - 0.055
    for x in fx:
        for z in fz:
            P.box((x - 0.03, 3.12, z - 0.045), (x + 0.03, 3.128, z + 0.045), "black_metal", 0.0015)
            for (dx, dz) in ((-0.02, -0.034), (0.02, -0.034), (-0.02, 0.034), (0.02, 0.034)):
                P.bolt((x + dx, 3.128, z + dz), (0, 1, 0), "raw_steel", s=0.009, h=0.004, stud=0.003)
            P.box((x - 0.0175, 3.128, z - 0.0175), (x + 0.0175, base + 0.002, z + 0.0175), "black_metal", 0.002)
            P.box((x - 0.03, base - 0.004, z - 0.04), (x + 0.03, base + 0.001, z + 0.04), "black_metal", 0.001)
    ku.roof_rack(P, b["min"], b["max"], base, feet_x=fx, feet_z=fz, pad=None)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# The recovery winch on the deck (in `fixed`): the old drum taken off and a real one put on its base: two shaped
# end frames, the drum's flanges, the wire rope wound on in four layers, the gearbox and hydraulic motor at the
# right end, the band brake, tie bars, bolts.
# ---------------------------------------------------------------------------------------------------------
def is_old_drum(tag, pts):
    return tag == "paint_engine" and all(-0.4 < p.x < 0.4 and 1.46 < p.y < 2.14 and -1.59 < p.z < -0.91 for p in pts)


def build_deck_winch(S):
    c = Vector((0.0, 1.80, -1.25))
    for sx in (1, -1):
        x = sx * 0.37
        S.hull([(x + dx, y, z) for dx in (-0.01, 0.01) for (y, z) in ((1.56, -1.56), (1.56, -0.94), (2.06, -1.14), (2.06, -1.36))], "paint_engine", 0.003)
        S.cyl((x + sx * 0.012, c.y, c.z), (1, 0, 0), 0.07, 0.016, "raw_steel", n=32)
        for k in range(6):
            t = 2 * math.pi * k / 6
            S.bolt((x + sx * 0.02, c.y + 0.055 * math.sin(t), c.z + 0.055 * math.cos(t)), (sx, 0, 0), "raw_steel", s=0.012, h=0.005, stud=0.004, washer=False)
        for z in (-1.52, -0.98):
            S.bolt((x + sx * 0.01, 1.56, z), (0, 1, 0), "raw_steel", s=0.018, h=0.008, stud=0.008)
    for x in (-0.33, 0.33):
        S.cyl((x, c.y, c.z), (1, 0, 0), 0.24, 0.016, "paint_engine", n=64)
    S.cyl((0, c.y, c.z), (1, 0, 0), 0.13, 0.64, "raw_steel", n=64)
    wind(S, c, -0.322, 0.322, 0.13, 0.016, 4, "raw_steel", n=64)
    # Band brake round the left flange, gearbox and motor on the right end.
    S.tube(Vector((0.355, c.y, c.z)), (1, 0, 0), 0.252, 0.244, 0.03, "black_metal", n=48)
    S.box((-0.39, 1.56, -1.36), (-0.378, 1.86, -1.14), "black_metal", 0.003)
    for (y0, y1, z0, z1) in ((1.60, 1.70, -1.20, -1.08),):
        S.box((0.38, y0, z0), (0.39, y1, z1), "black_metal", 0.002)
    # Tie bars and the rope's lead off the top of the drum.
    for (y, z) in ((1.60, -1.50), (1.60, -1.00), (2.02, -1.25)):
        S.cyl((0, y, z), (1, 0, 0), 0.018, 0.72, "paint_engine", n=16)


# ---------------------------------------------------------------------------------------------------------
# Tyre upgrades (drawn on every wheel from one mesh, so symmetric about the wheel's centre plane): road tyres
# (ribbed), all-terrain (staggered blocks), mud (deep chevrons), the chains (side chains of links and cross
# chains over the tread), and the twin rears (a second wheel outboard on a spacer, with its own nuts).
# ---------------------------------------------------------------------------------------------------------
def build_tyre_upgrade(P, pattern, R, W, depth):
    c = Vector(T.pivot(P.id))
    kw.tyre_carcass(P, c, 1.0, R, W, RIM_R)
    kw.tread(P, c, 1.0, R, W, pattern, depth=depth)


def link(P, a, b, w, d, tag, flat):
    """One chain link from a to b: an oval loop of round bar (four bars), lying flat or standing up."""
    a, b = Vector(a), Vector(b)
    ax = (b - a).normalized()
    side = flat.cross(ax).normalized() if flat.cross(ax).length > 1e-6 else Vector((0, 1, 0))
    for sg in (-1, 1):
        P.beam(a + side * sg * w / 2, b + side * sg * w / 2, d, d, tag, up=flat)
    for p in (a, b):
        P.beam(p - side * w / 2, p + side * w / 2, d, d, tag, up=flat)


def build_chains(P):
    c = Vector(T.pivot(P.id))
    R = TYRE_R - 0.005
    n_side = 72
    for x in (c.x - 0.21, c.x + 0.21):
        for k in range(n_side):
            t0, t1 = 2 * math.pi * k / n_side, 2 * math.pi * (k + 1.15) / n_side
            a = kw._pt(Vector((x, c.y, c.z)), 1.0, 0.555, t0, 0.0)
            b = kw._pt(Vector((x, c.y, c.z)), 1.0, 0.555, t1, 0.0)
            link(P, a, b, 0.012, 0.0045, "raw_steel", Vector((1, 0, 0)) if k % 2 else ((a - c) - Vector((a.x - c.x, 0, 0))).normalized())
    for k in range(10):
        t = 2 * math.pi * k / 10
        n = 9
        for i in range(n):
            a0 = -0.21 + 0.42 * i / n
            a1 = -0.21 + 0.42 * (i + 1.1) / n
            a = kw._pt(c, 1.0, R + 0.008, t, a0)
            b = kw._pt(c, 1.0, R + 0.008, t, a1)
            radial = Vector((0, math.sin(t), math.cos(t)))
            link(P, a, b, 0.014, 0.005, "raw_steel", radial if i % 2 else Vector((0, math.cos(t), -math.sin(t))))
        for x in (-0.21, 0.21):
            a = kw._pt(c, 1.0, R + 0.008, t, x)
            b = kw._pt(c, 1.0, 0.56, t + 0.02, x)
            P.beam(a, b, 0.006, 0.006, "raw_steel", up=(1, 0, 0))


def build_twin(P, s):
    """The outboard twin: the shared wheel at 0.468 m out, on a spacer drum from the inner wheel's centre."""
    piv = Vector(T.pivot("wheel2"))
    piv.x *= s
    c = piv + Vector((s * 0.468, 0, 0))
    studs = [(piv.x + s * b[0], piv.y + b[1], piv.z + (b[2] if s > 0 else -b[2])) for b in T.parts["upg_twinRears"]["bolts"]]
    kr.build_wheel(P, tuple(c), s, TYRE_R, 0.40, rim_r=RIM_R, studs=studs, hub_face=-0.06, valve_tag="raw_steel")
    kw.ring(P, piv, s, [(0.066, 0.086), (0.13, 0.086), (0.13, 0.42), (0.066, 0.42)], "black_metal", 64)


# ---------------------------------------------------------------------------------------------------------
# Round 2: nothing hangs in the air. The add-ons the kit has (kit_upgrades) are built with it; the other add-ons
# and the engine bay and running gear pieces keep their refined old shape (kit_refine). Each then gets the stays
# find_brackets.py found for it (drover_brackets.json: from each loose piece to the nearest of the truck): a round
# stay with a hex flange at each end, or a spacer boss where the gap is under 35 mm.
# ---------------------------------------------------------------------------------------------------------
BRACKETS_FILE = os.path.join(HERE, "drover_brackets.json")
BRACKETS = json.load(open(BRACKETS_FILE)) if os.path.exists(BRACKETS_FILE) else {}
BUMPER_FACE, BUMPER_TOP, ROOF_PLATE, ROOF_PANEL = 3.42, 1.06, 3.08, 3.12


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
            continue
        P.cyl((a + b) / 2, u, 0.011, L + 0.008, tag, n=12)
        for (q, d) in ((a, u), (b, -u)):
            P.cyl(q - d * 0.003, d, 0.024, 0.009, tag, n=6, centred=False)


def _box(pid):
    b = T.parts[pid]["bounds"]
    return b["min"], b["max"]


KIT = {
    "upg_roofLampBar": lambda P, lo, hi: ku.lamp_bar(P, lo, hi, ROOF_PANEL, n_lamps=4),
    "upg_airHorns": lambda P, lo, hi: (ku.air_horns(P, lo, hi, ROOF_PLATE),
                                       P.box((lo[0] + 0.01, ROOF_PLATE, lo[2] + 0.02), (hi[0] - 0.01, ROOF_PLATE + 0.004, hi[2] - 0.02), "paint_frame", 0.001)),
    "upg_floodLamps": lambda P, lo, hi: ku.front_lamps(P, lo, hi, BUMPER_TOP, 3.36, n=2),
    "upg_oilCooler": lambda P, lo, hi: ku.oil_cooler(P, lo, hi, BUMPER_TOP),
    "upg_bullbar": lambda P, lo, hi: ku.bullbar(P, lo, hi, BUMPER_FACE, [tuple(b) for b in T.bolts("upg_bullbar")]),
    "upg_rearWinch": lambda P, lo, hi: ku.winch(P, lo, hi, hi[2], (lo[1], hi[1]), direction=-1),
}
ROUND2 = list(KIT) + [
    "upg_wirelessSet", "upg_jerryRack", "upg_longBoom", "upg_recoverySpade", "upg_twinBoom", "upg_longRangeTank",
    "upg_sumpGuard", "upg_plankMounts", "upg_dozerBlade", "upg_secondBattery", "upg_outriggers", "upg_stabiliserLegs",
    "upg_underlift", "upg_workLamps", "upg_partsDavit", "upg_counterweight", "upg_coldStart", "upg_stackExhaust",
    "upg_crawlerBox", "upg_overdrive", "upg_exhaustBrake", "upg_heaterDemister", "upg_oilTempGauge", "upg_tiltGauge",
    "upg_wadeGauge", "engine", "reliefValve", "shaft0", "shaft1"] + ["glow%d" % i for i in range(6)] \
    + ["injector%d" % i for i in range(6)] + ["damper%d" % i for i in range(6)]


def build_round2(only):
    out = []
    for pid in ROUND2:
        if only and pid not in only:
            continue
        P = T.part(pid)
        if pid in KIT:
            KIT[pid](P, *_box(pid))
        else:
            kf.refine(P, os.path.join(T.old_dir, T.parts[pid]["file"]))
        stays(P)
        out.append(P)
    return out


# ---------------------------------------------------------------------------------------------------------
# The 15 Dec 2026 fit-out (the person's Wetherby feedback; Tools/vehicles/rebuild/drover_fit.py): applied to the
# parts as they stand (fixed, fixtures and shell carry later tools' work: searchlight, beacons, the crane split),
# once; each part's guard says whether it is already done.
# ---------------------------------------------------------------------------------------------------------
def spot_spacers(P):
    """The spot lamps' feet sat on the bumper's old top (1.12): a spacer block under each, down to its top."""
    for s in (1, -1):
        xa, xb = sorted((s * 1.005, s * 1.055))
        P.box((xa, BUMPER_TOP, 3.31), (xb, 1.122, 3.41), "paint_frame", 0.002)


def _pieces(ob, pid):
    piv = T.pivot(pid)
    me = ob.data
    bm = kv.bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    mats = [m.name.split(".")[0] for m in me.materials]
    return bm, [(mats[c[0].material_index], c, [kv.d_of(v.co, piv) for f in c for v in f.verts]) for c in kv.components(bm)]


def move_pieces(ob, pid, pick, d):
    """Move the connected pieces of an imported part for which pick(tag, points) by d (design frame)."""
    bm, comps = _pieces(ob, pid)
    dd = ks.D(*d)
    n = 0
    for tag, c, pts in comps:
        if pick(tag, pts):
            for v in {v for f in c for v in f.verts}:
                v.co += dd
            n += 1
    bm.to_mesh(ob.data)
    bm.free()
    return n


def has_tag(ob, tag):
    return any(m.name.split(".")[0] == tag for m in ob.data.materials)


def inside(pts, lo, hi, mirror=False):
    for p in pts:
        x = abs(p.x) if mirror else p.x
        if not (lo[0] <= x <= hi[0] and lo[1] <= p.y <= hi[1] and lo[2] <= p.z <= hi[2]):
            return False
    return True


def fitout_fixed():
    """fixed: the old spare tyre off (the spare is a part now), the old cab steps off (at the hinge end), the
    bumper's lifting eyes down onto its new top; on: the legs' outrigger boxes and control boxes, the remote's
    holder, the side carriers, the tank's and battery box's hangers, the new cab steps, the spare's carrier and
    the boom's rest."""
    ob = T.import_old("fixed")
    if has_tag(ob, "paint_yellow"):
        print("fixed: fit-out already done")
        bpy.data.objects.remove(ob)
        return None
    T.drop_pieces(ob, "fixed", lambda tag, pts: not (is_old_step(tag, pts) or (tag == "rubber" and inside(pts, (-0.1, 1.5, 0.95), (1.26, 2.85, 1.42)))))
    n = move_pieces(ob, "fixed", lambda tag, pts: tag == "raw_steel" and inside(pts, (0.66, 1.09, 3.29), (0.84, 1.15, 3.47), True), (0, BUMPER_TOP - 1.12, 0))
    assert n, "no lifting eyes found"
    S = T.part("fixed")
    for fn in (fo.leg_boxes, fo.control_boxes, fo.remote_holder, fo.side_carriers, fo.hangers, fo.cab_steps, fo.spare_carrier, fo.boom_rest):
        fn(S)
    so = S.build()
    so.location = (0, 0, 0)
    return kv.join([ob, so])


def fitout_fixtures():
    """fixtures: the old black carriers across the locker doors and the old handles' clips (they z-fought with
    the doors) off."""
    ob = T.import_old("fixtures")

    def old(tag, pts):
        return tag == "black_metal" and min(abs(p.x) for p in pts) > 1.14 and inside(pts, (1.14, 1.5, -2.75), (1.6, 2.1, 0.05), True)
    bm, comps = _pieces(ob, "fixtures")
    n = sum(1 for tag, c, pts in comps if old(tag, pts))
    bm.free()
    if not n:
        print("fixtures: fit-out already done")
        bpy.data.objects.remove(ob)
        return None
    print("fixtures: %d old carrier/handle pieces off" % n)
    return T.drop_pieces(ob, "fixtures", lambda tag, pts: not old(tag, pts))


def fitout_shell():
    """shell: the old spare's disc (drawn on the shell) off."""
    ob = T.import_old("shell")

    def old(tag, pts):
        return tag == "paint" and inside(pts, (0.2, 1.8, 0.95), (0.95, 2.55, 1.42))
    bm, comps = _pieces(ob, "shell")
    n = sum(1 for tag, c, pts in comps if old(tag, pts))
    bm.free()
    if not n:
        print("shell: fit-out already done")
        bpy.data.objects.remove(ob)
        return None
    return T.drop_pieces(ob, "shell", lambda tag, pts: not old(tag, pts))


def fitout_spot_lamps():
    """upg_spotLamps (refine_rest.py's): its feet sat on the bumper's old top; a spacer under each."""
    ob = T.import_old("upg_spotLamps")
    bm, comps = _pieces(ob, "upg_spotLamps")
    low = min(p.y for tag, c, pts in comps for p in pts)
    bm.free()
    if low < 1.1:
        print("upg_spotLamps: fit-out already done")
        bpy.data.objects.remove(ob)
        return None
    S = T.part("upg_spotLamps")
    spot_spacers(S)
    so = S.build()
    so.location = (0, 0, 0)
    return kv.join([ob, so])


def fitout_parts():
    """The new parts: the six locker doors, the spare wheel."""
    out = []
    for side in (1, -1):
        for k in range(3):
            P = T.part(DF.door_id(side, k))
            fo.build_locker_door(P, side, k)
            out.append(P)
    out.append(fo.build_spare(T, TYRE_R, TYRE_W, RIM_R))
    return out


def fitout_movers(only):
    """The crane's and the legs' moving meshes (vehicle.json `moving` on fixtures and fixed)."""
    crane, cols = fo.build_crane(T)
    legs = fo.build_legs()
    lcols = T.colours("fixed")
    for mid, P in list(crane.items()) + list(legs.items()):
        if only and mid not in only:
            continue
        ob = P.build()
        ob.location = (0, 0, 0)
        kv.finish_mesh(ob, cols if mid.startswith("crane_") else lcols)
        kv.export(ob, mid, os.path.join(T.out, "parts"))
        print("%-14s %6d triangles" % (mid, kv.stats(ob)[0]))


def fitout(only):
    """`drover.py --fitout [--only ids]`: the fit-out alone (the parts it reshapes, its new parts and movers)."""
    parts = fitout_parts() + build_bumper() + T.pair("lockersL", "lockersR", build_lockers)
    for pid in ("upg_floodLamps", "upg_oilCooler"):
        parts += build_round2({pid})
    objs = {P.id: P.build() for P in parts if not only or P.id in only}
    for pid, fn in (("fixed", fitout_fixed), ("fixtures", fitout_fixtures), ("shell", fitout_shell), ("upg_spotLamps", fitout_spot_lamps)):
        if not only or pid in only:
            ob = fn()
            if ob is not None:
                objs[pid] = ob
    T.write(objs, only)
    fitout_movers(only)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    render = argv[argv.index("--render") + 1] if "--render" in argv else None
    only = kv.only_arg()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if "--fitout" in argv:
        fitout(only)
        return
    parts = []
    parts += build_cab_front()
    parts += T.pair("cabSideL", "cabSideR", build_cab_side)
    parts += T.pair("doorL", "doorR", build_door)
    parts += build_cab_back()
    parts += build_roof()
    parts += build_screen_frame()
    parts += T.pair("screenL", "screenR", build_screen)
    parts += build_grille()
    parts += T.pair("lampL", "lampR", build_lamp)
    parts += build_bumper()
    parts += T.pair("wingL", "wingR", build_wing)
    parts += T.pair("mirrorL", "mirrorR", build_mirror)
    parts += T.pair("lockersL", "lockersR", build_lockers)
    parts += T.pair("flapL", "flapR", build_flap)
    parts += build_snorkel()
    parts += build_roof_rack()
    for pid in ("upg_winchUprated", "upg_winchHeavy", "upg_winchElectric"):
        P = T.part(pid)
        build_winch(P)
        parts.append(P)
    for pid, roller in (("upg_ropeSynthetic", False), ("upg_cableLong", True)):
        P = T.part(pid)
        build_fairlead(P, roller)
        parts.append(P)
    for i in range(6):
        P = T.part("wheel%d" % i)
        build_wheel(P)
        parts.append(P)
    for pid, pattern, R, W, depth in (("upg_roadTyres", "road", 0.640, 0.36, 0.02), ("upg_allTerrainTyres", "allTerrain", 0.632, 0.36, 0.028),
                                      ("upg_mudTyres", "mud", 0.628, 0.36, 0.044)):
        P = T.part(pid)
        build_tyre_upgrade(P, pattern, R, W, depth)
        parts.append(P)
    P = T.part("upg_tyreChains")
    build_chains(P)
    parts.append(P)
    P = T.part("upg_twinRears")
    build_twin(P, 1.0)
    parts.append(P)
    parts += build_round2(only)
    parts += fitout_parts()
    objs = {P.id: P.build() for P in parts if not only or P.id in only}
    # The twin rears' mesh for the right-hand wheels (vehicle.json onWheels: upg_twinRears_w3), its frame at
    # wheel3's hub as the old one was.
    W3 = kv.Part("upg_twinRears", T.pivot("wheel3"), T.tags("upg_twinRears"))
    build_twin(W3, -1.0)
    w3 = W3.build()
    w3.location = (0, 0, 0)
    if not only or "upg_twinRears" in only:
        kv.finish_mesh(w3, T.colours("upg_twinRears"))
        kv.export(w3, "upg_twinRears_w3", os.path.join(T.out, "parts"))
    if not only or "fixed" in only:
        objs["fixed"] = build_fixed()
    if not only or "fixtures" in only:
        objs["fixtures"] = build_fixtures()
    T.write(objs, only)
    if render:
        T.save_blend(objs, os.path.join(render, "drover_rebuild.blend"))


if __name__ == "__main__":
    main()

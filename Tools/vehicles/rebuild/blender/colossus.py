"""The Strathmore Colossus rebuilt in Blender (vehicle rebuild stage B3; Docs/VehicleRebuild.md, after the Scout
pilot the person passed on 2 Dec 2026: "more detailed, but not so much different").

A 20-tonne six-wheeled ballast tractor: long flat bonnet between flat-topped front wings with the headlamps on
stands, a square cab with a roof visor, and the ballast box behind. Every rebuilt part keeps its place, pivot
and outline (Data/Vehicles/colossus/vehicle.json) and is made in the raw industrial style: flat plate, folded
sheet, box and channel section, hard chamfered edges, rivets, bolts and weld beads; round only where the real
thing is round (lamp bowls, hinge knuckles, tube, bolt heads).

    python3 Tools/vehicles/rebuild/blender/colossus.py [--render DIR]   (pip bpy 5.3; or blender -b --python)
    python3 Tools/vehicles/rebuild/colossus_finish.py                   (changes.json, then vehicle.json)

Writes Data/Vehicles/colossus/parts/<partId>.glb for the rebuilt parts; finish_vehicle.py copies the
old mesh across for the rest (chassis, running gear, engine bay, wheels, upgrades: the next round).
"""
import json
import math
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_refine as kf  # noqa: E402
import kit_upgrades as ku  # noqa: E402
import kit_vehicle as kv  # noqa: E402
from kit_vehicle import slab  # noqa: E402

T = kv.Truck("colossus")

# Surfaces the rebuilt parts gain (the person's detail list, 2 Dec 2026: "headlight lenses, chrome edges, trim
# lights, rubber around windows, windscreen wipers..."). colossus_finish.py lists them in changes.json
# "addSurfaces" so finish_vehicle.py gives each part the surface and the lock accepts it.
ADD = {
    "lampL": ["lamp_lens", "chrome"], "lampR": ["lamp_lens", "chrome"],
    "doorL": ["rubber", "chrome", "black_metal"], "doorR": ["rubber", "chrome", "black_metal"],
    "screen": ["rubber", "black_metal", "raw_steel"],
    "cabBack": ["rubber"],
    "roof": ["lamp_amber", "chrome"],
    "cabSideL": ["lamp_amber", "chrome", "rubber"], "cabSideR": ["lamp_amber", "chrome", "rubber"],
    "shell": ["lamp_amber", "chrome", "rubber", "black_metal", "raw_steel"],
    "grille": ["chrome", "black_metal"],
    "wingL": ["lamp_amber", "chrome", "rubber"], "wingR": ["lamp_amber", "chrome", "rubber"],
    "upg_roofRack": ["raw_steel"],
}
for _pid, _tags in ADD.items():
    for _t in _tags:
        if _t not in T.tags(_pid):
            T.parts[_pid]["surfaces"].append({"tag": _t})


# ---------------------------------------------------------------------------------------------------------
# Roof: a pressed panel, flat top with transverse ribs, chamfered all round in flat facets, a skirt down to
# the cab with a drip rail, the visor over the screen, and the two rear work lamps (rectangular heads on
# bolted yokes, a guard over each face).
# ---------------------------------------------------------------------------------------------------------
def build_roof():
    P = T.part("roof")
    t = 0.003
    top, ch, foot = 3.05, 3.032, 3.0
    xi, xo = 1.236, 1.262
    zf_i, zf_o, zb_i, zb_o = 1.327, 1.355, -0.788, -0.815
    slab(P, [(-xi, top, zb_i), (xi, top, zb_i), (xi, top, zf_i), (-xi, top, zf_i)], (0, 1, 0), t, "paint")
    for s in (1, -1):
        slab(P, [(s * xi, top, zb_i), (s * xi, top, zf_i), (s * xo, ch, zf_i), (s * xo, ch, zb_i)], (s, 1.4, 0), t, "paint")
    slab(P, [(-xi, top, zf_i), (xi, top, zf_i), (xi, ch, zf_o), (-xi, ch, zf_o)], (0, 1.4, 1), t, "paint")
    slab(P, [(-xi, top, zb_i), (xi, top, zb_i), (xi, ch, zb_o), (-xi, ch, zb_o)], (0, 1.4, -1), t, "paint")
    for sx in (1, -1):
        for (zi, zo, sz) in ((zf_i, zf_o, 1), (zb_i, zb_o, -1)):
            P.hull([(sx * xi, top, zi), (sx * xo, ch, zi), (sx * xi, ch, zo), (sx * xo, ch, zo),
                    (sx * xi, top - t, zi - sz * t), (sx * (xo - t), ch - t, zi), (sx * xi, ch - t, zo - sz * t),
                    (sx * (xo - t), ch - t, zo - sz * t)], "paint", 0.0)
    # Skirts down to the cab's top rails.
    for s in (1, -1):
        slab(P, [(s * xo, ch, zb_o), (s * xo, ch, zf_o), (s * xo, foot, zf_o), (s * xo, foot, zb_o)], (s, 0, 0), t, "paint")
    for (z, s) in ((zf_o, 1), (zb_o, -1)):
        slab(P, [(-xo, ch, z), (xo, ch, z), (xo, foot, z), (-xo, foot, z)], (0, 0, s), t, "paint")
    # Drip rail: an L strip along both sides, its lip turned up.
    for s in (1, -1):
        P.box((s * xo, 3.0, zb_o + 0.02), (s * (xo + 0.011), 3.004, zf_o - 0.02), "paint", 0.0008)
        P.box((s * (xo + 0.008), 3.004, zb_o + 0.02), (s * (xo + 0.011), 3.013, zf_o - 0.02), "paint", 0.0008)
    # Transverse ribs pressed up in the top; the seam where the visor meets the cab's roof.
    for z in (-0.52, -0.12, 0.28, 0.68):
        P.prism([(z - 0.03, top - 0.001), (z - 0.019, top + 0.0045), (z + 0.019, top + 0.0045), (z + 0.03, top - 0.001)],
                "x", -1.15, 1.15, "paint", 0.0008)
    P.box((-1.2, top, 1.205), (1.2, top + 0.0035, 1.235), "paint", 0.001)
    P.rivets((-1.17, top + 0.0035, 1.22), (1.17, top + 0.0035, 1.22), 0.09, (0, 1, 0), "paint", r=0.004)
    # Rivets along the skirts and the back; the four bolts into the cab sides (vehicle.json) on the skirts.
    for s in (1, -1):
        P.rivets((s * (xo + 0.0003), 3.017, zb_o + 0.05), (s * (xo + 0.0003), 3.017, zf_o - 0.05), 0.085, (s, 0, 0), "paint", r=0.004)
    P.rivets((-xo + 0.05, 3.017, zb_o - 0.0003), (xo - 0.05, 3.017, zb_o - 0.0003), 0.085, (0, 0, -1), "paint", r=0.004)
    for b in T.bolts("roof"):
        s = 1 if b.x > 0 else -1
        P.bolt((s * (xo + 0.0003), 3.017, b.z), (s, 0, 0), "paint", s=0.012, h=0.004, stud=0, washer=False)
    # Headlining inside: a painted inner panel on the roof bows, with its seams and rivets, and the dome lamp.
    P.box((-1.222, 3.0, -0.778), (1.222, 3.004, 1.20), "paint", 0.001)
    for z in (-0.52, -0.12, 0.28, 0.68):
        P.box((-1.222, 3.004, z - 0.02), (1.222, 3.047, z + 0.02), "paint", 0.0015)
        P.rivets((-1.18, 3.0, z), (1.18, 3.0, z), 0.12, (0, -1, 0), "paint", r=0.0035)
    # Clearance lamps on the visor: three amber lamps in chromed bezels on cast feet.
    for x in (-0.35, 0.0, 0.35):
        P.box((x - 0.045, top + 0.004, 1.27), (x + 0.045, top + 0.012, 1.32), "paint", 0.0015)
        P.box((x - 0.04, top + 0.012, 1.276), (x + 0.04, top + 0.045, 1.314), "chrome", 0.003)
        P.box((x - 0.034, top + 0.016, 1.314), (x + 0.034, top + 0.041, 1.322), "lamp_amber", 0.002)
        for dx in (-0.035, 0.035):
            P.cyl((x + dx, top + 0.012, 1.295), (0, 1, 0), 0.004, 0.003, "chrome", n=8, centred=False)
    # Work lamps over the back corners, facing back: a base plate bolted through the roof, a post, a yoke, the
    # rectangular housing with cooling fins on top, a steel rim and a guard over its face.
    for s in (1, -1):
        X = lambda x: s * x  # noqa: E731
        P.box((X(0.905), top, -0.745), (X(1.005), top + 0.006, -0.645), "black_metal", 0.001)
        for (x, z) in ((0.92, -0.73), (0.99, -0.73), (0.92, -0.66), (0.99, -0.66)):
            P.bolt((X(x), top + 0.006, z), (0, 1, 0), "black_metal", s=0.009, h=0.004, stud=0, washer=False)
        P.box((X(0.94), top + 0.006, -0.712), (X(0.97), 3.075, -0.678), "black_metal", 0.002)
        P.box((X(0.844), 3.075, -0.716), (X(1.056), 3.083, -0.674), "black_metal", 0.0015)
        for x in (0.844, 1.048):
            P.box((X(x), 3.083, -0.716), (X(x + 0.008), 3.168, -0.674), "black_metal", 0.0015)
            P.bolt((X(x + (0.008 if x > 1 else 0)), 3.15, -0.695), (s if x > 1 else -s, 0, 0), "black_metal", s=0.010, h=0.004, stud=0, washer=False)
        P.box((X(0.856), 3.088, -0.812), (X(1.044), 3.222, -0.700), "black_metal", 0.004)
        for k in range(5):
            z = -0.795 + 0.022 * k
            P.box((X(0.87), 3.222, z), (X(1.03), 3.230, z + 0.006), "black_metal", 0.0)
        # Its face (looking back): a steel rim, the reflector plate set in, two guard bars and a cross bar.
        P.box((X(0.856), 3.088, -0.822), (X(1.044), 3.098, -0.812), "raw_steel", 0.001)
        P.box((X(0.856), 3.212, -0.822), (X(1.044), 3.222, -0.812), "raw_steel", 0.001)
        P.box((X(0.856), 3.098, -0.822), (X(0.866), 3.212, -0.812), "raw_steel", 0.001)
        P.box((X(1.034), 3.098, -0.822), (X(1.044), 3.212, -0.812), "raw_steel", 0.001)
        P.box((X(0.866), 3.098, -0.808), (X(1.034), 3.212, -0.805), "raw_steel", 0.0)
        for x in (0.91, 0.99):
            P.box((X(x - 0.003), 3.098, -0.829), (X(x + 0.003), 3.212, -0.822), "raw_steel", 0.0)
        P.box((X(0.866), 3.152, -0.829), (X(1.034), 3.158, -0.822), "raw_steel", 0.0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Cab sides: the rear quarter (skin on a frame of box-section posts and rails, two pressed ribs, rivet lines),
# the sill as a channel, the front (hinge) post, and the mirror bracket: a bolted foot on the post, two
# box-section arms with a diagonal brace, welded to the end plate the mirror's clamps bolt to.
# ---------------------------------------------------------------------------------------------------------
def build_cab_side(P, s):
    X = lambda x: s * x  # noqa: E731
    sk0, sk1 = 1.247, 1.25
    # Rear quarter: skin, corner post, shut pillar, top rail, waist rail (inside).
    P.box((X(sk0), 1.502, -0.797), (X(sk1), 2.997, -0.203), "paint", 0.0012)
    P.box((X(1.222), 1.502, -0.797), (X(sk0), 2.997, -0.752), "paint")
    P.box((X(1.222), 1.502, -0.248), (X(sk0), 2.997, -0.203), "paint")
    P.box((X(1.222), 2.962, -0.752), (X(sk0), 2.997, -0.248), "paint")
    P.box((X(1.226), 2.18, -0.752), (X(sk0), 2.22, -0.248), "paint")
    for y in (1.84, 2.56):
        P.hull([(X(sk1), y - 0.022, -0.74), (X(sk1 + 0.003), y - 0.014, -0.74), (X(sk1 + 0.003), y + 0.014, -0.74), (X(sk1), y + 0.022, -0.74),
                (X(sk1), y - 0.022, -0.26), (X(sk1 + 0.003), y - 0.014, -0.26), (X(sk1 + 0.003), y + 0.014, -0.26), (X(sk1), y + 0.022, -0.26)], "paint", 0.0)
    for z in (-0.775, -0.225):
        P.rivets((X(sk1 + 0.0003), 1.54, z), (X(sk1 + 0.0003), 2.96, z), 0.08, (s, 0, 0), "paint", r=0.004)
    P.rivets((X(sk1 + 0.0003), 2.98, -0.74), (X(sk1 + 0.0003), 2.98, -0.26), 0.08, (s, 0, 0), "paint", r=0.004)
    P.rivets((X(sk1 + 0.0003), 2.20, -0.74), (X(sk1 + 0.0003), 2.20, -0.26), 0.08, (s, 0, 0), "paint", r=0.004)
    # Side repeater: an amber lamp in a chromed bezel on a rubber gasket.
    P.box((X(sk1), 1.655, -0.545), (X(sk1 + 0.004), 1.725, -0.455), "rubber", 0.001)
    P.box((X(sk1 + 0.004), 1.66, -0.54), (X(sk1 + 0.014), 1.72, -0.46), "chrome", 0.003)
    P.box((X(sk1 + 0.014), 1.666, -0.534), (X(sk1 + 0.02), 1.714, -0.466), "lamp_amber", 0.002)
    # Sill: channel, open side in, the length of the cab; bolts along its face.
    P.box((X(sk0), 1.40, -0.797), (X(sk1), 1.498, 1.197), "paint", 0.0012)
    P.box((X(1.221), 1.40, -0.797), (X(sk0), 1.405, 1.197), "paint", 0.001)
    P.box((X(1.221), 1.493, -0.797), (X(sk0), 1.498, 1.197), "paint", 0.001)
    for k in range(9):
        z = -0.72 + k * 0.235
        P.bolt((X(sk1), 1.449, z), (s, 0, 0), "paint", s=0.012, h=0.0035, stud=0, washer=False)
    # Front (hinge) post: box section the cab's full height, closing the side beside the door's hinges.
    P.box((X(1.222), 1.498, 1.104), (X(sk1), 2.997, 1.219), "paint")
    P.box((X(1.222), 2.962, 1.10), (X(sk0), 2.997, 1.14), "paint")
    P.rivets((X(sk1 + 0.0003), 1.53, 1.20), (X(sk1 + 0.0003), 2.97, 1.20), 0.08, (s, 0, 0), "paint", r=0.004)
    for b in T.bolts(P.id):
        P.bolt((X(sk1), b.y, b.z), (s, 0, 0), "paint", s=0.013, h=0.004, stud=0)
    # Mirror bracket: foot plate on the post, two arms, a diagonal, and the end plate (outer face x 1.65).
    P.box((X(sk1), 2.47, 1.15), (X(1.258), 2.83, 1.218), "paint_frame", 0.0015)
    for (y, z) in ((2.49, 1.165), (2.49, 1.205), (2.81, 1.165), (2.81, 1.205)):
        P.bolt((X(1.258), y, z), (s, 0, 0), "paint_frame", s=0.011, h=0.004, stud=0, washer=False)
    for y in (2.53, 2.77):
        P.beam((X(1.258), y, 1.212), (X(1.640), y, 1.212), 0.032, 0.032, "paint_frame", up=(0, 1, 0))
        P.seam((X(1.640), y + 0.016, 1.196), (X(1.640), y + 0.016, 1.228), "paint_frame", w=0.006, h=0.0025, n=(-s, 1, 0))
        P.seam((X(1.640), y - 0.016, 1.196), (X(1.640), y - 0.016, 1.228), "paint_frame", w=0.006, h=0.0025, n=(-s, -1, 0))
    P.beam((X(1.30), 2.545, 1.212), (X(1.60), 2.755, 1.212), 0.02, 0.02, "paint_frame", up=(0, 0, 1))
    P.box((X(1.640), 2.45, 1.19), (X(1.650), 2.85, 1.244), "paint_frame", 0.0015)


def seal(P, X, outer, inner, y0, y1, z0, z1, w=0.012):
    """Rubber glazing seals round a pane (outer and inner lips): the opening y0..y1, z0..z1."""
    for xb in (outer, inner):
        a, b = X(xb[0]), X(xb[1])
        P.box((a, y0, z0), (b, y0 + w, z1), "rubber", 0.0012)
        P.box((a, y1 - w, z0), (b, y1, z1), "rubber", 0.0012)
        P.box((a, y0 + w, z0), (b, y1 - w, z0 + w), "rubber", 0.0012)
        P.box((a, y0 + w, z1 - w), (b, y1 - w, z1), "rubber", 0.0012)


# ---------------------------------------------------------------------------------------------------------
# Doors: a box door (skin, rims, inner panel), a window frame of box section with the glass in beads, two
# pressed ribs, two strap hinges (leaves, knuckles, pins) bolted where vehicle.json has the bolts, the pull
# handle with its lock, the inside lever, rivets round the skin.
# ---------------------------------------------------------------------------------------------------------
def build_door(P, s):
    X = lambda x: s * x  # noqa: E731
    z0, z1 = -0.197, 1.097
    yb, yw = 1.503, 2.245
    # Lower box.
    P.box((X(1.247), yb, z0), (X(1.25), yw, z1), "paint", 0.0012)
    P.box((X(1.226), yb, z0), (X(1.229), yw, z1), "paint", 0.001)
    P.box((X(1.229), yb, z0), (X(1.247), yb + 0.003, z1), "paint", 0.0008)
    P.box((X(1.229), yb + 0.003, z0), (X(1.247), yw, z0 + 0.003), "paint", 0.0008)
    P.box((X(1.229), yb + 0.003, z1 - 0.003), (X(1.247), yw, z1), "paint", 0.0008)
    for y in (1.72, 1.98):
        P.hull([(X(1.25), y - 0.02, z0 + 0.05), (X(1.2535), y - 0.012, z0 + 0.05), (X(1.2535), y + 0.012, z0 + 0.05), (X(1.25), y + 0.02, z0 + 0.05),
                (X(1.25), y - 0.02, z1 - 0.05), (X(1.2535), y - 0.012, z1 - 0.05), (X(1.2535), y + 0.012, z1 - 0.05), (X(1.25), y + 0.02, z1 - 0.05)], "paint", 0.0)
    # Window frame: bottom rail (the waist), posts and top rail, box section; the glass between beads.
    P.box((X(1.226), yw, z0), (X(1.25), 2.29, z1), "paint", 0.002)
    P.box((X(1.226), 2.29, z0), (X(1.25), 2.997, z0 + 0.055), "paint", 0.002)
    P.box((X(1.226), 2.29, z1 - 0.055), (X(1.25), 2.997, z1), "paint", 0.002)
    P.box((X(1.226), 2.952, z0 + 0.055), (X(1.25), 2.997, z1 - 0.055), "paint", 0.002)
    P.box((X(1.2365), 2.29, z0 + 0.055), (X(1.2405), 2.952, z1 - 0.055), "glass", 0.0005)
    seal(P, X, (1.2405, 1.2475), (1.2295, 1.2365), 2.29, 2.952, z0 + 0.055, z1 - 0.055)
    # Rubber weather strip along the door's shut edge and a drip strip over the window.
    P.box((X(1.2265), 1.51, z0 - 0.003), (X(1.2445), 2.99, z0), "rubber", 0.0008)
    P.box((X(1.25), 2.985, z0 + 0.02), (X(1.2535), 2.992, z1 - 0.02), "paint", 0.0006)
    P.rivets((X(1.2503), 2.267, z0 + 0.04), (X(1.2503), 2.267, z1 - 0.04), 0.09, (s, 0, 0), "paint", r=0.004)
    # Hinges at the front edge, on the vehicle.json bolts: leaf on the door, knuckles and pin.
    bolts = T.bolts(P.id)
    for yc in sorted({round(b.y, 3) for b in bolts}):
        y0, y1 = yc - 0.05, yc + 0.05
        P.box((X(1.25), y0, 1.03), (X(1.2555), y1, 1.092), "raw_steel", 0.001)
        P.cyl((X(1.2605), yc, 1.0955), (0, 1, 0), 0.0075, y1 - y0, "raw_steel", n=12)
        P.cyl((X(1.2605), yc, 1.0955), (0, 1, 0), 0.0035, y1 - y0 + 0.014, "raw_steel", n=8)
        for b in bolts:
            if abs(b.y - yc) < 0.01:
                P.bolt((X(1.2555), b.y + 0.025, b.z), (s, 0, 0), "raw_steel", s=0.010, h=0.004, stud=0, washer=False)
                P.bolt((X(1.2555), b.y - 0.025, b.z), (s, 0, 0), "raw_steel", s=0.010, h=0.004, stud=0, washer=False)
    # Outside handle: a pressed escutcheon with a recess behind the pull, the chromed pull bar on two
    # posts with their screws, the lock barrel with its keyhole, a push button.
    P.box((X(1.25), 2.068, -0.152), (X(1.2525), 2.132, 0.002), "raw_steel", 0.001)
    P.box((X(1.2525), 2.080, -0.120), (X(1.2535), 2.120, -0.030), "black_metal", 0.0)
    P.beam((X(1.272), 2.10, -0.133), (X(1.272), 2.10, -0.017), 0.022, 0.008, "chrome", up=(s, 0, 0))
    for z in (-0.128, -0.022):
        P.box((X(1.2525), 2.091, z - 0.007), (X(1.2685), 2.109, z + 0.007), "chrome", 0.0012)
        P.cyl((X(1.2525), 2.10, z + (0.016 if z > -0.1 else -0.016)), (s, 0, 0), 0.0045, 0.0025, "chrome", n=10, centred=False)
    P.cyl((X(1.2525), 2.10, 0.022), (s, 0, 0), 0.010, 0.006, "chrome", n=16, centred=False)
    P.box((X(1.2582), 2.093, 0.0205), (X(1.2588), 2.107, 0.0235), "black_metal", 0.0)
    P.cyl((X(1.2525), 2.10, -0.145), (s, 0, 0), 0.006, 0.005, "chrome", n=12, centred=False)
    # Inside: the lever on its boss, flat on the inner panel.
    P.cyl((X(1.2245), 2.10, -0.07), (s, 0, 0), 0.016, 0.003, "raw_steel", n=12)
    P.box((X(1.2255), 2.093, -0.17), (X(1.2275), 2.107, -0.07), "raw_steel", 0.0005)
    # Rivets round the lower skin.
    P.rivets((X(1.2503), 1.525, z0 + 0.012), (X(1.2503), 2.225, z0 + 0.012), 0.07, (s, 0, 0), "paint", r=0.004)
    P.rivets((X(1.2503), 1.525, z0 + 0.03), (X(1.2503), 1.525, z1 - 0.06), 0.07, (s, 0, 0), "paint", r=0.004)


# ---------------------------------------------------------------------------------------------------------
# Cab back: the lower panel on vertical hat-section stiffeners, the top band, the posts either side of the
# rear window (Dead Iron left those open), the window frame and its beads, dome-headed bolts.
# ---------------------------------------------------------------------------------------------------------
def build_cab_back():
    P = T.part("cabBack")
    zo, zi = -0.8, -0.797
    P.box((-1.247, 1.502, zo), (1.247, 2.40, zi), "paint", 0.0012)
    P.box((-1.247, 2.80, zo), (1.247, 2.997, zi), "paint", 0.0012)
    for s in (1, -1):
        P.box((s * 0.70, 2.40, zo), (s * 1.247, 2.80, zi), "paint", 0.0012)
    for x in (-0.95, -0.45, 0.0, 0.45, 0.95):
        P.hull([(x - 0.04, 1.52, zi), (x + 0.04, 1.52, zi), (x - 0.025, 1.52, -0.782), (x + 0.025, 1.52, -0.782),
                (x - 0.04, 2.38, zi), (x + 0.04, 2.38, zi), (x - 0.025, 2.38, -0.782), (x + 0.025, 2.38, -0.782)], "paint", 0.001)
    P.box((-1.24, 2.38, zi), (1.24, 2.42, -0.781), "paint", 0.001)
    P.box((-1.24, 2.78, zi), (1.24, 2.82, -0.781), "paint", 0.001)
    # Window: frame strips proud of the back, glass, inner beads.
    for (a, b) in (((-0.72, 2.38), (0.72, 2.40)), ((-0.72, 2.80), (0.72, 2.82)), ((-0.72, 2.40), (-0.70, 2.80)), ((0.70, 2.40), (0.72, 2.80))):
        P.box((a[0], a[1], -0.803), (b[0], b[1], zo), "paint", 0.0008)
    P.box((-0.70, 2.40, -0.7915), (0.70, 2.80, -0.7875), "glass", 0.0005)
    for (za, zb) in ((-0.7875, -0.7825), (-0.7985, -0.7915)):
        for (a, b) in (((-0.70, 2.40), (0.70, 2.412)), ((-0.70, 2.788), (0.70, 2.80)), ((-0.70, 2.412), (-0.688, 2.788)), ((0.688, 2.412), (0.70, 2.788))):
            P.box((a[0], a[1], za), (b[0], b[1], zb), "rubber", 0.001)
    # Rivets round the edges and the window, dome-headed bolts where vehicle.json bolts it on.
    P.rivets((-1.22, 1.525, zo), (1.22, 1.525, zo), 0.09, (0, 0, -1), "paint", r=0.004)
    P.rivets((-1.22, 2.975, zo), (1.22, 2.975, zo), 0.09, (0, 0, -1), "paint", r=0.004)
    for s in (1, -1):
        P.rivets((s * 1.225, 1.56, zo), (s * 1.225, 2.94, zo), 0.09, (0, 0, -1), "paint", r=0.004)
    for b in T.bolts("cabBack"):
        P.rivet((b.x, b.y, zo), (0, 0, -1), "paint", r=0.009, h=0.003)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Windscreen: the frame (rails, posts and the centre post, box section), the two panes in beads, the two
# wipers parked on the bottom rail (spindle boss, arm, blade), and the frame's screws.
# ---------------------------------------------------------------------------------------------------------
def build_screen():
    P = T.part("screen")
    z0, z1 = 1.2, 1.22
    P.box((-1.22, 2.25, z0), (1.22, 2.29, z1), "paint", 0.002)
    P.box((-1.22, 2.96, z0), (1.22, 2.998, z1), "paint", 0.002)
    for s in (1, -1):
        P.box((s * 1.18, 2.29, z0), (s * 1.22, 2.96, z1), "paint", 0.002)
    P.box((-0.03, 2.29, z0), (0.03, 2.96, z1), "paint", 0.002)
    for s in (1, -1):
        a, b = sorted((s * 0.03, s * 1.18))
        P.box((a, 2.29, 1.2085), (b, 2.96, 1.2115), "glass", 0.0005)
        for zz in ((1.2115, 1.2185), (1.2015, 1.2085)):
            for (p0, p1) in (((a, 2.29), (b, 2.302)), ((a, 2.948), (b, 2.96)), ((a, 2.302), (a + 0.012, 2.948)), ((b - 0.012, 2.302), (b, 2.948))):
                P.box((p0[0], p0[1], zz[0]), (p1[0], p1[1], zz[1]), "rubber", 0.0012)
        # Wiper parked along the bottom: spindle boss and nut, the arm (two pressed channels and the spring
        # between them), the blade's frame with its rubber.
        c = Vector((s * 0.62, 2.272, z1))
        P.cyl(c, (0, 0, 1), 0.014, 0.004, "black_metal", n=16, centred=False)
        P.cyl(c + Vector((0, 0, 0.004)), (0, 0, 1), 0.008, 0.004, "black_metal", n=6, centred=False)
        tip = Vector((c.x - s * 0.40, 2.318, 1.2245))
        P.beam((c.x, c.y, 1.2245), tip, 0.010, 0.0035, "black_metal", up=(0, 0, 1))
        P.cyl((c.x - s * 0.06, 2.279, 1.2265), (-s, 0.12, 0), 0.0025, 0.09, "raw_steel", n=8)
        bx0, bx1 = sorted((c.x - s * 0.06, c.x - s * 0.72))
        P.box((bx0, 2.312, 1.2215), (bx1, 2.320, 1.2245), "black_metal", 0.0008)
        for k in range(4):
            x = bx0 + (bx1 - bx0) * (0.125 + 0.25 * k)
            P.box((x - 0.012, 2.309, 1.2208), (x + 0.012, 2.312, 1.2235), "black_metal", 0.0)
        P.box((bx0 + 0.005, 2.303, 1.2202), (bx1 - 0.005, 2.309, 1.2222), "rubber", 0.0005)
        # Washer jet on the bottom rail beside the spindle: a domed body and its nozzle.
        j = Vector((s * 0.34, 2.272, z1))
        P.cyl(j, (0, 0, 1), 0.007, 0.004, "black_metal", n=12, centred=False)
        P.cyl(j + Vector((0, 0.003, 0.004)), (0, 1, 0.4), 0.0018, 0.006, "raw_steel", n=8)
    P.rivets((-1.19, 2.27, z1), (1.19, 2.27, z1), 0.12, (0, 0, 1), "paint", r=0.004)
    P.rivets((-1.19, 2.979, z1), (1.19, 2.979, z1), 0.12, (0, 0, 1), "paint", r=0.004)
    for b in T.bolts("screen"):
        P.cyl((b.x, b.y, z1), (0, 0, 1), 0.007, 0.003, "paint", n=10, centred=False)
        P.box((b.x - 0.005, b.y - 0.0008, z1 + 0.0028), (b.x + 0.005, b.y + 0.0008, z1 + 0.0032), "paint", 0.0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Bonnet: a long flat top with two pressed ribs, chamfered corner facets, side skins with seven pressed
# louvres a side, the brace frame under the top, two strap hinges at the back (on vehicle.json's bolts),
# the side catches, rivets along the folds.
# ---------------------------------------------------------------------------------------------------------
def build_lid():
    P = T.part("lid")
    t = 0.003
    top, ch = 2.14, 2.104
    xi, xo = 0.565, 0.6
    za, zb = 1.226, 3.697
    slab(P, [(-xi, top, za), (xi, top, za), (xi, top, zb), (-xi, top, zb)], (0, 1, 0), t, "paint")
    for s in (1, -1):
        slab(P, [(s * xi, top, za), (s * xi, top, zb), (s * xo, ch, zb), (s * xo, ch, za)], (s, 1, 0), t, "paint")
        slab(P, [(s * xo, ch, za), (s * xo, ch, zb), (s * xo, 1.302, zb), (s * xo, 1.302, za)], (s, 0, 0), t, "paint")
        P.box((s * (xo - 0.03), 1.302, za), (s * xo, 1.305, zb), "paint", 0.0006)                     # the side's foot, turned in
    # Front skirt down to the grille, back skirt to the scuttle.
    slab(P, [(-xi, top, zb), (xi, top, zb), (xo, ch, zb), (-xo, ch, zb)], (0, 0, 1), 0.003, "paint")
    P.box((-xo, 2.07, zb - 0.003), (xo, ch, zb), "paint", 0.0008)
    P.box((-xo, 2.10, za), (xo, top - t, za + 0.003), "paint", 0.0008)
    # Ribs pressed up along the top.
    for x in (-0.25, 0.25):
        P.prism([(x - 0.032, top - 0.001), (x - 0.02, top + 0.004), (x + 0.02, top + 0.004), (x + 0.032, top - 0.001)], "z", za + 0.1, zb - 0.1, "paint", 0.0008)
    # Louvres: seven a side, pressed out and open to the back.
    for s in (1, -1):
        for k in range(7):
            c = 1.57 + 0.30 * k
            P.hull([(s * xo, y, c + 0.03) for y in (1.50, 1.95)] + [(s * xo, y, c - 0.03) for y in (1.50, 1.95)]
                   + [(s * (xo + 0.011), y, c - 0.026) for y in (1.515, 1.935)] + [(s * (xo + 0.004), y, c - 0.029) for y in (1.505, 1.945)], "paint", 0.0)
            P.box((s * (xo + 0.0005), 1.50, c - 0.032), (s * (xo + 0.0115), 1.951, c - 0.026), "paint", 0.0005)
    # Brace frame under the top: hat-section cross braces and two edge rails.
    for z in (1.70, 2.30, 2.90, 3.45):
        P.box((-0.55, 2.112, z - 0.025), (0.55, top - t, z + 0.025), "paint", 0.0012)
    for s in (1, -1):
        P.box((s * 0.53, 2.112, za + 0.05), (s * 0.56, top - t, zb - 0.05), "paint", 0.0012)
    # Hinges at the back (on vehicle.json's bolts): straps on the top, knuckles on the hinge line.
    for b in T.bolts("lid"):
        x = b.x
        P.box((x - 0.03, top, za + 0.004), (x + 0.03, top + 0.004, b.z + 0.06), "paint", 0.0008)
        P.cyl((x, 2.128, 1.232), (1, 0, 0), 0.012, 0.075, "paint", n=12)
        P.cyl((x, 2.128, 1.232), (1, 0, 0), 0.005, 0.10, "paint", n=8)
        for dz in (-0.02, 0.02):
            P.rivet((x, top + 0.004, b.z + dz + 0.01), (0, 1, 0), "paint", r=0.006, h=0.0012)
    # Side catches: a keeper on the skin and its toggle.
    for s in (1, -1):
        for z in (1.90, 3.30):
            P.box((s * xo, 1.32, z - 0.03), (s * (xo + 0.004), 1.38, z + 0.03), "paint", 0.0008)
            P.box((s * (xo + 0.004), 1.335, z - 0.008), (s * (xo + 0.011), 1.40, z + 0.008), "paint", 0.0008)
    # Rivets along the side folds and the front.
    for s in (1, -1):
        P.rivets((s * (xo + 0.0003), 2.085, za + 0.04), (s * (xo + 0.0003), 2.085, zb - 0.04), 0.1, (s, 0, 0), "paint", r=0.004)
        P.rivets((s * (xo + 0.0003), 1.33, za + 0.04), (s * (xo + 0.0003), 1.33, 1.80), 0.1, (s, 0, 0), "paint", r=0.004)
    P.rivets((-0.54, 2.12, zb + 0.0003), (0.54, 2.12, zb + 0.0003), 0.09, (0, 0, 1), "paint", r=0.004)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Front wings: a flat top plate with folded edges, two pressed beads, front and rear valances with stiffener
# returns, rivets round the edges and bolts where vehicle.json has them.
# ---------------------------------------------------------------------------------------------------------
def build_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    xa, xb = 0.752, 1.448
    za, zb = 1.702, 3.498
    P.box((X(xa), 1.795, za), (X(xb), 1.8, zb), "paint", 0.0015)
    P.box((X(xb - 0.004), 1.72, za), (X(xb), 1.795, zb), "paint", 0.001)          # outer edge turned down
    P.box((X(xa), 1.745, za), (X(xa + 0.004), 1.795, zb), "paint", 0.001)          # inner edge turned down
    for x in (0.93, 1.27):
        P.prism([(X(x) - 0.018, 1.799), (X(x) - 0.01, 1.8035), (X(x) + 0.01, 1.8035), (X(x) + 0.018, 1.799)], "z", za + 0.08, zb - 0.08, "paint", 0.0006)
    # Front valance: plate and its return; rear valance down to its foot.
    P.box((X(xa), 1.302, zb - 0.004), (X(xb), 1.795, zb), "paint", 0.0012)
    P.box((X(xa), 1.302, 3.455), (X(xb), 1.306, zb - 0.004), "paint", 0.0008)
    for x in (xa, xb - 0.004):
        P.box((X(x), 1.306, 3.455), (X(x + 0.004), 1.795, zb - 0.004), "paint", 0.0008)
    P.box((X(xa), 1.402, za), (X(xb), 1.795, za + 0.004), "paint", 0.0012)
    P.box((X(xa), 1.402, za + 0.004), (X(xb), 1.406, 1.745), "paint", 0.0008)
    # Marker lamp on the front valance at the outer corner; a rubber beading along the wing's outer edge.
    P.box((X(1.33), 1.70, zb), (X(1.42), 1.76, zb + 0.003), "rubber", 0.001)
    P.box((X(1.335), 1.705, zb + 0.003), (X(1.415), 1.755, zb + 0.0045), "chrome", 0.0008)
    P.box((X(1.343), 1.711, zb + 0.0045), (X(1.407), 1.749, zb + 0.0048), "lamp_amber", 0.0)
    P.box((X(xb), 1.716, za + 0.02), (X(xb + 0.004), 1.726, zb - 0.02), "rubber", 0.001)
    # Rivets round the top's edges and down the valances; the bolts.
    P.rivets((X(xb - 0.025), 1.8, za + 0.03), (X(xb - 0.025), 1.8, zb - 0.03), 0.09, (0, 1, 0), "paint", r=0.004)
    P.rivets((X(xa + 0.03), 1.8, za + 0.03), (X(xb - 0.03), 1.8, za + 0.03), 0.09, (0, 1, 0), "paint", r=0.004)
    P.rivets((X(xa + 0.03), 1.8, zb - 0.025), (X(xb - 0.03), 1.8, zb - 0.025), 0.09, (0, 1, 0), "paint", r=0.004)
    for x in (xa + 0.02, xb - 0.02):
        P.rivets((X(x), 1.33, zb), (X(x), 1.77, zb), 0.09, (0, 0, 1), "paint", r=0.004)
    for b in T.bolts(P.id):
        P.bolt((b.x, 1.8, b.z), (0, 1, 0), "paint", s=0.013, h=0.0035, stud=0, washer=False)


def build_inner_wing(P, s):
    X = lambda x: s * x  # noqa: E731
    P.box((X(0.58), 1.152, 1.202), (X(0.583), 1.298, 3.698), "paint", 0.0008)
    P.box((X(0.583), 1.294, 1.202), (X(0.600), 1.298, 3.698), "paint", 0.0006)      # top flange, turned out
    P.box((X(0.583), 1.152, 1.202), (X(0.596), 1.156, 3.698), "paint", 0.0006)      # bottom flange
    for k in range(9):
        z = 1.35 + 0.29 * k
        P.hull([(X(0.583), 1.158, z - 0.02), (X(0.583), 1.158, z + 0.02), (X(0.583), 1.292, z - 0.02), (X(0.583), 1.292, z + 0.02),
                (X(0.591), 1.165, z - 0.012), (X(0.591), 1.165, z + 0.012), (X(0.591), 1.285, z - 0.012), (X(0.591), 1.285, z + 0.012)], "paint", 0.0)
    for b in T.bolts(P.id):
        P.bolt((X(0.583), b.y, b.z), (s, 0, 0), "paint", s=0.012, h=0.0035, stud=0, washer=False)
    P.rivets((X(0.5833), 1.27, 1.25), (X(0.5833), 1.27, 3.65), 0.12, (s, 0, 0), "paint", r=0.0035)


# ---------------------------------------------------------------------------------------------------------
# Grille: a frame of flat plate strips with a folded return, six heavy flat bars welded top and bottom, the
# mesh behind, a maker's plate, and bolts at vehicle.json's four points.
# ---------------------------------------------------------------------------------------------------------
def build_grille():
    P = T.part("grille")
    zz0, zz1 = 3.70, 3.72
    P.box((-0.6, 1.99, zz0), (0.6, 2.1, zz1), "paint", 0.002)
    P.box((-0.6, 1.15, zz0), (0.6, 1.29, zz1), "paint", 0.002)
    for s in (1, -1):
        P.box((s * 0.48, 1.29, zz0), (s * 0.6, 1.99, zz1), "paint", 0.002)
    for x in (-0.42, -0.252, -0.084, 0.084, 0.252, 0.42):
        P.box((x - 0.02, 1.29, 3.71), (x + 0.02, 1.99, 3.735), "paint", 0.002)
        for y in (1.29, 1.99):
            P.seam((x - 0.02, y, 3.72), (x + 0.02, y, 3.72), "paint", w=0.006, h=0.0025, n=(0, 1 if y < 1.5 else -1, 1))
    P.box((-0.48, 1.29, 3.708), (0.48, 1.30, 3.72), "paint", 0.0008)
    P.box((-0.48, 1.98, 3.708), (0.48, 1.99, 3.72), "paint", 0.0008)
    P.mesh_grid(-0.48, 0.48, 1.30, 1.98, 3.702, 0.022, 0.003, "black_metal", depth=0.002)
    P.box((-0.48, 1.30, 3.7015), (0.48, 1.98, 3.7025), "black_metal", 0.0)
    for (a, b) in (((-0.49, 1.98), (0.49, 1.99)), ((-0.49, 1.28), (0.49, 1.29)), ((-0.49, 1.29), (-0.48, 1.98)), ((0.48, 1.29), (0.49, 1.98))):
        P.box((a[0], a[1], 3.72), (b[0], b[1], 3.728), "chrome", 0.002)
    # Maker's plate on the top strip.
    P.box((-0.12, 2.025, zz1), (0.12, 2.065, zz1 + 0.003), "paint", 0.0008)
    P.rivets((-0.11, 2.045, zz1 + 0.003), (0.11, 2.045, zz1 + 0.003), 0.22, (0, 0, 1), "paint", r=0.003)
    for b in T.bolts("grille"):
        P.bolt((b.x, b.y, zz1), (0, 0, 1), "paint", s=0.014, h=0.0035, stud=0, washer=False)
    for (x, y) in ((-0.3, 1.22), (0.3, 1.22), (-0.3, 2.045), (0.3, 2.045), (-0.54, 1.64), (0.54, 1.64)):
        P.bolt((x, y, zz1), (0, 0, 1), "paint", s=0.012, h=0.0035, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Headlamps on the wings: a deep steel bowl (round: a lamp is round) on a stand bolted to the wing, the
# bezel ring, a stone guard of flat bars over the face (the bulb shows through it), screws on the bezel.
# ---------------------------------------------------------------------------------------------------------
def build_lamp(P, s):
    c = Vector(T.pivot(P.id))
    za = 3.337
    # Bowl (pressed steel, painted), its back boss round the bulb holder.
    prof = [(0.025, 0.0), (0.098, 0.012), (0.122, 0.04), (0.128, 0.075), (0.128, 0.110),
            (0.121, 0.110), (0.121, 0.077), (0.116, 0.045), (0.094, 0.019), (0.025, 0.007)]
    P.sweep_ring(Vector((c.x, c.y, za)), (0, 0, 1), prof, "paint", n=48)
    P.cyl(Vector((c.x, c.y, za - 0.002)), (0, 0, 1), 0.026, 0.01, "paint", n=20, centred=False)
    # Chromed bezel: a stepped rim over the lens's edge, three screws.
    P.sweep_ring(Vector((c.x, c.y, za + 0.106)), (0, 0, 1), [(0.130, 0.0), (0.130, 0.010), (0.126, 0.020), (0.112, 0.024), (0.106, 0.022), (0.106, 0.017), (0.118, 0.012), (0.121, 0.0)], "chrome", n=64)
    # Lens: clear glass with flat vertical flutes (the lamp's pattern), set inside the bezel, the bulb behind.
    P.cyl(Vector((c.x, c.y, za + 0.112)), (0, 0, 1), 0.1205, 0.006, "lamp_lens", n=64, bevel=0.001, centred=False)
    for k in range(-5, 6):
        x = 0.019 * k
        h = math.sqrt(max(0.0, 0.106 ** 2 - x ** 2))
        P.box((c.x + x - 0.0075, c.y - h, za + 0.118), (c.x + x + 0.0075, c.y + h, za + 0.1195), "lamp_lens", 0.0)
    P.cyl(Vector((c.x, c.y, za + 0.1195)), (0, 0, 1), 0.016, 0.001, "lamp_lens", n=24, centred=False)
    # Stone guard: five upright bars and one across, welded into a ring clamped under the bezel screws.
    P.tube(Vector((c.x, c.y, za + 0.134)), (0, 0, 1), 0.124, 0.118, 0.004, "paint", n=48)
    for k in range(-2, 3):
        x = 0.042 * k
        h = math.sqrt(0.119 ** 2 - x ** 2)
        P.box((c.x + x - 0.0035, c.y - h, za + 0.130), (c.x + x + 0.0035, c.y + h, za + 0.136), "paint", 0.0)
    P.box((c.x - 0.119, c.y - 0.0035, za + 0.130), (c.x + 0.119, c.y + 0.0035, za + 0.136), "paint", 0.0)
    for k in range(3):
        t = 2 * math.pi * k / 3 + math.pi / 2
        q = Vector((c.x + 0.124 * math.cos(t), c.y + 0.124 * math.sin(t), za + 0.118))
        P.box((q.x - 0.008, q.y - 0.008, za + 0.118), (q.x + 0.008, q.y + 0.008, za + 0.134), "paint", 0.001)
        P.cyl(q + Vector((0, 0, 0.012)), (0, 0, 1), 0.0045, 0.003, "chrome", n=10, centred=False)
    # Stand: foot plate on the wing with two bolts, the post, the trunnion yoke and its two pivot bolts.
    P.box((c.x - 0.04, 1.8, 3.37), (c.x + 0.04, 1.806, 3.45), "paint", 0.001)
    for dx in (-0.025, 0.025):
        P.bolt((c.x + dx, 1.806, 3.41), (0, 1, 0), "paint", s=0.010, h=0.0035, stud=0, washer=False)
    P.box((c.x - 0.012, 1.806, 3.395), (c.x + 0.012, 1.826, 3.425), "paint", 0.0015)
    P.box((c.x - 0.1325, 1.818, 3.40), (c.x + 0.1325, 1.826, 3.42), "paint", 0.0015)
    for sx in (-1, 1):
        P.box((c.x + sx * 0.1305 - 0.002, 1.818, 3.40), (c.x + sx * 0.1305 + 0.002, 1.955, 3.42), "paint", 0.0008)
        P.cyl((c.x + sx * 0.1325, 1.95, 3.41), (sx, 0, 0), 0.007, 0.002, "chrome", n=12, centred=False)


# ---------------------------------------------------------------------------------------------------------
# Wheels: round (the person, 2 Dec 2026: "more realistic, more circular"). A cross-country tyre (round
# carcass of 128 facets, smooth-shaded; staggered chevron lugs that wrap onto the shoulders, a rim guard rib and
# raised marks on the sidewall), a split steel rim (barrel, flanges, the lock ring and its notch), the
# pressed disc with five hand holes, the studs on a raised centre (the game draws the nuts), the hub cap, the valve.
# ---------------------------------------------------------------------------------------------------------
TYRE_R, TREAD_BASE, HALF_W = 0.703, 0.676, 0.212
RIM_R = 0.372


def build_wheel(P, s):
    c = Vector(T.pivot(P.id))
    ax = Vector((s, 0, 0))

    def at(a, r, t):
        """A point a along the axle (outward), radius r, angle t."""
        return Vector((c.x + s * a, c.y + r * math.cos(t), c.z + r * math.sin(t)))
    N = 128
    # Tyre carcass: sidewalls bulge past the rim, a flat crown under the lugs.
    prof = [(RIM_R + 0.004, -0.180), (0.395, -0.200), (0.46, -0.209), (0.56, -0.2105), (0.63, -0.205), (0.662, -0.193),
            (TREAD_BASE, -0.170), (TREAD_BASE + 0.002, 0.0), (TREAD_BASE, 0.170), (0.662, 0.193), (0.63, 0.205), (0.56, 0.2105),
            (0.46, 0.209), (0.395, 0.200), (RIM_R + 0.004, 0.180)]
    P.sweep_ring(c, ax, prof, "rubber", n=N)
    # Rim guard rib and the raised marks on the outer sidewall.
    P.sweep_ring(c + ax * 0.2095, ax, [(0.418, 0.0), (0.418, 0.0045), (0.432, 0.0045), (0.432, 0.0)], "rubber", n=N)
    for k in range(16):
        t = 2 * math.pi * k / 16
        for (r0, r1) in ((0.50, 0.53), (0.545, 0.56)):
            pts = [at(0.2095 + h, r, t + d) for r in (r0, r1) for d in (-0.012, 0.012) for h in (0.0, 0.0025)]
            P.hull(pts, "rubber", 0.0)
    # Lugs: two staggered rows, each a slanted block from the centre to the shoulder, then down it.
    n = 34
    for k in range(n):
        for side in (1, -1):
            t0 = 2 * math.pi * (k + (0.5 if side < 0 else 0.0)) / n
            w = 2 * math.pi / n * 0.42
            # (Both rows swept back from the middle: a chevron with its point to the front on top of the tyre, as
            # the KrAZ's herringbone is fitted. It was 0.10 * side, a diagonal across the tread, 20 Dec 2026;
            # t runs forward over the top on either side, so one sign serves both.)
            skew = -0.10
            a0, a1 = 0.012 * side, 0.196 * side
            pts = []
            for (a, tt) in ((a0, t0), (a1, t0 + skew)):
                for d in (-w / 2, w / 2):
                    for r in (TREAD_BASE - 0.004, TYRE_R):
                        pts.append(at(a, r, tt + d))
            P.hull(pts, "rubber", 0.0015)
            pts = []
            for (a, r) in ((0.188 * side, TYRE_R - 0.004), (0.207 * side, 0.640), (0.196 * side, TREAD_BASE - 0.004), (0.203 * side, 0.630)):
                for d in (-w / 2, w / 2):
                    pts.append(at(a, r, t0 + skew + d))
            P.hull(pts, "rubber", 0.0)
    # Rim: barrel and its two flanges; the lock ring (raw steel) round the outer bead, its notch.
    P.sweep_ring(c, ax, [(RIM_R - 0.012, -0.175), (RIM_R - 0.012, 0.175), (RIM_R, 0.175), (RIM_R, -0.175)], "paint", n=96)
    for (a, sg) in ((-0.176, -1), (0.176, 1)):
        P.sweep_ring(c, ax, [(RIM_R - 0.012, a), (0.402, a + sg * 0.004), (0.402, a + sg * 0.014), (RIM_R - 0.012, a + sg * 0.010)], "paint" if sg < 0 else "raw_steel", n=96)
    P.box(at(0.181, 0.39, 0.4) - Vector((0, 0.01, 0.01)), at(0.191, 0.405, 0.4) + Vector((0, 0.01, 0.01)), "black_metal", 0.0)
    # Disc: dished from the barrel to a flat face, then up to the raised centre.
    disc = [(RIM_R - 0.012, 0.02), (0.30, 0.046), (0.245, 0.046), (0.215, 0.101), (0.03, 0.101),
            (0.03, 0.093), (0.207, 0.093), (0.237, 0.038), (0.296, 0.038), (RIM_R - 0.012, 0.010)]
    P.sweep_ring(c, ax, disc, "paint", n=96)
    # Nave: the barrel from the disc's centre back to the brake drum's face, so the wheel sits on its drum
    # (Dead Iron's wheels stood 4 cm off them).
    P.sweep_ring(c, ax, [(0.135, -0.188), (0.135, 0.095), (0.16, 0.095), (0.16, -0.188)], "paint", n=48)
    P.cyl(c - ax * 0.188, ax, 0.16, 0.008, "paint", n=48, centred=False)     # (its mounting face on the drum)
    for k in range(5):
        t = 2 * math.pi * (k + 0.5) / 5
        q = at(0.0465, 0.272, t)
        P.cyl(q, ax, 0.022, 0.003, "black_metal", n=24)
        P.tube(q + ax * 0.0005, ax, 0.029, 0.022, 0.004, "paint", n=24)
    # Studs where vehicle.json has the wheel's bolts: the game draws the nuts on them (PartsRegister WheelNuts,
    # M22 for a heavy truck), so the wheel draws only the studs and the spot faces they sit on.
    for b in T.bolts(P.id):
        q = Vector((c.x + s * 0.101, b.y, b.z))
        P.cyl(q, ax, 0.025, 0.003, "raw_steel", n=20, centred=False)
        P.cyl(q, ax, 0.011, 0.036, "raw_steel", n=16, centred=False)
    P.cyl(c + ax * 0.101, ax, 0.075, 0.012, "paint", n=48, r2=0.07, centred=False)
    P.cyl(c + ax * 0.113, ax, 0.07, 0.022, "paint", n=48, r2=0.058, centred=False)
    P.cyl(c + ax * 0.135, ax, 0.058, 0.006, "paint", n=48, r2=0.05, centred=False)
    v = at(0.04, 0.33, 1.3)
    P.cyl(v, (s, 0.4, 0.0), 0.004, 0.05, "brass", n=10, centred=False)
    P.cyl(v + Vector((s, 0.4, 0.0)).normalized() * 0.05, (s, 0.4, 0.0), 0.0055, 0.012, "brass", n=12, centred=False)


# ---------------------------------------------------------------------------------------------------------
# Roof rack (upgrade): clamped to the roof on four feet (base plate, clamp block, two bolts each), raised
# on posts, a box-section frame with its slats, and upright stakes along the sides with lashing eyes for
# straps (the person, 2 Dec 2026: "roof bar mounting clamps, roof bar raised above roof, vertical parts of
# roof bar for strapping onto"). It stood 18 cm over the roof on nothing before.
# ---------------------------------------------------------------------------------------------------------
def build_roof_rack():
    P = T.part("upg_roofRack")
    roof = 3.05
    fy = 3.30            # the frame's underside
    xs, z0, z1 = 0.40, -0.336, 0.664
    for sx in (1, -1):
        for z in (-0.276, 0.604):
            x = sx * xs
            P.box((x - 0.035, roof, z - 0.05), (x + 0.035, roof + 0.006, z + 0.05), "black_metal", 0.0012)
            P.box((x - 0.02, roof + 0.006, z - 0.03), (x + 0.02, roof + 0.03, z + 0.03), "black_metal", 0.002)
            for dz in (-0.038, 0.038):
                P.bolt((x, roof + 0.006, z + dz), (0, 1, 0), "raw_steel", s=0.011, h=0.0045, stud=0.006, washer=True)
            P.box((x - 0.0125, roof + 0.03, z - 0.0125), (x + 0.0125, fy, z + 0.0125), "black_metal", 0.0015)
            P.beam((x, roof + 0.03, z - sx * 0.0 + (0.012 if z < 0 else -0.012)), (x, fy - 0.004, z + (0.09 if z < 0 else -0.09)), 0.012, 0.012, "black_metal", up=(1, 0, 0))
    # Frame: side rails and end rails (box section), welded corners; slats across.
    for sx in (1, -1):
        P.box((sx * (xs - 0.0125), fy, z0), (sx * (xs + 0.0125), fy + 0.025, z1), "black_metal", 0.002)
    for z in (z0 + 0.0125, z1 - 0.0125):
        P.box((-xs + 0.0125, fy, z - 0.0125), (xs - 0.0125, fy + 0.025, z + 0.0125), "black_metal", 0.002)
        for sx in (1, -1):
            P.seam((sx * (xs - 0.0125), fy + 0.025, z - 0.0125), (sx * (xs - 0.0125), fy + 0.025, z + 0.0125), "black_metal", w=0.005, h=0.002)
    for z in (-0.136, 0.064, 0.264, 0.464):
        P.box((-xs + 0.0125, fy + 0.004, z - 0.03), (xs - 0.0125, fy + 0.021, z + 0.03), "paint_trim", 0.002)
        for sx in (1, -1):
            P.bolt((sx * (xs - 0.03), fy + 0.021, z), (0, 1, 0), "raw_steel", s=0.009, h=0.003, stud=0, washer=False)
    # Upright stakes on the side rails and the ends, each with a lashing eye at its top.
    for sx in (1, -1):
        for z in (z0 + 0.0125, 0.164, z1 - 0.0125):
            x = sx * xs
            P.box((x - 0.009, fy + 0.025, z - 0.009), (x + 0.009, 3.43, z + 0.009), "black_metal", 0.0015)
            P.tube((x, 3.442, z), (0, 0, 1), 0.016, 0.009, 0.006, "raw_steel", n=12)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Winches (upgrades): a mounting plate on the bumper's face, the base, two end frames, a gear case and a
# bearing housing (an electric motor on the electric one), the drum with its wire rope wound on in turns
# (the person: "winch with rolled up cable"), the rope's tail to a roller fairlead at the front, tie rods,
# the free-spool lever.
# ---------------------------------------------------------------------------------------------------------
def winch_unit(P, xa, xb, cy, cz, back, front, sign, rope_to=None, motor=None):
    """One drum between end frames at x xa..xb, drum axis (cy, cz); back is the mounting face (z), front the
    fairlead face, sign +1 for a winch facing forward, -1 facing back."""
    F = lambda dz: back + sign * dz  # noqa: E731
    plate_t = 0.012
    frame = [(F(0.008), cy - 0.106), (F(0.008), cy + 0.07), (F(0.04), cy + 0.09), (front - sign * 0.012, cy + 0.09), (front - sign * 0.012, cy - 0.106)]
    for x in (xa, xb - plate_t):
        out = 1 if x > (xa + xb) / 2 else -1
        P.prism(frame, "x", x, x + plate_t, "paint_frame", 0.002)
        for (dy, dz) in ((-0.07, 0.045), (0.05, 0.045), (-0.07, 0.12), (0.05, 0.12)):
            P.bolt((x + (plate_t if out > 0 else 0.0), cy + dy, F(dz)), (out, 0, 0), "paint_frame", s=0.012, h=0.003, stud=0, washer=False)
    r_core, r_fl = 0.042, 0.082
    x0 = xa + plate_t + 0.045
    x1 = xb - plate_t - 0.03
    L = x1 - x0
    P.cyl(((x0 + x1) / 2, cy, cz), (1, 0, 0), r_core, L, "raw_steel", n=32)
    for x in (x0, x1):
        P.cyl((x, cy, cz), (1, 0, 0), r_fl, 0.008, "paint_frame", n=40)
    # Gear case (left end) and bearing housing (right).
    P.box((xa + plate_t, cy - 0.075, cz - 0.07), (x0 - 0.004, cy + 0.075, cz + 0.07), "paint_frame", 0.004)
    for dz in (-0.045, 0.045):
        P.bolt(((xa + plate_t + x0) / 2, cy + 0.075, cz + dz), (0, 1, 0), "paint_frame", s=0.009, h=0.004, stud=0, washer=False)
    P.cyl((x1 + 0.004, cy, cz), (1, 0, 0), 0.05, xb - plate_t - x1 - 0.004, "paint_frame", n=32, centred=False)
    # Wire rope: turns side by side, two full layers and part of a third.
    d = 0.011
    for layer, (lx0, lx1) in enumerate(((x0 + 0.01, x1 - 0.01), (x0 + 0.01, x1 - 0.01), (x0 + 0.01, x0 + 0.5 * (x1 - x0)))):
        R = r_core + d / 2 + layer * d * 0.92
        k = int((lx1 - lx0) / d)
        for i in range(k):
            x = lx0 + d / 2 + i * d + (d / 2 if layer == 1 else 0.0)
            if x > lx1:
                break
            prof = [(R + d / 2 * math.cos(t), d / 2 * math.sin(t)) for t in [2 * math.pi * j / 6 for j in range(6)]]
            P.sweep_ring(Vector((x, cy, cz)), (1, 0, 0), prof, "raw_steel", n=28)
    # Rope's tail from the top of the drum to the fairlead; the fairlead: a frame and four rollers.
    top = Vector(((x0 + x1) / 2 if rope_to is None else rope_to, cy + r_core + 2.5 * d, cz))
    fair = Vector((top.x, cy, front - sign * 0.006))
    P.cyl((top + fair) / 2, fair - top, d / 2, (fair - top).length + 0.01, "raw_steel", n=8)
    fw, fh = 0.13, 0.065
    for (a, b) in (((top.x - fw, cy - fh), (top.x + fw, cy - fh + 0.014)), ((top.x - fw, cy + fh - 0.014), (top.x + fw, cy + fh)),
                   ((top.x - fw, cy - fh), (top.x - fw + 0.014, cy + fh)), ((top.x + fw - 0.014, cy - fh), (top.x + fw, cy + fh))):
        P.box((a[0], a[1], front - sign * 0.012), (b[0], b[1], front), "paint_frame", 0.0015)
    for y in (cy - fh + 0.026, cy + fh - 0.026):
        P.cyl((top.x, y, front - sign * 0.006), (1, 0, 0), 0.012, 2 * fw - 0.03, "raw_steel", n=16)
    for x in (top.x - fw + 0.026, top.x + fw - 0.026):
        P.cyl((x, cy, front - sign * 0.006), (0, 1, 0), 0.012, 2 * fh - 0.03, "raw_steel", n=16)
    # The fairlead's mounting bars between the end frames, under and over it; tie rods.
    P.box((xa + plate_t, cy - 0.106, front - sign * 0.020), (xb - plate_t, cy - fh, front - sign * 0.012), "paint_frame", 0.0015)
    P.box((xa + plate_t, cy + fh, front - sign * 0.020), (xb - plate_t, cy + 0.09, front - sign * 0.012), "paint_frame", 0.0015)
    for y in (cy - 0.09, cy + 0.075):
        P.cyl(((xa + xb) / 2, y, F(0.13)), (1, 0, 0), 0.008, xb - xa, "raw_steel", n=10)
    # Free-spool lever on the gear case.
    gx = (xa + plate_t + x0) / 2
    P.cyl((gx, cy + 0.075, cz), (0, 1, 0), 0.012, 0.006, "raw_steel", n=12, centred=False)
    P.beam((gx, cy + 0.081, cz), (gx, cy + 0.081 + 0.0, cz + sign * 0.06), 0.008, 0.006, "raw_steel", up=(0, 1, 0))
    if motor:
        mx0, mx1 = motor
        P.cyl(((mx0 + mx1) / 2, cy, cz), (1, 0, 0), 0.066, mx1 - mx0 - 0.01, "paint_frame", n=40)
        for k in range(12):
            t = 2 * math.pi * (k + 0.5) / 12
            if abs(math.cos(t)) < 0.9:
                P.obox(((mx0 + mx1) / 2, cy + 0.068 * math.cos(t), cz + 0.068 * math.sin(t)), (1, 0, 0), (0, math.cos(t), math.sin(t)), (0, -math.sin(t), math.cos(t)),
                       ((mx1 - mx0) / 2 - 0.03, 0.004, 0.003), "paint_frame", 0.0)
        P.cyl((mx1 - 0.005, cy, cz), (1, 0, 0), 0.05, 0.01, "raw_steel", n=32)
        P.box(((mx0 + mx1) / 2 - 0.04, cy + 0.066, cz - 0.03), ((mx0 + mx1) / 2 + 0.04, cy + 0.088, cz + 0.03), "paint_frame", 0.003)
        for dx in (-0.02, 0.02):
            P.cyl(((mx0 + mx1) / 2 + dx, cy + 0.088, cz), (0, 1, 0), 0.005, 0.006, "raw_steel", n=8, centred=False)
    # Mounting plate and base.
    lo, hi = min(xa, mx0 if motor else xa), max(xb, mx1 if motor else xb)
    P.box((lo, cy - 0.11, back), (hi, cy + 0.09, F(0.008)), "paint_frame", 0.002)
    P.box((lo, cy - 0.11, F(0.008)), (hi, cy - 0.098, front - sign * 0.004), "paint_frame", 0.002)
    for x in (lo + 0.03, hi - 0.03):
        for y in (cy - 0.07, cy + 0.06):
            P.bolt((x, y, F(0.008)), (0, 0, sign), "paint_frame", s=0.016, h=0.006, stud=0.008, washer=True)


def build_winches():
    out = []
    specs = {"upg_winchUprated": [(-0.28, 0.28, None)], "upg_winchHeavy": [(-0.34, 0.34, None)],
             "upg_winchElectric": [(-0.25, 0.25, (0.25, 0.43))], "upg_twinWinch": [(-0.55, -0.03, None), (0.03, 0.55, None)]}
    for pid, units in specs.items():
        P = T.part(pid)
        for (xa, xb, motor) in units:
            winch_unit(P, xa, xb, 0.80, 3.99, 3.9006, 4.074, 1, rope_to=(xa + xb) / 2, motor=motor)
        out.append(P)
    P = T.part("upg_rearWinch")
    winch_unit(P, -0.30, 0.30, 0.865, -4.235, -4.1008, -4.3468, -1)
    for sx in (1, -1):
        P.box((sx * 0.30, 0.86, -4.1088), (sx * 0.50, 0.976, -4.1008), "paint_frame", 0.002)
        for y in (0.89, 0.95):
            P.bolt((sx * 0.45, y, -4.1088), (0, 0, -1), "paint_frame", s=0.014, h=0.005, stud=0.006, washer=True)
    out.append(P)
    return out


# ---------------------------------------------------------------------------------------------------------
# Front bumper: a heavy C-channel (web at the front), its ends chamfered and capped, gussets inside, a strip
# of raised tread on the top, the bolts where vehicle.json has them and more along the web.
# ---------------------------------------------------------------------------------------------------------
def build_bumper():
    P = T.part("bumper")
    F, t = 3.9, 0.008
    x0, y0, y1 = 1.398, 0.852, 1.098
    P.box((-(x0 - 0.04), y0, F - t), (x0 - 0.04, y1, F), "paint", 0.002)
    for (ya, yb) in ((y0, y0 + t), (y1 - t, y1)):
        P.box((-(x0 - 0.04), ya, 3.802), (x0 - 0.04, yb, F - t), "paint", 0.0015)
    for s in (1, -1):
        P.hull([(s * (x0 - 0.04), y, F) for y in (y0, y1)] + [(s * x0, y, F - 0.05) for y in (y0, y1)]
               + [(s * (x0 - 0.04 - t * 0.7), y, F - t) for y in (y0, y1)] + [(s * (x0 - t * 0.7), y, F - 0.05 - t * 0.7) for y in (y0, y1)], "paint", 0.0015)
        P.hull([(s * x0, y, F - 0.05) for y in (y0, y1)] + [(s * x0, y, 3.802) for y in (y0, y1)]
               + [(s * (x0 - t), y, F - 0.05) for y in (y0, y1)] + [(s * (x0 - t), y, 3.802) for y in (y0, y1)], "paint", 0.0015)
        P.seam((s * (x0 - 0.04), y1, F), (s * x0, y1, F - 0.05), "paint", w=0.007, h=0.003)
        P.seam((s * (x0 - 0.04), y0, F), (s * x0, y0, F - 0.05), "paint", w=0.007, h=0.003, n=(0, -1, 0))
        for x in (0.35, 0.75, 1.15):
            P.box((s * x - 0.005, y0 + t, 3.805), (s * x + 0.005, y1 - t, F - t), "paint", 0.001)
    # Bumper irons: a box bracket inside the channel onto each chassis rail horn (the horns end at 3.8), with
    # its gusset and two bolts through the face. Dead Iron's solid bumper block sat on the horns.
    for s in (1, -1):
        P.box((s * 0.45 - 0.05, 0.90, 3.797), (s * 0.45 + 0.05, 1.05, F - t), "paint", 0.002)
        P.hull([(s * 0.45 + e, y, z) for e in (-0.004, 0.004)
                for (y, z) in ((1.049, 3.81), (1.049, F - t), (1.088, F - t))], "paint", 0.0)
    # Raised tread on the top flange.
    for k in range(28):
        x = -1.30 + k * (2.60 / 27)
        for j, z in enumerate((3.825, 3.855, 3.885 - 0.01)):
            a = 0.012 if (k + j) % 2 else -0.012
            P.hull([(x - 0.012, y1, z - 0.004 + a * 0.3), (x + 0.012, y1, z + 0.004 - a * 0.3),
                    (x - 0.012, y1 + 0.003, z - 0.004 + a * 0.3), (x + 0.012, y1 + 0.003, z + 0.004 - a * 0.3),
                    (x - 0.010, y1, z - 0.0015 + a * 0.3), (x + 0.014, y1, z + 0.0065 - a * 0.3)], "paint", 0.0)
    for b in T.bolts("bumper"):
        P.bolt((b.x, b.y, F), (0, 0, 1), "paint", s=0.024, h=0.0035, stud=0, washer=False)
    for x in (-1.2, -0.45, 0.45, 1.2):
        for y in (0.90, 1.05):
            P.bolt((x, y, F), (0, 0, 1), "paint", s=0.018, h=0.0035, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Rear-view mirrors: rectangular heads (the person, 2 Dec 2026), a pressed steel back, the glass in a steel
# rim, two tube arms on foot plates bolted (vehicle.json's bolts) to the bracket on the cab side.
# ---------------------------------------------------------------------------------------------------------
def build_mirror(P, s):
    X = lambda x: s * x  # noqa: E731
    xa, xb = 1.878, 2.032
    ya, yb = 2.442, 2.858
    P.hull([(X(x), y, z) for x in (xa, xb) for y in (ya, yb) for z in (1.186, 1.212)]
           + [(X(x), y, 1.226) for x in (xa + 0.016, xb - 0.016) for y in (ya + 0.016, yb - 0.016)], "paint_frame", 0.002)
    for (a, b) in (((xa, ya), (xb, ya + 0.008)), ((xa, yb - 0.008), (xb, yb)), ((xa, ya), (xa + 0.008, yb)), ((xb - 0.008, ya), (xb, yb))):
        P.box((X(a[0]), a[1], 1.181), (X(b[0]), b[1], 1.186), "raw_steel", 0.0005)
    P.box((X(xa + 0.008), ya + 0.008, 1.1825), (X(xb - 0.008), yb - 0.008, 1.186), "raw_steel", 0.0)
    bolts = T.bolts(P.id)
    for pair in (bolts[:2], bolts[2:]):
        yc = (pair[0].y + pair[1].y) / 2
        P.box((X(1.650), yc - 0.045, 1.192), (X(1.66), yc + 0.045, 1.238), "black_metal", 0.0012)
        for b in pair:
            P.bolt((X(1.66), b.y, b.z), (s, 0, 0), "black_metal", s=0.010, h=0.004, stud=0, washer=True)
        P.cyl((X(1.66), yc, 1.2285), (s, 0, 0), 0.011, xa - 1.66 + 0.004, "paint_frame", n=12, centred=False)
        P.box((X(1.66), yc - 0.016, 1.218), (X(1.676), yc + 0.016, 1.238), "black_metal", 0.001)
        P.box((X(xa - 0.016), yc - 0.016, 1.212), (X(xa + 0.004), yc + 0.016, 1.238), "black_metal", 0.001)
        P.bolt((X(xa - 0.006), yc, 1.238), (0, 0, 1), "raw_steel", s=0.008, h=0.003, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Shell: the cab's front bulkhead and the dash, and the ballast box behind the cab (heavy plate on vertical
# channel stiffeners, angle corner posts, a rub rail, the lid with its two access hatches, the bearer rails
# it sits on).
# ---------------------------------------------------------------------------------------------------------
def build_shell():
    P = T.part("shell")
    # Bulkhead (below the screen) with its stiffeners inside and rivets round it.
    P.box((-1.247, 1.502, 1.216), (1.247, 2.248, 1.22), "paint", 0.0012)
    for x in (-0.8, -0.3, 0.3, 0.8):
        P.box((x - 0.02, 1.52, 1.20), (x + 0.02, 1.91, 1.216), "paint", 0.0012)
    P.box((-1.22, 2.20, 1.2), (1.22, 2.248, 1.216), "paint", 0.0012)
    P.rivets((-1.22, 1.53, 1.22), (1.22, 1.53, 1.22), 0.09, (0, 0, 1), "paint", r=0.004)
    P.rivets((-1.22, 2.225, 1.22), (1.22, 2.225, 1.22), 0.09, (0, 0, 1), "paint", r=0.004)
    # Two fresh-air vents under the screen: the opening's frame, wire mesh behind, the flap hung on a piano
    # hinge along its top and propped open on a notched stay, rubber seal round the opening.
    for xc in (-0.55, 0.55):
        x0, x1 = xc - 0.26, xc + 0.26
        P.box((x0, 2.155, 1.22), (x1, 2.163, 1.226), "paint", 0.001)
        P.box((x0, 2.237, 1.22), (x1, 2.245, 1.226), "paint", 0.001)
        P.box((x0, 2.163, 1.22), (x0 + 0.008, 2.237, 1.226), "paint", 0.001)
        P.box((x1 - 0.008, 2.163, 1.22), (x1, 2.237, 1.226), "paint", 0.001)
        P.box((x0 + 0.008, 2.163, 1.2185), (x1 - 0.008, 2.237, 1.2195), "black_metal", 0.0)
        for k in range(11):
            x = x0 + 0.02 + k * 0.048
            P.box((x - 0.0012, 2.165, 1.2195), (x + 0.0012, 2.235, 1.2205), "black_metal", 0.0)
        for k in range(4):
            y = 2.172 + k * 0.019
            P.box((x0 + 0.01, y - 0.0012, 1.2195), (x1 - 0.01, y + 0.0012, 1.2205), "black_metal", 0.0)
        P.box((x0 + 0.008, 2.163, 1.226), (x1 - 0.008, 2.166, 1.229), "rubber", 0.0006)
        P.cyl((xc, 2.247, 1.232), (1, 0, 0), 0.0045, 0.52, "paint", n=10)
        tilt = math.radians(24)
        hy, hz = 2.247, 1.232
        flap = [(xx, hy - d * math.cos(tilt) + e * math.sin(tilt), hz + d * math.sin(tilt) + e * math.cos(tilt))
                for xx in (x0, x1) for d in (0.0, 0.088) for e in (-0.002, 0.002)]
        P.hull(flap, "paint", 0.0012)
        for xx in (x0 + 0.012, x1 - 0.012):
            P.hull([(xx + dx, hy - d * math.cos(tilt) + e * math.sin(tilt), hz + d * math.sin(tilt) + e * math.cos(tilt))
                    for dx in (-0.002, 0.002) for d in (0.004, 0.084) for e in (0.002, 0.012)], "paint", 0.0006)
        fy, fz = hy - 0.088 * math.cos(tilt), hz + 0.088 * math.sin(tilt)
        P.beam((xc, fy + 0.004, fz - 0.002), (xc, 2.17, 1.226), 0.006, 0.003, "raw_steel", up=(1, 0, 0))
        P.box((xc - 0.012, fy - 0.01, fz - 0.004), (xc + 0.012, fy + 0.008, fz + 0.002), "paint", 0.0008)
    # Dash: the panel the instruments sit in, its top to the bulkhead, its lip, end plates to the cab sides,
    # and the small pod the warning lamp sits on.
    P.box((-1.222, 1.915, 1.048), (1.222, 2.245, 1.2), "paint", 0.003)           # (a closed box, as Dead Iron's)
    P.box((-1.222, 1.90, 1.03), (1.222, 1.915, 1.07), "paint", 0.0012)
    P.box((-1.222, 2.245, 1.044), (1.222, 2.249, 1.20), "paint", 0.0012)
    for s in (1, -1):
        P.box((s * 1.216, 1.90, 1.03), (s * 1.222, 2.249, 1.2), "paint", 0.0008)
    P.box((-0.14, 2.245, 1.14), (0.035, 2.265, 1.17), "paint", 0.0015)
    P.rivets((-1.2, 2.23, 1.048), (1.2, 2.23, 1.048), 0.1, (0, 0, -1), "paint", r=0.0035)
    # Ballast box.
    X0, YB, YT = 1.398, 1.502, 2.30
    ZF, ZB = -1.002, -4.098
    YL = 2.3545                                                                  # (the walls run up to the lid's plate)
    for s in (1, -1):
        P.box((s * (X0 - 0.006), YB, ZB), (s * X0, YL, ZF), "paint", 0.0015)
    P.box((-X0, YB, ZF - 0.006), (X0, YL, ZF), "paint", 0.0015)
    P.box((-X0, YB, ZB), (X0, YL, ZB + 0.006), "paint", 0.0015)
    P.box((-X0, YB, ZB), (X0, YB + 0.006, ZF), "paint", 0.0015)
    # Corner posts (angle) and welds down them.
    for sx in (1, -1):
        for (z, sz) in ((ZF, 1), (ZB, -1)):
            P.box((sx * X0, YB, z - sz * 0.06), (sx * (X0 + 0.010), YT, z), "paint", 0.002)
            P.box((sx * (X0 - 0.06), YB, z), (sx * (X0 + 0.010), YT, z + sz * 0.010), "paint", 0.002)
            P.seam((sx * (X0 + 0.010), YB + 0.02, z - sz * 0.06), (sx * (X0 + 0.010), YT - 0.02, z - sz * 0.06), "paint", w=0.006, h=0.0025, n=(sx, 0, -sz))
    # Vertical channel stiffeners on the sides, front and back, and a rub rail round the top.
    for s in (1, -1):
        for z in (-1.30, -2.10, -2.95, -3.70):
            P.box((s * X0, YB + 0.01, z - 0.035), (s * (X0 + 0.016), YT - 0.11, z - 0.029), "paint", 0.001)
            P.box((s * X0, YB + 0.01, z + 0.029), (s * (X0 + 0.016), YT - 0.11, z + 0.035), "paint", 0.001)
            P.box((s * (X0 + 0.010), YB + 0.01, z - 0.035), (s * (X0 + 0.016), YT - 0.11, z + 0.035), "paint", 0.001)
        P.box((s * X0, 2.19, ZB + 0.06), (s * (X0 + 0.016), 2.225, ZF - 0.06), "paint", 0.002)
        P.rivets((s * (X0 + 0.016), 2.2075, ZB + 0.1), (s * (X0 + 0.016), 2.2075, ZF - 0.1), 0.15, (s, 0, 0), "paint", r=0.0045)
    for (z, sz) in ((ZF, 1), (ZB, -1)):
        for x in (-0.9, -0.3, 0.3, 0.9):
            P.box((x - 0.035, YB + 0.01, z), (x + 0.035, YT - 0.11, z + sz * 0.012), "paint", 0.001)
        P.box((-X0 + 0.06, 2.19, z), (X0 - 0.06, 2.225, z + sz * 0.012), "paint", 0.002)
    # Amber side markers on the box, in chromed bezels on rubber gaskets (between the stiffeners).
    for s in (1, -1):
        for z in (-1.70, -3.33):
            P.box((s * X0, 2.10, z - 0.045), (s * (X0 + 0.004), 2.16, z + 0.045), "rubber", 0.001)
            P.box((s * (X0 + 0.004), 2.105, z - 0.04), (s * (X0 + 0.013), 2.155, z + 0.04), "chrome", 0.002)
            P.box((s * (X0 + 0.013), 2.111, z - 0.034), (s * (X0 + 0.018), 2.149, z + 0.034), "lamp_amber", 0.0015)
    # Lid: plate with a deep skirt, two access hatches with knuckle hinges, rivet lines.
    P.box((-1.418, 2.354, -4.118), (1.418, 2.36, -0.982), "paint", 0.002)
    for s in (1, -1):
        P.box((s * 1.414, YT, -4.118), (s * 1.418, 2.354, -0.982), "paint", 0.001)
    for (z, sz) in ((-0.982, 1), (-4.118, -1)):
        P.box((-1.418, YT, z - sz * 0.004), (1.418, 2.354, z), "paint", 0.001)
    for (z0, z1) in ((-2.25, -1.75), (-3.35, -2.85)):
        for (a, b) in (((0.06, z0), (0.98, z0 + 0.012)), ((0.06, z1 - 0.012), (0.98, z1)), ((0.06, z0), (0.072, z1)), ((0.968, z0), (0.98, z1))):
            P.box((a[0], 2.36, a[1]), (b[0], 2.3635, b[1]), "paint", 0.0006)
        for zc in (z0 + 0.1, z1 - 0.1):
            P.cyl((0.05, 2.366, zc), (0, 0, 1), 0.006, 0.08, "paint", n=10)
            P.box((0.044, 2.36, zc - 0.04), (0.06, 2.362, zc + 0.04), "paint", 0.0004)
    for s in (1, -1):
        P.rivets((s * 1.39, 2.36, -4.09), (s * 1.39, 2.36, -1.01), 0.12, (0, 1, 0), "paint", r=0.0045)
    P.rivets((-1.36, 2.36, -1.01), (1.36, 2.36, -1.01), 0.12, (0, 1, 0), "paint", r=0.0045)
    P.rivets((-1.36, 2.36, -4.09), (1.36, 2.36, -4.09), 0.12, (0, 1, 0), "paint", r=0.0045)
    # Bearer rails under the box: channel, with bolted cleats down to the chassis.
    for s in (1, -1):
        P.box((s * 0.536, 1.152, -3.898), (s * 0.54, 1.498, -1.202), "paint", 0.001)
        P.box((s * 0.5, 1.152, -3.898), (s * 0.54, 1.16, -1.202), "paint", 0.001)
        P.box((s * 0.5, 1.49, -3.898), (s * 0.54, 1.498, -1.202), "paint", 0.001)
        P.box((s * 0.5, 1.16, -3.898), (s * 0.504, 1.49, -1.202), "paint", 0.001)
        for z in (-1.4, -2.0, -2.6, -3.2, -3.75):
            P.box((s * 0.54, 1.152, z - 0.04), (s * 0.548, 1.26, z + 0.04), "paint", 0.0008)
            for y in (1.18, 1.235):
                P.bolt((s * 0.548, y, z), (s, 0, 0), "paint", s=0.012, h=0.004, stud=0, washer=False)
            P.seam((s * 0.536, 1.498, z - 0.05), (s * 0.536, 1.498, z + 0.05), "paint", w=0.006, h=0.0025, n=(s, 1, 0))
    return [P]


# ---------------------------------------------------------------------------------------------------------
# `fixed` (chassis, floor, steps, tank, exhaust stack: carried over; next round) with Dead Iron's four solid
# seat blocks swapped for real seats, the steering column the wheel hung from (it floated 19 cm off the dash),
# and the exhaust stack's two clamps to the cab back.
# ---------------------------------------------------------------------------------------------------------
def seat(P, x0, x1, z0, z1, ytop, zb, ybt):
    # Box: welded steel, louvred riser at the front.
    P.box((x0, 1.502, z0), (x1, ytop - 0.10, z1), "paint_frame", 0.002)
    for k in range(4):
        y = 1.56 + 0.045 * k
        P.hull([(x0 + 0.06, y, z1), (x1 - 0.06, y, z1), (x0 + 0.06, y + 0.014, z1 + 0.008), (x1 - 0.06, y + 0.014, z1 + 0.008),
                (x0 + 0.06, y + 0.005, z1), (x1 - 0.06, y + 0.005, z1), (x0 + 0.06, y + 0.018, z1 + 0.006), (x1 - 0.06, y + 0.018, z1 + 0.006)], "paint_frame", 0.0)
    # Cushion: base pad, four pleats.
    P.box((x0 + 0.01, ytop - 0.10, z0 + 0.01), (x1 - 0.01, ytop - 0.016, z1 - 0.005), "canvas", 0.008)
    n = 4
    w = (z1 - z0 - 0.03) / n
    for k in range(n):
        za = z0 + 0.015 + k * w
        P.hull([(x0 + 0.02, ytop - 0.017, za + 0.004), (x1 - 0.02, ytop - 0.017, za + 0.004), (x0 + 0.02, ytop - 0.017, za + w - 0.004), (x1 - 0.02, ytop - 0.017, za + w - 0.004),
                (x0 + 0.03, ytop, za + 0.012), (x1 - 0.03, ytop, za + 0.012), (x0 + 0.03, ytop, za + w - 0.012), (x1 - 0.03, ytop, za + w - 0.012)], "canvas", 0.002)
    # Back: pad and pleats facing forward, the tube frame behind it down to the box.
    P.box((x0 + 0.01, ytop + 0.01, zb), (x1 - 0.01, ybt, zb + 0.085), "canvas", 0.008)
    h = (ybt - ytop - 0.05) / 4
    for k in range(4):
        ya = ytop + 0.035 + k * h
        P.hull([(x0 + 0.02, ya + 0.004, zb + 0.085), (x1 - 0.02, ya + 0.004, zb + 0.085), (x0 + 0.02, ya + h - 0.004, zb + 0.085), (x1 - 0.02, ya + h - 0.004, zb + 0.085),
                (x0 + 0.03, ya + 0.012, zb + 0.10), (x1 - 0.03, ya + 0.012, zb + 0.10), (x0 + 0.03, ya + h - 0.012, zb + 0.10), (x1 - 0.03, ya + h - 0.012, zb + 0.10)], "canvas", 0.002)
    for x in (x0 + 0.03, x1 - 0.03):
        P.cyl((x, (1.80 + ybt) / 2, zb - 0.011), (0, 1, 0), 0.011, ybt - 1.80 + 0.02, "paint_frame", n=10)
    P.cyl(((x0 + x1) / 2, ybt - 0.02, zb - 0.011), (1, 0, 0), 0.011, x1 - x0 - 0.05, "paint_frame", n=10)


def build_fixed():
    old = T.import_old("fixed")
    def keep(tag, pts):
        if tag == "canvas":
            return False      # (Dead Iron's solid seat blocks: modelled seats below)
        if tag == "raw_steel" and min(p.y for p in pts) > 0.975 and max(p.y for p in pts) < 1.025 and min(abs(p.x) for p in pts) > 0.89:
            return False      # (the two flat step plates: grip-tread steps below)
        return True
    T.drop_pieces(old, "fixed", keep)
    P = T.part("fixed")
    # Steps under the doors: galvanised grip-tread (raised serrated ribs), the plate's edges turned
    # down, bolted to the old hangers.
    for sx in (1, -1):
        X = lambda x: sx * x  # noqa: E731
        P.box((X(0.9), 1.014, -0.1), (X(1.4), 1.019, 1.0), "raw_steel", 0.0012)
        P.box((X(1.395), 0.98, -0.1), (X(1.4), 1.014, 1.0), "raw_steel", 0.001)
        P.box((X(0.9), 0.98, -0.1), (X(0.905), 1.014, 1.0), "raw_steel", 0.001)
        for z in (-0.1, 0.995):
            P.box((X(0.905), 0.98, z), (X(1.395), 1.014, z + 0.005), "raw_steel", 0.001)
        for i in range(11):
            x = 0.93 + i * 0.044
            teeth = [(-0.09, 1.019)]
            z = -0.085
            while z < 0.985:
                teeth += [(z, 1.0215), (z + 0.006, 1.026), (z + 0.012, 1.0215)]
                z += 0.024
            teeth += [(0.99, 1.019)]
            P.prism(teeth, "x", X(x) - 0.006, X(x) + 0.006, "raw_steel", 0.0)
        for z in (0.0, 0.9):
            P.bolt((X(1.2), 1.019, z), (0, 1, 0), "raw_steel", s=0.012, h=0.004, stud=0, washer=False)
    for (x0, x1) in ((0.25, 0.85), (-0.85, -0.25)):
        seat(P, x0, x1, -0.50, 0.0, 1.92, -0.60, 2.55)
    # Steering column: from the wheel's hub (fixtures) down and forward through the dash to the bulkhead.
    hub = Vector((0.5, 2.19, 0.805))
    d = Vector((0, -0.82, 0.6)).normalized()
    L = (1.216 - hub.z) / d.z
    P.cyl(hub + d * (L / 2), d, 0.028, L, "paint_frame", n=16)
    P.cyl(hub + d * 0.02, d, 0.04, 0.04, "paint_frame", n=16)
    foot = hub + d * L
    P.box((foot.x - 0.07, foot.y - 0.07, 1.205), (foot.x + 0.07, foot.y + 0.07, 1.215), "paint_frame", 0.0015)
    for (dx, dy) in ((-0.05, -0.05), (0.05, -0.05), (-0.05, 0.05), (0.05, 0.05)):
        P.bolt((foot.x + dx, foot.y + dy, 1.205), (0, 0, -1), "paint_frame", s=0.011, h=0.004, stud=0, washer=False)
    # Its clamp to the dash's lip.
    P.box((0.46, 1.90, 1.03), (0.54, 1.912, 1.085), "paint_frame", 0.001)
    # Exhaust stack clamps: a band round the pipe, a strap back to a foot on the cab's back.
    for y in (2.05, 2.85):
        P.tube((-1.1, y, -0.9), (0, 1, 0), 0.052, 0.045, 0.03, "raw_steel", n=16)
        P.box((-1.112, y - 0.015, -0.852), (-1.088, y + 0.015, -0.806), "raw_steel", 0.001)
        P.box((-1.14, y - 0.035, -0.807), (-1.06, y + 0.035, -0.801), "raw_steel", 0.001)
        for dy in (-0.022, 0.022):
            P.bolt((-1.125, y + dy, -0.807), (0, 0, -1), "raw_steel", s=0.009, h=0.0035, stud=0, washer=False)
    stays(P)
    new = P.build()
    new.location = (0, 0, 0)
    return kv.join([old, new])


# ---------------------------------------------------------------------------------------------------------
# Round 2: nothing hangs in the air. Every part this script does not model anew keeps its refined old shape
# (kit_refine) and gets the stays find_brackets.py found for it (colossus_brackets.json: from each loose
# piece to the nearest of the truck): a round stay with a hex flange at each end, or a spacer boss where
# the gap is under 35 mm (as the Drover's).
# ---------------------------------------------------------------------------------------------------------
BRACKETS_FILE = os.path.join(HERE, "colossus_brackets.json")
BRACKETS = json.load(open(BRACKETS_FILE)) if os.path.exists(BRACKETS_FILE) else {}
ROUND2 = sorted(k for k in BRACKETS if k != "fixed")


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


ROOF_TOP = 3.05
KIT = {     # (the add-ons the shared kit models: they stand on the roof on their own feet)
    "upg_airHorns": lambda P, lo, hi: (ku.air_horns(P, lo, hi, ROOF_TOP),          # (and a painted pad under the foot)
                                       P.box((lo[0] + 0.01, ROOF_TOP, lo[2] + 0.02), (hi[0] - 0.01, ROOF_TOP + 0.004, hi[2] - 0.02), "paint_frame", 0.001)),
    "upg_roofLampBar": lambda P, lo, hi: ku.lamp_bar(P, lo, hi, ROOF_TOP, n_lamps=4),
}


def build_round2(only):
    out = []
    for pid in ROUND2:
        if only and pid not in only:
            continue
        P = T.part(pid)
        if pid in KIT:
            b = T.parts[pid]["bounds"]
            KIT[pid](P, b["min"], b["max"])
        else:
            kf.refine(P, os.path.join(T.old_dir, T.parts[pid]["file"]))
        stays(P)
        out.append(P)
    return out


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    render = argv[argv.index("--render") + 1] if "--render" in argv else None
    only = set(argv[argv.index("--only") + 1].split(",")) if "--only" in argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []
    parts += build_roof()
    parts += T.pair("cabSideL", "cabSideR", build_cab_side)
    parts += T.pair("doorL", "doorR", build_door)
    parts += build_cab_back()
    parts += build_screen()
    parts += build_lid()
    parts += T.pair("wingL", "wingR", build_wing)
    parts += T.pair("innerWingL", "innerWingR", build_inner_wing)
    parts += build_grille()
    parts += T.pair("lampL", "lampR", build_lamp)
    parts += build_bumper()
    for (l, r) in (("wheel0", "wheel1"), ("wheel2", "wheel3"), ("wheel4", "wheel5")):
        parts += T.pair(l, r, build_wheel)
    parts += T.pair("mirrorL", "mirrorR", build_mirror)
    parts += build_shell()
    parts += build_roof_rack()
    parts += build_winches()
    parts += build_round2(only)
    objs = {P.id: P.build() for P in parts if only is None or P.id in only}
    if only is None or "fixed" in only:
        objs["fixed"] = build_fixed()
    T.write(objs)
    if render:
        T.save_blend(objs, os.path.join(render, "colossus_rebuild.blend"))


if __name__ == "__main__":
    main()

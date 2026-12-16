"""The Kintail Wayfarer rebuilt in Blender (the vehicle rebuild, stage B3; Docs/WayfarerRebuild.md).

Its body, cab and fittings are made here from script, part by part, each to the place, pivot and outline of
the part it replaces (Data/Vehicles/wayfarer/vehicle.json), in the Scout pilot's raw industrial style: flat
plate, folded sheet, box and channel section, hard chamfered edges, rivets, bolts and weld seams; round only
where the real thing is round. Its roof is back at Dead Iron's height (raise_cab.py, #271, had lifted it 11 cm
over a cut at 1.50 m); the front seats are lower and the player smaller (Docs/Avatar.md) so the driver fits.

    python3 Tools/vehicles/rebuild/blender/wayfarer.py [--only a,b] [--render DIR]   (pip bpy 5.3)
    python3 Tools/vehicles/rebuild/wayfarer_roof.py    (then: the roof's upgrades, points, changes, vehicle.json)

Writes Data/Vehicles/wayfarer/parts/<partId>.glb (origin at the part's pivot, glTF frame: x left, y up,
z forward, one material per surface tag named as the tag). The shared helpers are kit_vehicle.py's.
"""
import math
import json
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_shapes as kit  # noqa: E402
import kit_vehicle as kv  # noqa: E402
import kit_running as kr  # noqa: E402
import kit_refine as kf  # noqa: E402
from kit_vehicle import slab  # noqa: E402

T = kv.Truck("wayfarer")

# The person's raised bar (2 Dec 17:49): clearly different materials side by side. A rebuilt part may carry
# these tags beyond its old ones (changes.json addSurfaces, #476): chrome bright work, rubber seals and blades,
# black metal and bare steel fittings, lenses for trim lamps.
EXTRA_TAGS = ("chrome", "rubber", "black_metal", "raw_steel", "lamp_amber", "lamp_red")
_old_part = T.part


def _part(pid):
    P = _old_part(pid)
    P.tags += [t for t in EXTRA_TAGS if t not in P.tags]
    return P


T.part = _part
CUT, UP = 1.50, 0.11             # what raise_cab.py did to it (undone here: everything over the cut 11 cm down)

# Dead Iron's heights (the raised model's, less UP over the cut).
ROOF_TOP = 1.82                  # the roof's top skin (Dead Iron's 6 cm slab 1.76..1.82)
ROOF_SKIN = 0.0025
HOOP_TOP = 1.873                 # the roof hoops' top (the roof fitting point, points.json)
RAIL_TOP, RAIL_BOT = 1.758, 1.70  # the sides' top rail
BELT = 1.218                     # the waist (door and body tops)
GLASS_TOP = 1.70

# The front seats, lowered 6 cm so the smaller player sits under the roof at its original height.
SEAT_BOX_TOP = 0.85              # seat boxes (the shell); Dead Iron's seat block stood from the floor to 1.0
CUSHION_TOP = 0.95               # the cushions' top (Dead Iron's 1.0, the raised seat's 1.011)
FLOOR = 0.74


def X_(s):
    return lambda x: s * x


def arch_poly(za, zb, top, c, bottom):
    """A flat-topped wheel arch with its corners cut at 45 degrees, from (za, bottom) round to (zb, bottom)."""
    return [(za, bottom), (za, top - c), (za + c, top), (zb - c, top), (zb, top - c), (zb, bottom)]


def arch_return(P, s, pts, x_out, x_in, tag, t=0.002, outward=False):
    """The arch edge folded in (or a flare stood out): a strip along the (z, y) polyline from x_out to x_in."""
    X = X_(s)
    for (z0, y0), (z1, y1) in zip(pts[:-1], pts[1:]):
        d = Vector((0, y1 - y0, z1 - z0)).normalized()
        nrm = Vector((0, d.z, -d.y)) * (-1 if outward else 1)
        P.hull([(X(x_out), y0, z0), (X(x_out), y1, z1), (X(x_in), y0, z0), (X(x_in), y1, z1),
                (X(x_out), y0 + nrm.y * t, z0 + nrm.z * t), (X(x_out), y1 + nrm.y * t, z1 + nrm.z * t),
                (X(x_in), y0 + nrm.y * t, z0 + nrm.z * t), (X(x_in), y1 + nrm.y * t, z1 + nrm.z * t)], tag, 0.0)


# ---------------------------------------------------------------------------------------------------------
# Roof: a pressed steel panel at Dead Iron's height, flat top with transverse stiffening ribs, chamfered all
# round (flat facets), a skirt down onto the sides' top rails, rivets along the seam; over it Dead Iron's four
# hoops and two rails (the Wayfarer's safari frame) in box section, the hoops' legs on bolted feet at the
# gutters and on bolted saddles on the top, so nothing hangs in the air; roof bows inside.
# ---------------------------------------------------------------------------------------------------------
HOOPS = (0.20, -0.65, -1.50, -2.45)


def build_roof():
    P = T.part("roof")
    t = ROOF_SKIN
    top, ch, skirt = ROOF_TOP, 1.795, RAIL_TOP - 0.002
    xi, xo = 0.815, 0.848
    zf_i, zf_o, zb_i, zb_o = 0.322, 0.355, -2.592, -2.625
    slab(P, [(-xi, top, zb_i), (xi, top, zb_i), (xi, top, zf_i), (-xi, top, zf_i)], (0, 1, 0), t, "paint")
    for s in (1, -1):
        slab(P, [(s * xi, top, zb_i), (s * xi, top, zf_i), (s * xo, ch, zf_i), (s * xo, ch, zb_i)], (s, 1, 0), t, "paint")
    slab(P, [(-xi, top, zf_i), (xi, top, zf_i), (xi, ch, zf_o), (-xi, ch, zf_o)], (0, 1, 1), t, "paint")
    slab(P, [(-xi, top, zb_i), (xi, top, zb_i), (xi, ch, zb_o), (-xi, ch, zb_o)], (0, 1, -1), t, "paint")
    for sx in (1, -1):
        for (zi, zo, sz) in ((zf_i, zf_o, 1), (zb_i, zb_o, -1)):
            P.hull([(sx * xi, top, zi), (sx * xo, ch, zi), (sx * xi, ch, zo), (sx * xo, ch, zo),
                    (sx * xi, top - t, zi - sz * t), (sx * (xo - t), ch - t, zi), (sx * xi, ch - t, zo - sz * t), (sx * (xo - t), ch - t, zo - sz * t)], "paint", 0.0)
    for s in (1, -1):
        slab(P, [(s * xo, ch, zb_o), (s * xo, ch, zf_o), (s * xo, skirt, zf_o), (s * xo, skirt, zb_o)], (s, 0, 0), t, "paint")
    for (z, s) in ((zf_o, 1), (zb_o, -1)):
        slab(P, [(-xo, ch, z), (xo, ch, z), (xo, skirt, z), (-xo, skirt, z)], (0, 0, s), t, "paint")
    # Transverse ribs pressed up in the top, between the hoops.
    for z in (-2.05, -1.90, -1.08, -0.92, -0.22, -0.08):
        P.prism([(z - 0.026, top - 0.001), (z - 0.016, top + 0.0055), (z + 0.016, top + 0.0055), (z + 0.026, top - 0.001)], "x", -0.74, 0.74, "paint", 0.0008)
    # Rivets along the skirt's foot and along the front and back.
    for s in (1, -1):
        P.rivets((s * (xo + 0.0005), 1.772, zb_o + 0.03), (s * (xo + 0.0005), 1.772, zf_o - 0.03), 0.075, (s, 0, 0), "paint")
    P.rivets((-xo + 0.03, 1.772, zf_o + 0.0005), (xo - 0.03, 1.772, zf_o + 0.0005), 0.075, (0, 0, 1), "paint")
    P.rivets((-xo + 0.03, 1.772, zb_o - 0.0005), (xo - 0.03, 1.772, zb_o - 0.0005), 0.075, (0, 0, -1), "paint")
    # The hoops: 26 x 25 box section over the top, legs down the roof's chamfer to feet bolted on the gutter;
    # saddles under the bar bolted to the top (Dead Iron's hoops stood 2.8 cm clear of it).
    w = 0.013
    for zc in HOOPS:
        P.box((-0.80, HOOP_TOP - 0.025, zc - w), (0.80, HOOP_TOP, zc + w), "paint_frame")
        for s in (1, -1):
            P.beam((s * 0.79, HOOP_TOP - 0.0125, zc), (s * 0.836, 1.80, zc), 0.026, 0.024, "paint_frame", up=(0, 0, 1))
            P.box((s * 0.826, 1.765, zc - w), (s * 0.848, 1.805, zc + w), "paint_frame")
            P.box((s * 0.822, 1.758, zc - 0.03), (s * 0.849, 1.765, zc + 0.03), "paint_frame", 0.001)
            for dz in (-0.02, 0.02):
                P.bolt((s * 0.8355, 1.765, zc + dz), (0, 1, 0), "paint_frame", s=0.010, h=0.004, stud=0)
            P.weld((s * 0.826, 1.7655, zc - w), (s * 0.848, 1.7655, zc - w), "paint_frame", w=0.005, h=0.0025, n=(0, 1, -1))
            for x in (0.45,):
                P.box((s * x - 0.03, top, zc - 0.02), (s * x + 0.03, HOOP_TOP - 0.025, zc + 0.02), "paint_frame", 0.0015)
                P.box((s * x - 0.045, top, zc - 0.035), (s * x + 0.045, top + 0.004, zc + 0.035), "paint_frame", 0.001)
                for dx in (-0.032, 0.032):
                    P.bolt((s * x + dx, top + 0.004, zc), (0, 1, 0), "paint_frame", s=0.009, h=0.0035, stud=0, washer=False)
        for x in (-0.6, -0.2, 0.2, 0.6):
            P.bolt((x, HOOP_TOP, zc), (0, 1, 0), "paint_frame", s=0.010, h=0.004, stud=0)
    # Two rails along the hoops (Dead Iron's), welded where they cross.
    for s in (1, -1):
        P.box((s * 0.747, HOOP_TOP - 0.024, -2.50), (s * 0.773, HOOP_TOP - 0.002, 0.25), "paint_frame")
        for zc in HOOPS:
            for dz in (-w, w):
                P.weld((s * 0.747, HOOP_TOP - 0.002, zc + dz), (s * 0.773, HOOP_TOP - 0.002, zc + dz), "paint_frame", w=0.004, h=0.002)
        for z in (-2.50, 0.25):
            P.box((s * 0.745, HOOP_TOP - 0.026, z - 0.003), (s * 0.775, HOOP_TOP, z + 0.003), "paint_frame", 0.0008)
    # Inside: roof bows under the skin, under the hoops, clear of the driver's head (at z about -0.2).
    for zc in HOOPS[1:]:
        P.box((-0.84, top - 0.03, zc - 0.012), (0.84, top - t, zc + 0.012), "paint")
    P.box((-0.84, top - 0.03, 0.29), (0.84, top - t, 0.315), "paint")
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Body sides: the station wagon's side from the A post back: the faceted rear wheel arch with its edge folded
# in and a bolted flare, the rear quarter, swage line, belt capping, sills as channel, pillars and rails round
# the windows (the rear quarter in two panes), the gutter, rivet lines at every seam, the rear corner panels
# with the lamps bolted on, and on the left the tank's filler neck. The rear passenger door is a part of its
# own on hinges (build_rear_door; the person, 15 Dec 2026: "The rear passenger doors should work").
# ---------------------------------------------------------------------------------------------------------
AZ0, AZ1, ATOP, AC = -1.865, -0.865, 0.98, 0.06     # the rear arch (Dead Iron's box arch, corners cut)
TAIL_X = 0.72                                        # the tail door's half width: the tub's corners outside it
LAMP_X = 0.80                                        # the rear lamps' column on the corners
FZ0, FZ1 = 0.865, 1.865                              # the front arch (wings)


def build_side(P, s):
    X = X_(s)
    sk0, sk1 = 0.896, 0.899
    # Outer skin behind the rear door: the quarter, over the arch, round the arch.
    P.prism([(-2.616, 0.622), (AZ0, 0.622)] + arch_poly(AZ0, -1.115, ATOP, AC, 0.622)[1:3] + [(-1.115, ATOP), (-1.115, BELT - 0.002), (-2.616, BELT - 0.002)],
            "x", X(sk0), X(sk1), "paint", 0.0012)
    # The arch edge folded in (45 mm return) on the body's part of the arch.
    arch_return(P, s, [(AZ0, 0.622), (AZ0, ATOP - AC), (AZ0 + AC, ATOP), (-1.115, ATOP)], sk1, 0.85, "paint")
    P.box((X(0.85), 0.622, -2.616), (X(sk1), 0.625, AZ0), "paint", 0.0)
    # The rear door's opening: its frame (the B post's face and the sill's flange it shuts on) and, behind the
    # arch, only down to the arch's top: nothing stands across the arch (the person, 15 Dec 2026: "There is
    # some framework parts in the rear wheel arches - please remove these").
    P.box((X(0.86), 0.632, -0.479), (X(0.899), 0.636, AZ1), "paint", 0.0)
    P.box((X(0.86), 0.636, -0.479), (X(0.899), BELT - 0.004, -0.475), "paint", 0.0)
    P.box((X(0.86), ATOP, -1.117), (X(0.899), BELT - 0.004, -1.113), "paint", 0.0)
    # Seams between the doors and the body (Dead Iron's strips): folded edges standing 5 mm proud.
    P.box((X(0.899), 0.632, -0.477), (X(0.906), BELT - 0.004, -0.465), "paint", 0.001)
    P.box((X(0.899), ATOP, -1.126), (X(0.906), BELT - 0.004, -1.117), "paint", 0.001)
    # A post (front of the front door) to the belt.
    P.box((X(0.88), 0.62, 0.47), (X(0.90), BELT, 0.515), "paint")
    P.rivets((X(0.9003), 0.66, 0.50), (X(0.9003), 1.19, 0.50), 0.065, (s, 0, 0), "paint")
    # Wheel arch flare: a folded strip stood out round the arch, bolted on.
    fl = [(AZ0 - 0.03, 0.64), (AZ0 - 0.03, ATOP - AC), (AZ0 + AC - 0.03, ATOP + 0.0), (AZ1 - AC + 0.03, ATOP), (AZ1 + 0.03, ATOP - AC), (AZ1 + 0.03, 0.64)]
    for (z0, y0), (z1, y1) in zip(fl[:-1], fl[1:]):
        d = Vector((0, y1 - y0, z1 - z0)).normalized()
        nrm = Vector((0, -d.z, d.y))
        if nrm.y < -0.01 or (abs(nrm.y) < 0.01 and nrm.z * (z0 - (AZ0 + AZ1) / 2) < 0):
            nrm = -nrm
        P.hull([(X(x), y + nrm.y * r, z + nrm.z * r) for x in (0.903, 0.933) for (z, y) in ((z0, y0), (z1, y1)) for r in (0.0, 0.03)], "paint", 0.0015)
    for (z, y) in ((AZ0 - 0.045, 0.75), (AZ0 - 0.045, 0.88), (-1.62, ATOP + 0.015), (-1.365, ATOP + 0.015), (-1.11, ATOP + 0.015), (AZ1 + 0.045, 0.75), (AZ1 + 0.045, 0.88)):
        P.bolt((X(0.933), y, z), (s, 0, 0), "raw_steel", s=0.010, h=0.004, stud=0, washer=False)
    # Swage line (Dead Iron's strip at 0.90-0.92) pressed out along the quarter (the rear door has its own).
    for (z0, z1) in ((-2.59, AZ0 - 0.035),):
        P.hull([(X(sk1), 0.898, z0), (X(0.905), 0.903, z0), (X(0.905), 0.917, z0), (X(sk1), 0.922, z0),
                (X(sk1), 0.898, z1), (X(0.905), 0.903, z1), (X(0.905), 0.917, z1), (X(sk1), 0.922, z1)], "paint", 0.0)
    # Belt capping: a top-hat strip along the waist, riveted (the rear door carries its own length).
    for (z0, z1) in ((-2.616, -1.115), (-0.477, -0.425)):
        P.box((X(0.85), BELT - 0.008, z0), (X(0.896), BELT + 0.002, z1), "paint", 0.002)
    P.rivets((X(0.873), BELT + 0.002, -2.59), (X(0.873), BELT + 0.002, -1.14), 0.09, (0, 1, 0), "paint", r=0.0038)
    # Sills: channel section, open side in, bolted, from the A post to the rear.
    for (z0, z1) in ((-2.57, AZ0 - 0.04), (AZ1 + 0.02, 0.765)):
        P.box((X(0.86), 0.55, z0), (X(0.90), 0.554, z1), "paint", 0.001)
        P.box((X(0.896), 0.55, z0), (X(0.90), 0.62, z1), "paint", 0.001)
        P.box((X(0.86), 0.616, z0), (X(0.90), 0.62, z1), "paint", 0.001)
        for z in [z0 + 0.05 + i * 0.13 for i in range(int((z1 - z0 - 0.08) / 0.13) + 1)]:
            P.bolt((X(0.90), 0.585, z), (s, 0, 0), "paint", s=0.010, h=0.0045, stud=0)
    # Pillars, window rails, top rail and gutter (Dead Iron's at its original height).
    for (za, zb) in ((-0.477, -0.43), (-1.21, -1.115), (-2.618, -2.52)):
        P.box((X(0.832), BELT, za), (X(0.848), RAIL_TOP - 0.002, zb), "paint")
    P.box((X(0.83), RAIL_BOT, -2.616), (X(0.85), RAIL_TOP, 0.47), "paint")
    P.box((X(0.85), 1.75, -2.614), (X(0.862), 1.754, 0.30), "paint", 0.0008)
    P.box((X(0.862), 1.75, -2.614), (X(0.875), 1.753, 0.30), "paint", 0.0008)
    P.box((X(0.871), 1.753, -2.614), (X(0.875), 1.766, 0.30), "paint", 0.0008)
    P.box((X(0.85), 1.754, -2.614), (X(0.854), 1.77, 0.30), "paint", 0.0008)
    # Window channels and the glass: the quarter's two panes (a divider over the arch; the rear door has its own).
    for (za, zb) in ((-2.52, -1.21),):
        P.box((X(0.834), BELT, za), (X(0.846), BELT + 0.012, zb), "raw_steel", 0.0008)
        P.box((X(0.834), RAIL_BOT - 0.012, za), (X(0.846), RAIL_BOT, zb), "raw_steel", 0.0008)
    P.box((X(0.833), BELT + 0.012, -1.885), (X(0.847), RAIL_BOT - 0.012, -1.845), "paint")
    for (za, zb) in ((-2.51, -1.885), (-1.845, -1.22)):
        P.box((X(0.836), BELT + 0.012, za), (X(0.840), RAIL_BOT - 0.012, zb), "glass", 0.0005)
    P.box((X(0.840), 1.44, -1.55), (X(0.846), 1.47, -1.53), "raw_steel", 0.001)   # the sliding pane's catch
    # Rivet lines: pillar seams and corners, the top rail.
    for z in (-2.60, -2.53, -1.20, -0.445):
        P.rivets((X(0.8483), 1.25, z), (X(0.8483), 1.68, z), 0.075, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(0.8503), 1.728, -2.59), (X(0.8503), 1.728, 0.45), 0.09, (s, 0, 0), "paint", r=0.0038)
    for z in (-2.605, -1.91):
        P.rivets((X(sk1 + 0.0003), 0.65, z), (X(sk1 + 0.0003), 1.19, z), 0.065, (s, 0, 0), "paint")
    # Rear corner: the tub's corner panel folded in from the side to the tail door's opening (the tail door is
    # narrower than the tub, between the corners), and the lamp bracket plate bolted flat on it with the three
    # round lamps (the person, 15 Dec 2026: "The rear tail lights should be attached to the body work
    # properly - they seem to hang in the air at the moment").
    P.box((X(TAIL_X), 0.622, -2.62), (X(0.899), BELT - 0.002, -2.616), "paint", 0.0012)
    P.box((X(TAIL_X), 0.622, -2.616), (X(TAIL_X + 0.004), BELT - 0.002, -2.58), "paint", 0.0008)    # its edge folded in
    P.rivets((X(0.888), 0.65, -2.6203), (X(0.888), 1.19, -2.6203), 0.065, (0, 0, -1), "paint", r=0.0038)
    P.box((X(LAMP_X - 0.075), 0.70, -2.628), (X(LAMP_X + 0.075), 1.135, -2.62), "paint", 0.0012)
    for y in (0.715, 1.12):
        for x in (LAMP_X - 0.058, LAMP_X + 0.058):
            P.bolt((X(x), y, -2.628), (0, 0, -1), "paint", s=0.009, h=0.004, stud=0, washer=False)
    for (y, tg, r) in ((0.78, "lamp_red", 0.042), (0.97, "lamp_amber", 0.042), (1.07, "lamp_red", 0.034)):
        P.cyl((X(LAMP_X), y, -2.630), (0, 0, -1), r + 0.004, 0.004, "raw_steel", n=48, bevel=0.0008)
        P.cyl((X(LAMP_X), y, -2.634), (0, 0, -1), r, 0.004, tg, n=48, bevel=0.0012)
        for k in range(4):
            P.box((X(LAMP_X) - r * 0.7, y - r * 0.55 + k * r * 0.36, -2.6365), (X(LAMP_X) + r * 0.7, y - r * 0.5 + k * r * 0.36, -2.636), tg, 0.0)
    if s > 0:
        filler_neck(P)


# The tank's filler on the left, behind the arch: a neck stood 9 cm off the side on a feed pipe through the skin,
# so the cap (drawn by the game at Data/Fix/works.json "filler") sits on it clear of the body (the person,
# 15 Dec 2026: "The petrol cap should come away from the vehicle slightly rather than clip across the body").
FILLER = Vector((0.99, 1.06, -1.85))       # (works.json "filler", in this frame)


def filler_neck(P):
    c = FILLER
    top = c.y - 0.003
    P.tube(Vector((c.x, (top + 0.995) / 2, c.z)), (0, 1, 0), 0.040, 0.031, top - 0.995, "raw_steel", n=40)
    P.cyl(Vector((c.x, top - 0.006, c.z)), (0, 1, 0), 0.043, 0.006, "raw_steel", n=40, bevel=0.001)     # the mouth's lip
    P.cyl(Vector((c.x, 1.0, c.z)), (0, 1, 0), 0.031, 0.006, "black_metal", n=40, bevel=0.0)              # deep in the bore
    P.cyl(Vector((c.x, 0.992, c.z)), (0, 1, 0), 0.040, 0.016, "raw_steel", n=40, bevel=0.002)            # the elbow's foot
    P.cyl(Vector(((0.899 + c.x) / 2, 1.0, c.z)), (1, 0, 0), 0.026, c.x - 0.899, "raw_steel", n=32)    # the feed through the skin
    P.box((0.899, 0.955, c.z - 0.05), (0.903, 1.045, c.z + 0.05), "raw_steel", 0.001)               # its flange on the skin
    for (y, z) in ((0.967, c.z - 0.038), (0.967, c.z + 0.038), (1.033, c.z - 0.038), (1.033, c.z + 0.038)):
        P.bolt((0.903, y, z), (1, 0, 0), "raw_steel", s=0.009, h=0.0035, stud=0, washer=False)
    P.beam((0.903, 0.962, c.z), (c.x - 0.02, 0.984, c.z), 0.03, 0.004, "raw_steel", up=(0, 0, 1))      # a stay under it


# ---------------------------------------------------------------------------------------------------------
# Rear doors (the person, 15 Dec 2026: "The rear passenger doors should work and I should be able to sit in the
# back seats"): Dead Iron drew the rear door as part of the side; it is a part of its own now (doorRL, doorRR),
# hung on two hinges on the B post and swinging out as the front doors do. Its skin cut round the arch with
# the edge folded in, rim and inner panel with a canvas trim card, two pressed ribs, the swage line, the belt
# capping, its window frame with the glass, its seals, and the pull handle with its lock.
# ---------------------------------------------------------------------------------------------------------
RD_Z0, RD_Z1 = -1.111, -0.481        # the rear door's back and front edges


def build_rear_door(P, s):
    X = X_(s)
    z0, z1 = RD_Z0, RD_Z1
    rd = [(z1, 0.632), (AZ1, 0.632), (AZ1, ATOP - AC), (AZ1 - AC, ATOP), (z0, ATOP), (z0, BELT - 0.002), (z1, BELT - 0.002)]
    P.prism(rd, "x", X(0.899), X(0.903), "paint", 0.0012)
    arch_return(P, s, [(AZ1, 0.632), (AZ1, ATOP - AC), (AZ1 - AC, ATOP), (z0, ATOP)], 0.903, 0.875, "paint")
    # Rim (folded box round the edges, open over the arch) and the inner panel.
    P.box((X(0.875), 0.632, AZ1), (X(0.899), 0.636, z1), "paint", 0.001)
    P.box((X(0.875), BELT - 0.004, z0), (X(0.899), BELT, z1), "paint", 0.001)
    P.box((X(0.875), 0.636, z1 - 0.004), (X(0.899), BELT - 0.004, z1), "paint", 0.001)
    P.box((X(0.875), ATOP, z0), (X(0.899), BELT - 0.004, z0 + 0.004), "paint", 0.001)
    P.prism([(z1 - 0.004, 0.636), (AZ1 + 0.004, 0.636), (AZ1 + 0.004, ATOP - AC), (AZ1 - AC + 0.004, ATOP + 0.004), (z0 + 0.004, ATOP + 0.004),
             (z0 + 0.004, BELT - 0.004), (z1 - 0.004, BELT - 0.004)], "x", X(0.875), X(0.879), "paint", 0.001)
    P.box((X(0.866), 1.02, z0 + 0.03), (X(0.875), 1.17, z1 - 0.03), "canvas", 0.002)
    P.box((X(0.866), 0.68, AZ1 + 0.03), (X(0.875), 1.02, z1 - 0.03), "canvas", 0.002)
    # Pressed ribs, the swage line, the belt capping.
    for y in (0.80, 1.06):
        za = AZ1 + 0.03 if y < ATOP else z0 + 0.04
        P.hull([(X(0.903), y - 0.016, z1 - 0.04), (X(0.906), y - 0.011, z1 - 0.04), (X(0.906), y + 0.011, z1 - 0.04), (X(0.903), y + 0.016, z1 - 0.04),
                (X(0.903), y - 0.016, za), (X(0.906), y - 0.011, za), (X(0.906), y + 0.011, za), (X(0.903), y + 0.016, za)], "paint", 0.0)
    P.hull([(X(0.899), 0.898, AZ1 + 0.035), (X(0.905), 0.903, AZ1 + 0.035), (X(0.905), 0.917, AZ1 + 0.035), (X(0.899), 0.922, AZ1 + 0.035),
            (X(0.899), 0.898, z1 - 0.004), (X(0.905), 0.903, z1 - 0.004), (X(0.905), 0.917, z1 - 0.004), (X(0.899), 0.922, z1 - 0.004)], "paint", 0.0)
    P.box((X(0.85), BELT - 0.008, z0), (X(0.896), BELT + 0.002, z1), "paint", 0.002)
    P.rivets((X(0.873), BELT + 0.002, z0 + 0.02), (X(0.873), BELT + 0.002, z1 - 0.02), 0.09, (0, 1, 0), "paint", r=0.0038)
    # Window frame: front and back posts, the top rail (under the side's rail), channels, the glass.
    gt = RAIL_BOT - 0.004
    P.box((X(0.832), BELT, z1 - 0.03), (X(0.848), gt, z1), "paint")
    P.box((X(0.832), BELT, z0), (X(0.848), gt, z0 + 0.022), "paint")
    P.box((X(0.830), gt - 0.026, z0), (X(0.850), gt, z1), "paint")
    for (zz0, zz1) in ((z0 + 0.022, z0 + 0.03), (z1 - 0.038, z1 - 0.03)):
        P.box((X(0.834), BELT, zz0), (X(0.846), gt - 0.026, zz1), "raw_steel", 0.0008)
    P.box((X(0.834), BELT, z0 + 0.022), (X(0.846), BELT + 0.012, z1 - 0.03), "raw_steel", 0.0008)
    P.box((X(0.836), BELT + 0.012, z0 + 0.03), (X(0.840), gt - 0.026, z1 - 0.038), "glass", 0.0005)
    P.rivets((X(0.8483), 1.25, z0 + 0.011), (X(0.8483), 1.64, z0 + 0.011), 0.075, (s, 0, 0), "paint", r=0.0038)
    # Hinges on the B post: a leaf on the door, the knuckle on the pin (its line is the door's pivot), bolts.
    for (y0, y1) in ((0.78, 0.84), (1.06, 1.12)):
        P.box((X(0.903), y0, -0.53), (X(0.907), y1, -0.478), "raw_steel", 0.001)
        P.cyl((X(0.909), (y0 + y1) / 2, -0.473), (0, 1, 0), 0.006, y1 - y0, "raw_steel", n=24)
        P.cyl((X(0.909), (y0 + y1) / 2, -0.473), (0, 1, 0), 0.003, y1 - y0 + 0.01, "raw_steel", n=8)
    for b in T.bolts(P.id):
        P.bolt((X(0.907), b.y, b.z), (s, 0, 0), "raw_steel", s=0.009, h=0.0035, stud=0, washer=False)
    # Outside pull and lock, inside pull bar.
    pull_handle(P, 0.903, s, 1.132, -1.065, -0.985, s)
    P.box((X(0.852), 1.091, -1.06), (X(0.858), 1.109, -0.90), "paint_frame", 0.002)
    for z in (-1.04, -0.92):
        P.box((X(0.858), 1.093, z - 0.008), (X(0.866), 1.107, z + 0.008), "paint_frame", 0.001)
    # Seals: round the pane, and round the door's inner rim (the shut line on the body's flanges).
    seal(P, [(X(0.838), BELT + 0.012, z0 + 0.03), (X(0.838), BELT + 0.012, z1 - 0.038), (X(0.838), gt - 0.026, z1 - 0.038), (X(0.838), gt - 0.026, z0 + 0.03)], (s, 0, 0))
    P.box((X(0.871), 0.64, z1 - 0.006), (X(0.875), BELT - 0.01, z1 - 0.002), "rubber", 0.0)
    P.box((X(0.871), ATOP + 0.01, z0 + 0.002), (X(0.875), BELT - 0.01, z0 + 0.006), "rubber", 0.0)
    P.rivets((X(0.9033), 0.65, z1 - 0.012), (X(0.9033), 1.20, z1 - 0.012), 0.07, (s, 0, 0), "paint", r=0.0038)


# ---------------------------------------------------------------------------------------------------------
# Front doors: a box door (outer skin, folded rim, inner panel with a canvas trim card), two pressed ribs, the
# window frame of folded section with the wind-down pane (part way down, as Dead Iron drew it) in its channels,
# two hinges on the A post, the pull handle and lock, the inside pull bar and the window winder.
# ---------------------------------------------------------------------------------------------------------
def build_door(P, s):
    X = X_(s)
    z0, z1 = -0.425, 0.462
    P.box((X(0.900), 0.632, z0), (X(0.904), BELT, z1), "paint", 0.0015)
    P.box((X(0.875), 0.632, z0), (X(0.900), 0.636, z1), "paint", 0.001)
    P.box((X(0.875), BELT - 0.004, z0), (X(0.900), BELT, z1), "paint", 0.001)
    P.box((X(0.875), 0.636, z0), (X(0.900), BELT - 0.004, z0 + 0.004), "paint", 0.001)
    P.box((X(0.875), 0.636, z1 - 0.004), (X(0.900), BELT - 0.004, z1), "paint", 0.001)
    P.box((X(0.875), 0.636, z0 + 0.004), (X(0.879), BELT - 0.004, z1 - 0.004), "paint", 0.001)
    for y in (0.80, 1.06):
        P.hull([(X(0.904), y - 0.016, z0 + 0.04), (X(0.907), y - 0.011, z0 + 0.04), (X(0.907), y + 0.011, z0 + 0.04), (X(0.904), y + 0.016, z0 + 0.04),
                (X(0.904), y - 0.016, z1 - 0.06), (X(0.907), y - 0.011, z1 - 0.06), (X(0.907), y + 0.011, z1 - 0.06), (X(0.904), y + 0.016, z1 - 0.06)], "paint", 0.0)
    # Trim card (canvas over board) with its edge studs, the winder.
    P.box((X(0.866), 0.80, -0.375), (X(0.875), 1.16, 0.412), "canvas", 0.002)
    for (y, z) in ((0.82, -0.355), (0.82, 0.392), (1.14, -0.355), (1.14, 0.392), (0.82, 0.02), (1.14, 0.02)):
        P.cyl((X(0.8655), y, z), (-s, 0, 0), 0.006, 0.002, "raw_steel", n=10, bevel=0.0005)
    P.cyl((X(0.861), 0.95, 0.20), (-s, 0, 0), 0.016, 0.009, "raw_steel", n=24)
    P.beam((X(0.856), 0.95, 0.20), (X(0.856), 0.90, 0.25), 0.012, 0.004, "raw_steel", up=(s, 0, 0))
    P.cyl((X(0.849), 0.90, 0.25), (-s, 0, 0), 0.008, 0.016, "paint_frame", n=10)
    # Waist capping, riveted.
    P.box((X(0.85), BELT - 0.008, z0 + 0.002), (X(0.90), BELT + 0.002, z1 - 0.002), "paint", 0.002)
    P.rivets((X(0.875), BELT + 0.002, z0 + 0.02), (X(0.875), BELT + 0.002, z1 - 0.02), 0.1, (0, 1, 0), "paint", r=0.0038)
    # Window frame (at Dead Iron's height): front and rear posts, top rail, and the glass channels.
    P.box((X(0.832), BELT, 0.362), (X(0.852), GLASS_TOP, 0.402), "paint")
    P.box((X(0.832), BELT, z0), (X(0.852), GLASS_TOP, z0 + 0.035), "paint")
    P.box((X(0.830), GLASS_TOP - 0.035, z0 + 0.002), (X(0.854), GLASS_TOP, 0.40), "paint")
    for (zz0, zz1) in ((z0 + 0.035, z0 + 0.045), (0.352, 0.362)):
        P.box((X(0.834), BELT, zz0), (X(0.850), GLASS_TOP - 0.035, zz1), "paint_frame", 0.0008)
    P.box((X(0.834), GLASS_TOP - 0.041, z0 + 0.035), (X(0.850), GLASS_TOP - 0.035, 0.362), "paint_frame", 0.0008)
    P.box((X(0.836), 1.23, -0.39), (X(0.840), 1.44, 0.362), "glass", 0.0005)
    P.box((X(0.834), 1.436, -0.39), (X(0.842), 1.444, 0.362), "paint_frame", 0.0006)    # the pane's top edge strip
    # Hinges: leaf on the door, leaf on the post, the knuckles (round) and pin.
    for (y0, y1) in ((0.78, 0.84), (1.06, 1.12)):
        P.box((X(0.904), y0, 0.392), (X(0.910), y1, 0.47), "raw_steel", 0.001)
        P.box((X(0.904), y0, 0.47), (X(0.912), y1, 0.492), "raw_steel", 0.001)
        P.cyl((X(0.910), (y0 + y1) / 2, 0.478), (0, 1, 0), 0.006, y1 - y0, "raw_steel", n=24)
        P.cyl((X(0.910), (y0 + y1) / 2, 0.478), (0, 1, 0), 0.003, y1 - y0 + 0.01, "raw_steel", n=8)
        for y in (y0 + 0.015, y1 - 0.015):
            P.bolt((X(0.910), y, 0.41), (s, 0, 0), "raw_steel", s=0.009, h=0.0035, stud=0, washer=False)
            P.bolt((X(0.910), y, 0.44), (s, 0, 0), "raw_steel", s=0.009, h=0.0035, stud=0, washer=False)
    # Outside handle: escutcheon plate, pull, lock barrel.
    P.box((X(0.904), 1.118, -0.378), (X(0.907), 1.147, -0.262), "raw_steel", 0.001)
    P.beam((X(0.914), 1.132, -0.365), (X(0.914), 1.132, -0.285), 0.011, 0.004, "raw_steel", up=(s, 0, 0))
    for z in (-0.365, -0.285):
        P.box((X(0.906), 1.127, z - 0.005), (X(0.916), 1.137, z + 0.005), "raw_steel", 0.001)
    P.cyl((X(0.907), 1.132, -0.245), (s, 0, 0), 0.007, 0.006, "raw_steel", n=24)
    # Inside pull bar on two posts (Dead Iron's).
    P.box((X(0.822), 1.091, -0.115), (X(0.838), 1.109, 0.169), "paint_frame", 0.002)
    for z in (-0.088, 0.142):
        P.box((X(0.838), 1.093, z - 0.008), (X(0.866), 1.107, z + 0.008), "paint_frame", 0.001)
    P.rivets((X(0.9043), 0.65, z0 + 0.012), (X(0.9043), 1.20, z0 + 0.012), 0.07, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(0.9043), 0.645, z0 + 0.03), (X(0.9043), 0.645, z1 - 0.03), 0.07, (s, 0, 0), "paint", r=0.0038)


# ---------------------------------------------------------------------------------------------------------
# Tail door (the drop-down lower door, hinged at its foot): box door with pressed panels, a capping rail on
# top, the grab bar, strap hinges at the foot, the two bolts where vehicle.json has them.
# ---------------------------------------------------------------------------------------------------------
def build_tailgate():
    P = T.part("tailgate")
    zo, zi = -2.62, -2.60
    xw = TAIL_X - 0.002     # between the tub's corner panels, which carry the rear lamps (15 Dec 2026)
    P.box((-xw, 0.622, zo), (xw, 1.214, zo + 0.003), "paint", 0.0012)
    P.box((-xw, 0.622, zi - 0.003), (xw, 1.214, zi), "paint", 0.001)
    P.box((-xw, 0.622, zo), (xw, 0.626, zi), "paint", 0.001)
    for x in (-xw, xw - 0.004):
        P.box((x, 0.622, zo), (x + 0.004, 1.214, zi), "paint", 0.001)
    P.box((-xw, 1.198, zo), (xw, 1.218, zi), "paint", 0.0015)     # top capping (folded box)
    for s in (1, -1):
        P.hull([(s * 0.05, 0.68, zo), (s * (xw - 0.05), 0.68, zo), (s * 0.05, 1.15, zo), (s * (xw - 0.05), 1.15, zo),
                (s * 0.06, 0.69, zo - 0.004), (s * (xw - 0.06), 0.69, zo - 0.004), (s * 0.06, 1.14, zo - 0.004), (s * (xw - 0.06), 1.14, zo - 0.004)], "paint", 0.0)
    P.box((-0.012, 0.65, zo - 0.004), (0.012, 1.19, zo), "paint", 0.001)
    P.rivets((-xw + 0.02, 0.64, zo - 0.0003), (xw - 0.02, 0.64, zo - 0.0003), 0.08, (0, 0, -1), "paint", r=0.0038)
    P.rivets((-xw + 0.02, 1.18, zo - 0.0003), (xw - 0.02, 1.18, zo - 0.0003), 0.08, (0, 0, -1), "paint", r=0.0038)
    # Grab bar (Dead Iron's) on two feet.
    P.box((-0.40, 1.012, -2.628), (0.40, 1.028, -2.624), "raw_steel", 0.0015)
    for x in (-0.40, 0.40):
        P.box((x - 0.015, 1.005, -2.628), (x + 0.015, 1.035, zo), "raw_steel", 0.001)
        P.bolt((x, 1.02, -2.628), (0, 0, -1), "raw_steel", s=0.009, h=0.0035, stud=0, washer=False)
    # Strap hinges at the foot, and the bolts.
    for sx in (-1, 1):      # (the straps inside the door's edge, on the bolts at 0.70)
        P.box((sx * 0.66, 0.64, zo - 0.005), (sx * 0.712, 0.80, zo), "raw_steel", 0.0012)
        P.cyl((sx * 0.686, 0.632, zo - 0.004), (1, 0, 0), 0.008, 0.05, "raw_steel", n=24)
    for b in T.bolts("tailgate"):
        P.bolt((b.x, b.y + 0.04, zo - 0.005), (0, 0, -1), "raw_steel", s=0.011, h=0.0045, stud=0, washer=True)
        P.bolt((b.x, b.y + 0.12, zo - 0.005), (0, 0, -1), "raw_steel", s=0.011, h=0.0045, stud=0, washer=True)
    return [P]


def build_tail_window():
    P = T.part("tailWindow")
    zo, zi = -2.62, -2.60
    yb, yt = 1.222, RAIL_TOP - 0.002
    P.box((-0.845, yb, zo), (0.845, 1.28, zi), "paint")
    P.box((-0.845, GLASS_TOP, zo), (0.845, yt, zi), "paint")
    for s in (1, -1):
        P.box((s * 0.72, 1.28, zo), (s * 0.845, GLASS_TOP, zi), "paint")
    P.box((-0.72, 1.28, -2.612), (0.72, GLASS_TOP, -2.608), "glass", 0.0005)
    for (y0, y1) in ((1.274, 1.286), (GLASS_TOP - 0.006, GLASS_TOP + 0.006)):
        P.box((-0.726, y0, -2.623), (0.726, y1, -2.619), "paint", 0.0008)
    for x in (-0.72, 0.72):
        P.box((x - 0.006, 1.274, -2.623), (x + 0.006, GLASS_TOP + 0.006, -2.619), "paint", 0.0008)
    P.rivets((-0.82, 1.25, zo - 0.0003), (0.82, 1.25, zo - 0.0003), 0.08, (0, 0, -1), "paint", r=0.0038)
    P.rivets((-0.82, 1.73, zo - 0.0003), (0.82, 1.73, zo - 0.0003), 0.08, (0, 0, -1), "paint", r=0.0038)
    for b in T.bolts("tailWindow"):
        y = min(max(b.y - (UP if b.y > CUT else 0), yb + 0.015), yt - 0.015)
        P.bolt((b.x, y, zo), (0, 0, -1), "paint", s=0.011, h=0.0045, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Front wings: a flat top plate with a turned-down outer edge, the outer skin with its faceted arch and a bolted
# flare (Dead Iron's), the arch's top liner, bolts along the inner edge, rivets along the seam.
# ---------------------------------------------------------------------------------------------------------
def build_wing(P, s):
    X = X_(s)
    P.box((X(0.80), 1.116, 0.519), (X(0.898), 1.12, 2.076), "paint", 0.0015)
    P.box((X(0.80), 1.096, 0.519), (X(0.804), 1.116, 2.076), "paint", 0.001)
    sk = [(0.519, 0.622), (FZ0, 0.622)] + arch_poly(FZ0, FZ1, ATOP, AC, 0.64)[1:-1] + [(FZ1, 0.64), (2.076, 0.64), (2.076, 1.118), (0.519, 1.118)]
    P.prism(sk, "x", X(0.896), X(0.90), "paint", 0.0012)
    arch_return(P, s, [(FZ0, 0.622), (FZ0, ATOP - AC), (FZ0 + AC, ATOP), (FZ1 - AC, ATOP), (FZ1, ATOP - AC), (FZ1, 0.64)], 0.896, 0.80, "paint", t=0.003)
    P.box((X(0.80), 0.64, 2.072), (X(0.896), 1.116, 2.076), "paint", 0.001)     # front edge folded in
    # Flare: folded strip stood out round the arch, bolted.
    fl = [(FZ0 - 0.03, 0.64), (FZ0 - 0.03, ATOP - AC), (FZ0 + AC - 0.03, ATOP), (FZ1 - AC + 0.03, ATOP), (FZ1 + 0.03, ATOP - AC), (FZ1 + 0.03, 0.64)]
    for (z0, y0), (z1, y1) in zip(fl[:-1], fl[1:]):
        d = Vector((0, y1 - y0, z1 - z0)).normalized()
        nrm = Vector((0, -d.z, d.y))
        if nrm.y < -0.01 or (abs(nrm.y) < 0.01 and nrm.z * (z0 - (FZ0 + FZ1) / 2) < 0):
            nrm = -nrm
        P.hull([(X(x), y + nrm.y * r, z + nrm.z * r) for x in (0.90, 0.933) for (z, y) in ((z0, y0), (z1, y1)) for r in (0.0, 0.03)], "paint", 0.0015)
    for (z, y) in ((FZ0 - 0.045, 0.75), (FZ0 - 0.045, 0.88), (1.10, ATOP + 0.015), (1.365, ATOP + 0.015), (1.63, ATOP + 0.015), (FZ1 + 0.045, 0.75), (FZ1 + 0.045, 0.88)):
        P.bolt((X(0.933), y, z), (s, 0, 0), "paint", s=0.010, h=0.004, stud=0, washer=False)
    for z in [0.56 + 0.12 * i for i in range(13)]:
        P.bolt((X(0.82), 1.12, z), (0, 1, 0), "paint", s=0.010, h=0.004, stud=0)
    P.rivets((X(0.9003), 1.10, 0.55), (X(0.9003), 1.10, 2.05), 0.08, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(0.9003), 0.66, 2.05), (X(0.9003), 1.07, 2.05), 0.07, (s, 0, 0), "paint", r=0.0038)


def build_inner_wing(P, s):
    X = X_(s)
    pts = [(0.519, 0.622), (FZ0, 0.622)] + arch_poly(FZ0, FZ1, ATOP + 0.005, AC, 0.622)[1:-1] + [(FZ1, 0.622), (2.076, 0.622), (2.076, 1.116), (0.519, 1.116)]
    P.prism(pts, "x", X(0.784), X(0.788), "paint_frame", 0.0012)
    P.box((X(0.788), 1.112, 0.519), (X(0.80), 1.116, 2.076), "paint_frame", 0.001)     # top flange carrying the wing
    P.box((X(0.78), 0.622, 0.519), (X(0.784), 1.112, 0.523), "paint_frame", 0.001)
    for z in (1.98, 0.62):
        P.hull([(X(0.784), 0.70, z - 0.05), (X(0.780), 0.705, z - 0.05), (X(0.780), 1.06, z - 0.05), (X(0.784), 1.065, z - 0.05),
                (X(0.784), 0.70, z + 0.05), (X(0.780), 0.705, z + 0.05), (X(0.780), 1.06, z + 0.05), (X(0.784), 1.065, z + 0.05)], "paint_frame", 0.0)
    for z in [0.56 + 0.1 * i for i in range(15)]:
        P.rivet((X(0.794), 1.116, z), (0, 1, 0), "paint_frame", r=0.0038)


# ---------------------------------------------------------------------------------------------------------
# Bonnet: flat top skin with Dead Iron's two pressed ribs, skirts turned down all round, the nose cut at 45
# degrees, a hat-section brace under it, the hinges at the back, rubber buffers and the two catches.
# ---------------------------------------------------------------------------------------------------------
def build_lid():
    P = T.part("lid")
    x = 0.79
    P.box((-x, 1.136, 0.716), (x, 1.14, 2.04), "paint", 0.0015)
    P.hull([(-x, 1.14, 2.04), (x, 1.14, 2.04), (-x, 1.136, 2.04), (x, 1.136, 2.04),
            (-x, 1.10, 2.084), (x, 1.10, 2.084), (-x, 1.096, 2.08), (x, 1.096, 2.08)], "paint", 0.0)
    P.box((-x, 1.052, 2.080), (x, 1.10, 2.084), "paint", 0.001)
    for s in (1, -1):
        P.box((s * (x - 0.004), 1.052, 0.716), (s * x, 1.136, 2.04), "paint", 0.001)
        P.hull([(s * 0.30 - 0.04, 1.14, 0.865), (s * 0.30 - 0.03, 1.146, 0.865), (s * 0.30 + 0.03, 1.146, 0.865), (s * 0.30 + 0.04, 1.14, 0.865),
                (s * 0.30 - 0.04, 1.14, 1.93), (s * 0.30 - 0.03, 1.146, 1.93), (s * 0.30 + 0.03, 1.146, 1.93), (s * 0.30 + 0.04, 1.14, 1.93)], "paint", 0.0)
    P.box((-x, 1.052, 0.716), (x, 1.136, 0.72), "paint", 0.001)
    for (a, b) in (((-0.70, 0.80), (0.70, 1.95)), ((0.70, 0.80), (-0.70, 1.95))):
        P.beam((a[0], 1.123, a[1]), (b[0], 1.123, b[1]), 0.035, 0.013, "paint")
    for z in (0.80, 1.95):
        P.box((-0.76, 1.116, z - 0.02), (0.76, 1.136, z + 0.02), "paint")
    for s in (1, -1):
        P.box((s * 0.47, 1.14, 0.716), (s * 0.53, 1.144, 0.79), "paint", 0.001)
        P.cyl((s * 0.50, 1.142, 0.722), (1, 0, 0), 0.007, 0.06, "paint", n=12)
        for z in (0.745, 0.775):
            for dx in (-0.015, 0.015):
                P.bolt((s * 0.50 + dx, 1.144, z), (0, 1, 0), "paint", s=0.009, h=0.0035, stud=0, washer=False)
        P.box((s * 0.68, 1.143, 1.92), (s * 0.74, 1.146, 1.98), "paint", 0.001)       # catch plate
        P.cyl((s * 0.71, 1.143, 1.95), (0, 1, 0), 0.010, 0.006, "paint", n=12, centred=False)
    P.rivets((-0.76, 1.1403, 0.73), (0.76, 1.1403, 0.73), 0.08, (0, 1, 0), "paint", r=0.0035)
    P.rivets((-0.76, 1.1403, 2.03), (0.76, 1.1403, 2.03), 0.08, (0, 1, 0), "paint", r=0.0035)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Front panel: the nose plate across the wings with the headlamp holes, the grille opening with six flat bars
# and the woven mesh behind, the steel surround, the flat indicator lenses in steel frames, bolts.
# ---------------------------------------------------------------------------------------------------------
def build_grille():
    P = T.part("grille")
    za, zb = 2.06, 2.08
    P.box((-0.88, 0.62, za), (0.88, 0.80, zb), "paint", 0.0015)
    P.box((-0.88, 1.06, za), (0.88, 1.118, zb), "paint", 0.0015)
    for s in (1, -1):
        P.box((s * 0.74, 0.80, za), (s * 0.88, 1.06, zb), "paint", 0.0015)
        P.box((s * 0.48, 0.80, za), (s * 0.52, 1.06, zb), "paint", 0.0015)
        c = Vector((s * 0.62, 0.92, 0))
        xa, xb = sorted((s * 0.52, s * 0.74))
        ya, yb = 0.80, 1.06
        n = 32
        for k in range(n):
            pts = []
            for t in (2 * math.pi * k / n, 2 * math.pi * (k + 1) / n):
                d = Vector((math.cos(t), math.sin(t), 0))
                lim = min([((xb if d.x > 0 else xa) - c.x) / d.x if abs(d.x) > 1e-6 else 9, ((yb if d.y > 0 else ya) - c.y) / d.y if abs(d.y) > 1e-6 else 9])
                r_in = min(0.095, lim)
                for zz in (za, zb):
                    pts += [Vector((c.x + d.x * r_in, c.y + d.y * r_in, zz)), Vector((c.x + d.x * lim, c.y + d.y * lim, zz))]
            if max((Vector((p.x, p.y, 0)) - c).length for p in pts) > 0.0955:
                P.hull(pts, "paint", 0.0)
        P.tube(Vector((s * 0.62, 0.92, za + 0.0015)), (0, 0, 1), 0.0955, 0.02, 0.003, "black_metal", n=32)   # the bowl's back
        # Indicator: a flat amber lens in a steel frame (Dead Iron's, below the lamp).
        x0, x1 = sorted((s * 0.525, s * 0.715))
        P.box((x0, 0.69, zb), (x1, 0.75, zb + 0.004), "raw_steel", 0.001)
        P.box((x0 + 0.006, 0.696, zb + 0.004), (x1 - 0.006, 0.744, zb + 0.012), "lamp_amber", 0.0015)
        for k in range(3):
            P.box((x0 + 0.012, 0.703 + k * 0.014, zb + 0.012), (x1 - 0.012, 0.706 + k * 0.014, zb + 0.0135), "lamp_amber", 0.0)
        for x in (x0 + 0.003, x1 - 0.003):
            P.cyl((x, 0.72, zb + 0.004), (0, 0, 1), 0.0028, 0.003, "raw_steel", n=6, centred=False)
    P.box((-0.48, 0.80, za), (0.48, 0.82, zb), "paint", 0.0015)
    P.box((-0.48, 1.038, za), (0.48, 1.06, zb), "paint", 0.0015)
    # Steel surround round the grille and lamps (Dead Iron's), flat bar.
    for (a, b) in (((-0.74, 0.80), (0.74, 0.815)), ((-0.74, 1.045), (0.74, 1.06))):
        P.box((a[0], a[1], zb), (b[0], b[1], zb + 0.012), "raw_steel", 0.0015)
    for x in (-0.74, -0.495, 0.495, 0.74):
        P.box((x - 0.0075 if abs(x) < 0.7 else (x if x < 0 else x - 0.015), 0.815, zb), (x + 0.0075 if abs(x) < 0.7 else (x + 0.015 if x < 0 else x), 1.045, zb + 0.012), "raw_steel", 0.0015)
    for y in (0.843, 0.881, 0.919, 0.957, 0.995, 1.033):
        P.box((-0.478, y - 0.0075, 2.094), (0.478, y + 0.0075, 2.104), "raw_steel", 0.0015)
    for x in (-0.478, 0.478):
        P.box((x - 0.01 if x > 0 else x, 0.82, zb), (x if x > 0 else x + 0.01, 1.04, 2.104), "raw_steel", 0.001)
    P.mesh_grid(-0.48, 0.48, 0.82, 1.038, 2.0855, 0.018, 0.0022, "black_metal", depth=0.002)
    for (x, y) in ((-0.86, 0.64), (0.86, 0.64), (-0.86, 1.09), (0.86, 1.09), (-0.30, 1.09), (0.30, 1.09), (-0.30, 0.64), (0.30, 0.64)):
        P.bolt((x, y, zb), (0, 0, 1), "raw_steel", s=0.010, h=0.004, stud=0)
    return [P]


def build_lamp(P, s):
    c = Vector(T.pivot(P.id))
    zb = 2.091
    P.sweep_ring(Vector((c.x, c.y, zb)), (0, 0, 1), [(0.097, 0.0), (0.097, 0.010), (0.091, 0.018), (0.080, 0.018), (0.080, 0.014), (0.088, 0.008), (0.088, 0.0)], "raw_steel", n=64)
    P.cyl(Vector((c.x, c.y, zb + 0.003)), (0, 0, 1), 0.082, 0.008, "lamp_lens", n=64, bevel=0.0015, centred=False)
    for k in range(9):
        x = -0.064 + 0.016 * k
        h = math.sqrt(max(0.0, 0.075 ** 2 - x ** 2))
        P.box((c.x + x - 0.006, c.y - h, zb + 0.0108), (c.x + x + 0.006, c.y + h, zb + 0.0118), "lamp_lens", 0.0)
    for k in range(3):
        t = 2 * math.pi * k / 3 + math.pi / 2
        P.cyl(Vector((c.x + 0.092 * math.cos(t), c.y + 0.092 * math.sin(t), zb + 0.0135)), (0, 0, 1), 0.0035, 0.003, "raw_steel", n=8, centred=False)


# ---------------------------------------------------------------------------------------------------------
# Scuttle: the box between the bonnet and the screen: top plate with two louvred vents, the face and sides
# turned down, a rain lip, and its rivet lines.
# ---------------------------------------------------------------------------------------------------------
def build_scuttle():
    P = T.part("scuttle")
    P.box((-0.88, 1.236, 0.517), (0.88, 1.24, 0.715), "paint", 0.0015)
    P.box((-0.88, 1.12, 0.711), (0.88, 1.236, 0.715), "paint", 0.001)
    P.box((-0.88, 1.12, 0.517), (0.88, 1.236, 0.521), "paint", 0.001)
    for s in (1, -1):
        P.box((s * 0.876 - (0.004 if s < 0 else 0), 1.12, 0.521), (s * 0.876 + (0.004 if s > 0 else 0), 1.236, 0.711), "paint", 0.001)
        x0, x1 = sorted((s * 0.12, s * 0.68))
        P.box((x0, 1.15, 0.565), (x1, 1.17, 0.695), "black_metal", 0.0015)      # the vent's box under (Dead Iron's)
        P.box((x0 - 0.01, 1.236, 0.555), (x1 + 0.01, 1.24, 0.705), "paint", 0.001)
        for k in range(7):
            z = 0.572 + k * 0.019
            P.hull([(x0 + 0.01, 1.24, z), (x1 - 0.01, 1.24, z), (x0 + 0.01, 1.24, z + 0.012), (x1 - 0.01, 1.24, z + 0.012),
                    (x0 + 0.012, 1.2435, z + 0.002), (x1 - 0.012, 1.2435, z + 0.002), (x0 + 0.012, 1.24, z + 0.013), (x1 - 0.012, 1.24, z + 0.013)], "paint", 0.0)
        for k in range(6):
            z = 0.582 + k * 0.019
            P.box((x0 + 0.015, 1.17, z), (x1 - 0.015, 1.236, z + 0.004), "black_metal", 0.0)
    P.rivets((-0.86, 1.24, 0.53), (0.86, 1.24, 0.53), 0.07, (0, 1, 0), "paint", r=0.0036)
    P.rivets((-0.86, 1.14, 0.715), (0.86, 1.14, 0.715), 0.07, (0, 0, 1), "paint", r=0.0036)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Windscreen frame (raked, at Dead Iron's height): side posts, centre post and rails in box section on the
# glass's plane, glazing beads, the header rail under the roof, the wipers parked along its foot.
# ---------------------------------------------------------------------------------------------------------
def scr(y):
    """The screen glass's plane: z at height y (its foot at the scuttle, leaning back)."""
    return 0.652 - (y - 1.27) * 0.754


SCR_N = Vector((0, 0.754, 1.0)).normalized()   # out of the glass, forward and up


def on_scr(x, y, off=0.0):
    return Vector((x, y, scr(y))) + SCR_N * off


def build_screen_frame():
    P = T.part("screenFrame")
    y0, y1 = 1.214, 1.717
    for s in (1, -1):
        P.beam(on_scr(s * 0.814, y0), on_scr(s * 0.814, y1), 0.066, 0.03, "paint", up=SCR_N)
        P.box((s * 0.78 - (0.068 if s > 0 else 0), 1.209, 0.66), (s * 0.78 + (0.068 if s < 0 else 0), 1.24, 0.707), "paint", 0.0015)   # the foot on the scuttle
        for y in (1.22, 1.232):
            P.bolt((s * 0.814, y + 0.006, 0.707), (0, 0, 1), "paint", s=0.008, h=0.003, stud=0, washer=False)
    P.beam(on_scr(0, y0 + 0.04), on_scr(0, y1 - 0.04), 0.04, 0.024, "paint", up=SCR_N)
    P.beam(on_scr(-0.78, 1.25), on_scr(0.78, 1.25), 0.04, 0.026, "paint", up=SCR_N)
    P.box((-0.846, 1.67, 0.285), (0.846, 1.756, 0.365), "paint")       # header rail (Dead Iron's, at its height)
    P.rivets((-0.80, 1.70, 0.3653), (0.80, 1.70, 0.3653), 0.1, (0, 0, 1), "paint", r=0.0035)
    for s in (1, -1):
        xa, xb = (0.02, 0.781) if s > 0 else (-0.781, -0.02)
        for off in (0.006, -0.006):
            for (a, b) in (((xa, 1.27), (xb, 1.27)), ((xa, 1.655), (xb, 1.655))):
                P.beam(on_scr(a[0], a[1], off), on_scr(b[0], b[1], off), 0.008, 0.004, "paint_frame", up=SCR_N)
            for x in (xa + 0.004 * s, xb - 0.004 * s):
                P.beam(on_scr(x, 1.27, off), on_scr(x, 1.655, off), 0.008, 0.004, "paint_frame", up=SCR_N)
        # Wiper parked along the foot, its own side of the post: spindle boss, arm, blade.
        xs = 0.14 * s
        P.cyl(on_scr(xs, 1.262, 0.018), SCR_N, 0.012, 0.02, "paint_frame", n=12)
        P.beam(on_scr(xs, 1.29, 0.03), on_scr(xs + 0.36 * s, 1.29, 0.03), 0.010, 0.005, "paint_frame", up=SCR_N)
        P.beam(on_scr(xs + 0.02 * s, 1.30, 0.022), on_scr(xs + 0.36 * s, 1.30, 0.022), 0.014, 0.008, "paint_frame", up=SCR_N)
        P.beam(on_scr(xs, 1.262, 0.026), on_scr(xs, 1.29, 0.03), 0.010, 0.005, "paint_frame", up=SCR_N)
    for s in (1, -1):
        P.rivets(on_scr(s * 0.814, 1.30, 0.015), on_scr(s * 0.814, 1.65, 0.015), 0.06, SCR_N, "paint", r=0.0035)
        quarter_light(P, s)
    return [P]


def quarter_light(P, s):
    """The fixed quarter light filling the triangle between the screen's side post and the door's window frame (the
    person, 15 Dec 2026: "the Side windows need to be completed with a triangle - there is currently a gap there"):
    a folded steel frame in the door glass's plane, its back edge just ahead of the door's front post, its front
    edge along the screen post, its foot on the belt and the scuttle; the glass in a rubber seal."""
    X = X_(s)
    zb = 0.405                                       # its back edge (the door's frame post ends at 0.402)
    def post(y):                                     # the screen post's back face, in z, at height y
        return scr(y) - 0.016
    y_top = 1.27 + (0.652 - 0.016 - zb) / 0.754      # where the post meets the back edge
    y_sc = 1.283                                     # just over the scuttle's top
    outline = [(zb, BELT + 0.012), (0.512, BELT + 0.012), (0.512, y_sc), (post(y_sc), y_sc), (zb, y_top)]
    xa, xb = 0.833, 0.851
    w = 0.016                                        # the frame's face
    # The frame: a strip along each edge, the glass inside it.
    for (z0, y0), (z1, y1) in zip(outline, outline[1:] + outline[:1]):
        a, b = Vector((0, y0, z0)), Vector((0, y1, z1))
        d = (b - a).normalized()
        P.beam((X((xa + xb) / 2), a.y - d.y * 0.004, a.z - d.z * 0.004), (X((xa + xb) / 2), b.y + d.y * 0.004, b.z + d.z * 0.004),
               xb - xa, w, "paint", up=(0, -d.z, d.y), bevel=0.001)
    # The glass: the outline drawn in by the frame's face (to the middle of each strip and a little under it).
    cy = sum(y for _, y in outline) / len(outline)
    cz = sum(z for z, _ in outline) / len(outline)
    gl = []
    for (z, y) in outline:
        v = Vector((0, cy - y, cz - z))
        k = min(0.5, 0.012 / max(v.length, 1e-6))
        gl.append((z + (cz - z) * k, y + (cy - y) * k))
    P.prism(gl, "x", X(0.840), X(0.844), "glass", 0.0)
    for (z, y) in outline[:3]:
        P.bolt((X(xb), y + (0.012 if y < 1.25 else -0.012), z + (0.012 if z < 0.45 else -0.012)), (s, 0, 0), "paint", s=0.008, h=0.003, stud=0, washer=False)


def build_screen():
    P = T.part("screen")
    for (xa, xb) in ((0.02, 0.78), (-0.78, -0.02)):
        P.hull([on_scr(x, y, o) for x in (xa, xb) for y in (1.27, 1.66) for o in (-0.002, 0.002)], "glass", 0.0005)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Front bumper: a C-channel (open side back) with its ends cut at 45 degrees and capped, the two brackets back
# to the dumb irons, the number plate on screws, the two bolts where vehicle.json has them, welds.
# ---------------------------------------------------------------------------------------------------------
def build_bumper():
    P = T.part("bumper")
    t = 0.005
    x0 = 0.92
    F = 2.13
    P.box((-x0 + 0.03, 0.48, F - t), (x0 - 0.03, 0.64, F), "raw_steel", 0.0018)
    for y0 in (0.48, 0.64 - t):
        P.box((-x0 + 0.03, y0, 2.05), (x0 - 0.03, y0 + t, F), "raw_steel", 0.0015)
    for s in (1, -1):
        P.hull([(s * (x0 - 0.03), y, F) for y in (0.48, 0.64)] + [(s * x0, y, 2.10) for y in (0.48, 0.64)]
               + [(s * (x0 - 0.03 - t * 0.7), y, F - t) for y in (0.48, 0.64)] + [(s * (x0 - t * 0.7), y, 2.10 - t * 0.7) for y in (0.48, 0.64)], "raw_steel", 0.0015)
        P.hull([(s * x0, y, 2.10) for y in (0.48, 0.64)] + [(s * x0, y, 2.05) for y in (0.48, 0.64)]
               + [(s * (x0 - t), y, 2.10) for y in (0.48, 0.64)] + [(s * (x0 - t), y, 2.05) for y in (0.48, 0.64)], "raw_steel", 0.0012)
        P.weld((s * (x0 - 0.03), 0.64, F), (s * x0, 0.64, 2.10), "raw_steel", w=0.006, h=0.0025)
        # Bracket back to the dumb iron: an angle plate and a gusset.
        xa, xb = sorted((s * 0.452, s * 0.462))
        P.box((xa, 0.50, 1.83), (xb, 0.62, 2.125), "raw_steel", 0.001)
        P.weld((xa, 0.62, 2.125), (xb, 0.62, 2.125), "raw_steel", w=0.006, h=0.0025)
        for z in (1.95, 2.05):
            P.bolt((s * 0.462 if s > 0 else s * 0.452, 0.54, z), (s, 0, 0), "raw_steel", s=0.014, h=0.006, stud=0.006)
    P.box((-0.24, 0.50, F), (0.24, 0.62, 2.134), "black_metal", 0.001)
    for (x, y) in ((-0.22, 0.51), (0.22, 0.51), (-0.22, 0.61), (0.22, 0.61)):
        P.cyl((x, y, 2.134), (0, 0, 1), 0.004, 0.003, "raw_steel", n=8, centred=False)
    for b in T.bolts("bumper"):
        P.bolt((b.x, 0.64, b.z), (0, 1, 0), "raw_steel", s=0.016, h=0.004, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Door mirrors: rectangular heads (the person, 2 Dec: rugged and industrial) on the scuttle's side by the door's
# window sill, beside the driver and the passenger (the person, 15 Dec 2026: "The wing mirrors need to be fitted
# to the sill next to the driver and passenger"; they stood out on the wings). A pressed steel back, the glass
# in a steel rim facing back, a cranked flat-bar arm from a foot plate bolted to the scuttle's side.
# ---------------------------------------------------------------------------------------------------------
MIRROR_C = (1.0, 1.33, 0.60)          # the head's middle (left; the pivot)
MIRROR_HW, MIRROR_HH = 0.058, 0.058
MIRROR_BACK = 0.60                    # its back skin's z; the glass faces -z


def build_mirror(P, s):
    X = X_(s)
    hc = Vector((X(MIRROR_C[0]), MIRROR_C[1], MIRROR_C[2]))
    hw, hh = MIRROR_HW, MIRROR_HH
    zf = hc.z - 0.012                 # the rim's face (back of the head is hc.z + 0.008)
    P.hull([Vector((hc.x + sx * hw, hc.y + sy * hh, z)) for sx in (-1, 1) for sy in (-1, 1) for z in (zf + 0.004, hc.z + 0.008)]
           + [Vector((hc.x + sx * (hw - 0.012), hc.y + sy * (hh - 0.012), hc.z + 0.016)) for sx in (-1, 1) for sy in (-1, 1)], "paint_frame", 0.002)
    for (a, b) in (((-hw, -hh), (hw, -hh + 0.006)), ((-hw, hh - 0.006), (hw, hh)), ((-hw, -hh), (-hw + 0.006, hh)), ((hw - 0.006, -hh), (hw, hh))):
        P.box((hc.x + a[0], hc.y + a[1], zf), (hc.x + b[0], hc.y + b[1], zf + 0.004), "raw_steel", 0.0005)
    P.box((hc.x - hw + 0.006, hc.y - hh + 0.006, zf + 0.0015), (hc.x + hw - 0.006, hc.y + hh - 0.006, zf + 0.004), "raw_steel", 0.0)
    # The foot plate on the scuttle's side, its two bolts (vehicle.json), the arm out and up to the head's pivot boss.
    bolts = T.bolts(P.id)
    P.box((X(0.880), 1.145, 0.565), (X(0.886), 1.235, 0.635), "black_metal", 0.0012)
    for b in bolts:
        P.bolt((X(0.886), b.y, b.z), (s, 0, 0), "black_metal", s=0.009, h=0.0035, stud=0, washer=False)
    root = Vector((X(0.886), 1.19, 0.60))
    knee = Vector((X(0.93), 1.21, 0.60))
    top = Vector((hc.x, hc.y - hh - 0.02, hc.z + 0.004))
    for (a, b) in ((root, knee), (knee, top)):
        P.beam(a, b, 0.028, 0.008, "paint_frame", up=(0, 0, 1), bevel=0.0015)
    P.beam(top, Vector((hc.x, hc.y - hh + 0.004, hc.z + 0.004)), 0.018, 0.008, "paint_frame", up=(0, 0, 1), bevel=0.0015)
    P.cyl(Vector((hc.x, hc.y - hh - 0.004, hc.z + 0.004)), (0, 1, 0), 0.011, 0.016, "paint_frame", n=16)
    P.bolt(Vector((hc.x, hc.y - hh - 0.012, hc.z + 0.004)), (0, -1, 0), "raw_steel", s=0.008, h=0.003, stud=0, washer=False)


# ---------------------------------------------------------------------------------------------------------
# Cab shell: the bulkhead with its flange, the rear wheel boxes, the gearbox tunnel, and the seat boxes (the
# front ones lower than Dead Iron's seat blocks, so the player sits under the roof at its original height).
# ---------------------------------------------------------------------------------------------------------
def build_shell():
    P = T.part("shell")
    P.box((-0.896, 0.70, 0.515), (0.896, 1.22, 0.519), "paint", 0.001)
    P.box((-0.896, 1.20, 0.519), (0.896, 1.22, 0.535), "paint", 0.001)
    for x in (-0.6, -0.2, 0.2, 0.6):
        P.hull([(x - 0.02, 0.72, 0.515), (x + 0.02, 0.72, 0.515), (x - 0.02, 1.18, 0.515), (x + 0.02, 1.18, 0.515),
                (x - 0.012, 0.73, 0.511), (x + 0.012, 0.73, 0.511), (x - 0.012, 1.17, 0.511), (x + 0.012, 1.17, 0.511)], "paint", 0.0)
    P.rivets((-0.87, 1.21, 0.5145), (0.87, 1.21, 0.5145), 0.07, (0, 0, -1), "paint", r=0.0035)
    for s in (1, -1):
        x0, x1 = sorted((s * 0.562, s * 0.88))
        P.box((x0, 0.742, -1.805), (x1, 1.0, -1.801), "paint", 0.001)
        P.box((x0, 0.742, -0.929), (x1, 1.0, -0.925), "paint", 0.001)
        P.box((x0, 0.996, -1.801), (x1, 1.0, -0.929), "paint", 0.001)
        xi = s * 0.562
        P.box((min(xi, xi + s * 0.004), 0.742, -1.803), (max(xi, xi + s * 0.004), 0.996, -0.927), "paint", 0.001)
        P.rivets((xi - s * 0.0003, 0.76, -1.78), (xi - s * 0.0003, 0.76, -0.95), 0.07, (-s, 0, 0), "paint", r=0.0035)
        P.rivets((s * 0.58, 1.0003, -1.78), (s * 0.58, 1.0003, -0.95), 0.07, (0, 1, 0), "paint", r=0.0035)
        # Front seat boxes: a lidded box (deep enough to carry the seat back), the lid's lip, louvres on the riser.
        sx0, sx1 = sorted((s * 0.18, s * 0.66))
        top = SEAT_BOX_TOP
        P.box((sx0, FLOOR, -0.80), (sx1, top, -0.796), "paint", 0.001)
        P.box((sx0, FLOOR, -0.124), (sx1, top, -0.12), "paint", 0.001)
        P.box((sx0, FLOOR, -0.796), (sx0 + 0.004, top, -0.124), "paint", 0.001)
        P.box((sx1 - 0.004, FLOOR, -0.796), (sx1, top, -0.124), "paint", 0.001)
        P.box((sx0 - 0.004, top - 0.004, -0.804), (sx1 + 0.004, top, -0.116), "paint", 0.0012)
        for k in range(2):
            y = FLOOR + 0.02 + 0.035 * k
            P.hull([(sx0 + 0.05, y, -0.12), (sx1 - 0.05, y, -0.12), (sx0 + 0.05, y + 0.012, -0.112), (sx1 - 0.05, y + 0.012, -0.112),
                    (sx0 + 0.05, y + 0.004, -0.12), (sx1 - 0.05, y + 0.004, -0.12), (sx0 + 0.05, y + 0.016, -0.114), (sx1 - 0.05, y + 0.016, -0.114)], "paint", 0.0)
    # The rear bench's box between the wheel boxes.
    P.box((-0.562, FLOOR, -1.45), (0.562, 0.92, -1.446), "paint", 0.001)
    P.box((-0.562, FLOOR, -0.954), (0.562, 0.92, -0.95), "paint", 0.001)
    P.box((-0.566, 0.916, -1.454), (0.566, 0.92, -0.946), "paint", 0.0012)
    # Gearbox tunnel: a folded cover, bolted down.
    P.hull([(-0.34, FLOOR, z) for z in (-0.5, 0.515)] + [(0.14, FLOOR, z) for z in (-0.5, 0.515)]
           + [(-0.30, 0.80, z) for z in (-0.5, 0.515)] + [(0.10, 0.80, z) for z in (-0.5, 0.515)], "paint", 0.002)
    for (x, z) in ((-0.10, -0.45), (-0.10, 0.46)):
        P.bolt((x, 0.80, z), (0, 1, 0), "paint", s=0.01, h=0.004, stud=0, washer=False)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Seats (built into `fixed`, where Dead Iron drew them): tube frames, canvas cushions and backs in flat-faced
# pleated panels; the front seats on the lowered boxes, the rear bench across the tub with its back.
# ---------------------------------------------------------------------------------------------------------
def seat(P, x0, x1, z0, z1, ytop, back=True, back_z=None, back_top=None):
    P.box((x0, ytop - 0.085, z0), (x1, ytop - 0.012, z1), "canvas", 0.008)
    n = 4
    w = (z1 - z0 - 0.02) / n
    for k in range(n):
        za = z0 + 0.01 + k * w
        P.hull([(x0 + 0.012, ytop - 0.014, za + 0.004), (x1 - 0.012, ytop - 0.014, za + 0.004), (x0 + 0.012, ytop - 0.014, za + w - 0.004), (x1 - 0.012, ytop - 0.014, za + w - 0.004),
                (x0 + 0.02, ytop, za + 0.012), (x1 - 0.02, ytop, za + 0.012), (x0 + 0.02, ytop, za + w - 0.012), (x1 - 0.02, ytop, za + w - 0.012)], "canvas", 0.002)
    for x in (x0 + 0.015, x1 - 0.015):
        P.cyl((x, ytop - 0.095, (z0 + z1) / 2), (0, 0, 1), 0.011, z1 - z0 - 0.01, "paint_frame", n=10)
    if back:
        bz = back_z
        bt = back_top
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


def build_seats(P):
    for s in (1, -1):
        x0, x1 = sorted((s * 0.18, s * 0.66))
        seat(P, x0, x1, -0.67, -0.13, CUSHION_TOP, back=True, back_z=-0.785, back_top=1.52)
    seat(P, -0.818, 0.818, -1.43, -0.95, 1.03, back=True, back_z=-1.588, back_top=1.50)
    for s in (1, -1):   # the bench's frame feet on the wheel boxes
        P.box((s * 0.75 - 0.02, 1.0, -1.40), (s * 0.75 + 0.02, 1.03 - 0.085, -1.36), "paint_frame", 0.001)
        P.box((s * 0.75 - 0.02, 1.0, -1.02), (s * 0.75 + 0.02, 1.03 - 0.085, -0.98), "paint_frame", 0.001)


# ---------------------------------------------------------------------------------------------------------
# Detail to the person's raised bar (2 Dec 17:49: "headlight lenses, chrome edges, trim lights, rubber around
# windows, windscreen wipers, more detailed grills, nozzles for windscreen cleaning, door handle detail, rivets,
# roof bar mounting clamps, roof bar raised above roof, vertical parts of roof bar for strapping onto, under
# window vents that flap, side steps with grippers"), added over each part's base build.
# ---------------------------------------------------------------------------------------------------------
def seal(P, corners, n, w=0.011, t=0.006, tag="rubber"):
    """A rubber seal round a pane: a strip of section w (in the pane's plane) by t (out of it, along n)
    straddling each edge of the pane's outline (corners in order)."""
    n = Vector(n).normalized()
    cs = [Vector(c) for c in corners]
    for a, b in zip(cs, cs[1:] + cs[:1]):
        d = (b - a).normalized()
        P.beam(a - d * w / 2 + n * t / 2, b + d * w / 2 + n * t / 2, w, t, tag, up=n, bevel=0.0015)
        P.beam(a - d * w / 2 - n * t / 2, b + d * w / 2 - n * t / 2, w * 0.8, t * 0.8, tag, up=n, bevel=0.0012)


def lock_barrel(P, c, n, r=0.0075):
    """A chrome lock barrel standing out of a face along n, its keyhole slot cut in black."""
    c, n = Vector(c), Vector(n).normalized()
    P.cyl(c + n * 0.003, n, r, 0.006, "chrome", n=32, bevel=0.0008)
    P.cyl(c + n * 0.0065, n, r * 0.72, 0.002, "chrome", n=32, bevel=0.0004)
    u = Vector((0, 1, 0))
    v = n.cross(u).normalized()
    P.obox(c + n * 0.0077, v, u, n, (0.0011, r * 0.45, 0.0006), "black_metal", 0.0)


def screw(P, c, n, r=0.0032):
    """A slotted raised-head screw (chrome)."""
    c, n = Vector(c), Vector(n).normalized()
    P.cyl(c + n * 0.0008, n, r, 0.0016, "chrome", n=16, bevel=0.0006)
    u, v = kit._frame(n)
    P.obox(c + n * 0.0017, u, v, n, (r * 0.9, 0.0004, 0.0003), "black_metal", 0.0)


def pull_handle(P, x, s, y, z0, z1, out):
    """A door's outside pull: a chrome escutcheon plate on four screws, a chrome pull bar on two posts, the lock
    barrel with its keyhole (x is the door's skin, out = s: its outward side)."""
    X = X_(s)
    P.box((X(x), y - 0.018, z0 - 0.02), (X(x + 0.003), y + 0.018, z1 + 0.045), "chrome", 0.0012)
    for (yy, zz) in ((y - 0.011, z0 - 0.012), (y + 0.011, z0 - 0.012), (y - 0.011, z1 + 0.037), (y + 0.011, z1 + 0.037)):
        screw(P, (X(x + 0.003), yy, zz), (s, 0, 0), r=0.0025)
    for z in (z0, z1):
        P.box((X(x + 0.003), y - 0.006, z - 0.006), (X(x + 0.014), y + 0.006, z + 0.006), "chrome", 0.0015)
    P.beam((X(x + 0.017), y, z0 - 0.004), (X(x + 0.017), y, z1 + 0.004), 0.016, 0.007, "chrome", up=(s, 0, 0), bevel=0.0025)
    lock_barrel(P, (X(x + 0.003), y, z1 + 0.026), (s, 0, 0))


def detail_roof(P):
    # Clamps over the gutter at each hoop foot: a top plate from the foot to an outer jaw, two clamp bolts.
    for zc in HOOPS:
        for s in (1, -1):
            X = X_(s)
            P.box((X(0.845), 1.774, zc - 0.03), (X(0.884), 1.779, zc + 0.03), "raw_steel", 0.001)
            P.box((X(0.879), 1.738, zc - 0.03), (X(0.884), 1.779, zc + 0.03), "raw_steel", 0.001)
            P.box((X(0.876), 1.738, zc - 0.03), (X(0.884), 1.744, zc + 0.03), "raw_steel", 0.001)    # the jaw's lip under the gutter
            for dz in (-0.018, 0.018):
                P.bolt((X(0.884), 1.758, zc + dz), (s, 0, 0), "raw_steel", s=0.010, h=0.005, stud=0.004)
            P.box((X(0.849), 1.765, zc - 0.03), (X(0.851), 1.774, zc + 0.03), "raw_steel", 0.0)
        # Tie-down posts on the rails at each hoop: a square post with a shackle eye across its head.
        for s in (1, -1):
            x = s * 0.76
            P.box((x - 0.008, HOOP_TOP, zc - 0.008), (x + 0.008, HOOP_TOP + 0.055, zc + 0.008), "paint_frame", 0.0015)
            P.weld((x - 0.009, HOOP_TOP + 0.001, zc - 0.009), (x + 0.009, HOOP_TOP + 0.001, zc - 0.009), "paint_frame", w=0.004, h=0.002)
            P.tube(Vector((x, HOOP_TOP + 0.068, zc)), (0, 0, 1), 0.016, 0.009, 0.008, "paint_frame", n=32)
    for z in (-2.50, 0.25):
        for s in (1, -1):
            x = s * 0.76
            P.box((x - 0.008, HOOP_TOP, z - 0.008), (x + 0.008, HOOP_TOP + 0.055, z + 0.008), "paint_frame", 0.0015)
            P.tube(Vector((x, HOOP_TOP + 0.068, z)), (0, 0, 1), 0.016, 0.009, 0.008, "paint_frame", n=32)


def detail_side(P, s):
    X = X_(s)
    # Rubber seals round the quarter's two panes (outside and in).
    for (za, zb) in ((-2.51, -1.885), (-1.845, -1.22)):
        ya, yb = BELT + 0.012, RAIL_BOT - 0.012
        seal(P, [(X(0.838), ya, za), (X(0.838), ya, zb), (X(0.838), yb, zb), (X(0.838), yb, za)], (s, 0, 0))
    # The rear lamps' rings in chrome.
    for (y, r) in ((0.78, 0.042), (0.97, 0.042), (1.07, 0.034)):
        P.tube(Vector((X(LAMP_X), y, -2.6355)), (0, 0, 1), r + 0.006, r - 0.002, 0.004, "chrome", n=48)
        for t in (0.8, 3.94):
            screw(P, (X(LAMP_X) + (r + 0.003) * math.cos(t), y + (r + 0.003) * math.sin(t), -2.6375), (0, 0, -1), r=0.0022)
    # A rubber seal round the rear door's opening (the shut line), behind the arch only above it.
    P.box((X(0.896), 0.64, -0.481), (X(0.899), BELT - 0.01, -0.478), "rubber", 0.0)
    P.box((X(0.896), ATOP, -1.117), (X(0.899), BELT - 0.01, -1.114), "rubber", 0.0)


def detail_door(P, s):
    X = X_(s)
    seal(P, [(X(0.838), BELT + 0.004, z0) for z0 in (-0.39,)] + [(X(0.838), BELT + 0.004, 0.362), (X(0.838), GLASS_TOP - 0.035, 0.362), (X(0.838), GLASS_TOP - 0.035, -0.39)], (s, 0, 0))
    # The waist's rubber wiper strip the glass slides through.
    P.box((X(0.838), BELT + 0.002, -0.39), (X(0.846), BELT + 0.012, 0.362), "rubber", 0.002)
    pull_handle(P, 0.904, s, 1.132, -0.365, -0.285, s)
    # Inside: a chrome lever on its escutcheon, and the rubber seal round the door's inner rim.
    P.box((X(0.872), 1.07, -0.37), (X(0.875), 1.12, -0.30), "chrome", 0.001)
    P.cyl((X(0.869), 1.095, -0.345), (s, 0, 0), 0.01, 0.006, "chrome", n=32)
    P.beam((X(0.866), 1.095, -0.345), (X(0.866), 1.095, -0.26), 0.012, 0.006, "chrome", up=(s, 0, 0), bevel=0.002)
    for (a, b) in (((0.636, -0.421), (0.636, 0.458)), ((BELT - 0.006, -0.421), (BELT - 0.006, 0.458))):
        P.box((X(0.876), a[0], a[1]), (X(0.882), a[0] + 0.008, b[1]), "rubber", 0.0015)
    for z in (-0.421, 0.450):
        P.box((X(0.876), 0.636, z), (X(0.882), BELT - 0.006, z + 0.008), "rubber", 0.0015)


def detail_tail_window(P):
    seal(P, [(-0.72, 1.28, -2.62), (0.72, 1.28, -2.62), (0.72, GLASS_TOP, -2.62), (-0.72, GLASS_TOP, -2.62)], (0, 0, -1))
    # Rear wiper parked across the foot of the glass, and its washer jet.
    P.cyl((0.0, 1.262, -2.626), (0, 0, -1), 0.012, 0.012, "black_metal", n=32)
    P.beam((0.0, 1.27, -2.634), (0.36, 1.29, -2.634), 0.009, 0.005, "black_metal", up=(0, 0, -1))
    P.beam((0.03, 1.296, -2.630), (0.40, 1.296, -2.630), 0.012, 0.006, "black_metal", up=(0, 0, -1))
    P.beam((0.03, 1.290, -2.626), (0.40, 1.290, -2.626), 0.006, 0.004, "rubber", up=(0, 0, -1))
    P.cyl((-0.06, 1.262, -2.623), (0, 0, -1), 0.006, 0.008, "black_metal", n=24)
    P.cyl((-0.06, 1.266, -2.628), (0, 1, -0.4), 0.0018, 0.008, "raw_steel", n=24)


def detail_tailgate(P):
    # The grab bar and its feet in chrome over the old steel bar; the number plate lamp hood; rubber buffers.
    P.beam((-0.40, 1.02, -2.636), (0.40, 1.02, -2.636), 0.018, 0.010, "chrome", up=(0, 0, -1), bevel=0.003)
    for x in (-0.64, 0.64):
        P.box((x - 0.03, 1.19, -2.626), (x + 0.03, 1.215, -2.62), "rubber", 0.003)
    P.box((-0.08, 1.14, -2.636), (0.08, 1.17, -2.62), "chrome", 0.002)
    P.box((-0.06, 1.143, -2.6365), (0.06, 1.155, -2.6355), "lamp_red", 0.0)


def detail_wing(P, s):
    X = X_(s)
    # Side repeater: an amber lens in a chrome housing on the wing's side, ahead of the door.
    c = Vector((X(0.90), 1.04, 0.70))
    P.box((c.x - 0.0 if s > 0 else c.x - 0.006, c.y - 0.02, c.z - 0.035), (c.x + 0.006 if s > 0 else c.x, c.y + 0.02, c.z + 0.035), "chrome", 0.002)
    P.box((c.x + 0.006 if s > 0 else c.x - 0.014, c.y - 0.014, c.z - 0.028), (c.x + 0.014 if s > 0 else c.x - 0.006, c.y + 0.014, c.z + 0.028), "lamp_amber", 0.002)
    for z in (c.z - 0.028, c.z + 0.028):
        screw(P, (c.x + s * 0.006, c.y, z), (s, 0, 0), r=0.0022)


def detail_lid(P):
    # A chrome badge bar on the nose, and the washer pipes' clips under the back edge.
    P.box((-0.12, 1.09, 2.084), (0.12, 1.112, 2.088), "chrome", 0.001)
    for x in (-0.11, 0.11):
        screw(P, (x, 1.101, 2.088), (0, 0, 1), r=0.002)
    for x in (-0.06, -0.03, 0.0, 0.03, 0.06):
        P.box((x - 0.008, 1.095, 2.088), (x + 0.008, 1.107, 2.0895), "black_metal", 0.0)


def detail_grille(P):
    # Depth: a black shroud box behind the opening, the mesh on it, the six bars as deep angled slats.
    P.box((-0.48, 0.82, 2.02), (0.48, 0.824, 2.06), "black_metal", 0.001)
    P.box((-0.48, 1.034, 2.02), (0.48, 1.038, 2.06), "black_metal", 0.001)
    for x in (-0.48, 0.476):
        P.box((x, 0.82, 2.02), (x + 0.004, 1.038, 2.06), "black_metal", 0.001)
    for y in (0.843, 0.881, 0.919, 0.957, 0.995, 1.033):
        P.hull([(x, y + dy, z) for x in (-0.474, 0.474) for (dy, z) in ((-0.0075, 2.104), (0.0075, 2.104), (-0.016, 2.084), (-0.002, 2.084))], "raw_steel", 0.0012)
    # Chrome bright work: the surround's face strip and the indicators' frames, a badge.
    for (a, b) in (((-0.745, 0.797), (0.745, 0.803)), ((-0.745, 1.057), (0.745, 1.063))):
        P.box((a[0], a[1], 2.092), (b[0], b[1], 2.095), "chrome", 0.001)
    for x in (-0.745, -0.499, 0.493, 0.739):
        P.box((x, 0.797, 2.092), (x + 0.006, 1.063, 2.095), "chrome", 0.001)
    for s in (1, -1):
        x0, x1 = sorted((s * 0.525, s * 0.715))
        for (a, b) in (((x0 - 0.003, 0.687), (x1 + 0.003, 0.691)), ((x0 - 0.003, 0.749), (x1 + 0.003, 0.753))):
            P.box((a[0], a[1], 2.084), (b[0], b[1], 2.0875), "chrome", 0.0008)
        for x in (x0 - 0.003, x1 - 0.001):
            P.box((x, 0.687, 2.084), (x + 0.004, 0.753, 2.0875), "chrome", 0.0008)
    P.box((-0.06, 1.064, 2.08), (0.06, 1.09, 2.086), "chrome", 0.002)
    for x in (-0.045, -0.015, 0.015, 0.045):
        P.box((x - 0.01, 1.07, 2.086), (x + 0.01, 1.084, 2.0875), "black_metal", 0.0)


def detail_lamp(P, s):
    c = Vector(T.pivot(P.id))
    zb = 2.091
    # A chrome outer bezel ring over the steel one, a rubber seal behind it on the panel, the reflector bowl and
    # the bulb behind the lens.
    P.sweep_ring(Vector((c.x, c.y, zb + 0.0005)), (0, 0, 1), [(0.0985, 0.0), (0.0985, 0.011), (0.0925, 0.0195), (0.0895, 0.0195), (0.0895, 0.016), (0.094, 0.009), (0.094, 0.0)], "chrome", n=64)
    P.tube(Vector((c.x, c.y, zb - 0.002)), (0, 0, 1), 0.1, 0.088, 0.004, "rubber", n=64)
    P.sweep_ring(Vector((c.x, c.y, zb + 0.002)), (0, 0, 1), [(0.083, 0.0), (0.083, 0.003), (0.06, -0.012), (0.03, -0.025), (0.026, -0.026), (0.026, -0.022), (0.055, -0.010), (0.078, 0.0)], "raw_steel", n=64)
    P.cyl(Vector((c.x, c.y, zb - 0.015)), (0, 0, 1), 0.012, 0.022, "lamp_lens", n=32)
    P.box((c.x - 0.004, c.y + 0.045, zb + 0.0128), (c.x + 0.004, c.y + 0.065, zb + 0.0132), "raw_steel", 0.0)   # the lens's maker's tab


def detail_scuttle(P):
    # Two flap vents under the screen: flat flaps hinged on their top edge, propped open 12 degrees on stays,
    # with a mesh behind; two washer jets in front of the screen with their rubber hose stubs.
    for s in (1, -1):
        x0, x1 = sorted((s * 0.13, s * 0.67))
        a = math.radians(12)
        top, z = 1.244, 0.57
        L = 0.11
        P.hull([(x, top, z) for x in (x0, x1)] + [(x, top + L * math.sin(a), z + L * math.cos(a)) for x in (x0, x1)]
               + [(x, top - 0.003, z) for x in (x0, x1)] + [(x, top + L * math.sin(a) - 0.003, z + L * math.cos(a)) for x in (x0, x1)], "paint", 0.0012)
        P.cyl(((x0 + x1) / 2, 1.2425, z), (1, 0, 0), 0.004, x1 - x0, "raw_steel", n=16)
        for x in (x0 + 0.06, x1 - 0.06):
            P.beam((x, 1.24, 0.66), (x, top + 0.07 * math.sin(a) - 0.003, z + 0.07 * math.cos(a)), 0.006, 0.003, "raw_steel", up=(1, 0, 0))
        P.box(((x0 + x1) / 2 - 0.02, top + L * math.sin(a) - 0.004, z + L * math.cos(a) - 0.006), ((x0 + x1) / 2 + 0.02, top + L * math.sin(a) + 0.006, z + L * math.cos(a) + 0.004), "raw_steel", 0.001)
        # Washer jet: a black body on a chrome nut, the nozzle aimed at the glass.
        xj = s * 0.34
        P.cyl((xj, 1.244, 0.69), (0, 1, 0), 0.008, 0.004, "chrome", n=24, centred=False)
        P.hull([(xj + dx, 1.248, 0.69 + dz) for dx in (-0.006, 0.006) for dz in (-0.006, 0.006)] + [(xj + dx, 1.262, 0.686 + dz) for dx in (-0.004, 0.004) for dz in (-0.004, 0.004)], "black_metal", 0.0015)
        P.cyl((xj, 1.259, 0.681), (0, 0.3, -1), 0.0016, 0.006, "raw_steel", n=24)


def detail_screen_frame(P):
    # Rubber seals round both panes, chrome wiper spindles, the wipers' rubber blades.
    for (xa, xb) in ((0.02, 0.781), (-0.781, -0.02)):
        seal(P, [on_scr(xa, 1.27), on_scr(xb, 1.27), on_scr(xb, 1.655), on_scr(xa, 1.655)], SCR_N, w=0.012, t=0.006)
    for s in (1, -1):
        xs = 0.14 * s
        P.cyl(on_scr(xs, 1.262, 0.03), SCR_N, 0.007, 0.012, "chrome", n=32)
        P.beam(on_scr(xs + 0.02 * s, 1.30, 0.012), on_scr(xs + 0.36 * s, 1.30, 0.012), 0.006, 0.008, "rubber", up=SCR_N, bevel=0.0012)
        for k in range(5):     # the blade's carrier claws
            xk = xs + (0.04 + k * 0.075) * s
            P.beam(on_scr(xk, 1.30, 0.03), on_scr(xk, 1.30, 0.016), 0.012, 0.004, "paint_frame", up=Vector((0, 1, 0)))


def detail_bumper(P):
    # Chrome over-riders, rubber faced, and two towing eyes.
    for x in (-0.55, 0.55):
        P.box((x - 0.03, 0.47, 2.13), (x + 0.03, 0.66, 2.15), "chrome", 0.006)
        P.box((x - 0.025, 0.50, 2.15), (x + 0.025, 0.63, 2.158), "rubber", 0.003)
        for y in (0.49, 0.64):
            screw(P, (x, y, 2.15), (0, 0, 1), r=0.003)
    # (Under the bumper and behind its face, not out past it: the person, 15 Dec 2026, "these sort of hooks
    # (the circular ones) need to not overhang the bumper".)
    for x in (-0.76, 0.76):
        P.box((x - 0.02, 0.475, 2.06), (x + 0.02, 0.48, 2.128), "raw_steel", 0.0015)
        P.tube(Vector((x, 0.455, 2.10)), (1, 0, 0), 0.025, 0.013, 0.016, "raw_steel", n=32)


def detail_mirror(P, s):
    X = X_(s)
    hc = Vector((X(MIRROR_C[0]), MIRROR_C[1], MIRROR_C[2]))
    hw, hh = MIRROR_HW, MIRROR_HH
    zf = hc.z - 0.012
    # A chrome rim over the steel one.
    for (a, b) in (((-hw - 0.002, -hh - 0.002), (hw + 0.002, -hh + 0.004)), ((-hw - 0.002, hh - 0.004), (hw + 0.002, hh + 0.002)),
                   ((-hw - 0.002, -hh), (-hw + 0.004, hh)), ((hw - 0.004, -hh), (hw + 0.002, hh))):
        P.box((hc.x + a[0], hc.y + a[1], zf - 0.0025), (hc.x + b[0], hc.y + b[1], zf + 0.0005), "chrome", 0.0008)


def detail_fixed(P):
    # Side steps under the doors: chequer grip plate on outrigger brackets bolted to the chassis rails.
    for s in (1, -1):
        X = X_(s)
        for (z0, z1) in ((-0.36, 0.36), (-0.82, -0.52)):
            x0, x1 = 0.80, 0.96
            y = 0.45
            P.box((X(x0) if s > 0 else X(x1), y - 0.004, z0), (X(x1) if s > 0 else X(x0), y, z1), "raw_steel", 0.0015)
            for xx in (x0, x1 - 0.003):
                P.box((X(xx) if s > 0 else X(xx + 0.003), y - 0.03, z0), (X(xx + 0.003) if s > 0 else X(xx), y, z1), "raw_steel", 0.001)
            nx, nz = 5, int((z1 - z0) / 0.03)
            for i in range(nx):
                for k in range(nz):
                    cx = x0 + 0.018 + i * (x1 - x0 - 0.036) / (nx - 1)
                    cz = z0 + 0.015 + k * (z1 - z0 - 0.03) / max(1, nz - 1)
                    ang = 0.6 if (i + k) % 2 else -0.6
                    u = Vector((math.cos(ang), 0, math.sin(ang)))
                    P.obox((X(cx), y + 0.0012, cz), (u.x * s, 0, u.z), (0, 1, 0), (-u.z * s, 0, u.x), (0.009, 0.0014, 0.0022), "raw_steel", 0.0008)
            for zb in (z0 + 0.06, z1 - 0.06):
                P.beam((X(0.42), 0.50, zb), (X(x0 + 0.02), y - 0.004, zb), 0.04, 0.006, "black_metal", up=(0, 0, 1))
                P.beam((X(0.42), 0.46, zb), (X(x0 + 0.02), y - 0.02, zb), 0.04, 0.006, "black_metal", up=(0, 0, 1))
                P.box((X(0.42) if s > 0 else X(0.428), 0.44, zb - 0.03), (X(0.428) if s > 0 else X(0.42), 0.54, zb + 0.03), "black_metal", 0.001)
                for yb in (0.465, 0.515):
                    P.bolt((X(0.428), yb, zb), (s, 0, 0), "raw_steel", s=0.012, h=0.005, stud=0.004)
                for xb in (x0 + 0.03, x0 + 0.08):
                    P.bolt((X(xb), y, zb), (0, 1, 0), "raw_steel", s=0.009, h=0.0035, stud=0, washer=False)
    # Ribbed rubber mats in the front footwells.
    for (x0, x1) in ((0.18, 0.66), (-0.66, -0.18)):
        P.box((x0, FLOOR, -0.10), (x1, FLOOR + 0.005, 0.48), "rubber", 0.001)
        for k in range(13):
            z = -0.08 + 0.044 * k
            P.box((x0 + 0.02, FLOOR + 0.005, z), (x1 - 0.02, FLOOR + 0.009, z + 0.014), "rubber", 0.0008)


DETAILS = {"roof": detail_roof, "tailWindow": detail_tail_window, "tailgate": detail_tailgate, "lid": detail_lid,
           "grille": detail_grille, "scuttle": detail_scuttle, "screenFrame": detail_screen_frame, "bumper": detail_bumper,
           "sideL": detail_side, "sideR": detail_side, "doorL": detail_door, "doorR": detail_door, "wingL": detail_wing,
           "wingR": detail_wing, "lampL": detail_lamp, "lampR": detail_lamp, "mirrorL": detail_mirror, "mirrorR": detail_mirror}


def add_detail(P):
    fn = DETAILS.get(P.id)
    if not fn:
        return
    if P.id[-1] in "LR" and P.id not in ("tailgate",):
        fn(P, 1.0 if P.id.endswith("L") else -1.0)
    else:
        fn(P)


# ---------------------------------------------------------------------------------------------------------
# Wheels: truly round (the person, 2 Dec 17:49), the shared kit_running wheel: a turned tyre with chunky lugs
# and sidewall ribs, a steel disc with hand holes, studs where vehicle.json has the nuts, a brass valve.
# ---------------------------------------------------------------------------------------------------------
TYRE_W = 0.25     # Data/Sim/Vehicles/wayfarer.json wheel.width and vehicle.json wheelWidth (was 0.21)


def build_wheels():
    out = []
    for i in range(4):
        pid = "wheel%d" % i
        P = T.part(pid)
        b = T.parts[pid]["bounds"]
        piv = T.pivot(pid)
        r = (b["max"][1] - b["min"][1]) / 2
        w = b["max"][0] - b["min"][0]
        d = T.parts["drum%d" % i]["bounds"]
        face = max(abs(d["min"][0]), abs(d["max"][0])) - abs(piv[0])      # the brake drum's face, from the wheel's centre
        w = TYRE_W     # wider tyres (the person, 15 Dec 2026: "The tyres need to be wider"), on the same centre
        kr.build_wheel(P, (piv[0], (b["max"][1] + b["min"][1]) / 2, piv[2]), 1 if piv[0] > 0 else -1, r, w - 0.004, studs=T.bolts(pid),
                       hub_face=face, rim_tag="raw_steel")   # (its rims are bare steel, as Dead Iron had them)
        out.append(P)
    return out


# ---------------------------------------------------------------------------------------------------------
# Parts carried over and changed: `fixed` without Dead Iron's seat blocks (the new seats in), and `fixtures`
# brought back under the cut and without the six loose bars that hung in the air over the roof.
# ---------------------------------------------------------------------------------------------------------
def unraise(ob, pid):
    """Everything raise_cab.py lifted (over the cut) back down by UP."""
    piv = T.pivot(pid)
    for v in ob.data.vertices:
        if v.co.z + piv[1] > CUT + UP / 2:
            v.co.z -= UP
    return ob


def carry_fixed():
    ob = T.import_old("fixed")
    T.drop_pieces(ob, "fixed", lambda tag, pts: not (tag == "canvas" and max(p.z for p in pts) < 0.0))
    return unraise(ob, "fixed")


def carry_fixtures():
    ob = unraise(T.import_old("fixtures"), "fixtures")
    return T.drop_pieces(ob, "fixtures", lambda tag, pts: not (tag == "black_metal" and min(p.y for p in pts) > ROOF_TOP))

# ---------------------------------------------------------------------------------------------------------
# Upgrades rebuilt with the shared kit (kit_upgrades.py): each stands on what it bolts to (the person:
# nothing hangs in the air; roof bars raised on clamps with posts for strapping to; winch with rolled up cable).
# ---------------------------------------------------------------------------------------------------------
BUMPER_FACE, BUMPER_PLATE, BUMPER_TOP = 2.13, 2.134, 0.645     # build_bumper: its face, the plate at its middle, its top
REAR_FACE, REAR_TOP = -2.68, 0.60                              # the rear cross-beam (fixed): its back face and top
REAR_MEMBER = -2.53                                            # the chassis's rear crossmember's back face (y 0.46..0.54)


def old_box(pid, unraised=False):
    b = T.parts[pid]["bounds"]
    lo, hi = list(b["min"]), list(b["max"])
    if unraised:
        lo[1], hi[1] = lo[1] - UP, hi[1] - UP
    return lo, hi


def build_upgrades():
    import kit_upgrades as ku
    out = []
    # Roof rack: clamped to the two middle roof hoops, its frame raised over them.
    P = T.part("upg_roofRack")
    lo, hi = old_box("upg_roofRack", True)
    ku.roof_rack(P, (lo[0], HOOP_TOP, lo[2]), (hi[0], hi[1] + 0.03, HOOPS[1] + 0.09), HOOP_TOP,
                 feet_x=(lo[0] + 0.06, hi[0] - 0.06), feet_z=(HOOPS[2], HOOPS[1]), pad="rubber")
    out.append(P)
    # Roof lamp bar: clamped to the front hoop.
    P = T.part("upg_roofLampBar")
    lo, hi = old_box("upg_roofLampBar", True)
    ku.lamp_bar(P, (lo[0], HOOP_TOP, HOOPS[0] - 0.05), (hi[0], hi[1], HOOPS[0] + 0.11), HOOP_TOP, n_lamps=4)
    out.append(P)
    # Front winches: on a plate bolted to the bumper's middle plate, hung under it as Dead Iron's were.
    for pid in ("upg_winchElectric", "upg_winchUprated"):
        P = T.part(pid)
        lo, hi = old_box(pid)
        ku.winch(P, lo, hi, BUMPER_PLATE, (0.50, 0.60), direction=1)
        out.append(P)
    # The longer cable and the rope: a hank hung on a peg plate bolted to the bumper's face, beside the winch.
    for pid in ("upg_cableLong", "upg_ropeSynthetic"):
        P = T.part(pid)
        dd = 0.009 if pid == "upg_cableLong" else 0.012
        r, cx, cy = 0.075 - dd, -0.345, 0.545
        zc = BUMPER_FACE + 0.006 + dd * 2.4
        P.box((cx - 0.04, 0.50, BUMPER_FACE), (cx + 0.04, 0.63, BUMPER_FACE + 0.006), "paint_frame", 0.0015)
        for y in (0.512, 0.618):
            P.bolt((cx, y, BUMPER_FACE + 0.006), (0, 0, 1), "raw_steel", s=0.011, h=0.005, washer=False, stud=0.0)
        P.cyl((cx, cy + r - dd * 0.2, BUMPER_FACE + 0.006 + dd * 2.6), (0, 0, 1), 0.009, dd * 5.2, "paint_frame", n=14)   # the peg
        P.cyl((cx, cy + r - dd * 0.2, BUMPER_FACE + 0.006 + dd * 5.2), (0, 0, 1), 0.016, 0.004, "paint_frame", n=14)    # its keeper
        ku.hank(P, (cx, cy, zc), (0, 0, 1), r, dd, loops=5, tag="raw_steel", tie=ku.pick(P, "black_metal", "rubber", "paint_frame"))
        out.append(P)
    # Spot and flood lamps: on bracket plates bolted to the bumper's top, standing out in front of the grille.
    for pid in ("upg_spotLamps", "upg_floodLamps"):
        P = T.part(pid)
        lo, hi = old_box(pid)
        ku.front_lamps(P, (lo[0], lo[1], 2.03), (hi[0], hi[1], 2.30), BUMPER_TOP, 2.095, n=2, reach=0.04)
        out.append(P)
    # Work lamps: each on a box-section stalk from a foot plate bolted to the rear cross-beam, facing back.
    P = T.part("upg_workLamps")
    lo, hi = old_box("upg_workLamps")
    for x in (lo[0] + 0.07, hi[0] - 0.07):
        P.box((x - 0.04, 0.48, REAR_FACE - 0.008), (x + 0.04, 0.58, REAR_FACE), "paint_frame", 0.002)
        for y in (0.495, 0.565):
            P.bolt((x, y, REAR_FACE - 0.008), (0, 0, -1), "raw_steel", s=0.012, h=0.006, washer=True, stud=0.004)
        P.box((x - 0.015, 0.50, REAR_FACE - 0.13), (x + 0.015, 0.53, REAR_FACE - 0.008), "paint_frame", 0.002)       # arm back
        P.box((x - 0.015, 0.50, REAR_FACE - 0.16), (x + 0.015, 0.86, REAR_FACE - 0.13), "paint_frame", 0.002)        # stalk up
        P.hull([(x + dx, 0.53, REAR_FACE - 0.13) for dx in (-0.003, 0.003)] + [(x + dx, 0.53, REAR_FACE - 0.05) for dx in (-0.003, 0.003)]
               + [(x + dx, 0.61, REAR_FACE - 0.13) for dx in (-0.003, 0.003)], "paint_frame", 0.0008)                # gusset
        ku.round_lamp(P, (x, 0.955, REAR_FACE - 0.19), (0, 0, -1), 0.06, 0.06, "black_metal", "lamp_lens", "chrome",
                      bracket=(x, 0.86, REAR_FACE - 0.145))
    out.append(P)
    # Rear winch: on a plate bolted to the chassis's rear crossmember, under the floor.
    P = T.part("upg_rearWinch")
    lo, hi = old_box("upg_rearWinch")
    ku.winch(P, lo, (hi[0], hi[1], REAR_MEMBER), REAR_MEMBER, (0.46, 0.54), direction=-1)
    out.append(P)
    # Oil cooler: a finned core in a frame on two legs bolted to the bumper's top, hoses back to the grille.
    P = T.part("upg_oilCooler")
    lo, hi = old_box("upg_oilCooler")
    ku.oil_cooler(P, lo, hi, BUMPER_TOP)
    out.append(P)
    # Bull bar: round tube on two plates bolted to the bumper's face, a gap at the middle for the winch.
    P = T.part("upg_bullbar")
    lo, hi = old_box("upg_bullbar")
    ku.bullbar(P, lo, hi, BUMPER_FACE, [tuple(b) for b in T.bolts("upg_bullbar")])
    out.append(P)
    # Wireless set: its case on rubber feet on the roof beside the rack, the aerial on its top.
    P = T.part("upg_wirelessSet")
    lo, hi = old_box("upg_wirelessSet", True)
    top = ROOF_TOP + 0.17
    ku.wireless_set(P, (lo[0], ROOF_TOP, lo[2]), (hi[0], top, hi[2]), ROOF_TOP)
    ku.aerial(P, ((lo[0] + hi[0]) / 2, top - 0.012, hi[2] - 0.07), hi[1], plate="paint_frame")
    out.append(P)
    # Air horns: on a foot plate bolted to the roof between the two front hoops, bells forward.
    P = T.part("upg_airHorns")
    lo, hi = old_box("upg_airHorns", True)
    P.box((lo[0] + 0.01, ROOF_TOP, lo[2] + 0.05), (hi[0] - 0.01, ROOF_TOP + 0.003, hi[2] - 0.05), "paint_frame", 0.001)   # a doubler on the roof skin
    ku.air_horns(P, (lo[0], ROOF_TOP + 0.003, lo[2]), hi, ROOF_TOP + 0.003, d=1)
    out.append(P)
    # Jerry can rack and tow pack: bolted to the rear cross-beam's back face.
    P = T.part("upg_jerryRack")
    lo, hi = old_box("upg_jerryRack")
    ku.jerry_rack(P, (lo[0], REAR_TOP - 0.13, lo[2]), (hi[0], hi[1] + 0.1, REAR_FACE), REAR_FACE, axis="z")
    P.box((lo[0] + 0.02, REAR_TOP - 0.126, lo[2] + 0.02), (hi[0] - 0.02, REAR_TOP - 0.122, REAR_FACE - 0.02), "rubber", 0.0)   # the tray's mat
    out.append(P)
    P = T.part("upg_towPack")
    lo, hi = old_box("upg_towPack")
    ku.tow_hitch(P, lo, (hi[0], REAR_TOP - 0.02, REAR_FACE), REAR_FACE, d=-1)
    P.box((0.05, lo[1] + 0.02, REAR_FACE - 0.045), (0.10, lo[1] + 0.07, REAR_FACE - 0.011), "black_metal", 0.002)   # the trailer lamp socket
    P.cyl((0.075, lo[1] + 0.045, REAR_FACE - 0.045), (0, 0, -1), 0.017, 0.006, "rubber", n=20, centred=False)             # its cap
    out.append(P)
    # Sump guard: hung on straps bolted under the chassis rails.
    P = T.part("upg_sumpGuard")
    lo, hi = old_box("upg_sumpGuard")
    ku.sump_guard(P, lo, hi, 0.44, d=1, hang_x=0.38)
    out.append(P)
    # Rock sliders: a rail each side on outriggers bolted to the chassis rails' sides.
    P = T.part("upg_rockSliders")
    lo, hi = old_box("upg_rockSliders")
    for sgn in (1, -1):
        xs = sorted((sgn * 0.42, sgn * hi[0]))
        ku.rock_slider(P, (xs[0], lo[1], lo[2]), (xs[1], hi[1], hi[2]), sgn * 0.42)
    out.append(P)
    # Winch bar: the towing A-frame lying on the load floor (Dead Iron's sat 90 cm under it, below the ground):
    # two box-tube legs from the towing eye to the two pins, a cross tube, and its safety chain coiled beside it.
    P = T.part("upg_winchBar")
    lo, hi = old_box("upg_winchBar")
    y0, ze, zp = FLOOR, lo[2] + 0.07, hi[2] - 0.03
    for sgn in (1, -1):
        P.beam((sgn * 0.05, y0 + 0.025, ze), (sgn * 0.50, y0 + 0.025, zp - 0.02), 0.05, 0.05, "paint_frame", up=(0, 1, 0))
        P.box((sgn * 0.53 - 0.03, y0, zp - 0.03), (sgn * 0.53 + 0.03, y0 + 0.07, zp + 0.03), "raw_steel", 0.003)
        P.cyl((sgn * 0.53, y0 + 0.07, zp), (0, 1, 0), 0.012, 0.03, "raw_steel", n=16, centred=False)
    P.box((-0.09, y0, ze - 0.03), (0.09, y0 + 0.05, ze + 0.04), "paint_frame", 0.003)
    P.tube((0.0, y0 + 0.02, ze - 0.065), (0, 1, 0), 0.045, 0.022, 0.03, "raw_steel", n=32)
    zx = (ze + zp) / 2 + 0.1
    P.box((-0.34, y0 + 0.005, zx - 0.02), (0.34, y0 + 0.045, zx + 0.02), "paint_frame", 0.003)
    ku.hank(P, (0.47, y0 + 0.018, lo[2] + 0.35), (0, 1, 0), 0.07, 0.012, loops=3, tag="raw_steel", tie="raw_steel")
    out.append(P)
    return out


# Small pieces that stood a little off the truck (Tools/vehicles/rebuild/find_brackets.py wayfarer ...): each
# gets a spacer or a stay to what is nearest, (on the piece, on the truck).
BRACKETS = json.load(open(os.path.join(HERE, "wayfarer_brackets.json")))


def stays(P):
    old = [x["tag"] for x in T.parts[P.id]["surfaces"]]
    tag = next((t for t in ("paint_frame", "black_metal", "raw_steel", "paint") if t in old), old[0])
    for a, b in BRACKETS.get(P.id, []):
        a, b = Vector(a), Vector(b)
        L = (b - a).length
        if L < 1e-4:
            continue
        u = (b - a) / L
        if L < 0.035:
            P.cyl((a + b) / 2, u, 0.008, L + 0.008, tag, n=12)
            continue
        P.cyl((a + b) / 2, u, 0.009, L + 0.008, tag, n=12)
        for (q, d) in ((a, u), (b, -u)):
            P.cyl(q - d * 0.003, d, 0.02, 0.008, tag, n=6, centred=False)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    render = argv[argv.index("--render") + 1] if "--render" in argv else None
    only = kv.only_arg()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []
    parts += build_roof()
    parts += T.pair("sideL", "sideR", build_side)
    parts += T.pair("doorL", "doorR", build_door)
    parts += T.pair("doorRL", "doorRR", build_rear_door)
    parts += build_tailgate()
    parts += build_tail_window()
    parts += T.pair("wingL", "wingR", build_wing)
    parts += T.pair("innerWingL", "innerWingR", build_inner_wing)
    parts += build_lid()
    parts += build_grille()
    parts += T.pair("lampL", "lampR", build_lamp)
    parts += build_scuttle()
    parts += build_screen_frame()
    parts += build_screen()
    parts += build_bumper()
    parts += T.pair("mirrorL", "mirrorR", build_mirror)
    parts += build_shell()
    parts += build_wheels()
    parts += build_upgrades()
    for P in parts:
        add_detail(P)
    objs = {P.id: P.build() for P in parts}
    seats = T.part("fixed")
    build_seats(seats)
    detail_fixed(seats)
    stays(seats)
    so = seats.build()
    so.location = (0, 0, 0)
    objs["fixed"] = kv.join([carry_fixed(), so])
    fs = T.part("fixtures")
    stays(fs)
    fo = fs.build()
    fo.location = (0, 0, 0)
    objs["fixtures"] = kv.join([carry_fixtures(), fo])
    # Every other part (the mechanical parts and the add-ons not modelled anew): the old mesh refined, its
    # round pieces turned truly round and its plates chamfered (kit_refine.py). Nothing moves.
    tally = {}
    for pid, p in T.parts.items():
        if pid in objs or not p.get("file") or (only is not None and pid not in only):
            continue
        if pid.startswith("upg_") and (p["bounds"]["min"][1] >= CUT or pid == "upg_compressor"):
            continue        # stands on or under the roof, or on the seat: wayfarer_roof.py moves it
        P = T.part(pid)
        kf.refine(P, os.path.join(T.old_dir, p["file"]), tally)
        stays(P)
        if P.pieces:
            objs[pid] = P.build()
    if tally:
        print("refined: %s" % tally)
    T.write(objs, only)
    if render:
        T.save_blend(objs, os.path.join(render, "wayfarer_rebuild.blend"))


if __name__ == "__main__":
    main()

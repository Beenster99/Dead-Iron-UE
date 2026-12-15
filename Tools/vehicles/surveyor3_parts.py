"""New parts of the Carrick Surveyor III (15 Dec 2026, the person's list for the Surveyor III, Docs/V3.md), made in
Blender with the rebuild's shapes (Tools/vehicles/rebuild/blender/kit_shapes.py) in her raw industrial style:

  * spareCarrier: an upright carrier on the right-hand side of her bed, behind the bed winch: two box-section
    uprights on foot plates bolted through the deck, braced back to it, a cross beam at hub height with the
    wheel's mounting plate and its four carrier studs, a top rail, and rubber-faced chocks the tyre stands in;
  * lockerDoorL, lockerDoorR: the locker body's two side doors as parts of their own, each on a piano hinge along
    its top, lifting up and out on its own; a shelf in each compartment (the `lockers` body);
  * her bed: chequer plate over the open deck, rubbing strips, stake pockets and lashing rings, added into
    `fixed` (so run Tools/vehicles/surveyor3.py first: it writes `fixed` afresh from main);
  * spareWheel: a whole road wheel (the person: "a fully realistic spare wheel") stood in it, its outer face out,
    its four nuts on the carrier studs: the same mesh as her road wheels (parts/wheel1.glb), the same "swap" as
    her six road wheels, so it goes on any empty hub and any road wheel goes in the carrier
    (Workshop/DITeardownComponent FitPlace, as the Scout's spare: Tools/vehicles/spare_wheel.py).

Both are on her as she comes ("addon": false). Writes parts/<id>.glb, the places in vehicle.json (maker
"surveyor3"), the six road wheels' swap, their allowances in changes.json; then:

    python3 Tools/vehicles/surveyor3.py
    python3.11 Tools/vehicles/surveyor3_parts.py      (Blender's bpy module, as the rebuild scripts)
    python3 Tools/vehicles/rebuild/finish_vehicle.py surveyor
    python3 Tools/vehicles/wear/bake_wear.py surveyor --only shell,fixed,fixtures,spareCarrier,spareWheel,lockers,lockerDoorL,lockerDoorR

Running it again rebuilds the same parts in the same places. (glTF frame: x her left, y up, z forward.)
"""
import json
import math
import os
import shutil
import sys

import bpy  # noqa: F401  (first: it makes bmesh and mathutils importable)

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "rebuild", "blender"))
import kit_vehicle as kv  # noqa: E402
from kit_shapes import Part  # noqa: E402
import surveyor3 as s3  # noqa: E402  (FRONT_OUT)

ROOT = kv.ROOT
KIND = "surveyor"
MAKER = "surveyor3"
ASK = "The person, 15 Dec 2026, for the Surveyor III: "
SURF = {
    "paint_frame": {"tag": "paint_frame", "finish": "paint", "paintable": True, "color": [0.0252, 0.0273, 0.0284], "metallic": 0, "roughness": 0.7},
    "raw_steel": {"tag": "raw_steel", "finish": "cat_raw_steel", "paintable": False, "color": [0.2582, 0.2789, 0.2961], "metallic": 1, "roughness": 0.55},
    "black_metal": {"tag": "black_metal", "finish": "cat_black_metal", "paintable": False, "color": [0.0075, 0.008, 0.0086], "metallic": 0.6, "roughness": 0.6},
    "rubber": {"tag": "rubber", "finish": "cat_rubber", "paintable": False, "color": [0.0137, 0.0144, 0.0152], "metallic": 0, "roughness": 0.9},
}
SWAP = "wheel_surveyor"

DECK = 1.47                 # her bed's top
# The spare: a right-hand road wheel (outer face to her right, -x) stood upright on the right of her bed behind
# the winch, its tyre in the chocks just clear of the deck.
TYRE_R = 0.612
W_X, W_Z = -0.95, -3.20
W_Y = DECK + 0.02 + TYRE_R
DISC_IN = 0.095             # its disc's inner face, inboard of the wheel's middle
STUD_R = 0.141              # the wheel's four studs (vehicle.json wheel bolts)
U_X0, U_X1 = -0.70, -0.64   # the carrier's uprights, inboard of the tyre (its inner wall at x -0.76)
U_DZ = 0.36                 # each side of the wheel's middle


def carrier():
    P = Part("spareCarrier", kv.Vector((U_X1, DECK, W_Z)), ["paint_frame", "black_metal", "raw_steel", "rubber"])
    bolts = []
    top = W_Y + 0.36
    for s in (-1, 1):
        z = W_Z + s * U_DZ
        # Foot plate through the deck, the upright on it (60 mm box), a gusset each way.
        P.box((U_X0 - 0.07, DECK, z - 0.07), (U_X1 + 0.20, DECK + 0.012, z + 0.07), "paint_frame", 0.002)
        for dx in (-0.045, 0.175):
            for dz in (-0.045, 0.045):
                P.bolt((U_X1 + dx, DECK + 0.012, z + dz), (0, 1, 0), "raw_steel", s=0.016, h=0.008)
                bolts.append((U_X1 + dx, DECK, z + dz))
        P.box((U_X0, DECK + 0.012, z - 0.03), (U_X1, top, z + 0.03), "paint_frame", 0.003)
        P.box((U_X0 - 0.004, top, z - 0.034), (U_X1 + 0.004, top + 0.008, z + 0.034), "paint_frame", 0.001)
        P.hull([(U_X1, DECK + 0.012, z - 0.004), (U_X1, DECK + 0.012, z + 0.004), (U_X1 + 0.12, DECK + 0.012, z - 0.004),
                (U_X1 + 0.12, DECK + 0.012, z + 0.004), (U_X1, DECK + 0.13, z - 0.004), (U_X1, DECK + 0.13, z + 0.004)], "paint_frame", 0.0008)
        # A diagonal brace from high on the upright back down to the deck, on its own bolted shoe.
        a = (U_X1, W_Y + 0.12, z)
        b = (U_X1 + 0.42, DECK + 0.03, z)
        P.beam(a, b, 0.04, 0.04, "paint_frame")
        P.box((b[0] - 0.05, DECK, z - 0.05), (b[0] + 0.07, DECK + 0.012, z + 0.05), "paint_frame", 0.002)
        for dx in (-0.025, 0.045):
            P.bolt((b[0] + dx, DECK + 0.012, z), (0, 1, 0), "raw_steel", s=0.014, h=0.007)
            bolts.append((b[0] + dx, DECK, z))
        P.weld((U_X1, DECK + 0.012, z - 0.03), (U_X1, DECK + 0.012, z + 0.03), "paint_frame")
        # The chocks the tyre stands in: angle cradles with rubber faces, either side of its foot.
        zc = W_Z + s * 0.30
        yc = W_Y - math.sqrt(TYRE_R ** 2 - 0.30 ** 2)          # the tyre's face there
        P.hull([(W_X - 0.20, DECK, zc - s * 0.07), (W_X + 0.20, DECK, zc - s * 0.07), (W_X - 0.20, DECK, zc + s * 0.06),
                (W_X + 0.20, DECK, zc + s * 0.06), (W_X - 0.20, yc - 0.012, zc + s * 0.06), (W_X + 0.20, yc - 0.012, zc + s * 0.06),
                (W_X - 0.20, DECK + 0.02, zc - s * 0.07), (W_X + 0.20, DECK + 0.02, zc - s * 0.07)], "paint_frame", 0.002)
        P.hull([(W_X - 0.19, DECK + 0.02, zc - s * 0.06), (W_X + 0.19, DECK + 0.02, zc - s * 0.06),
                (W_X - 0.19, yc - 0.012, zc + s * 0.05), (W_X + 0.19, yc - 0.012, zc + s * 0.05),
                (W_X - 0.19, DECK + 0.034, zc - s * 0.06), (W_X + 0.19, DECK + 0.034, zc - s * 0.06),
                (W_X - 0.19, yc + 0.002, zc + s * 0.05), (W_X + 0.19, yc + 0.002, zc + s * 0.05)], "rubber", 0.002)
        for dx in (-0.15, 0.15):
            P.bolt((W_X + dx, DECK + 0.004, zc + s * 0.085), (0, 1, 0), "raw_steel", s=0.012, h=0.006, washer=False)
    # Rubber pad under the tyre's foot.
    P.box((W_X - 0.18, DECK, W_Z - 0.12), (W_X + 0.18, DECK + 0.018, W_Z + 0.12), "rubber", 0.003)
    # Top rail and the cross beam at hub height.
    P.box((U_X0, top - 0.06, W_Z - U_DZ - 0.03), (U_X1, top, W_Z + U_DZ + 0.03), "paint_frame", 0.003)
    P.box((U_X0, W_Y - 0.05, W_Z - U_DZ - 0.03), (U_X1, W_Y + 0.05, W_Z + U_DZ + 0.03), "paint_frame", 0.003)
    for y in (top - 0.06, W_Y - 0.05, W_Y + 0.05):
        P.weld((U_X0, y, W_Z - U_DZ + 0.03), (U_X0, y, W_Z + U_DZ - 0.03), "paint_frame", n=(-1, 0, 0))
    # The mounting plate on the beam's outer face, and four square spigots out to the wheel's disc (between its
    # hub barrel and its rim well), each with a carrier stud through the disc where the wheel's nut runs on.
    x_disc = W_X + DISC_IN
    P.box((U_X0 - 0.014, W_Y - 0.25, W_Z - 0.25), (U_X0, W_Y + 0.25, W_Z + 0.25), "paint_frame", 0.002)
    for i in range(4):
        t = math.pi / 4 + i * math.pi / 2
        cy, cz = W_Y + 0.215 * math.sin(t), W_Z + 0.215 * math.cos(t)
        P.box((x_disc + 0.004, cy - 0.022, cz - 0.022), (U_X0 - 0.014, cy + 0.022, cz + 0.022), "paint_frame", 0.002)
        P.weld((U_X0 - 0.014, cy - 0.022, cz), (U_X0 - 0.014, cy + 0.022, cz), "paint_frame", n=(-1, 0, 0))
        P.rivet((U_X0 - 0.014, cy + 0.12 * math.sin(t), cz + 0.12 * math.cos(t)), (-1, 0, 0), "paint_frame", r=0.008, h=0.004)
    for i in range(4):
        t = i * math.pi / 2
        P.cyl((x_disc - 0.035, W_Y + STUD_R * math.sin(t), W_Z + STUD_R * math.cos(t)), (1, 0, 0), 0.008, 0.07, "raw_steel", n=10)
    # A stencilled-style tag plate on the top rail.
    P.box((U_X0 - 0.003, top - 0.05, W_Z - 0.10), (U_X0, top - 0.01, W_Z + 0.10), "raw_steel", 0.0008)
    for dz in (-0.085, 0.085):
        P.rivet((U_X0 - 0.003, top - 0.03, W_Z + dz), (-1, 0, 0), "raw_steel", r=0.004, h=0.002)
    return P, bolts


# ---------------------------------------------------------------------------------------------------------
# Side lockers (the person: "The side lockers should be functional, allowing the user to open them
# independently, put stuff in and to close them"). Her locker body behind the cab has two compartments, one each
# side of its centre divider; Dead Iron drew their doors as flat plates in `fixtures` (taken off there by
# Tools/vehicles/surveyor3.py). Each is now a door of its own, hung on a piano hinge along its top and lifting
# up and out, and each compartment has a shelf.
# ---------------------------------------------------------------------------------------------------------
L_Y0, L_Y1 = 1.472, 2.26        # the opening's frame (Tools/vehicles/rebuild/blender/surveyor.py build_lockers)
L_Z0, L_Z1 = -1.51, -0.40
L_FRAME = 0.03
HINGE_Y, HINGE_X = 2.262, 1.168
SHELF_Y = 1.88


def locker_door(s):
    pid = "lockerDoorL" if s > 0 else "lockerDoorR"
    zc = (L_Z0 + L_Z1) / 2
    P = Part(pid, kv.Vector((s * HINGE_X, HINGE_Y, zc)), ["paint", "black_metal", "raw_steel", "rubber"])

    def X(a, b):
        return (min(s * a, s * b), max(s * a, s * b))
    # Skin over the opening's frame, its edges folded back, two pressed ribs across it, rivets round it.
    x0, x1 = X(1.147, 1.153)
    P.box((x0, L_Y0 + 0.016, L_Z0 + 0.005), (x1, HINGE_Y - 0.012, L_Z1 - 0.005), "paint", 0.0015)
    for (ya, yb, za, zb) in ((L_Y0 + 0.016, L_Y0 + 0.022, L_Z0 + 0.005, L_Z1 - 0.005),
                             (HINGE_Y - 0.018, HINGE_Y - 0.012, L_Z0 + 0.005, L_Z1 - 0.005),
                             (L_Y0 + 0.016, HINGE_Y - 0.012, L_Z0 + 0.005, L_Z0 + 0.011),
                             (L_Y0 + 0.016, HINGE_Y - 0.012, L_Z1 - 0.011, L_Z1 - 0.005)):
        a, b = X(1.147, 1.162)
        P.box((a, ya, za), (b, yb, zb), "paint", 0.001)
    for y in (1.70, 2.02):
        xo = s * 1.153
        P.hull([(xo, y + dy, z) for dy in (-0.028, 0.028) for z in (L_Z0 + 0.06, L_Z1 - 0.06)]
               + [(xo + s * 0.006, y + dy, z) for dy in (-0.016, 0.016) for z in (L_Z0 + 0.075, L_Z1 - 0.075)], "paint", 0.001)
    P.rivets((s * 1.153, L_Y0 + 0.034, L_Z0 + 0.03), (s * 1.153, L_Y0 + 0.034, L_Z1 - 0.03), 0.085, (s, 0, 0), "paint", r=0.0036)
    P.rivets((s * 1.162, HINGE_Y - 0.03, L_Z0 + 0.03), (s * 1.162, HINGE_Y - 0.03, L_Z1 - 0.03), 0.085, (s, 0, 0), "paint", r=0.0036)
    # A box-section frame on its inside that sits in the opening, and the rubber seal it closes on.
    a, b = X(1.122, 1.147)
    frame_in = L_FRAME + 0.006
    for (ya, yb, za, zb) in ((L_Y0 + frame_in, L_Y0 + frame_in + 0.025, L_Z0 + frame_in, L_Z1 - frame_in),
                             (L_Y1 - frame_in - 0.025, L_Y1 - frame_in, L_Z0 + frame_in, L_Z1 - frame_in),
                             (L_Y0 + frame_in, L_Y1 - frame_in, L_Z0 + frame_in, L_Z0 + frame_in + 0.025),
                             (L_Y0 + frame_in, L_Y1 - frame_in, L_Z1 - frame_in - 0.025, L_Z1 - frame_in),
                             (1.70 - 0.012, 1.70 + 0.012, L_Z0 + frame_in, L_Z1 - frame_in)):
        P.box((a, ya, za), (b, yb, zb), "paint", 0.0015)
    a, b = X(1.145, 1.147)
    for (ya, yb, za, zb) in ((L_Y0 + 0.004, L_Y0 + 0.024, L_Z0 + 0.006, L_Z1 - 0.006),
                             (L_Y1 - 0.024, L_Y1 - 0.004, L_Z0 + 0.006, L_Z1 - 0.006),
                             (L_Y0 + 0.024, L_Y1 - 0.024, L_Z0 + 0.006, L_Z0 + 0.026),
                             (L_Y0 + 0.024, L_Y1 - 0.024, L_Z1 - 0.026, L_Z1 - 0.006)):
        P.box((a, ya, za), (b, yb, zb), "rubber", 0.001)
    # The piano hinge along its top: its leaf on the door, knuckles round the pin (the body's leaf is the frame's).
    a, b = X(1.159, 1.163)
    P.box((a, HINGE_Y - 0.04, L_Z0 + 0.02), (b, HINGE_Y - 0.004, L_Z1 - 0.02), "black_metal", 0.0008)
    n = 14
    w = (L_Z1 - L_Z0 - 0.04) / n
    for k in range(0, n, 2):
        za = L_Z0 + 0.02 + k * w
        P.cyl((s * HINGE_X, HINGE_Y, za + w / 2), (0, 0, 1), 0.0075, w - 0.002, "black_metal", n=12)
    P.cyl((s * HINGE_X, HINGE_Y, zc), (0, 0, 1), 0.0035, L_Z1 - L_Z0 - 0.03, "raw_steel", n=8)
    # The lock: a recessed dish low in the middle with a T handle, two stay brackets on its inside.
    xs = s * 1.162
    P.box((min(xs, s * 1.152), 1.545, zc - 0.07), (max(xs, s * 1.152), 1.615, zc + 0.07), "raw_steel", 0.001)
    P.cyl((xs + s * 0.004, 1.58, zc), (s, 0, 0), 0.016, 0.008, "raw_steel", n=14)
    P.box((min(xs + s * 0.008, xs + s * 0.022), 1.574, zc - 0.045), (max(xs + s * 0.008, xs + s * 0.022), 1.586, zc + 0.045), "raw_steel", 0.002)
    for dz in (-0.055, 0.055):
        P.rivet((xs, 1.58, zc + dz), (s, 0, 0), "raw_steel", r=0.004, h=0.002)
    P.box((min(s * 1.06, s * 1.147), 1.575, zc - 0.012), (max(s * 1.06, s * 1.147), 1.587, zc + 0.012), "black_metal", 0.001)
    for z in (L_Z0 + 0.12, L_Z1 - 0.12):
        P.box((min(s * 1.09, s * 1.147), 2.12, z - 0.012), (max(s * 1.09, s * 1.147), 2.16, z + 0.012), "black_metal", 0.001)
    return P


def locker_body():
    """The rebuild's locker body (blender/surveyor.py build_lockers) with a shelf in each compartment on angle
    rails, and a drip rail over each door."""
    import surveyor as sv  # noqa: E402  (the Surveyor's rebuild script: its locker body)
    P = sv.build_lockers()[0]
    for s in (1, -1):
        x0, x1 = sorted((s * 0.08, s * 1.12))
        P.box((x0, SHELF_Y - 0.012, L_Z0 + 0.012), (x1, SHELF_Y, L_Z1 - 0.012), "paint", 0.0015)
        P.box((x0, SHELF_Y, L_Z1 - 0.06), (x1, SHELF_Y + 0.03, L_Z1 - 0.054), "paint", 0.001)   # its back lip
        for (za, zb) in ((L_Z0 + 0.001, L_Z0 + 0.012), (L_Z1 - 0.012, L_Z1 - 0.001)):
            P.box((x0, SHELF_Y - 0.04, za), (x1, SHELF_Y - 0.012, zb), "paint", 0.0008)
        a, b = sorted((s * 1.146, s * 1.172))
        P.box((a, 2.268, L_Z0 - 0.02), (b, 2.276, L_Z1 + 0.02), "paint", 0.001)                  # drip rail
    return P


# ---------------------------------------------------------------------------------------------------------
# Her bed (the person: "The model could do with an improvement to details and materials"): chequer plate over
# the open deck behind the locker body, a steel rubbing strip along each edge, stake pockets on the sides and
# flush lashing rings. Added into `fixed` (Dead Iron's flat deck is in it), after Tools/vehicles/surveyor3.py.
# ---------------------------------------------------------------------------------------------------------
DECK_Z0, DECK_Z1 = -3.98, -1.60       # the open deck behind the locker body
DECK_X = 1.15


def deck_detail():
    P = Part("deckDetail", kv.Vector((0, 0, 0)), ["paint", "paint_frame", "black_metal", "raw_steel"])
    keep_out = [(-0.50, 0.50, -2.45, -1.62),             # the bed winch's base
                (-1.15, -0.10, -3.68, -2.72),            # the spare wheel's carrier, chocks and braces
                (0.85, 1.15, -2.30, -1.60)]              # the bracket on the locker body's back
    nx, nz = 23, 25
    for i in range(nx):
        for j in range(nz):
            x = -1.067 + i * 0.097
            z = DECK_Z0 + 0.06 + j * 0.097 + (0.048 if i % 2 else 0.0)
            if z > DECK_Z1 - 0.04 or any(a <= x <= b and c <= z <= d for a, b, c, d in keep_out):
                continue
            d = (0.022, 0.006) if (i + j) % 2 == 0 else (0.006, 0.022)
            P.hull([(x + sx * d[0], DECK, z + sz * d[1]) for sx in (-1, 1) for sz in (-1, 1)]
                   + [(x + sx * d[0] * 0.7, DECK + 0.0035, z + sz * d[1] * 0.7) for sx in (-1, 1) for sz in (-1, 1)], "paint", 0.0)
    for s in (1, -1):
        # Rubbing strip: a steel angle along the deck's edge, bolted down every half metre.
        a, b = sorted((s * (DECK_X - 0.035), s * DECK_X))
        P.box((a, DECK, DECK_Z0), (b, DECK + 0.02, DECK_Z1 + 0.02), "paint_frame", 0.002)
        a, b = sorted((s * DECK_X, s * (DECK_X + 0.006)))
        P.box((a, DECK - 0.07, DECK_Z0), (b, DECK + 0.02, DECK_Z1 + 0.02), "paint_frame", 0.0015)
        z = DECK_Z0 + 0.15
        while z < DECK_Z1:
            P.bolt((s * (DECK_X - 0.018), DECK + 0.02, z), (0, 1, 0), "raw_steel", s=0.012, h=0.006, washer=False, stud=0)
            z += 0.5
        # Stake pockets on her sides: pressed U sections welded on under the rubbing strip.
        for z in (-1.85, -2.65, -3.45):
            xo = s * (DECK_X + 0.006)
            for (za, zb) in ((z - 0.045, z - 0.037), (z + 0.037, z + 0.045)):
                a, b = sorted((xo, xo + s * 0.05))
                P.box((a, DECK - 0.13, za), (b, DECK + 0.015, zb), "paint_frame", 0.001)
            a, b = sorted((xo + s * 0.042, xo + s * 0.05))
            P.box((a, DECK - 0.13, z - 0.045), (b, DECK + 0.015, z + 0.045), "paint_frame", 0.001)
            P.weld((xo, DECK - 0.13, z - 0.045), (xo, DECK - 0.13, z + 0.045), "paint_frame", n=(0, -1, 0))
        # Flush lashing rings: a dished cup plate with its ring lying in it.
        for z in ((-2.15, -2.95, -3.75) if s > 0 else (-1.85, -3.85)):
            x = s * 0.95
            P.box((x - 0.05, DECK, z - 0.04), (x + 0.05, DECK + 0.006, z + 0.04), "paint_frame", 0.001)
            P.tube((x, DECK + 0.009, z), (0, 1, 0), 0.032, 0.024, 0.007, "black_metal", n=16)
            P.box((x - 0.012, DECK + 0.006, z - 0.03), (x + 0.012, DECK + 0.016, z - 0.018), "black_metal", 0.001)
            for dx in (-0.035, 0.035):
                P.bolt((x + dx, DECK + 0.006, z + 0.025), (0, 1, 0), "raw_steel", s=0.01, h=0.004, washer=False, stud=0)
    return P


def add_to_fixed(P, T, pid="fixed"):
    """Export P as a glb with the rebuild's finish, then append it into parts/<pid>.glb (P built about that
    part's pivot)."""
    import surveyor3 as s3  # noqa: E402  (Tools/vehicles/surveyor3.py)
    from baked_parts import read, write_raw  # noqa: E402
    ob = P.build()
    tmp = os.path.join(ROOT, "build", "surveyor3")
    os.makedirs(tmp, exist_ok=True)
    ob.location = (0, 0, 0)
    kv.finish_mesh(ob, T.colours(pid))
    path = kv.export(ob, P.id, tmp)
    fixed = os.path.join(ROOT, "Data", "Vehicles", KIND, "parts", pid + ".glb")
    g, b = read(fixed)
    g2, b2 = read(path)
    write_raw(fixed, *s3.append_glb(g, b, g2, b2))
    os.unlink(path)


def winch_step(piv):
    """A chequer step plate over the front winch, between the bumper and the grille, on two uprights off the
    bumper's back and two legs down to the frame horns: up from the bumper, onto it, onto the bonnet (as
    the climb's steps go: reach_test). The lever stands clear of it on the left."""
    P = Part("winchStep", kv.Vector(piv), ["paint"])
    y0, y1, za, zb = 1.322, 1.33, 3.15, 3.585
    P.box((-0.30, y0, za), (0.30, y1, zb), "paint", 0.001)
    for s in (1, -1):
        a, b = sorted((s * 0.30, s * 0.29))
        P.box((a, y0 - 0.03, za), (b, y1, zb), "paint", 0.001)            # its folded edges
        P.box((min(s * 0.255, s * 0.285), 1.04, 3.572), (max(s * 0.255, s * 0.285), y0, 3.584), "paint", 0.001)
        P.beam((s * 0.285, y0 - 0.01, 3.165), (s * 0.40, 1.06, 3.165), 0.03, 0.03, "paint")
        P.box((min(s * 0.37, s * 0.43), 1.06, 3.14), (max(s * 0.37, s * 0.43), 1.068, 3.19), "paint", 0.001)
    P.box((-0.30, y0 - 0.03, za), (0.30, y1, za + 0.01), "paint", 0.001)
    for i in range(7):
        for k in range(5):
            x = -0.255 + i * 0.085
            z = za + 0.04 + k * 0.085 + (0.04 if i % 2 else 0.0)
            if z > zb - 0.03:
                continue
            P.hull([(x + dx, y1, z + dz) for (dx, dz) in ((-0.02, 0.0), (0.02, 0.0), (0.0, -0.006), (0.0, 0.006))]
                   + [(x, y1 + 0.002, z)], "paint", 0.0)
    return P


# Dead Iron's places (z, design frame) of the bumper and the front upgrades fitted at her "front" point.
FRONT_PLACES = {"bumper": 3.38, **{u: 3.42 for u in ("upg_oilCooler", "upg_winchUprated", "upg_winchHeavy",
                "upg_winchElectric", "upg_ropeSynthetic", "upg_cableLong", "upg_bullbar", "upg_spotLamps",
                "upg_floodLamps")}}


# ---------------------------------------------------------------------------------------------------------
# Her hydraulic jib (standard on the III, the person's card 15 Dec 2026; "There needs to be an UP and DOWN for
# the crane"): Dead Iron's plain boxes remade as a boxed post on a slewing ring at her tail, a box boom pinned
# in a clevis at its top with two telescopic stages and a sheave head, and the luffing ram from the post's back
# to lugs under the boom. Its crane numbers stay (slew axis, pin height, reach, stages, travel), so the hook
# hangs where it did at rest; the luff block is the Drover's (PR 640, DITruckCrane: luff, ram, rod).
# ---------------------------------------------------------------------------------------------------------
JIB = "upg_surveyorJib"
J_AX = (0.0, -5.3)                  # the slewing axis (x, z)
J_PIVOT = (0.0, 0.6477, -5.3)       # the part's (and the column's) pivot
J_PIN = (0.0, 4.1697, -5.3)         # the boom's foot pin (and the boom's, stages' and head's pivot)
J_RING = 0.86                       # the slewing ring's top
J_POST = 0.30                       # the post's section
J_BOOM = (0.22, 0.28)               # the boom's section (wide, deep)
J_BOOM_Z = (-5.18, -6.88)           # the boom from its foot past the pin to its mouth
J_ST1 = (0.19, 0.245, -5.24, -6.90)
J_ST2 = (0.16, 0.21, -5.28, -6.92)
RAM_BASE = (0.0, 2.95, -5.50)       # the ram's pin on lugs at the post's back
RAM_BOOM = (0.0, 3.96, -6.15)       # its rod's pin on lugs under the boom
RAM_LEN, ROD_LEN = 0.97, 0.97
LUFF = (-8.0, 45.0)                 # degrees from as drawn (level): down, up
LUFF_RATE = 5.0


def jib_parts():
    import mathutils as mu
    x0, z0 = J_AX
    tags = ["paint_frame", "raw_steel", "black_metal", "rubber"]
    out = {}
    # The base: two channels back from her tail crossmember to under the post, a deck plate across them with
    # its eight bolts (the part's four fixing bolts at its corners), a pedestal and the ring's outer race.
    B = Part(JIB, kv.Vector(J_PIVOT), tags)
    for s in (1, -1):
        xa, xb = sorted((s * 0.26, s * 0.34))
        B.box((xa, 0.634, -5.65), (xb, 0.79, -4.14), "paint_frame", 0.003)
        B.box((min(s * 0.24, s * 0.35), 0.634, -4.20), (max(s * 0.24, s * 0.35), 0.80, -4.14), "paint_frame", 0.002)
    B.box((-0.35, 0.79, -5.65), (0.35, 0.802, -4.95), "paint_frame", 0.002)
    for bx in (-0.29, 0.29):
        for bz in (-0.29, 0.29):
            B.bolt((bx, 0.802, z0 + bz), (0, 1, 0), "raw_steel", s=0.02, h=0.01)
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        B.bolt((0.21 * math.cos(a), 0.802, z0 + 0.21 * math.sin(a)), (0, 1, 0), "raw_steel", s=0.014, h=0.007)
    B.cyl((x0, 0.802, z0), (0, 1, 0), 0.19, 0.03, "paint_frame", n=32, centred=False)
    B.cyl((x0, 0.832, z0), (0, 1, 0), 0.205, 0.016, "black_metal", n=40, centred=False)
    for s in (1, -1):                                   # gussets from the channels up to the pedestal
        B.hull([(s * 0.30 + dx, 0.79, z) for dx in (-0.005, 0.005) for z in (z0 - 0.30, z0 + 0.30)]
               + [(s * 0.30 + dx, 0.79, z0) for dx in (-0.005, 0.005)], "paint_frame", 0.0)
    out[JIB] = B
    # The column: ring's inner race and slew gear, the boxed post with a weld seam at each corner, gussets at its
    # foot, a cap, the clevis cheeks round the pin, the ram's lugs at its back, a step ladder and its hoses.
    C = Part(JIB + "_column", kv.Vector(J_PIVOT), tags)
    C.cyl((x0, 0.848, z0), (0, 1, 0), 0.185, 0.03, "raw_steel", n=40, centred=False)
    for k in range(36):
        a = 2 * math.pi * k / 36
        C.box((0.18 * math.cos(a) - 0.008, 0.85, z0 + 0.18 * math.sin(a) - 0.008),
              (0.18 * math.cos(a) + 0.008, 0.875, z0 + 0.18 * math.sin(a) + 0.008), "raw_steel", 0.0)
    C.box((-0.20, 0.878, z0 - 0.20), (0.20, 0.90, z0 + 0.20), "paint_frame", 0.002)
    h = J_POST / 2
    C.box((-h, 0.90, z0 - h), (h, 3.92, z0 + h), "paint_frame", 0.004)
    for sx in (-1, 1):                                   # its corner seams (plain beads: 3 m of ripples is too many)
        for sz in (-1, 1):
            C.box((sx * h - 0.004, 0.90, z0 + sz * h - 0.004), (sx * h + 0.004, 3.92, z0 + sz * h + 0.004), "paint_frame", 0.002)
    for (dx, dz) in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        C.hull([(dx * h + dz * w, 0.90, z0 + dz * h + dx * w) for w in (-0.006, 0.006)]
               + [(dx * (h + 0.12) + dz * w, 0.90, z0 + dz * (h + 0.12) + dx * w) for w in (-0.006, 0.006)]
               + [(dx * h + dz * w, 1.25, z0 + dz * h + dx * w) for w in (-0.006, 0.006)], "paint_frame", 0.0)
    C.box((-h - 0.01, 3.92, z0 - h - 0.01), (h + 0.01, 3.94, z0 + h + 0.01), "paint_frame", 0.002)
    bw = J_BOOM[0] / 2
    for s in (1, -1):
        xa, xb = sorted((s * (bw + 0.006), s * (bw + 0.026)))
        C.prism([(z0 - h, 3.92), (z0 + h, 3.92), (z0 + 0.10, J_PIN[1] + 0.02), (z0, J_PIN[1] + 0.10),
                 (z0 - 0.10, J_PIN[1] + 0.02)], "x", xa, xb, "paint_frame", 0.002, convex=True)
        C.cyl((s * (bw + 0.036), J_PIN[1], J_PIN[2]), (1, 0, 0), 0.055, 0.02, "paint_frame", n=24)
        C.bolt((s * (bw + 0.046), J_PIN[1], J_PIN[2]), (s, 0, 0), "raw_steel", s=0.022, h=0.012)
    C.cyl(J_PIN, (1, 0, 0), 0.035, J_BOOM[0] + 0.10, "raw_steel", n=16)
    for s in (1, -1):                                    # the ram's lugs on its back
        C.box((min(s * 0.035, s * 0.055), RAM_BASE[1] - 0.07, z0 - h - 0.11), (max(s * 0.035, s * 0.055), RAM_BASE[1] + 0.07, z0 - h), "paint_frame", 0.002)
        C.cyl((s * 0.045, RAM_BASE[1], RAM_BASE[2]), (1, 0, 0), 0.04, 0.02, "paint_frame", n=20)
    C.cyl(RAM_BASE, (1, 0, 0), 0.02, 0.13, "raw_steel", n=12)
    for y in [1.20 + 0.30 * k for k in range(9)]:       # rungs up its right side
        for dz in (-0.12, 0.12):
            C.box((-h - 0.07, y - 0.008, z0 + dz - 0.008), (-h, y + 0.008, z0 + dz + 0.008), "raw_steel", 0.0)
        C.beam((-h - 0.07, y, z0 - 0.12), (-h - 0.07, y, z0 + 0.12), 0.022, 0.022, "raw_steel")
    for dx in (0.05, 0.09):                             # the ram's two hoses down its back to the ring
        C.beam((dx, 0.92, z0 - h - 0.02), (dx, RAM_BASE[1] - 0.10, z0 - h - 0.02), 0.016, 0.016, "rubber", bevel=0.004)
        for y in (1.4, 2.0, 2.6):
            C.box((dx - 0.014, y - 0.01, z0 - h - 0.03), (dx + 0.014, y + 0.01, z0 - h), "raw_steel", 0.0)
    out[JIB + "_column"] = C
    # The boom: a box with seams along its bottom, a foot boss on the pin, lugs for the ram under it, wear pads
    # in its mouth, a stencilled load plate.
    def boxsect(P, w, d, za, zb, wall_tag="paint_frame"):
        yc = J_PIN[1]
        P.box((-w / 2, yc - d / 2, zb), (w / 2, yc + d / 2, za), wall_tag, 0.003)
        for s in (1, -1):
            P.box((s * w / 2 - 0.004, yc - d / 2 - 0.004, zb), (s * w / 2 + 0.004, yc - d / 2 + 0.004, za), wall_tag, 0.002)
    D = Part(JIB + "_boom", kv.Vector(J_PIN), tags)
    bw, bd = J_BOOM
    boxsect(D, bw, bd, J_BOOM_Z[0], J_BOOM_Z[1])
    D.cyl(J_PIN, (1, 0, 0), 0.07, bw + 0.008, "paint_frame", n=28)
    D.box((-bw / 2 - 0.01, J_PIN[1] - bd / 2 - 0.01, J_BOOM_Z[1]), (bw / 2 + 0.01, J_PIN[1] + bd / 2 + 0.01, J_BOOM_Z[1] + 0.06), "paint_frame", 0.003)
    for s in (1, -1):
        D.box((min(s * 0.035, s * 0.055), RAM_BOOM[1] - 0.04, RAM_BOOM[2] - 0.08), (max(s * 0.035, s * 0.055), J_PIN[1] - bd / 2, RAM_BOOM[2] + 0.08), "paint_frame", 0.002)
        D.cyl((s * 0.045, RAM_BOOM[1], RAM_BOOM[2]), (1, 0, 0), 0.035, 0.02, "paint_frame", n=20)
        D.box((min(s * (bw / 2 - 0.012), s * (bw / 2 - 0.002)), J_PIN[1] - 0.06, J_BOOM_Z[1] + 0.005), (max(s * (bw / 2 - 0.012), s * (bw / 2 - 0.002)), J_PIN[1] + 0.06, J_BOOM_Z[1] + 0.05), "black_metal", 0.0)
    D.cyl(RAM_BOOM, (1, 0, 0), 0.018, 0.12, "raw_steel", n=12)
    D.box((bw / 2, J_PIN[1] - 0.06, -5.70), (bw / 2 + 0.002, J_PIN[1] + 0.06, -5.98), "black_metal", 0.0)
    for z in (-5.72, -5.96):
        for y in (J_PIN[1] - 0.045, J_PIN[1] + 0.045):
            D.rivet((bw / 2 + 0.002, y, z), (1, 0, 0), "raw_steel")
    out[JIB + "_boom"] = D
    for (name, (w, d, za, zb)) in (("stage1", J_ST1), ("stage2", J_ST2)):
        S = Part(JIB + "_" + name, kv.Vector(J_PIN), tags)
        boxsect(S, w, d, za, zb, "paint_frame" if name == "stage1" else "raw_steel")
        S.box((-w / 2 - 0.008, J_PIN[1] - d / 2 - 0.008, zb), (w / 2 + 0.008, J_PIN[1] + d / 2 + 0.008, zb + 0.04), "paint_frame", 0.002)
        S.cyl((0, J_PIN[1] + d / 2 + 0.008, zb + 0.10), (0, 1, 0), 0.012, 0.016, "raw_steel", n=10)   # its locking pin
        out[JIB + "_" + name] = S
    # The head: side plates round a grooved sheave and its pin, a rope guard, the rope's lead down to the hook.
    Hd = Part(JIB + "_head", kv.Vector(J_PIN), tags)
    zc, yc = -7.01, 4.04
    for s in (1, -1):
        xa, xb = sorted((s * 0.07, s * 0.085))
        Hd.box((xa, 3.96, -7.10), (xb, 4.34, -6.924), "paint_frame", 0.003)
        Hd.bolt((s * 0.085, yc, zc), (s, 0, 0), "raw_steel", s=0.018, h=0.01)
    Hd.box((-0.085, 4.30, -7.10), (0.085, 4.34, -6.924), "paint_frame", 0.003)
    Hd.cyl((0, yc, zc), (1, 0, 0), 0.075, 0.05, "raw_steel", n=32)
    Hd.tube((0, yc, zc), (1, 0, 0), 0.075, 0.062, 0.03, "black_metal", n=32)
    Hd.cyl((0, yc, zc), (1, 0, 0), 0.016, 0.19, "raw_steel", n=12)
    Hd.box((-0.06, 3.97, -7.12), (0.06, 3.985, -6.98), "paint_frame", 0.0)
    Hd.cyl((0, 3.94, -7.075), (0, 1, 0), 0.008, 0.06, "raw_steel", n=10)
    out[JIB + "_head"] = Hd
    # The ram: a barrel from its foot pin with a gland at its mouth and a hose union; the chromed rod with its eye.
    base, pin = mu.Vector(RAM_BASE), mu.Vector(RAM_BOOM)
    d = (pin - base).normalized()
    R = Part(JIB + "_ram", base, tags)
    R.cyl(base, (1, 0, 0), 0.04, 0.05, "paint_frame", n=20)
    R.cyl(base + d * 0.03, d, 0.062, RAM_LEN - 0.03, "paint_frame", n=28, centred=False)
    R.cyl(base + d * (RAM_LEN - 0.05), d, 0.07, 0.05, "black_metal", n=28, centred=False)
    R.cyl(base + d * 0.12, (1, 0, 0), 0.016, 0.18, "raw_steel", n=10)
    R.cyl(base + d * (RAM_LEN - 0.10) + mu.Vector((0.07, 0, 0)), (1, 0, 0), 0.016, 0.03, "raw_steel", n=10)
    out[JIB + "_ram"] = R
    Rd = Part(JIB + "_rod", pin, tags)
    Rd.cyl(pin, (1, 0, 0), 0.035, 0.05, "raw_steel", n=20)
    Rd.cyl(pin - d * 0.03, -d, 0.035, ROD_LEN - 0.03, "raw_steel", n=24, centred=False)
    Rd.cyl(pin - d * 0.05, -d, 0.05, 0.03, "rubber", n=20, centred=False)
    out[JIB + "_rod"] = Rd
    return out


def jib_entry(by, made):
    """Her jib's vehicle.json entry: the ram and rod among its moving meshes, the luff in its crane block,
    triangles counted from what was written."""
    e = by[JIB]
    movers = {m["name"]: m for m in e["moving"]}
    surf = [SURF[t] for t in ("paint_frame", "raw_steel", "black_metal", "rubber")]
    for name, piv in (("ram", RAM_BASE), ("rod", RAM_BOOM)):
        movers[name] = {"name": name, "mesh": JIB + "_" + name, "file": "parts/%s_%s.glb" % (JIB, name), "triangles": 0,
                        "pivot": list(piv), "pivotUE": [round(piv[2] * 100, 2), round(-piv[0] * 100, 2), round(piv[1] * 100, 2)]}
    for m in movers.values():
        m["surfaces"] = surf
    e["moving"] = list(movers.values())
    e["surfaces"] = surf
    e["crane"]["luff"] = {"pin": list(J_PIN), "min": LUFF[0], "max": LUFF[1], "rate": LUFF_RATE, "rest": 0.0,
                          "ramBase": list(RAM_BASE), "ramBoom": list(RAM_BOOM)}


def jib_triangles(vdir, e):
    import struct
    for m in e["moving"]:
        with open(os.path.join(vdir, m["file"]), "rb") as fh:
            data = fh.read()
        n = struct.unpack("<I", data[12:16])[0]
        g = json.loads(data[20:20 + n])
        m["triangles"] = sum(g["accessors"][p["indices"]]["count"] // 3 for p in g["meshes"][0]["primitives"])


def entry(pid, label, piv, bolts, mass, tags, on, extra=None):
    piv = [round(c, 4) for c in piv]
    e = {"id": pid, "group": "part", "label": label, "file": "parts/%s.glb" % pid, "triangles": 0,
         "pivot": piv, "pivotUE": [round(piv[2] * 100, 4), round(-piv[0] * 100, 4), round(piv[1] * 100, 4)],
         "bounds": {"min": piv, "max": piv}, "surfaces": [SURF[t] for t in tags if t in SURF] if tags else None,
         "fixing": "bolts", "drawn": "body", "mass": mass, "grip": [0, 0, 0],
         "bolts": [[round(b[0] - piv[0], 4), round(b[1] - piv[1], 4), round(b[2] - piv[2], 4)] for b in bolts],
         "on": on, "under": [], "open": False, "addon": False, "maker": MAKER}
    e.update(extra or {})
    return e


def allow(changes):
    """changes: [(part, fields, why)] replacing any this script wrote before."""
    path = os.path.join(ROOT, "Data", "Vehicles", KIND, "changes.json")
    ch = json.load(open(path))
    ch["allow"] = [a for a in ch.get("allow", []) if not a.get("why", "").startswith(ASK)]
    for pid, fields, why in changes:
        ch["allow"].append({"part": pid, "fields": fields, "why": ASK + why})
    with open(path, "w") as f:
        f.write(json.dumps(ch, indent=1) + "\n")


WHY_JIB = ("\"There needs to be an UP and DOWN for the crane\". Her jib (standard on the III) remade: a boxed post on a "
           "slewing ring, a box boom pinned at its top with two stages and a sheave head, and a luffing ram.")
WHY_FRONT = ("\"The front winch needs the cable reel to be mounted in front of the grill not clipped through it\". "
             "The bumper goes %.2f m out on lengthened frame horns, with its fairlead, tow eyes and the front upgrades; "
             "the winch sits between it and the grille." % s3.FRONT_OUT)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    vdir = os.path.join(ROOT, "Data", "Vehicles", KIND)
    path = os.path.join(vdir, "vehicle.json")
    v = json.load(open(path))
    parts = [p for p in v["parts"] if p.get("maker") != MAKER]
    by = {p["id"]: p for p in parts}
    # The bumper and what is fitted ahead of it go out with it on its lengthened frame horns (surveyor3.py
    # FRONT_OUT: the front winch sits between it and the grille now). Set from Dead Iron's places, so a rerun
    # doesn't move them twice.
    for pid, z0 in FRONT_PLACES.items():
        e = by[pid]
        e["pivot"][2] = round(z0 + s3.FRONT_OUT, 4)
        e["pivotUE"] = [round(e["pivot"][2] * 100, 2), round(-e["pivot"][0] * 100, 2), round(e["pivot"][1] * 100, 2)]
    wheels = ["wheel%d" % i for i in range(6)]
    for w in wheels:
        by[w]["swap"] = SWAP
    cP, cBolts = carrier()
    road = by["wheel1"]
    spare = entry("spareWheel", "Spare wheel", (W_X, W_Y, W_Z), [], road["mass"], None, ["spareCarrier"],
                  {"swap": SWAP})
    spare["surfaces"] = road["surfaces"]
    spare["bolts"] = road["bolts"]                 # (its four nuts on the carrier studs, as on a hub)
    made = [entry("spareCarrier", "Spare wheel carrier", cP.pivot, cBolts, 38, ["paint_frame", "black_metal", "raw_steel", "rubber"], []),
            spare]
    for side, s_ in (("L", 1), ("R", -1)):
        piv = (s_ * HINGE_X, HINGE_Y, (L_Z0 + L_Z1) / 2)
        hb = [(s_ * 1.16, HINGE_Y - 0.02, z) for z in (L_Z0 + 0.12, (L_Z0 + L_Z1) / 2, L_Z1 - 0.12)]
        made.append(entry("lockerDoor" + side, "Locker door, %s" % ("left" if s_ > 0 else "right"), piv, hb, 14,
                          ["paint", "black_metal", "raw_steel", "rubber"], ["lockers"],
                          {"drawn": "door", "side": "left" if s_ > 0 else "right",
                           "grip": [round(s_ * 0.012, 4), round(1.58 - HINGE_Y, 4), 0.0],
                           "hinge": {"axis": [0, 0, 1], "openDeg": 95 * s_}}))
    surf = {p["id"]: p for p in parts}["lockers"]["surfaces"]
    paint = next(x for x in surf if x["tag"] == "paint")
    for e in made[-2:]:
        e["surfaces"] = [paint if t == "paint" else SURF[t] for t in ("paint", "black_metal", "raw_steel", "rubber")]
    jib_entry(by, None)
    # (After her running gear's own parts, before her vehicle upgrades.)
    at = next((i for i, p in enumerate(parts) if "upgrade" in p), len(parts))
    parts[at:at] = made
    v["parts"] = parts
    with open(path, "w") as fh:
        json.dump(v, fh, indent=1)
        fh.write("\n")
    why_spare = ("\"Can we mount a fully realistic spare wheel to it somewhere\". A whole road wheel stood in a bolted "
                 "carrier on the right of her bed; it and the six road wheels go in one another's places.")
    allow([("spareCarrier", ["added"], why_spare), ("spareWheel", ["added"], why_spare)]
          + [(w, ["swap"], why_spare) for w in wheels]
          + [("_truck", ["upgradeAllowanceKg"], why_spare + " What she may carry in upgrades is counted afresh.")]
          + [("lockerDoor" + x, ["added"], "\"The side lockers should be functional, allowing the user to open them "
              "independently, put stuff in and to close them\". Each side's door is a part of its own on a piano hinge "
              "along its top (Dead Iron drew them as plates in fixtures).") for x in "LR"]
          + [(pid, ["pivot", "pivotUE", "bounds", "outline"], WHY_FRONT) for pid in FRONT_PLACES]
          + [("fixed", ["bounds", "outline"], WHY_FRONT), ("_truck", ["points", "outline"], WHY_FRONT)]
          + [(JIB, ["bounds", "outline", "surfaces", "tags", "crane", "moving"], WHY_JIB)]
          + [("bumper", ["bounds", "outline"], WHY_FRONT + " A chequer step plate over the winch (one Jump from in front onto the bonnet).")]
          + [("fixtures", ["tags", "surfaces"], "Its paint (the empty tool clamps and old locker door plates) is gone.")]
          + [("lockers", ["bounds", "outline"], "lockers: a shelf in each compartment and a drip rail over each door.")])
    T = kv.Truck(KIND)
    T.write({"spareCarrier": cP.build()})
    doors = {}
    for side, s_ in (("L", 1), ("R", -1)):
        D = locker_door(s_)
        doors["lockerDoor" + side] = D
    lk = locker_body()
    T = kv.Truck(KIND)
    T.write(dict({pid: D.build() for pid, D in doors.items()}, lockers=lk.build()))
    add_to_fixed(deck_detail(), T)
    add_to_fixed(winch_step(by["bumper"]["pivot"]), kv.Truck(KIND), "bumper")
    T = kv.Truck(KIND)
    jp = jib_parts()
    for pid in jp:          # (its moving meshes aren't parts: their colours are the jib's)
        T.parts.setdefault(pid, {"surfaces": [SURF[t] for t in ("paint_frame", "raw_steel", "black_metal", "rubber")]})
    T.write({pid: P.build() for pid, P in jp.items()})
    v = json.load(open(path))
    jib_triangles(vdir, next(p for p in v["parts"] if p["id"] == JIB))
    # Each touched part's surfaces are just the tags its mesh has (new_truck_test).
    from baked_parts import read  # noqa: E402
    for p in v["parts"]:
        if p["id"] in ("fixtures", "spareCarrier", JIB, "bumper", "lockers"):
            g, _ = read(os.path.join(vdir, p["file"]))
            have = {g["materials"][q["material"]]["name"] for q in g["meshes"][0]["primitives"]}
            p["surfaces"] = [s for s in p["surfaces"] if s["tag"] in have]
    with open(path, "w") as fh:
        json.dump(v, fh, indent=1)
        fh.write("\n")
    # The spare is her road wheel's own mesh (its frame is the wheel's: its middle, outer face to her right).
    shutil.copyfile(os.path.join(vdir, "parts", "wheel1.glb"), os.path.join(vdir, "parts", "spareWheel.glb"))


if __name__ == "__main__":
    main()

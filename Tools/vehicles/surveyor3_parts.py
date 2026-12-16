"""New parts of the Carrick Surveyor III (15 Dec 2026, the person's list for the Surveyor III, Docs/V3.md), made in
Blender with the rebuild's shapes (Tools/vehicles/rebuild/blender/kit_shapes.py) in her raw industrial style:

  * spareCarrier: a flat carrier on the locker body's roof (16 Dec 2026: off her bed, where the A-frame gantry's
    legs sweep as it tilts): a base plate bolted to the roof with four spigots up to the wheel's disc and its
    four carrier studs, and rubber-topped bearers under the tyre;
  * lockerDoorL, lockerDoorR: the locker body's two side doors as parts of their own, each on a piano hinge along
    its top, lifting up and out on its own; a shelf in each compartment (the `lockers` body);
  * her bed: chequer plate over the open deck, rubbing strips, stake pockets and lashing rings, added into
    `fixed` (so run Tools/vehicles/surveyor3.py first: it writes `fixed` afresh from main);
  * spareWheel: a whole road wheel (the person: "a fully realistic spare wheel") lying in it, its outer face up,
    its four nuts on the carrier studs: her road wheels' mesh (parts/wheel1.glb) turned flat, the same "swap" as
    her six road wheels, so it goes on any empty hub and any road wheel goes in the carrier
    (Workshop/DITeardownComponent FitPlace, as the Scout's spare: Tools/vehicles/spare_wheel.py);
  * her A-frame gantry tilting on its foot hinges (16 Dec 2026): hinge cheeks and pins on its brackets and its
    remote's holster (into `fixed`), bosses and the head's cross pin (into gantry_boom, which surveyor3.py
    writes), the stays and rope as movers, and the crane block on `fixed`.

Both are on her as she comes ("addon": false). Writes parts/<id>.glb, the places in vehicle.json (maker
"surveyor3"), the six road wheels' swap, their allowances in changes.json; then:

    python3 Tools/vehicles/surveyor3.py
    python3.11 Tools/vehicles/surveyor3_parts.py      (Blender's bpy module, as the rebuild scripts)
    python3 Tools/vehicles/rebuild/finish_vehicle.py surveyor
    python3 Tools/vehicles/wear/bake_wear.py surveyor --only shell,fixed,fixtures,bumper,spareCarrier,spareWheel,lockers,lockerDoorL,lockerDoorR,gantry_boom,gantry_ram,gantry_rod,gantry_ram2,gantry_rod2,gantry_ram3,gantry_rod3

Running it again rebuilds the same parts in the same places. (glTF frame: x her left, y up, z forward.)
"""
import json
import math
import os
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
# The spare: a road wheel lying flat on the locker body's roof behind the cab, its outer face up (16 Dec 2026:
# it stood upright on the right of her bed, where the A-frame gantry's right leg sweeps now it tilts). Its disc
# sits on four spigots off a base plate bolted to the roof, its four nuts on the carrier's studs; rubber-topped
# bearers under the tyre either side.
TYRE_R = 0.612
ROOF = 2.32                 # the locker body's roof
W_X, W_Z = 0.0, -0.955      # over the roof's middle (x clear of the back stays' lugs, z its length)
HALF_W = 0.19               # the wheel's half width (wheel1.glb: x +-0.19 about its middle)
W_Y = ROOF + 0.072 + HALF_W
DISC_IN = 0.095             # its disc's inner (lower) face, under the wheel's middle
STUD_R = 0.141              # the wheel's four studs (vehicle.json wheel bolts)
# The road wheel (outer face -x) turned to lie flat (outer face +y): (x, y, z) -> (y, -x, z).
FLAT = ((0, 1, 0), (-1, 0, 0), (0, 0, 1))


def flat(v):
    return [round(sum(FLAT[i][j] * v[j] for j in range(3)), 4) for i in range(3)]


def carrier():
    P = Part("spareCarrier", kv.Vector((W_X, ROOF, W_Z)), ["paint_frame", "black_metal", "raw_steel", "rubber"])
    bolts = []
    disc = W_Y - DISC_IN
    # The base plate on the roof, bolted at its corners, with a cross of stiffeners under the spigots.
    P.box((W_X - 0.25, ROOF, W_Z - 0.25), (W_X + 0.25, ROOF + 0.012, W_Z + 0.25), "paint_frame", 0.002)
    for dx in (-0.21, 0.21):
        for dz in (-0.21, 0.21):
            P.bolt((W_X + dx, ROOF + 0.012, W_Z + dz), (0, 1, 0), "raw_steel", s=0.016, h=0.008)
            bolts.append((W_X + dx, ROOF, W_Z + dz))
    for k in range(2):
        a = math.pi / 4 + k * math.pi / 2
        c, s = 0.215 * math.cos(a), 0.215 * math.sin(a)
        P.beam((W_X - c, ROOF + 0.032, W_Z - s), (W_X + c, ROOF + 0.032, W_Z + s), 0.04, 0.04, "paint_frame")
    # Four square spigots up to the wheel's disc (between its hub barrel and its rim well), each welded to the
    # plate, and the four studs up through the disc where the wheel's nuts run on.
    for i in range(4):
        a = math.pi / 4 + i * math.pi / 2
        cx, cz = W_X + 0.215 * math.cos(a), W_Z + 0.215 * math.sin(a)
        P.box((cx - 0.022, ROOF + 0.012, cz - 0.022), (cx + 0.022, disc - 0.004, cz + 0.022), "paint_frame", 0.002)
        P.weld((cx - 0.022, ROOF + 0.012, cz), (cx + 0.022, ROOF + 0.012, cz), "paint_frame", n=(0, 1, 0))
    for i in range(4):
        a = i * math.pi / 2
        P.cyl((W_X + STUD_R * math.cos(a), disc + 0.035, W_Z + STUD_R * math.sin(a)), (0, 1, 0), 0.008, 0.07, "raw_steel", n=10)
    # Bearers across the roof under the tyre, front and back, rubber-topped, each on bolted feet.
    for s in (-1, 1):
        z = W_Z + s * 0.46
        P.box((W_X - 0.42, ROOF, z - 0.03), (W_X + 0.42, ROOF + 0.060, z + 0.03), "paint_frame", 0.003)
        P.box((W_X - 0.40, ROOF + 0.060, z - 0.026), (W_X + 0.40, ROOF + 0.072, z + 0.026), "rubber", 0.002)
        for dx in (-0.38, 0.38):
            P.box((W_X + dx - 0.04, ROOF, z - 0.05), (W_X + dx + 0.04, ROOF + 0.008, z + 0.05), "paint_frame", 0.001)
            P.bolt((W_X + dx, ROOF + 0.008, z + s * 0.038), (0, 1, 0), "raw_steel", s=0.012, h=0.006, washer=False)
            bolts.append((W_X + dx, ROOF, z + s * 0.038))
    # A stencilled-style tag plate on the base plate's edge.
    P.box((W_X - 0.10, ROOF + 0.004, W_Z + 0.25), (W_X + 0.10, ROOF + 0.010, W_Z + 0.253), "raw_steel", 0.0005)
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
                (0.82, 1.08, -2.84, -2.56),              # the A-frame gantry's foot brackets and hinges
                (-1.08, -0.82, -2.84, -2.56),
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
# Her A-frame gantry (16 Dec 2026, the person: "the original design for the rear mounted crane was good for the
# surveyor ... All we needed to do with the previous crane design was to allow the gantry to pivot about the
# hinge and go up and down, everything else was fine"). Dead Iron's legs, braces and head sheave are one moving
# mesh (gantry_boom, Tools/vehicles/surveyor3.py) turning about the pin through its foot brackets; its two back
# stays are telescopic tubes and its winch rope runs from the bed winch's drum up over the sheave, each a pair of
# movers that turn and run out as it tilts (DITruckCrane luff, its `more` pairs). Its own crane on `fixed` (as the
# Drover's on its fixtures): the hook hangs off the back of the sheave; UP/DOWN on the remote tilt it.
# ---------------------------------------------------------------------------------------------------------
GANTRY = "gantry"
G_PIN = s3.GANTRY_PIN               # its foot pin (and the crane's pivot)
G_HEAD = (0.0, 3.72, -4.55)         # where the legs, stays and sheave meet
G_SHEAVE_R = 0.124
G_FEET_X = 0.93                     # the legs' feet in their brackets
# Each stay from its lug on the locker body's back to the head's cross pin; the rope from the drum to the top of
# the sheave. (Pairs: "ram"/"rod" the left stay, "ram2"/"rod2" the right, "ram3"/"rod3" the rope.)
G_PAIRS = [((0.905, 2.312, -1.452), (0.065, 3.72, -4.55)),
           ((-0.905, 2.312, -1.452), (-0.065, 3.72, -4.55)),
           ((0.0, 1.905, -2.045), (0.0, 3.844, -4.55))]
STAY_OUT, STAY_IN = 2.40, 2.30      # the stays' outer and inner tubes (3.0 to 4.0 m between their eyes)
ROPE_OUT, ROPE_IN = 2.0, 2.0        # (2.8 to 3.5 m from the drum to the sheave)
G_LUFF = (-30.0, 25.0)              # degrees from as drawn: down (out over the tail), up (toward upright)
G_RATE = 4.0
G_REMOTE = (0.70, 1.80, -1.60)      # its remote in a holster on the locker body's back, left of the bed winch
G_REMOTE_YAW = 180.0                # (its buttons facing back, Unreal yaw)
G_SURF = ("paint_frame", "raw_steel", "black_metal")


def _unit(a, b):
    d = [b[i] - a[i] for i in range(3)]
    n = math.sqrt(sum(x * x for x in d))
    return [x / n for x in d]


def gantry_extras():
    """Onto gantry_boom (about its pin): a boss round the pin on each foot, the head's cross pin for the stays'
    eyes, and cheek plates either side of the sheave."""
    P = Part("gantry_boom", kv.Vector(G_PIN), ["paint_frame", "raw_steel"])
    for s in (1, -1):
        P.cyl((s * G_FEET_X, G_PIN[1], G_PIN[2]), (1, 0, 0), 0.046, 0.078, "paint_frame", n=24)
        xa, xb = sorted((s * 0.040, s * 0.052))
        P.box((xa, G_HEAD[1] - 0.10, G_HEAD[2] - 0.10), (xb, G_HEAD[1] + 0.07, G_HEAD[2] + 0.08), "paint_frame", 0.002)
        P.bolt((s * 0.088, G_HEAD[1], G_HEAD[2]), (s, 0, 0), "raw_steel", s=0.018, h=0.01)
    P.cyl(G_HEAD, (1, 0, 0), 0.018, 0.18, "raw_steel", n=12)
    return P


def gantry_hinges():
    """Onto fixed: cheek plates on each foot bracket and the hinge pin through them, nuts on its ends."""
    P = Part("gantryHinges", kv.Vector((0, 0, 0)), ["paint_frame", "raw_steel"])
    for s in (1, -1):
        for x in (0.851, 1.049):
            xa, xb = sorted((s * (x - 0.006), s * (x + 0.006)))
            P.hull([(xa, DECK + 0.1, G_PIN[2] - 0.10), (xb, DECK + 0.1, G_PIN[2] - 0.10), (xa, DECK + 0.1, G_PIN[2] + 0.10),
                    (xb, DECK + 0.1, G_PIN[2] + 0.10), (xa, G_PIN[1] + 0.07, G_PIN[2] - 0.05), (xb, G_PIN[1] + 0.07, G_PIN[2] - 0.05),
                    (xa, G_PIN[1] + 0.07, G_PIN[2] + 0.05), (xb, G_PIN[1] + 0.07, G_PIN[2] + 0.05)], "paint_frame", 0.002)
        P.cyl((s * 0.95, G_PIN[1], G_PIN[2]), (1, 0, 0), 0.022, 0.25, "raw_steel", n=14)
        for x in (0.830, 1.070):
            P.bolt((s * x, G_PIN[1], G_PIN[2]), (s if x > 1 else -s, 0, 0), "raw_steel", s=0.022, h=0.012)
    # Its remote's holster on the locker body's back.
    x, y, z = G_REMOTE
    P.box((x - 0.06, y - 0.17, -1.555), (x + 0.06, y + 0.12, -1.565), "paint_frame", 0.001)
    P.box((x - 0.055, y - 0.15, -1.645), (x + 0.055, y - 0.13, -1.565), "paint_frame", 0.001)
    for s in (1, -1):
        P.box((x + s * 0.055 - 0.004, y - 0.15, -1.645), (x + s * 0.055 + 0.004, y + 0.02, -1.565), "paint_frame", 0.001)
    for dy in (-0.12, 0.08):
        P.bolt((x, y + dy, -1.565), (0, 0, -1), "raw_steel", s=0.010, h=0.005, washer=False)
    return P


def gantry_movers():
    """The stays' outer tubes from their lugs (rams) and inner tubes from the head (rods); the rope's two
    lengths, from the drum and from the sheave."""
    out = {}
    for k, (base, pin) in enumerate(G_PAIRS):
        sfx = "" if k == 0 else str(k + 1)
        d = _unit(base, pin)
        nd = [-x for x in d]
        R = Part("%s_ram%s" % (GANTRY, sfx), kv.Vector(base), list(G_SURF))
        Rd = Part("%s_rod%s" % (GANTRY, sfx), kv.Vector(pin), list(G_SURF))
        if k < 2:
            R.cyl(base, (1, 0, 0), 0.028, 0.05, "paint_frame", n=16)                    # its eye on the lug's pin
            R.cyl(base, d, 0.032, STAY_OUT, "paint_frame", n=16, centred=False)
            mouth = [base[i] + d[i] * (STAY_OUT - 0.05) for i in range(3)]
            R.cyl(mouth, d, 0.04, 0.05, "black_metal", n=16, centred=False)             # its clamp collar
            R.bolt([mouth[i] + d[i] * 0.025 for i in range(3)], (0, 1, 0), "raw_steel", s=0.012, h=0.006, washer=False)
            Rd.cyl(pin, (1, 0, 0), 0.03, 0.026, "paint_frame", n=16)                     # its eye on the cross pin
            Rd.cyl(pin, nd, 0.024, STAY_IN, "paint_frame", n=14, centred=False)
        else:
            R.cyl(base, d, 0.0085, ROPE_OUT, "black_metal", n=10, centred=False)
            Rd.cyl(pin, nd, 0.008, ROPE_IN, "black_metal", n=10, centred=False)
        out[R.id] = R
        out[Rd.id] = Rd
    return out


def gantry_entry(by, fixed_surf, shell_surf):
    """`fixed`'s moving meshes and its crane block (vehicle.json)."""
    e = by["fixed"]

    def ue(v):
        return [round(v[2] * 100, 2), round(-v[0] * 100, 2), round(v[1] * 100, 2)]
    paint = next(x for x in shell_surf if x["tag"] == "paint")
    sheave = next(x for x in fixed_surf if x["tag"] == "paint_engine")
    movers = [{"name": "boom", "mesh": GANTRY + "_boom", "file": "parts/%s_boom.glb" % GANTRY, "triangles": 0,
               "pivot": list(G_PIN), "pivotUE": ue(G_PIN), "surfaces": [paint, sheave, SURF["paint_frame"], SURF["raw_steel"]]}]
    for k, (base, pin) in enumerate(G_PAIRS):
        sfx = "" if k == 0 else str(k + 1)
        for name, at in (("ram" + sfx, base), ("rod" + sfx, pin)):
            movers.append({"name": name, "mesh": "%s_%s" % (GANTRY, name), "file": "parts/%s_%s.glb" % (GANTRY, name),
                           "triangles": 0, "pivot": list(at), "pivotUE": ue(at),
                           "surfaces": [SURF[t] for t in G_SURF] if k < 2 else [SURF["black_metal"]]})
    e["moving"] = movers
    lift = round(G_HEAD[1] - G_PIN[1], 4)
    reach = round(G_PIN[2] - (G_HEAD[2] - G_SHEAVE_R), 4)        # (the falls off the back of the sheave)
    e["crane"] = {"pivot": list(G_PIN), "pinHeight": lift, "drop": 0.02, "reach": [reach, reach], "travel": 0.0,
                  "post": lift, "pitch": 0.0, "modelOut": False,
                  "own": {"label": "A-frame gantry", "slew": 0, "stow": 0, "stages": 1, "momentKgm": 4000,
                          "maxKg": 2000, "noLegs": 0.6, "rigs": True},
                  "note": "Dead Iron's A-frame gantry, tilting on its foot hinges (16 Dec 2026)",
                  "luff": {"pin": list(G_PIN), "min": G_LUFF[0], "max": G_LUFF[1], "rate": G_RATE, "rest": 0.0,
                           "ramBase": list(G_PAIRS[0][0]), "ramBoom": list(G_PAIRS[0][1]),
                           "more": [[list(b), list(p)] for b, p in G_PAIRS[1:]]},
                  "remote": {"at": list(G_REMOTE), "yaw": G_REMOTE_YAW}}


def mover_triangles(vdir, e):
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


WHY_GANTRY = ("16 Dec 2026: \"the original design for the rear mounted crane was good ... allow the gantry to pivot "
              "about the hinge and go up and down\". Dead Iron's A-frame gantry tilts on its foot hinges (its own crane on "
              "fixed, luffing; its stays and rope move with it).")
WHY_FRONT = ("\"The front winch needs the cable reel to be mounted in front of the grill not clipped through it\". "
             "The bumper goes %.2f m out on lengthened frame horns, with its fairlead, tow eyes and the front upgrades; "
             "the winch sits between it and the grille." % s3.FRONT_OUT)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    vdir = os.path.join(ROOT, "Data", "Vehicles", KIND)
    path = os.path.join(vdir, "vehicle.json")
    v = json.load(open(path))
    # (The hydraulic jib is gone from the game: the person, 16 Dec 2026, "REMOVE THE HYDRAULIC JIB".)
    parts = [p for p in v["parts"] if p.get("maker") != MAKER and p["id"] != "upg_surveyorJib"]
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
                  {"swap": SWAP, "boltOut": [0, 1, 0]})
    spare["surfaces"] = road["surfaces"]
    spare["bolts"] = [flat(b) for b in road["bolts"]]   # (its four nuts on the carrier studs, as on a hub; face up)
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
    gantry_entry(by, by["fixed"]["surfaces"], by["shell"]["surfaces"])
    # (After her running gear's own parts, before her vehicle upgrades.)
    at = next((i for i, p in enumerate(parts) if "upgrade" in p), len(parts))
    parts[at:at] = made
    v["parts"] = parts
    with open(path, "w") as fh:
        json.dump(v, fh, indent=1)
        fh.write("\n")
    why_spare = ("\"Can we mount a fully realistic spare wheel to it somewhere\". A whole road wheel lying flat in a "
                 "bolted carrier on the locker body's roof (clear of the A-frame gantry as it tilts); it and the six road "
                 "wheels go in one another's places.")
    allow([("spareCarrier", ["added"], why_spare), ("spareWheel", ["added"], why_spare)]
          + [(w, ["swap"], why_spare) for w in wheels]
          + [("_truck", ["upgradeAllowanceKg"], why_spare + " What she may carry in upgrades is counted afresh.")]
          + [("lockerDoor" + x, ["added"], "\"The side lockers should be functional, allowing the user to open them "
              "independently, put stuff in and to close them\". Each side's door is a part of its own on a piano hinge "
              "along its top (Dead Iron drew them as plates in fixtures).") for x in "LR"]
          + [(pid, ["pivot", "pivotUE", "bounds", "outline"], WHY_FRONT) for pid in FRONT_PLACES]
          + [("fixed", ["bounds", "outline"], WHY_FRONT), ("_truck", ["points", "outline"], WHY_FRONT)]
          + [("fixed", ["moving", "crane", "tags", "surfaces"], WHY_GANTRY)]
          + [("upg_surveyorJib", ["gone"], "16 Dec 2026: \"REMOVE THE HYDRAULIC JIB\". The hydraulic jib upgrade is "
              "gone from the game (its A-frame gantry is its crane).")]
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
    add_to_fixed(gantry_hinges(), kv.Truck(KIND))
    T = kv.Truck(KIND)
    T.parts.setdefault("gantry_boom", {"surfaces": [SURF["paint_frame"], SURF["raw_steel"]]})
    add_to_fixed(gantry_extras(), T, "gantry_boom")
    T = kv.Truck(KIND)
    gm = gantry_movers()
    for pid in gm:          # (its moving meshes aren't parts: their colours are its own)
        T.parts.setdefault(pid, {"surfaces": [SURF[t] for t in G_SURF]})
    T.write({pid: P.build() for pid, P in gm.items()})
    v = json.load(open(path))
    mover_triangles(vdir, next(p for p in v["parts"] if p["id"] == "fixed"))
    # Each touched part's surfaces are just the tags its mesh has (new_truck_test).
    from baked_parts import read  # noqa: E402
    for p in v["parts"]:
        if p["id"] in ("fixtures", "spareCarrier", "bumper", "lockers"):
            g, _ = read(os.path.join(vdir, p["file"]))
            have = {g["materials"][q["material"]]["name"] for q in g["meshes"][0]["primitives"]}
            p["surfaces"] = [s for s in p["surfaces"] if s["tag"] in have]
    with open(path, "w") as fh:
        json.dump(v, fh, indent=1)
        fh.write("\n")
    # The spare is her road wheel's own mesh turned to lie flat, its outer face up (about its middle).
    flat_wheel(os.path.join(vdir, "parts", "wheel1.glb"), os.path.join(vdir, "parts", "spareWheel.glb"))


def flat_wheel(src, dst):
    import numpy as np
    from baked_parts import read, write_raw, accessor  # noqa: E402
    g, b = read(src)
    R = np.array(FLAT, dtype=np.float64)
    done = set()
    for prim in g["meshes"][0]["primitives"]:
        for k in ("POSITION", "NORMAL", "TANGENT"):
            ai = prim["attributes"].get(k)
            if ai is None or ai in done:
                continue
            done.add(ai)
            a = g["accessors"][ai]
            arr = accessor(g, b, ai).astype(np.float64)
            arr[:, :3] = arr[:, :3] @ R.T
            v = g["bufferViews"][a["bufferView"]]
            assert a.get("componentType") == 5126 and v.get("byteStride") in (None, 4 * arr.shape[1]), k
            off = v.get("byteOffset", 0) + a.get("byteOffset", 0)
            b[off:off + arr.nbytes // 2] = arr.astype(np.float32).tobytes()
            if "min" in a:
                a["min"] = [float(x) for x in arr.min(axis=0)]
                a["max"] = [float(x) for x in arr.max(axis=0)]
    write_raw(dst, g, b)


if __name__ == "__main__":
    main()

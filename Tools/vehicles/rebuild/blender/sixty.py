"""The Cromarty Sixty rebuilt in Blender (stage B3 of the vehicle rebuild; Docs/VehicleRebuild.md).

A sixty-tonne drawbar low trailer (Docs/Haul.md): a flat steel deck 1.15 m up on two I-beams and channel
crossmembers, a steering front axle on a turntable and drawbar, a two-axle bogie on leaf springs, a headboard
and deck winch at its head and two ramps stood up at its tail. Every part is made here from script, to the
place, pivot and outline of the part it replaces (Data/Vehicles/sixty/vehicle.json), in the raw industrial
style: flat plate, folded sheet, I, box and channel section, hard chamfered edges, weld seams, bolts and
rivets; round only where the real thing is round (tyres, rims, drums, eyes, pins, ropes).

It also makes the Sixty's six twin wheels. Dead Iron drew none for it (it rolled on nothing you could see:
Tools/workshop/wheel_nuts.py NO_WHEELS); `wheel<n>` are made here at the sim's wheels (vehicle.json `wheels`,
radius 0.5) and added to the truck by Tools/vehicles/rebuild/sixty_wheels.py, today's look too.

    python3 Tools/vehicles/rebuild/blender/sixty.py [--render DIR] [--only id,id]
    python3 Tools/vehicles/rebuild/sixty_wheels.py        (wheels into Data/Vehicles/sixty, the lock)
    python3 Tools/vehicles/rebuild/finish_vehicle.py sixty
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind sixty
"""
import math
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_vehicle as kv  # noqa: E402
from kit_shapes import Part  # noqa: E402

T = kv.Truck("sixty")
ROOT = kv.ROOT
# Surfaces the rebuilt frame and fixtures add (lenses, black steel, rubber hoses); the same list is in
# Tools/vehicles/rebuild/sixty_wheels.py, which writes them into today's vehicle.json.
EXTRA_TAGS = {"fixed": ["black_metal", "lamp_amber", "lamp_lens", "lamp_red"], "fixtures": ["black_metal", "rubber"]}
for _pid, _tags in EXTRA_TAGS.items():
    _have = {x["tag"] for x in T.parts[_pid]["surfaces"]}
    T.parts[_pid]["surfaces"] = T.parts[_pid]["surfaces"] + [{"tag": t} for t in _tags if t not in _have]

# The six twin wheels: the sim's wheel places (vehicle.json `wheels`), hubs at the axles' height.
WHEEL_Z = (3.6, 3.6, -2.9, -2.9, -4.1, -4.1)
WHEEL_X = 1.2
HUB_Y = 0.5
WHEEL_TAGS = ["paint_trim", "raw_steel", "rubber"]
WHEEL_COLOURS = {"paint_trim": [0.4342, 0.0232, 0.0144], "raw_steel": [0.2582, 0.2789, 0.2961], "rubber": [0.0137, 0.0144, 0.0152]}

DECK = 1.15          # deck top
SPRING_EYE = 0.487   # spring eyes' centres either side of the spring's pivot (along z)
EYE_Y = 0.86         # their height


def weld(P, a, b, tag, w=0.007, h=0.003, n=(0, 1, 0)):
    """A weld bead: the kit's rippled bead on short seams; on a long seam (over 0.3 m) a continuous bead with
    a ripple every 20 mm, one solid per ripple (the kit's packs one every few mm: millions of triangles
    along a 10 m deck)."""
    a, b = Vector(a), Vector(b)
    L = (b - a).length
    if L <= 0.3:
        return P.weld(a, b, tag, w=w, h=h, n=n)
    d = (b - a).normalized()
    nn = Vector(n)
    nn = (nn - d * nn.dot(d)).normalized()
    side = d.cross(nn).normalized()
    step = 0.02
    k = max(1, int(L / step))
    for i in range(k):
        c0 = a + d * (L * i / k)
        c1 = a + d * (L * (i + 1) / k)
        pts = []
        for (c, hh) in ((c0, h * 0.82), (c0 + (c1 - c0) * 0.35, h), (c1, h * 0.82)):
            for j in range(4):
                t = math.pi * j / 3
                pts.append(c + side * math.cos(t) * w / 2 + nn * math.sin(t) * hh)
        P.hull(pts, tag, 0.0)


def part(pid):
    if pid.startswith("wheel") and pid not in T.parts:
        i = int(pid[5:])
        return Part(pid, [WHEEL_X if i % 2 == 0 else -WHEEL_X, HUB_Y, WHEEL_Z[i]], WHEEL_TAGS)
    return T.part(pid)


def cyl_x(P, x0, x1, y, z, r, tag, n=16, bevel=0.001):
    P.cyl(((x0 + x1) / 2, y, z), (1, 0, 0), r, abs(x1 - x0), tag, n=n, bevel=bevel)


def tube_x(P, x0, x1, y, z, ro, ri, tag, n=16):
    P.tube(((x0 + x1) / 2, y, z), (1, 0, 0), ro, ri, abs(x1 - x0), tag, n=n)


def channel_x(P, x0, x1, y0, y1, zc, depth, t, tag, open_to=1):
    """A C-channel running across the truck (along x): web square to z at zc, flanges along z, opening to
    +z (open_to=1) or -z."""
    zw0, zw1 = (zc - depth / 2, zc - depth / 2 + t) if open_to > 0 else (zc + depth / 2 - t, zc + depth / 2)
    P.box((x0, y0, zw0), (x1, y1, zw1), tag)
    P.box((x0, y1 - t, zc - depth / 2), (x1, y1, zc + depth / 2), tag)
    P.box((x0, y0, zc - depth / 2), (x1, y0 + t, zc + depth / 2), tag)


# ---------------------------------------------------------------------------------------------------------
# Wheels: 315/80 R22.5-ish twins on red steel disc wheels (Dead Iron's paint_trim red), ten studs and nuts, a
# hub barrel out from the axle's hub face to the discs. Round because tyres and rims are round; the tread is
# four ribs and notched shoulder blocks, as a trailer tyre's is.
# ---------------------------------------------------------------------------------------------------------
TYRE_R, BEAD_R, TYRE_W = 0.5, 0.286, 0.315
TN = 112   # segments round a tyre or rim: round to the eye at arm's length


def tyre(P, xc, s):
    """One tyre about the x axis, centred at x = xc; s: +1 its outer face to +x."""
    c = Vector((xc, HUB_Y, P.pivot.z))
    hw = TYRE_W / 2
    carcass = [(BEAD_R, -hw + 0.02), (0.30, -hw + 0.004), (0.36, -hw), (0.43, -hw + 0.002), (0.462, -hw + 0.012),
               (0.478, -hw + 0.03), (0.484, -hw + 0.05), (0.484, hw - 0.05), (0.478, hw - 0.03), (0.462, hw - 0.012),
               (0.43, hw - 0.002), (0.36, hw), (0.30, hw - 0.004), (BEAD_R, hw - 0.02)]
    P.sweep_ring(c, (1, 0, 0), carcass, "rubber", n=TN)
    # Rim protector rib and a low lettering band on each wall.
    for side in (-1, 1):
        P.sweep_ring(c, (1, 0, 0), [(0.306, side * (hw - 0.002)), (0.318, side * (hw + 0.006)), (0.326, side * (hw + 0.006)), (0.33, side * (hw - 0.002))][::side], "rubber", n=TN)
        P.sweep_ring(c, (1, 0, 0), [(0.385, side * hw), (0.388, side * (hw + 0.003)), (0.41, side * (hw + 0.003)), (0.413, side * (hw + 0.0005))][::side], "rubber", n=TN)
    # Four circumferential ribs (grooves between them down to the carcass).
    for a0, a1 in ((-0.118, -0.066), (-0.054, -0.006), (0.006, 0.054), (0.066, 0.118)):
        P.sweep_ring(c, (1, 0, 0), [(0.483, a0), (0.4985, a0 + 0.003), (0.4985, a1 - 0.003), (0.483, a1)], "rubber", n=TN)
    # Shoulder blocks with notches between, both shoulders.
    n = 64
    for i in range(n):
        t0 = 2 * math.pi * (i + 0.12) / n
        t1 = 2 * math.pi * (i + 0.78) / n
        for side in (-1, 1):
            pts = []
            for t in (t0, t1):
                d = Vector((0, math.sin(t), math.cos(t)))
                for (r, a) in ((0.476, side * (hw - 0.03)), (0.4985, side * (hw - 0.035)), (0.4985, side * 0.126), (0.483, side * 0.124), (0.47, side * (hw - 0.012))):
                    pts.append(c + d * r + Vector((a, 0, 0)))
            P.hull(pts, "rubber", 0.0)
    # Sidewall moulding: the size and maker's lettering as low raised blocks in two arcs, both walls.
    for side in (-1, 1):
        for arc in (0.0, math.pi):
            for k in range(22):
                t = arc + 0.9 * (k / 21.0 - 0.5)
                if k in (7, 14):
                    continue
                d = Vector((0, math.sin(t), math.cos(t)))
                e = Vector((0, math.cos(t), -math.sin(t)))
                h = 0.016 if k % 3 else 0.022
                pts = []
                for (r, w) in ((0.392, -0.0045), (0.392, 0.0045), (0.392 + h, -0.0045), (0.392 + h, 0.0045)):
                    for a in (side * (hw + 0.0025), side * (hw + 0.0045)):
                        pts.append(c + d * r + e * w + Vector((a, 0, 0)))
                P.hull(pts, "rubber", 0.0)
    return c


def rim(P, xc, xdisc, s):
    """A steel disc wheel: its barrel under the tyre centred at xc, its flanged disc at xdisc (the dual's
    mounting face), dished across between them; six hand holes in the disc."""
    c = Vector((xc, HUB_Y, P.pivot.z))
    hw = 0.118
    # Barrel and flanges (round).
    P.sweep_ring(c, (1, 0, 0), [(0.262, -hw), (0.270, -hw - 0.006), (0.298, -hw - 0.010), (0.300, -hw - 0.002), (BEAD_R + 0.002, -hw + 0.012),
                                (0.272, -0.04), (0.272, 0.04), (BEAD_R + 0.002, hw - 0.012), (0.300, hw + 0.002), (0.298, hw + 0.010),
                                (0.270, hw + 0.006), (0.262, hw)], "paint_trim", n=TN)
    # Disc: a flat annulus at xdisc, in sectors so the six hand holes are real holes.
    t = 0.014
    n = 120
    for i in range(n):
        a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        hole = (i % 20) in (6, 7, 8, 9, 10, 11, 12, 13)
        bands = ((0.11, 0.165), (0.215, 0.235)) if hole else ((0.11, 0.235),)
        for (r0, r1) in bands:
            pts = []
            for a in (a0, a1):
                d = Vector((0, math.sin(a), math.cos(a)))
                for r in (r0, r1):
                    for k in (0, 1):
                        pts.append(Vector((xdisc + s * t * k, c.y, c.z)) + d * r)
            P.hull(pts, "paint_trim", 0.0)
    # The disc's dished rim out to the barrel's middle (pressed: a cone, round), welded to the barrel.
    xa = xdisc + s * 0.007 - xc
    xm = xa * 0.15
    P.sweep_ring(c, (1, 0, 0), [(0.233, xa - 0.007 * s), (0.233, xa + 0.007 * s), (0.27, xm + 0.004 * s), (0.27, xm - 0.008 * s)], "paint_trim", n=120)


def build_wheel(P, s):
    z = P.pivot.z
    xc = s * WHEEL_X
    inner, outer = xc - s * 0.17, xc + s * 0.17
    tyre(P, inner, s)
    tyre(P, outer, s)
    # The two discs back to back at the dual's middle, each dished out to its own tyre.
    rim(P, inner, xc - s * 0.002, -s)
    rim(P, outer, xc + s * 0.002, s)
    # Hub barrel from the axle's hub face (x 0.788) out to the discs, its flange, studs and nuts.
    x_hub = s * 0.788
    cyl_x(P, x_hub, xc - s * 0.03, HUB_Y, z, 0.112, "raw_steel", n=24)
    P.cyl(Vector((xc - s * 0.03, HUB_Y, z)), (s, 0, 0), 0.175, 0.026, "raw_steel", n=32, centred=False)
    P.cyl(Vector((xc + s * 0.016, HUB_Y, z)), (s, 0, 0), 0.078, 0.06, "raw_steel", n=24, centred=False)
    P.cyl(Vector((xc + s * 0.074, HUB_Y, z)), (s, 0, 0), 0.06, 0.03, "raw_steel", n=8, bevel=0.003, centred=False)   # hub cap's hex
    for i in range(10):
        a = 2 * math.pi * (i + 0.5) / 10
        p = Vector((xc + s * 0.016, HUB_Y + 0.1675 * math.sin(a), z + 0.1675 * math.cos(a)))
        P.bolt(p, (s, 0, 0), "raw_steel", s=0.032, h=0.022, washer=True, stud=0.014)
    # Valve stems, one each wheel, through the disc's hand hole.
    for xx in (inner + s * 0.03, outer - s * 0.03):
        P.cyl(Vector((xx, HUB_Y + 0.236, z + 0.02)), (s, 0.3, 0), 0.006, 0.05, "raw_steel", n=8)


# ---------------------------------------------------------------------------------------------------------
# Leaf springs: nine leaves stacked to the arch, each shorter than the one above, chamfered tips, a centre
# bolt, two rebound clips, rolled eyes (round) with bushes. The axle's U-bolts and seats clamp the middle.
# ---------------------------------------------------------------------------------------------------------
def build_spring(P, s):
    x0, x1 = P.pivot.x - 0.035, P.pivot.x + 0.035
    zc = P.pivot.z
    top0, rise = 0.69, EYE_Y - 0.0 - 0.69 - 0.012
    tl = 0.0115
    leaves = 9

    def y_at(zr, k):
        return top0 - k * tl + rise * (zr / 0.5) ** 2 * (1.0 - 0.12 * k / leaves)

    for k in range(leaves):
        half = SPRING_EYE if k == 0 else 0.48 * (1.0 - 0.095 * k)
        segs = 10
        for i in range(segs):
            za, zb = -half + 2 * half * i / segs, -half + 2 * half * (i + 1) / segs
            pa, pb = y_at(za, k), y_at(zb, k)
            ta = tl * (0.55 if (k > 0 and i == 0) else 1.0)
            tb = tl * (0.55 if (k > 0 and i == segs - 1) else 1.0)
            pts = []
            for (z, y, t) in ((za, pa, ta), (zb, pb, tb)):
                for x in (x0 + 0.001 * k % 2, x1 - 0.001 * k % 2):
                    pts += [(x, y, zc + z), (x, y - t, zc + z)]
            P.hull(pts, "paint_frame", 0.0006)
    # Eyes (rolled from the main leaf: round), with bushes.
    for e in (-1, 1):
        z = zc + e * SPRING_EYE
        tube_x(P, x0, x1, EYE_Y, z, 0.037, 0.021, "paint_frame", n=16)
        tube_x(P, x0 - 0.004, x1 + 0.004, EYE_Y, z, 0.021, 0.012, "paint_frame", n=12)
        # The roll's lead-in down to the leaf.
        P.hull([(x, EYE_Y - 0.037 + dy, z - e * dz) for x in (x0, x1) for (dy, dz) in ((0.0, 0.0), (0.012, 0.0), (0.0, 0.07), (0.012, 0.07))], "paint_frame", 0.0006)
    # Centre bolt head under the stack and two rebound clips.
    ybot = y_at(0, leaves - 1) - tl
    P.cyl((P.pivot.x, ybot - 0.004, zc), (0, 1, 0), 0.011, 0.009, "paint_frame", n=6, bevel=0.0008)
    for e in (-1, 1):
        z = zc + e * 0.24
        yt = y_at(e * 0.24, 0) + 0.004
        yb = y_at(e * 0.24, 4) - tl - 0.004
        P.box((x0 - 0.004, yb, z - 0.02), (x0, yt, z + 0.02), "paint_frame", 0.0008)
        P.box((x1, yb, z - 0.02), (x1 + 0.004, yt, z + 0.02), "paint_frame", 0.0008)
        P.box((x0 - 0.004, yt, z - 0.02), (x1 + 0.004, yt + 0.004, z + 0.02), "paint_frame", 0.0008)
        P.box((x0 - 0.004, yb - 0.004, z - 0.02), (x1 + 0.004, yb, z + 0.02), "paint_frame", 0.0008)


# ---------------------------------------------------------------------------------------------------------
# Axles: a square box-section beam (as a trailer axle is), spring seats with U-bolts, brake drums with
# finned barrels and back plates, air brake chambers, camshafts and slack adjusters. Axle 0 carries the
# drawbar's hinge lugs.
# ---------------------------------------------------------------------------------------------------------
def build_axle(P, front):
    zc = P.pivot.z
    y = HUB_Y
    # Beam: 200 x 190 box, welded seam along its bottom, end plates.
    P.box((-0.78, y - 0.1, zc - 0.095), (0.78, y + 0.1, zc + 0.095), "paint_engine", 0.008)
    weld(P, (-0.6, y - 0.1, zc), (0.6, y - 0.1, zc), "paint_engine", w=0.008, h=0.003, n=(0, -1, 0))
    for s in (1, -1):
        # Stub axle out to the hub face, the drum's back plate, the drum (round) with cooling bands.
        cyl_x(P, s * 0.74, s * 0.787, y, zc, 0.09, "raw_steel", n=20)
        cyl_x(P, s * 0.672, s * 0.69, y, zc, 0.298, "paint_engine", n=40, bevel=0.002)
        cyl_x(P, s * 0.69, s * 0.785, y, zc, 0.282, "paint_frame", n=40, bevel=0.002)
        for xb in (0.705, 0.73, 0.755):
            cyl_x(P, s * xb, s * (xb + 0.01), y, zc, 0.29, "paint_frame", n=40, bevel=0.001)
        cyl_x(P, s * 0.785, s * 0.787, y, zc, 0.2, "paint_frame", n=32)
        # Back plate's bolts.
        for i in range(8):
            a = 2 * math.pi * (i + 0.5) / 8
            P.bolt((s * 0.672, y + 0.24 * math.sin(a), zc + 0.24 * math.cos(a)), (-s, 0, 0), "raw_steel", s=0.017, h=0.01, washer=False, stud=0)
        # Brake chamber (an air can, round) behind the beam on a welded bracket, its pushrod to the slack
        # adjuster on the S-cam shaft running out to the drum.
        bz = zc - 0.2
        P.box((s * 0.52, y - 0.05, zc - 0.095), (s * 0.58, y + 0.05, zc - 0.14), "paint_engine")
        P.cyl((s * 0.55, y + 0.02, bz), (0, 0, 1), 0.085, 0.09, "paint_frame", n=24, bevel=0.002)
        P.cyl((s * 0.55, y + 0.02, bz + 0.05), (0, 0, 1), 0.09, 0.012, "paint_frame", n=24, bevel=0.001)
        P.cyl((s * 0.55, y + 0.02, bz - 0.05), (0, 0, 1), 0.09, 0.012, "paint_frame", n=24, bevel=0.001)
        P.cyl((s * 0.55, y + 0.02, bz + 0.105), (0, 0, 1), 0.008, 0.05, "raw_steel", n=8)
        cyl_x(P, s * 0.6, s * 0.672, y - 0.13, zc - 0.11, 0.02, "raw_steel", n=10)
        P.beam((s * 0.61, y - 0.13, zc - 0.11), (s * 0.61, y + 0.02, bz + 0.13), 0.025, 0.012, "paint_engine", up=(1, 0, 0))
        P.box((s * 0.6, y - 0.14, zc - 0.14), (s * 0.64, y - 0.11, zc - 0.095), "paint_engine")
        # Spring seat: a plate welded on the beam, the spring on it, a top plate, U-bolts over the top plate
        # and down past the beam to a bottom plate with their nuts.
        xs = s * 0.9
        P.box((xs - 0.065, y + 0.1, zc - 0.09), (xs + 0.065, y + 0.09 + 0.012, zc + 0.09), "paint_frame")
        P.box((xs - 0.065, 0.6, zc - 0.09), (xs + 0.065, 0.59 + 0.0, zc + 0.09), "paint_frame", 0.001)
        P.box((xs - 0.06, 0.69, zc - 0.085), (xs + 0.06, 0.71, zc + 0.085), "paint_frame")
        P.box((xs - 0.065, 0.4, zc - 0.085), (xs + 0.065, 0.415, zc + 0.085), "paint_frame")
        weld(P, (xs - 0.065, y + 0.1, zc - 0.09), (xs + 0.065, y + 0.1, zc - 0.09), "paint_frame", w=0.006, h=0.003, n=(0, 1, -1))
        if s > 0:
            pass
        for dz in (-0.07, 0.07):
            for xu in (xs - 0.05, xs + 0.05):
                P.cyl((xu, 0.56, zc + dz), (0, 1, 0), 0.009, 0.32, "raw_steel", n=10)
                for yn in (0.392, 0.38):
                    P.cyl((xu, yn, zc + dz), (0, 1, 0), 0.016 if yn > 0.385 else 0.012, 0.012, "raw_steel", n=6, bevel=0.001)
            # The U's top bar across the top plate.
            P.box((xs - 0.059, 0.71, zc + dz - 0.009), (xs + 0.059, 0.725, zc + dz + 0.009), "raw_steel", 0.003)
    if front:
        # The drawbar's hinge lugs, welded on the beam's top, their pin (the drawbar's eyes ride on it).
        for s in (1, -1):
            for xl in (0.39, 0.51):
                P.hull([(s * xl + dx, yy, zz) for dx in (-0.006, 0.006) for (yy, zz) in ((y + 0.1, zc - 0.07), (y + 0.1, zc + 0.07), (0.79, zc + 0.04), (0.79, zc - 0.04))], "paint_engine", 0.0015)
                weld(P, (s * xl - 0.006, y + 0.1, zc - 0.07), (s * xl - 0.006, y + 0.1, zc + 0.07), "paint_engine", w=0.006, h=0.003, n=(-s, 1, 0))
            cyl_x(P, s * 0.375, s * 0.525, 0.75, zc, 0.019, "raw_steel", n=12)
            P.cyl((s * 0.53, 0.75, zc), (s, 0, 0), 0.026, 0.008, "raw_steel", n=6, centred=False)
        # Turntable lower ring's mounting block on the beam (the ring itself is the frame's).
        P.box((-0.2, y + 0.1, zc - 0.09), (0.2, y + 0.13, zc + 0.09), "paint_engine")


# ---------------------------------------------------------------------------------------------------------
# The frame and fixed fittings: deck plate, edge channels, two I-beams, channel crossmembers, end sill,
# turntable, spring hangers and carrier rails, winch frame and drum, lashing rings and stake pockets, tail
# lamps, mud flaps and the coupling jaw.
# ---------------------------------------------------------------------------------------------------------
CROSS = (-4.7, -1.2, 0.6, 2.4, 4.2)


def i_beam(P, xc, y0, y1, z0, z1, tag, wf=0.12, tf=0.016, tw=0.012):
    P.box((xc - wf / 2, y1 - tf, z0), (xc + wf / 2, y1, z1), tag)
    P.box((xc - wf / 2, y0, z0), (xc + wf / 2, y0 + tf, z1), tag)
    P.box((xc - tw / 2, y0 + tf, z0), (xc + tw / 2, y1 - tf, z1), tag, 0.001)
    for s in (1, -1):
        for (za, zb) in ((z0 + 0.02, z0 + 0.3), (z1 - 0.3, z1 - 0.02)):
            weld(P, (xc + s * tw / 2, y0 + tf, za), (xc + s * tw / 2, y0 + tf, zb), tag, w=0.006, h=0.003, n=(s, 1, 0))


def grating(P, x0, x1, y, z0, z1):
    """A serrated grating tread: bearing bars on edge along z with saw teeth on top, round cross rods, a
    flat-bar frame round it (the anti-slip step tread)."""
    lo, hi = min(x0, x1), max(x0, x1)
    P.box((lo, y - 0.03, z0), (hi, y, z0 + 0.006), "paint_frame", 0.001)
    P.box((lo, y - 0.03, z1 - 0.006), (hi, y, z1), "paint_frame", 0.001)
    P.box((lo, y - 0.03, z0), (lo + 0.006, y, z1), "paint_frame", 0.001)
    P.box((hi - 0.006, y - 0.03, z0), (hi, y, z1), "paint_frame", 0.001)
    nb = max(2, int((hi - lo) / 0.03))
    for k in range(1, nb):
        x = lo + (hi - lo) * k / nb
        prof = [(z0 + 0.006, y - 0.028), (z1 - 0.006, y - 0.028)]
        teeth = int((z1 - z0 - 0.012) / 0.012)
        top = []
        for i in range(teeth + 1):
            zz = z0 + 0.006 + (z1 - z0 - 0.012) * i / teeth
            top.append((zz, y + (0.003 if i % 2 else 0.0)))
        prof += top[::-1]
        P.prism(prof, "x", x - 0.0015, x + 0.0015, "paint_frame", 0.0)
    zr = z0 + 0.05
    while zr < z1 - 0.02:
        cyl_x(P, lo + 0.006, hi - 0.006, y - 0.008, zr, 0.003, "paint_frame", n=8, bevel=0.0)
        zr += 0.05


def build_fixed():
    P = T.part("fixed")
    # Deck plate: 10 mm plate in 1.23 m sheets, butt-welded across; flat-bar grips across it.
    z0, z1 = -5.0, 4.7
    seams = [z0 + (z1 - z0) * i / 8 for i in range(9)]
    for i in range(8):
        P.box((-1.7, DECK - 0.01, seams[i] + 0.001), (1.7, DECK, seams[i + 1] - 0.001), "paint", 0.002)
        if 0 < i:
            weld(P, (-1.66, DECK, seams[i]), (1.66, DECK, seams[i]), "paint", w=0.009, h=0.002)
    zg = z0 + 0.25
    while zg < 4.1:
        if all(abs(zg - sm) > 0.06 for sm in seams):
            for (xa, xb) in ((-1.55, -0.15), (0.15, 1.55)):
                P.box((xa, DECK, zg - 0.012), (xb, DECK + 0.005, zg + 0.012), "paint", 0.0015)
        zg += 0.4
    # Edge channels: 110 deep, the web outside, flanges in under the plate; plug welds into the plate.
    for s in (1, -1):
        P.box((s * 1.692, 1.04, z0), (s * 1.7, DECK - 0.01, z1), "paint_frame", 0.002)
        P.box((s * 1.62, 1.04, z0), (s * 1.7, 1.052, z1), "paint_frame", 0.002)
        weld(P, (s * 1.7, DECK - 0.01, z0 + 0.02), (s * 1.7, DECK - 0.01, z1 - 0.02), "paint_frame", w=0.007, h=0.003, n=(s, 1, 0))
        # Stake pockets (welded boxes on the web) and lashing rings (D-rings on welded keepers).
        for zr in (-4.0, -2.2, -0.4, 1.4, 3.2):
            P.box((s * 1.7, 1.06, zr - 0.06), (s * 1.705, 1.12, zr - 0.048), "paint_frame", 0.001)
            P.box((s * 1.7, 1.06, zr + 0.048), (s * 1.705, 1.12, zr + 0.06), "paint_frame", 0.001)
            cyl_x(P, s * 1.7, s * 1.72, 1.1, zr, 0.012, "raw_steel", n=10)
            for (ya, za, yb, zb) in ((1.1, -0.045, 1.065, -0.05), (1.065, -0.05, 1.065, 0.05), (1.065, 0.05, 1.1, 0.045)):
                P.beam((s * 1.723, ya, zr + za), (s * 1.723, yb, zr + zb), 0.012, 0.012, "raw_steel", up=(1, 0, 0), bevel=0.002)
            P.hull([(s * 1.712, 1.1, zr - 0.05), (s * 1.712, 1.1, zr + 0.05), (s * 1.735, 1.1, zr - 0.05), (s * 1.735, 1.1, zr + 0.05),
                    (s * 1.712, 1.112, zr - 0.04), (s * 1.712, 1.112, zr + 0.04), (s * 1.735, 1.112, zr - 0.04), (s * 1.735, 1.112, zr + 0.04)], "raw_steel", 0.001)
            weld(P, (s * 1.7, 1.12, zr - 0.06), (s * 1.7, 1.12, zr + 0.06), "paint_frame", w=0.005, h=0.002, n=(s, 1, 0))
        for zp in (-3.1, -1.3, 0.5, 2.3, 4.0):
            # Stake pocket: an open-topped box on the edge channel's web.
            for (xa, xb, za, zb) in ((1.7, 1.732, zp - 0.045, zp - 0.037), (1.7, 1.732, zp + 0.037, zp + 0.045), (1.724, 1.732, zp - 0.045, zp + 0.045)):
                P.box((s * xa, 1.045, za), (s * xb, DECK - 0.012, zb), "paint_frame", 0.001)
        # Amber side marker lamps on the web: black housings, ribbed lenses.
        for zr in (-3.6, -0.9, 1.8):
            P.box((s * 1.7, 1.072, zr - 0.042), (s * 1.712, 1.118, zr + 0.042), "black_metal", 0.002)
            P.box((s * 1.712, 1.078, zr - 0.035), (s * 1.716, 1.112, zr + 0.035), "lamp_amber", 0.0015)
            for k in range(3):
                P.box((s * 1.716, 1.082 + k * 0.011, zr - 0.03), (s * 1.718, 1.087 + k * 0.011, zr + 0.03), "lamp_amber", 0.0006)
    # Two I-beams, web stiffeners every 600 mm, both faces.
    for s in (1, -1):
        i_beam(P, s * 0.55, 0.7, DECK - 0.0605, -4.9, 4.5, "paint_frame")
        zs = -4.6
        while zs < 4.4:
            for side in (1, -1):
                xa = s * 0.55 + side * 0.006
                P.box((xa, 0.716, zs - 0.005), (xa + side * 0.05, 1.074, zs + 0.005), "paint_frame", 0.001)
            zs += 0.6
        # The beam's nose and tail cut back at 45 degrees (a closing plate).
        P.hull([(s * 0.55 + dx, y, z) for dx in (-0.06, 0.06) for (y, z) in ((1.0895, 4.5), (1.0895, 4.52), (0.85, 4.5))], "paint_frame", 0.001)
    # Crossmembers: channel, fish-bellied out to the edges (deep at the beams, shallow at the channels).
    for zc in CROSS:
        for sgn in (1, -1):
            pts = []
            for (x, ylo) in ((0.0, 0.95), (0.61, 0.95), (1.62, 1.03)):
                for dz in (-0.06, -0.052):
                    pts += [(sgn * x, ylo, zc + dz), (sgn * x, 1.088, zc + dz)]
            P.hull(pts, "paint_frame", 0.0015)
            P.box((0.0 if sgn > 0 else -1.62, 1.08, zc - 0.06), (1.62 if sgn > 0 else 0.0, 1.088, zc + 0.06), "paint_frame", 0.0015)
            P.hull([(sgn * x, ylo + dy, zc + dz) for (x, ylo) in ((0.0, 0.95), (0.61, 0.95), (1.62, 1.03)) for dy in (0, 0.008) for dz in (-0.06, 0.06)], "paint_frame", 0.0015)
            weld(P, (sgn * 0.61, 0.96, zc - 0.06), (sgn * 0.61, 1.08, zc - 0.06), "paint_frame", w=0.006, h=0.003, n=(sgn, 0, -1))
    # End sill: a deep channel across the tail, closing the deck; the coupling jaw under it.
    P.box((-1.7, 0.95, -5.0), (1.7, DECK - 0.01, -4.99), "paint_frame", 0.002)
    P.box((-1.7, 0.95, -5.0), (1.7, 0.962, -4.9), "paint_frame", 0.002)
    P.box((-0.12, 0.74, -5.0), (0.12, 0.95, -4.92), "paint_frame", 0.002)
    for s in (1, -1):
        P.box((s * 0.1 - 0.012, 0.75, -5.08), (s * 0.1 + 0.012, 0.95, -4.99), "paint_engine", 0.002)
        weld(P, (s * 0.1, 0.95, -5.075), (s * 0.1, 0.95, -5.0), "paint_engine", w=0.006, h=0.003, n=(0, -1, -1))
    cyl_x(P, -0.115, 0.115, 0.85, -5.045, 0.016, "raw_steel", n=12)
    P.box((-0.088, 0.75, -5.075), (0.088, 0.765, -4.995), "paint_engine", 0.002)
    # Tail lamp clusters on the end sill's face: black steel housings on angle brackets, red stop and tail
    # lenses, an amber indicator, four screws each; red triangle reflectors under them, the number plate
    # with its lamp in the middle.
    for s in (1, -1):
        P.box((s * 1.31, 0.88, -5.006), (s * 1.49, 1.016, -4.999), "black_metal", 0.0015)
        P.box((s * 1.31, 0.95, -5.0), (s * 1.49, 0.962, -4.975), "paint_frame", 0.001)
        P.box((s * 1.30, 0.875, -5.03), (s * 1.50, 1.021, -5.006), "black_metal", 0.004)
        for (xa, xb, tag) in ((1.315, 1.37, "lamp_red"), (1.375, 1.43, "lamp_red"), (1.435, 1.49, "lamp_amber")):
            P.box((s * xa, 0.893, -5.036), (s * xb, 1.003, -5.03), tag, 0.002)
            for k in range(4):
                yy = 0.905 + k * 0.026
                P.box((s * (xa + 0.004), yy, -5.039), (s * (xb - 0.004), yy + 0.012, -5.036), tag, 0.001)
        for (dx, dy) in ((-0.092, -0.066), (0.092, -0.066), (-0.092, 0.066), (0.092, 0.066)):
            P.cyl((s * 1.4 + dx, 0.948 + dy, -5.03), (0, 0, -1), 0.0045, 0.003, "raw_steel", n=8, centred=False)
        # Triangle reflector on a plate below.
        P.box((s * 1.33, 0.80, -5.006), (s * 1.47, 0.875, -4.999), "paint_frame", 0.001)
        P.prism([(s * 1.36, 0.808), (s * 1.44, 0.808), (s * 1.40, 0.869)], "z", -5.012, -5.006, "lamp_red", 0.001, convex=True)
    P.box((-0.26, 0.97, -5.004), (0.26, 1.08, -4.999), "paint_frame", 0.001)
    P.box((-0.25, 0.975, -5.009), (0.25, 1.075, -5.004), "paint_trim", 0.0015)
    P.box((-0.06, 1.08, -5.035), (0.06, 1.11, -4.999), "black_metal", 0.003)
    P.box((-0.045, 1.079, -5.03), (0.045, 1.082, -5.006), "lamp_lens", 0.0005)
    # Mud flaps behind the bogie on a hanger bar bolted under the deck; ribbed rubber.
    for s in (1, -1):
        P.box((s * 0.8, 1.05, -4.99), (s * 1.65, 1.09, -4.95), "paint_frame", 0.002)
        P.box((s * 0.8, 0.45, -4.98), (s * 1.65, 1.06, -4.966), "rubber", 0.003)
        for xr in (0.9, 1.05, 1.2, 1.35, 1.5):
            P.box((s * xr - 0.008, 0.47, -4.966), (s * xr + 0.008, 1.0, -4.962), "rubber", 0.002)
        for xb in (0.86, 1.08, 1.3, 1.52):
            P.bolt((s * xb, 1.03, -4.98), (0, 0, -1), "raw_steel", s=0.017, h=0.009)
        P.box((s * 0.8, 1.012, -4.986), (s * 1.65, 1.048, -4.98), "raw_steel", 0.001)
    # Climbing steps tucked under the deck's edge each side (two serrated grating treads between flat-bar
    # stringers bolted to the edge channel and the crossmember outrigger).
    for s in (1, -1):
        for zs in (2.0, -0.6):
            # Stringers: flat bars hung from the edge channel's flange, a bolted foot plate at the top.
            for dz in (-0.19, 0.19):
                P.hull([(s * x, y, zs + dz + w) for w in (-0.005, 0.005) for (x, y) in ((1.62, 1.04), (1.69, 1.04), (1.66, 0.5), (1.6, 0.5))], "paint_frame", 0.0015)
                P.box((s * 1.6, 1.032, zs + dz - 0.03), (s * 1.69, 1.04, zs + dz + 0.03), "paint_frame", 0.001)
                P.bolt((s * 1.645, 1.032, zs + dz), (0, -1, 0), "raw_steel", s=0.017, h=0.008)
            for yt in (0.56, 0.8):
                grating(P, s * 1.48, s * 1.665, yt, zs - 0.185, zs + 0.185)
                for dz in (-0.185, 0.185):
                    P.box((s * 1.48, yt - 0.03, zs + dz - (0.004 if dz < 0 else 0)), (s * 1.665, yt, zs + dz + (0.004 if dz > 0 else 0)), "paint_frame", 0.001)
    # Turntable at the front axle: upper ring bolted to the beams, ball race, lower ring on the subframe.
    tz = 3.6
    P.tube((0, 1.0, tz), (0, 1, 0), 0.585, 0.44, 0.02, "paint_frame", n=40)
    P.tube((0, 0.9, tz), (0, 1, 0), 0.585, 0.44, 0.02, "paint_frame", n=40)
    P.tube((0, 0.95, tz), (0, 1, 0), 0.52, 0.505, 0.08, "raw_steel", n=40)
    P.tube((0, 0.95, tz), (0, 1, 0), 0.56, 0.546, 0.06, "paint_frame", n=40)
    for i in range(24):
        a = 2 * math.pi * (i + 0.5) / 24
        P.bolt((0.565 * math.sin(a), 1.01, tz + 0.565 * math.cos(a)), (0, 1, 0), "raw_steel", s=0.017, h=0.008, stud=0.005)
        P.bolt((0.565 * math.sin(a), 0.89, tz + 0.565 * math.cos(a)), (0, -1, 0), "raw_steel", s=0.017, h=0.008, stud=0.005)
    # Subframe under the lower ring: rails over the front springs, two cross plates to the ring.
    for s in (1, -1):
        P.box((s * 0.862, 0.89, 3.02), (s * 0.938, 0.91, 4.18), "paint_frame")
        P.box((s * 0.862, 0.91, 3.02), (s * 0.87, 0.95, 4.18), "paint_frame", 0.001)
        P.box((s * 0.93, 0.91, 3.02), (s * 0.938, 0.95, 4.18), "paint_frame", 0.001)
    for zz in (3.1, 4.1):
        P.box((-0.938, 0.89, zz - 0.04), (0.938, 0.91, zz + 0.04), "paint_frame")
    # Rear bogie: spring carrier rails over the springs from the tail crossmember forward.
    for s in (1, -1):
        P.box((s * 0.85, 0.95, -4.76), (s * 0.95, 0.962, -2.25), "paint_frame", 0.002)
        P.box((s * 0.85, 0.962, -4.76), (s * 0.862, 1.08, -2.25), "paint_frame", 0.002)
        P.box((s * 0.938, 0.962, -4.76), (s * 0.95, 1.08, -2.25), "paint_frame", 0.002)
        P.box((s * 0.61, 0.95, -2.31), (s * 0.95, 1.08, -2.25), "paint_frame", 0.002)
    # Spring hangers: cheek plates down to each eye, the eye's pin (round) with nuts; the bogie's middle
    # hanger takes both springs' inner eyes.
    for s in (1, -1):
        xs = s * 0.9
        for (zp, eyes, top) in ((3.6, (-1, 1), 0.89), (-2.9, (1,), 0.95), (-4.1, (-1,), 0.95)):
            for e in eyes:
                ze = zp + e * SPRING_EYE
                for xc in (xs - 0.041, xs + 0.041):
                    P.hull([(xc + dx, y, ze + dz) for dx in (-0.004, 0.004) for (y, dz) in ((top, -0.07), (top, 0.07), (EYE_Y - 0.03, -0.035), (EYE_Y - 0.03, 0.035))], "paint_frame", 0.0012)
                cyl_x(P, xs - 0.05, xs + 0.05, EYE_Y, ze, 0.011, "raw_steel", n=10)
                for xn in (xs - 0.05, xs + 0.05):
                    P.cyl((xn, EYE_Y, ze), (1 if xn > xs else -1, 0, 0), 0.016, 0.01, "raw_steel", n=6, centred=False)
        # The bogie's middle hanger: a deep plate pair holding the rocker between the inner eyes.
        for xc in (xs - 0.041, xs + 0.041):
            P.hull([(xc + dx, y, z) for dx in (-0.005, 0.005) for (y, z) in ((0.95, -3.7), (0.95, -3.3), (0.82, -3.36), (0.82, -3.64))], "paint_frame", 0.0012)
        P.box((xs - 0.036, 0.82, -3.43), (xs + 0.036, 0.84, -3.37), "paint_frame", 0.001)
        P.box((xs - 0.036, 0.82, -3.63), (xs + 0.036, 0.84, -3.57), "paint_frame", 0.001)
        for zz in (-3.387, -3.613):
            cyl_x(P, xs - 0.05, xs + 0.05, EYE_Y, zz, 0.011, "raw_steel", n=10)
        P.cyl((xs, 0.92, -3.5), (1, 0, 0), 0.03, 0.09, "raw_steel", n=12)
    # Winch at the deck's head: side frames bolted down on angles, the drum (round) on its shaft through
    # bearing housings, wire rope wound on it in two layers, a band brake, the rope's roller fairlead.
    for s in (1, -1):
        xa, xb = s * 0.41, s * 0.47
        P.hull([(x, y, z) for x in (xa, xb) for (y, z) in ((DECK, 4.14), (DECK, 4.64), (1.73, 4.5), (1.73, 4.28))], "paint_frame", 0.002)
        P.box((s * 0.47, DECK, 4.15), (s * 0.54, DECK + 0.008, 4.63), "paint_frame", 0.0015)
        P.box((s * 0.47, DECK, 4.15), (s * 0.478, DECK + 0.07, 4.63), "paint_frame", 0.0015)
        for zb in (4.22, 4.39, 4.56):
            P.bolt((s * 0.51, DECK + 0.008, zb), (0, 1, 0), "raw_steel", s=0.019, h=0.01, stud=0.006)
        P.cyl((s * 0.47, 1.45, 4.4), (s, 0, 0), 0.075, 0.035, "paint_engine", n=24, centred=False)
        for i in range(4):
            a = 2 * math.pi * (i + 0.5) / 4
            P.bolt((s * 0.505, 1.45 + 0.055 * math.sin(a), 4.4 + 0.055 * math.cos(a)), (s, 0, 0), "raw_steel", s=0.014, h=0.007, washer=False, stud=0.004)
        weld(P, (xa, DECK, 4.15), (xa, DECK, 4.63), "paint_frame", w=0.006, h=0.003, n=(-s, 1, 0))
    cyl_x(P, -0.505, 0.505, 1.45, 4.4, 0.03, "raw_steel", n=16)
    cyl_x(P, -0.4, -0.37, 1.45, 4.4, 0.2, "paint_engine", n=40, bevel=0.002)
    cyl_x(P, 0.37, 0.4, 1.45, 4.4, 0.2, "paint_engine", n=40, bevel=0.002)
    cyl_x(P, -0.37, 0.37, 1.45, 4.4, 0.115, "paint_engine", n=32)
    rope_r = 0.0095
    for layer in range(2):
        rr = 0.115 + rope_r + layer * rope_r * 1.8
        x = -0.37 + rope_r + (rope_r if layer else 0)
        while x < 0.37 - rope_r:
            P.sweep_ring(Vector((x, 1.45, 4.4)), (1, 0, 0), [(rr + rope_r * math.cos(2 * math.pi * k / 6), rope_r * math.sin(2 * math.pi * k / 6)) for k in range(6)], "raw_steel", n=28)
            x += rope_r * 2.02
    # Band brake round the left flange and its lever.
    P.tube((-0.36, 1.45, 4.4), (1, 0, 0), 0.212, 0.202, 0.03, "raw_steel", n=40)
    P.beam((-0.36, 1.45 - 0.205, 4.4), (-0.36, DECK + 0.01, 4.3), 0.03, 0.012, "paint_frame", up=(1, 0, 0))
    # Roller fairlead ahead of the drum on the deck: two upright rollers and two lying ones in a frame.
    for s in (1, -1):
        P.box((s * 0.14, DECK, 4.03), (s * 0.16, 1.42, 4.09), "paint_frame", 0.002)
        P.cyl((s * 0.105, (DECK + 1.4) / 2 + 0.01, 4.06), (0, 1, 0), 0.025, 0.22, "raw_steel", n=16)
    for yy in (1.19, 1.39):
        cyl_x(P, -0.14, 0.14, yy, 4.06, 0.022, "raw_steel", n=16)
    P.box((-0.16, 1.42, 4.03), (0.16, 1.435, 4.09), "paint_frame", 0.002)
    return P


# ---------------------------------------------------------------------------------------------------------
# Shell: the deck's kerb rails and the headboard (a framed plate with box posts, a recessed infill with
# pressed swages, a maker's plate), all in the body paint.
# ---------------------------------------------------------------------------------------------------------
def build_shell():
    P = T.part("shell")
    for s in (1, -1):
        # Kerb: folded angle, outer face, top flange, inner lip; gussets inside every 0.6 m; tail end cut.
        P.hull([(s * 1.692, DECK, -4.96), (s * 1.7, DECK, -4.96), (s * 1.692, DECK, 4.3), (s * 1.7, DECK, 4.3),
                (s * 1.692, 1.25, -4.92), (s * 1.7, 1.25, -4.92), (s * 1.692, 1.25, 4.3), (s * 1.7, 1.25, 4.3),
                (s * 1.692, DECK, -5.0), (s * 1.7, DECK, -5.0)], "paint", 0.0015)
        P.box((s * 1.62, 1.242, -4.92), (s * 1.7, 1.25, 4.3), "paint", 0.0015)
        P.box((s * 1.62, 1.2, -4.92), (s * 1.628, 1.25, 4.3), "paint", 0.0015)
        zg = -4.6
        while zg < 4.2:
            P.hull([(s * x, y, zg + dz) for dz in (-0.004, 0.004) for (x, y) in ((1.692, DECK), (1.692, 1.242), (1.64, 1.242), (1.66, DECK))], "paint", 0.0008)
            zg += 0.6
        weld(P, (s * 1.692, DECK, -4.95), (s * 1.692, DECK, 4.28), "paint", w=0.006, h=0.003, n=(-s, 1, 0))
        # Rivets along the kerb's outer face, two rows, and round its tail end.
        for yr in (1.17, 1.232):
            P.rivets((s * 1.7, yr, -4.9), (s * 1.7, yr, 4.26), 0.15, (s, 0, 0), "paint", r=0.0055)
        # Rope hooks under the top flange, on the inner lip (the kerb's own, for sheeting and lashing).
        for zh in (-4.3, -3.1, -1.9, -0.7, 0.5, 1.7, 2.9, 4.0):
            P.hull([(s * 1.628, 1.215, zh - 0.018), (s * 1.628, 1.215, zh + 0.018), (s * 1.628, 1.24, zh - 0.018), (s * 1.628, 1.24, zh + 0.018),
                    (s * 1.622, 1.21, zh - 0.014), (s * 1.622, 1.21, zh + 0.014)], "paint", 0.0006)
    # Headboard: box-section frame (top rail, corner and middle posts), recessed infill with swages.
    zf, zb = 4.7, 4.64
    P.box((-1.7, 1.79, zb), (1.7, 1.85, zf), "paint", 0.003)
    for xp in (-1.67, -0.6, 0.0, 0.6, 1.67):
        w = 0.03
        P.box((xp - w, DECK, zb), (xp + w, 1.79, zf), "paint", 0.003)
        weld(P, (xp - w, DECK, zb), (xp + w, DECK, zb), "paint", w=0.007, h=0.003, n=(0, 1, -1))
    P.box((-1.7, DECK, zb + 0.01), (1.7, 1.79, zb + 0.016), "paint", 0.001)
    for xp in (-1.67, -0.6, 0.0, 0.6, 1.67):
        P.rivets((xp, DECK + 0.08, zf), (xp, 1.76, zf), 0.12, (0, 0, 1), "paint", r=0.005)
    P.rivets((-1.62, 1.82, zf), (1.62, 1.82, zf), 0.15, (0, 0, 1), "paint", r=0.005)
    bays = ((-1.64, -0.63), (-0.57, -0.03), (0.03, 0.57), (0.63, 1.64))
    for (xa, xb) in bays:
        n = max(2, int((xb - xa) / 0.18))
        for k in range(1, n):
            x = xa + (xb - xa) * k / n
            P.prism([(x - 0.03, zb + 0.016), (x - 0.018, zb + 0.032), (x + 0.018, zb + 0.032), (x + 0.03, zb + 0.016)], "y", DECK + 0.06, 1.73, "paint", 0.001, convex=True)
    # Maker's plate on the top rail, riveted.
    P.box((-0.16, 1.805, zf), (0.16, 1.835, zf + 0.003), "paint", 0.0008)
    for (dx, dy) in ((-0.15, 1.81), (0.15, 1.81), (-0.15, 1.83), (0.15, 1.83)):
        P.rivet((dx, dy, zf + 0.003), (0, 0, 1), "paint", r=0.003, h=0.002)
    # Lifting eyes on the top rail's back face (flat plate with a hole made of two jaws).
    for xl in (-1.2, 1.2):
        for dx in (-0.035, 0.035):
            P.box((xl + dx - 0.012, 1.85, zb + 0.015), (xl + dx + 0.012, 1.85 + 0.0, zb + 0.045), "paint", 0.0)
    return P


# ---------------------------------------------------------------------------------------------------------
# Fixtures: the two ramps stood up at the tail (channel rails, recessed plate, round-bar rungs, hinge
# knuckles, toe plate), the drawbar (box arms to a forged nose and round towing eye, a brace, hinge eyes on
# the axle's pin), the air and lamp couplings on their bracket at the front left, a raw-steel deck hatch.
# ---------------------------------------------------------------------------------------------------------
RAMP_U = Vector((0, 0.98551, -0.16966))   # up the ramp (design y, z)
RAMP_N = Vector((0, 0.16966, 0.98551))    # its face (toward the deck)
RAMP_L = 3.4004


def R(x, s, t):
    return Vector((x, 1.15, -5.0)) + RAMP_U * s + RAMP_N * t + Vector((x, 0, 0)) * 0 + Vector((0, 0, 0))


def rbox(P, x0, x1, s0, s1, t0, t1, tag, bevel=0.002):
    pts = []
    for x in (x0, x1):
        for s in (s0, s1):
            for t in (t0, t1):
                p = R(0, s, t)
                pts.append(Vector((x, p.y, p.z)))
    return P.hull(pts, tag, bevel)


def ramp(P, xa, xb):
    """One ramp between x = xa and xb (xa nearer the middle), rails at both edges."""
    sg = 1 if xb > xa else -1
    lo, hi = min(xa, xb), max(xa, xb)
    for xr in (lo, hi - 0.05):
        # Rail: channel, web on its outer face, flanges at the face and the back.
        outer = xr if xr == lo else xr + 0.05
        web0 = xr if xr == lo else xr + 0.044
        rbox(P, web0, web0 + 0.006, 0.0, RAMP_L, -0.118, 0.0, "paint_frame")
        rbox(P, xr, xr + 0.05, 0.0, RAMP_L, -0.008, 0.0, "paint_frame")
        rbox(P, xr, xr + 0.05, 0.0, RAMP_L, -0.118, -0.11, "paint_frame")
        del outer
    # Plate recessed 15 mm under the rails' face, with round-bar rungs welded across.
    rbox(P, lo + 0.05, hi - 0.05, 0.0, RAMP_L - 0.012, -0.027, -0.015, "paint")
    sr = 0.18
    while sr < RAMP_L - 0.15:
        a = R(0, sr, -0.0075)
        P.cyl(Vector(((lo + hi) / 2, a.y, a.z)), (1, 0, 0), 0.0075, hi - lo - 0.1, "raw_steel", n=10, bevel=0.0)
        sr += 0.22
    # Back: three longitudinal box stiffeners and cross ribs (the side that faces out behind the truck).
    for k in range(3):
        xc = lo + (hi - lo) * (k + 1) / 4
        rbox(P, xc - 0.03, xc + 0.03, 0.05, RAMP_L - 0.1, -0.11, -0.027, "paint_frame")
    sc = 0.4
    while sc < RAMP_L - 0.2:
        rbox(P, lo + 0.05, hi - 0.05, sc - 0.004, sc + 0.004, -0.095, -0.027, "paint_frame", 0.001)
        sc += 0.75
    # Toe plate at the top end, chamfered, and the bottom hinge knuckles with their pin.
    rbox(P, lo + 0.05, hi - 0.05, RAMP_L - 0.012, RAMP_L, -0.06, 0.0, "paint")
    hp = R(0, 0.0, -0.06)
    for xk in (lo + 0.1, (lo + hi) / 2, hi - 0.1):
        P.tube(Vector((xk, hp.y, hp.z)), (1, 0, 0), 0.03, 0.013, 0.08, "paint_frame", n=16)
    cyl_x(P, lo + 0.05, hi - 0.05, hp.y, hp.z, 0.013, "raw_steel", n=10)
    del sg


def hose(P, pts, r):
    """A rubber hose through the points: round lengths with a round joint at each bend (a real hose is
    round), the bends smoothed by a corner cut."""
    sm = [pts[0]]
    for i in range(1, len(pts) - 1):
        a, b, c = pts[i - 1], pts[i], pts[i + 1]
        sm += [b + (a - b) * 0.25, b + (c - b) * 0.25]
    sm.append(pts[-1])
    for a, b in zip(sm, sm[1:]):
        d = b - a
        if d.length < 1e-4:
            continue
        P.cyl((a + b) / 2, d, r, d.length, "rubber", n=16, bevel=0.0)
    for p in sm[1:-1]:
        P.hull([p + Vector((math.cos(i * 0.785) * r, math.sin(i * 0.785) * r * dy, math.sin(i * 0.785) * r * (1 - dy))) for i in range(8) for dy in (0, 1)], "rubber", 0.0)


def build_fixtures():
    P = T.part("fixtures")
    ramp(P, 0.75, 1.65)
    ramp(P, -0.75, -1.65)
    # Drawbar: two box arms from the hinge eyes on axle 0's pin to the nose, a brace across, gussets.
    for s in (1, -1):
        a = Vector((s * 0.45, 0.75, 3.6))
        b = Vector((s * 0.05, 0.75, 5.7))
        P.beam(a + (b - a).normalized() * 0.04, b, 0.07, 0.09, "paint_frame", up=(0, 1, 0), bevel=0.003)
        P.tube(Vector((s * 0.45, 0.75, 3.6)), (1, 0, 0), 0.045, 0.019, 0.06, "paint_frame", n=16)
        weld(P, a + (b - a).normalized() * 0.05 + Vector((0, 0.045, 0)), b + Vector((0, 0.045, 0)), "paint_frame", w=0.006, h=0.003, n=(0, 1, 0))
    P.box((-0.3, 0.72, 4.405), (0.3, 0.78, 4.475), "paint_frame", 0.003)
    for s in (1, -1):
        P.hull([(s * x, 0.78, z) for x in (0.21, 0.25) for z in (4.475, 4.6)] + [(s * x, 0.785, z) for x in (0.21, 0.25) for z in (4.475, 4.6)], "paint_frame", 0.001)
    # Nose block (forged, flat-faced) and the round towing eye with its bush, a shank into the nose.
    P.box((-0.06, 0.705, 5.68), (0.06, 0.795, 5.86), "paint_frame", 0.006)
    P.box((-0.03, 0.73, 5.86), (0.03, 0.77, 5.92), "raw_steel", 0.003)
    P.tube(Vector((0, 0.75, 6.0)), (0, 1, 0), 0.086, 0.042, 0.05, "raw_steel", n=64)
    P.tube(Vector((0, 0.75, 6.0)), (0, 1, 0), 0.044, 0.036, 0.046, "raw_steel", n=48)
    # Air and lamp couplings at the front left, on a bracket welded to the edge channel.
    xb = 1.7
    P.box((xb, 1.06, 3.8), (xb + 0.006, 1.5, 3.83), "paint_frame", 0.0015)
    P.box((xb, 1.06, 4.43), (xb + 0.006, 1.5, 4.46), "paint_frame", 0.0015)
    P.box((xb, 1.43, 3.8), (xb + 0.02, 1.45, 4.5), "paint_frame", 0.0015)
    P.box((1.7, 1.45, 3.815), (1.735, 1.55, 3.985), "raw_steel", 0.003)
    for (z, r) in ((3.86, 0.021), (3.94, 0.021)):
        P.cyl((1.735, 1.496, z), (1, 0, 0), r, 0.012, "raw_steel", n=16, centred=False)
        P.cyl((1.745, 1.496, z), (1, 0, 0), 0.014, 0.011, "raw_steel", n=12, centred=False)
    for z in (4.2, 4.45):
        P.box((1.7, 1.45, z - 0.03), (1.72, 1.55, z + 0.03), "paint_frame", 0.002)
        P.cyl((1.72, 1.5, z), (1, 0, 0), 0.021, 0.012, "raw_steel", n=16, centred=False)
        P.cyl((1.73, 1.5, z), (1, 0, 0), 0.014, 0.011, "raw_steel", n=12, centred=False)
    # The air hoses (red supply, yellow service) and the lamp lead, from the coupling panel under the deck's
    # edge, along the drawbar's left arm, to their parking sockets on the nose (black steel heads).
    for k, (dz, r) in enumerate(((0.0, 0.011), (0.05, 0.011), (0.1, 0.009))):
        route = [Vector((1.72, 1.45, 3.88 + dz * 0.6)), Vector((1.72, 1.2, 3.86 + dz * 0.6)), Vector((1.6, 0.98, 3.85 + dz)),
                 Vector((1.2, 0.86, 3.95 + dz)), Vector((0.62, 0.82, 4.1 + dz * 0.3)), Vector((0.36, 0.81, 4.6)),
                 Vector((0.16, 0.81, 5.3)), Vector((0.075 + 0.025 * k, 0.81, 5.62))]
        hose(P, route, r)
        head = route[-1]
        P.box((head.x - 0.022, 0.795, head.z), (head.x + 0.022, 0.83, head.z + 0.05), "black_metal", 0.004)
    for zc in (4.15, 4.62, 5.12):
        t = (zc - 3.6) / 2.1
        xa = 0.45 + (0.05 - 0.45) * t + 0.04
        P.box((xa - 0.01, 0.795, zc - 0.015), (xa + 0.13 * (1 - t) + 0.05, 0.802, zc + 0.015), "black_metal", 0.001)
    P.box((0.06, 0.78, 5.6), (0.14, 0.795, 5.69), "black_metal", 0.002)
    # The raw steel hatch in the deck (Dead Iron's plate), flush with countersunk bolts round it.
    P.box((-1.17, 1.1, -0.91), (-0.55, 1.12, -0.29), "raw_steel", 0.002)
    for i in range(8):
        for (xa, za) in ((-1.15 + 0.58 * i / 7, -0.89), (-1.15 + 0.58 * i / 7, -0.31)):
            P.cyl((xa, 1.12, za), (0, 1, 0), 0.006, 0.002, "raw_steel", n=8, centred=False)
    return P


# ---------------------------------------------------------------------------------------------------------
# Upgrades (addons, drawn once fitted): each rebuilt where it was, with the bracket that holds it on.
# ---------------------------------------------------------------------------------------------------------
def build_lift_blocks():
    P = T.part("upg_liftBlocks")
    for zc in (3.6, -2.9, -4.1):
        for s in (1, -1):
            xs = s * 0.9
            P.box((xs - 0.04, 0.515, zc - 0.08), (xs + 0.04, 0.589, zc + 0.08), "paint_frame", 0.003)
            for dz in (-0.05, 0.0, 0.05):
                P.box((xs - 0.04, 0.53, zc + dz - 0.004), (xs + 0.041, 0.574, zc + dz + 0.004), "paint_frame", 0.001)
            for dz in (-0.1, 0.1):
                for xu in (xs - 0.054, xs + 0.054):
                    P.cyl((xu, 0.6945, zc + dz), (0, 1, 0), 0.007, 0.459, "raw_steel", n=8)
                    P.cyl((xu, 0.472, zc + dz), (0, 1, 0), 0.0105, 0.014, "raw_steel", n=6, bevel=0.0008)
                P.box((xu - 0.108 if xu > xs else xu, 0.912, zc + dz - 0.007), (xu if xu > xs else xu + 0.108, 0.924, zc + dz + 0.007), "raw_steel", 0.002)
    return P


def build_plank_mounts():
    P = T.part("upg_plankMounts")
    for s in (1, -1):
        x = s * 0.6
        # Upright, foot plate bolted to the end sill's face (z -5.0), cradle on top with a retaining pin.
        P.box((x - 0.02, 0.75, -5.2), (x + 0.02, 1.07, -5.16), "paint_frame", 0.002)
        P.hull([(x + dx, y, z) for dx in (-0.006, 0.006) for (y, z) in ((0.98, -5.16), (1.06, -5.16), (1.06, -5.003), (0.98, -5.003))], "paint_frame", 0.001)
        P.box((x - 0.05, 0.96, -5.008), (x + 0.05, 1.07, -5.0), "paint_frame", 0.001)
        P.box((x - 0.05, 1.114, -5.215), (x + 0.05, 1.126, -5.09), "paint_frame", 0.002)
        P.box((x - 0.05, 1.07, -5.2), (x + 0.05, 1.114, -5.19), "paint_frame", 0.001)
        P.box((x - 0.035, 1.128, -5.18), (x + 0.035, 1.142, -5.11), "raw_steel", 0.002)
        P.bolt((x, 0.8, -5.2), (0, 0, -1), "raw_steel", s=0.019, h=0.009)
        P.bolt((x, 0.98, -5.2), (0, 0, -1), "raw_steel", s=0.019, h=0.009)
        for dx in (-0.032, 0.032):
            P.bolt((x + dx, 1.015, -5.008), (0, 0, -1), "raw_steel", s=0.017, h=0.008)
        weld(P, (x - 0.02, 1.07, -5.16), (x + 0.02, 1.07, -5.16), "paint_frame", w=0.005, h=0.003, n=(0, 1, -1))
    P.box((-0.66, 1.072, -5.185), (0.66, 1.112, -5.155), "paint_frame", 0.003)
    return P


def build_work_lamps():
    P = T.part("upg_workLamps")
    # Bar across on two arms bolted to the end sill; square lamps tipped down on yokes.
    P.box((-0.59, 0.9, -5.284), (0.59, 0.94, -5.236), "paint_frame", 0.003)
    for s in (1, -1):
        P.box((s * 0.3 - 0.02, 0.905, -5.24), (s * 0.3 + 0.02, 0.935, -5.003), "paint_frame", 0.002)
        P.box((s * 0.3 - 0.04, 0.89, -5.008), (s * 0.3 + 0.04, 0.95, -5.0), "paint_frame", 0.001)
        for dy in (-0.018, 0.018):
            P.bolt((s * 0.3 + 0.026, 0.92 + dy, -5.008), (0, 0, -1), "raw_steel", s=0.013, h=0.007)
            P.bolt((s * 0.3 - 0.026, 0.92 + dy, -5.008), (0, 0, -1), "raw_steel", s=0.013, h=0.007)
        x = s * 0.55
        P.box((x - 0.012, 0.94, -5.274), (x + 0.012, 1.01, -5.249), "paint_frame", 0.002)
        for xs in (x - 0.07, x + 0.07):
            P.box((xs - 0.009 if xs > x else xs, 1.016, -5.298), (xs if xs > x else xs + 0.009, 1.104, -5.284), "raw_steel", 0.001)
        P.box((x - 0.079, 1.016, -5.298), (x + 0.079, 1.042, -5.271), "raw_steel", 0.002)
        P.box((x - 0.012, 1.01, -5.285), (x + 0.012, 1.018, -5.26), "raw_steel", 0.001)
        # The lamp: a square steel can, tipped 40 degrees down, its lens, a hood.
        c = Vector((x, 1.096, -5.283))
        ax = Vector((0, -math.sin(math.radians(40)), -math.cos(math.radians(40))))
        up = Vector((0, math.cos(math.radians(40)), -math.sin(math.radians(40))))
        P.obox(c, (1, 0, 0), up, ax, (0.07, 0.06, 0.04), "black_metal", 0.004)
        P.obox(c + ax * 0.042, (1, 0, 0), up, ax, (0.058, 0.03, 0.004), "lamp_lens", 0.001)
        P.obox(c + ax * 0.05 + up * 0.06, (1, 0, 0), up, ax, (0.075, 0.003, 0.02), "black_metal", 0.001)
        P.cyl((x - 0.079, 1.096, -5.283), (1, 0, 0), 0.012, 0.012, "raw_steel", n=6)
        P.cyl((x + 0.079, 1.096, -5.283), (1, 0, 0), 0.012, 0.012, "raw_steel", n=6)
    return P


def build_lockers():
    P = T.part("upg_lockers")
    # A steel locker standing on the deck by the headboard: folded box, lid, hinge, hasp, feet bolted down.
    P.box((1.28, 1.154, 4.01), (1.58, 1.454, 4.51), "paint_frame", 0.004)
    for z in (4.12, 4.26, 4.4):
        P.box((1.58, 1.18, z - 0.012), (1.584, 1.43, z + 0.012), "paint_frame", 0.0015)
    P.box((1.274, 1.456, 4.004), (1.586, 1.47, 4.516), "paint_frame", 0.003)
    P.box((1.586, 1.44, 4.004), (1.592, 1.47, 4.516), "paint_frame", 0.0015)
    P.cyl((1.268, 1.458, 4.26), (0, 0, 1), 0.006, 0.44, "raw_steel", n=8)
    P.box((1.582, 1.404, 4.24), (1.592, 1.464, 4.28), "raw_steel", 0.001)
    for z in (3.985, 4.512):
        P.box((1.38, 1.374, z), (1.48, 1.394, z + 0.023), "black_metal", 0.002)
    for (x, z) in ((1.31, 4.04), (1.55, 4.04), (1.31, 4.48), (1.55, 4.48)):
        P.box((x - 0.025, 1.154, z - 0.025), (x + 0.025, 1.16, z + 0.025), "paint_frame", 0.001)
    return P


def build_extra_axle():
    P = T.part("upg_extraAxle")
    # A lifting axle on air bags: its beam, twin wheels each side (round tyres, black wheels), bag columns
    # to a hanger frame bolted under the crossmember, the lift bag in the middle.
    zc = -1.7
    P.box((-0.8, 0.6, zc - 0.06), (0.8, 0.72, zc + 0.06), "black_metal", 0.006)
    for s in (1, -1):
        for xc in (s * 1.015, s * 1.385):
            P.sweep_ring(Vector((xc, 0.655, zc)), (1, 0, 0), [(0.25, -0.17), (0.4, -0.18), (0.45, -0.165), (0.475, -0.12), (0.475, 0.12), (0.45, 0.165), (0.4, 0.18), (0.25, 0.17)], "rubber", n=48)
            P.sweep_ring(Vector((xc, 0.655, zc)), (1, 0, 0), [(0.2, -0.15), (0.26, -0.16), (0.26, 0.16), (0.2, 0.15)], "black_metal", n=32)
            P.cyl((xc, 0.655, zc), (1, 0, 0), 0.2, 0.012, "black_metal", n=32)
        P.cyl((s * 0.81, 0.655, zc), (1, 0, 0), 0.08, 0.03, "raw_steel", n=16)
        cyl_x(P, s * 0.8, s * 1.592, 0.655, zc, 0.05, "raw_steel", n=16)
        # Air bag on a column from the beam to the hanger plate.
        P.cyl((s * 0.55, 0.866, zc - 0.1), (0, 1, 0), 0.1, 0.29, "rubber", n=24)
        for yy in (0.75, 0.98):
            P.cyl((s * 0.55, yy, zc - 0.1), (0, 1, 0), 0.105, 0.012, "black_metal", n=24)
        P.box((s * 0.43, 1.012, zc - 0.13), (s * 0.67, 1.12, zc + 0.13), "paint_frame", 0.003)
        for dz in (-0.09, 0.09):
            P.bolt((s * 0.55, 1.122, zc + dz), (0, 1, 0), "raw_steel", s=0.022, h=0.008)
    return P


def build_steering_dolly():
    P = T.part("upg_steeringDolly")
    zc = -4.1
    # Steering arms on the axle's ends, the track rod across behind the axle, the ram from a bracket on
    # the beam's top, its bracket bolted to the spring carrier (frame).
    for s in (1, -1):
        P.box((s * 0.7, 0.68, zc - 0.27), (s * 0.78, 0.74, zc + 0.04), "paint_frame", 0.004)
        P.cyl((s * 0.74, 0.71, zc - 0.24), (0, 1, 0), 0.03, 0.07, "raw_steel", n=12)
    cyl_x(P, -0.76, 0.76, 0.71, zc - 0.24, 0.02, "raw_steel", n=12)
    P.box((-0.2, 0.9, zc - 0.12), (0.2, 0.93, zc + 0.12), "paint_frame", 0.002)
    for s in (1, -1):
        P.box((s * 0.2, 0.9, zc - 0.03), (s * 0.85, 0.93, zc + 0.03), "paint_frame", 0.002)
        for dz in (-0.07, 0.07):
            P.bolt((s * 0.15, 0.93, zc + dz), (0, 1, 0), "raw_steel", s=0.019, h=0.008)
    P.cyl((0.08, 0.84, zc - 0.17), (0, 0, 1), 0.04, 0.34, "black_metal", n=16)
    P.cyl((0.08, 0.84, zc + 0.11), (0, 0, 1), 0.015, 0.2, "raw_steel", n=10)
    P.box((0.06, 0.88, zc - 0.03), (0.1, 0.9, zc + 0.03), "black_metal", 0.002)
    P.box((0.04, 0.8, zc - 0.36), (0.12, 0.88, zc - 0.33), "black_metal", 0.002)
    return P


def build_loading_winch():
    P = T.part("upg_loadingWinch")
    # A small petrol engine on a cradle under the deck's head, its chain case to the winch: the cradle's
    # top plate bolted under the deck's crossmember.
    P.box((-0.58, 0.96, 2.02), (0.58, 0.98, 2.78), "paint_frame", 0.003)
    for s in (1, -1):
        P.box((s * 0.52, 0.46, 2.04), (s * 0.56, 0.958, 2.12), "paint_frame", 0.002)
        P.box((s * 0.52, 0.46, 2.68), (s * 0.56, 0.958, 2.76), "paint_frame", 0.002)
        P.box((s * 0.52, 0.46, 2.04), (s * 0.56, 0.5, 2.76), "paint_frame", 0.002)
        for z in (2.07, 2.73):
            P.bolt((s * 0.5, 0.98, z), (0, 1, 0), "raw_steel", s=0.019, h=0.008)
    P.box((-0.52, 0.5, 2.1), (0.52, 0.52, 2.7), "paint_frame", 0.002)
    # Engine: crankcase, cylinder with fins (flat plates), tank on top, recoil starter, exhaust box.
    P.box((-0.5, 0.52, 2.1), (-0.08, 0.8, 2.62), "paint", 0.006)
    P.box((-0.46, 0.802, 2.18), (-0.14, 0.92, 2.5), "paint", 0.006)
    for k in range(6):
        y = 0.62 + k * 0.025
        P.box((-0.08, y, 2.28), (0.04, y + 0.008, 2.52), "black_metal", 0.001)
    P.box((-0.06, 0.6, 2.28), (0.04, 0.82, 2.52), "black_metal", 0.004)
    P.box((-0.5, 0.66, 2.622), (-0.42, 0.72, 2.74), "raw_steel", 0.003)
    # Chain case and the drive's sprockets (round) to the winch shaft.
    P.box((0.06, 0.5, 2.2), (0.1, 0.92, 2.6), "paint_frame", 0.003)
    P.box((0.44, 0.5, 2.2), (0.48, 0.92, 2.6), "paint_frame", 0.003)
    P.cyl((0.27, 0.72, 2.4), (1, 0, 0), 0.14, 0.336, "raw_steel", n=24)
    P.cyl((0.27, 0.72, 2.4), (1, 0, 0), 0.146, 0.3, "raw_steel", n=24)
    P.cyl((0.08, 0.72, 2.4), (1, 0, 0), 0.05, 0.03, "raw_steel", n=6)
    P.cyl((-0.01, 0.71, 2.4), (1, 0, 0), 0.1, 0.1, "black_metal", n=20)
    return P


# ---------------------------------------------------------------------------------------------------------
def wheel_parts():
    """The six wheels, each built about a hub at z = 0 (its mesh is the same whichever axle it is on, so the
    three left and three right files are the same bytes)."""
    out = []
    for i in range(6):
        P = part("wheel%d" % i)
        P.pivot.z = 0.0
        build_wheel(P, 1.0 if i % 2 == 0 else -1.0)
        out.append(P)
    return out


BUILDERS = {
    "fixed": build_fixed, "shell": build_shell, "fixtures": build_fixtures,
    "upg_liftBlocks": build_lift_blocks, "upg_plankMounts": build_plank_mounts, "upg_workLamps": build_work_lamps,
    "upg_lockers": build_lockers, "upg_extraAxle": build_extra_axle, "upg_steeringDolly": build_steering_dolly,
    "upg_loadingWinch": build_loading_winch,
}


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    render = argv[argv.index("--render") + 1] if "--render" in argv else None
    only = set(argv[argv.index("--only") + 1].split(",")) if "--only" in argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []
    for pid, fn in BUILDERS.items():
        if only is None or pid in only:
            parts.append(fn())
    for i in range(3):
        for pid, s in (("axle%d" % i, None),):
            if only is None or pid in only:
                P = T.part(pid)
                build_axle(P, i == 0)
                parts.append(P)
    for i in range(6):
        pid = "spring%d" % i
        if only is None or pid in only:
            P = T.part(pid)
            build_spring(P, 1 if i % 2 == 0 else -1)
            parts.append(P)
    for P in wheel_parts():
        if only is None or P.id in only:
            parts.append(P)
    objs = {P.id: P.build() for P in parts}
    out = os.path.join(T.out, "parts")
    os.makedirs(out, exist_ok=True)
    for pid, ob in objs.items():
        ob.location = (0, 0, 0)
        kv.finish_mesh(ob, WHEEL_COLOURS if pid.startswith("wheel") else T.colours(pid))
        kv.export(ob, pid, out)
        print("%-18s %7d triangles" % (pid, kv.stats(ob)[0]))
    if render:
        for P in parts:
            objs[P.id].location = kv.kit.D(*part(P.id).pivot)
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(render, "sixty_rebuild.blend"))


if __name__ == "__main__":
    main()

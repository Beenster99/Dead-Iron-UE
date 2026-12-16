"""The Wetherby Drover's fit-out from the person's feedback of 15 Dec 2026 (Tools/vehicles/rebuild/drover_fit.py has
the list and the numbers): built by drover.py, in the same raw industrial style (flat plate, box and channel
section, bolts and welds; round only where the real thing is round).

  crane_*            the turret, the box-section boom and its stage, the head with its sheave, and the luffing
                     ram (cylinder and rod: two meshes the game turns about their pins as the boom goes up);
  drover_leg*/foot*  each stabiliser leg's inner beam with its jack, and the jack's ram with its pad;
  lockerDoor*        the six top-hinged locker doors;
  spareWheel         a road wheel stood up behind the cab;
  in `fixed`         the outrigger boxes, the legs' control boxes, the remote's holder, the side carriers on the
                     bed's side boards, the fuel tank's and battery box's hangers, the cab steps at the door's
                     handle end, the spare's carrier, the boom's rest.
"""
import math
import os
import sys

from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.normpath(os.path.join(HERE, "..")))
import drover_fit as F  # noqa: E402
import kit_running as kr  # noqa: E402
import kit_vehicle as kv  # noqa: E402


def V(p):
    return Vector(p)


# ---------------------------------------------------------------------------------------------------------
# Locker doors: a folded steel door (outer skin with a pressed field, its edges turned in, a hat-section
# stiffener frame inside), the moving leaf and knuckles of the piano hinge along its top, the two hinge
# bolts, a recessed paddle handle with its lock barrel near the bottom edge (it lifts from there).
# ---------------------------------------------------------------------------------------------------------
def build_locker_door(P, s, k):
    X = lambda x: s * x  # noqa: E731
    za, zb = F.BAYS[k]
    a, b = za + 0.006, zb - 0.006
    y0, y1 = F.DOOR_Y
    xo, xi = F.DOOR_X, F.DOOR_X - 0.008
    P.box((X(xi), y0, a), (X(xo), y1, b), "paint", 0.001)
    # The pressed field (raised 4 mm) inside a 4 cm border.
    P.hull([(X(x), y, z) for (x, ya, yb, za_, zb_) in ((xo, y0 + 0.04, y1 - 0.05, a + 0.04, b - 0.04), (xo + 0.004, y0 + 0.05, y1 - 0.06, a + 0.05, b - 0.05))
            for y in (ya, yb) for z in (za_, zb_)], "paint", 0.0008)
    # Edges folded in (the return flange round the door) and the stiffener frame inside.
    for (yy0, yy1, zz0, zz1) in ((y0, y0 + 0.004, a, b), (y1 - 0.004, y1, a, b), (y0, y1, a, a + 0.004), (y0, y1, b - 0.004, b)):
        P.box((X(xi - 0.022), yy0, zz0), (X(xi), yy1, zz1), "paint", 0.0006)
    for (yy0, yy1, zz0, zz1) in ((y0 + 0.05, y0 + 0.08, a + 0.04, b - 0.04), (y1 - 0.08, y1 - 0.05, a + 0.04, b - 0.04),
                                 (y0 + 0.08, y1 - 0.08, a + 0.04, a + 0.07), (y0 + 0.08, y1 - 0.08, b - 0.07, b - 0.04)):
        P.box((X(xi - 0.016), yy0, zz0), (X(xi), yy1, zz1), "paint", 0.001)
    P.beam((X(xi - 0.008), y0 + 0.08, a + 0.07), (X(xi - 0.008), y1 - 0.08, b - 0.07), 0.025, 0.012, "paint", up=(s, 0, 0))
    # The hinge's moving leaf (on the door's top edge, outside) and its knuckles round the pin.
    hx, hy = F.HINGE
    P.box((X(xo), y1 - 0.030, a + 0.01), (X(xo + 0.0025), y1 - 0.002, b - 0.01), "raw_steel", 0.0004)
    n = 6
    seg = (b - a - 0.02) / (2 * n)
    for i in range(n):
        z0 = a + 0.01 + seg * (2 * i + 1)
        P.cyl((X(hx), hy, z0 + seg / 2), (0, 0, 1), 0.0055, seg - 0.001, "raw_steel", n=10)
    for q in [V(F.door_pivot(s, k)) + V(bb) for bb in P_bolts(P, s, k)]:
        P.bolt((X(xo + 0.0025), q.y, q.z), (s, 0, 0), "raw_steel", s=0.010, h=0.004, stud=0, washer=False)
    # Paddle handle in a pressed cup near the bottom, the lock barrel beside it; a rubber buffer each corner.
    zc = (a + b) / 2
    P.box((X(xo), y0 + 0.055, zc - 0.075), (X(xo + 0.003), y0 + 0.115, zc + 0.075), "black_metal", 0.001)
    P.box((X(xo + 0.003), y0 + 0.068, zc - 0.058), (X(xo + 0.009), y0 + 0.098, zc + 0.058), "raw_steel", 0.0015)
    P.cyl((X(xo + 0.003), y0 + 0.083, zc + 0.10), (s, 0, 0), 0.009, 0.007, "raw_steel", n=14, centred=False)
    P.box((X(xo + 0.0095), y0 + 0.0815, zc + 0.096), (X(xo + 0.0105), y0 + 0.0845, zc + 0.104), "black_metal", 0.0)
    for z in (a + 0.06, b - 0.06):
        P.cyl((X(xi - 0.016), y0 + 0.065, z), (-s, 0, 0), 0.008, 0.006, "rubber", n=10, centred=False)


def P_bolts(P, s, k):
    return [b for b in F.door_entry(s, k, {})["bolts"]]


# ---------------------------------------------------------------------------------------------------------
# The locker carcass's own new bits (drover.py build_lockers calls this): rubber seals round each opening,
# the hinge's fixed leaf along each bay's top, the doors' stay catches, a ribbed rubber mat on each floor.
# ---------------------------------------------------------------------------------------------------------
def locker_trim(P, s):
    X = lambda x: s * x  # noqa: E731
    hx, hy = F.HINGE
    for k, (za, zb) in enumerate(F.BAYS):
        # Seal: a rubber D round the opening's frame.
        for (y0, y1, z0, z1) in ((1.531, 1.542, za, zb), (2.108, 2.12, za, zb), (1.531, 2.12, za, za + 0.011), (1.531, 2.12, zb - 0.011, zb)):
            P.box((X(1.236), y0, z0), (X(1.2435), y1, z1), "rubber", 0.0015)
        # Hinge: the fixed leaf on the frame's top edge, its knuckles between the door's.
        P.box((X(1.2435), 2.118, za + 0.016), (X(1.258), 2.124, zb - 0.016), "raw_steel", 0.0004)
        n = 6
        seg = (zb - za - 0.032) / (2 * n)
        for i in range(n):
            z0 = za + 0.016 + seg * (2 * i)
            P.cyl((X(hx), hy, z0 + seg / 2), (0, 0, 1), 0.0055, seg - 0.001, "raw_steel", n=10)
        P.cyl((X(hx), hy, (za + zb) / 2), (0, 0, 1), 0.0025, zb - za - 0.03, "raw_steel", n=8)
        # The floor mat: ribbed rubber.
        P.box((X(0.735), 1.530, za + 0.004), (X(1.234), 1.536, zb - 0.004), "rubber", 0.001)
        for i in range(7):
            x = 0.76 + i * (1.21 - 0.76) / 6
            P.box((X(x - 0.006), 1.536, za + 0.02), (X(x + 0.006), 1.541, zb - 0.02), "rubber", 0.0008)
        # The stay's catch on the side wall (the door stays up on its stay).
        P.box((X(1.20), 2.05, za + 0.012), (X(1.236), 2.07, za + 0.016), "raw_steel", 0.0005)


# ---------------------------------------------------------------------------------------------------------
# Spare wheel: her road wheel (kit_running), stood up on its carrier behind the cab, facing back.
# ---------------------------------------------------------------------------------------------------------
def build_spare(T, tyre_r, tyre_w, rim_r):
    P = T.part("spareWheel")
    c = V(F.SPARE)
    studs = [tuple(c + V(b)) for b in T.parts["spareWheel"]["bolts"]]
    kr.build_wheel(P, tuple(c), 1.0, tyre_r, tyre_w, rim_r=rim_r, studs=studs, hub_face=F.SPARE_HUB, axis=(0, 0, -1))
    return P


# ---------------------------------------------------------------------------------------------------------
# The crane. Every mesh is drawn as she stands stowed: the boom folded forward over her bed, its stage run out,
# the head's sheave at drover_fit.SHEAVE. Column, boom, stage and head about the slewing ring's middle; the ram
# about its base pin, the rod about its pin on the boom (the game turns those two to meet as the boom luffs).
# ---------------------------------------------------------------------------------------------------------
CRANE_TAGS = ["paint", "paint_frame", "raw_steel", "black_metal", "rubber"]


def _frame():
    u = V(F.boom_dir())
    n = V((0.0, u.z, -u.y))      # up, square to the boom
    x = V((1.0, 0.0, 0.0))
    return u, n, x


def boom_box(P, s0, s1, w, h, tag, bevel=0.003, off=0.0):
    u, n, x = _frame()
    a = V(F.along(s0)) - n * off
    b = V(F.along(s1)) - n * off
    P.obox((a + b) / 2, x, n, u, (w / 2, h / 2, (s1 - s0) / 2), tag, bevel)


def stitch(P, a, b, tag, w, h, n, every=0.45, run=0.08):
    """Stitch welds along a seam: short beads every so often (a box boom's corner seams; a full-length bead costs
    tens of thousands of triangles for what reads the same)."""
    a, b = V(a), V(b)
    L = (b - a).length
    d = (b - a) / L
    k = max(1, int(L / every))
    for i in range(k + 1):
        c = a + d * (L * i / k)
        P.weld(c - d * run / 2, c + d * run / 2, tag, w=w, h=h, n=n)


def build_crane(T):
    piv = F.PIVOT
    cols = {s["tag"]: s.get("color", [0.5] * 3) for s in T.parts["fixtures"]["surfaces"]}
    for t, c in (("rubber", [0.0137, 0.0144, 0.0152]), ("black_metal", [0.0244, 0.0283, 0.0267])):
        cols.setdefault(t, c)
    u, n, x = _frame()
    out = {}

    # --- Column: the turret on the slewing ring. A slewing-ring cover with its bolt circle, the turret box
    # (side plates with lightening holes, front and back plates, a sloped top), the foot pin's cheeks with their
    # bosses and the pin, the ram's base lugs, the control valve block with its levers on the right side, the
    # oil tank on the left, hoses.
    C = kv.Part("crane_column", piv, CRANE_TAGS)
    y0 = piv[1]
    zc = piv[2]
    C.cyl((0, y0, zc), (0, 1, 0), 0.44, 0.05, "paint", n=48, centred=False, bevel=0.003)
    for i in range(24):
        t = 2 * math.pi * (i + 0.5) / 24
        C.bolt((0.40 * math.cos(t), y0 + 0.05, zc + 0.40 * math.sin(t)), (0, 1, 0), "raw_steel", s=0.018, h=0.008, stud=0.006)
    yt = y0 + 0.05
    fp = V(F.FOOT_PIN)
    zf, zr = zc - 0.42, zc + 0.30           # the turret's back and front
    for sx in (1, -1):
        xa = sx * 0.21
        # Side plate: up to the foot pin at the back, down to the ram lugs at the front.
        C.hull([(xa + dx, y, z) for dx in (-0.006, 0.006) for (y, z) in ((yt, zf), (yt, zr), (y0 + 0.38, zr), (fp.y + 0.10, fp.z + 0.12), (fp.y + 0.10, zf))],
               "paint", 0.003)
        C.cyl((sx * 0.222, fp.y, fp.z), (sx, 0, 0), 0.075, 0.022, "paint", n=24, centred=False)
        C.cyl((sx * 0.244, fp.y, fp.z), (sx, 0, 0), 0.034, 0.012, "raw_steel", n=16, centred=False)
        C.cyl((sx * 0.21, yt + 0.16, zc - 0.07), (sx, 0, 0), 0.07, 0.008, "paint_frame", n=20, centred=False)   # lightening hole cover
        C.weld((xa, yt, zf), (xa, yt, zr), "paint", n=(sx, 1, 0))
    C.box((-0.204, yt, zr - 0.012), (0.204, y0 + 0.38, zr), "paint", 0.002)
    C.box((-0.204, yt, zf), (0.204, fp.y + 0.10, zf + 0.012), "paint", 0.002)
    C.hull([(xx, y, z) for xx in (-0.204, 0.204) for (y, z) in ((y0 + 0.38, zr), (y0 + 0.392, zr), (fp.y + 0.10, fp.z + 0.10), (fp.y + 0.112, fp.z + 0.10))], "paint", 0.002)
    C.cyl((0, fp.y, fp.z), (1, 0, 0), 0.028, 0.50, "raw_steel", n=16)
    for sx in (1, -1):
        C.bolt((sx * 0.252, fp.y, fp.z), (sx, 0, 0), "raw_steel", s=0.030, h=0.012, stud=0.01)
    rb = V(F.RAM_BASE)
    for sx in (1, -1):
        C.hull([(sx * 0.07 + dx, y, z) for dx in (-0.008, 0.008) for (y, z) in ((yt, rb.z - 0.08), (yt, rb.z + 0.08), (rb.y + 0.05, rb.z + 0.05), (rb.y + 0.05, rb.z - 0.05))], "paint", 0.002)
        C.cyl((sx * 0.07, rb.y, rb.z), (1, 0, 0), 0.045, 0.016, "paint", n=20)
    C.cyl((0, rb.y, rb.z), (1, 0, 0), 0.022, 0.19, "raw_steel", n=14)
    # Valve block and levers (her right, -x), the oil tank (her left), the hoses between.
    C.box((-0.30, yt + 0.12, zc - 0.20), (-0.216, yt + 0.30, zc + 0.12), "black_metal", 0.003)
    for i in range(4):
        z = zc - 0.16 + i * 0.08
        C.cyl((-0.30, yt + 0.27, z), (-1, 0.5, 0), 0.008, 0.20, "raw_steel", n=8, centred=False)
        C.cyl(V((-0.30, yt + 0.27, z)) + V((-1, 0.5, 0)).normalized() * 0.20, (-1, 0.5, 0), 0.016, 0.05, "black_metal", n=10, centred=False)
    C.box((0.216, yt + 0.06, zc - 0.30), (0.33, yt + 0.40, zc + 0.10), "paint", 0.004)
    C.cyl((0.27, yt + 0.40, zc - 0.20), (0, 1, 0), 0.03, 0.03, "black_metal", n=12, centred=False)
    for (xa, za_) in ((-0.21, zc - 0.05), (-0.21, zc + 0.05)):
        C.beam((xa, yt + 0.12, za_), (xa + 0.06, yt + 0.02, za_ + 0.20), 0.018, 0.018, "rubber", up=(1, 0, 0))
    out["crane_column"] = C

    # --- Boom: the outer box section from just behind the foot pin, its foot boss round the pin, the ram's
    # lugs under it, a mouth collar with wear pads, rivet-like welds along its seams, a hose run on its side.
    B = kv.Part("crane_boom", piv, CRANE_TAGS)
    s0, s1 = F.BOOM_S
    boom_box(B, s0, s1, F.BOOM_W, F.BOOM_H, "paint")
    B.cyl(fp, (1, 0, 0), 0.10, 0.20, "paint", n=24)
    B.cyl(fp, (1, 0, 0), 0.04, 0.214, "raw_steel", n=16)
    rp = V(F.RAM_PIN)
    for sx in (1, -1):
        B.hull([V((sx * 0.07 + dx, 0, 0)) + V(F.along(sv, off)) for dx in (-0.008, 0.008) for (sv, off) in ((F.RAM_AT - 0.14, 0.13), (F.RAM_AT + 0.14, 0.13), (F.RAM_AT + 0.05, F.RAM_DROP + 0.05), (F.RAM_AT - 0.05, F.RAM_DROP + 0.05))],
               "paint", 0.002)
        B.cyl((sx * 0.07, rp.y, rp.z), (1, 0, 0), 0.042, 0.016, "paint", n=20)
    B.cyl(rp, (1, 0, 0), 0.02, 0.19, "raw_steel", n=14)
    m0 = V(F.along(s1 - 0.10))
    B.obox(m0 + u * 0.05, x, n, u, (F.BOOM_W / 2 + 0.012, F.BOOM_H / 2 + 0.012, 0.05), "paint", 0.003)
    for (dx, dn) in ((0.0, F.BOOM_H / 2 - 0.004), (0.0, -F.BOOM_H / 2 + 0.004)):
        B.obox(V(F.along(s1 - 0.02)) + n * dn, x, n, u, (F.STAGE_W / 2 - 0.02, 0.008, 0.03), "black_metal", 0.001)
    for sx in (1, -1):
        for dn in (F.BOOM_H / 2, -F.BOOM_H / 2):
            a = V(F.along(s0 + 0.12)) + n * dn + x * sx * F.BOOM_W / 2
            b = V(F.along(s1 - 0.12)) + n * dn + x * sx * F.BOOM_W / 2
            stitch(B, a, b, "paint", 0.006, 0.0025, x * sx + n * (1 if dn > 0 else -1))
        # Stiffener ribs down each side.
        for sv in (0.5, 1.0, 1.9, 2.4):
            c = V(F.along(sv)) + x * sx * (F.BOOM_W / 2 + 0.004)
            B.obox(c, x, n, u, (0.004, F.BOOM_H / 2 - 0.01, 0.012), "paint", 0.001)
    # The hoses to the head along its right side, in clips.
    for k in range(2):
        a = V(F.along(s0 + 0.2)) + x * -(F.BOOM_W / 2 + 0.02 + 0.022 * k) + n * 0.06
        b = V(F.along(s1 - 0.15)) + x * -(F.BOOM_W / 2 + 0.02 + 0.022 * k) + n * 0.06
        B.cyl((a + b) / 2, (b - a), 0.009, (b - a).length, "rubber", n=8)
    for sv in (0.6, 1.4, 2.2):
        c = V(F.along(sv)) + x * -(F.BOOM_W / 2 + 0.03) + n * 0.06
        B.obox(c, x, n, u, (0.035, 0.016, 0.01), "black_metal", 0.001)
    out["crane_boom"] = B

    # --- Stage: the inner box, its wear pads at the back, its end welded into the head's block.
    S = kv.Part("crane_stage1", piv, CRANE_TAGS)
    t0, t1 = F.STAGE_S
    boom_box(S, t0, t1, F.STAGE_W, F.STAGE_H, "paint")
    for dn in (F.STAGE_H / 2 + 0.004, -F.STAGE_H / 2 - 0.004):
        S.obox(V(F.along(t0 + 0.06)) + n * dn, x, n, u, (F.STAGE_W / 2 - 0.02, 0.005, 0.05), "black_metal", 0.001)
    for sx in (1, -1):
        stitch(S, V(F.along(t0 + 0.05)) + x * sx * F.STAGE_W / 2 + n * F.STAGE_H / 2, V(F.along(t1 - 0.05)) + x * sx * F.STAGE_W / 2 + n * F.STAGE_H / 2,
               "paint", 0.005, 0.002, n)
    out["crane_stage1"] = S

    # --- Head: two cheek plates round the sheave, the sheave (round: a real pulley) with its groove, its pin and
    # nuts, a rope guard over it, the anti-two-block weight bracket, a lifting eye on top.
    H = kv.Part("crane_head", piv, CRANE_TAGS)
    sc = V(F.SHEAVE)
    s_s = F.SHEAVE_S
    for sx in (1, -1):
        pts = []
        for (sv, dn) in ((s_s - 0.32, 0.12), (s_s - 0.32, -0.12), (s_s + 0.03, 0.14), (s_s + 0.13, 0.06), (s_s + 0.13, -0.08), (s_s + 0.02, -0.14)):
            q = V(F.along(sv)) + n * dn
            pts += [q + x * sx * 0.052, q + x * sx * 0.064]
        H.hull(pts, "paint_frame", 0.002)
        H.bolt(sc + x * sx * 0.064, (sx, 0, 0), "raw_steel", s=0.030, h=0.012, stud=0.008)
        H.weld(V(F.along(s_s - 0.32)) + x * sx * F.STAGE_W / 2, V(F.along(s_s - 0.32)) + x * sx * 0.064, "paint_frame", n=u)
    H.obox(V(F.along(s_s - 0.30)), x, n, u, (F.STAGE_W / 2 + 0.006, F.STAGE_H / 2 + 0.006, 0.02), "paint_frame", 0.002)
    H.sweep_ring(sc, (1, 0, 0), [(0.03, -0.045), (F.SHEAVE_R, -0.045), (F.SHEAVE_R, -0.03), (F.SHEAVE_R - 0.018, -0.01), (F.SHEAVE_R - 0.018, 0.01),
                                 (F.SHEAVE_R, 0.03), (F.SHEAVE_R, 0.045), (0.03, 0.045)], "raw_steel", n=40)
    H.cyl(sc, (1, 0, 0), 0.02, 0.14, "raw_steel", n=14)
    g = V(F.along(s_s)) + n * (F.SHEAVE_R + 0.03)
    H.obox(g + u * 0.02, x, n, u, (0.048, 0.006, 0.11), "paint_frame", 0.001)
    H.tube(V(F.along(s_s - 0.15)) + n * 0.17, (1, 0, 0), 0.04, 0.022, 0.03, "raw_steel", n=16)
    out["crane_head"] = H

    # --- Ram: the cylinder from its base pin toward the boom's pin (as drawn), with its clevis, the gland
    # and hose ports; the rod from the boom's pin back into it, its eye round the pin.
    rb, rp = V(F.RAM_BASE), V(F.RAM_PIN)
    d = (rp - rb).normalized()
    R = kv.Part("crane_ram", F.RAM_BASE, CRANE_TAGS)
    R.cyl(rb + d * 0.06, d, 0.056, F.RAM_LEN - 0.06, "paint", n=24, centred=False)
    R.cyl(rb + d * (F.RAM_LEN - 0.03), d, 0.062, 0.03, "paint", n=24, centred=False)
    R.cyl(rb + d * 0.06, d, 0.064, 0.03, "paint", n=24, centred=False)
    R.hull([rb + V((dx, 0, 0)) + d * a + (V((0, d.z, -d.y)) * b) for dx in (-0.05, 0.05) for a in (-0.04, 0.08) for b in (-0.04, 0.04)], "paint", 0.003)
    R.tube(rb, (1, 0, 0), 0.042, 0.022, 0.10, "paint", n=16)
    for a in (0.14, F.RAM_LEN - 0.08):
        q = rb + d * a + V((0, d.z, -d.y)) * 0.06
        R.cyl(q, V((0, d.z, -d.y)), 0.014, 0.02, "raw_steel", n=10, centred=False)
    out["crane_ram"] = R
    D = kv.Part("crane_rod", F.RAM_PIN, CRANE_TAGS)
    D.cyl(rp - d * 0.05, -d, 0.032, F.ROD_LEN - 0.05, "raw_steel", n=20, centred=False, bevel=0.001)
    D.tube(rp, (1, 0, 0), 0.042, 0.021, 0.09, "raw_steel", n=16)
    D.cyl(rp - d * 0.05, -d, 0.045, 0.02, "raw_steel", n=16, centred=False)
    out["crane_rod"] = D
    return out, cols


# ---------------------------------------------------------------------------------------------------------
# Legs. Each leg's beam mesh (`drover_leg..`): the inner box beam from inside the outer box out to its end plate,
# the jack's square body welded to the end plate with its gussets, the top cap with the hose fitting, a yellow
# and black stripe on the body. Its foot mesh (`drover_foot..`): the ram's square inner tube and its swivel pad.
# ---------------------------------------------------------------------------------------------------------
LEG_TAGS = ["paint_frame", "raw_steel", "black_metal", "rubber", "paint_yellow"]


def build_legs():
    out = {}
    for end in ("F", "R"):
        z = F.LEG_Z[end]
        for side in (1, -1):
            X = lambda q: side * q  # noqa: E731
            leg, foot = F.leg_names(end, side)
            L = kv.Part("drover_" + leg, [X(F.JACK_X), F.LEG_Y, z], LEG_TAGS)
            bw, bh = F.BEAM
            L.box((X(F.BEAM_X[0]), F.LEG_Y - bh / 2, z - bw / 2), (X(F.BEAM_X[1]), F.LEG_Y + bh / 2, z + bw / 2), "paint_frame", 0.003)
            L.box((X(F.BEAM_X[1]), F.LEG_Y - bh / 2 - 0.02, z - bw / 2 - 0.02), (X(F.BEAM_X[1] + 0.015), F.LEG_Y + bh / 2 + 0.02, z + bw / 2 + 0.02), "paint_frame", 0.002)
            jw = F.JACK_W / 2
            jx0, jx1 = F.JACK_X - jw, F.JACK_X + jw
            L.box((X(jx0), F.JACK_Y[0], z - jw), (X(jx1), F.JACK_Y[1], z + jw), "paint_frame", 0.003)
            L.box((X(jx0 - 0.008), F.JACK_Y[1], z - jw - 0.008), (X(jx1 + 0.008), F.JACK_Y[1] + 0.02, z + jw + 0.008), "paint_frame", 0.002)
            L.box((X(jx0 - 0.006), F.JACK_Y[0], z - jw - 0.006), (X(jx1 + 0.006), F.JACK_Y[0] + 0.03, z + jw + 0.006), "paint_frame", 0.002)
            for sz in (-1, 1):
                L.hull([(X(xx), y, z + sz * (bw / 2 - 0.004)) for (xx, y) in ((F.BEAM_X[1] + 0.015, F.LEG_Y + bh / 2), (F.BEAM_X[1] + 0.015, F.LEG_Y + bh / 2 + 0.12), (jx0, F.LEG_Y + bh / 2 + 0.12), (jx0, F.LEG_Y + bh / 2))]
                       + [(X(xx), y, z + sz * (bw / 2 - 0.012)) for (xx, y) in ((F.BEAM_X[1] + 0.015, F.LEG_Y + bh / 2), (jx0, F.LEG_Y + bh / 2 + 0.12))], "paint_frame", 0.001)
            L.cyl((X(F.JACK_X), F.JACK_Y[1] + 0.02, z), (0, 1, 0), 0.018, 0.03, "raw_steel", n=6, centred=False)
            L.cyl((X(F.JACK_X), F.JACK_Y[1] + 0.05, z), (0, 1, 0), 0.012, 0.03, "black_metal", n=10, centred=False)
            # The warning stripes (it sticks out once run out).
            for i in range(4):
                ya = F.JACK_Y[0] + 0.06 + i * 0.06
                L.box((X(jx1), ya, z - jw), (X(jx1 + 0.0015), ya + 0.03, z + jw), "paint_yellow" if i % 2 == 0 else "black_metal", 0.0)
            for sz in (-1, 1):
                L.weld((X(F.BEAM_X[1] + 0.015), F.LEG_Y + bh / 2, z + sz * bw / 2), (X(jx0), F.LEG_Y + bh / 2, z + sz * bw / 2), "paint_frame", n=(0, 1, sz))
            out["drover_" + leg] = L
            Fo = kv.Part("drover_" + foot, [X(F.JACK_X), F.PAD_Y[0], z], LEG_TAGS)
            rw = F.RAM_W / 2
            Fo.box((X(F.JACK_X - rw), F.PAD_Y[1] + 0.02, z - rw), (X(F.JACK_X + rw), F.RAM_TOP, z + rw), "raw_steel", 0.002)
            Fo.cyl((X(F.JACK_X), F.PAD_Y[1] + 0.02, z), (0, -1, 0), 0.04, 0.02, "raw_steel", n=16, centred=False)   # the swivel ball's seat
            pw = F.PAD_W / 2
            Fo.box((X(F.JACK_X - pw), F.PAD_Y[0] + 0.006, z - pw), (X(F.JACK_X + pw), F.PAD_Y[1], z + pw), "paint_frame", 0.003)
            Fo.box((X(F.JACK_X - pw + 0.01), F.PAD_Y[0], z - pw + 0.01), (X(F.JACK_X + pw - 0.01), F.PAD_Y[0] + 0.006, z + pw - 0.01), "rubber", 0.002)
            for sx in (-1, 1):
                Fo.hull([(X(F.JACK_X + sx * pw * 0.8), F.PAD_Y[1], z + dz) for dz in (-0.006, 0.006)] + [(X(F.JACK_X + sx * 0.03), F.PAD_Y[1] + 0.02, z + dz) for dz in (-0.006, 0.006)], "paint_frame", 0.0)
                Fo.hull([(X(F.JACK_X + dx), F.PAD_Y[1], z + sx * pw * 0.8) for dx in (-0.006, 0.006)] + [(X(F.JACK_X + dx), F.PAD_Y[1] + 0.02, z + sx * 0.03) for dx in (-0.006, 0.006)], "paint_frame", 0.0)
            out["drover_" + foot] = Fo
    return out


# ---------------------------------------------------------------------------------------------------------
# In `fixed`.
# ---------------------------------------------------------------------------------------------------------
def leg_boxes(S):
    """The outrigger boxes through her frame: box section, end collars, the frame rails' gusset plates, the
    hydraulic lines to them."""
    for end in ("F", "R"):
        z = F.LEG_Z[end]
        bz, by = F.BOX
        S.box((-1.30, F.LEG_Y - by / 2, z - bz / 2), (1.30, F.LEG_Y + by / 2, z + bz / 2), "paint_frame", 0.003)
        for sx in (1, -1):
            S.box((sx * 1.28, F.LEG_Y - by / 2 - 0.015, z - bz / 2 - 0.015), (sx * 1.31, F.LEG_Y + by / 2 + 0.015, z + bz / 2 + 0.015), "paint_frame", 0.002)
            for sz in (-1, 1):
                S.box((sx * 0.37, 0.80, z + sz * (bz / 2)), (sx * 0.49, 1.10, z + sz * (bz / 2 + 0.008)), "paint_frame", 0.001)
                for (y, xo) in ((0.84, 0.39), (1.06, 0.39), (0.84, 0.47), (1.06, 0.47)):
                    S.bolt((sx * xo, y, z + sz * (bz / 2 + 0.008)), (0, 0, sz), "raw_steel", s=0.014, h=0.006, stud=0.004)
            # Its hose out to the jack's top (a loop that lets it run out).
            S.cyl((sx * 0.9, F.LEG_Y + by / 2 + 0.012, z), (1, 0, 0), 0.010, 0.70, "rubber", n=8)
        S.weld((0.49, F.LEG_Y + by / 2, z - bz / 2), (1.28, F.LEG_Y + by / 2, z - bz / 2), "paint_frame", n=(0, 1, -1))


def control_boxes(S):
    """The legs' control boxes, one each side on the bed's side board: a yellow box with a hinged rain cover, a
    green UP button over a red DOWN one in guard rings, a white plate between, a hose gland under it."""
    for side in (1, -1):
        X = lambda q: side * q  # noqa: E731
        (x0, x1), (y0, y1), (z0, z1) = F.CTRL["x"], F.CTRL["y"], F.CTRL["z"]
        S.box((X(x0), y0, z0), (X(x1), y1, z1), "paint_yellow", 0.004)
        S.hull([(X(x), y, z) for x in (x0 + 0.01, x1 + 0.012) for y in (y1 + 0.004, y1 + 0.016) for z in (z0 - 0.008, z1 + 0.008)], "paint_yellow", 0.002)
        for (y, tag) in ((F.BUTTON_UP_Y, "knob_green"), (F.BUTTON_DOWN_Y, "knob_red")):
            S.tube((X(x1), y, F.CTRL_Z), (side, 0, 0), F.BUTTON_R + 0.012, F.BUTTON_R + 0.002, 0.024, "black_metal", n=20)
            S.cyl((X(x1), y, F.CTRL_Z), (side, 0, 0), F.BUTTON_R, 0.014, tag, n=24, centred=False, bevel=0.003)
        S.box((X(x1), 1.271, z0 + 0.02), (X(x1 + 0.002), 1.289, z1 - 0.02), "label_white", 0.0)
        # Black lettering bars on the plate (LEGS) and arrows by the buttons.
        for i in range(4):
            za = z0 + 0.04 + i * 0.026
            S.box((X(x1 + 0.002), 1.275, za), (X(x1 + 0.0026), 1.285, za + 0.016), "black_metal", 0.0)
        for (y, up) in ((F.BUTTON_UP_Y, 1), (F.BUTTON_DOWN_Y, -1)):
            tip = V((X(x1 + 0.0005), y + up * 0.02, z1 - 0.028))
            S.hull([tip, tip + V((0, -up * 0.025, -0.012)), tip + V((0, -up * 0.025, 0.012)), tip + V((X(0.0015), 0, 0))], "black_metal", 0.0)
        S.cyl((X((x0 + x1) / 2), y0, F.CTRL_Z), (0, -1, 0), 0.012, 0.03, "black_metal", n=10, centred=False)
        for (y, z) in ((y0 + 0.015, z0 + 0.015), (y0 + 0.015, z1 - 0.015), (y1 - 0.015, z0 + 0.015), (y1 - 0.015, z1 - 0.015)):
            S.bolt((X(x1), y, z), (side, 0, 0), "raw_steel", s=0.009, h=0.003, stud=0, washer=False)


def remote_holder(S):
    """The crane remote's holder on her bed's left side board: a yellow back plate bolted on, a deep cup the
    remote stands in (rubber lined, open at the top, a slot for its aerial), a black and yellow sign above."""
    (x0, x1), (y0, y1), (z0, z1) = F.HOLDER["x"], F.HOLDER["y"], F.HOLDER["z"]
    r = V(F.REMOTE_AT)
    S.box((x0, y0, z0), (x0 + 0.008, y1, z1), "paint_yellow", 0.002)
    cup_y = r.y - 0.14 - 0.012
    S.box((x0, cup_y - 0.012, z0 + 0.012), (x1, cup_y, z1 - 0.012), "paint_yellow", 0.002)       # floor
    for sz in (-1, 1):
        S.box((x0, cup_y - 0.012, r.z + sz * 0.050), (x1, r.y + 0.04, r.z + sz * 0.062), "paint_yellow", 0.002)   # walls
    S.box((x1 - 0.010, cup_y - 0.012, z0 + 0.012), (x1, r.y - 0.02, z1 - 0.012), "paint_yellow", 0.002)  # front lip
    for sz in (-1, 1):
        S.box((x0 + 0.008, cup_y, r.z + sz * 0.046), (x1 - 0.010, r.y + 0.03, r.z + sz * 0.050), "rubber", 0.001)
    S.box((x0 + 0.008, cup_y, r.z - 0.046), (x0 + 0.012, r.y + 0.03, r.z + 0.046), "rubber", 0.001)
    # The sign: yellow and black chevrons over a white plate with dark lettering bars.
    S.box((x0 + 0.008, r.y + 0.08, z0 + 0.005), (x0 + 0.011, y1 - 0.005, z1 - 0.005), "label_white", 0.0)
    for i in range(5):
        za = z0 + 0.02 + i * 0.03
        S.box((x0 + 0.011, y1 - 0.06, za), (x0 + 0.0115, y1 - 0.035, za + 0.02), "black_metal", 0.0)
    for i in range(4):
        za = z0 + 0.025 + i * 0.036
        S.box((x0 + 0.011, r.y + 0.10, za), (x0 + 0.0115, r.y + 0.13, za + 0.026), "black_metal", 0.0)
    for (y, z) in ((y0 + 0.02, z0 + 0.02), (y0 + 0.02, z1 - 0.02), (y1 - 0.02, z0 + 0.02), (y1 - 0.02, z1 - 0.02)):
        S.bolt((x0 + 0.008, y, z), (1, 0, 0), "raw_steel", s=0.010, h=0.004, stud=0, washer=False)


def side_carriers(S):
    """The black carriers for long things (a plank, a bar, a ladder) along her sides: L-brackets bolted to the
    bed's side boards under the lockers, their arms out level and lipped, clear of the locker doors."""
    for side in (1, -1):
        X = lambda q: side * q  # noqa: E731
        for z in (-2.05, -1.20, -0.35):
            S.box((X(1.250), 1.31, z - 0.03), (X(1.262), 1.48, z + 0.03), "black_metal", 0.001)          # foot on the board
            S.box((X(1.262), 1.31, z - 0.03), (X(1.42), 1.325, z + 0.03), "black_metal", 0.001)          # arm
            S.box((X(1.408), 1.325, z - 0.03), (X(1.42), 1.39, z + 0.03), "black_metal", 0.001)          # lip
            S.hull([(X(1.262), y, z + dz) for y in (1.325, 1.43) for dz in (-0.004, 0.004)] + [(X(1.33), 1.325, z + dz) for dz in (-0.004, 0.004)], "black_metal", 0.0)
            for y in (1.36, 1.45):
                S.bolt((X(1.262), y, z), (side, 0, 0), "raw_steel", s=0.010, h=0.004, stud=0.003)
            S.box((X(1.27), 1.325, z - 0.028), (X(1.40), 1.329, z + 0.028), "rubber", 0.0)


def hangers(S):
    """The fuel tank and the battery box were hung in the air: each now sits in two steel cradles bolted to the
    frame rail's web (a plate on the rail, a drop and a cradle arm under it with a lip, a diagonal brace), its
    straps over the top bolted to the cradles."""
    def cradle(sx, z, x_out, y_bot, y_top):
        X = lambda q: sx * q  # noqa: E731
        S.box((X(0.48), 0.80, z - 0.035), (X(0.492), 1.08, z + 0.035), "paint_frame", 0.001)            # plate on the web
        for y in (0.85, 1.03):
            S.bolt((X(0.492), y, z), (sx, 0, 0), "raw_steel", s=0.014, h=0.006, stud=0.004)
        S.box((X(0.492), y_bot - 0.03, z - 0.03), (X(0.54), 0.84, z + 0.03), "paint_frame", 0.0015)      # the drop
        S.box((X(0.492), y_bot - 0.03, z - 0.03), (X(x_out + 0.012), y_bot, z + 0.03), "paint_frame", 0.0015)   # the arm
        S.box((X(x_out), y_bot, z - 0.03), (X(x_out + 0.012), y_bot + 0.08, z + 0.03), "paint_frame", 0.0015)  # its lip
        S.beam((X(0.52), 0.82, z), (X(x_out - 0.05), y_bot - 0.015, z), 0.03, 0.012, "paint_frame", up=(0, 0, 1))
        S.box((X(0.54), y_bot, z - 0.025), (X(x_out), y_bot + 0.006, z + 0.025), "rubber", 0.0)
        S.box((X(0.54), y_top, z - 0.022), (X(x_out + 0.004), y_top + 0.006, z + 0.022), "black_metal", 0.0)     # strap over
        S.box((X(x_out + 0.004), y_bot, z - 0.022), (X(x_out + 0.008), y_top + 0.006, z + 0.022), "black_metal", 0.0)
        S.bolt((X(x_out + 0.008), y_bot + 0.04, z), (sx, 0, 0), "raw_steel", s=0.012, h=0.006, stud=0.008)
    # Fuel tank (her left: x 0.62..1.22, y 0.30..0.70, z -1.45..-0.05, straps at z -1.2 and -0.3).
    for z in (-1.2, -0.3):
        cradle(1, z, 1.225, 0.30, 0.722)
    # Battery box (her right: x -1.144..-0.596, y 0.39..0.65, z -1.475..-0.925).
    for z in (-1.40, -1.0):
        cradle(-1, z, 1.148, 0.39, 0.652)


def cab_steps(S):
    """Her cab steps, moved to the door's handle end (the person: "on the handle end of the front doors, not the
    hinge end"). The cab stands over the front wheel, so the ladder hangs behind it under the cab's back corner:
    two channel stiles bolted to the bed's front, two grip-plate treads (the upper set back, as a ladder leans),
    a third tread on a bracket at the cab's floor by the door's back edge, and a grab rail on the bed's front
    post to hold while stepping across to the door."""
    for s in (1, -1):
        X = lambda x: s * x  # noqa: E731
        for (y, z0, z1) in ((0.62, 0.98, 1.27), (1.06, 0.80, 1.07), (1.48, 1.28, 1.52)):
            xa, xb = sorted((X(0.99), X(1.275)))
            S.box((xa, y, z0), (xb, y + 0.004, z1), "raw_steel", 0.001)
            S.box((xa, y - 0.03, z1 - 0.004), (xb, y + 0.004, z1), "raw_steel", 0.001)
            S.box((xa, y - 0.03, z0), (xb, y + 0.004, z0 + 0.004), "raw_steel", 0.001)
            n_x, n_z = 9, 8
            for i in range(n_x):
                for j in range(n_z):
                    x = xa + 0.018 + (xb - xa - 0.036) * (i + (0.5 if j % 2 else 0.0)) / n_x
                    if x > xb - 0.012:
                        continue
                    z = z0 + 0.016 + (z1 - z0 - 0.032) * j / (n_z - 1)
                    S.hull([(x - 0.009, y + 0.004, z), (x + 0.009, y + 0.004, z), (x, y + 0.004, z - 0.009), (x, y + 0.004, z + 0.009),
                            (x - 0.004, y + 0.011, z), (x + 0.004, y + 0.011, z), (x, y + 0.011, z - 0.004), (x, y + 0.011, z + 0.004)], "raw_steel", 0.0)
        # Stiles: channel, web out, from under the bed to below the lower tread, leaning back with the treads.
        for (zl, zt) in ((0.985, 0.805), (1.265, 1.065)):
            for x in (1.236, 1.262):
                S.beam((X(x), 0.58, zl), (X(x), 1.45, zt), 0.004, 0.032, "paint_frame", up=(0, 0, 1))
            S.beam((X(1.268), 0.58, zl), (X(1.268), 1.45, zt), 0.034, 0.005, "paint_frame", up=(1, 0, 0))
            S.box((X(1.20), 1.45, zt - 0.03), (X(1.275), 1.46, zt + 0.03), "paint_frame", 0.001)
            S.bolt((X(1.24), 1.45, zt), (0, -1, 0), "raw_steel", s=0.012, h=0.005, stud=0.004)
        # The top tread's bracket from the bed's front corner, under the cab's back corner.
        S.box((X(1.23), 1.34, 1.30), (X(1.25), 1.48, 1.50), "paint_frame", 0.001)
        S.beam((X(1.24), 1.36, 1.30), (X(1.24), 1.48, 1.49), 0.02, 0.006, "paint_frame", up=(1, 0, 0))
        # Grab rail: a round bar on two stand-offs from a box post standing on the deck's front corner, just behind
        # the cab's back corner (clear of the cab as it tilts).
        xa, xb = sorted((X(1.18), X(1.222)))
        S.box((xa, 1.50, 1.38), (xb, 2.42, 1.42), "paint_frame", 0.002)
        xa, xb = sorted((X(1.14), X(1.245)))
        S.box((xa, 1.50, 1.355), (xb, 1.51, 1.43), "paint_frame", 0.001)
        S.hull([(X(1.20), 1.51, z) for z in (1.395, 1.405)] + [(X(1.20), 1.62, z) for z in (1.395, 1.405)] + [(X(1.14), 1.51, z) for z in (1.395, 1.405)], "paint_frame", 0.0)
        for y in (1.62, 2.38):
            S.cyl((X(1.25), y, 1.40), (1, 0, 0), 0.012, 0.06, "raw_steel", n=10)
        S.cyl((X(1.28), 2.0, 1.40), (0, 1, 0), 0.016, 0.80, "raw_steel", n=14)


def spare_carrier(S):
    """The spare's carrier: a cross bar between the old uprights, its hub plate with the five studs the wheel
    goes on, a clamp bar with its handle."""
    c = V(F.SPARE)
    hz = c.z - F.SPARE_HUB      # the hub face (toward the cab)
    S.box((0.03, c.y - 0.04, hz + 0.002), (1.13, c.y + 0.04, hz + 0.05), "paint_frame", 0.002)
    S.cyl((c.x, c.y, hz + 0.002), (0, 0, 1), 0.20, 0.016, "paint_frame", n=32, centred=False)
    for (y, x) in ((c.y + 0.03, 0.05), (c.y + 0.03, 1.11), (c.y - 0.03, 0.05), (c.y - 0.03, 1.11)):
        S.bolt((x, y, hz + 0.05), (0, 0, -1), "raw_steel", s=0.014, h=0.005, stud=0.004)


def boom_rest(S):
    """The rest the folded boom lies on, behind the spare: a box post on a foot plate, a saddle with rubber pads."""
    u, n, x = _frame()
    zr = 0.52
    s_at = (zr - F.FOOT_PIN[2]) / u.z
    top = V(F.along(s_at)) - n * (F.BOOM_H / 2)
    S.box((-0.06, 1.50, zr - 0.06), (0.06, top.y - 0.03, zr + 0.06), "paint_frame", 0.003)
    S.box((-0.12, 1.50, zr - 0.10), (0.12, 1.515, zr + 0.10), "paint_frame", 0.002)
    for (xx, zz) in ((-0.09, zr - 0.07), (0.09, zr - 0.07), (-0.09, zr + 0.07), (0.09, zr + 0.07)):
        S.bolt((xx, 1.515, zz), (0, 1, 0), "raw_steel", s=0.012, h=0.005, stud=0.004)
    S.box((-0.18, top.y - 0.03, zr - 0.05), (0.18, top.y - 0.012, zr + 0.05), "paint_frame", 0.002)
    for sx in (1, -1):
        S.box((sx * 0.135, top.y - 0.03, zr - 0.05), (sx * 0.155, top.y + 0.07, zr + 0.05), "paint_frame", 0.002)
    S.box((-0.13, top.y - 0.012, zr - 0.045), (0.13, top.y, zr + 0.045), "rubber", 0.001)

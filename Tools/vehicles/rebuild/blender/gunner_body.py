"""The Morvern Gunner's own body (new vehicles N3b; Docs/NewVehicles.md): a forward-control cab in the manner
of a 1970s one-tonne gun tractor, an original design. Flat panels only, folded edges, rivets and bolts, in the
raw industrial style of the fleet.

The Gunner began as a copy of the Ranger moved onto its own layout (N3a, Data/Vehicles/gunner/layout.json).
This builds the body parts again on that layout, in the truck's final frame (after relayout.py and
relayout_meshes.py, so every pivot and bolt read from vehicle.json is already the Gunner's), and writes their
meshes over the moved stand-ins:

    .bpy/bin/python Tools/vehicles/rebuild/blender/gunner_body.py [--only a,b]
    python3 Tools/vehicles/kit/swap_assembled.py gunner <the same parts>

Frame (design, glTF): metres, x the truck's left, y up, z forward; the origin on the ground between the axles.
The cab: 1.84 m wide over its sides, its back at z 0.255, its flat front at z 1.80, roof 2.2 m; the front
wheels are under the seats (wheel centre z 1.28, top 0.80), the door over them.
"""
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_vehicle as kv  # noqa: E402

T = kv.Truck("gunner")

PARTS = ["fixed", "roof", "cabSideL", "cabSideR", "cabBack", "doorL", "doorR", "screenFrame", "scuttle", "grille",
         "wingL", "wingR", "bumper"]

# The cab's main lines.
XO, XI = 0.92, 0.886          # side skins, outer and inner
ZB, ZF = 0.255, 1.80          # back face, front face
YR = 2.10                     # roof's underside (the top rail's top)
YS = 0.955                    # the sill's underside, over the wings
# The door's opening (the door's own box: vehicle.json bounds).
DZ0, DZ1, DY0, DY1, DBELT = 0.405, 1.608, 0.985, 2.072, 1.55
# The windscreen: the panes' front face slopes back from z 1.752 at y 1.636 to 1.675 at 2.093.
SY0, SY1 = 1.636, 2.093


def screen_z(y):
    return 1.752 - (1.752 - 1.675) * (y - SY0) / (SY1 - SY0)


# The headlamp (a rigid part, kept as it is): its bezel's centre and outer radius on the front.
LAMP_C = (0.626, 1.045)
LAMP_R = 0.121
LAMP_HOLE = (0.495, 0.757, 0.915, 1.175)    # x0, x1, y0, y1 of the square opening in the front panel
WING_TOP = 0.950
TRAY = 0.81                                  # the wing's step-down under the lamp


def strip_profile(P, pts, x0, x1, t, tag, centre=None, bevel=0.0008):
    """Folded sheet along a side profile pts [(z, y)...] (open polyline), from x0 to x1, t thick; each segment
    its own flat facet. The outer face is on the profile, its thickness toward `centre` ((z, y))."""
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
        kv.slab(P, [(x0, y0, z0), (x1, y0, z0), (x1, y1, z1), (x0, y1, z1)], (0, n.y, n.z), t, tag, bevel)


def X(s, x):
    return s * x


def xs(s, a, b):
    return tuple(sorted((s * a, s * b)))


# ---------------------------------------------------------------------------------------------------------
# Roof: a flat pressed lid with chamfered front and back edges, four transverse ribs, drip gutters along both
# sides bolted to the top rails (no hatch: the roof kits stand on it), and inside: the lining, the dome lamp
# and the driver's sun visor.
# ---------------------------------------------------------------------------------------------------------
def build_roof():
    P = T.part("roof")
    t, W = 0.0025, 0.915
    prof = [(0.225, YR), (0.235, 2.165), (0.29, 2.195), (1.70, 2.195), (1.775, 2.165), (1.80, YR)]
    strip_profile(P, prof, -W, W, t, "paint", centre=(1.0, 1.9))
    for s in (1, -1):
        P.prism(prof, "x", s * W, s * (W - t), "paint", 0.0)
    P.box((-0.905, YR, 0.24), (0.905, YR + 0.003, 1.78), "paint", 0.0)            # lining
    for z in (0.50, 0.80, 1.42, 1.62):
        P.prism([(z - 0.03, 2.194), (z - 0.02, 2.2065), (z + 0.02, 2.2065), (z + 0.03, 2.194)], "x", -0.80, 0.80, "paint", 0.0)
    # Gutters: an L along each side, the bolts down into the top rail.
    for s in (1, -1):
        P.box((X(s, W), 2.095, 0.22), (X(s, 0.935), 2.099, 1.805), "paint", 0.0008)
        P.box((X(s, 0.931), 2.099, 0.22), (X(s, 0.935), 2.125, 1.805), "paint", 0.0008)
        for b in T.bolts("roof"):
            if b.x * s > 0:
                P.bolt((X(s, 0.924), 2.099, b.z), (0, 1, 0), "paint", s=0.012, h=0.005, stud=0.003)
        P.rivets((X(s, 0.9153), 2.14, 0.32), (X(s, 0.9153), 2.14, 1.70), 0.08, (s, 0, 0), "paint", r=0.0038)
    P.rivets((-0.86, 2.1955, 0.31), (0.86, 2.1955, 0.31), 0.09, (0, 1, 0), "paint", r=0.0038)
    P.rivets((-0.86, 2.1955, 1.68), (0.86, 2.1955, 1.68), 0.09, (0, 1, 0), "paint", r=0.0038)
    # Inside: the dome lamp and the sun visor on two hinges.
    P.cyl((0.0, YR, 1.0), (0, -1, 0), 0.04, 0.008, "paint", n=16, centred=False)
    P.cyl((0.0, YR - 0.008, 1.0), (0, -1, 0), 0.032, 0.012, "lamp_lens", n=16, centred=False, r2=0.02)
    P.box((0.22, 2.082, 1.60), (0.72, 2.088, 1.73), "black_metal", 0.0015)
    for x in (0.27, 0.67):
        P.box((x - 0.012, 2.086, 1.70), (x + 0.012, YR, 1.722), "paint_frame", 0.001)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Cab sides: the B pillar behind the door, the A pillar in front of it (its upper end following the screen's
# slope), the top rail over the door and the sill under it (an open channel), riveted seams, and the grab
# handle on the A pillar the crew climb in by.
# ---------------------------------------------------------------------------------------------------------
def build_cab_side(P, s):
    # B pillar: outer and inner skins, the back return and the door flange.
    P.box((X(s, XO - 0.003), 0.97, ZB + 0.003), (X(s, XO), YR, DZ0 - 0.005), "paint", 0.001)
    P.box((X(s, XI), 0.97, ZB + 0.003), (X(s, XI + 0.003), YR, DZ0 - 0.005), "paint", 0.001)
    P.box((X(s, XI), 0.97, ZB + 0.003), (X(s, XO), YR, ZB + 0.006), "paint", 0.001)
    P.box((X(s, XI), 0.97, DZ0 - 0.008), (X(s, XO), DY1, DZ0 - 0.005), "paint", 0.001)
    # Top rail over the door, a pressed line along it.
    P.box((X(s, XI), DY1 + 0.003, DZ0 - 0.008), (X(s, XO), YR, DZ1 + 0.008), "paint", 0.0015)
    P.box((X(s, XO), 2.083, DZ0), (X(s, XO + 0.0008), 2.091, DZ1), "paint", 0.0)
    # Sill: an open channel under the door, in three lengths (drain gaps between).
    for (z0, z1) in ((DZ0 - 0.008, 0.79), (0.82, 1.21), (1.24, DZ1 + 0.008)):
        P.box((X(s, 0.89), YS, z0), (X(s, XO), YS + 0.004, z1), "paint", 0.0008)
        P.box((X(s, XO - 0.004), YS, z0), (X(s, XO), DY0 - 0.003, z1), "paint", 0.0008)
        P.box((X(s, 0.89), DY0 - 0.007, z0), (X(s, XO), DY0 - 0.003, z1), "paint", 0.0008)
    # A pillar: a box post from the sill to the roof, its front following the screen.
    za = DZ1 + 0.008
    P.prism([(za, 0.97), (ZF - 0.006, 0.97), (ZF - 0.006, 1.57), (screen_z(YR) + 0.02, YR), (za, YR)], "x", X(s, XI), X(s, XO), "paint", 0.0012)
    # Rivets: the pillars' outer seams and the top rail.
    for z in (ZB + 0.015, DZ0 - 0.02, za + 0.015):
        P.rivets((X(s, XO + 0.0003), 1.00, z), (X(s, XO + 0.0003), 2.06, z), 0.075, (s, 0, 0), "paint", r=0.0038)
    P.rivets((X(s, XO + 0.0003), 1.00, 1.775), (X(s, XO + 0.0003), 1.54, 1.775), 0.075, (s, 0, 0), "paint", r=0.0038)
    # Grab handle: a round bar (a real bar) on two welded stand-offs, up the A pillar.
    P.cyl((X(s, XO + 0.045), 1.62, 1.70), (0, 1, 0), 0.0125, 0.40, "paint_frame", n=12, centred=False)
    for y in (1.64, 2.0):
        P.box((X(s, XO), y - 0.012, 1.688), (X(s, XO + 0.045), y + 0.012, 1.712), "paint_frame", 0.0015)
    # Bolts: the body bolts through the pillars.
    for b in T.bolts(P.id):
        P.bolt((X(s, XO), b.y, b.z), (s, 0, 0), "paint", s=0.012, h=0.005, stud=0)


# ---------------------------------------------------------------------------------------------------------
# Cab back: a flat panel with two pressed ribs under a small rear window (glass in a rubber seal in a black
# channel), folded edges, rivets round the edge.
# ---------------------------------------------------------------------------------------------------------
def build_cab_back():
    P = T.part("cabBack")
    W, y0, y1, zi = 0.885, 0.98, YR, ZB + 0.035
    wx, wy0, wy1 = 0.40, 1.62, 1.95
    for (x0, x1, ya, yb) in ((-W, W, y0, wy0), (-W, W, wy1, y1), (-W, -wx, wy0, wy1), (wx, W, wy0, wy1)):
        P.box((x0, ya, ZB), (x1, yb, ZB + 0.003), "paint", 0.0)
        P.box((x0, ya, zi - 0.003), (x1, yb, zi), "paint", 0.0)
    for s in (1, -1):
        P.box((s * (W - 0.003), y0, ZB), (s * W, y1, zi), "paint", 0.0)
        P.box((s * wx, wy0, ZB), (s * (wx + 0.003), wy1, zi), "paint", 0.0)
    P.box((-W, y0, ZB), (W, y0 + 0.003, zi), "paint", 0.0)
    P.box((-W, y1 - 0.003, ZB), (W, y1, zi), "paint", 0.0)
    P.box((-wx, wy0, ZB), (wx, wy0 + 0.003, zi), "paint", 0.0)
    P.box((-wx, wy1 - 0.003, ZB), (wx, wy1, zi), "paint", 0.0)
    for y in (1.20, 1.42):
        P.hull([(x, yy, ZB) for x in (-0.80, 0.80) for yy in (y - 0.02, y + 0.02)]
               + [(x, yy, ZB - 0.0035) for x in (-0.78, 0.78) for yy in (y - 0.011, y + 0.011)], "paint", 0.0)
    # Window: black channel, rubber seal both sides, the glass.
    for (a, b) in (((-wx - 0.03, wy0 - 0.025), (wx + 0.03, wy0)), ((-wx - 0.03, wy1), (wx + 0.03, wy1 + 0.025)),
                   ((-wx - 0.03, wy0), (-wx, wy1)), ((wx, wy0), (wx + 0.03, wy1))):
        P.box((a[0], a[1], ZB - 0.008), (b[0], b[1], ZB - 0.002), "black_metal", 0.0015)
    P.box((-wx + 0.004, wy0 + 0.004, ZB + 0.016), (wx - 0.004, wy1 - 0.004, ZB + 0.020), "glass", 0.0005)
    for zr in (ZB + 0.009, ZB + 0.020):
        P.box((-wx + 0.003, wy0 + 0.003, zr), (wx - 0.003, wy0 + 0.012, zr + 0.006), "rubber", 0.001)
        P.box((-wx + 0.003, wy1 - 0.012, zr), (wx - 0.003, wy1 - 0.003, zr + 0.006), "rubber", 0.001)
        for x in (-wx + 0.003, wx - 0.012):
            P.box((x, wy0 + 0.012, zr), (x + 0.009, wy1 - 0.012, zr + 0.006), "rubber", 0.001)
    P.rivets((-0.85, 1.01, ZB), (0.85, 1.01, ZB), 0.09, (0, 0, -1), "paint", r=0.0038)
    P.rivets((-0.85, 2.075, ZB), (0.85, 2.075, ZB), 0.09, (0, 0, -1), "paint", r=0.0038)
    for s in (1, -1):
        P.rivets((s * 0.86, 1.10, ZB), (s * 0.86, 1.98, ZB), 0.09, (0, 0, -1), "paint", r=0.0038)
    for b in T.bolts("cabBack"):
        P.bolt((b.x, b.y, ZB), (0, 0, -1), "paint", s=0.012, h=0.005, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Doors: hinged at the front. A flat box door (outer skin with one pressed swage line, inner skin, folded
# edges), the belt rail, and above it a square-tube window frame with two sliding panes in black runner
# channels (both closed, as the rest of the fleet's windows are wound up), the knuckle hinges at the old bolts
# with their steel pins, the outer pull handle and its push button, the
# inside pull, and the canvas check strap.
# ---------------------------------------------------------------------------------------------------------
def build_door(P, s):
    xo, xi = 0.913, 0.872
    za, zb, ya, yt, yb = DZ0, DZ1, DY0, DY1, DBELT
    P.box((X(s, xo - 0.003), ya, za), (X(s, xo), yb, zb), "paint", 0.0012)
    P.box((X(s, xi), ya, za), (X(s, xi + 0.003), yb, zb), "paint", 0.0012)
    P.box((X(s, xi), ya, za), (X(s, xo), ya + 0.003, zb), "paint", 0.0008)
    P.box((X(s, xi), ya, za), (X(s, xo), yb, za + 0.003), "paint", 0.0008)
    P.box((X(s, xi), ya, zb - 0.003), (X(s, xo), yb, zb), "paint", 0.0008)
    P.box((X(s, xo), 1.255, za + 0.04), (X(s, xo + 0.002), 1.27, zb - 0.04), "paint", 0.0)       # swage line
    P.box((X(s, xi), yb, za), (X(s, xo + 0.003), yb + 0.025, zb), "paint", 0.0015)               # belt rail
    # Window frame: square tube round the opening.
    f0, f1 = xi + 0.006, xo - 0.003
    P.box((X(s, f0), yb + 0.025, za), (X(s, f1), yt, za + 0.025), "paint", 0.0015)
    P.box((X(s, f0), yb + 0.025, zb - 0.025), (X(s, f1), yt, zb), "paint", 0.0015)
    P.box((X(s, f0), yt - 0.025, za), (X(s, f1), yt, zb), "paint", 0.0015)
    # Runner channels top and bottom, the two panes in them (rear outboard, front inboard), rubber seals.
    for (y0, y1) in ((yb + 0.025, yb + 0.04), (yt - 0.04, yt - 0.025)):
        P.box((X(s, f0 + 0.004), y0, za + 0.025), (X(s, f1 - 0.002), y1, zb - 0.025), "black_metal", 0.001)
    zm = (za + zb) / 2
    for (xa, xb2, z0, z1) in ((xo - 0.014, xo - 0.010, za + 0.03, zm + 0.025), (xo - 0.024, xo - 0.020, zm - 0.025, zb - 0.03)):
        P.box((X(s, xa), yb + 0.04, z0), (X(s, xb2), yt - 0.04, z1), "glass", 0.0005)
        P.box((X(s, xa - 0.002), yb + 0.04, z0), (X(s, xb2 + 0.002), yt - 0.04, z0 + 0.012), "rubber", 0.0008)
        P.box((X(s, xa - 0.002), yb + 0.04, z1 - 0.012), (X(s, xb2 + 0.002), yt - 0.04, z1), "rubber", 0.0008)
    for z in (za + 0.012, zb - 0.012):
        P.box((X(s, f0 + 0.004), yb + 0.04, z - 0.006), (X(s, f0 + 0.014), yt - 0.04, z + 0.006), "rubber", 0.0008)
    # Hinges: a leaf on the door and its knuckle, a steel pin, at each pair of the old bolts.
    hy = sorted({round(b.y, 3) for b in T.bolts(P.id)})
    for y in hy:
        P.box((X(s, xo), y - 0.04, zb - 0.09), (X(s, xo + 0.004), y + 0.04, zb - 0.005), "paint_frame", 0.001)
        P.cyl((X(s, xo + 0.008), y, zb - 0.004), (0, 1, 0), 0.009, 0.08, "paint_frame", n=12)
        P.cyl((X(s, xo + 0.008), y, zb - 0.004), (0, 1, 0), 0.004, 0.095, "raw_steel", n=8)
    for b in T.bolts(P.id):
        P.bolt((X(s, xo + 0.004), b.y, b.z), (s, 0, 0), "paint_frame", s=0.010, h=0.004, stud=0, washer=False)
    # Outer handle: a pressed escutcheon, the pull (chrome) and its push button.
    hz = za + 0.11
    P.box((X(s, xo), 1.38, hz - 0.05), (X(s, xo + 0.004), 1.43, hz + 0.05), "black_metal", 0.0015)
    P.hull([(X(s, xo + 0.004), y, z) for y in (1.395, 1.415) for z in (hz - 0.04, hz + 0.04)]
           + [(X(s, xo + 0.026), y, z) for y in (1.398, 1.412) for z in (hz - 0.03, hz + 0.03)], "chrome", 0.002)
    P.cyl((X(s, xo + 0.004), 1.405, hz + 0.065), (s, 0, 0), 0.009, 0.012, "chrome", n=16, centred=False)
    # Inside: the pull (a black bar on two posts), and the canvas check strap at the front.
    P.box((X(s, xi - 0.03), 1.33, za + 0.18), (X(s, xi - 0.018), 1.35, za + 0.42), "black_metal", 0.002)
    for z in (za + 0.20, za + 0.40):
        P.box((X(s, xi - 0.03), 1.334, z - 0.008), (X(s, xi), 1.346, z + 0.008), "black_metal", 0.001)
    P.box((X(s, xi - 0.006), 1.30, zb - 0.16), (X(s, xi - 0.002), 1.33, zb - 0.01), "canvas", 0.0008)
    P.box((X(s, xi - 0.008), 1.298, zb - 0.165), (X(s, xi - 0.0), 1.332, zb - 0.145), "raw_steel", 0.001)


# ---------------------------------------------------------------------------------------------------------
# Windscreen frame: two flat panes split by a centre post, the posts, rails and rubber seals all laid on the
# screen's slope; rivets along the rails, the frame's bolts.
# ---------------------------------------------------------------------------------------------------------
def slope_box(P, x0, x1, y0, y1, d0, d1, tag, bevel=0.0012):
    """A member on the windscreen's slope: x0..x1, y0..y1, from d0 to d1 in front of the glass's face."""
    P.hull([(x, y, screen_z(y) + d) for x in (x0, x1) for y in (y0, y1) for d in (d0, d1)], tag, bevel)


def build_screen_frame():
    P = T.part("screenFrame")
    W, xp = 0.8987, 0.866
    slope_box(P, -W, W, 1.5676, SY0, -0.022, 0.034, "paint")                 # bottom rail
    slope_box(P, -W, W, SY1, 2.126, -0.035, 0.028, "paint")                  # top rail
    for s in (1, -1):
        slope_box(P, *xs(s, xp, W), SY0, SY1, -0.022, 0.030, "paint")        # side posts
    slope_box(P, -0.048, 0.048, SY0, SY1, -0.022, 0.030, "paint")            # centre post
    # Rubber seals round each pane, on its face.
    for s in (1, -1):
        a, b = xs(s, 0.048, xp)
        slope_box(P, a, b, SY0, SY0 + 0.012, 0.0, 0.007, "rubber", 0.001)
        slope_box(P, a, b, SY1 - 0.012, SY1, 0.0, 0.007, "rubber", 0.001)
        for x0 in (a, b - 0.012):
            slope_box(P, x0, x0 + 0.012, SY0 + 0.012, SY1 - 0.012, 0.0, 0.007, "rubber", 0.001)
    for y, d in ((1.60, 0.034), (2.11, 0.028)):
        z = screen_z(y) + d
        P.rivets((-0.84, y, z), (0.84, y, z), 0.10, (0, 0.17, 1), "paint", r=0.0035)
    for b in T.bolts("screenFrame"):
        d = 0.034 if b.y < 1.8 else 0.028
        P.bolt((b.x, b.y, screen_z(b.y) + d), (0, 0.17, 1), "paint", s=0.011, h=0.004, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Front panel (the part the old trucks call the scuttle): the cab's flat nose under the screen, full width,
# with the headlamps set back in square boxes at its lower corners, two louvred air intakes, the folded ledge
# under the screen with the washer jets, rivets on every seam, and the brackets its bolts go through.
# ---------------------------------------------------------------------------------------------------------
def build_scuttle():
    P = T.part("scuttle")
    t, top, low = 0.003, 1.5676, TRAY
    hx0, hx1, hy0, hy1 = LAMP_HOLE
    P.box((-0.39, 1.19, ZF), (0.39, top, ZF + t), "paint", 0.0)                        # over the grille
    for s in (1, -1):
        a, b = xs(s, 0.39, XO)
        P.box((a, hy1, ZF), (b, top, ZF + t), "paint", 0.0)
        for (x0, x1, y0, y1) in ((0.39, hx0, low, hy1), (hx1, XO, low, hy1), (hx0, hx1, low, hy0)):
            a, b = xs(s, x0, x1)
            P.box((a, y0, ZF), (b, y1, ZF + t), "paint", 0.0)
        # The lamp's box, back from the opening.
        a, b = xs(s, hx0, hx1)
        P.box((a, hy0, 1.64), (b, hy0 + t, ZF), "paint", 0.0)
        P.box((a, hy1 - t, 1.64), (b, hy1, ZF), "paint", 0.0)
        for x in (hx0, hx1 - t):
            c, d = xs(s, x, x + t)
            P.box((c, hy0, 1.64), (d, hy1, ZF), "paint", 0.0)
        P.box((a, hy0, 1.64), (b, hy1, 1.643), "black_metal", 0.0)
        # A flat bead round the opening.
        for (x0, x1, y0, y1) in ((hx0 - 0.015, hx1 + 0.015, hy0 - 0.015, hy0), (hx0 - 0.015, hx1 + 0.015, hy1, hy1 + 0.015),
                                 (hx0 - 0.015, hx0, hy0, hy1), (hx1, hx1 + 0.015, hy0, hy1)):
            a2, b2 = xs(s, x0, x1)
            P.box((a2, y0, ZF + t), (b2, y1, ZF + t + 0.004), "paint", 0.0008)
        # Air intake: a frame, black mesh behind, six louvres sloping down.
        ix0, ix1, iy0, iy1 = 0.48, 0.80, 1.26, 1.49
        a, b = xs(s, ix0, ix1)
        for (x0, x1, y0, y1) in ((ix0, ix1, iy0, iy0 + 0.015), (ix0, ix1, iy1 - 0.015, iy1), (ix0, ix0 + 0.015, iy0, iy1), (ix1 - 0.015, ix1, iy0, iy1)):
            a2, b2 = xs(s, x0, x1)
            P.box((a2, y0, ZF + t), (b2, y1, ZF + t + 0.012), "paint", 0.0008)
        P.mesh_grid(a + 0.015, b - 0.015, iy0 + 0.015, iy1 - 0.015, ZF + t + 0.002, 0.012, 0.002, "black_metal", depth=0.002)
        for k in range(6):
            y = iy0 + 0.03 + k * 0.034
            P.hull([(x, y, ZF + t + 0.004) for x in (a + 0.016, b - 0.016)] + [(x, y + 0.026, ZF + t + 0.004) for x in (a + 0.016, b - 0.016)]
                   + [(x, y, ZF + t + 0.016) for x in (a + 0.016, b - 0.016)], "paint", 0.0)
    # Shelf behind the panel's top, under the screen, back to the dash (the fixtures stand on it).
    P.box((-0.88, 1.594, 1.62), (0.88, 1.597, 1.72), "paint", 0.0)
    P.box((-0.88, top - 0.05, 1.717), (0.88, 1.597, 1.72), "paint", 0.0)
    # Ledge under the screen: folded forward, with the washer jets on it.
    P.box((-XO, top - 0.004, ZF), (XO, top, ZF + 0.03), "paint", 0.0008)
    P.box((-XO, top - 0.02, ZF + 0.026), (XO, top - 0.004, ZF + 0.03), "paint", 0.0008)
    for x in (-0.42, 0.42):
        P.box((x - 0.012, top, ZF + 0.006), (x + 0.012, top + 0.003, ZF + 0.026), "rubber", 0.0008)
        P.hull([(x + dx, top + 0.003, z) for dx in (-0.008, 0.008) for z in (ZF + 0.008, ZF + 0.024)]
               + [(x + dx, top + 0.014, z) for dx in (-0.006, 0.006) for z in (ZF + 0.010, ZF + 0.020)], "chrome", 0.0012)
        P.cyl((x, top + 0.014, ZF + 0.012), (0, 0.6, -0.8), 0.0045, 0.006, "black_metal", n=16, centred=False)
    # Rivets: along the top, the bottom, both edges, and either side of the grille.
    P.rivets((-0.88, top - 0.03, ZF + t), (0.88, top - 0.03, ZF + t), 0.10, (0, 0, 1), "paint", r=0.0038)
    for s in (1, -1):
        P.rivets((X(s, 0.42), low + 0.02, ZF + t), (X(s, 0.88), low + 0.02, ZF + t), 0.09, (0, 0, 1), "paint", r=0.0038)
        P.rivets((X(s, 0.90), low + 0.06, ZF + t), (X(s, 0.90), top - 0.06, ZF + t), 0.09, (0, 0, 1), "paint", r=0.0038)
        P.rivets((X(s, 0.41), 1.21, ZF + t), (X(s, 0.41), top - 0.06, ZF + t), 0.09, (0, 0, 1), "paint", r=0.0038)
    # Brackets: the panel's bolts go through tabs on its back, under the screen's bottom rail.
    for b in T.bolts("scuttle"):
        P.prism([(b.z - 0.04, top - 0.05), (ZF, top - 0.05), (ZF, top - 0.004), (1.73, top - 0.004), (1.73, b.y - 0.003),
                 (b.z - 0.04, b.y - 0.003)], "x", b.x - 0.003, b.x + 0.003, "paint_frame", 0.0)
        P.box((b.x - 0.025, b.y - 0.007, b.z - 0.03), (b.x + 0.025, b.y - 0.003, min(1.729, b.z + 0.025)), "paint_frame", 0.0008)
        P.bolt((b.x, b.y - 0.003, b.z), (0, 1, 0), "paint_frame", s=0.011, h=0.004, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Grille: a flat rectangular frame on the nose under the front panel, black mesh behind seven flat bars,
# a vertical centre bar, the maker's plate, its bolts on the frame.
# ---------------------------------------------------------------------------------------------------------
def build_grille():
    P = T.part("grille")
    x, y0, y1, z0, z1 = 0.39, 0.62, 1.20, 1.782, 1.815
    w = 0.04
    for (a, b) in (((-x, y0), (x, y0 + w)), ((-x, y1 - w), (x, y1)), ((-x, y0 + w), (-x + w, y1 - w)), ((x - w, y0 + w), (x, y1 - w))):
        P.box((a[0], a[1], z0), (b[0], b[1], z1), "paint", 0.002)
    P.mesh_grid(-x + w, x - w, y0 + w, y1 - w, z1 - 0.018, 0.02, 0.003, "black_metal", depth=0.003)
    n = 7
    for k in range(n):
        y = y0 + w + (k + 0.5) * (y1 - y0 - 2 * w) / n
        P.box((-x + w, y - 0.009, z1 - 0.014), (x - w, y + 0.009, z1 - 0.002), "paint", 0.0012)
    P.box((-0.012, y0 + w, z1 - 0.014), (0.012, y1 - w, z1), "paint", 0.0012)
    P.box((-0.07, y1 - 0.034, z1), (0.07, y1 - 0.008, z1 + 0.003), "black_metal", 0.0008)
    P.box((-0.064, y1 - 0.030, z1 + 0.003), (0.064, y1 - 0.012, z1 + 0.0045), "chrome", 0.0005)
    for b in T.bolts("grille"):
        P.bolt((b.x, b.y, z1), (0, 0, 1), "paint", s=0.012, h=0.005, stud=0.003)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Front wings: flat-topped boxes over the front wheels under the cab floor, stepped down under the headlamp,
# the outer valance with its arch cut square, the front plate, the inner flange it bolts by, the amber side
# lamp, and a stay inside.
# ---------------------------------------------------------------------------------------------------------
def build_wing(P, s):
    t, yt, lo = 0.004, WING_TOP, TRAY
    xi, xm, xo = 0.53, 0.78, XO
    zr, zs, zf = 0.80, 1.54, 1.794
    P.box((X(s, xi), yt - t, zr), (X(s, xo), yt, zs), "paint", 0.0008)                 # top behind the lamp
    P.box((X(s, xm), yt - t, zs), (X(s, xo), yt, zf), "paint", 0.0008)                 # top beside the lamp
    P.box((X(s, xi), lo - t, zs), (X(s, xm), lo, zf), "paint", 0.0008)                 # step under the lamp
    P.box((X(s, xi), lo - t, zs), (X(s, xm), yt, zs + t), "paint", 0.0)                # its back wall
    P.box((X(s, xm - t), lo - t, zs), (X(s, xm), yt, zf), "paint", 0.0)                # and its side wall
    # Outer valance: the arch cut square over the wheel, the legs down front and back.
    vprof = [(zr, yt), (zr, 0.70), (0.92, 0.70), (1.06, 0.88), (1.50, 0.88), (1.64, 0.70), (zf, 0.70), (zf, yt)]
    P.prism(vprof, "x", X(s, xo - t), X(s, xo), "paint", 0.001)
    P.box((X(s, xo), 0.88, 1.06), (X(s, xo + 0.004), 0.90, 1.50), "paint", 0.0)        # bead over the arch
    # Front plate, under the front panel; the back plate.
    P.box((X(s, xm), 0.70, zf - t), (X(s, xo), yt, zf), "paint", 0.0)
    P.box((X(s, xi), 0.70, zf - t), (X(s, xm), lo - t, zf), "paint", 0.0)
    P.box((X(s, xi), 0.80, zr), (X(s, xo), yt, zr + t), "paint", 0.0)
    # Inner flange up to the cab floor, its bolts.
    P.box((X(s, 0.525), yt - t, 0.84), (X(s, 0.531), 1.002, 1.56), "paint", 0.0008)
    bolts = T.bolts(P.id)
    for b in bolts:
        if b.y > 0.97:                                   # through the flange
            P.bolt((X(s, 0.525), b.y, b.z), (-s, 0, 0), "paint", s=0.011, h=0.004, stud=0)
        elif b.y > 0.9:                                  # a bracket on the step under the lamp
            P.box((b.x - 0.022, lo, b.z - 0.022), (b.x + 0.022, b.y - 0.002, b.z + 0.022), "paint_frame", 0.0012)
            P.bolt((b.x, b.y - 0.002, b.z), (0, 1, 0), "paint_frame", s=0.011, h=0.004, stud=0)
        else:                                            # a foot under the back leg
            P.box((X(s, 0.84), b.y - 0.002, zr), (X(s, xo), 0.70, zr + 0.14), "paint", 0.001)
            P.bolt((b.x, b.y - 0.002, b.z), (0, -1, 0), "paint", s=0.011, h=0.004, stud=0)
    P.rivets((X(s, 0.905), yt, 0.84), (X(s, 0.905), yt, 1.76), 0.09, (0, 1, 0), "paint", r=0.0038)
    P.rivets((X(s, xo), 0.93, 0.83), (X(s, xo), 0.93, 1.77), 0.09, (s, 0, 0), "paint", r=0.0038)
    # Amber side lamp on a plinth at the front corner.
    c = (X(s, 0.85), yt, 1.72)
    P.box((c[0] - 0.03, yt, c[2] - 0.03), (c[0] + 0.03, yt + 0.02, c[2] + 0.03), "paint", 0.0015)
    P.cyl((c[0], yt + 0.02, c[2]), (0, 1, 0), 0.028, 0.008, "chrome", n=32, centred=False)
    P.cyl((c[0], yt + 0.028, c[2]), (0, 1, 0), 0.024, 0.036, "lamp_amber", n=32, centred=False, r2=0.02)
    # A stay inside: flat bar from the valance's top corner to the inner flange.
    P.beam((X(s, 0.90), yt - 0.02, 1.30), (X(s, 0.54), 0.90, 1.30), 0.03, 0.006, "paint_frame", up=(0, 0, 1))


# ---------------------------------------------------------------------------------------------------------
# Bumper: a deep pressed channel (face, top and bottom flanges, the ends cut back and closed), a pressed rib
# along the face, the towing jaw in the middle, two lifting eyes, its bolts.
# ---------------------------------------------------------------------------------------------------------
def build_bumper():
    P = T.part("bumper")
    W, y0, y1, z0, z1 = 0.9126, 0.59, 0.78, 1.884, 1.994
    face = [(-W + 0.06, z1), (W - 0.06, z1), (W, z1 - 0.05), (W, z0), (W - 0.006, z0), (W - 0.006, z1 - 0.052),
            (W - 0.063, z1 - 0.006), (-W + 0.063, z1 - 0.006), (-W + 0.006, z1 - 0.052), (-W + 0.006, z0), (-W, z0), (-W, z1 - 0.05)]
    P.prism(face, "y", y0, y1, "paint", 0.0015)
    outline = [(-W + 0.06, z1), (W - 0.06, z1), (W, z1 - 0.05), (W, z0), (-W, z0), (-W, z1 - 0.05)]
    P.prism(outline, "y", y0, y0 + 0.006, "paint", 0.0, convex=True)
    P.prism(outline, "y", y1 - 0.006, y1, "paint", 0.0, convex=True)
    P.box((-W + 0.09, 0.675, z1), (W - 0.09, 0.695, z1 + 0.004), "paint", 0.0)
    # Towing jaw: two cheeks and the pin.
    for x in (-0.05, 0.05):
        P.box((x - 0.008, 0.63, z1), (x + 0.008, 0.74, z1 + 0.07), "paint", 0.002)
    P.cyl((0.0, 0.685, z1 + 0.045), (1, 0, 0), 0.012, 0.13, "paint", n=12)
    # Lugs for the bull bar (upg_bullbar bolts to them), and the posts the flood lamps stand on.
    for s in (1, -1):
        a, b = sorted((s * 0.635, s * 0.725))
        for y in (0.697, 0.777):
            P.box((a, y - 0.012, z1), (b, y + 0.012, 2.069), "paint", 0.0015)
        a, b = sorted((s * 0.41, s * 0.48))
        P.box((a, 0.881, 1.925), (b, 0.887, 2.02), "paint", 0.001)
        c, d = sorted((s * 0.437, s * 0.453))
        P.box((c, y1, 1.93), (d, 0.881, 1.99), "paint", 0.001)
        P.weld((c, y1, 1.935), (c, y1, 1.985), "paint", w=0.005, h=0.002, n=(-1, 1, 0))
    # Lifting eyes: a ring on a welded block.
    for x in (-0.70, 0.70):
        P.box((x - 0.03, y1, z1 - 0.06), (x + 0.03, y1 + 0.02, z1 - 0.01), "paint", 0.0015)
        P.tube((x, y1 + 0.06, z1 - 0.035), (0, 0, 1), 0.045, 0.028, 0.018, "paint", n=16)
    for b in T.bolts("bumper"):
        P.bolt((b.x, b.y, z1), (0, 0, 1), "paint", s=0.016, h=0.004, stud=0)
    return [P]


def build_fixed():
    """The stand-in's `fixed` less the Ranger's bonnet seal, which the flat front would leave showing."""
    ob = T.import_old("fixed")

    def keep(tag, pts):
        if tag == "rubber" and min(p.z for p in pts) > 1.78 and min(p.y for p in pts) > 1.2 and max(p.y for p in pts) < 1.5:
            return False
        return True
    return T.drop_pieces(ob, "fixed", keep)


def main():
    only = kv.only_arg()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    parts = []
    parts += build_roof()
    parts += T.pair("cabSideL", "cabSideR", build_cab_side)
    parts += build_cab_back()
    parts += T.pair("doorL", "doorR", build_door)
    parts += build_screen_frame()
    parts += build_scuttle()
    parts += build_grille()
    parts += T.pair("wingL", "wingR", build_wing)
    parts += build_bumper()
    objs = {P.id: P.build() for P in parts if not only or P.id in only}
    if not only or "fixed" in only:
        objs["fixed"] = build_fixed()
    T.write(objs, only)


if __name__ == "__main__":
    main()

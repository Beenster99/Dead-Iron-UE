#!/usr/bin/env python3
"""The shed's own models, the ones no kit has: the yard barn's steel frame, its hoist and axle stands, the
estate barn's three walls and the noticeboard.
Plain Python + numpy; writes Data/Shed/Models/<id>.glb (committed) and checks each for faces that
would z-fight.

    python3 Tools/shed/make_shed_models.py          write them
    python3 Tools/shed/make_shed_models.py --check  only check that what's committed is what this makes

Frame: torque-shed-ue's prop frame (metres, y up, front +z), so Tools/shed/ue_shed.py places these as it
places every other prop. shed_frame_yard is laid out in the yard barn's own frame: origin on the floor
at the barn's middle (Unreal x 0, y 1300, z 5), +x east, +z north (to the back wall), so it goes in at
that point, yaw 0. The barn (Tools/ue_build_yard.py): walls' inner faces at x = +-11.70 m, the back
wall's at z = +5.70, open to the south at z = -6.00; the roof's underside 6.99 m above the floor (RAISE: the
person, 2026-12-01, had the roof and walls lifted a metre for the hanging pendants and the hoist).

Slots are Data/Env/TorqueShed/Props/materials.json keys, so they get its scanned materials.
"""
import hashlib
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from meshkit import Mesh, check_coplanar  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "Data", "Shed", "Models")

FRAME = "paint_grey"     # the portal frame and eaves beam, painted
RUBBER_FRAME = "rubber"
# The hoist's wall rails and bridge (Docs/Hoist.md): the rails' x, their ends, the rail's top (on the
# girder) and height; the bridge beam's underside and depth; the trolley's stops along it.
# RAISE: the roof, walls and frame went up a metre (2026-12-01, the person: "lift the roof and walls a
# little to both accommodate the pendant lights and to allow for the big trucks to be lifted"), the runway
# HOIST_RAISE (the hook's top from 4.08 to 4.58 m), so the pendants hang between the bridge and the purlins.
RAISE, HOIST_RAISE = 1.0, 0.5
RAIL_X, RAIL_Z0, RAIL_Z1 = 11.30, -5.99, 5.69
RAIL_TOP, RAIL_H = 5.12 + HOIST_RAISE, 0.02
BRIDGE_UNDER, BRIDGE_DEPTH = 5.32 + HOIST_RAISE, 0.36
BRIDGE_HALF = 11.42
TROLLEY_STOP = 10.75
PURLIN = "steel"         # galvanised purlins
PURLIN_UNDER = 5.82 + RAISE   # their underside (m over the floor): the pendants hang from it
PURLIN_ZS = (-4.5, -3.0, -1.5, 0.0, 1.5, 3.0, 4.5)   # where they run (the barn's frame z: Unreal y 1300 + 100 z)
HOIST = "paint_yellow"
DARK = "steel_dark"
CHAIN = "steel"
LAMP_LENS = "led_white"  # the pendants' glowing bulb (Tools/shed/check_lamps.py checks it glows, seen from under)


def shed_frame_yard():
    """The yard barn's portal frame: columns, rafters across the barn's depth, the eaves beam along the
    open front, purlins under the roof, and the wall rails the hoist's travelling bridge runs on.
    Columns stand only where the spawn thread's clear boxes allow: none in the truck bay's way out
    (Unreal x 0 to 1050 across the open front), so the eaves beam spans from x -300 to the east wall."""
    m = Mesh()
    col_top = 5.725 + RAISE  # under the rafters (whose bottom is 5.73 + RAISE)
    raf_lo, raf_hi = 5.73 + RAISE, 5.98 + RAISE
    back_z = (5.45, 5.69)    # back columns, 1 cm off the back wall (5.70)
    front_z = (-5.98, -5.73)
    xs = (-11.615, -3.0, 4.5, 11.615)
    front_cols = (-11.615, -3.0, 11.615)
    for x in xs:
        m.ibeam(FRAME, "y", 0.0, col_top, (x, 0, sum(back_z) / 2), depth=back_z[1] - back_z[0], width=0.15, up="z")
    for x in front_cols:
        m.ibeam(FRAME, "y", 0.0, col_top, (x, 0, sum(front_z) / 2), depth=front_z[1] - front_z[0], width=0.15, up="z")
    # Eaves beam: a deep beam along the open front, 1 cm in from the columns' front faces and ends.
    eaves_z = (-5.97, -5.83)
    m.ibeam(FRAME, "x", -11.68, 11.68, (0, (5.57 + 5.97) / 2 + RAISE, sum(eaves_z) / 2), depth=0.40, width=eaves_z[1] - eaves_z[0], up="y")
    # Rafters: from the eaves beam's back face to the back wall less 1 cm, on every frame.
    for x in xs:
        m.ibeam(FRAME, "z", eaves_z[1] + 0.002, 5.69, (x, (raf_lo + raf_hi) / 2, 0), depth=raf_hi - raf_lo, width=0.15, up="y")
    # Purlins: galvanised Z-sections (a web and two lips), every 1.5 m, through the rafters' webs.
    for z in PURLIN_ZS:
        m.box(PURLIN, (-11.68, PURLIN_UNDER, z - 0.004), (11.68, 5.965 + RAISE, z + 0.004))
        m.box(PURLIN, (-11.679, 5.955 + RAISE, z - 0.0035), (11.679, 5.963 + RAISE, z + 0.06))
        m.box(PURLIN, (-11.679, PURLIN_UNDER + 0.002, z - 0.06), (11.679, 5.830 + RAISE, z + 0.0035))
    # The hoist's wall rails (the person, 2026-12-01: "It would be nice if our ceiling hoist could move on
    # 3 axes"): a crane runway girder along each side wall, on brackets bolted to the wall, a flat rail on
    # its top and rubber-buffered end stops, for the travelling bridge (hoist_bridge) to run on from the
    # open front to the back. Data/Shed/layout.json's DIHoistBridgeSouth and DIHoistBridgeNorth spots mark
    # the ends of the bridge's run.
    for s in (-1, 1):
        x = s * RAIL_X
        m.ibeam(FRAME, "z", RAIL_Z0, RAIL_Z1, (x, RAIL_TOP - 0.30 / 2.0, 0), depth=0.30, width=0.15, flange=0.014, web=0.009, up="y")
        m.box("steel_dark", (x - 0.025, RAIL_TOP + 0.001, RAIL_Z0 + 0.02), (x + 0.025, RAIL_TOP + RAIL_H, RAIL_Z1 - 0.02))   # the rail
        # Brackets: a plate on the wall and an arm under the girder, every 1.5 m clear of the columns.
        for z in (-4.5, -3.0, -1.5, 0.0, 1.5, 3.0, 4.5):
            wall = s * 11.699
            lo, hi = sorted((x - s * 0.09, wall - s * 0.017))
            m.box(FRAME, (lo, RAIL_TOP - 0.42, z - 0.06), (hi, RAIL_TOP - 0.301, z + 0.06))                 # arm
            k0, k1 = sorted((x + s * 0.30, wall - s * 0.017))
            m.box(FRAME, (k0, RAIL_TOP - 0.70, z - 0.008), (k1, RAIL_TOP - 0.421, z + 0.008))             # gusset
            plo, phi = sorted((wall - s * 0.016, wall))
            m.box(FRAME, (plo, RAIL_TOP - 0.72, z - 0.10), (phi, RAIL_TOP - 0.28, z + 0.10))              # wall plate
            for dy in (-0.66, -0.34):
                for dz in (-0.065, 0.065):
                    b0, b1 = sorted((wall - s * 0.016, wall - s * 0.027))
                    m.cylinder("steel", (b0, RAIL_TOP + dy, z + dz), (b1, RAIL_TOP + dy, z + dz), 0.011, segs=6)
        # End stops on the rail's ends, each with a rubber buffer facing the bridge's carriage.
        for z0, z1, b0, b1 in ((RAIL_Z0 + 0.004, RAIL_Z0 + 0.02, RAIL_Z0 + 0.021, RAIL_Z0 + 0.06),
                               (RAIL_Z1 - 0.02, RAIL_Z1 - 0.004, RAIL_Z1 - 0.06, RAIL_Z1 - 0.021)):
            m.box(FRAME, (x - 0.09, RAIL_TOP + 0.001, z0), (x + 0.09, RAIL_TOP + 0.16, z1))
            m.cylinder(RUBBER_FRAME, (x, RAIL_TOP + 0.10, b0), (x, RAIL_TOP + 0.10, b1), 0.035, segs=16)
    return m


# --- The overhead hoist (Source/DeadIron/Hoist; Docs/Hoist.md) ----------------------------------------
# A 10 t electric chain hoist on a motorised trolley, the person's yellow one, worked by a radio remote
# from its wall cradle. The game draws it in four pieces that move: the trolley with the hoist's body
# (along the runway), the hook block (up and down), and the load chain's links (one link, drawn as many),
# and the remote. Frames: the runway along x; the trolley's origin on the beam's underside in its middle
# (the chain's two falls leave the body at x -/+ HOIST_FALL, y -HOIST_DROP); the hook block's at its top,
# where the falls end; its bowl HOOK_BELOW under that. Source/DeadIron/Sim/Hoist/Hoist.h has the same.
RUNWAY_DEPTH, RUNWAY_WIDTH, RUNWAY_FLANGE = 0.36, 0.17, 0.018
HOIST_DROP = 0.62
HOIST_FALL = 0.06
HOOK_BELOW = 0.47
LINK_PITCH = 0.034
PANEL = "paint_grey"
BLACK = "plastic_black"
RUBBER = "rubber"


def bolt_ring(m, slot, centre, axis, radius, n, r=0.008, length=0.008, segs=6):
    """Hex bolt heads round a circle on a face: axis is the face's outward unit axis ('+x', '-x'...)."""
    k = "xyz".index(axis[1])
    sign = 1.0 if axis[0] == "+" else -1.0
    others = [j for j in range(3) if j != k]
    for i in range(n):
        a = 2 * math.pi * (i + 0.5) / n
        p = list(centre)
        p[others[0]] += radius * math.cos(a)
        p[others[1]] += radius * math.sin(a)
        q = list(p)
        q[k] += sign * length
        m.cylinder(slot, p, q, r, segs=segs)


def hoist_trolley():
    """The motorised trolley on the runway's bottom flange and the electric chain hoist hung under it.
    Origin: the beam's underside, in the trolley's middle; the runway along x."""
    m = Mesh()
    fl = RUNWAY_FLANGE
    # Trolley: two side plates outside the flange, stiffened at the top edge, joined under it by two
    # suspension shafts; four flanged wheels on the flange's top on stub axles; a geared drive motor on
    # the north plate, the gear cover on the south; rubber buffers at both ends.
    for s in (-1, 1):
        m.box(HOIST, (-0.30, -0.14, s * 0.100), (0.30, 0.165, s * 0.114) if s > 0 else (0.30, 0.165, -0.100))
        lo, hi = sorted((s * 0.114, s * 0.126))
        m.box(HOIST, (-0.29, 0.152, lo), (0.29, 0.172, hi))                      # top stiffener
        m.box(HOIST, (-0.29, -0.152, lo), (0.29, -0.138, hi))                    # bottom stiffener
        for x in (-0.20, 0.20):
            c = (x, fl + 0.065, 0.0)
            z0, z1 = sorted((s * 0.022, s * 0.072))
            m.cylinder(DARK, (x, c[1], z0), (x, c[1], z1), 0.065, segs=28)                     # tread
            f0, f1 = sorted((s * 0.013, s * 0.021))
            m.cylinder(DARK, (x, c[1], f0), (x, c[1], f1), 0.077, segs=28)                     # flange
            a0, a1 = sorted((s * 0.072, s * 0.131))
            m.cylinder("steel", (x, c[1], a0), (x, c[1], a1), 0.022, segs=16)                  # stub axle
            n0, n1 = sorted((s * 0.127, s * 0.141))
            m.cylinder("steel", (x, c[1], n0), (x, c[1], n1), 0.032, segs=6)                   # axle nut
        for x in (-0.31, 0.31):
            e0, e1 = sorted((x, x + (0.035 if x > 0 else -0.035)))
            m.cylinder(RUBBER, (e0, 0.0, s * 0.107), (e1, 0.0, s * 0.107), 0.022, segs=16)    # buffer
        # Bolts through the plates for the shafts.
        for x in (-0.15, 0.15):
            n0, n1 = sorted((s * 0.127, s * 0.140))
            m.cylinder("steel", (x, -0.105, n0), (x, -0.105, n1), 0.03, segs=6)
    for x in (-0.15, 0.15):
        m.cylinder("steel", (x, -0.105, -0.127), (x, -0.105, 0.127), 0.024, segs=16)          # suspension shafts
    # The travel drive: motor on the north plate (+z), its fins, its brake cap and terminal box.
    m.cylinder(HOIST, (0.0, 0.03, 0.126), (0.0, 0.03, 0.31), 0.072, segs=28)
    for k in range(9):
        z = 0.145 + k * 0.018
        m.cylinder(HOIST, (0.0, 0.03, z), (0.0, 0.03, z + 0.005), 0.082, segs=28, caps=True)
    m.cylinder(DARK, (0.0, 0.03, 0.31), (0.0, 0.03, 0.335), 0.06, segs=24)
    m.box(HOIST, (-0.045, 0.104, 0.16), (0.045, 0.142, 0.25))                              # terminal box
    m.cylinder(BLACK, (0.0, 0.142, 0.205), (0.0, 0.16, 0.205), 0.012, segs=12)            # cable gland
    m.box(HOIST, (-0.11, -0.09, -0.158), (0.11, 0.12, -0.1285))                            # gear cover, south
    bolt_ring(m, "steel", (0.0, 0.015, -0.158), "-z", 0.09, 6, r=0.007, length=0.007)

    # The hoist's body, hung from the shafts by two lugs: the chain housing in the middle, the lifting
    # motor east (+x) with its cooling fins and brake cover, the gearbox west, the contactor panel and the
    # radio receiver on the south face, the rating plate on the north, the chain guide underneath.
    for x in (-0.15, 0.15):
        m.box(HOIST, (x - 0.035, -0.18, -0.02), (x + 0.035, -0.08, 0.02))                   # lugs
    top, bot = -0.17, -HOIST_DROP + 0.04
    m.box(HOIST, (-0.14, bot, -0.135), (0.14, top, 0.135))                                  # chain housing
    for x in (-0.141, 0.139):
        m.box(HOIST, (x, bot + 0.02, -0.142), (x + 0.002, top - 0.02, 0.142))                # cast ribs
    mid = (bot + top) / 2.0
    m.cylinder(HOIST, (0.14, mid, 0.0), (0.47, mid, 0.0), 0.15, segs=36)                    # lifting motor
    for k in range(13):
        x = 0.165 + k * 0.022
        m.cylinder(HOIST, (x, mid, 0.0), (x + 0.007, mid, 0.0), 0.165, segs=36)              # fins
    m.cylinder(HOIST, (0.47, mid, 0.0), (0.53, mid, 0.0), 0.125, segs=36)                  # brake cover
    m.cylinder(DARK, (0.53, mid, 0.0), (0.545, mid, 0.0), 0.06, segs=24)                   # fan cowl boss
    bolt_ring(m, "steel", (0.53, mid, 0.0), "+x", 0.095, 8)
    m.cylinder(HOIST, (-0.14, mid, 0.0), (-0.36, mid, 0.0), 0.16, segs=36)                 # gearbox
    m.cylinder(HOIST, (-0.36, mid, 0.0), (-0.40, mid, 0.0), 0.145, segs=36)                # its end cover
    bolt_ring(m, "steel", (-0.40, mid, 0.0), "-x", 0.115, 10)
    m.cylinder("steel", (-0.40, mid - 0.09, 0.0), (-0.41, mid - 0.09, 0.0), 0.018, segs=6)  # oil plug
    # Contactor panel and receiver (south, -z), its door's hinge, the receiver's aerial pointing down.
    m.box(PANEL, (-0.12, -0.53, -0.205), (0.12, -0.22, -0.136))
    m.box(PANEL, (-0.115, -0.525, -0.211), (0.115, -0.225, -0.205))                        # door
    m.cylinder("steel", (0.118, -0.50, -0.208), (0.118, -0.25, -0.208), 0.005, segs=8)    # hinge
    m.box(BLACK, (-0.10, -0.30, -0.216), (-0.06, -0.26, -0.211))                            # door catch
    m.box(BLACK, (0.02, -0.20, -0.19), (0.13, -0.175, -0.136))                              # receiver
    m.box("lamp_lens", (0.03, -0.197, -0.192), (0.05, -0.183, -0.19))                       # its lamp
    m.cylinder(BLACK, (0.135, -0.19, -0.172), (0.135, -0.40, -0.172), 0.007, segs=10)       # aerial, down
    m.cylinder(BLACK, (-0.09, -0.53, -0.17), (-0.09, -0.56, -0.17), 0.012, segs=12)         # cable gland
    # Rating plate: SWL 10 t, yellow and black.
    m.box("label_yellow", (-0.10, -0.43, 0.135), (0.10, -0.31, 0.139))
    m.box("ink_black", (-0.085, -0.415, 0.139), (0.085, -0.385, 0.1405))
    m.box("ink_black", (-0.085, -0.36, 0.139), (0.02, -0.33, 0.1405))
    # Chain guide underneath, where the two falls leave.
    m.box(DARK, (-0.11, -HOIST_DROP, -0.06), (0.11, bot - 0.001, 0.06))
    # The chain bag west of the guide: a black bag on a steel ring hung from two rods, the slack end in it.
    bx = -0.27
    for x in (bx - 0.09, bx + 0.09):
        m.cylinder("steel", (x, bot + 0.02, 0.0), (x, -0.70, 0.0), 0.006, segs=8)
    m.torus("steel", (bx, -0.70, 0.0), (1, 0, 0), (0, 0, 1), 0.11, 0.007, segs=28, tube=8)
    m.cylinder("cloth_black", (bx, -0.705, 0.0), (bx, -1.02, 0.0), 0.105, segs=28)
    m.cylinder("cloth_black", (bx, -1.02, 0.0), (bx, -1.06, 0.0), 0.085, segs=28)
    return m


def hoist_hook():
    """The bottom hook block: a sheave between two yellow plates (the chain's two falls go round it), a
    crosshead, a swivel and a forged hook with its safety catch. Origin at its top, where the falls end;
    the hook's bowl HOOK_BELOW under it."""
    m = Mesh()
    for s in (-1, 1):
        z0, z1 = sorted((s * 0.045, s * 0.06))
        m.box(HOIST, (-0.11, -0.27, z0), (0.11, -0.005, z1))                                    # side plates
        m.cylinder("steel", (0.0, -0.075, s * 0.06), (0.0, -0.075, s * 0.072), 0.03, segs=6)   # pin nuts
        m.cylinder("steel", (-0.08, -0.22, s * 0.06), (-0.08, -0.22, s * 0.068), 0.012, segs=6)
        m.cylinder("steel", (0.08, -0.22, s * 0.06), (0.08, -0.22, s * 0.068), 0.012, segs=6)
    m.box("label_yellow", (-0.07, -0.20, 0.068), (0.07, -0.13, 0.071))                         # SWL 10 t
    m.box("ink_black", (-0.055, -0.19, 0.071), (0.055, -0.165, 0.0725))
    m.cylinder(DARK, (0.0, -0.075, -0.035), (0.0, -0.075, 0.035), HOIST_FALL + 0.012, segs=32)  # sheave
    m.cylinder(DARK, (0.0, -0.075, -0.044), (0.0, -0.075, -0.035), HOIST_FALL - 0.01, segs=32)  # its hub
    m.cylinder(DARK, (0.0, -0.075, 0.035), (0.0, -0.075, 0.044), HOIST_FALL - 0.01, segs=32)
    m.cylinder("steel", (0.0, -0.075, -0.066), (0.0, -0.075, 0.066), 0.016, segs=16)             # pin
    m.box(HOIST, (-0.10, -0.31, -0.066), (0.10, -0.255, 0.066))                                # crosshead
    m.cylinder(DARK, (0.0, -0.31, 0.0), (0.0, -0.335, 0.0), 0.045, segs=24)                    # thrust bearing
    m.cylinder("steel", (0.0, -0.335, 0.0), (0.0, -0.37, 0.0), 0.03, segs=6)                   # swivel nut
    # The hook: a forged shank down from the swivel, the bowl round under it (its seat on the hook's axis,
    # HOOK_BELOW under the block's top), up the far side to the tip, thinning; its sides a little flat.
    pts = [(0.0, -0.355, 0.0), (0.0, -0.372, 0.0), (-0.006, -0.39, 0.0), (-0.016, -0.407, 0.0), (-0.024, -0.425, 0.0)]
    rs = [0.026] * len(pts)
    cx, cy, R = 0.03, -0.445, 0.058      # the bowl; its seat (inside, at the bottom) 0.47 under the top
    for k in range(1, 29):
        a = math.radians(200.0 + 220.0 * k / 28.0)
        pts.append((cx + R * math.cos(a), cy + R * math.sin(a), 0.0))
        rs.append(0.026 - 0.0135 * (k / 28.0) ** 1.3)
    m.sweep(DARK, pts, rs, segs=18, squash=0.8)
    tip = pts[-1]
    # The safety catch: a spring latch from the shank across the throat to the tip.
    m.box("steel", (0.022, -0.392, -0.012), (0.034, -0.376, 0.012))
    m.cylinder("steel", (0.028, -0.384, 0.0), (tip[0] - 0.006, tip[1] - 0.004, 0.0), 0.0035, segs=8)
    return m


def hoist_bridge():
    """The hoist's travelling bridge: the beam the trolley runs on (the old runway's section), spanning the
    shed from wall rail to wall rail, its ends seated on two end carriages whose flanged wheels run on the
    rails (one carriage driven by a geared motor), with the trolley's end stops under the beam and rubber
    buffers at the carriages' ends. Origin: the beam's underside at its middle; the beam along x, y up,
    the carriages along z (the way it travels)."""
    m = Mesh()
    m.ibeam(HOIST, "x", -BRIDGE_HALF, BRIDGE_HALF, (0, BRIDGE_DEPTH / 2.0, 0), depth=BRIDGE_DEPTH, width=RUNWAY_WIDTH, flange=RUNWAY_FLANGE, web=0.011, up="y")
    # Stiffeners down the web every 1.5 m, each side.
    for k in range(-7, 8):
        x = k * 1.5
        for s in (-1, 1):
            z0, z1 = sorted((s * 0.0065, s * 0.07))
            m.box(HOIST, (x - 0.006, RUNWAY_FLANGE + 0.001, z0), (x + 0.006, BRIDGE_DEPTH - RUNWAY_FLANGE - 0.001, z1))
    # The trolley's end stops under the beam, with rubber buffers facing in.
    for s in (-1, 1):
        x0, x1 = sorted((s * (TROLLEY_STOP + 0.37), s * (TROLLEY_STOP + 0.39)))
        m.box(HOIST, (x0, -0.06, -0.13), (x1, -0.001, 0.13))
        b0, b1 = sorted((s * (TROLLEY_STOP + 0.37), s * (TROLLEY_STOP + 0.345)))
        for zs in (-1, 1):
            m.cylinder(RUBBER, (b0, -0.035, zs * 0.107), (b1, -0.035, zs * 0.107), 0.022, segs=16)
    # The end carriages: two side plates either side of the rail, a top plate the beam's end bolts down
    # to, two flanged wheels on the rail, buffers at each end; the west one's drive motor on its inside.
    wheel_r = 0.07
    wy = RAIL_TOP + RAIL_H + wheel_r - BRIDGE_UNDER       # the wheels' centres (below the beam)
    half = 0.45
    for s in (-1, 1):
        x = s * RAIL_X
        for side in (-1, 1):
            p0, p1 = sorted((x + side * 0.055, x + side * 0.07))
            m.box(HOIST, (p0, wy - 0.07, -half + 0.004), (p1, -0.031, half - 0.004))            # side plate
        m.box(HOIST, (x - 0.11, -0.03, -half), (x + 0.11, -0.001, half))                       # top plate
        for z in (-0.32, 0.32):
            m.cylinder("steel_dark", (x - 0.03, wy, z), (x + 0.03, wy, z), wheel_r, segs=28)    # tread
            for side in (-1, 1):
                f0, f1 = sorted((x + side * 0.03, x + side * 0.04))
                m.cylinder("steel_dark", (f0, wy, z), (f1, wy, z), wheel_r + 0.012, segs=28)   # flange
                a0, a1 = sorted((x + side * 0.041, x + side * 0.085))
                m.cylinder("steel", (a0, wy, z), (a1, wy, z), 0.02, segs=12)                   # axle
                n0, n1 = sorted((x + side * 0.0705, x + side * 0.082))
                m.cylinder("steel", (n0, wy, z), (n1, wy, z), 0.03, segs=6)                    # axle nut
        for zs in (-1, 1):
            b0, b1 = sorted((zs * (half + 0.001), zs * (half + 0.036)))
            m.cylinder(RUBBER, (x, wy, b0), (x, wy, b1), 0.035, segs=16)                       # buffer
        # Bolts down through the top plate into the beam's end.
        for dx in (-0.08, 0.08):
            for z in (-0.06, 0.06):
                m.cylinder("steel", (x + dx, -0.0335, z), (x + dx, -0.046, z), 0.012, segs=6)
    # The travel drive: a geared motor on the west carriage's inside plate, at its front wheel.
    gx = -RAIL_X + 0.071
    m.box(HOIST, (gx, wy - 0.08, -0.40), (gx + 0.09, wy + 0.06, -0.22))                         # gearbox
    m.cylinder(HOIST, (gx + 0.09, wy - 0.01, -0.31), (gx + 0.30, wy - 0.01, -0.31), 0.06, segs=24)  # motor
    for k in range(7):
        x = gx + 0.11 + k * 0.025
        m.cylinder(HOIST, (x, wy - 0.01, -0.31), (x + 0.006, wy - 0.01, -0.31), 0.068, segs=24)
    m.cylinder(DARK, (gx + 0.30, wy - 0.01, -0.31), (gx + 0.32, wy - 0.01, -0.31), 0.045, segs=20)
    # The rating, on the beam's south face mid-span: SWL 10 t.
    m.box("label_yellow", (-0.45, 0.06, -RUNWAY_WIDTH / 2.0 - 0.004), (0.45, 0.30, -RUNWAY_WIDTH / 2.0 - 0.001))
    m.box("ink_black", (-0.38, 0.11, -RUNWAY_WIDTH / 2.0 - 0.0056), (0.38, 0.25, -RUNWAY_WIDTH / 2.0 - 0.0042))
    return m


PENDANT_ROD = 0.25       # the dome pendant's drop rod (m): its shade's rim hangs PENDANT_ROD + 0.24 under its top
PENDANT_LIGHT = -(PENDANT_ROD + 0.20)   # where its light goes (m, its own frame): under the bulb, inside the shade


def shed_pendant():
    """The shed's hanging dome pendant (the person, 2026-12-01: "these were the ceiling lamps I wanted back!",
    Poly Haven's hanging industrial lamp in 0.7.1): a canopy, a drop rod, the lamp-holder housing, a
    galvanised dome shade white inside, and its bulb (LAMP_LENS: it glows while the shed's lights are on).
    Origin where it hangs from, y up; its rim PENDANT_ROD + 0.24 m under that."""
    m = Mesh()
    r0 = PENDANT_ROD
    m.cylinder("galvanised", (0.0, 0.0, 0.0), (0.0, -0.02, 0.0), 0.05, segs=20)                 # canopy
    m.cylinder("steel_dark", (0.0, -0.02, 0.0), (0.0, -r0 + 0.06, 0.0), 0.012, segs=10)        # drop rod
    m.cylinder("galvanised", (0.0, -r0 + 0.06, 0.0), (0.0, -r0, 0.0), 0.07, segs=24)           # holder housing
    ys = [0.0, -0.03, -0.08, -0.14, -0.20, -0.24]
    rs = [0.07, 0.10, 0.15, 0.20, 0.235, 0.25]
    pts = [(0.0, -r0 + y, 0.0) for y in ys]
    m.sweep("galvanised", pts, rs, segs=40, caps=False)                                          # dome
    m.sweep("paint_white", pts, [r - 0.006 for r in rs], segs=40, caps=False, inward=True)     # its white inside
    m.torus("galvanised", (0.0, -r0 - 0.24, 0.0), (1, 0, 0), (0, 0, 1), 0.247, 0.0045, segs=40, tube=6)   # rolled rim
    m.sweep(LAMP_LENS, [(0.0, -r0 - 0.02 - d, 0.0) for d in (0.0, 0.02, 0.06, 0.10, 0.13, 0.15)],
            [0.018, 0.035, 0.055, 0.05, 0.03, 0.012], segs=20)                                     # bulb
    return m


def hoist_link():
    """One link of the load chain (13 mm, grade 80): its pitch LINK_PITCH, long along y, origin at its middle."""
    m = Mesh()
    m.torus("steel_dark", (0, 0, 0), (0, 1, 0), (1, 0, 0), 0.0115, 0.0055, stretch=LINK_PITCH + 0.011 - 0.023, segs=14, tube=8)
    return m


def hoist_remote():
    """The hoist's radio remote: a yellow pendant with rubber ends, a red stop button on top, four arrow
    buttons (hook up and down, trolley east and west), a green start and a key, an aerial stub and a
    lanyard ring. Origin in the middle of its grip; long along y, the buttons facing +z."""
    m = Mesh()
    m.box("plastic_yellow", (-0.038, -0.11, -0.028), (0.038, 0.095, 0.028))
    m.box(RUBBER, (-0.042, 0.095, -0.032), (0.042, 0.125, 0.032))
    m.box(RUBBER, (-0.042, -0.14, -0.032), (0.042, -0.11, 0.032))
    m.cylinder("plastic_yellow", (0.0, 0.125, 0.0), (0.0, 0.135, 0.0), 0.024, segs=24)         # stop collar
    m.cylinder("plastic_red", (0.0, 0.135, 0.0), (0.0, 0.16, 0.0), 0.019, segs=24)             # stop button
    m.cylinder(BLACK, (0.028, 0.125, -0.012), (0.028, 0.17, -0.012), 0.006, segs=10)           # aerial stub
    m.box("label_white", (-0.032, -0.07, 0.028), (0.032, 0.085, 0.0288))                       # face label
    for (x, y) in ((0.0, 0.058), (0.0, -0.002), (-0.021, 0.028), (0.021, 0.028)):
        m.cylinder(BLACK, (x, y, 0.0288), (x, y, 0.037), 0.0085, segs=16)                      # arrows
    m.cylinder("display_green", (-0.016, -0.045, 0.0288), (-0.016, -0.045, 0.035), 0.008, segs=16)  # start
    m.cylinder("steel", (0.017, -0.045, 0.0288), (0.017, -0.045, 0.034), 0.008, segs=16)            # key
    m.box(BLACK, (0.0155, -0.0505, 0.034), (0.0185, -0.0395, 0.039))
    m.torus("steel", (0.0, -0.152, 0.0), (0, 1, 0), (0, 0, 1), 0.012, 0.0025, segs=16, tube=6)  # lanyard ring
    return m


def hoist_cradle():
    """The remote's cradle on the wall: a grey back plate screwed on, a cup the remote stands in, and a
    yellow HOIST sign above. Hung on a wall: origin at the middle of its bottom edge, its back on the wall
    (z 0), its front +z. The remote stands in it with its middle at (0, 0.201, 0.042), upright, facing out."""
    m = Mesh()
    m.box(PANEL, (-0.08, 0.0, 0.0), (0.08, 0.49, 0.008))
    for x in (-0.06, 0.06):
        for y in (0.02, 0.38):
            m.cylinder("steel", (x, y, 0.008), (x, y, 0.012), 0.007, segs=6)
    m.box(PANEL, (-0.052, 0.035, 0.009), (0.052, 0.05, 0.082))                                  # cup bottom
    for s in (-1, 1):
        x0, x1 = sorted((s * 0.046, s * 0.052))
        m.box(PANEL, (x0, 0.05, 0.009), (x1, 0.17, 0.082))                                       # cup sides
    m.box(PANEL, (-0.046, 0.05, 0.076), (0.046, 0.11, 0.082))                                    # front lip
    m.box("label_yellow", (-0.075, 0.41, 0.008), (0.075, 0.475, 0.012))                          # HOIST sign
    m.box("ink_black", (-0.06, 0.425, 0.012), (0.06, 0.46, 0.0128))
    return m


def axle_stand():
    """A 3 t axle stand: four splayed legs welded to a square column, a ratchet post and saddle.
    Origin on the floor at its middle; 0.42 m tall at its lowest setting."""
    m = Mesh()
    for sx in (-1, 1):
        for sz in (-1, 1):
            m.cylinder("paint_red", (sx * 0.14, 0.0, sz * 0.14), (sx * 0.025, 0.30, sz * 0.025), 0.011, segs=12)
    m.box("paint_red", (-0.025, 0.12, -0.025), (0.025, 0.32, 0.025))
    m.box("steel", (-0.018, 0.30, -0.018), (0.018, 0.40, 0.018))
    m.box("steel", (-0.05, 0.40, -0.03), (0.05, 0.415, 0.03))
    for s in (-1, 1):
        m.box("steel", (s * 0.05 - 0.004, 0.4005, -0.029), (s * 0.05 + 0.004, 0.44, 0.029))
    m.box("steel_dark", (0.024, 0.24, -0.01), (0.07, 0.25, 0.01))   # the ratchet handle
    return m


def noticeboard():
    """The shed's noticeboard (where the players order a vehicle to start in, Source/DeadIron/Shed): a
    cork board in a dark timber frame, 1.2 x 0.9 m, bare (the game pins a note for each contract), with a
    painted header board. Hung on a wall: origin at the middle of its bottom edge, its back on the wall (z 0),
    its front +z."""
    m = Mesh()
    W, H = 0.60, 0.90
    wood = "crate_wood_dark"
    # The frame: top and bottom rails full width, stiles between them, 4.5 cm proud of the wall.
    m.box(wood, (-W, 0.0, 0.0), (W, 0.05, 0.045))
    m.box(wood, (-W, H - 0.05, 0.0), (W, H, 0.045))
    for x0 in (-W, W - 0.05):
        m.box(wood, (x0 + 0.001, 0.05, 0.001), (x0 + 0.049, H - 0.05, 0.044))
    # The cork, set back in the frame.
    m.box("cardboard_dark", (-W + 0.049, 0.049, 0.003), (W - 0.049, H - 0.049, 0.022))
    # The header: a painted board over the frame, on two cleats.
    m.box("paint_cream", (-0.45, H + 0.03, 0.006), (0.45, H + 0.19, 0.026))
    for x in (-0.35, 0.35):
        m.box(wood, (x - 0.02, H - 0.002, 0.001), (x + 0.02, H + 0.031, 0.020))
    # No notices are modelled: what hangs on the cork is the live contracts, pinned by the game
    # (Source/DeadIron/Contracts/DIContractPinboard, laid out by Sim/Contracts/Pinboard on this cork).
    return m


def order_book():
    """The shed's order book (Source/DeadIron/Shed: where vehicles, the shed's upgrades and the scouts'
    reports are, now the noticeboard is kept for contracts): a plywood backboard 40 cm wide with a timber
    shelf on two steel brackets, a fat ledger lying shut on it with a white label on its cover and a red
    ribbon out of its pages, a second ledger stood against the board, and a pencil. Hung on a wall:
    origin at the middle of its bottom edge, its back on the wall (z 0), its front +z."""
    m = Mesh()
    W = 0.20
    m.box("plywood", (-W, 0.0, 0.0), (W, 0.46, 0.018))                                   # the backboard
    sy0, sy1, sz = 0.10, 0.125, 0.26
    m.box("crate_wood_dark", (-W + 0.001, sy0, 0.0185), (W - 0.001, sy1, sz))           # the shelf
    for x in (-0.14, 0.14):                                                              # its brackets
        m.box("steel_dark", (x - 0.012, 0.012, 0.0185), (x + 0.012, sy0 - 0.001, 0.0235))
        m.box("steel_dark", (x - 0.011, sy0 - 0.006, 0.024), (x + 0.011, sy0 - 0.0005, sz - 0.02))
    # The ledger, shut: boards a hair bigger than its block of pages, a label on the cover.
    bx0, bx1, bz0, bz1 = -0.16, 0.06, 0.05, 0.245
    m.box("leather_brown", (bx0, sy1 + 0.0005, bz0), (bx1, sy1 + 0.005, bz1))
    m.box("paper", (bx0 + 0.004, sy1 + 0.0055, bz0 + 0.005), (bx1 - 0.005, sy1 + 0.050, bz1 - 0.005))
    m.box("leather_brown", (bx0, sy1 + 0.0505, bz0), (bx1, sy1 + 0.055, bz1))
    m.box("leather_brown", (bx0 - 0.004, sy1 + 0.001, bz0 + 0.001), (bx0 + 0.0035, sy1 + 0.0545, bz1 - 0.001))   # the spine
    m.box("label_white", (bx0 + 0.04, sy1 + 0.0552, bz0 + 0.06), (bx1 - 0.04, sy1 + 0.0558, bz1 - 0.06))
    m.box("cloth_red", (bx1 - 0.006, sy1 + 0.030, bz0 + 0.07), (bx1 + 0.03, sy1 + 0.031, bz0 + 0.08))                # the ribbon
    # Last year's ledger, stood on its foot against the board.
    m.box("leather_brown", (0.09, sy1 + 0.0005, 0.02), (0.17, sy1 + 0.25, 0.064))
    m.box("paper", (0.094, sy1 + 0.2505, 0.024), (0.166, sy1 + 0.2525, 0.060))
    # A pencil on the shelf.
    m.cylinder("label_yellow", (0.08, sy1 + 0.004, 0.10), (0.08, sy1 + 0.004, 0.24), 0.0035, segs=6)
    return m


def manual_shelf():
    """The shelf of workshop manuals (Source/DeadIron/Manuals: one book per vehicle, Docs/Manuals.md): a
    plywood backboard 80 cm wide with a timber shelf 22 cm deep on two steel brackets, and a steel book end
    at each end. The books are their own props (manual_book), stood on the shelf's top at 0.085 m.
    Hung on a wall: origin at the middle of its bottom edge, its back on the wall (z 0), its front +z."""
    m = Mesh()
    W = 0.40
    m.box("plywood", (-W, 0.0, 0.0), (W, 0.40, 0.018))                                   # the backboard
    sy0, sy1, sz = 0.06, 0.085, 0.24
    m.box("crate_wood_dark", (-W + 0.001, sy0, 0.0185), (W - 0.001, sy1, sz))           # the shelf
    for x in (-0.30, 0.30):                                                              # its brackets
        m.box("steel_dark", (x - 0.012, 0.008, 0.0185), (x + 0.012, sy0 - 0.001, 0.0235))
        m.box("steel_dark", (x - 0.011, sy0 - 0.006, 0.024), (x + 0.011, sy0 - 0.0005, sz - 0.02))
    for x in (-W + 0.012, W - 0.016):                                                    # the book ends
        m.box("steel_dark", (x, sy1 + 0.0005, 0.03), (x + 0.004, sy1 + 0.16, 0.20))
        m.box("steel_dark", (x - 0.03 if x > 0 else x + 0.0045, sy1 + 0.0005, 0.031), (x - 0.0005 if x > 0 else x + 0.034, sy1 + 0.0025, 0.199))
    return m


def manual_book():
    """One workshop manual, stood upright on the manual shelf with its spine out (Source/DeadIron/Manuals:
    the game tints its cloth to the vehicle's colour, prints the vehicle's name down the spine and makes it
    glow when it is looked at). Cloth-bound boards over a block of pages, two brass bands across the spine.
    4.4 cm thick, 27 cm tall, 20 cm deep. Origin at the middle of its foot; its spine +z, its top +y."""
    m = Mesh()
    T, H, D = 0.022, 0.27, 0.10
    c = "cloth_green"
    m.box(c, (-T, 0.0, -D), (-T + 0.003, H, D))                                          # the boards
    m.box(c, (T - 0.003, 0.0, -D), (T, H, D))
    m.box(c, (-T + 0.0005, 0.0005, D - 0.004), (T - 0.0005, H - 0.0005, D + 0.0005))    # the spine
    m.box("paper", (-T + 0.0031, 0.004, -D + 0.002), (T - 0.0031, H - 0.004, D - 0.0041))   # the pages
    for y in (0.035, 0.225):                                                             # brass bands
        m.box("brass", (-T + 0.0025, y, D + 0.0001), (T - 0.0025, y + 0.006, D + 0.0012))
    return m


def note_sheet():
    """A sheet pinned to the noticeboard for a contract that came to the board (the game pins one for each
    live contract and writes on it: Source/DeadIron/Contracts/DIContractPinboard): 19 x 24 cm of paper.
    Origin at its middle; its face +z, its top +y."""
    m = Mesh()
    m.box("paper", (-0.095, -0.12, -0.0004), (0.095, 0.12, 0.0004))
    return m


def note_slip():
    """A message slip pinned to the noticeboard for a job taken down from the CB or come upon: 19 x 21 cm
    of yellow pad paper. Origin at its middle; its face +z, its top +y."""
    m = Mesh()
    m.box("label_yellow", (-0.095, -0.105, -0.0004), (0.095, 0.105, 0.0004))
    return m


def note_pin():
    """The drawing pin through the head of a pinned note: a steel shank and a red head, 2 cm long.
    Origin at the shank's point; it sticks out along +z."""
    m = Mesh()
    m.cylinder("steel", (0.0, 0.0, 0.0), (0.0, 0.0, 0.0125), 0.0012, segs=6)
    m.cylinder("plastic_red", (0.0, 0.0, 0.012), (0.0, 0.0, 0.02), 0.0055, segs=12)
    return m


def light_switch():
    """The shed's light switch (Source/DeadIron/Shed: the lamps on and off): a galvanised surface box with
    a grey plate and a black rocker, its conduit running 0.6 m up the wall, and a label under the rocker.
    Hung on a wall: origin at the middle of its bottom edge, its back on the wall (z 0), its front +z."""
    m = Mesh()
    m.box("galvanised", (-0.06, 0.0, 0.0), (0.06, 0.12, 0.045))                          # the box
    m.box("plastic_grey", (-0.055, 0.005, 0.045), (0.055, 0.115, 0.052))                 # the plate on it
    m.box("plastic_black", (-0.018, 0.052, 0.052), (0.018, 0.098, 0.064))                # the rocker, up (on)
    m.box("label_white", (-0.03, 0.018, 0.052), (0.03, 0.038, 0.0528))                   # LIGHTS
    m.cylinder("galvanised", (0.0, 0.119, 0.022), (0.0, 0.72, 0.022), 0.011, segs=12)    # the conduit up the wall
    return m


def body_press():
    """The panel beater's 30 t shop press (Source/DeadIron/Repair: a bent loose part laid on its bed comes
    straight with a few pumps of its handle, Docs/Repair.md): an H-frame of red channel uprights on splayed
    feet, a top beam carrying a hand-pumped bottle ram with a chrome rod and a saddle, the bed of two
    channels on pins through the uprights at a working height, two V-blocks on it, the pump with its long
    handle on the right upright and a pressure gauge. Origin on the floor at its middle; its front (+z)
    faces the room. A part goes in lying flat, its long way front to back. Nothing shares a plane: every piece stands a few mm into or clear of its neighbour."""
    m = Mesh()
    R, S, D = "paint_red", "steel", "steel_dark"
    ux, uw, ud = 0.62, 0.10, 0.10        # uprights: centres at x +-ux, 10 x 10 cm channel (1.14 m between them: a door goes in)
    top = 1.72
    for sx in (-1, 1):
        x0 = sx * ux - uw / 2
        # The channel: a web on the inside and two flanges front and back (the web a hair longer and
        # wider than the flanges, so no face of one lies on a face of the other).
        m.box(R, (x0 + 0.002, 0.06, -ud / 2), (x0 + uw - 0.002, top, -ud / 2 + 0.012))
        m.box(R, (x0 + 0.002, 0.06, ud / 2 - 0.012), (x0 + uw - 0.002, top, ud / 2))
        web_x = x0 + (uw - 0.012 if sx < 0 else 0.0)
        m.box(R, (web_x, 0.063, -ud / 2 + 0.011), (web_x + 0.012, top - 0.003, ud / 2 - 0.011))
        # Its foot: a length of angle across, front to back, under the upright.
        m.box(D, (x0 - 0.03, 0.002, -0.32), (x0 + uw + 0.03, 0.012, 0.32))
        m.box(D, (x0 + uw / 2 - 0.006, 0.011, -0.318), (x0 + uw / 2 + 0.006, 0.061, 0.318))
        # Pin holes up the upright: steel pins at the bed's height and two spare ones.
        for y in (0.55, 0.78, 1.01):
            m.cylinder(S, (sx * ux, y, -ud / 2 - 0.025), (sx * ux, y, ud / 2 + 0.025), 0.014, segs=12)
    # The top beam: two channels across, front and back, the ram hung between them.
    for sz in (-1, 1):
        z0, z1 = (ud / 2 + 0.002, ud / 2 + 0.062) if sz > 0 else (-ud / 2 - 0.062, -ud / 2 - 0.002)
        m.box(R, (-ux - uw / 2 - 0.004 - 0.001 * sz, top - 0.16 - 0.001 * sz, z0), (ux + uw / 2 + 0.004 + 0.001 * sz, top + 0.004 + 0.001 * sz, z1))
    m.box(R, (-0.11, top - 0.012, -ud / 2 + 0.003), (0.11, top + 0.002, ud / 2 - 0.003))
    # The bed: two channels on the 0.78 m pins, a gap between them for the ram's push to go through.
    bed = 0.78
    for sz in (-1, 1):
        z0, z1 = (0.03, 0.16) if sz > 0 else (-0.16, -0.03)
        m.box(R, (-ux - uw / 2 - 0.012, bed + 0.015, z0), (ux + uw / 2 + 0.012, bed + 0.135, z1))
    # Two V-blocks on the bed, a part lies across them.
    for sx in (-1, 1):
        cx = sx * 0.32
        m.box(D, (cx - 0.07, bed + 0.137, -0.12), (cx + 0.07, bed + 0.187, 0.12))
        m.box(S, (cx - 0.05, bed + 0.186, -0.1), (cx - 0.012, bed + 0.226, 0.1))
        m.box(S, (cx + 0.012, bed + 0.186, -0.1), (cx + 0.05, bed + 0.226, 0.1))
    # The bottle ram, upside down from the top beam: body, chrome rod, serrated saddle.
    m.cylinder(R, (0, top - 0.011, 0), (0, top - 0.30, 0), 0.055, segs=32)
    m.cylinder(D, (0, top - 0.299, 0), (0, top - 0.33, 0), 0.06, segs=32)
    m.cylinder("chrome", (0, top - 0.32, 0), (0, top - 0.47, 0), 0.032, segs=32)
    m.cylinder(D, (0, top - 0.465, 0), (0, top - 0.50, 0), 0.05, segs=32)
    # Return springs either side of the ram, top beam to saddle.
    for sx in (-1, 1):
        m.cylinder(S, (sx * 0.085, top - 0.16, 0), (sx * 0.085, top - 0.48, 0), 0.007, segs=8)
        m.box(S, (min(sx * 0.085, sx * 0.045) - 0.004, top - 0.488, -0.006), (max(sx * 0.085, sx * 0.045) + 0.004, top - 0.478, 0.006))
    # The pump on the right upright: its body, the hose to the ram, the handle in its socket, the gauge.
    px = ux + uw / 2 + 0.002
    m.box(D, (px, 1.06, -0.05), (px + 0.09, 1.2, 0.05))
    m.cylinder(R, (px + 0.045, 1.2, 0), (px + 0.045, 1.36, 0), 0.032, segs=20)
    m.cylinder("chrome", (px + 0.045, 1.359, 0), (px + 0.045, 1.42, 0), 0.012, segs=12)
    m.sweep("rubber", [(px + 0.045, 1.13, 0.06), (px + 0.03, 1.3, 0.14), (0.4, 1.55, 0.14), (0.07, top - 0.2, 0.09)], [0.009] * 4, segs=10)
    m.box(D, (px + 0.025, 1.415, -0.015), (px + 0.065, 1.455, 0.015))
    m.cylinder(S, (px + 0.045, 1.44, 0.0), (px + 0.62, 1.52, 0.0), 0.011, segs=12)
    m.cylinder("rubber", (px + 0.5, 1.5033, 0.0), (px + 0.64, 1.5228, 0.0), 0.016, segs=14)
    m.cylinder(D, (px + 0.09, 1.13, 0.0), (px + 0.13, 1.13, 0.0), 0.012, segs=12)
    m.cylinder("chrome", (px + 0.129, 1.13, 0.0), (px + 0.15, 1.13, 0.0), 0.04, segs=24)
    m.cylinder("plastic_white", (px + 0.1495, 1.13, 0.0), (px + 0.152, 1.13, 0.0), 0.034, segs=24)
    return m

# The office corner (the person, 2026-12-09: "an office table with a seat at it / On the table should be the
# parts manual / The CB radio / The Haynes Manual bookshelf / The radio for music ... It's like a mini office in
# the workshop"): a steel desk against the east wall under the noticeboard, its swivel chair, and the music
# radio standing on it (the parts book's desk version is Tools/shop's, the CB base station's Tools/radio's).
DESK_W, DESK_D, DESK_H = 1.60, 0.66, 0.76     # across, out from the wall, the top's height (m)
DESK_PAINT = "paint_green"                    # Ministry green steel, as a 1970s works office had


def office_desk():
    """The office corner's desk: a 1970s single-pedestal steel desk, 1.6 x 0.66 m, its top 0.76 m up: a
    hardboard-brown laminate top with an aluminium edge strip, a three-drawer pedestal on the right (chrome
    bar pulls, brass card holders), a shallow pencil drawer over the kneehole, a slab end on the left, a
    modesty panel at the back and rubber feet. Stands against a wall: origin on the floor at the middle of
    its back edge, its back toward the wall (z 0), its front (the kneehole) +z."""
    m = Mesh()
    W, D, H = DESK_W / 2, DESK_D, DESK_H
    P = DESK_PAINT
    top0 = H - 0.026                                                                    # the top's underside
    m.box("wood_top", (-W, top0, 0.004), (W, H, D - 0.004))                             # the top
    m.box("aluminium", (-W - 0.002, top0 + 0.002, D - 0.0035), (W + 0.002, H - 0.002, D - 0.0005))   # its edge strip
    # The pedestal: a steel carcass under the right of the top, three drawers in its front.
    px0, px1 = W - 0.40, W - 0.02
    under = top0 - 0.002
    m.box(P, (px0, 0.03, 0.02), (px1, under, D - 0.02))
    fronts = [(0.04, 0.30), (0.31, 0.50), (0.51, under - 0.01)]
    for k, (y0, y1) in enumerate(fronts):
        m.box(P, (px0 + 0.008, y0, D - 0.0195), (px1 - 0.008, y1, D - 0.004))
        cy = y1 - 0.045
        cx = (px0 + px1) / 2
        m.cylinder("chrome", (cx - 0.07, cy, D - 0.0035), (cx + 0.07, cy, D - 0.0035), 0.0065, segs=10)   # the pull
        for x in (cx - 0.075, cx + 0.075):
            m.box("chrome", (x - 0.006, cy - 0.008, D - 0.0039), (x + 0.006, cy + 0.008, D + 0.006))
        m.box("brass", (cx - 0.04, cy - 0.045, D - 0.0039), (cx + 0.04, cy - 0.022, D - 0.0015))        # a card holder
        m.box("label_white", (cx - 0.034, cy - 0.041, D - 0.0014), (cx + 0.034, cy - 0.026, D - 0.0011))
    # The pencil drawer over the kneehole.
    kx0, kx1 = -W + 0.04, px0 - 0.005
    m.box(P, (kx0, top0 - 0.075, 0.03), (kx1, top0 - 0.003, D - 0.02))
    m.box(P, (kx0 + 0.006, top0 - 0.072, D - 0.0195), (kx1 - 0.006, top0 - 0.006, D - 0.004))
    kc = (kx0 + kx1) / 2
    m.cylinder("chrome", (kc - 0.06, top0 - 0.04, D - 0.0035), (kc + 0.06, top0 - 0.04, D - 0.0035), 0.0055, segs=10)
    for x in (kc - 0.065, kc + 0.065):
        m.box("chrome", (x - 0.005, top0 - 0.047, D - 0.0039), (x + 0.005, top0 - 0.033, D + 0.005))
    # The slab end on the left and the modesty panel across the back.
    m.box(P, (-W + 0.012, 0.03, 0.02), (-W + 0.035, under, D - 0.02))
    m.box(P, (-W + 0.036, 0.22, 0.03), (px0 - 0.001, top0 - 0.077, 0.048))
    # Rubber feet under the end and the pedestal.
    for x in (-W + 0.0235, px0 + 0.03, px1 - 0.03):
        for z in (0.06, D - 0.06):
            m.box("rubber", (x - 0.011, 0.0, z - 0.02), (x + 0.011, 0.0295, z + 0.02))
    return m


def office_chair():
    """The desk's chair: a 1970s swivel office chair, a chrome column on a five-star steel base with twin
    castors, a padded brown vinyl seat on a steel pan, and a padded back on a bent steel bar. Origin on the
    floor under the column; the sitter faces +z."""
    m = Mesh()
    R = 0.255                                                                            # the star's reach
    hub = 0.10
    for k in range(5):
        a = math.radians(90 + 72 * k)
        dx, dz = math.cos(a), math.sin(a)
        m.cylinder("steel_dark", (dx * 0.03, hub, dz * 0.03), (dx * R, 0.075, dz * R), 0.014, segs=10)   # a leg
        cx, cz = dx * (R + 0.005), dz * (R + 0.005)
        m.cylinder("steel_dark", (cx, 0.075, cz), (cx, 0.058, cz), 0.006, segs=8)                       # its stem
        m.cylinder("plastic_black", (cx - dz * 0.018, 0.029, cz + dx * 0.018), (cx + dz * 0.018, 0.029, cz - dx * 0.018), 0.029, segs=14)   # castor
    m.cylinder("steel_dark", (0, 0.07, 0), (0, 0.13, 0), 0.04, segs=20)                    # the hub
    m.cylinder("chrome", (0, 0.129, 0), (0, 0.40, 0), 0.025, segs=18)                      # the column
    m.cylinder("steel_dark", (0, 0.399, 0), (0, 0.425, 0), 0.06, segs=18)                  # the swivel
    m.box("steel_dark", (-0.21, 0.425, -0.21), (0.21, 0.44, 0.20))                         # the seat pan
    m.box("leather_brown", (-0.225, 0.441, -0.225), (0.225, 0.505, 0.215))                 # the seat
    m.box("leather_brown", (-0.215, 0.505, -0.215), (0.215, 0.515, 0.205))                 # its crown
    # The back's bar: back from under the seat, then up behind the back.
    m.box("steel_dark", (-0.025, 0.395, -0.30), (0.025, 0.424, -0.05))
    m.box("steel_dark", (-0.025, 0.395, -0.325), (0.025, 0.80, -0.301))
    m.box("leather_brown", (-0.20, 0.60, -0.30), (0.20, 0.88, -0.245))                     # the back
    m.box("steel_dark", (-0.17, 0.62, -0.3245), (0.17, 0.86, -0.3005))                     # its steel shell
    return m


def shed_radio():
    """The music radio, stood on the office desk (Source/DeadIron/Upgrades/DIShedRadio): a 1970s portable
    trannie in a red case, a chrome grille on the left of its front, a cream tuning dial behind glass on the
    right, two knobs and a band switch, a black carry handle on top and its telescopic aerial folded down
    along the back. Stands on a top: origin at the middle of its bottom's back edge, its front +z. (It
    replaces the Torque Shed radio on its wall shelf, which the desk has no need of; the game finds it by
    this name, Upgrades/DIUpgradeSubsystem.)"""
    m = Mesh()
    W, H, D = 0.21, 0.22, 0.12
    z0, z1 = 0.012, 0.012 + D
    m.box("plastic_red", (-W, 0.012, z0), (W, 0.012 + H, z1))                             # the case
    for x in (-W + 0.03, W - 0.03):
        for z in (z0 + 0.02, z1 - 0.02):
            m.box("rubber", (x - 0.012, 0.0, z - 0.012), (x + 0.012, 0.0115, z + 0.012))   # feet
    f = z1 + 0.0005
    m.box("paint_black", (-W + 0.015, 0.03, z1 - 0.002), (0.0, H - 0.01, f + 0.002))       # the grille's surround
    for k in range(9):
        y = 0.045 + k * 0.018
        m.box("chrome", (-W + 0.025, y, f + 0.0021), (-0.01, y + 0.007, f + 0.0045))       # its bars
    m.box("paint_cream", (0.02, 0.10, z1 - 0.001), (W - 0.02, H - 0.01, f + 0.002))         # the dial
    for k in range(7):
        x = 0.035 + k * 0.022
        m.box("ink_black", (x, 0.16, f + 0.0021), (x + 0.0015, 0.19, f + 0.0026))         # its marks
    m.box("plastic_red", (0.10, 0.12, f + 0.0027), (0.103, 0.215, f + 0.0031))             # its needle
    m.box("glass", (0.018, 0.098, f + 0.0032), (W - 0.018, H - 0.008, f + 0.0042))         # the glass
    for x in (0.06, 0.15):
        m.cylinder("plastic_black", (x, 0.055, z1 - 0.001), (x, 0.055, z1 + 0.022), 0.021, segs=20)   # knobs
        m.cylinder("chrome", (x, 0.055, z1 + 0.0215), (x, 0.055, z1 + 0.024), 0.012, segs=16)
    m.box("plastic_black", (0.095, 0.045, f), (0.115, 0.065, z1 + 0.012))                  # the band switch
    # The carry handle, and the aerial folded along the back.
    for x in (-W + 0.04, W - 0.04):
        m.box("plastic_black", (x - 0.012, 0.012 + H - 0.003, (z0 + z1) / 2 - 0.012), (x + 0.012, 0.012 + H + 0.03, (z0 + z1) / 2 + 0.012))
    m.cylinder("plastic_black", (-W + 0.04, 0.012 + H + 0.042, (z0 + z1) / 2), (W - 0.04, 0.012 + H + 0.042, (z0 + z1) / 2), 0.012, segs=12)
    m.cylinder("chrome", (W - 0.03, H - 0.01, z0 - 0.006), (-W + 0.05, H - 0.01, z0 - 0.006), 0.004, segs=8)
    m.cylinder("chrome", (-W + 0.055, H - 0.01, z0 - 0.006), (-W + 0.035, H - 0.01, z0 - 0.006), 0.0065, segs=8)
    return m


MODELS = {
    "shed_frame_yard": shed_frame_yard,
    "hoist_trolley": hoist_trolley,
    "hoist_bridge": hoist_bridge,
    "shed_pendant": shed_pendant,
    "hoist_hook": hoist_hook,
    "hoist_link": hoist_link,
    "hoist_remote": hoist_remote,
    "hoist_cradle": hoist_cradle,
    "axle_stand": axle_stand,
    "noticeboard": noticeboard,
    "order_book": order_book,
    "manual_shelf": manual_shelf,
    "manual_book": manual_book,
    "note_sheet": note_sheet,
    "note_slip": note_slip,
    "note_pin": note_pin,
    "light_switch": light_switch,
    "body_press": body_press,
    "office_desk": office_desk,
    "office_chair": office_chair,
    "shed_radio": shed_radio,
}


def main():
    check = "--check" in sys.argv
    os.makedirs(OUT, exist_ok=True)
    bad = 0
    for name, make in MODELS.items():
        m = make()
        tris = m.triangles()
        z = check_coplanar(tris)
        lo, hi = tris.reshape(-1, 3).min(0), tris.reshape(-1, 3).max(0)
        path = os.path.join(OUT, name + ".glb")
        if check:
            tmp = path + ".check"
            m.write_glb(tmp, name)
            same = os.path.exists(path) and hashlib.sha1(open(path, "rb").read()).digest() == hashlib.sha1(open(tmp, "rb").read()).digest()
            os.remove(tmp)
            if not same:
                print("%s: Data/Shed/Models/%s.glb isn't what make_shed_models.py makes: run it and commit" % (name, name))
                bad += 1
        else:
            m.write_glb(path, name)
        print("%-16s %6d triangles, %s to %s m, %d coplanar pairs" % (name, len(tris), np.round(lo, 2), np.round(hi, 2), z))
        if z:
            bad += 1
    if bad:
        print("make_shed_models: FAILED")
        sys.exit(1)
    print("make_shed_models: PASS")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""The shed upgrades' own models: the props no kit has (Docs/Upgrades.md). Built like the shed's own
(Tools/shed/make_shed_models.py, its mesh kit Tools/shed/meshkit.py): real sizes, slots named by
Data/Env/TorqueShed/Props/materials.json keys so Tools/shed/ue_shed.py gives them the same scanned
surfaces (painted steel, galvanised, worn timber, rubber, brass) as every other shed prop. Nothing is
an engine shape and nothing is a flat colour. Plain Python + numpy; writes Data/Upgrades/Models/<id>.glb
(committed) and proves each has no two faces in one plane facing the same way (z-fighting).

    python3 Tools/upgrades/make_upgrade_models.py          write them
    python3 Tools/upgrades/make_upgrade_models.py --check  check that what's committed is what this makes (CI)

Frame: torque-shed-ue's prop frame (metres, y up, its right +x, its front +z). Floor props have their
origin on the floor at their middle; wall props at the middle of their bottom edge with their back on
the wall (z 0). gutter_and_butt is laid out in the yard barn's own frame (as shed_frame_yard is: origin
on the floor at the barn's middle, +x east, +z north), so it goes in at that point, yaw 0.
"""
import hashlib
import math
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "Tools", "shed"))
from meshkit import Mesh, check_coplanar  # noqa: E402

OUT = os.path.join(ROOT, "Data", "Upgrades", "Models")
# The yard barn's roof, walls and frame went up a metre on 2026-12-01 (Tools/shed/make_shed_models.py RAISE):
# what hangs off its eaves or roof (the gutter, the stove's flue, the fourth wall's header) goes up with it.
RAISE = 1.0
LENS = "led_white"   # what glows while a lamp is on (Shed/ADIShedLights::LensSlot)


def ring(m, slot, c, r, w, y0, y1, segs=28):
    """A tube's wall (no caps) from y0 to y1 at (c x, c z): r outer radius, w wall: outer and inner faces."""
    m.cylinder(slot, (c[0], y0, c[1]), (c[0], y1, c[1]), r, segs=segs, caps=False)


def gutter_and_butt():
    """The roof's gutter, downpipe and water butt (the person, 2026-12-03: "make the guttering on the roof
    edge to collect water and then a downpipe which joins to the water butt - create a new model for water
    butt. Also put water butt round the side of the corner"). A grey half-round gutter hung under the
    roof's front edge (the roof sheet's edge at z -6.30, its underside 5.99 m + RAISE; the sheet drips into
    the trough's middle), falling to an outlet at the west end; a 68 mm downpipe from the outlet, swan-necked
    back round the corner onto the west wall's outside face (x -12.00), down it to a rain diverter, and a
    spout into the lid of a 250 litre ribbed green butt on a black stand against that wall, round the corner
    from the front. Its brass tap faces the front (south), a can's height off the ground. The yard's ground
    is 5 cm under the floor (y -0.05)."""
    m = Mesh()
    under = 5.99 + RAISE                 # the roof's underside
    gz = -6.30                           # the roof's front edge: the trough's middle
    gx0, gx1 = -12.28, 12.28
    n = 12
    for k in range(n):
        x0 = gx0 + (gx1 - gx0) * k / n
        x1 = x0 + (gx1 - gx0) / n - 0.004
        y = under - 0.135 + 0.03 * k / n                                     # the bottom: 3 cm fall to the west
        # A half-round trough of five strips (back, back chamfer, bottom, front chamfer, front lip), 15 cm across.
        prof = [(gz + 0.075, y + 0.085), (gz + 0.068, y + 0.035), (gz + 0.035, y), (gz - 0.035, y), (gz - 0.068, y + 0.035), (gz - 0.075, y + 0.085)]
        for (z0, y0), (z1, y1) in zip(prof[:-1], prof[1:]):
            m.quad("plastic_grey", (x0, y0, z0), (x1, y0, z0), (x1, y1, z1), (x0, y1, z1))               # inside
            m.quad("plastic_grey", (x1, y0 - 0.004, z0 + 0.0), (x0, y0 - 0.004, z0 + 0.0), (x0, y1 - 0.004, z1), (x1, y1 - 0.004, z1))   # outside
        m.box("plastic_black", (x1 - 0.02, y - 0.012, gz - 0.082), (x1 + 0.004, y - 0.006, gz + 0.082))   # union joint under it
    for x in np.linspace(gx0 + 0.2, gx1 - 0.2, 25):
        # Brackets: a strap down from the roof's underside to the trough's back and round under it.
        m.box("galvanised", (x - 0.012, under - 0.15, gz + 0.078), (x + 0.012, under, gz + 0.083))
        m.box("galvanised", (x - 0.012, under - 0.156, gz - 0.06), (x + 0.012, under - 0.151, gz + 0.083))
    for x in (gx0 - 0.005, gx1):
        m.box("plastic_grey", (x, under - 0.14, gz - 0.078), (x + 0.005, under - 0.045, gz + 0.078))      # stop ends
    # The outlet and the downpipe.
    ox = -12.12
    m.cylinder("plastic_grey", (ox, under - 0.132, gz), (ox, under - 0.27, gz), 0.045, segs=20)           # the outlet's socket
    wx, wz = -12.06, -5.80               # down the west wall's outside face, 20 cm back from the corner
    path = [(ox, under - 0.26, gz), (ox, under - 0.42, gz), (ox + 0.01, under - 0.50, gz + 0.06), (wx - 0.005, under - 0.82, wz - 0.06),
            (wx, under - 0.90, wz), (wx, 1.52, wz)]
    m.sweep("plastic_grey", path, [0.034] * len(path), segs=16)
    for y in (under - 1.1, 5.2, 3.6, 2.2):
        m.box("steel_dark", (wx - 0.045, y, wz - 0.05), (-12.002, y + 0.03, wz + 0.05))                   # clips to the wall
    bx, bz = -12.40, -5.42               # the butt: against the west wall, round the corner from the front
    m.cylinder("plastic_black", (wx, 1.52, wz), (wx, 1.34, wz), 0.047, segs=20)                           # the rain diverter
    m.cylinder("plastic_grey", (wx, 1.335, wz), (wx, 0.02, wz), 0.034, segs=16)                           # on down to the ground
    m.box("concrete", (wx - 0.14, -0.06, wz - 0.14), (wx + 0.06, 0.02, wz + 0.14))                       # the gully it runs to
    spout = [(wx, 1.43, wz), (wx - 0.10, 1.40, wz + 0.10), (bx + 0.10, 1.33, bz - 0.12), (bx + 0.05, 1.27, bz - 0.06)]
    m.sweep("plastic_black", spout, [0.02] * len(spout), segs=12)                                         # the spout to the butt's lid
    # The stand: a black moulded pedestal with a recess for the can under the tap.
    m.sweep("plastic_black", [(bx, -0.06, bz), (bx, 0.0, bz), (bx, 0.30, bz), (bx, 0.335, bz)], [0.30, 0.30, 0.255, 0.27], segs=40)
    # The butt: a tapered barrel with a belly, three moulded ribs, a rolled rim and a domed lid with a knob.
    ys = [0.335, 0.36, 0.55, 0.80, 1.05, 1.20, 1.225]
    rs = [0.235, 0.262, 0.292, 0.305, 0.300, 0.290, 0.296]
    m.sweep("paint_bin_green", [(bx, y, bz) for y in ys], rs, segs=48)
    for y in (0.50, 0.78, 1.06):
        m.torus("paint_bin_green", (bx, y, bz), (1, 0, 0), (0, 0, 1), 0.300, 0.011, segs=48, tube=8)       # ribs
    m.torus("paint_bin_green", (bx, 1.222, bz), (1, 0, 0), (0, 0, 1), 0.297, 0.009, segs=48, tube=8)      # rim
    m.sweep("plastic_black", [(bx, 1.228, bz), (bx, 1.245, bz), (bx, 1.268, bz), (bx, 1.278, bz)], [0.305, 0.300, 0.20, 0.06], segs=48)   # lid
    m.cylinder("plastic_black", (bx, 1.276, bz), (bx, 1.305, bz), 0.035, segs=16)                         # its knob
    m.cylinder("plastic_black", (bx - 0.24, 1.12, bz + 0.16), (bx - 0.31, 1.12, bz + 0.21), 0.022, segs=12)   # overflow stub
    # The tap, low on the front (south) side.
    ty = 0.43
    m.cylinder("plastic_black", (bx, ty, bz - 0.268), (bx, ty, bz - 0.295), 0.03, segs=16)                # its boss
    m.cylinder("brass", (bx, ty, bz - 0.29), (bx, ty, bz - 0.37), 0.016, segs=12)
    m.cylinder("brass", (bx, ty - 0.002, bz - 0.36), (bx, ty - 0.05, bz - 0.36), 0.012, segs=12)
    m.box("brass", (bx - 0.035, ty + 0.022, bz - 0.352), (bx + 0.035, ty + 0.033, bz - 0.338))            # the lever
    m.cylinder("brass", (bx, ty + 0.014, bz - 0.345), (bx, ty + 0.024, bz - 0.345), 0.009, segs=10)
    return m


def fuel_tank():
    """The diesel bund (the person, 2026-12-03: "new model for diesel bund - make diesel can sit on floor next
    to bund rather than hovering in air"): a 1,000 litre horizontal steel tank on two cradles inside an open
    steel bund tray (110 % of the tank, its walls 45 cm high, stiffened outside, a drain plug at one corner),
    the tank's manhole, vent, contents gauge and a red rotary hand pump on its top with the delivery hose
    coiled on a hook on the tray's front and the nozzle in its holster. Green, with DIESEL and NO SMOKING
    plates. Floor prop, its front (+z) the pump's side; 1.80 x 1.10 m, 1.45 m to the pump's handle. Its can
    is laid by the game on the floor beside it (the catalogue's tapBeside), not on it."""
    m = Mesh()
    W, D, T = 0.90, 0.55, 0.45          # the tray's half width, half depth, wall height
    t = 0.006
    m.box("paint_green", (-W, 0.0, -D), (W, 0.012, D))                                              # the tray's floor
    for z0, z1 in ((-D, -D + t), (D - t, D)):
        m.box("paint_green", (-W, 0.0121, z0), (W, T, z1))                                         # front and back walls
    for x0, x1 in ((-W, -W + t), (W - t, W)):
        m.box("paint_green", (x0, 0.0121, -D + t + 0.0005), (x1, T, D - t - 0.0005))              # end walls
    for z, out in ((D, 1.0), (-D, -1.0)):
        for x in (-0.55, 0.0, 0.55):
            z0, z1 = sorted((z + out * 0.0005, z + out * 0.04))
            m.box("paint_green", (x - 0.03, 0.02, z0), (x + 0.03, T - 0.03, z1))                   # stiffeners
        z0, z1 = sorted((z + out * 0.002, z + out * 0.05))
        m.box("paint_green", (-W - 0.0005, T - 0.04, z0), (W + 0.0005, T, z1))                    # the lip
    m.cylinder("steel_dark", (W - 0.12, 0.05, D), (W - 0.12, 0.05, D + 0.04), 0.022, segs=14)       # drain plug
    # The tank: 1.50 m long, 0.94 m across, on two cradles, its axis along x.
    R, L, ay = 0.47, 0.75, 0.62
    for x in (-0.45, 0.45):
        m.box("steel_dark", (x - 0.05, 0.0121, -0.32), (x + 0.05, ay - R + 0.06, 0.32))            # cradles
    m.cylinder("paint_green", (-L, ay, 0.0), (L, ay, 0.0), R, segs=40)
    for x in (-L, L):
        m.cylinder("paint_green", (x, ay, 0.0), (x + (-0.04 if x < 0 else 0.04), ay, 0.0), R - 0.06, segs=40)   # dished ends
    for x in (-0.60, 0.60):
        m.torus("steel_dark", (x, ay, 0.0), (0, 1, 0), (0, 0, 1), R + 0.006, 0.012, segs=40, tube=6)          # hoops
    top = ay + R
    m.cylinder("paint_green", (-0.40, top - 0.02, 0.0), (-0.40, top + 0.06, 0.0), 0.20, segs=32)       # manhole
    for k in range(8):
        a = k * math.pi / 4
        m.cylinder("steel", (-0.40 + 0.17 * math.cos(a), top + 0.06, 0.17 * math.sin(a)),
                   (-0.40 + 0.17 * math.cos(a), top + 0.08, 0.17 * math.sin(a)), 0.012, segs=8)          # its bolts
    m.cylinder("steel", (0.10, top - 0.02, -0.15), (0.10, top + 0.30, -0.15), 0.025, segs=12)         # vent pipe
    m.cylinder("steel", (0.10, top + 0.30, -0.15), (0.10, top + 0.34, -0.15), 0.05, segs=16)          # its cap
    m.cylinder("steel", (-0.05, top - 0.02, 0.18), (-0.05, top + 0.05, 0.18), 0.05, segs=16)          # contents gauge
    m.cylinder("paint_white", (-0.05, top + 0.05, 0.18), (-0.05, top + 0.055, 0.18), 0.045, segs=20)
    m.box("ink_black", (-0.052, top + 0.0552, 0.15), (-0.048, top + 0.057, 0.21))
    # The pump on its boss.
    px, pz = 0.45, 0.12
    m.cylinder("steel", (px, top - 0.02, pz), (px, top + 0.08, pz), 0.05, segs=16)
    m.cylinder("paint_red", (px, top + 0.08, pz), (px, top + 0.34, pz), 0.09, segs=28)               # body
    m.cylinder("paint_red", (px, top + 0.21, pz + 0.09), (px, top + 0.21, pz + 0.16), 0.03, segs=12)  # outlet
    m.cylinder("steel", (px, top + 0.28, pz), (px + 0.28, top + 0.34, pz), 0.012, segs=10)            # handle arm
    m.cylinder("plastic_black", (px + 0.28, top + 0.32, pz), (px + 0.28, top + 0.44, pz), 0.018, segs=10)
    # The hose: from the outlet down to a coil on a hook on the tray's front, and on to the nozzle.
    pts = [(px, top + 0.21, pz + 0.165), (px + 0.02, top - 0.05, D + 0.06), (px + 0.03, T + 0.10, D + 0.08)]
    m.sweep("rubber", pts, [0.016] * len(pts), segs=10)
    m.box("steel_dark", (0.24, T - 0.12, D + 0.05), (0.30, T - 0.02, D + 0.09))                      # the hook
    m.torus("rubber", (0.27, T - 0.20, D + 0.12), (1, 0, 0), (0, 1, 0), 0.13, 0.016, segs=28, tube=8)   # the coil
    m.box("steel_dark", (0.62, T - 0.22, D + 0.05), (0.76, T - 0.02, D + 0.085))                     # holster
    m.cylinder("aluminium", (0.69, T - 0.16, D + 0.10), (0.69, T + 0.04, D + 0.10), 0.022, segs=12)  # nozzle
    m.box("label_yellow", (-0.70, T - 0.30, D + 0.0405), (-0.30, T - 0.12, D + 0.045))               # DIESEL plate
    m.box("ink_black", (-0.66, T - 0.24, D + 0.0451), (-0.34, T - 0.18, D + 0.0465))
    m.box("label_white", (-0.20, T - 0.28, D + 0.0405), (0.05, T - 0.12, D + 0.045))                 # NO SMOKING
    m.cylinder("paint_red", (-0.075, T - 0.20, D + 0.0451), (-0.075, T - 0.20, D + 0.047), 0.06, segs=24)
    return m


def battery_charger():
    """A workshop battery charger (the person, 0.11.0: "the battery charger needs a new model"): a red steel case on
    rubber feet with rubber corner guards and side louvres, a dark top cover with a carrying handle, and a front
    panel with its display window, a red rocker switch under it, two dials, two lamps and the two glands its
    leads leave by; a hook on each side where a clamp hangs. The game draws its leads, its clamps and the
    display's reading (Source/DeadIron/Charger: the points at the top of DIBatteryCharger.cpp are this model's,
    cm: the switch (0, 14.0, 7.5) as x across, out of its front, up; the display (0, 13.45, 16.5); the glands
    (+-13, 14.5, 3.5); the hooks (+-19.5, 0, 10.5)). The same either side of its middle, so a mirrored import
    changes nothing. 0.38 x 0.275 x 0.285 m; stands on the bench, its front +z."""
    m = Mesh()
    for x in (-0.13, 0.13):
        for z in (-0.09, 0.09):
            m.cylinder("rubber", (x, 0.0, z), (x, 0.014, z), 0.018, segs=14)                       # feet
    m.box("paint_red", (-0.17, 0.012, -0.12), (0.17, 0.212, 0.12))                                # case
    for sx in (-1, 1):
        for sz in (-1, 1):
            x0, x1 = sorted((sx * 0.160, sx * 0.176))
            z0, z1 = sorted((sz * 0.108, sz * 0.127))
            m.box("rubber", (x0, 0.008, z0), (x1, 0.216, z1))                                     # corner guards
    m.box("steel_dark", (-0.175, 0.212, -0.125), (0.175, 0.220, 0.125))                           # top cover
    m.box("label_yellow", (-0.05, 0.220, 0.04), (0.05, 0.2206, 0.10))                             # data plate
    for x in (-0.10, 0.10):
        m.cylinder("steel", (x, 0.22, 0.0), (x, 0.262, 0.0), 0.007, segs=10)                      # handle posts
    m.cylinder("plastic_black", (-0.115, 0.262, 0.0), (0.115, 0.262, 0.0), 0.013, segs=14)        # handle grip
    # The front panel.
    m.box("steel_dark", (-0.155, 0.022, 0.12), (0.155, 0.202, 0.126))
    m.box("plastic_black", (-0.07, 0.135, 0.126), (0.07, 0.195, 0.132))                           # display bezel
    m.box("screen", (-0.06, 0.143, 0.132), (0.06, 0.187, 0.1335))                                 # display glass
    m.box("label_yellow", (-0.07, 0.112, 0.126), (0.07, 0.127, 0.1266))                           # its legend
    m.box("plastic_black", (-0.024, 0.048, 0.126), (0.024, 0.102, 0.131))                         # switch bezel
    m.box("plastic_red", (-0.016, 0.055, 0.131), (0.016, 0.095, 0.140))                           # the rocker
    for s in (-1, 1):
        m.cylinder("plastic_black", (s * 0.10, 0.075, 0.126), (s * 0.10, 0.075, 0.150), 0.022, segs=18)   # dials
        m.box("label_white", (s * 0.10 - 0.002, 0.080, 0.150), (s * 0.10 + 0.002, 0.095, 0.1506))         # pointers
        m.cylinder("red_lens" if s > 0 else "lx_lens_green", (s * 0.10, 0.165, 0.126), (s * 0.10, 0.165, 0.133), 0.008, segs=12)  # lamps
        m.cylinder("rubber", (s * 0.13, 0.035, 0.126), (s * 0.13, 0.035, 0.145), 0.011, segs=12)  # lead glands
        for y in (0.032, 0.192):
            m.cylinder("steel", (s * 0.145, y, 0.126), (s * 0.145, y, 0.129), 0.005, segs=8)      # panel screws
        # Its side: louvres, and the hook a clamp hangs on.
        for k in range(5):
            y = 0.035 + 0.02 * k
            x0, x1 = sorted((s * 0.17, s * 0.174))
            m.box("steel_dark", (x0, y, -0.08), (x1, y + 0.010, 0.08))
        x0, x1 = sorted((s * 0.17, s * 0.19))
        m.box("steel", (x0, 0.150, -0.035), (x1, 0.156, 0.035))
        x0, x1 = sorted((s * 0.186, s * 0.19))
        m.box("steel", (x0, 0.156, -0.035), (x1, 0.172, 0.035))
    # Its back: the mains lead's gland and the rating plate.
    m.cylinder("rubber", (0.0, 0.05, -0.12), (0.0, 0.05, -0.135), 0.012, segs=12)
    m.box("label_white", (-0.05, 0.10, -0.1206), (0.05, 0.15, -0.12))
    return m


def trolley_jack():
    """A 3 tonne long-chassis trolley jack: two red side plates, front wheels, rear swivel castors, the
    lift arm and its saddle, the pump and the long handle laid back. Its front (+z) is the saddle's end.
    0.36 x 0.95 m, 1.3 m with its handle."""
    m = Mesh()
    for s in (-1, 1):
        m.box("paint_red", (s * 0.15 - 0.004, 0.05, -0.42), (s * 0.15 + 0.004, 0.20, 0.42))       # side plates
        m.cylinder("rubber", (s * 0.165, 0.055, 0.36), (s * 0.20, 0.055, 0.36), 0.055, segs=20)  # front wheels
        m.cylinder("steel", (s * 0.162, 0.055, 0.36), (s * 0.203, 0.055, 0.36), 0.02, segs=10)
        m.box("steel_dark", (s * 0.13 - 0.03, 0.09, -0.40), (s * 0.13 + 0.03, 0.10, -0.34))       # castor plates
        m.cylinder("steel_dark", (s * 0.13, 0.09, -0.37), (s * 0.13, 0.06, -0.37), 0.008, segs=8)
        m.cylinder("rubber", (s * 0.13 - 0.02, 0.036, -0.37), (s * 0.13 + 0.02, 0.036, -0.37), 0.035, segs=16)
    m.box("paint_red", (-0.146, 0.063, -0.42), (0.146, 0.073, -0.30))                             # rear crossmember
    m.box("steel_dark", (-0.07, 0.07, -0.30), (0.07, 0.16, -0.12))                               # the pump unit
    m.cylinder("steel", (0.0, 0.10, -0.12), (0.0, 0.10, 0.25), 0.035, segs=16)                    # ram
    m.box("paint_red", (-0.10, 0.12, 0.05), (0.10, 0.17, 0.40))                                   # lift arm
    m.cylinder("steel", (0.0, 0.17, 0.36), (0.0, 0.20, 0.36), 0.065, segs=24)                     # saddle
    m.cylinder("rubber", (0.0, 0.2, 0.36), (0.0, 0.212, 0.36), 0.058, segs=24)
    m.cylinder("steel", (0.0, 0.14, -0.36), (0.0, 0.80, -0.95), 0.016, segs=12)                   # handle
    m.cylinder("plastic_black", (0.0, 0.80, -0.95), (0.0, 0.86, -1.00), 0.02, segs=12)
    return m


def timber_stack():
    """Sawn planks (2.4 m x 225 x 50 mm) on two bearers, four wide and four high with a finger's gap
    between, and a short stack of 100 mm cribbing blocks at the end. 2.6 x 1.0 x 0.38 m."""
    m = Mesh()
    for x in (-0.9, 0.9):
        m.box("crate_wood_dark", (x - 0.05, 0.0, -0.50), (x + 0.05, 0.10, 0.50))                 # bearers
    k = 0
    for layer in range(4):
        y0 = 0.101 + layer * 0.0505
        for col in range(4):
            z0 = -0.47 + col * 0.235 + (0.004 if layer % 2 else 0.0)
            dx = 0.004 * ((layer * 4 + col) % 3)
            m.box("crate_wood", (-1.20 + dx, y0, z0), (1.20 + dx, y0 + 0.05 - 0.0003 * k, z0 + 0.225))
            k += 1
    for layer in range(3):
        y0 = 0.0 + layer * 0.1005
        for j, z in enumerate((-0.25, 0.0, 0.25) if layer % 2 == 0 else (-0.13, 0.13)):
            if layer % 2 == 0:
                m.box("crate_wood", (1.30, y0, z - 0.05), (1.75, y0 + 0.10 - 0.0004 * j, z + 0.05))
            else:
                m.box("crate_wood", (1.35 + j * 0.2, y0, -0.25), (1.45 + j * 0.2, y0 + 0.10 - 0.0004 * j, 0.25))
    return m


def obox(m, slot, centre, half, pitch):
    """A box tipped about the x axis: pitch degrees, its +z face turning down for a positive pitch."""
    c, s_ = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))

    def P(x, y, z):
        return (centre[0] + x, centre[1] + y * c - z * s_, centre[2] + y * s_ + z * c)
    hx, hy, hz = half
    m.quad(slot, P(-hx, -hy, -hz), P(-hx, -hy, hz), P(-hx, hy, hz), P(-hx, hy, -hz))
    m.quad(slot, P(hx, -hy, hz), P(hx, -hy, -hz), P(hx, hy, -hz), P(hx, hy, hz))
    m.quad(slot, P(-hx, -hy, -hz), P(hx, -hy, -hz), P(hx, -hy, hz), P(-hx, -hy, hz))
    m.quad(slot, P(-hx, hy, hz), P(hx, hy, hz), P(hx, hy, -hz), P(-hx, hy, -hz))
    m.quad(slot, P(hx, -hy, -hz), P(-hx, -hy, -hz), P(-hx, hy, -hz), P(hx, hy, -hz))
    m.quad(slot, P(-hx, -hy, hz), P(hx, -hy, hz), P(hx, hy, hz), P(-hx, hy, hz))


def shed_tube():
    """A twin fluorescent batten for the Better lamps upgrade (the person, 2026-12-03: "spread the
    flourescent tubes around the garage ceiling more evenly and turn them on and link them to the existing
    light switch"): a 1.5 m white steel batten screwed up under the roof, two tubes under it (LENS: they
    glow while they are on, as the pendants' bulbs do) between black lamp holders, and a wire guard.
    Origin on the roof's underside at its middle, hanging down (-y), long along x."""
    m = Mesh()
    m.box("paint_white", (-0.76, -0.05, -0.085), (0.76, 0.0, 0.085))                           # the batten
    m.box("paint_white", (-0.74, -0.075, -0.02), (0.74, -0.05, 0.02))                          # its spine between the tubes
    for z in (-0.052, 0.052):
        m.cylinder(LENS, (-0.70, -0.078, z), (0.70, -0.078, z), 0.019, segs=16)                # a tube
        for x in (-0.73, 0.705):
            m.box("plastic_black", (x, -0.102, z - 0.024), (x + 0.025, -0.0505, z + 0.024))    # lamp holders
    for x in (-0.5, 0.0, 0.5):
        m.cylinder("galvanised", (x, -0.106, -0.088), (x, -0.106, 0.088), 0.003, segs=6)       # the guard's hoops
        for z in (-0.088, 0.088):
            m.cylinder("galvanised", (x, -0.106, z), (x, -0.002, z), 0.003, segs=6)
    return m


def yard_floodlight():
    """A yard floodlight (the person, 2026-12-03: "yard floodlights should be like actual floodlights (not
    downward lamps)"): a 400 W LED flood on a galvanised wall arm: a finned black body 42 x 30 cm tipped
    25 degrees down, its lit face (LENS) behind a bezel, in a stirrup bracket with a knuckle each side.
    Hung on a wall: origin on the wall at the arm's plate, its beam out along +z and down."""
    m = Mesh()
    m.box("galvanised", (-0.09, -0.12, 0.0), (0.09, 0.12, 0.008))                             # wall plate
    m.box("galvanised", (-0.025, -0.025, 0.008), (0.025, 0.025, 0.33))                         # the arm
    m.box("galvanised", (-0.235, -0.02, 0.33), (0.235, 0.02, 0.36))                           # the stirrup's back
    for x in (-0.235, 0.225):
        m.box("galvanised", (x, -0.019, 0.36), (x + 0.01, 0.019, 0.50))                        # its cheeks
        m.cylinder("steel_dark", (x - 0.006, 0.0, 0.47), (x + 0.016, 0.0, 0.47), 0.016, segs=10)   # knuckle bolts
    c, pitch = (0.0, 0.0, 0.47), 25.0
    obox(m, "paint_black", c, (0.21, 0.15, 0.035), pitch)                                      # the body
    cs, sn = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))

    def at(y, z):
        return (c[0], c[1] + y * cs - z * sn, c[2] + y * sn + z * cs)
    obox(m, "paint_black", at(0.0, 0.041), (0.218, 0.158, 0.006), pitch)                       # bezel
    obox(m, LENS, at(0.0, 0.049), (0.195, 0.135, 0.002), pitch)                                # the lit face
    for k in range(9):
        obox(m, "paint_black", at(-0.128 + 0.032 * k, -0.055), (0.20, 0.004, 0.02), pitch)     # cooling fins behind
    return m


def wall_clock():
    """The shed's wall clock (the person, 2026-12-03: "delete stove and kettle - instead add a wall mounted
    clock which any player can interact with to change the date time"): a 45 cm station clock, a black
    steel case and rim, a white dial with black hour batons (longer at the quarters) and a brass boss. Its
    two hands are the game's (Upgrades/UDIUpgradeSubsystem turns them to the estate's clock).
    Hung on a wall: origin at the middle of its bottom edge, its back on the wall (z 0), its front +z."""
    m = Mesh()
    R, cy = 0.225, 0.225
    m.cylinder("paint_black", (0.0, cy, 0.0), (0.0, cy, 0.05), R, segs=48)                     # the case
    m.torus("paint_black", (0.0, cy, 0.05), (1, 0, 0), (0, 1, 0), R - 0.012, 0.012, segs=48, tube=8)   # the rim
    m.cylinder("paint_white", (0.0, cy, 0.05), (0.0, cy, 0.052), R - 0.02, segs=48)            # the dial
    for k in range(12):
        a = math.radians(30 * k)
        long = k % 3 == 0
        r0, r1 = R - (0.075 if long else 0.055), R - 0.03
        w = 0.009 if long else 0.005
        ux, uy = math.sin(a), math.cos(a)
        vx, vy = uy, -ux
        z = 0.0525 + 0.0001 * k
        m.quad("ink_black", (ux * r0 - vx * w, cy + uy * r0 - vy * w, z), (ux * r0 + vx * w, cy + uy * r0 + vy * w, z),
               (ux * r1 + vx * w, cy + uy * r1 + vy * w, z), (ux * r1 - vx * w, cy + uy * r1 - vy * w, z))
    m.cylinder("brass", (0.0, cy, 0.052), (0.0, cy, 0.058), 0.012, segs=16)                    # the boss
    return m


def workbench_drawers():
    """The shed's workbench (the person, 2026-12-03: a new model, a modern workbench with three drawers): a
    2.4 m welded bench, 80 cm deep and 90 cm high: grey box-section legs on levelling feet, rails front, back
    and sides, a steel lower shelf, a 4 cm beech top with a low steel upstand along the back, and a red
    three-drawer unit hung under the top at the right with chrome pull handles. Its flat top takes whatever
    is put down on it (Data/Shed/layout.json: tagged DIShelf). Origin on the floor; its front +z, its back
    at z -0.47 (as the old bench's, so the tool board over it and the charger on it stay where they were)."""
    m = Mesh()
    W, z0, z1, top = 1.20, -0.47, 0.33, 0.90
    leg = 0.05
    for x in (-W + 0.03, W - 0.03 - leg):
        for z in (z0 + 0.03, z1 - 0.03 - leg):
            m.box("paint_grey", (x, 0.025, z), (x + leg, top - 0.04, z + leg))                 # legs
            m.cylinder("steel_dark", (x + leg / 2, 0.0, z + leg / 2), (x + leg / 2, 0.025, z + leg / 2), 0.03, segs=12)   # feet
        m.box("paint_grey", (x + 0.004, top - 0.10, z0 + 0.03 + leg), (x + leg - 0.004, top - 0.045, z1 - 0.03 - leg))   # side rails, top
        m.box("paint_grey", (x + 0.004, 0.16, z0 + 0.03 + leg), (x + leg - 0.004, 0.21, z1 - 0.03 - leg))                # and low
    for z in (z0 + 0.034, z1 - 0.03 - leg + 0.004):
        m.box("paint_grey", (-W + 0.03 + leg, top - 0.10, z), (W - 0.03 - leg, top - 0.045, z + leg - 0.008))            # long rails, top
        m.box("paint_grey", (-W + 0.03 + leg, 0.16, z), (W - 0.03 - leg, 0.21, z + leg - 0.008))                         # and low
    m.box("galvanised", (-W + 0.035, 0.211, z0 + 0.035), (W - 0.035, 0.225, z1 - 0.035))       # the lower shelf
    m.box("wood_top", (-W, top - 0.04, z0), (W, top, z1 + 0.02))                               # the top
    m.box("paint_grey", (-W, top + 0.0005, z0), (W, top + 0.08, z0 + 0.012))                   # the upstand at the back
    # The drawer unit under the top, at the right: a red carcass, three fronts, each with a chrome pull.
    dx0, dx1, dy0, dy1 = W - 0.75, W - 0.10, top - 0.52, top - 0.041
    m.box("paint_red", (dx0, dy0, z0 + 0.10), (dx1, dy1, z1 - 0.012))
    fronts = [(dy0 + 0.012, dy0 + 0.20), (dy0 + 0.21, dy0 + 0.345), (dy0 + 0.355, dy1 - 0.012)]
    for k, (y0, y1) in enumerate(fronts):
        m.box("paint_red", (dx0 + 0.012, y0, z1 - 0.012), (dx1 - 0.012, y1, z1 + 0.006 + 0.0002 * k))
        hy = y1 - 0.035
        m.cylinder("chrome", (dx0 + 0.16, hy, z1 + 0.032), (dx1 - 0.16, hy, z1 + 0.032), 0.007, segs=10)
        for x in (dx0 + 0.17, dx1 - 0.17):
            m.cylinder("chrome", (x, hy, z1 + 0.006), (x, hy, z1 + 0.032), 0.005, segs=8)
    return m


def creeper():
    """A mechanic's creeper to lie on and roll about under a truck (the person, 2026-11-30: "a floor trolley
    for me to lay on and slide about"; 0.11.0: "more detailed model needed for the floor creeper", after a worn
    moulded plastic one): a one-piece red plastic body with rounded ends, raised side rails, a ribbed lying
    surface shaped for hips and shoulders, tool trays beside the legs, a hand hold at the foot, stiffening
    ribs and castor bosses underneath, a black padded head rest, and six swivel castors with rubber wheels.
    Its front (+z) is the head end. 1.0 x 0.44 m, the lying surface 0.135 m off the floor and the head rest
    0.18 (Sim/Lie/Lie.h FCreeper). Its origin is on the floor 5 cm behind the middle of its length (towards the
    feet: FCreeper::HeadBias), so the game can tell its head end from its bounds in any importer's frame."""
    m = Mesh()
    z0, z1 = -0.45, 0.55                      # foot end, head end (origin 5 cm behind the middle)
    R = 0.19                                  # its ends are rounded to this
    # The castors: a boss moulded under the body, a swivel plate, a fork, a 64 mm rubber wheel on a steel axle.
    for (x, z) in ((-0.12, z0 + 0.09), (0.12, z0 + 0.09), (-0.165, 0.05), (0.165, 0.05), (-0.12, z1 - 0.09), (0.12, z1 - 0.09)):
        m.cylinder("plastic_red", (x, 0.0775, z), (x, 0.092, z), 0.036, segs=16)                    # boss
        m.box("steel_dark", (x - 0.028, 0.072, z - 0.028), (x + 0.028, 0.0775, z + 0.028))         # plate
        m.cylinder("steel", (x, 0.072, z), (x, 0.062, z), 0.012, segs=10)                           # swivel
        for s in (-1, 1):
            m.box("steel_dark", (x + s * 0.016 - 0.0015, 0.030, z - 0.012), (x + s * 0.016 + 0.0015, 0.0615, z + 0.012))  # fork
        m.cylinder("rubber", (x - 0.0135, 0.033, z - 0.004), (x + 0.0135, 0.033, z - 0.004), 0.0325, segs=18)          # wheel
        m.cylinder("steel", (x - 0.0185, 0.033, z - 0.004), (x + 0.0185, 0.033, z - 0.004), 0.005, segs=8)             # axle
    # The moulded body: a slab with rounded ends, two stiffening ribs under it.
    m.box("plastic_red", (-R, 0.090, z0 + R), (R, 0.112, z1 - R))
    m.cylinder("plastic_red", (0.0, 0.0905, z0 + R), (0.0, 0.1115, z0 + R), R, segs=32)
    m.cylinder("plastic_red", (0.0, 0.0905, z1 - R), (0.0, 0.1115, z1 - R), R, segs=32)
    for x in (-0.08, 0.08):
        m.box("plastic_red", (x - 0.010, 0.070, z0 + 0.20), (x + 0.010, 0.0905, z1 - 0.20))
    # Raised side rails, rounded over, a little wider at the middle.
    for s in (-1, 1):
        m.sweep("plastic_red", [(s * 0.185, 0.110, z0 + R - 0.03), (s * 0.200, 0.114, z0 + R + 0.06), (s * 0.206, 0.116, -0.02),
                                (s * 0.206, 0.116, 0.12), (s * 0.200, 0.114, z1 - R - 0.06), (s * 0.185, 0.110, z1 - R + 0.03)],
                [0.012, 0.014, 0.014, 0.014, 0.014, 0.012], segs=10)
    # The lying surface: narrow at the feet, hips, then wide for the back and shoulders, with ribs across it.
    parts = ((-0.12, z0 + 0.04, z0 + R), (-0.15, z0 + R, -0.05), (-0.17, -0.05, z1 - R))
    for (hx, za, zb) in parts:
        m.box("plastic_red", (hx, 0.112, za), (-hx, 0.131, zb))
        n = int(round((zb - za) / 0.05))
        for k in range(n):
            zc = za + (k + 0.5) * (zb - za) / n
            m.box("plastic_red", (hx + 0.012, 0.131, zc - 0.012), (-hx - 0.012, 0.135, zc + 0.012))  # ribs
    # Tool trays beside the legs: dividers between the rail and the lying surface, a steel dish in one.
    for s in (-1, 1):
        for z in (z0 + R + 0.01, -0.16, -0.06):
            x0, x1 = sorted((s * 0.15, s * 0.19))
            m.box("plastic_red", (x0, 0.112, z - 0.004), (x1, 0.124, z + 0.004))
    m.cylinder("steel", (0.170, 0.112, -0.11), (0.170, 0.116, -0.11), 0.017, segs=14)               # magnetic dish
    # A hand hold moulded round the foot end.
    m.sweep("plastic_red", [(-0.09, 0.104, z0 + 0.05), (-0.09, 0.118, z0 + 0.016), (0.09, 0.118, z0 + 0.016), (0.09, 0.104, z0 + 0.05)],
            [0.009, 0.009, 0.009, 0.009], segs=10)
    # The head rest: a black pad on a moulded riser, piping along its front and back edges.
    m.box("plastic_red", (-0.12, 0.1118, z1 - 0.150), (0.12, 0.140, z1 - 0.045))
    m.box("foam_black", (-0.13, 0.140, z1 - 0.160), (0.13, 0.180, z1 - 0.035))
    for z in (z1 - 0.158, z1 - 0.037):
        m.cylinder("plastic_black", (-0.128, 0.160, z), (0.128, 0.160, z), 0.004, segs=8)
    return m


def impact_reel():
    """The impact wrench's air line: a steel wall bracket with a reel of yellow air hose, the hose
    hanging down in a loop to a holster tray holding a half-inch air impact gun with a socket on.
    Wall prop: its back on the wall (z 0), 0.52 m wide, 0.70 m tall from its bottom edge."""
    m = Mesh()
    m.box("steel_dark", (-0.20, 0.30, 0.0), (0.20, 0.70, 0.008))                                  # wall plate
    m.box("paint_grey", (-0.012, 0.47, 0.008), (0.012, 0.53, 0.11))                                # arm
    m.cylinder("paint_red", (0.0, 0.50, 0.11), (0.0, 0.50, 0.125), 0.19, segs=40)                  # back flange
    m.cylinder("paint_red", (0.0, 0.50, 0.235), (0.0, 0.50, 0.25), 0.19, segs=40)                  # front flange
    m.cylinder("steel", (0.0, 0.50, 0.125), (0.0, 0.50, 0.235), 0.06, segs=20, caps=False)         # hub
    for k in range(3):
        m.torus("plastic_yellow", (0.0, 0.50, 0.15 + 0.035 * k), (1, 0, 0), (0, 1, 0), 0.11 + 0.025 * k, 0.012, segs=32, tube=8)
    # The hose off the reel's bottom, down to the tray, a loop, and into the gun's foot.
    pts = [(0.10, 0.36, 0.20), (0.14, 0.24, 0.21), (0.10, 0.10, 0.22), (0.02, 0.05, 0.215), (-0.08, 0.08, 0.21),
           (-0.12, 0.16, 0.205), (-0.10, 0.205, 0.17)]
    m.sweep("plastic_yellow", pts, [0.012] * len(pts), segs=10)
    # The holster tray under it, on the plate's lower edge by two brackets.
    m.box("steel_dark", (-0.24, 0.17, 0.008), (0.02, 0.18, 0.16))                                  # tray floor
    m.box("steel_dark", (-0.24, 0.18, 0.15), (0.02, 0.215, 0.16))                                  # its lip
    for x in (-0.20, -0.02):
        m.box("steel_dark", (x - 0.008, 0.215, 0.0), (x + 0.008, 0.30, 0.008))                     # brackets to the plate
    # The gun lying in the tray: its body along x, the anvil and socket to the left, grip up.
    m.cylinder("plastic_black", (-0.06, 0.225, 0.08), (-0.18, 0.225, 0.08), 0.034, segs=20)        # body
    m.cylinder("steel", (-0.18, 0.225, 0.08), (-0.205, 0.225, 0.08), 0.016, segs=12)               # anvil
    m.cylinder("chrome", (-0.205, 0.225, 0.08), (-0.235, 0.225, 0.08), 0.017, segs=16)             # socket
    m.box("plastic_black", (-0.10, 0.258, 0.065), (-0.07, 0.36, 0.095))                            # grip (up)
    m.box("steel", (-0.115, 0.27, 0.074), (-0.101, 0.30, 0.086))                                   # trigger
    return m


def panel_kit():
    """A panel beater's kit on a timber board on the wall: four hammers (a planishing hammer, a pick,
    a cross-pein and a rubber mallet) hung by their heads on steel pegs, and four dollies on a shelf
    lip along the bottom. Wall prop: 0.90 m wide, 0.62 m tall, its back on the wall."""
    m = Mesh()
    m.box("plywood", (-0.45, 0.0, 0.0), (0.45, 0.62, 0.018))                                       # board
    m.box("wood_top", (-0.44, 0.02, 0.018), (0.44, 0.035, 0.13))                                   # shelf
    m.box("wood_top", (-0.44, 0.035, 0.115), (0.44, 0.06, 0.13))                                   # its lip
    heads = (("steel", 0.024, 0.11), ("steel", 0.020, 0.13), ("steel_dark", 0.022, 0.12), ("rubber", 0.034, 0.12))
    for k, (slot, r, ln) in enumerate(heads):
        x = -0.32 + 0.21 * k
        for s in (-1, 1):
            m.cylinder("steel", (x + s * 0.03, 0.56, 0.018), (x + s * 0.03, 0.56, 0.07), 0.005, segs=8)   # pegs
        m.cylinder(slot, (x - ln / 2, 0.585, 0.05), (x + ln / 2, 0.585, 0.05), r, segs=18)         # head across the pegs
        m.cylinder("wood_top", (x, 0.585 - r, 0.05), (x, 0.20, 0.05), 0.011, segs=10)              # handle down
    # Dollies on the shelf: a toe dolly, a heel dolly, a round one, a spoon's block.
    m.box("steel_dark", (-0.38, 0.035, 0.04), (-0.27, 0.085, 0.09))
    m.box("steel_dark", (-0.20, 0.035, 0.035), (-0.10, 0.10, 0.085))
    m.cylinder("steel_dark", (0.02, 0.036, 0.065), (0.02, 0.095, 0.065), 0.035, segs=20)
    m.box("steel", (0.14, 0.035, 0.045), (0.36, 0.05, 0.085))                                     # spoon
    m.box("wood_top", (0.30, 0.0505, 0.05), (0.40, 0.068, 0.08))                                   # its handle
    return m


def parts_washer():
    """A solvent parts washer: a 205 litre drum (blue) with a steel tub on top, a hinged lid propped open
    at the back, a basket in the tub, the pump's flexible spout and a brush on its hose.
    Floor prop: 0.92 x 0.60 m, 1.02 m to the tub's rim."""
    m = Mesh()
    m.cylinder("drum_blue", (0.0, 0.0, 0.0), (0.0, 0.84, 0.0), 0.29, segs=40)
    for y in (0.28, 0.56):
        m.cylinder("drum_blue", (0.0, y, 0.0), (0.0, y + 0.02, 0.0), 0.297, segs=40, caps=False)    # rolling hoops
    # The tub: a floor and four walls, open on top.
    W, D, y0, y1, t = 0.46, 0.30, 0.845, 1.02, 0.012
    m.box("galvanised", (-W, y0, -D), (W, y0 + t, D))
    m.box("galvanised", (-W, y0 + t, -D), (W, y1, -D + t))
    m.box("galvanised", (-W, y0 + t, D - t), (W, y1, D))
    m.box("galvanised", (-W, y0 + t, -D + t), (-W + t, y1, D - t))
    m.box("galvanised", (W - t, y0 + t, -D + t), (W, y1, D - t))
    m.box("solvent", (-W + t, y0 + t, -D + t), (W - t, y0 + 0.07, D - t))                         # the solvent in it
    # The basket in the tub (a grid of bars).
    for x in np.linspace(-0.30, 0.30, 7):
        m.box("steel", (x - 0.004, y0 + 0.08, -0.18), (x + 0.004, y0 + 0.088, 0.18))
    # The lid, hinged at the back, propped up at an angle (three slices stepping back).
    for k in range(4):
        m.box("galvanised", (-W, y1 + 0.005 + 0.12 * k, -D - 0.02 - 0.03 * k), (W, y1 + 0.125 + 0.12 * k, -D - 0.01 - 0.03 * k))
    # The spout: a flexible pipe from the back wall over the tub, and the brush on its own hose.
    pts = [(0.30, y1 - 0.03, -D + t + 0.012), (0.30, y1 + 0.18, -D + 0.10), (0.24, y1 + 0.22, -0.05), (0.18, y1 + 0.12, 0.02)]
    m.sweep("steel", pts, [0.01] * len(pts), segs=10)
    m.cylinder("plastic_black", (-0.30, y0 + 0.13, 0.10), (-0.12, y0 + 0.11, 0.12), 0.014, segs=10)   # brush handle
    m.box("plastic_yellow", (-0.12, y0 + 0.088, 0.09), (-0.05, y0 + 0.13, 0.15))                      # its bristles
    m.box("label_yellow", (-0.12, 0.40, 0.2905), (0.12, 0.55, 0.292))                                # a label (on the drum's front)
    return m


def parts_racking():
    """Steel pallet racking for stripped parts: two blue end frames (uprights with braces), orange beams
    at three levels and a timber deck on each. Floor prop: 2.00 m wide, 0.60 m deep, 2.20 m tall."""
    m = Mesh()
    W, D, H = 1.00, 0.30, 2.20
    for x in (-W, W - 0.06):
        for z in (-D, D - 0.05):
            m.box("paint_blue", (x, 0.0065, z), (x + 0.06, H, z + 0.05))                              # uprights
            m.box("steel_dark", (x - 0.01, 0.0, z - 0.01), (x + 0.07, 0.006, z + 0.06))               # foot plates
        for k in range(5):                                                                           # the frame's braces
            y = 0.15 + 0.4 * k
            m.box("paint_blue", (x + 0.015, y, -D + 0.051), (x + 0.045, y + 0.03, D - 0.051))
    for y in (0.12, 0.92, 1.72):
        for z in (-D + 0.003, D - 0.053):
            m.box("paint_orange", (-W + 0.061, y, z), (W - 0.061, y + 0.10, z + 0.047))                # beams
        m.box("plywood", (-W + 0.062, y + 0.101, -D + 0.004), (W - 0.062, y + 0.119, D - 0.004))      # deck
    return m


def door_boards():
    """Boards nailed over a doorway (a room off the shed not yet bought): three sheets of old ply, edge to
    edge, on two battens screwed across, a hand-painted KEEP OUT plate. Wall prop: 1.66 m wide, 2.56 m
    tall, its back on the wall over the opening."""
    m = Mesh()
    for k, (x0, x1) in enumerate(((-0.83, -0.28), (-0.278, 0.278), (0.28, 0.83))):
        m.box("plywood", (x0, 0.004 + 0.002 * k, 0.0), (x1, 2.56 - 0.003 * k, 0.018))                  # sheets
    for y in (0.55, 1.95):
        m.box("crate_wood", (-0.82, y, 0.018), (0.82, y + 0.09, 0.040))                                 # battens
        for x in (-0.70, -0.25, 0.25, 0.70):
            m.cylinder("steel_dark", (x, y + 0.045, 0.040), (x, y + 0.045, 0.044), 0.007, segs=8)       # screw heads
    m.box("paint_white", (-0.30, 1.30, 0.018), (0.30, 1.52, 0.022))                                     # the plate
    m.box("paint_red", (-0.26, 1.36, 0.022), (0.26, 1.46, 0.0235))                                      # its band
    return m


def pit_cover():
    """Chequer plate covers over the inspection pit (not yet bought): four galvanised plates side by side
    along the pit's length, a little gap between each, two flush lifting slots in each.
    Floor prop: 1.20 x 7.20 m, 8 mm thick: over the pit's inside (0.90 x 6.90 m) and resting 15 cm on its
    walls all round (they are 20 cm thick), as a plate has to (0.7.0's prop check found the old one, cut to
    the hole itself, standing on nothing)."""
    m = Mesh()
    W, LEN = 0.60, 7.20
    L = LEN / 4
    for k in range(4):
        z0 = -LEN / 2 + k * L + 0.004
        z1 = z0 + L - 0.008
        m.box("galvanised", (-W, 0.0, z0), (W, 0.008, z1))
        # The tread: raised bars in rows across the plate, alternating, 2 mm proud.
        for r in range(int((z1 - z0) / 0.06)):
            z = z0 + 0.03 + r * 0.06
            for c in range(9):
                x = -0.52 + c * 0.13 + (0.065 if r % 2 else 0.0)
                if x > 0.53:
                    continue
                m.box("galvanised", (x - 0.02, 0.008, z - 0.004), (x + 0.02, 0.0105, z + 0.004))
        for x in (-0.30, 0.30):
            zc = (z0 + z1) / 2
            m.box("steel_dark", (x - 0.05, 0.0085, zc - 0.012), (x + 0.05, 0.0095, zc + 0.012))         # lifting slots
    return m


def door_numbers():
    """The roller doors' numbers, read from Source/DeadIron/Sim/Upgrades/RollerDoor.h (the game's and the
    tests' own), so the model's channels, hoods and switches stand where the game runs the curtains."""
    text = open(os.path.join(ROOT, "Source", "DeadIron", "Sim", "Upgrades", "RollerDoor.h")).read()
    n = {}
    for line in re.findall(r"constexpr double ([^;]+);", text):
        for part in line.split(","):
            k, v = part.split("=")
            n[k.strip()] = float(v)
    return n


def door_spans(n):
    """Each door's curtain (x0, x1), as RollerDoor.cpp's DoorSpan: the west door between the west pier and
    the barn's own column, the east door between the column and the east pier."""
    w = (-n["PierX"] + n["ChannelW"] - n["Into"], n["PostX"] - n["PostHalf"] - n["ChannelW"] + n["Into"])
    e = (n["PostX"] + n["PostHalf"] + n["ChannelW"] - n["Into"], n["PierX"] - n["ChannelW"] + n["Into"])
    return w, e


def barn_post_x():
    """The yard barn's front column in its open front (Tools/shed/make_shed_models.py shed_frame_yard's
    front_cols, less the two at the walls)."""
    text = open(os.path.join(ROOT, "Tools", "shed", "make_shed_models.py")).read()
    cols = [float(v) for v in re.search(r"front_cols = \(([^)]*)\)", text).group(1).split(",") if v.strip()]
    inner = [x for x in cols if abs(x) < 11.0]
    return inner


def fourth_wall():
    """The fourth wall: the barn's open front closed with a clad pier at each end and a clad header across
    the top, and two roller doors that meet on the barn's own front column at x -3.0 (the person,
    2026-12-01: "make sure the two doors line up with the existing post (not the new centre line one you
    created for the doors)"): no pier of their own between them. Each door's steel channels (one on its
    pier, one on the column's flange), the brackets its round roller turns in under the header, and its
    switch stations (an up and a down button) on its pier, inside and out. The curtains themselves move, so the
    game draws them from roller_slat (Upgrades/DIRollerDoor). In the yard barn's own frame (like
    gutter_and_butt): its front at z -6.0, the barn's walls at x +-11.7."""
    n = door_numbers()
    m = Mesh()
    z0, z1 = -6.11, -6.005
    for x0, x1 in ((-11.76, -n["PierX"]), (n["PierX"], 11.76)):
        m.box("garage_clad", (x0, 0.0, z0), (x1, 4.62, z1))                                             # piers
    m.box("garage_clad", (-11.76, 4.62, z0), (11.76, 5.74 + RAISE, z1))                                  # header (to the eaves)
    for x in np.linspace(-11.4, 11.4, 20):
        m.box("garage_clad", (x - 0.02, 4.64, z0 - 0.02), (x + 0.02, 5.72 + RAISE, z0 - 0.0005))        # its ribs
    pz, cw, cd = n["PlaneZ"], n["ChannelW"], n["ChannelD"]
    c0, c1 = pz - cd / 2.0, pz + cd / 2.0
    clear = n["Clear"]
    post_lo, post_hi = n["PostX"] - n["PostHalf"] - 0.001, n["PostX"] + n["PostHalf"] + 0.001
    # Each channel: a web on its outer side and two cheeks either side of the curtain, floor to hood.
    for xa, xb, web_at_a in ((-n["PierX"], -n["PierX"] + cw, True), (post_lo - cw, post_lo, False),
                             (post_hi, post_hi + cw, True), (n["PierX"] - cw, n["PierX"], False)):
        wx0, wx1 = (xa, xa + 0.006) if web_at_a else (xb - 0.006, xb)
        m.box("steel_dark", (wx0, 0.0, c0), (wx1, clear - 0.001, c1))                                  # web
        cx0, cx1 = (xa + 0.007, xb) if web_at_a else (xa, xb - 0.007)
        m.box("steel_dark", (cx0, 0.0, c0), (cx1, clear - 0.002, c0 + 0.006))                          # front cheek
        m.box("steel_dark", (cx0, 0.0, c1 - 0.006), (cx1, clear - 0.002, c1))                          # back cheek
    # Each door's roller: no box hood (the person, 2026-12-03: "make the roller round at the top and animate when
    # the door goes up and down"): the round barrel with the curtain wound on is the game's (roller_drum,
    # turned and grown as the door runs, Upgrades/DIRollerDoor); here its two end brackets, a steel plate each
    # side bolted to the header's frame, the axle's bearing on each, and a guide where the curtain leaves
    # the channels.
    ry, rz = n["RollY"], n["RollZ"]
    for xa, xb in ((-n["PierX"], post_lo - 0.002), (post_hi + 0.002, n["PierX"])):
        for x0, x1 in ((xa + 0.001, xa + 0.011), (xb - 0.011, xb - 0.001)):
            m.box("steel_dark", (x0, clear, c0 - 0.01), (x1, 4.61, rz + n["RollMax"] + 0.06))            # bracket plates
        for xin, sgn in ((xa + 0.011, 1.0), (xb - 0.011, -1.0)):
            m.cylinder("steel", (xin, ry, rz), (xin + sgn * 0.035, ry, rz), 0.055, segs=20)                  # bearings
        m.box("steel_dark", (xa + 0.012, clear - 0.015, c0 - 0.03), (xb - 0.012, clear, c0 - 0.012))         # guide lip
        m.box("garage_clad", (xa + 0.012, 4.605, c0 - 0.02), (xb - 0.012, 4.6199, rz + n["RollMax"] + 0.06))  # a shelf over it
    # The switch stations (the person, 2026-12-03: "make the switches better modelled, add clickspots for up and
    # down"): one on each pier's back face (inside) and front face (outside), a grey steel control box on a
    # back plate, its conduit down the pier, a hinged rain hood over its face, two big mushroom buttons (green
    # UP over red DOWN, each with its arrow plate) and a key switch.
    bdy = n["ButtonDY"]
    for door in (0, 1):
        sx = -n["PierX"] - n["SwitchIn"] if door == 0 else n["PierX"] + n["SwitchIn"]
        sy = n["SwitchY"]
        for face, out in ((z1, +1.0), (z0, -1.0)):
            def zz(a, b):
                return sorted((face + out * a, face + out * b))
            p0, p1 = zz(0.001, 0.008)
            m.box("steel_dark", (sx - 0.12, sy - 0.22, p0), (sx + 0.12, sy + 0.24, p1))                      # back plate
            b0, b1 = zz(0.008, 0.088)
            m.box("plastic_grey", (sx - 0.09, sy - 0.17, b0), (sx + 0.09, sy + 0.17, b1))                   # the box
            h0, h1 = zz(0.008, 0.13)
            m.box("plastic_grey", (sx - 0.10, sy + 0.17, h0), (sx + 0.10, sy + 0.19, h1))                   # rain hood
            c0_, c1_ = zz(0.020, 0.045)
            m.cylinder("steel_dark", (sx + 0.05, sy - 0.17, (c0_ + c1_) / 2), (sx + 0.05, 0.02, (c0_ + c1_) / 2), 0.012, segs=10)   # conduit
            f = b1 if out > 0 else b0
            for slot, dy in (("paint_green", bdy), ("paint_red", -bdy)):
                m.cylinder("steel_dark", (sx, sy + dy, f), (sx, sy + dy, f + out * 0.012), 0.034, segs=20)  # collar
                m.cylinder(slot, (sx, sy + dy, f + out * 0.012), (sx, sy + dy, f + out * 0.030), 0.030, segs=20)   # mushroom
                l0, l1 = sorted((f, f + out * 0.0008))
                m.box("label_white", (sx + 0.045, sy + dy - 0.02, l0), (sx + 0.08, sy + dy + 0.02, l1))      # arrow plate
                a0, a1 = sorted((f + out * 0.0008, f + out * 0.0016))
                tip = 0.012 if dy > 0 else -0.012
                m.box("ink_black", (sx + 0.058, sy + dy - 0.012, a0), (sx + 0.067, sy + dy + 0.012, a1))
                h0, h1 = sorted((f + out * 0.0017, f + out * 0.0025))
                m.box("ink_black", (sx + 0.052, sy + dy + tip - 0.003, h0), (sx + 0.073, sy + dy + tip + 0.003, h1))
            m.cylinder("steel", (sx - 0.05, sy + 0.13, f), (sx - 0.05, sy + 0.13, f + out * 0.01), 0.012, segs=12)   # key switch
            l0, l1 = sorted((f, f + out * 0.0008))
            m.box("label_yellow", (sx - 0.08, sy - 0.155, l0), (sx + 0.08, sy - 0.13, l1))                   # its label
    return m


def roller_slat():
    """One slat of a roller door's curtain (the game stacks them, Upgrades/DIRollerDoor): a curved steel
    lath a metre long, 10 cm tall, its face ribbed, scaled along to the door's width. Origin at the middle
    of its bottom edge; along x, up y, its face to -z (out of the barn). Symmetric along x, so the
    importer's turn can't put it the wrong way round."""
    n = door_numbers()
    m = Mesh()
    h, t = n["Pitch"], n["Thick"]
    m.box("garage_shutter", (-0.5, 0.0, -t / 2.0), (0.5, h, t / 2.0))
    m.box("garage_shutter", (-0.5 + 0.0005, h * 0.42, -t / 2.0 - 0.006), (0.5 - 0.0005, h * 0.58, -t / 2.0 + 0.001))   # its rib
    m.box("steel_dark", (-0.5 + 0.001, 0.0005, -t / 2.0 - 0.002), (0.5 - 0.001, 0.008, t / 2.0 + 0.002))              # its hinge
    return m


def lean_to():
    """A timber lean-to against the barn's east wall (the person, 2026-12-03: "needs better quality model, be
    bigger and allow the player to walk under it"): 9 m along the wall and 5.5 m out, room for a truck and a
    trailer; a ledger bolted on the wall at 4.9 m, rafters on joist hangers falling to a doubled beam at 3.6 m
    (head room for anyone), four posts on concrete pads with knee braces, purlins, and box-profile galvanised
    sheets over with a gutter along the low edge. Its own frame: origin on the ground at the wall's foot in the
    middle of its length, the wall at x 0, out along +x, along z +-4.5. Nothing below the beam but the posts."""
    m = Mesh()
    hi, lo, out, half = 4.90, 3.60, 5.40, 4.50
    wood, dark = "crate_wood", "crate_wood_dark"
    m.box(wood, (0.0, hi - 0.25, -half), (0.10, hi, half))                                          # ledger
    for z in np.linspace(-half + 0.3, half - 0.3, 7):
        m.cylinder("steel_dark", (0.10, hi - 0.12, z), (0.13, hi - 0.12, z), 0.015, segs=8)        # its bolts
    posts = (-half + 0.15, -1.45, 1.45, half - 0.15)
    for z in posts:
        m.box(wood, (out - 0.075, 0.18, z - 0.075), (out + 0.075, lo - 0.30, z + 0.075))             # posts
        m.box("concrete", (out - 0.20, 0.0, z - 0.20), (out + 0.20, 0.10, z + 0.20))                 # pads
        m.box("galvanised", (out - 0.085, 0.1001, z - 0.085), (out + 0.085, 0.1799, z + 0.085))      # post shoes
        for s in (-1, 1):
            if abs(z + s * 0.6) < half:
                m.cylinder(dark, (out, lo - 0.85, z), (out, lo - 0.32, z + s * 0.55), 0.04, segs=6)   # knee braces
    m.box(wood, (out - 0.10, lo - 0.30, -half), (out - 0.005, lo - 0.0501, half))                    # the doubled beam
    m.box(wood, (out + 0.005, lo - 0.30, -half), (out + 0.10, lo - 0.0501, half))
    m.box(dark, (out - 0.11, lo - 0.05, -half - 0.02), (out + 0.11, lo, half + 0.02))                # the beam's capping
    # Rafters: from the ledger to past the beam.
    for z in np.linspace(-half + 0.05, half - 0.05, 10):
        a, b = (0.10, hi - 0.10, z), (out + 0.45, lo - 0.25 + 0.05 - (hi - lo) * 0.45 / out, z)
        m.cylinder(wood, a, b, 0.07, segs=4)
        m.box("galvanised", (0.10, hi - 0.24, z - 0.05), (0.16, hi - 0.06, z + 0.05))                 # hangers
    slope = (hi - lo) / out
    for x in (1.2, 2.5, 3.8, 5.0):
        y = hi - slope * x + 0.04
        m.box(dark, (x - 0.04, y - 0.02, -half - 0.10), (x + 0.04, y + 0.05, half + 0.10))           # purlins
    # The sheets, box profile: a slope of strips, alternately raised.
    n = 30
    for k in range(n):
        z0 = -half - 0.20 + k * (2 * half + 0.40) / n
        z1 = z0 + (2 * half + 0.40) / n - 0.001
        lift = 0.03 if k % 3 == 0 else 0.0
        a = np.array([0.02, hi + 0.12 + lift, z0]); b = np.array([out + 0.60, hi + 0.12 - slope * (out + 0.58) + lift, z0])
        dz = np.array([0, 0, z1 - z0])
        m.quad("galvanised", tuple(a), tuple(a + dz), tuple(b + dz), tuple(b))
        m.quad("galvanised", tuple(a + [0, -0.004, 0]), tuple(b + [0, -0.004, 0]), tuple(b + dz + [0, -0.004, 0]), tuple(a + dz + [0, -0.004, 0]))
    # The gutter along the low edge.
    gy = hi + 0.12 - slope * (out + 0.58) - 0.12
    m.box("plastic_grey", (out + 0.55, gy, -half - 0.20), (out + 0.70, gy + 0.01, half + 0.20))
    m.box("plastic_grey", (out + 0.69, gy + 0.0101, -half - 0.20), (out + 0.70, gy + 0.10, half + 0.20))
    return m


def hardstanding():
    """A concrete hardstanding across the shed's whole frontage (the person, 2026-12-01: "cover the whole
    frontage of the shed and be flush with the ground - not raised"; 2026-12-03: "too big - reduce by 50%",
    so half as deep, and "nothing happened when I upgraded hardstanding"): 24.4 x 4 m. Its broom-finished top
    stands 2 cm over the levelled yard, its exposed edges bevelled over 12 cm so a wheel or a boot rolls on
    without a lip: 0.11.0's slab was 6 mm proud, which the ground's own drawing (its 2 m cells and the ruts
    over it) covered, so buying it showed nothing. 30 cm deep below the yard, so the ground's small dips
    never show a side. Saw-cut joints every 4 m across. Origin on the yard's ground at the middle of the
    slab; its back edge (+z) meets the shed's floor slab."""
    m = Mesh()
    W, D, TOP, BEV = 12.2, 2.0, 0.02, 0.12
    # The body under the top's flat (its sides and bottom), and the bevels out to the yard all round the front
    # and ends.
    m.box("yard_concrete", (-W + BEV, -0.30, -D + BEV), (W - BEV, TOP, D))
    m.quad("yard_concrete", (-W + BEV, TOP, -D + BEV), (W - BEV, TOP, -D + BEV), (W, 0.0, -D), (-W, 0.0, -D))     # front bevel
    m.quad("yard_concrete", (-W, 0.0, -D), (-W, 0.0, D), (-W + BEV, TOP, D), (-W + BEV, TOP, -D + BEV))         # west
    m.quad("yard_concrete", (W, 0.0, D), (W, 0.0, -D), (W - BEV, TOP, -D + BEV), (W - BEV, TOP, D))            # east
    for x in (-8.0, -4.0, 0.0, 4.0, 8.0):
        m.box("concrete_dark", (x - 0.004, TOP, -D + BEV + 0.02), (x + 0.004, TOP + 0.0006, D - 0.02))    # joints across
    return m


def cb_aerial():
    """The base CB's tall aerial: a galvanised scaffold pole on two stand-off brackets up the barn's back
    wall, a white fibreglass whip on top (a 5/8 wave, 6.9 m) over three ground-plane radials, and its coax
    clipped down the pole. Wall prop: origin at the middle of its bottom bracket's foot, back on the wall."""
    m = Mesh()
    zp = 0.16                                                                                   # the pole's axis off the wall
    for y in (0.0, 2.6):
        m.box("galvanised", (-0.09, y, 0.0), (0.09, y + 0.20, 0.012))                           # wall plate
        m.box("galvanised", (-0.02, y + 0.07, 0.012), (0.02, y + 0.13, zp - 0.025))             # stand-off arm
        m.cylinder("galvanised", (0.0, y + 0.03, zp), (0.0, y + 0.17, zp), 0.035, segs=20)      # clamp
    m.cylinder("galvanised", (0.0, -0.30, zp), (0.0, 4.80, zp), 0.024, segs=20)                 # the pole
    m.cylinder("plastic_black", (0.0, 4.79, zp), (0.0, 4.92, zp), 0.030, segs=20)               # the aerial's base
    m.cylinder("paint_white", (0.0, 4.92, zp), (0.0, 11.8, zp), 0.011, segs=12)                 # the whip
    for k in range(3):
        a = math.radians(25.0 + 65.0 * k)                                                        # (out from the wall, not into it)
        m.cylinder("steel", (0.0, 4.86, zp), (0.75 * math.cos(a), 4.55, zp + 0.75 * math.sin(a)), 0.005, segs=8)
    m.cylinder("plastic_black", (0.045, -0.25, zp), (0.045, 4.82, zp), 0.0055, segs=8)          # coax down the pole
    return m


def df_loop():
    """The direction-finding aerial on the roof (the person, 2026-12-03: "make the loop aeriel a proper
    industrial unit for the roof (not wall mounted)"): a non-penetrating roof mount (a galvanised cross frame
    weighed down by eight concrete ballast blocks on rubber pads), a 2.4 m galvanised lattice mast with three
    guy wires to the frame's corners, a weatherproof grey rotator housing at its head with its cable run, and
    on top a 1.0 m square loop of copper tube in a fibreglass frame with a balun box, and a short lightning
    finial. Floor prop on the roof's top: origin at the frame's middle."""
    m = Mesh()
    S = 1.10
    m.box("galvanised", (-S, 0.012, -0.05), (S, 0.10, 0.05))                                       # the cross frame
    m.box("galvanised", (-0.05, 0.012, -S), (0.05, 0.0999, -0.0501))
    m.box("galvanised", (-0.05, 0.012, 0.0501), (0.05, 0.0999, S))
    for x, z in ((-S, 0), (S, 0), (0, -S), (0, S)):
        m.box("rubber", (x - 0.12, 0.0, z - 0.12), (x + 0.12, 0.012, z + 0.12))                   # pads
    for x, z in ((-0.85, 0), (0.85, 0), (0, -0.85), (0, 0.85)):
        for k in (-1, 1):
            if x == 0:
                bx, bz = 0.11 * k, z
            else:
                bx, bz = x, 0.11 * k
            m.box("concrete", (bx - 0.09 + (0.0 if x else 0.002), 0.1001, bz - 0.09), (bx + 0.09 - (0.0 if x else 0.002), 0.20, bz + 0.09))   # ballast
    H = 2.50
    r = 0.16
    legs = [(r * math.cos(a), r * math.sin(a)) for a in (math.radians(90), math.radians(210), math.radians(330))]
    for lx, lz in legs:
        m.cylinder("galvanised", (lx, 0.1301, lz), (lx, H, lz), 0.016, segs=10)                    # mast legs
    for k in range(11):
        y0, y1 = 0.15 + k * 0.22, 0.15 + (k + 1) * 0.22
        for (ax, az), (bx, bz) in zip(legs, legs[1:] + legs[:1]):
            m.cylinder("galvanised", (ax, y0, az), (bx, min(y1, H - 0.02), bz), 0.006, segs=6, caps=False)   # lacing
    m.box("galvanised", (-0.22, 0.10, -0.22), (0.22, 0.13, 0.22))                                  # base plate
    for lx, lz in legs:
        m.cylinder("steel", (lx * 1.0, H - 0.4, lz), (lx * 6.2, 0.11, lz * 6.2), 0.003, segs=6)    # guys
    m.box("plastic_grey", (-0.14, H, -0.12), (0.14, H + 0.26, 0.12))                               # rotator
    m.cylinder("plastic_grey", (0.0, H + 0.26, 0.0), (0.0, H + 0.30, 0.0), 0.09, segs=24)
    m.cylinder("plastic_black", (0.10, H + 0.05, 0.12), (0.10, 0.14, 0.12 * 1.0 + 0.04), 0.008, segs=8)   # cable down
    m.cylinder("steel", (0.0, H + 0.30, 0.0), (0.0, H + 0.45, 0.0), 0.03, segs=14)                 # stub mast
    # The loop: 1.0 m square, standing on edge, in a fibreglass frame.
    y0, y1, hx = H + 0.50, H + 1.50, 0.50
    m.box("plastic_black", (-0.08, H + 0.42, -0.06), (0.08, H + 0.52, 0.06))                       # balun box
    for y in (y0, y1):
        m.cylinder("brass", (-hx + 0.012, y, 0.0), (hx - 0.012, y, 0.0), 0.012, segs=12, caps=False)
    for x in (-hx, hx):
        m.cylinder("brass", (x, y0 + 0.013, 0.0), (x, y1 - 0.013, 0.0), 0.012, segs=12, caps=False)
    for x, y in ((-hx, y0), (hx, y0), (hx, y1), (-hx, y1)):
        m.cylinder("brass", (x, y - 0.016, 0.0), (x, y + 0.016, 0.0), 0.015, segs=12)              # elbows
    m.cylinder("plastic_white", (0.0, H + 0.52, 0.0), (0.0, y1 + 0.03, 0.0), 0.014, segs=10)       # the frame's spine
    m.cylinder("plastic_white", (-hx + 0.02, (y0 + y1) / 2, 0.0), (hx - 0.02, (y0 + y1) / 2, 0.0), 0.010, segs=10)
    m.cylinder("steel", (0.0, y1 + 0.03, 0.0), (0.0, y1 + 0.35, 0.0), 0.006, segs=8)               # finial
    return m


def wall_map():
    """The map on the wall: a 1 m square sheet in a timber frame, and a pencil on a string. The sheet is the
    current map's own printed sheet, the whole baked tile (contours, hill shading, woods, water, ways): the game
    lays it on the plain sheet here (UDIUpgradeSubsystem::MakeMapFaces: 4.4 cm frame, the face 13 mm off the
    wall). Wall prop: origin at the middle of its bottom edge, back on the wall."""
    m = Mesh()
    W, H = 0.50, 1.00
    wood = "crate_wood_dark"
    m.box(wood, (-W, 0.0, 0.0), (W, 0.044, 0.035))
    m.box(wood, (-W, H - 0.044, 0.0), (W, H, 0.035))
    for x0 in (-W, W - 0.044):
        m.box(wood, (x0 + 0.001, 0.044, 0.001), (x0 + 0.043, H - 0.044, 0.034))
    m.box("paint_cream", (-W + 0.043, 0.043, 0.002), (W - 0.043, H - 0.043, 0.012))             # the sheet
    m.cylinder("wood_top", (W - 0.02, 0.10, 0.045), (W - 0.02, 0.26, 0.045), 0.0035, segs=6)     # the pencil
    return m


def _outlet(m, x, y, z, face=1):
    """A weatherproof 3-pin outlet on a panel facing +z (face 1) at (x, y, z): its grey surround, its
    hinged flap, and the three pin holes' black face showing under it."""
    m.box("plastic_grey", (x - 0.034, y - 0.034, z), (x + 0.034, y + 0.034, z + 0.012 * face))
    m.box("plastic_black", (x - 0.026, y - 0.028, z + 0.0125 * face), (x + 0.026, y + 0.016, z + 0.016 * face))
    m.box("plastic_grey", (x - 0.03, y + 0.019, z + 0.0125 * face), (x + 0.03, y + 0.031, z + 0.03 * face))   # the flap, propped up


def small_generator():
    """The small generator (the person, 2026-11-30: "it may be that we need to make our own generators as the
    one from fab is just a static part"), after Dead Iron's small one (change set 283): a compact 2 kW diesel
    set in a yellow tube cage, carried by the cage's two top rails. Inside: the single-cylinder air-cooled
    engine with its finned barrel and recoil housing, the alternator, the red fuel tank across the top with
    its cap, the exhaust and silencer; on its front (+z) the panel with its two 3-pin outlets, its breaker,
    its start button and hour meter. 0.62 x 0.46 x 0.52 m; rubber feet on its skids. Its outlets are where
    the work lights' and the welder's plugs go (Lights/ADIWorkPower GenOutlet: the middle of its front)."""
    m = Mesh()
    Y = "paint_yellow"
    hx, hz, top = 0.30, 0.21, 0.50
    r = 0.014
    # The cage: two skids along it, four posts, the top rails (its handles) and cross bars, all one tube.
    for z in (-hz, hz):
        m.cylinder(Y, (-hx, 0.04, z), (hx, 0.04, z), r, segs=12, caps=False)                     # skid
        m.cylinder(Y, (-hx + 0.03, top, z), (hx - 0.03, top, z), r, segs=12, caps=False)          # top rail
        for x in (-hx, hx):
            m.sweep(Y, [(x, 0.04, z), (x, top - 0.03, z), (x - 0.03 * (1 if x > 0 else -1), top, z)], [r] * 3, segs=12, caps=False)
        m.box("rubber", (-hx + 0.02, 0.0, z - 0.02), (-hx + 0.08, 0.028, z + 0.02))               # feet
        m.box("rubber", (hx - 0.08, 0.0, z - 0.02), (hx - 0.02, 0.028, z + 0.02))
    for x in (-hx, hx):
        m.cylinder(Y, (x, 0.04, -hz + r), (x, 0.04, hz - r), r, segs=12, caps=False)              # bottom cross bars
        m.cylinder(Y, (x + 0.03 * (-1 if x > 0 else 1), top, -hz), (x + 0.03 * (-1 if x > 0 else 1), top, hz), r * 0.9, segs=12, caps=False)
    m.box("steel_dark", (-hx + 0.02, 0.055, -0.15), (hx - 0.02, 0.075, 0.15))                    # base plate on its mounts
    # The engine (the -x half): crankcase, finned barrel leaning back, the recoil housing at the end.
    m.box("steel_dark", (-0.25, 0.076, -0.12), (-0.02, 0.24, 0.11))
    for k in range(7):
        y = 0.25 + k * 0.018
        m.box("cast_iron", (-0.20 + 0.003 * k, y, -0.085), (-0.07 - 0.003 * k, y + 0.01, 0.085))  # fins
    m.cylinder("cast_iron", (-0.135, 0.24, 0.0), (-0.135, 0.38, 0.0), 0.05, segs=18)              # barrel
    m.cylinder("paint_black", (-0.27, 0.16, -0.01), (-0.25, 0.16, -0.01), 0.085, segs=24)          # recoil housing
    m.cylinder("plastic_black", (-0.285, 0.16, -0.01), (-0.2705, 0.16, -0.01), 0.022, segs=12)
    # The alternator (the +x half): a grey drum with its vented end cap.
    m.cylinder("paint_grey", (-0.019, 0.17, 0.0), (0.22, 0.17, 0.0), 0.095, segs=28)
    m.cylinder("steel_dark", (0.221, 0.17, 0.0), (0.245, 0.17, 0.0), 0.08, segs=28)
    for k in range(6):
        a = k * math.pi / 3
        m.box("plastic_black", (0.2455, 0.17 + 0.05 * math.sin(a) - 0.008, 0.05 * math.cos(a) - 0.008),
              (0.25, 0.17 + 0.05 * math.sin(a) + 0.008, 0.05 * math.cos(a) + 0.008))           # vents
    # The fuel tank across the top, its cap and gauge.
    m.box("paint_red", (-0.24, 0.395, -0.16), (0.24, 0.475, 0.16))
    m.cylinder("plastic_black", (0.12, 0.476, 0.05), (0.12, 0.50, 0.05), 0.03, segs=16)
    m.cylinder("glass", (-0.10, 0.476, 0.05), (-0.10, 0.481, 0.05), 0.022, segs=16)
    # The exhaust and its silencer at the back (-z).
    m.cylinder("steel_dark", (-0.13, 0.33, -0.086), (-0.13, 0.33, -0.15), 0.012, segs=10)
    m.cylinder("steel_dark", (-0.21, 0.33, -0.17), (0.02, 0.33, -0.17), 0.035, segs=18)
    # The panel on its front (+z): two outlets, the breaker, the start button and the hour meter.
    m.box("steel_dark", (0.0, 0.08, 0.13), (0.27, 0.36, 0.145))
    _outlet(m, 0.07, 0.17, 0.1451)
    _outlet(m, 0.17, 0.17, 0.1451)
    m.box("plastic_black", (0.04, 0.27, 0.1451), (0.09, 0.32, 0.17))                              # breaker
    m.box("plastic_white", (0.05, 0.285, 0.1701), (0.08, 0.30, 0.18))
    m.cylinder("plastic_red", (0.15, 0.295, 0.1451), (0.15, 0.295, 0.172), 0.016, segs=16)         # start
    m.box("plastic_black", (0.19, 0.27, 0.1451), (0.25, 0.32, 0.152))                             # hour meter
    m.box("display_green", (0.198, 0.282, 0.1521), (0.242, 0.307, 0.155))
    m.box("label_yellow", (0.02, 0.095, 0.1451), (0.25, 0.125, 0.147))                             # its plate
    return m


def field_generator():
    """The field generator: Dead Iron's big one (GENERATOR_PLAN GE1), an ex-army 6 kW welder-set: a
    single-cylinder air-cooled diesel driving a big alternator, in olive drab on a channel-steel frame with
    two small wheels at one end (-x) and lifting handles at the other, its feet under the handle end.
    The engine's finned barrel, flywheel cowl, decompression lever and pull handle; the fuel tank over the
    alternator; the exhaust stack with its rain flap; a lifting eye on top; on its front (+z) the control
    box with four 3-pin outlets, the breaker, a voltmeter and the stop lever, and its data plate.
    About 1.1 x 0.70 x 0.82 m. Its outlets are where the welder's and the lights' plugs go."""
    m = Mesh()
    G = "paint_green"
    # The frame: two channels along it, cross members, feet at the handle end, the axle at the other.
    for z in (-0.25, 0.25):
        m.box(G, (-0.46, 0.13, z - 0.03), (0.46, 0.19, z + 0.03))
        m.box(G, (0.36, 0.0125, z - 0.035), (0.42, 0.129, z + 0.035))                             # feet
        m.box("rubber", (0.355, 0.0, z - 0.04), (0.425, 0.012, z + 0.04))
        m.cylinder(G, (0.461, 0.40, z), (0.62, 0.40, z), 0.017, segs=12)                          # handles
        m.cylinder("rubber", (0.52, 0.40, z), (0.64, 0.40, z), 0.022, segs=14)
        m.cylinder(G, (0.40, 0.191, z), (0.461, 0.40, z), 0.016, segs=12, caps=False)             # handle stays
    for x in (-0.40, 0.0, 0.40):
        m.box(G, (x - 0.03, 0.135, -0.219), (x + 0.03, 0.185, 0.219))
    m.cylinder("steel_dark", (-0.38, 0.13, -0.36), (-0.38, 0.13, 0.36), 0.02, segs=12)            # axle
    for z in (-0.32, 0.32):
        m.box(G, (-0.41, 0.131, z - 0.012), (-0.35, 0.20, z + 0.012))                            # axle brackets
    for z in (-0.39, 0.39):
        m.cylinder("rubber", (-0.38, 0.13, z - 0.04), (-0.38, 0.13, z + 0.04), 0.13, segs=28)      # wheels
        m.cylinder(G, (-0.38, 0.13, z - 0.041), (-0.38, 0.13, z + 0.041), 0.07, segs=20)
    # The engine (the -x end): crankcase, finned barrel, head, the flywheel cowl and pull handle.
    m.box("steel_dark", (-0.40, 0.191, -0.17), (-0.08, 0.42, 0.15))
    for k in range(9):
        y = 0.43 + k * 0.022
        m.box("cast_iron", (-0.33 + 0.004 * k, y, -0.11), (-0.15 - 0.004 * k, y + 0.012, 0.11))
    m.cylinder("cast_iron", (-0.24, 0.42, 0.0), (-0.24, 0.64, 0.0), 0.065, segs=20)               # barrel
    m.box("steel_dark", (-0.30, 0.64, -0.08), (-0.18, 0.69, 0.08))                               # head
    m.cylinder(G, (-0.44, 0.31, -0.02), (-0.401, 0.31, -0.02), 0.17, segs=32)                     # flywheel cowl
    m.box("plastic_black", (-0.475, 0.29, -0.06), (-0.445, 0.33, 0.02))                           # pull handle
    m.cylinder("steel", (-0.28, 0.691, 0.03), (-0.28, 0.76, 0.06), 0.006, segs=8)                # decompression lever
    m.box("paint_red", (-0.29, 0.755, 0.05), (-0.27, 0.775, 0.09))
    # The alternator (the +x end) and the fuel tank over it.
    m.cylinder(G, (-0.079, 0.36, 0.0), (0.36, 0.36, 0.0), 0.17, segs=36)
    m.cylinder("steel_dark", (0.361, 0.36, 0.0), (0.39, 0.36, 0.0), 0.15, segs=36)
    m.box(G, (-0.05, 0.55, -0.20), (0.40, 0.70, 0.18))                                            # tank
    m.cylinder("steel_dark", (0.30, 0.701, -0.10), (0.30, 0.73, -0.10), 0.04, segs=16)            # filler cap
    m.box("glass", (0.02, 0.60, -0.2008), (0.12, 0.64, -0.2001))                                  # sight glass
    m.box(G, (0.0, 0.531, -0.15), (0.05, 0.549, 0.15))                                            # tank straps
    m.box(G, (0.30, 0.531, -0.15), (0.35, 0.549, 0.15))
    # The exhaust stack with its rain flap, and the lifting eye.
    m.cylinder("steel_dark", (-0.24, 0.55, -0.15), (-0.24, 0.80, -0.15), 0.025, segs=14)
    m.box("steel_dark", (-0.27, 0.801, -0.18), (-0.21, 0.806, -0.12))
    m.torus("steel", (0.18, 0.76, 0.0), (1, 0, 0), (0, 1, 0), 0.045, 0.01, segs=20, tube=8)
    m.box("steel", (0.12, 0.701, -0.02), (0.24, 0.72, 0.02))
    # The control box on its front (+z): four outlets, breaker, voltmeter, stop lever, data plate.
    m.box(G, (-0.06, 0.20, 0.20), (0.40, 0.52, 0.30))
    for x in (-0.01, 0.07, 0.15, 0.23):
        _outlet(m, x, 0.28, 0.3001)
    m.box("plastic_black", (0.32, 0.25, 0.3001), (0.38, 0.32, 0.33))                              # breaker
    m.box("plastic_white", (0.335, 0.27, 0.3301), (0.365, 0.29, 0.34))
    m.cylinder("plastic_black", (0.08, 0.43, 0.3001), (0.08, 0.43, 0.32), 0.045, segs=24)         # voltmeter
    m.cylinder("glass", (0.08, 0.43, 0.3201), (0.08, 0.43, 0.323), 0.038, segs=24)
    m.box("paint_white", (0.077, 0.43, 0.3195), (0.083, 0.465, 0.3199))
    m.box("steel", (0.20, 0.40, 0.3001), (0.215, 0.48, 0.315))                                   # stop lever
    m.box("paint_red", (0.195, 0.47, 0.3151), (0.22, 0.50, 0.33))
    m.box("label_yellow", (-0.04, 0.475, 0.3001), (0.03, 0.51, 0.302))                           # data plate
    return m


def petrol_bund():
    """A petrol store (the person, 2026-12-03: "add a petrol bund upgrade too"): a red steel cabinet for
    flammables on its own galvanised spill tray, two doors with a three-point handle, louvred vents high and
    low, a yellow "PETROL - HIGHLY FLAMMABLE" placard and the flame symbol. Floor prop, its doors' side the
    front (+z); 1.00 x 0.66 m, 1.30 m tall. Its red can is laid by the game on the floor beside it."""
    m = Mesh()
    W, D, H = 0.50, 0.33, 1.30
    m.box("galvanised", (-W, 0.0, -D), (W, 0.008, D))                                              # tray floor
    for z0, z1 in ((-D, -D + 0.004), (D - 0.004, D)):
        m.box("galvanised", (-W, 0.0081, z0), (W, 0.10, z1))
    for x0, x1 in ((-W, -W + 0.004), (W - 0.004, W)):
        m.box("galvanised", (x0, 0.0081, -D + 0.0045), (x1, 0.10, D - 0.0045))
    cw, cd = 0.45, 0.27
    for x in (-0.38, 0.38):
        m.box("steel_dark", (x - 0.03, 0.0081, -0.2), (x + 0.03, 0.06, 0.2))                       # feet
    m.box("paint_red", (-cw, 0.0601, -cd), (cw, H, cd))                                            # the cabinet
    m.box("paint_red", (-cw - 0.01, H, -cd - 0.01), (cw + 0.01, H + 0.02, cd + 0.01))              # its top's lip
    for x0, x1 in ((-cw + 0.02, -0.004), (0.004, cw - 0.02)):
        m.box("paint_red", (x0, 0.10, cd), (x1, H - 0.04, cd + 0.012))                             # doors
    m.box("steel_dark", (-0.004, 0.12, cd + 0.0005), (0.004, H - 0.06, cd + 0.01))                 # the gap
    m.box("steel", (0.03, 0.62, cd + 0.012), (0.05, 0.82, cd + 0.03))                              # handle
    m.cylinder("steel_dark", (0.04, 0.72, cd + 0.03), (0.04, 0.72, cd + 0.04), 0.02, segs=12)      # its lock
    for y in (0.18, H - 0.16):
        for k in range(4):
            yy = y + 0.018 * k
            for x0, x1 in ((-0.38, -0.12), (0.12, 0.38)):
                m.box("steel_dark", (x0, yy, cd + 0.0121), (x1, yy + 0.008, cd + 0.016))          # louvres
    m.box("label_yellow", (-0.36, 0.86, cd + 0.0121), (-0.06, 1.02, cd + 0.014))                   # placard
    m.box("ink_black", (-0.34, 0.95, cd + 0.0141), (-0.08, 0.99, cd + 0.015))
    m.box("ink_black", (-0.34, 0.89, cd + 0.0141), (-0.14, 0.92, cd + 0.015))
    m.box("label_yellow", (0.10, 0.86, cd + 0.0121), (0.24, 1.00, cd + 0.014))                     # the flame sign
    m.box("paint_red", (0.15, 0.88, cd + 0.0141), (0.19, 0.96, cd + 0.015))
    return m


def store_shed():
    """The store shed in the yard (the person, 2026-12-03: "create a store shed where items which will be taken
    into the field are spawned into"): a timber shed you walk into, 3.0 x 2.2 m, its pent roof falling to the
    back, its two doors swung open against the front, a floor of boards on bearers (a step of 12 cm), a slatted
    shelf along the back and two hooks on each side wall. Shiplap boards on a sawn frame, felt on the roof.
    Floor prop, its doors' side the front (+z): origin on the ground at its middle."""
    m = Mesh()
    W, D = 1.50, 1.10
    fl = 0.12                            # the floor's top
    hf, hb = 2.30, 2.05                  # the eaves, front and back
    wood, dark = "crate_wood", "crate_wood_dark"
    for x in (-1.30, 0.0, 1.30):
        m.box(dark, (x - 0.04, 0.0, -D + 0.05), (x + 0.04, 0.08, D - 0.05))                       # bearers
    m.box(wood, (-W + 0.05, 0.0801, -D + 0.05), (W - 0.05, fl, D - 0.05))                         # the floor
    t = 0.02
    def wall_y(z):
        return hb + (hf - hb) * (z + D) / (2 * D)
    # The back wall and the two sides: boards in courses of 12.5 cm, each lapped a little out.
    n = int(hb / 0.125)
    for k in range(n):
        y0, y1 = 0.02 + k * 0.125, 0.02 + (k + 1) * 0.125 - 0.002
        lap = 0.006 * (k % 2)
        m.box(wood, (-W, y0, -D), (W, y1, -D + t + lap))                                          # back
        for x0, x1 in ((-W, -W + t + lap), (W - t - lap, W)):
            top = min(y1, wall_y(-D) - 0.002)
            m.box(wood, (x0, y0, -D + t + 0.009), (x1, top, D - 0.0005))                         # sides (to the back eaves' height)
    for side, x0, x1 in ((-1, -W, -W + t), (1, W - t, W)):
        # The gable above the side's courses, rising to the front: stepped boards.
        for k in range(4):
            za = -D + t + 0.009 + k * (2 * D - t - 0.01) / 4
            zb = za + (2 * D - t - 0.01) / 4 - 0.002
            m.box(wood, (x0, hb - 0.002 + 0.0005 * k, za), (x1, wall_y(zb) - 0.004, zb))
    # The front: a board each side of the doorway (1.6 m wide, 1.95 m tall) and a header over it.
    m.box(wood, (-W, 0.0, D - t), (-0.80, hf - 0.01, D))
    m.box(wood, (0.80, 0.0, D - t), (W, hf - 0.01, D))
    m.box(wood, (-0.7999, 1.95 + fl, D - t), (0.7999, hf - 0.01, D))
    for x in (-0.80, 0.80):
        m.box(dark, (x - 0.035 if x < 0 else x - 0.005, 0.0, D - t - 0.05), (x + 0.005 if x < 0 else x + 0.035, 1.95 + fl, D - t - 0.0005))   # door posts
    # The doors swung right open against the front wall's outside.
    for side in (-1, 1):
        x0, x1 = sorted((side * 0.80, side * 1.58))
        m.box(wood, (x0, fl, D + 0.004), (x1, 1.95 + fl - 0.01, D + 0.028))
        for y in (0.30, 1.75):
            m.box(dark, (x0 + 0.02, fl + y, D + 0.0281), (x1 - 0.02, fl + y + 0.09, D + 0.045))       # ledges
        m.box("steel_dark", (x0 + 0.05, fl + 1.00, D + 0.0281), (x0 + 0.12, fl + 1.03, D + 0.05))  # hasp
    # The roof: felted boards falling to the back, overhanging all round.
    a = np.array([-W - 0.12, hb + 0.03, -D - 0.15]); b = np.array([W + 0.12, hb + 0.03, -D - 0.15])
    up = hf - hb
    rise = np.array([0.0, up * (2 * D + 0.35) / (2 * D), 2 * D + 0.35])
    m.quad("canvas_green", tuple(a), tuple(a + rise), tuple(b + rise), tuple(b))
    m.quad("canvas_green", tuple(a + [0, -0.03, 0]), tuple(b + [0, -0.03, 0]), tuple(b + rise + [0, -0.03, 0]), tuple(a + rise + [0, -0.03, 0]))
    for x in np.linspace(-W + 0.05, W - 0.05, 5):
        m.box(dark, (x - 0.025, hb - 0.08, -D - 0.10), (x + 0.025, hb + 0.0, D + 0.10))             # rafters (under the felt)
    # Inside: a slatted shelf along the back at 1.2 m, and hooks on the side walls.
    for k in range(3):
        m.box(wood, (-W + 0.05, 1.20 + fl, -D + 0.05 + k * 0.10), (W - 0.05, 1.22 + fl, -D + 0.13 + k * 0.10))
    for x in (-1.0, 1.0):
        m.box(dark, (x - 0.02, 0.9 + fl, -D + 0.03), (x + 0.02, 1.199 + fl, -D + 0.33))              # shelf brackets
    for x, s in ((-W + 0.03, 1), (W - 0.03, -1)):
        for z in (-0.3, 0.3):
            m.cylinder("steel_dark", (x, 1.7, z), (x + s * 0.12, 1.75, z), 0.008, segs=8)            # hooks
    return m


def test_shed():
    """The test plate shed (the person, 2026-12-03: "add a mini shed for test plates so that I can test stuff
    (west wall)"): a galvanised steel lean-to cabinet against the barn's west wall outside, open at the front,
    with a steel test bench at 0.90 m across it, a bench vice, a rack of offcut plates on the back, a hanging
    strip light and a sloping roof. Floor prop, its open side the front (+z), its back on the wall: origin on
    the ground at the middle of its back edge. 1.40 wide, 0.80 deep, 2.15 m to the roof's front."""
    m = Mesh()
    W, D = 0.70, 0.80
    hb, hf = 2.30, 2.10
    t = 0.004
    m.box("concrete", (-W, 0.0, 0.0), (W, 0.05, D))                                               # its slab
    m.box("galvanised", (-W, 0.0501, 0.0), (W, hb, t))                                             # back
    for x0, x1 in ((-W, -W + t), (W - t, W)):
        for k in range(4):
            z0, z1 = k * D / 4, (k + 1) * D / 4 - 0.002
            top = hb + (hf - hb) * z1 / D - 0.003
            m.box("galvanised", (x0, 0.0501, max(z0, t + 0.0005)), (x1, top, z1))                # sides
    for x in np.linspace(-W + 0.1, W - 0.1, 7):
        m.box("galvanised", (x - 0.008, 0.06, t), (x + 0.008, hb - 0.05, t + 0.012))              # the back's ribs
    roof = [(-W - 0.05, hb + 0.02, -0.02), (W + 0.05, hb + 0.02, -0.02), (W + 0.05, hf + 0.0, D + 0.10), (-W - 0.05, hf + 0.0, D + 0.10)]
    m.quad("galvanised", roof[0], roof[3], roof[2], roof[1])
    m.quad("galvanised", tuple(np.add(roof[0], [0, -0.006, 0])), tuple(np.add(roof[1], [0, -0.006, 0])), tuple(np.add(roof[2], [0, -0.006, 0])), tuple(np.add(roof[3], [0, -0.006, 0])))
    # The bench: a steel top on two legs and a shelf under it.
    bt = 0.90
    m.box("steel_dark", (-W + 0.01, bt - 0.04, 0.02), (W - 0.01, bt, 0.62))                         # top
    for x in (-W + 0.05, W - 0.09):
        for z in (0.06, 0.56):
            m.box("steel_dark", (x, 0.0501, z - 0.02), (x + 0.04, bt - 0.0401, z + 0.02))       # legs
    m.box("plywood", (-W + 0.05, 0.25, 0.04), (W - 0.05, 0.27, 0.58))                              # shelf under
    # The vice at its right front.
    vx = 0.42
    m.box("vice_steel", (vx - 0.08, bt, 0.48), (vx + 0.08, bt + 0.10, 0.60))
    m.box("vice_steel_dark", (vx - 0.07, bt + 0.0, 0.60), (vx + 0.07, bt + 0.10, 0.66))
    m.cylinder("steel", (vx, bt + 0.05, 0.66), (vx, bt + 0.05, 0.80), 0.012, segs=10)
    m.cylinder("steel", (vx - 0.10, bt + 0.05, 0.79), (vx + 0.10, bt + 0.05, 0.79), 0.008, segs=8)
    # Offcuts on the back wall's rack: four plates leaning in a rail.
    m.box("steel_dark", (-0.60, 1.30, t + 0.012), (0.20, 1.34, 0.10))
    for k in range(4):
        x = -0.55 + k * 0.18
        m.box("rust", (x, 1.34, 0.03 + 0.012 * k), (x + 0.15, 1.70 - 0.04 * k, 0.034 + 0.012 * k))
    # A strip light under the roof.
    m.box("plastic_white", (-0.45, hb - 0.16, 0.38), (0.45, hb - 0.12, 0.46))
    m.box(LENS, (-0.43, hb - 0.161, 0.39), (0.43, hb - 0.158, 0.45))
    m.box("label_yellow", (-0.30, 1.85, t + 0.0005), (0.30, 1.98, t + 0.003))                      # TEST PLATES
    m.box("ink_black", (-0.26, 1.89, t + 0.0031), (0.26, 1.94, t + 0.004))
    return m


def recovery_rack():
    """The straps and ropes rack (the person, 2026-12-03: tree straps and kinetic ropes "should be part of a
    separate upgrade and not in 'shelving'"): a painted board on the wall with three heavy steel hooks, a
    stencilled RECOVERY sign and a shovel bracket, the kit itself laid on the floor under it by the game.
    Wall prop: origin at the middle of its bottom edge, back on the wall. 1.20 m wide, 0.80 m tall."""
    m = Mesh()
    W, H = 0.60, 0.80
    m.box("paint_green", (-W, 0.0, 0.0), (W, H, 0.025))                                            # board
    for y in (0.05, H - 0.10):
        m.box("crate_wood_dark", (-W + 0.02, y, 0.0251), (W - 0.02, y + 0.05, 0.045))              # battens
    for x in (-0.40, 0.0, 0.40):
        m.box("steel_dark", (x - 0.03, 0.40, 0.0251), (x + 0.03, 0.52, 0.035))                     # hook plates
        m.sweep("steel_dark", [(x, 0.46, 0.035), (x, 0.46, 0.16), (x, 0.40, 0.20), (x, 0.34, 0.17)], [0.012] * 4, segs=10)
    m.box("paint_white", (-0.30, 0.62, 0.0251), (0.30, 0.68, 0.028))                               # RECOVERY sign
    m.box("label_yellow", (-0.52, 0.10, 0.0451), (-0.40, 0.14, 0.047))
    m.box("label_yellow", (0.40, 0.10, 0.0451), (0.52, 0.14, 0.047))
    return m


def roller_drum():
    """A roller door's barrel with its curtain wound on (Upgrades/DIRollerDoor, the person 2026-12-03: "make the
    roller round at the top and animate when the door goes up and down"): a round coil 2 m long, 0.5 m in
    radius at this size (the game scales it to the door's width and to how much curtain is wound on, and turns
    it as the door runs), its face the curtain's slats wound round (24 laths, every other one stood a little
    proud, so its turning shows), a steel end plate and the axle's stub at each end. Origin at its middle,
    along x."""
    m = Mesh()
    L, R = 1.0, 0.5
    n = 24
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        rr = R * (1.02 if k % 2 else 1.0)
        p0 = (math.cos(a0) * rr, math.sin(a0) * rr)
        p1 = (math.cos(a1) * rr, math.sin(a1) * rr)
        m.quad("garage_shutter", (-L + 0.03, p0[1], p0[0]), (-L + 0.03, p1[1], p1[0]), (L - 0.03, p1[1], p1[0]), (L - 0.03, p0[1], p0[0]))
        if k % 2:
            # The proud lath's two sides, down to the next ones.
            for q, s_ in ((p0, 1), (p1, -1)):
                lo_ = (q[0] / 1.02, q[1] / 1.02)
                quad = [(-L + 0.03, lo_[1], lo_[0]), (L - 0.03, lo_[1], lo_[0]), (L - 0.03, q[1], q[0]), (-L + 0.03, q[1], q[0])]
                m.quad("garage_shutter", *(quad if s_ > 0 else quad[::-1]))
    for x0, x1 in ((-L, -L + 0.03), (L - 0.03, L)):
        m.cylinder("steel_dark", (x0, 0.0, 0.0), (x1, 0.0, 0.0), R * 1.06, segs=32)                    # end plates
    m.cylinder("steel", (-L - 0.12, 0.0, 0.0), (-L, 0.0, 0.0), 0.06, segs=16)                         # axle stubs
    m.cylinder("steel", (L, 0.0, 0.0), (L + 0.12, 0.0, 0.0), 0.06, segs=16)
    return m


MODELS = {
    "creeper": creeper,
    "gutter_and_butt": gutter_and_butt,
    "fuel_tank": fuel_tank,
    "battery_charger": battery_charger,
    "trolley_jack": trolley_jack,
    "timber_stack": timber_stack,
    "shed_tube": shed_tube,
    "yard_floodlight": yard_floodlight,
    "wall_clock": wall_clock,
    "workbench_drawers": workbench_drawers,
    "impact_reel": impact_reel,
    "panel_kit": panel_kit,
    "parts_washer": parts_washer,
    "parts_racking": parts_racking,
    "door_boards": door_boards,
    "pit_cover": pit_cover,
    "fourth_wall": fourth_wall,
    "roller_slat": roller_slat,
    "lean_to": lean_to,
    "hardstanding": hardstanding,
    "cb_aerial": cb_aerial,
    "df_loop": df_loop,
    "wall_map": wall_map,
    "small_generator": small_generator,
    "field_generator": field_generator,
    "petrol_bund": petrol_bund,
    "store_shed": store_shed,
    "test_shed": test_shed,
    "recovery_rack": recovery_rack,
    "roller_drum": roller_drum,
}


def same_glb(a, b):
    """Whether two .glb files hold the same model. Byte for byte, or else the same layout with every 4-byte word
    equal to within a float's last bits: the curved models' sines differ in their last bit from one CPU to
    another (the creeper failed on a CI runner, passed on others). Read as float32 a word that holds an index
    is a tiny denormal, so any index that differs still fails the relative tolerance."""
    if hashlib.sha1(a).digest() == hashlib.sha1(b).digest():
        return True
    if len(a) != len(b) or len(a) % 4:
        return False
    fa = np.frombuffer(a, dtype="<f4")
    fb = np.frombuffer(b, dtype="<f4")
    return bool(np.all(np.isclose(fa, fb, rtol=1e-5, atol=0.0, equal_nan=True)))


def main():
    check = "--check" in sys.argv
    os.makedirs(OUT, exist_ok=True)
    bad = 0
    # The roller doors meet on the barn's own front column, wherever that is (no pier of their own).
    posts, n = barn_post_x(), door_numbers()
    if not any(abs(x - n["PostX"]) < 1e-6 for x in posts):
        print("fourth_wall: the doors meet at x %.3f (RollerDoor.h PostX), but the barn's front column is at %s" % (n["PostX"], posts))
        bad += 1
    for name, make in MODELS.items():
        m = make()
        tris = m.triangles()
        z = check_coplanar(tris)
        lo, hi = tris.reshape(-1, 3).min(0), tris.reshape(-1, 3).max(0)
        path = os.path.join(OUT, name + ".glb")
        if check:
            tmp = path + ".check"
            m.write_glb(tmp, name)
            same = os.path.exists(path) and same_glb(open(path, "rb").read(), open(tmp, "rb").read())
            os.remove(tmp)
            if not same:
                print("%s: Data/Upgrades/Models/%s.glb isn't what make_upgrade_models.py makes: run it and commit" % (name, name))
                bad += 1
        else:
            m.write_glb(path, name)
        print("%-16s %6d triangles, %s to %s m, %d coplanar pairs" % (name, len(tris), np.round(lo, 2), np.round(hi, 2), z))
        if z:
            bad += 1
    if bad:
        print("make_upgrade_models: FAILED")
        sys.exit(1)
    print("make_upgrade_models: PASS")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""The workshop kit's detailed models, modelled in Blender (pip bpy) after the person's reference pictures of
7 Dec 2026 (the creeper, the modular workbench, the battery charger, the heavy lift jack, the air compressor,
the air impact wrench, the parts washer and the two generators). Reference only: every shape is our own.

    /tmp/bv/bin/python Tools/upgrades/blender_kit_models.py            write them
    /tmp/bv/bin/python Tools/upgrades/blender_kit_models.py --preview  and render Saved/KitPreviews/<id>.png

(bpy 5.3 from pip in a Python 3.13 venv: python3.13 -m venv /tmp/bv && /tmp/bv/bin/pip install bpy==5.3.0.)

Writes Data/Upgrades/Models/<id>.glb exactly as Tools/upgrades/make_upgrade_models.py writes the other shed
props (Tools/shed/meshkit.py: prop frame, one primitive per materials.json slot, box UVs in metres), so
Tools/shed/ue_shed.py imports them unchanged, and Data/Upgrades/Models/kit_points.json: each model's named
points (cm, prop frame: x right, y up, z its front) for the gameplay that comes next (switches, sockets,
hinges, couplers, the washer's tray). make_upgrade_models.py --check (CI) checks the committed files' sizes,
slots and z-fighting, as bpy isn't on the CI runner.

Sizes the game already depends on are kept: the creeper's (Sim/Lie/Lie.h FCreeper), the charger's points
(Charger/DIBatteryCharger.cpp), the bench's top and back (Data/Shed/layout.json, DIShelf), the generators'
outlets on the middle of their front (Lights/DIWorkPower).
"""
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from blender_kit import ROOT, Model  # noqa: E402
sys.path.insert(0, os.path.join(ROOT, "Tools", "shed"))
from meshkit import check_coplanar  # noqa: E402

OUT = os.path.join(ROOT, "Data", "Upgrades", "Models")


def rounded_rect(x0, x1, z0, z1, r, n=4):
    """An outline (x, z) of a rectangle with rounded corners, counter-clockwise."""
    pts = []
    for (cx, cz, a0) in ((x1 - r, z0 + r, -90), (x1 - r, z1 - r, 0), (x0 + r, z1 - r, 90), (x0 + r, z0 + r, 180)):
        for k in range(n + 1):
            a = math.radians(a0 + 90 * k / n)
            pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    return pts


def castor(m, x, z, top, r=0.035, w=0.024, body="steel_dark", tyre="rubber", hub="plastic_red", swivel=True):
    """A swivel castor under a plate at height top: plate, swivel, fork, rubber wheel with a coloured hub cap."""
    cy = r + 0.001
    if swivel:
        m.box(body, (x - 0.03, top - 0.006, z - 0.03), (x + 0.03, top, z + 0.03), bevel=0.002)
        m.cyl("steel", (x, top - 0.006, z), (x, top - 0.016, z), 0.016, segs=16, bevel=0.002)
    for s in (-1, 1):
        m.obox(body, (x + s * (w / 2 + 0.004), (cy + top - 0.016) / 2, z - 0.006),
               (0.002, (top - 0.016 - cy) / 2 + 0.008, 0.014), bevel=0.001)
    m.lathe(tyre, (x - w / 2, cy, z - 0.012), (x + w / 2, cy, z - 0.012),
            [(0, 0), (0, r * 0.55), (0.04, r * 0.88), (0.2, r), (0.8, r), (0.96, r * 0.88), (1, r * 0.55), (1, 0)], segs=28)
    for s in (-1, 1):
        m.cyl(hub, (x + s * w / 2, cy, z - 0.012), (x + s * (w / 2 + 0.003), cy, z - 0.012), r * 0.32, segs=14, bevel=0.001)
        m.cyl("steel", (x + s * (w / 2 + 0.003), cy, z - 0.012), (x + s * (w / 2 + 0.009), cy, z - 0.012), 0.005, segs=8)


# ------------------------------------------------------------------------------------------------------------
def creeper():
    """The mechanic's creeper (the person's two pictures, 7 Dec: a worn red moulded plastic one): one moulded
    body, wide flanges at the head and the foot with two rivets in each corner, raised bolsters at the hips
    and shoulders, a sunken tool tray each side of the legs with a panel line on the deck between them, a
    hand hold cut through the foot flange, a black padded head rest, and six swivel castors with rubber
    wheels and red hub caps. Its front (+z) is the head end. 1.0 x 0.44 m, the deck 0.135 m off the floor,
    the head rest 0.18 (Sim/Lie/Lie.h FCreeper); its origin is 5 cm behind the middle (FCreeper::HeadBias)."""
    m = Model("creeper")
    R = "plastic_red"
    z0, z1 = -0.45, 0.55
    y0, y1 = 0.104, 0.135              # the deck's underside and top
    # The deck: wide flanges at each end, narrower past the trays, a waist at the hips.
    out = [(-0.22, z0 + 0.02), (-0.20, z0), (0.20, z0), (0.22, z0 + 0.02), (0.22, -0.31), (0.15, -0.30),
           (0.15, -0.03), (0.205, -0.02), (0.205, 0.27), (0.215, 0.31), (0.215, z1 - 0.05), (0.17, z1),
           (-0.17, z1), (-0.215, z1 - 0.05), (-0.215, 0.31), (-0.205, 0.27), (-0.205, -0.02), (-0.15, -0.03),
           (-0.15, -0.30), (-0.22, -0.31)]
    hold = rounded_rect(-0.085, 0.085, -0.422, -0.388, 0.016, n=4)[::-1]
    m.prism(R, out, "y", y0, y1, holes=[hold], bevel=0.007, segs=3)
    # Raised bolsters: hips (each side of the waist) and shoulders (at the head flange), chamfered inwards.
    for s in (-1, 1):
        for (za, zb, h) in ((-0.02, 0.20, 0.162), (0.34, 0.50, 0.168)):
            prof = [(s * 0.205, y1 - 0.004), (s * 0.205, h - 0.006), (s * 0.19, h), (s * 0.155, h), (s * 0.11, y1 - 0.004)]
            if s < 0:
                prof = prof[::-1]
            m.prism(R, [(p[0], p[1]) for p in prof], "z", za, zb, bevel=0.006, segs=2)
            for z in ((za + 0.035, zb - 0.035) if zb - za > 0.15 else ((za + zb) / 2,)):
                for dx in (-0.012, 0.012):
                    m.rivet("steel", (s * 0.175 + dx, h, z), (0, 1, 0), r=0.007)
    # The sunken tool trays beside the legs: a floor, an outer lip and the end walls.
    for s in (-1, 1):
        xa, xb = sorted((s * 0.151, s * 0.218))
        m.box(R, (xa, 0.092, -0.298), (xb, 0.103, -0.032), bevel=0.003)
        xa, xb = sorted((s * 0.205, s * 0.219))
        m.box(R, (xa, 0.0925, -0.299), (xb, 0.131, -0.031), bevel=0.004)
    # The moulded panel line on the deck between the trays.
    for z in (-0.29, -0.05):
        m.box(R, (-0.132, y1 - 0.001, z - 0.0015), (0.132, y1 + 0.0016, z + 0.0015))
    for x in (-0.13, 0.13):
        m.box(R, (x - 0.0015, y1 - 0.0015, -0.29), (x + 0.0015, y1 + 0.0012, -0.05))
    # Rivets in pairs at the flanges' corners.
    for s in (-1, 1):
        for (x, z) in ((0.17, -0.43), (0.17, -0.385), (0.185, 0.52), (0.185, 0.475)):
            m.rivet("steel", (s * x, y1, z), (0, 1, 0), r=0.008)
    # Underneath: stiffening ribs and the castor bosses.
    for x in (-0.09, 0.0, 0.09):
        m.box(R, (x - 0.008, 0.086, z0 + 0.10), (x + 0.008, y0 + 0.002, z1 - 0.10), bevel=0.003)
    spots = [(-0.17, z0 + 0.075), (0.17, z0 + 0.075), (-0.17, 0.12), (0.17, 0.12), (-0.165, z1 - 0.075), (0.165, z1 - 0.075)]
    for (x, z) in spots:
        m.cyl(R, (x, 0.094, z), (x, y0 + 0.002, z), 0.036, segs=20, bevel=0.003)
        castor(m, x, z, 0.094, r=0.034)
    # The head rest: a black padded cushion on a moulded riser.
    m.box(R, (-0.115, y1 - 0.003, 0.36), (0.115, 0.146, 0.51), bevel=0.006)
    m.box("foam_black", (-0.125, 0.144, 0.355), (0.125, 0.180, 0.515), bevel=0.016, segs=4)
    return m


# ------------------------------------------------------------------------------------------------------------
def drawer_unit(m, x0, x1, z_back, z_front, y_top, cols, body="paint_black", castors=True):
    """A rolling drawer cabinet under the bench top: a black steel carcass, a top tray drawer with a lock,
    below it columns of drawers (cols: [(width fraction, [drawer heights from the top])]) each with a full
    width chrome pull, on four swivel castors."""
    yb = 0.085 if castors else 0.02
    m.box(body, (x0, yb, z_back), (x1, y_top, z_front - 0.006), bevel=0.004)
    m.box("steel_dark", (x0 + 0.01, yb - 0.012, z_back + 0.01), (x1 - 0.01, yb + 0.002, z_front - 0.02))
    fz = z_front
    # The top drawer and its lock.
    ty = y_top - 0.012
    m.box(body, (x0 + 0.012, ty - 0.10, fz - 0.008), (x1 - 0.012, ty, fz + 0.006), bevel=0.003)
    m.cyl("chrome", ((x0 + x1) / 2, ty - 0.018, fz + 0.006), ((x0 + x1) / 2, ty - 0.018, fz + 0.012), 0.008, segs=14)
    m.box("chrome", (x0 + 0.04, ty - 0.085, fz + 0.006), (x1 - 0.04, ty - 0.075, fz + 0.02), bevel=0.003)
    # The columns of drawers.
    cx = x0 + 0.012
    W = (x1 - x0 - 0.024)
    for frac, heights in cols:
        cw = W * frac
        y = ty - 0.112
        for h in heights:
            m.box(body, (cx + 0.003, y - h + 0.004, fz - 0.008), (cx + cw - 0.003, y, fz + 0.006), bevel=0.003)
            m.box("chrome", (cx + 0.025, y - 0.026, fz + 0.006), (cx + cw - 0.025, y - 0.017, fz + 0.019), bevel=0.003)
            y -= h
        cx += cw
    if castors:
        for x in (x0 + 0.05, x1 - 0.05):
            for z in (z_back + 0.05, z_front - 0.06):
                castor(m, x, z, yb - 0.012, r=0.03, w=0.022, body="steel", tyre="rubber", hub="steel_dark")


def workbench_drawers():
    """The shed's workbench (the person's pictures, 7 Dec: a modular garage bench): end frames of perforated
    grey steel uprights, a long butcher-block (beech) top on a black steel apron, three rolling drawer
    cabinets under it (wide, narrow, wide) with chrome pulls on castors, a pegboard back of five panels with
    hooks, and two wall cabinets over it (an open shelf box and a flip-up door). 2.4 m long; its top 0.90 m
    and 0.80 m deep (Data/Shed/layout.json: tagged DIShelf, the top takes what's put down), its back at
    z -0.47 as before so the tool board and the charger stay where they were; the cabinets' tops 2.30 m."""
    m = Model("workbench_drawers")
    W, zb, zf, top = 1.20, -0.47, 0.33, 0.90
    # End frames: two perforated uprights (front and back), a foot plate, cross rails and a diagonal.
    for sx in (-1, 1):
        xa, xb = sorted((sx * (W - 0.004), sx * (W - 0.054)))
        for (za, zz) in ((zb + 0.004, zb + 0.054), (zf - 0.054, zf - 0.004)):
            holes = []
            for k in range(14):
                y = 0.08 + k * 0.055
                holes.append([(y, za + 0.016), (y, za + 0.034), (y + 0.02, za + 0.025)])
            m.prism("paint_grey", [(0.012, za), (0.012, zz), (top - 0.045, zz), (top - 0.045, za)], "x", xa, xb,
                    bevel=0.002)
            for hole in holes:   # the perforations: dark notches on the upright's faces
                for xx in (xa - 0.0004, xb + 0.0004):
                    m.prism("steel_dark", [(q[0], q[1]) for q in hole], "x", min(xx, xx + 0.0006 * sx), max(xx, xx + 0.0006 * sx))
            m.box("steel_dark", (xa - 0.01, 0.0, za - 0.015), (xb + 0.01, 0.012, zz + 0.015), bevel=0.002)
        m.box("paint_grey", (xa + 0.006, 0.10, zb + 0.054), (xb - 0.006, 0.14, zf - 0.054), bevel=0.002)
        m.box("paint_grey", (xa + 0.006, top - 0.10, zb + 0.054), (xb - 0.006, top - 0.06, zf - 0.054), bevel=0.002)
        m.obox("paint_grey", ((xa + xb) / 2, (0.14 + top - 0.10) / 2, (zb + zf) / 2),
               (0.017, 0.018, math.hypot(zf - zb - 0.11, top - 0.24) / 2), rot_deg=(math.degrees(math.atan2(top - 0.24, zf - zb - 0.11)), 0, 0))
    # The apron (black steel frame under the top) and the butcher-block top in three boards with joins.
    m.box("paint_black", (-W, top - 0.075, zb), (W, top - 0.040, zf + 0.02), bevel=0.003)
    for k, (xa, xb) in enumerate(((-W, -0.402), (-0.398, 0.398), (0.402, W))):
        m.box("wood_top", (xa, top - 0.040, zb), (xb, top, zf + 0.02), bevel=0.003)
    # Three rolling cabinets under it: wide (2 columns), narrow, wide (2 columns).
    ytop = top - 0.08
    drawer_unit(m, -1.12, -0.46, zb + 0.06, zf - 0.02, ytop, [(0.62, [0.06, 0.06, 0.06, 0.24]), (0.38, [0.06, 0.06, 0.06, 0.24])])
    drawer_unit(m, -0.44, 0.0, zb + 0.06, zf - 0.02, ytop, [(1.0, [0.055, 0.055, 0.055, 0.055, 0.09, 0.11])])
    drawer_unit(m, 0.02, 1.12, zb + 0.06, zf - 0.02, ytop, [(0.5, [0.06, 0.06, 0.06, 0.24]), (0.5, [0.06, 0.06, 0.06, 0.24])])
    # The pegboard back: five panels in a frame from the top up to the cabinets, hooks in the open parts.
    pz0, pz1 = zb + 0.002, zb + 0.014
    m.box("steel_dark", (-W, top + 0.002, zb), (W, 1.86, zb + 0.002))
    for k in range(5):
        xa = -W + 0.01 + k * (2 * W - 0.02) / 5
        xb = xa + (2 * W - 0.02) / 5 - 0.008
        m.box("paint_grey", (xa, top + 0.006, pz0), (xb, 1.855, pz1), bevel=0.002)
        for y in np.arange(top + 0.04, 1.84, 0.05):
            for x in np.arange(xa + 0.025, xb - 0.02, 0.05):
                pass   # the holes are the scanned pattern's; nothing to add per hole
        for (y, n) in ((1.70, 4), (1.78, 3)):
            for j in range(n):
                x = xa + 0.06 + j * (xb - xa - 0.12) / max(1, n - 1)
                m.tube("chrome", [(x, y, pz1), (x, y, pz1 + 0.05), (x, y + 0.015, pz1 + 0.06)], 0.0025, segs=6)
    # The wall cabinets over it: an open box (left) and one with a flip-up door and a tray (right).
    cy0, cy1, cz1 = 1.86, 2.30, zb + 0.32
    for (xa, xb, door) in ((-W, -0.02, False), (0.02, W, True)):
        m.box("paint_black", (xa + 0.006, cy0, zb + 0.006), (xb - 0.006, cy0 + 0.02, cz1 - 0.003), bevel=0.003)  # bottom
        m.box("paint_black", (xa + 0.006, cy1 - 0.02, zb + 0.006), (xb - 0.006, cy1, cz1 - 0.003), bevel=0.003)  # top
        m.box("paint_black", (xa, cy0 - 0.004, zb + 0.004), (xa + 0.02, cy1 + 0.004, cz1), bevel=0.003)          # ends
        m.box("paint_black", (xb - 0.02, cy0 - 0.004, zb + 0.004), (xb, cy1 + 0.004, cz1), bevel=0.003)
        m.box("paint_black", (xa + 0.01, cy0 + 0.01, zb), (xb - 0.01, cy1 - 0.01, zb + 0.012))                    # back
        if door:
            m.box("paint_black", (xa + 0.024, cy0 + 0.10, cz1 - 0.012), (xb - 0.024, cy1 - 0.024, cz1 + 0.004), bevel=0.003)
            m.box("paint_black", (xa + 0.024, cy0 + 0.024, cz1 - 0.05), (xb - 0.024, cy0 + 0.09, cz1 - 0.012), bevel=0.003)
            m.box("chrome", (xa + 0.2, cy0 + 0.11, cz1 + 0.004), (xb - 0.2, cy0 + 0.12, cz1 + 0.016), bevel=0.003)
            for x in (xa + 0.2, xb - 0.2):
                m.box("chrome", (x - 0.03, cy1 - 0.03, cz1 + 0.004), (x + 0.03, cy1 - 0.024, cz1 + 0.010))
        else:
            m.box("paint_black", (xa + 0.02, (cy0 + cy1) / 2 - 0.008, zb + 0.012), (xb - 0.02, (cy0 + cy1) / 2 + 0.008, cz1 - 0.02))
    m.point("TopY", (0, top, 0))
    return m


# ------------------------------------------------------------------------------------------------------------
def battery_charger():
    """The workshop battery charger (the person's pictures, 7 Dec: a worn orange steel case, black rubber
    front and back bezels with chamfered corners, an analogue ammeter, a fuse, a 12/24 V switch, a round fuse
    holder and a MIN/MAX switch along the top of its front, side louvres, a strap handle on top, rubber
    feet). Its points stay where Charger/DIBatteryCharger.cpp has them (cm, x across, y out of its front,
    z up there; here prop frame y up, z front): the main switch (0, 7.5 up, 14.0 out), the meter's face
    (0, 16.5 up, 13.45 out: the game draws the charge on it), the lead glands (+-13, 3.5 up, 14.5 out), the
    clamp hooks (+-19.5, 10.5 up, 0). 0.38 x 0.275 x 0.29 m; stands on the bench, its front +z."""
    m = Model("battery_charger")
    O = "paint_orange"
    # The orange case: a U of steel over the top and down the sides, its bottom pan, louvres each side.
    m.box(O, (-0.168, 0.014, -0.105), (0.168, 0.226, 0.105), bevel=0.012, segs=3)
    m.box("steel_dark", (-0.165, 0.010, -0.11), (0.165, 0.02, 0.11), bevel=0.003)
    for s in (-1, 1):
        for row in (0, 1):
            for k in range(7):
                z = -0.06 + k * 0.02
                y = 0.06 + row * 0.07
                xa, xb = sorted((s * 0.1675, s * 0.171))
                m.box("steel_dark", (xa, y, z - 0.003), (xb, y + 0.05, z + 0.003), bevel=0.001)
        for y in (0.05, 0.19):
            m.cyl("steel", (s * 0.168, y, 0.085), (s * 0.171, y, 0.085), 0.004, segs=8)
    # The front and back bezels: black rubber, chamfered corners, standing proud of the case.
    bez = [(-0.18, 0.004), (0.18, 0.004), (0.19, 0.03), (0.19, 0.20), (0.17, 0.236), (-0.17, 0.236), (-0.19, 0.20), (-0.19, 0.03)]
    m.prism("rubber", bez, "z", 0.100, 0.132, bevel=0.006, segs=2)
    m.prism("rubber", bez, "z", -0.130, -0.100, bevel=0.006, segs=2)
    # The front's top panel (a recessed strip) and its controls.
    m.box("plastic_black", (-0.165, 0.130, 0.1318), (0.165, 0.205, 0.1332), bevel=0.0004)
    m.box("tv_frame", (-0.045, 0.14, 0.1325), (0.045, 0.196, 0.1338), bevel=0.002)                # meter bezel
    m.box("label_white", (-0.039, 0.145, 0.1336), (0.039, 0.190, 0.1340))                          # meter face
    m.box("glass", (-0.039, 0.145, 0.1349), (0.039, 0.190, 0.1352))                                # its glass
    m.obox("ink_black", (0.008, 0.160, 0.1344), (0.0008, 0.016, 0.0001), rot_deg=(0, 0, -30))     # needle
    m.box("plastic_black", (-0.090, 0.150, 0.132), (-0.072, 0.186, 0.140), bevel=0.002)            # fuse holder
    m.box("plastic_blue" if False else "can_blue", (-0.085, 0.158, 0.140), (-0.077, 0.178, 0.143), bevel=0.001)
    m.box("plastic_black", (0.062, 0.150, 0.132), (0.092, 0.186, 0.138), bevel=0.002)              # 12/24 V switch
    m.box("plastic_grey", (0.066, 0.154, 0.138), (0.088, 0.182, 0.142), bevel=0.002)
    m.cyl("plastic_black", (-0.135, 0.168, 0.132), (-0.135, 0.168, 0.145), 0.011, segs=16, bevel=0.002)   # fuse cap
    m.box("plastic_black", (0.122, 0.148, 0.132), (0.150, 0.190, 0.137), bevel=0.002)              # MIN/MAX
    m.obox("plastic_white", (0.136, 0.172, 0.140), (0.009, 0.012, 0.004), rot_deg=(15, 0, 0), bevel=0.002)
    # The lower panel: the main rocker switch in the middle, labels either side, the glands at the corners.
    m.box("plastic_black", (-0.026, 0.050, 0.1318), (0.026, 0.100, 0.137), bevel=0.002)
    m.obox("plastic_red", (0.0, 0.075, 0.140), (0.018, 0.020, 0.004), rot_deg=(12, 0, 0), bevel=0.002)
    m.box("label_white", (-0.16, 0.035, 0.1318), (-0.04, 0.115, 0.1322))
    m.box("label_yellow", (0.04, 0.035, 0.1318), (0.16, 0.115, 0.1322))
    for s in (-1, 1):
        m.lathe("rubber", (s * 0.13, 0.035, 0.130), (s * 0.13, 0.035, 0.150),
                [(0, 0.013), (0.4, 0.012), (1.0, 0.007), (1.0, 0.0)], segs=14)
        # The clamp hooks on its sides (a steel J).
        m.tube("steel", [(s * 0.186, 0.12, -0.03), (s * 0.2, 0.12, -0.03), (s * 0.2, 0.12, 0.03), (s * 0.186, 0.12, 0.03)],
               0.004, segs=8)
        m.tube("steel", [(s * 0.2, 0.12, 0.0), (s * 0.2, 0.1, 0.0), (s * 0.196, 0.094, 0.0)], 0.004, segs=8)
    # The strap handle over the top, its two brackets; rubber feet.
    for x in (-0.11, 0.11):
        m.box("steel", (x - 0.012, 0.226, -0.016), (x + 0.012, 0.234, 0.016), bevel=0.002)
    m.tube("plastic_black", [(-0.11, 0.232, 0.0), (-0.09, 0.268, 0.0), (0.09, 0.268, 0.0), (0.11, 0.232, 0.0)], 0.006,
           segs=10, round_corners=0.02)
    for x in (-0.14, 0.14):
        for z in (-0.08, 0.08):
            m.cyl("rubber", (x, 0.0, z), (x, 0.011, z), 0.016, segs=14, bevel=0.003)
    m.box("label_white", (-0.06, 0.08, -0.1325), (0.06, 0.15, -0.1302))                             # rating plate
    m.cyl("rubber", (0.12, 0.05, -0.13), (0.12, 0.05, -0.145), 0.011, segs=12)                     # mains gland
    m.point("Switch", (0, 0.075, 0.14))
    m.point("Display", (0, 0.165, 0.1345))
    m.point("LeadL", (0.13, 0.035, 0.145))
    m.point("LeadR", (-0.13, 0.035, 0.145))
    m.point("HookL", (0.195, 0.105, 0))
    m.point("HookR", (-0.195, 0.105, 0))
    return m


# ------------------------------------------------------------------------------------------------------------
def trolley_jack():
    """The heavy lift jack (the person's pictures, 7 Dec: a low-profile trolley jack): teal side frames
    bolted to a rear crossmember, an orange lift arm on its links, a grey rubber saddle with rings, the pump
    block and ram, the socket the two-piece handle sits in (a chrome joint and a rubber grip), front steel
    rollers and rear swivel castors, hex bolts at every pivot. Weathered by the shed's scanned paints.
    0.342 m wide, 1.01 m long, 1.18 m tall with its handle up. Its front (+z) is the saddle's end."""
    m = Model("trolley_jack")
    T, A = "ferry_teal", "paint_orange"
    zr, zf = -0.47, 0.50
    # The side frames: profiled plates, low at the front, rising to the pump end.
    prof = [(0.03, zf - 0.02), (0.075, zf - 0.04), (0.085, 0.10), (0.15, -0.20), (0.205, -0.30), (0.205, zr + 0.06),
            (0.17, zr), (0.06, zr), (0.06, -0.30), (0.03, -0.20)]
    for s in (-1, 1):
        xa, xb = sorted((s * 0.135, s * 0.143))
        m.prism(T, prof, "x", xa, xb, bevel=0.003)
        for (y, z) in ((0.06, 0.40), (0.10, -0.05), (0.13, -0.28), (0.17, -0.38)):
            m.bolt("steel", (s * 0.143, y, z), (s, 0, 0), r=0.009)
        # Front rollers outside the frames.
        m.lathe("steel_dark", (s * 0.146, 0.04, zf - 0.04), (s * 0.170, 0.04, zf - 0.04),
                [(0, 0), (0, 0.032), (0.1, 0.039), (0.9, 0.039), (1, 0.032), (1, 0)], segs=24)
        m.cyl("steel", (s * 0.170, 0.04, zf - 0.04), (s * 0.176, 0.04, zf - 0.04), 0.012, segs=6, bevel=0.001)
        # The rear crossmember's ends turned out as castor plates.
        xa, xb = sorted((s * 0.12, s * 0.171))
        m.box(T, (xa, 0.10, zr + 0.005), (xb, 0.11, zr + 0.065), bevel=0.002)
        castor(m, s * 0.148, zr + 0.035, 0.10, r=0.03, w=0.02, body="steel", tyre="rubber", hub="steel_dark")
    m.cyl("steel", (-0.146, 0.04, zf - 0.04), (0.146, 0.04, zf - 0.04), 0.011, segs=12)                 # front axle
    m.box(T, (-0.135, 0.11, zr + 0.005), (0.135, 0.205, zr + 0.02), bevel=0.003)                     # rear plate
    m.box(T, (-0.135, 0.06, -0.33), (0.135, 0.07, zr + 0.02), bevel=0.002)                           # floor pan
    # The lift arm: two orange side bars, a top plate, the saddle's cup at the front.
    for s in (-1, 1):
        xa, xb = sorted((s * 0.084, s * 0.094))
        m.prism(A, [(0.08, -0.12), (0.12, -0.12), (0.105, 0.36), (0.065, 0.36)], "x", xa, xb, bevel=0.002)
        m.bolt("steel", (s * 0.094, 0.10, -0.10), (s, 0, 0), r=0.008)
    m.box(A, (-0.095, 0.105, 0.12), (0.095, 0.118, 0.34), bevel=0.003)
    m.box(A, (-0.095, 0.11, -0.05), (0.095, 0.122, 0.02), bevel=0.003)
    m.tube("steel", [(-0.135, 0.09, -0.10), (0.135, 0.09, -0.10)], 0.012, segs=12)                  # arm pivot
    m.tube("steel", [(-0.10, 0.08, 0.30), (-0.135, 0.06, 0.38)], 0.008, segs=8)                    # saddle link
    m.tube("steel", [(0.10, 0.08, 0.30), (0.135, 0.06, 0.38)], 0.008, segs=8)
    m.cyl(A, (0, 0.10, 0.37), (0, 0.13, 0.37), 0.075, segs=32, bevel=0.004)
    m.lathe("plastic_grey", (0, 0.13, 0.37), (0, 0.155, 0.37),
            [(0, 0), (0, 0.068), (0.5, 0.07), (0.85, 0.068), (1.0, 0.062), (1.0, 0.0)], segs=36)
    for r in (0.045, 0.025):
        m.lathe("rubber", (0, 0.1548, 0.37), (0, 0.1568, 0.37), [(0, r - 0.003), (0.5, r - 0.0045), (1, r - 0.003)], segs=32)
        m.lathe("rubber", (0, 0.1548, 0.37), (0, 0.1568, 0.37), [(0, r + 0.003), (0.5, r + 0.0045), (1, r + 0.003)], segs=32)
    # The ram (chrome) from the pump block up to the arm, the pump block, and the release valve.
    m.box("cast_iron", (-0.07, 0.07, -0.42), (0.07, 0.16, -0.30), bevel=0.01)
    m.lathe("chrome", (0, 0.11, -0.30), (0, 0.115, -0.02), [(0, 0.032), (0.1, 0.032), (0.12, 0.024), (1.0, 0.024), (1.0, 0.0)], segs=20)
    m.cyl("steel_dark", (0, 0.11, -0.31), (0, 0.11, -0.17), 0.042, segs=24, bevel=0.004)
    m.cyl("steel", (0.07, 0.10, -0.38), (0.10, 0.10, -0.38), 0.008, segs=10, bevel=0.001)
    # The handle socket (a yoke on the pump) and the two-piece handle, up and leaning back.
    m.box("steel_dark", (-0.045, 0.16, -0.43), (0.045, 0.21, -0.36), bevel=0.006)
    for s in (-1, 1):
        m.box("steel_dark", (s * 0.045 - 0.006, 0.17, -0.44), (s * 0.045 + 0.006, 0.25, -0.38), bevel=0.003)
    m.cyl("steel", (-0.055, 0.225, -0.41), (0.055, 0.225, -0.41), 0.007, segs=8)
    hb = np.array((0, 0.21, -0.41))
    ht = np.array((0, 1.18, -0.62))
    d = (ht - hb) / np.linalg.norm(ht - hb)
    m.cyl("steel_dark", hb, hb + d * 0.13, 0.026, segs=20, bevel=0.003)                            # socket tube
    m.cyl(T, hb + d * 0.12, hb + d * 0.52, 0.0165, segs=18)
    m.lathe("chrome", hb + d * 0.50, hb + d * 0.55, [(0, 0.0175), (0.2, 0.019), (0.8, 0.019), (1.0, 0.0175)], segs=18)
    m.cyl(T, hb + d * 0.54, ht - d * 0.20, 0.0155, segs=18)
    m.lathe("rubber", ht - d * 0.21, ht, [(0, 0.017), (0.05, 0.021), (0.95, 0.021), (1.0, 0.016), (1.0, 0.0)], segs=20)
    m.point("Saddle", (0, 0.157, 0.37))
    m.point("HandleTop", tuple(ht))
    return m


# ------------------------------------------------------------------------------------------------------------
def air_compressor():
    """The air compressor (the person's pictures, 7 Dec): a worn blue horizontal tank on two wheels at one
    end and rubber feet at the other, a tubular steel handle with a knurled grip rising from the feet end and
    a carry handle on the wheel end; on its saddle plate a finned pump head and a black motor shroud with
    vents, the pressure switch box with its red knob (the on/off switch), two gauges, two quick couplers (the
    impact wrench's hose goes on one) and the brass delivery pipe. Points: Switch, CouplerA, CouplerB, Plug
    (where its mains lead leaves). About 0.86 x 0.42 x 0.98 m; its front (+z) is the gauges' side."""
    m = Model("air_compressor")
    Bl = "drum_blue"
    ax, ay, r, L = 0.0, 0.25, 0.16, 0.74
    # The tank: a cylinder with dished ends and weld seams.
    m.lathe(Bl, (-L / 2, ay, 0), (L / 2, ay, 0),
            [(0, 0), (0.005, 0.06), (0.02, 0.11), (0.045, 0.145), (0.08, r), (0.92, r), (0.955, 0.145), (0.98, 0.11),
             (0.995, 0.06), (1, 0)], segs=48)
    for x in (-L / 2 + 0.06, L / 2 - 0.06):
        m.lathe(Bl, (x - 0.004, ay, 0), (x + 0.004, ay, 0), [(0, r + 0.001), (0.5, r + 0.004), (1, r + 0.001)], segs=48)
    m.cyl("brass", (0.0, ay - r - 0.01, 0), (0.0, ay - r + 0.005, 0), 0.008, segs=10)                # drain cock
    # Wheels at +x on stub brackets; rubber feet on a bent bar at -x.
    wx = L / 2 - 0.10
    for s in (-1, 1):
        m.obox(Bl, (wx, 0.12, s * 0.13), (0.03, 0.06, 0.006), rot_deg=(s * 25, 0, 0), bevel=0.002)
        m.lathe("rubber", (wx, 0.085, s * 0.165), (wx, 0.085, s * 0.205),
                [(0, 0), (0, 0.06), (0.1, 0.078), (0.3, 0.085), (0.7, 0.085), (0.9, 0.078), (1, 0.06), (1, 0)], segs=32)
        m.cyl("plastic_black", (wx, 0.085, s * 0.204), (wx, 0.085, s * 0.208), 0.045, segs=20, bevel=0.002)
        m.cyl("steel", (wx, 0.085, s * 0.208), (wx, 0.085, s * 0.214), 0.01, segs=6)
        fx = -L / 2 + 0.12
        m.tube(Bl, [(fx, ay - r + 0.02, s * 0.06), (fx, 0.05, s * 0.13), (fx, 0.03, s * 0.15)], 0.011, segs=10)
        m.lathe("rubber", (fx, 0.0, s * 0.15), (fx, 0.04, s * 0.15), [(0, 0.026), (0.7, 0.022), (1, 0.016), (1, 0)], segs=16)
    m.cyl("steel", (wx, 0.085, -0.21), (wx, 0.085, 0.21), 0.01, segs=10)
    # The handle: a tubular U rising from the feet end, with a knurled grip; a carry handle at the wheel end.
    hx0, hx1, hz = -L / 2 + 0.05, -L / 2 - 0.10, 0.15
    for s in (-1, 1):
        m.tube("steel_dark", [(hx0 + 0.12, ay + r - 0.02, s * hz), (hx0, ay + r + 0.02, s * hz), (hx1, 0.98, s * hz)], 0.012, segs=12,
               round_corners=0.05)
    m.tube("steel_dark", [(hx1, 0.98, -hz), (hx1, 0.98, hz)], 0.012, segs=12)
    m.lathe("rubber", (hx1, 0.98, -0.09), (hx1, 0.98, 0.09), [(0, 0.014), (0.05, 0.018), (0.95, 0.018), (1, 0.014)], segs=16)
    m.tube(Bl, [(L / 2 - 0.02, ay + 0.06, -0.05), (L / 2 + 0.03, ay + 0.06, -0.05), (L / 2 + 0.03, ay + 0.06, 0.05),
                (L / 2 - 0.02, ay + 0.06, 0.05)], 0.008, segs=8, round_corners=0.015)
    # The saddle plate on top and the pump: a crankcase, the finned head, the motor under its black shroud.
    top = ay + r
    m.box(Bl, (-0.12, top - 0.02, -0.11), (0.22, top + 0.008, 0.11), bevel=0.003)
    for x in (-0.10, 0.20):
        for z in (-0.09, 0.09):
            m.bolt("steel", (x, top + 0.008, z), (0, 1, 0), r=0.006)
    m.box("aluminium", (-0.10, top + 0.008, -0.07), (0.04, top + 0.10, 0.07), bevel=0.012)            # crankcase
    m.cyl("aluminium", (-0.03, top + 0.10, 0), (-0.03, top + 0.15, 0), 0.045, segs=24)                 # barrel
    for k in range(6):
        y = top + 0.105 + k * 0.008
        m.box("aluminium", (-0.085, y, -0.055), (0.025, y + 0.003, 0.055), bevel=0.001)                # fins
    m.box("cast_iron", (-0.08, top + 0.152, -0.05), (0.02, top + 0.18, 0.05), bevel=0.006)            # head
    for (x, z) in ((-0.07, -0.04), (-0.07, 0.04), (0.01, -0.04), (0.01, 0.04)):
        m.bolt("steel", (x, top + 0.18, z), (0, 1, 0), r=0.005, h=0.005)
    m.box("plastic_black", (0.04, top + 0.008, -0.09), (0.22, top + 0.19, 0.09), bevel=0.03, segs=3)   # motor shroud
    for k in range(5):
        y = top + 0.05 + k * 0.025
        m.box("steel_dark", (0.07, y, 0.0895), (0.19, y + 0.01, 0.092), bevel=0.002)                    # vents
        m.box("steel_dark", (0.07, y, -0.092), (0.19, y + 0.01, -0.0895), bevel=0.002)
    m.box("label_yellow", (0.16, top + 0.06, 0.0915), (0.205, top + 0.12, 0.0925))
    # The pressure switch box (red knob), the regulator, two gauges, the couplers, the brass pipe.
    m.box("plastic_black", (-0.24, top - 0.005, -0.05), (-0.15, top + 0.09, 0.05), bevel=0.01)
    m.lathe("plastic_red", (-0.195, top + 0.09, 0), (-0.195, top + 0.125, 0),
            [(0, 0.022), (0.2, 0.022), (0.3, 0.02), (1.0, 0.018), (1.0, 0.0)], segs=16)
    m.box("brass", (-0.20, top + 0.0, 0.05), (-0.16, top + 0.05, 0.09), bevel=0.004)                   # manifold
    for (x, y) in ((-0.21, top + 0.07), (-0.15, top + 0.07)):
        m.cyl("brass", (x, top + 0.03, 0.07), (x, y, 0.07), 0.006, segs=8)
    for (x, y) in ((-0.23, top + 0.10), (-0.13, top + 0.10)):
        m.lathe("chrome", (x, y, 0.07), (x, y, 0.10), [(0, 0), (0, 0.03), (0.6, 0.032), (1.0, 0.03), (1.0, 0.0)], segs=24)
        m.cyl("label_white", (x, y, 0.1), (x, y, 0.1004), 0.026, segs=24)
        m.obox("ink_black", (x + 0.006, y + 0.004, 0.1006), (0.0012, 0.018, 0.0002), rot_deg=(0, 0, -40))
        m.cyl("brass", (x, y - 0.035, 0.07), (x, y - 0.035, 0.085), 0.006, segs=8)
    m.cyl("plastic_black", (-0.18, top + 0.055, 0.09), (-0.18, top + 0.055, 0.12), 0.012, segs=14)   # regulator knob
    for (k, x) in enumerate((-0.215, -0.145)):
        m.cyl("brass", (x, top + 0.025, 0.09), (x, top + 0.025, 0.12), 0.011, segs=6, bevel=0.001)
        m.lathe("brass", (x, top + 0.025, 0.12), (x, top + 0.025, 0.15),
                [(0, 0.013), (0.3, 0.013), (0.35, 0.011), (1.0, 0.011), (1.0, 0.0)], segs=16)
        m.point("Coupler" + "AB"[k], (x, top + 0.025, 0.15))
    m.tube("brass", [(-0.03, top + 0.16, 0.05), (-0.03, top + 0.16, 0.10), (-0.10, top + 0.10, 0.10),
                     (-0.14, top + 0.02, 0.09), (-0.16, top - 0.005, 0.07)], 0.006, segs=8, round_corners=0.03)
    m.cyl("rubber", (0.20, top + 0.03, -0.09), (0.20, top + 0.03, -0.11), 0.009, segs=10)              # mains gland
    m.point("Switch", (-0.195, top + 0.125, 0))
    m.point("Plug", (0.20, top + 0.03, -0.11))
    m.point("Handle", (hx1, 0.98, 0))
    return m


# ------------------------------------------------------------------------------------------------------------
def impact_wrench():
    """The air impact wrench (the person's pictures, 7 Dec): a pistol-grip gun with a black rubber body, a
    satin aluminium hammer case at the front, green trim bands, a green power dial on its back with four
    dots, a forward/reverse rocker over the trigger, a textured grip, a 1/2 inch square drive, and the air
    inlet coupler at the grip's base (point Inlet: the compressor's hose goes on there). Origin at the grip
    (where the hand holds it), its drive pointing +z, up +y; 0.20 long, 0.19 tall."""
    m = Model("impact_wrench")
    G = "can_green"
    # The motor housing along z: rubber body, aluminium hammer case, the anvil and square drive.
    by = 0.07
    m.lathe("rubber", (0, by, -0.075), (0, by, 0.03),
            [(0, 0), (0.0, 0.026), (0.08, 0.031), (0.3, 0.034), (1.0, 0.034), (1.0, 0.0)], segs=32)
    m.lathe(G, (0, by, -0.078), (0, by, -0.074), [(0, 0.024), (0.5, 0.0255), (1, 0.025)], segs=32)
    m.lathe("aluminium", (0, by, 0.03), (0, by, 0.095),
            [(0, 0), (0, 0.036), (0.15, 0.037), (0.7, 0.032), (1.0, 0.024), (1.0, 0.0)], segs=32)
    m.lathe(G, (0, by, 0.028), (0, by, 0.036), [(0, 0.0355), (0.5, 0.0375), (1, 0.0365)], segs=32)
    for k in range(4):
        a = k * math.pi / 2 + math.pi / 4
        m.bolt("steel", (0.03 * math.cos(a), by + 0.03 * math.sin(a), 0.095), (0, 0, 1), r=0.003, h=0.003)
    m.cyl("steel", (0, by, 0.095), (0, by, 0.11), 0.012, segs=16, bevel=0.002)
    m.box("steel_dark", (-0.0064, by - 0.0064, 0.11), (0.0064, by + 0.0064, 0.126), bevel=0.001)
    # The power dial on the back, its four dots.
    m.lathe(G, (0, by, -0.082), (0, by, -0.076), [(0, 0.02), (0.5, 0.022), (1, 0.022)], segs=24)
    m.box(G, (-0.003, by - 0.016, -0.086), (0.003, by + 0.016, -0.080), bevel=0.001)
    for k in range(4):
        a = math.radians(40 + k * 30)
        m.cyl("label_white", (0.027 * math.cos(a), by + 0.027 * math.sin(a), -0.0756),
              (0.027 * math.cos(a), by + 0.027 * math.sin(a), -0.0752), 0.0025, segs=8)
    # The grip: down and slightly back from under the housing, textured bands, the green base band.
    g0, g1 = np.array((0, by - 0.02, -0.03)), np.array((0, -0.075, -0.055))
    m.lathe("rubber", g0, g1, [(0, 0.022), (0.2, 0.021), (0.5, 0.019), (0.85, 0.021), (1.0, 0.022)], segs=20)
    gd = (g1 - g0) / np.linalg.norm(g1 - g0)
    for k in range(5):
        c = g0 + gd * (0.03 + k * 0.022)
        m.lathe("plastic_black", c, c + gd * 0.008, [(0, 0.0205), (0.5, 0.0222), (1, 0.0205)], segs=20)
    m.lathe(G, g1 - gd * 0.006, g1 + gd * 0.004, [(0, 0.023), (0.5, 0.025), (1, 0.024)], segs=20)
    # The trigger and the forward/reverse rocker over it.
    m.obox("plastic_black", (0, by - 0.045, -0.005), (0.007, 0.016, 0.006), rot_deg=(-12, 0, 0), bevel=0.003)
    m.obox(G, (0, by - 0.024, -0.012), (0.016, 0.004, 0.006), bevel=0.002)
    # The air inlet at the grip's base: a swivel and a quick-coupler nipple.
    m.cyl("steel", g1 + gd * 0.004, g1 + gd * 0.018, 0.009, segs=6, bevel=0.001)
    m.lathe("brass", g1 + gd * 0.018, g1 + gd * 0.040, [(0, 0.007), (0.4, 0.007), (0.5, 0.0085), (0.7, 0.0085), (0.75, 0.006), (1, 0.006)], segs=16)
    m.point("Grip", (0, 0, 0))
    m.point("Drive", (0, by, 0.126))
    m.point("Inlet", tuple(g1 + gd * 0.040))
    return m


# ------------------------------------------------------------------------------------------------------------
def washer_tank(m):
    """The parts washer's body (the person's pictures, 7 Dec): a worn red steel tank on four riveted angle
    legs with a lower shelf and rubber feet, solvent in it, a parts tray hung across its top, the braided
    nozzle hose, and the black pump box with its switch and filter on its left end."""
    R = "paint_red"
    x0, x1, zb, zf, yb, yt = -0.42, 0.42, -0.26, 0.26, 0.62, 0.92
    t = 0.012
    # The tank's walls and floor (open top) with a rolled rim.
    m.box(R, (x0 + 0.002, yb + 0.002, zb + 0.002), (x1 - 0.002, yb + t, zf - 0.002), bevel=0.003)
    m.box(R, (x0, yb, zb), (x1, yt, zb + t), bevel=0.004)
    m.box(R, (x0, yb, zf - t), (x1, yt, zf), bevel=0.004)
    m.box(R, (x0, yb, zb + t), (x0 + t, yt, zf - t), bevel=0.003)
    m.box(R, (x1 - t, yb, zb + t), (x1, yt, zf - t), bevel=0.003)
    m.box(R, (x0 - 0.008, yt - 0.02, zf - 0.004), (x1 + 0.008, yt + 0.004, zf + 0.012), bevel=0.005)
    m.box(R, (x0 - 0.008, yt - 0.02, zb - 0.012), (x1 + 0.008, yt + 0.004, zb + 0.004), bevel=0.005)
    m.box(R, (x0 - 0.012, yt - 0.024, zb - 0.008), (x0 + 0.004, yt + 0.0045, zf + 0.008), bevel=0.005)
    m.box(R, (x1 - 0.004, yt - 0.024, zb - 0.008), (x1 + 0.012, yt + 0.0045, zf + 0.008), bevel=0.005)
    m.box("solvent", (x0 + t, 0.74, zb + t), (x1 - t, 0.745, zf - t))
    # Legs: steel angles up the tank's corners outside its ends, two rivets into the tank each, the lower
    # shelf between them, rubber feet.
    for sx in (-1, 1):
        for sz in (-1, 1):
            xa, xb = sorted((sx * 0.421, sx * 0.455))
            za, zz = sorted((sz * 0.205, sz * 0.245))
            m.box(R, (xa, 0.03, za), (xb, yb + 0.2, zz), bevel=0.003)
            for y in (yb + 0.06, yb + 0.15):
                m.rivet("steel", (sx * 0.455, y, sz * 0.225), (sx, 0, 0), r=0.006)
            m.lathe("rubber", (sx * 0.438, 0.0, sz * 0.225), (sx * 0.438, 0.032, sz * 0.225),
                    [(0, 0.026), (0.6, 0.024), (1, 0.019), (1, 0)], segs=16)
    m.box(R, (-0.42, 0.20, -0.245), (0.42, 0.212, 0.245), bevel=0.003)
    for sz in (-1, 1):
        za, zz = sorted((sz * 0.241, sz * 0.25))
        m.box(R, (-0.419, 0.205, za), (0.419, 0.24, zz), bevel=0.002)
    # The parts tray across the top (galvanised, on two ledges), point Tray at its floor's middle.
    m.box("galvanised", (-0.30, 0.81, -0.21), (0.30, 0.816, 0.21), bevel=0.002)
    for (a, b) in (((-0.30, 0.816, -0.21), (0.30, 0.86, -0.205)), ((-0.30, 0.816, 0.205), (0.30, 0.86, 0.21)),
                   ((-0.30, 0.816, -0.205), (-0.295, 0.86, 0.205)), ((0.295, 0.816, -0.205), (0.30, 0.86, 0.205))):
        m.box("galvanised", a, b, bevel=0.0015)
    for sx in (-1, 1):
        xa, xb = sorted((sx * 0.30, sx * (x1 - t)))
        m.box("galvanised", (xa, 0.85, -0.03), (xb, 0.856, 0.03), bevel=0.001)
    m.point("Tray", (0, 0.816, 0))
    # The pump box on the left end: black box, rocker switch, filter canister, the braided hose to a nozzle.
    m.box("plastic_black", (x0 - 0.13, yb - 0.02, -0.10), (x0 - 0.004, yb + 0.20, 0.10), bevel=0.012)
    m.box("plastic_black", (x0 - 0.10, yb + 0.03, 0.10), (x0 - 0.04, yb + 0.07, 0.112), bevel=0.003)
    m.obox("plastic_red", (x0 - 0.07, yb + 0.05, 0.115), (0.016, 0.009, 0.004), rot_deg=(0, 0, 0), bevel=0.002)
    m.point("Switch", (x0 - 0.07, yb + 0.05, 0.119))
    m.lathe("plastic_grey", (x0 - 0.065, yb - 0.17, -0.05), (x0 - 0.065, yb - 0.02, -0.05),
            [(0, 0), (0, 0.035), (0.1, 0.04), (0.9, 0.04), (1, 0.042), (1, 0.0)], segs=20)
    m.cyl("rubber", (x0 - 0.02, yb + 0.17, 0.0), (x0 - 0.02, yb + 0.25, 0.0), 0.012, segs=10)
    hose = [(x0 - 0.02, yb + 0.25, 0.0), (x0 - 0.02, yt + 0.12, 0.0), (x0 + 0.06, yt + 0.22, 0.02),
            (x0 + 0.20, yt + 0.20, 0.06), (x0 + 0.28, yt + 0.10, 0.08)]
    hose = [np.array(p) for p in hose]
    pts = []
    for k in range(len(hose) - 1):
        for s in np.linspace(0, 1, 5, endpoint=False):
            pts.append(hose[k] * (1 - s) + hose[k + 1] * s)
    pts.append(hose[-1])
    m.tube("steel", pts, 0.011, segs=10, round_corners=0.04)
    for p in pts[1:-1:2]:
        m.lathe("steel_dark", p - np.array((0, 0.004, 0)), p + np.array((0, 0.004, 0)), [(0, 0.012), (0.5, 0.013), (1, 0.012)], segs=10)
    m.lathe("brass", hose[-1], hose[-1] + np.array((0.03, -0.05, 0.01)), [(0, 0.012), (0.5, 0.009), (1, 0.006), (1, 0)], segs=12)
    return m


def washer_lid(m, origin):
    """The washer's lid, hinged along the tank's back top edge: a pressed red panel, a black handle on its
    front edge, the gas strut on its right. Built closed with its hinge line at origin (prop frame)."""
    ox, oy, oz = origin
    R = "paint_red"
    m.box(R, (ox - 0.436, oy, oz), (ox + 0.436, oy + 0.012, oz + 0.54), bevel=0.004)
    m.box(R, (ox - 0.36, oy + 0.008, oz + 0.06), (ox + 0.36, oy + 0.026, oz + 0.47), bevel=0.012, segs=3)
    m.box(R, (ox - 0.430, oy - 0.025, oz + 0.527), (ox + 0.430, oy + 0.004, oz + 0.539), bevel=0.003)
    for sx in (-1, 1):
        xa, xb = sorted((ox + sx * 0.420, ox + sx * 0.430))
        m.box(R, (xa, oy - 0.025, oz + 0.004), (xb, oy + 0.004, oz + 0.527), bevel=0.003)
    m.tube("plastic_black", [(ox - 0.10, oy + 0.012, oz + 0.51), (ox - 0.10, oy + 0.04, oz + 0.53),
                             (ox + 0.10, oy + 0.04, oz + 0.53), (ox + 0.10, oy + 0.012, oz + 0.51)], 0.009, segs=10, round_corners=0.015)
    for x in (-0.30, 0.0, 0.30):
        m.cyl("steel", (ox + x - 0.04, oy + 0.006, oz - 0.004), (ox + x + 0.04, oy + 0.006, oz - 0.004), 0.008, segs=10)   # hinge knuckles
    m.cyl("steel", (ox + 0.40, oy - 0.01, oz + 0.25), (ox + 0.40, oy - 0.04, oz + 0.25), 0.006, segs=8)  # strut's lid end


def parts_washer():
    """The parts washer as it stands in the shed: tank with its lid propped open on its gas strut (the
    tank and the lid also go out on their own, parts_washer_tank and parts_washer_lid, for the next phase's
    opening lid). 0.98 x 0.56 m, 0.92 m to the rim."""
    m = washer_tank(Model("parts_washer"))
    hinge = (0.0, 0.925, -0.27)
    lid = Model("lid")
    washer_lid(lid, (0, 0, 0))
    _place(m, lid, hinge, 78.0)
    # The gas strut from the tank's right end up to the open lid.
    a = np.array((0.40, 0.80, -0.20))
    ang = math.radians(78.0)
    b = np.array((0.40, 0.925 + 0.25 * math.sin(ang) - 0.025 * math.cos(ang), -0.27 + 0.25 * math.cos(ang) + 0.025 * math.sin(ang)))
    d = (b - a) / np.linalg.norm(b - a)
    m.cyl("steel_dark", a, a + d * 0.16, 0.009, segs=12, bevel=0.002)
    m.cyl("chrome", a + d * 0.16, b, 0.0045, segs=10)
    m.point("Hinge", hinge)
    return m


def parts_washer_tank():
    m = washer_tank(Model("parts_washer_tank"))
    m.point("Hinge", (0.0, 0.925, -0.27))
    return m


def parts_washer_lid():
    """The lid alone, its origin on the hinge line, closed: the game turns it about prop x to open it."""
    m = Model("parts_washer_lid")
    washer_lid(m, (0, 0, 0))
    m.point("Handle", (0, 0.04, 0.53))
    return m


def _place(dst, src, at, pitch_deg):
    """Copy a model's pieces into another, turned up about prop x by pitch_deg (its +z towards +y) at at."""
    import bmesh
    from mathutils import Matrix, Vector
    from blender_kit import B
    R = Matrix.Rotation(-math.radians(pitch_deg), 4, 'X')
    for slot, bm in src.bms.items():
        cp = bm.copy()
        bmesh.ops.transform(cp, matrix=R, verts=cp.verts)
        bmesh.ops.translate(cp, vec=B(at), verts=cp.verts)
        dst._merge(slot, cp, smooth=False)


# ------------------------------------------------------------------------------------------------------------
def tyre_changer():
    """The truck tyre changer, the "wheel tool" (the person, 3 Dec: "a bigger more industrial version of the one
    in torque shed"): Torque Shed's car changer is a turntable on a pedestal; a truck's wheel is too big and heavy
    for that, so this one holds the wheel upright on a four-jaw chuck turned by a geared motor, as the heavy
    commercial machines do. A yellow box base on skids, the chuck's housing and shaft at the left, the tool
    carriage running across on its rails with the bead breaker disc and the mount/demount hook, the control
    pendant with its rocker switches on a swing arm, the hydraulic power pack at the back, the inflation line
    and gauge on the right. About 1.6 m wide, 1.3 m tall, 1.2 m deep. Its front (+z) is where you stand; the wheel hangs on the chuck over the low deck.
    Points (cm): Chuck (the wheel's middle when clamped, its axle along x), Clamp, Bead, Turn, Inflate
    (the pendant's switches and the air valve), Tool (the carriage's head at rest)."""
    m = Model("tyre_changer")
    Y, D = "paint_yellow", "steel_dark"
    # The base: a box on two skids with a tread-plate top.
    m.box(D, (-0.80, 0.0, -0.55), (0.80, 0.06, -0.45), bevel=0.004)
    m.box(D, (-0.80, 0.0, 0.40), (0.80, 0.06, 0.50), bevel=0.004)
    m.box(Y, (-0.76, 0.06, -0.52), (0.76, 0.12, 0.47), bevel=0.006)
    m.box("galvanised", (-0.74, 0.12, -0.50), (0.74, 0.128, 0.45), bevel=0.002)
    for x in (-0.6, -0.2, 0.2, 0.6):
        m.box("label_yellow", (x - 0.12, 0.075, 0.471), (x + 0.12, 0.105, 0.475))   # hazard band
        m.box("ink_black", (x - 0.04, 0.075, 0.4752), (x + 0.04, 0.105, 0.4762))
    # The chuck's housing at the left: a tall box with the gear motor on its back, the shaft out along +x.
    m.box(Y, (-0.76, 0.128, -0.30), (-0.42, 1.08, 0.30), bevel=0.02, segs=3)
    m.cyl("cast_iron", (-0.70, 0.95, -0.29), (-0.70, 0.95, -0.46), 0.11, segs=24, bevel=0.01)    # motor
    m.box("cast_iron", (-0.755, 0.80, -0.36), (-0.60, 1.06, -0.285), bevel=0.01)                    # gearbox
    cy, cx = 0.80, -0.42
    m.cyl("steel", (cx, cy, 0), (cx + 0.10, cy, 0), 0.07, segs=32, bevel=0.004)                 # shaft
    m.cyl("cast_iron", (cx + 0.10, cy, 0), (cx + 0.16, cy, 0), 0.26, segs=48, bevel=0.006)      # chuck plate
    m.cyl("steel", (cx + 0.16, cy, 0), (cx + 0.20, cy, 0), 0.05, segs=24, bevel=0.003)          # centre boss
    for k in range(4):
        a = math.radians(45 + 90 * k)
        r0, r1 = 0.08, 0.24
        mid = (cx + 0.18, cy + math.sin(a) * (r0 + r1) / 2, math.cos(a) * (r0 + r1) / 2)
        m.obox("paint_red", mid, (0.03, (r1 - r0) / 2, 0.028), rot_deg=(-math.degrees(a) + 90, 0, 0), bevel=0.004)
        tip = (cx + 0.22, cy + math.sin(a) * r1 * 0.9, math.cos(a) * r1 * 0.9)
        m.obox("steel", tip, (0.025, 0.02, 0.02), rot_deg=(-math.degrees(a) + 90, 0, 0), bevel=0.003)
    m.point("Chuck", (cx + 0.24, cy, 0.0))
    # The tool carriage: two round rails across the back, the carriage block, its arm reaching forward over the
    # wheel with the bead breaker disc and the demount hook.
    for z in (-0.40, -0.28):
        m.cyl("chrome", (-0.40, 1.16, z), (0.74, 1.16, z), 0.028, segs=20)
    m.box(Y, (-0.42, 0.128, -0.46), (-0.36, 1.20, -0.22), bevel=0.01)
    m.box(Y, (0.68, 0.128, -0.46), (0.76, 1.20, -0.22), bevel=0.01)
    tx = 0.30
    m.box(Y, (tx - 0.12, 1.08, -0.46), (tx + 0.12, 1.26, -0.22), bevel=0.015)                  # carriage
    m.box(D, (tx - 0.05, 1.10, -0.22), (tx + 0.05, 1.18, 0.30), bevel=0.01)                     # arm
    m.box(D, (tx - 0.045, 0.86, 0.222), (tx + 0.045, 1.175, 0.295), bevel=0.01)                  # drop
    m.cyl("steel", (tx - 0.05, 0.86, 0.26), (tx - 0.12, 0.86, 0.26), 0.02, segs=12)
    m.lathe("steel", (tx - 0.12, 0.86, 0.26), (tx - 0.16, 0.86, 0.26),
            [(0, 0.02), (0.3, 0.09), (0.7, 0.10), (1.0, 0.04), (1.0, 0.0)], segs=32)             # bead breaker
    m.tube("chrome", [(tx + 0.05, 0.92, 0.26), (tx + 0.10, 0.92, 0.26), (tx + 0.12, 0.80, 0.24), (tx + 0.08, 0.74, 0.22)], 0.014,
           segs=10, round_corners=0.03)                                                             # demount hook
    m.cyl("cast_iron", (tx, 1.26, -0.34), (tx, 1.34, -0.34), 0.05, segs=16)                    # carriage ram
    m.point("Tool", (tx - 0.16, 0.86, 0.26))
    # The hydraulic power pack at the back right, its tank and motor and the hoses up to the carriage.
    m.box("paint_navy", (0.20, 0.128, -0.52), (0.66, 0.72, -0.30), bevel=0.01)
    m.cyl("cast_iron", (0.30, 0.72, -0.41), (0.30, 0.86, -0.41), 0.06, segs=20, bevel=0.004)
    m.tube("rubber", [(0.45, 0.72, -0.36), (0.45, 0.95, -0.36), (0.35, 1.08, -0.38)], 0.012, segs=8, round_corners=0.06)
    m.tube("rubber", [(0.55, 0.72, -0.36), (0.55, 1.00, -0.36), (0.40, 1.10, -0.42)], 0.012, segs=8, round_corners=0.06)
    # The control pendant on its swing arm at the right front: a grey box with four rocker switches.
    m.cyl(D, (0.70, 0.128, 0.36), (0.70, 1.05, 0.36), 0.025, segs=12)
    m.tube(D, [(0.70, 1.05, 0.36), (0.70, 1.10, 0.40), (0.62, 1.10, 0.46)], 0.02, segs=10, round_corners=0.04)
    px, py, pz = 0.55, 1.00, 0.46
    m.box("plastic_grey", (px - 0.10, py - 0.12, pz - 0.04), (px + 0.10, py + 0.12, pz + 0.04), bevel=0.012)
    names = ("Clamp", "Bead", "Turn", "Inflate")
    cols = ("plastic_black", "plastic_red", "plastic_black", "pump_green")
    for k in range(4):
        y = py + 0.075 - k * 0.05
        m.box(cols[k], (px - 0.035, y - 0.015, pz + 0.04), (px + 0.035, y + 0.015, pz + 0.055), bevel=0.004)
        m.box("label_white", (px + 0.045, y - 0.008, pz + 0.0405), (px + 0.085, y + 0.008, pz + 0.0415))
        m.point(names[k], (px, y, pz + 0.055))
    # The inflation line: a gauge and a coiled red hose hung on the right end.
    m.box(D, (0.76, 0.60, 0.10), (0.79, 0.90, 0.30), bevel=0.004)
    m.lathe("chrome", (0.79, 0.82, 0.20), (0.82, 0.82, 0.20), [(0, 0), (0, 0.05), (0.6, 0.052), (1.0, 0.05), (1.0, 0.0)], segs=24)
    m.cyl("label_white", (0.82, 0.82, 0.20), (0.8204, 0.82, 0.20), 0.044, segs=24)
    for k in range(3):
        m.lathe("plastic_red", (0.79 + k * 0.012, 0.66, 0.20), (0.80 + k * 0.012, 0.66, 0.20),
                [(0, 0.06), (0.5, 0.075), (1, 0.06)], segs=20)
    return m


def bike_lean_to():
    """The motorbikes' lean-to against the yard barn's back wall (Docs/Bikes.md; the person, 18 Dec 2026: "parked in
    a lean-to at the back of the shed ... a power washer fixed to its wall"): 6 m along the wall and 2.7 m out, a
    mono-pitch roof of galvanised corrugated sheet on timber rafters, from a ledger bolted to the wall at 2.75 m down
    to a steel beam at 2.15 m on two corner posts (nothing in the bikes' way), a gutter along the low edge, a
    concrete slab the bikes stand on, a tyre rail along the wall, and a wall-mounted electric pressure washer with
    its hose on a reel and the lance in a cradle. Its own frame: origin on the ground at the wall's foot in the middle
    of its length, the wall at z 0, out along +z, along x +-3.0. Points: Bike0..4 (each bike's place on the slab, cm),
    Washer (the lance's nozzle in its cradle)."""
    import bmesh
    import bpy
    from mathutils import Matrix, Vector
    m = Model("bike_lean_to")
    half, out, hi, lo = 3.0, 2.70, 2.75, 2.15
    wood, dark = "crate_wood", "crate_wood_dark"
    # The slab: 10 cm proud of the yard, its edges chamfered.
    m.box("concrete", (-half - 0.10, 0.0, 0.004), (half + 0.10, 0.10, out + 0.05), bevel=0.02)
    # The ledger on the wall and its coach bolts.
    m.box(wood, (-half - 0.05, hi - 0.22, 0.003), (half + 0.05, hi, 0.078), bevel=0.006)
    for x in np.linspace(-half + 0.3, half - 0.3, 9):
        m.bolt("steel_dark", (x, hi - 0.11, 0.078), (0, 0, 1), r=0.009)
    # The posts on galvanised shoes, knee braces up to the steel beam across their heads.
    for x in (-half + 0.06, half - 0.06):
        s = 1 if x < 0 else -1
        m.box("galvanised", (x - 0.06, 0.1001, out - 0.12), (x + 0.06, 0.18, out - 0.001), bevel=0.003)
        m.box(wood, (x - 0.045, 0.18, out - 0.105), (x + 0.045, lo - 0.161, out - 0.015), bevel=0.008)
        m.bolt("steel_dark", (x + s * 0.045, 0.14, out - 0.06), (s, 0, 0), r=0.007)
        m.tube(dark, [(x + s * 0.03, lo - 0.75, out - 0.06), (x + s * 0.55, lo - 0.17, out - 0.06)], 0.03, segs=6)
    m.box("steel_dark", (-half - 0.05, lo - 0.16, out - 0.13), (half + 0.05, lo - 0.005, out + 0.002), bevel=0.004)
    slope = (hi - lo) / out
    # Rafters from the ledger to over the beam; purlins across them for the sheets.
    for x in np.linspace(-half + 0.04, half - 0.04, 9):
        m.tube(wood, [(x, hi - 0.045, 0.09), (x, lo - 0.04 - slope * 0.25, out + 0.25)], 0.035, segs=4)
    for z in (0.7, 1.5, 2.3):
        y = hi - slope * z + 0.002
        m.box(dark, (-half - 0.10, y, z - 0.03), (half + 0.10, y + 0.045, z + 0.03))
    # The sheets: a corrugated (sine) section run down the slope, three lapped sheets, each a little higher.
    # (A real sheet's corrugations: 76 mm apart, 18 mm deep, eight points to each. 0.20.1 had them 0.8 m apart: the
    # person saw a warped roof.)
    width = 2 * half + 0.30
    pitch_c, per = 0.0762, 8
    n = int(round(width / pitch_c)) * per
    wave = [(-width / 2 + width * k / n, 0.009 * math.sin(2 * math.pi * k / per)) for k in range(n + 1)]
    outline = wave + [(x, y + 0.006) for (x, y) in reversed(wave)]
    run = out + 0.45
    drop = slope * run
    L = math.hypot(run, drop)
    pitch = math.atan2(drop, run)
    for k in range(3):
        tmp = Model("sheet")
        tmp.prism("galvanised", outline, "z", k * L / 3 - 0.04, (k + 1) * L / 3 + 0.04)
        bmx = tmp.bm("galvanised")
        # (Turned down about x by the pitch, the high edge on the ledger: prop (x, y, z) is Blender (x, -z, y).)
        bmesh.ops.transform(bmx, matrix=Matrix.Rotation(pitch, 4, "X"), verts=bmx.verts)
        bmesh.ops.translate(bmx, vec=Vector((0.0, -0.02, hi + 0.06 + 0.012 * k)), verts=bmx.verts)
        me = bpy.data.meshes.new("tmp")
        bmx.to_mesh(me)
        m.bm("galvanised").from_mesh(me)
        bpy.data.meshes.remove(me)
    # The gutter along the low edge, its downpipe at the east end.
    gy = lo - drop + slope * out - 0.03
    m.cyl("galvanised", (-half - 0.12, gy, out + 0.47), (half + 0.12, gy, out + 0.47), 0.055, segs=14, bevel=0.004)
    m.tube("galvanised", [(half + 0.08, gy - 0.05, out + 0.47), (half + 0.08, 0.30, out + 0.47), (half + 0.08, 0.14, out + 0.70)],
           0.032, segs=10, round_corners=0.08)
    # A tyre rail along the wall: the front wheels roll up to it.
    m.box("steel_dark", (-half + 0.25, 0.1002, 0.20), (half - 0.25, 0.16, 0.26), bevel=0.006)
    for x in np.linspace(-half + 0.3, half - 0.3, 7):
        m.box("steel_dark", (x - 0.02, 0.1001, 0.006), (x + 0.02, 0.15, 0.199))
    # The pressure washer fixed to the wall at the west end: back plate, red pump body, its switch, the hose reel, the lance's cradle.
    wx = -half + 0.55
    m.box("galvanised", (wx - 0.30, 0.85, 0.003), (wx + 0.30, 1.55, 0.015), bevel=0.003)
    for (bx, by) in ((wx - 0.25, 0.9), (wx + 0.25, 0.9), (wx - 0.25, 1.5), (wx + 0.25, 1.5)):
        m.bolt("steel_dark", (bx, by, 0.015), (0, 0, 1), r=0.006)
    m.box("paint_red", (wx - 0.22, 1.05, 0.0155), (wx + 0.22, 1.45, 0.30), bevel=0.025)
    m.cyl("paint_black", (wx - 0.15, 1.12, 0.299), (wx - 0.15, 1.12, 0.35), 0.035, segs=16, bevel=0.004)
    m.box("plastic_black", (wx - 0.06, 1.30, 0.2995), (wx + 0.06, 1.40, 0.32), bevel=0.004)
    m.cyl("plastic_yellow", (wx + 0.15, 1.36, 0.2995), (wx + 0.15, 1.36, 0.33), 0.025, segs=16, bevel=0.003)
    m.box("galvanised", (wx - 0.12, 0.40, 0.003), (wx + 0.12, 0.84, 0.02))
    m.lathe("plastic_grey", (wx - 0.10, 0.62, 0.20), (wx + 0.10, 0.62, 0.20),
            [(0, 0.0), (0.0, 0.20), (0.08, 0.20), (0.09, 0.07), (0.91, 0.07), (0.92, 0.20), (1.0, 0.20), (1.0, 0.0)], segs=32)
    m.lathe("rubber", (wx - 0.072, 0.62, 0.20), (wx + 0.072, 0.62, 0.20), [(0, 0.0), (0.0, 0.15), (1.0, 0.15), (1.0, 0.0)], segs=32)
    m.cyl("steel_dark", (wx, 0.62, 0.02), (wx, 0.62, 0.10), 0.03, segs=12)
    m.tube("rubber", [(wx + 0.06, 0.76, 0.24), (wx + 0.10, 0.98, 0.26), (wx + 0.10, 1.06, 0.30)], 0.012, segs=8, round_corners=0.05)
    m.box("galvanised", (wx + 0.35, 1.10, 0.003), (wx + 0.45, 1.20, 0.10), bevel=0.004)
    m.tube("steel", [(wx + 0.40, 1.16, 0.07), (wx + 0.40, 0.45, 0.07)], 0.009, segs=8)
    m.box("paint_yellow", (wx + 0.37, 1.21, 0.05), (wx + 0.43, 1.34, 0.09), bevel=0.01)
    m.point("Washer", (wx + 0.40, 0.45, 0.07))
    for k in range(5):
        m.point("Bike%d" % k, (-2.2 + 1.1 * k, 0.10, 1.25))
    return m


# ------------------------------------------------------------------------------------------------------------
MODELS = {
    "creeper": creeper,
    "workbench_drawers": workbench_drawers,
    "battery_charger": battery_charger,
    "trolley_jack": trolley_jack,
    "air_compressor": air_compressor,
    "impact_wrench": impact_wrench,
    "parts_washer": parts_washer,
    "parts_washer_tank": parts_washer_tank,
    "parts_washer_lid": parts_washer_lid,
    "tyre_changer": tyre_changer,
    "bike_lean_to": bike_lean_to,
}


def _where(tris, tol=0.0003):
    """Print where z-fighting pairs are (axis, plane, a point), to fix them."""
    from meshkit import _overlap_area
    a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
    n = np.cross(b - a, c - a)
    ln = np.linalg.norm(n, axis=1)
    ok = ln > 1e-12
    n[ok] /= ln[ok, None]
    seen = set()
    for axis in range(3):
        for sign in (1, -1):
            sel = np.where(ok & (n[:, axis] * sign > 0.999))[0]
            groups = {}
            for k in sel:
                groups.setdefault(int(round(tris[k, 0, axis] / tol)), []).append(k)
            o = [k for k in range(3) if k != axis]
            for key, ks in groups.items():
                for i in range(len(ks)):
                    for j in range(i + 1, len(ks)):
                        if _overlap_area(tris[ks[i]][:, o], tris[ks[j]][:, o]) > 1e-6:
                            c0 = tuple(np.round(tris[ks[i]].mean(0), 3))
                            if (axis, sign, key) not in seen:
                                seen.add((axis, sign, key))
                                print("   fight: axis %s%s at %.4f near %s" % ("+" if sign > 0 else "-", "xyz"[axis], key * tol, c0))


def main():
    only = [a for a in sys.argv[1:] if not a.startswith("--")]
    preview = "--preview" in sys.argv
    pts_path = os.path.join(OUT, "kit_points.json")
    points = json.load(open(pts_path)) if os.path.exists(pts_path) else {}
    bad = 0
    for name, make in MODELS.items():
        if only and name not in only:
            continue
        model = make()
        mesh = model.to_mesh()
        tris = mesh.triangles()
        z = check_coplanar(tris)
        lo, hi = tris.reshape(-1, 3).min(0), tris.reshape(-1, 3).max(0)
        mesh.write_glb(os.path.join(OUT, name + ".glb"), name)
        points[name] = model.points
        print("%-18s %6d triangles, %s to %s m, %d coplanar pairs" % (name, len(tris), np.round(lo, 3), np.round(hi, 3), z))
        if z:
            bad += 1
            if "--debug" in sys.argv:
                _where(tris)
        if preview:
            from kit_preview import render
            render(name, model)
    with open(pts_path, "w") as f:
        json.dump({k: points[k] for k in sorted(points)}, f, indent=1)
        f.write("\n")
    if bad:
        print("blender_kit_models: FAILED (z-fighting)")
        sys.exit(1)
    print("blender_kit_models: PASS")


if __name__ == "__main__":
    main()

"""The Carradale car transporter, made in Blender from a script (kind `cartrailer`; Docs/CarTrailer.md).

A two-axle tilt-bed car transporter for the Scout and the Kintail Wayfarer to tow, to bring a car or a small
truck home when there is no Lomond Carrier: an original design in the manner of the British twin-axle tilt
beds of the late 1970s (sized from the person's reference, a modern 5 m tilt-bed transporter; no real maker's
name or shape). Raw and square: no curved panels.

  * a black ladder chassis on two leaf-sprung beam axles with small 13 in. wheels, an A-frame drawbar with an
    overrun ball coupling and a jockey wheel;
  * a 5 m by 2 m timber-decked bed on steel edge channels, which tilts about a pivot just behind the rear
    axle (the bed's tail goes down to the ground, its front up), pumped up and let down by a hand pump at the
    drawbar; two pull-out skids slide out of its tail to bridge the last gap to the ground;
  * eight lashing rings along the bed's edges, for ratchet straps over a carried truck's wheels;
  * a winch post at the front with a hand winch (worked by its ratchet lever, Fix/DIHandLevers) and a top
    roller the cable runs over;
  * wheel arches under the bed, rear lamp clusters at the bed's tail corners.

It is drawn as the box trailer is (Tools/vehicles/blender/box_trailer.py, whose pieces and writers it uses):
boxes, beams and turned pieces in real metres, separate parts 2 mm apart, box UVs at 1 m a unit, one material
per surface tag, no two faces of different pieces z-fighting. Every part that comes off is its own mesh with
its origin at its pivot. The bed and everything riding on it carry `"bed": true` in vehicle.json: the game
turns them about the bed's pivot as the bed tilts (Workshop/DITeardownComponent, from Data/Sim/Vehicles/
cartrailer.json's `deck`: `tiltPivot`, `crest`).

    python3.11 Tools/vehicles/blender/car_trailer.py      (with `pip install bpy==5.0.1`)
    python3.11 Tools/vehicles/rebuild/blender/cartrailer.py                 (the rebuilt detail)
    python3 Tools/vehicles/rebuild/finish_vehicle.py cartrailer

The design frame is Dead Iron's: x right, y up from the ground, -z forward, origin on the ground midway between
the axles. vehicle.json is in glTF's frame (x left, y up, z forward).
"""
import json
import math
import os
import sys

import bpy  # noqa: F401  (first: box_trailer imports it too)

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import box_trailer as bt  # noqa: E402
from box_trailer import box, beam, turned, rod, hexa, Part, mirror_x, to_gltf, to_blender  # noqa: E402
# (Its valve knob: red plastic, not a lamp: Tools/vehicles/red_lenses.py lights every lamp_red behind the axles.)
bt.TAGS.setdefault("knob_red", ("bakelite", False, (0.42, 0.02, 0.015), 0, 0.35))

ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
KIND = "cartrailer"
NAME = "Carradale car transporter"
OUT = os.path.join(ROOT, "Data", "Vehicles", KIND)

# ---------------------------------------------------------------------------------------------
# The numbers (design frame, metres). Data/Sim/Vehicles/cartrailer.json carries the same wheels, axles,
# hitch, jockey, bed and winch: change both together.

R = 0.285            # tyre radius (165 R13)
TW = 0.165           # tyre width
HT = 0.80            # half track
AXZ = (-0.42, 0.42)  # the tandem axles (front, rear)
BALL = (0.0, 0.50, -3.55)   # the coupling's socket: the sim's trailer.pivot
JOCKEY = (0.24, -3.05)      # the jockey wheel (x, z)

RAIL_X = 0.42        # chassis rails' middle, each side
RAIL_W = 0.06
RAIL_Y = (0.40, 0.52)
CH_Z = (-2.30, 0.74) # chassis rails' front and back

DECK = 0.66          # the bed's top (the sim's deck crest height)
BED_X = 1.00         # the bed's half width over its edge channels
BED_Z = (-2.55, 2.45)
PIVOT_Z = 0.62       # the bed's pivot (the sim's deck tiltPivot)
SKID_X = 0.70        # each skid's middle (the sim's deck rampX), and its width
SKID_W = 0.34
POST_Z = -2.74       # the winch post
CONTROL = (0.40, 0.62, -2.88)  # the hand pump's place (the sim's deck control): its handle is UP, its valve DOWN
GAP = 0.002

LASH_Z = (-2.05, -0.85, 0.75, 1.95)


def side(s):
    return "L" if s < 0 else "R"


def build():
    parts = []
    P = lambda *a, **k: parts.append(Part(*a, **k)) or parts[-1]

    # -- the shell: chassis rails, A-frame, cross members, spring hangers, pivot brackets, wheel arches,
    #    winch post and its roller, the hand pump (stays on) --
    shell = P("shell", "shell", "Chassis, drawbar and winch post (stays on)")
    y0, y1 = RAIL_Y
    for s in (-1, 1):
        x0, x1 = RAIL_X - RAIL_W / 2, RAIL_X + RAIL_W / 2
        lo, hi = mirror_x(s, (x0, y0, CH_Z[0]), (x1, y1, CH_Z[1]))
        shell.add(box("paint_frame", lo, hi))                                     # main rails
        # The A-frame: from each rail's front to the coupling's tongue.
        shell.add(beam("paint_frame", (s * RAIL_X, 0.46, CH_Z[0] + 0.02), (s * 0.06, 0.46, -3.30), 0.07, 0.10, w1=0.06, h1=0.08))
        for az in AXZ:                                                            # spring hangers
            for dz in (-0.30, 0.30):
                lo, hi = mirror_x(s, (RAIL_X - 0.02, 0.372, az + dz - 0.015), (RAIL_X + 0.02, y0 - 0.001, az + dz + 0.015))
                shell.add(box("paint_frame", lo, hi))
        # Pivot brackets: a plate up each rail's tail, holding the bed's pivot tube.
        lo, hi = mirror_x(s, (RAIL_X + RAIL_W / 2 + 0.001, 0.45, PIVOT_Z - 0.07), (RAIL_X + RAIL_W / 2 + 0.013, 0.605, PIVOT_Z + 0.07))
        shell.add(box("paint_frame", lo, hi))
        # Wheel arch: a flat top under the bed's edge, square skirts down front and back (the back one steep, so
        # the bed's tail clears it as it goes down), its inner wall on outriggers from the rail.
        ax0, ax1 = 0.66, 0.92
        lo, hi = mirror_x(s, (ax0, 0.583, -0.80), (ax1, 0.587, PIVOT_Z))
        shell.add(box("paint_frame", lo, hi))
        for (za, ya, zb, yb) in ((-0.80, 0.585, -0.97, 0.43), (PIVOT_Z, 0.585, 0.80, 0.43)):
            xa, xb = (ax0, ax1) if s > 0 else (-ax1, -ax0)
            shell.add(beam("paint_frame", ((xa + xb) / 2, ya, za), ((xa + xb) / 2, yb, zb), ax1 - ax0, 0.004))
        lo, hi = mirror_x(s, (ax0 - 0.004, 0.43, -0.97), (ax0, 0.5828, 0.80))
        shell.add(box("paint_frame", lo, hi))
        for z in (-0.68, 0.0, 0.62):
            lo, hi = mirror_x(s, (x1 + 0.0025, 0.47, z - 0.025), (ax0 - 0.005, 0.51, z + 0.025))
            shell.add(box("paint_frame", lo, hi))
    for zc in (-2.25, -1.35, -0.78, 0.0, 0.70):                                   # cross members
        shell.add(box("paint_frame", (-RAIL_X + RAIL_W / 2 + 0.001, 0.415, zc - 0.03), (RAIL_X - RAIL_W / 2 - 0.001, 0.505, zc + 0.03)))
    # The pivot tube across, through both brackets.
    shell.add(rod("raw_steel", (-RAIL_X - 0.05, 0.56, PIVOT_Z), (RAIL_X + 0.05, 0.56, PIVOT_Z), 0.022, n=16))
    # Front bed rest: a rubber-topped cross beam the bed's front comes down onto.
    shell.add(box("paint_frame", (-0.40, 0.46, -2.18), (0.40, 0.505, -2.12)))
    shell.add(box("rubber", (-0.30, 0.505, -2.175), (0.30, 0.519, -2.125)))
    # The tongue under the coupling.
    shell.add(box("paint_frame", (-0.07, 0.43, -3.36), (0.07, 0.50, -3.22)))
    # Winch post: two square uprights off the A-frame, braced back to the rails, a cap plate and the roller.
    for s in (-1, 1):
        shell.add(box("paint_frame", (s * 0.10 - 0.03, 0.47, POST_Z - 0.03), (s * 0.10 + 0.03, 1.50, POST_Z + 0.03)))
        # (Braced forward to the A-frame, clear of the bed's front as it tilts up.)
        shell.add(beam("paint_frame", (s * 0.10, 1.10, POST_Z - 0.031), (s * 0.12, 0.505, -3.12), 0.035, 0.035))
    shell.add(box("paint_frame", (-0.25, 0.43, POST_Z - 0.04), (0.25, 0.502, POST_Z + 0.04)))   # its cross member in the A-frame
    shell.add(box("paint_frame", (-0.15, 1.501, POST_Z - 0.05), (0.15, 1.515, POST_Z + 0.05)))
    for s in (-1, 1):
        shell.add(box("paint_frame", (s * 0.07 - 0.006, 1.44, POST_Z + 0.031), (s * 0.07 + 0.006, 1.50, POST_Z + 0.11)))
    shell.add(rod("raw_steel", (-0.064, 1.47, POST_Z + 0.08), (0.064, 1.47, POST_Z + 0.08), 0.025, n=20))   # top roller
    shell.add(box("paint_frame", (-0.135, 0.96, POST_Z - 0.035), (0.135, 1.00, POST_Z + 0.035)))                 # winch cross plate
    # The hand pump on its bracket off the A-frame: a reservoir, the pump body, its handle socket standing up
    # (UP: pump the bed level) and the release valve's knob below (DOWN: let it tilt).
    cx, cy, cz = CONTROL
    shell.add(box("paint_frame", (0.16, 0.44, cz - 0.05), (cx - 0.06, 0.48, cz + 0.05)))
    shell.add(box("paint_frame", (cx - 0.06, 0.44, cz - 0.07), (cx + 0.06, 0.52, cz + 0.07)))     # base
    shell.add(turned("paint_frame", (cx, 0.52, cz), (0, 1, 0), [(0, 0), (0, 0.05), (0.16, 0.05), (0.16, 0)], n=20))  # reservoir
    shell.add(box("black_metal", (cx + 0.05, 0.56, cz - 0.03), (cx + 0.10, 0.66, cz + 0.03)))    # pump body
    shell.add(turned("raw_steel", (cx + 0.075, 0.66, cz), (0, 1, 0), [(0, 0), (0, 0.016), (0.06, 0.016), (0.06, 0)], n=12))   # handle socket
    shell.add(beam("raw_steel", (cx + 0.075, 0.72, cz), (cx + 0.13, 0.70, cz), 0.018, 0.018))      # handle stub
    shell.add(turned("rubber", (cx + 0.13, 0.70, cz), (1, 0, 0), [(0, 0), (0, 0.016), (0.012, 0.016), (0.012, 0)], n=14))
    shell.add(box("black_metal", (cx + 0.03, 0.5207, cz - 0.025), (cx + 0.09, 0.5598, cz + 0.025)))                          # valve block
    shell.add(turned("raw_steel", (cx + 0.085, 0.54, cz), (1, 0, 0), [(0, 0), (0, 0.008), (0.045, 0.008), (0.045, 0)], n=12))  # valve stem
    shell.add(turned("knob_red", (cx + 0.13, 0.54, cz), (1, 0, 0), [(0, 0), (0, 0.022), (0.012, 0.022), (0.012, 0)], n=18))    # valve knob
    shell.add(rod("black_metal", (cx, 0.53, cz + 0.051), (0.0, 0.50, -2.20), 0.006, n=8))         # the line back to the ram

    # -- running gear: two beam axles with hubs and brake drums, four leaf springs --
    for i, az in enumerate(AXZ):
        ax = P("axle%d" % i, "part", ("Front" if i == 0 else "Rear") + " axle", pivot=(0, R, az), fixing="bolts", mass=55,
               bolts=[(s * (RAIL_X + dx), R - 0.03, az + dz) for s in (-1, 1) for dx in (-0.028, 0.028) for dz in (-0.04, 0.04)],
               under=["wheel%d" % (2 * i), "wheel%d" % (2 * i + 1)])
        ax.add(box("paint_frame", (-HT + 0.075, R - 0.025, az - 0.025), (HT - 0.075, R + 0.025, az + 0.025)))
        for s in (-1, 1):
            # A seat pad under each spring and the U-bolts' clamp plate under the beam.
            ax.add(box("raw_steel", (s * RAIL_X - 0.03, R + 0.0252, az - 0.05), (s * RAIL_X + 0.03, 0.3204, az + 0.05)))
            ax.add(box("raw_steel", (s * RAIL_X - 0.038, R - 0.035, az - 0.052), (s * RAIL_X + 0.038, R - 0.0252, az + 0.052)))
        for s in (-1, 1):
            ax.add(turned("black_metal", (s * HT, R, az), (s, 0, 0), [(-0.075, 0.02), (-0.075, 0.09), (-0.042, 0.09), (-0.042, 0.02)], n=20))
            ax.add(rod("raw_steel", (s * (HT - 0.076), R, az), (s * (HT - 0.03), R, az), 0.03))
    for i, az in enumerate(AXZ):
        for s in (-1, 1):
            k = 2 * i + (0 if s < 0 else 1)
            x = s * RAIL_X
            sp = P("spring%d" % k, "part", ("Left" if s < 0 else "Right") + (" front" if i == 0 else " rear") + " spring",
                   pivot=(x, 0.36, az), fixing="bolts", mass=9, bolts=[(x, 0.385, az - 0.30), (x, 0.385, az + 0.30)],
                   on=["axle%d" % i])
            pts = [(-0.30, 0.385), (-0.22, 0.357), (-0.11, 0.338), (0.11, 0.338), (0.22, 0.357), (0.30, 0.385)]
            for (za, ya), (zb, yb) in zip(pts, pts[1:]):
                sp.add(beam("black_metal", (x, ya, az + za), (x, yb, az + zb), 0.045, 0.007))
            sp.add(box("black_metal", (x - 0.021, 0.3275, az - 0.21), (x + 0.021, 0.3345, az + 0.21)))
            sp.add(box("black_metal", (x - 0.0195, 0.3205, az - 0.14), (x + 0.0195, 0.3272, az + 0.14)))
            for dz in (-0.30, 0.30):
                sp.add(rod("black_metal", (x - 0.024, 0.385, az + dz), (x + 0.024, 0.385, az + dz), 0.013, n=10))
            for dz in (-0.04, 0.04):
                for dx in (-0.028, 0.028):
                    sp.add(rod("raw_steel", (x + dx, R - 0.035, az + dz), (x + dx, 0.343, az + dz), 0.006, n=6))
            sp.add(box("raw_steel", (x - 0.034, 0.341, az - 0.05), (x + 0.034, 0.349, az + 0.05)))

    # -- the wheels: tyre, steel rim and disc, hub cap, four nuts (the rebuild puts the shared round wheel on) --
    names = ["Front left wheel", "Front right wheel", "Rear left wheel", "Rear right wheel"]
    for i, az in enumerate(AXZ):
        for s in (-1, 1):
            k = 2 * i + (0 if s < 0 else 1)
            hub = (s * HT, R, az)
            out = (s, 0, 0)
            bolts = []
            for j in range(4):
                t = math.pi / 4 + j * math.pi / 2
                bolts.append((s * (HT + 0.03), R + 0.055 * math.sin(t), az + 0.055 * math.cos(t)))
            w = P("wheel%d" % k, "part", names[k], pivot=hub, fixing="bolts", drawn="wheel", mass=14,
                  bolts=bolts, side="left" if s < 0 else "right", wheel=k)
            tread = [(-0.055, R), (-0.02, R), (-0.02, R - 0.006), (0.02, R - 0.006), (0.02, R), (0.055, R)]
            tyre = [(0.075, 0.16), (0.0825, 0.19), (0.0825, R - 0.05), (0.072, R - 0.015)] + list(reversed(tread)) + \
                   [(-0.072, R - 0.015), (-0.0825, R - 0.05), (-0.0825, 0.19), (-0.075, 0.16)]
            w.add(turned("rubber", hub, out, tyre, n=36))
            w.add(turned("paint_trim", hub, out, [(-0.07, 0.15), (-0.07, 0.172), (-0.062, 0.172), (-0.062, 0.158),
                                                  (0.062, 0.158), (0.062, 0.172), (0.07, 0.172), (0.07, 0.15)], n=36))
            w.add(turned("paint_trim", hub, out, [(0.010, 0.035), (0.010, 0.1515), (0.022, 0.1515), (0.022, 0.035)], n=36))
            w.add(turned("raw_steel", hub, out, [(0.015, 0.0), (0.015, 0.036), (0.040, 0.036), (0.050, 0.022), (0.050, 0.0)], n=20))
            for b in bolts:
                c = (s * (HT + 0.022), b[1], b[2])
                w.add(turned("black_metal", c, out, [(0, 0), (0, 0.011), (0.013, 0.011), (0.013, 0)], n=6))

    # -- the bed: timber deck boards on steel edge channels, two bed rails over the chassis's, cross members,
    #    a headboard lip at the front, the skids' sleeves under its tail, eight lashing rings --
    bz0, bz1 = BED_Z
    bed = P("bed", "part", "Tilt bed", pivot=(0, DECK, PIVOT_Z), fixing="bolts", mass=310,
            bolts=[(s * (RAIL_X + 0.03), 0.56, PIVOT_Z + dz) for s in (-1, 1) for dz in (-0.04, 0.04)],
            under=["lampL", "lampR"], bed=True)
    n_boards = 10
    bw = (2 * (BED_X - 0.06) - 2 * GAP) / n_boards
    for j in range(n_boards):
        xa = -(BED_X - 0.06) + GAP + j * bw
        bed.add(box("wood", (xa + 0.0015, DECK - 0.025, bz0 + 0.02), (xa + bw - 0.0015, DECK, bz1 - 0.05)))
    for s in (-1, 1):
        # Edge channel: a web standing a centimetre proud of the deck, top and bottom flanges inward.
        lo, hi = mirror_x(s, (BED_X - 0.012, 0.56, bz0), (BED_X, DECK + 0.012, bz1))
        bed.add(box("paint_frame", lo, hi))
        lo, hi = mirror_x(s, (BED_X - 0.06, 0.56, bz0 + 0.001), (BED_X - 0.0125, 0.568, bz1 - 0.001))
        bed.add(box("paint_frame", lo, hi))
        lo, hi = mirror_x(s, (BED_X - 0.06, DECK - 0.0285, bz0 + 0.02), (BED_X - 0.0125, DECK - 0.026, bz1 - 0.05))
        bed.add(box("paint_frame", lo, hi))
        # Bed rail over the chassis's, from the headboard to the tail beam.
        lo, hi = mirror_x(s, (RAIL_X - 0.035, 0.522, bz0 + 0.03), (RAIL_X + 0.035, DECK - 0.03, bz1 - 0.06))
        bed.add(box("paint_frame", lo, hi))
        # The pivot's lugs down each side of the bed rail, round the tube.
        lo, hi = mirror_x(s, (RAIL_X + 0.036, 0.52, PIVOT_Z - 0.05), (RAIL_X + 0.046, 0.6, PIVOT_Z + 0.05))
        bed.add(box("paint_frame", lo, hi))
        # Lashing rings: a plate welded to the channel's web, the ring standing out from it.
        for z in LASH_Z:
            lo, hi = mirror_x(s, (BED_X + 0.001, 0.585, z - 0.035), (BED_X + 0.009, 0.645, z + 0.035))
            bed.add(box("raw_steel", lo, hi))
            ring = turned("raw_steel", (s * (BED_X + 0.035), 0.615, z), (0, 0, 1),
                          [(-0.006, 0.020), (-0.006, 0.030), (0.006, 0.030), (0.006, 0.020)], n=16)
            bed.add(ring)
            lo, hi = mirror_x(s, (BED_X + 0.009, 0.611, z - 0.008), (BED_X + 0.012, 0.619, z + 0.008))
            bed.add(box("raw_steel", lo, hi))
    for zc in (-2.1, -1.5, -0.9, -0.3, 0.3, 0.9, 1.5, 2.05):                    # cross members
        bed.add(box("paint_frame", (-(BED_X - 0.015), 0.592, zc - 0.025), (BED_X - 0.015, DECK - 0.028, zc + 0.025)))
    # Headboard lip at the front (stops a wheel), and the tail beam the skids slide out of.
    bed.add(box("paint_frame", (-(BED_X - 0.001), 0.565, bz0 - 0.012), (BED_X - 0.001, DECK + 0.13, bz0 + 0.019)))
    bed.add(box("paint_frame", (-(BED_X - 0.015), 0.565, bz1 - 0.05), (BED_X - 0.015, DECK - 0.0003, bz1)))
    for s in (-1, 1):
        # Each skid's sleeve: a box tube under the bed's tail, open at the back.
        for e in (-1, 1):
            xa = s * SKID_X + e * (SKID_W / 2 + 0.006)
            bed.add(box("paint_frame", (xa - 0.006, 0.538, 1.30), (xa + 0.006, 0.584, bz1 - 0.003)))
        bed.add(box("paint_frame", (s * SKID_X - SKID_W / 2 - 0.012, 0.532, 1.30), (s * SKID_X + SKID_W / 2 + 0.012, 0.538, bz1 - 0.003)))
        # The skids' ends showing at the tail (the skid itself is drawn by the game as it comes out).
        bed.add(box("raw_steel", (s * SKID_X - SKID_W / 2, 0.539, bz1 - 0.0028), (s * SKID_X + SKID_W / 2, 0.556, bz1 + 0.012)))
        for e in (-1, 1):
            xa = s * SKID_X + e * (SKID_W / 2 - 0.02)
            bed.add(box("raw_steel", (xa - 0.012, 0.540, bz1 + 0.0125), (xa + 0.012, 0.552, bz1 + 0.03)))
    # Number plate bracket on the tail beam's middle.
    bed.add(box("black_metal", (-0.26, 0.57, bz1 + 0.001), (0.26, 0.65, bz1 + 0.006)))

    # -- rear lamp clusters at the bed's tail corners, on the edge channels' ends --
    for s in (-1, 1):
        lp = P("lamp" + side(s), "part", ("Left" if s < 0 else "Right") + " rear lamp", pivot=(s * 0.94, 0.61, bz1 + 0.02),
               fixing="screws", mass=1.0, bolts=[(s * 0.89, 0.61, bz1 + 0.005), (s * 0.985, 0.61, bz1 + 0.005)], on=["bed"], bed=True)
        lo, hi = mirror_x(s, (0.875, 0.568, bz1 + 0.001), (0.998, 0.652, bz1 + 0.03))
        lp.add(box("black_metal", lo, hi))
        lo, hi = mirror_x(s, (0.94, 0.576, bz1 + 0.03), (0.99, 0.644, bz1 + 0.038))
        lp.add(box("lamp_red", lo, hi))
        lo, hi = mirror_x(s, (0.883, 0.576, bz1 + 0.03), (0.933, 0.644, bz1 + 0.038))
        lp.add(box("lamp_amber", lo, hi))

    # -- the ball coupling's head on the tongue: an overrun body, its handle, the breakaway cable --
    hz = BALL[2]
    hc = P("hitch", "part", "Ball coupling", pivot=BALL, fixing="bolts", mass=6,
           bolts=[(x, 0.51, z) for x in (-0.03, 0.03) for z in (-3.27, -3.33)], grip=(0, 0.58, -3.50))
    hc.add(beam("paint_frame", (0, 0.465, -3.22), (0, 0.522, -3.60), 0.10, 0.09, w1=0.075, h1=0.075))
    hc.add(turned("black_metal", (0, 0.454, hz), (0, 1, 0), [(0, 0), (0, 0.036), (0.03, 0.036), (0.03, 0)], n=16))
    hc.add(beam("raw_steel", (0, 0.52, -3.36), (0, 0.60, -3.56), 0.02, 0.012))
    hc.add(box("black_metal", (-0.018, 0.592, -3.59), (0.018, 0.618, -3.55)))
    hc.add(rod("raw_steel", (0.04, 0.50, -3.40), (0.06, 0.47, -3.58), 0.003, n=6))

    # -- the jockey wheel on its clamp --
    jx, jz = JOCKEY
    jk = P("jockey", "part", "Jockey wheel", pivot=(jx, 0.50, jz), fixing="bolts", mass=7,
           bolts=[(jx + 0.04, 0.495, jz)], grip=(jx, 0.70, jz))
    jk.add(box("black_metal", (jx - 0.07, 0.43, jz - 0.04), (jx + 0.04, 0.535, jz + 0.04)))
    jk.add(rod("paint_frame", (jx, 0.14, jz), (jx, 0.70, jz), 0.028, n=12))
    jk.add(beam("raw_steel", (jx, 0.705, jz), (jx + 0.10, 0.705, jz), 0.015, 0.015))
    jk.add(rod("black_metal", (jx + 0.10, 0.705, jz), (jx + 0.10, 0.76, jz), 0.012, n=8))
    for e in (-1, 1):
        jk.add(box("paint_frame", (jx + e * 0.032 - 0.004, 0.07, jz - 0.02), (jx + e * 0.032 + 0.004, 0.15, jz + 0.02)))
    jk.add(turned("rubber", (jx, 0.08, jz), (1, 0, 0), [(-0.024, 0.035), (-0.024, 0.07), (-0.015, 0.08),
                                                         (0.015, 0.08), (0.024, 0.07), (0.024, 0.035)], n=20))
    jk.add(turned("black_metal", (jx, 0.08, jz), (1, 0, 0), [(-0.026, 0.0), (-0.026, 0.036), (0.026, 0.036), (0.026, 0.0)], n=12))

    # -- the hand winch on the post's back: two side plates, the drum with its cable, the gear and its pawl --
    wz = POST_Z + 0.10
    wn = P("winch", "part", "Hand winch", pivot=(0, 1.06, wz), fixing="bolts", mass=14,
           bolts=[(x, 0.98, POST_Z + 0.031) for x in (-0.09, 0.09)], grip=(0.17, 1.06, wz))
    for x in (-0.09, 0.09):
        wn.add(box("paint_frame", (x - 0.004, 0.9605, POST_Z + 0.0352), (x + 0.004, 1.13, POST_Z + 0.17)))
    wn.add(box("paint_frame", (-0.086, 0.9605, POST_Z + 0.0352), (0.086, 0.9645, POST_Z + 0.17)))
    wn.add(turned("black_metal", (0, 1.07, wz), (1, 0, 0), [(-0.0845, 0.0), (-0.0845, 0.05), (-0.072, 0.05), (-0.072, 0.03),
                                                              (0.072, 0.03), (0.072, 0.05), (0.0845, 0.05), (0.0845, 0.0)], n=24))
    wn.add(rod("raw_steel", (-0.098, 1.07, wz), (0.0845, 1.07, wz), 0.01, n=12))                                                 # drum's axle
    wn.add(turned("raw_steel", (0, 1.07, wz), (1, 0, 0), [(-0.068, 0.0), (-0.068, 0.042), (0.068, 0.042), (0.068, 0.0)], n=24))   # cable wound on
    wn.add(turned("black_metal", (0.10, 1.07, wz), (1, 0, 0), [(0, 0), (0, 0.06), (0.012, 0.06), (0.012, 0)], n=24))           # gear
    wn.add(rod("raw_steel", (0.094, 1.07, wz), (0.16, 1.07, wz), 0.012, n=12))                                                   # shaft
    wn.add(beam("raw_steel", (0.094, 1.12, wz + 0.06), (0.094, 1.135, wz + 0.02), 0.01, 0.01))                                   # pawl
    return parts


def main(argv):
    render_to = argv[argv.index("--render") + 1] if "--render" in argv else None
    bt.OUT, bt.KIND = OUT, KIND
    bt.inside_box = lambda p: False   # (no inside to shade darker: an open bed)
    parts = build()
    fights = bt.z_fighting(parts)
    for f in fights:
        print("z-fighting: %s piece %d with %s piece %d, %.2f cm2 near %s" % (f[0], f[1], f[2], f[3], f[4] * 1e4, tuple(round(c, 3) for c in f[5])))
    if fights:
        print("FAILED: %d faces would z-fight" % len(fights))
        sys.exit(1)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    os.makedirs(os.path.join(OUT, "parts"), exist_ok=True)
    objs = {}
    for p in parts:
        ob = bt.make_object(p, p.pivot)
        objs[p.id] = ob
        bt.export([ob], os.path.join(OUT, "parts", p.id + ".glb"))
    for p in parts:
        objs[p.id].location = to_blender(p.pivot)
    bt.export(list(objs.values()), os.path.join(OUT, KIND + "_assembled.glb"))

    mass = round(sum(p.info.get("mass", 0) for p in parts if p.group == "part"))
    entries = []
    for p in parts:
        e = bt.entry(p)
        if p.info.get("bed"):
            e["bed"] = True
        entries.append(e)
    manifest = {
        "kind": KIND,
        "name": NAME,
        "source": "Dead Iron UE, Tools/vehicles/blender/car_trailer.py (made in Blender from a script; an original design)",
        "frame": "glTF: metres, y up, x left, z forward (the vehicle faces +z). Origin on the ground midway between the axles. pivotUE is the same point in Unreal (cm, x forward, y right, z up).",
        "wheels": [to_gltf((s * HT, R, az)) for az in AXZ for s in (-1, 1)],
        "wheelRadius": R,
        "wheelWidth": TW,
        "mass": 780,
        "partsMass": mass,
        "hitch": {"ball": to_gltf(BALL), "jockey": to_gltf((JOCKEY[0], 0.0, JOCKEY[1]))},
        "tiltBed": {"pivot": to_gltf((0, DECK, PIVOT_Z)), "about": "the bed and every part marked \"bed\" turn about this point (her deck's tiltPivot, at its crest height), tail down"},
        "triangles": sum(bt.triangles(p) for p in parts),
        "zFighting": {"found": 0, "foundArea": 0, "afterFix": 0, "afterFixArea": 0},
        "parts": entries,
        "upgradeAllowanceKg": 100,
    }
    with open(os.path.join(OUT, "vehicle.json"), "w") as f:
        json.dump(manifest, f, indent=1)
        f.write("\n")
    index_path = os.path.join(os.path.dirname(OUT), "index.json")
    index = json.load(open(index_path))
    index["kinds"][KIND] = {"name": NAME, "manifest": KIND + "/vehicle.json", "assembled": KIND + "/" + KIND + "_assembled.glb",
                            "parts": len(entries), "triangles": manifest["triangles"], "zFighting": manifest["zFighting"]}
    index["kinds"] = dict(sorted(index["kinds"].items()))
    with open(index_path, "w") as f:
        json.dump(index, f, indent=1)
        f.write("\n")
    print("%s: %d parts, %d triangles, parts %d kg, no z-fighting" % (KIND, len(parts), manifest["triangles"], mass))
    if render_to:
        print("(look at her with Tools/vehicles/rebuild/blender/render_truck.py cartrailer --out <dir>)")


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)

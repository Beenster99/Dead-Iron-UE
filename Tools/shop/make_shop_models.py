#!/usr/bin/env python3
"""The Shed Shop's own models (Docs/Shop.md): the parts book and its telephone. Built like the shed's own
(Tools/shed/make_shed_models.py, its mesh kit Tools/shed/meshkit.py): real sizes, slots named by
Data/Env/TorqueShed/Props/materials.json keys so Tools/shed/ue_shed.py gives them the same scanned
surfaces as every other shed prop. Nothing is an engine shape and nothing is a flat colour. Plain
Python + numpy; writes Data/Shop/Models/<id>.glb (committed) and proves each has no two faces in one
plane facing the same way (z-fighting).

    python3 Tools/shop/make_shop_models.py          write them
    python3 Tools/shop/make_shop_models.py --check  check that what's committed is what this makes (CI)

Frame: torque-shed-ue's prop frame (metres, y up, its right +x, its front +z). A wall prop has its
origin at the middle of its bottom edge with its back on the wall (z 0).
"""
import hashlib
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "Tools", "shed"))
from meshkit import Mesh, check_coplanar  # noqa: E402

OUT = os.path.join(ROOT, "Data", "Shop", "Models")


def parts_book():
    """The parts book (where the team orders parts, kit and consumables, Source/DeadIron/Shop): a plywood
    backboard 44 cm wide with a timber shelf on two steel brackets, the fat parts book lying open on it
    with an order pad and a pencil, a second catalogue stood behind, and a black wall telephone above
    with its handset on the cradle. Hung on a wall: origin at the middle of its bottom edge, its back on
    the wall (z 0), its front +z."""
    m = Mesh()
    W = 0.22
    # The backboard.
    m.box("plywood", (-W, 0.0, 0.0), (W, 0.66, 0.018))
    # The shelf, on two brackets (an upright on the board and an arm under the shelf).
    sy0, sy1, sz = 0.14, 0.165, 0.27
    m.box("crate_wood_dark", (-W + 0.001, sy0, 0.0185), (W - 0.001, sy1, sz))
    for x in (-0.15, 0.15):
        m.box("steel_dark", (x - 0.012, 0.012, 0.0185), (x + 0.012, sy0 - 0.001, 0.0235))
        m.box("steel_dark", (x - 0.011, sy0 - 0.006, 0.024), (x + 0.011, sy0 - 0.0005, sz - 0.02))
    # The parts book, open: its cover flat on the shelf, a block of pages each side of the spine, the
    # left block thicker (it lies open near the back).
    bx0, bx1, bz0, bz1 = -0.20, 0.10, 0.045, 0.255
    m.box("leather_brown", (bx0, sy1 + 0.0005, bz0), (bx1, sy1 + 0.005, bz1))
    mid = (bx0 + bx1) / 2
    m.box("paper", (bx0 + 0.006, sy1 + 0.0055, bz0 + 0.006), (mid - 0.002, sy1 + 0.040, bz1 - 0.006))
    m.box("paper", (mid + 0.002, sy1 + 0.0055, bz0 + 0.006), (bx1 - 0.006, sy1 + 0.026, bz1 - 0.006))
    # A marker ribbon down the right page, and a picture and a column of numbers printed on each.
    m.box("cloth_red", (mid + 0.012, sy1 + 0.0262, bz0 + 0.002), (mid + 0.020, sy1 + 0.0268, bz1 - 0.02))
    m.box("ink_black", (bx0 + 0.02, sy1 + 0.0402, bz0 + 0.10), (mid - 0.02, sy1 + 0.0406, bz1 - 0.02))
    for k in range(5):
        z = bz0 + 0.02 + 0.014 * k
        m.box("ink_black", (bx0 + 0.02, sy1 + 0.0402, z), (mid - 0.02, sy1 + 0.0406, z + 0.005))
        m.box("ink_black", (mid + 0.03, sy1 + 0.0271, z + 0.07), (bx1 - 0.02, sy1 + 0.0275, z + 0.075))
    # The order pad and a pencil, right of the book.
    m.box("label_yellow", (0.115, sy1 + 0.0005, 0.12), (0.205, sy1 + 0.012, 0.25))
    m.cylinder("plastic_yellow", (0.125, sy1 + 0.0165, 0.14), (0.195, sy1 + 0.0165, 0.235), 0.0038, segs=8)
    # Last year's catalogue stood against the board behind the pad.
    m.box("cardboard_dark", (0.118, sy1 + 0.0005, 0.020), (0.208, sy1 + 0.215, 0.050))
    m.box("label_white", (0.130, sy1 + 0.13, 0.0502), (0.196, sy1 + 0.185, 0.0508))
    # A card pinned over the book.
    m.box("label_white", (-0.19, 0.50, 0.0185), (-0.03, 0.61, 0.0195))
    for k in range(3):
        m.box("ink_black", (-0.175, 0.575 - 0.03 * k, 0.0197), (-0.045, 0.588 - 0.03 * k, 0.0201))
    m.cylinder("plastic_red", (-0.11, 0.60, 0.0195), (-0.11, 0.60, 0.030), 0.005, segs=10)
    # The telephone: a black wall set, its dial on the front, the handset across its cradle on top.
    tx0, tx1, ty0, ty1 = 0.03, 0.17, 0.40, 0.58
    m.box("plastic_black", (tx0, ty0, 0.0185), (tx1, ty1, 0.075))
    tcx = (tx0 + tx1) / 2
    m.cylinder("chrome", (tcx, ty0 + 0.075, 0.0752), (tcx, ty0 + 0.075, 0.081), 0.048, segs=28)
    m.cylinder("plastic_white", (tcx, ty0 + 0.075, 0.0812), (tcx, ty0 + 0.075, 0.084), 0.022, segs=20)
    for x in (tx0 + 0.02, tx1 - 0.02):   # the cradle's two forks
        m.box("plastic_black", (x - 0.008, ty1 + 0.0005, 0.035), (x + 0.008, ty1 + 0.022, 0.060))
    hy = ty1 + 0.040
    m.cylinder("plastic_black", (tx0 - 0.012, hy, 0.0475), (tx1 + 0.012, hy, 0.0475), 0.014, segs=14)
    for x in (tx0 - 0.014, tx1 + 0.014):   # the ear and mouth pieces
        m.cylinder("plastic_black", (x, hy - 0.004, 0.022), (x, hy - 0.004, 0.066), 0.026, segs=16)
    # Its cord: down from the mouthpiece in a loop and back up into the set.
    m.sweep("rubber", [(tx1 + 0.014, hy - 0.03, 0.045), (tx1 + 0.03, 0.36, 0.05), (tx1 + 0.012, 0.25, 0.055), (tcx + 0.02, 0.30, 0.05),
                       (tcx, ty0 - 0.0005, 0.045)], [0.004] * 5, segs=8)
    return m


def parts_book_desk():
    """The parts book on the office desk (the person, 2026-12-09: "On the table should be the parts
    manual"): the fat parts book lying open on a green blotter, the order pad and a pencil to its right,
    last year's catalogues in a pile behind them, and a black desk telephone on the left: a rotary dial on
    its sloping front, the handset across its cradle, the cord curling to the wall. Stands on a top: origin
    at the middle of its back edge on the top, its front +z (toward whoever sits at the desk)."""
    m = Mesh()
    # The blotter: a pad of green blotting paper in leather corners.
    bx0, bx1, bz0, bz1 = -0.05, 0.24, 0.10, 0.42
    m.box("cloth_green", (bx0, 0.0, bz0), (bx1, 0.004, bz1))
    for x, z in ((bx0, bz0), (bx1 - 0.04, bz0), (bx0, bz1 - 0.04), (bx1 - 0.04, bz1 - 0.04)):
        m.box("leather_brown", (x - 0.001, 0.0005, z - 0.001), (x + 0.041, 0.0055, z + 0.041))
    # The parts book, open: its cover flat on the blotter, a block of pages each side of the spine, the
    # left block thicker (it lies open near the back), a ribbon and the printing on each page.
    y0 = 0.0058
    px0, px1, pz0, pz1 = -0.04, 0.20, 0.15, 0.37
    m.box("leather_brown", (px0, y0, pz0), (px1, y0 + 0.0045, pz1))
    mid = (px0 + px1) / 2
    m.box("paper", (px0 + 0.006, y0 + 0.005, pz0 + 0.006), (mid - 0.002, y0 + 0.032, pz1 - 0.006))
    m.box("paper", (mid + 0.002, y0 + 0.005, pz0 + 0.006), (px1 - 0.006, y0 + 0.020, pz1 - 0.006))
    m.box("cloth_red", (mid + 0.012, y0 + 0.0202, pz0 - 0.02), (mid + 0.020, y0 + 0.0208, pz1 - 0.03))
    m.box("ink_black", (px0 + 0.02, y0 + 0.0322, pz0 + 0.02), (mid - 0.02, y0 + 0.0326, pz0 + 0.11))
    for k in range(5):
        z = pz0 + 0.13 + 0.014 * k
        m.box("ink_black", (px0 + 0.02, y0 + 0.0322, z), (mid - 0.02, y0 + 0.0326, z + 0.005))
        m.box("ink_black", (mid + 0.03, y0 + 0.0202, z - 0.09), (px1 - 0.02, y0 + 0.0206, z - 0.085))
    # The order pad and a pencil, right of the book.
    m.box("label_yellow", (0.205, 0.0045, 0.20), (0.235, 0.016, 0.34))
    m.cylinder("plastic_yellow", (0.215, 0.0205, 0.215), (0.228, 0.0205, 0.33), 0.0038, segs=8)
    # Last year's catalogues, piled shut behind the blotter.
    for k, (x0, x1) in enumerate(((-0.03, 0.20), (-0.02, 0.21))):
        yk = 0.0 + 0.034 * k
        m.box("cardboard_dark", (x0, yk, 0.02), (x1, yk + 0.033, 0.095))
        m.box("label_white", (x0 + 0.05, yk + 0.008, 0.0952), (x1 - 0.05, yk + 0.025, 0.0958))
    # The telephone: a black desk set on the left, its body stepped up to a sloping front with the dial in
    # it, the handset across the cradle's two forks on top.
    tx, tz = -0.15, 0.24
    m.box("plastic_black", (tx - 0.09, 0.0, tz - 0.10), (tx + 0.09, 0.06, tz + 0.09))          # the base
    m.box("plastic_black", (tx - 0.08, 0.059, tz - 0.08), (tx + 0.08, 0.095, tz + 0.03))       # the body
    m.box("plastic_black", (tx - 0.079, 0.0595, tz + 0.031), (tx + 0.079, 0.075, tz + 0.075))     # the dial's step
    dial = (tx, 0.0755, tz + 0.052)
    m.cylinder("chrome", dial, (dial[0], dial[1] + 0.005, dial[2]), 0.042, segs=28)
    m.cylinder("plastic_white", (dial[0], dial[1] + 0.0049, dial[2]), (dial[0], dial[1] + 0.0075, dial[2]), 0.018, segs=20)
    for k in range(10):
        a = math.radians(60 + 27 * k)
        m.cylinder("plastic_black", (dial[0] + 0.03 * math.cos(a), dial[1] + 0.0049, dial[2] + 0.03 * math.sin(a)),
                   (dial[0] + 0.03 * math.cos(a), dial[1] + 0.0058, dial[2] + 0.03 * math.sin(a)), 0.0065, segs=10)   # the finger holes
    for z in (tz - 0.075, tz + 0.005):                                                          # the cradle's forks
        m.box("plastic_black", (tx - 0.06, 0.094, z - 0.008), (tx + 0.06, 0.112, z + 0.008))
    hy = 0.125
    m.cylinder("plastic_black", (tx, hy, tz - 0.115), (tx, hy, tz + 0.045), 0.015, segs=14)   # the handset
    for z in (tz - 0.105, tz + 0.035):                                                          # ear and mouth pieces
        m.cylinder("plastic_black", (tx, hy - 0.022, z), (tx, hy + 0.006, z), 0.03, segs=16)
    m.sweep("rubber", [(tx, hy - 0.01, tz - 0.12), (tx - 0.03, 0.05, tz - 0.14), (tx - 0.05, 0.012, tz - 0.155), (tx - 0.09, 0.006, 0.02), (tx - 0.10, 0.006, 0.004)],
            [0.0035] * 5, segs=8)
    return m


MODELS = {"parts_book": parts_book, "parts_book_desk": parts_book_desk}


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
                print("%s: Data/Shop/Models/%s.glb isn't what make_shop_models.py makes: run it and commit" % (name, name))
                bad += 1
        else:
            m.write_glb(path, name)
        print("%-16s %6d triangles, %s to %s m, %d coplanar pairs" % (name, len(tris), np.round(lo, 2), np.round(hi, 2), z))
        if z:
            bad += 1
    if bad:
        print("make_shop_models: FAILED")
        sys.exit(1)
    print("make_shop_models: PASS")


if __name__ == "__main__":
    main()

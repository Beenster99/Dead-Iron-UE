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
wall's at z = +5.70, open to the south at z = -6.00; the roof's underside 5.99 m above the floor.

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
PURLIN = "steel"         # galvanised purlins
HOIST = "paint_yellow"
DARK = "steel_dark"
CHAIN = "steel"


def shed_frame_yard():
    """The yard barn's portal frame: columns, rafters across the barn's depth, the eaves beam along the
    open front, purlins under the roof, and a runway beam over the truck bay for the hoist.
    Columns stand only where the spawn thread's clear boxes allow: none in the truck bay's way out
    (Unreal x 0 to 1050 across the open front), so the eaves beam spans from x -300 to the east wall."""
    m = Mesh()
    col_top = 5.725          # under the rafters (whose bottom is 5.73)
    raf_lo, raf_hi = 5.73, 5.98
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
    m.ibeam(FRAME, "x", -11.68, 11.68, (0, (5.57 + 5.97) / 2, sum(eaves_z) / 2), depth=0.40, width=eaves_z[1] - eaves_z[0], up="y")
    # Rafters: from the eaves beam's back face to the back wall less 1 cm, on every frame.
    for x in xs:
        m.ibeam(FRAME, "z", eaves_z[1] + 0.002, 5.69, (x, (raf_lo + raf_hi) / 2, 0), depth=raf_hi - raf_lo, width=0.15, up="y")
    # Purlins: galvanised Z-sections (a web and two lips), every 1.5 m, through the rafters' webs.
    for z in (-4.5, -3.0, -1.5, 0.0, 1.5, 3.0, 4.5):
        m.box(PURLIN, (-11.68, 5.82, z - 0.004), (11.68, 5.965, z + 0.004))
        m.box(PURLIN, (-11.679, 5.955, z - 0.0035), (11.679, 5.963, z + 0.06))
        m.box(PURLIN, (-11.679, 5.822, z - 0.06), (11.679, 5.830, z + 0.0035))
    # The hoist's runway: a beam along x over the truck's engine, hung under two rafters by plates.
    rz = -1.3
    m.ibeam(FRAME, "x", -3.0, 7.0, (0, 5.61, rz), depth=0.20, width=0.10, up="y")
    for x in (-3.0, 4.5):
        m.box(FRAME, (x - 0.08, 5.703, rz - 0.083), (x + 0.08, 5.745, rz + 0.083))
    return m


def chain_hoist():
    """A 2 t chain block on a push trolley, hanging from the runway's bottom flange (the model's origin,
    y 0, is the flange's underside; the hook ends 2.3 m below). Yellow cast body, steel chain, a hand
    chain loop down one side."""
    m = Mesh()
    # Trolley: side plates either side of the 10 cm flange, four wheels on its top, a cross bar below.
    for s in (-1, 1):
        m.box(HOIST, (-0.12, -0.10, s * 0.075 - 0.006), (0.12, 0.05, s * 0.075 + 0.006))
        for x in (-0.07, 0.07):
            m.cylinder(DARK, (x, 0.025, s * 0.055), (x, 0.025, s * 0.068), 0.028, segs=20)
    m.box(DARK, (-0.03, -0.14, -0.069), (0.03, -0.10, 0.069))
    # Upper hook into the trolley's bar, then the body.
    m.torus(CHAIN, (0, -0.17, 0), (0, 1, 0), (1, 0, 0), 0.03, 0.009, segs=14, tube=8)
    top = -0.21
    m.box(HOIST, (-0.11, top - 0.30, -0.075), (0.11, top - 0.02, 0.075))     # the gear casing
    m.cylinder(HOIST, (0, top - 0.16, -0.10), (0, top - 0.16, 0.10), 0.135, segs=32)  # the drum casing
    m.cylinder(DARK, (0, top - 0.16, 0.10), (0, top - 0.16, 0.13), 0.12, segs=32)    # the hand wheel
    # Load chain: links down to the bottom hook block, alternating planes.
    y = top - 0.31
    k = 0
    while y > -1.95:
        if k % 2 == 0:
            m.torus(CHAIN, (0.0, y, 0.0), (0, 1, 0), (1, 0, 0), 0.012, 0.0045, stretch=0.014, segs=12, tube=6)
        else:
            m.torus(CHAIN, (0.0, y, 0.0), (0, 1, 0), (0, 0, 1), 0.012, 0.0045, stretch=0.014, segs=12, tube=6)
        y -= 0.026
        k += 1
    # Hand chain loop: two strands down the wheel's side, to 1.6 m below the body.
    for x in (-0.11, 0.11):
        yy = top - 0.16
        j = 0
        while yy > top - 1.75:
            ax = (0, 0, 1) if j % 2 else (1, 0, 0)
            m.torus(CHAIN, (x, yy, 0.12), (0, 1, 0), ax, 0.008, 0.003, stretch=0.01, segs=10, tube=5)
            yy -= 0.018
            j += 1
    # Bottom block and hook.
    m.box(HOIST, (-0.05, -2.05, -0.035), (0.05, -1.95, 0.035))
    m.cylinder(DARK, (0, -2.05, 0), (0, -2.12, 0), 0.02, segs=16)
    for k in range(10):
        a0 = math.pi * (0.1 + 1.3 * k / 10)
        a1 = math.pi * (0.1 + 1.3 * (k + 1) / 10)
        c = np.array([0.0, -2.20, 0.0])
        p0 = c + 0.07 * np.array([math.sin(a0), math.cos(a0), 0])
        p1 = c + 0.07 * np.array([math.sin(a1), math.cos(a1), 0])
        m.cylinder(DARK, p0, p1, 0.016 - 0.0006 * k, segs=12, caps=(k in (0, 9)))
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
    cork board in a dark timber frame, 1.2 x 0.9 m, with notices and photos pinned to it and a painted
    header board. Hung on a wall: origin at the middle of its bottom edge, its back on the wall (z 0),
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
    # Notices: sheets and cards, each a hair proud of the last so none share a plane.
    sheets = (("paper", -0.47, 0.42, 0.21, 0.297), ("paper", -0.22, 0.47, 0.21, 0.297), ("label_white", 0.05, 0.50, 0.30, 0.21),
              ("paper", 0.33, 0.40, 0.21, 0.297), ("sticky_note", -0.40, 0.16, 0.076, 0.076), ("courier_label", -0.15, 0.12, 0.15, 0.10),
              ("paper", 0.10, 0.10, 0.297, 0.21), ("sticky_note", 0.45, 0.20, 0.076, 0.076), ("label_yellow", -0.50, 0.72, 0.14, 0.09))
    for k, (slot, x, y, w, h) in enumerate(sheets):
        z0 = 0.0225 + 0.0013 * k
        m.box(slot, (x, y, z0), (x + w, y + h, z0 + 0.0008))
        m.cylinder("plastic_red", (x + w / 2, y + h - 0.02, z0 + 0.0008), (x + w / 2, y + h - 0.02, z0 + 0.012), 0.005, segs=10)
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


MODELS = {
    "shed_frame_yard": shed_frame_yard,
    "chain_hoist": chain_hoist,
    "axle_stand": axle_stand,
    "noticeboard": noticeboard,
    "light_switch": light_switch,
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

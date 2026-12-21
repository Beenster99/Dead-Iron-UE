#!/usr/bin/env python3
"""Tyre tread direction on every truck's wheels (the person, 20 Dec 2026: "I think the tyre treads are the wrong
way round ... please check on all vehicles").

A directional tread (chevrons, a V or herringbone) is fitted so that, looking down on the top of the tyre, the V's
point faces the front of the truck: the point meets the ground first rolling forward. On a truck that means the
left and right tyres are mirror images of each other, not one tyre turned round. Until 20 Dec the shared wheel
(kit_running.py) gave every left-hand tyre its points to the back, the Surveyor III's tyres all had theirs to the
back, and the Colossus had a diagonal across the tread in place of its chevrons.

This measures each wheel mesh (design frame: x left, y up, z forward, the hub at the origin): over the lugs' side
walls near the top of the tyre, the sum of sign(x) * nx * nz * area, as a share of |nx * nz| * area. +1: every
chevron points forward on top; -1: every one points back; near 0: a pattern with no direction (ribs, blocks).
It fails on any tyre whose tread clearly points back.

    python3 Tools/vehicles/rebuild/check_tread.py            # every kind
    python3 Tools/vehicles/rebuild/check_tread.py --list     # every wheel's score
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from meshes import VEH, load_mesh  # noqa: E402

BACK = -0.2      # a score under this is a tread pointing back on top


def score(V, F):
    """The tread's direction on top of a wheel turning about x through its box's middle, or None for a mesh that
    is not a wheel about x (a spare on a door)."""
    lo, hi = V.min(0), V.max(0)
    c, ext = (lo + hi) / 2, hi - lo
    if not (ext[1] > 1.3 * ext[0] and ext[2] > 1.3 * ext[0]):
        return None
    R, W = ext[1] / 2, ext[0] / 2
    T = V[F]
    n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
    A = np.linalg.norm(n, axis=1)
    ok = A > 0
    T, n, A = T[ok], n[ok] / A[ok, None], A[ok] / 2
    m = T.mean(1) - c
    sel = (m[:, 1] > 0.9 * R) & (np.abs(m[:, 0]) > 0.08 * W) & (np.abs(m[:, 0]) < 0.85 * W) & (np.abs(n[:, 1]) < 0.7)
    tot = (np.abs(n[:, 0] * n[:, 2]) * A)[sel].sum()
    if tot <= 0:
        return 0.0
    return float((np.sign(m[:, 0]) * n[:, 0] * n[:, 2] * A)[sel].sum() / tot)


def wheel_files(kind):
    """Every wheel and twin rear. (The tyre upgrades laid over them, Tools/vehicle_upgrades/running.py, are square
    blocks, the mud tyres' chevron in two square steps: no slanted walls for this to read, so they're left out.)"""
    d = os.path.join(VEH, kind, "parts")
    out = []
    for f in sorted(os.listdir(d)):
        base = f[:-4]
        if f.endswith(".glb") and (base.startswith("wheel") or base.startswith("upg_twinRears")):
            out.append(os.path.join(d, f))
    return out


def main():
    show = "--list" in sys.argv
    kinds = sorted(k for k in os.listdir(VEH) if os.path.exists(os.path.join(VEH, k, "vehicle.json")))
    bad = []
    for k in kinds:
        for path in wheel_files(k):
            m = load_mesh(path)
            if len(m.F) == 0:
                continue
            s = score(m.V, m.F)
            if s is None:
                continue
            name = "%s/%s" % (k, os.path.basename(path)[:-4])
            if show:
                print("%-36s %+.2f" % (name, s))
            if s < BACK:
                bad.append("%s: its tread's chevrons point to the back on top (%+.2f)" % (name, s))
    for b in bad:
        print("FAIL " + b)
    print("tyre treads: %s (%d kinds)" % ("FAIL" if bad else "PASS", len(kinds)))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()

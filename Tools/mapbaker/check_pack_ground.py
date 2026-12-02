#!/usr/bin/env python3
"""A baked map's ground is whole and sound (Docs/MapBaker.md "Checks"): bake.py runs it on every bake and the
bake fails (BAKE FAILED) if it isn't. Also on its own:

    python3 -I Tools/mapbaker/check_pack_ground.py <pack folder>     # exit 1 on a fault

What it checks, on the pack's 2 m grid (Ground/g_*.bin):
  - every point has a real height (no gap in the survey left as nothing, NaN or the sim's "no ground");
  - the heights span a real place's (under 1,400 m, no point below the sea's bed allowance);
  - no pit or spike: no point more than 3 m under (or over) every point two cells round it, which is a hole
    in the survey filled badly, not a real hollow; burns are cut 0.35-0.8 m and real ground slopes away
    over 4 m (0.9.0's estate has 0 over 2 m);
  - the layer colours the ground is drawn in are a real ground's (Tools/map/check_ground_look.py).
The chunks the game draws it in leave no crack between them at any detail (Sim/Map/GroundMesher, checked in
SimTest and on CI's test bake), and the estate's own field copy lies under the survey (make_terrain.py).
"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
MAP_TOOLS = os.path.join(os.path.dirname(HERE), "map")
sys.path.insert(0, MAP_TOOLS)
from build_ground import unpack_chunk  # noqa: E402
import check_ground_look  # noqa: E402

PIT_M = 3.0
NO_GROUND = -10001.0


def load_heights(pack):
    meta = json.load(open(os.path.join(pack, "estate_ground.json")))
    nx, nz, ch = meta["nx"], meta["nz"], meta["chunkCells"]
    H = np.full((nz, nx), np.nan)
    for j in range(meta["chunksZ"]):
        for i in range(meta["chunksX"]):
            f = os.path.join(pack, "Ground", "g_%d_%d.bin" % (i, j))
            if not os.path.exists(f):
                continue
            h, _s, _k = unpack_chunk(open(f, "rb").read())
            H[j * ch:j * ch + ch + 1, i * ch:i * ch + ch + 1] = meta["baseHeight"] + h * meta["heightQuantum"]
    return meta, H


def check(pack, out=print):
    """[] when the pack's ground is sound, else what is wrong (each a line)."""
    bad = []
    meta, H = load_heights(pack)
    missing = int(np.isnan(H).sum())
    if missing:
        bad.append("%d grid points have no height (a ground chunk missing?)" % missing)
        H = np.where(np.isnan(H), np.nanmean(H), H)
    nog = int((H <= NO_GROUND + 1).sum())
    if nog:
        bad.append("%d grid points are 'no ground'" % nog)
    lo, hi = float(H.min()), float(H.max())
    if hi > 1400 or lo < -60:
        bad.append("heights %.0f..%.0f m are no real place's" % (lo, hi))
    P = np.pad(H, 2, mode="edge")
    ring_lo = np.full(H.shape, np.inf)
    ring_hi = np.full(H.shape, -np.inf)
    for dj in range(-2, 3):
        for di in range(-2, 3):
            if max(abs(di), abs(dj)) == 2:
                r = P[2 + dj:2 + dj + H.shape[0], 2 + di:2 + di + H.shape[1]]
                ring_lo = np.minimum(ring_lo, r)
                ring_hi = np.maximum(ring_hi, r)
    pits = np.argwhere(ring_lo - H > PIT_M)
    spikes = np.argwhere(H - ring_hi > PIT_M)
    for name, where in (("pit", pits), ("spike", spikes)):
        if len(where):
            j, i = where[0]
            bad.append("%d %ss over %.0f m (the first at %.0f, %.0f m: a hole in the survey filled badly)" % (
                len(where), name, PIT_M, meta["x0"] + i * meta["cell"], meta["z0"] + j * meta["cell"]))
    out("  ground: %d x %d points, %.0f..%.0f m, %d pits and %d spikes over %.0f m" % (
        H.shape[1], H.shape[0], lo, hi, len(pits), len(spikes), PIT_M))
    bad += check_ground_look.check(out=lambda s: None)
    return bad


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    bad = check(sys.argv[1])
    for b in bad:
        print("  BAD " + b)
    print("PACK GROUND: " + ("PASS" if not bad else "FAILED"))
    return 0 if not bad else 1


if __name__ == "__main__":
    sys.exit(main())

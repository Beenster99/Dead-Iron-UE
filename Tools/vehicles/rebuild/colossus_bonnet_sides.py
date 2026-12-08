#!/usr/bin/env python3
"""The Colossus's bonnet side panels, split off her one-piece bonnet (the person, 2026-12-07: climbing on top of
a big truck to reach its engine "is a bit challenging, and daft"; a bonneted lorry's side panels lift so the
engine's sides can be got at without the whole bonnet up, as the Ranger's, Surveyor's and Carrier's do).

Her `lid` (Tools/vehicles/rebuild/blender/colossus.py build_lid) has flat side skins with seven louvres and two
catches a side. Every triangle of the lid on a side skin (|x| >= SKIN, or its turned-in foot under FOOT) goes to
a new hinged part, `bonnetL` (x > 0) or `bonnetR`, its origin on the skin's top fold (the hinge line), each vertex
kept as it was (moved only by the new pivot). The lid keeps its top, chamfers, skirts, braces and back hinges, and
still lifts on its own. The panels swing up and out about their top edge, as the Ranger's (drawn "bonnet": one
open is her bonnet open for the engine bay's parts). Plain Python + numpy (Tools/vehicles/rebuild/drover_tilt_cab.py's
.glb reader and writer).

    python3 Tools/vehicles/rebuild/colossus_bonnet_sides.py      (once: refuses if bonnetL is already there)
"""
import copy
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from drover_tilt_cab import ROOT, accessor, read_glb, tris, write_glb, bounds  # noqa: E402

KIND = os.path.join(ROOT, "Data", "Vehicles", "colossus")
SKIN = 0.596      # m out from her middle: the side skins (0.597-0.600) and what is on them
FOOT = 1.306      # m up: the skins' turned-in foot along the bottom
TOP = 2.104       # the skins' top fold: the hinge line
MID_Z = 2.4615    # half way along the skins (1.226-3.697)
OPEN_DEG = 120.0  # up and out, clear of the wing below


def main():
    vp = os.path.join(KIND, "vehicle.json")
    v = json.load(open(vp))
    parts = {p["id"]: p for p in v["parts"]}
    if "bonnetL" in parts:
        raise SystemExit("colossus_bonnet_sides: the Colossus already has her bonnet side panels (run once)")
    lid = parts["lid"]
    piv = np.array(lid["pivot"], float)
    path = os.path.join(KIND, "parts", "lid.glb")
    j, bin_ = read_glb(path)
    keep, sides = [], {1: [], -1: []}
    for p in j["meshes"][0]["primitives"]:
        attrs = {k: (accessor(j, bin_, i), j["accessors"][i]) for k, i in p["attributes"].items()}
        tri = accessor(j, bin_, p["indices"]).reshape(-1, 3).astype(np.int64)
        pos = attrs["POSITION"][0].astype(np.float64) + piv          # the design (glTF) frame
        on = ((np.abs(pos[:, 0]) >= SKIN) & (pos[:, 1] <= TOP + 0.0005)) | ((pos[:, 1] <= FOOT) & (np.abs(pos[:, 0]) >= 0.5))
        side_of = np.sign(pos[:, 0])
        t_on = on[tri].all(axis=1)
        t_side = side_of[tri]
        for want, s in ((False, 0), (True, 1), (True, -1)):
            # (A piece right across her, the front and back skirts' edges, stays on the lid.)
            one_side = (t_side == 1).all(axis=1) | (t_side == -1).all(axis=1)
            sel = ~(t_on & one_side) if not want else (t_on & (t_side == s).all(axis=1))
            t = tri[sel]
            if not len(t):
                continue
            verts, inv = np.unique(t.reshape(-1), return_inverse=True)
            a2 = {}
            for k, (arr, tmpl) in attrs.items():
                vv = arr[verts]
                if k == "POSITION" and want:
                    hinge = np.array([s * 0.6, TOP, MID_Z])
                    vv = (vv.astype(np.float64) + piv - hinge).astype(arr.dtype)
                a2[k] = (vv, tmpl)
            (keep if not want else sides[s]).append((p["material"], a2, inv.reshape(-1)))
    left = sum(len(i) for _, _, i in keep) // 3 + sum(len(i) for s in sides for _, _, i in sides[s]) // 3
    total = sum(len(accessor(j, bin_, p["indices"])) for p in j["meshes"][0]["primitives"]) // 3
    assert left == total, (left, total)   # (every triangle somewhere: none cut across)
    write_glb(path, {"asset": j["asset"]}, keep, j["materials"])
    lo, hi = bounds(keep)
    lid["triangles"] = tris(keep)
    lid["bounds"] = {"min": [round(float(x), 4) for x in lo + piv], "max": [round(float(x), 4) for x in hi + piv]}
    at = [k for k, p in enumerate(v["parts"]) if p["id"] == "lid"][0]
    for s, pid, label in ((1, "bonnetL", "Left bonnet side panel"), (-1, "bonnetR", "Right bonnet side panel")):
        hinge = [s * 0.6, TOP, MID_Z]
        write_glb(os.path.join(KIND, "parts", pid + ".glb"), {"asset": {"generator": "Tools/vehicles/rebuild/colossus_bonnet_sides.py", "version": "2.0"}},
                  sides[s], j["materials"])
        lo, hi = bounds(sides[s])
        e = {"id": pid, "group": "part", "label": label, "file": "parts/%s.glb" % pid, "triangles": tris(sides[s]),
             "pivot": hinge, "pivotUE": [round(hinge[2] * 100, 2), round(-hinge[0] * 100, 2), round(hinge[1] * 100, 2)],
             "bounds": {"min": [round(float(x), 4) for x in lo + hinge], "max": [round(float(x), 4) for x in hi + hinge]},
             "surfaces": copy.deepcopy(lid["surfaces"]), "fixing": "bolts", "drawn": "bonnet", "mass": 14,
             "grip": [s * 0.012, -0.40, 0.0], "bolts": [[0.0, 0.0, 1.05], [0.0, 0.0, -1.05]],
             "on": [], "under": [], "open": False, "addon": False, "side": "left" if s > 0 else "right",
             "hinge": {"axis": [0, 0, -1], "openDeg": -OPEN_DEG if s > 0 else OPEN_DEG}}
        at += 1
        v["parts"].insert(at, e)
        print("%s %5d triangles, box %s to %s" % (pid, e["triangles"], e["bounds"]["min"], e["bounds"]["max"]))
    print("lid     %5d triangles left" % lid["triangles"])
    json.dump(v, open(vp, "w"), indent=1)
    open(vp, "a").write("\n")


if __name__ == "__main__":
    main()

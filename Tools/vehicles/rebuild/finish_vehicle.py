#!/usr/bin/env python3
"""Write a rebuilt truck's vehicle.json from the old one and the new meshes (Docs/VehicleRebuild.md).

Everything the game reads about a part (its name, pivot, hinge, fixings, weight, what it hangs on, its
surfaces' tags and paintability, upgrade data) is copied from Data/Vehicles/<kind>/vehicle.json as it is,
so the rebuild can't drift it by hand; only what belongs to the mesh is measured again from
Data/VehiclesRebuild/<kind>/parts/<id>.glb: `triangles`, `bounds`, and `file`. Parts with no new mesh yet
keep the old one (copied across), so a truck can be rebuilt part by part and stay whole.

    python3 Tools/vehicles/rebuild/finish_vehicle.py scout
"""
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from meshes import VEH, load_mesh  # noqa: E402

NEW = os.environ.get("DI_REBUILD_DIR") or os.path.join(os.path.dirname(VEH), "VehiclesRebuild")


def main(kind):
    old_d = os.path.join(VEH, kind)
    new_d = os.path.join(NEW, kind)
    os.makedirs(os.path.join(new_d, "parts"), exist_ok=True)
    v = json.load(open(os.path.join(old_d, "vehicle.json")))
    made = kept = 0
    total = 0
    for p in v["parts"] + v.get("levers", []):
        f = p.get("file")
        if not f:
            continue
        dst = os.path.join(new_d, f)
        if not os.path.exists(dst):
            shutil.copyfile(os.path.join(old_d, f), dst)
            kept += 1
        else:
            made += 1
        m = load_mesh(dst)
        p["triangles"] = m.triangles
        total += m.triangles * max(1, len((p.get("instances") or {}).get("matrices", [])))
        if not (p.get("instances") or p.get("onPlates")) and m.triangles:
            pv = p["pivot"]
            p["bounds"] = {"min": [round(float(m.V[:, k].min() + pv[k]), 4) for k in range(3)],
                           "max": [round(float(m.V[:, k].max() + pv[k]), 4) for k in range(3)]}
    v["triangles"] = total
    v["source"] = "Rebuilt in Blender (Tools/vehicles/rebuild, Docs/VehicleRebuild.md); contract from " + v.get("source", "")
    # (A part's own meshes that move or ride with it, a davit's boom and column, a set of chains' copies for
    # each wheel (`moving`, `onWheels`: Docs/VehicleUpgrades.md), come across too while not rebuilt: the
    # importer loads every file vehicle.json names.)
    for p in v["parts"]:
        for r in p.get("moving", []) + p.get("onWheels", []):
            f = r.get("file")
            if f and not os.path.exists(os.path.join(new_d, f)):
                shutil.copyfile(os.path.join(old_d, f), os.path.join(new_d, f))
    v["rebuild"] = {"newMeshes": made, "oldMeshes": kept}
    with open(os.path.join(new_d, "vehicle.json"), "w") as f:
        json.dump(v, f, indent=1)
        f.write("\n")
    print("%s: %d new meshes, %d still the old ones, %d triangles -> %s" % (kind, made, kept, total, os.path.relpath(new_d)))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    main(sys.argv[1])

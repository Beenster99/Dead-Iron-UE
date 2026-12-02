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
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from meshes import VEH, load_mesh  # noqa: E402

NEW = os.environ.get("DI_REBUILD_DIR") or os.path.join(os.path.dirname(VEH), "VehiclesRebuild")


def glb_json(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    return json.loads(b[20:20 + n]), b[20 + n:]


def old_materials(old_d, v):
    """{part id: {tag: material}} from the old meshes, and {tag: material} over the whole truck."""
    per, any_ = {}, {}
    for p in v["parts"] + v.get("levers", []):
        f = p.get("file")
        if not f or not os.path.exists(os.path.join(old_d, f)):
            continue
        j, _ = glb_json(os.path.join(old_d, f))
        per[p["id"]] = {m["name"]: m for m in j.get("materials", []) if m.get("name")}
        for t, m in per[p["id"]].items():
            any_.setdefault(t, m)
    return per, any_


def same_materials(path, mine, any_):
    """A rebuilt mesh's surfaces take the old truck's materials for their tags (base colour, metal,
    roughness, the glass's see-through blend): Blender exports its default grey, which Unreal draws as flat
    white and milky glass. The game's materials override them where it has its own; these are what's left."""
    j, rest = glb_json(path)
    changed = False
    for i, m in enumerate(j.get("materials", [])):
        want = mine.get(m.get("name")) or any_.get(m.get("name"))
        if want and m != want:
            j["materials"][i] = want
            changed = True
    if not changed:
        return
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + len(rest)) + struct.pack("<I4s", len(js), b"JSON") + js + rest)


def main(kind):
    old_d = os.path.join(VEH, kind)
    new_d = os.path.join(NEW, kind)
    os.makedirs(os.path.join(new_d, "parts"), exist_ok=True)
    v = json.load(open(os.path.join(old_d, "vehicle.json")))
    made = kept = 0
    total = 0
    mats, any_mats = old_materials(old_d, v)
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
            same_materials(dst, mats.get(p["id"], {}), any_mats)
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

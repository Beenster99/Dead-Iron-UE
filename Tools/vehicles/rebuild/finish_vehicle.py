#!/usr/bin/env python3
"""Write a rebuilt truck's vehicle.json from its game data and its meshes (Docs/VehicleRebuild.md).

The rebuilds are the game's only trucks now (Data/Vehicles/<kind>): this measures each part's mesh again in
place after a Blender script has written it. (Below, "old" and "new" are the same folder.)

Everything the game reads about a part (its name, pivot, hinge, fixings, weight, what it hangs on, its
surfaces' tags and paintability, upgrade data) is copied from Data/Vehicles/<kind>/vehicle.json as it is,
so the rebuild can't drift it by hand; only what belongs to the mesh is measured again from
Data/Vehicles/<kind>/parts/<id>.glb: `triangles`, `bounds`, and `file`. Parts with no new mesh yet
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

NEW = os.environ.get("DI_REBUILD_DIR") or VEH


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


# Surfaces Dead Iron's trucks never had, for the rebuild's detail (the person, 2 Dec 2026: "chrome edges"...):
# a mesh slot with no old material for its tag takes this, then the tag's colour from Data/Vehicles/index.json.
NEW_LOOKS = {
    "chrome": {"name": "chrome", "pbrMetallicRoughness": {"baseColorFactor": [0.78, 0.78, 0.8, 1], "metallicFactor": 1, "roughnessFactor": 0.12}},
    # The 1970s cab interiors (Docs/CabInteriors.md): black bakelite knobs and wheel rims, a red master key,
    # riveted aluminium data plates, the white INOP stickers.
    "bakelite": {"name": "bakelite", "pbrMetallicRoughness": {"baseColorFactor": [0.012, 0.011, 0.01, 1], "metallicFactor": 0, "roughnessFactor": 0.35}},
    "knob_red": {"name": "knob_red", "pbrMetallicRoughness": {"baseColorFactor": [0.42, 0.02, 0.015, 1], "metallicFactor": 0, "roughnessFactor": 0.35}},
    "alu_plate": {"name": "alu_plate", "pbrMetallicRoughness": {"baseColorFactor": [0.6, 0.61, 0.62, 1], "metallicFactor": 1, "roughnessFactor": 0.45}},
    "label_white": {"name": "label_white", "pbrMetallicRoughness": {"baseColorFactor": [0.82, 0.8, 0.7, 1], "metallicFactor": 0, "roughnessFactor": 0.7}},
    # Hand wear: bakelite polished brown-grey where it is held; stickers yellowed with age.
    "bakelite_worn": {"name": "bakelite_worn", "pbrMetallicRoughness": {"baseColorFactor": [0.045, 0.036, 0.03, 1], "metallicFactor": 0, "roughnessFactor": 0.18}},
    "label_faded": {"name": "label_faded", "pbrMetallicRoughness": {"baseColorFactor": [0.66, 0.6, 0.45, 1], "metallicFactor": 0, "roughnessFactor": 0.8}},
}


def added_surfaces(kind):
    """changes.json "addSurfaces": [{"part": id or "*", "tag": t, "why": ...}]: tags a rebuilt part's mesh may
    carry that the old part didn't (a chrome rim, a rubber seal); the part's surfaces gain them here, from
    Data/Vehicles/index.json, and check_rebuild.py accepts them."""
    out = []
    for p in (os.path.join(NEW, kind, "changes.json"), os.path.join(NEW, "fleet_changes.json")):
        if os.path.exists(p):
            out += json.load(open(p)).get("addSurfaces", [])
    return out


def mesh_tags(path):
    j, _ = glb_json(path)
    return [m.get("name") for m in j.get("materials", []) if m.get("name")]


def main(kind):
    old_d = os.path.join(VEH, kind)
    new_d = os.path.join(NEW, kind)
    os.makedirs(os.path.join(new_d, "parts"), exist_ok=True)
    v = json.load(open(os.path.join(old_d, "vehicle.json")))
    made = kept = 0
    total = 0
    mats, any_mats = old_materials(old_d, v)
    for t, m in NEW_LOOKS.items():
        any_mats.setdefault(t, m)
    adds = added_surfaces(kind)
    index = json.load(open(os.path.join(VEH, "index.json")))["surfaces"]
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
            have = {x["tag"] for x in p.get("surfaces", [])}
            for t in mesh_tags(dst):
                if t not in have and t in index and any(a.get("tag") == t and a.get("part") in (p["id"], "*") for a in adds):
                    surf = dict(index[t])
                    # A newly modelled slot may carry its own finish. Some
                    # older GLBs still have Blender's grey as the first use.
                    mat = mats.get(p["id"], {}).get(t) or any_mats.get(t) or {}
                    col = mat.get("pbrMetallicRoughness", {}).get("baseColorFactor")
                    if col:
                        surf["color"] = [round(c, 4) for c in col[:3]]
                    p.setdefault("surfaces", []).append(surf)
                    have.add(t)
        m = load_mesh(dst)
        p["triangles"] = m.triangles
        total += m.triangles * max(1, len((p.get("instances") or {}).get("matrices", [])))
        if not (p.get("instances") or p.get("onPlates")) and m.triangles:
            pv = p["pivot"]
            p["bounds"] = {"min": [round(float(m.V[:, k].min() + pv[k]), 4) for k in range(3)],
                           "max": [round(float(m.V[:, k].max() + pv[k]), 4) for k in range(3)]}
    v["triangles"] = total
    if not v.get("source", "").startswith("Rebuilt in Blender"):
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

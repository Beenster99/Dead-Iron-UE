#!/usr/bin/env python3
"""The estate's start barn, emptied: FredDibnah's Dutch barn (context.farm.dutch_barn) comes stacked full
of straw bales to 4.5 m, so the players couldn't start inside it. This writes the same barn with its bale
slots (fabric_*) taken out, as context.farm.dutch_barn_empty, and its entry in env_props.json (copied
from the full barn's, less the bales' mass and pieces). Plain Python; run again after
Tools/env/convert_housebuilder.py rewrites the full barn.

    python3 Tools/shed/make_empty_barn.py
"""
import json
import os
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FD = os.path.join(ROOT, "Data", "Env", "FredDibnah")
SRC_ID, DST_ID = "context.farm.dutch_barn", "context.farm.dutch_barn_empty"
DROP = ("fabric_",)


def main():
    src = os.path.join(FD, "Models", "context", SRC_ID + ".glb")
    raw = open(src, "rb").read()
    n = struct.unpack("<I", raw[12:16])[0]
    g = json.loads(raw[20:20 + n].decode("utf-8"))
    rest = raw[20 + n:]
    names = [m.get("name", "") for m in g.get("materials", [])]
    dropped, ymin = [], None
    for mesh in g["meshes"]:
        keep = []
        for p in mesh["primitives"]:
            slot = names[p["material"]] if "material" in p else ""
            if slot.startswith(DROP):
                dropped.append(slot)
            else:
                keep.append(p)
                a = g["accessors"][p["attributes"]["POSITION"]]
        mesh["primitives"] = keep
    # Bounds of what's left (from the kept primitives' accessor min/max; the converter writes them).
    lo, hi = [1e9] * 3, [-1e9] * 3
    for mesh in g["meshes"]:
        for p in mesh["primitives"]:
            a = g["accessors"][p["attributes"]["POSITION"]]
            lo = [min(x, y) for x, y in zip(lo, a["min"])]
            hi = [max(x, y) for x, y in zip(hi, a["max"])]
    g.setdefault("asset", {})["extras"] = {"derived_from": SRC_ID, "dropped_slots": dropped}
    j = json.dumps(g, separators=(",", ":")).encode("utf-8")
    j += b" " * (-len(j) % 4)
    dst = os.path.join(FD, "Models", "context", DST_ID + ".glb")
    with open(dst, "wb") as f:
        f.write(b"glTF" + struct.pack("<II", 2, 20 + len(j) + len(rest)) + struct.pack("<I", len(j)) + b"JSON" + j + rest)
    path = os.path.join(FD, "env_props.json")
    d = json.load(open(path))
    p = json.loads(json.dumps(d["props"][SRC_ID]))
    p["label"] = "Dutch barn, empty: curved roof on steel stanchions, open on every side (the players' start on the estate)"
    p["file"] = "Data/Env/FredDibnah/Models/context/%s.glb" % DST_ID
    p["asset"] = "SM_" + DST_ID.replace(".", "_")
    p["pieces"] = [x for x in p["pieces"] if not x["slot"].startswith(DROP)]
    p["slots"] = [s for s in p["slots"] if not s.startswith(DROP)]
    p["mass_kg"] = p["mass_manifest_kg"] = round(sum(x["mass_kg"] for x in p["pieces"]), 2)
    p["aabb_m"] = [[round(v, 3) for v in lo], [round(v, 3) for v in hi]]
    p["size_m"] = [round(b - a, 3) for a, b in zip(lo, hi)]
    tris = 0
    for mesh in g["meshes"]:
        for q in mesh["primitives"]:
            tris += g["accessors"][q["indices"]]["count"] // 3
    p["tris"] = tris
    d["props"][DST_ID] = p
    json.dump(d, open(path, "w"), indent=1)
    print("%s: dropped %s; %d triangles, %s to %s m, %.0f kg" % (DST_ID, dropped, tris, p["aabb_m"][0], p["aabb_m"][1], p["mass_kg"]))


if __name__ == "__main__":
    main()

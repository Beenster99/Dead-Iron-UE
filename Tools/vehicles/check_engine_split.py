#!/usr/bin/env python3
"""CI check for the engines split into the pieces that leak oil (Docs/OilLeaks.md), with no Blender:
Tools/vehicles/blender/engine_split.py wrote them, this checks they are all there and agree.

For each kind with a split engine: Dead Iron's whole engine kept at source/engine.glb; a model for each of
her engine's pieces (parts/<piece>.glb, real triangles, the surfaces vehicle.json lists); each piece in her
vehicle.json and her sim slots; and her oil sources (Data/Leaks/oil_sources.json) for all six leaks, each
starting on a piece she has.

    python3 Tools/vehicles/check_engine_split.py
"""
import json
import os
import struct
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
# Every wheeled kind with an engine (Data/Vehicles/kinds.json, the new-vehicle kit: Docs/NewVehicles.md).
KINDS = [k for k, v in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Data", "Vehicles", "kinds.json")))["kinds"].items()
         if v["class"] in ("truck", "swimmer")]
PIECES = ["engine", "cylinderHead", "rockerCover", "sump", "oilFilter", "rearSeal"]
LEAKS = ["sumpPlug", "oilFilter", "rockerCover", "sump", "rearSeal", "cylinderHead"]


def glb(path):
    with open(path, "rb") as f:
        data = f.read()
    n = struct.unpack("<I", data[12:16])[0]
    j = json.loads(data[20:20 + n])
    mats = [m.get("name", "") for m in j.get("materials", [])]
    tags, tris = set(), 0
    for p in j["meshes"][0]["primitives"]:
        tags.add(mats[p["material"]])
        tris += j["accessors"][p["indices"]]["count"] // 3
    return tags, tris


def main():
    bad = []
    oil = json.load(open(os.path.join(ROOT, "Data", "Leaks", "oil_sources.json")))
    for k in KINDS:
        kd = os.path.join(ROOT, "Data", "Vehicles", k)
        if not os.path.exists(os.path.join(kd, "source", "engine.glb")):
            bad.append("%s: no source/engine.glb (Dead Iron's whole engine)" % k)
        v = json.load(open(os.path.join(kd, "vehicle.json")))
        by = {p["id"]: p for p in v["parts"]}
        sim = json.load(open(os.path.join(ROOT, "Data", "Sim", "Vehicles", k + ".json")))
        slots = sim.get("slots", {})
        for pid in PIECES:
            p = by.get(pid)
            if not p:
                bad.append("%s: no %s in vehicle.json" % (k, pid))
                continue
            f = os.path.join(kd, p["file"])
            if not os.path.exists(f):
                bad.append("%s: %s has no model (%s)" % (k, pid, p["file"]))
                continue
            tags, tris = glb(f)
            if tris < 12:
                bad.append("%s: %s's model is next to nothing (%d triangles)" % (k, pid, tris))
            if tags != {s["tag"] for s in p.get("surfaces", [])}:
                bad.append("%s: %s's model's surfaces %s are not vehicle.json's" % (k, pid, sorted(tags)))
            if not slots.get(pid):
                bad.append("%s: no sim slot for %s" % (k, pid))
        if "wholeBounds" not in by.get("engine", {}) or "wholeMass" not in by.get("engine", {}):
            bad.append("%s: her block has lost the whole engine's box or mass" % k)
        o = oil.get(k)
        if not o:
            bad.append("%s: no oil sources" % k)
            continue
        for leak in LEAKS:
            s = o["leaks"].get(leak)
            if not s:
                bad.append("%s: no oil source for the %s leak" % (k, leak))
            elif s["part"] not in by:
                bad.append("%s: the %s leak starts on %s, which she hasn't" % (k, leak, s["part"]))
        for b in o["boxes"]:
            if b not in by:
                bad.append("%s: an oil box for %s, which she hasn't" % (k, b))
    if bad:
        sys.exit("engine split:\n  " + "\n  ".join(bad) + "\n(run Tools/vehicles/blender/engine_split.py)")
    print("engine split: %d kinds, each engine in %d pieces with models, slots and oil sources" % (len(KINDS), len(PIECES)))


if __name__ == "__main__":
    main()

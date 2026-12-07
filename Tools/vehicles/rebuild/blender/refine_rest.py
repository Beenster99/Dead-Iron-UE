"""Refine every part of a rebuilt truck that still carries the old mesh (stage B2; Docs/VehicleRebuild.md).

A truck's own script models its body, wheels and add-ons anew; the parts it leaves (axles, brakes, drive, engine
parts, small add-ons) are copied across from Data/Vehicles as they were. This takes each of those, part by
part, through kit_refine (round pieces truly round, plates chamfered; nothing moves) and writes it to
Data/VehiclesRebuild/<kind>/parts, then lists them in Data/VehiclesRebuild/<kind>/refined.json, which
check_rebuild reads beside changes.json (their boxes and outlines move by millimetres). `fixed` and `fixtures`
stay as they are (the exhaust mouths, the pieces a truck's script moves), and so does any part named in
refined.json "keep": a part whose pieces only just touched (within the floating check's 6 mm) can come apart
when its round pieces are turned true, so it keeps the old mesh until its truck's script models it.
refined.json "floating" (kept by hand, each with a why) names a part this pass showed to hang in the air that
the old truck's check had passed by chance.

Run it after the truck's own script, whenever that has rebuilt the truck from nothing:

    python3 Tools/vehicles/rebuild/blender/refine_rest.py ranger [--check]
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind ranger

--check: nothing is written; fails if a part still carries the old mesh that this would refine.
"""
import json
import os
import subprocess
import sys

import bpy  # (first: it makes bmesh and mathutils importable)

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_vehicle as kv  # noqa: E402
import kit_refine as kf  # noqa: E402

SKIP = ("fixed", "fixtures")
WHY = ("Detail (the person, 2 Dec 2026 17:49: \"more circular (not with edges) ... more details in everything\"): the old "
       "mesh refined (kit_refine.py), its round pieces truly round and its plates chamfered. Nothing moves.")


def same(a, b):
    return os.path.exists(a) and os.path.exists(b) and open(a, "rb").read() == open(b, "rb").read()


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    check = "--check" in sys.argv
    kind = args[0]
    T = kv.Truck(kind)
    listed = os.path.join(T.out, "refined.json")
    done = json.load(open(listed))["allow"] if os.path.exists(listed) else []
    was = json.load(open(listed)) if os.path.exists(listed) else {}
    keep, hangs = was.get("keep", []), was.get("floating", [])
    names = {e["part"] for e in done}
    bpy.ops.wm.read_factory_settings(use_empty=True)
    objs = {}
    for p in T.v["parts"]:
        pid, f = p["id"], p.get("file")
        if not f or pid in SKIP or pid in keep or not same(os.path.join(T.old_dir, f), os.path.join(T.out, f)):
            continue
        tally = {}
        P = T.part(pid)
        kf.refine(P, os.path.join(T.old_dir, f), tally)
        if not P.pieces or not (tally.get("round") or tally.get("chamfered")):
            continue            # nothing in it to refine: it stays the old mesh
        objs[pid] = P.build()
        if pid not in names:
            done.append({"part": pid, "fields": ["bounds", "outline"], "why": WHY})
    if check:
        if objs:
            print("%s: %d parts still carry the old mesh; run refine_rest.py %s" % (kind, len(objs), kind))
            return 1
        print("%s: nothing left to refine" % kind)
        return 0
    T.write(objs)
    if done and not any(e["part"] == "_truck" for e in done):
        done.append({"part": "_truck", "fields": ["outline"], "why": WHY})
    with open(listed, "w") as fh:
        fh.write(json.dumps({"kind": kind, "keep": keep, "floating": hangs, "allow": sorted(done, key=lambda e: e["part"])}, indent=1) + "\n")
    subprocess.check_call([sys.executable, os.path.join(HERE, "..", "finish_vehicle.py"), kind])
    print("%s: %d parts refined" % (kind, len(objs)))
    return 0


if __name__ == "__main__":
    sys.exit(main())

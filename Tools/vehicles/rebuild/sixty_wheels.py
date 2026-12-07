#!/usr/bin/env python3
"""Give the Cromarty Sixty its wheels and the surfaces its rebuilt fittings need, in today's truck
(Data/Vehicles/sixty) as well as the rebuild, then lock it again (Docs/VehicleRebuild.md).

Dead Iron drew no wheels for the Sixty: its sim rolls on six (vehicle.json `wheels`, radius 0.5), but no
part was exported for them, so in the game it stood on nothing you could see (Tools/workshop/wheel_nuts.py
NO_WHEELS). The six twin wheels made by Tools/vehicles/rebuild/blender/sixty.py are added here as parts
`wheel0`..`wheel5` with `wheel` set, so ADITruck spins, steers and settles them on the sim's wheels in either
look. They are in a group of their own, `wheels`: the Sixty has no parts that come off (Docs/Haul.md), so
they are not parts in the workshop's register nor lines in the shop.

Its rebuilt frame has real lamp lenses (red tail lamps, amber side markers) and black steel fittings, and its
fixtures rubber air hoses: those surface tags are added to `fixed` and `fixtures`.

The lock (Data/VehiclesRebuild/_lock/sixty.json) is written again from today's truck with these in it.
Run after sixty.py and before finish_vehicle.py; running it twice changes nothing.

    python3 Tools/vehicles/rebuild/sixty_wheels.py
"""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from meshes import ROOT, load_mesh  # noqa: E402

OLD = os.path.join(ROOT, "Data", "Vehicles", "sixty")
NEW = os.path.join(ROOT, "Data", "VehiclesRebuild", "sixty")
LABELS = ["Front left twin wheels", "Front right twin wheels", "Bogie front left twin wheels", "Bogie front right twin wheels",
          "Bogie rear left twin wheels", "Bogie rear right twin wheels"]
SURF = {
    "paint_trim": {"tag": "paint_trim", "finish": "paint", "paintable": True, "color": [0.4342, 0.0232, 0.0144], "metallic": 0, "roughness": 0.6},
    "raw_steel": {"tag": "raw_steel", "finish": "cat_raw_steel", "paintable": False, "color": [0.2582, 0.2789, 0.2961], "metallic": 1, "roughness": 0.55},
    "rubber": {"tag": "rubber", "finish": "cat_rubber", "paintable": False, "color": [0.0137, 0.0144, 0.0152], "metallic": 0, "roughness": 0.9},
    "black_metal": {"tag": "black_metal", "finish": "cat_black_metal", "paintable": False, "color": [0.0075, 0.008, 0.0086], "metallic": 0.6, "roughness": 0.6},
    "lamp_red": {"tag": "lamp_red", "finish": "lens_red", "paintable": False, "color": [0.2705, 0.0242, 0.016], "metallic": 0, "roughness": 0.1},
    "lamp_lens": {"tag": "lamp_lens", "finish": "lens", "paintable": False, "color": [0.8148, 0.7682, 0.5841], "metallic": 0, "roughness": 0.1},
    "lamp_amber": {"tag": "lamp_amber", "finish": "lens_amber", "paintable": False, "color": [0.5841, 0.2346, 0.016], "metallic": 0, "roughness": 0.1},
}
ADD_TAGS = {"fixed": ["black_metal", "lamp_amber", "lamp_lens", "lamp_red"], "fixtures": ["black_metal", "rubber"]}   # (as sixty.py EXTRA_TAGS)


def pivot_ue(p):
    return [round(p[2] * 100, 4) + 0.0, round(-p[0] * 100, 4) + 0.0, round(p[1] * 100, 4) + 0.0]


def main():
    vp = os.path.join(OLD, "vehicle.json")
    v = json.load(open(vp))
    by = {p["id"]: p for p in v["parts"]}
    for pid, tags in ADD_TAGS.items():
        have = {s["tag"] for s in by[pid]["surfaces"]}
        by[pid]["surfaces"] += [dict(SURF[t]) for t in tags if t not in have]
        by[pid]["surfaces"].sort(key=lambda s: s["tag"])
    for i, w in enumerate(v["wheels"]):
        pid = "wheel%d" % i
        src = os.path.join(NEW, "parts", pid + ".glb")
        if not os.path.exists(src):
            raise SystemExit("no %s: run Tools/vehicles/rebuild/blender/sixty.py first" % os.path.relpath(src, ROOT))
        shutil.copyfile(src, os.path.join(OLD, "parts", pid + ".glb"))
        pv = [w[0], 0.5, w[2]]
        m = load_mesh(src)
        e = {"id": pid, "group": "wheels", "label": LABELS[i], "file": "parts/%s.glb" % pid, "triangles": m.triangles,
             "pivot": pv, "pivotUE": pivot_ue(pv),
             "bounds": {"min": [round(float(m.V[:, k].min() + pv[k]), 4) for k in range(3)],
                        "max": [round(float(m.V[:, k].max() + pv[k]), 4) for k in range(3)]},
             "surfaces": [dict(SURF[t]) for t in ("paint_trim", "raw_steel", "rubber")],
             "wheel": i, "side": "left" if w[0] > 0 else "right"}
        if pid in by:
            by[pid].update(e)
        else:
            v["parts"].append(e)
            by[pid] = e
    v["triangles"] = sum(p.get("triangles", 0) for p in v["parts"])
    with open(vp, "w") as f:
        json.dump(v, f, indent=1)
        f.write("\n")
    ip = os.path.join(ROOT, "Data", "Vehicles", "index.json")
    idx = json.load(open(ip))
    idx["kinds"]["sixty"]["parts"] = sum(1 for p in v["parts"] if not p.get("addon"))
    idx["kinds"]["sixty"]["triangles"] = v["triangles"]
    with open(ip, "w") as f:
        json.dump(idx, f, indent=1)
        f.write("\n")
    print("sixty: %d wheels, surfaces added to %s" % (len(v["wheels"]), ", ".join(ADD_TAGS)))
    subprocess.check_call([sys.executable, os.path.join(HERE, "check_rebuild.py"), "--lock", "sixty"])


if __name__ == "__main__":
    main()

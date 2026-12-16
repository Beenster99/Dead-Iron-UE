"""Checks the scrap skip's and skip lorry's models (Data/Scrap/Models, made by Tools/scrap/blender_scrap.py, which
needs Blender) without Blender, for CI (Docs/Scrap.md):

  - every model models.json lists is there, with the triangles and bounds it lists (so a model and the record of it
    can't drift apart: the game's lift geometry, SimTest/Scrap, is checked against models.json);
  - every slot is a shed prop material (Data/Env/TorqueShed/Props/materials.json: Tools/shed/ue_shed.py gives each
    slot its material by name, and an unknown one draws as the checker);
  - every primitive has UV0 (box-mapped in metres, as the props' materials expect) and normals;
  - no two faces lie in one plane, facing the same way and overlapping (they z-fight).

    python3 Tools/scrap/check_scrap_models.py
"""
import json
import os
import sys

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "Tools", "map"))
sys.path.insert(0, os.path.join(ROOT, "Tools", "shed"))
from glb import accessor, read_glb  # noqa: E402
from meshkit import check_coplanar  # noqa: E402

MODELS = os.path.join(ROOT, "Data", "Scrap", "Models")


def main():
    rec = json.load(open(os.path.join(MODELS, "models.json")))["models"]
    mats = json.load(open(os.path.join(ROOT, "Data", "Env", "TorqueShed", "Props", "materials.json")))["materials"]
    bad = []
    for mid, m in sorted(rec.items()):
        path = os.path.join(MODELS, mid + ".glb")
        if not os.path.exists(path):
            bad.append("%s: no %s" % (mid, os.path.relpath(path, ROOT)))
            continue
        js, bin_ = read_glb(path)
        names = [x.get("name", "") for x in js.get("materials", [])]
        tris = []
        slots = set()
        for mesh in js["meshes"]:
            for p in mesh["primitives"]:
                a = p["attributes"]
                if "TEXCOORD_0" not in a or "NORMAL" not in a:
                    bad.append("%s: a primitive without UV0 or normals" % mid)
                pos = accessor(js, bin_, a["POSITION"]).astype(np.float64)
                idx = accessor(js, bin_, p["indices"]).astype(np.int64).reshape(-1, 3)
                tris.append(pos[idx])
                if p.get("material") is not None:
                    slots.add(names[p["material"]])
        t = np.concatenate(tris) if tris else np.zeros((0, 3, 3))
        unknown = sorted(s for s in slots if s not in mats)
        if unknown:
            bad.append("%s: slots with no shed prop material: %s" % (mid, ", ".join(unknown)))
        if sorted(slots) != sorted(m["slots"]):
            bad.append("%s: slots %s, models.json says %s" % (mid, sorted(slots), sorted(m["slots"])))
        if len(t) != m["triangles"]:
            bad.append("%s: %d triangles, models.json says %d" % (mid, len(t), m["triangles"]))
        # (glTF is y up, -z forward; models.json is Blender's frame: z up, front -y.)
        pts = t.reshape(-1, 3)
        lo = np.array([pts[:, 0].min(), -pts[:, 2].max(), pts[:, 1].min()])
        hi = np.array([pts[:, 0].max(), -pts[:, 2].min(), pts[:, 1].max()])
        if np.abs(lo - np.array(m["min_m"])).max() > 0.002 or np.abs(hi - np.array(m["max_m"])).max() > 0.002:
            bad.append("%s: bounds %s..%s, models.json says %s..%s" % (mid, lo.round(3).tolist(), hi.round(3).tolist(), m["min_m"], m["max_m"]))
        n = check_coplanar(t)
        if n:
            bad.append("%s: %d pairs of coplanar overlapping faces (they z-fight)" % (mid, n))
        print("%-18s %6d triangles, %d slots, coplanar pairs %d" % (mid, len(t), len(slots), n))
    for b in bad:
        print("FAIL " + b)
    print("scrap models: " + ("FAILED" if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

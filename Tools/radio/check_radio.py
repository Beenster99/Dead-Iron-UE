#!/usr/bin/env python3
"""The CB sets' models and where they go, checked without Unreal (CI: .github/workflows/radio.yml;
Docs/Director.md "The sets"). For each set in Data/Radio/Models/models.json: every LOD is there; LOD0 carries
the three baked maps Tools/radio/ue_import_radio.py takes out of it, and its colour isn't blank; the shed's set
stays in front of the wall and the cab's hangs below its bracket's top.
Then Data/Radio/cab_sets.json is what Tools/radio/place_cab_sets.py finds in each kind's real model now.
Ends "CB SETS: PASS" or "CB SETS: FAILED".

    python3 Tools/radio/check_radio.py      (needs Pillow and numpy)
"""
import json
import os
import struct
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "Tools", "tools"))
import check_tool_textures as C  # noqa: E402

DATA = os.path.join(ROOT, "Data", "Radio", "Models")


def positions(path):
    """The min and max of every POSITION accessor in a .glb (glTF: y up, metres; Blender x is glTF x,
    Blender y is glTF -z, Blender z is glTF y)."""
    raw = open(path, "rb").read()
    n = struct.unpack("<I", raw[12:16])[0]
    g = json.loads(raw[20:20 + n].decode("utf-8"))
    lo, hi = [1e9] * 3, [-1e9] * 3
    for m in g.get("meshes", []):
        for p in m["primitives"]:
            a = g["accessors"][p["attributes"]["POSITION"]]
            lo = [min(x, y) for x, y in zip(lo, a["min"])]
            hi = [max(x, y) for x, y in zip(hi, a["max"])]
    return lo, hi


def main():
    sets = json.load(open(os.path.join(DATA, "models.json")))["sets"]
    errors = []
    if sorted(sets) != ["cab", "shed"]:
        errors.append("models.json has %s, not cab and shed" % sorted(sets))
    for sid, rec in sorted(sets.items()):
        for key in ("lod0", "lod1", "lod2"):
            if not os.path.exists(os.path.join(DATA, rec[key])):
                errors.append("%s: %s missing" % (sid, rec[key]))
        path = os.path.join(DATA, rec["lod0"])
        if not os.path.exists(path):
            continue
        ims, base = C.images(path)
        img = rec["images"]
        missing = [k for k in ("colour", "orm", "normal") if "%s_%s" % (img, k) not in ims]
        if missing:
            errors.append("%s: LOD0 lacks %s (has %s)" % (sid, ", ".join(missing), ", ".join(sorted(ims))))
            continue
        if not any(base):
            errors.append("%s: no base colour texture" % sid)
        rgb = np.asarray(ims[img + "_colour"], dtype=np.float32) / 255.0
        lum = float((rgb @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)).mean())
        white = float((rgb.min(2) > 0.92).mean())
        line = "%s: %d triangles, colour %dx%d, mean %.2f, %.0f%% white" % (sid, rec["triangles"][0], rgb.shape[1], rgb.shape[0], lum, 100 * white)
        if lum > 0.85 or white > 0.5:
            errors.append(line + " (blank?)")
        lo, hi = positions(path)
        if sid == "shed" and lo[0] < -0.001:
            errors.append("shed: goes %.1f mm into the wall (Blender x < 0)" % (-lo[0] * 1000))
        if sid == "cab" and hi[1] > 0.001:
            errors.append("cab: comes %.1f mm up over its bracket's top (Blender z > 0)" % (hi[1] * 1000))
        size = max(h - l for l, h in zip(lo, hi))
        if size > 0.9:
            errors.append("%s: %.2f m across: not real size?" % (sid, size))
        print(line + ", %.2f m across" % size)
    r = subprocess.run([sys.executable, os.path.join(HERE, "place_cab_sets.py"), "--check"], capture_output=True, text=True)
    print(r.stdout.rstrip())
    if r.returncode != 0:
        errors.append("Data/Radio/cab_sets.json: place_cab_sets.py --check failed")
    for e in errors:
        print("error: " + e)
    print("CB SETS: " + ("FAILED" if errors else "PASS"))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())

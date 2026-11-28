#!/usr/bin/env python3
"""The engine crane's model, checked without Unreal (CI: .github/workflows/crane.yml). For every part in
Data/Crane/crane.json: its three LOD .glb files are there, LOD0 carries the three maps
ue_import_crane.py takes out of it (crane_<part>_colour, _orm, _normal), the colour map isn't blank,
the frame and boom read orange and the ram's body a paler orange, and LOD1/LOD2 really are lighter.
Ends "CRANE MODEL: PASS" or "CRANE MODEL: FAILED".

    python3 Tools/crane/check_crane.py      (needs Pillow and numpy)
"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "Tools", "tools"))
from check_tool_textures import hue_share, images  # noqa: E402

DATA = os.path.join(ROOT, "Data", "Crane")
PARTS = ["frame", "boom", "ramBody", "ramRod", "pump", "tackle", "castor", "wheel"]
# (hue range, least share of the colour map, saturation at least)
ORANGE = {"frame": ((10, 32), 0.30), "boom": ((10, 32), 0.20), "ramBody": ((14, 42), 0.30)}


def mean_hue_sat(rgb, lo, hi):
    a = rgb.reshape(-1, 3)
    mx, mn = a.max(1), a.min(1)
    d = np.where(mx - mn > 0, mx - mn, 1.0)
    r, g, b = a[:, 0], a[:, 1], a[:, 2]
    h = np.where(mx == r, 60 * (((g - b) / d) % 6), np.where(mx == g, 60 * ((b - r) / d + 2), 60 * ((r - g) / d + 4)))
    keep = (mx > 0.12) & (mx - mn >= 0.35 * mx) & (h >= lo) & (h <= hi)
    if not keep.any():
        return 0.0, 0.0
    return float(h[keep].mean()), float(((mx - mn) / np.maximum(mx, 1e-6))[keep].mean())


def main():
    rig = json.load(open(os.path.join(DATA, "crane.json")))
    parts = rig.get("parts", {})
    errors = []
    hues = {}
    for p in PARTS:
        rec = parts.get(p)
        if not rec:
            errors.append("%s: not in crane.json" % p)
            continue
        for key in ("lod0", "lod1", "lod2"):
            if not os.path.exists(os.path.join(DATA, rec[key])):
                errors.append("%s: %s missing" % (p, rec[key]))
        tri = rec.get("triangles", [0, 0, 0])
        if not (tri[0] > tri[1] > tri[2] > 0):
            errors.append("%s: LOD triangles %s don't fall" % (p, tri))
        ims, base = images(os.path.join(DATA, rec["lod0"]))
        missing = [k for k in ("colour", "orm", "normal") if "crane_%s_%s" % (p, k) not in ims]
        if missing:
            errors.append("%s: LOD0 lacks %s (has %s)" % (p, ", ".join(missing), ", ".join(sorted(ims))))
            continue
        if not any(base):
            errors.append("%s: LOD0's material has no base colour texture" % p)
        rgb = np.asarray(ims["crane_%s_colour" % p], dtype=np.float32) / 255.0
        lum = float((rgb @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)).mean())
        white = float((rgb.min(2) > 0.92).mean())
        line = "%s: %d/%d/%d triangles, colour %dx%d, mean %.2f, %.0f%% white" % (p, tri[0], tri[1], tri[2], rgb.shape[1], rgb.shape[0], lum, 100 * white)
        if lum > 0.85 or white > 0.5:
            errors.append(line + " (blank?)")
        if p in ORANGE:
            (lo, hi), least = ORANGE[p]
            share = hue_share(rgb, lo, hi)
            hues[p] = mean_hue_sat(rgb, lo, hi)
            line += ", %.0f%% orange (hue %.0f, saturation %.2f)" % (100 * share, hues[p][0], hues[p][1])
            if share < least:
                errors.append("%s: only %.0f%% of its colour map is orange (needs %.0f%%)" % (p, 100 * share, 100 * least))
        print(line)
    if "frame" in hues and "ramBody" in hues:
        # The ram is the paler orange: yellower or less saturated than the frame.
        (hf, sf), (hr, sr) = hues["frame"], hues["ramBody"]
        if not (hr > hf + 2 or sr < sf - 0.05):
            errors.append("the ram (hue %.0f, sat %.2f) isn't paler than the frame (hue %.0f, sat %.2f)" % (hr, sr, hf, sf))
    for e in errors:
        print("error: " + e)
    print("CRANE MODEL: " + ("FAILED" if errors else "PASS"))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())

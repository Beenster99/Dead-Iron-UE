#!/usr/bin/env python3
"""The hand tools' baked looks, checked without Unreal (CI: .github/workflows/tools.yml). For every tool in
Data/Tools/tools.json: its LOD0 .glb carries the three maps ue_import_tools.py takes out of it
(<id>_colour, <id>_orm, <id>_normal), and the colour map isn't blank white (0.2.0's tools came out white
in the game). The meter's holster must read yellow, the screwdriver's handle and the torque wrench's housing red, as in Docs/Tools.md.
Ends "TOOL TEXTURES: PASS" or "TOOL TEXTURES: FAILED".

    python3 Tools/tools/check_tool_textures.py      (needs Pillow and numpy)
"""
import io
import json
import os
import struct
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DATA = os.path.join(ROOT, "Data", "Tools")
# Tools whose paint is a colour: (name, hue range in degrees (lo > hi wraps through red), least share).
TINTS = {"multimeter": ("yellow", (35, 70), 0.15), "screwdriver": ("red", (340, 20), 0.05), "spanner": ("red", (340, 20), 0.08)}


def images(path):
    raw = open(path, "rb").read()
    n = struct.unpack("<I", raw[12:16])[0]
    g = json.loads(raw[20:20 + n].decode("utf-8"))
    rest = raw[20 + n:]
    blob = rest[8:8 + struct.unpack("<I", rest[0:4])[0]]
    out = {}
    for im in g.get("images", []):
        bv = g["bufferViews"][im["bufferView"]]
        start = bv.get("byteOffset", 0)
        out[im.get("name", "")] = Image.open(io.BytesIO(blob[start:start + bv["byteLength"]])).convert("RGB")
    base = [m.get("pbrMetallicRoughness", {}).get("baseColorTexture") for m in g.get("materials", [])]
    return out, base


def hue_share(rgb, lo, hi, sat_min=0.35):
    a = rgb.reshape(-1, 3)
    mx, mn = a.max(1), a.min(1)
    ok = (mx > 0.12) & (mx - mn >= sat_min * mx)
    d = np.where(mx - mn > 0, mx - mn, 1.0)
    r, g, b = a[:, 0], a[:, 1], a[:, 2]
    h = np.where(mx == r, 60 * (((g - b) / d) % 6), np.where(mx == g, 60 * ((b - r) / d + 2), 60 * ((r - g) / d + 4)))
    inside = (h >= lo) & (h <= hi) if lo <= hi else (h >= lo) | (h <= hi)
    return float((ok & inside).mean())


def main():
    tools = json.load(open(os.path.join(DATA, "tools.json")))["tools"]
    errors = []
    for tid, rec in sorted(tools.items()):
        for key in ("lod0", "lod1", "lod2"):
            if not os.path.exists(os.path.join(DATA, rec[key])):
                errors.append("%s: %s missing" % (tid, rec[key]))
        ims, base = images(os.path.join(DATA, rec["lod0"]))
        missing = [k for k in ("colour", "orm", "normal") if "%s_%s" % (tid, k) not in ims]
        if missing:
            errors.append("%s: LOD0 lacks %s (has %s)" % (tid, ", ".join(missing), ", ".join(sorted(ims))))
            continue
        if not any(base):
            errors.append("%s: LOD0's material has no base colour texture" % tid)
        rgb = np.asarray(ims[tid + "_colour"], dtype=np.float32) / 255.0
        lum = float((rgb @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)).mean())
        white = float((rgb.min(2) > 0.92).mean())
        line = "%s: colour %dx%d, mean %.2f, %.0f%% white" % (tid, rgb.shape[1], rgb.shape[0], lum, 100 * white)
        if lum > 0.85 or white > 0.5:
            errors.append(line + " (blank?)")
        if tid in TINTS:
            name, (lo, hi), least = TINTS[tid]
            share = hue_share(rgb, lo, hi)
            line += ", %.0f%% %s" % (100 * share, name)
            if share < least:
                errors.append("%s: only %.0f%% of its colour map is %s (needs %.0f%%)" % (tid, 100 * share, name, 100 * least))
        print(line)
    for e in errors:
        print("error: " + e)
    print("TOOL TEXTURES: " + ("FAILED" if errors else "PASS"))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""The work lights' models and data, checked without Unreal (CI: .github/workflows/lights.yml; Docs/Lights.md).
For every light in Data/Lights/models.json: its body and head LOD0 .glb carry the three baked maps
Tools/lights/ue_import_lights.py takes out of them, the colour isn't blank white, the tripod's legs read
yellow; every LOD and the lens are there; the head and lens sit on their
pivot (their origin) and the body stands on the floor; models.json and lights.json name the same kinds; each
has a lead_m (where its lead leaves it) near its body; the plug and wall socket fittings are there with their
maps, the plug about a 13 A plug's size with its cord point, the socket with two outlets on its face.
Ends "WORK LIGHTS: PASS" or "WORK LIGHTS: FAILED".

    python3 Tools/lights/check_lights.py      (needs Pillow and numpy)
"""
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "Tools", "tools"))
import check_tool_textures as C  # noqa: E402

DATA = os.path.join(ROOT, "Data", "Lights")
TINTS = {"tripod": ("yellow", (35, 65), 0.04)}


def positions(path):
    """The min and max of every POSITION accessor in a .glb (glTF: y up, metres)."""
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
    models = json.load(open(os.path.join(DATA, "models.json")))["lights"]
    kinds = json.load(open(os.path.join(DATA, "lights.json")))["kinds"]
    errors = []
    if sorted(models) != sorted(kinds):
        errors.append("models.json has %s, lights.json %s" % (sorted(models), sorted(kinds)))
    for lid, rec in sorted(models.items()):
        k = kinds.get(lid, {})
        # A mast light: its mast and folded meshes are there, and lights.json's lamps, hook and switch are the model's.
        if "mastMaxCm" in k:
            for piece in ("mast", "packed"):
                if piece not in rec["pieces"]:
                    errors.append("%s: lights.json gives it a mast but models.json has no '%s' piece" % (lid, piece))
            want = sorted([round(v * 100.0, 1) for v in p] for p in rec.get("lamps_m", []))
            have = sorted([round(float(v), 1) for v in p] for p in k.get("lamps", []))
            if want != have:
                errors.append("%s: lights.json lamps %s are not the model's %s" % (lid, have, want))
            hook = [round(v * 100.0, 1) for v in rec.get("hook_m", [])]
            if hook != [round(float(v), 1) for v in k.get("hookCm", [])]:
                errors.append("%s: lights.json hookCm %s is not the model's %s" % (lid, k.get("hookCm"), hook))
            if rec.get("lead_m", [0, 0, 0])[2] < 0.5:
                errors.append("%s: its lead leaves it %.2f m up: it would lie through the floor" % (lid, rec["lead_m"][2]))
        for piece in ("body", "head", "mast", "packed"):
            pr = rec["pieces"].get(piece)
            if not pr:
                continue
            for key in ("lod0", "lod1", "lod2"):
                if not os.path.exists(os.path.join(DATA, pr[key])):
                    errors.append("%s %s: %s missing" % (lid, piece, pr[key]))
            ims, base = C.images(os.path.join(DATA, pr["lod0"]))
            img = pr["images"]
            missing = [k for k in ("colour", "orm", "normal") if "%s_%s" % (img, k) not in ims]
            if missing:
                errors.append("%s %s: LOD0 lacks %s (has %s)" % (lid, piece, ", ".join(missing), ", ".join(sorted(ims))))
                continue
            if not any(base):
                errors.append("%s %s: no base colour texture" % (lid, piece))
            rgb = np.asarray(ims[img + "_colour"], dtype=np.float32) / 255.0
            lum = float((rgb @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)).mean())
            white = float((rgb.min(2) > 0.92).mean())
            line = "%s %s: colour %dx%d, mean %.2f, %.0f%% white" % (lid, piece, rgb.shape[1], rgb.shape[0], lum, 100 * white)
            if lum > 0.85 or white > 0.5:
                errors.append(line + " (blank?)")
            if piece == "body" and lid in TINTS:
                name, (lo, hi), least = TINTS[lid]
                share = C.hue_share(rgb, lo, hi)
                line += ", %.0f%% %s" % (100 * share, name)
                if share < least:
                    errors.append("%s: only %.0f%% of its body's colour map is %s (needs %.0f%%)" % (lid, 100 * share, name, 100 * least))
            print(line)
        lens = os.path.join(DATA, rec["pieces"]["lens"]["lod0"])
        if not os.path.exists(lens):
            errors.append("%s: no lens %s" % (lid, lens))
            continue
        # glTF is y up: Blender's z is the glTF's y.
        blo, bhi = positions(os.path.join(DATA, rec["pieces"]["body"]["lod0"]))
        if abs(blo[1]) > 0.002:
            errors.append("%s: its body's feet are at %.3f m, not on the floor (0)" % (lid, blo[1]))
        h = float(kinds.get(lid, {}).get("heightCm", 0)) / 100.0
        if h and abs(bhi[1] - h) > 0.25:
            print("  (%s: body %.2f m tall, lights.json heightCm %.2f m)" % (lid, bhi[1], h))
        for piece in ("head", "lens"):
            path = os.path.join(DATA, rec["pieces"][piece]["lod0"])
            lo, hi = positions(path)
            reach = max(max(abs(v) for v in lo), max(abs(v) for v in hi))
            if reach > 0.8:
                errors.append("%s %s: reaches %.2f m from its origin: not centred on the pivot?" % (lid, piece, reach))
        pz = rec["pivot_m"][2]
        top = pz + positions(os.path.join(DATA, rec["pieces"]["head"]["lod0"]))[1][1]
        if h and top > h + 0.05:
            errors.append("%s: stands %.2f m tall with its head up, lights.json says %.2f m (heightCm)" % (lid, top, h))
        lead = rec.get("lead_m")
        if not lead:
            errors.append("%s: no lead_m (where its lead leaves it)" % lid)
        else:
            # glTF (x, y up, z) is Blender (x, z, -y).
            out = max(blo[0] - lead[0], lead[0] - bhi[0], blo[2] - (-lead[1]), (-lead[1]) - bhi[2], blo[1] - lead[2], lead[2] - bhi[1])
            if out > 0.05:
                errors.append("%s: its lead leaves %.2f m outside its body" % (lid, out))
    fit = json.load(open(os.path.join(DATA, "models.json"))).get("fittings", {})
    for fid in ("plug", "wall_socket"):
        rec = fit.get(fid)
        if not rec:
            errors.append("no '%s' fitting in models.json" % fid)
            continue
        path = os.path.join(DATA, rec["lod0"])
        if not os.path.exists(path):
            errors.append("%s: %s missing" % (fid, rec["lod0"]))
            continue
        ims, base = C.images(path)
        missing = [k for k in ("colour", "orm", "normal") if "%s_%s" % (rec["images"], k) not in ims]
        if missing:
            errors.append("%s: lacks %s" % (fid, ", ".join(missing)))
        lo, hi = positions(path)
        size = [h - l for l, h in zip(lo, hi)]
        print("%s: %.0f x %.0f x %.0f mm" % (fid, 1000 * size[0], 1000 * size[2], 1000 * size[1]))
        if fid == "plug":
            if not (0.03 < max(size) < 0.09):
                errors.append("plug: %.0f mm at its largest, not a 13 A plug's size" % (1000 * max(size)))
            if len(rec.get("cord_m", [])) != 3:
                errors.append("plug: no cord_m")
        else:
            if len(rec.get("outlets_m", [])) != 2:
                errors.append("wall_socket: %d outlets, not 2" % len(rec.get("outlets_m", [])))
            if not (0.12 < max(size) < 0.20):
                errors.append("wall_socket: %.0f mm wide, not a double socket's" % (1000 * max(size)))
    for e in errors:
        print("error: " + e)
    print("WORK LIGHTS: " + ("FAILED" if errors else "PASS"))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""The small fittings' models, checked without Unreal (CI: .github/workflows/tools.yml; Docs/Tools.md
"Fittings"). For each piece in Data/Fittings/fittings.json: its LODs are there, LOD0 carries the three baked
maps Tools/fittings/ue_import_fittings.py takes out of it and its colour isn't blank (a plain piece: LOD0
alone), its .glb's size is its record's, it had no z-fighting; and every fitting the code loads by name in
Source/DeadIron (DIFittings::Mesh) names a piece whose asset is SM_<Name>, with every socket the code asks of it.
Ends "FITTINGS: PASS" or "FITTINGS: FAILED".

    python3 Tools/fittings/check_fittings.py      (needs Pillow and numpy)
"""
import json
import os
import re
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "Tools", "tools"))
import check_tool_textures as C  # noqa: E402

DATA = os.path.join(ROOT, "Data", "Fittings")
SRC = os.path.join(ROOT, "Source", "DeadIron")
# DIFittings::Mesh(TEXT("Name")), and the two helpers that pass a name on to it (Fix/DIHandLevers' Shape,
# Haul/DITruckRamps' NewPiece).
MESH = re.compile(r'(?:DIFittings::Mesh\(|\bShape\(T, |\bNewPiece\(TEXT\("\w+"\), )TEXT\("(\w+)"\)')
# Sockets the code finds by name on a fitting (DIFittings::At or a cable's end), by asset.
SOCKETS = {
    "SM_WinchBox": ["Pivot"],
    "SM_MigTorch": ["Lead"],
    "SM_AirlinePlug": ["Hose"],
    "SM_ChargerClampRed": ["Lead", "Grip", "Hang"],
    "SM_ChargerClampBlack": ["Lead", "Grip", "Hang"],
}


def bounds(path):
    """Blender-frame min and max (m) of every POSITION accessor in a .glb (glTF is y up: Blender x is glTF x,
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
    return [lo[0], -hi[2], lo[1]], [hi[0], -lo[2], hi[1]]


def main():
    index = json.load(open(os.path.join(DATA, "fittings.json")))["pieces"]
    errors = []
    if not os.path.exists(os.path.join(DATA, "axis_probe.glb")):
        errors.append("Data/Fittings/axis_probe.glb missing (the importer measures the glTF axes on it)")
    by_asset = {rec["asset"]: pid for pid, rec in index.items()}
    for pid, rec in sorted(index.items()):
        plain = rec.get("plain", False)
        for key in ("lod0",) if plain else ("lod0", "lod1", "lod2"):
            if not os.path.exists(os.path.join(DATA, rec.get(key, "?"))):
                errors.append("%s: %s missing" % (pid, rec.get(key)))
        path = os.path.join(DATA, rec["lod0"])
        if not os.path.exists(path):
            continue
        if rec.get("zFighting", 0):
            errors.append("%s: %d z-fighting faces" % (pid, rec["zFighting"]))
        lo, hi = bounds(path)
        want_lo, want_hi = rec["bounds_m"]["min"], rec["bounds_m"]["max"]
        if any(abs(a - b) > 0.002 for a, b in zip(lo + hi, want_lo + want_hi)):
            errors.append("%s: .glb spans %s..%s m, its record says %s..%s" % (
                pid, ["%.3f" % v for v in lo], ["%.3f" % v for v in hi], want_lo, want_hi))
        size = max(h - l for l, h in zip(lo, hi))
        line = "%s (%s): %.3f m across" % (pid, rec["asset"], size)
        if size > 3.0:
            errors.append(line + ": not real size?")
        if not plain:
            ims, base = C.images(path)
            img = rec["images"]
            missing = [k for k in ("colour", "orm", "normal") if "%s_%s" % (img, k) not in ims]
            if missing:
                errors.append("%s: LOD0 lacks %s (has %s)" % (pid, ", ".join(missing), ", ".join(sorted(ims))))
                continue
            if not any(base):
                errors.append("%s: no base colour texture" % pid)
            rgb = np.asarray(ims[img + "_colour"], dtype=np.float32) / 255.0
            lum = float((rgb @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)).mean())
            white = float((rgb.min(2) > 0.92).mean())
            line += ", %d triangles, colour %dx%d, mean %.2f" % (rec["triangles"][0], rgb.shape[1], rgb.shape[0], lum)
            # (A bright colour is right on bare polished metal, the jack's chrome ram: its ORM's metallic says so.)
            metal = float((np.asarray(ims[img + "_orm"], dtype=np.float32)[..., 2] / 255.0).mean())
            if (lum > 0.85 or white > 0.5) and metal < 0.8:
                errors.append(line + " (blank?)")
            elif white > 0.5:
                line += " (bright metal, metallic %.2f)" % metal
        print(line)
    used = set()
    for base, _, files in os.walk(SRC):
        for f in files:
            if f.endswith(".cpp"):
                used.update(MESH.findall(open(os.path.join(base, f), encoding="utf-8", errors="ignore").read()))
    for name in sorted(used):
        asset = "SM_" + name
        if asset not in by_asset:
            errors.append("the code loads /Game/Fittings/%s, which no piece in fittings.json makes" % asset)
            continue
        have = index[by_asset[asset]].get("sockets_m", {})
        for s in SOCKETS.get(asset, []):
            if s not in have:
                errors.append("%s: the code asks for socket %s; it has %s" % (asset, s, sorted(have)))
    unused = sorted(a for a in by_asset if a[3:] not in used)
    if unused:
        errors.append("made but drawn by nothing: %s" % ", ".join(unused))
    if errors:
        print("FITTINGS: FAILED")
        print("\n".join("  " + e for e in errors))
        sys.exit(1)
    print("FITTINGS: PASS (%d pieces, %d loaded by the game)" % (len(index), len(used)))


if __name__ == "__main__":
    main()

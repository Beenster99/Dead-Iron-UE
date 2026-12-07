"""Rust boxes the right way up in Blender-made truck parts (Docs/Condition.md).

A part's rust box (how far each corner is from its piece's edges, m) rides in TEXCOORD_1 (lo, hi along its
longest way) and TEXCOORD_2 (the same along its middle way). The game reads them as they are in the .glb
(Sim/Workshop ReadGlb for the welder; the importer hands them to the paint unchanged). Blender's glTF
exporter turns every UV map's v over (1 - v), so the rebuild's parts (Tools/vehicles/rebuild/blender/
kit_vehicle.py) came out with 1 - hi in place of hi: on a panel longer than a metre that is below 0, every
corner reads as an edge and the rules' rust and rust-through land in the wrong places (build 26: "I can't
see any holes to fix with my welder or filler").

kit_vehicle.py now writes 1 - hi so the exporter's turn lands it right. This puts the parts already made
right: a part whose triangles keep lo - v the same across each one (v = 1 - hi) has v turned back.

    python3 Tools/vehicles/rebuild/rust_boxes.py           # fix every part under Data/VehiclesRebuild, Data/Vehicles
    python3 Tools/vehicles/rebuild/rust_boxes.py --check   # fail if any part's boxes are upside down
"""
import glob
import json
import os
import struct
import sys

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))


def read(path):
    b = open(path, "rb").read()
    jl = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + jl])
    bl = struct.unpack("<I", b[20 + jl:24 + jl])[0]
    return b, j, 20 + jl + 8, bl


def view(b, j, start, i):
    """(byte offsets of each element, the accessor's count) for float VEC2 accessor i."""
    a = j["accessors"][i]
    if a["type"] != "VEC2" or a["componentType"] != 5126:
        return None
    v = j["bufferViews"][a["bufferView"]]
    off = start + v.get("byteOffset", 0) + a.get("byteOffset", 0)
    st = v.get("byteStride", 0) or 8
    return off, st, a["count"]


def floats(b, off, st, n):
    raw = np.frombuffer(b, dtype=np.uint8, count=st * (n - 1) + 8, offset=off)
    idx = (np.arange(n) * st)[:, None] + np.arange(8)[None, :]
    return raw[idx].copy().view(np.float32).reshape(n, 2)


def indices(b, j, start, i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    dt = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32}[a["componentType"]]
    return np.frombuffer(b, dtype=dt, count=a["count"], offset=start + v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, 3)


def upside_down(b, j, start):
    """Whether its rust boxes are turned over: triangles whose lo - v holds vs lo + v holds."""
    ok = flip = 0
    for me in j.get("meshes", []):
        for p in me["primitives"]:
            at = p["attributes"]
            if "TEXCOORD_1" not in at or "indices" not in p:
                continue
            w = view(b, j, start, at["TEXCOORD_1"])
            if not w:
                continue
            uv = floats(b, *w).astype(np.float64)
            tri = indices(b, j, start, p["indices"])
            s = np.ptp((uv[:, 0] + uv[:, 1])[tri], axis=1)
            d = np.ptp((uv[:, 0] - uv[:, 1])[tri], axis=1)
            ok += int(((s < 1e-3) & (d > 1e-3)).sum())
            flip += int(((d < 1e-3) & (s > 1e-3)).sum())
    return flip > ok


def turn(path):
    b, j, start, _ = read(path)
    if not upside_down(b, j, start):
        return False
    out = bytearray(b)
    done = set()
    for me in j["meshes"]:
        for p in me["primitives"]:
            for k in ("TEXCOORD_1", "TEXCOORD_2"):
                i = p["attributes"].get(k)
                if i is None or i in done:
                    continue
                done.add(i)
                w = view(b, j, start, i)
                if not w:
                    continue
                off, st, n = w
                uv = floats(b, off, st, n)
                uv[:, 1] = 1.0 - uv[:, 1]
                for e in range(n):
                    out[off + e * st:off + e * st + 8] = uv[e].astype(np.float32).tobytes()
                a = j["accessors"][i]
                if "min" in a and "max" in a:
                    a["min"], a["max"] = [float(uv[:, 0].min()), float(uv[:, 1].min())], [float(uv[:, 0].max()), float(uv[:, 1].max())]
    # (The JSON chunk again, padded with spaces to 4 bytes, the binary chunk as it was.)
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    old = struct.unpack("<I", b[12:16])[0]
    rest = bytes(out[20 + old:])
    body = struct.pack("<II", len(js), 0x4E4F534A) + js + rest
    open(path, "wb").write(struct.pack("<III", 0x46546C67, 2, 12 + len(body)) + body)
    return True


def parts():
    return sorted(glob.glob(os.path.join(ROOT, "Data", "VehiclesRebuild", "*", "parts", "*.glb")) +
                  glob.glob(os.path.join(ROOT, "Data", "Vehicles", "*", "parts", "*.glb")))


def main():
    if "--check" in sys.argv:
        bad = []
        for f in parts():
            b, j, start, _ = read(f)
            if upside_down(b, j, start):
                bad.append(os.path.relpath(f, ROOT))
        for f in bad:
            print("rust boxes upside down: %s" % f)
        print("RUST BOXES: %s (%d parts)" % ("FAIL" if bad else "PASS", len(parts())))
        return 1 if bad else 0
    n = sum(1 for f in parts() if turn(f))
    print("rust boxes turned the right way up in %d parts" % n)
    return 0


if __name__ == "__main__":
    sys.exit(main())

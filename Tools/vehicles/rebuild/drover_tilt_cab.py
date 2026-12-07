#!/usr/bin/env python3
"""The Drover's tilt cab, split out of her whole-body meshes (the person, 2026-12-07: climbing on top of a big
truck to reach its engine "is a bit challenging, and daft"; a cab-over truck's cab tilts forward on its hinge,
as the real ones do).

Her cab floor, seats, cab framing and dash were drawn in her `shell`, `fixed` and `fixtures`: meshes that run her
whole length and never move. This moves every triangle of theirs that lies wholly inside her cab (CAB below, her
design frame = the glTF frame, m) into one new piece, `cab` (group fixed: painted and rusted in place, with its own
reach box), its origin on the tilt hinge (HINGE: vehicle.json tiltCab "at"), and writes the three back without
them. Nothing is reshaped or re-finished: every vertex keeps all its attributes (UVs, rust boxes, wear, colours),
only the cab's are moved by -HINGE. Plain Python + numpy, on the .glb files themselves.

It also writes vehicle.json: the `cab` piece, the three pieces' new triangles and bounds, tiltCab, and "cab": true
on every part that rides on the cab (CAB_PARTS). The game turns them all about the hinge while the cab is tipped
(Workshop/DITeardownComponent ShowCabTilt; Sim/Workshop/PartsRegister: a cab part isn't worked while tipped).

    python3 Tools/vehicles/rebuild/drover_tilt_cab.py            (once: refuses if `cab` is already there)
"""
import json
import os
import struct
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
KIND = os.path.join(ROOT, "Data", "Vehicles", "drover")

HINGE = (0.0, 1.52, 3.30)      # across her cab's front bottom edge, ahead of the grille's top
TILT = {"at": list(HINGE), "axis": [1, 0, 0], "deg": 50}
# A triangle goes with the cab when all three points are in here. From y 1.52: her cab floor (1.56) and up; her
# chassis, the step hangers (1.488-1.50) and everything behind her cab (z < 1.40) stay.
CAB = {"shell": ((-1.30, 1.52, 1.40), (1.30, 3.40, 3.36)),
       "fixed": ((-1.30, 1.52, 1.40), (1.30, 3.40, 3.36)),
       "fixtures": ((-1.30, 1.38, 1.40), (1.30, 3.40, 3.36))}   # (her pedals and levers go down to 1.41)
# The parts that ride on her cab (and anything hung on them rides with them).
CAB_PARTS = ["cabBack", "cabFront", "cabSideL", "cabSideR", "doorL", "doorR", "roof", "screenFrame", "screenL", "screenR",
             "wiperL", "wiperR", "mirrorL", "mirrorR", "upg_roofLampBar", "upg_airHorns", "upg_tiltGauge", "upg_oilTempGauge",
             "upg_wadeGauge", "upg_heaterDemister", "upg_wirelessSet", "upg_roofRack", "upg_stackExhaust"]

CTYPE = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def read_glb(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + n])
    off = 20 + n
    blen = struct.unpack("<I", b[off:off + 4])[0]
    return j, b[off + 8:off + 8 + blen]


def accessor(j, bin_, i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    dt = np.dtype(CTYPE[a["componentType"]])
    nc = NCOMP[a["type"]]
    start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = v.get("byteStride", 0) or dt.itemsize * nc
    raw = np.frombuffer(bin_, dtype=np.uint8, count=stride * (a["count"] - 1) + dt.itemsize * nc, offset=start)
    rows = np.lib.stride_tricks.as_strided(raw, shape=(a["count"], dt.itemsize * nc), strides=(stride, 1))
    return np.ascontiguousarray(rows).view(dt).reshape(a["count"], nc)


def write_glb(path, j, prims, mats):
    """prims: [(material index, {attr: (array, accessor template)}, indices)] -> one mesh, one node."""
    out = bytearray()
    views, accs = [], []

    def add(arr, tmpl, target):
        while len(out) % 4:
            out.append(0)
        data = np.ascontiguousarray(arr).tobytes()
        views.append({"buffer": 0, "byteOffset": len(out), "byteLength": len(data), "target": target})
        out.extend(data)
        a = {"bufferView": len(views) - 1, "componentType": tmpl["componentType"], "count": int(arr.shape[0]), "type": tmpl["type"]}
        if tmpl.get("normalized"):
            a["normalized"] = True
        if "min" in tmpl:
            a["min"] = [float(x) for x in arr.min(0)]
            a["max"] = [float(x) for x in arr.max(0)]
        accs.append(a)
        return len(accs) - 1

    used = sorted({m for m, _, _ in prims})
    remap = {m: k for k, m in enumerate(used)}
    out_prims = []
    for m, attrs, idx in prims:
        pa = {name: add(arr, tmpl, 34962) for name, (arr, tmpl) in attrs.items()}
        it = 5125 if idx.max() > 65535 else 5123
        ii = add(idx.astype(CTYPE[it]).reshape(-1, 1), {"componentType": it, "type": "SCALAR"}, 34963)
        out_prims.append({"attributes": pa, "indices": ii, "material": remap[m], "mode": 4})
    name = os.path.splitext(os.path.basename(path))[0]
    while len(out) % 4:
        out.append(0)
    g = {"asset": j["asset"], "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": name, "mesh": 0}],
         "meshes": [{"name": name, "primitives": out_prims}], "materials": [mats[m] for m in used],
         "accessors": accs, "bufferViews": views, "buffers": [{"byteLength": len(out)}]}
    js = json.dumps(g, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(out)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(out), 0x004E4942) + bytes(out))


def split(pid):
    """(stay prims, cab prims, materials) of a part's .glb; each prim compacted to the vertices it uses."""
    j, bin_ = read_glb(os.path.join(KIND, "parts", pid + ".glb"))
    assert len(j["nodes"]) == 1 and not any(k in j["nodes"][0] for k in ("translation", "rotation", "scale", "matrix")), pid
    lo, hi = (np.array(v) for v in CAB[pid])
    stay, cab = [], []
    for p in j["meshes"][0]["primitives"]:
        assert p.get("mode", 4) == 4
        attrs = {k: (accessor(j, bin_, i), j["accessors"][i]) for k, i in p["attributes"].items()}
        tri = accessor(j, bin_, p["indices"]).reshape(-1, 3).astype(np.int64)
        pos = attrs["POSITION"][0].astype(np.float64)
        pin = np.all((pos >= lo - 1e-6) & (pos <= hi + 1e-6), axis=1)
        moves = pin[tri].all(axis=1)
        for want, dest, shift in ((False, stay, None), (True, cab, HINGE)):
            t = tri[moves == want]
            if not len(t):
                continue
            verts, inv = np.unique(t.reshape(-1), return_inverse=True)
            a2 = {}
            for k, (arr, tmpl) in attrs.items():
                v = arr[verts]
                if k == "POSITION" and shift:
                    v = (v.astype(np.float64) - np.array(shift)).astype(arr.dtype)
                a2[k] = (v, tmpl)
            dest.append((p["material"], a2, inv.reshape(-1)))
    return stay, cab, j["materials"]


def bounds(prims):
    pts = np.concatenate([a["POSITION"][0] for _, a, _ in prims]).astype(np.float64)
    return pts.min(0), pts.max(0)


def tris(prims):
    return int(sum(len(i) // 3 for _, _, i in prims))


def main():
    vp = os.path.join(KIND, "vehicle.json")
    v = json.load(open(vp))
    parts = {p["id"]: p for p in v["parts"]}
    if "cab" in parts:
        raise SystemExit("drover_tilt_cab: the Drover already has her `cab` (run once)")
    cab_prims, cab_surf = [], []
    for pid in ("shell", "fixed", "fixtures"):
        stay, cab, mats = split(pid)
        write_glb(os.path.join(KIND, "parts", pid + ".glb"), {"asset": read_glb(os.path.join(KIND, "parts", pid + ".glb"))[0]["asset"]}, stay, mats)
        lo, hi = bounds(stay)
        P = parts[pid]
        P["triangles"] = tris(stay)
        P["bounds"] = {"min": [round(float(x), 4) for x in lo], "max": [round(float(x), 4) for x in hi]}
        by_tag = {s["tag"]: s for s in P["surfaces"]}
        # (A surface that went wholly to the cab is not the piece's any more: the fixed frame's seat canvas.)
        left = {mats[m]["name"] for m, _, _ in stay}
        P["surfaces"] = [x for x in P["surfaces"] if x["tag"] in left]
        for m, a, i in cab:
            tag = mats[m]["name"]
            cab_prims.append((tag, mats[m], a, i))
            if tag not in [s["tag"] for s in cab_surf]:
                cab_surf.append(dict(by_tag[tag]))
        print("%-9s %7d triangles stay, %6d go to the cab" % (pid, tris(stay), tris(cab)))
    # One material per tag in the cab's .glb (a tag from two pieces: two prims on the one material).
    order = [s["tag"] for s in cab_surf]
    mats = [next(m for t, m, _, _ in cab_prims if t == tag) for tag in order]
    joined = [(order.index(t), a, i) for t, _, a, i in cab_prims]
    write_glb(os.path.join(KIND, "parts", "cab.glb"), {"asset": {"generator": "Tools/vehicles/rebuild/drover_tilt_cab.py", "version": "2.0"}}, joined, mats)
    lo, hi = bounds(joined)
    lo, hi = lo + np.array(HINGE), hi + np.array(HINGE)
    entry = {"id": "cab", "group": "fixed", "label": "Cab floor, seats and dash", "file": "parts/cab.glb", "triangles": tris(joined),
             "pivot": list(HINGE), "pivotUE": [round(HINGE[2] * 100, 2), round(-HINGE[0] * 100, 2), round(HINGE[1] * 100, 2)],
             "bounds": {"min": [round(float(x), 4) for x in lo], "max": [round(float(x), 4) for x in hi]}, "surfaces": cab_surf}
    at = [k for k, p in enumerate(v["parts"]) if p["id"] == "fixtures"][0]
    v["parts"].insert(at + 1, entry)
    for p in v["parts"]:
        if p["id"] in CAB_PARTS:
            p["cab"] = True
    v["tiltCab"] = TILT
    json.dump(v, open(vp, "w"), indent=1)
    open(vp, "a").write("\n")
    print("cab       %7d triangles, %d surfaces, box %s to %s" % (entry["triangles"], len(cab_surf), entry["bounds"]["min"], entry["bounds"]["max"]))


if __name__ == "__main__":
    main()

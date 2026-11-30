#!/usr/bin/env python3
"""A glTF whose model is several nodes (Poly Haven's portable generator: its body, a dial, a switch and
a toggle; the vice, the tool chest, the drill press...) imports through Interchange as one static mesh
per node, and Tools/shed/ue_shed.py would keep only one of them: a generator that's just a dial, floating
40 cm up. A scan saved with a shape key (morph target) imports as a skeletal mesh. This bakes every
node's transform and every morph target at its default weight into its positions, normals and tangents and writes one
node with one mesh holding every primitive, so it imports as a single static mesh.

    flatten(path) -> path of <name>_flat.gltf beside it (with <name>_flat.bin), or path itself when it
                     already has one mesh node at the origin and no morph targets.

Plain Python (no numpy), so the editor's own Python can run it.
"""
import base64
import json
import math
import os
import struct
import sys

_FMT = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}
_NUM = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def _load(path):
    g = json.load(open(path))
    bins = []
    for b in g.get("buffers", []):
        uri = b.get("uri", "")
        if uri.startswith("data:"):
            bins.append(base64.b64decode(uri.split(",", 1)[1]))
        else:
            bins.append(open(os.path.join(os.path.dirname(path), uri), "rb").read())
    return g, bins


def _read(g, bins, i):
    """An accessor as a list of tuples (normalized integers as 0..1)."""
    a = g["accessors"][i]
    bv = g["bufferViews"][a["bufferView"]]
    f = _FMT[a["componentType"]]
    n = _NUM[a["type"]]
    size = struct.calcsize("<" + f)
    stride = bv.get("byteStride", 0) or size * n
    start = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    buf = bins[bv["buffer"]]
    row = struct.Struct("<" + f * n)
    out = [row.unpack_from(buf, start + k * stride) for k in range(a["count"])]
    if a.get("normalized") and f != "f":
        top = float((1 << (8 * size - (1 if f.islower() else 0))) - 1)
        out = [tuple(v / top for v in r) for r in out]
    return out


def _mul(a, b):
    return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]


def _matrix(node):
    if "matrix" in node:
        m = node["matrix"]
        return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
    t = node.get("translation", [0, 0, 0])
    x, y, z, w = node.get("rotation", [0, 0, 0, 1])
    s = node.get("scale", [1, 1, 1])
    rot = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
           [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
           [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    return [[rot[r][0] * s[0], rot[r][1] * s[1], rot[r][2] * s[2], t[r]] for r in range(3)] + [[0, 0, 0, 1]]


def _eye():
    return [[1.0 if r == c else 0.0 for c in range(4)] for r in range(4)]


def _is_eye(m):
    return all(abs(m[r][c] - (1.0 if r == c else 0.0)) < 1e-9 for r in range(4) for c in range(4))


def _det3(m):
    return (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
            + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]))


def _normal_matrix(m):
    """Inverse transpose of the 3x3 part."""
    d = _det3(m)
    a = [[m[r][c] for c in range(3)] for r in range(3)]
    cof = [[(a[(r + 1) % 3][(c + 1) % 3] * a[(r + 2) % 3][(c + 2) % 3] - a[(r + 1) % 3][(c + 2) % 3] * a[(r + 2) % 3][(c + 1) % 3]) / d
            for c in range(3)] for r in range(3)]
    return cof   # cofactor / det = inverse transpose


def _walk(g):
    """(node index, world matrix) of every node with a mesh, through the default scene's hierarchy."""
    if g.get("scenes"):
        roots = g["scenes"][g.get("scene", 0)].get("nodes", [])
    else:
        roots = list(range(len(g.get("nodes", []))))
    out = []

    def go(i, parent):
        n = g["nodes"][i]
        m = _mul(parent, _matrix(n))
        if "mesh" in n:
            out.append((i, m))
        for c in n.get("children", []):
            go(c, m)
    for i in roots:
        go(i, _eye())
    return out


def _unit(v):
    l = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) or 1.0
    return (v[0] / l, v[1] / l, v[2] / l)


def flatten(path):
    if not path.lower().endswith(".gltf"):
        return path
    g, bins = _load(path)
    nodes = _walk(g)
    morphs = any(pr.get("targets") for m in g.get("meshes", []) for pr in m.get("primitives", []))
    if len(nodes) == 1 and _is_eye(nodes[0][1]) and not morphs:
        return path
    base = os.path.splitext(os.path.basename(path))[0] + "_flat"
    new = bytearray()
    newbuf = len(g["buffers"])

    def add(rows, typ, fmt="f", comp=5126, bounds=False):
        while len(new) % 4:
            new.append(0)
        off = len(new)
        n = _NUM[typ]
        pack = struct.Struct("<" + fmt * n)
        for r in rows:
            new.extend(pack.pack(*r))
        g["bufferViews"].append({"buffer": newbuf, "byteOffset": off, "byteLength": len(new) - off})
        acc = {"bufferView": len(g["bufferViews"]) - 1, "componentType": comp, "count": len(rows), "type": typ}
        if bounds:
            acc["min"] = [min(r[k] for r in rows) for k in range(n)]
            acc["max"] = [max(r[k] for r in rows) for k in range(n)]
        g["accessors"].append(acc)
        return len(g["accessors"]) - 1

    prims = []
    for ni, m in nodes:
        nm = _normal_matrix(m)
        flip = _det3(m) < 0
        mesh = g["meshes"][g["nodes"][ni]["mesh"]]
        weights = g["nodes"][ni].get("weights") or mesh.get("weights") or []
        for p in mesh["primitives"]:
            p = json.loads(json.dumps(p))
            at = p["attributes"]

            def morphed(key):
                """The attribute with its morph targets baked in at their default weights: a scan saved
                with a shape key (the rusted wheel rim) imports as a skeletal mesh otherwise."""
                rows = [list(r) for r in _read(g, bins, at[key])]
                for w, t in zip(weights, p.get("targets", [])):
                    if w and key in t:
                        for r, d in zip(rows, _read(g, bins, t[key])):
                            r[0] += w * d[0]
                            r[1] += w * d[1]
                            r[2] += w * d[2]
                return rows
            pos = [(m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3], m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3],
                    m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3]) for x, y, z in morphed("POSITION")]
            at["POSITION"] = add(pos, "VEC3", bounds=True)
            if "NORMAL" in at:
                at["NORMAL"] = add([_unit((nm[0][0] * x + nm[0][1] * y + nm[0][2] * z, nm[1][0] * x + nm[1][1] * y + nm[1][2] * z,
                                           nm[2][0] * x + nm[2][1] * y + nm[2][2] * z)) for x, y, z in morphed("NORMAL")], "VEC3")
            if "TANGENT" in at:
                at["TANGENT"] = add([_unit((m[0][0] * x + m[0][1] * y + m[0][2] * z, m[1][0] * x + m[1][1] * y + m[1][2] * z,
                                            m[2][0] * x + m[2][1] * y + m[2][2] * z)) + ((-w if flip else w),)
                                     for x, y, z, w in _read(g, bins, at["TANGENT"])], "VEC4")
            for k in [k for k in at if k.startswith("JOINTS_") or k.startswith("WEIGHTS_")]:
                del at[k]
            if flip and "indices" in p:
                # A mirroring transform turns the triangles inside out: wind them back.
                idx = [r[0] for r in _read(g, bins, p["indices"])]
                tri = [(idx[k], idx[k + 2], idx[k + 1]) for k in range(0, len(idx) - 2, 3)]
                p["indices"] = add([(v,) for t in tri for v in t], "SCALAR", fmt="I", comp=5125)
            p.pop("targets", None)
            prims.append(p)
    name = os.path.splitext(os.path.basename(path))[0]
    g["meshes"] = [{"name": name, "primitives": prims}]   # (no targets, no weights: baked)
    g["nodes"] = [{"name": name, "mesh": 0}]
    g["scenes"] = [{"nodes": [0]}]
    g["scene"] = 0
    for k in ("skins", "animations"):
        g.pop(k, None)
    g["buffers"].append({"uri": base + ".bin", "byteLength": len(new)})
    d = os.path.dirname(path)
    with open(os.path.join(d, base + ".bin"), "wb") as f:
        f.write(bytes(new))
    out = os.path.join(d, base + ".gltf")
    with open(out, "w") as f:
        json.dump(g, f)
    return out


if __name__ == "__main__":
    for a in sys.argv[1:]:
        print(flatten(a))

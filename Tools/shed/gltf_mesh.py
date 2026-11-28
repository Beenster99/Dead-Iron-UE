"""Reads a glTF 2.0 file (.glb or .gltf with its .bin) into world-space triangles, plain Python + numpy.

Used by the shed's layout tool (Tools/shed/make_layout.py) to measure props: their bounds, and the
heights of their flat tops and shelves, so things stood on them sit on the real surface.
"""
import base64
import json
import os
import struct

import numpy as np

_COMP = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
_NUM = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def load(path):
    """(gltf json, [buffer bytes])."""
    raw = open(path, "rb").read()
    if raw[:4] == b"glTF":
        n = struct.unpack("<I", raw[12:16])[0]
        g = json.loads(raw[20:20 + n].decode("utf-8"))
        rest = raw[20 + n:]
        bins = [rest[8:8 + struct.unpack("<I", rest[:4])[0]]] if len(rest) >= 8 else [b""]
        return g, bins
    g = json.loads(raw.decode("utf-8"))
    bins = []
    for b in g.get("buffers", []):
        uri = b.get("uri", "")
        if uri.startswith("data:"):
            bins.append(base64.b64decode(uri.split(",", 1)[1]))
        else:
            bins.append(open(os.path.join(os.path.dirname(path), uri), "rb").read())
    return g, bins


def accessor(g, bins, i):
    a = g["accessors"][i]
    bv = g["bufferViews"][a["bufferView"]]
    dt = np.dtype(_COMP[a["componentType"]])
    n = _NUM[a["type"]]
    start = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = bv.get("byteStride", 0) or dt.itemsize * n
    buf = bins[bv["buffer"]]
    if stride == dt.itemsize * n:
        out = np.frombuffer(buf, dt, a["count"] * n, start).reshape(a["count"], n)
    else:
        rows = [np.frombuffer(buf, dt, n, start + k * stride) for k in range(a["count"])]
        out = np.array(rows)
    out = out.astype(np.float64)
    if a.get("normalized"):
        out = out / float(np.iinfo(dt).max)
    return out


def _matrix(node):
    if "matrix" in node:
        return np.array(node["matrix"], dtype=np.float64).reshape(4, 4).T
    t = node.get("translation", [0, 0, 0])
    r = node.get("rotation", [0, 0, 0, 1])
    s = node.get("scale", [1, 1, 1])
    x, y, z, w = r
    rot = np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
    m = np.eye(4)
    m[:3, :3] = rot * np.array(s)[None, :]
    m[:3, 3] = t
    return m


def triangles(path):
    """(N, 3, 3) triangles in the file's own frame (metres, y up), and the material name of each."""
    g, bins = load(path)
    tris, mats = [], []
    names = [m.get("name", "mat%d" % i) for i, m in enumerate(g.get("materials", []))]

    def walk(ni, parent):
        node = g["nodes"][ni]
        m = parent @ _matrix(node)
        if "mesh" in node:
            for prim in g["meshes"][node["mesh"]]["primitives"]:
                if prim.get("mode", 4) != 4:
                    continue
                p = accessor(g, bins, prim["attributes"]["POSITION"])
                p = (np.c_[p, np.ones(len(p))] @ m.T)[:, :3]
                idx = accessor(g, bins, prim["indices"]).astype(np.int64).ravel() if "indices" in prim else np.arange(len(p))
                t = p[idx[: len(idx) // 3 * 3]].reshape(-1, 3, 3)
                tris.append(t)
                mats.extend([names[prim["material"]] if "material" in prim and prim["material"] < len(names) else ""] * len(t))
        for c in node.get("children", []):
            walk(c, m)

    scene = g.get("scenes", [{"nodes": list(range(len(g["nodes"])))}])[g.get("scene", 0)]
    for ni in scene["nodes"]:
        walk(ni, np.eye(4))
    if not tris:
        return np.zeros((0, 3, 3)), []
    return np.concatenate(tris), mats


def bounds(tris):
    pts = tris.reshape(-1, 3)
    return pts.min(axis=0), pts.max(axis=0)


def tops(tris, min_area=0.01):
    """Heights (m, the file's y) of flat upward-facing surfaces with at least min_area m² in all,
    highest first: a bench's top, a shelf's boards."""
    a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
    n = np.cross(b - a, c - a)
    area = np.linalg.norm(n, axis=1) / 2.0
    up = (n[:, 1] / np.maximum(np.linalg.norm(n, axis=1), 1e-12)) > 0.98
    h = np.round(tris[:, :, 1].mean(axis=1)[up] * 200.0) / 200.0   # 5 mm bins
    out = {}
    for hh, ar in zip(h, area[up]):
        out[hh] = out.get(hh, 0.0) + ar
    return sorted(((k, v) for k, v in out.items() if v >= min_area), reverse=True)

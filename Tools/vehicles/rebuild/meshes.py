"""A truck's meshes in its own frame, read from Data/Vehicles/<kind>/ with plain Python and numpy.

Every part's .glb has its origin at the part's pivot (Docs/VEHICLES.md), so a part sits on the truck at
its vehicle.json `pivot`; a part drawn as many copies (a tracked kind's road wheels and track plates) sits at
each of its `instances` matrices instead. The frame is glTF's: metres, x left, y up, z forward.
"""
import json
import os
import struct

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
VEH = os.path.join(ROOT, "Data", "Vehicles")

# The nine trucks of the rebuild (the brief: Data/Vehicles kinds drawn from Dead Iron). The box trailer
# was made in Blender already, in the old plain style; it is brought up to the same detail and checked the
# same way (TRAILERS), but is not one of the nine.
def _kinds_of(classes):
    # Data/Vehicles/kinds.json lists every kind (the new-vehicle kit, Docs/NewVehicles.md), so a new
    # find vehicle started from the kit is checked like the rest.
    import json
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "Data", "Vehicles", "kinds.json")) as f:
        kinds = json.load(f)["kinds"]
    return tuple(k for k, v in kinds.items() if v.get("class") in classes)


# The eight rebuilt in Blender (the Thane, the ninth, was taken out of the game 14 Dec 2026) (the Sixty is a trailer in kinds.json but was rebuilt and is checked as one of
# them), then any new kind the kit has added since.
_NINE = ("ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "sixty")
KINDS = _NINE + tuple(k for k in _kinds_of(("truck", "tracked", "swimmer")) if k not in _NINE)
TRAILERS = tuple(k for k in _kinds_of(("trailer",)) if k not in _NINE)

_CT = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}
_NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def read_glb(path):
    b = open(path, "rb").read()
    if b[:4] != b"glTF":
        raise ValueError("%s is not a .glb" % path)
    n = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + n])
    rest = b[20 + n:]
    bin_ = b""
    if len(rest) >= 8:
        blen = struct.unpack("<I", rest[0:4])[0]
        bin_ = rest[8:8 + blen]
    return j, bin_


def accessor(j, bin_, i):
    a = j["accessors"][i]
    bv = j["bufferViews"][a["bufferView"]]
    dt = np.dtype(_CT[a["componentType"]])
    nc = _NC[a["type"]]
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = bv.get("byteStride", 0) or dt.itemsize * nc
    raw = np.frombuffer(bin_, dtype=np.uint8, count=stride * (a["count"] - 1) + dt.itemsize * nc, offset=off)
    if stride == dt.itemsize * nc:
        return np.frombuffer(raw.tobytes(), dtype=dt).reshape(a["count"], nc).copy()
    out = np.empty((a["count"], nc), dtype=dt)
    for k in range(a["count"]):
        out[k] = np.frombuffer(raw[k * stride:k * stride + dt.itemsize * nc].tobytes(), dtype=dt)
    return out


def _quat_mat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def node_matrix(node):
    if "matrix" in node:
        return np.array(node["matrix"], dtype=float).reshape(4, 4).T
    m = np.eye(4)
    s = np.array(node.get("scale", [1, 1, 1]), dtype=float)
    r = _quat_mat(node.get("rotation", [0, 0, 0, 1]))
    m[:3, :3] = r * s[None, :]
    m[:3, 3] = node.get("translation", [0, 0, 0])
    return m


class Mesh:
    """Triangles of one .glb in its own frame: V (n,3) float64, F (m,3) int, tag per triangle (the glTF
    material's name, which is the surface tag), and the material names."""

    def __init__(self, V, F, tags, materials):
        self.V, self.F, self.tags, self.materials = V, F, tags, materials

    @property
    def triangles(self):
        return len(self.F)


def load_mesh(path):
    j, bin_ = read_glb(path)
    mats = [m.get("name", "") for m in j.get("materials", [])]
    Vs, Fs, Ts = [], [], []
    base = 0

    def walk(ni, parent):
        nonlocal base
        node = j["nodes"][ni]
        m = parent @ node_matrix(node)
        if "mesh" in node:
            for prim in j["meshes"][node["mesh"]]["primitives"]:
                if prim.get("mode", 4) != 4:
                    continue
                P = accessor(j, bin_, prim["attributes"]["POSITION"]).astype(float)
                P = P @ m[:3, :3].T + m[:3, 3]
                if "indices" in prim:
                    I = accessor(j, bin_, prim["indices"]).reshape(-1, 3).astype(np.int64)
                else:
                    I = np.arange(len(P)).reshape(-1, 3)
                Vs.append(P)
                Fs.append(I + base)
                mi = prim.get("material")
                Ts.extend([mats[mi] if mi is not None and mi < len(mats) else ""] * len(I))
                base += len(P)
        for c in node.get("children", []):
            walk(c, m)

    scene = j.get("scenes", [{}])[j.get("scene", 0)] if j.get("scenes") else {"nodes": list(range(len(j["nodes"])))}
    for ni in scene.get("nodes", []):
        walk(ni, np.eye(4))
    if not Vs:
        return Mesh(np.zeros((0, 3)), np.zeros((0, 3), dtype=np.int64), np.array([], dtype=object), mats)
    return Mesh(np.vstack(Vs), np.vstack(Fs), np.array(Ts, dtype=object), mats)


def vehicle(kind):
    with open(os.path.join(VEH, kind, "vehicle.json")) as f:
        return json.load(f)


def placements(part):
    """4x4 matrices placing a part's mesh on the truck."""
    inst = part.get("instances")
    if inst and inst.get("matrices"):
        return [np.array(mm, dtype=float).reshape(4, 4).T for mm in inst["matrices"]]
    m = np.eye(4)
    m[:3, 3] = part.get("pivot", [0, 0, 0])
    return [m]


def placed(mesh, part):
    """The part's triangles where they sit on the truck: (V, F, tags), copies joined."""
    Vs, Fs, Ts = [], [], []
    base = 0
    for m in placements(part):
        Vs.append(mesh.V @ m[:3, :3].T + m[:3, 3])
        Fs.append(mesh.F + base)
        Ts.append(mesh.tags)
        base += len(mesh.V)
    if not Vs:
        return mesh.V, mesh.F, mesh.tags
    return np.vstack(Vs), np.vstack(Fs), np.concatenate(Ts)


def on_truck(part):
    """Whether a part is drawn on the truck as she stands: Dead Iron leaves `leftOff` parts off every
    truck (the Ranger's canopy hoops and old load). Upgrades count: fitted, each must sit on her."""
    return not part.get("leftOff")


def part_meshes(kind):
    """[(part, Mesh)] for every part with a mesh file, in vehicle.json order."""
    v = vehicle(kind)
    out = []
    for p in v["parts"]:
        f = p.get("file")
        if not f:
            continue
        path = os.path.join(VEH, kind, f)
        if os.path.exists(path):
            out.append((p, load_mesh(path)))
        else:
            out.append((p, None))
    return out


def sample_chunks(V, F, spacing, budget=2_000_000):
    """Points on every triangle no further apart than `spacing` (the corners included), and the triangle
    each came from, in chunks of about `budget` points (a big truck's panels at 5 mm are many)."""
    if len(F) == 0:
        return
    A, B, C = V[F[:, 0]], V[F[:, 1]], V[F[:, 2]]
    e = np.maximum(np.maximum(np.linalg.norm(B - A, axis=1), np.linalg.norm(C - B, axis=1)), np.linalg.norm(A - C, axis=1))
    n = np.clip(np.ceil(e / spacing).astype(int), 1, 1000)
    for k in np.unique(n):
        sel_all = np.nonzero(n == k)[0]
        ii, jj = np.meshgrid(np.arange(k + 1), np.arange(k + 1), indexing="ij")
        keep = ii + jj <= k
        u = (ii[keep] / k)[None, :, None]
        w = (jj[keep] / k)[None, :, None]
        per = int(keep.sum())
        step = max(1, budget // per)
        for s in range(0, len(sel_all), step):
            sel = sel_all[s:s + step]
            a, b, c = A[sel][:, None, :], B[sel][:, None, :], C[sel][:, None, :]
            P = a + u * (b - a) + w * (c - a)
            yield P.reshape(-1, 3), np.repeat(sel, per)


def sample_triangles(V, F, spacing):
    """All of sample_chunks at once (for small meshes)."""
    pts, tri = [], []
    for P, t in sample_chunks(V, F, spacing):
        pts.append(P)
        tri.append(t)
    if not pts:
        return np.zeros((0, 3)), np.zeros(0, dtype=np.int64)
    return np.vstack(pts), np.concatenate(tri)

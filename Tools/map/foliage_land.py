"""The estate's ground as the tree and plant tools read it (Tools/map/make_trees.py, make_foliage.py).

Reads Data/Maps/Estate (Tools/map/build_ground.py, Docs/Map.md): the 2 m grid's heights, softness and
ground classes, whole, plus features.json. Numpy only (Pillow only for the preview pictures).

Frames (Docs/Map.md): sim metres, x east and z SOUTH of the field's middle (BNG 174000, 632000), y up
in metres above Ordnance Datum. Grid point (i, j) is at x = -5000 + 2 i, z = -5000 + 2 j; arrays are
[j, i] (rows north to south). Unreal is (100 x, 100 z, 100 y) cm.
"""
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
ESTATE = os.path.join(REPO, "Data", "Maps", "Estate")
sys.path.insert(0, HERE)

# The ground classes (estate_ground.json; build_ground.CLASSES).
GRASS, MOOR, PEAT, FOREST, WOOD, TRACK, ROAD, YARD, ROCK, BED, SHORE, SEABED, RUSH, MUD, BRIDGE, RUIN = range(16)
# Where nothing grows out of the ground: the ways, the yard, burn beds, the shore and sea, under bridges.
BARE = (TRACK, ROAD, YARD, BED, SHORE, SEABED, BRIDGE, MUD, RUIN)


def unpack_chunk(b):
    """DIG2 back to (heights u16, softness u8, class u8) (build_ground.unpack_chunk, copied so this
    module needs no Pillow)."""
    assert b[:4] == b"DIG2"
    cols, rows = np.frombuffer(b, "<u2", 2, 4)
    n = int(cols) * int(rows)
    lo = np.frombuffer(b, np.uint8, n, 8).astype(np.int64)
    hi = np.frombuffer(b, np.uint8, n, 8 + n).astype(np.int64)
    r = ((hi << 8) | lo).reshape(rows, cols)
    h = np.zeros_like(r)
    h[0] = np.cumsum(r[0])
    h[:, 0] = np.cumsum(r[:, 0])
    for j in range(1, rows):
        h[j, 1:] = h[j, 0] + np.cumsum(r[j, 1:] + h[j - 1, 1:] - h[j - 1, :-1])
    ds = np.frombuffer(b, np.uint8, n, 8 + 2 * n).reshape(rows, cols)
    s = (np.cumsum(ds.astype(np.int64), axis=1) % 256).astype(np.uint8)
    k = np.frombuffer(b, np.uint8, n, 8 + 3 * n).reshape(rows, cols)
    return (h % 65536).astype(np.uint16), s, k


class Estate:
    """The whole field in memory: H (m, float32), S (softness 0..1, float32), K (class, u8), all [j, i]."""

    def __init__(self, folder=ESTATE):
        self.folder = folder
        self.meta = json.load(open(os.path.join(folder, "estate_ground.json")))
        m = self.meta
        self.nx, self.nz = m["nx"], m["nz"]
        self.x0, self.z0, self.cell = m["x0"], m["z0"], m["cell"]
        self.base, self.quantum = m["baseHeight"], m["heightQuantum"]
        self.sea = m.get("seaLevel")
        if self.sea is None:
            self.sea = -1e6     # (an inland baked map: no sea)
        ch = m["chunkCells"]
        self.chunk_cells = ch
        H = np.zeros((self.nz, self.nx), np.uint16)
        S = np.zeros((self.nz, self.nx), np.uint8)
        K = np.zeros((self.nz, self.nx), np.uint8)
        for cj in range(m["chunksZ"]):
            for ci in range(m["chunksX"]):
                b = open(os.path.join(folder, "Ground", "g_%d_%d.bin" % (ci, cj)), "rb").read()
                h, s, k = unpack_chunk(b)
                H[cj * ch:cj * ch + h.shape[0], ci * ch:ci * ch + h.shape[1]] = h
                S[cj * ch:cj * ch + h.shape[0], ci * ch:ci * ch + h.shape[1]] = s
                K[cj * ch:cj * ch + h.shape[0], ci * ch:ci * ch + h.shape[1]] = k
        self.H = (self.base + H.astype(np.float32) * self.quantum).astype(np.float32)
        self.S = S.astype(np.float32) / 255.0
        self.K = K
        self.features = json.load(open(os.path.join(folder, "features.json")))

    # --- Where things are ---------------------------------------------------------------------------
    def xs(self):
        return self.x0 + self.cell * np.arange(self.nx)

    def zs(self):
        return self.z0 + self.cell * np.arange(self.nz)

    def point(self, x, z):
        """The nearest grid point's (j, i)."""
        i = np.clip(np.round((np.asarray(x) - self.x0) / self.cell).astype(np.int64), 0, self.nx - 1)
        j = np.clip(np.round((np.asarray(z) - self.z0) / self.cell).astype(np.int64), 0, self.nz - 1)
        return j, i

    def height(self, x, z):
        """The terrain exactly as its mesh draws it (THE GROUND CONTRACT, Docs/Map.md): each 2 m cell
        split from its (+x, -z) corner to its (-x, +z) corner, linear on each triangle."""
        fi = np.clip((np.asarray(x, np.float64) - self.x0) / self.cell, 0, self.nx - 1.000001)
        fj = np.clip((np.asarray(z, np.float64) - self.z0) / self.cell, 0, self.nz - 1.000001)
        i, j = np.floor(fi).astype(np.int64), np.floor(fj).astype(np.int64)
        u, v = fi - i, fj - j
        H = self.H
        h00, h10, h01, h11 = H[j, i], H[j, i + 1], H[j + 1, i], H[j + 1, i + 1]
        return np.where(u + v <= 1, h00 + u * (h10 - h00) + v * (h01 - h00),
                        h11 + (1 - u) * (h01 - h11) + (1 - v) * (h10 - h11))

    def slope(self):
        """Rise over run at each point (central differences)."""
        gz, gx = np.gradient(self.H, self.cell)
        return np.hypot(gx, gz).astype(np.float32), gx.astype(np.float32), gz.astype(np.float32)


# --- Grids --------------------------------------------------------------------------------------------

def _grow(m, diagonal):
    g = m.copy()
    g[1:] |= m[:-1]; g[:-1] |= m[1:]; g[:, 1:] |= m[:, :-1]; g[:, :-1] |= m[:, 1:]
    if diagonal:
        g[1:, 1:] |= m[:-1, :-1]; g[:-1, :-1] |= m[1:, 1:]; g[1:, :-1] |= m[:-1, 1:]; g[:-1, 1:] |= m[1:, :-1]
    return g


def dilate(mask, steps):
    """The mask grown by `steps` points (a cross, and every other step the diagonals too: an
    octagon, near enough a circle)."""
    m = mask.copy()
    for k in range(steps):
        m = _grow(m, k % 2 == 1)
    return m


def distance(mask, steps, cell=2.0):
    """Roughly how far (m) each point is from the mask, up to steps x cell (beyond: (steps + 1) x cell)."""
    d = np.full(mask.shape, (steps + 1) * cell, np.float32)
    m = mask.copy()
    d[m] = 0
    for k in range(1, steps + 1):
        g = _grow(m, k % 2 == 0)
        d[g & ~m] = k * cell
        m = g
    return d


def box_mean(a, r):
    """Mean over a (2r+1)^2 square (summed-area table)."""
    a = np.asarray(a, np.float64)
    p = np.pad(a, r + 1, mode="edge")
    c = p.cumsum(0).cumsum(1)
    n = 2 * r + 1
    s = c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n]
    return (s / (n * n))[: a.shape[0], : a.shape[1]].astype(np.float32)


class Noise:
    """Smooth value noise from random lattices: soft patches tens of metres across. Deterministic."""

    def __init__(self, seed):
        self.seed = seed
        self.grids = {}

    def __call__(self, x, z, cell, key=0):
        if (cell, key) not in self.grids:
            self.grids[(cell, key)] = np.random.default_rng(self.seed * 1000 + key).uniform(0, 1, (1024, 1024)).astype(np.float32)
        g = self.grids[(cell, key)]
        fx = np.asarray(x) / cell + 512.0; fz = np.asarray(z) / cell + 512.0
        i0 = np.floor(fx).astype(np.int64); j0 = np.floor(fz).astype(np.int64)
        u = fx - i0; v = fz - j0
        u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v)
        i0 %= 1023; j0 %= 1023
        return (g[j0, i0] * (1 - u) * (1 - v) + g[j0, i0 + 1] * u * (1 - v)
                + g[j0 + 1, i0] * (1 - u) * v + g[j0 + 1, i0 + 1] * u * v)

    def fbm(self, x, z, cell, key=0):
        return (self(x, z, cell, key) * 0.6 + self(x, z, cell / 2.7, key + 1) * 0.3 + self(x, z, cell / 7.3, key + 2) * 0.1)


def smoothstep(e0, e1, x):
    t = np.clip((np.asarray(x, np.float64) - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def rasterise_lines(est, lines, out=None):
    """Mark the grid points the polylines pass over (sampled every metre)."""
    m = np.zeros((est.nz, est.nx), bool) if out is None else out
    for L in lines:
        L = np.asarray(L, np.float64)
        if len(L) < 2:
            continue
        seg = np.hypot(*(L[1:] - L[:-1]).T)
        n = np.maximum(np.ceil(seg).astype(int), 1)
        for (a, b), k in zip(zip(L[:-1], L[1:]), n):
            t = np.linspace(0, 1, k + 1)
            p = a[None] + (b - a)[None] * t[:, None]
            j, i = est.point(p[:, 0], p[:, 1])
            m[j, i] = True
    return m


def rle(a):
    """Runs of (count - 1, value) over a flat u8 array, each run at most 256 long."""
    a = np.asarray(a, np.uint8).ravel()
    change = np.flatnonzero(np.diff(a)) + 1
    starts = np.concatenate([[0], change]); ends = np.concatenate([change, [len(a)]])
    n = ends - starts
    reps = (n + 255) // 256
    out = np.empty((int(reps.sum()), 2), np.uint8)
    k = 0
    for s, c, r in zip(starts.tolist(), n.tolist(), reps.tolist()):
        v = a[s]
        for q in range(r):
            m = min(c - q * 256, 256)
            out[k] = (m - 1, v)
            k += 1
    return out.tobytes()


def preview(path, rgb):
    """Save an RGB picture (uint8 rows x cols x 3), halved until it is at most 2500 across."""
    try:
        from PIL import Image
    except ImportError:
        return
    img = Image.fromarray(rgb)
    while img.size[0] > 2500:
        img = img.resize((img.size[0] // 2, img.size[1] // 2))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path)

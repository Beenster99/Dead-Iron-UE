"""Outlines: what a truck or a part looks like from the side, the front and above, as a 1 cm grid of
covered or not (a silhouette). Stored packed and zlib'd in the lock; compared with a tolerance in cells,
so added welds, rivets and plate edges of a few mm pass and a changed shape does not."""
import base64
import zlib

import numpy as np

from meshes import sample_chunks

CELL = 0.01   # metres per cell
# Views: (name, the two axes of the picture). glTF frame: x left, y up, z forward.
VIEWS = (("side", (2, 1)), ("front", (0, 1)), ("top", (0, 2)))


def silhouettes(V, F, lo=None, hi=None):
    """{view: (origin (2,), bool grid)} for triangles V, F. lo/hi fix the grid's box (the lock's)."""
    if lo is None:
        lo = V.min(axis=0) - 2 * CELL if len(V) else np.zeros(3)
        hi = V.max(axis=0) + 2 * CELL if len(V) else np.zeros(3)
    out = {}
    for name, (a, b) in VIEWS:
        o = np.array([lo[a], lo[b]])
        shape = (int(round((hi[a] - lo[a]) / CELL)) + 1, int(round((hi[b] - lo[b]) / CELL)) + 1)   # (round: the lock keeps lo/hi to 0.1 mm)
        out[name] = (o, np.zeros(shape, dtype=bool))
    for pts, _ in sample_chunks(V, F, CELL * 0.45):
        for name, (a, b) in VIEWS:
            o, g = out[name]
            ij = np.floor((pts[:, [a, b]] - o) / CELL).astype(int)
            ok = (ij[:, 0] >= 0) & (ij[:, 1] >= 0) & (ij[:, 0] < g.shape[0]) & (ij[:, 1] < g.shape[1])
            g[ij[ok, 0], ij[ok, 1]] = True
    return out


def pack(g):
    return {"shape": list(g.shape), "bits": base64.b64encode(zlib.compress(np.packbits(g.ravel()).tobytes(), 9)).decode()}


def unpack(d):
    n = d["shape"][0] * d["shape"][1]
    bits = np.unpackbits(np.frombuffer(zlib.decompress(base64.b64decode(d["bits"])), dtype=np.uint8))[:n]
    return bits.reshape(d["shape"]).astype(bool)


def dilate(g, k):
    out = g.copy()
    for _ in range(k):
        d = out.copy()
        d[1:, :] |= out[:-1, :]
        d[:-1, :] |= out[1:, :]
        d[:, 1:] |= out[:, :-1]
        d[:, :-1] |= out[:, 1:]
        d[1:, 1:] |= out[:-1, :-1]
        d[:-1, :-1] |= out[1:, 1:]
        d[1:, :-1] |= out[:-1, 1:]
        d[:-1, 1:] |= out[1:, :-1]
        out = d
    return out


def compare(old, new, tol_cells):
    """(cells new covers beyond old+tol, cells old covered that new leaves bare beyond tol)."""
    if old.shape != new.shape:
        raise ValueError("grids differ")
    grew = new & ~dilate(old, tol_cells)
    lost = old & ~dilate(new, tol_cells)
    return int(grew.sum()), int(lost.sum())


def worst_place(mask, origin, axes):
    """Where the most of a mask's cells are (metres, in the view's two axes), to name in a report."""
    ij = np.argwhere(mask)
    if not len(ij):
        return None
    c = ij.mean(axis=0)
    return [round(float(origin[0] + c[0] * CELL), 2), round(float(origin[1] + c[1] * CELL), 2)]

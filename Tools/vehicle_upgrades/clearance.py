"""
Vehicle upgrades: that an upgrade's model cuts into nothing of the truck it is made for, nor into
another upgrade that can be on her with it (Docs/VehicleUpgrades.md). Two triangles cut each other when
an edge of one passes through the other; models stand 2 mm clear of what they sit on, so touching is
not cutting. Used by Tools/vehicle_upgrades/upgrades.py, which fails if anything cuts.
"""
import numpy as np


def _edges_through(E0, E1, T):
    """For segments E0->E1 (n x 3) and triangles T (m x 3 x 3): which pairs cross (n x m)."""
    d = E1 - E0                                   # n x 3
    e1 = T[:, 1] - T[:, 0]                        # m x 3
    e2 = T[:, 2] - T[:, 0]
    pv = np.cross(d[:, None, :], e2[None, :, :])  # n x m x 3
    det = np.einsum('mj,nmj->nm', e1, pv)
    ok = np.abs(det) > 1e-12
    inv = np.where(ok, 1.0 / np.where(ok, det, 1.0), 0.0)
    tv = E0[:, None, :] - T[None, :, 0]
    u = np.einsum('nmj,nmj->nm', tv, pv) * inv
    qv = np.cross(tv, e1[None, :, :])
    v = np.einsum('nj,nmj->nm', d, qv) * inv
    t = np.einsum('mj,nmj->nm', e2, qv) * inv
    eps = 1e-4
    return ok & (u > eps) & (v > eps) & (u + v < 1 - eps) & (t > eps) & (t < 1 - eps)


def _box(T, pad=0.0):
    P = T.reshape(-1, 3)
    return P.min(0) - pad, P.max(0) + pad


def _near(T, lo, hi):
    return T[~((T.max(1) < lo).any(1) | (T.min(1) > hi).any(1))]


def cuts(A, B):
    """How many triangles of A cut into B (both n x 3 x 3, the same frame)."""
    if not len(A) or not len(B):
        return 0
    lo, hi = _box(A, 0.01)
    B = _near(B, lo, hi)
    if not len(B):
        return 0
    lo, hi = _box(B, 0.01)
    A = _near(A, lo, hi)
    hit = np.zeros(len(A), bool)
    for k in range(0, len(A), 256):
        a = A[k:k + 256]
        for i, j in ((0, 1), (1, 2), (2, 0)):
            hit[k:k + 256] |= _edges_through(a[:, i], a[:, j], B).any(1)
        for i, j in ((0, 1), (1, 2), (2, 0)):
            hit[k:k + 256] |= _edges_through(B[:, i], B[:, j], a).any(0)
    return int(hit.sum())


def _aabb_hits(T, lo, hi):
    """Which triangles of T cut the box lo..hi (separating axes; cab_models._tri_box's rule)."""
    import cab_models
    return cab_models._tri_box(T, lo, hi)


def piece_cuts(pieces, B):
    """How many of the pieces (lists of triangles, n x 3 x 3) cut into B. A piece whose own box (1 mm in)
    meets nothing of B can't; only the others are tried triangle by triangle."""
    n = 0
    for P in pieces:
        if not len(P):
            continue
        lo, hi = P.reshape(-1, 3).min(0) + 0.001, P.reshape(-1, 3).max(0) - 0.001
        hi = np.maximum(hi, lo)
        near = _near(B, lo - 0.002, hi + 0.002)
        if not len(near) or not _aabb_hits(near, lo, hi).any():
            continue
        n += cuts(P, near)
    return n

"""Nothing hangs in the air (the person, 2026-12-02: "Nothing should 'hang in the air'"; roof racks,
external mounts and plates must be visibly attached).

A truck's meshes are cut into pieces (triangles joined by shared corners, within one mesh), and two
pieces touch where any point of one is within TOUCH of the other's surface. Every piece must join, piece
by touching piece, the body that stands on the wheels (the largest group). Separate parts sit 2 mm off
the body where they meet (Docs/VEHICLES.md), well inside TOUCH; a gap you can see (a centimetre or
more) is not.
"""
import numpy as np

from meshes import placed, on_truck, sample_triangles

TOUCH = 0.006      # metres: closer than this is touching (separate parts sit 2 mm apart)
SAMPLE = 0.02      # metres between points sampled on a piece to test against another's triangles


def find(parent, i):
    while parent[i] != i:
        parent[i] = parent[parent[i]]
        i = parent[i]
    return i


def components(n, edges):
    """Vectorised union-find: component root of each of n nodes for edges (k,2)."""
    parent = np.arange(n)
    if len(edges) == 0:
        return parent
    a, b = edges[:, 0], edges[:, 1]
    while True:
        pa, pb = parent[a], parent[b]
        m = pa != pb
        if not m.any():
            break
        lo, hi = np.minimum(pa, pb)[m], np.maximum(pa, pb)[m]
        np.minimum.at(parent, hi, lo)
        while True:
            pp = parent[parent]
            if (pp == parent).all():
                break
            parent = pp
    return parent


def pieces(V, F):
    """Label per triangle: triangles sharing a corner (welded to 0.1 mm) are one piece."""
    if len(F) == 0:
        return np.zeros(0, dtype=np.int64)
    key = np.round(V / 1e-4).astype(np.int64)
    _, weld = np.unique(key, axis=0, return_inverse=True)
    weld = weld.ravel()
    W = weld[F]
    edges = np.vstack([W[:, [0, 1]], W[:, [1, 2]]])
    root = components(weld.max() + 1, edges)
    _, lab = np.unique(root[W[:, 0]], return_inverse=True)
    return lab.ravel()


def point_tri_dist2(P, A, B, C):
    """Squared distance from points P (n,3) to triangles (A,B,C) each (n,3), pairwise rows (Ericson)."""
    ab, ac, ap = B - A, C - A, P - A
    d1 = (ab * ap).sum(1); d2 = (ac * ap).sum(1)
    bp = P - B
    d3 = (ab * bp).sum(1); d4 = (ac * bp).sum(1)
    cp = P - C
    d5 = (ab * cp).sum(1); d6 = (ac * cp).sum(1)
    va = d3 * d6 - d5 * d4
    vb = d5 * d2 - d1 * d6
    vc = d1 * d4 - d3 * d2
    denom = va + vb + vc
    denom = np.where(np.abs(denom) < 1e-20, 1e-20, denom)
    v = vb / denom
    w = vc / denom
    Q = A + ab * v[:, None] + ac * w[:, None]   # inside the face
    # Regions (later assignments win in order of precedence below).
    def seg(X, Y, t):
        return X + (Y - X) * np.clip(t, 0, 1)[:, None]
    bc = C - B
    t_ab = d1 / np.maximum((ab * ab).sum(1), 1e-20)
    t_ac = d2 / np.maximum((ac * ac).sum(1), 1e-20)
    t_bc = ((P - B) * bc).sum(1) / np.maximum((bc * bc).sum(1), 1e-20)
    inside = (va > 0) & (vb > 0) & (vc > 0)
    cand = np.stack([seg(A, B, t_ab), seg(A, C, t_ac), seg(B, C, t_bc)], 0)
    dd = ((cand - P[None]) ** 2).sum(2).min(0)
    di = ((Q - P) ** 2).sum(1)
    return np.where(inside, np.minimum(di, dd), dd)


def touches(Pa, Tb, tol):
    """Whether any point of Pa is within tol of any triangle Tb (m,3,3)."""
    if len(Pa) == 0 or len(Tb) == 0:
        return False
    lo = Tb.min(1) - tol
    hi = Tb.max(1) + tol
    # Only the points near Tb's box and the triangles near Pa's box can be within tol (same answer, far
    # less work when a big, finely cut piece meets a small one).
    near_p = ((Pa >= lo.min(0)) & (Pa <= hi.max(0))).all(1)
    Pa = Pa[near_p]
    if not len(Pa):
        return False
    near_t = ((hi >= Pa.min(0)) & (lo <= Pa.max(0))).all(1)
    Tb, lo, hi = Tb[near_t], lo[near_t], hi[near_t]
    if not len(Tb):
        return False
    step = max(1, 2_000_000 // max(1, len(Tb)))
    for s in range(0, len(Pa), step):
        P = Pa[s:s + step]
        near = ((P[:, None, :] >= lo[None]) & (P[:, None, :] <= hi[None])).all(2)
        pi, ti = np.nonzero(near)
        if not len(pi):
            continue
        d2 = point_tri_dist2(P[pi], Tb[ti, 0], Tb[ti, 1], Tb[ti, 2])
        if (d2 <= tol * tol).any():
            return True
    return False


def inside(p, Tb):
    """Whether point p is inside the closed surface Tb (m,3,3): odd crossings of a ray (skewed, so it
    misses edges)."""
    d = np.array([0.5773, 0.5801, 0.5745])
    e1 = Tb[:, 1] - Tb[:, 0]
    e2 = Tb[:, 2] - Tb[:, 0]
    h = np.cross(d, e2)
    a = (e1 * h).sum(1)
    ok = np.abs(a) > 1e-12
    f = np.where(ok, 1.0 / np.where(ok, a, 1), 0)
    s = p - Tb[:, 0]
    u = f * (s * h).sum(1)
    q = np.cross(s, e1)
    v = f * (q @ d)
    t = f * (e2 * q).sum(1)
    hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 1e-9)
    return bool(hit.sum() % 2)


def check(pm, tol=TOUCH, sample=SAMPLE):
    """pm: [(part, Mesh)]. Returns (groups, pieces info) where groups lists every group of pieces not
    joined to the main body: {"parts": [...], "triangles": n, "at": [x,y,z], "size": [...]}."""
    Vs, Fs, P_of = [], [], []
    base = 0
    for k, (p, m) in enumerate(pm):
        if m is None or not on_truck(p) or m.triangles == 0:
            continue
        V, F, _ = placed(m, p)
        lab = pieces(V, F)
        Vs.append(V)
        Fs.append(F + base)
        P_of.append((k, lab))
        base += len(V)
    if not Vs:
        return [], 0
    V = np.vstack(Vs)
    F = np.vstack(Fs)
    piece = []
    part_of = []
    off = 0
    for k, lab in P_of:
        piece.append(lab + off)
        part_of.extend([k] * (lab.max() + 1))
        off += lab.max() + 1
    piece = np.concatenate(piece)
    part_of = np.array(part_of)
    n = off
    T = V[F]                                           # (m,3,3)
    order = np.argsort(piece, kind="stable")
    starts = np.searchsorted(piece[order], np.arange(n + 1))
    tri_of = [order[starts[i]:starts[i + 1]] for i in range(n)]
    lo = np.array([T[t].reshape(-1, 3).min(0) for t in tri_of])
    hi = np.array([T[t].reshape(-1, 3).max(0) for t in tri_of])
    pts_cache = {}

    def pts(i):
        if i not in pts_cache:
            t = tri_of[i]
            Pv = T[t].reshape(-1, 3)
            Ps, _ = sample_triangles(V, F[t], sample)
            pts_cache[i] = np.vstack([Pv, Ps])
        return pts_cache[i]

    def near(a, b):
        """touches(pts(a), triangles of b), looking only at a's points inside b's box and b's triangles
        whose own boxes reach a's box (the same answer, far fewer pairs on a truck of thousands of pieces)."""
        P = pts(a)
        P = P[((P >= lo[b] - tol) & (P <= hi[b] + tol)).all(1)]
        if not len(P):
            return False
        Tb = T[tri_of[b]]
        Tb = Tb[((Tb.max(1) >= lo[a] - tol) & (Tb.min(1) <= hi[a] + tol)).all(1)]
        return touches(P, Tb, tol)

    parent = list(range(n))
    # Candidate pairs: boxes within tol.
    pairs = []
    blk = 512
    for s in range(0, n, blk):
        ov = ((lo[s:s + blk, None, :] <= hi[None, :, :] + tol) & (hi[s:s + blk, None, :] >= lo[None, :, :] - tol)).all(2)
        i, j = np.nonzero(ov)
        i = i + s
        keep = i < j
        pairs.append(np.stack([i[keep], j[keep]], 1))
    pairs = np.vstack(pairs) if pairs else np.zeros((0, 2), dtype=int)
    # Cheap first: smaller pieces first, so big panels' points are sampled least.
    size = np.array([len(t) for t in tri_of])
    pairs = pairs[np.argsort(np.minimum(size[pairs[:, 0]], size[pairs[:, 1]]), kind="stable")]
    for i, j in pairs:
        ri, rj = find(parent, i), find(parent, j)
        if ri == rj:
            continue
        a, b = (i, j) if size[i] <= size[j] else (j, i)
        if near(a, b) or near(b, a) \
                or inside(T[tri_of[a]][0, 0], T[tri_of[b]]) or inside(T[tri_of[b]][0, 0], T[tri_of[a]]):
            # (Touching, or the smaller piece set into the bigger: a boss in a casting, a pin in a bush.)
            parent[max(ri, rj)] = min(ri, rj)
    roots = np.array([find(parent, i) for i in range(n)])
    tris = np.bincount(roots, weights=size, minlength=n)
    main = int(np.argmax(tris))
    groups = []
    for r in np.unique(roots):
        if r == main:
            continue
        mem = np.nonzero(roots == r)[0]
        allt = np.concatenate([tri_of[i] for i in mem])
        P = T[allt].reshape(-1, 3)
        glo, ghi = P.min(0), P.max(0)
        # Nearest gap to the main body (box distance, a lower bound) for the report.
        mm = roots == main
        gap = np.maximum(0, np.maximum(lo[mm] - ghi, glo - hi[mm])).max(1).min() if mm.any() else None
        groups.append({
            "parts": sorted({pm[part_of[i]][0]["id"] for i in mem}),
            "pieces": int(len(mem)),
            "triangles": int(len(allt)),
            "at": [round(float(x), 3) for x in (glo + ghi) / 2],
            "size": [round(float(x), 3) for x in ghi - glo],
            "gapAtLeast": None if gap is None else round(float(gap), 3),
        })
    groups.sort(key=lambda g: -g["triangles"])
    return groups, n

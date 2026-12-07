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


def touches(Pa, Tb, tol, boxes=None):
    """Whether any point of Pa is within tol of any triangle Tb (m,3,3). boxes: Tb's triangles' (lo, hi)
    already grown by tol, when the caller keeps them."""
    if len(Pa) == 0 or len(Tb) == 0:
        return False
    if boxes is None:
        lo = Tb.min(1) - tol
        hi = Tb.max(1) + tol
    else:
        lo, hi = boxes
    # (Prune first: only triangles near Pa's box, and only points near what is left; same answer, much faster
    # on long pieces such as a rope or a weld bead.)
    near_t = ((lo <= Pa.max(0)) & (hi >= Pa.min(0))).all(1)
    if not near_t.any():
        return False
    Tb, lo, hi = Tb[near_t], lo[near_t], hi[near_t]
    Pa = Pa[((Pa >= lo.min(0)) & (Pa <= hi.max(0))).all(1)]
    if len(Pa) == 0:
        return False
    if len(Pa) * len(Tb) <= 2_000_000:
        return _touches_brute(Pa, Tb, lo, hi, tol)
    # Many points against many triangles (a long weld bead against a rope): bucket both in a grid of cells
    # and test each point only against the triangles whose grown boxes share its cell.
    cell = max(4 * tol, float(np.median((hi - lo).max(1))))
    o = lo.min(0)
    t0 = np.floor((lo - o) / cell).astype(np.int64)
    t1 = np.floor((hi - o) / cell).astype(np.int64)
    span = t1 - t0 + 1
    n = span.prod(1)
    if n.sum() > 20_000_000:
        return _touches_brute(Pa, Tb, lo, hi, tol)
    ti = np.repeat(np.arange(len(Tb)), n)
    k = np.arange(n.sum()) - np.repeat(np.cumsum(n) - n, n)
    sx, sy = np.repeat(span[:, 0], n), np.repeat(span[:, 1], n)
    cx = np.repeat(t0[:, 0], n) + k % sx
    cy = np.repeat(t0[:, 1], n) + (k // sx) % sy
    cz = np.repeat(t0[:, 2], n) + k // (sx * sy)
    M = 1 << 20
    tkey = (cx * M + cy) * M + cz
    order = np.argsort(tkey, kind="stable")
    tkey, ti = tkey[order], ti[order]
    pc = np.floor((Pa - o) / cell).astype(np.int64)
    pkey = (pc[:, 0] * M + pc[:, 1]) * M + pc[:, 2]
    a = np.searchsorted(tkey, pkey, "left")
    b = np.searchsorted(tkey, pkey, "right")
    cnt = b - a
    has = cnt > 0
    if not has.any():
        return False
    pidx = np.repeat(np.nonzero(has)[0], cnt[has])
    off = np.arange(cnt[has].sum()) - np.repeat(np.cumsum(cnt[has]) - cnt[has], cnt[has])
    tidx = ti[np.repeat(a[has], cnt[has]) + off]
    for s in range(0, len(pidx), 1_000_000):
        P, Ti = Pa[pidx[s:s + 1_000_000]], tidx[s:s + 1_000_000]
        m = ((P >= lo[Ti]) & (P <= hi[Ti])).all(1)
        if not m.any():
            continue
        P, Ti = P[m], Ti[m]
        d2 = point_tri_dist2(P, Tb[Ti, 0], Tb[Ti, 1], Tb[Ti, 2])
        if (d2 <= tol * tol).any():
            return True
    return False


def _touches_brute(Pa, Tb, lo, hi, tol):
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
    tri_cache = {}

    def tris(i):
        """A piece's triangles and their boxes grown by tol (kept: big pieces are tried against many)."""
        if i not in tri_cache:
            Ti = T[tri_of[i]]
            tri_cache[i] = (Ti, (Ti.min(1) - tol, Ti.max(1) + tol))
        return tri_cache[i]

    def pts(i):
        if i not in pts_cache:
            t = tri_of[i]
            Pv = T[t].reshape(-1, 3)
            Ps, _ = sample_triangles(V, F[t], sample)
            pts_cache[i] = np.vstack([Pv, Ps])
        return pts_cache[i]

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
    # Pairs with a big piece first, so the body forms early and the many small pieces on it (rivets, bolts, weld
    # beads, tread) each join it in one test instead of being tried against all their small neighbours; within
    # that, smaller pieces first, so big panels' points are sampled least. (Joining doesn't depend on order.)
    size = np.array([len(t) for t in tri_of])
    big = np.maximum(size[pairs[:, 0]], size[pairs[:, 1]])
    small = np.minimum(size[pairs[:, 0]], size[pairs[:, 1]])
    pairs = pairs[np.lexsort((small, -big))]
    for i, j in pairs:
        ri, rj = find(parent, i), find(parent, j)
        if ri == rj:
            continue
        a, b = (i, j) if size[i] <= size[j] else (j, i)
        Ta, Tb = tris(a), tris(b)
        if touches(pts(a), Tb[0], tol, Tb[1]) or touches(pts(b), Ta[0], tol, Ta[1]) \
                or inside(Ta[0][0, 0], Tb[0]) or inside(Tb[0][0, 0], Ta[0]):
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

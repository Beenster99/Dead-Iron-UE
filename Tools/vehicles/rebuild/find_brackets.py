"""Where a rebuilt truck's parts need a bracket (the person, 2 Dec 2026: "Nothing should 'hang in the air'").

For each part named, taken on its own against the truck without her add-ons (an add-on must stand on the truck
by itself, not on another add-on that may not be fitted): its pieces are joined where they touch (as floating.py
does), and every group of pieces that touches neither the truck nor a joined group gets the shortest stay to
whatever is nearest: {"part": [[a, b], ...]} with a on the piece and b on the truck (design frame, absolute).
The truck's own script turns each into a stay or a spacer (drover.py `stay`).

    python3 Tools/vehicles/rebuild/find_brackets.py drover upg_airHorns,engine,... [left,out] > .../blender/drover_brackets.json

Run it on the truck built without stays. `left,out`: parts not counted as the truck for this run (a piece that only
touches another loose part, as the Drover's injector rail touches only its glow plugs, still needs its stay).
"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import floating  # noqa: E402
from meshes import ROOT, load_mesh, on_truck, placed, sample_triangles  # noqa: E402

TOL = floating.TOUCH


def nearest(P, Q, block=400):
    """The closest pair between point sets P and Q: (distance, p, q)."""
    best = (1e9, None, None)
    Q32 = Q.astype(np.float32)
    for s in range(0, len(P), block):
        A = P[s:s + block].astype(np.float32)
        d = ((A[:, None, :] - Q32[None]) ** 2).sum(2)
        k = int(d.argmin())
        i, j = divmod(k, len(Q))
        if d[i, j] < best[0]:
            best = (float(d[i, j]), P[s + i], Q[j])
    return float(np.sqrt(best[0])), best[1], best[2]


def points(V, F, spacing=0.02, cap=4000):
    S, _ = sample_triangles(V, F, spacing)
    P = np.vstack([V[np.unique(F)], S]) if len(S) else V[np.unique(F)]
    if len(P) > cap:
        P = P[np.linspace(0, len(P) - 1, cap).astype(int)]
    return P


def brackets(kind, pids, without=()):
    d = os.path.join(ROOT, "Data", "VehiclesRebuild", kind)
    v = json.load(open(os.path.join(d, "vehicle.json")))
    geo = {}
    for p in v["parts"]:
        f = p.get("file")
        if f and on_truck(p) and os.path.exists(os.path.join(d, f)):
            V, F, _ = placed(load_mesh(os.path.join(d, f)), p)
            geo[p["id"]] = (V, F)
    out = {}
    for pid in pids:
        if pid not in geo:
            continue
        V, F = geo[pid]
        lo, hi = V.min(0) - 1.0, V.max(0) + 1.0
        Tb = []
        for q, (Vq, Fq) in geo.items():
            if q == pid or q.startswith("upg_") or q in without:
                continue
            T = Vq[Fq]
            T = T[((T.max(1) >= lo) & (T.min(1) <= hi)).all(1)]
            if len(T):
                Tb.append(T)
        Tb = np.vstack(Tb)
        boxes = (Tb.min(1) - TOL, Tb.max(1) + TOL)
        lab = floating.pieces(V, F)
        n = int(lab.max()) + 1
        tri = [F[lab == i] for i in range(n)]
        pts = [points(V, t) for t in tri]
        blo = np.array([V[t].reshape(-1, 3).min(0) for t in tri])
        bhi = np.array([V[t].reshape(-1, 3).max(0) for t in tri])
        on = [floating.touches(pts[i], Tb, TOL, boxes) for i in range(n)]
        parent = list(range(n))
        for i in range(n):
            near = np.nonzero(((blo <= bhi[i] + TOL) & (bhi >= blo[i] - TOL)).all(1))[0]
            for j in near:
                if j <= i or floating.find(parent, i) == floating.find(parent, int(j)):
                    continue
                Ti, Tj = V[tri[i]], V[tri[int(j)]]
                if floating.touches(pts[i], Tj, TOL) or floating.touches(pts[int(j)], Ti, TOL) \
                        or floating.inside(Ti[0, 0], Tj) or floating.inside(Tj[0, 0], Ti):
                    parent[floating.find(parent, int(j))] = floating.find(parent, i)
        root = np.array([floating.find(parent, i) for i in range(n)])
        groups = {r: np.nonzero(root == r)[0] for r in np.unique(root)}
        fixed = [r for r, mem in groups.items() if any(on[i] for i in mem)]
        loose = sorted((r for r in groups if r not in fixed), key=lambda r: -sum(len(tri[i]) for i in groups[r]))
        Qb = points(Tb.reshape(-1, 3), np.arange(len(Tb) * 3).reshape(-1, 3), 0.02, cap=10 ** 9)
        Qx = [pts[i] for r in fixed for i in groups[r]]
        stays = []
        for r in loose:
            P = np.vstack([pts[i] for i in groups[r]])
            if len(P) > 3000:
                P = P[np.linspace(0, len(P) - 1, 3000).astype(int)]
            Q = np.vstack([Qb] + Qx)
            m = 0.1
            while True:
                near = Q[((Q >= P.min(0) - m) & (Q <= P.max(0) + m)).all(1)]
                if len(near):
                    dist, a, b = nearest(P, near)
                    if dist <= m or m > 4:
                        break
                m *= 2
            stays.append([[round(float(x), 4) for x in a], [round(float(x), 4) for x in b]])
            Qx += [pts[i] for i in groups[r]]          # joined now: later groups may stand on it
        if stays:
            out[pid] = stays
        print("%-22s %4d pieces, %d groups, %d stays" % (pid, n, len(groups), len(stays)), file=sys.stderr, flush=True)
    return out


if __name__ == "__main__":
    print(json.dumps(brackets(sys.argv[1], sys.argv[2].split(","), sys.argv[3].split(",") if len(sys.argv) > 3 else ()), indent=0))

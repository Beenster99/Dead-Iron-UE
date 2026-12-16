"""The estate's Water plugin bodies (Docs/Water.md, "Unreal's Water plugin"), for Tools/map/make_terrain.py.

The sea, the lochs and the two rivers (Saddell Water, Glenlussa Water) are drawn by Unreal's Water plugin:
an ocean, lakes and rivers. The hill burns keep make_terrain's shaped ribbons (the plugin can't stand water
on a fall or a rapid). make_terrain hands this module the masks and lines it already works out and writes
what comes back to build/map/terrain/water_bodies.json, which Tools/water/ue_build_water_bodies.py turns
into actors.

Everything here is in the sim's frame (metres; x east, z south, y up). The builder converts to Unreal.

    ocean   {"level": m, "loops": [[[x, z], ...], ...]}       the sea's outline(s) in the field, closed loops
    lakes   [{"level": m, "loop": [[x, z], ...]}]             one closed loop per loch, 1 m outside its water
    rivers  [{"name", "points": [[x, z, y], ...], "width": [m], "drawn": [m], "depth": [m],
             "velocity": [m/s], "joins": str}]                 drawn: the width the plugin draws (drawn_width)

The rivers' points are the burn's own line at its water line, thinned while the surface stays within
VERT_TOL of the line the trucks wade in (FEstateWater interpolates the same line linearly, so the drawn
surface is the felt one). check() asserts it.
"""
import numpy as np

LAT_TOL = 0.25      # m: a river point may be dropped while the line stays this close across
VERT_TOL = 0.005    # m: ... and its water surface this close (the 1 cm water:match check has room)
MAX_GAP = 40.0      # m: never more than this between a river's points (the plugin's width and depth are per point)
LOCH_MARGIN = 1     # 2 m cells a loch's outline stands outside its water (the ground hides the rest)


def _dist_to_seg(p, a, b):
    """Distance in x-z from p to segment a-b, and the fraction along it."""
    ab = b[:2] - a[:2]
    L2 = float(ab @ ab)
    t = 0.0 if L2 <= 0 else float(np.clip((p[:2] - a[:2]) @ ab / L2, 0.0, 1.0))
    q = a[:2] + ab * t
    return float(np.hypot(*(p[:2] - q))), t


def thin(P, lat_tol=LAT_TOL, vert_tol=VERT_TOL):
    """Indices of the points of P (n, 3: x, z, y) kept: Douglas-Peucker in plan and in height at once."""
    n = len(P)
    if n <= 2:
        return list(range(n))
    seg = np.hypot(*np.diff(P[:, :2], axis=0).T)
    s = np.concatenate([[0.0], np.cumsum(seg)])
    keep = np.zeros(n, bool)
    keep[0] = keep[-1] = True
    stack = [(0, n - 1)]
    while stack:
        a, b = stack.pop()
        if b - a < 2:
            continue
        worst, wk = 0.0, -1
        for k in range(a + 1, b):
            d, _ = _dist_to_seg(P[k], P[a], P[b])
            # The height the plugin's straight piece gives at this point, by distance along the line.
            f = (s[k] - s[a]) / max(s[b] - s[a], 1e-9)
            dy = abs(P[a, 2] + (P[b, 2] - P[a, 2]) * f - P[k, 2])
            e = max(d / lat_tol, dy / vert_tol)
            if e > worst:
                worst, wk = e, k
        if worst > 1.0 or s[b] - s[a] > MAX_GAP:
            if worst <= 1.0 or wk < 0:
                # (Only too long: split it by distance, not by a rounding error's worst point.)
                wk = int(np.clip(np.searchsorted(s, 0.5 * (s[a] + s[b])), a + 1, b - 1))
            keep[wk] = True
            stack += [(a, wk), (wk, b)]
    return [int(i) for i in np.nonzero(keep)[0]]


def loops(mask):
    """The boundary loops of a 2D bool mask of cells, as lists of (i, j) grid corners, each closed (first not
    repeated), the True side on the left walking round. Straight runs are merged."""
    m = np.pad(mask.astype(bool), 1)
    nxt = {}
    rows, cols = m.shape
    # Each edge between a True cell and a False one, directed so the True cell is on its left.
    J, I = np.nonzero(m)
    for j, i in zip(J, I):
        ci, cj = i - 1, j - 1          # back to the unpadded cell
        if not m[j - 1, i]:            # north edge: walk west to east... (y down: north is j-1)
            nxt.setdefault((ci + 1, cj), []).append((ci, cj))
        if not m[j + 1, i]:
            nxt.setdefault((ci, cj + 1), []).append((ci + 1, cj + 1))
        if not m[j, i - 1]:
            nxt.setdefault((ci, cj), []).append((ci, cj + 1))
        if not m[j, i + 1]:
            nxt.setdefault((ci + 1, cj + 1), []).append((ci + 1, cj))
    out = []
    while nxt:
        start = next(iter(nxt))
        loop = [start]
        cur = start
        while True:
            outs = nxt.get(cur)
            if not outs:
                break
            p = outs.pop()
            if not outs:
                del nxt[cur]
            if p == start:
                break
            loop.append(p)
            cur = p
        # Merge straight runs.
        if len(loop) >= 3:
            L = np.array(loop)
            prev = np.roll(L, 1, 0); nx_ = np.roll(L, -1, 0)
            turn = (L[:, 0] - prev[:, 0]) * (nx_[:, 1] - L[:, 1]) - (L[:, 1] - prev[:, 1]) * (nx_[:, 0] - L[:, 0])
            L = L[turn != 0]
            out.append([tuple(map(int, p)) for p in L])
    return out


def smooth(loop, tol):
    """A cell-staircase loop made a smooth closed outline: thinned to tol (closed Douglas-Peucker), then
    two rounds of corner cutting (Chaikin). The margin it was grown by covers what the cutting takes in."""
    L = np.asarray(loop, np.float64)
    if len(L) < 4:
        return L
    # Split the loop at its two farthest-apart points and thin each half as an open line.
    a = 0
    b = int(np.argmax(np.hypot(*(L - L[0]).T)))
    halves = [np.vstack([L[a:b + 1]]), np.vstack([L[b:], L[:1]])]
    keep = []
    for h in halves:
        k = thin(np.column_stack([h, np.zeros(len(h))]), lat_tol=tol)
        keep.append(h[k[:-1]])
    L = np.vstack(keep)
    for _ in range(2):
        n = np.roll(L, -1, 0)
        L = np.stack([0.75 * L + 0.25 * n, 0.25 * L + 0.75 * n], 1).reshape(-1, 2)
    return L


def grow(mask, r):
    out = mask.copy()
    for _ in range(r):
        g = out.copy()
        g[1:] |= out[:-1]; g[:-1] |= out[1:]; g[:, 1:] |= out[:, :-1]; g[:, :-1] |= out[:, 1:]
        out = g
    return out


def ocean(blk, B, cell, x0, z0, level):
    """The sea's loops from make_terrain's 8 m sea blocks."""
    ls = loops(blk)
    ls.sort(key=len, reverse=True)
    out = []
    for lp in ls:
        L = smooth([(x0 + i * B * cell, z0 + j * B * cell) for (i, j) in lp], B * cell * 0.5)
        out.append([[round(float(x), 2), round(float(z), 2)] for x, z in L])
    return {"level": float(level), "loops": out}


def lake(cells, i0, j0, cell, x0, z0, level):
    ls = loops(grow(cells, LOCH_MARGIN))
    if not ls:
        return None
    lp = max(ls, key=len)
    # (The mask was grown in place, so its corners are cells of the same window.)
    L = smooth([(x0 + (i0 + i) * cell, z0 + (j0 + j) * cell) for (i, j) in lp], cell * 0.5)
    return {"level": float(level), "loop": [[round(float(x), 2), round(float(z), 2)] for x, z in L]}


DRAWN_MOST = 20.48  # m: a river is drawn at most this wide (the plugin's default, what every river had to 16 Dec)
DRAWN_DRY = 0.03    # m: a drawn edge stands on ground at least this far over the water ...
DRAWN_HOLD = 0.5    # m: ... and stays over it this far further out


def drawn_width(P, nrm, water, half, height, most=DRAWN_MOST, step=0.25):
    """(n,) the width each river point is drawn at: the narrowest from 2 half to `most` whose edges, both
    sides, stand on dry ground (DRAWN_DRY over the water, held DRAWN_HOLD m on out), so the surface ends under
    the banks; `most` where no width does. height(x, z) the ground, vectorised.
    (16 Dec: drawn 20.48 m everywhere, the river spread out over any low ground within 10 m of its line, the
    ford track beside Saddell Water 0.4 m under it, and stood there as a pale flat patch with straight edges.)"""
    offs = np.arange(half, most / 2 + 1e-6, step)
    hold = int(round(DRAWN_HOLD / step))
    dry = np.ones((len(P), len(offs)), bool)
    for sg in (-1.0, 1.0):
        for j, o in enumerate(offs):
            q = P + sg * o * nrm
            dry[:, j] &= height(q[:, 0], q[:, 1]) >= water + DRAWN_DRY
    ok = dry.copy()
    for k in range(1, hold + 1):
        ok[:, :-k] &= dry[:, k:]
        ok[:, -k:] = False
    out = np.full(len(P), float(most))
    has = ok.any(axis=1)
    out[has] = 2.0 * offs[np.argmax(ok[has], axis=1)]
    # (Linear between points along the spline: each point is drawn as wide as its neighbours need.)
    pad = np.pad(out, 1, mode="edge")
    return np.maximum(np.maximum(pad[:-2], pad[1:-1]), pad[2:])


def river(name, P, water, width, depth, speed, joins, drawn=None):
    """One river run: P (n, 2) its line, water (n,) its surface, per-point width/depth/speed, and the width
    each point is drawn at (drawn_width), None for DRAWN_MOST."""
    Q = np.column_stack([P, water])
    k = thin(Q)
    drawn = np.full(len(P), DRAWN_MOST) if drawn is None else np.asarray(drawn, np.float64)
    # (A kept point is drawn as wide as any point thinned out beside it needed.)
    kk = list(k)
    drawn = {i: float(drawn[(kk[n - 1] if n else i):(kk[n + 1] if n + 1 < len(kk) else i) + 1].max())
             for n, i in enumerate(kk)}
    return {"name": name, "joins": joins,
            "points": [[round(float(Q[i, 0]), 3), round(float(Q[i, 1]), 3), round(float(Q[i, 2]), 4)] for i in k],
            "width": [round(float(width[i]), 3) for i in k],
            "drawn": [round(float(drawn[i]), 3) for i in k],
            "depth": [round(float(depth[i]), 3) for i in k],
            "velocity": [round(float(speed[i]), 3) for i in k],
            "full": len(P)}


def surface_along(rv, x, z):
    """The river's drawn surface (linear between its kept points) at the point of its line nearest (x, z)."""
    pts = np.array(rv["points"], np.float64)
    best, y = 1e18, None
    for a, b in zip(pts[:-1], pts[1:]):
        d, t = _dist_to_seg(np.array([x, z, 0.0]), a, b)
        if d < best:
            best, y = d, a[2] + (b[2] - a[2]) * t
    return y, best


def check(bodies, feats):
    """Every original river point is within VERT_TOL (plus rounding) of the drawn surface, and the loops close."""
    worst = 0.0
    n = 0
    by_name = {}
    for rv in bodies["rivers"]:
        by_name.setdefault(rv["name"], []).append(rv)
    for s in feats["streams"]:
        if s["kind"] != "river":
            continue
        for (x, z), w in zip(s["line"], s["water"]):
            best = None
            for rv in by_name.get(s.get("name") or "river", []):
                y, d = surface_along(rv, x, z)
                if d < 0.05 and (best is None or abs(y - w) < abs(best - w)):
                    best = y
            if best is None:
                continue          # (in the sea or a loch: that body's surface)
            worst = max(worst, abs(best - w))
            n += 1
    assert n > 0, "no river point is on a drawn river"
    assert worst <= VERT_TOL + 0.001, "a river's drawn surface is %.1f cm off the felt one" % (worst * 100)
    for lk in bodies["lakes"]:
        assert len(lk["loop"]) >= 3
    for lp in bodies["ocean"]["loops"] if bodies.get("ocean") else []:
        assert len(lp) >= 3
    return "check: %d river points on the drawn surface within %.1f mm; %d lakes, %d sea loops" % (
        n, worst * 1000, len(bodies["lakes"]), len(bodies["ocean"]["loops"]) if bodies.get("ocean") else 0)


if __name__ == "__main__":
    # Self-test of the pieces (CI: .github/workflows/water.yml).
    m = np.zeros((6, 6), bool); m[1:4, 2:5] = True
    ls = loops(m)
    assert len(ls) == 1 and sorted(ls[0]) == sorted([(2, 1), (5, 1), (5, 4), (2, 4)]), ls
    m[2, 3] = False                      # a hole: two loops
    assert len(loops(m)) == 2
    t = np.linspace(0, 100, 101)
    P = np.column_stack([t, np.zeros_like(t), 10 - 0.02 * t])
    k = thin(P)
    assert k[0] == 0 and k[-1] == 100 and len(k) <= 5, k       # a straight, even slope: a few points (MAX_GAP)
    P[50, 2] += 0.02
    assert 50 in thin(P)
    print("water_bodies self-test: PASS")

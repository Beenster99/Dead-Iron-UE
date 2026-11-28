"""The burns' ribbons with what the water shader needs (Docs/Water.md, W2), for Tools/map/make_terrain.py.

make_terrain builds each burn as a ribbon of three rows (its two sunk edges and its water line). This
makes one run of it into triangles and adds, per vertex:

    TEXCOORD_0  (metres along the burn, metres across): the flow's direction (as before);
    TEXCOORD_1  (the current's speed at the middle, m/s, as designed; the water's depth there, m): the
                material runs its ripples at that speed (quicker in narrows and on steep runs) and foams
                the shallows and the fast water;
    TEXCOORD_2  (dense 0..1, 0): 1 on a ford's stretch, where the ribbon is cut into 25 cm squares so
                the reactive ripples (the bow wave, the wake) can move the surface itself. It falls to 0 on
                the stretch's end rows, so the dense part meets the plain ribbon edge to edge.

The dense part is the same surface as the plain ribbon (each quad cut up bilinearly between its own
corners), so nothing new can z-fight: no second water surface, no new plane near the ground.

The current is FEstateWater's (Source/DeadIron/Sim/Water/EstateWater.cpp DesignCurrent): Manning's
D^(2/3) S^(1/2) / n, n = 0.07, the slope over 7 points, clamped to 0.12..1.6 m/s. SimTest/Water checks
the C++; check_current() below checks this copy against the numbers in Docs/Water.md.
"""
import math
import numpy as np

MANNING = 0.07
MIN_CURRENT, MAX_CURRENT, MIN_SLOPE = 0.12, 1.6, 0.0005
FORD_REACH = 18.0     # m of burn either side of a ford made dense
DENSE_STEP = 0.25     # m, the dense squares
SHORE_NEAR = 0.04     # m: a dense vertex less than this over the ground is shore
SHORE_SINK = 0.05     # m: and is sunk this far under it


def design_current(line, water, bed):
    """Per line point: the current at the middle of the stretch starting there (the last takes the one before)."""
    n = len(line)
    seg = np.hypot(*np.diff(line, axis=0).T) if n > 1 else np.zeros(0)
    out = np.zeros(n)
    for k in range(n):
        kk = min(max(k, 0), n - 2)
        a, b = max(0, kk - 3), min(n - 1, kk + 4)
        L = seg[a:b].sum()
        slope = max(MIN_SLOPE, abs(water[a] - water[b]) / L if L > 0 else 0.0)
        depth = max(0.05, 0.5 * ((water[kk] - bed[kk]) + (water[kk + 1] - bed[kk + 1])))
        out[k] = min(MAX_CURRENT, max(MIN_CURRENT, depth ** (2.0 / 3.0) * math.sqrt(slope) / MANNING))
    return out


def ford_mask(line, fords):
    """Per line point: whether it is within FORD_REACH m of a ford on this burn."""
    m = np.zeros(len(line), bool)
    for f in fords:
        d = np.hypot(line[:, 0] - f["x"], line[:, 1] - f["z"])
        if d.min() < 3.0:
            m |= d < FORD_REACH
    return m


def ribbon_run(rows, along, half, speed, depth, dense, ground=None):
    """rows: 3 arrays (n, 3) of the run's points (sim x, y, z): the -half edge, the water line, the +half
    edge. along: (n,) metres. speed: (n,) m/s. depth: 3 arrays (n,) of the water's depth at each row's
    points. dense: (n,) bool, points on a ford's stretch. ground(x, z): the terrain's height (arrays).
    Returns pos, uv0, uv1, uv2, tris.

    Where a dense vertex comes within a few cm of the ground (the shore, where the plain ribbon crosses
    the bank at a slant) it is sunk 5 cm under it, so no small dense triangle lies in the ground's plane."""
    n = len(along)
    across = (-half, 0.0, half)
    P, U0, U1, U2, T = [], [], [], [], []
    count = 0

    def add(p, u0, u1, u2):
        nonlocal count
        P.append(p); U0.append(u0); U1.append(u1); U2.append(u2)
        count += len(p)
        return count - len(p)

    # The plain ribbon: one vertex per row point (dense flag 0 on all of them).
    base = add(np.concatenate(rows), np.concatenate([np.stack([along, np.full(n, v)], -1) for v in across]),
               np.concatenate([np.stack([speed, d], -1) for d in depth]), np.zeros((3 * n, 2)))
    for k in range(n - 1):
        seg_dense = dense[k] and dense[k + 1]
        for c in range(2):
            a, b, cc, dd = base + k + c * n, base + k + 1 + c * n, base + k + (c + 1) * n, base + k + 1 + (c + 1) * n
            if not seg_dense:
                T.append((a, b, cc)); T.append((b, dd, cc))
                continue
            # Cut the quad (a b / cc dd) into DENSE_STEP squares, bilinear between its corners.
            pa, pb, pc, pd = rows[c][k], rows[c][k + 1], rows[c + 1][k], rows[c + 1][k + 1]
            na = max(1, int(math.ceil(abs(along[k + 1] - along[k]) / DENSE_STEP)))
            nc = max(1, int(math.ceil(half / DENSE_STEP)))
            s = np.linspace(0, 1, na + 1)[None, :, None]; t = np.linspace(0, 1, nc + 1)[:, None, None]
            grid = (1 - t) * ((1 - s) * pa + s * pb) + t * ((1 - s) * pc + s * pd)
            s2, t2 = s[..., 0], t[..., 0]
            al = (1 - s2) * along[k] + s2 * along[k + 1] + 0 * t2
            ac = (1 - t2) * across[c] + t2 * across[c + 1] + 0 * s2
            sp = (1 - s2) * speed[k] + s2 * speed[k + 1] + 0 * t2
            dp = (1 - t2) * ((1 - s2) * depth[c][k] + s2 * depth[c][k + 1]) + t2 * ((1 - s2) * depth[c + 1][k] + s2 * depth[c + 1][k + 1])
            # Dense only inside the ford's stretch: 0 on its first and last rows (they are the plain ribbon's).
            first, last = not dense[k - 1] if k > 0 else True, not dense[k + 2] if k + 2 < n else True
            fl = np.ones_like(al)
            if first:
                fl = np.minimum(fl, s2 + 0 * t2)
            if last:
                fl = np.minimum(fl, 1 - s2 + 0 * t2)
            # (The quad's own edge vertices on the burn's sunk edges stay put: those edges are banks.)
            if ground is not None:
                gp = grid.reshape(-1, 3)
                gy = ground(gp[:, 0], gp[:, 2])
                near = (gp[:, 1] < gy + SHORE_NEAR) & (fl.ravel() > 0)
                gp[:, 1] = np.where(near, np.minimum(gp[:, 1], gy - SHORE_SINK), gp[:, 1])
                grid = gp.reshape(grid.shape)
            g0 = add(grid.reshape(-1, 3), np.stack([al.ravel(), ac.ravel()], -1), np.stack([sp.ravel(), dp.ravel()], -1),
                     np.stack([fl.ravel(), np.zeros(fl.size)], -1))
            W = na + 1
            for j in range(nc):
                for i in range(na):
                    q00 = g0 + j * W + i
                    T.append((q00, q00 + 1, q00 + W)); T.append((q00 + 1, q00 + W + 1, q00 + W))
    return (np.concatenate(P), np.concatenate(U0), np.concatenate(U1), np.concatenate(U2),
            np.array(T, np.int64).reshape(-1, 3))


def check_current():
    """The copy of the current matches the C++'s for a plain case (0.55 m deep at a 1 in 400 slope)."""
    line = np.stack([np.arange(10) * 3.0, np.zeros(10)], -1)
    water = 10.0 - np.arange(10) * 3.0 / 400.0
    v = design_current(line, water, water - 0.55)[4]
    want = 0.55 ** (2 / 3) * math.sqrt(1 / 400) / MANNING
    assert abs(v - want) < 1e-9, (v, want)
    return v


if __name__ == "__main__":
    print("current check: %.3f m/s" % check_current())

#!/usr/bin/env python3
"""Off-road episodes and wild sites: where on a map a wreck can lie off the tracks, how hard it is to reach, and the
problems on the way (environment plan stage E5, Docs/Episodes.md).

    python3 -I Tools/map/make_episodes.py                  the estate (Data/Maps/Estate/episodes.json), about a minute
    python3 -I Tools/map/make_episodes.py --pack <folder>  a baked map's pack (Tools/mapbaker/bake.py runs this)

The person (17 Dec 2026): wrecks can be anywhere on the map, not only by the tracks; "challenging off road
episodes", but occasional and AVOIDABLE: there is always a way round.

From the ground types (Tools/map/ground_types.py), the slope and the map's softness, every 10 m of the map gets a
GOING: seconds a laden 4x4 takes to cross a metre of it, or none where no truck goes (plantation under canopy, crag
steeper than 1 in 1, the sea, a burn between cut banks). A Dijkstra from every point of every way the trucks can
reach gives the cheapest route in from the tracks to anywhere, twice: once with everything a truck can cross, once
with the hard going (bog, boulder fields, clear-fell, rock steps, burn crossings) left out. Then:

  wild sites   points of open country 120 to 1500 m from the nearest way, level enough to stand a truck, 60 m or
               more apart, each with its way-in point, its best route and its DIFFICULTY: 1 (the route keeps to easy
               going), 2 (it crosses an episode, and a way round exists that is at most twice as long in time), 3 (the
               way round is longer than that). Sites with no route at all, or none without hard going when the
               difficulty would be 3 and no way round, are dropped: there is always a way.
  episodes     the runs of hard going on each site's best route, by kind: bog crossing, boulder choke, clear-fell,
               rock step, burn crossing, side slope; with where they are, their length and, for a burn, whether its
               banks drop there (a crossing place).

Writes <pack>/episodes.json (Docs/Episodes.md) and build/map/preview/episodes.png. Numpy only. Deterministic.
"""
import argparse
import heapq
import json
import math
import os
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import foliage_land as FL   # noqa: E402
import ground_types as GT   # noqa: E402

PREVIEW = os.path.join(REPO, "build", "map", "preview")
STEP = 5             # grid points per routing cell (10 m)
INF = float("inf")

# Seconds a metre of each ground type costs a laden 4x4 on the level (None: no way through). Design intent, the
# same order as what the sim does (Docs/GroundTypes.md): roughly 1 s/m is 3.6 km/h.
GOING = {
    GT.MADE: 0.25, GT.PASTURE: 0.45, GT.TUSSOCK: 0.9, GT.HEATHER: 0.7, GT.BOG: 2.5, GT.BRACKEN: 0.8,
    GT.BOULDER: 2.2, GT.CRAG: 3.5, GT.BURN: 3.0, GT.PLANTATION: None, GT.CLEARFELL: 2.0, GT.BROADLEAF: 1.6,
    GT.SHORE: 0.6, GT.WATER: None, GT.RIDE: 0.6,
    # (Trails, Docs/Trails.md: a truck's width is far wider than the line, so it drives the ground beside it.)
    GT.PATH: 0.7, GT.ROCKY_PATH: 1.4,
}
# The hard going: what an episode is made of (left out for the way round).
HARD = (GT.BOG, GT.BOULDER, GT.CRAG, GT.BURN, GT.CLEARFELL)
KIND = {GT.BOG: "bog", GT.BOULDER: "boulders", GT.CRAG: "rockstep", GT.BURN: "burn", GT.CLEARFELL: "clearfell"}
SLOPE_MOST = 0.55    # steeper than this (rise over run, across 10 m) no truck climbs or crosses
SIDE_FROM = 0.33     # from here a slope is a side-slope episode
SITE_SLOPE = 0.12    # a site is level to this
SITE_OFF = (120.0, 1500.0)
SITE_APART = 60.0
WAY_ROUND = 2.0      # difficulty 2: the way round costs at most this many times the best route


def cells(est, Ty):
    """The routing grid: per 10 m cell the commonest type, the slope across the cell, the softness, and whether a
    way runs through it."""
    s = STEP
    nz, nx = (est.nz - 1) // s, (est.nx - 1) // s
    T = Ty[: nz * s, : nx * s].reshape(nz, s, nx, s).transpose(0, 2, 1, 3).reshape(nz, nx, s * s)
    counts = np.stack([(T == k).sum(-1) for k in range(len(GT.TYPES))], -1)
    typ = counts.argmax(-1).astype(np.uint8)
    # (A ride is 8 m across: a 10 m cell it runs through is a ride, so the rides join up through the plantations.)
    typ[(counts[..., GT.RIDE] >= 0.3 * s * s) & (typ == GT.PLANTATION)] = GT.RIDE
    hard_share = counts[..., list(HARD)].sum(-1) / (s * s)
    way = counts[..., GT.MADE] >= 2
    H = est.H[: nz * s + 1: s, : nx * s + 1: s][:nz, :nx]
    gz, gx = np.gradient(H.astype(np.float64), est.cell * s)
    slope = np.hypot(gx, gz)
    soft = est.S[: nz * s: s, : nx * s: s][:nz, :nx]
    return typ, hard_share, way, slope, soft, H


def going(typ, slope, soft, hard_share):
    """Seconds per metre in each cell (inf: no way), with the hard going in it, and without."""
    g = np.full(typ.shape, INF)
    for t, v in GOING.items():
        if v is not None:
            g[typ == t] = v
    # Slope: dearer as it steepens, none past SLOPE_MOST; wet ground dearer still.
    g = g * (1 + (slope / 0.25) ** 2) * (1 + 1.5 * np.clip(soft - 0.5, 0, 0.5))
    g[slope > SLOPE_MOST] = INF
    easy = g.copy()
    easy[np.isin(typ, HARD) | (hard_share > 0.4) | (slope > SIDE_FROM)] = INF
    return g, easy


def dijkstra(cost, sources, cell_m):
    """The cheapest time from any source to every cell (8 neighbours, each step's cost the mean of its two cells
    times its length), and each cell's way back (the index of the cell it came from, -1 at a source)."""
    nz, nx = cost.shape
    flat = cost.ravel().tolist()
    dist = [INF] * (nz * nx)
    prev = [-1] * (nz * nx)
    heap = []
    for k in np.flatnonzero(sources.ravel()).tolist():
        if flat[k] < INF:
            dist[k] = 0.0
            heap.append((0.0, k))
    heapq.heapify(heap)
    nbr = [(-1, 0, 1.0), (1, 0, 1.0), (0, -1, 1.0), (0, 1, 1.0), (-1, -1, 1.4142), (-1, 1, 1.4142), (1, -1, 1.4142), (1, 1, 1.4142)]
    pop, push = heapq.heappop, heapq.heappush
    while heap:
        d, k = pop(heap)
        if d > dist[k]:
            continue
        j, i = divmod(k, nx)
        ck = flat[k]
        for dj, di, ln in nbr:
            jj, ii = j + dj, i + di
            if jj < 0 or ii < 0 or jj >= nz or ii >= nx:
                continue
            n = jj * nx + ii
            cn = flat[n]
            if cn == INF:
                continue
            nd = d + 0.5 * (ck + cn) * ln * cell_m
            if nd < dist[n]:
                dist[n] = nd
                prev[n] = k
                push(heap, (nd, n))
    return np.asarray(dist).reshape(nz, nx), np.asarray(prev, np.int64)


def reachable_ways(est):
    """The ways' lines (sim x, z) a truck can reach from the yard: ways within 10 m of each other join (as
    Director/Sites.h Reachable), from those within 40 m of the yard's pad."""
    lines = [np.asarray(w["line"], np.float64) for w in est.features.get("ways", []) if len(w["line"]) > 1]
    n = len(lines)
    yard = est.features.get("sites", {}).get("yard")
    if not n or not yard:
        return lines
    # (Each line's points every ~5 m on a 10 m hash grid: two ways join if any points share or touch a square.)
    owner = {}
    for a, ln in enumerate(lines):
        for x, z in ln[:: max(1, len(ln) // 400)]:
            owner.setdefault((int(x // 10), int(z // 10)), set()).add(a)
    join = [set() for _ in range(n)]
    for (gx, gz), os_ in owner.items():
        near = set(os_)
        for dx in (-1, 0, 1):
            for dz in (-1, 0, 1):
                near |= owner.get((gx + dx, gz + dz), set())
        for a in os_:
            join[a] |= near
    seen = {a for a, ln in enumerate(lines) if np.hypot(ln[:, 0] - yard["x"], ln[:, 1] - yard["z"]).min() < yard.get("radius", 34) + 40}
    todo = list(seen)
    while todo:
        a = todo.pop()
        for b in join[a] - seen:
            seen.add(b); todo.append(b)
    return [lines[a] for a in sorted(seen)]


def path(prev, k, nx):
    out = []
    while k >= 0:
        out.append(divmod(k, nx))
        k = int(prev[k])
    return out[::-1]


def simplify(pts, tol=6.0):
    """Douglas-Peucker on (x, z) points."""
    pts = np.asarray(pts, np.float64)
    if len(pts) < 3:
        return pts.tolist()
    keep = np.zeros(len(pts), bool); keep[0] = keep[-1] = True
    stack = [(0, len(pts) - 1)]
    while stack:
        a, b = stack.pop()
        if b <= a + 1:
            continue
        p, q = pts[a], pts[b]
        d = q - p
        L = math.hypot(*d) or 1.0
        v = pts[a + 1:b] - p
        dist = np.abs(d[0] * v[:, 1] - d[1] * v[:, 0]) / L
        m = int(np.argmax(dist))
        if dist[m] > tol:
            keep[a + 1 + m] = True
            stack += [(a, a + 1 + m), (a + 1 + m, b)]
    return pts[keep].round(1).tolist()


def plan(est, Ty, seed=29):
    t0 = time.time()
    typ, hard_share, way_cells, slope, soft, H = cells(est, Ty)
    nz, nx = typ.shape
    cell_m = est.cell * STEP
    g, easy = going(typ, slope, soft, hard_share)
    # The sources: the cells of the reachable ways.
    src = np.zeros(typ.shape, bool)
    for ln in reachable_ways(est):
        j = np.clip(np.round((ln[:, 1] - est.z0) / cell_m).astype(int), 0, nz - 1)
        i = np.clip(np.round((ln[:, 0] - est.x0) / cell_m).astype(int), 0, nx - 1)
        src[j, i] = True
    src &= np.isfinite(g)
    g = np.where(src, GOING[GT.MADE], g)
    easy = np.where(src, GOING[GT.MADE], easy)
    print("  going (%.0f s): %d way cells, %.0f%% of the map passable, %.0f%% without the hard going" % (
        time.time() - t0, int(src.sum()), 100 * np.isfinite(g).mean(), 100 * np.isfinite(easy).mean()), flush=True)
    best, prev = dijkstra(g, src, cell_m)
    print("  routes in (%.0f s)" % (time.time() - t0), flush=True)
    round_, _ = dijkstra(easy, src, cell_m)
    print("  ways round (%.0f s)" % (time.time() - t0), flush=True)
    # Straight-line distance to the nearest way cell (for the site band).
    way_d = FL.distance(src, int(SITE_OFF[1] / cell_m) + 2, cell_m)
    # Candidate sites: open, level, in the band, in a random order (seeded), 60 m apart.
    ok = (np.isfinite(best) & (way_d >= SITE_OFF[0]) & (way_d <= SITE_OFF[1]) & (slope <= SITE_SLOPE)
          & np.isin(typ, (GT.PASTURE, GT.TUSSOCK, GT.HEATHER, GT.BRACKEN, GT.BOULDER, GT.CLEARFELL, GT.BROADLEAF, GT.SHORE)))
    margin = int(150 / cell_m)
    ok[:margin] = ok[-margin:] = False; ok[:, :margin] = ok[:, -margin:] = False
    yard = est.features.get("sites", {}).get("yard")
    X = est.x0 + cell_m * (np.arange(nx) + 0.5); Z = est.z0 + cell_m * (np.arange(nz) + 0.5)
    XX, ZZ = np.meshgrid(X, Z)
    if yard:
        ok &= np.hypot(XX - yard["x"], ZZ - yard["z"]) > 400
    cand = np.flatnonzero(ok.ravel())
    rng = np.random.default_rng(seed)
    rng.shuffle(cand)
    taken = []
    grid = {}
    sites = []
    for k in cand.tolist():
        j, i = divmod(k, nx)
        x, z = float(XX[j, i]), float(ZZ[j, i])
        key = (int(x // SITE_APART), int(z // SITE_APART))
        near = False
        for a in (-1, 0, 1):
            for b in (-1, 0, 1):
                for (px, pz) in grid.get((key[0] + a, key[1] + b), ()):
                    if (px - x) ** 2 + (pz - z) ** 2 < SITE_APART ** 2:
                        near = True
        if near:
            continue
        grid.setdefault(key, []).append((x, z))
        route = path(prev, k, nx)
        if len(route) < 2:
            continue
        rt = np.array(route)
        rtyp = typ[rt[:, 0], rt[:, 1]]
        rsl = slope[rt[:, 0], rt[:, 1]]
        hard = np.isin(rtyp, HARD) | (rsl > SIDE_FROM)
        cost, cost_round = float(best[j, i]), float(round_[j, i])
        if not hard.any():
            diff = 1
        elif cost_round <= WAY_ROUND * cost:
            diff = 2
        elif np.isfinite(cost_round):
            diff = 3
        else:
            continue    # (no way round at all: not avoidable, so no site here)
        # The episodes: the runs of hard going along the route.
        eps = []
        r0 = None
        for n in range(len(rt) + 1):
            h = n < len(rt) and hard[n]
            if h and r0 is None:
                r0 = n
            elif not h and r0 is not None:
                seg = rt[r0:n]
                st = rtyp[r0:n]
                kinds = [KIND.get(int(t), "sideslope") for t in st]
                kind = max(set(kinds), key=kinds.count)
                if (rsl[r0:n] > SIDE_FROM).mean() > 0.5:
                    kind = "sideslope"
                mid = seg[len(seg) // 2]
                eps.append({"kind": kind, "x": round(float(XX[mid[0], mid[1]]), 1), "z": round(float(ZZ[mid[0], mid[1]]), 1),
                            "length": round(float(len(seg) * cell_m), 0)})
                r0 = None
        way_pt = rt[0]
        line = simplify([(float(XX[a, b]), float(ZZ[a, b])) for a, b in route])
        sites.append({"id": len(sites), "x": round(x, 1), "z": round(z, 1), "y": round(float(est.height(x, z)), 2),
                      "type": GT.TYPES[int(typ[j, i])][1], "difficulty": diff,
                      "way": {"x": round(float(XX[way_pt[0], way_pt[1]]), 1), "z": round(float(ZZ[way_pt[0], way_pt[1]]), 1)},
                      "off": round(float(way_d[j, i]), 0), "time": round(cost, 0),
                      "timeRound": round(cost_round, 0) if np.isfinite(cost_round) else None,
                      "route": line, "episodes": eps})
    print("  sites (%.0f s): %d (difficulty 1/2/3: %s)" % (time.time() - t0, len(sites),
          [sum(1 for s in sites if s["difficulty"] == d) for d in (1, 2, 3)]), flush=True)
    return sites, (typ, best, src)


def picture(path_png, est, Ty, sites):
    from PIL import Image, ImageDraw
    pal = np.array([t[2] for t in GT.TYPES], np.float32)
    img = (pal[Ty[::4, ::4]] * 0.6).astype(np.uint8)
    im = Image.fromarray(img)
    d = ImageDraw.Draw(im)
    sc = 1.0 / (est.cell * 4)
    col = {1: (120, 255, 120), 2: (255, 220, 60), 3: (255, 80, 60)}
    for s in sites:
        pts = [((x - est.x0) * sc, (z - est.z0) * sc) for x, z in s["route"]]
        if len(pts) > 1:
            d.line(pts, fill=col[s["difficulty"]], width=1)
        x, z = (s["x"] - est.x0) * sc, (s["z"] - est.z0) * sc
        d.ellipse([x - 3, z - 3, x + 3, z + 3], outline=col[s["difficulty"]], width=2)
    os.makedirs(os.path.dirname(path_png), exist_ok=True)
    im.save(path_png)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pack", help="a map pack's folder (default the estate's)")
    ap.add_argument("--no-preview", action="store_true")
    args = ap.parse_args()
    t0 = time.time()
    folder = args.pack or FL.ESTATE
    est = FL.Estate(folder)
    Ty = GT.read(folder)
    if Ty is None:
        sys.exit("no ground types in %s: run ground_types.py first" % folder)
    seed = int(json.load(open(os.path.join(folder, "map.json"))).get("seed", 29) or 29) if os.path.exists(os.path.join(folder, "map.json")) else 29
    sites, _ = plan(est, Ty, seed)
    out = {
        "about": "Wild sites and off-road episodes (Tools/map/make_episodes.py, Docs/Episodes.md): places off the tracks a "
                 "wreck can lie, each with the way-in point, its best route from the tracks (sim m), how long that takes "
                 "a laden 4x4 (s), how long the way round the hard going takes, its difficulty (1 easy going, 2 an "
                 "episode with a way round at most twice as long, 3 a longer way round) and the episodes on the route.",
        "cell": est.cell * STEP,
        "sites": sites,
    }
    json.dump(out, open(os.path.join(folder, "episodes.json"), "w"), separators=(",", ":"))
    print("episodes: %d sites in %s (%.0f s)" % (len(sites), os.path.join(folder, "episodes.json"), time.time() - t0), flush=True)
    if not args.no_preview:
        picture(os.path.join(PREVIEW, "episodes.png"), est, Ty, sites)


if __name__ == "__main__":
    main()

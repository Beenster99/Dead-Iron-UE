#!/usr/bin/env python3
"""The forester: how the estate's woods are managed, so they are not one dark block of one height
(environment plan stage E4, Docs/Forest.md). make_trees.py finds where the canopy map says trees stand;
the forester then decides what each part of a plantation IS and replants it with the same models:

    compartments   the plantations in blocks as a forester lays them out (19 Dec, the person's go): the
                   forest roads and tracks (OpenStreetMap's) and the burns are the blocks' edges; a block still
                   bigger than BLOCK_HA is cut by a ride along the contour or straight down the fall line
                   (whichever crosses it), again until none is, so blocks come in every size and shape. Each
                   is planted in one year (tall timber, pole stage or thicket, so neighbours stand at
                   different heights with a hard edge) with one crop (make_trees.species_for reads the block)
    rides          the cuts are rides (8 m) or firebreaks (18 m): unplanted, rank grass and drains, the way
                   through a plantation (the only way through a thicket), ending at the track or burn they
                   meet; every track through the forest keeps its verge (VERGE_M each side) of the same ground
    belts          larch or Scots pine along a share of the outer edges, as foresters plant them
    burnsides      no conifers within 8-16 m of a burn: alder, willow, birch and rowan (and in the open hill's
                   glens below 220 m, broken strips of the same)
    windblow       pockets blown flat on the exposed, windward (south-west facing) edges of tall timber: the
                   trees lie where they fell (windblow.bin, drawn by the dead-wood stage, E3), a few stand dead
    snags          dead standing trees in tall timber, more round the windblow
    clear-fell     felled blocks (the canopy map's own: forest with no canopy) stay open: stumps, brash and
                   restock are the dead-wood and plant stages'; broadleaves come back in tubes by the burns
    the hill       birch and rowan seeding out onto the open hill from the woods and up the gullies, lone
                   wind-bent thorns on the knolls, and old oak, beech and sycamore round the ruins and the farm

Everything is from the ground and hashed lattices, so a baked map (Tools/mapbaker/bake.py runs make_trees.py
--pack) gets the same management. The forest structure map is written beside the trees (forest.bin, DIF1 below)
for the ground types (Tools/map/ground_types.py: rides are type "ride", windblow and lately felled are
"clearfell", burnside strips "broadleaf") and the ground plants and dead wood.

DIF1 (whole map, little-endian): "DIF1", u16 cols, u16 rows, u32 byte length, then runs of (u8 count - 1,
u8 code) row by row from the north-west, on the map's own 2 m grid. Codes: STRUCT below.

windblow.bin (DIW1): "DIW1", u32 count, then count records of 28 bytes: f32 x, z (sim metres), f32 y (the
ground at the root plate, m), f32 yaw (radians: the way the top points, from +x toward +z), f32 length (m,
the tree's height), f32 radius (m, the trunk at its foot), u8 species (index into "species" in forest.json),
u8 rooted (1: the root plate is torn up and stands on edge; 0: snapped at the foot), u16 0.
"""
import json
import math
import os
import struct
import time
import zlib

import numpy as np

import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import foliage_land as FL  # noqa: E402

# --- The forester's numbers -------------------------------------------------------------------------------

BLOCK_HA = 22.0                # ha: a block bigger than this gets a ride through it ...
BLOCK_MIN_HA = 4.0             # ... unless that would leave a side smaller than this ...
BLOCK_MIN_W = 120.0            # ... or narrower than this (m, across the ride: no long slivers)
BLOCK_CELL = 2                 # grid points to a cell when finding the blocks (4 m on the 2 m grid)
BLOCK_ROUNDS = 6               # cuts at most, one after another, through any block
BLOCK_SEED = 11
VERGE_M = 5.0                  # m from a track's side kept clear in a plantation (its verge: ride ground)
BURN_EDGE_M = 6.0              # m either side of a burn that parts two blocks
AGES = (("tall", 0.50), ("pole", 0.28), ("thicket", 0.22))
POLE_H = (8.0, 13.5)           # m: a pole-stage block's mean height (each tree +-10%), at most; but always
POLE_OF_TALL = (0.45, 0.68)    # ... this share of the map's own tall timber (median of its trees 6 m and up),
POLE_TALL_MIN = 6.0            #     so the pole stage stands clearly under the tall blocks where the canopy is low
THICKET_H = (2.6, 5.5)         # m: a thicket's
POLE_SPACING = 2.9             # m between trees (hexagonal): a pole stage after its first thinning
THICKET_SPACING = 2.3          # m: as planted (2 m rows), a few lost
FIREBREAK_SHARE = 0.22         # of the rides cut through blocks, the share that are firebreaks
RIDE_W = 8.0                   # m, trunk to trunk
FIREBREAK_W = 18.0
BELT_SHARE = 0.4               # of a plantation's outer edge, the share with a belt
BELT_W = (14.0, 26.0)          # m deep
RIP_W = (8.0, 16.0)            # m either side of a burn kept for broadleaves in a plantation
GLEN_W = 9.0                   # m either side of a burn on the open hill where its strip of broadleaves grows
GLEN_TOP = 220.0               # m: no burnside strips higher than this (sheep and wind)
WINDBLOW_CELL = 110.0          # m: one candidate pocket in each cell of this lattice ...
WINDBLOW_SHARE = 0.45          # ... taken this often where it lies on a windward edge or a knoll
WINDBLOW_R = (10.0, 28.0)      # m: a pocket's radius
WINDBLOW_DOWN = 0.78           # of a pocket's trees, the share blown down
WINDBLOW_STAND_DEAD = 0.35     # of those left standing, the share dead
SNAG_SHARE = 0.012             # of tall timber's trees, dead standing
SNAG_NEAR_BLOW = 0.08          # ... within 30 m of a pocket
HILL_REACH = 240.0             # m from a wood the hill's birch and rowan seed out to
HILL_TOP = 330.0               # m: none above this
HILL_DENSITY = 1.0 / 140.0     # trees per m2 at the wood's edge, in the clumps (falling off with the distance)
THORN_CELL = 160.0             # m: one candidate lone thorn on a knoll in each cell
THORN_SHARE = 0.12
VETERANS_AT = (16.0, 45.0)     # m from a ruin or the farm, its old trees
WIND_FROM = math.radians(225.0)  # the prevailing wind, south-westerly (compass degrees it blows FROM)

STRUCT = {
    0: "none", 1: "tall", 2: "pole", 3: "thicket", 4: "ride", 5: "firebreak", 6: "felled", 7: "felled_old",
    8: "windblow", 9: "burnside", 10: "belt", 11: "hill",
}
CODE = {v: k for k, v in STRUCT.items()}
STANDS = (1, 2, 3, 10)

FALLEN_SPECIES = ("spruce", "larch", "pine", "birch", "alder", "oak", "other")

# Compass: sim x is east, z is south. The wind blows FROM the south-west, TOWARD the north-east.
WIND_TO = np.array([math.sin(WIND_FROM + math.pi), -math.cos(WIND_FROM + math.pi)])  # (x, z) unit toward the NE


def _hash01(*a):
    """A stable 0..1 from integers (numpy arrays), as make_trees.compartments does its crops."""
    h = np.zeros(np.broadcast(*a).shape, np.int64) if len(a) > 1 else np.zeros(np.shape(a[0]), np.int64)
    for k, v in enumerate(a):
        h = h ^ (np.asarray(v, np.int64) * (73856093, 19349663, 83492791, 2654435761 % (1 << 31))[k % 4])
    return (np.sin(h * 0.000731 + 0.3) * 15731.743) % 1.0


def label(mask):
    """Connected parts of a boolean grid (4-neighbour), without scipy: each point's label is the flat index of
    its part's first point (-1 off the mask). Hook every edge's larger root onto its smaller, then jump
    pointers, until nothing moves."""
    nz, nx = mask.shape
    idx = np.arange(nz * nx, dtype=np.int64).reshape(nz, nx)
    h = mask[:, :-1] & mask[:, 1:]
    v = mask[:-1, :] & mask[1:, :]
    a = np.concatenate([idx[:, :-1][h], idx[:-1, :][v]])
    b = np.concatenate([idx[:, 1:][h], idx[1:, :][v]])
    parent = idx.ravel().copy()
    while True:
        ra, rb = parent[a], parent[b]
        diff = ra != rb
        if not diff.any():
            break
        lo, hi = np.minimum(ra[diff], rb[diff]), np.maximum(ra[diff], rb[diff])
        np.minimum.at(parent, hi, lo)
        while True:
            nxt = parent[parent]
            if np.array_equal(nxt, parent):
                break
            parent = nxt
    return np.where(mask.ravel(), parent, -1).reshape(nz, nx)


def _coarse(a, r, how):
    nz, nx = a.shape[0] // r * r, a.shape[1] // r * r
    v = a[:nz, :nx].reshape(nz // r, r, nx // r, r)
    return v.any((1, 3)) if how == "any" else v.all((1, 3)) if how == "all" else v.mean((1, 3))


def blocks(est, forest, near_burn, seed=BLOCK_SEED):
    """The plantation's blocks and what is cut through them: (cid: a block's id at every forest point, 0 off
    the forest; ride, firebreak, verge: masks; how many blocks). A block is what the tracks, the burns and the
    plantation's own edge part; one still bigger than BLOCK_HA is cut along its contour or its fall line,
    whichever runs across it, near (not at) its middle; and so on, BLOCK_ROUNDS times at most."""
    r = BLOCK_CELL
    c = est.cell * r
    ways = np.isin(est.K, (FL.TRACK, FL.ROAD, FL.YARD, FL.MUD, FL.BRIDGE))
    verge = FL.distance(ways, int(VERGE_M / est.cell) + 2, est.cell) <= VERGE_M
    edge = verge | (near_burn < BURN_EDGE_M)
    plant = _coarse(forest, r, "all") & ~_coarse(edge, r, "any")
    nzc, nxc = plant.shape
    xs = est.xs()[: nxc * r].reshape(nxc, r).mean(1)
    zs = est.zs()[: nzc * r].reshape(nzc, r).mean(1)
    X, Z = np.meshgrid(xs, zs)
    # The lie of the land over a block's width (a ride is laid to the hill, not to every knoll).
    Hb = FL.box_mean(_coarse(est.H.astype(np.float32), r, "mean"), max(1, int(30 / c)))
    gz, gx = np.gradient(Hb, c)
    rides = np.zeros(plant.shape, bool)
    fire = np.zeros(plant.shape, bool)
    lab = label(plant)
    for rnd in range(BLOCK_ROUNDS):
        on = lab >= 0
        ids, inv = np.unique(lab[on], return_inverse=True)
        cnt = np.bincount(inv).astype(np.float64)
        big = cnt * c * c > BLOCK_HA * 1e4
        if not big.any():
            break
        x, z = X[on], Z[on]
        mx, mz = np.bincount(inv, x) / cnt, np.bincount(inv, z) / cnt
        dx, dz = x - mx[inv], z - mz[inv]
        cxx, czz, cxz = (np.bincount(inv, dx * dx) / cnt, np.bincount(inv, dz * dz) / cnt, np.bincount(inv, dx * dz) / cnt)
        ang = 0.5 * np.arctan2(2 * cxz, cxx - czz)          # the long axis
        ax = np.stack([np.cos(ang), np.sin(ang)], 1)
        g = np.stack([np.bincount(inv, gx[on]) / cnt, np.bincount(inv, gz[on]) / cnt], 1)
        gn = np.linalg.norm(g, axis=1)
        # (On the flat the ride goes straight across the block.)
        g = np.where((gn < 0.02)[:, None], np.stack([-ax[:, 1], ax[:, 0]], 1), g / np.maximum(gn, 1e-9)[:, None])
        contour = np.stack([-g[:, 1], g[:, 0]], 1)
        d = np.where((np.abs((contour * ax).sum(1)) < np.abs((g * ax).sum(1)))[:, None], contour, g)
        off = dx * -d[inv, 1] + dz * d[inv, 0]
        along = dx * d[inv, 0] + dz * d[inv, 1]
        # Where across the block: between its 35th and 65th percentile (by the block's own hash).
        q = 0.35 + 0.3 * _hash01(ids, 31 + rnd, seed)
        order = np.lexsort((off, inv))
        start = np.concatenate([[0], np.cumsum(cnt)[:-1]]).astype(np.int64)
        c0 = off[order][np.minimum(start + (q * cnt).astype(np.int64), len(off) - 1)]
        is_fire = _hash01(ids, 41 + rnd, seed) < FIREBREAK_SHARE
        half = np.where(is_fire, FIREBREAK_W, RIDE_W) / 2
        wob = 6.0 * np.sin(along / 140.0 + 6.28 * _hash01(ids, 51 + rnd, seed)[inv])   # (it follows the ground a little)
        rel = off - c0[inv] - wob
        cut = big[inv] & (np.abs(rel) < half[inv])
        ok = big
        for side in ((rel < 0) & ~cut, (rel >= 0) & ~cut):
            n_s = np.maximum(np.bincount(inv, side, len(ids)), 1)
            m1 = np.bincount(inv, side * rel, len(ids)) / n_s
            m2 = np.bincount(inv, side * rel * rel, len(ids)) / n_s
            width = 3.46 * np.sqrt(np.maximum(m2 - m1 * m1, 0))     # (a strip's width from its spread across the ride)
            ok = ok & (n_s * c * c > BLOCK_MIN_HA * 1e4) & (width > BLOCK_MIN_W)
        cut &= ok[inv]
        if not cut.any():
            break
        cm = np.zeros(plant.shape, bool)
        cm[on] = cut
        fm = np.zeros(plant.shape, bool)
        fm[on] = cut & is_fire[inv]
        rides |= cm & ~fm
        fire |= fm
        plant &= ~cm
        lab = label(plant)
    # Back on the grid: every forest point takes the nearest block's id (the cuts and verges their neighbours'),
    # the cuts at full width.
    lab_f = lab.copy()
    for _ in range(int(14 / c) + 2):
        g_ = lab_f.copy()
        for dj, di in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            src = np.full_like(lab_f, -1)
            src[max(dj, 0):lab_f.shape[0] + min(dj, 0), max(di, 0):lab_f.shape[1] + min(di, 0)] = \
                lab_f[max(-dj, 0):lab_f.shape[0] + min(-dj, 0), max(-di, 0):lab_f.shape[1] + min(-di, 0)]
            m = (g_ < 0) & (src >= 0)
            g_[m] = src[m]
        lab_f = g_
    up = lambda a: np.repeat(np.repeat(a, r, 0), r, 1)  # noqa: E731
    pad = lambda a, v: np.pad(a, ((0, est.nz - a.shape[0]), (0, est.nx - a.shape[1])), mode="edge") if v is None else \
        np.pad(a, ((0, est.nz - a.shape[0]), (0, est.nx - a.shape[1])), constant_values=v)  # noqa: E731
    cid = np.where(forest, pad(up(lab_f + 1), None), 0)
    ride = pad(up(rides), False) & forest
    fb = pad(up(fire), False) & forest
    verge &= forest & ~ways
    return cid, ride, fb, verge, int((np.unique(lab) >= 0).sum())


def age_of(cid):
    """Each compartment's age class (index into AGES) and the share of the class's height range it stands at."""
    u = _hash01(cid, 7)
    cum = np.cumsum([p for _, p in AGES])
    return np.minimum(np.searchsorted(cum, u, side="right"), len(AGES) - 1), _hash01(cid, 13)


def plan(est, C, forest, wood, near_burn, region="west", seed=7, tree_min=3.0):
    """The forest structure on the grid (u8 codes, STRUCT) and what make_trees needs to replant:
    dict(S, cid, age, age_u)."""
    t0 = time.time()
    noise = FL.Noise(seed + 400)
    X, Z = np.meshgrid(est.xs(), est.zs())
    canopy = C >= tree_min
    cid, ride_cut, fire_cut, verge, nblocks = blocks(est, forest, near_burn)
    age, age_u = age_of(cid)
    print("  forester: %d blocks (%.0f s)" % (nblocks, time.time() - t0), flush=True)
    S = np.zeros(C.shape, np.uint8)
    stocked = forest & canopy
    # Felled: the canopy map's own open ground inside the plantations; lately (young restock, or in patches a
    # block across) or longer ago (rough grass) - as ground_types has always split them.
    felled = forest & ~canopy & ~FL.dilate(canopy, 2)
    recent = (noise.fbm(X, Z, 150.0, 140) < 0.47) | ((C >= 1.0) & (C < tree_min))
    S[felled] = CODE["felled_old"]
    S[felled & recent] = CODE["felled"]
    S[forest & ~felled] = np.array([CODE["tall"], CODE["pole"], CODE["thicket"]], np.uint8)[age[forest & ~felled]]
    # Belts along the outer edge (not along the rides: that is inside), in runs along it.
    inside = FL.distance(~forest, int(BELT_W[1] / est.cell) + 1, est.cell)
    bw = BELT_W[0] + (BELT_W[1] - BELT_W[0]) * noise(X, Z, 60.0, 150)
    belt = forest & ~felled & (inside <= bw) & (noise.fbm(X, Z, 260.0, 151) > 1.0 - BELT_SHARE - 0.1)
    S[belt] = CODE["belt"]
    # Rides and firebreaks: the cuts through the blocks, and the tracks' verges.
    # (the felled ground keeps its own name, the ride runs on through it; a track's verge is ride ground)
    ride = ride_cut | fire_cut | verge
    S[(ride_cut | verge) & ~felled] = CODE["ride"]
    S[fire_cut & ~felled] = CODE["firebreak"]
    # Burnsides: broadleaves either side of every burn in a plantation.
    rw = RIP_W[0] + (RIP_W[1] - RIP_W[0]) * noise(X, Z, 45.0, 153)
    S[forest & (near_burn < rw) & ~ride & ~(felled & ~recent)] = CODE["burnside"]
    # Windblow: pockets on the windward edge of tall timber, and on its knolls.
    S = _windblow(est, S, noise, X, Z)
    # The open hill's planting marks (for the ground plants): the glen strips.
    open_ = ~forest & ~wood & np.isin(est.K, (FL.GRASS, FL.MOOR, FL.RUSH))
    glen = open_ & (near_burn < GLEN_W) & (est.H < GLEN_TOP + 30 * (noise(X, Z, 80.0, 154) - 0.5)) & (noise.fbm(X, Z, 70.0, 155) > 0.52)
    S[glen] = CODE["hill"]
    print("  forester: plan %s (%.0f s)" % (", ".join("%s %.1f%%" % (STRUCT[k], 100 * (S == k).mean()) for k in STRUCT if k and (S == k).any()),
                                            time.time() - t0), flush=True)
    return dict(S=S, cid=cid, age=age, age_u=age_u, X=X, Z=Z, noise=noise, stocked=stocked, glen=glen, open=open_)


def _windblow(est, S, noise, X, Z):
    tall = S == CODE["tall"]
    opening = ~np.isin(S, STANDS + (CODE["burnside"],))
    # Windward edge: open ground (or a ride, a felled block) within 40 m up-wind (south-west) of the point.
    step = max(1, int(round(10.0 / est.cell)))
    up = np.zeros_like(tall)
    di, dj = -WIND_TO[0], -WIND_TO[1]     # (the way the wind comes from, in grid steps)
    for k in range(1, 5):
        sj, si = int(round(dj * step * k)), int(round(di * step * k))
        sh = np.zeros_like(opening)
        ys = slice(max(0, -sj), opening.shape[0] - max(0, sj)); yd = slice(max(0, sj), opening.shape[0] - max(0, -sj))
        xs = slice(max(0, -si), opening.shape[1] - max(0, si)); xd = slice(max(0, si), opening.shape[1] - max(0, -si))
        sh[ys, xs] = opening[yd, xd]
        up |= sh
    knoll = (est.H - FL.box_mean(est.H, int(100 / est.cell))) > 7.0
    cand = tall & (up | knoll)
    # One candidate per lattice cell, at a hashed place in it.
    g = WINDBLOW_CELL
    a = np.arange(math.floor(est.x0 / g), math.ceil(-est.x0 / g) + 1)
    b = np.arange(math.floor(est.z0 / g), math.ceil(-est.z0 / g) + 1)
    A, B = np.meshgrid(a, b)
    cx = (A + _hash01(A, B, 21)) * g; cz = (B + _hash01(A, B, 22)) * g
    j, i = est.point(cx, cz)
    take = cand[j, i] & (_hash01(A, B, 23) < WINDBLOW_SHARE)
    cx, cz, A, B = cx[take], cz[take], A[take], B[take]
    r = WINDBLOW_R[0] + (WINDBLOW_R[1] - WINDBLOW_R[0]) * _hash01(A, B, 24)
    blow = np.zeros_like(tall)
    for x, z, rr in zip(cx, cz, r):
        j0, i0 = est.point(x, z)
        n = int(rr * 1.6 / est.cell) + 1
        sj, si = slice(max(0, j0 - n), j0 + n + 1), slice(max(0, i0 - n), i0 + n + 1)
        dx, dz = X[sj, si] - x, Z[sj, si] - z
        # (Ragged, and drawn out down-wind: the wind takes the next row behind the first.)
        along = dx * WIND_TO[0] + dz * WIND_TO[1]
        across = -dx * WIND_TO[1] + dz * WIND_TO[0]
        d = np.hypot(np.where(along > 0, along / 1.5, along), across)
        rag = rr * (0.75 + 0.5 * noise(X[sj, si], Z[sj, si], 9.0, 160))
        blow[sj, si] |= d < rag
    S[blow & tall] = CODE["windblow"]
    print("    windblow: %d pockets, %.2f km2" % (len(cx), (S == CODE["windblow"]).sum() * est.cell ** 2 / 1e6), flush=True)
    return S


def hex_in(est, mask, spacing, rng, jitter=0.22):
    """A hexagonal lattice `spacing` apart over the mask's points: (x, z)."""
    jj, ii = np.nonzero(mask)
    if not len(jj):
        return np.zeros((0, 2))
    zlo, zhi = est.z0 + jj.min() * est.cell - spacing, est.z0 + jj.max() * est.cell + spacing
    dz = spacing * math.sqrt(3) / 2
    zs = np.arange(zlo, zhi, dz)
    xlo, xhi = est.x0 + ii.min() * est.cell - spacing, est.x0 + ii.max() * est.cell + spacing
    out = []
    for r0 in range(0, len(zs), 400):
        rows = []
        for r, z in enumerate(zs[r0:r0 + 400], r0):
            xs = np.arange(xlo + (r % 2) * spacing / 2, xhi, spacing)
            rows.append(np.stack([xs, np.full(len(xs), z)], 1))
        P = np.concatenate(rows)
        P = P + rng.uniform(-jitter, jitter, P.shape) * spacing
        j, i = est.point(P[:, 0], P[:, 1])
        out.append(P[mask[j, i]])
    return np.concatenate(out)


def replant(est, F, T, young, C, forest, wood, near_burn, region, rng, sites, fords, ways_near, tree_min=3.0):
    """The trees again, managed. T: (x, z, h) from the canopy (make_trees.find_trees + restock + edge growth),
    young: their restock flags. Returns (T, young, forced species (object, '' where make_trees.species_for
    decides), snag flags, fallen trees (dict of arrays) and counts)."""
    t0 = time.time()
    S, age, age_u = F["S"], F["age"], F["age_u"]
    j, i = est.point(T[:, 0], T[:, 1])
    s = S[j, i]
    n0 = len(T)
    forced = np.full(len(T), "", object)
    snag = np.zeros(len(T), bool)
    counts = {}

    # Rides and firebreaks: clear. Felled: as the canopy has it (restock stays).
    keep = ~np.isin(s, (CODE["ride"], CODE["firebreak"]))
    counts["cleared_from_rides"] = int((~keep).sum())
    # Pole and thicket blocks: the canopy's trees out, replanted on the block's own lattice below.
    young_block = np.isin(s, (CODE["pole"], CODE["thicket"])) | ((s == CODE["belt"]) & (age[j, i] > 0))
    keep &= ~young_block
    # Windblow: most of the trees lie where they fell.
    wb = (s == CODE["windblow"]) & ~young
    down = wb & (rng.uniform(0, 1, len(T)) < WINDBLOW_DOWN)
    keep &= ~down
    fallen = _fallen(est, T[down], rng)
    counts["windblow_down"] = int(down.sum())
    standing_dead = wb & ~down & (rng.uniform(0, 1, len(T)) < WINDBLOW_STAND_DEAD)
    snag |= standing_dead
    T, young, forced, snag, s = T[keep], young[keep], forced[keep], snag[keep], s[keep]
    j, i = est.point(T[:, 0], T[:, 1])

    # Snags in tall timber (more near the windblow).
    near_blow = FL.distance(S == CODE["windblow"], 15, est.cell) < 30
    p = np.where(near_blow[j, i], SNAG_NEAR_BLOW, SNAG_SHARE)
    snag |= (s == CODE["tall"]) & ~young & (rng.uniform(0, 1, len(T)) < p) & (T[:, 2] > 10)
    counts["snags"] = int(snag.sum())

    # Belts: larch or pine, by the run of edge (east: pine and birch).
    bu = F["noise"](T[:, 0], T[:, 1], 220.0, 170)
    belt = s == CODE["belt"]
    forced[belt] = np.where(bu[belt] < 0.62, "larch", "pine") if region != "east" else np.where(bu[belt] < 0.6, "pine", "birch")

    out_T, out_young, out_forced, out_snag = [T], [young], [forced], [snag]

    # Young blocks replanted: pole stage and thicket, each block at its own height, on the stocked ground.
    stocked = F["stocked"] | ((C >= 1.0) & forest & ~np.isin(S, (CODE["felled"], CODE["felled_old"])))
    # (The pole stage's heights from the map's own tall timber: on the estate the lidar's mature canopy is
    # ~12.6 m, so fixed 8-13.5 m poles stood as tall as it.)
    th = T[(s == CODE["tall"]) & ~young & ~snag, 2]
    th = th[th >= POLE_TALL_MIN]
    ref = float(np.median(th)) if len(th) > 200 else 20.0
    plo = max(POLE_OF_TALL[0] * ref, THICKET_H[1])
    phi = float(np.clip(POLE_OF_TALL[1] * ref, plo + 1.5, POLE_H[1]))
    plo = min(plo, phi - 1.5, POLE_H[0])
    counts["tall_ref_m"] = round(ref, 2)
    counts["pole_h_m"] = [round(plo, 2), round(phi, 2)]
    for code_age, (lo, hi), sp in ((1, (plo, phi), POLE_SPACING), (2, THICKET_H, THICKET_SPACING)):
        m = stocked & (age == code_age) & np.isin(S, (CODE["pole"], CODE["thicket"], CODE["belt"]))
        P = hex_in(est, m, sp, rng)
        jj, ii = est.point(P[:, 0], P[:, 1])
        hm = lo + (hi - lo) * age_u[jj, ii]
        h = hm * rng.normal(1.0, 0.1, len(P)).clip(0.7, 1.3)
        # (A pole-stage block's edge trees, open to the light, keep their lower branches and stand a little
        # taller; a few missing where the planting failed.)
        keepp = rng.uniform(0, 1, len(P)) > 0.04
        P, h, jj, ii = P[keepp], h[keepp], jj[keepp], ii[keepp]
        f = np.full(len(P), "", object)
        bl = S[jj, ii] == CODE["belt"]
        bu = F["noise"](P[:, 0], P[:, 1], 220.0, 170)
        f[bl] = np.where(bu[bl] < 0.62, "larch", "pine") if region != "east" else np.where(bu[bl] < 0.6, "pine", "birch")
        out_T.append(np.stack([P[:, 0], P[:, 1], h], 1)); out_young.append(np.zeros(len(P), bool))
        out_forced.append(f); out_snag.append(np.zeros(len(P), bool))
        counts["replanted_" + ("pole" if code_age == 1 else "thicket")] = int(len(P))

    # Burnsides: the broadleaves the forest keeps along its burns (the canopy's own trees there), and in the
    # felled blocks broadleaves planted back by the burns (in tubes: Docs/Forest.md).
    bs = s == CODE["burnside"]
    forced[bs] = _broad(rng, int(bs.sum()), region)
    m = (S == CODE["burnside"]) & ~F["stocked"] & ~(C >= 1.0)
    P = hex_in(est, m, 3.0, rng, 0.25)
    P = P[rng.uniform(0, 1, len(P)) < 0.6]
    P = _clear_of(P, fords, 25.0)
    h = rng.uniform(0.9, 2.6, len(P))
    out_T.append(np.stack([P[:, 0], P[:, 1], h], 1)); out_young.append(np.zeros(len(P), bool))
    out_forced.append(_broad(rng, len(P), region)); out_snag.append(np.zeros(len(P), bool))
    counts["burnside_planted"] = int(len(P))
    tubes = P

    # The open hill's glens: broken strips of broadleaves along the burns.
    glen = F["glen"] & ~ways_near & (near_burn > 2.5)
    P = hex_in(est, glen, 5.0, rng, 0.4)
    P = P[rng.uniform(0, 1, len(P)) < 0.55]
    P = _clear_of(P, fords, 25.0)
    h = rng.uniform(3.5, 10.0, len(P))
    out_T.append(np.stack([P[:, 0], P[:, 1], h], 1)); out_young.append(np.zeros(len(P), bool))
    out_forced.append(_broad(rng, len(P), region)); out_snag.append(np.zeros(len(P), bool))
    counts["glen_strips"] = int(len(P))

    # Birch and rowan seeding out onto the open hill from the woods, thinning with the distance, in clumps.
    woods = (C >= tree_min) | forest | wood
    dw = FL.distance(woods, int(HILL_REACH / est.cell / 4), est.cell * 4)   # (coarse: 8 m steps)
    hill_ok = F["open"] & ~ways_near & (est.K != FL.PEAT) & (est.H < HILL_TOP) & (dw > 6) & (dw < HILL_REACH)
    slope = np.hypot(*np.gradient(est.H, est.cell))
    hill_ok &= slope < 0.9
    P = hex_in(est, hill_ok, 6.0, rng, 0.45)
    jj, ii = est.point(P[:, 0], P[:, 1])
    clump = F["noise"].fbm(P[:, 0], P[:, 1], 55.0, 171)
    fall = np.clip(1.0 - dw[jj, ii] / HILL_REACH, 0, 1) ** 2
    p = HILL_DENSITY * 6.0 * 6.0 * 0.866 * 4.0 * fall * np.clip((clump - 0.5) * 4.0, 0, 1)
    P = P[rng.uniform(0, 1, len(P)) < p]
    h = rng.uniform(2.5, 8.5, len(P))
    u = rng.uniform(0, 1, len(P))
    f = np.where(u < 0.55, "birch", np.where(u < 0.9, "rowan", "hawthorn")).astype(object)
    if region == "east":
        f[u > 0.8] = "pine"
    out_T.append(np.stack([P[:, 0], P[:, 1], h], 1)); out_young.append(np.zeros(len(P), bool))
    out_forced.append(f); out_snag.append(np.zeros(len(P), bool))
    counts["hill_seedlings"] = int(len(P))

    # Lone wind-bent thorns on the knolls.
    g = THORN_CELL
    a = np.arange(math.floor(est.x0 / g), math.ceil(-est.x0 / g) + 1)
    b = np.arange(math.floor(est.z0 / g), math.ceil(-est.z0 / g) + 1)
    A, B = np.meshgrid(a, b)
    cx = ((A + _hash01(A, B, 31)) * g).ravel(); cz = ((B + _hash01(A, B, 32)) * g).ravel()
    jj, ii = est.point(cx, cz)
    knoll = (est.H - FL.box_mean(est.H, int(60 / est.cell))) > 2.5
    ok = (F["open"] & ~ways_near & knoll & (slope < 0.7) & (est.H < 380))[jj, ii] & (_hash01(A, B, 33).ravel() < THORN_SHARE * 3)
    cx, cz = cx[ok], cz[ok]
    out_T.append(np.stack([cx, cz, rng.uniform(3.0, 5.5, len(cx))], 1)); out_young.append(np.zeros(len(cx), bool))
    out_forced.append(np.full(len(cx), "hawthorn", object)); out_snag.append(np.zeros(len(cx), bool))
    counts["lone_thorns"] = int(len(cx))

    # Old trees round the ruins and the farm.
    V = []
    for name, st in sites.items():
        if not (name.startswith("ruin") or name in ("yard", "farm", "shieling")):
            continue
        k = 3 + int(_hash01(np.array(zlib.crc32(name.encode()) % 100000), 41) * 6)
        ang = rng.uniform(0, 2 * math.pi, k)
        r = st.get("radius", 10) + rng.uniform(*VETERANS_AT, k)
        V.append(np.stack([st["x"] + np.cos(ang) * r, st["z"] + np.sin(ang) * r, rng.uniform(15.0, 23.0, k)], 1))
    if V:
        V = np.concatenate(V)
        jj, ii = est.point(V[:, 0], V[:, 1])
        V = V[~ways_near[jj, ii]]
        u = rng.uniform(0, 1, len(V))
        out_T.append(V); out_young.append(np.zeros(len(V), bool))
        out_forced.append(np.where(u < 0.4, "oak", np.where(u < 0.65, "beech", np.where(u < 0.85, "sycamore", "ash"))).astype(object))
        out_snag.append(np.zeros(len(V), bool))
        counts["veterans_round_ruins"] = int(len(V))

    T = np.concatenate(out_T); young = np.concatenate(out_young)
    forced = np.concatenate(out_forced); snag = np.concatenate(out_snag)
    counts["trees_before"] = n0
    counts["trees_after"] = int(len(T))
    print("  forester: replanted %s (%.0f s)" % (counts, time.time() - t0), flush=True)
    return T, young, forced, snag, fallen, tubes, counts


def _broad(rng, n, region):
    u = rng.uniform(0, 1, n)
    if region == "east":
        return np.where(u < 0.5, "birch", np.where(u < 0.7, "alder", np.where(u < 0.85, "rowan", "willow"))).astype(object)
    return np.where(u < 0.32, "alder", np.where(u < 0.6, "birch", np.where(u < 0.82, "willow", "rowan"))).astype(object)


def _clear_of(P, points, r):
    if not len(P) or not points:
        return P
    keep = np.ones(len(P), bool)
    for x, z in points:
        keep &= np.hypot(P[:, 0] - x, P[:, 1] - z) > r
    return P[keep]


def _fallen(est, T, rng):
    """The windblown trees as they lie: each falls down-wind (+-30 degrees), mostly torn up by the roots."""
    n = len(T)
    wind = math.atan2(WIND_TO[1], WIND_TO[0])
    yaw = wind + rng.normal(0, 0.3, n)
    return dict(x=T[:, 0].astype(np.float32), z=T[:, 1].astype(np.float32),
                y=est.height(T[:, 0], T[:, 1]).astype(np.float32), yaw=yaw.astype(np.float32),
                length=T[:, 2].astype(np.float32), rooted=(rng.uniform(0, 1, n) < 0.8).astype(np.uint8))


# --- Files -------------------------------------------------------------------------------------------------

def write(folder, est, S, fallen, fallen_species, fallen_radius, counts):
    """forest.bin (DIF1), windblow.bin (DIW1) and forest.json into folder (a pack's Trees/)."""
    os.makedirs(folder, exist_ok=True)
    runs = FL.rle(S)
    with open(os.path.join(folder, "forest.bin"), "wb") as f:
        f.write(b"DIF1" + struct.pack("<HHI", S.shape[1], S.shape[0], len(runs)) + runs)
    n = len(fallen["x"])
    rec = np.zeros(n, dtype=[("x", "<f4"), ("z", "<f4"), ("y", "<f4"), ("yaw", "<f4"), ("len", "<f4"), ("r", "<f4"),
                             ("sp", "u1"), ("rooted", "u1"), ("pad", "<u2")])
    rec["x"], rec["z"], rec["y"], rec["yaw"], rec["len"] = fallen["x"], fallen["z"], fallen["y"], fallen["yaw"], fallen["length"]
    rec["r"], rec["sp"], rec["rooted"] = fallen_radius, fallen_species, fallen["rooted"]
    with open(os.path.join(folder, "windblow.bin"), "wb") as f:
        f.write(b"DIW1" + struct.pack("<I", n) + rec.tobytes())
    spec = {
        "about": "The forest's management (Tools/map/forester.py, Docs/Forest.md). forest.bin (DIF1): the structure code of "
                 "every 2 m grid point, whole map, runs of (u8 count - 1, u8 code) row by row from the north-west. windblow.bin "
                 "(DIW1): the trees lying where the wind threw them, 28-byte records (f32 x, z, y, yaw, length, radius; u8 "
                 "species, u8 rooted, u16 0); yaw is the way the top points (radians from +x toward +z).",
        "codes": {str(k): v for k, v in STRUCT.items()},
        "share": {v: round(float((S == k).mean()), 5) for k, v in STRUCT.items()},
        "species": list(FALLEN_SPECIES),
        "windWhence": round(math.degrees(WIND_FROM), 1),
        "counts": counts,
    }
    json.dump(spec, open(os.path.join(folder, "forest.json"), "w"), indent=1)


def read(folder):
    """A pack's forest structure ([j, i] u8 codes), or None (Trees/forest.bin)."""
    p = os.path.join(folder, "Trees", "forest.bin")
    if not os.path.exists(p):
        return None
    b = open(p, "rb").read()
    if b[:4] != b"DIF1":
        return None
    cols, rows, n = struct.unpack("<HHI", b[4:12])
    r = np.frombuffer(b, np.uint8, n, 12).reshape(-1, 2)
    flat = np.repeat(r[:, 1], r[:, 0].astype(np.int64) + 1)
    if len(flat) != cols * rows:
        return None
    return flat.reshape(rows, cols)


def read_windblow(folder):
    p = os.path.join(folder, "Trees", "windblow.bin")
    if not os.path.exists(p):
        return None
    b = open(p, "rb").read()
    n = struct.unpack("<I", b[4:8])[0]
    return np.frombuffer(b, dtype=[("x", "<f4"), ("z", "<f4"), ("y", "<f4"), ("yaw", "<f4"), ("len", "<f4"), ("r", "<f4"),
                                   ("sp", "u1"), ("rooted", "u1"), ("pad", "<u2")], count=n, offset=8)


# --- A picture of a patch ------------------------------------------------------------------------------------

def patch_picture(folder, cx, cz, size=1000.0, px_m=0.5, path=None):
    """A forester's map of the size x size m round (cx, cz): relief, the structure tinted, every tree's crown
    from above (coloured by species, dead ones grey-white) and the windblow lying down-wind. Into
    build/map/preview/forest_patch.png (or path)."""
    from PIL import Image, ImageDraw
    est = FL.Estate(folder)
    S = read(folder)
    W = int(size / px_m)
    xs = cx - size / 2 + (np.arange(W) + 0.5) * px_m
    zs = cz - size / 2 + (np.arange(W) + 0.5) * px_m
    X, Z = np.meshgrid(xs, zs)
    H = est.height(X, Z)
    gz, gx = np.gradient(H, px_m)
    shade = np.clip(0.75 - 0.9 * (gx * 0.6 - gz * 0.6) / np.sqrt(1 + gx * gx + gz * gz), 0.35, 1.0)
    base = {0: (150, 145, 110), 1: (70, 95, 60), 2: (85, 110, 65), 3: (110, 135, 70), 4: (190, 185, 120), 5: (205, 195, 125),
            6: (140, 105, 75), 7: (160, 140, 95), 8: (150, 90, 70), 9: (100, 140, 80), 10: (120, 120, 60), 11: (150, 150, 100)}
    j, i = est.point(X, Z)
    s = S[j, i] if S is not None else np.zeros_like(j)
    K = est.K[j, i]
    rgb = np.zeros(X.shape + (3,), np.float32)
    lut = np.array([base.get(k, (150, 145, 110)) for k in range(256)], np.float32)
    rgb[:] = lut[s]
    rgb[np.isin(K, (FL.TRACK, FL.ROAD, FL.YARD, FL.MUD))] = (215, 205, 180)
    rgb[np.isin(K, (FL.BED,))] = (80, 120, 170)
    img = Image.fromarray((rgb * shade[..., None]).clip(0, 255).astype(np.uint8))
    d = ImageDraw.Draw(img)
    spec = json.load(open(os.path.join(folder, "Trees", "trees.json")))
    models = spec["models"]
    col = {"spruce": (25, 60, 35), "larch": (175, 165, 60), "pine": (20, 50, 45), "snag": (235, 235, 225), "birch": (150, 200, 90),
           "rowan": (190, 120, 60), "hawthorn": (200, 150, 150), "alder": (60, 120, 70), "willow": (140, 180, 110),
           "oak": (90, 130, 40), "beech": (120, 150, 40), "sycamore": (90, 140, 60), "ash": (110, 150, 90)}
    size_c = spec["chunkSize"]
    x0, z0 = est.x0, est.z0
    a0, a1 = int((cx - size / 2 - x0) // size_c), int((cx + size / 2 - x0) // size_c)
    b0, b1 = int((cz - size / 2 - z0) // size_c), int((cz + size / 2 - z0) // size_c)
    recs = []
    for a in range(a0, a1 + 1):
        for b in range(b0, b1 + 1):
            p = os.path.join(folder, "Trees", "t_%d_%d.bin" % (a, b))
            if not os.path.exists(p):
                continue
            buf = open(p, "rb").read()
            n = struct.unpack("<I", buf[4:8])[0]
            r = np.frombuffer(buf, dtype=[("x", "<u2"), ("z", "<u2"), ("y", "<u2"), ("m", "u1"), ("yaw", "u1"), ("s", "u1"),
                                          ("f", "u1")], count=n, offset=12)
            recs.append((x0 + a * size_c + r["x"] / 50.0, z0 + b * size_c + r["z"] / 50.0, r["m"], r["s"] / 128.0))
    if recs:
        TX = np.concatenate([q[0] for q in recs]); TZ = np.concatenate([q[1] for q in recs])
        TM = np.concatenate([q[2] for q in recs]); TS = np.concatenate([q[3] for q in recs])
        inb = (np.abs(TX - cx) < size / 2) & (np.abs(TZ - cz) < size / 2)
        TX, TZ, TM, TS = TX[inb], TZ[inb], TM[inb], TS[inb]
        h = np.array([m["height"] for m in models])[TM] * TS
        rad = np.array([m["radius"] for m in models])[TM] * TS
        order = np.argsort(h)
        for k in order:
            m = models[TM[k]]
            c = col.get(m["species"], (100, 150, 80))
            lift = min(1.0, 0.55 + h[k] / 40.0)
            c = tuple(int(v * lift) for v in c)
            u = (TX[k] - (cx - size / 2)) / px_m; v = (TZ[k] - (cz - size / 2)) / px_m
            rr = max(0.8, (rad[k] if m["species"] != "snag" else 0.5) / px_m)
            d.ellipse([u - rr, v - rr, u + rr, v + rr], fill=c, outline=(10, 25, 15) if m["conifer"] else None)
    wb = read_windblow(folder)
    if wb is not None and len(wb):
        inb = (np.abs(wb["x"] - cx) < size / 2) & (np.abs(wb["z"] - cz) < size / 2)
        for r in wb[inb]:
            u = (r["x"] - (cx - size / 2)) / px_m; v = (r["z"] - (cz - size / 2)) / px_m
            du, dv = math.cos(r["yaw"]) * r["len"] / px_m, math.sin(r["yaw"]) * r["len"] / px_m
            d.line([u, v, u + du, v + dv], fill=(205, 175, 130), width=max(1, int(2 * r["r"] / px_m)))
            if r["rooted"]:
                d.ellipse([u - 2.4, v - 2.4, u + 2.4, v + 2.4], fill=(90, 65, 45))
    path = path or os.path.join(os.path.dirname(os.path.dirname(HERE_)), "build", "map", "preview", "forest_patch.png")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path)
    return path


HERE_ = os.path.dirname(os.path.abspath(__file__))

if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser(description="A picture of the forest round a point (the trees as make_trees.py placed them).")
    ap.add_argument("--patch", nargs=2, type=float, default=(3500.0, -900.0), metavar=("X", "Z"))
    ap.add_argument("--size", type=float, default=1000.0)
    ap.add_argument("--px", type=float, default=0.5, help="metres a pixel")
    ap.add_argument("--pack", default=FL.ESTATE)
    ap.add_argument("--out")
    a = ap.parse_args()
    print(patch_picture(a.pack, a.patch[0], a.patch[1], a.size, a.px, a.out))

#!/usr/bin/env python3
"""The ground types: what every 2 m of a map's open country IS, from the lie of the land
(environment plan stage E0/E1, Docs/GroundTypes.md).

    python3 -I Tools/map/ground_types.py                     the estate (Data/Maps/Estate/Types), about a minute
    python3 -I Tools/map/ground_types.py --pack <folder>     a baked map's pack (Tools/mapbaker/bake.py runs this)

One set of rules over the terrain decides the ground type at every point of the map, so a wreck three
kilometres from any track lies in country as worked out as the yard's doorstep, and every baked map gets
the same without hand work. The rules read only what every pack has (Docs/Map.md "Map packs"): the 2 m
grid's heights, softness and classes, features.json (burns, ways, sites), and the canopy the tree tool
samples (make_trees.sample_canopy, cached in build/map/canopy_2m.npy).

From the terrain it works out, at every point:
    slope       rise over run
    wetness     a topographic wetness index: how much ground drains through the point over how steep it is
                (flow routed downhill on a 4 m copy of the grid), blended with the map's own softness
    exposure    how far the point stands above (+) or sits below (-) the ground round it, at 40 m and 200 m
    sun         how far the slope faces the midday sun (south +1, north -1, flat 0)
    near_burn   metres to the nearest burn's line or bed
    crag, scree crags (rock class or steeper than 1 in 1) and the fans below them

and from those the type (TYPES below; the game reads the table from ground_types.json): pasture,
tussock and rush, heather moor, peat bog, bracken, boulder field and scree, rock slab and crag, burn and
gully, spruce plantation, clear-fell, broadleaf wood, shore; plus "made" (ways, the yard, bridges, ruins:
the map's own classes keep them) and "water" (the sea and lochs' beds).

Types blend over 10 to 30 m with broken edges (noise pushes every boundary in and out), and patches of
one sit inside another (a wet flush in heather, a rock rib through pasture, a dry knoll in the bog),
because that is how hill ground looks and where the route-finding lives.

Writes <pack>/Types/:
    ground_types.json   the table (ids, names, colours, what each does to a tyre: Docs/GroundTypes.md)
    t_<i>_<j>.bin       1 km chunk (i, j), format DIT1: "DIT1", u16 cols, u16 rows (501 x 501, edges
                        shared, as Ground/g_<i>_<j>.bin), u32 byte length + runs of (u8 count - 1, u8 type),
                        row by row from the north-west
and build/map/preview/types.png (and types_<name>.png for --patch).

Numpy only (Pillow for the pictures). Deterministic.
"""
import argparse
import json
import os
import struct
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import foliage_land as FL   # noqa: E402
import forester             # noqa: E402  (the woods' management, written with the trees: Docs/Forest.md)

PREVIEW = os.path.join(REPO, "build", "map", "preview")
CANOPY_CACHE = os.path.join(REPO, "build", "map", "canopy_2m.npy")

# --- The table ---------------------------------------------------------------------------------------
# id, name, preview colour, and what it does under a tyre (design intent, tuned by test: Docs/GroundTypes.md):
#   soft    added to the map's dry softness (0 hard .. 1 bog), before the weather
#   wet     how much of the rain's softening it takes (1 as grass and earth; bog swells, rock sheds it)
#   grip    the tyre's grip on it, times (wet grass and bracken greasy, rock and heather grippy)
#   bump    the height of the lumps a wheel rides over (m): tussocks, hidden stones, stumps, furrows
#   pitch   how far apart those lumps are (m)
#   hidden  the share of those lumps that are stones or stumps: hard, they jolt and do not give
TYPES = [
    # id name          colour             soft   wet   grip  bump  pitch hidden
    (0, "made",       (150, 140, 120),    0.00, 1.0,  1.00, 0.00, 1.0, 0.0),
    (1, "pasture",    (120, 170, 70),     0.00, 1.1,  1.00, 0.03, 1.6, 0.0),
    (2, "tussock",    (165, 160, 95),     0.00, 1.2,  0.97, 0.16, 1.1, 0.0),
    (3, "heather",    (120, 75, 95),     -0.04, 0.8,  1.05, 0.08, 1.3, 0.35),
    (4, "bog",        (60, 120, 95),      0.12, 1.35, 0.90, 0.10, 1.4, 0.0),
    (5, "bracken",    (175, 110, 50),     0.00, 1.0,  0.95, 0.06, 1.5, 0.15),
    (6, "boulder",    (150, 150, 150),   -0.10, 0.5,  1.05, 0.22, 1.8, 0.9),
    (7, "crag",       (95, 95, 100),     -0.25, 0.2,  1.10, 0.10, 2.4, 1.0),
    (8, "burn",       (70, 110, 170),     0.00, 1.0,  0.92, 0.18, 1.2, 0.8),
    (9, "plantation", (25, 70, 40),       0.00, 0.9,  0.95, 0.14, 2.0, 0.3),
    (10, "clearfell", (130, 95, 60),      0.00, 1.1,  0.95, 0.12, 1.6, 0.15),
    (11, "broadleaf", (70, 140, 60),      0.00, 1.0,  0.95, 0.07, 1.8, 0.25),
    (12, "shore",     (215, 200, 150),    0.00, 0.6,  0.95, 0.04, 1.2, 0.3),
    (13, "water",     (30, 60, 110),      0.00, 1.0,  1.00, 0.00, 1.0, 0.0),
    # (17 Dec, E4) A plantation's rides and firebreaks (Tools/map/forester.py): rank grass over the old drains, the
    # way through the trees; firmer than tussock, greasy when wet, a few hidden stumps of the first crop.
    (14, "ride",      (205, 195, 120),    0.00, 1.15, 0.96, 0.06, 1.5, 0.1),
    # (18 Dec, motorbikes M5) Trails (Tools/map/make_trails.py, Docs/Trails.md): OpenStreetMap's paths and the rule-made
    # sheep trails, worn into the ground. A path is trodden firm and smooth; a rocky path is its stones showing.
    (15, "path",      (225, 205, 160),   -0.10, 0.9,  1.00, 0.02, 1.2, 0.1),
    (16, "rocky path", (190, 180, 170),  -0.15, 0.6,  0.97, 0.08, 0.9, 0.9),
]
T = {t[1]: t[0] for t in TYPES}
MADE, PASTURE, TUSSOCK, HEATHER, BOG, BRACKEN, BOULDER, CRAG, BURN, PLANTATION, CLEARFELL, BROADLEAF, SHORE, WATER, RIDE, PATH, ROCKY_PATH = range(17)

# The rules' numbers (Docs/GroundTypes.md "Rules").
ROUTE_CELL = 2              # the flow is routed on every 2nd point (4 m)
BOG_FROM = 0.66             # wetness from which flat ground is bog
BOG_FLAT = 0.12             # ... flatter than this (rise over run)
# Heights are above the map's floor (floor_height): the sea where the map has one, else its valley floor, so an
# inland map (Kielder's glen at 180 m) has its in-bye pasture and bracken; the ceilings keep a high map honest.
BOG_HIGH = 60.0             # m above the floor: lower than this, wet flats are rush pasture, not bog
TUSSOCK_FROM = 0.31         # wetness (gentle ground counted wetter, knolls drier) from which open hill is molinia tussock and rush
PASTURE_LOW = 110.0         # m above the floor: grass class below this, gentle, is pasture (above: rough grazing, tussock)
PASTURE_CEIL = 380.0        # m above the sea: ... but never higher than this (the UK's in-bye seldom goes higher)
BRACKEN_TOP = 260.0         # m above the floor: bracken grows below this ...
BRACKEN_CEIL = 480.0        # m above the sea: ... and never higher than this
FLOOR_PCT = 2.0             # inland: the floor is this low percentile of the open ground's height
BRACKEN_SUN = -0.15         # ... on slopes facing at least this much toward the sun ...
BRACKEN_SLOPE = (0.18, 0.9)  # ... this steep ...
BRACKEN_DRY = 0.42          # ... and drier than this
CRAG_SLOPE = 1.0            # steeper than 1 in 1 is crag
SCREE_M = 36.0              # m below a crag its scree and boulders reach
KNOLL_ROCK = 3.5            # m above the ground round it (40 m): a knoll this proud on the open hill shows rock
GULLY_M = 5.0               # m either side of a burn's line its banks count as the burn, where they are steep
GULLY_SLOPE = 0.45          # ... steeper than this
BURN_FLAT_M = 1.0           # m either side of a burn's line that is always the burn (the line's own points; a river's bed is its class)
PATCH = 0.18                # how far the noise pushes a boundary (in the rule's own units, scaled per rule)


def _fields(est, C):
    """The terrain's measures (dict of [j, i] float32 arrays)."""
    t0 = time.time()
    H = est.H
    gz, gx = np.gradient(H, est.cell)
    slope = np.hypot(gx, gz).astype(np.float32)
    # Facing the midday sun: z runs SOUTH, so a slope facing south falls toward +z (gz < 0).
    sun = np.where(slope > 0.03, -gz / np.maximum(slope, 1e-6), 0).astype(np.float32)
    exp40 = (H - FL.box_mean(H, 20)).astype(np.float32)
    exp200 = (H - FL.box_mean(H, 100)).astype(np.float32)
    acc = _flow(est)
    # Topographic wetness: ln(area drained per metre of contour / slope), squashed to 0..1 by its own spread.
    twi = np.log((acc * est.cell * ROUTE_CELL) / (np.maximum(slope, 0.01))).astype(np.float32)
    lo, hi = np.percentile(twi[::7, ::7], [5, 98])
    twi01 = np.clip((twi - lo) / (hi - lo), 0, 1)
    # Blend with the map's softness (which already knows its mapped bogs, rush dips and the forest floor) and
    # the hollows (the ground round about higher: water lies).
    wet = np.clip(0.5 * twi01 + 0.45 * np.clip((est.S - 0.15) / 0.7, 0, 1)
                  + 0.12 * np.clip(-exp40 / 3.0, -1, 1), 0, 1).astype(np.float32)
    print("  fields: slope, sun, exposure, wetness (%.0f s)" % (time.time() - t0), flush=True)
    return {"slope": slope, "sun": sun, "exp40": exp40, "exp200": exp200, "wet": wet, "twi": twi01}


def _flow(est):
    """Upslope area (in route cells) draining through each point: D8 on every ROUTE_CELL'th point of a lightly
    smoothed copy of the ground, highest first, back on the full grid (nearest)."""
    r = ROUTE_CELL
    Hs = FL.box_mean(est.H, 2)[::r, ::r].astype(np.float64)
    nz, nx = Hs.shape
    n = nz * nx
    flat = Hs.ravel()
    # Each point's steepest downhill neighbour (or none).
    pad = np.pad(Hs, 1, mode="edge")
    best = np.zeros(n, np.int64) - 1
    drop = np.zeros(n, np.float64)
    jj, ii = np.mgrid[0:nz, 0:nx]
    for dj, di in ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (-1, 1), (1, -1), (1, 1)):
        nb = pad[1 + dj:1 + dj + nz, 1 + di:1 + di + nx]
        d = (Hs - nb) / (1.4142 if dj and di else 1.0)
        ok = (jj + dj >= 0) & (jj + dj < nz) & (ii + di >= 0) & (ii + di < nx)
        d = np.where(ok, d, -1).ravel()
        tgt = ((jj + dj) * nx + (ii + di)).ravel()
        better = d > drop
        drop = np.where(better, d, drop)
        best = np.where(better, tgt, best)
    order = np.argsort(-flat, kind="stable")
    acc = np.ones(n, np.float64)
    # (Plain Python over the sorted points: a few seconds for six million.)
    b = best.tolist()
    a = acc.tolist()
    for k in order.tolist():
        t = b[k]
        if t >= 0:
            a[t] += a[k]
    acc = np.asarray(a, np.float32).reshape(nz, nx)
    full = np.repeat(np.repeat(acc, r, 0), r, 1)[: est.nz, : est.nx]
    return full


def _burns(est):
    lines = [np.asarray(s["line"], np.float64) for s in est.features.get("streams", [])]
    lines = [ln[:, [0, 1]] if ln.shape[1] == 2 else ln[:, [0, 2]] for ln in lines if len(ln) > 1]
    m = FL.rasterise_lines(est, lines) if lines else np.zeros(est.K.shape, bool)
    return m | (est.K == FL.BED)


def floor_height(est):
    """The height the low-ground rules count from: 0 (Ordnance Datum) where the map has a sea, else the valley
    floor (a low percentile of its open ground's height)."""
    if est.sea > -1e5 or (est.K == FL.SEABED).any():
        return 0.0
    op = np.isin(est.K, (FL.GRASS, FL.MOOR, FL.PEAT, FL.RUSH))
    return float(np.percentile(est.H[op] if op.any() else est.H, FLOOR_PCT))


def classify(est, C, seed=17, trails=True):
    """The type at every point ([j, i] u8) and the measures it was made from. trails: the map's trails
    (<pack>/Trails/trails.json, Tools/map/make_trails.py) stamped in, where it has them."""
    t0 = time.time()
    K, H = est.K, est.H
    floor = floor_height(est)
    Hr = H - floor                  # height above the map's floor (the low-ground rules)
    print("  floor %.0f m" % floor, flush=True)
    F = _fields(est, C)
    slope, sun, wet, exp40 = F["slope"], F["sun"], F["wet"], F["exp40"]
    X, Z = np.meshgrid(est.xs(), est.zs())
    noise = FL.Noise(seed)
    # Broken edges: each rule's threshold pushed in and out by noise at a few scales (fingers, islands).
    def jitter(key, cell=34.0):
        return (noise.fbm(X, Z, cell, key) - 0.5).astype(np.float32)
    n_wet, n_brk, n_hth, n_rock = jitter(100), jitter(110, 46.0), jitter(120, 28.0), jitter(130, 22.0)
    burns = _burns(est)
    near_burn = FL.distance(burns, 6, est.cell)
    canopy = C >= 3.0
    under = FL.box_mean(canopy.astype(np.float32), 2) > 0.5
    crag = (K == FL.ROCK) | (slope > CRAG_SLOPE + 0.25 * n_rock)
    # Scree and boulders: below a crag (within SCREE_M, lower than it) on slopes a stone can lie on; and on
    # the proud knolls and ridges of the open hill, where the rock shows through.
    # (The crag's height carried outward point by point, a cross and every other step the diagonals too, so the
    # fans spread round, not square; each point reached only as far as the noise lets it: lobes, not a band.)
    step = int(round(SCREE_M / est.cell))
    crag_h = np.where(crag, H, -1e9).astype(np.float32)
    crag_d = np.where(crag, 0, 1e9).astype(np.float32)
    for k in range(step):
        g = crag_h.copy()
        g[1:] = np.maximum(g[1:], crag_h[:-1]); g[:-1] = np.maximum(g[:-1], crag_h[1:])
        g[:, 1:] = np.maximum(g[:, 1:], crag_h[:, :-1]); g[:, :-1] = np.maximum(g[:, :-1], crag_h[:, 1:])
        if k % 2:
            g[1:, 1:] = np.maximum(g[1:, 1:], crag_h[:-1, :-1]); g[:-1, :-1] = np.maximum(g[:-1, :-1], crag_h[1:, 1:])
            g[1:, :-1] = np.maximum(g[1:, :-1], crag_h[:-1, 1:]); g[:-1, 1:] = np.maximum(g[:-1, 1:], crag_h[1:, :-1])
        crag_d = np.where((g > -1e8) & (crag_h <= -1e8), (k + 1) * est.cell, crag_d)
        crag_h = g
    reach = SCREE_M * np.clip(0.55 + 1.2 * n_rock + 0.4 * (jitter(135, 12.0)), 0.15, 1.0)
    scree = (~crag & (crag_d <= reach) & (crag_h > H + 2.0 + 0.15 * crag_d)
             & (slope > 0.35 + 0.2 * n_rock) & (slope <= CRAG_SLOPE + 0.25))
    knoll = (exp40 > KNOLL_ROCK + 3.0 * n_rock) & (slope > 0.15) & (Hr > 80)
    print("  burns, crags, scree (%.0f s)" % (time.time() - t0), flush=True)

    out = np.full(K.shape, HEATHER, np.uint8)
    open_ = np.isin(K, (FL.GRASS, FL.MOOR, FL.PEAT, FL.RUSH))
    # Open country, by wetness first, then by what grazing and the sun have made of the dry ground.
    w = wet + PATCH * n_wet
    out[open_] = HEATHER
    grassy = open_ & (K == FL.GRASS)
    # (The grass class is the in-bye and the glen floor: pasture when low and gentle; above, rough grazing.)
    in_bye = grassy & (Hr < PASTURE_LOW + 40 * n_hth) & (H < PASTURE_CEIL + 40 * n_hth) & (slope < 0.35)
    out[in_bye] = PASTURE
    out[grassy & ~in_bye] = TUSSOCK
    # Molinia and rush: the wetter, gentler open hill (heather keeps the drier, steeper ground and the knolls).
    moist = w + 0.6 * np.clip(0.18 - slope, -0.2, 0.18) - 0.03 * np.clip(exp40, -3, 3)
    out[open_ & (moist > TUSSOCK_FROM) & ((out != PASTURE) | (w > 0.55))] = TUSSOCK
    out[open_ & (K == FL.RUSH)] = TUSSOCK
    # Bog: the wettest flat ground, high enough to grow peat (low wet flats are rush pasture); and every
    # mapped peat, but a dry knoll inside it stays heather.
    bog = open_ & (w > BOG_FROM) & (slope < BOG_FLAT + 0.05 * n_wet) & (Hr > BOG_HIGH)
    out[bog] = BOG
    out[open_ & (K == FL.PEAT) & ~((exp40 > 1.2 + 2 * n_hth) & (wet < 0.55))] = BOG
    # Bracken: the sunny, drier, deep-soiled lower slopes (not the knolls).
    brk = (open_ & (Hr < BRACKEN_TOP + 60 * n_brk) & (H < BRACKEN_CEIL + 60 * n_brk) & (sun > BRACKEN_SUN - 0.6 * n_brk) & (slope > BRACKEN_SLOPE[0])
           & (slope < BRACKEN_SLOPE[1]) & (wet < BRACKEN_DRY + 0.3 * n_brk) & (exp40 < 2.5) & (n_brk > -0.08))
    out[brk & (out != BOG)] = BRACKEN
    # Rock: the knolls of the open hill, the scree fans, the crags.
    out[open_ & knoll & (out != BOG)] = BOULDER
    out[(open_ | np.isin(K, (FL.ROCK,))) & scree] = BOULDER
    out[crag & ~np.isin(K, (FL.TRACK, FL.ROAD, FL.YARD, FL.BRIDGE, FL.RUIN, FL.BED, FL.SEABED))] = CRAG
    # Woods: the plantations under canopy, the felled ground in them, the broadleaf woods.
    forest = K == FL.FOREST
    out[forest & canopy] = PLANTATION
    # (Felled lately: brash, stumps and ruts, in patches a compartment or so across and wherever restock is coming
    # up; felled longer ago the purple moor grass has taken it: tussock.)
    felled = forest & ~canopy & ~FL.dilate(canopy, 2)
    recent = (noise.fbm(X, Z, 150.0, 140) < 0.47) | ((C >= 1.0) & (C < 3.0))
    out[felled] = TUSSOCK
    out[felled & recent] = CLEARFELL
    out[forest & ~canopy & FL.dilate(canopy, 2)] = PLANTATION
    out[K == FL.WOOD] = BROADLEAF
    # (17 Dec, E4) Where the forester has managed the woods (make_trees.py wrote Trees/forest.bin), the ground is
    # what it planted and cleared: rides and firebreaks, the felled blocks (lately, or gone back to grass), the
    # windblow, the broadleaves kept along the burns, the plantations and their belts.
    Fs = forester.read(est.folder)
    if Fs is not None and Fs.shape == out.shape:
        fc = forester.CODE
        out[np.isin(Fs, forester.STANDS)] = PLANTATION
        out[np.isin(Fs, (fc["felled"], fc["windblow"]))] = CLEARFELL
        out[Fs == fc["felled_old"]] = TUSSOCK
        out[Fs == fc["burnside"]] = BROADLEAF
        out[np.isin(Fs, (fc["ride"], fc["firebreak"]))] = RIDE
    # (Crags inside a wood stay crag; the steepest ground in a plantation is unplanted rock.)
    out[(forest | (K == FL.WOOD)) & (slope > CRAG_SLOPE + 0.3)] = CRAG
    # Burns: the bed and its line always, and the cut banks either side where they are steep (a gully).
    gully = (near_burn <= GULLY_M) & (slope > GULLY_SLOPE)
    out[(near_burn <= BURN_FLAT_M) | gully & ~np.isin(K, (FL.TRACK, FL.ROAD, FL.YARD, FL.BRIDGE))] = BURN
    # Shore and water.
    out[K == FL.SHORE] = SHORE
    out[(K == FL.SEABED) | (H < est.sea - 0.2)] = WATER
    # Made ground: the map's own classes keep it.
    out[np.isin(K, (FL.TRACK, FL.ROAD, FL.YARD, FL.BRIDGE, FL.RUIN, FL.MUD))] = MADE
    print("  types (%.0f s)" % (time.time() - t0), flush=True)
    # Tidy single points and threads a cell wide (a 3 x 3 vote), only among the natural types.
    out = _tidy(out)
    # (After the tidy: a trail is a thread a cell wide, and the 3 x 3 vote would eat it.)
    if trails:
        import make_trails
        out = make_trails.stamp(est, out, make_trails.read(est.folder))
    F["near_burn"] = near_burn
    F["canopy"] = canopy
    F["under"] = under
    return out, F


def _tidy(T):
    """Each natural point takes the commonest natural type among its 3 x 3 when it is alone in it."""
    nat = (T != MADE) & (T != WATER) & (T != BURN)
    pad = np.pad(T, 1, mode="edge")
    same = np.zeros(T.shape, np.int32)
    for dj in (-1, 0, 1):
        for di in (-1, 0, 1):
            if dj or di:
                same += pad[1 + dj:1 + dj + T.shape[0], 1 + di:1 + di + T.shape[1]] == T
    lone = nat & (same <= 1)
    if not lone.any():
        return T
    counts = np.zeros((len(TYPES),) + T.shape, np.uint8)
    for dj in (-1, 0, 1):
        for di in (-1, 0, 1):
            nb = pad[1 + dj:1 + dj + T.shape[0], 1 + di:1 + di + T.shape[1]]
            for k in range(1, len(TYPES)):
                if k not in (BURN, WATER):
                    counts[k] += nb == k
    best = counts.argmax(0).astype(np.uint8)
    out = T.copy()
    out[lone] = best[lone]
    return out


# --- Files ---------------------------------------------------------------------------------------------

def table():
    return {
        "about": "The ground types (Tools/map/ground_types.py, Docs/GroundTypes.md): what every 2 m of the map is, "
                 "from the lie of the land. Chunks t_<i>_<j>.bin are DIT1: 'DIT1', u16 cols, u16 rows, u32 byte length, "
                 "runs of (u8 count - 1, u8 type), row by row from the north-west, edges shared as Ground/. Each type: "
                 "soft (added to the dry softness), wet (share of the rain's softening it takes), grip (times the tyre's), "
                 "bump (m, the lumps a wheel rides over), pitch (m between them), hidden (the share that are stone or stump).",
        "format": "DIT1",
        "types": [{"id": i, "name": n, "colour": list(c), "soft": s, "wet": w, "grip": g, "bump": b, "pitch": p, "hidden": h}
                  for i, n, c, s, w, g, b, p, h in TYPES],
    }


def write(est, Tmap, folder):
    out = os.path.join(folder, "Types")
    os.makedirs(out, exist_ok=True)
    ch = est.chunk_cells
    nbytes = 0
    for cj in range(est.meta["chunksZ"]):
        for ci in range(est.meta["chunksX"]):
            blk = Tmap[cj * ch:cj * ch + ch + 1, ci * ch:ci * ch + ch + 1]
            runs = FL.rle(blk)
            b = b"DIT1" + struct.pack("<HH", blk.shape[1], blk.shape[0]) + struct.pack("<I", len(runs)) + runs
            open(os.path.join(out, "t_%d_%d.bin" % (ci, cj)), "wb").write(b)
            nbytes += len(b)
    spec = table()
    spec["share"] = {n: round(float((Tmap == i).mean()), 4) for i, n, *_ in TYPES}
    json.dump(spec, open(os.path.join(out, "ground_types.json"), "w"), indent=1)
    return nbytes


def read(folder):
    """A pack's type map back ([j, i] u8), or None."""
    d = os.path.join(folder, "Types")
    meta = json.load(open(os.path.join(folder, "estate_ground.json")))
    if not os.path.exists(os.path.join(d, "ground_types.json")):
        return None
    ch = meta["chunkCells"]
    out = np.zeros((meta["nz"], meta["nx"]), np.uint8)
    for cj in range(meta["chunksZ"]):
        for ci in range(meta["chunksX"]):
            b = open(os.path.join(d, "t_%d_%d.bin" % (ci, cj)), "rb").read()
            assert b[:4] == b"DIT1"
            cols, rows = struct.unpack("<HH", b[4:8])
            n = struct.unpack("<I", b[8:12])[0]
            r = np.frombuffer(b, np.uint8, n, 12).reshape(-1, 2)
            flat = np.repeat(r[:, 1], r[:, 0].astype(np.int64) + 1)
            out[cj * ch:cj * ch + rows, ci * ch:ci * ch + cols] = flat.reshape(rows, cols)
    return out


def picture(path, Tmap, est=None, box=None, hillshade=True):
    pal = np.array([t[2] for t in TYPES], np.float32)
    img = pal[np.minimum(Tmap, len(TYPES) - 1)]
    if hillshade and est is not None:
        gz, gx = np.gradient(est.H, est.cell)
        shade = np.clip(0.75 + 0.9 * (-gx * 0.6 + gz * 0.6) / np.sqrt(1 + gx * gx + gz * gz), 0.35, 1.25)
        img = img * shade[..., None]
    img = np.clip(img, 0, 255).astype(np.uint8)
    if box is not None:
        j0, j1, i0, i1 = box
        img = img[j0:j1, i0:i1]
    FL.preview(path, img)


def patch_picture(path, Tmap, est, cx, cz, size=1000.0, title=""):
    """A square of the type map round (cx, cz) (sim m), hill-shaded, with a key and each type's share."""
    from PIL import Image, ImageDraw
    n = int(size / est.cell)
    i0 = int(round((cx - size / 2 - est.x0) / est.cell)); j0 = int(round((cz - size / 2 - est.z0) / est.cell))
    pal = np.array([t[2] for t in TYPES], np.float32)
    H = est.H[j0:j0 + n + 1, i0:i0 + n + 1]
    gz, gx = np.gradient(H, est.cell)
    shade = np.clip(0.75 + 0.9 * (-gx * 0.6 + gz * 0.6) / np.sqrt(1 + gx * gx + gz * gz), 0.35, 1.25)
    b = Tmap[j0:j0 + n + 1, i0:i0 + n + 1]
    img = np.clip(pal[b] * shade[..., None], 0, 255).astype(np.uint8)
    im = Image.fromarray(img).resize((1000, 1000), Image.NEAREST)
    W = Image.new("RGB", (1260, 1000), (30, 30, 30))
    W.paste(im, (0, 0))
    d = ImageDraw.Draw(W)
    for k, (i, nm, c, *_r) in enumerate(TYPES):
        if i in (MADE, WATER):
            continue
        y = 20 + k * 34
        d.rectangle([1015, y, 1045, y + 24], fill=tuple(c))
        d.text((1055, y + 6), "%s %.0f%%" % (nm, (b == i).mean() * 100), fill=(230, 230, 230))
    y = 560
    for line in [title, "%.0f m square, north up" % size,
                 "centre BNG %.0f, %.0f" % (est.meta["origin"]["e"] + cx, est.meta["origin"]["n"] - cz)]:
        d.text((1015, y), line, fill=(230, 230, 230))
        y += 20
    os.makedirs(os.path.dirname(path), exist_ok=True)
    W.save(path)


def load_canopy(est, pack=None, canopy_file=None, chm_cache=None):
    if canopy_file and os.path.exists(canopy_file):
        return np.load(canopy_file)
    if pack is None and os.path.exists(CANOPY_CACHE):
        return np.load(CANOPY_CACHE)
    import make_trees
    shorten = 1.0
    if pack:
        shorten = float(json.load(open(os.path.join(pack, "map.json"))).get("shorten", 1.0))
    C = make_trees.sample_canopy(est, chm_cache or os.path.join(REPO, "build", "canopy"), shorten)
    if pack is None:
        os.makedirs(os.path.dirname(CANOPY_CACHE), exist_ok=True)
        np.save(CANOPY_CACHE, C)
    return C


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pack", help="a map pack's folder (default the estate's)")
    ap.add_argument("--canopy-file")
    ap.add_argument("--chm-cache")
    ap.add_argument("--no-preview", action="store_true")
    ap.add_argument("--patch", nargs=2, type=float, metavar=("X", "Z"), help="also a picture of the 1 km round (x, z), sim m")
    args = ap.parse_args()
    t0 = time.time()
    folder = args.pack or FL.ESTATE
    est = FL.Estate(folder)
    C = load_canopy(est, args.pack, args.canopy_file, args.chm_cache)
    Tmap, _ = classify(est, C)
    nbytes = write(est, Tmap, folder)
    share = {n: round(float((Tmap == i).mean() * 100), 1) for i, n, *_ in TYPES}
    print("types %.1f MB in %s (%.0f s): %s" % (nbytes / 1e6, os.path.join(folder, "Types"), time.time() - t0, share), flush=True)
    if not args.no_preview:
        picture(os.path.join(PREVIEW, "types.png"), Tmap, est)
        if args.patch:
            patch_picture(os.path.join(PREVIEW, "types_patch.png"), Tmap, est, args.patch[0], args.patch[1], title="Ground types")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""The map's trails: footpaths and bridleways from OpenStreetMap, and the web of sheep trails nobody maps, made
by rules over the ground (motorbikes plan stage M5, Docs/Trails.md). Written for the estate and every baked map.

    python3 -I Tools/map/make_trails.py [--osm build/map/osm/osm.json]                   the estate, about three minutes
    python3 -I Tools/map/make_trails.py --pack <folder> --osm <its osm.json> [--canopy-file F] [--chm-cache D]
                                                                                        a baked map (bake.py runs it)

It does the ground types too (Tools/map/ground_types.py classify, then the trails stamped into them), so the map
baker runs this where it ran ground_types.py.

What a trail is:
  OpenStreetMap   highway=path, footway, bridleway, cycleway, steps (not pavements), with what the mappers said of
                  them: sac_scale, surface, smoothness, trail_visibility, width, bridge. Hill paths 0.8 m, footpaths
                  1 m, cycle tracks 1.5 m, bridleways 1.6 m wide.
  sheep trails    the way sheep and walkers wear the open hill: 0.35-0.6 m lines that follow the contours (a step's
                  cost climbs steeply with its grade), go round bog, crags and plantations, cross burns where the
                  banks are easy, and link what a flock goes to: water along the burns, shelter (a hollow, a wood's
                  edge, a fank or ruin), the mapped gates, the tracks, and grazing spread over the open hill. Routed
                  on a 4 m grid from every anchor at once; anchors whose ground meets are joined (a relative
                  neighbourhood graph of the routes' costs: a web with loops, not a star), then each route traced
                  back, smoothed, given a little wander, and cut where it runs on a track or another trail.
  rocky           0 to 1 along each line: stones show where the ground is boulder field, crag, burn bank or heather
                  over stones, where the line is steep (rain scours it to its stones), and as OpenStreetMap says
                  (sac_scale, surface=rock/stones/scree, smoothness). 0.5 or more is type 16 "rocky path".

Burns: every place a trail crosses one is a crossing (a ford, stepping stones, or a footbridge for a mapped bridge or
a path over deep or wide water), with the water's depth over the bed, the bed (stones, gravel or mud from the burn's
fall) and a current from that fall. Jumps: the person asked for jumps across burns that the map does not have
(motorbikes plan, 18 Dec 2026), so on about one in three of the narrow, banked crossings an earth lip is built on the
higher bank, raising the ground itself (the same heights the trucks, bikes and drawing read): a ramp LIP_LEN m long up
to the lip, its face angle and a take-off speed that clears the burn kept with it. Natural jumps (a bank, a peat hag,
a rock step, a quarry lip) are only marked: the ground already has them.

Writes <pack>/Trails/trails.json:
  {"trails": [{id, kind (path|footway|bridleway|cycleway|steps|sheep), source (osm|rule), name, width, line [[x, z]..],
               y [..], rocky [..] (per point)}],
   "crossings": [{x, z, trail, kind (ford|stones|footbridge), depth, width, bed (stones|gravel|mud), current, yaw,
                  jump (index or -1)}],
   "jumps": [{kind (burn|bank|hag|rockstep|quarry), built, x, z, yaw, lip, face, gap, land [x, z], speed, trail}],
   "lifts": [...] (the built lips' parameters: undone and made again on a rerun, so the ground never grows twice),
   "counts": {...}}
x, z sim metres (x east, z south), y metres OD, yaw radians (0 faces north, -z; clockwise), speed m/s.
And the types (Types/, as ground_types.py writes them) with the trails stamped in: 15 path, 16 rocky path.

Numpy (and Pillow for the picture). Deterministic.
"""
import argparse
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
OSM_ESTATE = os.path.join(REPO, "build", "map", "osm", "osm.json")

# --- OpenStreetMap's paths ------------------------------------------------------------------------------
OSM_KINDS = {"path": 0.8, "footway": 1.0, "bridleway": 1.6, "cycleway": 1.5, "steps": 1.2}
SAC = {"hiking": 0.1, "mountain_hiking": 0.45, "demanding_mountain_hiking": 0.7, "alpine_hiking": 0.85,
       "demanding_alpine_hiking": 0.95, "difficult_alpine_hiking": 1.0}
SURFACE = {"rock": 0.8, "stone": 0.7, "stones": 0.7, "scree": 0.85, "pebblestone": 0.5, "gravel": 0.3, "fine_gravel": 0.1,
           "compacted": 0.1, "ground": 0.1, "dirt": 0.1, "earth": 0.1, "grass": 0.0, "mud": 0.0, "wood": 0.0}
SMOOTH = {"intermediate": 0.2, "bad": 0.4, "very_bad": 0.6, "horrible": 0.8, "very_horrible": 0.9, "impassable": 1.0}

# --- Sheep trails ---------------------------------------------------------------------------------------
ROUTE = 2                 # grid points per routing cell (4 m)
GRAZE_APART = 300.0       # m between the grazing anchors on open hill
WATER_APART = 300.0       # m between the drinking places along a burn
SHELTER_APART = 420.0
TRACK_APART = 450.0       # m between the places a sheep trail joins a track
GRADE = 0.2               # a step's cost doubles at this grade (rise over run) and climbs as its square
GRADE_MOST = 0.85         # steeper: no sheep trail
COST_MOST = 1400.0        # an anchor's routes reach no further than this (m of level pasture)
SHEEP_MIN = 40.0          # m: shorter pieces left out
# m of level pasture a metre of each type costs a sheep (None: no way: fenced plantation, crag, water)
SHEEP_COST = {
    GT.MADE: 0.8, GT.PASTURE: 1.0, GT.TUSSOCK: 1.5, GT.HEATHER: 1.25, GT.BOG: 4.0, GT.BRACKEN: 1.9, GT.BOULDER: 2.4,
    GT.CRAG: None, GT.BURN: 3.0, GT.PLANTATION: None, GT.CLEARFELL: 3.5, GT.BROADLEAF: 2.0, GT.SHORE: 1.3,
    GT.WATER: None, GT.RIDE: 1.3,
}
GRAZING = (GT.PASTURE, GT.TUSSOCK, GT.HEATHER, GT.BRACKEN)

# --- Rocky --------------------------------------------------------------------------------------------------
ROCKY_OF = {GT.BOULDER: 0.85, GT.CRAG: 0.95, GT.BURN: 0.55, GT.HEATHER: 0.3, GT.CLEARFELL: 0.25, GT.SHORE: 0.4}
STEEP_ROCKY = (0.25, 0.55)  # grade over which a line goes from no extra stones to fully scoured
KNOLL = (0.8, 2.5)          # m a point stands over the ground round it (40 m) from which, to which, its rock shows
ROCKY_TYPE = 0.5            # from here the type is "rocky path"

# --- Burns ---------------------------------------------------------------------------------------------------
STONES_FROM = 1.2           # m of water a path crosses on stepping stones (narrower: it just fords)
BRIDGE_DEPTH = 0.45         # a path over deeper water (or wider than BRIDGE_WIDTH) gets a footbridge
BRIDGE_WIDTH = 5.0
MANNING = 0.07              # a shallow, stony hill burn's roughness, for its current
JUMP_GAP = (2.5, 14.0)      # m from bank top to bank top a built jump spans
BANK_TOP = 0.7              # m over the water a bank top stands (or where the ground stops climbing)
FACE_LEAST = 12.0           # degrees: a lip flatter than this is no jump (a bank falling to the water)
JUMP_BANK = 0.35            # m the take-off bank stands over the water at least
JUMP_SHARE = 0.34           # of the crossings that could have one, about this many get one
JUMP_APART = 120.0          # m between built jumps
LIP_LEN = 5.0               # m of ramp up to a built lip
LIP_HALF = 1.6              # m either side of the line at full height, easing to nothing by LIP_HALF + LIP_EASE
LIP_EASE = 1.6
LIP_POW = 1.7               # the ramp's curve (steepening to the lip)
NATURAL_DROP = 1.4          # m a line falls within 6 m after a level run: a natural jump
NATURAL_APART = 120.0
G = 9.81


# =============================================================================================================
# The frame

def to_sim(est, e, n):
    o = est.meta["origin"]
    return e - o["e"], o["n"] - n


def resample(line, step=2.0):
    line = np.asarray(line, np.float64)
    if len(line) < 2:
        return line
    d = np.r_[0, np.cumsum(np.hypot(*(line[1:] - line[:-1]).T))]
    if d[-1] < step:
        return line[[0, -1]]
    t = np.linspace(0, d[-1], max(2, int(round(d[-1] / step)) + 1))
    return np.stack([np.interp(t, d, line[:, 0]), np.interp(t, d, line[:, 1])], 1)


def inside(est, line, margin=6.0):
    x0, z0 = est.x0 + margin, est.z0 + margin
    x1, z1 = est.x0 + (est.nx - 1) * est.cell - margin, est.z0 + (est.nz - 1) * est.cell - margin
    return (line[:, 0] > x0) & (line[:, 0] < x1) & (line[:, 1] > z0) & (line[:, 1] < z1)


def runs(mask):
    idx = np.flatnonzero(mask)
    if not len(idx):
        return []
    return np.split(idx, np.flatnonzero(np.diff(idx) > 1) + 1)


# =============================================================================================================
# OpenStreetMap's paths

def osm_trails(est, osm):
    out = []
    if not osm:
        return out
    for w in osm.get("ways", []):
        t = w["tags"]
        kind = t.get("highway")
        if kind not in OSM_KINDS or t.get("footway") in ("sidewalk", "crossing") or t.get("area") == "yes":
            continue
        if t.get("access") in ("private", "no") and kind != "path":
            continue
        line = resample([to_sim(est, *p) for p in w["pts"]], 2.0)
        if len(line) < 2:
            continue
        for r in runs(inside(est, line)):
            if len(r) < 5:
                continue
            width = OSM_KINDS[kind]
            try:
                width = float(str(t.get("width", "")).rstrip(" m")) or width
            except ValueError:
                pass
            rocky = max(SAC.get(t.get("sac_scale"), 0.0), SURFACE.get(t.get("surface"), 0.0), SMOOTH.get(t.get("smoothness"), 0.0))
            if kind == "steps":
                rocky = max(rocky, 0.6)
            out.append({"kind": kind, "source": "osm", "osm": w["id"], "name": t.get("name", ""), "width": round(min(max(width, 0.5), 3.0), 2),
                        "line": line[r], "rocky_tag": rocky, "bridge": t.get("bridge") not in (None, "no"),
                        "visibility": t.get("trail_visibility", "")})
    return out


# =============================================================================================================
# Sheep trails

def route_grid(est, Tmap):
    """The 4 m routing grid: heights, the cost per metre of each cell (inf: no way)."""
    r = ROUTE
    Hs = est.H[::r, ::r].astype(np.float32)
    Ts = Tmap[::r, ::r]
    c = np.full(Ts.shape, np.inf, np.float32)
    for t, v in SHEEP_COST.items():
        if v is not None:
            c[Ts == t] = v
    c[Hs < est.sea + 0.2] = np.inf
    # (A little unevenness in the going, tens of metres across, so a route over even ground wanders as a flock's does
    # instead of ruling a straight line: the ground's own small differences that a 4 m grid cannot see.)
    X, Z = np.meshgrid(est.x0 + est.cell * r * np.arange(Ts.shape[1]), est.z0 + est.cell * r * np.arange(Ts.shape[0]))
    c *= (0.7 + 0.6 * FL.Noise(31).fbm(X, Z, 45.0, 907)).astype(np.float32)
    return Hs, Ts, c


DIRS = [(-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (-1, 1), (1, -1), (1, 1)]


def _shift(a, dj, di, fill):
    """b[j, i] = a[j + dj, i + di] (fill outside)."""
    b = np.full_like(a, fill)
    nz, nx = a.shape
    js, je = max(0, -dj), nz - max(0, dj)
    is_, ie = max(0, -di), nx - max(0, di)
    b[js:je, is_:ie] = a[js + dj:je + dj, is_ + di:ie + di]
    return b


def step_costs(Hs, c, cell):
    """For each of the 8 directions, the cost of the step INTO each cell FROM its neighbour (j + dj, i + di)."""
    out = []
    for dj, di in DIRS:
        L = cell * math.hypot(dj, di)
        hn = _shift(Hs, dj, di, np.nan)
        cn = _shift(c, dj, di, np.inf)
        g = np.abs(Hs - hn) / L
        k = L * 0.5 * (c + cn) * (1 + (g / GRADE) ** 2)
        k = np.where((g > GRADE_MOST) | ~np.isfinite(k), np.inf, k).astype(np.float32)
        out.append(k)
    return out


def propagate(steps, sources, shape, most=COST_MOST, log=None):
    """Every anchor's cheapest routes at once: each cell's cost from its nearest anchor (by route), which anchor, and
    the direction it came from (-1 at an anchor). Jacobi sweeps until nothing changes."""
    dist = np.full(shape, np.inf, np.float32)
    lab = np.full(shape, -1, np.int32)
    pred = np.full(shape, -1, np.int8)
    for k, (j, i) in enumerate(sources):
        dist[j, i] = 0
        lab[j, i] = k
    it = 0
    while True:
        it += 1
        changed = False
        for d, (dj, di) in enumerate(DIRS):
            cand = _shift(dist, dj, di, np.inf) + steps[d]
            better = cand < dist - 1e-4
            better &= cand <= most
            if better.any():
                changed = True
                dist[better] = cand[better]
                lab[better] = _shift(lab, dj, di, -1)[better]
                pred[better] = d
        if not changed or it > 3000:
            break
    if log:
        log("  routed from %d anchors in %d sweeps" % (len(sources), it))
    return dist, lab, pred


def meetings(dist, lab, steps):
    """Where two anchors' ground meets: per pair of anchors, the cheapest route between them (its cost, and the two
    cells either side of where it crosses over)."""
    best = {}
    for d in range(0, 8, 2):   # (one of each opposite pair)
        dj, di = DIRS[d]
        ln = _shift(lab, dj, di, -1)
        dn = _shift(dist, dj, di, np.inf)
        tot = dist + dn + steps[d]
        m = (lab >= 0) & (ln >= 0) & (lab != ln) & np.isfinite(tot)
        js, is_ = np.nonzero(m)
        if not len(js):
            continue
        a, b, t = lab[js, is_], ln[js, is_], tot[js, is_]
        lo, hi = np.minimum(a, b), np.maximum(a, b)
        key = lo.astype(np.int64) * 1000003 + hi
        order = np.lexsort((t, key))
        key, t, js, is_ = key[order], t[order], js[order], is_[order]
        first = np.r_[True, key[1:] != key[:-1]]
        for kk, tt, j, i in zip(key[first].tolist(), t[first].tolist(), js[first].tolist(), is_[first].tolist()):
            if kk not in best or tt < best[kk][0]:
                best[kk] = (tt, (j, i), (j + dj, i + di))
    return {(k // 1000003, k % 1000003): v for k, v in best.items()}


def web(pairs):
    """The relative neighbourhood graph of the routes: a pair is joined unless some third anchor is nearer (by route)
    to both of them than they are to each other."""
    nb = {}
    for (a, b), (t, _, _) in pairs.items():
        nb.setdefault(a, {})[b] = t
        nb.setdefault(b, {})[a] = t
    keep = []
    for (a, b), v in pairs.items():
        t = v[0]
        common = set(nb[a]) & set(nb[b])
        if any(max(nb[a][c], nb[b][c]) < t for c in common):
            continue
        keep.append((a, b))
    return sorted(keep)


def trace(pred, cell):
    out = [cell]
    j, i = cell
    for _ in range(100000):
        d = int(pred[j, i])
        if d < 0:
            break
        dj, di = DIRS[d]
        j, i = j + dj, i + di
        out.append((j, i))
    return out


def anchors(est, Tmap, F, osm, Hs, Ts, c, noise):
    """Where the flock goes, on the routing grid: [(j, i, what)]."""
    r, cell = ROUTE, est.cell * ROUTE
    nz, nx = Ts.shape
    xs = est.x0 + cell * np.arange(nx)
    zs = est.z0 + cell * np.arange(nz)
    ok = np.isfinite(c)
    picked = []

    def to_cell(x, z):
        i = int(round((x - est.x0) / cell)); j = int(round((z - est.z0) / cell))
        if 0 <= j < nz and 0 <= i < nx:
            return j, i
        return None

    def near_ok(jj, ii, reach=4):
        best = None
        for dj in range(-reach, reach + 1):
            for di in range(-reach, reach + 1):
                j, i = jj + dj, ii + di
                if 0 <= j < nz and 0 <= i < nx and ok[j, i] and Ts[j, i] != GT.BURN:
                    d = dj * dj + di * di
                    if best is None or d < best[0]:
                        best = (d, j, i)
        return None if best is None else best[1:]

    def spaced(cands, apart, what):
        # (Greedy, best first, at least `apart` from every anchor already picked: picks are taken in order.)
        P = np.array([(p[0], p[1]) for p in picked], np.float64).reshape(-1, 2)
        for sc, j, i in sorted(cands):
            x, z = xs[i], zs[j]
            if len(P) and np.min(np.hypot(P[:, 0] - x, P[:, 1] - z)) < apart:
                continue
            picked.append((x, z, j, i, what))
            P = np.vstack([P, [x, z]])

    # Water: along every burn, the easiest place to come down to it every WATER_APART m.
    slope = F["slope"][::r, ::r]
    for s in est.features.get("streams", []):
        L = np.asarray(s["line"], np.float64)
        if len(L) < 2:
            continue
        cands = []
        for k in range(0, len(L)):
            cc = to_cell(L[k, 0], L[k, 1])
            if cc is None:
                continue
            q = near_ok(cc[0], cc[1], 3)
            if q is None or Ts[q] in (GT.PLANTATION,):
                continue
            cands.append((float(slope[q]) + 0.3 * float(noise(L[k, 0], L[k, 1], 40.0, 901)), q[0], q[1]))
        spaced(cands, WATER_APART, "water")
    # Shelter: the sites (fanks, ruins, the shieling) and the mapped gates first; then hollows out of the wind and
    # the edges of woods.
    sites = est.features.get("sites", {})
    for st in (sites.values() if isinstance(sites, dict) else sites):
        cc = to_cell(st["x"], st["z"])
        q = near_ok(*cc, 6) if cc else None
        if q:
            spaced([(0.0, q[0], q[1])], 60.0, "site")
    for nd in (osm or {}).get("nodes", []):
        if nd["tags"].get("barrier") in ("gate", "kissing_gate", "stile", "lift_gate"):
            x, z = to_sim(est, *nd["pt"])
            cc = to_cell(x, z)
            q = near_ok(*cc, 2) if cc else None
            if q:
                spaced([(0.0, q[0], q[1])], 80.0, "gate")
    e200 = F["exp200"][::r, ::r] if "exp200" in F else (est.H - FL.box_mean(est.H, 100))[::r, ::r]
    wood = np.isin(Ts, (GT.PLANTATION, GT.BROADLEAF))
    wood_edge = FL.dilate(wood, 2) & ~wood & ok
    graze = np.isin(Ts, GRAZING) & ok
    hollow = graze & (e200 < -6) & (slope < 0.25)
    J, I = np.nonzero(hollow | wood_edge)
    sel = np.flatnonzero((J % 5 == 0) & (I % 5 == 0))
    spaced([(float(e200[J[k], I[k]]) * 0.05 + float(noise(xs[I[k]], zs[J[k]], 60.0, 902)), J[k], I[k]) for k in sel],
           SHELTER_APART, "shelter")
    # Tracks: where the trails meet them.
    for w in est.features.get("ways", []):
        L = resample(w["line"], 30.0)
        cands = []
        for k in range(len(L)):
            cc = to_cell(L[k, 0], L[k, 1])
            q = near_ok(*cc, 3) if cc else None
            if q:
                cands.append((float(noise(L[k, 0], L[k, 1], 90.0, 903)), q[0], q[1]))
        spaced(cands, TRACK_APART, "track")
    # Grazing: spread over the open hill, the ridges and knolls a little before the slopes.
    e40 = F["exp40"][::r, ::r]
    J, I = np.nonzero(graze)
    sel = np.flatnonzero((J % 4 == 0) & (I % 4 == 0))
    spaced([(-0.08 * float(np.clip(e40[J[k], I[k]], -3, 5)) + float(noise(xs[I[k]], zs[J[k]], 70.0, 904)), J[k], I[k]) for k in sel],
           GRAZE_APART, "graze")
    return picked


def sheep_trails(est, Tmap, F, osm, noise, log):
    t0 = time.time()
    Hs, Ts, c = route_grid(est, Tmap)
    cell = est.cell * ROUTE
    A = anchors(est, Tmap, F, osm, Hs, Ts, c, noise)
    whats = {}
    for a in A:
        whats[a[4]] = whats.get(a[4], 0) + 1
    log("  %d anchors %s (%.0f s)" % (len(A), whats, time.time() - t0))
    steps = step_costs(Hs, c, cell)
    dist, lab, pred = propagate(steps, [(a[2], a[3]) for a in A], Hs.shape, log=log)
    pairs = meetings(dist, lab, steps)
    edges = web(pairs)
    log("  %d meetings, %d joined (%.0f s)" % (len(pairs), len(edges), time.time() - t0))
    # Trace each joined pair's route, cheapest first (they claim their ground first), cutting where a route runs
    # on ground an earlier one already took.
    used = np.zeros(Hs.shape, bool)
    made = Ts == GT.MADE
    out = []
    for a, b in sorted(edges, key=lambda e: pairs[e][0]):
        t, ca, cb = pairs[(a, b)]
        path = trace(pred, ca)[::-1] + trace(pred, cb)
        P = np.array(path)
        free = ~used[P[:, 0], P[:, 1]] & ~made[P[:, 0], P[:, 1]]
        for rr in runs(free):
            # (One cell of overlap each end, so a piece joins what it meets.)
            lo, hi = max(0, rr[0] - 1), min(len(P), rr[-1] + 2)
            seg = P[lo:hi]
            if len(seg) * cell < SHEEP_MIN:
                continue
            used[seg[:, 0], seg[:, 1]] = True
            xs = est.x0 + seg[:, 1] * cell
            zs = est.z0 + seg[:, 0] * cell
            out.append(np.stack([xs, zs], 1))
        used[P[:, 0], P[:, 1]] |= ~made[P[:, 0], P[:, 1]]
    # Smooth (Chaikin twice), 2 m points, and a little wander across the line.
    lines = []
    for k, L in enumerate(out):
        for _ in range(2):
            if len(L) < 3:
                break
            q = 0.75 * L[:-1] + 0.25 * L[1:]
            r = 0.25 * L[:-1] + 0.75 * L[1:]
            L = np.vstack([L[:1], np.stack([q, r], 1).reshape(-1, 2), L[-1:]])
        L = resample(L, 2.0)
        if len(L) >= 4:
            d = np.gradient(L, axis=0)
            d /= np.maximum(np.hypot(d[:, 0], d[:, 1]), 1e-9)[:, None]
            nrm = np.stack([-d[:, 1], d[:, 0]], 1)
            wob = (noise(L[:, 0], L[:, 1], 16.0, 905) - 0.5) * 1.6
            wob[0] = wob[-1] = 0
            L = L + nrm * wob[:, None]
        lines.append(L)
    widths = 0.35 + 0.25 * noise(np.array([L[0, 0] for L in lines]), np.array([L[0, 1] for L in lines]), 300.0, 906) if lines else []
    res = [{"kind": "sheep", "source": "rule", "name": "", "width": round(float(w), 2), "line": L, "rocky_tag": 0.0,
            "bridge": False, "visibility": ""} for L, w in zip(lines, widths)]
    log("  %d sheep trails, %.0f km (%.0f s)" % (len(res), sum(np.hypot(*np.diff(L, axis=0).T).sum() for L in lines) / 1000, time.time() - t0))
    return res


# =============================================================================================================
# What each line is like

def drop_overlaps(est, trails):
    """A sheep trail that runs along a mapped path is the path: cut it there."""
    mapped = [t["line"] for t in trails if t["source"] == "osm"]
    if not mapped:
        return trails
    near = FL.dilate(FL.rasterise_lines(est, mapped), 2)
    out = []
    for t in trails:
        if t["source"] == "osm":
            out.append(t)
            continue
        j, i = est.point(t["line"][:, 0], t["line"][:, 1])
        for rr in runs(~near[j, i]):
            lo, hi = max(0, rr[0] - 2), min(len(t["line"]), rr[-1] + 3)
            if (hi - lo) * 2.0 >= SHEEP_MIN:
                u = dict(t)
                u["line"] = t["line"][lo:hi]
                out.append(u)
    return out


def rocky_along(est, Tmap, F, t):
    L = t["line"]
    j, i = est.point(L[:, 0], L[:, 1])
    ty = Tmap[j, i]
    base = np.zeros(len(L))
    for k, v in ROCKY_OF.items():
        base[ty == k] = v
    # (The rock shows through on the knolls and shoulders of the open hill: thin soil, the trail worn to its stones.)
    proud = np.clip((F["exp40"][j, i] - KNOLL[0]) / (KNOLL[1] - KNOLL[0]), 0, 1)
    base = np.maximum(base, np.where(np.isin(ty, (GT.HEATHER, GT.TUSSOCK, GT.BRACKEN, GT.PASTURE)), 0.8 * proud, 0))
    y = est.height(L[:, 0], L[:, 1])
    seg = np.maximum(np.hypot(*np.diff(L, axis=0).T), 1e-6)
    grade = np.abs(np.diff(y)) / seg
    grade = np.r_[grade[:1], 0.5 * (grade[1:] + grade[:-1]), grade[-1:]] if len(grade) > 1 else np.r_[grade, grade]
    steep = np.clip((grade - STEEP_ROCKY[0]) / (STEEP_ROCKY[1] - STEEP_ROCKY[0]), 0, 1)
    r = np.maximum(base, steep * 0.9)
    r = np.maximum(r, t["rocky_tag"])
    # (Over 10 m: a stony stretch, not single stones.)
    k = 5
    if len(r) > k:
        r = np.convolve(np.pad(r, k // 2, mode="edge"), np.ones(k) / k, mode="valid")[: len(L)]
    return np.clip(r, 0, 1), y, grade


def stamp(est, Tmap, data):
    """The trails into the type map: 15 path, 16 rocky path, on the natural ground (the ways, water and burns keep
    their own)."""
    if not data or not data.get("trails"):
        return Tmap
    keep = np.isin(Tmap, (GT.MADE, GT.WATER, GT.BURN))
    path = np.zeros(Tmap.shape, bool)
    rocky = np.zeros(Tmap.shape, bool)
    for t in data["trails"]:
        L = np.asarray(t["line"], np.float64)
        R = np.asarray(t["rocky"], np.float64)
        if len(L) < 2:
            continue
        for a in range(len(L) - 1):
            n = max(1, int(math.ceil(math.hypot(*(L[a + 1] - L[a])))))
            s = np.linspace(0, 1, n + 1)
            p = L[a][None] + (L[a + 1] - L[a])[None] * s[:, None]
            jj, ii = est.point(p[:, 0], p[:, 1])
            path[jj, ii] = True
            if max(R[a], R[a + 1]) >= ROCKY_TYPE:
                rocky[jj, ii] = True
    out = Tmap.copy()
    out[path & ~keep] = GT.PATH
    out[rocky & ~keep] = GT.ROCKY_PATH
    return out


# =============================================================================================================
# Burns

class Streams:
    def __init__(self, est):
        self.items = []
        segs = []
        for k, s in enumerate(est.features.get("streams", [])):
            L = np.asarray(s["line"], np.float64)
            if len(L) < 2:
                continue
            W = np.asarray(s.get("water", [0] * len(L)), np.float64)
            B = np.asarray(s.get("bed", [0] * len(L)), np.float64)
            d = np.r_[0, np.cumsum(np.hypot(*np.diff(L, axis=0).T))]
            self.items.append({"line": L, "water": W, "bed": B, "width": float(s.get("width", 2.0)), "kind": s.get("kind", "stream"), "d": d})
            for a in range(len(L) - 1):
                segs.append((len(self.items) - 1, a))
        self.grid = {}
        for si, a in segs:
            L = self.items[si]["line"]
            for p in (L[a], L[a + 1]):
                self.grid.setdefault((int(p[0] // 25), int(p[1] // 25)), set()).add((si, a))

    def crossings(self, L):
        """Where the polyline L crosses a burn: [(k along L, t, stream, segment, u)]."""
        out = []
        for k in range(len(L) - 1):
            p, q = L[k], L[k + 1]
            cells = {(int(p[0] // 25) + dx, int(p[1] // 25) + dz) for dx in (-1, 0, 1) for dz in (-1, 0, 1)}
            cand = set()
            for cc in cells:
                cand |= self.grid.get(cc, set())
            for si, a in cand:
                S = self.items[si]["line"]
                hit = seg_hit(p, q, S[a], S[a + 1])
                if hit:
                    out.append((k, hit[0], si, a, hit[1]))
        out.sort()
        # (One crossing per burn per 6 m of trail.)
        res = []
        for h in out:
            if res and res[-1][2] == h[2] and (h[0] + h[1]) - (res[-1][0] + res[-1][1]) < 3:
                continue
            res.append(h)
        return res

    def at(self, si, a, u):
        s = self.items[si]
        W = s["water"][a] + u * (s["water"][a + 1] - s["water"][a])
        B = s["bed"][a] + u * (s["bed"][a + 1] - s["bed"][a])
        d0 = s["d"][a] + u * (s["d"][a + 1] - s["d"][a])
        # The water's fall over 40 m round the crossing.
        lo = np.searchsorted(s["d"], d0 - 20); hi = min(len(s["d"]) - 1, np.searchsorted(s["d"], d0 + 20))
        span = max(s["d"][hi] - s["d"][lo], 1.0)
        fall = max(0.0, abs(s["water"][lo] - s["water"][hi]) / span)
        tan = s["line"][a + 1] - s["line"][a]
        return W, B, s["width"], fall, tan / max(np.hypot(*tan), 1e-9), s["kind"]


def seg_hit(p, q, a, b):
    r, s = q - p, b - a
    den = r[0] * s[1] - r[1] * s[0]
    if abs(den) < 1e-9:
        return None
    w = a - p
    t = (w[0] * s[1] - w[1] * s[0]) / den
    u = (w[0] * r[1] - w[1] * r[0]) / den
    if 0 <= t <= 1 and 0 <= u <= 1:
        return t, u
    return None


def yaw_of(dx, dz):
    return math.atan2(dx, -dz)


def lip_lift(est, jp, i0, i1, j0, j1):
    """A built lip's raise of the ground (m) over grid points [j0:j1, i0:i1]: a ramp LIP_LEN m long rising to `h` at
    the lip, dropping to nothing over the metre past it (the bank's face), full across LIP_HALF m and eased out over
    LIP_EASE. Only a function of the lip's own numbers, so a rerun takes exactly the same off."""
    X, Z = np.meshgrid(est.x0 + est.cell * np.arange(i0, i1), est.z0 + est.cell * np.arange(j0, j1))
    dx, dz = jp["dir"]
    s = (X - jp["x"]) * dx + (Z - jp["z"]) * dz           # along, + toward the burn, 0 at the lip
    n = np.abs(-(X - jp["x"]) * dz + (Z - jp["z"]) * dx)  # across
    along = np.where(s <= 0, np.clip((s + jp["len"]) / jp["len"], 0, 1) ** LIP_POW, np.clip(1 - s / 1.0, 0, 1))
    across = 1 - FL.smoothstep(LIP_HALF, LIP_HALF + LIP_EASE, n)
    return jp["h"] * along * across


def lift_window(est, jp):
    R = jp["len"] + LIP_HALF + LIP_EASE + 2
    i0 = max(0, int((jp["x"] - R - est.x0) / est.cell)); i1 = min(est.nx, int((jp["x"] + R - est.x0) / est.cell) + 2)
    j0 = max(0, int((jp["z"] - R - est.z0) / est.cell)); j1 = min(est.nz, int((jp["z"] + R - est.z0) / est.cell) + 2)
    return i0, i1, j0, j1


def lift_quanta(est, lifts):
    """The lips' raise in the ground's own height steps ([j, i] int32), and the box it covers."""
    Q = np.zeros((est.nz, est.nx), np.int32)
    for jp in lifts:
        i0, i1, j0, j1 = lift_window(est, jp)
        q = np.round(lip_lift(est, jp, i0, i1, j0, j1) / est.quantum).astype(np.int32)
        Q[j0:j1, i0:i1] = np.maximum(Q[j0:j1, i0:i1], q)
    return Q


def bank_profile(est, p, d, water):
    """Along the trail through a crossing at p (heading d): the bank tops either side, as (s, y) with s m along d
    (negative: behind). A bank top is where the ground first stands BANK_TOP m over the water, or stops climbing."""
    out = []
    for sgn in (-1, 1):
        s = np.arange(0.5, 15.01, 0.5) * sgn
        q = p[None] + d[None] * s[:, None]
        y = est.height(q[:, 0], q[:, 1])
        k = None
        for m in range(2, len(s)):
            if y[m] - water >= BANK_TOP or (y[m] - y[m - 2] < 0.05 and y[m] - water > 0.25):
                k = m
                break
        if k is None:
            return None
        out.append((float(s[k]), float(y[k])))
    return out[0], out[1]


def take_off(gap, lip_face, drop):
    """Speed (m/s) a bike leaving a lip at `lip_face` (rad) lands `gap` m on, `drop` m lower (negative: higher)."""
    th = max(lip_face, 0.05)
    den = 2 * math.cos(th) ** 2 * (gap * math.tan(th) + drop)
    if den <= 1e-6:
        return None
    return math.sqrt(G * gap * gap / den)


def crossings_and_jumps(est, Tmap, trails, noise, log):
    S = Streams(est)
    cross, jumps, lifts = [], [], []
    for ti, t in enumerate(trails):
        L = t["line"]
        for k, u, si, a, su in S.crossings(L):
            p = L[k] + u * (L[k + 1] - L[k])
            W, B, width, fall, tan, skind = S.at(si, a, su)
            depth = max(0.0, W - B)
            rr = max(depth, 0.05)
            current = float(np.clip((1 / MANNING) * rr ** (2 / 3) * math.sqrt(max(fall, 1e-5)), 0.05, 3.0))
            bed = "stones" if fall > 0.03 else ("gravel" if fall > 0.008 else "mud")
            d = L[k + 1] - L[k]
            d = d / max(np.hypot(*d), 1e-9)
            if t["source"] == "osm" and (t["bridge"] or depth > BRIDGE_DEPTH or width > BRIDGE_WIDTH):
                kind = "footbridge"
            elif t["source"] == "osm" and width >= STONES_FROM:
                kind = "stones"
            else:
                kind = "ford"
            cr = {"x": round(float(p[0]), 2), "z": round(float(p[1]), 2), "trail": ti, "kind": kind, "depth": round(depth, 2),
                  "width": round(width, 2), "bed": bed, "current": round(current, 2), "yaw": round(yaw_of(*d), 4),
                  "water": round(float(W), 2), "jump": -1}
            # The gap the burn makes along the trail: from bank top to bank top (where the ground stands BANK_TOP m over
            # the water, or stops falling toward it), 15 m either way at most.
            prof = bank_profile(est, p, d, W)
            if prof is None:
                cross.append(cr)
                continue
            (sa, ya), (sb, yb) = prof
            cr["gap"] = round(sb - sa, 2)
            # A built jump: a narrow burn with a level-ish bank to leave from.
            gap = sb - sa
            if kind != "footbridge" and JUMP_GAP[0] <= gap <= JUMP_GAP[1] and noise(p[0], p[1], 9.0, 910) < JUMP_SHARE + 0.16 \
                    and all(math.hypot(p[0] - q["x"], p[1] - q["z"]) >= JUMP_APART for q in jumps if q["built"]):
                # (Leave from the higher bank, toward the lower: a drop is a kinder landing.)
                if yb > ya:
                    s0, y0, s1, dd = sb, yb, sa, -d
                else:
                    s0, y0, s1, dd = sa, ya, sb, d
                lip = p + d * s0
                land = p + d * s1 + dd * 2.5
                behind = float(est.height(*(lip - dd * LIP_LEN)))
                rise = (y0 - behind) / LIP_LEN      # + when the approach climbs toward the lip
                h = float(np.clip(0.5 + 0.07 * gap, 0.7, 1.4))
                face = math.atan(h * LIP_POW / LIP_LEN + rise)
                drop = (y0 + h) - float(est.height(*land))
                v = take_off(abs(s1 - s0) + 2.5, face, drop)
                if y0 - W >= JUMP_BANK and math.degrees(face) >= FACE_LEAST and v is not None and v < 17:
                    jp = {"x": round(float(lip[0]), 2), "z": round(float(lip[1]), 2), "dir": [round(float(dd[0]), 5), round(float(dd[1]), 5)],
                          "len": LIP_LEN, "h": round(h, 2)}
                    lifts.append(jp)
                    cr["jump"] = len(jumps)
                    jumps.append({"kind": "burn", "built": True, "x": jp["x"], "z": jp["z"], "yaw": round(yaw_of(*dd), 4),
                                  "lip": round(h, 2), "face": round(math.degrees(face), 1), "gap": round(abs(s1 - s0), 2),
                                  "land": [round(float(land[0]), 2), round(float(land[1]), 2)],
                                  "speed": round(v * 1.15, 1), "trail": ti, "crossing": len(cross)})
            cross.append(cr)
    log("  %d burn crossings (%s), %d built jumps" % (len(cross), {k: sum(c["kind"] == k for c in cross) for k in ("ford", "stones", "footbridge")}, len(jumps)))
    return cross, jumps, lifts


def natural_jumps(est, Tmap, trails, jumps, cross):
    """Drops along the lines after a level run: a bank, a peat hag, a rock step, a quarry's lip. Marked, not built."""
    out = []
    P = [(q["x"], q["z"]) for q in jumps]
    C = [(c["x"], c["z"]) for c in cross]
    for ti, t in enumerate(trails):
        L, y = t["line"], t["y"]
        n = len(L)
        for k in range(3, n - 4):
            for sgn in (1, -1):
                a, b = (k - 3, k + 3) if sgn > 0 else (k + 3, k - 3)
                before = y[a] - y[k]            # + falling toward the lip
                drop = y[k] - y[b]
                if drop < NATURAL_DROP or abs(before) > 0.45:
                    continue
                x, z = L[k]
                if any(math.hypot(x - px, z - pz) < NATURAL_APART for px, pz in P):
                    continue
                if any(math.hypot(x - px, z - pz) < 12.0 for px, pz in C):
                    continue   # (a burn's own bank: that is the crossing)
                j, i = est.point(x, z)
                ty = Tmap[j, i]
                K = est.K[j, i]
                kind = "hag" if ty == GT.BOG else ("rockstep" if ty in (GT.BOULDER, GT.CRAG, GT.ROCKY_PATH) else
                                                    ("quarry" if K == FL.ROCK else "bank"))
                d = (L[min(n - 1, k + 1)] - L[max(0, k - 1)]) * sgn
                d = d / max(np.hypot(*d), 1e-9)
                face = math.degrees(math.atan2(y[k] - y[k - sgn], 2.0)) if 0 <= k - sgn < n else 0.0
                out.append({"kind": kind, "built": False, "x": round(float(x), 2), "z": round(float(z), 2), "yaw": round(yaw_of(*d), 4),
                            "lip": round(float(drop), 2), "face": round(face, 1), "gap": 6.0,
                            "land": [round(float(L[b][0]), 2), round(float(L[b][1]), 2)], "speed": None, "trail": ti})
                P.append((x, z))
    return out


# =============================================================================================================
# The ground's heights

def apply_lifts(est, old, new, log):
    """Undo the last run's lips and build this run's, in the Ground chunks themselves (and est.H)."""
    import build_ground as BG
    if not old and not new:
        return
    Qo, Qn = lift_quanta(est, old), lift_quanta(est, new)
    # (est.H had the last run's lips taken off when it was read: undo_lifts_in_memory.)
    est.H = (est.H + Qn.astype(np.float32) * est.quantum).astype(np.float32)
    dq = Qn - Qo
    if not dq.any():
        return
    ch = est.chunk_cells
    js, is_ = np.nonzero(dq)
    touched = set()
    for cj in range(est.meta["chunksZ"]):
        for ci in range(est.meta["chunksX"]):
            m = (js >= cj * ch) & (js <= cj * ch + ch) & (is_ >= ci * ch) & (is_ <= ci * ch + ch)
            if m.any():
                touched.add((ci, cj))
    for ci, cj in sorted(touched):
        path = os.path.join(est.folder, "Ground", "g_%d_%d.bin" % (ci, cj))
        h, s, k = FL.unpack_chunk(open(path, "rb").read())
        blk = dq[cj * ch:cj * ch + h.shape[0], ci * ch:ci * ch + h.shape[1]]
        h2 = h.astype(np.int64) + blk
        assert h2.min() >= 0 and h2.max() < 65536
        open(path, "wb").write(BG.pack_chunk(h2.astype(np.uint16), s, k))
    log("  burn jumps: the ground raised in %d chunks (%d lips, %d undone)" % (len(touched), len(new), len(old)))


def undo_lifts_in_memory(est, old):
    if old:
        est.H = (est.H - lift_quanta(est, old).astype(np.float32) * est.quantum).astype(np.float32)


# =============================================================================================================

def build(est, Tmap, F, osm, log=print, seed=29):
    noise = FL.Noise(seed)
    trails = osm_trails(est, osm)
    n_osm = len(trails)
    log("  %d paths from OpenStreetMap" % n_osm)
    trails += sheep_trails(est, Tmap, F, osm, noise, log)
    trails = drop_overlaps(est, trails)
    for t in trails:
        t["rocky"], t["y"], t["grade"] = rocky_along(est, Tmap, F, t)
    cross, jumps, lifts = crossings_and_jumps(est, Tmap, trails, noise, log)
    return trails, cross, jumps, lifts


def finish(est, Tmap, trails, cross, jumps, lifts):
    # Heights again over the built lips, and the natural jumps on the final ground.
    for t in trails:
        t["y"] = est.height(t["line"][:, 0], t["line"][:, 1])
    jumps = jumps + natural_jumps(est, Tmap, trails, jumps, cross)
    rnd = lambda a, k=2: [round(float(v), k) for v in a]
    km = lambda f: round(sum(float(np.hypot(*np.diff(t["line"], axis=0).T).sum()) for t in trails if f(t)) / 1000, 2)
    rocky_km = round(sum(float((np.hypot(*np.diff(t["line"], axis=0).T) * (np.asarray(t["rocky"][1:]) >= ROCKY_TYPE)).sum()) for t in trails) / 1000, 2)
    steep_km = round(sum(float((np.hypot(*np.diff(t["line"], axis=0).T) * (np.asarray(t["grade"][1:]) >= 0.3)).sum()) for t in trails) / 1000, 2)
    data = {
        "about": "The map's trails (Tools/map/make_trails.py, Docs/Trails.md): OpenStreetMap's paths and rule-made sheep trails, "
                 "where they cross burns, and jumps. Sim metres (x east, z south), y metres OD, yaw radians (0 north, clockwise), "
                 "width m, rocky 0..1 per point, depth m of water, current m/s, speed m/s, face degrees.",
        "credits": "Paths: (c) OpenStreetMap contributors, ODbL 1.0. Sheep trails: made by rules.",
        "trails": [{"id": k, "kind": t["kind"], "source": t["source"], "name": t["name"], "width": t["width"],
                    "line": [[round(float(p[0]), 2), round(float(p[1]), 2)] for p in t["line"]], "y": rnd(t["y"]), "rocky": rnd(t["rocky"], 1)}
                   for k, t in enumerate(trails)],
        "crossings": cross,
        "jumps": jumps,
        "lifts": lifts,
        "counts": {"trails": len(trails), "osm": sum(t["source"] == "osm" for t in trails), "sheep": sum(t["kind"] == "sheep" for t in trails),
                   "km": km(lambda t: True), "km_osm": km(lambda t: t["source"] == "osm"), "km_sheep": km(lambda t: t["kind"] == "sheep"),
                   "km_rocky": rocky_km, "km_steep": steep_km, "crossings": len(cross),
                   "jumps_built": sum(j["built"] for j in jumps), "jumps_natural": sum(not j["built"] for j in jumps)},
    }
    return data


def picture(path, est, Tmap, data, box=None):
    from PIL import Image, ImageDraw
    pal = np.array([t[2] for t in GT.TYPES], np.float32)
    img = pal[np.minimum(Tmap, len(GT.TYPES) - 1)]
    gz, gx = np.gradient(est.H, est.cell)
    shade = np.clip(0.75 + 0.9 * (-gx * 0.6 + gz * 0.6) / np.sqrt(1 + gx * gx + gz * gz), 0.35, 1.25)
    img = np.clip(img * shade[..., None] * 0.8, 0, 255).astype(np.uint8)
    j0, j1, i0, i1 = box or (0, est.nz, 0, est.nx)
    im = Image.fromarray(img[j0:j1, i0:i1])
    sc = min(1.0, 2500.0 / max(im.size))
    if sc < 1:
        im = im.resize((int(im.size[0] * sc), int(im.size[1] * sc)))
    dr = ImageDraw.Draw(im)
    f = lambda x, z: (((x - est.x0) / est.cell - i0) * sc, ((z - est.z0) / est.cell - j0) * sc)
    for t in data["trails"]:
        col = (20, 20, 20) if t["source"] == "osm" else (250, 250, 235)
        pts = [f(*p) for p in t["line"]]
        dr.line(pts, fill=col, width=max(1, int(3 * sc + 1)) if t["source"] == "osm" else 1)
    for c in data["crossings"]:
        x, y = f(c["x"], c["z"])
        dr.ellipse([x - 2, y - 2, x + 2, y + 2], outline=(0, 120, 255))
    for j in data["jumps"]:
        x, y = f(j["x"], j["z"])
        col = (255, 40, 40) if j["built"] else (255, 160, 0)
        dr.rectangle([x - 3, y - 3, x + 3, y + 3], outline=col)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.save(path)


def read(folder):
    p = os.path.join(folder, "Trails", "trails.json")
    return json.load(open(p)) if os.path.exists(p) else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pack", help="a map pack's folder (default the estate's)")
    ap.add_argument("--osm", help="the OpenStreetMap the map was made from (osm.json); default the estate's")
    ap.add_argument("--canopy-file")
    ap.add_argument("--chm-cache")
    ap.add_argument("--no-preview", action="store_true")
    ap.add_argument("--patch", nargs=2, type=float, metavar=("X", "Z"), help="also a picture of the 1 km round (x, z), sim m")
    a = ap.parse_args()
    t0 = time.time()
    log = lambda s: print(s, flush=True)
    folder = a.pack or FL.ESTATE
    est = FL.Estate(folder)
    old = read(folder)
    old_lifts = (old or {}).get("lifts", [])
    undo_lifts_in_memory(est, old_lifts)
    osm_path = a.osm or (None if a.pack else OSM_ESTATE)
    osm = json.load(open(osm_path)) if osm_path and os.path.exists(osm_path) else None
    if osm is None:
        log("WARNING: no OpenStreetMap (%s): sheep trails only" % osm_path)
    C = GT.load_canopy(est, a.pack, a.canopy_file, a.chm_cache)
    Tmap, F = GT.classify(est, C, trails=False)
    trails, cross, jumps, lifts = build(est, Tmap, F, osm, log)
    apply_lifts(est, old_lifts, lifts, log)
    data = finish(est, Tmap, trails, cross, jumps, lifts)
    os.makedirs(os.path.join(folder, "Trails"), exist_ok=True)
    json.dump(data, open(os.path.join(folder, "Trails", "trails.json"), "w"), separators=(",", ":"))
    Tmap = stamp(est, Tmap, data)
    nbytes = GT.write(est, Tmap, folder)
    log("trails: %s; types %.1f MB (%.0f s)" % (data["counts"], nbytes / 1e6, time.time() - t0))
    if not a.no_preview:
        picture(os.path.join(PREVIEW, "trails.png"), est, Tmap, data)
        if a.patch:
            n = int(500 / est.cell)
            i = int((a.patch[0] - est.x0) / est.cell); j = int((a.patch[1] - est.z0) / est.cell)
            picture(os.path.join(PREVIEW, "trails_patch.png"), est, Tmap, data, (max(0, j - n), j + n, max(0, i - n), i + n))


if __name__ == "__main__":
    main()

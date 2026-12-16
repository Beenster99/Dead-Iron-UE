#!/usr/bin/env python3
"""Build the estate's ground from Scotland's LiDAR and OpenStreetMap: Data/Maps/Estate.

    python3 -I Tools/map/fetch_lidar.py      # once: the survey, about 1.7 GB of tiles, into build/map/lidar
    python3 -I Tools/map/fetch_osm.py        # once: OpenStreetMap, into build/map/osm
    python3 -I Tools/map/build_ground.py     # this: about two minutes

Every number is in Tools/map/estate.json. This is Dead Iron's tools/terrain/build.py grown to the
10 km map (copied and changed with the author's permission): the same grading of tracks into the
hill, the same softness from the lie of the land, plus the sea and lochs, burns and rivers cut in
downhill, fords where tracks cross them, bridges where they are mapped, peat bog on the high flats,
woods and land cover from the map, and level pads for the yard and the shieling.

What it writes (Docs/Map.md has the formats):

    Data/Maps/Estate/estate_ground.json   sizes, frames, the ground classes, credits
    Data/Maps/Estate/Ground/g_<i>_<j>.bin  1 km chunks of the 2 m grid: heights, softness, class
    Data/Maps/Estate/features.json         tracks, roads, burns (with their water), fords, bridges, sites
    build/map/preview/*.png                pictures of it to look at (not committed)

Frames. The sim's (Dead Iron's): metres, x east and z SOUTH of the field's middle, y up. A grid
vertex (i, j) is at x = -5000 + 2 i, z = -5000 + 2 j (row 0 the north edge). Unreal is
(100 x, 100 z, 100 y) cm. Heights are metres above Ordnance Datum (the sea is at about 0).

THE GROUND CONTRACT (Source/DeadIron/Sim/Ground/GroundSurvey.h): the ground drawn and the ground the
trucks read are the same heights on this grid, each cell split from its (+x, -z) corner to its
(-x, +z) corner, linear on each triangle. Needs numpy and Pillow; deterministic.
"""
import argparse, json, math, os, sys, time
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

# Ground classes: what the ground is, for its look (material layer), the trucks' surface (Dead
# Iron's ESurface: 0 grass, 1 gravel, 2 hard, 3 earth) and the weather (under trees or open).
CLASSES = [
    # id, name,        surface, forest
    (0, "grass", 0, 0),        # rough pasture, verges
    (1, "moor", 0, 0),         # heather and mat grass on the open hill
    (2, "peat", 3, 0),         # peat bog: black, soft, pools
    (3, "forest", 3, 1),       # plantation floor: needles, brash
    (4, "wood", 0, 1),         # broadleaf and scrub woodland
    (5, "track", 1, 0),        # forestry and hill tracks: gravel and earth
    (6, "road", 2, 0),         # tarmac
    (7, "yard", 1, 0),         # the yard's hard standing
    (8, "rock", 2, 0),         # quarry floor and faces, crags
    (9, "bed", 1, 0),          # burn bed: stones
    (10, "shore", 1, 0),       # shingle and sand
    (11, "seabed", 3, 0),
    (12, "rush", 0, 0),        # wet ground: rushes
    (13, "mud", 3, 0),         # a track's soft stretch: bare mud
    (14, "bridge", 2, 0),      # under a bridge's deck: the terrain mesh leaves these cells out
    (15, "ruin", 1, 0),        # the shieling's floor: turf over stones
]
C = {c[1]: c[0] for c in CLASSES}


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


def box_mean(a, r):
    p = np.pad(a.astype(np.float64), r, mode="edge")
    c = np.cumsum(np.cumsum(np.pad(p, ((1, 0), (1, 0))), 0), 1)
    w = 2 * r + 1
    return ((c[w:, w:] - c[:-w, w:] - c[w:, :-w] + c[:-w, :-w]) / (w * w)).astype(np.float32)


def resample(pts, step=1.0):
    pts = [tuple(p) for p in pts]
    out, carry = [pts[0]], 0.0
    for a, b in zip(pts, pts[1:]):
        L = math.dist(a, b)
        if L < 1e-9:
            continue
        d = step - carry
        while d <= L:
            out.append((a[0] + (b[0] - a[0]) * d / L, a[1] + (b[1] - a[1]) * d / L))
            d += step
        carry = L - (d - step)
    return np.array(out)


class Field:
    def __init__(s, req):
        F = req["field"]
        s.e0, s.e1, s.n0, s.n1, s.cell = F["e0"], F["e1"], F["n0"], F["n1"], float(F["cell"])
        s.sx, s.sz = s.e1 - s.e0, s.n1 - s.n0
        s.ec, s.nc = (s.e0 + s.e1) / 2, (s.n0 + s.n1) / 2
        s.nx, s.nz = int(round(s.sx / s.cell)) + 1, int(round(s.sz / s.cell)) + 1
        s.gx = np.arange(s.nx) * s.cell - s.sx / 2
        s.gz = np.arange(s.nz) * s.cell - s.sz / 2

    def game(s, e, n):
        return (e - s.ec, s.nc - n)

    def ij(s, x, z):
        return (x + s.sx / 2) / s.cell, (z + s.sz / 2) / s.cell


def height_at(H, f, x, z):
    """Heights read exactly as the contract draws them: Dead Iron's split, linear on each triangle."""
    fi, fj = f.ij(np.asarray(x, float), np.asarray(z, float))
    fi = np.clip(fi, 0, f.nx - 1.000001)
    fj = np.clip(fj, 0, f.nz - 1.000001)
    i, j = np.floor(fi).astype(int), np.floor(fj).astype(int)
    u, v = fi - i, fj - j
    h00, h10, h01, h11 = H[j, i], H[j, i + 1], H[j + 1, i], H[j + 1, i + 1]
    lo = u + v <= 1
    return np.where(lo, h00 + u * (h10 - h00) + v * (h01 - h00), h11 + (1 - u) * (h01 - h11) + (1 - v) * (h10 - h11))


def near_line(f, line, reach):
    """The grid points within `reach` of a line (points about a metre apart): window slices, distance, index along."""
    lo = np.floor((line.min(0) - reach + [f.sx / 2, f.sz / 2]) / f.cell).astype(int)
    hi = np.ceil((line.max(0) + reach + [f.sx / 2, f.sz / 2]) / f.cell).astype(int) + 1
    cs = slice(max(0, lo[0]), min(f.nx, hi[0]))
    rs = slice(max(0, lo[1]), min(f.nz, hi[1]))
    if cs.stop <= cs.start or rs.stop <= rs.start:
        return rs, cs, np.full((0, 0), 1e9), np.zeros((0, 0), int)
    X, Z = np.meshgrid(f.gx[cs], f.gz[rs])
    best = np.full(X.shape, 1e18)
    arg = np.zeros(X.shape, dtype=int)
    step = 3
    for i in range(0, len(line), step):
        px, pz = line[i]
        c_lo = max(0, int((px - reach + f.sx / 2) / f.cell) - cs.start)
        c_hi = max(0, int((px + reach + f.sx / 2) / f.cell) + 2 - cs.start)
        r_lo = max(0, int((pz - reach + f.sz / 2) / f.cell) - rs.start)
        r_hi = max(0, int((pz + reach + f.sz / 2) / f.cell) + 2 - rs.start)
        sub = (slice(r_lo, r_hi), slice(c_lo, c_hi))
        d = (X[sub] - px) ** 2 + (Z[sub] - pz) ** 2
        m = d < best[sub]
        best[sub][m] = d[m]
        arg[sub][m] = i
    for off in (-2, -1, 1, 2):
        j = np.clip(arg + off, 0, len(line) - 1)
        d = (X - line[j, 0]) ** 2 + (Z - line[j, 1]) ** 2
        m = (best < 1e17) & (d < best)
        best[m] = d[m]
        arg[m] = j[m]
    return rs, cs, np.sqrt(best), arg


def patches(rng, shape, scale):
    small = rng.random((shape[0] // scale + 3, shape[1] // scale + 3))
    r = np.arange(shape[0]) / scale
    c = np.arange(shape[1]) / scale
    r0, c0 = r.astype(int), c.astype(int)
    u, v = (c - c0)[None, :], (r - r0)[:, None]
    a = small[np.ix_(r0, c0)]; b = small[np.ix_(r0, c0 + 1)]
    cc = small[np.ix_(r0 + 1, c0)]; d = small[np.ix_(r0 + 1, c0 + 1)]
    return ((a * (1 - u) + b * u) * (1 - v) + (cc * (1 - u) + d * u) * v).astype(np.float32)


def segments_cross(a, b, c, d):
    """Where segment ab crosses cd: (t along ab, u along cd), or None."""
    r = (b[0] - a[0], b[1] - a[1]); s = (d[0] - c[0], d[1] - c[1])
    den = r[0] * s[1] - r[1] * s[0]
    if abs(den) < 1e-12:
        return None
    q = (c[0] - a[0], c[1] - a[1])
    t = (q[0] * s[1] - q[1] * s[0]) / den
    u = (q[0] * r[1] - q[1] * r[0]) / den
    return (t, u) if 0 <= t <= 1 and 0 <= u <= 1 else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("request", nargs="?", default=os.path.join(HERE, "estate.json"))
    ap.add_argument("--cache", default=os.path.join(REPO, "build", "map"))
    ap.add_argument("--out", default=os.path.join(REPO, "Data", "Maps", "Estate"))
    a = ap.parse_args()
    req = json.load(open(a.request))
    f = Field(req)
    G, T, RD, WA, LS, SI = req["ground"], req["track"], req["road"], req["water"], req["lineSnap"], req["sites"]
    rng = np.random.default_rng(int(req.get("seed", 7)))   # (the map baker's maps carry their own seed)
    nx, nz = f.nx, f.nz

    # ---- 1. heights: each vertex the mean of the survey within a metre of it ----
    sv = np.load(os.path.join(a.cache, "lidar", "survey_1m.npz"))
    S1, N1 = sv["sum"].astype(np.float64), sv["count"].astype(np.float64)
    assert S1.shape == (f.sz, f.sx), S1.shape
    # (1 m blocks: block (r, c) covers e0+c..e0+c+1, n1-r-1..n1-r. Vertex (i, j) at e0+2i, n1-2j takes
    # blocks 2j-1, 2j by 2i-1, 2i: the 2 m square round it.)
    Sp = np.pad(S1, 1); Np = np.pad(N1, 1)            # (a ring of empty blocks round the field)
    rr = 2 * np.arange(nz); cc = 2 * np.arange(nx)
    ssum = Sp[np.ix_(rr, cc)] + Sp[np.ix_(rr + 1, cc)] + Sp[np.ix_(rr, cc + 1)] + Sp[np.ix_(rr + 1, cc + 1)]
    scnt = Np[np.ix_(rr, cc)] + Np[np.ix_(rr + 1, cc)] + Np[np.ix_(rr, cc + 1)] + Np[np.ix_(rr + 1, cc + 1)]
    H = np.where(scnt > 0, ssum / np.maximum(scnt, 1), np.nan)
    # The 1 m survey itself (means), for moving the mapped lines onto the real tracks.
    surv = np.where(N1 > 0, S1 / np.maximum(N1, 1), np.nan).astype(np.float32)
    del S1, N1, Sp, Np, ssum, scnt
    log("heights: %d x %d, %.1f%% with no survey" % (nx, nz, 100 * np.isnan(H).mean()))

    # ---- 1a. water the survey has no return from: the sea (big, or touching the edge) and lochs ----
    gap = np.isnan(H)
    lab_img = Image.fromarray(gap.astype(np.uint8) * 255)
    sea = np.zeros_like(gap)
    lochs = []
    if gap.any():
        # Connected gaps, by flood fill from each unlabelled gap pixel (few gaps: cheap enough).
        lab = np.zeros(gap.shape, np.int32)
        k = 0
        ys, xs = np.nonzero(gap)
        from collections import deque
        for y0, x0 in zip(ys, xs):
            if lab[y0, x0]:
                continue
            k += 1
            q = deque([(y0, x0)]); lab[y0, x0] = k
            pix = []
            while q:
                y, x = q.popleft(); pix.append((y, x))
                for yy, xx in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1)):
                    if 0 <= yy < nz and 0 <= xx < nx and gap[yy, xx] and not lab[yy, xx]:
                        lab[yy, xx] = k; q.append((yy, xx))
            pix = np.array(pix)
            area = len(pix) * f.cell * f.cell
            edge = (pix[:, 0].min() == 0) | (pix[:, 0].max() == nz - 1) | (pix[:, 1].min() == 0) | (pix[:, 1].max() == nx - 1)
            if edge or area >= WA["minSeaArea"]:
                sea[pix[:, 0], pix[:, 1]] = True
            elif area >= 40:
                lochs.append(pix)
        del lab
    land = ~gap
    shore = float(np.nanpercentile(H[land & (box_mean(sea.astype(np.float32), 3) > 0)], 10)) if sea.any() else 0.0
    sea_level = round(shore + 0.3, 2) if sea.any() else None
    # Fill every gap from the ground round it (repeated 3x3 means of the known), then set the beds.
    Hf = np.where(gap, 0, H); Wt = (~gap).astype(np.float64)
    for _ in range(64):
        if not (Wt == 0).any():
            break
        Hs, Ws = box_mean(Hf * Wt, 1).astype(np.float64), box_mean(Wt, 1).astype(np.float64)
        fill = (Wt == 0) & (Ws > 0)
        Hf[fill] = Hs[fill] / Ws[fill]; Wt[fill] = 1
    H = np.where(gap, Hf, H)
    del Hf, Wt
    if sea.any():
        # The seabed falls from the shore: G.seaDepth under the shore at the water's edge, more further out.
        dist_in = box_mean(sea.astype(np.float32), 8)
        H[sea] = np.minimum(H[sea], shore - G["seaDepth"] - 6.0 * dist_in[sea])
    loch_out = []
    for pix in lochs:
        rim = float(np.median(H[pix[:, 0], pix[:, 1]]))
        H[pix[:, 0], pix[:, 1]] = rim - WA["lochDepth"]
        cy, cx = pix.mean(0)
        loch_out.append({"x": round(float(f.gx[int(cx)]), 1), "z": round(float(f.gz[int(cy)]), 1), "level": round(rim - 0.05, 2),
                         "cells": int(len(pix))})
    log("sea: %.2f km2 (level %s m), %d lochs" % (sea.sum() * 4e-6, sea_level, len(lochs)))

    # ---- 2. land cover from the map: woods, forest, heath, wetland, quarries, beaches ----
    osm = json.load(open(os.path.join(a.cache, "osm", "osm.json")))
    cover = Image.new("L", (nx, nz), 255)
    dr = ImageDraw.Draw(cover)

    def to_px(pts):
        return [((e - f.e0) / f.cell, (f.n1 - n) / f.cell) for e, n in pts]

    def cover_of(t):
        if t.get("landuse") == "forest" or t.get("natural") == "wood" and t.get("leaf_type") == "needleleaved":
            return C["forest"]
        if t.get("natural") in ("wood",) or t.get("natural") == "scrub":
            return C["wood"]
        if t.get("natural") == "heath":
            return C["moor"]
        if t.get("natural") == "wetland":
            return C["peat"] if t.get("wetland") in (None, "bog", "marsh") else C["rush"]
        if t.get("landuse") == "quarry":
            return C["rock"]
        if t.get("natural") in ("beach", "shingle", "sand"):
            return C["shore"]
        if t.get("natural") in ("bare_rock", "scree", "cliff"):
            return C["rock"]
        if t.get("landuse") in ("meadow", "grass", "farmland", "farmyard", "residential", "cemetery"):
            return C["grass"]
        return None

    # Big areas first so small ones (a quarry in a forest) draw over them.
    areas = []
    for w in osm["ways"]:
        k = cover_of(w["tags"])
        if k is not None and w["closed"] and len(w["pts"]) >= 4:
            pts = w["pts"]
            ar = 0.5 * abs(sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(pts, pts[1:] + pts[:1])))
            areas.append((ar, k, [pts], []))
    for r in osm["relations"]:
        k = cover_of(r["tags"])
        if k is None:
            continue
        outer = [g["pts"] for g in r["rings"] if g["role"] == "outer"]
        inner = [g["pts"] for g in r["rings"] if g["role"] == "inner"]
        # (Outer rings may come in pieces: joined end to end.)
        rings = join_rings(outer)
        ar = sum(0.5 * abs(sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(g, g[1:] + g[:1]))) for g in rings)
        areas.append((ar, k, rings, join_rings(inner)))
    areas.sort(key=lambda t: -t[0])
    for ar, k, outer, inner in areas:
        for g in outer:
            if len(g) >= 3:
                dr.polygon(to_px(g), fill=k)
        for g in inner:
            if len(g) >= 3:
                dr.polygon(to_px(g), fill=255)
    cover = np.array(cover)
    log("land cover: %d areas; forest %.1f km2, wood %.1f, moor %.1f" % (
        len(areas), (cover == C["forest"]).sum() * 4e-6, (cover == C["wood"]).sum() * 4e-6, (cover == C["moor"]).sum() * 4e-6))

    # ---- 3. the ways: every mapped track and road, moved onto the real track and graded in ----
    sm = box_mean(np.nan_to_num(surv, nan=float(np.nanmin(surv))), max(1, int(round(LS["across"] / 2))))
    s_dz, s_dx = np.gradient(sm, 1.0)          # rows run south: d/drow is d/dz
    hp = np.nan_to_num(surv, nan=0) - box_mean(np.nan_to_num(surv, nan=0), 1)
    s_rough = np.sqrt(np.maximum(box_mean(hp * hp, 2), 0)).astype(np.float32)
    del sm, hp
    s_dz, s_dx = s_dz.astype(np.float32), s_dx.astype(np.float32)
    offs = np.arange(-LS["reach"], LS["reach"] + 1e-6, 0.5)
    bend = LS["bend"] * (offs[:, None] - offs[None, :]) ** 2
    moved_by = []

    def snap_line(line):
        if len(line) < 8:
            return line
        d = np.gradient(line, axis=0)
        d /= np.maximum(np.hypot(d[:, 0], d[:, 1]), 1e-9)[:, None]
        nrm = np.stack([-d[:, 1], d[:, 0]], 1)
        q = line[:, None, :] + nrm[:, None, :] * offs[None, :, None]
        c = np.clip(np.floor(q[..., 0] + f.sx / 2).astype(int), 0, f.sx - 1)
        r = np.clip(np.floor(q[..., 1] + f.sz / 2).astype(int), 0, f.sz - 1)
        across = np.abs(s_dx[r, c] * nrm[:, 0:1] + s_dz[r, c] * nrm[:, 1:2])
        cost = across * LS["slope"] + s_rough[r, c] * LS["rough"] + np.abs(offs)[None, :] * LS["perMetre"]
        total = cost[0].copy()
        back = np.zeros(cost.shape, np.int16)
        for i in range(1, len(line)):
            t = total[None, :] + bend
            back[i] = np.argmin(t, 1)
            total = cost[i] + t[np.arange(len(offs)), back[i]]
        path = np.zeros(len(line), int)
        path[-1] = int(np.argmin(total))
        for i in range(len(line) - 1, 0, -1):
            path[i - 1] = back[i, path[i]]
        o = offs[path]
        w = max(1, int(LS["smooth"]))
        o = np.convolve(np.pad(o, w, mode="edge"), np.ones(2 * w + 1) / (2 * w + 1), mode="valid")
        moved_by.append(np.abs(o))
        return resample(line + nrm * o[:, None])

    inside_m = 12
    # Mapped ways come in pieces (a bridge is its own short way): join pieces of the same sort that
    # meet end to end where nothing else meets them, so a track runs over its bridge unbroken.
    pieces = []
    for w in osm["ways"]:
        t = w["tags"]
        kind = t.get("highway")
        if kind != "track" and kind not in RD["kinds"]:
            continue
        pieces.append({"ids": [w["id"]], "kind": kind, "track": kind == "track", "pts": [tuple(p) for p in w["pts"]],
                       "bridge": t.get("bridge") == "yes", "name": t.get("name", "")})
    pieces = join_ways(pieces)
    for xw in req.get("extraWays", {}).get("ways", []):
        pts = [tuple(p) for p in xw["pts"]]
        if xw.get("join"):
            end = pts[-1]
            best, bp = 1e18, None
            for w in pieces:
                if not w["track"]:
                    continue
                for p in w["pts"]:
                    dd = (p[0] - end[0]) ** 2 + (p[1] - end[1]) ** 2
                    if dd < best and (p[0] - pts[0][0]) ** 2 + (p[1] - pts[0][1]) ** 2 > (end[0] - pts[0][0]) ** 2 + (end[1] - pts[0][1]) ** 2:
                        best, bp = dd, p
            if bp is not None:
                pts.append(tuple(bp))
        pieces.append({"ids": [xw["id"]], "kind": xw["kind"], "track": xw["kind"] == "track", "pts": pts, "bridge": False,
                       "name": xw.get("name", ""), "extra": True})
    bridge_pts = [np.mean([f.game(*p) for p in w["pts"]], 0) for w in osm["ways"]
                  if w["tags"].get("bridge") == "yes" and w["tags"].get("highway")]
    ways = []
    for w in pieces:
        line = resample([f.game(*p) for p in w["pts"]])
        if len(line) < 2:
            continue
        inside = (np.abs(line[:, 0]) < f.sx / 2 - inside_m) & (np.abs(line[:, 1]) < f.sz / 2 - inside_m)
        if inside.sum() < 25:
            continue
        idx = np.where(inside)[0]
        for run in np.split(idx, np.where(np.diff(idx) > 1)[0] + 1):
            if len(run) < 25:
                continue
            ln = line[run].copy()
            for _ in range(3):
                ln[1:-1] = (ln[:-2] + 2 * ln[1:-1] + ln[2:]) / 4
            if not w.get("extra"):
                ln = snap_line(ln)
            if len(ln) >= 25:
                ways.append({"id": w["ids"][0], "ids": w["ids"], "kind": w["kind"], "track": w["track"], "line": ln, "name": w["name"],
                             "extra": w.get("extra", False)})
    del s_dx, s_dz, s_rough
    m = np.concatenate(moved_by) if moved_by else np.zeros(1)
    log("%d ways; mapped lines moved onto the tracks: %.1f m middle, %.1f m one in twenty" % (
        len(ways), np.percentile(m, 50), np.percentile(m, 95)))
    ways.sort(key=lambda w: (w["track"], -len(w["line"])))   # roads first; long tracks win where they meet

    # ---- 3a. burns and rivers: their water, downhill all the way, from the ground before grading ----
    streams = []
    for w in osm["ways"]:
        t = w["tags"]
        ww = t.get("waterway")
        if ww not in ("stream", "river", "burn"):
            continue
        if t.get("tunnel") or t.get("layer", "0").startswith("-"):
            continue
        line = resample([f.game(*p) for p in w["pts"]])
        inside = (np.abs(line[:, 0]) < f.sx / 2 - 4) & (np.abs(line[:, 1]) < f.sz / 2 - 4)
        if inside.sum() < 30:
            continue
        idx = np.where(inside)[0]
        run = max(np.split(idx, np.where(np.diff(idx) > 1)[0] + 1), key=len)
        line = line[run]
        spec = WA["river" if ww == "river" else "stream"]
        d = np.gradient(line, axis=0); d /= np.maximum(np.hypot(d[:, 0], d[:, 1]), 1e-9)[:, None]
        nrm = np.stack([-d[:, 1], d[:, 0]], 1)
        g = height_at(H, f, line[:, 0], line[:, 1])
        for o in (-3, -1.5, 1.5, 3):
            p = line + nrm * o
            g = np.minimum(g, height_at(H, f, p[:, 0], p[:, 1]))
        streams.append({"id": w["id"], "kind": "river" if ww == "river" else "stream", "line": line, "name": t.get("name", ""),
                        "low": g, "length": float(len(line))})
    # Downhill all the way (the map draws a burn downstream), along each river as one chain: a river the map
    # draws as several lines end to end is levelled as one, so its water can't step where they meet. Narrow
    # dips (under DIP_SPAN m along the line: a hole in the survey, a pool) are closed over first, so one low
    # spot can't hold the water down for everything after it. (Until 9 Dec each line ran its own running
    # minimum: Saddell Water's upper line hit a low spot and held its water flat, cut 6 m into the rising
    # ground, for 150 m, and the next line began 6 m higher.)
    DIP_SPAN = int(WA.get("dipSpan", 40))
    nxt = {}
    for a_, sa in enumerate(streams):
        for b_, sb in enumerate(streams):
            if a_ != b_ and sa["kind"] == sb["kind"] and sa["name"] and sa["name"] == sb["name"] and b_ not in nxt.values() \
                    and np.hypot(*(sa["line"][-1] - sb["line"][0])) < 4.0:
                nxt[a_] = b_
                break
    heads = [i for i in range(len(streams)) if i not in nxt.values()]
    for h in heads:
        chain = [h]
        while chain[-1] in nxt and nxt[chain[-1]] not in chain:
            chain.append(nxt[chain[-1]])
        g = np.concatenate([streams[i]["low"] for i in chain])
        if len(g) > 2 * DIP_SPAN:
            # (A closing: the lowest of the highest within DIP_SPAN/2 either way fills dips narrower than DIP_SPAN.)
            r_ = DIP_SPAN // 2
            gp = np.pad(g, r_, mode="edge")
            hi_ = np.max([gp[k:k + len(g)] for k in range(2 * r_ + 1)], axis=0)
            hp = np.pad(hi_, r_, mode="edge")
            g = np.min([hp[k:k + len(g)] for k in range(2 * r_ + 1)], axis=0)
        # Each line runs downhill from where the last one left its water, unless that would cut more than
        # chainCutMost m deeper than the line alone does: then the map's lines don't truly meet on the ground
        # (a gorge's rim, a bridge in the survey) and the line keeps its own level. (9 Dec: carried through
        # every joint, Torrisdale Water's mouth was cut 34 m and Ifferdale Burn's middle 10 m.)
        out_, at = [], 0
        for i in chain:
            gi = g[at:at + len(streams[i]["line"])]
            at += len(gi)
            own = np.minimum.accumulate(gi)
            if out_:
                carried = np.minimum(own, out_[-1][-1])
                if (own - carried).max() <= WA.get("chainCutMost", 5.0):
                    own = carried
            out_.append(own)
        g = np.concatenate(out_)
        held = np.concatenate([streams[i]["low"] for i in chain]) - g
        if held.max() > 3.0:
            j_ = int(np.argmax(held)); at_ = 0
            for i in chain:
                if j_ < at_ + len(streams[i]["line"]):
                    p_ = streams[i]["line"][j_ - at_]
                    break
                at_ += len(streams[i]["line"])
            log("  %s: water held %.1f m under the ground along it at (%.0f, %.0f)" % (
                streams[h]["name"] or streams[h]["kind"], held.max(), p_[0], p_[1]))
        at = 0
        for i in chain:
            s = streams[i]
            n_ = len(s["line"])
            spec = WA[s["kind"]]
            s["bed"] = g[at:at + n_] - spec["cut"]
            s["water"] = s["bed"] + spec["depth"]
            at += n_
            del s["low"]

    def carve(s, ease=None, keep=None):
        """Cut a burn's channel: the bed under its width, banks blended out (eased to `ease` m where given)."""
        spec = WA[s["kind"]]
        half = spec["width"] / 2
        wide = spec.get("bankMost", spec["bank"])
        reach = half + max(wide, WA["fordBank"]) + 2
        rs, cs, dist, along = near_line(f, s["line"], reach)
        if dist.size == 0:
            return rs, cs, dist
        bank = spec["bank"] if ease is None else spec["bank"] + (WA["fordBank"] - spec["bank"]) * ease[along]
        if "bankSlope" in WA:
            # Banks no steeper than bankSlope (a smoothstep is 1.5 times its mean slope at its middle): each
            # cross-section's bank as wide as its height there needs, up to bankMost m. (Until 9 Dec every bank
            # was cut over the same 5 m or 2.5 m: a third of the rivers' banks stood steeper than 45 degrees.)
            top = np.zeros(len(s["line"]))
            band = np.abs(dist - half - bank) <= 1.0          # (the height the old bank had to climb)
            np.maximum.at(top, along[band], (H[rs, cs] - s["bed"][along])[band])
            # (Not every cross-section has a cell in the band: the highest within 4 m each way, then eased.)
            tp = np.pad(top, 4, mode="edge")
            top = np.max([tp[k:k + len(top)] for k in range(9)], axis=0)
            top = np.convolve(np.pad(top, 4, mode="edge"), np.ones(9) / 9, mode="valid")
            need = np.clip(1.5 * top / WA["bankSlope"], 0, wide)
            bank0 = bank
            bank = np.maximum(bank, need[along])
        t = np.clip((dist - half) / bank, 0, 1)
        t = t * t * (3 - 2 * t)
        target = s["bed"][along] + (H[rs, cs] - s["bed"][along]) * t
        if "bankSlope" in WA:
            # (A gorge stays a gorge: the wider bank cuts at most bankCutMost m under what the old one did. The
            # first run without this cut Torrisdale's gorge sides back by up to 26 m.)
            t0 = np.clip((dist - half) / bank0, 0, 1)
            t0 = t0 * t0 * (3 - 2 * t0)
            # (Measured from the ground before any burn was cut, so a ford's second pass or two burns' banks
            # meeting can't stack it: 4 to 6 m at fords and confluences until it was.)
            h0 = H_uncut[rs, cs]
            target = np.maximum(target, s["bed"][along] + (h0 - s["bed"][along]) * t0 - WA.get("bankCutMost", 2.0))
        new = np.minimum(H[rs, cs], target)
        if keep is not None:
            new = np.where(keep[rs, cs], H[rs, cs], new)
        H[rs, cs] = new
        return rs, cs, dist

    H_uncut = H.copy()                           # (carve's gorge limit is measured from this)
    for s in streams:
        carve(s)

    # ---- 3b. the ways graded in (over the burns: a culvert under the track unless it fords or bridges) ----
    surface_cls = cover.copy()
    surface_cls[surface_cls == 255] = C["moor"]                 # open hill: moor unless the map says else
    way_dist = np.full((nz, nx), 1e9, np.float32)
    on_way_soft = np.full((nz, nx), -1.0, np.float32)
    noise = patches(rng, (nz, nx), 3)
    for w in ways:
        line = w["line"]
        spec = T if w["track"] else RD
        half = spec["width"] / 2
        prof = height_at(H, f, line[:, 0], line[:, 1])
        k = int(spec["smooth"])
        prof = np.convolve(np.pad(prof, k, mode="edge"), np.ones(2 * k + 1) / (2 * k + 1), mode="valid")
        w["profile"] = prof
        most = spec.get("shoulderMost", spec["shoulder"])
        rs, cs, dist, along = near_line(f, line, half + most + 6)
        if dist.size == 0:
            continue
        shoulder = spec["shoulder"]
        if "batter" in spec:
            # Cut and fill eased to no steeper than `batter`, each side of the way on its own: the shoulder as
            # wide as the step from the way's level to the ground at its edge needs, up to shoulderMost m. (Until
            # 9 Dec every shoulder was 3.5 m: on side-hill tracks a 2 m step over less than two cells, drawn as
            # hard creases and sawtooth triangles along the way's edges.)
            d_ = np.gradient(line, axis=0)
            X_, Z_ = np.meshgrid(f.gx[cs], f.gz[rs])
            side = ((X_ - line[along, 0]) * d_[along, 1] - (Z_ - line[along, 1]) * d_[along, 0]) > 0
            key = along * 2 + side
            step = np.zeros(2 * len(line))
            band = (dist >= half + spec["shoulder"] - 1.0) & (dist <= half + spec["shoulder"] + 1.0)
            np.maximum.at(step, key[band], np.abs(H[rs, cs] - prof[along])[band])
            # (Not every cross-section has a cell in the band: the highest within 4 m each way, then a running
            # mean over 9 m, so the shoulder's edge doesn't wander.)
            for sd in (0, 1):
                v = np.pad(step[sd::2], 4, mode="edge")
                v = np.max([v[k:k + len(line)] for k in range(9)], axis=0)
                step[sd::2] = np.convolve(np.pad(v, 4, mode="edge"), np.ones(9) / 9, mode="valid")
            shoulder = np.clip(1.5 * step / spec["batter"], spec["shoulder"], most)[key]
        bl = np.clip(1 - (dist - half) / shoulder, 0, 1)
        bl = bl * bl * (3 - 2 * bl)
        H[rs, cs] = H[rs, cs] * (1 - bl) + prof[along] * bl
        way_dist[rs, cs] = np.minimum(way_dist[rs, cs], dist)
        on = dist < half + 0.5
        sub = surface_cls[rs, cs]
        sub[on] = C["track"] if w["track"] else C["road"]
        surface_cls[rs, cs] = sub
        ows = on_way_soft[rs, cs]
        ows[on] = T["softness"] if w["track"] else 0.02
        on_way_soft[rs, cs] = ows
    log("ways graded in: %.1f km of track, %.1f km of road" % (
        sum(len(w["line"]) for w in ways if w["track"]) / 1000, sum(len(w["line"]) for w in ways if not w["track"]) / 1000))

    # ---- 4. where the ways cross the burns: fords, bridges, culverts ----
    cellsz = 8.0
    grid = {}
    for si, s in enumerate(streams):
        Ls = s["line"]
        for b_ in range(len(Ls) - 1):
            key = (int(Ls[b_, 0] // cellsz), int(Ls[b_, 1] // cellsz))
            grid.setdefault(key, []).append((si, b_))
    crossings = []
    seen = set()
    for wi, w in enumerate(ways):
        L = w["line"]
        for a_ in range(len(L) - 1):
            kx, kz = int(L[a_, 0] // cellsz), int(L[a_, 1] // cellsz)
            for dx_ in (-1, 0, 1):
                for dz_ in (-1, 0, 1):
                    for si, b_ in grid.get((kx + dx_, kz + dz_), ()):
                        Ls = streams[si]["line"]
                        hit = segments_cross(L[a_], L[a_ + 1], Ls[b_], Ls[b_ + 1])
                        if hit:
                            p = L[a_] + (L[a_ + 1] - L[a_]) * hit[0]
                            key = (wi, si, int(p[0] // 6), int(p[1] // 6))
                            if key in seen:
                                continue
                            seen.add(key)
                            crossings.append({"way": wi, "stream": si, "x": float(p[0]), "z": float(p[1]),
                                              "at_way": a_ + hit[0], "at_stream": b_ + hit[1]})
    # A crossing is a bridge where the map has one within 25 m, or a road over a river; a ford where
    # a track crosses a river or a burn longer than `fordLength` m (a small burn goes under a track
    # in a culvert pipe, as on every forestry road).
    for c in crossings:
        near = min((math.hypot(p[0] - c["x"], p[1] - c["z"]) for p in bridge_pts), default=1e9)
        w, s = ways[c["way"]], streams[c["stream"]]
        if near < 25 or (not w["track"] and s["kind"] == "river"):
            c["kind"] = "bridge"
        elif w["track"] and (s["kind"] == "river" or s["length"] >= WA["fordLength"] or w.get("extra")):
            c["kind"] = "ford"
        else:
            c["kind"] = "culvert"
    deck_mask = np.zeros((nz, nx), bool)
    ramp_keep = np.zeros((nz, nx), bool)
    fords, bridges, culverts = [], [], []
    for c in crossings:
        w, s = ways[c["way"]], streams[c["stream"]]
        k = min(max(int(round(c["at_stream"])), 0), len(s["line"]) - 1)
        a_w = min(max(int(round(c["at_way"])), 0), len(w["line"]) - 1)
        line = w["line"]
        i0, i1 = max(0, a_w - 3), min(len(line) - 1, a_w + 3)
        dvec = line[i1] - line[i0]
        yaw = math.atan2(-dvec[0], -dvec[1])
        rec = {"x": round(c["x"], 2), "z": round(c["z"], 2), "yaw": round(yaw, 4), "water": round(float(s["water"][k]), 3),
               "bed": round(float(s["bed"][k]), 3), "stream": s["name"] or s["kind"], "streamKind": s["kind"],
               "way": w["id"], "wayKind": w["kind"]}
        if c["kind"] == "bridge":
            # A bridge: the burn's channel stays cut under it (the terrain is continuous, the river
            # runs under), the way's ramps rise to the deck at each end (abutments), and the deck is
            # its own mesh. The trucks read the deck from features.json (FEstateGround's decks).
            deck = float(w["profile"][a_w])
            span = WA[s["kind"]]["width"] + 2 * WA[s["kind"]]["bank"] + 2
            width = (T if w["track"] else RD)["width"] + 0.8
            deck = max(deck, float(s["water"][k]) + WA["bridgeClear"])   # clear of the water
            dl = line[min(len(line) - 1, a_w + 2)] - line[max(0, a_w - 2)]
            dl = dl / max(1e-9, float(np.hypot(*dl)))
            rec.update({"deck": round(deck, 3), "span": round(span, 2), "width": width,
                        "dir": [round(float(dl[0]), 5), round(float(dl[1]), 5)]})
            lo = max(0, a_w - int(span) - 14)
            seg = line[lo:min(len(line), a_w + int(span) + 15)]
            rs, cs, dist, along = near_line(f, seg, width + 4)
            if dist.size:
                along_m = np.abs(along + lo - a_w)
                way_h = w["profile"][np.clip(along + lo, 0, len(w["profile"]) - 1)]
                # The ramps: from the way's own grade 12 m out to the deck's height at the span's ends.
                ramp = np.clip(1 - (along_m - span / 2) / 12.0, 0, 1)
                tgt = way_h + (deck - way_h) * ramp
                bl = np.clip(1 - (dist - width / 2) / 3.0, 0, 1)
                outside = along_m >= span / 2
                hh = H[rs, cs]
                sel = outside & (bl > 0)
                hh[sel] = hh[sel] * (1 - bl[sel]) + tgt[sel] * bl[sel]
                H[rs, cs] = hh
                dm = deck_mask[rs, cs]; dm |= (dist < width / 2 + 0.5) & ~outside; deck_mask[rs, cs] = dm
                kp = ramp_keep[rs, cs]; kp |= sel & (bl > 0.5); ramp_keep[rs, cs] = kp
            bridges.append(rec)
        elif c["kind"] == "ford":
            rec.update({"depth": WA["fordDepth"], "width": (T if w["track"] else RD)["width"] + 3})
            fords.append(rec)
        else:
            rec.update({"length": (T if w["track"] else RD)["width"] + 2 * (T if w["track"] else RD)["shoulder"] + 2,
                        "diameter": 0.6 if s["kind"] == "stream" else 1.2})
            culverts.append(rec)
    # The burns cut again through their fords (banks eased) and under their bridges (not the deck).
    bed_mask = np.zeros((nz, nx), bool)
    way_surface = (surface_cls == C["track"]) | (surface_cls == C["road"])
    for si, s in enumerate(streams):
        ease = np.zeros(len(s["line"]))
        kk = np.arange(len(s["line"]))
        cuts = False
        for c in crossings:
            if c["stream"] != si:
                continue
            if c["kind"] in ("ford", "bridge"):
                cuts = True
            if c["kind"] == "ford":
                ease = np.maximum(ease, np.clip(1 - np.abs(kk - c["at_stream"]) / 16.0, 0, 1))
        culv = [c for c in crossings if c["stream"] == si and c["kind"] == "culvert"]
        if cuts or "batter" in T:
            # (Not through its culverts: the track's embankment stays over the pipe, as long as the pipe; nor a
            # bridge's ramps; nor the ways' own running surface. Every burn is cut again once the ways are
            # graded: their fill is battered out up to shoulderMost m and would otherwise bury a burn's bed
            # where a track runs alongside it (9 Dec: Allt na Beiste's bed raised 3.9 m) or past a culvert's ends.)
            keep = ramp_keep | way_surface
            for c in crossings:
                if c["stream"] == si and c["kind"] in ("ford", "bridge"):
                    # (A ford's track is cut through, as before: it runs down into the water; and the channel is
                    # cut under a bridge's deck, its ramps kept. CI's map_test caught the decks over uncut beds.)
                    r_ = WA["fordBank"] + 6 if c["kind"] == "ford" else 16.0
                    rs, cs, dist, _ = near_line(f, np.array([[c["x"], c["z"]]]), r_)
                    if dist.size:
                        kp = keep[rs, cs]; kp &= ~(dist < r_) | ramp_keep[rs, cs]; keep[rs, cs] = kp
            for c in culv:
                w = ways[c["way"]]
                sp = T if w["track"] else RD
                rs, cs, dist, _ = near_line(f, w["line"][max(0, int(c["at_way"]) - 12):int(c["at_way"]) + 13], 6 + sp["shoulder"])
                if dist.size:
                    reach = sp["width"] / 2 + (sp["shoulder"] + 1 if "batter" in sp else 1.5)
                    kp = keep[rs, cs]; kp |= dist < reach; keep[rs, cs] = kp
            carve(s, ease=ease, keep=keep)
        half = WA[s["kind"]]["width"] / 2
        rs, cs, dist, _ = near_line(f, s["line"], half + 1)
        if dist.size:
            bm = bed_mask[rs, cs]; bm |= dist < half + 0.6; bed_mask[rs, cs] = bm
    # ---- 3c. a river's banks stand clear of its water (every map: water.riverBank) ----
    # OpenStreetMap's line for a river can run a few metres beside the survey's true channel, so the survey's
    # lower channel lies beside the cut one, under the river's water: the Water plugin's river, drawn wider than
    # the cut, spreads over it and shows through the grass as peaks. So the ground within `reach` m of every
    # river is lifted to `clear` m over its water, rising from the bed's edge over `rise` m and eased back to the
    # natural ground over `blend` m; at most `most` m (a deeper hollow is only raised that far); never lowered,
    # and never at the fords, bridges or culverts (within `crossing` m), on the ways' surfaces, in any burn's
    # bed, or within `mouth` m of the sea or a loch. The bed and the water (and so the sim's level) stay as cut.
    RB = WA.get("riverBank")
    if RB:
        wet = sea.copy()
        for pix in lochs:
            wet[pix[:, 0], pix[:, 1]] = True
        hold = way_surface | ramp_keep | deck_mask | bed_mask | (box_mean(wet.astype(np.float32), int(RB["mouth"] / f.cell)) > 0)
        for c in fords + bridges + culverts:
            rs, cs, dist, _ = near_line(f, np.array([[c["x"], c["z"]]]), RB["crossing"])
            if dist.size:
                hd = hold[rs, cs]; hd |= dist < RB["crossing"]; hold[rs, cs] = hd
        lifted, most, capped = 0, 0.0, 0
        for s in streams:
            if s["kind"] != "river":
                continue
            half = WA["river"]["width"] / 2
            rs, cs, dist, along = near_line(f, s["line"], RB["reach"] + RB["blend"])
            if not dist.size:
                continue
            w_in = np.clip((dist - half) / RB["rise"], 0, 1); w_in = w_in * w_in * (3 - 2 * w_in)
            w_out = np.clip(1 - (dist - RB["reach"]) / RB["blend"], 0, 1); w_out = w_out * w_out * (3 - 2 * w_out)
            hh = H[rs, cs]
            want = np.maximum(0.0, s["water"][along] + RB["clear"] - hh) * w_in * w_out
            want[hold[rs, cs]] = 0.0
            capped += int((want > RB["most"]).sum())
            up = np.minimum(want, RB["most"])
            lifted += int((up > 0.01).sum()); most = max(most, float(up.max()))
            H[rs, cs] = hh + up
        log("river banks: %d cells lifted clear of the water, the most %.2f m (%d wanted more than %.1f m)" % (
            lifted, most, capped, RB["most"]))
    # (Under the culverts' tracks the bed is the track's.)
    bed_mask &= ~((surface_cls == C["track"]) | (surface_cls == C["road"]))
    surface_cls[bed_mask & ~sea] = C["bed"]
    surface_cls[deck_mask] = C["bridge"]
    # Each deck runs straight between its ramps' ends as they now are: (end -dir, end +dir).
    for b in bridges:
        ends = []
        for sg in (-1, 1):
            ex = b["x"] + b["dir"][0] * sg * (b["span"] / 2 + 0.5)
            ez = b["z"] + b["dir"][1] * sg * (b["span"] / 2 + 0.5)
            ends.append(round(float(height_at(H, f, ex, ez)), 3))
        b["ends"] = ends
        b["deck"] = round(min(ends), 3)
        lo_ = b["water"] + WA.get("deckClearMost", 0.5)
        if b["deck"] < lo_:
            # (Never down onto its water: the burn's second cut can take a ramp's end down with it. 9 Dec: the
            # small-burn bridge at (-3371, 3404) came out 0.19 m over its water. The ramps rise to it again.)
            # (Lifted at each end itself, along the deck's line, not the way's: a way can stop at its bridge, and
            # its ramp cells then miss that end. The span's own cells, the channel under it, stay as they are.)
            dx_, dz_ = b["dir"]
            wd_ = b["width"] / 2
            for sg in (-1, 1):
                pts = np.array([[b["x"] + dx_ * sg * (b["span"] / 2 + t_), b["z"] + dz_ * sg * (b["span"] / 2 + t_)]
                                for t_ in np.arange(0.0, 14.0, 1.0)])
                rs, cs, dist, _ = near_line(f, pts, wd_ + 3)
                if not dist.size:
                    continue
                X_, Z_ = np.meshgrid(f.gx[cs], f.gz[rs])
                out_m = ((X_ - b["x"]) * dx_ + (Z_ - b["z"]) * dz_) * sg - b["span"] / 2   # metres past the span's end
                ramp = np.clip(1 - (out_m - 1.5) / 12.0, 0, 1) * (out_m >= -2.0)   # (from the abutment, so the ends read whole)
                wgt = ramp * np.clip(1 - (dist - wd_) / 3.0, 0, 1)
                hh = H[rs, cs]
                H[rs, cs] = np.maximum(hh, hh * (1 - wgt) + lo_ * wgt)
            b["ends"] = [round(float(height_at(H, f, b["x"] + b["dir"][0] * sg * (b["span"] / 2 + 0.5),
                                                b["z"] + b["dir"][1] * sg * (b["span"] / 2 + 0.5))), 3) for sg in (-1, 1)]
            b["deck"] = round(min(b["ends"]), 3)
    log("%d burns and rivers cut in; %d crossings: %d fords, %d bridges, %d culverts" % (
        len(streams), len(crossings), len(fords), len(bridges), len(culverts)))
    # ---- 5. the sites: the yard's pad, the shieling's floor, the quarry ----
    GX, GZ = np.meshgrid(f.gx, f.gz)
    sites = {}
    y = SI["yard"]
    yx, yz = f.game(y["e"], y["n"])
    yd = np.hypot(GX - yx, GZ - yz)
    yard_h = float(np.median(H[yd < y["radius"]]))
    yb = np.clip(1 - (yd - y["radius"]) / y["blend"], 0, 1); yb = yb * yb * (3 - 2 * yb)
    H = H * (1 - yb) + yard_h * yb
    in_yard = yd < y["radius"]
    surface_cls[in_yard] = C["yard"]
    sites["yard"] = {"x": round(yx, 2), "z": round(yz, 2), "y": round(yard_h, 3), "radius": y["radius"]}
    # Where the truck starts: in the yard, `start.back` m from its middle, facing the way out (`start.toward`, BNG).
    st = y.get("start", {"toward": [y["e"], y["n"] - 100], "back": 0})
    tx, tz = f.game(*st["toward"])
    dvec = np.array([tx - yx, tz - yz]); dvec /= max(1e-9, float(np.hypot(*dvec)))
    start = {"x": round(float(yx - dvec[0] * st["back"]), 2), "z": round(float(yz - dvec[1] * st["back"]), 2),
             "yaw": round(float(math.atan2(-dvec[0], -dvec[1])), 4)}
    # (The shieling and the quarry are the estate's; a baked map has them only where it found them.)
    if "shieling" in SI:
        sh = SI["shieling"]
        sx_, sz_ = f.game(sh["e"], sh["n"])
        sd = np.hypot(GX - sx_, GZ - sz_)
        sh_h = float(np.median(H[sd < sh["radius"]]))
        sb = np.clip(1 - (sd - sh["radius"]) / sh["blend"], 0, 1); sb = sb * sb * (3 - 2 * sb)
        H = H * (1 - sb * 0.85) + sh_h * sb * 0.85            # (eased, not flattened: a ruin sits in its hill)
        surface_cls[sd < sh["radius"]] = C["ruin"]
        sites["shieling"] = {"x": round(sx_, 2), "z": round(sz_, 2), "y": round(float(height_at(H, f, sx_, sz_)), 3), "radius": sh["radius"]}
        del sd
    if "quarry" in SI:
        q = SI["quarry"]
        qx, qz = f.game(q["e"], q["n"])
        sites["quarry"] = {"x": round(qx, 2), "z": round(qz, 2), "y": round(float(height_at(H, f, qx, qz)), 3)}
    del GX, GZ, yd

    # ---- 6. softness: the lie of the land, peat on the high flats, firm ways, soft fords ----
    r_dip = int(G["dipAcross"] / 2 / f.cell)
    dip = np.clip((box_mean(H, r_dip) - H) / G["dipDepth"], 0, 1)
    Hs = box_mean(H, 2)
    dz, dx = np.gradient(Hs, f.cell)
    slope = np.hypot(dx, dz)
    flat = np.clip(1 - slope / G["flatSlope"], 0, 1)
    soft = G["firm"] + (patches(rng, (nz, nx), 6) - 0.5) * 2 * G["patch"] + G["flat"] * flat + G["dip"] * dip * (0.35 + 0.65 * flat)
    # Peat bog: open hill, high, nearly level, in patches (not every flat is a bog).
    open_hill = (surface_cls == C["moor"]) | (surface_cls == C["grass"]) | (surface_cls == C["peat"])
    peaty = open_hill & (H > G["peatAbove"]) & (slope < G["peatSlope"]) & (0.6 * patches(rng, (nz, nx), G["peatPatch"]) + 0.4 * patches(rng, (nz, nx), 7) > 0.5)
    peaty |= surface_cls == C["peat"]
    peaty = box_mean(peaty.astype(np.float32), 2) > 0.5                       # (no single-cell bogs)
    peaty &= open_hill
    surface_cls[peaty] = C["peat"]
    soft = np.where(peaty, np.maximum(soft, G["peat"] + (noise - 0.5) * 0.12), soft)
    # Pasture: the open glen floors, low and gentle, are grazed grass, not heather.
    pasture = open_hill & ~peaty & (H < G["pastureBelow"]) & (slope < G["pastureSlope"]) & (surface_cls != C["peat"])
    surface_cls[pasture & (surface_cls == C["moor"])] = C["grass"]
    # Rushes in the wet dips of pasture and moor that aren't bog.
    rushy = open_hill & ~peaty & (dip > 0.45) & (flat > 0.5)
    surface_cls[rushy] = C["rush"]
    forest = (surface_cls == C["forest"]) | (surface_cls == C["wood"])
    soft = np.where(forest, np.maximum(soft, G["forestFloor"]), soft)
    soft = np.clip(soft, 0.15, 0.95)
    # Steep ground with no soil: rock (crags) where the slope passes 1 in 1 on the open hill.
    crag = open_hill & (slope > 1.0)
    surface_cls[crag & ~peaty] = C["rock"]
    soft[surface_cls == C["rock"]] = 0.05
    # Ways: their own firmness, a verge round them.
    verge = np.clip(1 - (way_dist - 2.5) / 3.0, 0, 1) * (on_way_soft < 0)
    soft = soft * (1 - verge) + G["verge"] * verge
    soft = np.where(on_way_soft >= 0, on_way_soft, soft)
    soft[bed_mask] = 0.45
    soft[sea] = G["shore"]
    soft[in_yard] = 0.03
    # Fords: the track through them softer (gravel under water), the approaches muddy.
    for fd in fords:
        i, j = f.ij(fd["x"], fd["z"])
        r = 6
        ys, xs = slice(max(0, int(j) - r), int(j) + r + 1), slice(max(0, int(i) - r), int(i) + r + 1)
        soft[ys, xs] = np.maximum(soft[ys, xs], 0.4)
    surface_cls[sea] = C["seabed"]
    shore_band = ~sea & (box_mean(sea.astype(np.float32), 6) > 0) & (H < (sea_level or 0) + 3.0)
    surface_cls[shore_band & ~((surface_cls == C["road"]) | (surface_cls == C["track"]))] = C["shore"]
    log("softness: open hill %.2f median; peat bog %.1f km2; rush %.1f km2; crags %.2f km2" % (
        float(np.median(soft[open_hill])), peaty.sum() * 4e-6, rushy.sum() * 4e-6, crag.sum() * 4e-6))

    # ---- 7. write it ----
    out = a.out
    os.makedirs(os.path.join(out, "Ground"), exist_ok=True)
    base = math.floor(float(H.min()) - 1.0)
    span_m = float(H.max()) - base
    # Heights in steps of 1 cm (the estate), or 2 cm where a baked map's hills span more than 655 m (the
    # Cairngorms): u16 either way. The ground reads the step from heightQuantum.
    quantum = 0.01 if span_m < 655.0 else 0.02
    assert span_m < 65535 * quantum, span_m
    hq = np.round((H - base) / quantum).astype(np.uint16)     # quanta above base
    sq = np.round(np.clip(soft, 0, 1) * 255).astype(np.uint8)
    kq = surface_cls.astype(np.uint8)
    CH = req["ground"].get("chunkCells", 500)
    nci, ncj = (nx - 1) // CH, (nz - 1) // CH
    for j in range(ncj):
        for i in range(nci):
            sl = (slice(j * CH, j * CH + CH + 1), slice(i * CH, i * CH + CH + 1))
            with open(os.path.join(out, "Ground", "g_%d_%d.bin" % (i, j)), "wb") as fo:
                fo.write(pack_chunk(hq[sl], sq[sl], kq[sl]))
    meta = {
        "id": req["id"], "name": req["name"],
        "about": "The estate's ground. Built by Tools/map/build_ground.py from Tools/map/estate.json; formats in Docs/Map.md.",
        "frame": "sim metres: x east, z south of the field's middle, y up (metres above Ordnance Datum). Unreal: (100x, 100z, 100y) cm.",
        "origin": {"e": f.ec, "n": f.nc, "grid": "OSGB36 British National Grid"},
        "sizeX": f.sx, "sizeZ": f.sz, "cell": f.cell, "nx": nx, "nz": nz,
        "x0": -f.sx / 2, "z0": -f.sz / 2,
        "chunkCells": CH, "chunksX": nci, "chunksZ": ncj,
        "chunk": "g_<i>_<j>.bin (Docs/Map.md): 'DIG2', u16 cols, u16 rows; heights (heightQuantum steps above baseHeight) as their differences from the plane through the three points before (west + north - north-west), mod 65536, all low bytes then all high bytes; softness (0..255 = 0..1) as its difference from the point to its west, mod 256; the class, u8. Row by row from the chunk's north-west corner (z outer). Chunk (i, j) holds points i*chunkCells .. +chunkCells by j*chunkCells .. (edges shared).",
        "baseHeight": base, "heightQuantum": quantum, "seaLevel": sea_level,
        "classes": [{"id": c[0], "name": c[1], "surface": c[2], "forest": c[3]} for c in CLASSES],
        "credits": "Ground: Scottish Government, LiDAR for Scotland national programme (50 cm DTM), Open Government Licence v3.0, contains public sector information licensed under the OGL. Tracks, roads, burns, woods: (c) OpenStreetMap contributors, ODbL 1.0.",
    }
    json.dump(meta, open(os.path.join(out, "estate_ground.json"), "w"), indent=1)
    rnd = lambda arr, k=2: [[round(float(p[0]), k), round(float(p[1]), k)] for p in arr]
    feats = {
        "about": "What lies on the estate's ground, sim metres (Docs/Map.md). Built by Tools/map/build_ground.py.",
        "credits": meta["credits"],
        "seaLevel": sea_level,
        "sites": sites,
        "start": start,
        "ways": [{"id": w["id"], "kind": w["kind"], "name": w["name"], "width": (T if w["track"] else RD)["width"],
                  "line": rnd(w["line"][::4]),
                  "y": [round(float(v), 2) for v in height_at(H, f, w["line"][::4, 0], w["line"][::4, 1])]} for w in ways],
        "streams": [{"id": s["id"], "kind": s["kind"], "name": s["name"], "width": WA[s["kind"]]["width"],
                     "line": rnd(s["line"][::3]), "water": [round(float(v), 2) for v in s["water"][::3]],
                     "bed": [round(float(v), 2) for v in s["bed"][::3]]} for s in streams],
        "lochs": loch_out,
        "fords": fords, "bridges": bridges, "culverts": culverts,
    }
    json.dump(feats, open(os.path.join(out, "features.json"), "w"), separators=(",", ":"))
    log("wrote %s: %d chunks, base %.0f m, %.0f m of height; features %.1f MB" % (
        out, nci * ncj, base, span_m, os.path.getsize(os.path.join(out, "features.json")) / 1e6))

    # (Read one back: the packing is lossless.)
    ti, tj = min(3, nci - 1), min(4, ncj - 1)                 # a chunk every map size has
    h2, s2, k2 = unpack_chunk(open(os.path.join(out, "Ground", "g_%d_%d.bin" % (ti, tj)), "rb").read())
    sl = (slice(tj * CH, tj * CH + CH + 1), slice(ti * CH, ti * CH + CH + 1))
    assert (h2 == hq[sl]).all() and (s2 == sq[sl]).all() and (k2 == kq[sl]).all(), "DIG2 round trip"
    # ---- previews ----
    pv = os.path.join(a.cache, "preview")
    os.makedirs(pv, exist_ok=True)
    pal = np.array([(118, 140, 70), (120, 100, 90), (60, 45, 35), (40, 70, 40), (70, 110, 50), (170, 160, 140), (60, 60, 65),
                    (190, 185, 170), (150, 150, 150), (90, 120, 170), (220, 210, 170), (40, 70, 120), (140, 150, 80), (110, 80, 50),
                    (255, 0, 0), (200, 120, 160)] + [(255, 0, 255)] * 240, np.uint8)
    img = pal[kq]
    shade = np.clip(0.75 + 0.6 * (-dx * 0.7 - dz * 0.7) / np.maximum(1, 1), 0.4, 1.3)
    Image.fromarray(np.clip(img * shade[..., None], 0, 255).astype(np.uint8)).resize((2500, 2500)).save(os.path.join(pv, "classes.png"))
    Image.fromarray((sq).astype(np.uint8)).resize((2500, 2500)).save(os.path.join(pv, "softness.png"))
    hh = (H - H.min()) / (H.max() - H.min())
    Image.fromarray(np.clip((hh * 0.7 + 0.3) * shade * 200, 0, 255).astype(np.uint8)).resize((2500, 2500)).save(os.path.join(pv, "relief.png"))


def pack_chunk(h, s, k):
    """A chunk in the DIG2 form (Docs/Map.md): small numbers that Git's compression packs well."""
    h = h.astype(np.int64)
    g = np.zeros_like(h)
    g[1:, 1:] = h[1:, :-1] + h[:-1, 1:] - h[:-1, :-1]
    g[0, 1:] = h[0, :-1]
    g[1:, 0] = h[:-1, 0]
    r = ((h - g) % 65536).astype("<u2").view(np.uint8).reshape(-1, 2)     # (mod 2^16: the first point is its whole height)
    ds = (np.diff(s.astype(np.int16), axis=1, prepend=0) % 256).astype(np.uint8)
    return (b"DIG2" + np.array([h.shape[1], h.shape[0]], "<u2").tobytes() + r[:, 0].tobytes() + r[:, 1].tobytes()
            + ds.tobytes() + k.astype(np.uint8).tobytes())


def unpack_chunk(b):
    """DIG2 back to (heights u16, softness u8, class u8), each rows x cols."""
    assert b[:4] == b"DIG2"
    cols, rows = np.frombuffer(b, "<u2", 2, 4)
    n = int(cols) * int(rows)
    lo = np.frombuffer(b, np.uint8, n, 8).astype(np.int64)
    hi = np.frombuffer(b, np.uint8, n, 8 + n).astype(np.int64)
    r = ((hi << 8) | lo).reshape(rows, cols)
    h = np.zeros_like(r)
    h[0] = np.cumsum(r[0])
    h[:, 0] = np.cumsum(r[:, 0])
    for j in range(1, rows):
        # h[j, i] = r + h[j, i-1] + h[j-1, i] - h[j-1, i-1]  ->  row j's differences from row j-1 accumulate along i
        h[j, 1:] = h[j, 0] + np.cumsum(r[j, 1:] + h[j - 1, 1:] - h[j - 1, :-1])
    ds = np.frombuffer(b, np.uint8, n, 8 + 2 * n).reshape(rows, cols)
    s = (np.cumsum(ds.astype(np.int64), axis=1) % 256).astype(np.uint8)
    k = np.frombuffer(b, np.uint8, n, 8 + 3 * n).reshape(rows, cols)
    return (h % 65536).astype(np.uint16), s, k


def join_ways(pieces):
    """Way pieces of one sort (track, road) joined end to end where exactly two pieces meet."""
    from collections import defaultdict
    ends = defaultdict(list)
    key = lambda p: (round(p[0], 1), round(p[1], 1))
    for k, w in enumerate(pieces):
        ends[key(w["pts"][0])].append(k)
        ends[key(w["pts"][-1])].append(k)
    alive = [True] * len(pieces)
    for k in range(len(pieces)):
        if not alive[k]:
            continue
        w = pieces[k]
        grown = True
        while grown:
            grown = False
            for at_end in (True, False):
                p = key(w["pts"][-1] if at_end else w["pts"][0])
                others = [o for o in ends[p] if o != k and alive[o]]
                if len(ends[p]) != 2 or len(others) != 1:
                    continue
                o = others[0]
                v = pieces[o]
                if v["track"] != w["track"] or o == k:
                    continue
                pts = v["pts"] if key(v["pts"][0]) == p else v["pts"][::-1]
                if at_end:
                    w["pts"] = w["pts"] + pts[1:]
                else:
                    w["pts"] = pts[::-1][:-1] + w["pts"]
                w["ids"] += v["ids"]
                if not w["name"]:
                    w["name"] = v["name"]
                if v["kind"] != "track" and w["kind"] in ("service",) and v["kind"] not in ("service",):
                    w["kind"] = v["kind"]
                alive[o] = False
                # Re-point the far end of the swallowed piece to this one.
                far = key(pts[-1])
                ends[far] = [k if x == o else x for x in ends[far]]
                grown = True
    return [w for k, w in enumerate(pieces) if alive[k]]


def join_rings(parts):
    """Ring pieces (lists of points) joined end to end into closed rings."""
    parts = [list(p) for p in parts if len(p) >= 2]
    rings = []
    while parts:
        cur = parts.pop(0)
        changed = True
        while changed and math.dist(cur[0], cur[-1]) > 0.5:
            changed = False
            for k, p in enumerate(parts):
                if math.dist(cur[-1], p[0]) < 0.5:
                    cur += p[1:]; parts.pop(k); changed = True; break
                if math.dist(cur[-1], p[-1]) < 0.5:
                    cur += p[::-1][1:]; parts.pop(k); changed = True; break
        rings.append(cur)
    return rings


if __name__ == "__main__":
    main()

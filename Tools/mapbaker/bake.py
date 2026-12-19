#!/usr/bin/env python3
"""THE MAP BAKER: a real square of Britain made into a Dead Iron map pack (Docs/MapBaker.md).

    python -I Tools/mapbaker/bake.py --name "My Grampians" --find "Braemar" --size 6000 \
        [--shorten 0.5] [--seed 1234] [--out <Saved/Maps>] [--cache <Saved/MapBakerCache>]

The place: --find with a place's name, a grid reference ("NO 150 910") or "lat, lon"; or --lat --lon;
or --e --n (British National Grid metres).

The game runs this (the Make a map menu, map baker M3) with the Python it ships with; the PC's tests run
it too. It prints progress as lines "BAKE <percent> <what>" and ends with "BAKE DONE <pack folder>" or
"BAKE FAILED <why>". Needs numpy and Pillow, and the internet.

What it does, in order:

  1. The square: `size` metres of game across (4, 6, 8 or 10 km), centred on the place. Shortened, the
     real square is size / shorten across and everything in it is drawn closer together (heights kept),
     so there's less empty driving between jobs. The game's ground is on a "game grid": British National
     Grid squashed about the square's middle (e' = e_mid + (e - e_mid) * shorten), so the estate's tools
     (Tools/map) work on it unchanged.
  2. OpenStreetMap over the real square (the Overpass API): tracks, roads, burns, woods, lochs, quarries,
     ruins. Squashed onto the game grid.
  3. The ground's heights, best survey first for each metre: Scotland's national LiDAR (50 cm), then its
     earlier LiDAR phases (50 cm, 1 m), all Open Government Licence (the Scottish Remote Sensing Portal's
     open bucket); wherever none covers, Copernicus GLO-30 (30 m, ESA) with detail generated in from the
     map's seed (banks, hummocks and hollows a 30 m survey can't see). Open water is left as no survey
     (the ground builder makes it sea or loch, as on the estate).
  4. The yard: a level spot beside a track near the middle (or the flattest open ground if the place has
     no tracks), facing the way out along the track.
  5. Tools/map/build_ground.py on all that: burns cut in, tracks graded, bridges, fords, culverts, the
     yard levelled, softness and bog, every number from Tools/map/estate.json's ground, track, road and
     water tables (the estate's own feel).
  6. map.json: the pack's id, name, the baked level, the seed, the shortening, the credits for the data used.
  7. The trees and ground plants: Tools/map/make_trees.py and make_foliage.py --pack, the estate's own
     models and plant communities placed from Meta's 1 m canopy height map over the pack's ground.
  7a. The ground types and the trails (Tools/map/make_trails.py --pack: ground_types' rules, then OpenStreetMap's paths and the
     rule-made sheep trails, their burn crossings and jumps, Docs/Trails.md), before the plants.
  8. The rocks and dead wood (Tools/map/make_rocks.py --pack), the walls, fences and gates (make_barriers.py --pack), the
     story scenes and landmarks (make_scenes.py --pack: Docs/EstateScenes.md), the
     ground's look as the estate's (ground_look: make_terrain's ecotone weights and macro picture), the off-road places
     (make_episodes.py) and the wildlife's homes (make_wildlife.py --pack, Docs/Wildlife.md).

The pack lands in <out>/<id>. The cache keeps downloads for the next bake (a 6 km square is about
1 GB of survey tiles at 50 cm).
"""
import argparse
import json
import math
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.parse
import urllib.request

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
MAP_TOOLS = os.path.join(REPO, "Tools", "map")
sys.path.insert(0, MAP_TOOLS)
from geo import osgb_to_wgs, wgs_to_osgb  # noqa: E402

Image.MAX_IMAGE_PIXELS = None
UA = "DeadIronUE-map-baker/1.0 (non-commercial game; a player's one-off map bake)"
SIZES = (4000, 6000, 8000, 10000)
SHORTENS = (1.0, 0.75, 0.5)
SRSP = "https://srsp-open-data.s3.eu-west-2.amazonaws.com/"
SRSP_PREFIXES = ["lidar/national-lidar-programme/dtm/27700/gridded/"] + \
    ["lidar/phase-%d/dtm/27700/gridded/" % k for k in (3, 4, 5, 6, 2, 1)]
COPERNICUS = ("https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_{ns}{lat:02d}_00_{ew}{lon:03d}_00_DEM/"
              "Copernicus_DSM_COG_10_{ns}{lat:02d}_00_{ew}{lon:03d}_00_DEM.tif")
OVERPASS = "https://overpass-api.de/api/interpreter"
OVERPASSES = (OVERPASS, "https://overpass.kumi.systems/api/interpreter")
NODATA = -1000.0
LETTERS = "ABCDEFGHJKLMNOPQRSTUVWXYZ"   # (no I)


class Failed(Exception):
    pass


# ---- progress ------------------------------------------------------------------------------------
# Each line the game reads: "BAKE <whole %> [<step>/<steps> <step %>] <step's name>: <what now>" (old readers
# take the first number and the rest as words), after one "BAKE STEPS <name>|<name>|..." at the start. A line goes out whenever anything happens, and at least
# every two seconds while nothing does (a download waiting on a server, a tool thinking), with the time
# so far, so the menu never sits still: the step's own percentage creeps on by how long the step usually
# takes, never past 95% until it's really done.

STEPS = (("Finding the place", 0, 2, 5), ("OpenStreetMap", 2, 10, 60), ("Heights", 10, 60, 240), ("The yard", 60, 64, 10),
         ("Shaping the ground", 64, 86, 180), ("Places", 86, 88, 20), ("Trees", 88, 93, 90), ("Ground plants", 93, 95, 60),
         ("Rocks and walls", 95, 98, 60), ("Weather and writing the map", 98, 100, 60))


class Progress:
    def __init__(self):
        import threading
        self.lock = threading.Lock()
        self.step, self.frac, self.what = 0, 0.0, ""
        self.t_step = self.t_said = time.time()
        self.creep = True
        self.done = False
        # The stages' names first, so the game can draw a bar for each from the start (Sim/Map/BakeProgress).
        print("BAKE STEPS " + "|".join(name for name, _, _, _ in STEPS), flush=True)
        t = threading.Thread(target=self._beat, daemon=True)
        t.start()

    def _line(self, now):
        name, lo, hi, _ = STEPS[self.step]
        pct = lo + (hi - lo) * self.frac
        took = int(now - self.t_step)
        what = self.what + (" (%d:%02d)" % (took // 60, took % 60) if took >= 3 else "")
        print("BAKE %.1f [%d/%d %d] %s: %s" % (pct, self.step + 1, len(STEPS), int(100 * self.frac), name, what), flush=True)
        self.t_said = now

    def begin(self, step, what=""):
        with self.lock:
            self.step, self.frac, self.what, self.creep = step, 0.0, what, True
            self.t_step = time.time()
            self._line(self.t_step)

    def at(self, frac=None, what=None, creep=None):
        """frac: how far through the step (0 to 1), what: what it's doing now; creep: whether the step's
        own percentage may move on by time while nothing is said (False while counting tiles or pieces)."""
        with self.lock:
            if frac is not None:
                self.frac = max(self.frac, min(1.0, float(frac)))
            if what is not None:
                self.what = what
            if creep is not None:
                self.creep = creep
            self._line(time.time())

    def _beat(self):
        while not self.done:
            time.sleep(0.5)
            with self.lock:
                if self.done:
                    return
                now = time.time()
                if now - self.t_said < 2.0:
                    continue
                if self.creep:
                    usual = STEPS[self.step][3]
                    self.frac = max(self.frac, min(0.95, 0.95 * (1 - math.exp(-(now - self.t_step) / usual))))
                self._line(now)


PROGRESS = None


def say(pct, what):
    """A line for the game. With a Progress running (a bake), it says it; else the old plain line."""
    if PROGRESS is not None:
        PROGRESS.at(what=what)
    else:
        print("BAKE %d %s" % (int(pct), what), flush=True)


# ---- the square ---------------------------------------------------------------------------------

class Plan:
    """The real square, the game grid's square, and the squash between them."""

    def __init__(self, e, n, size, shorten):
        if size not in SIZES:
            raise Failed("the size must be one of %s m" % ", ".join(str(s) for s in SIZES))
        if not any(abs(shorten - s) < 1e-6 for s in SHORTENS):
            raise Failed("the shortening must be one of %s" % ", ".join("%g" % s for s in SHORTENS))
        # Whole kilometres: the ground's chunks and the survey's tiles line up on them.
        self.ec, self.nc = round(e / 1000.0) * 1000.0, round(n / 1000.0) * 1000.0
        self.size, self.k = size, shorten
        h = size / 2.0
        self.e0, self.e1, self.n0, self.n1 = self.ec - h, self.ec + h, self.nc - h, self.nc + h   # the game grid's
        hr = h / shorten
        self.re0, self.re1, self.rn0, self.rn1 = self.ec - hr, self.ec + hr, self.nc - hr, self.nc + hr   # the real

    def squash(self, e, n):
        return self.ec + (e - self.ec) * self.k, self.nc + (n - self.nc) * self.k

    def real(self, e, n):
        return self.ec + (np.asarray(e) - self.ec) / self.k, self.nc + (np.asarray(n) - self.nc) / self.k


def square_origin(letters):
    """The south-west corner (e, n) of a 100 km square of the National Grid ("NR" -> 100000, 600000)."""
    a, b = LETTERS.index(letters[0]), LETTERS.index(letters[1])
    e = ((a % 5) - 2) * 500000 + (b % 5) * 100000
    n = (3 - a // 5) * 500000 + (4 - b // 5) * 100000
    return e, n


def tile_box(key):
    """The box (e0, n0, e1, n1) a survey tile covers, from its name: NR7633_... (1 km), NN80SW_... (a 5 km
    quarter of a 10 km square), HY20_... (10 km)."""
    name = key.rsplit("/", 1)[-1]
    m = re.match(r"([A-HJ-Z]{2})(\d{4})_", name)
    if m:
        e, n = square_origin(m.group(1))
        e += int(m.group(2)[:2]) * 1000
        n += int(m.group(2)[2:]) * 1000
        return e, n, e + 1000, n + 1000
    m = re.match(r"([A-HJ-Z]{2})(\d)(\d)(NE|NW|SE|SW)?_", name, re.I)
    if m:
        e, n = square_origin(m.group(1).upper())
        e += int(m.group(2)) * 10000
        n += int(m.group(3)) * 10000
        q = (m.group(4) or "").upper()
        if not q:
            return e, n, e + 10000, n + 10000
        e += 5000 if q[1] == "E" else 0
        n += 5000 if q[0] == "N" else 0
        return e, n, e + 5000, n + 5000
    return None


def tile_rank(key):
    """Best first: the national programme (50 cm, newest), then 50 cm phases, then 1 m phases."""
    if "national-lidar-programme" in key:
        return 0
    return 1 if "50CM" in key.upper() else 2


# ---- downloads ----------------------------------------------------------------------------------

def get(url, path=None, tries=4, data=None, timeout=300, what=None):
    """A download (to path, or returned). what: the words for the menu while it comes ("OpenStreetMap"):
    the megabytes so far, and the retries."""
    for k in range(tries):
        try:
            if what and k:
                say(0, "%s: trying again (%d of %d)" % (what, k + 1, tries))
            rq = urllib.request.Request(url, data=data, headers={"User-Agent": UA})
            with urllib.request.urlopen(rq, timeout=timeout) as r:
                if path is None and not what:
                    return r.read()
                tmp = (path or os.devnull) + ".part" if path else None
                chunks, got, t = [], 0, 0.0
                f = open(tmp, "wb") if tmp else None
                try:
                    while True:
                        b = r.read(1 << 18)
                        if not b:
                            break
                        got += len(b)
                        if f:
                            f.write(b)
                        else:
                            chunks.append(b)
                        if what and time.time() - t > 0.5:
                            t = time.time()
                            say(0, "%s: %.1f MB in" % (what, got / 1e6))
                finally:
                    if f:
                        f.close()
                if not path:
                    return b"".join(chunks)
                os.replace(tmp, path)
                return True
        except urllib.error.HTTPError as ex:
            if ex.code in (403, 404):
                return None
            time.sleep(3 * 2 ** k)
        except Exception:  # noqa: BLE001
            time.sleep(3 * 2 ** k)
    raise Failed("couldn't download " + url)


def srsp_index(cache):
    """Every LiDAR DTM tile in the portal's open bucket (listed once a month into the cache)."""
    os.makedirs(cache, exist_ok=True)
    path = os.path.join(cache, "srsp_index.json")
    if os.path.exists(path) and time.time() - os.path.getmtime(path) < 30 * 86400:
        return json.load(open(path))
    keys = []
    for prefix in SRSP_PREFIXES:
        token = None
        while True:
            q = "?list-type=2&prefix=" + urllib.parse.quote(prefix)
            if token:
                q += "&continuation-token=" + urllib.parse.quote(token)
            x = get(SRSP + q, what="listing Scotland's LiDAR survey (once a month)")
            if x is None:
                break
            x = x.decode("utf8")
            keys += [k for k in re.findall(r"<Key>([^<]*)</Key>", x) if k.lower().endswith(".tif")]
            m = re.search(r"<NextContinuationToken>([^<]*)<", x)
            if not m:
                break
            token = m.group(1)
    index = [{"key": k, "box": tile_box(k), "rank": tile_rank(k)} for k in keys if tile_box(k)]
    json.dump(index, open(path, "w"))
    return index


# ---- the ground's heights -----------------------------------------------------------------------

def sample_tile(arr, tie_e, tie_n, px, E, N, py=None):
    """Bilinear heights of a GeoTIFF array at real (E, N); NaN where off it or on no-data. px, py: its pixel's
    width and height (Copernicus' pixels are wider than tall in degrees, north of 50 degrees)."""
    py = px if py is None else py
    c = (E - tie_e) / px - 0.5
    r = (tie_n - N) / py - 0.5
    ok = (c >= 0) & (c < arr.shape[1] - 1) & (r >= 0) & (r < arr.shape[0] - 1)
    out = np.full(E.shape, np.nan, np.float32)
    if not ok.any():
        return out
    ci, ri = np.floor(c[ok]).astype(np.int64), np.floor(r[ok]).astype(np.int64)
    tc, tr = (c[ok] - ci).astype(np.float32), (r[ok] - ri).astype(np.float32)
    a, b, cc, d = arr[ri, ci], arr[ri, ci + 1], arr[ri + 1, ci], arr[ri + 1, ci + 1]
    v = (a * (1 - tc) + b * tc) * (1 - tr) + (cc * (1 - tc) + d * tc) * tr
    bad = (a <= NODATA) | (b <= NODATA) | (cc <= NODATA) | (d <= NODATA)
    out[ok] = np.where(bad, np.nan, v)
    return out


def grid_rows(plan, r0, r1):
    """The real (E, N) of the game grid's 1 m blocks' middles in rows r0..r1 (row 0 north)."""
    W = int(plan.size)
    ge = plan.e0 + np.arange(W) + 0.5
    gn = plan.n1 - (np.arange(r0, r1) + 0.5)
    GE, GN = np.meshgrid(ge, gn)
    return plan.real(GE, GN)


def survey(plan, cache, seed, progress):
    """The game grid's 1 m heights (sum, count as Tools/map/fetch_lidar.py writes them) and the sources used."""
    W = int(plan.size)
    S = np.zeros((W, W), np.float32)
    C = np.zeros((W, W), np.uint8)
    used = set()
    index = srsp_index(os.path.join(cache, "lidar"))
    want = [t for t in index if t["box"][0] < plan.re1 and t["box"][2] > plan.re0 and t["box"][1] < plan.rn1 and t["box"][3] > plan.rn0]
    want.sort(key=lambda t: (t["rank"], t["key"]))
    tiles_dir = os.path.join(cache, "lidar", "tiles")
    os.makedirs(tiles_dir, exist_ok=True)
    for k, t in enumerate(want):
        progress(10 + 45 * k / max(1, len(want)), "LiDAR tile %d of %d" % (k + 1, len(want)))
        path = os.path.join(tiles_dir, t["key"].rsplit("/", 1)[-1])
        if not os.path.exists(path) and get(SRSP + t["key"], path, what="LiDAR tile %d of %d" % (k + 1, len(want))) is None:
            continue
        im = Image.open(path)
        arr = np.array(im, dtype=np.float32)
        tie, sc = im.tag_v2.get(33922), im.tag_v2.get(33550)
        if not tie or not sc:
            continue
        # The game rows this tile can reach.
        e0, n0, e1, n1 = t["box"]
        ge0, gn1 = plan.squash(e0, n1)
        ge1, gn0 = plan.squash(e1, n0)
        r0 = max(0, int(math.floor(plan.n1 - gn1)) - 1)
        r1 = min(W, int(math.ceil(plan.n1 - gn0)) + 1)
        for rb in range(r0, r1, 512):
            re_ = min(r1, rb + 512)
            E, N = grid_rows(plan, rb, re_)
            v = sample_tile(arr, float(tie[3]), float(tie[4]), float(sc[0]), E, N, float(sc[1]))
            new = ~np.isnan(v) & (C[rb:re_] == 0)
            if new.any():
                S[rb:re_][new] = v[new]
                C[rb:re_][new] = 1
                used.add("national" if t["rank"] == 0 else "phases")
        del arr
    gap = C == 0
    if gap.any():
        progress(56, "filling %.0f%% of the square from Copernicus (30 m)" % (100 * gap.mean()))
        # The survey fades into the fill over SEAM metres beside each gap, so no step shows where they meet.
        t = seam_fade(gap)
        fill = copernicus(plan, cache, t < 1)
        if fill is not None:
            fill = fill + detail(fill.shape, seed)
            land = gap & ~np.isnan(fill)
            if land.any():
                S[land] = fill[land]
                C[land] = 1
                used.add("copernicus")
            edge = (t < 1) & ~gap & ~np.isnan(fill)
            S[edge] = t[edge] * S[edge] + (1 - t[edge]) * fill[edge]
    return S, C, used


SEAM = 100.0


def seam_fade(gap, cell=10):
    """0 in the gap, rising to 1 at SEAM metres from it: how much of the survey to keep beside a gap."""
    W = gap.shape[0]
    n = -(-W // cell)
    g = np.zeros((n * cell, n * cell), bool)
    g[:W, :W] = gap
    g = g.reshape(n, cell, n, cell).any(axis=(1, 3))
    d = np.full((n, n), np.inf, np.float32)
    d[g] = 0
    ring = g.copy()
    for k in range(1, int(SEAM / cell) + 2):
        grown = ring.copy()
        grown[1:] |= ring[:-1]; grown[:-1] |= ring[1:]
        grown[:, 1:] |= ring[:, :-1]; grown[:, :-1] |= ring[:, 1:]
        d[grown & np.isinf(d)] = k * cell
        ring = grown
    d = np.minimum(d, SEAM + cell)
    # Bilinear up to 1 m from the 10 m blocks' middles.
    x = (np.arange(W) + 0.5) / cell - 0.5
    i0 = np.clip(np.floor(x).astype(int), 0, n - 2)
    f = np.clip(x - i0, 0, 1).astype(np.float32)
    a = d[np.ix_(i0, i0)]; b = d[np.ix_(i0, i0 + 1)]; c = d[np.ix_(i0 + 1, i0)]; e = d[np.ix_(i0 + 1, i0 + 1)]
    u, v = f[None, :], f[:, None]
    D = (a * (1 - u) + b * u) * (1 - v) + (c * (1 - u) + e * u) * v
    t = np.clip((D - cell) / SEAM, 0, 1).astype(np.float32)
    t[gap] = 0
    return t


def copernicus(plan, cache, gap):
    """Copernicus GLO-30 heights over the game grid (NaN at sea: GLO-30 draws the sea at 0)."""
    W = int(plan.size)
    d = os.path.join(cache, "copernicus")
    os.makedirs(d, exist_ok=True)
    # The projection, every 100 m of game grid, read between.
    step = 100
    gs = np.arange(0, W + step, step)
    ge, gn = plan.e0 + gs, plan.n1 - gs
    GE, GN = np.meshgrid(ge, gn)
    RE, RN = plan.real(GE, GN)
    ll = np.array([[osgb_to_wgs(float(e), float(n)) for e, n in zip(re_, rn)] for re_, rn in zip(RE, RN)])
    tiles = {(math.floor(la), math.floor(lo)) for la, lo in ll.reshape(-1, 2)}
    arrays = []
    for lat, lon in sorted(tiles):
        ns, ew = ("N" if lat >= 0 else "S"), ("E" if lon >= 0 else "W")
        name = "%s%02d%s%03d.tif" % (ns, abs(lat), ew, abs(lon))
        path = os.path.join(d, name)
        if not os.path.exists(path) and get(COPERNICUS.format(ns=ns, lat=abs(lat), ew=ew, lon=abs(lon)), path, what="Copernicus 30 m heights") is None:
            continue
        im = Image.open(path)
        arrays.append((np.array(im, dtype=np.float32), im.tag_v2[33922], im.tag_v2[33550]))
    if not arrays:
        return None
    out = np.full((W, W), np.nan, np.float32)
    t = (np.arange(W) + 0.5) / step
    t0 = np.minimum(t.astype(int), len(gs) - 2)
    fr = (t - t0).astype(np.float32)
    for rb in range(0, W, 512):
        rows = slice(rb, min(W, rb + 512))
        if not gap[rows].any():
            continue
        ri, rf = t0[rows], fr[rows]

        def interp(g):
            a = g[np.ix_(ri, t0)]; b = g[np.ix_(ri, t0 + 1)]; c = g[np.ix_(ri + 1, t0)]; dd = g[np.ix_(ri + 1, t0 + 1)]
            u, v = fr[None, :], rf[:, None]
            return (a * (1 - u) + b * u) * (1 - v) + (c * (1 - u) + dd * u) * v
        lat, lon = interp(ll[..., 0]), interp(ll[..., 1])
        for arr, tie, sc in arrays:
            v = sample_tile(arr, float(tie[3]), float(tie[4]), float(sc[0]), lon, lat, float(sc[1]))
            have = ~np.isnan(v)
            out[rows][have] = v[have]
    out[out <= 0.6] = np.nan   # the sea
    return out


def detail(shape, seed, octaves=((64.0, 1.2), (24.0, 0.5), (8.0, 0.15))):
    """Small shape a 30 m survey can't see: smooth noise, (wavelength m, amplitude m) per octave, from the seed."""
    rng = np.random.default_rng(seed)
    H, W = shape
    out = np.zeros(shape, np.float32)
    for wl, amp in octaves:
        gh, gw = int(H / wl) + 3, int(W / wl) + 3
        g = rng.standard_normal((gh, gw)).astype(np.float32)
        r = np.arange(H) / wl
        c = np.arange(W) / wl
        r0, c0 = r.astype(int), c.astype(int)
        fr, fc = (r - r0).astype(np.float32), (c - c0).astype(np.float32)
        fr, fc = fr * fr * (3 - 2 * fr), fc * fc * (3 - 2 * fc)
        a = g[np.ix_(r0, c0)]; b = g[np.ix_(r0, c0 + 1)]; cc = g[np.ix_(r0 + 1, c0)]; d = g[np.ix_(r0 + 1, c0 + 1)]
        out += amp * ((a * (1 - fc) + b * fc) * (1 - fr[:, None]) + (cc * (1 - fc) + d * fc) * fr[:, None])
    return out


# ---- OpenStreetMap ------------------------------------------------------------------------------

def overpass_box(plan, spare=300.0):
    corners = [osgb_to_wgs(e, n) for e in (plan.re0 - spare, plan.re1 + spare) for n in (plan.rn0 - spare, plan.rn1 + spare)]
    lats, lons = [c[0] for c in corners], [c[1] for c in corners]
    return min(lats), min(lons), max(lats), max(lons)


def fetch_osm(plan, cache):
    """osm.json as Tools/map/fetch_osm.py writes it, from the Overpass API, on the game grid."""
    import fetch_osm as FO
    d = os.path.join(cache, "osm")
    raw = os.path.join(d, "raw")
    os.makedirs(raw, exist_ok=True)
    texts = [open(os.path.join(raw, f), encoding="utf8").read() for f in sorted(os.listdir(raw)) if f.endswith(".xml")]
    if not texts:
        s, w, n, e = overpass_box(plan)
        # Only what the map tools keep (Tools/map/fetch_osm.py KEEP: ways, burns, woods, buildings...), with
        # the nodes and member ways they need: a tenth of everything, and Overpass answers it far sooner.
        box = "(%f,%f,%f,%f)" % (s, w, n, e)
        q = "[out:xml][timeout:150];(" + "".join("nwr[\"%s\"]%s;" % (k, box) for k in FO.KEEP) + ");(._;>;);out body;"
        got = None
        for server, wait in zip(OVERPASSES, (150, 90)):
            try:
                say(0, "asking %s for the square's roads, burns and woods" % server.split("/")[2])
                got = get(server, os.path.join(raw, "overpass.xml"), tries=1, timeout=wait, what="OpenStreetMap",
                          data=urllib.parse.urlencode({"data": q}).encode())
            except Failed:
                got = None
            if got:
                break
        if not got:
            # (Overpass busy or unreachable: OpenStreetMap's own API, in pieces under its node limit.)
            k = max(2, int(math.ceil((plan.re1 - plan.re0) / 2500.0)))
            for i in range(k):
                for j in range(k):
                    if PROGRESS is not None:
                        PROGRESS.at(frac=(i * k + j) / float(k * k), what="Overpass is busy: OpenStreetMap's own map, piece %d of %d" % (i * k + j + 1, k * k), creep=False)
                    FO.fetch_box("https://api.openstreetmap.org/api/0.6/map?bbox={w},{s},{e},{n}", w + (e - w) * i / k, s + (n - s) * j / k,
                                 w + (e - w) * (i + 1) / k, s + (n - s) * (j + 1) / k, texts)
            for i, t in enumerate(texts):
                open(os.path.join(raw, "piece_%03d.xml" % i), "w", encoding="utf8").write(t)
        texts = [open(os.path.join(raw, f), encoding="utf8").read() for f in sorted(os.listdir(raw)) if f.endswith(".xml")]
    nodes, ways, rels = FO.parse(texts)
    grid = {}

    def pt(r):
        if r not in grid:
            la, lo, _ = nodes[r]
            grid[r] = tuple(round(v, 2) for v in plan.squash(*wgs_to_osgb(la, lo)))
        return grid[r]
    out_ways = []
    for wid, (tags, refs) in ways.items():
        if not any(k in tags for k in FO.KEEP):
            continue
        pts = [pt(r) for r in refs if r in nodes]
        if len(pts) >= 2:
            out_ways.append({"id": wid, "tags": tags, "pts": pts, "closed": len(refs) > 2 and refs[0] == refs[-1]})
    out_areas = []
    for rid, (tags, members) in rels.items():
        if tags.get("type") != "multipolygon" or not any(k in tags for k in FO.KEEP):
            continue
        rings = []
        for ref, role in members:
            if ref in ways:
                pts = [pt(r) for r in ways[ref][1] if r in nodes]
                if len(pts) >= 2:
                    rings.append({"role": role or "outer", "pts": pts})
        out_areas.append({"id": rid, "tags": tags, "rings": rings})
    out_nodes = [{"id": nid, "tags": tags, "pt": pt(nid)} for nid, (la, lo, tags) in nodes.items() if any(k in tags for k in FO.KEEP)]
    osm = {"credits": "(c) OpenStreetMap contributors, ODbL 1.0", "ways": out_ways, "relations": out_areas, "nodes": out_nodes}
    json.dump(osm, open(os.path.join(d, "osm.json"), "w"))
    return osm


# ---- the yard -----------------------------------------------------------------------------------

TRACKS = ("track", "unclassified", "service", "tertiary", "residential", "secondary", "road")


def find_yard(plan, heights, osm, radius=34.0):
    """(e, n, toward) on the game grid: the yard's middle and a point on the way out. Near the middle of
    the square, within 60 m of a track or road, level over its pad, dry, not in a wood or on a burn."""
    W = heights.shape[0]
    step = 10
    # Coarse heights every 10 m (the 1 m means' 10 m blocks).
    h = heights[: W // step * step, : W // step * step].reshape(W // step, step, W // step, step).mean(axis=(1, 3))
    n = h.shape[0]
    xs = plan.e0 + (np.arange(n) + 0.5) * step
    ys = plan.n1 - (np.arange(n) + 0.5) * step
    E, N = np.meshgrid(xs, ys)
    # Roughness of the pad: the spread of heights over its radius.
    r = int(radius // step)
    hp = np.pad(h, r, mode="edge")
    lo = np.full(h.shape, np.inf, np.float32)
    hi = np.full(h.shape, -np.inf, np.float32)
    for dj in range(-r, r + 1):
        for di in range(-r, r + 1):
            if di * di + dj * dj > r * r:
                continue
            v = hp[r + dj: r + dj + n, r + di: r + di + n]
            lo, hi = np.minimum(lo, v), np.maximum(hi, v)
    pad = np.where(np.isnan(hi - lo), np.inf, hi - lo)
    # The tracks and roads, on the 10 m grid (away from the square's edge).
    pts = []
    for w in osm["ways"]:
        if w["tags"].get("highway") in TRACKS:
            pts.extend(w["pts"])
    P = np.array(pts, np.float64).reshape(-1, 2)
    P = P[(P[:, 0] > plan.e0 + 300) & (P[:, 0] < plan.e1 - 300) & (P[:, 1] > plan.n0 + 300) & (P[:, 1] < plan.n1 - 300)]
    track = np.zeros(h.shape, bool)
    for e, nn in P:
        i, j = int((e - plan.e0) // step), int((plan.n1 - nn) // step)
        if 0 <= i < n and 0 <= j < n:
            track[j, i] = True
    # Burns: no yard on or right by one.
    bad = np.zeros(h.shape, bool)
    for w in osm["ways"]:
        if w["tags"].get("waterway") in ("river", "stream", "burn", "ditch", "drain"):
            for (e, nn) in w["pts"]:
                i, j = int((e - plan.e0) // step), int((plan.n1 - nn) // step)
                if 0 <= i < n and 0 <= j < n:
                    bad[max(0, j - 4): j + 5, max(0, i - 4): i + 5] = True
    mid = np.hypot(E - plan.ec, N - plan.nc) / (plan.size / 2.0)
    score = pad + 3.0 * mid + np.where(bad, 100.0, 0.0) + np.where(np.isnan(h), 1000.0, 0.0)
    if track.any():
        # Beside a track, not on it: some track 45 to 60 m away and none nearer.
        ring = np.zeros(h.shape, bool)
        close = np.zeros(h.shape, bool)
        R = 7
        tp = np.pad(track, R)
        for dj in range(-R, R + 1):
            for di in range(-R, R + 1):
                d = math.hypot(di, dj) * step
                v = tp[R + dj: R + dj + n, R + di: R + di + n]
                if d < 44:
                    close |= v
                elif d <= 62:
                    ring |= v
        score = score + np.where(ring & ~close, 0.0, 50.0)
    j, i = np.unravel_index(int(np.argmin(score)), score.shape)
    if not np.isfinite(score[j, i]):
        raise Failed("no level ground for a yard in this square")
    ye, yn = float(E[j, i]), float(N[j, i])
    if len(P) and score[j, i] < 50:
        k = int(np.argmin(np.hypot(P[:, 0] - ye, P[:, 1] - yn)))
        toward = [float(P[k, 0]), float(P[k, 1])]
    else:
        toward = [ye, yn - 100.0]   # (no track near: out to the south)
    return ye, yn, toward, float(pad[j, i])


# ---- the bake -----------------------------------------------------------------------------------

def request(plan, args, ident, yard):
    req = json.load(open(os.path.join(MAP_TOOLS, "estate.json")))
    req["id"], req["name"] = ident, args.name
    req["about"] = "A map baked by the map baker (Tools/mapbaker/bake.py): %s." % args.name
    req["seed"] = args.seed
    req["field"].update({"e0": int(plan.e0), "e1": int(plan.e1), "n0": int(plan.n0), "n1": int(plan.n1)})
    ye, yn, toward, _ = yard
    req["sites"] = {"about": "The yard the map baker chose (game grid metres).",
                    "yard": {"e": round(ye, 1), "n": round(yn, 1), "radius": 34, "blend": 14,
                             "start": {"toward": [round(toward[0], 1), round(toward[1], 1)], "back": 4}}}
    req.pop("extraWays", None)
    return req


def credits(used):
    out = []
    if "national" in used or "phases" in used:
        out.append("Ground: Scottish Government, LiDAR for Scotland (Scottish Remote Sensing Portal), Open Government Licence v3.0")
    if "copernicus" in used:
        out.append("Ground: Copernicus DEM GLO-30, ESA (with detail generated by the map baker)")
    out.append("Tracks, roads, burns, woods, buildings: (c) OpenStreetMap contributors, ODbL 1.0")
    if "canopy" in used:
        out.append("Trees: canopy heights from Meta and World Resources Institute, High Resolution Canopy Height Maps (2024), CC BY 4.0")
    if "weather" in used:
        out.append(WEATHER_CREDIT)
    return out


WEATHER_CREDIT = ("Weather: ERA5 hourly reanalysis (Hersbach et al. 2020), Copernicus Climate Change Service, ECMWF, "
                  "via Open-Meteo's open data, CC BY 4.0")


def fetch_weather(pack, lat, lon, cache):
    """The place's real weather, hour by hour for 1975-1989 (Tools/mapbaker/fetch_records.py, about a minute),
    into <pack>/Weather/records.bin: the game's weather follows it (Docs/Weather.md "Real weather records").
    True if it came. A map without one still plays, on Dead Iron's made-up weather."""
    try:
        run_tool(os.path.join(HERE, "fetch_records.py"), ["--lat", "%.4f" % lat, "--lon", "%.4f" % lon,
                 "--out", os.path.join(pack, "Weather", "records.bin"), "--cache", os.path.join(cache, "weather")],
                 "the weather records")
        return True
    except Failed as e:
        print("  (no weather records: %s; the map plays on the made-up weather)" % e, flush=True)
        return False


NOMINATIM = "https://nominatim.openstreetmap.org/search?format=json&countrycodes=gb&limit=1&q="


def grid_ref(text):
    """(e, n) of a National Grid reference ("NO 150 910", "NO1509", "nn 80 20"), else None."""
    m = re.match(r"^\s*([A-HJ-Za-hj-z]{2})\s*(\d+)\s*(\d*)\s*$", text)
    if not m:
        return None
    d = m.group(2) + m.group(3)
    if len(d) % 2 or not 2 <= len(d) <= 10:
        return None
    k = len(d) // 2
    e0, n0 = square_origin(m.group(1).upper())
    unit = 10 ** (5 - k)
    return e0 + (int(d[:k]) + 0.5) * unit, n0 + (int(d[k:]) + 0.5) * unit


def find_place(text):
    """(e, n, what) for what a player typed: a grid reference, "lat, lon", or a place's name (OpenStreetMap's
    Nominatim, Britain only)."""
    g = grid_ref(text)
    if g:
        return g[0], g[1], text.strip().upper()
    m = re.match(r"^\s*(-?\d+(?:\.\d+)?)\s*[, ]\s*(-?\d+(?:\.\d+)?)\s*$", text)
    if m:
        lat, lon = float(m.group(1)), float(m.group(2))
        e, n = wgs_to_osgb(lat, lon)
        return e, n, "%.4f, %.4f" % (lat, lon)
    got = get(NOMINATIM + urllib.parse.quote(text.strip()), tries=2)
    hits = json.loads(got or b"[]")
    if not hits:
        raise Failed("couldn't find %s: try a nearby village, a grid reference (NO 150 910) or latitude, longitude" % text.strip())
    e, n = wgs_to_osgb(float(hits[0]["lat"]), float(hits[0]["lon"]))
    return e, n, hits[0].get("display_name", text).split(",")[0]


def bake(args):
    global PROGRESS
    PROGRESS = Progress()
    try:
        return _bake(args)
    finally:
        PROGRESS.done = True
        PROGRESS = None


def _bake(args):
    P = PROGRESS
    P.begin(0, "looking up %s" % (getattr(args, "find", "") or "the place"))
    if getattr(args, "find", ""):
        e, n, what = find_place(args.find)
        args.place = args.place or what
        say(1, "found %s: BNG %.0f, %.0f" % (what, e, n))
    elif args.lat is not None and args.lon is not None:
        e, n = wgs_to_osgb(args.lat, args.lon)
    elif args.e is not None and args.n is not None:
        e, n = args.e, args.n
    else:
        raise Failed("give the place as --find, --lat --lon or --e --n")
    if not (0 <= e < 700000 and 0 <= n < 1300000):
        raise Failed("that place isn't in Britain (the map baker works on the British National Grid)")
    plan = Plan(e, n, args.size, args.shorten)
    ident = args.id or ident_from(args.name)
    out = os.path.join(args.out, ident)
    cache = os.path.join(args.cache, "%d_%d_%d_%g" % (plan.ec, plan.nc, plan.size, plan.k))
    work = os.path.join(cache, "work")
    os.makedirs(os.path.join(cache, "lidar"), exist_ok=True)
    say(2, "the square: %.0f km across, centred at BNG %d, %d%s" % (plan.size / 1000, plan.ec, plan.nc,
        "" if plan.k == 1 else ", shortened to %g" % plan.k))

    P.begin(1, "the square's roads, tracks, burns and woods")
    osm = fetch_osm(plan, cache)
    P.at(1.0, "%d ways" % len(osm["ways"]))

    P.begin(2, "finding the survey tiles")
    S, C, used = survey(plan, args.cache, args.seed, lambda pct, what: P.at(frac=(pct - 10) / 50.0, what=what, creep=False))
    if not C.any():
        raise Failed("no survey covers this square")
    np.savez(os.path.join(cache, "lidar", "survey_1m.npz"), sum=S, count=C, e0=plan.e0, n1=plan.n1, missing=np.array([]))
    heights = np.where(C > 0, S, np.nan).astype(np.float32)
    P.at(1.0, "the survey: %.0f%% of the square, from %s" % (100 * (C > 0).mean(), ", ".join(sorted(used))))

    P.begin(3, "level ground beside a track near the middle")
    yard = find_yard(plan, heights, osm)
    P.at(1.0, "the yard: BNG %.0f, %.0f (%.1f m of fall across its pad before levelling)" % (yard[0], yard[1], yard[3]))
    del S, C, heights

    req = request(plan, args, ident, yard)
    os.makedirs(work, exist_ok=True)
    req_path = os.path.join(work, "request.json")
    json.dump(req, open(req_path, "w"), indent=1)
    tmp = out + ".baking"
    shutil.rmtree(tmp, ignore_errors=True)
    P.begin(4, "burns, tracks, bridges, fords, softness (a few minutes)")
    run_tool("build_ground.py", [req_path, "--cache", cache, "--out", tmp], "the ground builder")
    # Whole and sound, in colours a real ground's (no hole, pit or spike; Tools/mapbaker/check_pack_ground.py):
    # else no map, rather than one drawn with holes or a dark hillside.
    P.at(what="checking the ground for holes")
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    import check_pack_ground
    bad = check_pack_ground.check(tmp, out=lambda line: print(line, flush=True))
    if bad:
        raise Failed("the ground isn't sound: " + "; ".join(bad))

    used.add("canopy")
    lat, lon = osgb_to_wgs(plan.ec, plan.nc)
    mp = {"format": 1, "id": ident, "name": args.name,
          "about": "%.0f km of %s%s, baked %s" % (plan.size / 1000, args.place or args.name,
                                                  "" if plan.k == 1 else " shortened to %g" % plan.k, time.strftime("%Y-%m-%d")),
          "level": "/Game/Maps/Baked", "offered": True, "baked": True, "seed": args.seed, "shorten": plan.k,
          "place": {"e": plan.ec, "n": plan.nc, "lat": round(lat, 5), "lon": round(lon, 5), "size": plan.size},
          "credits": credits(used)}
    json.dump(mp, open(os.path.join(tmp, "map.json"), "w"), indent=1)

    # A few places and finds (sparse: real ruins, fanks and lone buildings from OpenStreetMap, seeded finds
    # by the tracks), before the trees so they keep out of them.
    P.begin(5, "a few ruins, fanks and lone buildings")
    run_tool(os.path.join(HERE, "make_places.py"), ["--pack", tmp, "--osm", os.path.join(cache, "osm", "osm.json"),
             "--seed", str(args.seed), "--shorten", "%g" % plan.k], "the places")
    # The trees and ground plants: the estate's tools on the pack (the estate's models and plants, placed
    # from the canopy map and the pack's own ground and seed).
    canopy = os.path.join(cache, "canopy_2m.npy")
    for step, what, tool in ((6, "trees", "make_trees.py"), (7, "ground plants", "make_foliage.py")):
        P.begin(step, "starting")
        if tool == "make_foliage.py":
            # The ground types first (environment plan E1, Docs/GroundTypes.md): what every 2 m of open country is,
            # from the lie of the land, as on the estate; the plants, rocks and the ground's look read them. With them
            # the trails (motorbikes M5, Docs/Trails.md): OpenStreetMap's paths and the sheep trails the rules wear
            # over the hill, their burn crossings and jumps (a built lip raises the ground), stamped into the types.
            run_tool("make_trails.py", ["--pack", tmp, "--osm", os.path.join(cache, "osm", "osm.json"), "--canopy-file", canopy,
                                        "--chm-cache", os.path.join(args.cache, "canopy"), "--no-preview"], "the ground types and trails")
            P.at(0.4, "starting")
        run_tool(tool, ["--pack", tmp, "--canopy-file", canopy, "--chm-cache", os.path.join(args.cache, "canopy")], what)
    # The estate's terrain pass on the pack (16 Dec 2026): rocks, the walls and fences (OpenStreetMap's and the
    # plantation's deer fence and in-bye head dyke the ground implies), and the ground's look as the estate's:
    # the layer weights with their ecotones and the macro picture (ADIBakedGround reads them).
    P.begin(8, "rocks")
    run_tool("make_rocks.py", ["--pack", tmp], "the rocks and dead wood")
    P.at(0.3, "walls and fences")
    run_tool("make_barriers.py", ["--pack", tmp, "--osm", os.path.join(cache, "osm", "osm.json"), "--no-ruins"], "the walls and fences")
    # The story scenes and landmarks (environment plan E6, Docs/EstateScenes.md): culvert ends, the power line to
    # the yard, fanks, peat banks, grouse butts, log stacks, farm junk, a trig point, standing stones, a bothy.
    P.at(0.5, "fanks, poles and bothies")
    run_tool("make_scenes.py", ["--pack", tmp, "--no-preview"], "the scenes")
    P.at(0.6, "the ground's colours")
    ground_look(tmp)
    # The off-road places (environment plan E5, Docs/Episodes.md): wild sites for the director, each with
    # its going rated and always a way round the hard stretch.
    P.at(0.9, "the off-road places")
    run_tool("make_episodes.py", ["--pack", tmp, "--no-preview"], "the off-road places")
    # The wildlife's homes (environment plan E7, Docs/Wildlife.md): sheep on the in-bye, deer on the hill and at the
    # wood edges, grouse in the heather, birds of prey's ranges, crows, gulls, geese and the midges' burns and bog.
    P.at(0.95, "the wildlife")
    run_tool("make_wildlife.py", ["--pack", tmp], "the wildlife")
    P.begin(9, "the place's real weather")
    if fetch_weather(tmp, lat, lon, args.cache):
        used.add("weather")
        mp["credits"] = credits(used)
        json.dump(mp, open(os.path.join(tmp, "map.json"), "w"), indent=1)
    P.at(0.9, "the credits, then into place")
    meta = json.load(open(os.path.join(tmp, "estate_ground.json")))
    meta["credits"] = ". ".join(credits(used)) + "."
    json.dump(meta, open(os.path.join(tmp, "estate_ground.json"), "w"), indent=1)
    shutil.rmtree(out, ignore_errors=True)
    os.replace(tmp, out)
    P.at(1.0, "done")
    with P.lock:
        P.done = True
        print("BAKE DONE " + out, flush=True)
    return out


def ground_look(pack, px=2048):
    """Weights_A.png, Weights_B.png and Macro.png into the pack: Tools/map/make_terrain.py's layer weights
    (the natural ground grown into its neighbours over a 10-20 m ecotone, its edge pushed about by noise) and
    its macro picture (heather on the knolls, bracken on the drained lower slopes, wet hollows, big swathes of
    lighter and darker), px pixels over the field (2048: about 5 m a pixel on a 10 km map; kept small, as a
    joining player fetches the pack)."""
    import make_terrain as MT
    meta, H, K, _ = MT.load_field(pack)
    Ty = MT.GT.read(pack)   # (the ground types, when the pack has them: Docs/GroundTypes.md)
    W = MT.layer_weights(K, seed=int(meta.get("seed", 11) or 11), Ty=Ty)
    MT.WEIGHT_PX = px
    MT.weight_maps(pack, W)
    MT.MACRO_PX = px // 2   # (swathes tens of metres across: 1024 px is plenty, and a third of the bytes)
    MT.macro_map(pack, meta, H, K, Ty=Ty)


def run_tool(tool, argv, what):
    """One of Tools/map's tools, its output indented under the baker's as it comes, its latest line the
    menu's "what now"."""
    p = subprocess.Popen([sys.executable, "-I", "-u", os.path.join(MAP_TOOLS, tool)] + argv,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
    last = []
    for line in p.stdout:
        line = line.rstrip()
        if not line:
            continue
        print("  " + line, flush=True)
        last = (last + [line])[-20:]
        if PROGRESS is not None:
            short = re.sub(r"\s+", " ", re.sub(r"^\d\d:\d\d:\d\d\s+", "", line.strip()))
            PROGRESS.at(what=short[:70] + ("..." if len(short) > 70 else ""))
    p.wait()
    if p.returncode != 0:
        raise Failed(what + " stopped: " + (last or ["?"])[-1])


def ident_from(name):
    out = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")[:40].strip("-")
    return out or "map"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--name", required=True)
    ap.add_argument("--place", default="", help="what the player typed, for the map's description")
    ap.add_argument("--id", default="")
    ap.add_argument("--find", default="", help="a place's name, a grid reference or \"lat, lon\" (what the player typed)")
    ap.add_argument("--lat", type=float)
    ap.add_argument("--lon", type=float)
    ap.add_argument("--e", type=float)
    ap.add_argument("--n", type=float)
    ap.add_argument("--size", type=int, default=6000)
    ap.add_argument("--shorten", type=float, default=1.0)
    ap.add_argument("--seed", type=int, default=0)
    ap.add_argument("--out", default=os.path.join(REPO, "Saved", "Maps"))
    ap.add_argument("--cache", default=os.path.join(REPO, "Saved", "MapBakerCache"))
    args = ap.parse_args(argv)
    if not args.seed:
        args.seed = int(time.time()) % 1000000007
    try:
        bake(args)
        return 0
    except Failed as e:
        print("BAKE FAILED " + str(e), flush=True)
        return 1
    except Exception as e:  # noqa: BLE001
        print("BAKE FAILED %s: %s" % (type(e).__name__, e), flush=True)
        return 1


if __name__ == "__main__":
    sys.exit(main())

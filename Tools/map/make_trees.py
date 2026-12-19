#!/usr/bin/env python3
"""The estate's trees, every one where the canopy map says a tree stands: the Sitka spruce plantations
up the west side and over the spine, the larch and pine compartments in them, the oak, birch and hazel
of Saddell Glen, the alder and willow along the burns, the lone rowans and hawthorns on the open hill,
and the sycamores and ash round the yard.

    python3 -I Tools/map/make_trees.py                (placement + models; fetches the canopy map once, ~220 MB)
    python3 -I Tools/map/make_trees.py --models-only  (just the tree meshes, into build/map/trees: run on the PC)
    python3 -I Tools/map/make_trees.py --placement-only (the trees again, the models as trees.json lists them)

Copied from torque-shed-ue's Tools/make_trees.py (the person's own repository, commit 456b80e, copy
only) and changed for a 10 km open map instead of a road: placement for the whole field, the estate's
own ground and classes, Kintyre's species, and plain-C++-readable chunk files. The models are
torque-shed-ue's Tools/tree_models.py (copied verbatim to Tools/env/torque_shed/tree_models.py).

Where the trees are: Meta and the World Resources Institute's 1 m canopy height map (from satellite
pictures and lidar, CC BY 4.0, https://registry.opendata.aws/dataforgood-fb-forests/). Its tiles are
cached in build/canopy.

    1. The canopy is sampled onto the estate's 2 m grid (properly projected: British National Grid to
       WGS84 to the map's Web Mercator pixels), keeping the tallest canopy in each 2 m square.
    2. Trees: the crowns' tops (local peaks, by size) first, then the rest of the canopy filled on
       hexagonal lattices spaced by the crowns' size where no crown is yet, so a plantation is as
       dense as a plantation and a lone tree is one tree. Felled compartments (forest with no canopy)
       stay open, as they are on the ground: brash and young restock (make_foliage.py).
    3. Species from the ground: the plantations (class forest) in compartments a few hundred metres
       across, mostly Sitka spruce, some larch and pine, broadleaves along their burns; the woods
       (class wood) Atlantic oakwood low down, birch higher; alder and willow by the water; open-hill
       trees small and wind-bent; shelter trees by the yard and the road at the foot of the glen.
    4. Each tree stands on the ground exactly as drawn (the ground contract), its foot sunk below the
       lowest ground under its trunk; never on a track, road, yard, ford or burn bed, nor within a
       couple of metres of one.

Writes:
    Data/Maps/Estate/Trees/trees.json      the models (index = the files' model byte), counts, credits
    Data/Maps/Estate/Trees/t_<i>_<j>.bin   the trees of 1 km chunk (i, j), format DIT1 below
    build/map/trees/SM_Tree_<sp>_<n>.glb   the models (Nanite in Unreal), their far versions
                                           SM_TreeFar_<sp>_<n> and bare winter versions SM_Tree_<sp>_<n>_bare
    build/map/preview/trees.png            a picture of them

DIT1 (little-endian; read by Source/DeadIron/Sim/Foliage/EstateTrees.cpp):
    "DIT1", u32 count, u16 model count (trees.json), u16 0, then count records of 10 bytes, sorted by
    model then north to south:
        u16 x, u16 z    in 2 cm from the chunk's north-west corner (sim x east, z south)
        u16 y           the foot, cm above estate_ground.json's baseHeight
        u8 model        index into trees.json "models"
        u8 yaw          x 360/256 degrees, about Unreal's up, from the model's own frame
        u8 scale        x 1/128 (the model's size times this)
        u8 flags        bit 0: a solid trunk (an obstacle for the trucks and a winch anchor)

Numpy only (and network access the first time, for the canopy tiles).
"""
import argparse, json, math, os, struct, sys, time, urllib.request, zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "Tools", "env", "torque_shed"))
import foliage_land as FL   # noqa: E402
import forester             # noqa: E402  (the woods' management: Docs/Forest.md)
import geo                  # noqa: E402

OUT = os.path.join(FL.ESTATE, "Trees")
MODELS = os.path.join(REPO, "build", "map", "trees")
PREVIEW = os.path.join(REPO, "build", "map", "preview")

CHM_URL = "https://dataforgood-fb-data.s3.amazonaws.com/forests/v1/alsgedi_global_v6_float/chm/%s.tif"
CHM_ZOOM = 9
WORLD_M = 40075016.685578488
TREE_MIN = 3.0          # canopy this tall (m) or more is a tree's
RESTOCK = (1.5, 3.0)    # in a plantation, canopy this tall is young restock (small spruce, sparser)
EDGE_RIM_M = 12.0       # m: a wood's rim, canopy this near open ground (trees keep their own height there)
EDGE_OPEN_M = 20.0      # m: open ground at least this wide counts as the open beside a wood's rim
EDGE_SCRUB_M = 20.0     # m: young growth (RESTOCK tall) this near a wood, outside the plantations, is planted
SPACING = 1.0           # multiplies the gaps between trees (more trees: less than 1)
ANCHOR_TRUNK = 0.07     # a trunk this thick (radius, m) or more is solid: trucks hit it, winches go round it
CREDIT = ("Trees: canopy heights from Meta and World Resources Institute, High Resolution Canopy Height Maps "
          "(2024), CC BY 4.0, https://registry.opendata.aws/dataforgood-fb-forests/")

# The models: species and how many variants of each (tree_models.make). A veteran of each big
# broadleaf as its last model (the tallest field and glen trees). Bare winter cuts of the broadleaves'
# near models (tree_models.Mesh.season_cut), swapped in while the leaves are down.
VARIANTS = {"spruce": 3, "larch": 3, "pine": 3, "oak": 3, "birch": 3, "ash": 3, "sycamore": 3, "beech": 2,
            "alder": 3, "willow": 3, "rowan": 3, "hazel": 3, "holly": 2, "hawthorn": 3, "snag": 3}
VETERANS = ("oak", "ash", "beech", "sycamore")
SEASON_CUTS = (("_bare", 1.0),)
CONIFERS = ("spruce", "larch", "pine", "snag")
# (17 Dec, E4) "snag": a dead standing spruce, the spruce models with every needle taken off (forester.py puts
# them in tall timber and round the windblow). Its scanned stand-in is the Megaplants dead pine.

# Plantation compartments: what each is planted with (Kintyre's forests are mostly Sitka spruce; the
# Japanese larch among them, some lodgepole and Scots pine, and the odd compartment of birch and rowan
# come back where larch was felled).
COMPARTMENT_M = 320.0
COMPARTMENT_EDGE_M = 7.0   # m: how far off its place a tree reads its compartment (the crops' edges interleave)
COMPARTMENTS = (("spruce", 0.74), ("larch", 0.1), ("pine", 0.09), ("broad", 0.07))

# East of the Great Glen (Deeside, Speyside, the Cairngorms, Atholl, the Angus glens) the woods are the
# old Caledonian pinewood: Scots pine with birch and rowan, juniper under them, and the plantations are
# far more pine than on the wet west coast. A baked map there (map.json's region, set from where it is:
# region_of) uses these instead of Kintyre's.
EAST_COMPARTMENTS = (("pine", 0.5), ("spruce", 0.3), ("larch", 0.12), ("broad", 0.08))
EAST_WOOD_LOW = (("birch", 0.38), ("pine", 0.3), ("rowan", 0.1), ("alder", 0.06), ("oak", 0.05), ("hazel", 0.04),
                 ("hawthorn", 0.04), ("ash", 0.03))
EAST_WOOD_HIGH = (("pine", 0.5), ("birch", 0.38), ("rowan", 0.12))
EAST_OPEN = (("birch", 0.38), ("pine", 0.24), ("rowan", 0.22), ("hawthorn", 0.08), ("willow", 0.05), ("oak", 0.03))


def region_of(e, n):
    """'east' for the central and eastern Highlands (east of the Great Glen, north of the Highland
    Boundary Fault, roughly), else 'west' (Kintyre's rules, which suit the west coast and the south)."""
    if n < 740000 or n > 900000 or e > 420000:
        return "west"
    glen = 210000 + (n - 774000) * 0.79      # Fort William (210000, 774000) to Inverness (266000, 845000)
    return "east" if e > glen + 8000 else "west"



# --- The canopy map --------------------------------------------------------------------------------

def quadkey(tx, ty, zoom=CHM_ZOOM):
    out = ""
    for i in range(zoom, 0, -1):
        m = 1 << (i - 1)
        out += str((1 if tx & m else 0) + (2 if ty & m else 0))
    return out


class Tiff:
    """A striped, deflated, byte-a-pixel BigTIFF (as the canopy tiles are), read a row at a time
    (torque-shed-ue's make_trees.Tiff)."""

    def __init__(self, path):
        self.f = open(path, "rb")
        h = self.f.read(16)
        assert h[:4] == b"II+\x00", "not a little-endian BigTIFF"
        self.f.seek(struct.unpack_from("<Q", h, 8)[0])
        cnt = struct.unpack("<Q", self.f.read(8))[0]
        ifd = self.f.read(cnt * 20)
        types = {3: "H", 4: "I", 16: "Q"}
        tags = {}
        for k in range(cnt):
            tag, typ = struct.unpack_from("<HH", ifd, k * 20)
            n = struct.unpack_from("<Q", ifd, k * 20 + 4)[0]
            if typ not in types:
                continue
            fmt = "<%d%s" % (n, types[typ])
            nb = struct.calcsize(fmt)
            if nb <= 8:
                vals = struct.unpack_from(fmt, ifd, k * 20 + 12)
            else:
                here = self.f.tell()
                self.f.seek(struct.unpack_from("<Q", ifd, k * 20 + 12)[0])
                vals = struct.unpack(fmt, self.f.read(nb))
                self.f.seek(here)
            tags[tag] = vals
        self.width = tags[256][0]
        self.rps = tags.get(278, (1,))[0]
        self.offsets, self.counts = tags[273], tags[279]
        self.pred = tags.get(317, (1,))[0]
        assert tags.get(259, (8,))[0] in (8, 32946) and tags.get(258, (8,))[0] == 8
        self._strip = (-1, None)

    def row(self, y):
        k = y // self.rps
        if self._strip[0] != k:
            self.f.seek(self.offsets[k])
            a = np.frombuffer(zlib.decompress(self.f.read(self.counts[k])), np.uint8).reshape(-1, self.width)
            if self.pred == 2:
                a = np.cumsum(a, axis=1, dtype=np.uint8)
            self._strip = (k, a)
        return self._strip[1][y - k * self.rps]


def chm_tile(cache, tx, ty):
    key = quadkey(tx, ty)
    path = os.path.join(cache, key + ".tif")
    if not os.path.exists(path):
        os.makedirs(cache, exist_ok=True)
        print("fetching canopy tile %s (up to 150 MB)" % key, flush=True)
        req = urllib.request.Request(CHM_URL % key, headers={"User-Agent": "DeadIronUE make_trees"})
        with urllib.request.urlopen(req, timeout=900) as r, open(path + ".part", "wb") as f:
            while True:
                b = r.read(1 << 20)
                if not b:
                    break
                f.write(b)
        os.replace(path + ".part", path)
    return Tiff(path)


def mercator_pixels(est, step=100.0, shorten=1.0):
    """Functions (x, z) -> the canopy map's global pixel (column, row), from an exact projection on a
    lattice every `step` m, bilinear between (British National Grid is smooth: well under a pixel).
    shorten: a baked map's squash (Tools/mapbaker/bake.py): game metres x are x / shorten real ones."""
    o = est.meta["origin"]
    lx = np.arange(est.x0 - step, est.x0 + (est.nx - 1) * est.cell + 2 * step, step)
    lz = np.arange(est.z0 - step, est.z0 + (est.nz - 1) * est.cell + 2 * step, step)
    px = WORLD_M / (1 << CHM_ZOOM) / 65536
    GX = np.zeros((len(lz), len(lx))); GY = np.zeros((len(lz), len(lx)))
    for b, z in enumerate(lz):
        for a, x in enumerate(lx):
            lat, lon = geo.osgb_to_wgs(o["e"] + x / shorten, o["n"] - z / shorten)
            s = math.sin(math.radians(lat))
            GX[b, a] = (lon + 180) / 360 * WORLD_M / px
            GY[b, a] = (0.5 - math.log((1 + s) / (1 - s)) / (4 * math.pi)) * WORLD_M / px

    def at(x, z):
        fa = (np.asarray(x) - lx[0]) / step; fb = (np.asarray(z) - lz[0]) / step
        a = np.clip(np.floor(fa).astype(np.int64), 0, len(lx) - 2); b = np.clip(np.floor(fb).astype(np.int64), 0, len(lz) - 2)
        u = fa - a; v = fb - b

        def bl(G):
            return (G[b, a] * (1 - u) + G[b, a + 1] * u) * (1 - v) + (G[b + 1, a] * (1 - u) + G[b + 1, a + 1] * u) * v
        return bl(GX), bl(GY)
    ground_px = px * math.cos(math.radians(geo.osgb_to_wgs(o["e"], o["n"])[0]))
    return at, ground_px * shorten     # (game metres a pixel)


def sample_canopy(est, cache, shorten=1.0):
    """The canopy's height (m, u8) at each grid point: the tallest pixel within the point's 2 m square."""
    at, gpx = mercator_pixels(est, shorten=shorten)
    # The map's pixels the field covers (with a margin), read into memory once.
    cx, cy = at(np.array([est.x0, est.x0, -est.x0, -est.x0]), np.array([est.z0, -est.z0, est.z0, -est.z0]))
    c0, c1 = int(cx.min()) - 8, int(cx.max()) + 9
    r0, r1 = int(cy.min()) - 8, int(cy.max()) + 9
    txs = range(c0 // 65536, c1 // 65536 + 1); tys = range(r0 // 65536, r1 // 65536 + 1)
    tiles = {(tx, ty): chm_tile(cache, tx, ty) for tx in txs for ty in tys}
    A = np.zeros((r1 - r0, c1 - c0), np.uint8)
    t0 = time.time()
    for r in range(r0, r1):
        ty = r // 65536
        row = np.concatenate([tiles[(tx, ty)].row(r - ty * 65536) for tx in txs])
        A[r - r0] = row[c0 - txs[0] * 65536:c1 - txs[0] * 65536]
    print("canopy map: %d x %d pixels of %.2f m read, %.0f s" % (A.shape[1], A.shape[0], gpx, time.time() - t0), flush=True)
    # Sub-samples across each 2 m square, a pixel apart.
    k = max(1, int(math.ceil(est.cell / gpx)))
    offs = (np.arange(k) + 0.5) / k * est.cell - est.cell / 2
    xs = est.xs(); out = np.zeros((est.nz, est.nx), np.uint8)
    for j0 in range(0, est.nz, 200):
        zs = est.zs()[j0:j0 + 200]
        best = np.zeros((len(zs), est.nx), np.uint8)
        for dz in offs:
            for dx in offs:
                X, Z = np.meshgrid(xs + dx, zs + dz)
                gx, gy = at(X, Z)
                c = np.clip(gx.astype(np.int64) - c0, 0, A.shape[1] - 1); r = np.clip(gy.astype(np.int64) - r0, 0, A.shape[0] - 1)
                best = np.maximum(best, A[r, c])
        out[j0:j0 + len(zs)] = best
    return out


# --- Finding the trees -----------------------------------------------------------------------------

def maxfilt(a, r):
    out = a.copy()
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            if (dx or dy) and dx * dx + dy * dy <= r * r + r:
                out = np.maximum(out, np.roll(np.roll(a, dy, 0), dx, 1))
    return out


def blur(a):
    a = a.astype(np.float32)
    a = (np.roll(a, 1, 0) + 2 * a + np.roll(a, -1, 0)) / 4
    return (np.roll(a, 1, 1) + 2 * a + np.roll(a, -1, 1)) / 4


def crown_r(h, conifer=False):
    """A crown's radius (m) for a tree h m tall: broadleaves spread, plantation conifers are narrow."""
    h = np.asarray(h, np.float64)
    return np.where(conifer, np.clip(1.0 + 0.13 * h, 1.2, 4.0), np.clip(1.0 + 0.16 * h, 1.4, 6.5))


def hex_points(est, spacing, rng):
    """A hexagonal lattice over the field `spacing` m apart, jittered a little: (x, z)."""
    dz = spacing * math.sqrt(3) / 2
    zs = np.arange(est.z0, -est.z0, dz)
    pts = []
    for r, z in enumerate(zs):
        xs = np.arange(est.x0 + (r % 2) * spacing / 2, -est.x0, spacing)
        pts.append(np.stack([xs, np.full(len(xs), z)], 1))
    P = np.concatenate(pts)
    return P + rng.uniform(-0.22, 0.22, P.shape) * spacing


def find_trees(est, C, conifer_mask, rng):
    """(x, z, height) of each tree: crown tops first, then the canopy filled where no crown is."""
    t0 = time.time()
    S = blur(C) + rng.uniform(0, 0.01, C.shape).astype(np.float32)
    S[:3] = 0; S[-3:] = 0; S[:, :3] = 0; S[:, -3:] = 0
    peaks = []
    for lo, hi, r in ((TREE_MIN, 6, 1), (6, 11, 2), (11, 18, 2), (18, 99, 3)):
        m = maxfilt(S, r)
        j, i = np.nonzero((S >= m - 1e-6) & (S >= lo) & (S < hi))
        peaks.append(np.stack([est.x0 + i * est.cell, est.z0 + j * est.cell, S[j, i]], 1))
    P = np.concatenate(peaks)
    P[:, :2] += rng.uniform(-0.7, 0.7, (len(P), 2))
    print("  crown tops: %d (%.0f s)" % (len(P), time.time() - t0), flush=True)
    # Occupied ground: within (most of) a crown of a tree already there, on a 1 m raster.
    occ_step = 1.0
    onx = int((est.nx - 1) * est.cell / occ_step) + 1
    occ = np.zeros((onx, onx), bool)

    def occupy(T, conifer):
        r = crown_r(T[:, 2], conifer) * 0.78 * SPACING
        for rr in np.unique(np.ceil(r).astype(int)):
            sel = np.ceil(r).astype(int) == rr
            ci = np.round((T[sel, 0] - est.x0) / occ_step).astype(np.int64)
            cj = np.round((T[sel, 1] - est.z0) / occ_step).astype(np.int64)
            for dj in range(-rr, rr + 1):
                for di in range(-rr, rr + 1):
                    if di * di + dj * dj <= rr * rr:
                        occ[np.clip(cj + dj, 0, onx - 1), np.clip(ci + di, 0, onx - 1)] = True

    jp, ip = est.point(P[:, 0], P[:, 1])
    pcon = conifer_mask[jp, ip]
    occupy(P, pcon)
    Cf = C.astype(np.float32)
    HL = maxfilt(Cf, 2)
    # (14 Dec) A wood's rim: canopy within EDGE_RIM_M of open ground. The fill below skipped low canopy
    # beside taller trees (32% of the estate's wood rims) and gave each filled tree the tallest height
    # near it (28% too tall on the rims it kept), so woods stood as a full-height wall. On the rim each
    # tree keeps its own height and low canopy is kept: the wood steps down to the open.
    # Open ground means a real opening, about EDGE_OPEN_M across or more (a 10 m square nearly all under
    # TREE_MIN), not a small gap inside a wood: with every 2 m gap counted, half of all canopy was "rim".
    half = max(1, int(round(EDGE_OPEN_M / 2 / est.cell)))
    core = FL.box_mean(Cf < TREE_MIN, half) > 0.9
    rim = FL.dilate(core, half + max(1, int(round(EDGE_RIM_M / est.cell))))
    out = [P]
    # Fill: per height band (and conifer or not) a lattice at the band's crown spacing.
    for lo, hi in ((TREE_MIN, 6), (6, 11), (11, 18), (18, 99)):
        mid = (lo + min(hi, 30)) / 2
        for con in (False, True):
            sp = float(2 * crown_r(mid, con) * 0.82 * SPACING)
            Q = hex_points(est, sp, rng)
            j, i = est.point(Q[:, 0], Q[:, 1])
            h = Cf[j, i]
            on_rim = rim[j, i]
            keep = (h >= lo) & (h < hi) & (conifer_mask[j, i] == con) & ((h >= 0.6 * HL[j, i]) | on_rim)
            Q = Q[keep]; h = h[keep]
            oi = np.clip(np.round((Q[:, 0] - est.x0) / occ_step).astype(np.int64), 0, onx - 1)
            oj = np.clip(np.round((Q[:, 1] - est.z0) / occ_step).astype(np.int64), 0, onx - 1)
            free = ~occ[oj, oi]
            jk, ik = j[keep][free], i[keep][free]
            T = np.stack([Q[free, 0], Q[free, 1], np.where(rim[jk, ik], Cf[jk, ik], HL[jk, ik])], 1)
            if len(T):
                occupy(T, con)
                out.append(T)
    T = np.concatenate(out)
    print("  trees: %d (%.0f s)" % (len(T), time.time() - t0), flush=True)
    return T


def restock(est, C, forest, rng):
    """Young spruce in felled and replanted compartments: plantation ground with low canopy."""
    Q = hex_points(est, 3.2 * SPACING, rng)
    j, i = est.point(Q[:, 0], Q[:, 1])
    h = C[j, i].astype(np.float64)
    keep = forest[j, i] & (h >= RESTOCK[0]) & (h < RESTOCK[1]) & (rng.uniform(0, 1, len(Q)) < 0.55)
    return np.stack([Q[keep, 0], Q[keep, 1], h[keep] * rng.uniform(0.7, 1.15, keep.sum())], 1)


# --- Species ---------------------------------------------------------------------------------------

def pick(u, table):
    """For each u in 0..1, the name whose share of the table it falls in."""
    names = [n for n, _ in table]; w = np.array([p for _, p in table], np.float64)
    cum = np.cumsum(w / w.sum())
    return np.array(names, object)[np.minimum(np.searchsorted(cum, u, side="right"), len(names) - 1)]


def compartments(x, z, seed=11, table=COMPARTMENTS):
    """Which plantation compartment each point is in (jittered Voronoi cells COMPARTMENT_M across):
    a stable id, and that compartment's crop."""
    g = COMPARTMENT_M
    gi = np.floor(x / g).astype(np.int64); gj = np.floor(z / g).astype(np.int64)
    best = np.full(len(x), 1e18); bid = np.zeros(len(x), np.int64)
    for dj in (-1, 0, 1):
        for di in (-1, 0, 1):
            a, b = gi + di, gj + dj
            hsh = (a * 73856093) ^ (b * 19349663) ^ seed
            sx = (a + ((np.sin(hsh * 0.0001) * 43758.5453) % 1.0)) * g
            sz = (b + ((np.sin(hsh * 0.00013 + 1.7) * 24634.6345) % 1.0)) * g
            d = (x - sx) ** 2 + (z - sz) ** 2
            m = d < best
            best[m] = d[m]; bid[m] = hsh[m]
    u = (np.sin(bid * 0.000731 + 0.3) * 15731.743) % 1.0
    return bid, pick(u, table)


def species_for(est, T, rng, near_burn, forest, wood, yard_d, region="west", cid=None):
    east = region == "east"
    x, z, h = T[:, 0], T[:, 1], T[:, 2]
    j, i = est.point(x, z)
    elev = est.H[j, i]
    u = rng.uniform(0, 1, len(T))
    out = np.empty(len(T), object)
    burn = near_burn[j, i]
    in_f = forest[j, i]; in_w = wood[j, i] & ~in_f
    # (Each tree reads its compartment a little off where it stands, so neighbouring crops interleave over
    # 10 to 20 m at their edges instead of meeting along a ruled line: 14 Dec, the yard's view showed a
    # bright birch compartment against dark spruce along one hard edge.)
    jx = rng.normal(0.0, COMPARTMENT_EDGE_M, len(T)); jz = rng.normal(0.0, COMPARTMENT_EDGE_M, len(T))
    table = EAST_COMPARTMENTS if east else COMPARTMENTS
    if cid is None:
        _, crop = compartments(x + jx, z + jz, table=table)
    else:
        # (19 Dec) The forester's blocks (forester.blocks: bounded by the tracks and burns): one crop each.
        bj, bi = est.point(x + jx, z + jz)
        b = cid[bj, bi]
        b = np.where(b > 0, b, cid[j, i])
        crop = pick((np.sin(b * 0.000731 + 0.3) * 15731.743) % 1.0, table)
    # Plantations: the compartment's crop, broadleaves along the burns (the riparian strip the
    # forest standard keeps), a few strays.
    m = in_f
    c = crop[m]
    sp = c.copy()
    uu = u[m]
    stray = uu < 0.03
    sp[(c == "spruce") & stray] = "larch"
    sp[c == "broad"] = pick(uu[c == "broad"] / 1.0, (("birch", 0.45), ("rowan", 0.2), ("willow", 0.15), ("alder", 0.1), ("spruce", 0.1)))
    rip = burn[m] < 12
    sp[rip] = pick(rng.uniform(0, 1, rip.sum()), (("alder", 0.3), ("birch", 0.3), ("willow", 0.2), ("rowan", 0.12), ("spruce", 0.08)))
    out[m] = sp
    # Woods: Atlantic oakwood low in the glens (oak, birch, hazel, ash, rowan, holly), birch and
    # rowan higher, alder and willow by the burns, beech and sycamore planted near the coast road.
    m = in_w
    low = elev[m] < 110
    w = np.empty(m.sum(), object)
    uu = u[m]
    w[low] = pick(uu[low], EAST_WOOD_LOW if east else (("oak", 0.3), ("birch", 0.2), ("hazel", 0.14), ("ash", 0.1), ("rowan", 0.08),
                                                     ("holly", 0.07), ("hawthorn", 0.04), ("sycamore", 0.04), ("beech", 0.03)))
    w[~low] = pick(uu[~low], EAST_WOOD_HIGH if east else (("birch", 0.48), ("rowan", 0.2), ("oak", 0.16), ("hawthorn", 0.1), ("hazel", 0.06)))
    # (Where a wood meets a plantation, the plantation's spruce seeds into the wood's edge, thinning out over
    # its 40 m: no ruled line between the dark conifers and the pale broadleaves.)
    edge = forest_near[j[m], i[m]] & (uu < 0.35)
    w[edge] = "spruce"
    wb = burn[m] < 10
    w[wb] = pick(rng.uniform(0, 1, wb.sum()), (("alder", 0.4), ("willow", 0.2), ("ash", 0.15), ("birch", 0.15), ("hazel", 0.1)))
    out[m] = w
    # Open ground: by the yard and the low road, shelter trees; by the burns, alder, willow, birch;
    # elsewhere the small, lone hill trees; the self-sown Sitka spruce that spreads out of every
    # plantation onto the moor next to it.
    m = ~in_f & ~in_w
    o = np.empty(m.sum(), object)
    uu = u[m]
    near_f = forest_near[j[m], i[m]]
    o[:] = pick(uu, EAST_OPEN if east else (("birch", 0.32), ("rowan", 0.24), ("hawthorn", 0.26), ("oak", 0.06), ("willow", 0.06), ("ash", 0.06)))
    small = h[m] < 6.5
    o[small & (uu < 0.75)] = pick(uu[small & (uu < 0.75)] / 0.75, (("hawthorn", 0.55), ("rowan", 0.25), ("birch", 0.2)))
    # (East, the self-sown seedlings round a plantation are as often its pine.)
    o[near_f & (uu < 0.6)] = np.where(uu[near_f & (uu < 0.6)] < 0.3, "pine", "spruce") if east else "spruce"
    ob = burn[m] < 10
    o[ob] = pick(rng.uniform(0, 1, ob.sum()), (("alder", 0.4), ("willow", 0.25), ("birch", 0.2), ("rowan", 0.15)))
    shelter = (yard_d[m] < 260) | ((est.K[j[m], i[m]] == FL.GRASS) & (elev[m] < 60))
    o[shelter] = pick(rng.uniform(0, 1, shelter.sum()), (("sycamore", 0.4), ("ash", 0.25), ("beech", 0.15), ("oak", 0.1), ("alder", 0.1)))
    out[m] = o
    return out


forest_near = None   # (set in main: plantation ground within 40 m)


# --- Models ----------------------------------------------------------------------------------------

def model_names():
    """Every near model's name, in the order trees.json lists them (the files' model byte)."""
    out = []
    for sp, n in VARIANTS.items():
        for k in range(n + (1 if sp in VETERANS else 0)):
            out.append("SM_Tree_%s_%d" % (sp, k))
    return out


def trunk_radius(P, T, uv):
    """The trunk's radius (m) at its foot, a little inside the drawn bark (the flare): the median
    distance from the axis of the bark vertices (UV x 0) between 0.2 and 0.6 m up."""
    bark = (np.abs(uv[:, 0]) < 0.5) & (P[:, 1] > 0.2) & (P[:, 1] < 0.6) & (np.hypot(P[:, 0], P[:, 2]) < 1.5)
    if not bark.any():
        return 0.1
    return float(np.median(np.hypot(P[bark, 0], P[bark, 2]))) * 0.85


def leafless(mesh):
    """The mesh with every leaf and needle taken off (UV0 x 1 or 2): its trunk and branches, a dead tree."""
    import tree_models as TM
    out = TM.Mesh()
    base = 0
    for P, T, C, UV, U1, U2, U3 in zip(mesh.P, mesh.T, mesh.C, mesh.UV, mesh.UV1, mesh.UV2, mesh.UV3):
        t = T - base
        base += len(P)
        bark = np.abs(UV[:, 0]) < 0.5
        t = t[bark[t].all(axis=1)]
        if not len(t):
            continue
        used = np.unique(t)
        remap = np.full(len(P), -1, np.int64); remap[used] = np.arange(len(used))
        # (Grey, weathered: the bark's colour toward silver.)
        c = C[used].copy()
        c[:, :3] = c[:, :3] * 0.55 + 0.32
        out.add(P[used], remap[t], c, UV[used], U1[used], U2[used], U3[used])
    return out


def build_models(write=True, only=None):
    """The models (tree_models.make), written to build/map/trees; their info by name."""
    import tree_models as TM
    from export_buttertubs import write_glb
    if write:
        os.makedirs(MODELS, exist_ok=True)
    info = {}
    for sp, n in VARIANTS.items():
        if only is not None and sp not in only:
            continue
        for k in range(n + (1 if sp in VETERANS else 0)):
            t0 = time.time()
            if sp == "snag":
                near, far, meta = TM.make("spruce", 1000 + 37 * k + len("spruce"), k, VARIANTS["spruce"])
                near, far = leafless(near), None
            else:
                near, far, meta = TM.make(sp, 1000 + 37 * k + len(sp), k, n, veteran=k == n)
            P, T, N, C, UV = near.arrays(weld=True)
            name = "SM_Tree_%s_%d" % (sp, k)
            info[name] = {"species": sp, "height": round(float(P[:, 1].max()), 2), "triangles": int(len(T)),
                          "radius": round(float(np.percentile(np.linalg.norm(P[P[:, 1] > 1][:, [0, 2]], axis=1), 98)), 2),
                          "trunk": round(trunk_radius(P, T, UV), 3), "veteran": k == n,
                          "conifer": sp in CONIFERS, "evergreen": sp in ("spruce", "pine", "holly", "snag"),
                          "dead": sp == "snag"}
            if write:
                near.write(os.path.join(MODELS, name + ".glb"), name, write_glb)
                if far is not None:
                    fname = "SM_TreeFar_%s_%d" % (sp, k)
                    _, FT = far.write(os.path.join(MODELS, fname + ".glb"), fname, write_glb)
                    info[name]["far_triangles"] = int(len(FT))
                for sfx, upto in SEASON_CUTS:
                    cut = near.season_cut(upto)
                    if cut is not None:
                        cname = name + sfx
                        _, CT = cut.write(os.path.join(MODELS, cname + ".glb"), cname, write_glb)
                        info[name]["bare_triangles"] = int(len(CT))
            print("%-9s %d: %6d triangles, %4.1f m, trunk %.2f m, %.1f s" % (
                sp, k, info[name]["triangles"], info[name]["height"], info[name]["trunk"], time.time() - t0), flush=True)
    return info


# --- Writing ---------------------------------------------------------------------------------------

def write_chunks(est, X, Y, Z, model, yaw, scale, flags, nmodels):
    """The DIT1 chunk files (see the docstring)."""
    os.makedirs(OUT, exist_ok=True)
    for f in os.listdir(OUT):
        if f.startswith("t_") and f.endswith(".bin"):
            os.remove(os.path.join(OUT, f))
    size = est.chunk_cells * est.cell
    ci = np.clip(np.floor((X - est.x0) / size).astype(int), 0, est.meta["chunksX"] - 1)
    cj = np.clip(np.floor((Z - est.z0) / size).astype(int), 0, est.meta["chunksZ"] - 1)
    total = 0; nbytes = 0
    for a in range(est.meta["chunksX"]):
        for b in range(est.meta["chunksZ"]):
            m = np.flatnonzero((ci == a) & (cj == b))
            rec = np.zeros(len(m), dtype=[("x", "<u2"), ("z", "<u2"), ("y", "<u2"), ("m", "u1"), ("yaw", "u1"),
                                          ("s", "u1"), ("f", "u1")])
            lx = X[m] - (est.x0 + a * size); lz = Z[m] - (est.z0 + b * size)
            rec["x"] = np.clip(np.round(lx * 50), 0, 49999); rec["z"] = np.clip(np.round(lz * 50), 0, 49999)
            rec["y"] = np.clip(np.round((Y[m] - est.base) * 100), 0, 65535)
            rec["m"], rec["yaw"], rec["s"], rec["f"] = model[m], yaw[m], scale[m], flags[m]
            rec = rec[np.lexsort((rec["x"], rec["z"], rec["m"]))]
            data = b"DIT1" + struct.pack("<IHH", len(rec), nmodels, 0) + rec.tobytes()
            with open(os.path.join(OUT, "t_%d_%d.bin" % (a, b)), "wb") as f:
                f.write(data)
            total += len(rec); nbytes += len(data)
    return total, nbytes


def main():
    global forest_near
    ap = argparse.ArgumentParser()
    ap.add_argument("--chm-cache", default=os.path.join(REPO, "build", "canopy"), help="where the canopy tiles are kept")
    ap.add_argument("--models-only", action="store_true", help="just the tree meshes, into build/map/trees")
    ap.add_argument("--placement-only", action="store_true", help="the models as trees.json lists them (no meshes written)")
    ap.add_argument("--pack", help="a baked map's pack folder (Tools/mapbaker/bake.py): its trees, with the estate's models")
    ap.add_argument("--canopy-file", help="the canopy on the grid, cached (default build/map/canopy_2m.npy)")
    args = ap.parse_args()
    t_start = time.time()
    global OUT
    shorten, seed, est_dir, region = 1.0, 7, FL.ESTATE, "west"
    if args.pack:
        # A baked map: the estate's models (shipped), placed over the pack's own ground from its seed.
        est_dir, OUT = args.pack, os.path.join(args.pack, "Trees")
        mp = json.load(open(os.path.join(args.pack, "map.json")))
        shorten, seed = float(mp.get("shorten", 1.0)), int(mp.get("seed", 7))
        pl = mp.get("place") or {}
        region = mp.get("region") or (region_of(pl["e"], pl["n"]) if "e" in pl and "n" in pl else "west")
        args.placement_only = True
    spec_path = os.path.join(OUT, "trees.json")
    models_path = os.path.join(FL.ESTATE, "Trees", "trees.json") if args.pack else spec_path
    if args.models_only:
        info = build_models(True)
        if os.path.exists(spec_path):
            listed = {m["name"]: m for m in json.load(open(spec_path))["models"]}
            for n, v in info.items():
                if n in listed and abs(listed[n]["height"] - v["height"]) > 0.05 * v["height"]:
                    print("WARNING: %s is %.1f m here but %.1f m in trees.json: run make_trees.py again" % (
                        n, v["height"], listed[n]["height"]))
        print("models in %s, %.0f s" % (MODELS, time.time() - t_start))
        return
    if args.placement_only and os.path.exists(models_path):
        info = {m["name"]: m for m in json.load(open(models_path))["models"]}
        new = sorted({n.split("_")[2] for n in model_names() if n not in info})
        if new:
            print("models not yet in trees.json, measured now (not written): %s" % new, flush=True)
            info.update(build_models(False, only=new))
    else:
        info = build_models(not args.placement_only)
    names = model_names()

    est = FL.Estate(est_dir)
    cache = args.canopy_file or os.path.join(REPO, "build", "map", "canopy_2m.npy")
    if os.path.exists(cache):
        C = np.load(cache)
    else:
        C = sample_canopy(est, args.chm_cache, shorten)
        os.makedirs(os.path.dirname(cache), exist_ok=True)
        np.save(cache, C)
    print("canopy: %.2f km2 of trees (%.0f s)" % ((C >= TREE_MIN).sum() * est.cell ** 2 / 1e6, time.time() - t_start), flush=True)

    K = est.K
    # Plantations: OpenStreetMap's forest compartments, and any solid, tall block of canopy outside
    # the woods (OpenStreetMap misses a good few: some 11 km2 of the estate's canopy stands on ground
    # mapped as open hill, and on Kintyre that is Sitka).
    wood = FL.dilate(K == FL.WOOD, 3)
    cover = FL.box_mean((C >= TREE_MIN).astype(np.float32), 20)
    tall = FL.box_mean(np.where(C >= TREE_MIN, C, 0).astype(np.float32), 20) / np.maximum(cover, 1e-3)
    blocks = (cover > 0.55) & (tall > 8) & ~wood
    forest = FL.dilate(K == FL.FOREST, 3) | blocks
    forest_near = FL.dilate(forest, 20)
    print("plantation: %.1f km2 mapped, %.1f km2 more from the canopy" % (
        (K == FL.FOREST).sum() * est.cell ** 2 / 1e6, (blocks & (K != FL.FOREST)).sum() * est.cell ** 2 / 1e6), flush=True)
    # The plantations as a mask on the grid, for the map's ground (build_ground.py: forest floor
    # where OpenStreetMap has open hill): "DIM1", u16 cols, u16 rows, u32 length, runs of
    # (u8 count - 1, u8 0 or 1) row by row from the north-west.
    pm = FL.rle((blocks | (K == FL.FOREST)).astype(np.uint8))   # (a baked map's ground is built before its trees: unused there)
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, "plantation.bin"), "wb") as f:
        f.write(b"DIM1" + struct.pack("<HHI", est.nx, est.nz, len(pm)) + pm)
    rng = np.random.default_rng(seed)
    T = find_trees(est, C, forest, rng)
    R = restock(est, C, K == FL.FOREST, rng)
    # (14 Dec) The 1.5-3 m growth beside a wood but off the mapped plantations (39% of it, all of it by the
    # river at the ford) was never planted: a bare strip under each wood's edge. Planted now, as the
    # species round it would seed (species_for, not the plantations' young spruce).
    by_wood = FL.dilate(C >= TREE_MIN, max(1, int(round(EDGE_SCRUB_M / est.cell)))) & (K != FL.FOREST)
    E = restock(est, C, by_wood, rng)
    young = np.concatenate([np.zeros(len(T), bool), np.ones(len(R), bool), np.zeros(len(E), bool)])
    T = np.concatenate([T, R, E])
    print("  young restock: %d, young growth by woods: %d" % (len(R), len(E)), flush=True)

    # (17 Dec, E4) The forester: block ages, rides and firebreaks, belts, burnsides, windblow, dead trees, the
    # hill's birch and rowan, old trees round the ruins (Tools/map/forester.py, Docs/Forest.md).
    burns = FL.rasterise_lines(est, [np.asarray(s["line"])[:, [0, 1]] if np.asarray(s["line"]).shape[1] == 2
                                     else np.asarray(s["line"])[:, [0, 2]] for s in est.features.get("streams", [])])
    burns |= K == FL.BED
    near_burn = FL.distance(burns, 15, est.cell)
    ways = np.isin(K, (FL.TRACK, FL.ROAD, FL.YARD, FL.MUD, FL.BRIDGE))
    ways_near = FL.dilate(ways, 6)
    fords = [(f["x"], f["z"]) for f in est.features.get("fords", []) if "x" in f]
    fords += [(c["x"], c["z"]) for c in est.features.get("culverts", []) if "x" in c]
    plan = forester.plan(est, C, forest, wood, near_burn, region, seed)
    T, young, forced, snag, fallen, tubes, fcounts = forester.replant(
        est, plan, T, young, C, forest, wood, near_burn, region, rng, est.features.get("sites", {}), fords, ways_near)

    # Never on (or right next to) a way, the yard, a burn bed, the shore or under a bridge; not in the sea.
    bare = np.isin(K, FL.BARE)
    block = FL.dilate(bare, 1) | FL.dilate(ways, 1) | (est.H < est.sea + 0.5)
    j, i = est.point(T[:, 0], T[:, 1])
    keep = ~block[j, i]
    sites = est.features.get("sites", {})
    for s in sites.values():
        keep &= np.hypot(T[:, 0] - s["x"], T[:, 1] - s["z"]) > s.get("radius", 10) + 4
    st = est.features.get("start")
    if st:
        # The trucks' spawn and the way out of the yard: 6 to 25 m ahead of the start, 13 m each side.
        fx, fz = -math.sin(st["yaw"]), -math.cos(st["yaw"])   # (build_ground: yaw = atan2(-dx, -dz))
        a = (T[:, 0] - st["x"]) * fx + (T[:, 1] - st["z"]) * fz
        c = -(T[:, 0] - st["x"]) * fz + (T[:, 1] - st["z"]) * fx
        keep &= ~((a > -8) & (a < 29) & (np.abs(c) < 16))
    for b in est.features.get("bridges", []):
        keep &= np.hypot(T[:, 0] - b["x"], T[:, 1] - b["z"]) > b.get("span", 10) / 2 + 5
    T, young, forced, snag = T[keep], young[keep], forced[keep], snag[keep]

    yard = sites.get("yard", {"x": 1e9, "z": 1e9})
    yard_d = np.hypot(T[:, 0] - yard["x"], T[:, 1] - yard["z"])
    sp = species_for(est, T, rng, near_burn, forest, wood, yard_d, region, plan["cid"])
    sp[forced != ""] = forced[forced != ""]
    sp[young] = "spruce"
    sp[snag] = "snag"
    if region == "east":
        sp[young & (rng.uniform(0, 1, len(sp)) < 0.5)] = "pine"   # (restocked east with pine as often as spruce)
    print("  region: %s" % region, flush=True)

    # Each tree: a variant of its species, scaled to its canopy height, yawed at random (hawthorns lean
    # away from the prevailing south westerly), its foot below the lowest ground under its trunk.
    n = len(T)
    model = np.zeros(n, np.uint8); scale = np.zeros(n); yawr = rng.uniform(0, 2 * math.pi, n)
    var_u = rng.uniform(0, 1, n); hjit = rng.uniform(0.88, 1.08, n)
    index = {nm: k for k, nm in enumerate(names)}
    counts = {}
    for s in VARIANTS:
        m = np.flatnonzero(sp == s)
        if not len(m):
            continue
        counts[s] = int(len(m))
        nv = VARIANTS[s]
        vi = np.minimum((var_u[m] * nv).astype(int), nv - 1)
        if s in VETERANS:
            vet = (T[m, 2] >= 16.0) & (var_u[m] < 0.5)
            vi[vet] = nv
        for k in np.unique(vi):
            mm = m[vi == k]
            nm = "SM_Tree_%s_%d" % (s, k)
            model[mm] = index[nm]
            scale[mm] = np.clip(T[mm, 2] * hjit[mm] / info[nm]["height"], 0.12, 1.98)
        if s == "hawthorn":
            yawr[m] = -math.pi / 4 + rng.normal(0, 0.35, len(m))
    heights = np.array([info[nm]["height"] for nm in names]); trunks = np.array([info[nm]["trunk"] for nm in names])
    tr = trunks[model] * scale
    reach = np.maximum(tr * 1.6, 0.25)
    lo = np.min([est.height(T[:, 0] + dx * reach, T[:, 1] + dz * reach)
                 for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1), (0.7, 0.7), (-0.7, 0.7), (0.7, -0.7), (-0.7, -0.7), (0, 0))], axis=0)
    hi = np.max([est.height(T[:, 0] + dx * reach, T[:, 1] + dz * reach)
                 for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1), (0.7, 0.7), (-0.7, 0.7), (0.7, -0.7), (-0.7, -0.7))], axis=0)
    Y = lo - 0.1 - 0.04 * heights[model] * scale
    # Not on a crag's edge or a burn's cut bank: the foot would show on one side or be lost on the other.
    # (14 Dec: a flat 0.9 m across the trunk's reach also took every tree off ordinary steep hillsides and
    # river banks, so woods stopped in a ruled line at the foot of the slope (Si-Beast run4). Real trees
    # grow on 35-degree slopes with the uphill side of the foot buried, as the foot here is set at the
    # lowest ground. Now: up to 12% of the tree's height, 0.9 to 2.5 m; only real steps are left bare.)
    th = heights[model] * scale
    step_most = np.clip(0.12 * th, 0.9, 2.5)
    ok = (hi - lo) < step_most
    print("  on steps too steep for a foot: %d of %d (was %d at a flat 0.9 m)" % (
        int((~ok).sum()), len(ok), int(((hi - lo) >= 0.9).sum())), flush=True)
    T, sp, model, scale, yawr, tr, Y, young = T[ok], sp[ok], model[ok], scale[ok], yawr[ok], tr[ok], Y[ok], young[ok]
    # The windblown trees, as they lie (drawn by the dead-wood stage, E3), and the forest structure map.
    jf, if_ = est.point(fallen["x"], fallen["z"])
    fk = ~block[jf, if_]
    fallen = {k: v[fk] for k, v in fallen.items()}
    _, fcrop = compartments(fallen["x"].astype(np.float64), fallen["z"].astype(np.float64),
                            table=EAST_COMPARTMENTS if region == "east" else COMPARTMENTS)
    fsp = np.array([forester.FALLEN_SPECIES.index(c) if c in forester.FALLEN_SPECIES else forester.FALLEN_SPECIES.index("birch")
                    for c in fcrop], np.uint8) if len(fcrop) else np.zeros(0, np.uint8)
    frad = (0.05 + 0.012 * fallen["length"]).astype(np.float32)
    fcounts["windblow_lying"] = int(len(fallen["x"]))
    forester.write(OUT, est, plan["S"], fallen, fsp, frad, fcounts)
    counts = {s: int((sp == s).sum()) for s in VARIANTS if (sp == s).any()}
    flags = (tr >= ANCHOR_TRUNK).astype(np.uint8)
    yb = (np.round(yawr / (2 * math.pi) * 256).astype(int) % 256).astype(np.uint8)
    sb = np.clip(np.round(scale * 128), 1, 255).astype(np.uint8)
    total, nbytes = write_chunks(est, T[:, 0], Y, T[:, 1], model, yb, sb, flags, len(names))

    per_model = np.bincount(model, minlength=len(names))
    spec = {
        "about": "The estate's trees, made by Tools/map/make_trees.py (see its docstring for the DIT1 chunk files "
                 "t_<i>_<j>.bin). A tree's model byte indexes 'models'; the meshes are built into build/map/trees by "
                 "make_trees.py --models-only (SM_Tree_<sp>_<n>, far SM_TreeFar_<sp>_<n>, winter SM_Tree_<sp>_<n>_bare).",
        "format": "DIT1",
        "chunkSize": est.chunk_cells * est.cell,
        "baseHeight": est.base,
        "anchorTrunk": ANCHOR_TRUNK,
        "models": [dict(name=nm, count=int(per_model[k]), **{kk: vv for kk, vv in info[nm].items() if kk not in ("name", "count")}) for k, nm in enumerate(names)],
        "counts": {**counts, "total": int(total), "young": int(young.sum()), "solid": int(flags.sum())},
        "credits": [CREDIT, "Tree models: torque-shed-ue Tools/tree_models.py (our own, no scans)."],
    }
    json.dump(spec, open(spec_path, "w"), indent=1)
    print("placed %d trees (%d solid, %d young): %s; %.1f MB in %s; %.0f s" % (
        total, flags.sum(), young.sum(), counts, nbytes / 1e6, OUT, time.time() - t_start))

    # A picture: green spruce, light green broadleaf, yellow larch, dark pine, on the relief.
    if args.pack:
        return
    try:
        sh = np.clip(0.55 + 2.5 * (est.H[:, 1:] - est.H[:, :-1]).mean() + (est.H - est.H.mean()) / 900, 0.3, 0.9)
        img = np.zeros(est.H.shape + (3,), np.float32) + (sh * 200)[..., None] if np.ndim(sh) == 2 else np.full(est.H.shape + (3,), 150, np.float32)
        col = {"spruce": (30, 80, 40), "larch": (190, 170, 60), "pine": (20, 55, 50), "snag": (200, 200, 200)}
        jj, ii = est.point(T[:, 0], T[:, 1])
        for s in VARIANTS:
            m = sp == s
            img[jj[m], ii[m]] = col.get(s, (110, 170, 70))
        FL.preview(os.path.join(PREVIEW, "trees.png"), img.astype(np.uint8))
    except Exception as e:
        print("(no preview: %s)" % e)


if __name__ == "__main__":
    main()

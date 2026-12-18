#!/usr/bin/env python3
"""The estate's terrain as meshes for Unreal: build/map/terrain/*.glb (not committed: made from Data/Maps/Estate).

    python3 -I Tools/map/make_terrain.py [--far build/map/far]    # about a minute; then Tools/map/ue_build_estate.py

Writes:
    T_<i>_<j>.glb      the field in 500 m tiles (20 x 20), every 2 m point of the survey, each cell split
                       as the ground contract says (Docs/Map.md), with a 3 m skirt round each tile so
                       neighbours at different LODs never show a crack; the cells under the shed's
                       inspection pit left out (Tools/shed/bays.py, Docs/Shed.md "Painted bays and the pit");
    Far_<k>.glb        the hills beyond the field out to 25 km (Arran, Gigha, the rest of Kintyre), 50 m,
                       from Copernicus GLO-30, with a hole the field's tiles fill (its inner edge on the
                       field's own edge heights); in 4 pieces round the field;
    Bridge_<n>.glb     each bridge: deck slab, parapets, abutments;
    Water_<k>.glb      the water's surfaces: Water_Burns_<q> the burns and rivers as ribbons on their water
                       line (in 4 x 4 pieces of the field), Water_Sea the sea within the field (8 m grid),
                       Water_Lochs, Water_FarSea the sea round the field out to 25 km;
    terrain.json       what each file is and where it goes (Unreal cm), for the level builder.

Each terrain vertex carries its ground's look as layer weights (COLOR_0 and TEXCOORD_1, TEXCOORD_2):
    COLOR_0.r grass, .g moor (heather), .b peat and mud, .a forest floor;
    TEXCOORD_1.x gravel (tracks, yard, ruin), .y rock;  TEXCOORD_2.x tarmac, .y stones (burn beds, shore).
TEXCOORD_0 is the point's position in metres within its tile (the material works in world space).

Frame: the sim's (x east, y up, z south, metres), each tile's vertices relative to its own origin
(its north-west corner, at height 0). Unreal: (100 x, 100 z, 100 y) cm.

Z-fighting (Docs/LAYOUT.md): the terrain is one surface; skirts hang straight down under tile edges
(never in a visible plane); the far ring's inner edge sits on the field's edge 0.5 m low, under the
tiles' outer skirts; bridge decks stand 2 cm proud of the ramps they meet. check_terrain() asserts it.
Water: every water surface's edge is sunk 5 cm under the lowest ground near it, so the bank cuts across
the water rather than lying in its plane; where a burn runs into a bigger one, or into the sea or a loch,
it stops a few metres in, 3 cm under the other's surface (never two water surfaces in one plane).
"""
import argparse, json, math, os, sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from glb import write_glb  # noqa: E402
from build_ground import unpack_chunk, CLASSES  # noqa: E402
from geo import osgb_to_wgs  # noqa: E402
import ground_types as GT  # noqa: E402  (the ground types: Docs/GroundTypes.md)
sys.path.insert(0, os.path.join(REPO, "Tools", "water"))
import ford_water  # noqa: E402  (the water's own: Docs/Water.md)
import water_bodies  # noqa: E402  (the Water plugin's sea, lochs and rivers: Docs/Water.md)
sys.path.insert(0, os.path.join(REPO, "Tools", "shed"))
import bays as shed_bays  # noqa: E402  (the shed's inspection pit: Docs/Shed.md)

TILE = 250            # cells per tile (500 m)
SKIRT = 3.0           # m
FAR_CELL = 50.0       # m
FAR_HALF = 25000.0    # m
FIELD_CELL = 10.0     # m: the whole field under the tiles (field_under)
WEIGHT_PX = 4096      # the layer weight pictures' size (weight_maps)
DECK_LIFT = 0.02      # m: decks over their ramps

# Class -> layer (0 grass, 1 moor, 2 peat/mud, 3 forest floor, 4 gravel, 5 rock, 6 tarmac (unused), 7 stones)
# (Roads are earth and gravel like the tracks: the person, "there is no tarmac in the game", 7 Dec 2026.)
LAYER_OF = {"grass": 0, "rush": 0, "moor": 1, "peat": 2, "mud": 2, "forest": 3, "wood": 3, "track": 4, "yard": 4,
            "ruin": 4, "rock": 5, "road": 4, "bed": 7, "shore": 7, "seabed": 7, "bridge": 7}


def load_field(d):
    meta = json.load(open(os.path.join(d, "estate_ground.json")))
    nx, nz, CH = meta["nx"], meta["nz"], meta["chunkCells"]
    H = np.zeros((nz, nx), np.float64)
    K = np.zeros((nz, nx), np.uint8)
    S = np.zeros((nz, nx), np.uint8)
    for j in range(meta["chunksZ"]):
        for i in range(meta["chunksX"]):
            h, s, k = unpack_chunk(open(os.path.join(d, "Ground", "g_%d_%d.bin" % (i, j)), "rb").read())
            sl = (slice(j * CH, j * CH + CH + 1), slice(i * CH, i * CH + CH + 1))
            H[sl] = meta["baseHeight"] + h * meta["heightQuantum"]
            K[sl] = k
            S[sl] = s
    return meta, H, K, S


C_MOOR, C_PEAT, C_ROCK = ({c[1]: c[0] for c in CLASSES}[n] for n in ("moor", "peat", "rock"))
NATURAL = (0, 1, 2, 3, 5)   # grass, moor, peat, forest floor, rock: edges that grow into each other
ECOTONE = 3                 # cells: the blur's box radius (three passes: about 7 m either side of an edge)
ECOTONE_NOISE = 0.32        # how far the noise pushes an edge in or out (fingers and islands, not a ruled line)


def blur(a, r, passes=3):
    """A box blur of radius r cells, `passes` times (three is near enough a Gaussian), edges held."""
    a = a.astype(np.float32)
    for _ in range(passes):
        for ax in (0, 1):
            p = np.pad(a, [(r + 1, r) if k == ax else (0, 0) for k in range(2)], mode="edge")
            c = np.cumsum(p, axis=ax, dtype=np.float64)
            hi = np.take(c, np.arange(2 * r + 1, c.shape[ax]), axis=ax)
            lo = np.take(c, np.arange(0, c.shape[ax] - 2 * r - 1), axis=ax)
            a = ((hi - lo) / (2 * r + 1)).astype(np.float32)
    return a


def value_noise(shape, px, rng, octaves=3):
    """Smooth noise in -1..1 over an array, its largest features about px cells across, `octaves` halvings."""
    out = np.zeros(shape, np.float32)
    amp, tot = 1.0, 0.0
    for _ in range(octaves):
        gy, gx = shape[0] // px + 3, shape[1] // px + 3
        G = rng.uniform(-1, 1, (gy, gx)).astype(np.float32)
        y = np.arange(shape[0], dtype=np.float32) / px
        x = np.arange(shape[1], dtype=np.float32) / px
        y0, x0 = y.astype(int), x.astype(int)
        fy, fx = y - y0, x - x0
        fy, fx = fy * fy * (3 - 2 * fy), fx * fx * (3 - 2 * fx)
        a = G[y0][:, x0] * (1 - fx) + G[y0][:, x0 + 1] * fx
        b = G[y0 + 1][:, x0] * (1 - fx) + G[y0 + 1][:, x0 + 1] * fx
        out += amp * (a * (1 - fy)[:, None] + b * fy[:, None])
        tot += amp
        amp *= 0.5
        px = max(2, px // 2)
    return out / tot


# (Ground types, Tools/map/ground_types.py, Docs/GroundTypes.md) The layer each natural type paints, where a pack has
# types: bog is peat, crags rock, boulder fields moor among their drawn boulders (E0 17 Dec: rock here drew pale bare slabs), the plantations' and felled ground forest floor, burnsides grass.
LAYER_OF_TYPE = {1: 0, 2: 1, 3: 1, 4: 2, 5: 1, 6: 1, 7: 5, 8: 0, 9: 3, 10: 3, 11: 3, 14: 0}
# (Trails: types 15 path, 16 rocky path) the layer their line shows and its share of the cell it runs through.
TRAIL_LOOK = {15: (4, 0.45), 16: (7, 0.6)}


def layer_weights(K, seed=11, Ty=None):
    """The eight layers' weights at every point. Tracks, roads, yards and beds keep hard edges of their own
    (a 3 x 3 box: a 2 m edge eased over 4 m; gravel doesn't bleed onto heather a cell away). The natural
    ground (grass, moor, bog, forest floor, crags) grows into its neighbours over an ecotone some 10-20 m wide,
    its edge pushed in and out by noise, so a mapped boundary (a felled plantation's, the in-bye pasture's, a
    crag's) is never a ruled line across a hill. (Until 9 Dec every edge was the 4 m box: from the yard, the hill
    opposite showed a straight line between tan moor and the dark felled compartment, and pale crag patches.)"""
    names = {c[0]: c[1] for c in CLASSES}
    lut = np.zeros(256, np.int64)
    for cid, nm in names.items():
        lut[cid] = LAYER_OF.get(nm, 0)
    L = lut[K]
    if Ty is not None:
        # (Only the natural ground: the ways, the yard, beds and the shore keep their class's layer.)
        nat_pts = np.isin(L, NATURAL)
        for t, layer in LAYER_OF_TYPE.items():
            L[nat_pts & (Ty == t)] = layer
    W = np.zeros((8,) + K.shape, np.float32)
    for k in range(8):
        W[k] = blur(L == k, 1, passes=1)
    hard = W[[k for k in range(8) if k not in NATURAL]].sum(0)
    nat = np.clip(1.0 - hard, 0.0, 1.0)
    rng = np.random.default_rng(seed)
    raw = np.zeros((len(NATURAL),) + K.shape, np.float32)
    for n, k in enumerate(NATURAL):
        if not (L == k).any():
            continue
        b = blur(L == k, ECOTONE)
        e = b + ECOTONE_NOISE * value_noise(K.shape, 24, rng) * (4 * b * (1 - b))
        e = np.clip((e - 0.2) / 0.6, 0, 1)
        raw[n] = e * e * (3 - 2 * e)
    tot = raw.sum(0)
    plain = W[list(NATURAL)].copy()
    plain /= np.maximum(plain.sum(0), 1e-3)
    for n, k in enumerate(NATURAL):
        # (Where the noise left no layer at all, the plain 4 m blur's share.)
        W[k] = np.where(tot > 1e-3, raw[n] / np.maximum(tot, 1e-3), plain[n]) * nat
    if Ty is not None:
        # (18 Dec, motorbikes M5) Trails (Tools/map/make_trails.py, Docs/Trails.md) are narrower than a cell: their
        # worn earth (the track layer) or stones a share over the ground they cross, never a hard 2 m band.
        for t, (layer, share) in TRAIL_LOOK.items():
            m = (Ty == t) & np.isin(lut[K], NATURAL)
            if m.any():
                W[:, m] *= 1 - share
                W[layer, m] += share
    return W


def normals(H, cell):
    dz, dx = np.gradient(H, cell)
    n = np.stack([-dx, np.ones_like(H), -dz], -1)
    return (n / np.linalg.norm(n, axis=-1, keepdims=True)).astype(np.float32)


def grid_indices(cols, rows, keep=None):
    """Two triangles per cell, split from its (+x,-z) corner to its (-x,+z) corner, wound up (+y)."""
    i, j = np.meshgrid(np.arange(cols - 1), np.arange(rows - 1))
    a = j * cols + i; b = a + 1; c = a + cols; d = c + 1
    t1 = np.stack([a, c, b], -1)        # (0,0) (0,1) (1,0): up
    t2 = np.stack([b, c, d], -1)        # (1,0) (0,1) (1,1): up
    if keep is not None:
        t1, t2 = t1[keep], t2[keep]
    return np.concatenate([t1.reshape(-1, 3), t2.reshape(-1, 3)])


def skirt(pos_edge, nrm_edge, outward, base_index, depth):
    """A strip hanging `depth` m under a loop of edge points (pos_edge in order), facing `outward`."""
    n = len(pos_edge)
    low = pos_edge.copy(); low[:, 1] -= depth
    pos = np.concatenate([pos_edge, low])
    nrm = np.concatenate([nrm_edge, nrm_edge])
    tris = []
    for k in range(n - 1):
        a, b, c, d = k, k + 1, n + k, n + k + 1
        for t in ((a, c, b), (b, c, d)):
            p0, p1, p2 = pos[t[0]], pos[t[1]], pos[t[2]]
            nn = np.cross(p1 - p0, p2 - p0)
            mid = (p0 + p1 + p2) / 3
            if np.dot(nn, outward(mid)) < 0:
                t = (t[0], t[2], t[1])
            tris.append(t)
    return pos, nrm, np.array(tris) + base_index


def tile_mesh(meta, H, N, W, ti, tj, cut=frozenset()):
    """One tile; cut is the set of (i, j) cells left out (the ground under the shed's inspection pit)."""
    cell = meta["cell"]
    i0, j0 = ti * TILE, tj * TILE
    sl = (slice(j0, j0 + TILE + 1), slice(i0, i0 + TILE + 1))
    h = H[sl]; n = N[sl]; w = W[:, sl[0], sl[1]]
    rows, cols = h.shape
    ox, oz = meta["x0"] + i0 * cell, meta["z0"] + j0 * cell
    lx, lz = np.meshgrid(np.arange(cols) * cell, np.arange(rows) * cell)
    pos = np.stack([lx, h, lz], -1).reshape(-1, 3).astype(np.float32)
    nrm = n.reshape(-1, 3)
    uv0 = np.stack([lx, lz], -1).reshape(-1, 2).astype(np.float32)
    col = np.clip(np.stack([w[0], w[1], w[2], w[3]], -1).reshape(-1, 4) * 255 + 0.5, 0, 255).astype(np.uint8)
    uv1 = np.stack([w[4], w[5]], -1).reshape(-1, 2).astype(np.float32)
    uv2 = np.stack([w[6], w[7]], -1).reshape(-1, 2).astype(np.float32)
    keep = None
    mine = [(i - i0, j - j0) for i, j in cut if i0 <= i < i0 + cols - 1 and j0 <= j < j0 + rows - 1]
    if mine:
        keep = np.ones((rows - 1, cols - 1), bool)
        for i, j in mine:
            keep[j, i] = False
    idx = grid_indices(cols, rows, keep)
    # Skirt round the tile's edge (one loop: north, east, south, west).
    edge = [(0, c) for c in range(cols)] + [(r, cols - 1) for r in range(1, rows)] + \
           [(rows - 1, c) for c in range(cols - 2, -1, -1)] + [(r, 0) for r in range(rows - 2, -1, -1)]
    eidx = np.array([r * cols + c for r, c in edge])
    centre = np.array([(cols - 1) * cell / 2, 0, (rows - 1) * cell / 2])
    outward = lambda p: np.array([p[0] - centre[0], 0, p[2] - centre[2]])
    spos, snrm, stri = skirt(pos[eidx], nrm[eidx], outward, len(pos), SKIRT)
    ns = len(spos)
    pos = np.concatenate([pos, spos]); nrm = np.concatenate([nrm, snrm])
    uv0 = np.concatenate([uv0, np.concatenate([uv0[eidx], uv0[eidx]])])
    col = np.concatenate([col, np.concatenate([col[eidx], col[eidx]])])
    uv1 = np.concatenate([uv1, np.concatenate([uv1[eidx], uv1[eidx]])])
    uv2 = np.concatenate([uv2, np.concatenate([uv2[eidx], uv2[eidx]])])
    idx = np.concatenate([idx, stri])
    prim = {"material": {"name": "Ground", "rgb": [0.3, 0.32, 0.2]},
            "attributes": {"POSITION": pos, "NORMAL": nrm, "TEXCOORD_0": uv0, "TEXCOORD_1": uv1, "TEXCOORD_2": uv2,
                           "COLOR_0": col},
            "indices": idx}
    return prim, (ox, oz), float(h.min()), float(h.max())


def far_heights(meta, far_dir):
    """The far ring's heights on its 50 m grid (row 0 north), from Copernicus; sea under -20 m."""
    n = int(round(2 * FAR_HALF / FAR_CELL)) + 1
    xs = -FAR_HALF + np.arange(n) * FAR_CELL
    X, Z = np.meshgrid(xs, xs)
    E = meta["origin"]["e"] + X
    Nn = meta["origin"]["n"] - Z
    # (The projection is smooth: worked out every 1 km and read between.)
    k = 20
    cE, cN = E[::k, ::k], Nn[::k, ::k]
    cl = np.array([[osgb_to_wgs(float(e), float(nn)) for e, nn in zip(re, rn)] for re, rn in zip(cE, cN)])
    t = np.arange(n) / k
    t0 = np.minimum(t.astype(int), cl.shape[0] - 2); fr = t - t0
    def interp(g):
        a = g[np.ix_(t0, t0)]; b = g[np.ix_(t0, t0 + 1)]; c = g[np.ix_(t0 + 1, t0)]; d = g[np.ix_(t0 + 1, t0 + 1)]
        u, v = fr[None, :], fr[:, None]
        return (a * (1 - u) + b * u) * (1 - v) + (c * (1 - u) + d * u) * v
    lat, lon = interp(cl[..., 0]), interp(cl[..., 1])
    out = np.full(X.shape, np.nan)
    for name in os.listdir(far_dir):
        if not name.endswith(".tif"):
            continue
        im = Image.open(os.path.join(far_dir, name))
        a = np.array(im, dtype=np.float64)
        tie, sc = im.tag_v2[33922], im.tag_v2[33550]
        c = (lon - tie[3]) / sc[0] - 0.5
        r = (tie[4] - lat) / sc[1] - 0.5
        ok = (c >= 0) & (c < a.shape[1] - 1) & (r >= 0) & (r < a.shape[0] - 1)
        ci, ri = np.floor(c[ok]).astype(int), np.floor(r[ok]).astype(int)
        tc, tr = c[ok] - ci, r[ok] - ri
        v = (a[ri, ci] * (1 - tc) + a[ri, ci + 1] * tc) * (1 - tr) + (a[ri + 1, ci] * (1 - tc) + a[ri + 1, ci + 1] * tc) * tr
        out[ok] = v
    sea = meta.get("seaLevel") or 0.5
    out = np.where(np.isnan(out), -20.0, out)
    out = np.where(out <= 0.6, -20.0, out)                    # Copernicus draws the sea at 0: its bed
    return xs, out


def far_ring(meta, H, far_dir):
    xs, F = far_heights(meta, far_dir)
    half = meta["sizeX"] / 2
    # Inside the field: the field's own heights (sampled at 50 m), sunk 0.5 m: hidden under the tiles.
    inside = (np.abs(xs)[None, :] <= half) & (np.abs(xs)[:, None] <= half)
    ii = np.clip(np.round((xs + half) / meta["cell"]).astype(int), 0, H.shape[1] - 1)
    Fi = H[np.ix_(ii, ii)] - 0.5
    F = np.where(inside, Fi, F)
    n = len(xs)
    N = normals(F, FAR_CELL)
    # Cells wholly inside the field are left out (the tiles are there).
    ci = (np.abs(xs[:-1] + FAR_CELL / 2)[None, :] < half) & (np.abs(xs[:-1] + FAR_CELL / 2)[:, None] < half)
    pieces = []
    # Four quarters (north-west, north-east, south-west, south-east), sharing their edges.
    quads = {"NW": (slice(0, n // 2 + 1), slice(0, n // 2 + 1)), "NE": (slice(0, n // 2 + 1), slice(n // 2, n)),
             "SW": (slice(n // 2, n), slice(0, n // 2 + 1)), "SE": (slice(n // 2, n), slice(n // 2, n))}
    for name, (rs, cs) in quads.items():
        f = F[rs, cs]; nn = N[rs, cs]
        rows, cols = f.shape
        X, Z = np.meshgrid(xs[cs], xs[rs])
        pos = np.stack([X, f, Z], -1).reshape(-1, 3)
        keep = ~ci[rs.start:rs.start + rows - 1, cs.start:cs.start + cols - 1]
        idx = grid_indices(cols, rows, keep)
        used = np.unique(idx)
        remap = np.full(len(pos), -1); remap[used] = np.arange(len(used))
        prim = {"material": {"name": "FarGround", "rgb": [0.3, 0.3, 0.22]},
                "attributes": {"POSITION": pos[used], "NORMAL": nn.reshape(-1, 3)[used],
                               "TEXCOORD_0": np.stack([X, Z], -1).reshape(-1, 2)[used] / 1000.0},
                "indices": remap[idx]}
        pieces.append((name, prim))
    return pieces


FIELD_SINK = 0.5      # m: the field's coarse copy under the lowest survey point round each of its points
PIT_SINK = 4.0        # m: and that much more round the shed's inspection pit (its floor is 1.5 m down)


def field_under(meta, H, cut=frozenset()):
    """The whole field at 10 m, always drawn under the streamed tiles: where a tile isn't loaded (far from
    the players, or not streamed in yet) the hills are still there and the trees stand on something. Each
    point is the lowest of the survey in the four 10 m blocks round it, sunk FIELD_SINK, so the coarse copy
    lies wholly under the survey everywhere (a 10 m cell's corners are each under every survey point in it,
    so the cell's flat triangles are too): M_EstateFieldFar draws it everywhere and it never shows through.
    (Until 0.10.0 it could stand 2 m over the survey and was hidden within 600 m of the camera instead: holes
    to the sky where a tile wasn't loaded, and smooth blotches through the tiles on steep ground.) Round the
    shed's pit (cut: its cells, make_terrain's tiles leave them out) it sinks PIT_SINK more, under the pit's floor."""
    step = int(round(FIELD_CELL / meta["cell"]))
    n = (H.shape[0] - 1) // step + 1
    blocks = (H.shape[0] - 1) // step
    # The lowest point of each 10 m block (edges shared), then of the four blocks round each corner.
    B = np.full((blocks, blocks), np.inf)
    for dj in range(step + 1):
        for di in range(step + 1):
            B = np.minimum(B, H[dj:dj + blocks * step:step, di:di + blocks * step:step])
    P = np.pad(B, 1, mode="edge")
    lo = np.minimum(np.minimum(P[:-1, :-1], P[:-1, 1:]), np.minimum(P[1:, :-1], P[1:, 1:]))
    F = lo - FIELD_SINK
    for i, j in cut:
        bi, bj = i // step, j // step
        F[max(0, bj - 2):bj + 4, max(0, bi - 2):bi + 4] = np.minimum(F[max(0, bj - 2):bj + 4, max(0, bi - 2):bi + 4], lo[max(0, bj - 2):bj + 4, max(0, bi - 2):bi + 4] - FIELD_SINK - PIT_SINK)
    assert F.shape == (n, n)
    N = normals(F, FIELD_CELL)
    xs = meta["x0"] + np.arange(n) * FIELD_CELL
    check_under(meta, H, F, step)
    pieces = []
    h = n // 2
    quads = {"NW": (slice(0, h + 1), slice(0, h + 1)), "NE": (slice(0, h + 1), slice(h, n)),
             "SW": (slice(h, n), slice(0, h + 1)), "SE": (slice(h, n), slice(h, n))}
    for name, (rs, cs) in quads.items():
        f = F[rs, cs]
        rows, cols = f.shape
        X, Z = np.meshgrid(xs[cs], xs[rs])
        pos = np.stack([X, f, Z], -1).reshape(-1, 3).astype(np.float32)
        prim = {"material": {"name": "FarGround", "rgb": [0.3, 0.3, 0.22]},
                "attributes": {"POSITION": pos, "NORMAL": N[rs, cs].reshape(-1, 3),
                               "TEXCOORD_0": np.stack([X, Z], -1).reshape(-1, 2).astype(np.float32) / 1000.0},
                "indices": grid_indices(cols, rows)}
        pieces.append((name, prim))
    return pieces


def check_under(meta, H, F, step):
    """The coarse copy is under the survey at every 2 m point (as drawn: each 10 m cell's two triangles, split
    as the tiles are), by FIELD_SINK at least less 1 cm: it can never show through the tiles."""
    n = F.shape[0]
    worst = -1e9
    for j0 in range(0, H.shape[0], 250):   # (in bands: the whole field at once is gigabytes)
        jj, ii = np.meshgrid(np.arange(j0, min(j0 + 250, H.shape[0])), np.arange(H.shape[1]), indexing="ij")
        ci, cj = np.minimum(ii // step, n - 2), np.minimum(jj // step, n - 2)
        u, v = (ii - ci * step) / step, (jj - cj * step) / step
        a, b, c, d = F[cj, ci], F[cj, ci + 1], F[cj + 1, ci], F[cj + 1, ci + 1]
        under = np.where(u + v <= 1.0, a + (b - a) * u + (c - a) * v, d + (c - d) * (1 - u) + (b - d) * (1 - v))
        worst = max(worst, float((under - H[jj, ii]).max()))
    assert worst <= -FIELD_SINK + 0.01, "the field's coarse copy stands %.2f m over the survey somewhere" % (worst + FIELD_SINK)
    print("check: the field's coarse copy lies under the survey everywhere (at least %.2f m under)" % -worst)


def weight_maps(out, W):
    """The eight layer weights over the whole field as two pictures (Weights_A: layers 0-3, Weights_B: 4-7,
    RGBA, row 0 north, 4096 px over 10 km). The ground's material reads its weights from these by world
    position, so it doesn't hang on the tiles' vertex colours and UV channels surviving the import."""
    for name, ks in (("Weights_A", (0, 1, 2, 3)), ("Weights_B", (4, 5, 6, 7))):
        chans = []
        for k in ks:
            c = Image.fromarray(np.clip(W[k] * 255 + 0.5, 0, 255).astype(np.uint8), "L")
            chans.append(c.resize((WEIGHT_PX, WEIGHT_PX), Image.BILINEAR))
        Image.merge("RGBA", chans).save(os.path.join(out, name + ".png"))
    print("weights: Weights_A.png, Weights_B.png (%d px over the field)" % WEIGHT_PX)


MACRO_PX = 2048   # the ground's macro picture (about 5 m a pixel over the field)


def macro_map(out, meta, H, K, seed=23, Ty=None):
    """Macro.png over the field (RGBA, linear, row 0 north): what a hillside is made of beyond its class, for
    the ground's material to colour by (ue_build_estate.py MACRO). R: lightness, 0.5 even (big soft swathes and
    smaller patches). G: heather's share of the moor (dry knolls, ridges and the tops; patchy). B: dead bracken's
    (well-drained lower slopes under 250 m, rust in winter). A: wetness (hollows and flats: purple moor grass
    gone straw, rushes in the pasture). (Until 9 Dec every layer was one scan held to one colour: past a few
    hundred metres a hill was a single flat tan, and the hill across the glen from the yard read as cardboard.)"""
    c = meta["cell"]
    h = H[::2, ::2].astype(np.float32)                  # (4 m: plenty for swathes tens of metres across)
    k = K[::2, ::2]
    cell = 2 * c
    rng = np.random.default_rng(seed)
    hs = blur(h, 1)
    dz, dx = np.gradient(hs, cell)
    slope = np.hypot(dx, dz)
    convex = hs - blur(h, int(25 / cell))              # + on knolls and ridges, - in hollows (m)
    wet = np.clip((-convex - 0.3) / 1.5, 0, 1) * np.clip(1 - slope / 0.25, 0, 1)
    flat = np.clip(1 - slope / 0.08, 0, 1) * np.clip((h - 120) / 60, 0, 1)
    wet = np.clip(np.maximum(wet, 0.7 * flat) + 0.25 * value_noise(h.shape, 12, rng, octaves=2), 0, 1)
    n1, n2 = value_noise(h.shape, 24, rng, octaves=2), value_noise(h.shape, 16, rng, octaves=2)
    heather = 0.3 + 0.5 * np.clip(convex / 2.0, -1, 1) + np.clip((h - 160) / 250, 0, 0.35) + 0.45 * n1 - 0.6 * wet
    heather = np.clip((heather - 0.4) / 0.5, 0, 1)
    bracken = (np.clip((240 - h) / 80, 0, 1) * np.clip((slope - 0.12) / 0.15, 0, 1) * np.clip((0.9 - slope) / 0.3, 0, 1)
               * (1 - wet) * np.clip(0.4 + 0.9 * n2, 0, 1))
    light = 0.5 + 0.16 * value_noise(h.shape, 120, rng, octaves=2) + 0.08 * value_noise(h.shape, 10, rng)
    moor = (k == C_MOOR) | (k == C_PEAT)
    heather = np.where(moor | (k == C_ROCK), heather, heather * 0.3)
    if Ty is not None:
        # (Ground types: the swathes follow what the ground IS, so the colour you steer by is what the truck finds:
        # heather where it is heather, rust where the bracken is, straw over the tussock and the bog's wet. The
        # shape-led patches above still break them up inside.)
        t = Ty[::2, ::2]
        r = max(1, int(6 / cell))
        heather = np.clip(0.75 * blur(t == 3, r) + 0.35 * heather * blur(np.isin(t, (2, 3, 6)), r), 0, 1)
        bracken = np.clip(0.85 * blur(t == 5, r) + 0.25 * bracken * blur(t == 5, 3 * r), 0, 1)
        wet = np.clip(np.maximum(0.85 * blur(t == 4, r), 0.45 * blur(t == 2, r)) + 0.35 * wet * blur(np.isin(t, (1, 2, 4)), r), 0, 1)
        moor = moor | np.isin(t, (2, 3, 4, 5))
    chans = [light, heather, bracken, wet]
    img = [Image.fromarray(np.clip(ch * 255 + 0.5, 0, 255).astype(np.uint8), "L").resize((MACRO_PX, MACRO_PX), Image.BILINEAR)
           for ch in chans]
    Image.merge("RGBA", img).save(os.path.join(out, "Macro.png"))
    print("macro: Macro.png (%d px over the field): heather %.0f%%, bracken %.0f%%, wet %.0f%% of the moor" % (
        MACRO_PX, 100 * heather[moor].mean(), 100 * bracken[moor].mean(), 100 * wet[moor].mean()))


def bridge_mesh(b, H, meta):
    """An old concrete bridge: a deck slab on two abutments, parapets along both sides, mud along their feet. Sim frame, relative to (x, z)."""
    d = np.array(b["dir"], float); n = np.array([-d[1], d[0]])
    span, width = b["span"], b["width"]
    e0, e1 = b["ends"]
    prims = []

    def box(c0, c1, a0, a1, y0a, y0b, y1a, y1b):
        """A box from a0..a1 along the deck and c0..c1 across, bottom y0 (at a0, a1), top y1 (at a0, a1)."""
        P = []
        for a, yb, yt in ((a0, y0a, y1a), (a1, y0b, y1b)):
            for c in (c0, c1):
                p = d * a + n * c
                P.append([p[0], yb, p[1]]); P.append([p[0], yt, p[1]])
        P = np.array(P)          # 8 corners: (a0,c0,b),(a0,c0,t),(a0,c1,b),(a0,c1,t),(a1,c0,b),(a1,c0,t),(a1,c1,b),(a1,c1,t)
        faces = [(1, 3, 7, 5), (0, 4, 6, 2), (0, 1, 5, 4), (2, 6, 7, 3), (0, 2, 3, 1), (4, 5, 7, 6)]
        pos, nrm, idx = [], [], []
        centre = P.mean(0)
        for f in faces:
            q = P[list(f)]
            nn = np.cross(q[1] - q[0], q[2] - q[0])
            ln = np.linalg.norm(nn)
            if ln < 1e-9:
                continue
            nn = nn / ln
            if np.dot(nn, q.mean(0) - centre) < 0:
                q = q[::-1]; nn = -nn
            base = len(pos)
            pos += list(q); nrm += [nn] * 4
            idx += [(base, base + 1, base + 2), (base, base + 2, base + 3)]
        return np.array(pos), np.array(nrm), np.array(idx)

    def merge(parts, name, rgb):
        P, N, I = [], [], []
        off = 0
        for p, nn, i in parts:
            P.append(p); N.append(nn); I.append(i + off); off += len(p)
        P = np.concatenate(P); N = np.concatenate(N)
        uv = np.stack([P[:, 0] + P[:, 1] * 0.7, P[:, 2] + P[:, 1] * 0.7], -1)
        return {"material": {"name": name, "rgb": rgb}, "attributes": {"POSITION": P, "NORMAL": N, "TEXCOORD_0": uv},
                "indices": np.concatenate(I)}

    a0, a1 = -span / 2, span / 2
    t0, t1 = e0 + DECK_LIFT, e1 + DECK_LIFT
    bed = b["bed"]
    deck = box(-width / 2, width / 2, a0 - 0.3, a1 + 0.3, t0 - 0.55, t1 - 0.55, t0, t1)
    # Abutments: from under the bed up to the deck's underside, at each end, a little wider than the deck
    # (below, with the walls).
    # Each wall in two: a band of mud along its foot (its own material slot, BridgeMud: splashed off the deck
    # along the parapets, and the burn's spate line on the abutments) and the old concrete above it.
    par, mud = [], []
    for c in (-width / 2 - 0.25, width / 2 + 0.25):
        mud.append(box(c - 0.25, c + 0.25, a0 - 2.0, a1 + 2.0, t0 - 0.3, t1 - 0.3, t0 + MUD_BAND, t1 + MUD_BAND))
        par.append(box(c - 0.25, c + 0.25, a0 - 2.0, a1 + 2.0, t0 + MUD_BAND, t1 + MUD_BAND, t0 + 1.0, t1 + 1.0))
    ab = []
    for a, t in ((a0, t0), (a1, t1)):
        lo, hi = (a - 1.2, a + 0.6) if a < 0 else (a - 0.6, a + 1.2)
        top = t - 0.55
        line = min(bed + SPATE_LINE, top - 0.05)     # the spate's mud line, below the deck's underside
        mud.append(box(-width / 2 - 0.4, width / 2 + 0.4, lo, hi, bed - 0.6, bed - 0.6, line, line))
        ab.append(box(-width / 2 - 0.4, width / 2 + 0.4, lo, hi, line, line, top, top))
    prims.append(merge([deck], "BridgeDeck", [0.35, 0.34, 0.32]))
    prims.append(merge(ab + par, "BridgeStone", [0.42, 0.4, 0.37]))
    prims.append(merge(mud, "BridgeMud", [0.16, 0.12, 0.08]))
    return prims


MUD_BAND = 0.22       # m: the mud along the parapets' foot, above the deck
SPATE_LINE = 0.9      # m: the mud on the abutments, above the burn's bed


WATER_SINK = 0.05     # m: water edges under the ground beside them
JOIN_DROP = 0.03      # m: a burn under the water it runs into
STEEP_WATER = 0.5     # the least up-normal a burn's triangle keeps (about 60 degrees from flat)


def _hmin(H, i, j, r):
    """The lowest ground within r points of each (i, j)."""
    i = np.clip(np.asarray(i), 0, H.shape[1] - 1); j = np.clip(np.asarray(j), 0, H.shape[0] - 1)
    out = np.full(i.shape, np.inf)
    for dj in range(-r, r + 1):
        for di in range(-r, r + 1):
            out = np.minimum(out, H[np.clip(j + dj, 0, H.shape[0] - 1), np.clip(i + di, 0, H.shape[1] - 1)])
    return out


def _water_up(pos, tris):
    """Each triangle's normal's up (y) part, 0 for a vertical triangle, 1 for a flat one (either facing)."""
    p0, p1, p2 = pos[tris[:, 0]], pos[tris[:, 1]], pos[tris[:, 2]]
    n = np.cross(p1 - p0, p2 - p0)
    return np.abs(n[:, 1]) / np.maximum(np.linalg.norm(n, axis=1), 1e-12)


def _flat_prim(name, pos, idx, uv_scale=1.0):
    n = np.zeros_like(pos); n[:, 1] = 1.0
    return {"material": {"name": name, "rgb": [0.05, 0.08, 0.07], "rough": 0.05},
            "attributes": {"POSITION": pos, "NORMAL": n, "TEXCOORD_0": pos[:, [0, 2]] * uv_scale},
            "indices": idx}


def water_meshes(meta, H, K, feats, plugin=True):
    """([(name, prim)], bodies): the burns' ribbons (by 2.5 km square), and the sea, the lochs and the rivers:
    with plugin (the default) as the Water plugin's bodies (Tools/water/water_bodies.py), else as meshes too
    (the sea in the field, the lochs, the rivers' ribbons, the far sea)."""
    cell, x0, z0 = meta["cell"], meta["x0"], meta["z0"]
    names = {c[1]: c[0] for c in CLASSES}
    sea_level = float(feats.get("seaLevel") or meta.get("seaLevel") or 0.5)
    out = []
    bodies = {"ocean": None, "lakes": [], "rivers": []}

    def ground(x, z):
        """The field's ground at (x, z), bilinear, vectorised (a river's drawn width: water_bodies.drawn_width)."""
        fi = np.clip((np.asarray(x) - x0) / cell, 0, H.shape[1] - 1.001)
        fj = np.clip((np.asarray(z) - z0) / cell, 0, H.shape[0] - 1.001)
        i, j = np.floor(fi).astype(int), np.floor(fj).astype(int)
        u, v = fi - i, fj - j
        return ((H[j, i] * (1 - u) + H[j, i + 1] * u) * (1 - v) + (H[j + 1, i] * (1 - u) + H[j + 1, i + 1] * u) * v)

    # Where water already is (a 2 m mask): the sea, then the lochs, then each burn, biggest first.
    wet = np.zeros(H.shape, bool)
    # -- the sea in the field: 8 m blocks holding any seabed --
    B = 4
    sea = K == names["seabed"]
    nb = (H.shape[0] - 1) // B
    blk = sea[:nb * B, :nb * B].reshape(nb, B, nb, B).any(axis=(1, 3))
    if blk.any():
        vi, vj = np.meshgrid(np.arange(nb + 1) * B, np.arange(nb + 1) * B)
        low = _hmin(H, vi, vj, 4) - WATER_SINK
        yv = np.where(H[vj, vi] < sea_level, sea_level, np.minimum(sea_level, low))
        # The field's edge meets the far sea at the sea's own level wherever the edge is sea.
        edge = (vi == 0) | (vj == 0) | (vi == nb * B) | (vj == nb * B)
        yv = np.where(edge & (low >= sea_level - 1.0), sea_level, yv)
        pos = np.stack([x0 + vi * cell, yv, z0 + vj * cell], -1).reshape(-1, 3)
        idx = grid_indices(nb + 1, nb + 1, blk)
        used = np.unique(idx); remap = np.full(len(pos), -1); remap[used] = np.arange(len(used))
        if plugin:
            bodies["ocean"] = water_bodies.ocean(blk, B, cell, x0, z0, sea_level)
        else:
            out.append(("Water_Sea", _flat_prim("Sea", pos[used], remap[idx], 0.05)))
        wet[:nb * B, :nb * B] |= np.repeat(np.repeat(blk, B, 0), B, 1)
    # -- the lochs: their bed cells near each loch's middle, at its level --
    lpos, lidx = [], []
    bed = K == names["bed"]
    for l in feats.get("lochs", []):
        r = int(math.ceil(math.sqrt(l["cells"]) * 2 + 4))
        ci, cj = int(round((l["x"] - x0) / cell)), int(round((l["z"] - z0) / cell))
        i0, i1 = max(ci - r, 0), min(ci + r, H.shape[1] - 1)
        j0, j1 = max(cj - r, 0), min(cj + r, H.shape[0] - 1)
        h = H[j0:j1 + 1, i0:i1 + 1]
        cells = (h[:-1, :-1] < l["level"]) | (h[1:, :-1] < l["level"]) | (h[:-1, 1:] < l["level"]) | (h[1:, 1:] < l["level"])
        cells &= ~wet[j0:j1, i0:i1]
        if not cells.any():
            continue
        if plugin:
            lk = water_bodies.lake(cells, i0, j0, cell, x0, z0, l["level"])
            if lk:
                bodies["lakes"].append(lk)
            wet[j0:j1, i0:i1] |= cells
            continue
        vi, vj = np.meshgrid(np.arange(i0, i1 + 1), np.arange(j0, j1 + 1))
        yv = np.minimum(l["level"], _hmin(H, vi, vj, 1) - WATER_SINK)
        yv = np.where(h < l["level"], l["level"], yv)
        pos = np.stack([x0 + vi * cell, yv, z0 + vj * cell], -1).reshape(-1, 3)
        idx = grid_indices(i1 - i0 + 1, j1 - j0 + 1, cells)
        idx = idx[_water_up(pos, idx) >= STEEP_WATER]      # no standing slabs at a steep shore
        if not len(idx):
            continue
        used = np.unique(idx); remap = np.full(len(pos), -1); remap[used] = np.arange(len(used))
        base = sum(len(p) for p in lpos)
        lpos.append(pos[used]); lidx.append(remap[idx] + base)
        wet[j0:j1, i0:i1] |= cells
    if lpos:
        lp = _flat_prim("Loch", np.concatenate(lpos), np.concatenate(lidx), 0.1)
        # Class 3 in TEXCOORD_2.y: a loch rises with the mean of the burns' and river's spate.
        lp["attributes"]["TEXCOORD_2"] = np.tile(np.array([[0.0, 3.0]]), (len(lp["attributes"]["POSITION"]), 1))
        out.append(("Water_Lochs", lp))
    # -- the burns: ribbons on their water line, biggest first; each stops in the water before it --
    Q = 4
    pieces = {}
    for s in sorted(feats["streams"], key=lambda s: (s["kind"] != "river", -len(s["line"]))):
        line = np.array(s["line"], np.float64)
        water = np.array(s["water"], np.float64)
        if len(line) < 2:
            continue
        ii = np.round((line[:, 0] - x0) / cell).astype(int); jj = np.round((line[:, 1] - z0) / cell).astype(int)
        inwet = wet[np.clip(jj, 0, H.shape[0] - 1), np.clip(ii, 0, H.shape[1] - 1)]
        drop = np.zeros(len(line))
        if inwet.any():
            # Keep the dry runs, each carried 2 points into the water it meets, there dropped under it.
            keep = ~inwet
            grow = keep.copy()
            for k in (1, 2):
                grow[:-k] |= keep[k:]; grow[k:] |= keep[:-k]
            drop = np.where(inwet, JOIN_DROP, 0.0)
            keep = grow
        else:
            keep = np.ones(len(line), bool)
        half = s["width"] / 2 + 0.8
        speed = ford_water.design_current(line, water, np.array(s.get("bed", list(water - 0.22)), np.float64))
        dense = ford_water.ford_mask(line, feats.get("fords", []))
        d = np.gradient(line, axis=0); d /= np.maximum(np.hypot(d[:, 0], d[:, 1]), 1e-9)[:, None]
        nrm = np.stack([-d[:, 1], d[:, 0]], 1)
        runs = np.split(np.arange(len(line)), np.where(np.diff(keep.astype(int)) != 0)[0] + 1)
        for run in runs:
            if not keep[run[0]] or len(run) < 2:
                continue
            P, Wl = line[run], water[run] - drop[run]
            if plugin and s["kind"] == "river":
                # A Water plugin river on the burn's own line and water line (Tools/water/water_bodies.py).
                bedl = np.array(s.get("bed", list(water - 0.22)), np.float64)[run]
                ends = "water" if inwet[run[0]] or inwet[run[-1]] else ""
                drawn = water_bodies.drawn_width(P, nrm[run], water[run], half, ground)
                bodies["rivers"].append(water_bodies.river(s.get("name") or "river", P, water[run],
                                                           np.full(len(run), 2 * half), np.maximum(water[run] - bedl, 0.05),
                                                           speed[run], ends, drawn))
                continue
            rows, depths = [], []
            for o in (-half, 0.0, half):
                q = P + nrm[run] * o
                if o == 0.0:
                    y = Wl
                else:
                    qi = np.round((q[:, 0] - x0) / cell).astype(int); qj = np.round((q[:, 1] - z0) / cell).astype(int)
                    y = np.minimum(Wl, _hmin(H, qi, qj, 1) - WATER_SINK)
                rows.append(np.stack([q[:, 0], y, q[:, 1]], -1))
                depths.append(np.maximum(0.0, y - survey_at(meta, H, q[:, 0], q[:, 1])))
            # The flow (along the burn, metres) in TEXCOORD_0.x, across in .y: the material runs its ripples
            # down it; the current and depth in TEXCOORD_1; the fords' stretches cut dense (TEXCOORD_2.x).
            # Tools/water/ford_water.py (Docs/Water.md).
            along = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(P, axis=0).T))])
            pos, uv, uv1, uv2, tris = ford_water.ribbon_run(rows, along, half, speed[run], depths, dense[run],
                                                            lambda x, z: survey_at(meta, H, x, z))
            # The water's class for its spate lift in TEXCOORD_2.y: 1 a burn, 2 the river (water_material.py).
            uv2[:, 1] = 2.0 if s["kind"] == "river" else 1.0
            # Wound to face up (+y): the cross of two edges in x-z.
            p0, p1, p2 = pos[tris[:, 0]], pos[tris[:, 1]], pos[tris[:, 2]]
            up = (p1[:, 2] - p0[:, 2]) * (p2[:, 0] - p0[:, 0]) - (p1[:, 0] - p0[:, 0]) * (p2[:, 2] - p0[:, 2])
            tris = np.where((up < 0)[:, None], tris[:, [0, 2, 1]], tris)
            # No standing slabs: a triangle steeper than STEEP_WATER (a fall, or a bank edge dropped to the
            # ground) would mirror the hillside behind it upside down. The bed shows through the gap instead.
            tris = tris[_water_up(pos, tris) >= STEEP_WATER]
            if not len(tris):
                continue
            mid = P[len(P) // 2]
            key = (min(int((mid[0] - x0) / (meta["sizeX"] / Q)), Q - 1), min(int((mid[1] - z0) / (meta["sizeZ"] / Q)), Q - 1))
            pc = pieces.setdefault(key, {"P": [], "U": [], "U1": [], "U2": [], "I": [], "n": 0})
            pc["P"].append(pos); pc["U"].append(uv); pc["U1"].append(uv1); pc["U2"].append(uv2)
            pc["I"].append(tris + pc["n"]); pc["n"] += len(pos)
        # This burn's water now: its 2 m footprint.
        for o in np.linspace(-half, half, int(half) + 2):
            q = line[keep] + nrm[keep] * o
            qi = np.clip(np.round((q[:, 0] - x0) / cell).astype(int), 0, H.shape[1] - 1)
            qj = np.clip(np.round((q[:, 1] - z0) / cell).astype(int), 0, H.shape[0] - 1)
            wet[qj, qi] = True
    for (qi, qj), pc in sorted(pieces.items()):
        pos = np.concatenate(pc["P"])
        prim = _flat_prim("Burn", pos, np.concatenate(pc["I"]))
        prim["attributes"]["TEXCOORD_0"] = np.concatenate(pc["U"])
        prim["attributes"]["TEXCOORD_1"] = np.concatenate(pc["U1"])
        prim["attributes"]["TEXCOORD_2"] = np.concatenate(pc["U2"])
        out.append(("Water_Burns_%d_%d" % (qi, qj), prim))
    if plugin:
        return out, bodies
    # -- the far sea: four slabs round the field, out to the far hills' edge, at sea level --
    hx, hz = meta["sizeX"] / 2, meta["sizeZ"] / 2
    F = FAR_HALF
    rects = [(-F, -F, F, -hz), (-F, hz, F, F), (-F, -hz, -hx, hz), (hx, -hz, F, hz)]
    fp, fi = [], []
    for (ax, az, bx, bz) in rects:
        # (In 1 km squares, so the far sea's shading and fog work on more than 4 corners.)
        xs = np.linspace(ax, bx, max(2, int(round((bx - ax) / 1000)) + 1))
        zs = np.linspace(az, bz, max(2, int(round((bz - az) / 1000)) + 1))
        X, Z = np.meshgrid(xs, zs)
        pos = np.stack([X, np.full(X.shape, sea_level), Z], -1).reshape(-1, 3)
        idx = grid_indices(len(xs), len(zs))
        base = sum(len(p) for p in fp)
        fp.append(pos); fi.append(idx + base)
    out.append(("Water_FarSea", _flat_prim("Sea", np.concatenate(fp), np.concatenate(fi), 0.05)))
    return out, bodies


def survey_at(meta, H, x, z):
    """The ground contract's height at (x, z): the cell split from (+x,-z) to (-x,+z), linear on each half."""
    fi = (x - meta["x0"]) / meta["cell"]; fj = (z - meta["z0"]) / meta["cell"]
    i = np.clip(np.floor(fi).astype(int), 0, H.shape[1] - 2); j = np.clip(np.floor(fj).astype(int), 0, H.shape[0] - 2)
    u, v = fi - i, fj - j
    h00, h10, h01, h11 = H[j, i], H[j, i + 1], H[j + 1, i], H[j + 1, i + 1]
    return np.where(u + v <= 1, h00 + (h10 - h00) * u + (h01 - h00) * v, h11 + (h01 - h11) * (1 - u) + (h10 - h11) * (1 - v))


def check_water(out, man, meta, H):
    """No water triangle lies in the ground's plane: none has its corners and middle all within 2 cm of it."""
    from glb import read_glb, accessor
    flat, total, steep = 0, 0, 0
    for w in man["water"]:
        js, b = read_glb(os.path.join(out, w["file"]))
        pr = js["meshes"][0]["primitives"][0]
        T = accessor(js, b, pr["attributes"]["POSITION"]).astype(np.float64)[accessor(js, b, pr["indices"]).reshape(-1, 3)]
        c = T.mean(1)
        on = (np.abs(c[:, 0]) < meta["sizeX"] / 2 - 1) & (np.abs(c[:, 2]) < meta["sizeZ"] / 2 - 1)
        T, c = T[on], c[on]
        near = np.abs(c[:, 1] - survey_at(meta, H, c[:, 0], c[:, 2])) < 0.02
        for k in range(3):
            near &= np.abs(T[:, k, 1] - survey_at(meta, H, T[:, k, 0], T[:, k, 2])) < 0.02
        flat += int(near.sum()); total += len(c)
        n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
        steep += int((np.abs(n[:, 1]) < STEEP_WATER * np.maximum(np.linalg.norm(n, axis=1), 1e-12)).sum())
    assert flat == 0, "%d water triangles lie in the ground's plane" % flat
    assert steep == 0, "%d water triangles stand steeper than 60 degrees (they mirror the hills upside down)" % steep
    print("check: none of %d water triangles lies in the ground's plane or stands steep" % total)


def check_terrain(out, man, meta, H):
    """Read the files back: neighbouring tiles meet exactly (same edge points), every tile point is the
    survey's height (the ground contract), and no bridge deck lies in the plane of the ground it meets."""
    from glb import read_glb, accessor
    by = {t["name"]: t for t in man["tiles"]}
    def world(name):
        js, b = read_glb(os.path.join(out, by[name]["file"]))
        p = accessor(js, b, js["meshes"][0]["primitives"][0]["attributes"]["POSITION"]).astype(np.float64).copy()
        p[:, 0] += by[name]["at"][0] / 100; p[:, 2] += by[name]["at"][1] / 100
        return p
    bad = 0
    for name in ("T_04_07", "T_10_10", "T_15_03"):
        if name not in by:
            continue
        p = world(name)
        top = p[: (TILE + 1) ** 2]
        i = np.round((top[:, 0] - meta["x0"]) / meta["cell"]).astype(int)
        j = np.round((top[:, 2] - meta["z0"]) / meta["cell"]).astype(int)
        bad += int(np.abs(top[:, 1] - H[j, i]).max() > 1e-3)
        ti, tj = int(name[2:4]), int(name[5:7])
        east = "T_%02d_%02d" % (ti + 1, tj)
        if east in by:
            q = world(east)[: (TILE + 1) ** 2]
            a_ = top.reshape(TILE + 1, TILE + 1, 3)[:, -1]
            b_ = q.reshape(TILE + 1, TILE + 1, 3)[:, 0]
            bad += int(np.abs(a_ - b_).max() > 1e-3)
    assert bad == 0, "terrain tiles don't meet the survey or each other"
    print("check: tiles are the survey's heights and meet their neighbours exactly")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default=os.path.join(REPO, "Data", "Maps", "Estate"))
    ap.add_argument("--far", default=os.path.join(REPO, "build", "map", "far"))
    ap.add_argument("--out", default=os.path.join(REPO, "build", "map", "terrain"))
    ap.add_argument("--only", default="", help="tiles, far, bridges or water (default: all)")
    ap.add_argument("--mesh-water", action="store_true",
                    help="the sea, lochs and rivers as meshes, not Water plugin bodies (the old way; Docs/Water.md)")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    meta, H, K, S = load_field(a.data)
    feats = json.load(open(os.path.join(a.data, "features.json")))
    N = normals(H, meta["cell"])
    man = {"about": "Made by Tools/map/make_terrain.py from Data/Maps/Estate. Positions in Unreal cm (x, y, z) = (100 x, 100 z, 100 y) of the sim's.",
           "tiles": [], "far": [], "bridges": [], "water": []}
    old = os.path.join(a.out, "terrain.json")
    if a.only and os.path.exists(old):
        # Remaking one kind: keep what the last run made of the others.
        prev = json.load(open(old))
        for k in ("tiles", "far", "bridges", "water"):
            if k != a.only:
                man[k] = prev.get(k, [])
        if a.only != "tiles" and "pit_cells" in prev:
            man["pit_cells"] = prev["pit_cells"]
        if a.only != "tiles" and "weights" in prev:
            man["weights"] = prev["weights"]
        if a.only != "tiles" and "macro" in prev:
            man["macro"] = prev["macro"]
        if a.only != "water" and "water_bodies" in prev:
            man["water_bodies"] = prev["water_bodies"]
    nt = (meta["nx"] - 1) // TILE
    if a.only in ("", "tiles"):
        # The ground under the shed's inspection pit is left out, or it would fill the pit (Tools/shed/bays.py;
        # the shed's floor slab covers the cells' ragged edge).
        cut = shed_bays.cells_cut(meta, shed_bays.estate_ground_holes(REPO))
        print("pit: %d ground cells left out under the shed's inspection pit" % len(cut))
        man["pit_cells"] = sorted([list(c) for c in cut])   # (Tools/shed/ue_shed.py checks the tiles have them out)
        W = layer_weights(K, Ty=GT.read(a.data))   # (a minute: only for the tiles and their weight pictures)
        for tj in range(nt):
            for ti in range(nt):
                prim, (ox, oz), lo, hi = tile_mesh(meta, H, N, W, ti, tj, cut)
                name = "T_%02d_%02d" % (ti, tj)
                write_glb(os.path.join(a.out, name + ".glb"), name, [prim])
                man["tiles"].append({"name": name, "file": name + ".glb", "at": [ox * 100, oz * 100, 0.0],
                                     "low": lo, "high": hi, "size": TILE * meta["cell"]})
        print("tiles: %d of %d x %d m" % (nt * nt, TILE * meta["cell"], TILE * meta["cell"]))
        weight_maps(a.out, W)
        man["weights"] = {"files": ["Weights_A.png", "Weights_B.png"], "x0": meta["x0"] * 100, "z0": meta["z0"] * 100,
                          "size": meta["sizeX"] * 100}
        macro_map(a.out, meta, H, K, Ty=GT.read(a.data))
        man["macro"] = {"file": "Macro.png", "x0": meta["x0"] * 100, "z0": meta["z0"] * 100, "size": meta["sizeX"] * 100}
    if a.only in ("", "far") and os.path.isdir(a.far):
        for name, prim in far_ring(meta, H, a.far):
            fn = "Far_%s" % name
            write_glb(os.path.join(a.out, fn + ".glb"), fn, [prim])
            man["far"].append({"name": fn, "file": fn + ".glb", "at": [0.0, 0.0, 0.0]})
        print("far hills: 4 pieces, %d m cells out to %d km" % (FAR_CELL, FAR_HALF / 1000))
    if a.only in ("", "far"):
        under_cut = shed_bays.cells_cut(meta, shed_bays.estate_ground_holes(REPO))
        for name, prim in field_under(meta, H, under_cut):
            fn = "Far_Field_%s" % name
            write_glb(os.path.join(a.out, fn + ".glb"), fn, [prim])
            man["far"].append({"name": fn, "file": fn + ".glb", "at": [0.0, 0.0, 0.0]})
        print("field under the tiles: 4 pieces, %d m cells, wholly under the survey, drawn everywhere" % FIELD_CELL)
    if a.only in ("", "bridges"):
        for k, b in enumerate(feats["bridges"]):
            fn = "Bridge_%02d" % k
            write_glb(os.path.join(a.out, fn + ".glb"), fn, bridge_mesh(b, H, meta))
            man["bridges"].append({"name": fn, "file": fn + ".glb", "at": [b["x"] * 100, b["z"] * 100, 0.0],
                                   "stream": b["stream"], "way": b["wayKind"]})
        print("bridges: %d" % len(feats["bridges"]))
    if a.only in ("", "water"):
        pieces, bodies = water_meshes(meta, H, K, feats, plugin=not a.mesh_water)
        for fn, prim in pieces:
            write_glb(os.path.join(a.out, fn + ".glb"), fn, [prim])
            man["water"].append({"name": fn, "file": fn + ".glb", "at": [0.0, 0.0, 0.0],
                                 "kind": "sea" if "Sea" in fn else ("loch" if "Loch" in fn else "burn")})
        print("water: %d pieces" % len(man["water"]))
        man.pop("water_bodies", None)
        if not a.mesh_water:
            json.dump(bodies, open(os.path.join(a.out, "water_bodies.json"), "w"), indent=1)
            man["water_bodies"] = "water_bodies.json"
            print("water bodies: the sea, %d lochs, %d river runs (%d points from %d)" % (
                len(bodies["lakes"]), len(bodies["rivers"]), sum(len(r["points"]) for r in bodies["rivers"]),
                sum(r["full"] for r in bodies["rivers"])))
            print(water_bodies.check(bodies, feats))
        check_water(a.out, man, meta, H)
    if man["tiles"] and a.only in ("", "tiles"):
        check_terrain(a.out, man, meta, H)
    json.dump(man, open(os.path.join(a.out, "terrain.json"), "w"), indent=1)


if __name__ == "__main__":
    main()

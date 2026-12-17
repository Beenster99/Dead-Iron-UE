"""The estate's rocks: boulders, outcrops and scree, placed from the map's own ground, written as the
trees' DIT1 chunk files (Tools/map/make_trees.py's docstring) into Data/Maps/Estate/Rocks with rocks.json
beside them, and drawn by a second ADIFoliage actor (TreesDir "Rocks", bIsTrees false,
bColliderFitsHeight: Tools/map/ue_foliage.py place_rocks).

    python Tools/map/make_rocks.py            (the estate)
    python Tools/map/make_rocks.py --pack <a baked map's pack folder>

Where they lie (14 Dec 2026, the terrain pass; Kintyre: schist and grit hills, glacial erratics):
  crags      the ground's ROCK class and the steepest ground (slope over 1): outcrops (the scar models) and
             big boulders, packed close;
  scree      below a crag, downhill within SCREE_M, on slopes 0.45 to 1: small stones and scree spreads,
             thickest at the crag's foot;
  burns      within BURN_M of a burn's bed on its banks: mossy boulders, a few to each 100 m;
  moor       open hill (moor, peat, grass): lone erratics, one to a few hectares, sometimes in a little group;
  woods      under the trees: a few mossy boulders;
  shore      along the shore: beach boulders and the odd rock formation.
Never on (or right beside) a way, the yard, a burn's bed, a bridge, a site, the trucks' way out of the yard,
or in the sea.

Models: our own (the HouseBuilder rocks in Data/Env/FredDibnah, imported by Tools/env/ue_import_env.py to
/Game/Env/FredDibnah/landscape), each kind standing in for a scanned set (Data/Foliage/scanned.json
"rocks": the person's Megascans boulders, never in git) which Settings > Graphics > Scanned trees and plants
switches to. A rock's "trunk" in rocks.json is its half width (its collider's radius); rocks 0.8 m tall or
more are solid (trucks hit them, people can't walk through them).
"""
import argparse, json, math, os, struct, sys, time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import foliage_land as FL
import ground_types as GT   # noqa: E402

REPO = FL.REPO
FD = os.path.join(REPO, "Data", "Env", "FredDibnah", "Models", "landscape")
OUT = os.path.join(FL.ESTATE, "Rocks")

SCREE_M = 30.0        # m below a crag that scree reaches
BURN_M = 6.0          # m from a burn's bed that its boulders lie
STEEP = 0.9           # the steepest ground (rise over run) a loose rock lies on: on a cliff it would hang from the face
STEEP_OUTCROP = 1.4   # ... and an outcrop, which is part of the crag
SOLID_M = 0.8         # m: a rock this tall or more is an obstacle
SINK = 0.25           # of a rock's height buried (more on a slope: its foot is set at the lowest ground)

# kind: (model files, the size range it's scaled to (tallest m), mossy?)
KINDS = {
    "outcrop": (["landscape.rock.scar_%s" % c for c in "abcd"], (2.5, 6.0)),
    # (Four times over: eight slots, so each of the eight scanned boulders that stand in for ours is used.)
    "boulder": (["landscape.rock.boulder_3", "landscape.rock.boulder_2"] * 4, (0.8, 2.2)),
    "stone": (["landscape.rock.gritstone_%02d" % k for k in range(12)] + ["landscape.rock.boulder_1"], (0.25, 0.8)),
    "scree": (["landscape.rock.scree_a", "landscape.rock.scree_b"], (0.25, 0.6)),
}
# Per place: (count per hectare of that ground, {kind: share}, group size (mean, a cluster of rocks round a
# point), group spread m).
PLACES = {
    "crag": (30.0, {"outcrop": 0.25, "boulder": 0.45, "stone": 0.3}, 3.0, 4.0),
    "scree": (40.0, {"scree": 0.55, "stone": 0.4, "boulder": 0.05}, 4.0, 5.0),
    "burn": (12.0, {"boulder": 0.55, "stone": 0.45}, 2.0, 3.0),
    "moor": (0.35, {"boulder": 0.6, "stone": 0.4}, 1.6, 4.0),
    # (Ground types, Docs/GroundTypes.md: heather hides stones; the boulder fields are the open hill's own rock.)
    "heath": (1.4, {"boulder": 0.3, "stone": 0.7}, 1.8, 3.0),
    "boulderfield": (24.0, {"boulder": 0.5, "stone": 0.45, "outcrop": 0.05}, 3.0, 5.0),
    "wood": (0.8, {"boulder": 0.5, "stone": 0.5}, 1.5, 3.0),
    "shore": (5.0, {"boulder": 0.6, "stone": 0.4}, 2.0, 4.0),
}


def glb_bounds(path):
    """(width x, height y, depth z, lowest y) of a .glb's every POSITION accessor."""
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + n])
    acc = [a for a in j["accessors"] if "min" in a and len(a["min"]) == 3]
    lo = [min(a["min"][i] for a in acc) for i in range(3)]
    hi = [max(a["max"][i] for a in acc) for i in range(3)]
    return hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], lo[1]


def models():
    """The model list (rocks.json "models": the model byte indexes it) and each kind's model indices."""
    out, by_kind = [], {}
    for kind, (files, _) in KINDS.items():
        for f in files:
            p = os.path.join(FD, f + ".glb")
            if not os.path.exists(p):
                print("WARNING: no %s" % p)
                continue
            w, h, d, low = glb_bounds(p)
            by_kind.setdefault(kind, []).append(len(out))
            out.append({"name": "SM_" + f, "species": kind, "height": round(h, 3), "radius": round(max(w, d) / 2, 3),
                        "trunk": round(0.42 * min(w, d), 3), "low": round(low, 3), "conifer": False, "evergreen": True,
                        "mesh": "/Game/Env/FredDibnah/landscape/SM_" + f.replace(".", "_")})
    return out, by_kind


def slope_of(est):
    gz, gx = np.gradient(est.H, est.cell)
    return np.hypot(gx, gz)


def places(est):
    """Each place's mask on the grid."""
    K = est.K
    s = slope_of(est)
    step = lambda m: max(1, int(round(m / est.cell)))   # noqa: E731
    crag = (K == FL.ROCK) | (s > 1.0)
    # Below a crag: within SCREE_M of it and lower than it (the crag's own height, spread out).
    near_crag = FL.dilate(crag, step(SCREE_M)) & ~crag
    crag_h = np.where(crag, est.H, -1e9).astype(np.float32)
    high = FL.dilate(crag, 0)
    for _ in range(step(SCREE_M)):
        g = crag_h.copy()
        g[1:] = np.maximum(g[1:], crag_h[:-1]); g[:-1] = np.maximum(g[:-1], crag_h[1:])
        g[:, 1:] = np.maximum(g[:, 1:], crag_h[:, :-1]); g[:, :-1] = np.maximum(g[:, :-1], crag_h[:, 1:])
        crag_h = g
    scree = near_crag & (crag_h > est.H + 2.0) & (s > 0.45) & (s <= 1.0)
    beds = K == FL.BED
    lines = [np.asarray(st["line"]) for st in est.features.get("streams", [])]
    lines = [ln[:, [0, 1]] if ln.shape[1] == 2 else ln[:, [0, 2]] for ln in lines if len(ln) > 1]
    if lines:
        beds = beds | FL.rasterise_lines(est, lines)
    burn = FL.dilate(beds, step(BURN_M)) & ~FL.dilate(beds, 1) & (s > 0.15)
    moor = np.isin(K, (FL.MOOR, FL.PEAT, FL.GRASS, FL.RUSH)) & ~crag & ~scree & ~burn
    wood = np.isin(K, (FL.WOOD, FL.FOREST)) & ~crag & ~burn
    shore = FL.dilate(K == FL.SHORE, 2) & (est.H > est.sea + 0.2)
    del high
    out = {"crag": crag, "scree": scree, "burn": burn, "moor": moor, "wood": wood, "shore": shore}
    Ty = GT.read(est.folder)
    if Ty is not None:
        field = (Ty == GT.BOULDER) & ~crag & ~scree & ~burn & (s <= STEEP)
        heath = moor & (Ty == GT.HEATHER) & ~field
        out["boulderfield"] = field
        out["heath"] = heath
        out["moor"] = moor & ~field & ~heath
    return out


def blocked(est):
    """Where no rock may lie: the ways, the yard, bridges, mud and ruins (each 3 m wider), beds and the sea."""
    K = est.K
    ways = np.isin(K, (FL.TRACK, FL.ROAD, FL.YARD, FL.MUD, FL.BRIDGE, FL.RUIN))
    # (A burn's bed only 1 cell wider: its boulders lie on the banks right beside the water.)
    return FL.dilate(ways, max(1, int(round(3.0 / est.cell)))) | FL.dilate(K == FL.BED, 1) | (est.H < est.sea + 0.2)


def scatter(est, mask, per_ha, group, spread, rng):
    """Group centres at per_ha / group per hectare of mask (Poisson), then each group's rocks round it."""
    cells = np.flatnonzero(mask.ravel())
    if not len(cells):
        return np.zeros((0, 2))
    ha = len(cells) * est.cell ** 2 / 1e4
    n_groups = rng.poisson(ha * per_ha / group)
    pick = rng.choice(cells, n_groups)
    j, i = np.unravel_index(pick, mask.shape)
    cx = est.x0 + i * est.cell + rng.uniform(-0.5, 0.5, n_groups) * est.cell
    cz = est.z0 + j * est.cell + rng.uniform(-0.5, 0.5, n_groups) * est.cell
    sizes = 1 + rng.poisson(max(group - 1, 0), n_groups)
    X = np.repeat(cx, sizes) + rng.normal(0, spread, sizes.sum())
    Z = np.repeat(cz, sizes) + rng.normal(0, spread, sizes.sum())
    jj, ii = est.point(X, Z)
    keep = mask[jj, ii]
    return np.stack([X[keep], Z[keep]], 1)


def write_chunks(est, out, X, Y, Z, model, yaw, scale, flags, nmodels):
    """DIT1, as make_trees.write_chunks (10 bytes a rock), files t_<i>_<j>.bin."""
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        if f.startswith("t_") and f.endswith(".bin"):
            os.remove(os.path.join(out, f))
    size = est.chunk_cells * est.cell
    ci = np.clip(np.floor((X - est.x0) / size).astype(int), 0, est.meta["chunksX"] - 1)
    cj = np.clip(np.floor((Z - est.z0) / size).astype(int), 0, est.meta["chunksZ"] - 1)
    total = 0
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
            with open(os.path.join(out, "t_%d_%d.bin" % (a, b)), "wb") as f:
                f.write(b"DIT1" + struct.pack("<IHH", len(rec), nmodels, 0) + rec.tobytes())
            total += len(rec)
    return total


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pack", help="a baked map's pack folder: its rocks, with the estate's models")
    ap.add_argument("--seed", type=int, default=0, help="0: the map's own (map.json) or 23")
    args = ap.parse_args()
    t0 = time.time()
    est_dir, out, seed = FL.ESTATE, OUT, 23
    if args.pack:
        est_dir, out = args.pack, os.path.join(args.pack, "Rocks")
        seed = int(json.load(open(os.path.join(args.pack, "map.json"))).get("seed", 23))
    seed = args.seed or seed
    rng = np.random.default_rng(seed + 1000)
    est = FL.Estate(est_dir)
    spec_models, by_kind = models()
    if not spec_models:
        sys.exit("no rock models in %s" % FD)
    P = places(est)
    block = blocked(est)
    sites = est.features.get("sites", {})
    st = est.features.get("start")

    Xs, Zs, kinds = [], [], []
    counts = {}
    for place, (per_ha, share, group, spread) in PLACES.items():
        if place not in P:
            continue
        pts = scatter(est, P[place] & ~block, per_ha, group, spread, rng)
        if not len(pts):
            continue
        names = list(share); w = np.array([share[k] for k in names], float); w /= w.sum()
        k = rng.choice(len(names), len(pts), p=w)
        Xs.append(pts[:, 0]); Zs.append(pts[:, 1]); kinds.append(np.array(names, object)[k])
        counts[place] = int(len(pts))
    X = np.concatenate(Xs); Z = np.concatenate(Zs); kind = np.concatenate(kinds)
    keep = np.ones(len(X), bool)
    for s in sites.values():
        keep &= np.hypot(X - s["x"], Z - s["z"]) > s.get("radius", 10) + 6
    if st:
        fx, fz = -math.sin(st["yaw"]), -math.cos(st["yaw"])
        a = (X - st["x"]) * fx + (Z - st["z"]) * fz
        c = -(X - st["x"]) * fz + (Z - st["z"]) * fx
        keep &= ~((a > -10) & (a < 35) & (np.abs(c) < 18))
    for b in est.features.get("bridges", []):
        keep &= np.hypot(X - b["x"], Z - b["z"]) > b.get("span", 10) / 2 + 8
    jj, ii = est.point(X, Z)
    keep &= ~block[jj, ii]
    keep &= slope_of(est)[jj, ii] <= np.where(kind == "outcrop", STEEP_OUTCROP, STEEP)
    X, Z, kind = X[keep], Z[keep], kind[keep]

    n = len(X)
    model = np.zeros(n, np.uint8); scale = np.zeros(n); tall = np.zeros(n)
    for kd, idx in by_kind.items():
        m = np.flatnonzero(kind == kd)
        if not len(m):
            continue
        lo, hi = KINDS[kd][1]
        # Sizes: many small, few big (a power law across the kind's range).
        want = lo * (hi / lo) ** (rng.uniform(0, 1, len(m)) ** 2.2)
        pick = np.array(idx)[rng.integers(0, len(idx), len(m))]
        h = np.array([spec_models[p]["height"] for p in pick])
        model[m] = pick
        scale[m] = np.clip(want / np.maximum(h, 1e-3), 1 / 128, 1.98)
        tall[m] = h * scale[m]
    # The foot: the lowest ground under the rock's middle (0.6 of its spread: out to its edge, a slope hid the
    # whole rock), buried SINK of its height.
    rad = np.array([spec_models[k]["radius"] for k in model]) * scale * 0.6
    lo = np.min([est.height(X + dx * rad, Z + dz * rad)
                 for dx, dz in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1), (0.7, 0.7), (-0.7, 0.7), (0.7, -0.7), (-0.7, -0.7))], axis=0)
    low = np.array([spec_models[k]["low"] for k in model]) * scale
    Y = lo - low - SINK * tall
    flags = (tall >= SOLID_M).astype(np.uint8)
    yaw = rng.integers(0, 256, n).astype(np.uint8)
    sb = np.clip(np.round(scale * 128), 1, 255).astype(np.uint8)
    total = write_chunks(est, out, X, Y, Z, model, yaw, sb, flags, len(spec_models))
    per_kind = {k: int((kind == k).sum()) for k in KINDS}
    spec = {
        "about": "The estate's rocks, made by Tools/map/make_rocks.py (its docstring): DIT1 chunk files "
                 "t_<i>_<j>.bin as the trees' (Tools/map/make_trees.py), drawn by a second ADIFoliage (TreesDir Rocks). "
                 "A model's 'trunk' is its collider radius; 'mesh' is our own model's asset.",
        "format": "DIT1",
        "chunkSize": est.chunk_cells * est.cell,
        "baseHeight": est.base,
        "anchorTrunk": 0.0,
        "models": spec_models,
        "counts": {"places": counts, "kinds": per_kind, "solid": int(flags.sum()), "total": int(total)},
    }
    json.dump(spec, open(os.path.join(out, "rocks.json"), "w"), indent=1)
    # ADIFoliage reads trees.json: the same spec under that name.
    json.dump(spec, open(os.path.join(out, "trees.json"), "w"), indent=1)
    print("placed %d rocks (%d solid): places %s, kinds %s; %.0f s" % (total, flags.sum(), counts, per_kind, time.time() - t0))


if __name__ == "__main__":
    main()

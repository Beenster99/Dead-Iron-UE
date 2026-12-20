"""The estate's rocks and dead wood (environment plan E3, Docs/RocksAndDeadWood.md): boulders, outcrops and scree;
stumps, fallen trunks, windblown trees on their root plates and bog pine; placed from the map's own ground and its
ground types (Tools/map/ground_types.py), written as the trees' DIT1 chunk files (Tools/map/make_trees.py's
docstring) into Data/Maps/Estate/Rocks (rocks.json) and Data/Maps/Estate/DeadWood (deadwood.json), and drawn by two
more ADIFoliage actors (TreesDir "Rocks" / "DeadWood", bIsTrees false: Tools/map/ue_foliage.py place_rocks,
place_deadwood). Everything here is map data, the same on every machine (co-op): a wheel climbs what it meets
(flag bit 1, FEstateTrees::ClutterTop) and the big ones stop a truck (bit 0, the colliders).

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
  ground types (when the map has them): boulder fields thick with boulders, heather hiding stones, bracken a
             few, tussock the odd erratic, clear-fell turned-up stones.
Dead wood (the ground types; without them, the map's classes):
  clear-fell sawn stumps in the planting rows (one row direction per compartment), left butt logs, windblow;
  old felling (tussock in the forest) old, mossy stumps in the same rows;
  plantation thinning stumps; windblown trees where the trees leave room (more where it stands exposed);
  broadleaf  fallen limbs and mossy logs, old stumps;
  burn       drift logs on the banks;
  bog        bleached bog pine stumps (the old forest under the peat).
Lying wood lies along the contour on a slope; windblow falls to the north-east (the south-west gales).
Never on (or right beside) a way, the yard, a burn's bed, a bridge, a site, the trucks' way out of the yard,
or in the sea; dead wood never through a standing tree.

ALWAYS A WAY THROUGH (the person, 17 Dec: episodes avoidable): the solid things (boulders, root plates, logs a
truck can't cross) are linked wherever two stand closer than a truck's width (WAY_M clear); a linked run longer
than WALL_M loses the piece that made it so. A boulder choke is a choke, never a wall.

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
import forester             # noqa: E402

REPO = FL.REPO
FD = os.path.join(REPO, "Data", "Env", "FredDibnah", "Models", "landscape")
OUT = os.path.join(FL.ESTATE, "Rocks")

SCREE_M = 30.0        # m below a crag that scree reaches
BURN_M = 6.0          # m from a burn's bed that its boulders lie
STEEP = 0.9           # the steepest ground (rise over run) a loose rock lies on: on a cliff it would hang from the face
STEEP_OUTCROP = 1.4   # ... and an outcrop, which is part of the crag
SOLID_M = 0.8         # m: a rock this tall or more is an obstacle
SINK = 0.25           # of a rock's height buried (more on a slope: its foot is set at the lowest ground)
RIDE_M = 0.15         # m: a rock or stump standing this high or more is something a wheel climbs (bit 1)
LOG_SOLID = 0.30      # m: a lying trunk this thick or more is solid to a truck's body (a lying collider)
LOG_WALL = 0.50       # m: ... and this thick or more counts as a barrier for the way-through rule
LOG_RISE = 0.5        # m: the most the ground may rise and fall under a lying trunk
WAY_M = 3.2           # m clear between two solid things that a truck (the widest, 2.6 m) passes between
WALL_M = 16.0         # m: the longest run of solid things with no way between them
WIND_TO = -45.0       # degrees from +x toward +z: windblow falls to the north-east
DEADWOOD = os.path.join(REPO, "Data", "Env", "DeadWood")
OUT_DW = os.path.join(FL.ESTATE, "DeadWood")

# kind: (model files, the size range it's scaled to (tallest m), mossy?)
KINDS = {
    "outcrop": (["landscape.rock.scar_%s" % c for c in "abcd"], (2.5, 6.0)),
    # (Four times over: eight slots, so each of the eight scanned boulders that stand in for ours is used.)
    "boulder": (["landscape.rock.boulder_3", "landscape.rock.boulder_2"] * 4, (0.8, 2.2)),
    "stone": (["landscape.rock.gritstone_%02d" % k for k in range(12)] + ["landscape.rock.boulder_1"], (0.25, 0.8)),
    # (Five times over: ten slots, so each scanned rocky ground patch that stands in for ours is used.)
    "scree": (["landscape.rock.scree_a", "landscape.rock.scree_b"] * 5, (0.25, 0.6)),
    # (18 Dec, motorbikes M5) The stones a rocky path is worn down to (Docs/Trails.md): a wheel climbs them, none solid.
    "cobble": (["landscape.rock.gritstone_%02d" % k for k in range(12)], (0.12, 0.42)),
}
# Per place: (count per hectare of that ground, {kind: share}, group size (mean, a cluster of rocks round a
# point), group spread m). (E3, 17 Dec: thicker everywhere, the boulder fields thickest.)
PLACES = {
    "crag": (60.0, {"outcrop": 0.2, "boulder": 0.45, "stone": 0.35}, 3.0, 4.0),
    "scree": (140.0, {"scree": 0.5, "stone": 0.4, "boulder": 0.1}, 5.0, 4.0),
    "burn": (30.0, {"boulder": 0.5, "stone": 0.5}, 2.5, 3.0),
    "moor": (0.4, {"boulder": 0.6, "stone": 0.4}, 1.6, 4.0),
    # (Ground types, Docs/GroundTypes.md: heather hides stones; the boulder fields are the open hill's own rock.)
    "heath": (6.0, {"boulder": 0.25, "stone": 0.75}, 2.0, 3.0),
    "boulderfield": (340.0, {"boulder": 0.55, "stone": 0.37, "outcrop": 0.08}, 5.0, 3.0),
    "tussock": (0.8, {"boulder": 0.6, "stone": 0.4}, 1.5, 3.0),
    "bracken": (2.0, {"boulder": 0.3, "stone": 0.7}, 1.5, 3.0),
    "bog": (0.3, {"stone": 1.0}, 1.0, 2.0),
    "clearfell": (3.0, {"boulder": 0.3, "stone": 0.7}, 1.5, 3.0),
    "wood": (1.5, {"boulder": 0.5, "stone": 0.5}, 1.5, 3.0),
    "shore": (8.0, {"boulder": 0.6, "stone": 0.4}, 2.0, 4.0),
    "trail": (2500.0, {"cobble": 1.0}, 3.0, 0.5),
}

# Dead wood kinds: (models (Data/Env/DeadWood), scale range).
DW_KINDS = {
    "stump": (["stump_spruce_a", "stump_spruce_b", "stump_spruce_c"], (0.8, 1.25)),
    "oldstump": (["stump_old_a", "stump_old_b"], (0.8, 1.3)),
    "bogpine": (["bogpine_a", "bogpine_b"], (0.8, 1.4)),
    "log": (["log_spruce_a", "log_spruce_b"], (0.8, 1.2)),
    "mossylog": (["log_mossy_a", "log_broadleaf_a"], (0.8, 1.25)),
    "windblow": (["windblow_a", "windblow_b"], (0.85, 1.15)),
}
# Per place: (count per hectare, {kind: share}, group, spread m); "rows": stumps in the planting rows instead.
DW_PLACES = {
    "clearfell": (650.0, {"stump": 1.0}, "rows"),
    "clearfell_wood": (3.5, {"log": 0.8, "windblow": 0.2}, 1.0, 4.0),
    "oldfell": (220.0, {"oldstump": 1.0}, "rows"),
    "ridecut": (25.0, {"oldstump": 0.7, "stump": 0.3}, 1.0, 2.0),
    "plantation": (40.0, {"oldstump": 1.0}, 1.0, 2.0),
    "plantation_wood": (1.2, {"windblow": 0.7, "log": 0.3}, 2.5, 8.0),
    "broadleaf": (22.0, {"mossylog": 0.5, "oldstump": 0.5}, 1.5, 5.0),
    "burn": (3.0, {"mossylog": 1.0}, 1.0, 3.0),
    "bog": (2.0, {"bogpine": 1.0}, 1.8, 6.0),
}
PATCH_FROM = 0.62     # the noise (0..1) above which a plantation holds a windblow patch
ROW_M = (2.0, 2.2)     # m: the planting's spacing along and between the rows (spruce at about 2,300 an hectare)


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
        if kind == "cobble":
            continue   # (the stones' own models, smaller: no entries of its own, so the model list is as it was)
        for f in files:
            p = os.path.join(FD, f + ".glb")
            if not os.path.exists(p):
                print("WARNING: no %s" % p)
                continue
            w, h, d, low = glb_bounds(p)
            by_kind.setdefault(kind, []).append(len(out))
            out.append({"name": "SM_" + f, "species": kind, "shape": "dome", "height": round(h, 3),
                        "radius": round(max(w, d) / 2, 3), "trunk": round(0.42 * min(w, d), 3), "low": round(low, 3),
                        "conifer": False, "evergreen": True,
                        "mesh": "/Game/Env/FredDibnah/landscape/SM_" + f.replace(".", "_")})
    by_kind["cobble"] = [k for k in by_kind.get("stone", []) if "gritstone" in out[k]["name"]]
    return out, by_kind


def dw_models():
    """The dead wood's model list (deadwood.json) and each kind's model indices."""
    import deadwood_models as DM
    out, by_kind = [], {}
    for kind, (files, _) in DW_KINDS.items():
        for f in files:
            sp = DM.spec(f, DM.build(f))
            by_kind.setdefault(kind, []).append(len(out))
            m = {"name": "SM_DW_" + f, "species": kind, "conifer": False, "evergreen": True,
                 "mesh": "/Game/Env/DeadWood/SM_DW_" + f, "glb": "Data/Env/DeadWood/%s.glb" % f}
            m.update(sp)
            out.append(m)
    return out, by_kind


def slope_of(est):
    gz, gx = np.gradient(est.H, est.cell)
    return np.hypot(gx, gz)


def places(est, Ty=None):
    """Each place's mask on the grid (rocks)."""
    K = est.K
    s = slope_of(est)
    step = lambda m: max(1, int(round(m / est.cell)))   # noqa: E731
    crag = (K == FL.ROCK) | (s > 1.0)
    # Below a crag: within SCREE_M of it and lower than it (the crag's own height, spread out).
    near_crag = FL.dilate(crag, step(SCREE_M)) & ~crag
    crag_h = np.where(crag, est.H, -1e9).astype(np.float32)
    for _ in range(step(SCREE_M)):
        g = crag_h.copy()
        g[1:] = np.maximum(g[1:], crag_h[:-1]); g[:-1] = np.maximum(g[:-1], crag_h[1:])
        g[:, 1:] = np.maximum(g[:, 1:], crag_h[:, :-1]); g[:, :-1] = np.maximum(g[:, :-1], crag_h[:, 1:])
        crag_h = g
    scree = near_crag & (crag_h > est.H + 2.0) & (s > 0.45) & (s <= 1.0)
    burn = burn_banks(est, s)
    moor = np.isin(K, (FL.MOOR, FL.PEAT, FL.GRASS, FL.RUSH)) & ~crag & ~scree & ~burn
    wood = np.isin(K, (FL.WOOD, FL.FOREST)) & ~crag & ~burn
    shore = FL.dilate(K == FL.SHORE, 2) & (est.H > est.sea + 0.2)
    out = {"crag": crag, "scree": scree, "burn": burn, "moor": moor, "wood": wood, "shore": shore}
    if Ty is not None:
        rest = ~crag & ~scree & ~burn
        out["boulderfield"] = (Ty == GT.BOULDER) & rest & (s <= STEEP)
        out["heath"] = (Ty == GT.HEATHER) & rest
        out["tussock"] = (Ty == GT.TUSSOCK) & rest
        out["bracken"] = (Ty == GT.BRACKEN) & rest
        out["bog"] = (Ty == GT.BOG) & rest
        out["clearfell"] = (Ty == GT.CLEARFELL) & rest
        out["moor"] = moor & (Ty == GT.PASTURE)
        out["wood"] = wood & np.isin(Ty, (GT.PLANTATION, GT.BROADLEAF))
        out["trail"] = Ty == GT.ROCKY_PATH
    return out


def burn_banks(est, s):
    step = lambda m: max(1, int(round(m / est.cell)))   # noqa: E731
    beds = est.K == FL.BED
    lines = [np.asarray(st["line"]) for st in est.features.get("streams", [])]
    lines = [ln[:, [0, 1]] if ln.shape[1] == 2 else ln[:, [0, 2]] for ln in lines if len(ln) > 1]
    if lines:
        beds = beds | FL.rasterise_lines(est, lines)
    return FL.dilate(beds, step(BURN_M)) & ~FL.dilate(beds, 1) & (s > 0.15)


def dw_places(est, Ty, s, Fs=None):
    """Each dead wood place's mask on the grid (from the types; without them, the map's classes). Where the forester
    has managed the woods (Trees/forest.bin, Fs), the stumps go where it felled: rows on the blocks felled lately
    (code felled) and long ago (felled_old), a few on the rides and firebreaks it cut through standing timber, and
    none in rows in its windblow pockets (the wind threw those, nobody sawed them)."""
    K = est.K
    burn = burn_banks(est, s)
    if Fs is not None and Fs.shape == K.shape and Ty is not None:
        fc = forester.CODE
        felled = Fs == fc["felled"]
        return {
            "clearfell": felled, "clearfell_wood": felled, "oldfell": Fs == fc["felled_old"],
            # (not a track's verge: 19 Dec, the forester's rides are its cuts AND the tracks' verges; nobody felled those)
            "ridecut": np.isin(Fs, (fc["ride"], fc["firebreak"]))
                       & (FL.distance(np.isin(K, (FL.TRACK, FL.ROAD, FL.YARD, FL.MUD, FL.BRIDGE)), 6, est.cell) > 9.0),
            "plantation": Ty == GT.PLANTATION, "plantation_wood": Ty == GT.PLANTATION,
            "broadleaf": Ty == GT.BROADLEAF, "burn": burn & (Ty != GT.CRAG), "bog": Ty == GT.BOG,
        }
    if Ty is None:
        forest = K == FL.FOREST
        return {"plantation": forest, "plantation_wood": forest, "broadleaf": K == FL.WOOD, "burn": burn,
                "bog": K == FL.PEAT}
    forest = K == FL.FOREST
    return {
        "clearfell": Ty == GT.CLEARFELL, "clearfell_wood": Ty == GT.CLEARFELL,
        "oldfell": (Ty == GT.TUSSOCK) & forest,
        "plantation": Ty == GT.PLANTATION, "plantation_wood": Ty == GT.PLANTATION,
        "broadleaf": Ty == GT.BROADLEAF, "burn": burn & (Ty != GT.CRAG), "bog": Ty == GT.BOG,
    }


def blocked(est):
    """Where nothing may lie: the ways, the yard, bridges, mud and ruins (each 3 m wider), beds and the sea."""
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


def rows(est, mask, per_ha, rng, noise):
    """Stumps where the trees stood: the planting lattice (ROW_M), its rows turned one way per compartment (the
    noise at a few hundred metres), each lattice point kept with per_ha's share and nudged a little."""
    cells = np.flatnonzero(mask.ravel())
    if not len(cells):
        return np.zeros((0, 2))
    j, i = np.unravel_index(cells, mask.shape)
    x0 = est.x0 + i * est.cell; z0 = est.z0 + j * est.cell
    # The compartment's row direction, quantised so a compartment holds one lattice (8 directions), and its offset.
    ang = (np.floor(noise.fbm(x0, z0, 320.0, 77) * 24) % 8) * (math.pi / 8)
    a, b = ROW_M
    out = []
    # Each 2 m cell's own lattice points: the lattice in the turned frame, those falling in this cell.
    for q in np.unique(ang):
        m = ang == q
        c, s_ = math.cos(q), math.sin(q)
        cx, cz = x0[m], z0[m]
        # The cell's corners in the turned frame, then every lattice point in their span.
        u = cx * c + cz * s_; v = -cx * s_ + cz * c
        span = est.cell * 1.42
        ku0 = np.floor((u - span / 2) / a).astype(np.int64); ku1 = np.floor((u + span / 2) / a).astype(np.int64)
        kv0 = np.floor((v - span / 2) / b).astype(np.int64); kv1 = np.floor((v + span / 2) / b).astype(np.int64)
        for du in range(3):
            for dv in range(3):
                ku = ku0 + du; kv = kv0 + dv
                ok = (ku <= ku1) & (kv <= kv1)
                pu = ku[ok] * a + a / 2; pv = kv[ok] * b + b / 2
                px = pu * c - pv * s_; pz = pu * s_ + pv * c
                inside = (np.abs(px - cx[ok]) <= est.cell / 2) & (np.abs(pz - cz[ok]) <= est.cell / 2)
                out.append(np.stack([px[inside], pz[inside]], 1))
    P = np.concatenate(out) if out else np.zeros((0, 2))
    P = np.unique(np.round(P, 3), axis=0)
    keep = rng.uniform(0, 1, len(P)) < per_ha / (1e4 / (a * b))
    P = P[keep] + rng.normal(0, 0.18, (int(keep.sum()), 2))
    jj, ii = est.point(P[:, 0], P[:, 1])
    return P[mask[jj, ii]]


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


def read_chunks(folder, est):
    """A DIT1 folder's every record as arrays (x, y, z, model, yaw, scale, flags), or None."""
    if not os.path.isdir(folder):
        return None
    size = est.chunk_cells * est.cell
    cols = [[] for _ in range(7)]
    for a in range(est.meta["chunksX"]):
        for b in range(est.meta["chunksZ"]):
            p = os.path.join(folder, "t_%d_%d.bin" % (a, b))
            if not os.path.exists(p):
                continue
            raw = open(p, "rb").read()
            n = struct.unpack("<I", raw[4:8])[0]
            rec = np.frombuffer(raw, dtype=[("x", "<u2"), ("z", "<u2"), ("y", "<u2"), ("m", "u1"), ("yaw", "u1"),
                                            ("s", "u1"), ("f", "u1")], count=n, offset=12)
            cols[0].append(est.x0 + a * size + rec["x"] * 0.02)
            cols[1].append(est.base + rec["y"] * 0.01)
            cols[2].append(est.z0 + b * size + rec["z"] * 0.02)
            for k, f in enumerate(("m", "yaw", "s", "f")):
                cols[3 + k].append(rec[f])
    if not cols[0]:
        return None
    return [np.concatenate(c) for c in cols]


class Trunks:
    """The standing trees' trunks (the map's Trees), looked up by 1 m square: dead wood never lies through one."""

    def __init__(self, est, folder):
        r = read_chunks(folder, est)
        self.keys = np.zeros(0, np.int64)
        if r is None:
            return
        X, _, Z = r[0], r[1], r[2]
        self.keys = np.unique(self._key(X, Z))

    @staticmethod
    def _key(X, Z):
        return (np.floor(Z).astype(np.int64) + 100000) * 400000 + (np.floor(X).astype(np.int64) + 100000)

    def near(self, X, Z, reach=1):
        """Whether a trunk stands in the 1 m square of each point or within `reach` squares of it."""
        if not len(self.keys):
            return np.zeros(np.shape(X), bool)
        hit = np.zeros(np.shape(X), bool)
        for dz in range(-reach, reach + 1):
            for dx in range(-reach, reach + 1):
                k = self._key(np.asarray(X) + dx, np.asarray(Z) + dz)
                p = np.clip(np.searchsorted(self.keys, k), 0, len(self.keys) - 1)
                hit |= self.keys[p] == k
        return hit


def keep_clear(est, X, Z, pad=0.0):
    """False where nothing may lie: the sites, the trucks' way out of the yard, the bridges."""
    keep = np.ones(len(X), bool)
    for s in est.features.get("sites", {}).values():
        keep &= np.hypot(X - s["x"], Z - s["z"]) > s.get("radius", 10) + 6 + pad
    st = est.features.get("start")
    if st:
        fx, fz = -math.sin(st["yaw"]), -math.cos(st["yaw"])
        a = (X - st["x"]) * fx + (Z - st["z"]) * fz
        c = -(X - st["x"]) * fz + (Z - st["z"]) * fx
        keep &= ~((a > -10 - pad) & (a < 35 + pad) & (np.abs(c) < 18 + pad))
    for b in est.features.get("bridges", []):
        keep &= np.hypot(X - b["x"], Z - b["z"]) > b.get("span", 10) / 2 + 8 + pad
    return keep


def place_rocks(est, Ty, rng, block):
    spec_models, by_kind = models()
    if not spec_models:
        sys.exit("no rock models in %s" % FD)
    P = places(est, Ty)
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
    keep = keep_clear(est, X, Z)
    jj, ii = est.point(X, Z)
    keep &= ~block[jj, ii]
    keep &= slope_of(est)[jj, ii] <= np.where(kind == "outcrop", STEEP_OUTCROP, STEEP)
    if Ty is not None:
        # (A trail is worn round the rocks: only its own stones lie on it.)
        keep &= ~(np.isin(Ty[jj, ii], (GT.PATH, GT.ROCKY_PATH)) & (kind != "cobble"))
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
    # What stands proud of the ground: the buried share off, and a slope's lower side.
    proud = tall * (1 - SINK)
    flags = ((tall >= SOLID_M).astype(np.uint8) | ((proud >= RIDE_M).astype(np.uint8) << 1)).astype(np.uint8)
    yaw = rng.integers(0, 256, n).astype(np.uint8)
    sb = np.clip(np.round(scale * 128), 1, 255).astype(np.uint8)
    trunk = np.array([spec_models[k]["trunk"] for k in model]) * scale
    return dict(X=X, Y=Y, Z=Z, model=model, yaw=yaw, scale=sb, flags=flags, kind=kind, counts=counts,
                models=spec_models, wall=[(k, np.array([[X[k], Z[k]]]), trunk[k]) for k in np.flatnonzero(flags & 1)])


def ground_along(est, X, Z, dx, dz, half, n=7):
    """The ground's heights along a line (n points from -half to +half along (dx, dz)) for each item."""
    t = np.linspace(-1, 1, n)
    return np.stack([est.height(X + dx * half * k, Z + dz * half * k) for k in t], 0)


def read_windblow(folder):
    """The forest's own blown trees (Tools/map/make_trees.py, thread E4: <Trees>/windblow.bin, DIW1: "DIW1", u32
    count, 28-byte records f32 x, z (the root, sim m), y (the ground there), yaw (radians from +x toward +z, the
    way the top points), length m, radius m at the foot; u8 species, u8 rooted (1: torn up on its root plate,
    0: snapped), u16 0), or None. Where it exists the standing trees there are already gone, and it replaces
    this tool's own guess at the plantations' windblow."""
    p = os.path.join(folder, "windblow.bin")
    if not os.path.exists(p):
        return None
    b = open(p, "rb").read()
    if b[:4] != b"DIW1":
        print("WARNING: %s is not DIW1: ignored" % p)
        return None
    n = struct.unpack("<I", b[4:8])[0]
    return np.frombuffer(b, dtype=[("x", "<f4"), ("z", "<f4"), ("y", "<f4"), ("yaw", "<f4"), ("len", "<f4"),
                                   ("r", "<f4"), ("sp", "u1"), ("rooted", "u1"), ("pad", "<u2")], count=n, offset=8)


def on_lying(X, Z, shape, dx, dz, length, trunk, plate, alive, cell=0.5):
    """Each piece: whether it stands on lying wood (within a lying piece's trunk radius + 0.2 m of its line, or
    a windblow's root plate and its pit), by 0.5 m cells along every lying piece still kept (`alive`)."""
    L = np.flatnonzero((shape != "stump") & alive)
    keys = []
    for k in L:
        t = np.arange(-length[k] / 2, length[k] / 2 + 0.01, cell)
        px, pz = X[k] + dx[k] * t, Z[k] + dz[k] * t
        reach = int(math.ceil((trunk[k] + 0.2) / cell))
        ci, cj = np.floor(px / cell).astype(np.int64), np.floor(pz / cell).astype(np.int64)
        for di in range(-reach, reach + 1):
            for dj in range(-reach, reach + 1):
                keys.append((ci + di) * 4000003 + (cj + dj))
        if plate[k] > 0:
            bi, bj = int(math.floor((X[k] - dx[k] * length[k] / 2) / cell)), int(math.floor((Z[k] - dz[k] * length[k] / 2) / cell))
            pr = int(math.ceil((plate[k] + 0.3) / cell))
            ii, jj = np.meshgrid(np.arange(-pr, pr + 1), np.arange(-pr, pr + 1))
            ring = ii ** 2 + jj ** 2 <= pr * pr
            keys.append((bi + ii[ring]) * 4000003 + (bj + jj[ring]))
    if not keys:
        return np.zeros(len(X), bool)
    taken = np.unique(np.concatenate(keys))
    q = np.floor(X / cell).astype(np.int64) * 4000003 + np.floor(Z / cell).astype(np.int64)
    return np.isin(q, taken)


def place_deadwood(est, Ty, rng, block, trunks, noise, blown=None, Fs=None):
    spec_models, by_kind = dw_models()
    s = slope_of(est)
    gz, gx = np.gradient(est.H, est.cell)
    P = dw_places(est, Ty, s, Fs)
    # Exposure (windblow comes with it): how far the ground stands above its 200 m round. (Cheap: a box mean.)
    exposed = est.H - FL.box_mean(est.H, 50)
    Xs, Zs, kinds = [], [], []
    counts = {}
    for place, rule in DW_PLACES.items():
        if place not in P or (place == "plantation_wood" and blown is not None):
            continue
        mask = P[place] & ~block & (s <= 0.8)
        if rule[2] == "rows":
            per_ha, share = rule[0], rule[1]
            pts = rows(est, mask, per_ha, rng, noise)
        else:
            per_ha, share, group, spread = rule
            if place == "plantation_wood":
                # Windblow comes in patches, most on the exposed shoulders: thinned out elsewhere.
                jj_, ii_ = np.nonzero(mask)
                nz = noise.fbm(est.x0 + ii_ * est.cell, est.z0 + jj_ * est.cell, 220.0, 91)
                inpatch = (nz > PATCH_FROM) | (exposed[jj_, ii_] > 6.0)
                frac = max(inpatch.mean(), 0.05) if len(inpatch) else 1.0
                mask = np.zeros_like(mask)
                mask[jj_[inpatch], ii_[inpatch]] = True
                per_ha = per_ha / frac
            pts = scatter(est, mask, per_ha, group, spread, rng)
        if not len(pts):
            continue
        names = list(share); w = np.array([share[k] for k in names], float); w /= w.sum()
        k = rng.choice(len(names), len(pts), p=w)
        Xs.append(pts[:, 0]); Zs.append(pts[:, 1]); kinds.append(np.array(names, object)[k])
        counts[place] = int(len(pts))
    if blown is not None and len(blown):
        # A tree the wind snapped leaves its jagged stump standing at the root (a torn-up one took its root with it).
        sn = blown["rooted"] == 0
        if sn.any():
            snap_from = sum(len(x_) for x_ in Xs)
            Xs.append(blown["x"][sn].astype(float)); Zs.append(blown["z"][sn].astype(float))
            kinds.append(np.full(int(sn.sum()), "oldstump", object))
            counts["snapped_stump"] = int(sn.sum())
    X = np.concatenate(Xs); Z = np.concatenate(Zs); kind = np.concatenate(kinds)
    n = len(X)
    snapped = np.zeros(n, bool)   # (a snapped tree's own stump: it stands at its log's butt, as it should)
    if "snapped_stump" in counts:
        snapped[snap_from:snap_from + counts["snapped_stump"]] = True
    model = np.zeros(n, np.int64); scale = np.ones(n)
    fixed = np.zeros(n, bool)     # (the forest's own windblow: its place, yaw and size are given)
    fixed_yaw = np.zeros(n)
    for kd, idx in by_kind.items():
        m = np.flatnonzero(kind == kd)
        if not len(m):
            continue
        lo, hi = DW_KINDS[kd][1]
        model[m] = np.array(idx)[rng.integers(0, len(idx), len(m))]
        scale[m] = rng.uniform(lo, hi, len(m))
    if blown is not None and len(blown):
        # Each blown tree: rooted ones our windblow (root plate and all), snapped ones a log; the model whose
        # length is nearest, scaled to the tree's; the record at the trunk's middle, the top the way it fell.
        m_idx = np.zeros(len(blown), np.int64); sc = np.ones(len(blown))
        for k_, (rooted, L_) in enumerate(zip(blown["rooted"], blown["len"])):
            idx = by_kind["windblow" if rooted else "log"]
            lens = np.array([spec_models[q]["length"] for q in idx])
            q = idx[int(np.argmin(np.abs(lens - L_)))]
            m_idx[k_] = q
            sc[k_] = np.clip(L_ / spec_models[q]["length"], 0.5, 1.9)
        Lh = np.array([spec_models[q]["length"] for q in m_idx]) * sc / 2
        # (A snapped one's butt lies just past its own stump, which stands at the root, not through it.)
        Lh = Lh + np.where(blown["rooted"] == 1, 0.0, 0.45)
        bx = blown["x"] + np.cos(blown["yaw"]) * Lh; bz = blown["z"] + np.sin(blown["yaw"]) * Lh
        X = np.concatenate([X, bx]); Z = np.concatenate([Z, bz])
        kind = np.concatenate([kind, np.where(blown["rooted"] == 1, "windblow", "log").astype(object)])
        model = np.concatenate([model, m_idx]); scale = np.concatenate([scale, sc])
        fixed = np.concatenate([fixed, np.ones(len(blown), bool)])
        snapped = np.concatenate([snapped, np.zeros(len(blown), bool)])
        fixed_yaw = np.concatenate([fixed_yaw, np.degrees(blown["yaw"].astype(float))])
        counts["forest_windblow"] = int(len(blown))
        n = len(X)
    shape = np.array([spec_models[k]["shape"] for k in model])
    lying = shape != "stump"
    jj, ii = est.point(X, Z)
    # Yaw: a stump any way; lying wood along the contour on a slope (it rolled there), either end first; windblow
    # to the north-east, give or take.
    sx, sz = gx[jj, ii], gz[jj, ii]
    contour = np.degrees(np.arctan2(sx, -sz)) + rng.normal(0, 18, n) + 180 * rng.integers(0, 2, n)
    yawd = np.where(shape == "windblow", WIND_TO + rng.normal(0, 25, n),
                    np.where(lying & (s[jj, ii] > 0.12), contour, rng.uniform(0, 360, n)))
    yawd = np.where(fixed, fixed_yaw, yawd)
    yb = (np.round(yawd / 360 * 256) % 256).astype(np.uint8)
    yr = np.radians(yb.astype(float) * 360 / 256)
    dx, dz = np.cos(yr), np.sin(yr)
    length = np.array([spec_models[k].get("length", 0.0) for k in model]) * scale
    keep = keep_clear(est, X, Z, pad=0.0)
    keep &= ~block[jj, ii]
    # Standing trees: a stump not within a metre of a trunk; lying wood clear along its whole length.
    keep &= ~trunks.near(X, Z, 1) | fixed
    # No stump through a lying trunk or against its side (a windblow pocket's logs over its old stumps): every
    # stump but a snapped tree's own keeps clear of the lying wood by its radius and a hand's breadth.
    keep &= ~(on_lying(X, Z, shape, dx, dz, length, np.array([spec_models[k]["trunk"] for k in model]) * scale,
                       np.array([spec_models[k].get("plate", 0.0) for k in model]) * scale, keep)
              & (shape == "stump") & ~snapped)
    Y = np.zeros(n)
    stump = ~lying
    if stump.any():
        rad = np.array([spec_models[k]["radius"] for k in model]) * scale * 0.5
        lo = np.min([est.height(X + ax * rad, Z + az * rad) for ax, az in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1))], axis=0)
        Y = np.where(stump, lo - 0.04, Y)
    L = np.flatnonzero(lying)
    if len(L):
        hs = ground_along(est, X[L], Z[L], dx[L], dz[L], length[L] / 2)
        ok = ((hs.max(0) - hs.min(0)) <= LOG_RISE * np.where(shape[L] == "windblow", 2.5, 1.0)) | fixed[L]
        # Through no trunk, off every way, clear of the sites, along its length.
        for t in np.linspace(-0.5, 0.5, 9):
            px, pz = X[L] + dx[L] * length[L] * t, Z[L] + dz[L] * length[L] * t
            ok &= ~trunks.near(px, pz, 1) | fixed[L]
            pj, pi = est.point(px, pz)
            ok &= ~block[pj, pi]
            ok &= keep_clear(est, px, pz)
        keep[L] &= ok
        # Resting on the lowest of the ground under it (it bridges a dip), pressed in 4 cm.
        Y[L] = hs.min(0) - 0.04
    # (A forest windblow on a slope: resting at the ground under its middle, not its lowest point, or it floats.)
    if len(L):
        mid = est.height(X[L], Z[L]) - 0.04
        Y[L] = np.where(fixed[L], np.minimum(mid, Y[L] + LOG_RISE), Y[L])
    X, Y, Z, model, scale, kind, shape, yb, dx, dz, length, fixed = (a[keep] for a in (X, Y, Z, model, scale, kind, shape, yb, dx, dz, length, fixed))
    n = len(X)
    trunk = np.array([spec_models[k]["trunk"] for k in model]) * scale
    flags = np.zeros(n, np.uint8)
    flags |= np.uint8(2)                                                     # every piece: a wheel climbs it
    flags |= ((shape == "windblow") | ((shape == "log") & (trunk * 2 >= LOG_SOLID))).astype(np.uint8)
    flags |= (fixed * 4).astype(np.uint8)   # bit 2: the forest's own windblow (forester.py; its pockets are gone round)
    wall = []   # (index, the points it stands on (k, 2), radius): what the way-through rule links
    # (The forest's windblow pockets are the forest thread's: a pocket is gone round, not thinned, so they stay out.)
    for k in np.flatnonzero((flags & 1) & ~fixed):
        t = np.arange(-length[k] / 2, length[k] / 2 + 0.01, 1.0)
        line = np.stack([X[k] + dx[k] * t, Z[k] + dz[k] * t], 1)
        if shape[k] == "windblow":
            plate = spec_models[model[k]]["plate"] * scale[k]
            wall.append((k, np.concatenate([line, [[X[k] - dx[k] * length[k] / 2, Z[k] - dz[k] * length[k] / 2]]]), max(plate, trunk[k])))
        elif trunk[k] * 2 >= LOG_WALL:
            wall.append((k, line, trunk[k]))
    sb = np.clip(np.round(scale * 128), 1, 255).astype(np.uint8)
    return dict(X=X, Y=Y, Z=Z, model=model.astype(np.uint8), yaw=yb, scale=sb, flags=flags, kind=kind, counts=counts,
                models=spec_models, wall=wall)


def way_through(est, R, D):
    """ALWAYS A WAY THROUGH: the solid things (rocks R, dead wood D) in a random order, each linked to those it
    stands within WAY_M (clear) of; a piece that would make a linked run longer than WALL_M is taken away (a
    boulder loses its solid flag and its size: it becomes a stone; a log or windblow goes). Returns how many."""
    items = [("R",) + w for w in R["wall"]] + [("D",) + w for w in D["wall"]]
    rng = np.random.default_rng(4242)
    order = rng.permutation(len(items))
    cell = 8.0
    grid = {}          # square -> [item ids]
    parent = {}
    box = {}           # root -> (minx, minz, maxx, maxz)

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    removed = []
    for it in order:
        which, k, pts, r = items[it]
        sq = set((int(math.floor(x / cell)), int(math.floor(z / cell))) for x, z in pts)
        near = set()
        for (a, b) in sq:
            for da in (-1, 0, 1):
                for db in (-1, 0, 1):
                    for o in grid.get((a + da, b + db), ()):
                        _, _, opts, orad = items[o]
                        d = np.min(np.hypot(pts[:, None, 0] - opts[None, :, 0], pts[:, None, 1] - opts[None, :, 1]))
                        if d - r - orad < WAY_M:
                            near.add(o)
        roots = set(find(o) for o in near)
        bx = [pts[:, 0].min() - r, pts[:, 1].min() - r, pts[:, 0].max() + r, pts[:, 1].max() + r]
        for q in roots:
            b = box[q]
            bx = [min(bx[0], b[0]), min(bx[1], b[1]), max(bx[2], b[2]), max(bx[3], b[3])]
        if math.hypot(bx[2] - bx[0], bx[3] - bx[1]) > WALL_M and roots:
            removed.append((which, k))
            continue
        parent[it] = it
        for q in roots:
            parent[q] = it
        box[it] = bx
        for s_ in sq:
            grid.setdefault(s_, []).append(it)
    return removed


def apply_removed(R, D, removed, rock_models):
    """Boulders taken out of a wall become stones (shrunk under SOLID_M, no longer solid); dead wood goes."""
    drop_d = np.zeros(len(D["X"]), bool)
    for which, k in removed:
        if which == "R":
            h = rock_models[R["model"][k]]["height"]
            sc = min(R["scale"][k] / 128.0, (SOLID_M * 0.95) / max(h, 1e-3))
            R["scale"][k] = np.uint8(max(1, round(sc * 128)))
            R["flags"][k] = np.uint8((int(R["flags"][k]) & 0xFE) | 2)
        else:
            drop_d[k] = True
    if drop_d.any():
        for f in ("X", "Y", "Z", "model", "yaw", "scale", "flags", "kind"):
            D[f] = D[f][~drop_d]


def write_set(est, out, S, about, name):
    total = write_chunks(est, out, S["X"], S["Y"], S["Z"], S["model"], S["yaw"], S["scale"], S["flags"], len(S["models"]))
    per_kind = {}
    for k in S["kind"]:
        per_kind[k] = per_kind.get(k, 0) + 1
    spec = {
        "about": about,
        "format": "DIT1",
        "chunkSize": est.chunk_cells * est.cell,
        "baseHeight": est.base,
        "anchorTrunk": 0.0,
        "flags": "bit 0 solid (a collider: upright for a dome or stump, lying along the yaw for a log, both for a "
                 "windblow's trunk and plate); bit 1 a wheel climbs it (FEstateTrees::ClutterTop); bit 2 the forest's own windblow (Docs/Forest.md)",
        "models": S["models"],
        "counts": {"places": S["counts"], "kinds": per_kind, "solid": int((S["flags"] & 1).sum()),
                   "ride": int(((S["flags"] >> 1) & 1).sum()), "total": int(total)},
    }
    json.dump(spec, open(os.path.join(out, name), "w"), indent=1)
    # ADIFoliage reads trees.json: the same spec under that name.
    json.dump(spec, open(os.path.join(out, "trees.json"), "w"), indent=1)
    return spec["counts"]


def patch_picture(path, est, Ty, R, D, cx, cz, size=1000.0, zoom=200.0):
    """The E0 proof patch: the types with every rock and piece of dead wood on them (red rim: solid), and a
    zoomed square in the middle."""
    from PIL import Image, ImageDraw
    pal = np.array([t[2] for t in GT.TYPES], np.float32) if Ty is not None else None
    W = Image.new("RGB", (2020, 1000), (30, 30, 30))
    for panel, (sz, ox) in enumerate(((size, 0), (zoom, 1020))):
        n = int(sz / est.cell)
        i0 = int(round((cx - sz / 2 - est.x0) / est.cell)); j0 = int(round((cz - sz / 2 - est.z0) / est.cell))
        H = est.H[j0:j0 + n + 1, i0:i0 + n + 1]
        gz, gx = np.gradient(H, est.cell)
        shade = np.clip(0.75 + 0.9 * (-gx * 0.6 + gz * 0.6) / np.sqrt(1 + gx * gx + gz * gz), 0.35, 1.25)
        base = pal[Ty[j0:j0 + n + 1, i0:i0 + n + 1]] * 0.55 + 60 if pal is not None else np.full(H.shape + (3,), 120.0)
        img = Image.fromarray(np.clip(base * shade[..., None], 0, 255).astype(np.uint8)).resize((1000, 1000), Image.BILINEAR)
        d = ImageDraw.Draw(img)
        px = lambda x: (x - (cx - sz / 2)) / sz * 1000   # noqa: E731
        pz = lambda z: (z - (cz - sz / 2)) / sz * 1000   # noqa: E731
        k = 1000 / sz
        for S, rock in ((R, True), (D, False)):
            inb = (np.abs(S["X"] - cx) < sz / 2) & (np.abs(S["Z"] - cz) < sz / 2)
            for q in np.flatnonzero(inb):
                m = S["models"][S["model"][q]]
                sc = S["scale"][q] / 128.0
                x, z = px(S["X"][q]), pz(S["Z"][q])
                solid = S["flags"][q] & 1
                if rock or m["shape"] == "stump":
                    r = max(0.8, m.get("trunk", 0.3) * sc * k * (1.0 if rock else 1.0))
                    col = (200, 200, 205) if rock else (120, 80, 40)
                    d.ellipse([x - r, z - r, x + r, z + r], fill=col, outline=(230, 40, 40) if solid else None)
                else:
                    a = np.radians(float(S["yaw"][q]) * 360 / 256)
                    L = m["length"] * sc / 2 * k
                    w = max(1, int(m["trunk"] * sc * 2 * k))
                    d.line([x - math.cos(a) * L, z - math.sin(a) * L, x + math.cos(a) * L, z + math.sin(a) * L],
                           fill=(90, 55, 25) if not solid else (160, 40, 30), width=w)
                    if m["shape"] == "windblow":
                        r = m["plate"] * sc * k
                        bx, bz = x - math.cos(a) * L, z - math.sin(a) * L
                        d.ellipse([bx - r, bz - r, bx + r, bz + r], fill=(50, 35, 20), outline=(230, 40, 40))
        if panel == 0:
            zz = zoom / size * 500
            d.rectangle([500 - zz, 500 - zz, 500 + zz, 500 + zz], outline=(255, 255, 255))
        W.paste(img, (ox, 0))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    W.save(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pack", help="a baked map's pack folder: its rocks and dead wood, with the estate's models")
    ap.add_argument("--seed", type=int, default=0, help="0: the map's own (map.json) or 23")
    ap.add_argument("--patch", nargs=2, type=float, metavar=("X", "Z"),
                    help="also a picture of the 1 km round (x, z), sim m (build/map/preview/rocks_patch.png)")
    args = ap.parse_args()
    t0 = time.time()
    est_dir, out, out_dw, seed = FL.ESTATE, OUT, OUT_DW, 23
    if args.pack:
        est_dir, out, out_dw = args.pack, os.path.join(args.pack, "Rocks"), os.path.join(args.pack, "DeadWood")
        seed = int(json.load(open(os.path.join(args.pack, "map.json"))).get("seed", 23))
    seed = args.seed or seed
    rng = np.random.default_rng(seed + 1000)
    est = FL.Estate(est_dir)
    Ty = GT.read(est.folder)
    block = blocked(est)
    R = place_rocks(est, Ty, rng, block)
    trunks = Trunks(est, os.path.join(est_dir, "Trees"))
    D = place_deadwood(est, Ty, np.random.default_rng(seed + 2000), block, trunks, FL.Noise(seed + 3000),
                       read_windblow(os.path.join(est_dir, "Trees")), forester.read(est.folder))
    removed = way_through(est, R, D)
    apply_removed(R, D, removed, R["models"])
    rc = write_set(est, out, R, "The estate's rocks, made by Tools/map/make_rocks.py (its docstring): DIT1 chunk files "
                   "t_<i>_<j>.bin as the trees' (Tools/map/make_trees.py), drawn by a second ADIFoliage (TreesDir Rocks). "
                   "A model's 'trunk' is its collider radius; 'mesh' is our own model's asset.", "rocks.json")
    dc = write_set(est, out_dw, D, "The estate's dead wood, made by Tools/map/make_rocks.py (its docstring): DIT1 chunk "
                   "files as the trees', drawn by a third ADIFoliage (TreesDir DeadWood). 'shape' stump stands; log and "
                   "windblow lie along the yaw (+x of the model), 'length' long, 'trunk' the trunk's radius (its lying "
                   "collider and what a wheel climbs); a windblow's root plate ('plate' its radius) stands at its -x end.",
                   "deadwood.json")
    print("placed %d rocks (%d solid, %d a wheel climbs): %s" % (rc["total"], rc["solid"], rc["ride"], rc["kinds"]))
    print("placed %d dead wood (%d solid, %d a wheel climbs): %s" % (dc["total"], dc["solid"], dc["ride"], dc["kinds"]))
    print("way through: %d solid pieces taken out of walls; %.0f s" % (len(removed), time.time() - t0))
    if args.patch:
        p = os.path.join(REPO, "build", "map", "preview", "rocks_patch.png")
        patch_picture(p, est, Ty, R, D, args.patch[0], args.patch[1])
        print("picture: %s" % p)


if __name__ == "__main__":
    main()

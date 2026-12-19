"""The map's wildlife, placed (environment plan E7, Docs/Wildlife.md): where the sheep graze, the deer lie up, the grouse
sit, the birds of prey hunt, the crows feed, the gulls work the shore, the geese fly over in winter and the midges rise,
by the land's ground types (Tools/map/ground_types.py), written as <pack>/Wildlife/wildlife.json. On the estate and
every baked map (Tools/mapbaker/bake.py runs it with --pack). Everything here is map data, the same on every machine:
the game (Sim/Wildlife/Wildlife.h, ADIWildlife) moves each group about its home and away from people.

The person (17 Dec, the environment plan): "I have bad experiences of the models we will find for this, so maybe only
seen at distance". So every animal keeps its distance (the game's rules: sheep move off, deer bolt early, grouse flush
and drop out of sight, birds of prey stay high) and none is drawn nearer than its kind's fade.

    python Tools/map/make_wildlife.py            (the estate)
    python Tools/map/make_wildlife.py --pack <a baked map's pack folder>
    python Tools/map/make_wildlife.py --picture  (also build/map/preview/wildlife.png)

Where (the types; 10 m cells):
  sheep        Scottish Blackface flocks on the pasture (the in-bye fields), and on the tussock in-bye: tussock within
               INBYE_M of pasture or below INBYE_LOW. Flocks of 8-40 on pasture, 4-15 on the in-bye rough.
  red deer     hinds' groups and stags' parties on the open hill: heather, tussock, bog and boulder ground at least
               DEER_FROM_INBYE from the in-bye and above DEER_LOW, quietest (highest, furthest from ways) first.
  roe deer     ones and twos at the plantation edges: open ground (clear-fell, rides, tussock, bracken) within
               ROE_EDGE_M of standing plantation or broadleaf wood.
  grouse       red grouse coveys of 2-8 in the heather (a covey a few hectares).
  buzzards     a pair's range every BUZZARD_HA, anywhere but the sea, over wood edges and open hill.
  eagle        golden eagles: one pair's range over the highest, roughest ground (crag, boulder, heather), if the map
               has enough high hill (over EAGLE_LOW m) and is in their 1970s range (Scotland's hills: eagles_here).

Heights (INBYE_LOW, DEER_LOW, EAGLE_LOW) count from the map's floor (ground_types.floor_height): the sea, or inland the
valley floor. The place (map.json "place" lat/lon; the estate's own when it has none) picks the crows and the eagle.
  kestrels     a range every KESTREL_HA of rough grass (tussock, pasture edges, rides).
  crows        small groups on pasture, shore and clear-fell: hooded crows in hoodie country (the north and west of
               Scotland, Man, Ulster), carrion crows everywhere else (crow_kind, by the map's place).
  rooks        feeding flocks on the pasture near the farms (a site or the yard within ROOK_FARM_M).
  gulls        herring gulls along the shore (none on an inland map).
  geese        Greenland white-fronted geese, a winter skein's line from a roost (loch or shore) to the pasture.
  midges       spots along the burns' banks and on the bog, every MIDGE_STEP m (the game rises them on still, damp
               summer evenings and mornings round whoever is near).

Never in the yard (YARD_KEEP_M round it) or on the trucks' way out of it; no beast on a way, a building or in water.

wildlife.json: {"version": 1, "groups": [{"kind", "x", "z", "r" (m: the ground it keeps to round its home), "n"
(how many), "seed"}], "midges": [[x, z], ...], "geese": [{"x", "z" (the roost), "tx", "tz" (the feeding field),
"n"}], "kinds": {kind: count}} in sim metres (x east, z south).
"""
import argparse, json, math, os, sys, time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import foliage_land as FL   # noqa: E402
import ground_types as GT   # noqa: E402

REPO = FL.REPO
OUT = os.path.join(FL.ESTATE, "Wildlife")

STEP = 5                 # grid points to a cell (2 m points: 10 m cells)
INBYE_M = 300.0          # m from pasture that tussock still counts as in-bye
INBYE_LOW = 140.0        # m above the floor: tussock lower than this is in-bye wherever it is
DEER_LOW = 120.0         # m above the floor: red deer's open hill is above this ...
DEER_FROM_INBYE = 400.0  # ... and this far from the in-bye ...
DEER_EDGE_M = 500.0      # ... and this far inside the map's edge
ROE_EDGE_M = 40.0        # m from a wood's edge that roe come out to feed
EAGLE_LOW = 250.0        # m above the floor: a golden eagle's range needs hill above this
YARD_KEEP_M = 250.0      # m round the yard where nothing grazes
WAY_KEEP_M = 25.0        # m from a track or road that no flock's home is
ROOK_FARM_M = 1200.0     # m from a farm (a site, the yard) that rooks feed
MIDGE_STEP = 70.0        # m between midge spots
BUZZARD_HA = 180.0       # ha to a buzzard pair's range
KESTREL_HA = 350.0       # ha of rough grass to a kestrel's

# kind: (groups a hectare of its ground, (fewest, most) in a group, the ground it keeps to round home (m))
DENSITY = {
    "sheep_pasture": (1 / 12.0, (8, 40), 70.0),
    "sheep_inbye": (1 / 40.0, (4, 15), 90.0),
    "red_deer": (1 / 160.0, (4, 18), 220.0),
    "roe_deer": (1 / 35.0, (1, 2), 60.0),
    "grouse": (1 / 10.0, (2, 8), 40.0),
    "hooded_crow": (1 / 70.0, (2, 6), 120.0),
    "carrion_crow": (1 / 70.0, (2, 6), 120.0),
    "rook": (1 / 60.0, (12, 40), 150.0),
    "gull": (1 / 3.0, (3, 12), 200.0),
}


def coarse(est, Ty):
    """The cells: types (each cell's first point's), heights, positions; masks of the ground nothing lives on."""
    s = STEP
    T = Ty[::s, ::s]
    H = est.H[::s, ::s]
    K = est.K[::s, ::s]
    X = est.x0 + np.arange(T.shape[1]) * est.cell * s
    Z = est.z0 + np.arange(T.shape[0]) * est.cell * s
    return T, H, K, X, Z, est.cell * s


def blocked(est, T, K, H, X, Z, cell):
    ways = np.isin(K, (FL.TRACK, FL.ROAD, FL.YARD, FL.BRIDGE, FL.RUIN))
    near_way = FL.distance(ways, int(WAY_KEEP_M / cell) + 1, cell) <= WAY_KEEP_M
    water = (T == GT.WATER) | (H < est.sea + 0.3) | np.isin(K, (FL.BED, FL.SEABED))
    yard = est.features.get("sites", {}).get("yard")
    gx, gz = np.meshgrid(X, Z)
    near_yard = np.zeros_like(near_way)
    if yard:
        near_yard = np.hypot(gx - yard["x"], gz - yard["z"]) < YARD_KEEP_M
    start = est.features.get("start")
    if start:
        # The trucks' way out of the yard: 400 m along the start's heading.
        ang = start.get("yaw", 0.0)
        dx, dz = math.sin(ang), -math.cos(ang)
        rx, rz = gx - start["x"], gz - start["z"]
        along = rx * dx + rz * dz
        near_yard |= (along > 0) & (along < 400) & (np.abs(rx * dz - rz * dx) < 40)
    return near_way | water | near_yard | (T == GT.MADE), water


def groups_on(mask, per_ha, size, cell, rng, X, Z, min_gap=0.0):
    """Group homes at per_ha a hectare of mask (Poisson), at least min_gap apart; and how many each."""
    cells = np.flatnonzero(mask.ravel())
    if not len(cells):
        return []
    ha = len(cells) * cell * cell / 1e4
    n = rng.poisson(ha * per_ha)
    pick = rng.choice(cells, min(n * 3, len(cells)) if min_gap else n, replace=False if min_gap else True)
    out = []
    for c in pick:
        j, i = divmod(int(c), mask.shape[1])
        # (On the sampled point itself, whose type the mask was made from: 19 Dec, a home jittered half a cell
        # off could stand on the heather beside the in-bye. The draws are kept so the rest stays as it was.)
        rng.uniform(-0.5, 0.5, 2)
        x, z = float(X[i]), float(Z[j])
        if min_gap and any((x - a) ** 2 + (z - b) ** 2 < min_gap ** 2 for a, b, _ in out):
            continue
        out.append((x, z, int(rng.integers(size[0], size[1] + 1))))
        if len(out) >= n:
            break
    return out


ESTATE_AT = (55.53, -5.55)   # the estate's field middle (lat, lon)


def crow_kind(lat, lon):
    """Hooded or carrion crow, by the place (roughly the hybrid zone of the 1970s: the Highlands and islands, Argyll and
    Kintyre, Man and Ulster hooded; England, Wales, the Southern Uplands, Fife and the Lothians carrion)."""
    hooded = (lat >= 56.8 or (lon <= -5.0 and lat >= 55.2) or lon <= -5.4
              or (54.0 <= lat <= 54.45 and -4.85 <= lon <= -4.3))
    return "hooded_crow" if hooded else "carrion_crow"


def eagles_here(lat, lon):
    """Golden eagles bred only in Scotland in the 1970s: the Highlands, Argyll, the islands, a few pairs in Galloway."""
    return lat >= 56.0 or (lon <= -4.0 and lat >= 55.0)


def where(folder):
    try:
        pl = json.load(open(os.path.join(folder, "map.json"))).get("place") or {}
        return float(pl["lat"]), float(pl["lon"])
    except (OSError, KeyError, TypeError, ValueError):
        return ESTATE_AT


def place(est, Ty, seed, at=ESTATE_AT):
    rng = np.random.default_rng(seed + 7000)
    T, H, K, X, Z, cell = coarse(est, Ty)
    block, water = blocked(est, T, K, H, X, Z, cell)
    floor = GT.floor_height(est)
    H = H - floor                     # (heights above the map's floor; the estate's is the sea's 0)
    steps = lambda m: int(m / cell) + 1   # noqa: E731
    pasture = T == GT.PASTURE
    d_pasture = FL.distance(pasture, steps(DEER_FROM_INBYE), cell)
    tussock = T == GT.TUSSOCK
    inbye = tussock & ((d_pasture <= INBYE_M) | (H < INBYE_LOW))
    inbye_all = pasture | inbye
    d_inbye = FL.distance(inbye_all, steps(DEER_FROM_INBYE), cell)
    wood = np.isin(T, (GT.PLANTATION, GT.BROADLEAF))
    d_wood = FL.distance(wood, steps(ROE_EDGE_M), cell)
    hill = np.isin(T, (GT.HEATHER, GT.TUSSOCK, GT.BOG, GT.BOULDER, GT.BRACKEN)) & (H > DEER_LOW) & (d_inbye > DEER_FROM_INBYE)
    edge = np.isin(T, (GT.CLEARFELL, GT.RIDE, GT.TUSSOCK, GT.BRACKEN)) & (d_wood <= ROE_EDGE_M) & ~wood
    heather = T == GT.HEATHER
    shore = (T == GT.SHORE) | (FL.dilate(water, 2) & ~water & np.isin(T, (GT.PASTURE, GT.TUSSOCK, GT.SHORE)) & (H + floor < est.sea + 6))
    shore &= ~(T == GT.WATER)
    farms = [v for k, v in est.features.get("sites", {}).items() if isinstance(v, dict) and "x" in v
             and v.get("kind") != "ruin" and k != "quarry"]
    gx, gz = np.meshgrid(X, Z)
    near_farm = np.zeros_like(pasture)
    for s in farms:
        near_farm |= np.hypot(gx - s["x"], gz - s["z"]) < ROOK_FARM_M

    groups = []

    def add(kind, mask, key=None, gap=0.0):
        per_ha, size, r = DENSITY[key or kind]
        for x, z, n in groups_on(mask & ~block, per_ha, size, cell, rng, X, Z, gap):
            groups.append({"kind": kind, "x": round(x, 1), "z": round(z, 1), "r": r, "n": n, "seed": int(rng.integers(1, 2 ** 31))})

    add("sheep", pasture, "sheep_pasture", gap=90.0)
    add("sheep", inbye, "sheep_inbye", gap=120.0)
    # Red deer: the quietest hill first (high, and far from the ways), so a small map's few groups are where deer are.
    # (Not against the map's edge: a herd bolting from a truck needs room to run, 19 Dec.)
    gxm, gzm = np.meshgrid(X, Z)
    inside = ((gxm - X[0] > DEER_EDGE_M) & (X[-1] - gxm > DEER_EDGE_M) & (gzm - Z[0] > DEER_EDGE_M) & (Z[-1] - gzm > DEER_EDGE_M))
    hill_in = hill & inside if (hill & inside).any() else hill
    add("red_deer", hill_in & (H > np.percentile(H[hill_in], 30) if hill_in.any() else hill_in), gap=600.0)
    add("roe_deer", edge, gap=150.0)
    add("grouse", heather, gap=60.0)
    add(crow_kind(*at), pasture | shore | (T == GT.CLEARFELL), gap=200.0)
    add("rook", (pasture | inbye) & near_farm, gap=300.0)
    if shore.any():
        add("gull", shore, gap=250.0)

    # Birds of prey: ranges over everything but the sea, kept apart.
    land = ~water & ~block
    for kind, per, r, mask in (("buzzard", BUZZARD_HA, 700.0, land & (wood | hill | edge | inbye_all)),
                               ("kestrel", KESTREL_HA, 450.0, land & np.isin(T, (GT.TUSSOCK, GT.RIDE, GT.PASTURE)))):
        for x, z, _ in groups_on(mask, 1.0 / per, (1, 2), cell, rng, X, Z, min_gap=r * 1.1):
            groups.append({"kind": kind, "x": round(x, 1), "z": round(z, 1), "r": r, "n": 1 if kind == "kestrel" else 2,
                           "seed": int(rng.integers(1, 2 ** 31))})
    high = land & (H > EAGLE_LOW) & np.isin(T, (GT.CRAG, GT.BOULDER, GT.HEATHER, GT.TUSSOCK))
    if eagles_here(*at) and high.sum() * cell * cell / 1e4 > 300:   # (300 ha of high hill at least)
        j, i = np.unravel_index(np.argmax(np.where(high, H, -1e9)), H.shape)
        groups.append({"kind": "golden_eagle", "x": round(float(X[i]), 1), "z": round(float(Z[j]), 1), "r": 2500.0, "n": 2,
                       "seed": int(rng.integers(1, 2 ** 31))})

    # Midges: along the burns' banks and over the bog, a spot every MIDGE_STEP m.
    wet = (T == GT.BURN) | (T == GT.BOG)
    midges = []
    k = max(1, int(MIDGE_STEP / cell))
    for j in range(0, wet.shape[0], k):
        for i in range(0, wet.shape[1], k):
            sub = wet[j:j + k, i:i + k]
            if sub.any():
                jj, ii = np.argwhere(sub)[rng.integers(0, int(sub.sum()))]
                midges.append([round(float(X[i + ii]), 1), round(float(Z[j + jj]), 1)])

    # Geese: a roost (a loch's or the shore's edge) and the pasture they feed on, a skein's line between.
    geese = []
    roost = FL.dilate(water, 1) & ~water
    if roost.any() and pasture.any():
        rj, ri = np.nonzero(roost)
        pj, pi = np.nonzero(pasture & ~block)
        for _ in range(min(4, max(1, int(pasture.sum() * cell * cell / 1e4 / 80)))):
            if not len(pj):
                break
            a = int(rng.integers(len(rj))); b = int(rng.integers(len(pj)))
            geese.append({"x": round(float(X[ri[a]]), 1), "z": round(float(Z[rj[a]]), 1),
                          "tx": round(float(X[pi[b]]), 1), "tz": round(float(Z[pj[b]]), 1), "n": int(rng.integers(25, 90))})
    return groups, midges, geese


def write(out, groups, midges, geese, seed):
    os.makedirs(out, exist_ok=True)
    kinds = {}
    for g in groups:
        kinds[g["kind"]] = kinds.get(g["kind"], 0) + g["n"]
    spec = {
        "about": "The map's wildlife homes, made by Tools/map/make_wildlife.py (its docstring; Docs/Wildlife.md), read by "
                 "DeadIronSim::FWildlife. Sim metres, x east, z south. r: the ground a group keeps to round its home (m).",
        "version": 1, "seed": seed, "kinds": kinds, "groups": groups, "midges": midges, "geese": geese,
    }
    with open(os.path.join(out, "wildlife.json"), "w") as f:
        json.dump(spec, f, separators=(",", ":"))
    return kinds


def picture(path, est, Ty, groups, midges):
    from PIL import Image, ImageDraw
    rgb = np.array([t[2] for t in GT.TYPES], np.uint8)[Ty[::5, ::5]]
    im = Image.fromarray(rgb)
    d = ImageDraw.Draw(im)
    col = {"sheep": (255, 255, 255), "red_deer": (200, 40, 20), "roe_deer": (230, 120, 30), "grouse": (120, 20, 60),
           "buzzard": (60, 30, 10), "kestrel": (160, 90, 30), "golden_eagle": (255, 200, 0), "hooded_crow": (40, 40, 40), "carrion_crow": (20, 20, 20),
           "rook": (0, 0, 0), "gull": (200, 220, 255)}
    px = lambda x, z: ((x - est.x0) / (est.cell * 5), (z - est.z0) / (est.cell * 5))   # noqa: E731
    for x, z in midges:
        u, v = px(x, z); d.point((u, v), fill=(0, 255, 255))
    for g in groups:
        u, v = px(g["x"], g["z"])
        rr = 2 + min(4, g["n"] // 8)
        d.ellipse((u - rr, v - rr, u + rr, v + rr), fill=col.get(g["kind"], (255, 0, 255)))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.save(path)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--pack", help="a baked map's pack folder")
    ap.add_argument("--seed", type=int, default=0, help="0: the map's own (map.json) or 31")
    ap.add_argument("--picture", action="store_true")
    a = ap.parse_args(argv)
    t0 = time.time()
    folder, out, seed = FL.ESTATE, OUT, 31
    if a.pack:
        folder, out = a.pack, os.path.join(a.pack, "Wildlife")
        seed = int(json.load(open(os.path.join(a.pack, "map.json"))).get("seed", 31))
    seed = a.seed or seed
    est = FL.Estate(folder)
    Ty = GT.read(folder)
    if Ty is None:
        sys.exit("make_wildlife: no ground types in %s (run Tools/map/ground_types.py first)" % folder)
    groups, midges, geese = place(est, Ty, seed, where(folder))
    kinds = write(out, groups, midges, geese, seed)
    print("wildlife: %d groups %s, %d midge spots, %d goose skeins; %.0f s" % (len(groups), kinds, len(midges), len(geese), time.time() - t0))
    if a.picture:
        p = os.path.join(REPO, "build", "map", "preview", "wildlife.png")
        picture(p, est, Ty, groups, midges)
        print("picture: %s" % p)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""A made map's places and finds (map baker; Docs/MapBaker.md "Places"): a few real buildings, ruins and
fanks from OpenStreetMap, stood up with the environment set's models, and a few seeded finds by the tracks
(an old car, a tractor left to rot, fuel drums...). Sparse on purpose (the person, 2026-11-30: "our scenery
needs to feel remote and sparse. So only place a few"): never a village, never every house, a couple of
places per 4 km square and at most six on the biggest.

    python3 -I Tools/mapbaker/make_places.py --pack <pack> --osm <osm.json> [--seed N] [--shorten K]

Run by bake.py after the ground and before the trees. Writes into the pack:

  places.json            what stands where, make_sites.py's sites.json format (sim metres; the game stands
                         them up at run time: ADIBakedGround)
  obstacles_places.json  their solid parts as circles, for the truck sim (FEstateGround reads every
                         obstacles*.json)
  features.json          each place and find as a site ({x, z, y, radius, name, kind[, bare]}): the trees keep
                         out of its radius, the ground plants out of its "bare" radius (under a roof), and the
                         job director can say "by the old fank"

Which real places: OpenStreetMap's buildings and ruins, as clusters 120 m across (a farm is one place),
outside any settlement (more than six buildings within 250 m), 500 m from the yard, 200 m in from the edge,
spaced 1.2 km apart. Ruins and fanks first, then lone steadings, then lone houses; ties broken by the seed.
Where OpenStreetMap has too few, the seed adds a ruin or two beside the tracks.
"""
import argparse
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "Tools", "map"))
import make_sites as MS  # noqa: E402
from make_terrain import load_field  # noqa: E402

RUIN, FOLD, STEADING, HOUSE = "ruin", "fold", "steading", "house"
RANK = {RUIN: 0, FOLD: 1, STEADING: 2, HOUSE: 3}
TRACKS = ("track", "unclassified", "service", "tertiary", "residential", "secondary", "road", "path", "bridleway")

# Barns by their length (m), for a steading's footprint.
BARNS = ("context.farm.tin_shed", "context.farm.dales_barn", "context.farm.lean_to", "context.farm.black_barn",
         "context.farm.dutch_barn", "context.farm.open_implement")
HOUSES = ["context.dales.house_%02d" % k for k in range(1, 9)]
WALLS = ["boundary.dry_stone.wall_%s" % c for c in "abcdefgh"]
STONES = ["landscape.rock.gritstone_%02d" % k for k in range(12)] + ["landscape.rock.boulder_1", "landscape.rock.boulder_2"]

# The finds: what, its name for the director, its models (the first the main one).
FINDS = (
    ("car", "the old car", ["vehicle.car.wreck"]),
    ("tractor", "the rusting tractor", ["vehicle.farm.tractor_red", "vehicle.farm.tractor_green"]),
    ("trailer", "the abandoned trailer", ["vehicle.farm.trailer_grain", "vehicle.farm.trailer_bale", "vehicle.towed.trailer"]),
    ("drums", "the fuel drums", ["plant.small.fuel_tank", "industrial.process.drums", "industrial.process.drums"]),
    ("bales", "the bale stack", ["farm.bale.stack_wrapped", "farm.bale.round_black", "farm.bale.round_black"]),
    ("logs", "the log piles", ["landscape.yard.log_pile_0", "landscape.yard.log_pile_1", "landscape.yard.log_pile_2"]),
    ("caravan", "the old caravan", ["vehicle.towed.static_caravan_a", "vehicle.towed.touring_caravan_a"]),
    ("van", "the dead van", ["vehicle.van.panel", "vehicle.van.small"]),
)


def counts(size_m):
    """(real places at most, finds) for a square size_m across: sparse."""
    km2 = (size_m / 1000.0) ** 2
    return int(np.clip(round(km2 / 16.0), 2, 6)), int(np.clip(round(km2 / 12.0), 2, 8))


# ---- OpenStreetMap's places -----------------------------------------------------------------------

def kind_of(tags):
    """A building's or feature's kind (RUIN, FOLD, STEADING, HOUSE), or None (not one for the hill)."""
    b = tags.get("building", "")
    name = tags.get("name", "").lower()
    if (b in ("ruins", "ruin") or tags.get("ruins") == "yes" or tags.get("historic") in ("ruins", "shieling", "building")
            or "abandoned:building" in tags or tags.get("disused") == "yes"):
        return RUIN
    if (tags.get("man_made") == "sheepfold" or tags.get("historic") == "sheepfold" or b == "sheepfold"
            or "sheep" in tags.get("animal_keeping", "") or "fank" in name or "sheepfold" in name):
        return FOLD
    if b in ("farm_auxiliary", "barn", "shed", "cowshed", "stable", "sty", "agricultural", "hut", "storage", "garage",
             "hangar", "outbuilding", "yes", "roof"):
        return STEADING
    if b in ("house", "detached", "farm", "cottage", "residential", "bungalow", "cabin", "semidetached_house"):
        return HOUSE
    return None


def footprint(pts):
    """(middle e, middle n, long side, short side, angle of the long side from east, towards NORTH) of a
    building's outline (its points' principal axes), game metres."""
    P = np.asarray(pts, np.float64).reshape(-1, 2)
    if len(P) > 2 and np.allclose(P[0], P[-1]):
        P = P[:-1]
    c = P.mean(0)
    if len(P) < 3:
        return c[0], c[1], 6.0, 4.0, 0.0
    w, v = np.linalg.eigh(np.cov((P - c).T))
    ax = v[:, int(np.argmax(w))]
    a = math.atan2(ax[1], ax[0])
    u = (P - c) @ np.array([math.cos(a), math.sin(a)])
    t = (P - c) @ np.array([-math.sin(a), math.cos(a)])
    return c[0] + (u.max() + u.min()) / 2, c[1] + (t.max() + t.min()) / 2, float(np.ptp(u)), float(np.ptp(t)), a


def candidates(osm):
    """Every building and ruin as {e, n, kind, long, short, angle, name}, and every building's middle (for
    finding settlements)."""
    out, every = [], []
    for w in osm.get("ways", []):
        t = w.get("tags", {})
        if "building" not in t and "historic" not in t and "ruins" not in t and t.get("man_made") != "sheepfold":
            continue
        e, n, L, S, a = footprint(w["pts"])
        if "building" in t:
            every.append((e, n))
        k = kind_of(t)
        if k and L < 60:
            out.append({"e": e, "n": n, "kind": k, "long": L, "short": S, "angle": a, "name": t.get("name", "")})
    for r in osm.get("relations", []):
        t = r.get("tags", {})
        k = kind_of(t)
        outer = [g["pts"] for g in r.get("rings", []) if g.get("role", "outer") == "outer"]
        if k and outer:
            e, n, L, S, a = footprint(outer[0])
            if "building" in t:
                every.append((e, n))
            if L < 60:
                out.append({"e": e, "n": n, "kind": k, "long": L, "short": S, "angle": a, "name": t.get("name", "")})
    for nd in osm.get("nodes", []):
        t = nd.get("tags", {})
        k = kind_of(t)
        if k in (RUIN, FOLD):
            out.append({"e": nd["pt"][0], "n": nd["pt"][1], "kind": k, "long": 8.0, "short": 5.0, "angle": 0.0,
                        "name": t.get("name", "")})
    return out, every


def choose(cands, every, box, yard, n_max, rng, k=1.0, spacing=1200.0):
    """The few places to stand up: one per cluster, none in a settlement, the best kinds first, spaced
    apart. box = (e0, n0, e1, n1) of the square; yard = (e, n); distances in game metres (k: the shortening)."""
    every = np.asarray(every, np.float64).reshape(-1, 2)
    e0, n0, e1, n1 = box
    edge = 200.0
    keep = []
    for c in cands:
        if not (e0 + edge < c["e"] < e1 - edge and n0 + edge < c["n"] < n1 - edge):
            continue
        if math.hypot(c["e"] - yard[0], c["n"] - yard[1]) < 500:
            continue
        near = int((np.hypot(every[:, 0] - c["e"], every[:, 1] - c["n"]) < 250 * k).sum()) if len(every) else 0
        if near > 6:
            continue   # a village or a township: not for the hill
        keep.append(dict(c, near=near))
    # Clusters 120 m across: a farm's buildings are one place, its best kind standing for it.
    clusters = []
    for c in sorted(keep, key=lambda c: (RANK[c["kind"]], -c["long"])):
        for cl in clusters:
            if math.hypot(cl["e"] - c["e"], cl["n"] - c["n"]) < 120 * k:
                cl.setdefault("more", []).append(c)
                break
        else:
            clusters.append(dict(c))
    # Best kinds first, then the loneliest, ties by the seed; spaced apart.
    order = sorted(clusters, key=lambda c: (RANK[c["kind"]], c["near"], rng.uniform()))
    out = []
    for c in order:
        if len(out) >= n_max:
            break
        if all(math.hypot(c["e"] - o["e"], c["n"] - o["n"]) >= spacing for o in out):
            out.append(c)
    return out


# ---- standing them up -------------------------------------------------------------------------------

class Places:
    def __init__(s, pack, osm, seed, shorten):
        s.pack = pack
        s.meta, s.H, s.K, _ = load_field(pack)
        s.feats = json.load(open(os.path.join(pack, "features.json")))
        props = json.load(open(os.path.join(REPO, "Data", "Env", "FredDibnah", "env_props.json")))["props"]
        s.rng = np.random.default_rng(seed * 7919 + 17)
        s.S = MS.Site(s.meta, s.H, props, s.rng)
        s.props = props
        s.k = shorten
        s.osm = osm
        o = s.meta.get("origin") or {"e": 0, "n": 0}
        s.oe, s.on = o["e"], o["n"]
        s.sites = {}
        s.sea = s.meta.get("seaLevel")
        s.sea = -1e9 if s.sea is None else s.sea   # (inland: no sea)

    def sim(s, e, n):
        return e - s.oe, s.on - n

    def cls(s, x, z):
        m = s.meta
        i = int(np.clip(round((x - m["x0"]) / m["cell"]), 0, s.K.shape[1] - 1))
        j = int(np.clip(round((z - m["z0"]) / m["cell"]), 0, s.K.shape[0] - 1))
        return int(s.K[j, i])

    def dry(s, x, z, r):
        """No way, burn bed, shore or sea within r m, and above the sea."""
        from foliage_land import TRACK, ROAD, YARD, BED, SHORE, SEABED, BRIDGE
        for a in np.linspace(0, 2 * math.pi, 8, endpoint=False):
            for d in (0.0, r / 2, r):
                xx, zz = x + math.cos(a) * d, z + math.sin(a) * d
                if s.cls(xx, zz) in (TRACK, ROAD, YARD, BED, SHORE, SEABED, BRIDGE) or s.S.ground(xx, zz) < s.sea + 1.0:
                    return False
        return True

    def clear_of_sites(s, x, z, r):
        for v in list(s.feats.get("sites", {}).values()) + list(s.sites.values()):
            if math.hypot(v["x"] - x, v["z"] - z) < v.get("radius", 10) + r:
                return False
        st = s.feats.get("start")
        if st and math.hypot(st["x"] - x, st["z"] - z) < 60 + r:
            return False
        for b in s.feats.get("bridges", []) + s.feats.get("fords", []):
            if math.hypot(b["x"] - x, b["z"] - z) < 25 + r:
                return False
        return True

    def site(s, key, kind, name, x, z, radius, bare=0.0):
        v = {"x": round(x, 2), "z": round(z, 2), "y": round(s.S.ground(x, z), 2), "radius": round(radius, 1),
             "kind": kind, "name": name}
        if bare:
            v["bare"] = round(bare, 1)
        s.sites[key] = v

    # A ruin: broken dykes round a room the size of the real one's footprint, its door to the downhill side.
    def ruin(s, key, x, z, L, W, yaw, name):
        L, W = float(np.clip(L, 5.0, 11.0)), float(np.clip(W, 3.5, 7.0))
        t = 0.95
        c, n = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        def at(u, v):
            return x + u * c - v * n, z + u * n + v * c
        door = int(s.rng.integers(4))
        runs = [((-L / 2 - t / 2, -W / 2 - t / 2), (L / 2 + t / 2, -W / 2 - t / 2), 0.0),
                ((-L / 2 - t / 2, W / 2 + t / 2), (L / 2 + t / 2, W / 2 + t / 2), 0.0),
                ((-L / 2 - t / 2, -W / 2), (-L / 2 - t / 2, W / 2), 90.0),
                ((L / 2 + t / 2, -W / 2), (L / 2 + t / 2, W / 2), 90.0)]
        for r, ((au, av), (bu, bv), wy) in enumerate(runs):
            ln = math.hypot(bu - au, bv - av)
            m = max(1, int(round(ln / 2.3)))
            for q in range(m):
                f = (q + 0.5) / m
                if r == door and abs(f - 0.5) < 0.5 / m:
                    continue
                if s.rng.uniform() < 0.1:
                    continue
                px, pz = at(au + (bu - au) * f, av + (bv - av) * f)
                s.S.add(WALLS[s.rng.integers(len(WALLS))], px, pz, yaw + wy + s.rng.uniform(-3, 3), key,
                        sink=float(s.rng.uniform(0.5, 1.3)), force=True)
        s.S.scatter(STONES, x, z, L / 2 + 6, 10, key, avoid_r=L / 2 + 1.5)
        s.site(key, RUIN, name or "the ruin", x, z, L / 2 + 8)

    # A fank: a stone fold about 14 x 10 m, a gate in one side, a trough by it.
    def fold(s, key, x, z, yaw, name):
        L, W = float(s.rng.uniform(11, 16)), float(s.rng.uniform(8, 11))
        c, n = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        def at(u, v):
            return x + u * c - v * n, z + u * n + v * c
        runs = [((-L / 2, -W / 2), (L / 2, -W / 2), 0.0, False), ((-L / 2, W / 2), (L / 2, W / 2), 0.0, True),
                ((-L / 2, -W / 2), (-L / 2, W / 2), 90.0, False), ((L / 2, -W / 2), (L / 2, W / 2), 90.0, False)]
        for (au, av), (bu, bv), wy, gate in runs:
            ln = math.hypot(bu - au, bv - av)
            m = max(1, int(round(ln / 2.3)))
            for q in range(m):
                f = (q + 0.5) / m
                px, pz = at(au + (bu - au) * f, av + (bv - av) * f)
                if gate and abs(f - 0.5) < 0.5 / m:
                    s.S.add("boundary.gate.field", px, pz, yaw + wy, key, force=True, obstacle=False)
                    continue
                if s.rng.uniform() < 0.05:
                    continue
                s.S.add(WALLS[s.rng.integers(len(WALLS))], px, pz, yaw + wy + s.rng.uniform(-2, 2), key,
                        sink=float(s.rng.uniform(0.45, 0.75)), force=True)
        gx, gz = at(1.5, W / 2 + 2.5)
        s.S.add("farm.yard.trough_concrete", gx, gz, yaw, key)
        s.site(key, FOLD, name or "the fank", x, z, max(L, W) / 2 + 7)

    def nearest_long(s, ids, L):
        return min(ids, key=lambda p: abs(max(s.props[p]["size_m"][0], s.props[p]["size_m"][2]) - L))

    def model_yaw(s, pid, angle_deg):
        """Yaw that lays the model's long side along angle_deg (sim: from +x towards +z)."""
        sz = s.props[pid]["size_m"]
        return angle_deg if sz[0] >= sz[2] else angle_deg + 90.0

    def building(s, key, kind, x, z, L, angle, name, more=()):
        ids = BARNS if kind == STEADING else HOUSES
        first = s.nearest_long(ids, L)
        size = lambda p: max(s.props[p]["size_m"][0], s.props[p]["size_m"][2])
        # On ground too steep for its floor: a few metres either way, then a smaller one; else a ruin there.
        tries = [first] + sorted((p for p in ids if size(p) < size(first)), key=size, reverse=True)
        placed = None
        for pid in tries:
            yaw = s.model_yaw(pid, angle)
            for dx, dz in ((0, 0), (8, 0), (-8, 0), (0, 8), (0, -8)):
                lo, hi = s.S.footprint_heights(pid, x + dx, z + dz, yaw)
                if hi - lo < 2.0 and s.S.add(pid, x + dx, z + dz, yaw, key, mode="building", obstacle=True):
                    placed = (pid, x + dx, z + dz)
                    break
            if placed:
                break
        if not placed:
            s.ruin(key, x, z, L, L * 0.6, angle, name)
            return
        pid, x, z = placed
        sz = s.props[pid]["size_m"]
        half = math.hypot(sz[0], sz[2]) / 2
        # A second building of the farm, where there was one.
        if more and kind == STEADING:
            m = more[0]
            mx, mz = s.sim(m["e"], m["n"])
            p2 = s.nearest_long(BARNS, m["long"] / s.k)
            y2 = s.model_yaw(p2, -math.degrees(m["angle"]))
            lo, hi = s.S.footprint_heights(p2, mx, mz, y2)
            if hi - lo < 2.0:
                s.S.add(p2, mx, mz, y2, key, mode="building", obstacle=True)
        if kind == STEADING:
            loose = ["farm.yard.trough_steel", "farm.bale.round_black", "farm.bale.round_black", "farm.yard.heap_muck",
                     "vehicle.farm.trailer_bale", "farm.yard.diesel_tank"]
        else:
            loose = ["landscape.yard.log_pile_0", "landscape.yard.log_pile_1", "vehicle.car.farm_4x4_0", "farm.yard.trough_concrete"]
        s.S.scatter(loose, x, z, half + 9, 3, key, avoid_r=half + 2)
        s.site(key, kind, name or ("the old steading" if kind == STEADING else "the empty house"), x, z, half + 12, bare=half + 1.0)

    # ---- the finds: seeded, beside the tracks -------------------------------------------------------

    def track_points(s):
        pts = []
        for w in s.osm.get("ways", []):
            if w.get("tags", {}).get("highway") in TRACKS:
                P = [s.sim(*p) for p in w["pts"]]
                for a, b in zip(P, P[1:]):
                    L = math.hypot(b[0] - a[0], b[1] - a[1])
                    for f in np.arange(0, 1, 40.0 / max(L, 40.0)):
                        pts.append((a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, math.atan2(b[1] - a[1], b[0] - a[0])))
        return pts

    def spot_by_track(s, pts, off, r, spacing, tries=400):
        """A dry, clear spot `off` m to one side of a track, `spacing` m from every place and find."""
        if not pts:
            return None
        half = s.meta["sizeX"] / 2 - 200
        for _ in range(tries):
            x, z, a = pts[int(s.rng.integers(len(pts)))]
            side = 1 if s.rng.uniform() < 0.5 else -1
            x, z = x - math.sin(a) * off * side, z + math.cos(a) * off * side
            if abs(x) > half or abs(z) > half:
                continue
            if any(math.hypot(v["x"] - x, v["z"] - z) < spacing for v in s.sites.values()):
                continue
            yd = s.feats.get("sites", {}).get("yard")
            if yd and math.hypot(yd["x"] - x, yd["z"] - z) < 400:
                continue   # (something to drive out to, not on the doorstep)
            if not s.clear_of_sites(x, z, r) or not s.dry(x, z, r):
                continue
            lo, hi = s.S.footprint_heights("vehicle.car.wreck", x, z, math.degrees(a))
            if hi - lo > 1.2:
                continue
            return x, z, a
        return None

    def find(s, key, what, name, ids, x, z, a):
        yaw = math.degrees(a) + float(s.rng.uniform(-35, 35))
        s.S.add(ids[0], x, z, yaw, key, force=True, obstacle=s.props[ids[0]]["physics"] != "dynamic")
        for pid in ids[1:]:
            s.S.scatter([pid], x, z, 6, 1, key, avoid_r=3)
        s.site(key, "find", name, x, z, 9)

    def run(s, n_places, n_finds):
        f = s.meta
        box = (s.oe + f["x0"], s.on - (f["z0"] + f["sizeZ"]), s.oe + f["x0"] + f["sizeX"], s.on - f["z0"])
        yard = s.feats.get("sites", {}).get("yard", {"x": 0, "z": 0})
        cands, every = candidates(s.osm)
        chosen = choose(cands, every, box, (yard["x"] + s.oe, s.on - yard["z"]), n_places, s.rng, s.k)
        print("  OpenStreetMap: %d buildings, %d places it could be (ruins, fanks, lone buildings); standing up %d"
              % (len(every), len(cands), len(chosen)), flush=True)
        for q, c in enumerate(chosen, 1):
            x, z = s.sim(c["e"], c["n"])
            key = "place_%d" % q
            ang = -math.degrees(c["angle"])          # (north is -z)
            L, W = c["long"] / s.k, c["short"] / s.k
            name = ("the " + c["name"]) if c["name"] and not c["name"].lower().startswith("the ") else c["name"]
            if not s.clear_of_sites(x, z, 10):
                continue
            if c["kind"] == RUIN:
                s.ruin(key, x, z, L, W, ang, name)
            elif c["kind"] == FOLD:
                s.fold(key, x, z, ang, name)
            else:
                s.building(key, c["kind"], x, z, L, ang, name, c.get("more", ()))
            print("  %s: %s at (%.0f, %.0f)%s" % (key, c["kind"], x, z, " (%s)" % c["name"] if c["name"] else ""), flush=True)
        pts = s.track_points()
        # Too few real places: a seeded ruin or two by the tracks.
        q = len(chosen)
        while q < 2:
            spot = s.spot_by_track(pts, float(s.rng.uniform(25, 60)), 12, 1200.0)
            if not spot:
                break
            q += 1
            x, z, a = spot
            s.ruin("place_%d" % q, x, z, float(s.rng.uniform(6, 9)), float(s.rng.uniform(4, 5.5)), math.degrees(a), "the ruin")
            print("  place_%d: a seeded ruin at (%.0f, %.0f)" % (q, x, z), flush=True)
        order = list(s.rng.permutation(len(FINDS)))
        k = 0
        for t in range(n_finds):
            what, name, ids = FINDS[order[t % len(FINDS)]]
            spot = s.spot_by_track(pts, float(s.rng.uniform(7, 14)), 6, 700.0)
            if not spot:
                break
            k += 1
            s.find("find_%d" % k, what, name, ids, *spot)
            print("  find_%d: %s at (%.0f, %.0f)" % (k, name, spot[0], spot[1]), flush=True)

    def write(s):
        S = s.S
        for o in S.out:
            o["kind"] = s.sites.get(o["site"], {}).get("kind", "")
        json.dump({"about": "A made map's places and finds (Tools/mapbaker/make_places.py), stood up by the game at run time "
                            "(ADIBakedGround). Sim metres (x east, z south, y OD); yaw in Unreal's sense (degrees, east towards south).",
                   "items": S.out}, open(os.path.join(s.pack, "places.json"), "w"), indent=0, separators=(",", ":"))
        json.dump({"about": "Solid parts of the places as circles [x, z, r] (sim metres) for the truck sim. Made by Tools/mapbaker/make_places.py.",
                   "obstacles": S.obst}, open(os.path.join(s.pack, "obstacles_places.json"), "w"), separators=(",", ":"))
        s.feats.setdefault("sites", {}).update(s.sites)
        json.dump(s.feats, open(os.path.join(s.pack, "features.json"), "w"), separators=(",", ":"))
        print("places: %d places, %d finds, %d models, %d obstacle circles" % (
            sum(1 for v in s.sites.values() if v["kind"] != "find"), sum(1 for v in s.sites.values() if v["kind"] == "find"),
            len(S.out), len(S.obst)), flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pack", required=True)
    ap.add_argument("--osm", required=True)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--shorten", type=float, default=1.0)
    a = ap.parse_args()
    P = Places(a.pack, json.load(open(a.osm)), a.seed, a.shorten)
    n_places, n_finds = counts(P.meta["sizeX"])   # (the square as driven: shortened)
    P.run(n_places, n_finds)
    P.write()


if __name__ == "__main__":
    main()

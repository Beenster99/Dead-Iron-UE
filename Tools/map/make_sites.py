#!/usr/bin/env python3
"""The estate's sites dressed: Data/Maps/Estate/sites.json (what stands where) and obstacles_sites.json
(the solid parts as circles, for the truck sim's FEstateGround). Tools/map/ue_estate_sites.py places
sites.json in the level.

    python3 -I Tools/map/make_sites.py

The models are the environment set's (Data/Env/FredDibnah/env_props.json; Tools/env/ue_import_env.py
imports them to /Game/Env/FredDibnah/<category>/SM_<id>) and torque-shed-ue's ford gravel.

  the yard     a lonely shed on the levelled yard at Glen Saddell: the Yard map's barn the players start in
               (built and fitted out by the shed area, Tools/shed: here only its spot, "shed.yard_barn",
               set "Shed", and its three walls as circles), and nothing else. The way out
               (features.json start) and the trucks' spawning ground in front of the start are kept clear.
  the quarry   rock faces along the steepest ground, scree, boulders and gritstone blocks on its floor,
               stone heaps and a loader tractor left to rot
  the shieling the ruin of a stone hut: broken dykes round a 7 x 4.5 m room, its door to the south, the
               fallen stones about it
  the fords    torque-shed-ue's stream gravel across each ford's bed

Each entry: {"id", "set": "FredDibnah"|"TorqueShed/Ford"|"Shed" (a spot Tools/shed builds at; not placed here), "x", "z" (sim metres: where the model's origin
goes), "y" (metres OD), "yaw" (degrees, Unreal's sense: +x towards +y, i.e. east towards south), "physics":
"static"|"dynamic"|"heavy", "mass_kg", "site"}. The models' frames are the glb's (y up), as the terrain's.

Z-fighting: a building's floor (the biggest upward face near its foot) stands 5 cm above the ground, its
walls run down into it; loose things stand 1 cm proud and settle; nothing lies in the ground's plane.
"""
import json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from glb import read_glb, accessor  # noqa: E402
from make_terrain import load_field, survey_at  # noqa: E402

SHED_UV = (1.0, -22.0)   # (u, v) of the estate shed's middle from the yard's: u along the way out, v to its right
FLOOR_LIFT = 0.05   # m: a building's floor over the ground
LOOSE_LIFT = 0.01   # m: a loose thing's foot over the ground


class Site:
    def __init__(s, meta, H, props, rng):
        s.meta, s.H, s.props, s.rng = meta, H, props, rng
        s.out, s.obst, s.boxes = [], [], []
        s.floors = {}

    def ground(s, x, z):
        return float(survey_at(s.meta, s.H, np.array([x]), np.array([z]))[0])

    def corners(s, pid, x, z, yaw, pad=0.0):
        a = s.props[pid]["aabb_m"]
        c, n = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        pts = []
        for px in (a[0][0] - pad, a[1][0] + pad):
            for pz in (a[0][2] - pad, a[1][2] + pad):
                pts.append((x + px * c - pz * n, z + px * n + pz * c))
        return pts

    def footprint_heights(s, pid, x, z, yaw):
        a = s.props[pid]["aabb_m"]
        c, n = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        hs = []
        for px in np.linspace(a[0][0], a[1][0], max(2, int((a[1][0] - a[0][0]) / 1.0) + 2)):
            for pz in np.linspace(a[0][2], a[1][2], max(2, int((a[1][2] - a[0][2]) / 1.0) + 2)):
                hs.append(s.ground(x + px * c - pz * n, z + px * n + pz * c))
        return min(hs), max(hs)

    def floor_y(s, pid):
        """The model's floor: the height of its biggest upward faces within 0.4 m of its foot (0 if none)."""
        if pid in s.floors:
            return s.floors[pid]
        p = s.props[pid]
        y = 0.0
        try:
            js, b = read_glb(os.path.join(REPO, p["file"]))
            best = {}
            for pr in js["meshes"][0]["primitives"]:
                P = accessor(js, b, pr["attributes"]["POSITION"]).astype(np.float64)
                T = P[accessor(js, b, pr["indices"]).reshape(-1, 3)]
                n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
                area = np.linalg.norm(n, axis=1) / 2
                up = n[:, 1] / np.maximum(2 * area, 1e-12) > 0.99
                ty = T[:, :, 1].mean(1)
                for yy, ar in zip(np.round(ty[up], 3), area[up]):
                    if -0.4 <= yy <= 0.4:
                        best[yy] = best.get(yy, 0.0) + ar
            if best:
                y = max(best, key=best.get)
        except Exception as e:  # noqa: BLE001
            print("  (no floor read from %s: %s)" % (pid, e))
        s.floors[pid] = y
        return y

    def free(s, pid, x, z, yaw, pad):
        """Whether (x, z, yaw) clears everything placed (boxes as polygons, tested both ways)."""
        mine = s.corners(pid, x, z, yaw, pad)
        for other in s.boxes:
            if _overlap(mine, other):
                return False
        return True

    def add(s, pid, x, z, yaw, site, mode=None, sink=0.0, pad=0.3, force=False, obstacle=None):
        p = s.props.get(pid)
        if p is None:
            print("  (no model %s)" % pid)
            return False
        if not force and not s.free(pid, x, z, yaw, pad):
            return False
        phys = p["physics"]
        lo, hi = s.footprint_heights(pid, x, z, yaw)
        if mode == "building":
            y = lo - s.floor_y(pid) + FLOOR_LIFT if hi - lo < 0.3 else lo - s.floor_y(pid)
        else:
            y = lo - p["aabb_m"][0][1] + (LOOSE_LIFT if phys != "static" else 0.0)
        y -= sink
        s.out.append({"id": pid, "set": "FredDibnah", "category": p["category"], "asset": p["asset"],
                      "x": round(x, 3), "z": round(z, 3), "y": round(y, 3), "yaw": round(yaw, 2),
                      "physics": phys, "mass_kg": p["mass_kg"], "site": site})
        s.boxes.append(s.corners(pid, x, z, yaw, 0.0))
        if obstacle or (obstacle is None and phys == "static" and p["size_m"][1] > 0.8):
            s.ring(s.corners(pid, x, z, yaw, 0.0))
        return True

    def ring(s, poly, step=1.2, r=0.7):
        """Circles round a footprint's edge (the truck sim knows only circles)."""
        order = [0, 1, 3, 2]
        for k in range(4):
            a, b = poly[order[k]], poly[order[(k + 1) % 4]]
            L = math.hypot(b[0] - a[0], b[1] - a[1])
            for t in np.linspace(0, 1, max(2, int(L / step) + 1)):
                s.obst.append([round(a[0] + (b[0] - a[0]) * t, 2), round(a[1] + (b[1] - a[1]) * t, 2), r])

    def scatter(s, ids, cx, cz, radius, n, site, avoid_r=0.0, tries=40):
        k = 0
        for _ in range(n * tries):
            if k >= n:
                break
            a = s.rng.uniform(0, 2 * math.pi)
            d = math.sqrt(s.rng.uniform((avoid_r / radius) ** 2 if radius else 0, 1)) * radius
            pid = ids[s.rng.integers(len(ids))]
            if s.add(pid, cx + math.cos(a) * d, cz + math.sin(a) * d, float(s.rng.uniform(0, 360)), site, pad=0.15):
                k += 1
        return k


def _overlap(p, q):
    """Two convex quads (4 corners each, any order of a rectangle's) overlap: separating axis test."""
    def hull(r):
        cx, cz = sum(a for a, _ in r) / 4, sum(b for _, b in r) / 4
        return sorted(r, key=lambda v: math.atan2(v[1] - cz, v[0] - cx))
    P, Q = hull(p), hull(q)
    for poly in (P, Q):
        for k in range(4):
            a, b = poly[k], poly[(k + 1) % 4]
            ax, az = b[1] - a[1], a[0] - b[0]
            pa = [ax * v[0] + az * v[1] for v in P]
            qa = [ax * v[0] + az * v[1] for v in Q]
            if max(pa) <= min(qa) or max(qa) <= min(pa):
                return False
    return True


def yard(S, feats, est):
    y = feats["sites"]["yard"]
    st = feats["start"]
    C = np.array([y["x"], y["z"]])
    a = st["yaw"]
    f = np.array([-math.sin(a), -math.cos(a)])       # the way out (sim x, z)
    r = np.array([-f[1], f[0]])                       # to its right... (x east, z south: (-fz, fx))
    fy = math.degrees(math.atan2(f[1], f[0]))         # Unreal yaw of the way out
    # Keep clear: the start, the trucks' spawning ground ahead of it, and the way out to the yard's edge.
    S0 = np.array([st["x"], st["z"]])
    clear = [tuple(S0 + f * u + r * v) for u, v in ((-6, -16), (-6, 16), (40, -16), (40, 16))]   # (trucks spawn 6-25 m ahead, 13 m aside)
    S.boxes.append(clear)

    def at(u, v):
        p = C + f * u + r * v
        return float(p[0]), float(p[1])
    # A lonely shed, as in Dead Iron (the person, 2026-11-28: "remove all other buildings and objects from
    # the yard - this is a lonely shed we work at"; then "the shed which is used in the yard map is all we
    # need in the estate map"): the Yard map's barn, down the left of the way out, its open front to the
    # yard. Tools/shed builds it (its walls, roof and floor as blocks, its frame and fit-out: layout.json's
    # estate shed). Here it's only the anchor ue_shed.py dresses it at, and its walls for the trucks.
    #   The Yard's barn frame (Unreal cm; Tools/ue_build_yard.py): x -1200..1200, y 700..1900 (+y the back
    #   wall, -y the open front), the ground at z 0, the floor 5 cm up. Here local +x runs along -f and
    #   local +y along -r (the back away from the way out), the barn's middle (0, 1300) at (u, v) = SHED_UV.
    def local(lx, ly):
        return at(SHED_UV[0] - lx / 100.0, SHED_UV[1] + 13.0 - ly / 100.0)
    ox, oz = local(0, 0)
    lo = min(S.ground(*local(lx, ly)) for lx in (-1240, 0, 1240) for ly in (650, 1300, 1940))
    hi = max(S.ground(*local(lx, ly)) for lx in (-1240, 0, 1240) for ly in (650, 1300, 1940))
    if hi - lo > 0.02:
        print("  (the yard isn't level under the shed: %.2f m)" % (hi - lo))
    S.out.append({"id": "shed.yard_barn", "set": "Shed", "category": "shed", "asset": "",
                  "x": round(ox, 3), "z": round(oz, 3), "y": round(lo, 3), "yaw": round(math.degrees(math.atan2(-f[1], -f[0])), 2),
                  "physics": "static", "mass_kg": 0, "site": "yard"})
    walls = (((-1215, 1885), (1215, 1885)), ((-1185, 700), (-1185, 1885)), ((1185, 700), (1185, 1885)))
    for (ax, ay), (bx, by) in walls:   # (the back and both ends; the front is open)
        L = math.hypot(bx - ax, by - ay) / 100.0
        for t in np.linspace(0, 1, max(2, int(L / 1.2) + 1)):
            px, pz = local(ax + (bx - ax) * t, ay + (by - ay) * t)
            S.obst.append([round(px, 2), round(pz, 2), 0.7])
    S.boxes.append([local(-1240, 650), local(1240, 650), local(-1240, 1940), local(1240, 1940)])
    # The blast and paint rooms behind the back wall (Tools/rooms/make_rooms.py ROOMS, Docs/Rooms.md):
    # their side and back walls are walls to a truck, and nothing grows on their floors.
    for x0, x1 in ((-1190, -690), (-450, 50)):
        for (ax, ay), (bx, by) in (((x0, 1900), (x0, 2400)), ((x1, 1900), (x1, 2400)), ((x0, 2400), (x1, 2400))):
            L = math.hypot(bx - ax, by - ay) / 100.0
            for t in np.linspace(0, 1, max(2, int(L / 1.2) + 1)):
                px, pz = local(ax + (bx - ax) * t, ay + (by - ay) * t)
                S.obst.append([round(px, 2), round(pz, 2), 0.7])
        S.boxes.append([local(x0 - 40, 1900), local(x1 + 40, 1900), local(x0 - 40, 2440), local(x1 + 40, 2440)])
    S.boxes.remove(clear)


def quarry(S, feats, meta, H):
    q = feats["sites"]["quarry"]
    cx, cz = q["x"], q["z"]
    # The face: the steepest ground within 45 m, and the floor below it.
    best = None
    for a in np.linspace(0, 2 * math.pi, 48, endpoint=False):
        for d in np.arange(4, 45, 2.0):
            x, z = cx + math.cos(a) * d, cz + math.sin(a) * d
            g = np.array([S.ground(x + 1, z) - S.ground(x - 1, z), S.ground(x, z + 1) - S.ground(x, z - 1)]) / 2
            sl = math.hypot(*g)
            if best is None or sl > best[0]:
                best = (sl, x, z, g)
    sl, fx, fz, g = best
    up = g / max(np.hypot(*g), 1e-6)                  # uphill, into the face
    along = np.array([-up[1], up[0]])
    yaw_face = math.degrees(math.atan2(-up[1], -up[0]))   # the scars' front (their -z) out of the face
    print("  quarry face at (%.0f, %.0f), slope %.2f" % (fx, fz, sl))
    for k, pid in enumerate(("landscape.rock.scar_a", "landscape.rock.scar_b", "landscape.rock.scar_c", "landscape.rock.scar_d",
                             "landscape.rock.scar_b", "landscape.rock.scar_a")):
        o = (k - 2.5) * 6.0
        S.add(pid, fx + along[0] * o + up[0] * 1.0, fz + along[1] * o + up[1] * 1.0, yaw_face + 90 + S.rng.uniform(-8, 8),
              "quarry", sink=0.6, force=True, obstacle=False)
    floor = np.array([fx, fz]) - up * 14
    for k in range(5):
        o = (k - 2) * 6.5
        S.add(["landscape.rock.scree_a", "landscape.rock.scree_b"][k % 2], *(np.array([fx, fz]) - up * 4 + along * o),
              S.rng.uniform(0, 360), "quarry", sink=0.05)
    S.scatter(["landscape.rock.gritstone_%02d" % k for k in range(12)], floor[0], floor[1], 14, 14, "quarry")
    S.scatter(["landscape.rock.boulder_3", "landscape.rock.boulder_2"], floor[0], floor[1], 16, 6, "quarry")
    S.add("farm.yard.heap_stones", *(floor - along * 9), S.rng.uniform(0, 360), "quarry")
    S.add("farm.yard.heap_stones", *(floor + along * 10 - up * 3), S.rng.uniform(0, 360), "quarry")
    S.add("vehicle.farm.tractor_blue_loader", *(floor - up * 8 + along * 2), yaw_face + 140, "quarry")


def shieling(S, feats):
    sh = feats["sites"]["shieling"]
    cx, cz = sh["x"], sh["z"]
    walls = ["boundary.dry_stone.wall_%s" % c for c in "abcdefgh"]
    W, D = 7.0, 4.5                                   # the room inside (m); 0.95 m dykes round it
    t = 0.95
    rng = S.rng
    # Long walls east-west, the door in the south wall's middle.
    runs = [((-W / 2 - t / 2, -D / 2 - t / 2), (W / 2 + t / 2, -D / 2 - t / 2), 0.0, False),   # north
            ((-W / 2 - t / 2, D / 2 + t / 2), (W / 2 + t / 2, D / 2 + t / 2), 0.0, True),      # south, door
            ((-W / 2 - t / 2, -D / 2), (-W / 2 - t / 2, D / 2), 90.0, False),                   # west
            ((W / 2 + t / 2, -D / 2), (W / 2 + t / 2, D / 2), 90.0, False)]                     # east
    for (ax, az), (bx, bz), yaw, door in runs:
        L = math.hypot(bx - ax, bz - az)
        n = max(1, int(round(L / 2.3)))
        for k in range(n):
            u = (k + 0.5) / n
            if door and abs(u - 0.5) < 0.5 / n:
                continue
            x, z = cx + ax + (bx - ax) * u, cz + az + (bz - az) * u
            # A ruin: each piece fallen to a different height (sunk 0.5 to 1.3 m), one gone altogether.
            if rng.uniform() < 0.07:
                continue
            S.add(walls[rng.integers(len(walls))], x, z, yaw + rng.uniform(-3, 3), "shieling",
                  sink=float(rng.uniform(0.5, 1.3)), force=True)
    S.scatter(["landscape.rock.gritstone_%02d" % k for k in range(12)] + ["landscape.rock.boulder_1", "landscape.rock.boulder_2"],
              cx, cz, 9, 12, "shieling", avoid_r=5.5)


def fords(S, feats):
    """The stream gravel (torque-shed-ue, 1.7 x 0.55 m patches) across each ford's bed."""
    n = 0
    for fd in feats["fords"]:
        d = np.array([-math.sin(fd["yaw"]), -math.cos(fd["yaw"])])     # along the track
        w = fd.get("width", 7.0)                                         # the track's width and a margin
        for k in range(int(w / 0.9)):
            for j in (-2, -1, 0, 1, 2):
                o = (k + 0.5) * 0.9 - w / 2
                p = np.array([fd["x"], fd["z"]]) + np.array([-d[1], d[0]]) * o + d * j * 1.2 + S.rng.uniform(-0.3, 0.3, 2)
                S.out.append({"id": "SM_GravelWash_%d_Stone" % S.rng.integers(3), "set": "TorqueShed/Ford",
                              "x": round(float(p[0]), 3), "z": round(float(p[1]), 3), "y": round(S.ground(*p) - 0.01, 3),
                              "yaw": round(float(S.rng.uniform(0, 360)), 1), "physics": "static", "mass_kg": 0, "site": "ford"})
                n += 1
    print("  fords: %d gravel patches" % n)


def main():
    data = os.path.join(REPO, "Data", "Maps", "Estate")
    meta, H, K, _ = load_field(data)
    feats = json.load(open(os.path.join(data, "features.json")))
    props = json.load(open(os.path.join(REPO, "Data", "Env", "FredDibnah", "env_props.json")))["props"]
    S = Site(meta, H, props, np.random.default_rng(1891))
    yard(S, feats, None)
    print("  yard: %d" % sum(1 for o in S.out if o["site"] == "yard"))
    quarry(S, feats, meta, H)
    shieling(S, feats)
    fords(S, feats)
    by = {}
    for o in S.out:
        by[o["site"]] = by.get(o["site"], 0) + 1
    json.dump({"about": "The sites' models, made by Tools/map/make_sites.py; placed by Tools/map/ue_estate_sites.py. Sim metres (x east, z south, y OD); yaw in Unreal's sense (degrees, east towards south).",
               "items": S.out}, open(os.path.join(data, "sites.json"), "w"), indent=0, separators=(",", ":"))
    json.dump({"about": "Solid parts of the sites as circles [x, z, r] (sim metres) for the truck sim (FEstateGround). Made by Tools/map/make_sites.py.",
               "obstacles": S.obst}, open(os.path.join(data, "obstacles_sites.json"), "w"), separators=(",", ":"))
    print("sites: %s; %d obstacle circles" % (", ".join("%s %d" % kv for kv in sorted(by.items())), len(S.obst)))


if __name__ == "__main__":
    main()

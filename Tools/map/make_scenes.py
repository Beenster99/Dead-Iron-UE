#!/usr/bin/env python3
"""The estate's story scenes and landmarks (environment plan E6, Docs/EstateScenes.md): the things people
left on a 1970s Highland estate, placed by rules from the map's own ground, ground types and ways, and
written as Data/Maps/<map>/Scenes/barriers.json (ADIBarriers' format: Tools/map/make_barriers.py's
docstring), drawn by a second ADIBarriers (BarriersDir "Scenes": Tools/map/ue_foliage.py place_scenes).
The same rules run in the map baker (bake.py, after the rocks and walls), so every baked map gets its own.

    python3 -I Tools/map/make_scenes.py                    (the estate)
    python3 -I Tools/map/make_scenes.py --pack <a baked map's pack folder>

What goes where (all of it off the ways, the yard, the sites, bridges, burn beds, trails, the sea, the
trees, rocks, dead wood, walls and fences, and each other):
  culverts       both ends of every culvert pipe the ground builder put under a track (features.json
                 "culverts"): a pipe end in a dry stone headwall, at the toe of the track's embankment.
  power line     telegraph poles every POLE_M from the nearest public road to the yard, cross-country
                 as the Hydro Board ran them, with their four wires span to span.
  fanks          sheep fanks (dry stone pens of the walls' own pieces, with a trough and a stack of
                 hurdles) on gentle in-bye pasture and tussock near a way.
  the hill       peat stacks on the bog's firm edge near a way (the cutting's banks); lines of grouse butts
                 along the contour on heather, a butt every BUTT_M.
  forestry       log stacks at the plantation's edge beside its roads, a few forestry huts where a road
                 meets the trees, fire beaters at the edge, oil drums by the huts and stacks.
  farm junk      a dead tractor, harrows, a trailer and coils of old wire on the pasture round the yard
                 and by the fanks.
  water          the yard's header tank on the hill above it; a ram pump on the nearest burn below.
  landmarks      a trig point on the highest top, standing stones on open knolls, a bothy by a remote burn,
                 a jetty where a way reaches the shore.

Solid pieces (buildings, wrecks, stacks, butts, stones, the fank walls) are circles for the truck sim
(obstacles_scenes.json, read by FEstateGround with every obstacles_*.json) and BlockAll for people; small
ones (troughs, hurdles, beaters, drums, coils) are Pawn only: a truck pushes through them. ALWAYS A WAY
THROUGH: nothing here stands on a way, and each scene is small (under 20 m), so the hill stays open.

Models: Data/Env/Scenes/<id>.glb (Tools/env/scenes/scene_models.py, Blender, from the surface library's
real tileable maps: Data/Env/Scenes/materials.json) and the environment set's dry stone walls.
"""
import argparse
import json
import math
import os
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import foliage_land as FL   # noqa: E402
import ground_types as GT   # noqa: E402
import make_rocks as MR     # noqa: E402

REPO = FL.REPO
SCENES = os.path.join(REPO, "Data", "Env", "Scenes")
OUT = os.path.join(FL.ESTATE, "Scenes")

POLE_M = 65.0        # m between telegraph poles
POLE_OFF = 5.0       # m: the most a pole moves off its line to find clear ground
BUTT_M = 40.0        # m between grouse butts in a line
PUBLIC = ("secondary", "tertiary", "unclassified", "primary", "trunk", "road", "residential")
DYKES = ["SM_boundary_dry_stone_wall_%s" % c for c in "abcdefgh"]
DYKE_LEN = 2.35

# id: (kind, collision, draw metres, solid footprint (length, width) or None, category)
MODELS = {
    "culvert": ("culvert", "pawn", 800, None),
    "pole": ("pole", "all", 3000, (0.4, 0.4)),
    "pole_wire": ("wire", "none", 1500, None),
    "trough": ("trough", "pawn", 800, None),
    "hurdles": ("hurdles", "pawn", 600, None),
    "peat_stack": ("peat", "pawn", 1000, None),
    "grouse_butt": ("butt", "all", 1500, (3.0, 2.6)),
    "timber_stack": ("stack", "all", 2000, (4.2, 2.2)),
    "forestry_hut": ("hut", "all", 2500, (3.4, 3.2)),
    "fire_beaters": ("beaters", "pawn", 500, None),
    "drums": ("drums", "pawn", 800, None),
    "tractor_wreck": ("tractor", "all", 2000, (3.0, 1.9)),
    "harrow": ("harrow", "pawn", 800, None),
    "trailer_wreck": ("trailer", "all", 1500, (4.7, 2.1)),
    "wire_coils": ("coils", "pawn", 500, None),
    "water_tank": ("tank", "all", 2000, (1.8, 1.7)),
    "ram_pump": ("pump", "pawn", 800, None),
    "trig_point": ("trig", "all", 3000, (1.0, 1.0)),
    "standing_stone": ("stone", "all", 4000, (1.5, 1.5)),
    "bothy": ("bothy", "all", 4000, (6.3, 4.9)),
    "jetty": ("jetty", "pawn", 3000, None),
}


def glb_models(walls):
    """The models list: ours (Data/Env/Scenes/models.json, their sizes) then the walls' dyke pieces (barriers.json's)."""
    have = json.load(open(os.path.join(SCENES, "models.json")))["models"]
    out = []
    for mid, (kind, coll, draw, _) in MODELS.items():
        m = have[mid]
        out.append({"name": "SM_Scene_" + mid, "kind": kind, "collision": coll, "draw": draw, "category": "Scenes",
                    "mesh": "/Game/Env/Scenes/SM_Scene_" + mid, "file": "Data/Env/Scenes/%s.glb" % mid,
                    "length": m["length"], "height": m["height"], "width": m["width"], "low": m["low"]})
    for w in walls:
        if w["name"] in DYKES:
            out.append(dict(w, draw=2500))
    return out


class Scenes:
    def __init__(s, est, Ty, rng, models):
        s.est, s.Ty, s.rng = est, Ty, rng
        s.models = models
        s.index = {m["name"]: k for k, m in enumerate(models)}
        s.items, s.obst, s.counts = [], [], {}
        S, _, _ = est.slope()
        s.slope = S
        s.occ = s.occupied()

    # --- Where nothing more may stand ----------------------------------------------------------------
    def occupied(s):
        est = s.est
        occ = MR.blocked(est)
        if s.Ty is not None:
            occ |= FL.dilate(np.isin(s.Ty, (GT.PATH, GT.ROCKY_PATH, GT.WATER)), 1)
        occ |= np.isin(est.K, (FL.SHORE, FL.SEABED))
        marks = np.zeros_like(occ)

        def mark(X, Z):
            if len(X):
                j, i = est.point(X, Z)
                marks[j, i] = True
        for sub in ("Trees", "Rocks", "DeadWood"):
            r = MR.read_chunks(os.path.join(est.folder, sub), est)
            if r is not None:
                mark(r[0], r[2])
        bp = os.path.join(est.folder, "Barriers", "barriers.json")
        if os.path.exists(bp):
            it = np.array([b[1:4] for b in json.load(open(bp))["items"]], np.float64).reshape(-1, 3)
            mark(it[:, 0], it[:, 2])
        return occ | FL.dilate(marks, 1)

    def clear(s, x, z, L, W, yaw, steep=0.25, pad=1.0):
        """Whether the (L x W) footprint round (x, z), its length along yaw (degrees), is free and gentle."""
        est = s.est
        c, n = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        us = np.linspace(-L / 2 - pad, L / 2 + pad, max(2, int(L / 1.5) + 2))
        vs = np.linspace(-W / 2 - pad, W / 2 + pad, max(2, int(W / 1.5) + 2))
        U, V = np.meshgrid(us, vs)
        X, Z = x + U * c - V * n, z + U * n + V * c
        if X.min() < est.x0 + 50 or Z.min() < est.z0 + 50 or X.max() > est.x0 + est.cell * est.nx - 50 \
                or Z.max() > est.z0 + est.cell * est.nz - 50:
            return False
        j, i = est.point(X, Z)
        if s.occ[j, i].any() or s.slope[j, i].max() > steep:
            return False
        return bool(MR.keep_clear(est, np.array([x]), np.array([z]), pad=max(L, W) / 2).all())

    def take(s, x, z, L, W, yaw, pad=1.5):
        est = s.est
        c, n = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        us = np.arange(-L / 2 - pad, L / 2 + pad + 0.01, 1.0)
        vs = np.arange(-W / 2 - pad, W / 2 + pad + 0.01, 1.0)
        U, V = np.meshgrid(us, vs)
        j, i = est.point(x + U * c - V * n, z + U * n + V * c)
        s.occ[j, i] = True

    def foot(s, x, z, L, W, yaw):
        """The lowest ground under a footprint (its foot is set there: never a floating corner)."""
        c, n = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        pts = [(u, v) for u in (-L / 2, 0, L / 2) for v in (-W / 2, 0, W / 2)]
        return float(min(s.est.height(x + u * c - v * n, z + u * n + v * c) for u, v in pts))

    # --- Putting things down -----------------------------------------------------------------------
    def add(s, mid, x, y, z, yaw, pitch=0.0, roll=0.0, sx=1.0, sw=1.0, sh=1.0, scene=None):
        name = mid if mid.startswith("SM_") else "SM_Scene_" + mid
        s.items.append([s.index[name], round(float(x), 3), round(float(y), 3), round(float(z), 3), round(float(yaw), 2),
                        round(float(pitch), 2), round(float(roll), 2), round(float(sx), 3), round(float(sw), 3), round(float(sh), 3)])
        key = scene or mid
        s.counts[key] = s.counts.get(key, 0) + 1
        fp = MODELS.get(mid, (None, None, None, None))[3]
        if fp:
            s.circles(x, z, fp[0] * sx, fp[1] * sw, yaw)

    def circles(s, x, z, L, W, yaw):
        """A solid footprint as circles along its length for the truck sim."""
        r = min(L, W) / 2
        c, n = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        if L < W:
            c, n = -n, c
            L, W = W, L
        k = max(1, int(math.ceil((L - 2 * r) / max(0.3, r))) + 1)
        for t in np.linspace(-(L / 2 - r), L / 2 - r, k):
            s.obst.append([round(x + t * c, 2), round(z + t * n, 2), round(r, 2)])

    def place(s, mid, x, z, yaw, steep=0.25, pad=1.0, sink=0.03, scene=None):
        """One model on its own, if its footprint is clear. True if it went down."""
        m = s.models[s.index["SM_Scene_" + mid]]
        L, W = m["length"], m["width"]
        if not s.clear(x, z, L, W, yaw, steep, pad):
            return False
        s.add(mid, x, s.foot(x, z, L, W, yaw) - sink, z, yaw, 0.0, 0.0, 1, 1, 1, scene)
        s.take(x, z, L, W, yaw)
        return True

    def wall(s, pts, scene):
        """Dry stone lengths (the walls' own) along a polyline, each pitched to the ground, foot at the lowest."""
        rng = s.rng
        for a, b in zip(pts[:-1], pts[1:]):
            L = math.hypot(b[0] - a[0], b[1] - a[1])
            n = max(1, int(round(L / DYKE_LEN)))
            yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
            for k in range(n):
                t0, t1 = k / n, (k + 1) / n
                p0 = (a[0] + (b[0] - a[0]) * t0, a[1] + (b[1] - a[1]) * t0)
                p1 = (a[0] + (b[0] - a[0]) * t1, a[1] + (b[1] - a[1]) * t1)
                mx, mz = (p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2
                h0, h1 = float(s.est.height(*p0)), float(s.est.height(*p1))
                pitch = math.degrees(math.atan2(h1 - h0, L / n))
                y = s.foot(mx, mz, L / n, 0.8, yaw) - 0.05
                s.add(DYKES[int(rng.integers(0, len(DYKES)))], mx, y, mz, yaw + rng.uniform(-1.5, 1.5), pitch,
                      rng.uniform(-1, 1), 1.04 * (L / n) / DYKE_LEN, rng.uniform(0.95, 1.05), rng.uniform(0.9, 1.0), scene)
                for t in np.arange(0.25, L / n, 0.5):
                    s.obst.append([round(p0[0] + (p1[0] - p0[0]) * t / (L / n), 2), round(p0[1] + (p1[1] - p0[1]) * t / (L / n), 2), 0.45])

    # --- Grids the rules read ----------------------------------------------------------------------
    def pick(s, mask, n, apart, tries=4000):
        """Up to n grid points of mask, at least `apart` m from each other, in a random order: [(x, z)]."""
        J, I = np.nonzero(mask)
        if not len(J):
            return []
        order = s.rng.permutation(len(J))[:tries]
        out = []
        for k in order:
            x, z = s.est.x0 + I[k] * s.est.cell, s.est.z0 + J[k] * s.est.cell
            if all(math.hypot(x - a, z - b) >= apart for a, b in out):
                out.append((x, z))
                if len(out) >= n:
                    break
        return out

    def ways_mask(s, kinds=None):
        est = s.est
        if kinds is None:
            if getattr(s, "_ways", None) is None:
                s._ways = np.isin(est.K, (FL.TRACK, FL.ROAD))
            return s._ways
        lines = [np.array(w["line"], np.float64) for w in est.features.get("ways", []) if w["kind"] in kinds and len(w["line"]) > 1]
        return FL.rasterise_lines(est, lines) if lines else np.zeros(est.K.shape, bool)

    def toward(s, x, z, mask, reach=60):
        """The direction (unit x, z) from (x, z) to the nearest point of mask within reach m, or None."""
        est = s.est
        j, i = est.point(x, z)
        r = int(reach / est.cell)
        j0, j1, i0, i1 = max(0, j - r), min(est.nz, j + r + 1), max(0, i - r), min(est.nx, i + r + 1)
        J, I = np.nonzero(mask[j0:j1, i0:i1])
        if not len(J):
            return None
        d = np.hypot(J + j0 - j, I + i0 - i)
        k = int(np.argmin(d))
        dx, dz = (I[k] + i0 - i) * est.cell, (J[k] + j0 - j) * est.cell
        L = math.hypot(dx, dz)
        return (dx / L, dz / L) if L > 0 else None


def yaw_facing(fx, fz):
    """The yaw (degrees) that turns a model's front (+z of its glb) toward (fx, fz)."""
    return math.degrees(math.atan2(-fx, fz))


def yaw_along(dx, dz):
    return math.degrees(math.atan2(dz, dx))


# ---- The rules ---------------------------------------------------------------------------------------

def culverts(s):
    for c in s.est.features.get("culverts", []):
        if "x" not in c:
            continue
        fx, fz = -math.sin(c["yaw"]), -math.cos(c["yaw"])     # the way's direction
        ax, az = -fz, fx                                        # across it: the burn's
        half = c.get("length", 10.0) / 2
        sc = max(0.6, min(1.2, c.get("diameter", 0.6) / 1.0 + 0.15))
        for side in (-1, 1):
            x, z = c["x"] + ax * half * side, c["z"] + az * half * side
            # (Its pipe runs back under the track (-x), its face out along the burn: yaw of +x outward.)
            yaw = yaw_along(ax * side, az * side)
            y = min(c.get("bed", float(s.est.height(x, z))), float(s.est.height(x, z))) - 0.05
            s.add("culvert", x, y, z, yaw, 0, 0, sc, sc, sc, "culvert ends")


def power_line(s):
    """Poles along the public road that serves the yard, from the yard out to the main road (the end nearer one,
    else the longer way), POLE_M apart and 8 m off its side as the Hydro Board ran them, their wires span to span."""
    est = s.est
    yard = est.features.get("sites", {}).get("yard")
    if not yard:
        return
    ways = [w for w in est.features.get("ways", []) if w["kind"] in PUBLIC and len(w["line"]) > 3]
    best = None
    for w in ways:
        L = np.array(w["line"], np.float64)
        d = np.hypot(L[:, 0] - yard["x"], L[:, 1] - yard["z"])
        k = int(np.argmin(d))
        if d[k] < 150 and (best is None or d[k] < best[0]):
            best = (float(d[k]), L, k, w)
    if best is None:
        return
    _, L, k0, w = best
    mains = [np.array(m["line"], np.float64) for m in ways if m is not w and m["kind"] in ("secondary", "tertiary", "primary", "trunk")]

    def to_main(p):
        return min((float(np.hypot(m[:, 0] - p[0], m[:, 1] - p[1]).min()) for m in mains), default=1e9)
    ends = [(to_main(L[0]), -1, k0), (to_main(L[-1]), 1, len(L) - 1 - k0)]
    ends.sort(key=lambda e: (e[0], -e[2]))
    step = ends[0][1] if ends[0][0] < 1e8 else max(ends, key=lambda e: e[2])[1]
    path = L[k0::step] if step > 0 else L[k0::-1]
    seg = np.hypot(*np.diff(path, axis=0).T)
    along = np.concatenate([[0.0], np.cumsum(seg)])
    poles = []
    start = yard.get("radius", 30) + 10
    for t in np.arange(start, along[-1], POLE_M):
        q = int(np.clip(np.searchsorted(along, t), 1, len(path) - 1))
        u = (t - along[q - 1]) / max(1e-6, seg[q - 1])
        px, pz = path[q - 1] + (path[q] - path[q - 1]) * u
        dx, dz = (path[q] - path[q - 1]) / max(1e-6, seg[q - 1])
        for off in (8.0, 10.0, 6.5, 12.0, 14.0):
            x, z = px - dz * off, pz + dx * off
            if s.clear(x, z, 0.6, 0.6, 0.0, steep=0.8, pad=0.5):
                poles.append((x, z))
                break
    for k, (x, z) in enumerate(poles):
        a = poles[max(0, k - 1)]
        b = poles[min(len(poles) - 1, k + 1)]
        yaw = yaw_along(b[0] - a[0], b[1] - a[1])
        y = float(est.height(x, z)) - 1.4               # (a pole stands 1.4 m in the ground: 6.6 m showing)
        s.add("pole", x, y, z, yaw + s.rng.uniform(-3, 3), s.rng.uniform(-0.3, 0.3), s.rng.uniform(-0.3, 0.3), 1, 1, 1, "telegraph poles")
        s.take(x, z, 0.6, 0.6, 0.0, pad=1.0)
        poles[k] = (x, z, y, yaw)
    for p, q in zip(poles[:-1], poles[1:]):
        dx, dz = q[0] - p[0], q[1] - p[1]
        if math.hypot(dx, dz) > 2.2 * POLE_M:
            continue
        c, sn = math.cos(math.radians(p[3] + 90)), math.sin(math.radians(p[3] + 90))
        c2, sn2 = math.cos(math.radians(q[3] + 90)), math.sin(math.radians(q[3] + 90))
        for off in (-0.65, -0.25, 0.25, 0.65):
            a = (p[0] + c * off, p[2] + 7.76, p[1] + sn * off)
            b = (q[0] + c2 * off, q[2] + 7.76, q[1] + sn2 * off)
            L = math.dist(a, b)
            mid = [(u + v) / 2 for u, v in zip(a, b)]
            pitch = math.degrees(math.atan2(b[1] - a[1], math.hypot(b[0] - a[0], b[2] - a[2])))
            s.add("pole_wire", mid[0], mid[1], mid[2], yaw_along(b[0] - a[0], b[2] - a[2]), pitch, 0, L, 1, 1, "wires")


def fanks(s, n=8):
    est, Ty = s.est, s.Ty
    if Ty is None:
        return
    way_d = FL.distance(s.ways_mask(), 100)
    ok = np.isin(Ty, (GT.PASTURE, GT.TUSSOCK)) & (way_d >= 30) & (way_d <= 160) & (s.slope < 0.12) & ~s.occ
    yard = est.features.get("sites", {}).get("yard", {"x": 0, "z": 0})
    done = 0
    for x, z in s.pick(ok, 400, 600):
        if done >= n:
            break
        if math.hypot(x - yard["x"], z - yard["z"]) < 250:
            continue
        f = s.toward(x, z, s.ways_mask(), 170)
        if f is None:
            continue
        yaw = yaw_along(-f[1], f[0])          # its long side along the way, its gate toward it
        Lx, Wz = 14.0, 9.4
        if not s.clear(x, z, Lx + 6, Wz + 6, yaw, steep=0.14, pad=1.0):
            continue
        c, sn = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

        def P(u, v):
            return (x + u * c - v * sn, z + u * sn + v * c)
        # The pen: a gap of 3 m (hurdled) on the side toward the way (the -v side faces it: its v axis is -f).
        g = 1 if (-sn * f[0] + c * f[1]) > 0 else -1
        hl, hw = Lx / 2, Wz / 2
        s.wall([P(-1.5, g * hw), P(-hl, g * hw), P(-hl, -g * hw), P(hl, -g * hw), P(hl, g * hw), P(1.5, g * hw)], "fanks")
        s.wall([P(2.0, -g * hw), P(2.0, g * hw * 0.2)], "fanks")      # the shedding pen's inner wall
        s.add("hurdles", *(lambda p: (p[0], s.foot(p[0], p[1], 1.8, 0.6, yaw), p[1]))(P(0.0, g * (hw + 0.6))), yaw + 4, 0, 0, 1, 1, 1, "fanks")
        tx, tz = P(-hl + 2.5, -g * (hw - 1.0))
        s.add("trough", tx, s.foot(tx, tz, 2.4, 0.6, yaw) - 0.03, tz, yaw, 0, 0, 1, 1, 1, "fanks")
        hx, hz = P(hl + 1.6, 0.0)
        s.add("hurdles", hx, s.foot(hx, hz, 1.8, 0.6, yaw + 90), hz, yaw + 90 + s.rng.uniform(-8, 8), 0, 0, 1, 1, 1, "fanks")
        s.take(x, z, Lx + 6, Wz + 6, yaw)
        s.counts["fank"] = s.counts.get("fank", 0) + 1
        s.fank_spots.append((x, z))
        done += 1


def peat(s, n=16):
    Ty = s.Ty
    if Ty is None:
        return
    bog = Ty == GT.BOG
    edge = FL.dilate(bog, 2) & ~bog      # (the firm ground at the bog's edge, where the banks were cut)
    way_d = FL.distance(s.ways_mask(), 150)
    ok = edge & (way_d > 15) & (way_d < 300) & (s.slope < 0.12) & ~s.occ
    for x, z in s.pick(ok, 4 * n, 250):
        if s.counts.get("peat banks", 0) >= n:
            break
        f = s.toward(x, z, bog, 20)
        yaw = yaw_facing(*f) if f else s.rng.uniform(0, 360)
        k = 0
        for q in range(int(s.rng.integers(2, 5))):
            px, pz = x + s.rng.uniform(-6, 6), z + s.rng.uniform(-6, 6)
            k += s.place("peat_stack", px, pz, yaw + s.rng.uniform(-25, 25), steep=0.15, pad=0.3, sink=0.06, scene="peat stacks")
        if k:
            s.counts["peat banks"] = s.counts.get("peat banks", 0) + 1


def butts(s, lines=4):
    est, Ty = s.est, s.Ty
    if Ty is None:
        return
    _, gx, gz = est.slope()
    way_d = FL.distance(s.ways_mask(), 200)
    ok = (Ty == GT.HEATHER) & (way_d > 60) & (way_d < 400) & (s.slope > 0.04) & (s.slope < 0.3) & ~s.occ
    for x, z in s.pick(ok, 60, 1200):
        if s.counts.get("grouse butt lines", 0) >= lines:
            break
        j, i = est.point(x, z)
        g = math.hypot(gx[j, i], gz[j, i])
        if g < 1e-3:
            continue
        cx, cz = -gz[j, i] / g, gx[j, i] / g             # along the contour
        up = (-gx[j, i] / g, -gz[j, i] / g)                # uphill: the butts face downhill, the birds driven up to them
        want = int(s.rng.integers(5, 9))
        got = 0
        px, pz = x, z
        for k in range(want):
            if s.place("grouse_butt", px, pz, yaw_facing(-up[0], -up[1]) + s.rng.uniform(-10, 10), steep=0.32, pad=1.5,
                       sink=0.08, scene="grouse butts"):
                got += 1
            px, pz = px + cx * BUTT_M, pz + cz * BUTT_M
            # (Follow the contour: step back onto the line's height.)
            jj, ii = est.point(px, pz)
            g2 = math.hypot(gx[jj, ii], gz[jj, ii]) or 1.0
            dh = float(est.height(px, pz)) - float(est.height(x, z))
            px, pz = px + gx[jj, ii] / g2 * (-dh / max(0.05, g2)) * 0.5, pz + gz[jj, ii] / g2 * (-dh / max(0.05, g2)) * 0.5
        if got >= 3:
            s.counts["grouse butt lines"] = s.counts.get("grouse butt lines", 0) + 1


def forestry(s):
    Ty = s.Ty
    if Ty is None:
        return
    trees = np.isin(Ty, (GT.PLANTATION, GT.CLEARFELL, GT.RIDE))
    way = s.ways_mask()
    way_d = FL.distance(way, 8)
    tree_d = FL.distance(trees, 10)
    verge = (way_d >= 4) & (way_d <= 14) & (tree_d <= 12) & (s.slope < 0.2) & ~s.occ
    stacks = []
    for x, z in s.pick(verge, 2000, 250, tries=40000):
        if len(stacks) >= 28:
            break
        f = s.toward(x, z, way, 20)
        if f is None:
            continue
        yaw = yaw_along(-f[1], f[0])                   # the logs lie along the road, their ends to the lorry
        if s.place("timber_stack", x, z, yaw + s.rng.uniform(-5, 5), steep=0.2, pad=0.5, sink=0.05, scene="log stacks"):
            stacks.append((x, z, yaw))
    huts = []
    for x, z in s.pick(verge & (tree_d <= 6), 2000, 800, tries=40000):
        if len(huts) >= 3:
            break
        f = s.toward(x, z, way, 20)
        if f and s.place("forestry_hut", x, z, yaw_facing(*f), steep=0.18, pad=1.0, sink=0.1, scene="forestry huts"):
            huts.append((x, z, f))
    for x, z, f in huts:
        for k in range(2):
            px, pz = x - f[1] * (5.0 + 2.5 * k) + s.rng.uniform(-1, 1), z + f[0] * (5.0 + 2.5 * k) + s.rng.uniform(-1, 1)
            s.place("drums", px, pz, s.rng.uniform(0, 360), steep=0.2, pad=0.3, scene="drums")
        s.place("fire_beaters", x + f[1] * 5.0, z - f[0] * 5.0, yaw_facing(*f), steep=0.25, pad=0.3, scene="fire beaters")
    for x, z, yaw in stacks[::4]:
        c, sn = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        s.place("drums", x + c * 5.5, z + sn * 5.5, s.rng.uniform(0, 360), steep=0.2, pad=0.3, scene="drums")
    edge = (tree_d > 0) & (tree_d <= 4) & (way_d > 12) & (way_d < 80) & ~s.occ
    for x, z in s.pick(edge, 30, 500):
        if s.counts.get("fire beaters", 0) >= 10:
            break
        f = s.toward(x, z, trees, 10)
        s.place("fire_beaters", x, z, yaw_facing(-f[0], -f[1]) if f else 0.0, steep=0.25, pad=0.3, scene="fire beaters")


def farm_junk(s):
    est, Ty = s.est, s.Ty
    if Ty is None:
        return
    yard = est.features.get("sites", {}).get("yard", {"x": 0, "z": 0})
    xs, zs = np.meshgrid(est.xs(), est.zs())
    near_yard = np.hypot(xs - yard["x"], zs - yard["z"])
    way_d = FL.distance(s.ways_mask(), 60)
    ok = np.isin(Ty, (GT.PASTURE, GT.TUSSOCK, GT.BRACKEN)) & (way_d > 15) & (way_d < 120) & ~s.occ
    ring = ok & (near_yard > 150) & (near_yard < 1500)
    for mid, n, apart in (("tractor_wreck", 3, 600), ("harrow", 4, 400), ("trailer_wreck", 3, 500), ("wire_coils", 6, 300)):
        got = 0
        for x, z in s.pick(ring, 5 * n, apart):
            if got >= n:
                break
            got += s.place(mid, x, z, s.rng.uniform(0, 360), steep=0.18, pad=1.0, sink=0.08 if "wreck" in mid else 0.03, scene="farm junk")
    for x, z in s.fank_spots[:4]:
        for k in range(8):
            a = s.rng.uniform(0, 2 * math.pi)
            if s.place("wire_coils", x + math.cos(a) * 12, z + math.sin(a) * 12, s.rng.uniform(0, 360), steep=0.2, pad=0.3, scene="farm junk"):
                break


def water(s):
    est = s.est
    yard = est.features.get("sites", {}).get("yard")
    if not yard:
        return
    xs, zs = np.meshgrid(est.xs(), est.zs())
    d = np.hypot(xs - yard["x"], zs - yard["z"])
    ok = (d > 60) & (d < 260) & (est.H > yard["y"] + 10) & (s.slope < 0.3) & ~s.occ
    for x, z in s.pick(ok, 30, 1):
        if s.place("water_tank", x, z, yaw_facing(yard["x"] - x, yard["z"] - z), steep=0.35, pad=1.0, sink=0.1, scene="water"):
            break
    bed = est.K == FL.BED
    bank = FL.dilate(bed, 2) & ~FL.dilate(bed, 0) & (d < 700) & (d > 80) & (est.H < yard["y"] + 25) & ~s.occ
    for x, z in s.pick(bank, 40, 1):
        f = s.toward(x, z, bed, 10)
        if f and s.place("ram_pump", x, z, yaw_along(-f[1], f[0]), steep=0.3, pad=0.3, sink=0.05, scene="water"):
            break


def landmarks(s):
    est, Ty = s.est, s.Ty
    yard = est.features.get("sites", {}).get("yard", {"x": 0, "z": 0, "y": 0})
    # The trig point: the highest top (off crag), a little below if the very top is taken.
    H = np.where(s.occ, -1e9, est.H)
    if Ty is not None:
        H = np.where(Ty == GT.CRAG, -1e9, H)
    margin = int(200 / est.cell)
    H[:margin] = H[-margin:] = -1e9
    H[:, :margin] = H[:, -margin:] = -1e9
    for k in np.argsort(H, axis=None)[::-1][:50]:
        j, i = np.unravel_index(k, H.shape)
        if s.place("trig_point", est.x0 + i * est.cell, est.z0 + j * est.cell, 0.0, steep=0.6, pad=0.5, sink=0.05, scene="trig point"):
            break
    # Standing stones: open knolls (the highest point 60 m round), far from the yard and each other.
    if Ty is not None:
        r = int(30 / est.cell)
        top = est.H >= np.maximum(FL.box_mean(est.H, r) + 4.0, 0)
        xs, zs = np.meshgrid(est.xs(), est.zs())
        d = np.hypot(xs - yard["x"], zs - yard["z"])
        ok = top & np.isin(Ty, (GT.PASTURE, GT.TUSSOCK, GT.HEATHER)) & (s.slope < 0.2) & (d > 400) & ~s.occ
        got = 0
        for x, z in s.pick(ok, 12, 1500):
            if got >= 2:
                break
            got += s.place("standing_stone", x, z, s.rng.uniform(0, 360), steep=0.25, pad=0.5, sink=0.2, scene="standing stones")
        # The bothy: by a burn, far out on the hill, near a way or a trail so it can be found.
        bed = est.K == FL.BED
        bd = FL.distance(bed, 20)
        trail = np.isin(Ty, (GT.PATH, GT.ROCKY_PATH)) | s.ways_mask()
        td = FL.distance(trail, 100)
        ok = (bd >= 15) & (bd <= 40) & (td < 200) & (d > 1500) & np.isin(Ty, (GT.PASTURE, GT.TUSSOCK, GT.HEATHER, GT.BRACKEN)) & ~s.occ
        for x, z in s.pick(ok, 40, 1):
            f = s.toward(x, z, bed, 45)
            if f and s.place("bothy", x, z, yaw_facing(*f), steep=0.1, pad=2.0, sink=0.15, scene="bothy"):
                break
    # The jetty: where a way comes within 40 m of the sea, its deck out over the water.
    sea = (est.K == FL.SEABED) & (est.H < est.sea - 0.3)    # (the sea itself, not a pool on the beach)
    if sea.any():
        way_d = FL.distance(s.ways_mask(), 250)
        shore = FL.dilate(sea, 2) & ~sea & (way_d < 500)   # (a boat jetty: a walk from the road at most)
        for x, z in s.pick(shore, 3000, 1, tries=20000):
            if abs(float(est.height(x, z)) - est.sea) > 1.5:
                continue
            # (Out over a shelving shore: every 3 m to its end over the sea bed, and no deeper than its piles reach,
            # 4.5 m below the deck's foot. The direction found by turning round: the nearest water may be a cove's side.)
            best = None
            for ang in range(0, 360, 10):
                f = (math.cos(math.radians(ang)), math.sin(math.radians(ang)))
                ex, ez = x + f[0] * 12, z + f[1] * 12
                if not (est.x0 + 60 < min(x, ex) and max(x, ex) < est.x0 + est.cell * est.nx - 60 and
                        est.z0 + 60 < min(z, ez) and max(z, ez) < est.z0 + est.cell * est.nz - 60):
                    continue
                hs = [float(est.height(x + f[0] * t, z + f[1] * t)) for t in (3.0, 6.0, 9.0, 12.0)]
                wet = all(bool(sea[est.point(x + f[0] * t, z + f[1] * t)]) for t in (3.0, 6.0, 9.0, 12.0))
                if wet and min(hs) > est.sea - 3.8 and (best is None or hs[-1] < best[0]):
                    best = (hs[-1], f)
            if best:
                f = best[1]
                y = max(float(est.height(x, z)), est.sea + 0.6)
                s.add("jetty", x, y, z, yaw_along(*f), 0, 0, 1, 1, 1, "jetty")
                s.take(x + f[0] * 6, z + f[1] * 6, 12, 2.5, yaw_along(*f))
                break


def preview(path, s):
    est = s.est
    from PIL import Image, ImageDraw
    pal = np.array([t[2] for t in GT.TYPES], np.uint8)
    img = pal[np.minimum(s.Ty, len(GT.TYPES) - 1)] if s.Ty is not None else np.full(est.K.shape + (3,), 120, np.uint8)
    im = Image.fromarray(img).resize((est.nx // 2, est.nz // 2))
    dr = ImageDraw.Draw(im)
    col = {"culvert": (255, 255, 255), "pole": (255, 230, 0), "SM_": (90, 60, 40), "bothy": (255, 0, 0), "jetty": (255, 0, 0),
           "standing_stone": (255, 0, 255), "trig_point": (255, 0, 255)}
    for it in s.items:
        nm = s.models[it[0]]["name"].replace("SM_Scene_", "")
        if nm == "pole_wire":
            continue
        c = next((v for k, v in col.items() if nm.startswith(k)), (0, 0, 0))
        px, pz = (it[1] - est.x0) / est.cell / 2, (it[3] - est.z0) / est.cell / 2
        r = 4 if nm in ("bothy", "jetty", "standing_stone", "trig_point") else 1
        dr.ellipse((px - r, pz - r, px + r, pz + r), fill=c)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.save(path)


def check():
    """CI: every model the rules place has its glb and size (Data/Env/Scenes/models.json), every material slot in
    those glbs is a key of materials.json, and each key says where its maps come from."""
    import struct
    bad = []
    have = json.load(open(os.path.join(SCENES, "models.json")))["models"]
    mats = json.load(open(os.path.join(SCENES, "materials.json")))["materials"]
    lib = json.load(open(os.path.join(REPO, "Data", "Surfaces", "library.json")))["sets"]
    for key, m in mats.items():
        if not (m.get("fd") or m.get("surface") in lib):
            bad.append("material %s: neither an fd slot nor a surface library set" % key)
    for mid in MODELS:
        path = os.path.join(SCENES, mid + ".glb")
        if mid not in have or not os.path.exists(path):
            bad.append("%s: no glb or no models.json entry (Tools/env/scenes/scene_models.py)" % mid)
            continue
        raw = open(path, "rb").read()
        n = struct.unpack("<I", raw[12:16])[0]
        doc = json.loads(raw[20:20 + n])
        for m in doc.get("materials", []):
            if m.get("name") not in mats:
                bad.append("%s: material slot %r is not in materials.json" % (mid, m.get("name")))
    for b in bad:
        print("FAIL " + b)
    print("scenes check: %d models, %d materials, %s" % (len(MODELS), len(mats), "FAIL" if bad else "PASS"))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="CI: the models and their materials are all there")
    ap.add_argument("--pack", help="a baked map's pack folder")
    ap.add_argument("--seed", type=int, default=0, help="0: the map's own (map.json) or 23")
    ap.add_argument("--no-preview", action="store_true")
    args = ap.parse_args()
    if args.check:
        sys.exit(check())
    t0 = time.time()
    est_dir, out, seed = FL.ESTATE, OUT, 23
    if args.pack:
        est_dir, out = args.pack, os.path.join(args.pack, "Scenes")
        seed = int(json.load(open(os.path.join(args.pack, "map.json"))).get("seed", 23))
    seed = args.seed or seed
    est = FL.Estate(est_dir)
    Ty = GT.read(est.folder)
    walls = json.load(open(os.path.join(FL.ESTATE, "Barriers", "barriers.json")))["models"]
    s = Scenes(est, Ty, np.random.default_rng(seed + 6000), glb_models(walls))
    s.fank_spots = []
    for rule in (culverts, power_line, fanks, peat, butts, forestry, farm_junk, water, landmarks):
        rule(s)
    os.makedirs(out, exist_ok=True)
    counts = dict(sorted(s.counts.items()), items=len(s.items), obstacles=len(s.obst))
    json.dump({"about": "The map's story scenes and landmarks (Tools/map/make_scenes.py, its docstring; Docs/EstateScenes.md), "
               "drawn by a second ADIBarriers (BarriersDir Scenes). items: [model, x, y, z, yaw, pitch, roll, sx, sw, sh] as "
               "Barriers/barriers.json: sim metres (x east, z south, y OD), degrees, scales in the model's glb frame.",
               "format": 1, "models": s.models, "items": s.items, "counts": counts},
              open(os.path.join(out, "barriers.json"), "w"), separators=(",", ":"))
    json.dump({"about": "The scenes' solid parts as circles [x, z, r] (sim metres) for the truck sim. Made by Tools/map/make_scenes.py.",
               "obstacles": s.obst}, open(os.path.join(est_dir, "obstacles_scenes.json"), "w"), separators=(",", ":"))
    print("scenes: %s; %.0f s" % (counts, time.time() - t0))
    if not args.no_preview:
        p = os.path.join(REPO, "build", "map", "preview", "scenes.png")
        preview(p, s)
        print("picture: %s" % p)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""The map's walls, fences, gates and ruins: dry-stone dykes, stock and deer fences, field gates where a
track goes through, and a few roofless ruins, written as Data/Maps/<map>/Barriers/barriers.json and drawn by
ADIBarriers (Source/DeadIron/Map/DIBarriers.h; placed by Tools/map/ue_foliage.py place_barriers, on the estate
and in the baked maps' level alike).

    python3 -I Tools/map/make_barriers.py [--osm build/map/osm/osm.json]                    (the estate)
    python3 -I Tools/map/make_barriers.py --pack <a baked map's pack> --osm <its osm.json> [--no-ruins]

Where they come from (16 Dec 2026, "Finish the estate environment"):
  OpenStreetMap   every barrier=wall (a dry-stone dyke), barrier=fence (a stock fence: timber posts and
                  line wires; deer fence where tagged fence_type=deer or height >= 1.6 m), barrier=hedge,
                  and barrier=gate nodes on them.
  the ground      what OpenStreetMap seldom maps on a Highland hill: the plantation's deer fence along every
                  edge of the forest class that meets open hill (its rides and inner compartments closed
                  over first, so only the outside is fenced), and the head dyke round the in-bye pasture
                  (the grass class where it meets moor or peat). Both skip where a mapped barrier already
                  runs within DEDUPE_M. Old: a share of each is tumbled (gaps, leaning posts, spans down).
  ruins           (the estate; baked maps have make_places.py's) a few of OpenStreetMap's buildings outside
                  any village, stood up as roofless ruins by make_places' Places.ruin, sparse as its places.

Every line breaks: where a way crosses (a gate for a fence or a dyke on a track, swung open along the line so
the way stays clear; a plain gap on a road), at a burn's bed (a water gap), on crags and ground steeper than
STEEP, over the sea or a loch, in a site's radius, the yard's way out, and at a bridge or ford. And a dyke has a
field gateway every GATEWAY_M or so on its gentlest ground (19 Dec), most with an open gate, some an old gap, so a
truck can always find a way across the in-bye.

How a line becomes pieces:
  dyke    the environment set's dry-stone lengths (boundary.dry_stone.wall_a-h, 2.35 m), laid end to end
          along the line, each pitched to the ground's fall along it (to PITCH_MOST), its foot at the lowest
          ground under it; an end piece where a run stops. Solid: the trucks meet it as circles every
          0.5 m (obstacles_barriers.json), and people walk into its own collision.
  fence   posts every POST_M (strainers, thicker and taller, at the ends and bends), and between each two a
          wire span (Data/Env/Barriers: a model 1 m long along +x, scaled to the gap, pitched from foot to
          foot): stock = five line wires, the top one barbed; deer = 1.9 m of hinge-joint netting under two
          wires. People walk into the posts; the trucks push through (no circles).
  hedge   the set's hedge, per metre.
  gate    the set's field gate on its hinge at the gap's side, open along the line.

barriers.json: {"models": [{name, mesh, kind, length, collision, draw}], "items": [[model, x, y, z, yaw,
pitch, roll, sx, sw, sh], ...], "lines": [...], "counts"}. x, z sim metres (x east, z south), y metres OD,
yaw degrees (Unreal's sense: east towards south) of the model's +x, pitch degrees (+x up), roll degrees,
scales along (sx), across (sw) and up (sh) in the model's own glb frame.
"""
import argparse
import json
import math
import os
import struct
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import foliage_land as FL   # noqa: E402

FD = os.path.join(REPO, "Data", "Env", "FredDibnah")
WIRES = os.path.join(REPO, "Data", "Env", "Barriers")

DEDUPE_M = 20.0     # an inferred line within this of a mapped barrier isn't drawn
MIN_RUN_M = 25.0    # shorter runs (after the breaks) are dropped
STEEP = 1.1         # rise over run past which a line stops (a crag)
PITCH_MOST = 22.0   # degrees a dyke length is pitched to the ground at most (steeper: it steps, sunk)
POST_M = {"stock": 3.2, "deer": 4.0}
GATE_M = 4.2        # the gap a gate fills (a 3.6 m field gate and its posts)
CLOSE_M = 40.0      # the forest's rides and inner gaps closed over before its edge is traced
TUMBLED = {"dyke": 0.18, "stock": 0.15, "deer": 0.4}   # share of each kind that's old and falling down
# (19 Dec, the person: "add some gaps and gateways in the walls as I noticed they're unbroken which make navigating
# the map tricky".) Along a dyke, a field gateway every GATEWAY_M or so (between GATEWAY_M * 0.7 and * 1.3), put on
# the gentlest ground near that spot so a truck can drive through it: most hold an open field gate, the rest are old
# gateways whose gate is long gone (a plain gap, a few stones tumbled at its sides).
GATEWAY_M = 220.0
GATEWAY_LOOK_M = 45.0   # how far either side of the spot the gentlest ground is looked for
GATEWAY_STEEP = 0.28    # rise over run past which no gateway goes (a truck wouldn't climb through it)
GATEWAY_GATE = 0.65     # share of the gateways with a gate in them
GATEWAY, OLD_GATEWAY = 6, 7   # their codes in runs' break list (after blockers' 0-5)

# The kit: every model a barrier can use, in this order (ADIBarriers' Models, entry for entry by name).
# name: (mesh file under Data/Env, kind, collision "all" | "pawn" | "none", draw metres).
KIT = [("SM_boundary_dry_stone_wall_%s" % c, "FredDibnah/Models/boundary/boundary.dry_stone.wall_%s.glb" % c, "dyke", "all", 4000)
       for c in "abcdefgh"]
KIT += [("SM_boundary_dry_stone_end_%s" % c, "FredDibnah/Models/boundary/boundary.dry_stone.end_%s.glb" % c, "dyke_end", "all", 4000)
        for c in "abcd"]
KIT += [("SM_boundary_post_timber_1200", "FredDibnah/Models/boundary/boundary.post.timber_1200.glb", "post", "pawn", 1200),
        ("SM_boundary_post_timber_1800", "FredDibnah/Models/boundary/boundary.post.timber_1800.glb", "strainer", "pawn", 1500),
        ("SM_DIFenceWire_Stock", "Barriers/SM_DIFenceWire_Stock.glb", "wire_stock", "none", 600),
        ("SM_DIFenceWire_Deer", "Barriers/SM_DIFenceWire_Deer.glb", "wire_deer", "none", 900),
        ("SM_boundary_gate_field", "FredDibnah/Models/boundary/boundary.gate.field.glb", "gate", "pawn", 1500),
        ("SM_landscape_hedge_h1800", "FredDibnah/Models/landscape/landscape.hedge.h1800.glb", "hedge", "pawn", 3000)]
# (18 Dec, motorbikes M5) Where the trails meet the walls and burns (Tools/map/make_trails.py, Docs/Trails.md): stiles
# and kissing gates on the footpaths, a bridle gate on the bridleways, footbridges, waymarker posts.
KIT += [("SM_boundary_gate_stile_%s" % c, "FredDibnah/Models/boundary/boundary.gate.stile_%s.glb" % c, "stile", "all", 1500)
        for c in "abc"]
KIT += [("SM_boundary_gate_kissing_a", "FredDibnah/Models/boundary/boundary.gate.kissing_a.glb", "kissing", "all", 1500),
        ("SM_boundary_gate_dales_field", "FredDibnah/Models/boundary/boundary.gate.dales_field.glb", "bridlegate", "pawn", 1500),
        ("SM_bridge_span_footbridge_20", "FredDibnah/Models/bridge/bridge.span.footbridge_20.glb", "footbridge", "all", 3000),
        ("Waymarker_post", "FredDibnah/Models/boundary/boundary.post.timber_1200.glb", "waymarker", "pawn", 1200)]
# The ruins' lengths: the same stone, their own entries (so a scanned ruin set can stand in for them alone).
KIT += [("Ruin_wall_%s" % c, "FredDibnah/Models/boundary/boundary.dry_stone.wall_%s.glb" % c, "ruin", "all", 4000)
        for c in "abcdefgh"]
KIT += [("SM_landscape_rock_gritstone_%02d" % k, "FredDibnah/Models/landscape/landscape.rock.gritstone_%02d.glb" % k, "rubble", "none", 1500)
        for k in range(12)]
NAMES = [k[0] for k in KIT]
INDEX = {n: i for i, n in enumerate(NAMES)}


def kit_models():
    """barriers.json "models": each kit entry with its glb's length (x), height (y), width (z) and foot."""
    out = []
    for name, rel, kind, coll, draw in KIT:
        p = os.path.join(REPO, "Data", "Env", rel)
        L = H = W = low = 0.0
        if os.path.exists(p):
            b = open(p, "rb").read()
            n = struct.unpack("<I", b[12:16])[0]
            j = json.loads(b[20:20 + n])
            acc = [a for a in j["accessors"] if "min" in a and len(a["min"]) == 3]
            lo = [min(a["min"][i] for a in acc) for i in range(3)]
            hi = [max(a["max"][i] for a in acc) for i in range(3)]
            L, H, W, low = hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], lo[1]
        else:
            print("WARNING: no %s" % p)
        cat = "Barriers" if rel.startswith("Barriers/") else rel.split("/")[2]
        base = os.path.basename(rel)[:-4]
        asset = base if cat == "Barriers" else "SM_" + base.replace(".", "_")
        out.append({"name": name, "kind": kind, "collision": coll, "draw": draw, "category": cat,
                    "mesh": "/Game/Env/%s/%s" % ("Barriers" if cat == "Barriers" else "FredDibnah/" + cat, asset),
                    "file": "Data/Env/" + rel, "length": round(L, 3), "height": round(H, 3), "width": round(W, 3),
                    "low": round(low, 3)})
    return out


# ---- the wire spans' models (Data/Env/Barriers) ---------------------------------------------------------

def _tube(a, b, r, sides=4):
    """A thin square-ish tube from a to b (glb frame), its positions, normals, indices."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    d /= np.linalg.norm(d)
    up = np.array([0, 1.0, 0]) if abs(d[1]) < 0.9 else np.array([1.0, 0, 0])
    u = np.cross(d, up); u /= np.linalg.norm(u)
    v = np.cross(d, u)
    P, N = [], []
    for e in (a, b):
        for k in range(sides):
            t = 2 * math.pi * (k + 0.5) / sides
            n = math.cos(t) * u + math.sin(t) * v
            P.append(e + r * n); N.append(n)
    I = []
    for k in range(sides):
        k2 = (k + 1) % sides
        I += [(k, k2, sides + k), (k2, sides + k2, sides + k)]
    return np.array(P), np.array(N), np.array(I)


def wire_models():
    """SM_DIFenceWire_Stock and _Deer: one span 1 m long along +x (the game scales it to the gap), from a post
    foot at x 0 to the next at x 1; galvanised wire 2.5 mm across (4 mm barbed, its barbs every 12 cm)."""
    sys.path.insert(0, HERE)
    from glb import write_glb
    os.makedirs(WIRES, exist_ok=True)
    mat = {"name": "galvanised_wire", "rgb": [0.42, 0.43, 0.44], "rough": 0.45, "metal": 1.0}

    def build(path, name, lines):
        P, N, I, base = [], [], [], 0
        for a, b, r in lines:
            p, n, i = _tube(a, b, r)
            P.append(p); N.append(n); I.append(i + base); base += len(p)
        P = np.concatenate(P).astype(np.float32); N = np.concatenate(N).astype(np.float32)
        I = np.concatenate(I).astype(np.uint32)
        write_glb(path, name, [{"material": mat, "attributes": {"POSITION": P, "NORMAL": N}, "indices": I}])
        return len(I)

    # Stock fence: line wires at 0.25, 0.45, 0.65, 0.85 m, barbed at 1.05 (each sags 1 cm at mid-span:
    # in pieces, so it reads as wire pulled taut by hand, not a rod).
    lines = []
    def strand(h, r, sag=0.012, seg=8):
        xs = np.linspace(0, 1, seg + 1)
        ys = h - sag * 4 * xs * (1 - xs)
        for k in range(seg):
            lines.append(((xs[k], ys[k], 0.07), (xs[k + 1], ys[k + 1], 0.07), r))
    for h in (0.25, 0.45, 0.65, 0.85):
        strand(h, 0.00125)
    strand(1.05, 0.002)
    for x in np.arange(0.06, 1.0, 0.12):   # barbs: a little cross at each knot
        lines.append(((x - 0.008, 1.05 - 0.008, 0.062), (x + 0.008, 1.05 + 0.008, 0.078), 0.0008))
        lines.append(((x - 0.008, 1.05 + 0.008, 0.078), (x + 0.008, 1.05 - 0.008, 0.062), 0.0008))
    n1 = build(os.path.join(WIRES, "SM_DIFenceWire_Stock.glb"), "SM_DIFenceWire_Stock", lines)
    # Deer fence: hinge-joint netting 0.1-1.9 m (horizontals closer near the ground), stays every 15 cm of a
    # 4 m span (so 3.75 cm of the 1 m model), two plain wires over it at 2.0 and 2.15 m.
    lines = []
    hs = [0.10, 0.18, 0.27, 0.37, 0.48, 0.60, 0.74, 0.90, 1.08, 1.28, 1.50, 1.72, 1.90]
    for h in hs:
        strand(h, 0.00125, sag=0.008)
    for x in np.arange(0.0375, 1.0, 0.0375):
        lines.append(((x, hs[0], 0.07), (x, hs[-1], 0.07), 0.001))
    for h in (2.0, 2.15):
        strand(h, 0.00125)
    n2 = build(os.path.join(WIRES, "SM_DIFenceWire_Deer.glb"), "SM_DIFenceWire_Deer", lines)
    print("wire models: stock %d, deer %d triangles" % (n1, n2))


# ---- lines ------------------------------------------------------------------------------------------------

def osm_lines(osm, origin):
    """[(kind, (n, 2) sim points, tags)] from OpenStreetMap's barriers, and the gates' points."""
    oe, on = origin
    out = []
    for w in osm.get("ways", []):
        t = w.get("tags", {})
        b = t.get("barrier")
        if b not in ("wall", "fence", "hedge", "retaining_wall"):
            continue
        P = np.array([(e - oe, on - n) for e, n in w["pts"]], float)
        if len(P) < 2:
            continue
        if b in ("wall", "retaining_wall"):
            kind = "dyke"
        elif b == "hedge":
            kind = "hedge"
        else:
            h = 0.0
            try:
                h = float(str(t.get("height", "0")).split()[0])
            except ValueError:
                pass
            kind = "deer" if t.get("fence_type") in ("deer", "deer_fence") or h >= 1.6 else "stock"
        out.append((kind, P, "osm"))
    gates = [(n["pt"][0] - oe, on - n["pt"][1]) for n in osm.get("nodes", []) if n.get("tags", {}).get("barrier") == "gate"]
    return out, np.array(gates, float).reshape(-1, 2)


def contours(est, mask, step=2):
    """The 0.5 line of a (blurred) mask as polylines (marching squares on every `step`th point), sim metres."""
    m = mask[::step, ::step].astype(np.float32)
    m = FL.box_mean(m, 1)
    ny, nx = m.shape
    cell = est.cell * step
    a = m[:-1, :-1] > 0.5; b = m[:-1, 1:] > 0.5; c = m[1:, 1:] > 0.5; d = m[1:, :-1] > 0.5
    code = a * 8 + b * 4 + c * 2 + d * 1
    segs = []
    def edge(j, i, e):
        # e: 0 top (a-b), 1 right (b-c), 2 bottom (d-c), 3 left (a-d); interpolated at 0.5.
        if e == 0:
            f = (0.5 - m[j, i]) / (m[j, i + 1] - m[j, i] + 1e-9); return (i + f, j)
        if e == 1:
            f = (0.5 - m[j, i + 1]) / (m[j + 1, i + 1] - m[j, i + 1] + 1e-9); return (i + 1, j + f)
        if e == 2:
            f = (0.5 - m[j + 1, i]) / (m[j + 1, i + 1] - m[j + 1, i] + 1e-9); return (i + f, j + 1)
        f = (0.5 - m[j, i]) / (m[j + 1, i] - m[j, i] + 1e-9); return (i, j + f)
    TABLE = {1: [(3, 2)], 2: [(2, 1)], 3: [(3, 1)], 4: [(0, 1)], 5: [(3, 0), (2, 1)], 6: [(0, 2)], 7: [(3, 0)],
             8: [(3, 0)], 9: [(0, 2)], 10: [(0, 1), (3, 2)], 11: [(0, 1)], 12: [(3, 1)], 13: [(2, 1)], 14: [(3, 2)]}
    js, is_ = np.nonzero((code > 0) & (code < 15))
    for j, i in zip(js, is_):
        for e0, e1 in TABLE[int(code[j, i])]:
            segs.append((edge(j, i, e0), edge(j, i, e1)))
    # Chain the segments end to end.
    key = lambda p: (round(p[0] * 64), round(p[1] * 64))   # noqa: E731
    ends = {}
    for k, (p, q) in enumerate(segs):
        ends.setdefault(key(p), []).append((k, 0)); ends.setdefault(key(q), []).append((k, 1))
    used = np.zeros(len(segs), bool)
    lines = []
    for k0 in range(len(segs)):
        if used[k0]:
            continue
        used[k0] = True
        line = [segs[k0][0], segs[k0][1]]
        for direction in (1, -1):
            while True:
                tip = line[-1] if direction == 1 else line[0]
                nxt = None
                for k, side in ends.get(key(tip), []):
                    if not used[k]:
                        nxt = (k, side)
                        break
                if nxt is None:
                    break
                k, side = nxt
                used[k] = True
                other = segs[k][1 - side]
                if direction == 1:
                    line.append(other)
                else:
                    line.insert(0, other)
        P = np.array(line)
        lines.append(np.stack([est.x0 + P[:, 0] * cell, est.z0 + P[:, 1] * cell], 1))
    return lines


def simplify(P, tol):
    """Douglas-Peucker."""
    if len(P) < 3:
        return P
    keep = np.zeros(len(P), bool); keep[0] = keep[-1] = True
    stack = [(0, len(P) - 1)]
    while stack:
        a, b = stack.pop()
        if b <= a + 1:
            continue
        d = P[b] - P[a]
        L = np.hypot(*d) + 1e-9
        dist = np.abs((P[a + 1:b, 0] - P[a, 0]) * d[1] - (P[a + 1:b, 1] - P[a, 1]) * d[0]) / L
        k = int(np.argmax(dist))
        if dist[k] > tol:
            m = a + 1 + k
            keep[m] = True
            stack += [(a, m), (m, b)]
    return P[keep]


def resample(P, step):
    """Points every `step` m along a polyline (its ends kept)."""
    seg = np.hypot(*np.diff(P, axis=0).T)
    s = np.concatenate([[0], np.cumsum(seg)])
    if s[-1] < 1e-6:
        return P[:1]
    n = max(1, int(round(s[-1] / step)))
    t = np.linspace(0, s[-1], n + 1)
    return np.stack([np.interp(t, s, P[:, 0]), np.interp(t, s, P[:, 1])], 1)


def fill_holes(mask):
    """mask with every pocket it encloses filled (a clearing, a felled coupe or a bog inside a plantation is
    inside its fence): what the field's edge can't reach through ~mask (at 4 m)."""
    from PIL import Image, ImageDraw
    m = mask[::2, ::2]
    img = Image.fromarray(np.pad(np.where(m, 255, 0).astype(np.uint8), 1)).copy()
    ImageDraw.floodfill(img, (0, 0), 128)
    outside = (np.array(img)[1:-1, 1:-1] == 128)
    full = np.repeat(np.repeat(~outside, 2, 0), 2, 1)[:mask.shape[0], :mask.shape[1]]
    return mask | full


def inferred_lines(est, mapped):
    """The plantation's deer fence and the in-bye's head dyke from the ground's classes."""
    K = est.K
    s = np.hypot(*np.gradient(est.H, est.cell))
    openhill = np.isin(K, (FL.MOOR, FL.PEAT, FL.GRASS, FL.RUSH))
    step = lambda m: max(1, int(round(m / est.cell)))   # noqa: E731
    forest = K == FL.FOREST
    # Close the rides, felled coupes and inner gaps (dilate then erode), so only the outside edge is traced.
    closed = fill_holes(~FL.dilate(~FL.dilate(forest, step(CLOSE_M)), step(CLOSE_M)))
    inbye = K == FL.GRASS
    inbye = fill_holes(~FL.dilate(~FL.dilate(inbye, step(10)), step(10)))
    out = []
    for kind, mask, outside in (("deer", closed, openhill), ("dyke", inbye, np.isin(K, (FL.MOOR, FL.PEAT, FL.RUSH)))):
        # Only where the outside really is open hill within 8 m (not a track, a burn, the sea, more forest).
        near_out = FL.dilate(outside & ~mask, step(8))
        for P in contours(est, mask):
            P = simplify(P, 1.5)
            if len(P) < 2:
                continue
            R = resample(P, 4.0)
            jj, ii = est.point(R[:, 0], R[:, 1])
            ok = near_out[jj, ii] & (s[jj, ii] < STEEP)
            if len(mapped):
                d = np.min(np.hypot(R[:, None, 0] - mapped[None, :, 0], R[:, None, 1] - mapped[None, :, 1]), 1) \
                    if len(R) * len(mapped) < 4e7 else np.full(len(R), 1e9)
                ok &= d > DEDUPE_M
            # Runs of ok points.
            k = 0
            while k < len(R):
                if not ok[k]:
                    k += 1
                    continue
                e = k
                while e < len(R) and ok[e]:
                    e += 1
                if e - k >= 3:
                    out.append((kind, R[k:e], "ground"))
                k = e
    return out


# ---- breaking lines ------------------------------------------------------------------------------------------

TRAIL_CODE = {"sheep": 3, "path": 4, "footway": 4, "steps": 4, "bridleway": 5, "cycleway": 5}


def blockers(est, trails=None):
    """Per grid point: 0 fine, 1 a way (gate or gap), 2 water/bed/sea/steep/site (a gap, no gate), and where a trail
    crosses (Docs/Trails.md): 3 a sheep trail (a gap: the sheep's own), 4 a footpath (a stile or kissing gate), 5 a
    bridleway or cycle track (a bridle gate)."""
    K = est.K
    s = np.hypot(*np.gradient(est.H, est.cell))
    B = np.zeros(K.shape, np.uint8)
    step = lambda m: max(1, int(round(m / est.cell)))   # noqa: E731
    B[FL.dilate(np.isin(K, (FL.TRACK, FL.ROAD, FL.YARD, FL.MUD, FL.BRIDGE)), step(1.5))] = 1
    B[FL.dilate((K == FL.BED) | (K == FL.SEABED) | (K == FL.SHORE) | (est.H < est.sea + 0.3), step(1.0))] = 2
    B[(K == FL.ROCK) | (s > STEEP)] = 2
    for t in (trails or {}).get("trails", []):
        code = TRAIL_CODE.get(t["kind"], 4)
        m = FL.rasterise_lines(est, [t["line"]])
        if code == 5:
            m = FL.dilate(m, 1)   # (a bridle gate's 3.4 m)
        B[m & (B == 0)] = code
    return B, K


def gateways(est, R, b, rng):
    """Field gateways along a dyke (R points every 0.5 m, b its break codes, changed in place): along each unbroken
    stretch, one every GATEWAY_M or so on the gentlest ground within GATEWAY_LOOK_M of its spot, marked GATEWAY (a gate
    goes in) or OLD_GATEWAY (a plain gap). None within MIN_RUN_M of a stretch's ends, so no stub of wall is left."""
    S = getattr(est, "_slope", None)
    if S is None:
        S = est._slope = np.hypot(*np.gradient(est.H, est.cell))
    jj, ii = est.point(R[:, 0], R[:, 1])
    s = S[jj, ii]
    look = int(GATEWAY_LOOK_M / 0.5)
    n = len(R)
    k = 0
    while k < n:
        if b[k] != 0:
            k += 1
            continue
        e = k
        while e < n and b[e] == 0:
            e += 1
        lo, hi = k + int(MIN_RUN_M / 0.5), e - int(MIN_RUN_M / 0.5)
        at = k + int(rng.uniform(0.35, 0.65) * GATEWAY_M / 0.5)
        while at < hi:
            old = rng.uniform() >= GATEWAY_GATE
            w = int(round((GATE_M if not old else rng.uniform(4.5, 7.0)) / 0.5))
            a0, a1 = max(lo, at - look), min(hi - w, at + look)
            if a1 > a0:
                # (the gentlest window of the gateway's width: its steepest point the least steep)
                win = np.array([s[c:c + w].max() for c in range(a0, a1)])
                c = a0 + int(np.argmin(win))
                if win[c - a0] <= GATEWAY_STEEP:
                    b[c:c + w] = OLD_GATEWAY if old else GATEWAY
                    at = c + w
            at += int(rng.uniform(0.7, 1.3) * GATEWAY_M / 0.5)
        k = e


def runs(est, kind, P, B, K, feats, rng):
    """A line broken into runs [(points every 0.5 m, start cap, end cap)] and its gates [(x, z, yaw)]."""
    R = resample(P, 0.5)
    jj, ii = est.point(R[:, 0], R[:, 1])
    b = B[jj, ii].copy()
    x, z = R[:, 0], R[:, 1]
    half = est.meta["sizeX"] / 2 - 15
    b[(np.abs(x) > half) | (np.abs(z - (est.z0 + est.meta["sizeZ"] / 2)) > est.meta["sizeZ"] / 2 - 15)] = 2
    for site in feats.get("sites", {}).values():
        b[np.hypot(x - site["x"], z - site["z"]) < site.get("radius", 10) + 3] = 2
    for f in feats.get("bridges", []) + feats.get("fords", []):
        b[np.hypot(x - f["x"], z - f["z"]) < f.get("span", 10) / 2 + 10] = 2
    st = feats.get("start")
    if st:
        fx, fz = -math.sin(st["yaw"]), -math.cos(st["yaw"])
        a = (x - st["x"]) * fx + (z - st["z"]) * fz
        c = -(x - st["x"]) * fz + (z - st["z"]) * fx
        b[(a > -15) & (a < 60) & (np.abs(c) < 20)] = 2
    if kind in ("stock", "deer"):
        b[b == 3] = 0   # (a sheep trail stops at a fence, or runs along it: the wires stay whole)
    if kind == "dyke":
        gateways(est, R, b, rng)
    out, gates = [], []
    k = 0
    while k < len(R):
        if b[k] == 0:
            e = k
            while e < len(R) and b[e] == 0:
                e += 1
            out.append([k, e])
            k = e
        else:
            e = k
            while e < len(R) and b[e] == b[k]:
                e += 1
            if b[k] in (1, 4, 5, GATEWAY, OLD_GATEWAY) and kind in ("dyke", "stock", "deer") and k > 0 and e < len(R):
                # A way through: a gate (fences and dykes) swung open along the line, hinged at the far side; on a
                # trail, its stile, kissing gate or bridle gate.
                mid = (k + e) // 2
                d = R[min(e + 2, len(R) - 1)] - R[max(k - 2, 0)]
                yaw = math.degrees(math.atan2(d[1], d[0]))
                gates.append((R[mid, 0], R[mid, 1], yaw, R[k], R[e - 1], 1 if b[k] == GATEWAY else int(b[k])))
            k = e
    res = []
    for a, e in out:
        if (e - a) * 0.5 >= MIN_RUN_M:
            res.append(R[a:e])
    return res, gates


# ---- pieces -------------------------------------------------------------------------------------------------

class Out:
    def __init__(s, est, models):
        s.est = est
        s.models = models
        s.items = []
        s.obst = []

    def ground_min(s, x, z, along, across, yaw):
        c, n = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        pts = [(u, v) for u in (-along / 2, 0, along / 2) for v in (-across / 2, 0, across / 2)]
        return float(np.min(s.est.height(np.array([x + u * c - v * n for u, v in pts]), np.array([z + u * n + v * c for u, v in pts]))))

    def add(s, name, x, y, z, yaw, pitch=0.0, roll=0.0, sx=1.0, sw=1.0, sh=1.0):
        s.items.append([INDEX[name], round(float(x), 3), round(float(y), 3), round(float(z), 3), round(float(yaw), 2),
                        round(float(pitch), 2), round(float(roll), 2), round(float(sx), 3), round(float(sw), 3), round(float(sh), 3)])


def lay_dyke(o, R, rng, tumbled):
    """Dry-stone lengths end to end along R (points every 0.5 m)."""
    walls = [n for n in NAMES if n.startswith("SM_boundary_dry_stone_wall_")]
    ends = [n for n in NAMES if n.startswith("SM_boundary_dry_stone_end_")]
    M = {m["name"]: m for m in o.models}
    s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(R, axis=0).T))])
    total = s[-1]
    pos = 0.0
    first = True
    gap_left = 0.0
    while pos < total - 0.6:
        name = walls[int(rng.integers(len(walls)))] if not first else ends[int(rng.integers(len(ends)))]
        L0 = M[name]["length"] or 2.35
        L = L0 * 0.94   # (the lengths' rough ends overlap a little: no daylight between them)
        if pos + L > total:
            if total - pos < 0.8:
                break
            name = ends[int(rng.integers(len(ends)))]
            L0 = M[name]["length"] or 1.17; L = L0 * 0.94
        a = np.array([np.interp(pos, s, R[:, 0]), np.interp(pos, s, R[:, 1])])
        b = np.array([np.interp(min(pos + L, total), s, R[:, 0]), np.interp(min(pos + L, total), s, R[:, 1])])
        mid = (a + b) / 2
        yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        flip = first   # (the run's first end piece turned round: its finished face outwards)
        first = False
        if tumbled and gap_left <= 0 and rng.uniform() < 0.06:
            gap_left = rng.uniform(2, 7)   # a breach: the stones tumbled out to the side
        if gap_left > 0:
            gap_left -= L
            for _ in range(int(rng.integers(3, 7))):
                g = [n for n in NAMES if "gritstone" in n][int(rng.integers(12))]
                gx, gz = mid[0] + rng.normal(0, 0.8), mid[1] + rng.normal(0, 0.8)
                sc = rng.uniform(0.6, 1.2)
                o.add(g, gx, float(o.est.height(gx, gz)) - 0.05, gz, rng.uniform(0, 360), rng.uniform(-20, 20), rng.uniform(-20, 20), sc, sc, sc)
            pos += L
            continue
        ha, hb = float(o.est.height(*a)), float(o.est.height(*b))
        pitch = math.degrees(math.atan2(hb - ha, max(L, 0.1)))
        pitch = max(-PITCH_MOST, min(PITCH_MOST, pitch))
        if flip:
            yaw += 180.0
            pitch = -pitch
        foot = o.ground_min(mid[0], mid[1], L * 0.7, 0.7, yaw)
        centre = (ha + hb) / 2
        # Pitched to the fall, the length's middle sits on the line between its ends; wherever the ground dips
        # under that, the whole length drops to the lowest point (the glb's 0.3 m of footing below its y 0 hides it).
        y = min(centre, foot + 0.2) - 0.04
        sh = rng.uniform(0.86, 1.06) * (0.72 if tumbled and rng.uniform() < 0.3 else 1.0)
        o.add(name, mid[0], y, mid[1], yaw + rng.uniform(-1.2, 1.2), pitch, rng.uniform(-1.0, 1.0), 1.0, rng.uniform(0.95, 1.05), sh)
        # The trucks meet it: circles every 0.5 m along the length.
        for f in np.arange(0.25, L, 0.5):
            p = a + (b - a) * (f / L)
            o.obst.append([round(float(p[0]), 2), round(float(p[1]), 2), 0.45])
        pos += L


def lay_fence(o, R, kind, rng, tumbled):
    """Posts and wire spans along R."""
    gap = POST_M[kind]
    P = simplify(R, 0.4)
    # Post positions: every `gap` along, and at every bend over 15 degrees (a strainer there).
    seg = np.hypot(*np.diff(P, axis=0).T)
    s = np.concatenate([[0], np.cumsum(seg)])
    stations = [0.0]
    strainer = {0}
    for k in range(1, len(P) - 1):
        d0, d1 = P[k] - P[k - 1], P[k + 1] - P[k]
        ang = abs(math.degrees(math.atan2(d0[0] * d1[1] - d0[1] * d1[0], d0 @ d1)))
        if ang > 15:
            stations.append(s[k]); strainer.add(len(stations) - 1)
    stations.append(s[-1]); strainer.add(len(stations) - 1)
    full = []
    for a, b in zip(stations, stations[1:]):
        n = max(1, int(math.ceil((b - a) / gap)))
        full += list(np.linspace(a, b, n + 1)[:-1])
    full.append(s[-1])
    marks = set(stations)
    pts = np.stack([np.interp(full, s, P[:, 0]), np.interp(full, s, P[:, 1])], 1)
    ys = o.est.height(pts[:, 0], pts[:, 1])
    post_name = "SM_boundary_post_timber_1800" if kind == "deer" else "SM_boundary_post_timber_1200"
    wire = "SM_DIFenceWire_Deer" if kind == "deer" else "SM_DIFenceWire_Stock"
    M = {m["name"]: m for m in o.models}
    post_h = M[post_name]["height"] or 1.3
    want_h = 2.45 if kind == "deer" else 1.35   # out of the ground, plus 0.5 driven in
    down = False
    for k in range(len(pts)):
        is_strainer = full[k] in marks
        x, z, y = pts[k, 0], pts[k, 1], float(ys[k])
        lean_p = lean_r = 0.0
        if tumbled and rng.uniform() < 0.25:
            lean_p, lean_r = rng.normal(0, 7), rng.normal(0, 7)
        if is_strainer:
            name = "SM_boundary_post_timber_1800"
            th = 1.6
            hh = (want_h + 0.25) / (M[name]["height"] or 1.9)
        else:
            name = post_name
            th = 1.0
            hh = want_h / post_h
        o.add(name, x, y - 0.5, z, rng.uniform(0, 360), lean_p, lean_r, th, th, hh)
        if k + 1 < len(pts):
            if tumbled and (down or rng.uniform() < 0.08):
                down = rng.uniform() < 0.5   # (a span or two down: the wires lie slack in the grass)
                if down:
                    continue
            a, b = pts[k], pts[k + 1]
            L = float(np.hypot(*(b - a)))
            if L < 0.3:
                continue
            yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
            pitch = math.degrees(math.atan2(float(ys[k + 1]) - y, L))
            o.add(wire, x, y, z, yaw, pitch, 0.0, L, 1.0, 1.0)


def lay_hedge(o, R, rng):
    for k in range(0, len(R) - 2, 2):
        a, b = R[k], R[k + 2]
        mid = (a + b) / 2
        yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        o.add("SM_landscape_hedge_h1800", mid[0], float(o.est.height(*mid)) - 0.05, mid[1], yaw, 0, 0,
              1.05, rng.uniform(0.9, 1.2), rng.uniform(0.75, 1.1))


def lay_gate(o, g, kind, rng):
    """A field gate in the gap: its hinge post at one side, swung open (60-100 degrees) along the line, clear of
    the way; for a dyke, stone stoops either side would be the set's (posts here)."""
    x, z, yaw, pa, pb, code = g
    if code == OLD_GATEWAY:
        return lay_old_gateway(o, g, rng)
    if code != 1:
        return lay_trail_gate(o, g, kind, rng)
    d = np.array(pb) - np.array(pa)
    L = float(np.hypot(*d))
    if L > 9.0 or L < 2.0:
        return   # (a road's width or a slip: a plain gap)
    for p in (pa, pb):
        o.add("SM_boundary_post_timber_1800", p[0], float(o.est.height(*p)) - 0.5, p[1], rng.uniform(0, 360), 0, 0, 1.6, 1.6, 1.0)
    open_by = rng.uniform(70, 100) * (1 if rng.uniform() < 0.5 else -1)
    o.add("SM_boundary_gate_field", pa[0], float(o.est.height(*pa)), pa[1], yaw + 180 + open_by, 0, 0, 1, 1, 1)


def lay_old_gateway(o, g, rng):
    """An old gateway, its gate long gone: the wall's ends stand either side (its runs' end pieces), and a few of
    their stones lie tumbled at the sides, clear of the middle where the trucks go through."""
    x, z, yaw, pa, pb, code = g
    stones = [n for n in NAMES if "gritstone" in n]
    d = np.array(pb, float) - np.array(pa, float)
    L = float(np.hypot(*d)) or 1.0
    u = d / L
    for p, sgn in ((np.array(pa, float), 1.0), (np.array(pb, float), -1.0)):
        for _ in range(int(rng.integers(1, 4))):
            q = p + u * sgn * rng.uniform(0.0, 0.6) + np.array([-u[1], u[0]]) * rng.normal(0, 0.7)
            sc = rng.uniform(0.5, 1.0)
            o.add(stones[int(rng.integers(len(stones)))], q[0], float(o.est.height(q[0], q[1])) - 0.05, q[1],
                  rng.uniform(0, 360), rng.uniform(-20, 20), rng.uniform(-20, 20), sc, sc, sc)


def lay_trail_gate(o, g, kind, rng):
    """Where a trail meets a wall or fence (Docs/Trails.md): a footpath climbs a stile (a dyke) or goes through a kissing
    gate (a fence, or a dyke now and then); a bridleway has a bridle gate, swung open. A bike gets through a gate,
    never over a stile or through a kissing gate: some paths need a way round. (A sheep trail just has its gap.)"""
    x, z, yaw, pa, pb, code = g
    y = float(o.est.height(x, z))
    if code == 5:
        for p in (pa, pb):
            o.add("SM_boundary_post_timber_1800", p[0], float(o.est.height(*p)) - 0.5, p[1], rng.uniform(0, 360), 0, 0, 1.6, 1.6, 1.0)
        open_by = rng.uniform(70, 100) * (1 if rng.uniform() < 0.5 else -1)
        o.add("SM_boundary_gate_dales_field", pa[0], float(o.est.height(*pa)), pa[1], yaw + open_by, 0, 0, 1, 1, 1)
        return
    if kind == "dyke" and rng.uniform() < 0.75:
        o.add("SM_boundary_gate_stile_%s" % "abc"[int(rng.integers(0, 3))], x, y, z, yaw, 0, 0, 1, 1, 1)
    else:
        o.add("SM_boundary_gate_kissing_a", x, y, z, yaw, 0, 0, 1, 1, 1)


def lay_trail_furniture(o, trails, rng):
    """Footbridges where a path crosses deep or wide water; a waymarker post where a mapped path leaves a track or road
    (and every so often along a long one). Returns (footbridges, waymarkers)."""
    est = o.est
    nb = nw = 0
    for c in trails.get("crossings", []):
        if c["kind"] != "footbridge":
            continue
        span = max(4.0, float(c.get("gap") or c["width"] + 3.0) + 2.0)
        dx, dz = math.sin(c["yaw"]), -math.cos(c["yaw"])
        ends = [est.height(c["x"] - dx * span / 2, c["z"] - dz * span / 2), est.height(c["x"] + dx * span / 2, c["z"] + dz * span / 2)]
        deck = max(max(ends), c.get("water", min(ends)) + 0.6)
        # (The model's length runs along its z: turned so it lies along the trail, scaled to the span.)
        yaw = math.degrees(math.atan2(dz, dx)) + 90.0
        o.add("SM_bridge_span_footbridge_20", c["x"], deck - 0.25, c["z"], yaw, 0, 0, 1.0, span / 20.0, 1.0)
        nb += 1
    K = est.K
    for t in trails.get("trails", []):
        if t["source"] != "osm":
            continue
        L = np.asarray(t["line"], np.float64)
        for k in (0, len(L) - 1):
            j, i = est.point(*L[k])
            near_way = np.isin(K[max(0, j - 3):j + 4, max(0, i - 3):i + 4], (FL.TRACK, FL.ROAD)).any()
            if near_way:
                q = L[min(k + 3, len(L) - 1)] if k == 0 else L[max(k - 3, 0)]
                o.add("Waymarker_post", q[0] + 1.0, float(est.height(*q)) - 0.3, q[1], rng.uniform(0, 360), 0, 0, 1.4, 1.4, 1.0)
                nw += 1
        d = np.r_[0, np.cumsum(np.hypot(*np.diff(L, axis=0).T))]
        for at in np.arange(400.0, d[-1] - 200.0, 400.0):
            k = int(np.searchsorted(d, at))
            q = L[min(k, len(L) - 1)]
            o.add("Waymarker_post", q[0] + 0.9, float(est.height(*q)) - 0.3, q[1], rng.uniform(0, 360), 0, 0, 1.4, 1.4, 1.0)
            nw += 1
    return nb, nw


# ---- ruins (the estate) -------------------------------------------------------------------------------------

def estate_ruins(est_dir, osm, seed, o):
    """A few of OpenStreetMap's buildings as roofless ruins (make_places' choice and Places.ruin), their
    lengths drawn as barriers, their sites added to features.json (the trees keep out; the director names
    them)."""
    sys.path.insert(0, os.path.join(REPO, "Tools", "mapbaker"))
    import make_places as MP
    MP.kind_of_orig = getattr(MP, "kind_of_orig", MP.kind_of)
    # Every building on the hill a ruin here: the estate is the lonely shed and the empty glen.
    MP.kind_of = lambda tags: (MP.RUIN if MP.kind_of_orig(tags) else None)
    # (Our own ruins from a run before out of the way first: Places keeps clear of every site.)
    fp = os.path.join(est_dir, "features.json")
    feats = json.load(open(fp))
    sites = feats.setdefault("sites", {})
    for k in [k for k in sites if k.startswith("ruin_")]:
        del sites[k]
    json.dump(feats, open(fp, "w"), separators=(",", ":"))
    P = MP.Places(est_dir, osm, seed, 1.0)
    n_places, _ = MP.counts(P.meta["sizeX"])
    P.run(n_places, 0)
    n = 0
    for it in P.S.out:
        name = it.get("asset", "")
        if name.startswith("SM_boundary_dry_stone_wall_"):
            name = "Ruin_wall_" + name[-1]
        if name not in INDEX:
            continue
        # make_sites' yaw is the model's (Unreal's sense), its y the origin's: as ours.
        o.add(name, it["x"], it["y"], it["z"], it["yaw"], 0, 0, 1, 1, 1)
        n += 1
    o.obst += [list(map(float, c)) for c in P.S.obst]
    for k, v in P.sites.items():
        sites["ruin_" + k.split("_")[-1]] = v
    json.dump(feats, open(os.path.join(est_dir, "features.json"), "w"), separators=(",", ":"))
    return len(P.sites), n


def clear_trees(est, o, sites):
    """No tree standing in a dyke, a ruin or a fence post: the trees (DIT1 chunk files, make_trees.py) within
    TREE_CLEAR of a dyke's or ruin's circle or a post, or inside a ruin's site, taken out (only the chunk files
    that change are written). Returns how many."""
    tdir = os.path.join(est.folder, "Trees")
    if not os.path.isdir(tdir):
        return 0
    keep_out = [(c[0], c[1], c[2] + 0.9) for c in o.obst]
    post_ids = {INDEX[n] for n in NAMES if n.startswith("SM_boundary_post_")}
    keep_out += [(it[1], it[3], 0.6) for it in o.items if it[0] in post_ids]
    if not keep_out:
        return 0
    K = np.array(keep_out, float)
    cell = 1.0
    cells = set()
    for x, z, r in K:
        n = int(math.ceil(r / cell))
        ix, iz = int(math.floor(x / cell)), int(math.floor(z / cell))
        for dx in range(-n, n + 1):
            for dz in range(-n, n + 1):
                cells.add((ix + dx) * 1000003 + (iz + dz))
    cells = np.array(sorted(cells), np.int64)
    size = est.chunk_cells * est.cell
    removed = 0
    dt = np.dtype([("x", "<u2"), ("z", "<u2"), ("y", "<u2"), ("m", "u1"), ("yaw", "u1"), ("s", "u1"), ("f", "u1")])
    for f in sorted(os.listdir(tdir)):
        if not (f.startswith("t_") and f.endswith(".bin")):
            continue
        a, b = (int(v) for v in f[2:-4].split("_"))
        raw = open(os.path.join(tdir, f), "rb").read()
        n, nm, _ = struct.unpack("<IHH", raw[4:12])
        rec = np.frombuffer(raw[12:12 + n * 10], dtype=dt)
        X = est.x0 + a * size + rec["x"] / 50.0
        Z = est.z0 + b * size + rec["z"] / 50.0
        ids = np.floor(X / cell).astype(np.int64) * 1000003 + np.floor(Z / cell).astype(np.int64)
        bad = np.isin(ids, cells)
        for sv in sites:
            bad |= np.hypot(X - sv["x"], Z - sv["z"]) < sv.get("radius", 10)
        if bad.any():
            keep = rec[~bad]
            with open(os.path.join(tdir, f), "wb") as fh:
                fh.write(b"DIT1" + struct.pack("<IHH", len(keep), nm, 0) + keep.tobytes())
            removed += int(bad.sum())
    if removed:
        tj = os.path.join(tdir, "trees.json")
        if os.path.exists(tj):
            t = json.load(open(tj))
            if "counts" in t and "total" in t["counts"]:
                t["counts"]["total"] = int(t["counts"]["total"]) - removed
                t["counts"]["clearedForBarriers"] = int(t["counts"].get("clearedForBarriers", 0)) + removed
                json.dump(t, open(tj, "w"), indent=1)
    return removed


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pack", help="a baked map's pack folder")
    ap.add_argument("--osm", default=os.path.join(REPO, "build", "map", "osm", "osm.json"))
    ap.add_argument("--seed", type=int, default=0)
    ap.add_argument("--no-ruins", action="store_true", help="no ruins (a baked map: make_places.py stands its places)")
    ap.add_argument("--wires-only", action="store_true", help="only write the wire span models")
    ap.add_argument("--keep-trees", action="store_true", help="leave the trees as they are (none taken out of the walls)")
    a = ap.parse_args()
    t0 = time.time()
    wire_models()
    if a.wires_only:
        return
    est_dir = a.pack or FL.ESTATE
    seed = a.seed or (int(json.load(open(os.path.join(est_dir, "map.json"))).get("seed", 31)) if a.pack and
                      os.path.exists(os.path.join(est_dir, "map.json")) else 31)
    rng = np.random.default_rng(seed + 4000)
    est = FL.Estate(est_dir)
    o = Out(est, kit_models())
    osm = json.load(open(a.osm)) if os.path.exists(a.osm) else {"ways": [], "nodes": []}
    if not osm["ways"]:
        print("WARNING: no OpenStreetMap at %s: only the walls and fences the ground implies" % a.osm)
    origin = (est.meta.get("origin") or {"e": 0, "n": 0})
    mapped, gate_pts = osm_lines(osm, (origin["e"], origin["n"]))
    mapped_pts = np.concatenate([resample(P, 5.0) for _, P, _ in mapped]) if mapped else np.zeros((0, 2))
    inferred = inferred_lines(est, mapped_pts)
    import make_trails
    trails = make_trails.read(est_dir) or {}
    B, K = blockers(est, trails)
    lines_out = []
    length = {}
    n_gates = 0
    for kind, P, src in mapped + inferred:
        rs, gates = runs(est, kind, P, B, K, est.features, rng)
        old = rng.uniform() < TUMBLED.get(kind, 0)
        for R in rs:
            if kind == "dyke":
                lay_dyke(o, R, rng, old)
            elif kind in ("stock", "deer"):
                lay_fence(o, R, kind, rng, old)
            elif kind == "hedge":
                lay_hedge(o, R, rng)
            L = float(np.hypot(*np.diff(R, axis=0).T).sum())
            length[kind + "_" + src] = length.get(kind + "_" + src, 0) + L
            lines_out.append({"kind": kind, "from": src, "old": bool(old), "length": round(L, 1),
                              "pts": [[round(float(p[0]), 1), round(float(p[1]), 1)] for p in simplify(R, 0.5)]})
        for g in gates:
            lay_gate(o, g, kind, rng)
            n_gates += 1
    n_bridges, n_markers = lay_trail_furniture(o, trails, rng)
    n_ruins = n_ruin_pieces = 0
    ruin_sites = []
    if not a.pack and not a.no_ruins and osm["ways"]:
        n_ruins, n_ruin_pieces = estate_ruins(est_dir, osm, seed, o)
        ruin_sites = [v for k, v in json.load(open(os.path.join(est_dir, "features.json")))["sites"].items() if k.startswith("ruin_")]
    cleared = 0 if a.keep_trees else clear_trees(est, o, ruin_sites)
    out = os.path.join(est_dir, "Barriers")
    os.makedirs(out, exist_ok=True)
    by_model = {}
    for it in o.items:
        by_model[NAMES[it[0]]] = by_model.get(NAMES[it[0]], 0) + 1
    spec = {
        "about": "The map's walls, fences, gates and ruins (Tools/map/make_barriers.py, its docstring), drawn by ADIBarriers. "
                 "items: [model, x, y, z, yaw, pitch, roll, sx, sw, sh]: sim metres (x east, z south, y OD), degrees, scales in "
                 "the model's glb frame. Lines from OpenStreetMap (c) OpenStreetMap contributors, ODbL 1.0, and the ground.",
        "format": 1,
        "models": o.models,
        "counts": {"items": len(o.items), "byModel": by_model, "metres": {k: round(v) for k, v in length.items()},
                   "gates": n_gates, "footbridges": n_bridges, "waymarkers": n_markers, "ruins": n_ruins, "treesCleared": cleared, "ruinPieces": n_ruin_pieces, "obstacles": len(o.obst)},
        "lines": lines_out,
        "items": o.items,
    }
    with open(os.path.join(out, "barriers.json"), "w") as f:
        json.dump(spec, f, separators=(",", ":"))
    json.dump({"about": "Walls' and ruins' solid parts as circles [x, z, r] (sim metres) for the truck sim. Made by Tools/map/make_barriers.py.",
               "obstacles": o.obst}, open(os.path.join(est_dir, "obstacles_barriers.json"), "w"), separators=(",", ":"))
    print("barriers: %d pieces (%s), %d gates, %d ruins, %d obstacle circles, %d trees cleared; metres %s; %.0f s" % (
        len(o.items), ", ".join("%s %d" % kv for kv in sorted(by_model.items())), n_gates, n_ruins, len(o.obst), cleared,
        {k: round(v) for k, v in length.items()}, time.time() - t0))


if __name__ == "__main__":
    main()

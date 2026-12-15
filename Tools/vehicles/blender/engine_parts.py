"""The engine's smaller parts for fault-finding stage D3 (Docs/EngineFaults.md), made in Blender from a script.

For every kind whose engine is a part (vehicle.json), the parts the D3 faults live on, each a real model
you can take off, carry, buy and fit:

  airFilter     an oil-bath air cleaner: a pressed-steel canister on a strap, its domed lid and wing nut
  intakeHose    the rubber hose from the cleaner to her inlet, with its two worm-drive clips
  oilPump       an external gear pump low on the block: cast body, its cover's six bolts, the delivery pipe
  reliefValve   the oil pressure relief valve: a hex cap over its spring housing, screwed into the block
  tankGauze     the sediment trap under her tank: a cast head, a glass bowl and the gauze strainer in it
  fuelLine      her fuel line from the trap along the frame to the lift pump: a steel pipe with rubber ends
  injector<n>   (diesel) each cylinder's injector: the body, its cap nut, the leak-off banjo and pipe stub
  thermostat    the thermostat's outlet elbow on top of the head, with its two studs
  waterPump     the water pump on the front of the block: its volute, the bearing boss and its pulley
  fanBelt       the V-belt round the crankshaft, water pump and dynamo pulleys
  hoseTop       the radiator's top hose, thermostat to header tank, with its clips
  hoseBottom    the bottom hose, radiator outlet to the water pump's inlet
  (petrol, the Scout) coil, distributor, distCap, rotor, points, condenser and lead0..3

Run it (the bpy module from pip on Python 3.11, as Docs/Tools.md, or Blender 4.2+):

    .bpy/bin/python Tools/vehicles/blender/engine_parts.py [kinds...] [--only id,id] [--render <dir>]

It writes Data/Vehicles/<kind>/parts/<id>.glb and Data/Vehicles/engine_parts.json (each part's pivot,
bounds, triangles, surfaces, fixings, bolts and grip), which the pure-Python Tools/vehicles/engine_parts.py
writes into each kind's vehicle.json, her truck sim's slots and the parts book (CI checks it with --check).
--only makes just those parts again (their .glb and their engine_parts.json entries) and leaves the rest
as they are. It stops if two faces of different pieces would z-fight. --render draws each kind's engine bay with the new
parts on it (Cycles on the CPU) for a look.

Frames: vehicle.json's (glTF: metres, y up, x her left, z forward). Each part is built round its own
pivot. Sizes scale with her engine: a light engine's parts are smaller than a heavy one's.
"""
import json
import math
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
VEH = os.path.join(ROOT, "Data", "Vehicles")
SIM = os.path.join(ROOT, "Data", "Sim", "Vehicles")

TAGS = {
    # tag: (finish, paintable, colour, metallic, roughness): the vehicles' own surfaces.
    "paint_engine": ("paint", True, (0.06, 0.12, 0.07), 0, 0.6),
    "raw_steel": ("cat_raw_steel", False, (0.2582, 0.2789, 0.2961), 1, 0.55),
    "black_metal": ("cat_black_metal", False, (0.0075, 0.008, 0.0086), 0.6, 0.6),
    "rubber": ("cat_rubber", False, (0.0137, 0.0144, 0.0152), 0, 0.9),
    "brass": ("brass", False, (0.56, 0.42, 0.16), 1, 0.4),
    "glass": ("glass", False, (0.8, 0.82, 0.8), 0, 0.05),
    "ceramic": ("ceramic", False, (0.25, 0.12, 0.06), 0, 0.3),   # (bakelite: the distributor cap and rotor, brown)
}


# ---------------------------------------------------------------------------------------------
# Vectors (tuples).
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def length(a): return math.sqrt(dot(a, a))
def norm(a):
    l = length(a)
    return (a[0] / l, a[1] / l, a[2] / l) if l > 0 else (0.0, 0.0, 0.0)
def lerp(a, b, t): return add(a, mul(sub(b, a), t))


class Piece:
    """A closed solid of one surface tag, its faces polygons of indices into its vertices."""

    def __init__(self, tag, verts, faces, smooth=False):
        self.tag, self.verts, self.faces, self.smooth = tag, verts, faces, smooth
        vol = 0.0
        for f in self.faces:
            a = self.verts[f[0]]
            for i in range(1, len(f) - 1):
                vol += dot(a, cross(self.verts[f[i]], self.verts[f[i + 1]]))
        if vol < 0:
            self.faces = [list(reversed(f)) for f in self.faces]


def frame(axis):
    ax = norm(axis)
    ref = (0, 1, 0) if abs(ax[1]) < 0.9 else (1, 0, 0)
    e1 = norm(cross(ax, ref))
    return ax, e1, cross(ax, e1)


def turned(tag, centre, axis, profile, n=24, phase=0.0, hexa=False):
    """A solid turned about `axis` from a profile of (along, radius) points (closed back to its first).
    hexa: a six-sided nut instead of round (n is then 6)."""
    ax, e1, e2 = frame(axis)
    if hexa:
        n, phase = 6, math.pi / 6
    verts, faces = [], []

    def at(a, r, k):
        t = phase + 2 * math.pi * k / n
        rr = r / math.cos(math.pi / 6) if hexa else r
        return add(add(centre, mul(ax, a)), add(mul(e1, rr * math.cos(t)), mul(e2, rr * math.sin(t))))

    m = len(profile)
    for j in range(m):
        (a0, r0), (a1, r1) = profile[j], profile[(j + 1) % m]
        base = len(verts)
        for k in range(n):
            verts.append(at(a0, r0, k))
            verts.append(at(a1, r1, k))
        for k in range(n):
            k1 = (k + 1) % n
            i0, i1, i2, i3 = base + 2 * k, base + 2 * k + 1, base + 2 * k1 + 1, base + 2 * k1
            if r0 < 1e-9 and r1 < 1e-9:
                continue
            if r0 < 1e-9:
                faces.append([i0, i1, i2])
            elif r1 < 1e-9:
                faces.append([i0, i1, i3])
            else:
                faces.append([i0, i1, i2, i3])
    return Piece(tag, verts, faces, smooth=not hexa)


def cyl(tag, p0, p1, r, n=20, hexa=False):
    L = length(sub(p1, p0))
    return turned(tag, p0, sub(p1, p0), [(0, 0), (0, r), (L, r), (L, 0)], n=n, hexa=hexa)


def hexa8(tag, v):
    quads = [[0, 3, 2, 1], [4, 5, 6, 7], [0, 1, 5, 4], [2, 3, 7, 6], [1, 2, 6, 5], [0, 4, 7, 3]]
    verts, faces = [], []
    for q in quads:
        faces.append([len(verts) + i for i in range(4)])
        verts += [v[i] for i in q]
    return Piece(tag, verts, faces)


def box(tag, lo, hi):
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    return hexa8(tag, [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)])


def beam(tag, p0, p1, w, h, up=(0, 1, 0)):
    d = norm(sub(p1, p0))
    s = norm(cross(d, up))
    u = cross(s, d)

    def ring(p):
        return [add(add(p, mul(s, -w / 2)), mul(u, -h / 2)), add(add(p, mul(s, w / 2)), mul(u, -h / 2)),
                add(add(p, mul(s, w / 2)), mul(u, h / 2)), add(add(p, mul(s, -w / 2)), mul(u, h / 2))]

    return hexa8(tag, ring(p0) + ring(p1))


def smooth_path(pts, per=6):
    """A Catmull-Rom curve through the points (the ends kept), `per` steps a span."""
    out = []
    P = [pts[0]] + list(pts) + [pts[-1]]
    for i in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[i - 1], P[i], P[i + 1], P[i + 2]
        for k in range(per):
            t = k / per
            t2, t3 = t * t, t * t * t
            out.append(tuple(0.5 * ((2 * p1[j]) + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t2 + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t3) for j in range(3)))
    out.append(pts[-1])
    return out


def sweep(tag, path, shape, closed=False):
    """A tube swept along `path` with a cross-section `shape` [(u, v)...] (anticlockwise), capped at the
    ends unless closed. The section is kept square to the path by parallel transport."""
    n = len(shape)
    m = len(path)
    tangents = []
    for i in range(m):
        a = path[i - 1] if (i > 0 or closed) else path[i]
        b = path[(i + 1) % m] if (i < m - 1 or closed) else path[i]
        tangents.append(norm(sub(b, a)))
    t0 = tangents[0]
    ref = (0, 1, 0) if abs(t0[1]) < 0.9 else (1, 0, 0)
    u = norm(cross(t0, ref))
    verts, faces = [], []
    for i in range(m):
        t = tangents[i]
        u = norm(sub(u, mul(t, dot(u, t))))
        v = cross(t, u)
        for (a, b) in shape:
            verts.append(add(path[i], add(mul(u, a), mul(v, b))))
    rings = m if closed else m - 1
    for i in range(rings):
        i1 = (i + 1) % m
        for k in range(n):
            k1 = (k + 1) % n
            faces.append([i * n + k, i * n + k1, i1 * n + k1, i1 * n + k])
    if not closed:
        faces.append(list(reversed(range(n))))
        faces.append([(m - 1) * n + k for k in range(n)])
    return Piece(tag, verts, faces, smooth=True)


def circle(r, n=12):
    return [(r * math.cos(2 * math.pi * k / n), r * math.sin(2 * math.pi * k / n)) for k in range(n)]


def hose(tag, pts, r, per=6):
    return sweep(tag, smooth_path(pts, per), circle(r, 14))


def clip_band(p, d, r, w=0.012):
    """A worm-drive hose clip round a hose of radius r at p, along d."""
    d = norm(d)
    return [turned("raw_steel", sub(p, mul(d, w / 2)), d, [(0, 0), (0, r + 0.0025), (w, r + 0.0025), (w, 0)], n=18),
            beam("raw_steel", add(p, mul(frame(d)[1], r + 0.004)), add(p, mul(frame(d)[1], r + 0.012)), 0.01, 0.008, up=d)]


class Part:
    def __init__(self, pid, label, pivot, mass, fixing="bolts", on=("engine",), under=(), opened=True, swap=None, fuel=None):
        self.id, self.label, self.pivot, self.mass = pid, label, pivot, mass
        self.fixing, self.on, self.under, self.open, self.swap, self.fuel = fixing, list(on), list(under), opened, swap, fuel
        self.pieces = []
        self.meets = []   # parts it rightly touches though neither sits on the other (the clash check only)
        self.bolts = []   # world points
        self.grip = None  # world point

    def add(self, *ps):
        for p in ps:
            if isinstance(p, list):
                self.pieces.extend(p)
            else:
                self.pieces.append(p)
        return self


# ---------------------------------------------------------------------------------------------
# Where things are on each kind (vehicle.json, Data/Fix/works.json, Data/Sim/Vehicles).

def load_kind(kind):
    v = json.load(open(os.path.join(VEH, kind, "vehicle.json")))
    # (Her as she was before these: Tools/vehicles/engine_parts.py puts them in her vehicle.json.)
    v["parts"] = [p for p in v["parts"] if p.get("maker") != "engine_parts"]
    sim = json.load(open(os.path.join(SIM, kind + ".json")))
    works = json.load(open(os.path.join(ROOT, "Data", "Fix", "works.json"))).get(kind, {})
    return v, sim, works


def di(p):
    """A point of Dead Iron's frame (works.json: x her right, -z forward) in vehicle.json's."""
    return (-p[0], p[1], -p[2])


def painted_box(kind, E):
    """Her engine block's box (its painted surfaces only: not a lifting eye on top), in vehicle.json's frame.
    The same box Tools/vehicles/plugs.py seats her plugs on, so injectors sit level with her glow plugs."""
    import struct
    data = open(os.path.join(VEH, kind, E["file"]), "rb").read()
    n = struct.unpack("<I", data[12:16])[0]
    j = json.loads(data[20:20 + n])
    lo, hi = [1e9] * 3, [-1e9] * 3
    for mesh in j["meshes"]:
        for pr in mesh["primitives"]:
            mat = j["materials"][pr["material"]]["name"] if "material" in pr else ""
            if not mat.startswith("paint"):
                continue
            acc = j["accessors"][pr["attributes"]["POSITION"]]
            lo = [min(a, b) for a, b in zip(lo, acc["min"])]
            hi = [max(a, b) for a, b in zip(hi, acc["max"])]
    ep = E["pivot"]
    return [lo[k] + ep[k] for k in range(3)], [hi[k] + ep[k] for k in range(3)]


# Her engine and the pieces the leaks stage split off it: together, the old whole engine.
ENGINE_PIECES = ("engine", "cylinderHead", "rockerCover", "sump", "oilFilter", "rearSeal", "sumpPlug")


def bonnet_floor(v, lo, hi):
    """The lowest point of whatever covers her engine (a bonnet, a lid, a cab floor): nothing may poke through it."""
    low = hi[1] + 0.12
    for p in v["parts"]:
        b = p.get("bounds")
        if p["id"] in ENGINE_PIECES or not b or p["id"].startswith(("glow", "plug", "upg_", "injection", "fuel", "charging", "fan", "radiator", "carb", "engineDiesel")):
            continue
        if b["min"][1] > lo[1] + 0.3 and b["min"][0] < hi[0] and b["max"][0] > lo[0] and b["min"][2] < hi[2] and b["max"][2] > lo[2] and b["min"][1] < hi[1] + 0.5:
            low = min(low, b["min"][1])
    return low


def body_triangles(kind, names=("fixed", "shell")):
    """Her frame's and body's triangles as assembled (vehicle.json's frame): what a part must hang clear of."""
    import struct
    data = open(os.path.join(VEH, kind, kind + "_assembled.glb"), "rb").read()
    n = struct.unpack("<I", data[12:16])[0]
    j = json.loads(data[20:20 + n])
    off = 20 + n
    blob = data[off + 8:off + 8 + struct.unpack("<I", data[off:off + 4])[0]]

    def turn(q, v):
        x, y, z, w = q
        tx, ty, tz = 2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])
        return (v[0] + w * tx + (y * tz - z * ty), v[1] + w * ty + (z * tx - x * tz), v[2] + w * tz + (x * ty - y * tx))

    out = []

    def visit(i, at, q):
        nd = j["nodes"][i]
        t = turn(q, nd.get("translation", [0, 0, 0]))
        at2 = (at[0] + t[0], at[1] + t[1], at[2] + t[2])
        x1, y1, z1, w1 = q
        x2, y2, z2, w2 = nd.get("rotation", [0, 0, 0, 1])
        q2 = (w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2, w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2,
              w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2, w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2)
        if "mesh" in nd and (nd.get("name") in names if names else nd.get("name") not in ("fuelLine", "tankGauze", "fuelPump")):
            for pr in j["meshes"][nd["mesh"]]["primitives"]:
                a = j["accessors"][pr["attributes"]["POSITION"]]
                bv = j["bufferViews"][a["bufferView"]]
                o, st = bv.get("byteOffset", 0) + a.get("byteOffset", 0), bv.get("byteStride", 12)
                vs = []
                for k in range(a["count"]):
                    r = turn(q2, struct.unpack_from("<3f", blob, o + k * st))
                    vs.append((at2[0] + r[0], at2[1] + r[1], at2[2] + r[2]))
                ia = j["accessors"][pr["indices"]]
                iv = j["bufferViews"][ia["bufferView"]]
                io = iv.get("byteOffset", 0) + ia.get("byteOffset", 0)
                fmt, sz = {5121: ("B", 1), 5123: ("H", 2), 5125: ("I", 4)}[ia["componentType"]]
                idx = [struct.unpack_from("<" + fmt, blob, io + k * sz)[0] for k in range(ia["count"])]
                out.extend((vs[idx[k]], vs[idx[k + 1]], vs[idx[k + 2]]) for k in range(0, len(idx) - 2, 3))
        for c in nd.get("children", []):
            visit(c, at2, q2)

    for i in j["scenes"][0]["nodes"]:
        visit(i, (0, 0, 0), (0, 0, 0, 1))
    return out


def heights_at(tris, x, z):
    """Every height (m) at which her surfaces cross the upright line at (x, z), highest first."""
    ys = []
    for a, b, c in tris:
        d = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2])
        if abs(d) < 1e-12:
            continue
        u = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / d
        v = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / d
        if u < 0 or v < 0 or u + v > 1:
            continue
        ys.append(a[1] + u * (b[1] - a[1]) + v * (c[1] - a[1]))
    return sorted(ys, reverse=True)


def crossings(tris, a, b, axis):
    """Where her surfaces cross the line along `axis` (0 x, 1 y, 2 z) through the other two coordinates (a, b),
    in order."""
    o = [i for i in range(3) if i != axis]
    out = []
    for t in tris:
        p = [(v[o[0]], v[o[1]]) for v in t]
        d = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1])
        if abs(d) < 1e-12:
            continue
        u = ((a - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (b - p[0][1])) / d
        v = ((p[1][0] - p[0][0]) * (b - p[0][1]) - (a - p[0][0]) * (p[1][1] - p[0][1])) / d
        if u < 0 or v < 0 or u + v > 1:
            continue
        out.append(t[0][axis] + u * (t[1][axis] - t[0][axis]) + v * (t[2][axis] - t[0][axis]))
    return sorted(out)


def near_tri(p, t):
    """The distance from p to triangle t."""
    a, b, c = t
    ab, ac, ap = sub(b, a), sub(c, a), sub(p, a)
    d1, d2 = dot(ab, ap), dot(ac, ap)
    if d1 <= 0 and d2 <= 0:
        return length(ap)
    bp = sub(p, b)
    d3, d4 = dot(ab, bp), dot(ac, bp)
    if d3 >= 0 and d4 <= d3:
        return length(bp)
    cp = sub(p, c)
    d5, d6 = dot(ab, cp), dot(ac, cp)
    if d6 >= 0 and d5 <= d6:
        return length(cp)
    vc = d1 * d4 - d3 * d2
    if vc <= 0 and d1 >= 0 and d3 <= 0:
        v = d1 / (d1 - d3)
        return length(sub(p, add(a, mul(ab, v))))
    vb = d5 * d2 - d1 * d6
    if vb <= 0 and d2 >= 0 and d6 <= 0:
        w = d2 / (d2 - d6)
        return length(sub(p, add(a, mul(ac, w))))
    va = d3 * d6 - d5 * d4
    if va <= 0 and (d4 - d3) >= 0 and (d5 - d6) >= 0:
        w = (d4 - d3) / ((d4 - d3) + (d5 - d6))
        return length(sub(p, add(b, mul(sub(c, b), w))))
    den = 1.0 / (va + vb + vc)
    v, w = vb * den, vc * den
    return length(sub(p, add(a, add(mul(ab, v), mul(ac, w)))))


def ways_out(tris, p, reach=1.0):
    """How many of 48 directions from p get `reach` clear of her surfaces."""
    near = [t for t in tris if all(min(v[k] for v in t) - reach < p[k] < max(v[k] for v in t) + reach for k in range(3))]
    n = 0
    for az in range(0, 360, 30):
        for el in (-30, 0, 30, 60):
            d = (math.cos(math.radians(el)) * math.cos(math.radians(az)), math.sin(math.radians(el)),
                 math.cos(math.radians(el)) * math.sin(math.radians(az)))
            blocked = False
            for t in near:
                e1, e2 = sub(t[1], t[0]), sub(t[2], t[0])
                h = cross(d, e2)
                det = dot(e1, h)
                if abs(det) < 1e-12:
                    continue
                sv = sub(p, t[0])
                u = dot(sv, h) / det
                if u < 0 or u > 1:
                    continue
                q = cross(sv, e1)
                v = dot(d, q) / det
                if v < 0 or u + v > 1:
                    continue
                tt = dot(e2, q) / det
                if 0.03 < tt < reach:
                    blocked = True
                    break
            n += 0 if blocked else 1
    return n


def near_above(tris, c):
    return [t for t in tris if min(v[0] for v in t) <= c[0] <= max(v[0] for v in t) and min(v[2] for v in t) <= c[2] <= max(v[2] for v in t)]


def beside_tank(kind, f, x, z, side):
    """Where her tank's sediment trap stands: BESIDE her tank on the chassis, never under it (0.8.0, the person:
    "the sediment could be next to the tank, but not underneath it"). Her tank is found under its filler f from
    her assembled frame and body: its skin above and below (x, z), its inner side across at its middle height,
    its ends along. Tried in turn: against its inner side (towards her frame), off its ends, against its outer side;
    the first whose head and bowl keep clear of her, with nothing of hers just over it, and that can be seen and
    reached (ways out) is taken.
    Returns (trap's head centre c, the point on the tank or frame its bracket goes to), or None."""
    tris = body_triangles(kind)
    every = body_triangles(kind, None)   # (all of her for the ways out: her wheels, sides and parts too)
    ys = [y for y in heights_at(tris, x, z) if f[1] - 0.9 < y < f[1] + 0.02 and y > 0.15]
    if not ys:
        return None
    bot, top = min(ys), max(ys)
    ym = bot + 0.45 * (top - bot)
    cands = []
    inner = [cx for cx in crossings(tris, ym, z, 0) if (cx - x) * side < -0.02]
    if inner:
        ix = max(inner) if side > 0 else min(inner)
        cands.append(((ix - side * 0.045, ym, z), (ix, ym + 0.016, z)))
    along = crossings(tris, x, ym - 0.06, 2)
    # (Off each end, nearest first: the first clear of her and with nothing over it is past the tank's end.)
    for e in sorted((cz for cz in along if z < cz < z + 1.2), key=lambda cz: cz - z):
        cands.append(((x, ym, e + 0.045), (x, ym + 0.016, e)))
    for e in sorted((cz for cz in along if z - 1.2 < cz < z), key=lambda cz: z - cz):
        cands.append(((x, ym, e - 0.045), (x, ym + 0.016, e)))
    outer = [cx for cx in crossings(tris, ym, z, 0) if (cx - x) * side > 0.02]
    if outer:
        ox = min(outer) if side > 0 else max(outer)
        cands.append(((ox + side * 0.045, ym, z), (ox, ym + 0.016, z)))
    for c, to in cands:
        pts = [add(c, (0, 0.016, 0)), add(c, (0, -0.035, 0)), add(c, (0, -0.07, 0))]
        near = [t for t in tris if all(min(v[k] for v in t) - 0.1 < c[k] < max(v[k] for v in t) + 0.1 for k in range(3))]
        if any(near_tri(q, t) < 0.03 for q in pts for t in near):
            continue
        # (Nothing of hers straight over it: that is under her tank, or in it.)
        if any(c[1] < y < c[1] + 0.2 for y in heights_at(near_above(tris, c), c[0], c[2])):
            continue
        # (Its drain nut and the fuel line's union on its head both seen and reached from beside her.)
        if ways_out(every, add(c, (0, -0.07, 0)), 1.5) >= 6 and ways_out(every, add(c, (-side * 0.03, 0.01, 0)), 1.5) >= 6:
            return c, to
    return None


def layout(kind, v, sim, works):
    P = {p["id"]: p for p in v["parts"]}
    E = P["engine"]
    lo, hi = painted_box(kind, E)
    for piece in ("cylinderHead", "rockerCover", "sump"):   # her engine split into pieces (the leaks stage): the whole engine's box
        if piece in P and P[piece].get("file"):
            a, b = painted_box(kind, P[piece])
            if a[0] < b[0]:
                lo, hi = [min(x, y) for x, y in zip(lo, a)], [max(x, y) for x, y in zip(hi, b)]
    cx, w = (lo[0] + hi[0]) / 2, (hi[0] - lo[0]) / 2
    cyls = int(sim["engine"].get("cylinders", 6))
    petrol = sim["engine"].get("fuel") == "petrol"
    variant = (sim["slots"].get("radiator") or "radiator heavy").split()[-1]
    s = {"light": 0.78, "heavy": 1.0}.get(variant, 1.0) * (1.12 if cyls >= 8 and variant == "heavy" else 1.0)
    R = P.get("radiator")
    rlo, rhi = (R["bounds"]["min"], R["bounds"]["max"]) if R else ([cx - 0.4, lo[1], hi[2] + 0.15], [cx + 0.4, hi[1], hi[2] + 0.25])
    fan = P["fan"]["pivot"] if "fan" in P else [cx, (lo[1] + hi[1]) / 2, hi[2] + 0.05]
    chg = P["charging"]["pivot"] if "charging" in P else [lo[0] + 0.05, (lo[1] + hi[1]) / 2, hi[2] - 0.15]
    lift = P["fuelPump"]["pivot"] if "fuelPump" in P else [hi[0] + 0.03, lo[1] + 0.3 * (hi[1] - lo[1]), lo[2] + 0.55 * (hi[2] - lo[2])]
    intake = di(works.get("engine", {}).get("intake", [-(lo[0]), hi[1] - 0.1, -(lo[2] + 0.2)]))
    filler = di(works.get("filler", [-(hi[0] + 0.6), 1.0, 0.5]))
    solid = ("axle", "spring", "shaft", "gearbox", "starter", "charging", "fuelPump", "fuelFilter", "carburettor", "injection",
             "fan", "exhaust", "tank", "battery", "winch", "sumpPlug")
    boxes = [(p["id"], p["bounds"]["min"], p["bounds"]["max"]) for p in v["parts"]
             if p.get("bounds") and not p.get("addon") and p["id"].startswith(solid)]
    return dict(P=P, boxes=boxes, lo=lo, hi=hi, cx=cx, w=w, cyls=cyls, petrol=petrol, s=s, rlo=rlo, rhi=rhi, fan=fan, chg=chg,
                lift=lift, intake=intake, filler=filler, kind=kind, ep=E["pivot"], cap=bonnet_floor(v, E["bounds"]["min"], E["bounds"]["max"]))


# ---------------------------------------------------------------------------------------------
# The parts. Each builder returns Parts in world (vehicle.json) coordinates.

def clear(L, c, half):
    """Whether a box of these half sizes about c keeps clear of her solid parts (axles, springs, pumps...)."""
    for _, a, b in L["boxes"]:
        if all(c[k] + half[k] > a[k] and c[k] - half[k] < b[k] for k in range(3)):
            return False
    return True


def first_clear(L, cands, half):
    for c in cands:
        if clear(L, c, half):
            return c
    return cands[0]


def air_filter(L):
    s, lo, hi = L["s"], L["lo"], L["hi"]
    r, h = 0.072 * s, 0.24 * s
    first = 1 if L["intake"][0] >= L["cx"] else -1
    tall = 0.076 * s + h - 0.1 * s + 0.002 + 0.046 * s + 0.016
    want = max(L["intake"][1] - 0.06, lo[1] + 0.35 * (hi[1] - lo[1]))
    z0 = min(max(L["intake"][2], lo[2] + 0.2), hi[2] - 0.2)
    # Beside her block on her intake's side (else the other), where there's room under her bonnet and
    # clear of her springs and starter: the first place along her block that has it.
    best = None
    for side in (first, -first):
        edge = hi[0] if side > 0 else lo[0]
        x = edge + side * (r + 0.012)
        for z in (z0, z0 + 0.12, z0 - 0.12, z0 + 0.24, z0 - 0.24):
            if not (lo[2] + r <= z <= hi[2] - r):
                continue
            y = min(want, L["cap"] - tall - 0.015, L["ceil"](x, z, lo[1], r + 0.03) - tall - 0.015)
            ok = y >= lo[1] + 0.05 and clear(L, (x, y + tall / 2, z), (r + 0.02, tall / 2, r + 0.02))
            if ok:
                best = (side, x, y, z)
                break
        if best:
            break
    if best is None:
        edge = hi[0] if first > 0 else lo[0]
        x = edge + first * (r + 0.012)
        best = (first, x, min(want, L["cap"] - tall - 0.015), z0)
    side, x, y, z = best
    base = (x, y, z)
    p = Part("airFilter", "Air filter", base, round(2.2 * s, 2), fixing="hand", on=["engine"])
    up = (0, 1, 0)
    # The oil bath at the bottom, the canister, the lid's rolled edge, the dome and the wing nut.
    p.add(turned("black_metal", base, up, [(0, 0), (0, r * 0.92), (0.012, r), (0.07 * s, r), (0.075 * s, r * 0.96), (0.075 * s, 0)], n=32))
    p.add(turned("black_metal", add(base, (0, 0.076 * s, 0)), up, [(0, 0), (0, r * 0.97), (h - 0.1 * s, r * 0.97), (h - 0.1 * s, 0)], n=32))
    top = add(base, (0, 0.076 * s + h - 0.1 * s + 0.002, 0))
    p.add(turned("black_metal", top, up, [(0, 0), (0, r * 1.02), (0.012, r * 1.02), (0.03 * s, r * 0.75), (0.042 * s, r * 0.35), (0.046 * s, 0)], n=32))
    nut = add(top, (0, 0.046 * s, 0))
    p.add(cyl("raw_steel", sub(nut, (0, 0.004, 0)), add(nut, (0, 0.014, 0)), 0.006 * s, n=12))
    p.add(beam("raw_steel", add(nut, (-0.024 * s, 0.012, 0)), add(nut, (0.024 * s, 0.012, 0)), 0.006, 0.014 * s))
    # The strap round it to its bracket on the block.
    band_y = add(base, (0, 0.13 * s, 0))
    p.add(turned("raw_steel", band_y, up, [(0, 0), (0, r * 0.97 + 0.003), (0.02, r * 0.97 + 0.003), (0.02, 0)], n=32))
    p.add(beam("raw_steel", add(band_y, (-side * (r * 0.97), 0.01, 0)), add(band_y, (-side * (r + 0.02), 0.01, 0)), 0.026, 0.014))
    # The outlet spigot toward the engine (the intake hose goes on it).
    out = add(base, (-side * r * 0.9, 0.17 * s, 0))
    p.add(cyl("black_metal", out, add(out, (-side * 0.04 * s, 0, 0)), 0.028 * s, n=18))
    p.grip = nut
    p.bolts = [nut]
    L["air_out"] = add(out, (-side * 0.03 * s, 0, 0))
    L["air_side"] = side
    return [p]


def intake_hose(L):
    s, lo, hi = L["s"], L["lo"], L["hi"]
    side = L["air_side"]
    a = L["air_out"]
    edge = hi[0] if side > 0 else lo[0]
    inlet = (edge - side * 0.02, a[1] + 0.06 * s, a[2] + 0.08)
    pts = [add(a, (side * 0.012, 0, 0)), add(a, (-side * 0.02, 0, 0)), lerp(a, inlet, 0.5), add(inlet, (side * 0.03, 0, 0)), inlet]
    r = 0.026 * s
    p = Part("intakeHose", "Intake hose", pts[2], round(0.5 * s, 2), fixing="screws", on=["engine", "airFilter"])
    p.add(hose("rubber", pts, r))
    p.add(clip_band(pts[1], (-side, 0, 0), r))
    p.add(clip_band(add(inlet, (side * 0.02, 0, 0)), (-side, 0, 0), r))
    p.bolts = [add(pts[1], (0, r + 0.008, 0)), add(inlet, (side * 0.02, r + 0.008, 0))]
    p.grip = pts[2]
    return [p]


def oil_pump(L):
    s, lo, hi = L["s"], L["lo"], L["hi"]
    first = -1 if L["air_side"] > 0 else 1
    cands = []
    for side in (first, -first):
        edge = hi[0] if side > 0 else lo[0]
        for fy in (0.12, 0.22, 0.32):
            for fz in (0.62, 0.45, 0.78, 0.3):
                cands.append((edge + side * 0.035 * s, lo[1] + fy * (hi[1] - lo[1]) + 0.05, lo[2] + fz * (hi[2] - lo[2])))
    c = first_clear(L, [add(q, (0, 0.05 * s, 0)) for q in cands], (0.06 * s, 0.125 * s, 0.065 * s))
    c = sub(c, (0, 0.05 * s, 0))
    side = 1 if c[0] > L["cx"] else -1
    L["oil_side"] = side
    p = Part("oilPump", "Oil pump", c, round(4.5 * s, 2), on=["engine"], opened=False)
    ax = (side, 0, 0)
    # The cast body, its cover, six cover bolts and the delivery pipe up to the block.
    p.add(turned("paint_engine", sub(c, mul(ax, 0.03 * s)), ax, [(0, 0), (0, 0.055 * s), (0.05 * s, 0.055 * s), (0.055 * s, 0.05 * s), (0.055 * s, 0)], n=28))
    p.add(turned("paint_engine", add(c, mul(ax, 0.025 * s)), ax, [(0, 0), (0, 0.048 * s), (0.012 * s, 0.048 * s), (0.016 * s, 0.03 * s), (0.016 * s, 0)], n=28))
    for k in range(6):
        t = 2 * math.pi * k / 6
        bp = add(add(c, mul(ax, 0.037 * s)), (0, 0.04 * s * math.cos(t), 0.04 * s * math.sin(t)))
        p.add(cyl("raw_steel", bp, add(bp, mul(ax, 0.008)), 0.0055, hexa=True))
        p.bolts.append(add(bp, mul(ax, 0.004)))
    pipe = [add(c, (0, 0.05 * s, 0)), add(c, (0, 0.12 * s, 0)), add(c, (-side * 0.03 * s, 0.17 * s, 0))]
    p.add(hose("raw_steel", pipe, 0.008 * s, per=4))
    p.grip = add(c, mul(ax, 0.04 * s))
    return [p]


def relief_valve(L):
    s, lo, hi = L["s"], L["lo"], L["hi"]
    cands = []
    for side in (L["oil_side"], -L["oil_side"]):
        edge = hi[0] if side > 0 else lo[0]
        for fy in (0.42, 0.3, 0.55):
            for fz in (0.35, 0.2, 0.5, 0.8):
                cands.append((edge + side * 0.006, lo[1] + fy * (hi[1] - lo[1]), lo[2] + fz * (hi[2] - lo[2])))
    c = first_clear(L, cands, (0.045 * s, 0.025 * s, 0.025 * s))
    side = 1 if c[0] > L["cx"] else -1
    ax = (side, 0, 0)
    p = Part("reliefValve", "Oil pressure relief valve", c, 0.3, on=["engine"], opened=False)
    p.add(turned("raw_steel", sub(c, mul(ax, 0.01)), ax, [(0, 0), (0, 0.013 * s), (0.026 * s, 0.013 * s), (0.026 * s, 0)], n=20))
    p.add(cyl("raw_steel", add(c, mul(ax, 0.016 * s)), add(c, mul(ax, 0.034 * s)), 0.016 * s, hexa=True))
    p.add(turned("brass", add(c, mul(ax, 0.034 * s)), ax, [(0, 0), (0, 0.009 * s), (0.006, 0.006 * s), (0.008, 0)], n=16))
    p.bolts = [add(c, mul(ax, 0.025 * s))]
    p.grip = p.bolts[0]
    return [p]


# Where a kind's sediment trap goes when beside_tank's search, which starts under her filler, finds the wrong
# thing: (head centre, the point its bracket is bolted to, the height its fuel line drops to before it runs
# forward or None). The Wayfarer's filler is on its rear quarter ahead of its tank, so the search found the body
# side and hung the trap in the rear wheel arch (the person, 15 Dec 2026: "The tank gauge should be mounted
# somewhere internal - like on the rear part of the chassis near the petrol tank - not sticking into the rear
# wheel arch"; then "it should be accessible without the need to crouch or lie down"): on the load bay's left
# side, bracketed to it, above the floor, a reach in from the tailgate and seen from it, over the tank;
# its line drops through the floor to the frame.
GAUZE_AT = {"wayfarer": ((0.83, 0.86, -2.30), (0.899, 0.876, -2.30), 0.62)}


def tank_gauze(L):
    s = L["s"]
    f = L["filler"]
    side = 1 if f[0] >= 0 else -1
    x, z = f[0] - side * 0.16, f[2] + 0.05
    # Beside her tank on the chassis, its bracket to the tank (0.8.0: 48 cm under the filler was inside the tank on
    # the Ranger, Surveyor and Carrier, so it and the fuel line's bolt were hidden; then under the tank, which the
    # person thought daft).
    at = GAUZE_AT.get(L["kind"])
    L["gauze_drop"] = at[2] if at else None
    at = at[:2] if at else beside_tank(L["kind"], f, x, z, side)
    if at is None:
        raise SystemExit("%s: nowhere beside her tank for its sediment trap" % L["kind"])
    c, to = at
    p = Part("tankGauze", "Tank gauze", c, 0.6, on=[], opened=False)
    up = (0, 1, 0)
    # The cast head bolted under the tank, the glass bowl, its clamp and the gauze inside the glass.
    p.add(turned("raw_steel", add(c, (0, 0.0, 0)), up, [(0, 0), (0, 0.032), (0.022, 0.032), (0.026, 0.024), (0.026, 0)], n=24))
    p.add(turned("glass", add(c, (0, -0.062, 0)), up, [(0, 0), (0, 0.022), (0.004, 0.028), (0.06, 0.028), (0.06, 0)], n=24))
    p.add(turned("brass", add(c, (0, -0.056, 0)), up, [(0, 0), (0, 0.012), (0.05, 0.012), (0.05, 0)], n=12))
    p.add(beam("raw_steel", add(c, (0, -0.07, 0)), add(c, (0, 0.0, 0)), 0.005, 0.064, up=(1, 0, 0)))
    p.add(cyl("raw_steel", add(c, (0, -0.074, 0)), add(c, (0, -0.064, 0)), 0.008, hexa=True))
    p.add(cyl("raw_steel", add(c, (0, 0.026, 0)), add(c, (0, 0.034, 0)), 0.012, hexa=True))
    # Its bracket: a flat strip from the head to her tank's side or end, where it is bolted.
    if length(sub(to, add(c, (0, 0.016, 0)))) > 0.01:
        p.add(beam("black_metal", add(c, (0, 0.016, 0)), to, 0.03, 0.006))
    p.bolts = [add(c, (0, -0.07, 0))]
    p.grip = add(c, (0, -0.03, 0))
    L["gauze_out"] = add(c, (-side * 0.03, 0.01, 0))
    L["side_fuel"] = side
    return [p]


def fuel_line(L):
    s, lo, hi = L["s"], L["lo"], L["hi"]
    a = L["gauze_out"]
    side = L["side_fuel"]
    lift = L["lift"]
    rail_x = side * max(0.3, min(abs(lift[0]) + 0.05, 0.42))
    y = max(0.45, min(a[1] + 0.12, lo[1] + 0.05))
    z0, z1 = min(a[2] + 0.3, lo[2] - 0.1), max(a[2] + 0.3, lo[2] - 0.1)
    for _ in range(12):
        if clear(L, (rail_x, y, (z0 + z1) / 2), (0.012, 0.012, (z1 - z0) / 2)):
            break
        y += 0.04
    pts = [add(a, (side * 0.01, 0, 0)), (rail_x, a[1] + 0.02, a[2]), (rail_x, y, a[2] + 0.3), (rail_x, y, lo[2] - 0.1), (rail_x, lift[1] - 0.02, lift[2] - 0.12), (lift[0] + side * 0.01, lift[1] - 0.03, lift[2] - 0.05)]
    if L.get("gauze_drop") is not None:
        # (Down from a trap mounted up in the body, through its floor, then in to her frame.)
        d = L["gauze_drop"]
        pts[1:2] = [(a[0] - side * 0.04, a[1] - 0.02, a[2]), (a[0] - side * 0.04, d, a[2]), (rail_x, d, a[2])]
    mid = pts[len(pts) // 2]
    p = Part("fuelLine", "Fuel line", mid, round(0.9 * s, 2), on=["tankGauze", "fuelPump"], opened=False)
    p.meets = ["injection"]  # (a lift pump on her injection pump's side)
    p.add(hose("raw_steel", pts[1:-1], 0.0045, per=8))
    p.add(hose("rubber", [pts[0], lerp(pts[0], pts[1], 0.5), add(pts[1], mul(norm(sub(pts[2], pts[1])), 0.02))], 0.0065, per=4))
    p.add(hose("rubber", [sub(pts[-2], mul(norm(sub(pts[-2], pts[-3])), 0.02)), lerp(pts[-2], pts[-1], 0.5), pts[-1]], 0.0065, per=4))
    p.bolts = [pts[0], pts[-1]]
    p.grip = mid
    return [p]


def injectors(L):
    s, lo, hi, cx, w = L["s"], L["lo"], L["hi"], L["cx"], L["w"]
    n = L["cyls"]
    top = hi[1]
    z0, z1 = lo[2] + 0.18 * (hi[2] - lo[2]), hi[2] - 0.18 * (hi[2] - lo[2])
    out = []
    for c in range(n):
        if n >= 8:
            per = n // 2
            side_, i = c % 2, c // 2
            z = z1 - (z1 - z0) * (i / max(1, per - 1))
            x = cx + (0.3 * w if side_ == 0 else -0.3 * w)
        else:
            z = z1 - (z1 - z0) * (c / max(1, n - 1)) + 0.03
            x = cx - 0.22 * w
        # (Sunk deeper in her head where her lid comes down close over it.)
        roof = max(L["glow_top"], L["ceil"](x, z, L["lo"][1], 0.03) - 0.006)
        base = (x, top - max(0.0, min(0.03, top + 0.072 - roof)), z)
        p = Part("injector%d" % c, "Injector %d" % (c + 1), base, 0.35, on=["engine"], swap="injector", fuel="diesel")
        up = (0, 1, 0)
        p.add(turned("raw_steel", sub(base, (0, 0.035, 0)), up, [(0, 0), (0, 0.0085), (0.035, 0.0085), (0.035, 0)], n=16))
        p.add(cyl("raw_steel", base, add(base, (0, 0.016, 0)), 0.012, hexa=True))
        p.add(turned("raw_steel", add(base, (0, 0.016, 0)), up, [(0, 0), (0, 0.0095), (0.04, 0.0095), (0.046, 0.007), (0.046, 0)], n=18))
        # The leak-off banjo and the delivery pipe's union stub.
        p.add(cyl("brass", add(base, (-0.012, 0.05, 0)), add(base, (0.012, 0.05, 0)), 0.006, n=12))
        p.add(cyl("raw_steel", add(base, (0, 0.03, 0)), add(base, (0.028, 0.03, 0)), 0.0045, n=10))
        p.add(cyl("raw_steel", add(base, (0.028, 0.03, 0)), add(base, (0.04, 0.03, 0)), 0.007, hexa=True))
        p.bolts = [add(base, (0, 0.008, 0))]
        p.grip = add(base, (0, 0.035, 0))
        out.append(p)
    return out


def thermostat(L):
    s, lo, hi, cx, w = L["s"], L["lo"], L["hi"], L["cx"], L["w"]
    base = (cx + 0.28 * w, hi[1], hi[2] - 0.075 * s)
    # (Sunk in her head's front where her lid or bonnet comes down close over it.)
    room = L["ceil"](base[0], base[2] + 0.04 * s, hi[1] - 0.05, 0.05 * s) - 0.008
    if room - hi[1] < 0.03 * s:
        # No room over her head at all (her lid sits on it): the housing on the head's front face instead,
        # its outlet straight forward.
        y = min(hi[1] - 0.045 * s, room - 0.035 * s)
        base = (cx + 0.28 * w, y, hi[2])
        p = Part("thermostat", "Thermostat", base, round(0.9 * s, 2), on=["engine"])
        fwd = (0, 0, 1)
        p.add(turned("paint_engine", sub(base, (0, 0, 0.01)), fwd, [(0, 0), (0, 0.034 * s), (0.012 * s, 0.034 * s), (0.018 * s, 0.026 * s), (0.04 * s, 0.026 * s), (0.04 * s, 0.022 * s), (0.075 * s, 0.022 * s), (0.075 * s, 0)], n=24))
        for k in (-1, 1):
            bp = add(base, (k * 0.028 * s, 0, 0.003 * s))
            p.add(cyl("raw_steel", bp, add(bp, (0, 0, 0.01)), 0.006, hexa=True))
            p.bolts.append(add(bp, (0, 0, 0.005)))
        p.grip = add(base, (0, 0, 0.04 * s))
        L["stat_out"] = add(base, (0, 0, 0.075 * s))
        return [p]
    base = (base[0], base[1] - max(0.0, min(0.06, base[1] + 0.066 * s + 0.024 * s - room)), base[2])
    p = Part("thermostat", "Thermostat", base, round(0.9 * s, 2), on=["engine"])
    up = (0, 1, 0)
    p.add(turned("paint_engine", sub(base, (0, 0.01, 0)), up, [(0, 0), (0, 0.042 * s), (0.012 * s, 0.042 * s), (0.018 * s, 0.03 * s), (0.04 * s, 0.03 * s), (0.04 * s, 0)], n=24))
    # The outlet elbow, bending forward to the top hose.
    bend = [add(base, (0, 0.03 * s, 0)), add(base, (0, 0.055 * s, 0.01)), add(base, (0, 0.065 * s, 0.04 * s)), add(base, (0, 0.066 * s, 0.075 * s))]
    p.add(hose("paint_engine", bend, 0.022 * s, per=4))
    for k in (-1, 1):
        bp = add(base, (k * 0.033 * s, 0.003 * s, 0))
        p.add(cyl("raw_steel", bp, add(bp, (0, 0.01, 0)), 0.006, hexa=True))
        p.bolts.append(add(bp, (0, 0.005, 0)))
    p.grip = add(base, (0, 0.05 * s, 0.02))
    L["stat_out"] = bend[-1]
    return [p]


def water_pump(L):
    s, lo, hi, cx = L["s"], L["lo"], L["hi"], L["cx"]
    fan = L["fan"]
    zf = hi[2] - 0.004
    c = (fan[0], fan[1], zf)
    fwd = (0, 0, 1)
    p = Part("waterPump", "Water pump", c, round(3.5 * s, 2), on=["engine"], under=["fan", "fanBelt"])
    # The volute against the block (mostly inside its front), the bearing boss, the pulley in front.
    p.add(turned("paint_engine", sub(c, (0, 0, 0.03)), fwd, [(0, 0), (0, 0.075 * s), (0.034, 0.075 * s), (0.04, 0.05 * s), (0.04, 0)], n=28))
    p.add(turned("paint_engine", add(c, (0, 0, 0.009)), fwd, [(0, 0), (0, 0.026 * s), (0.03, 0.022 * s), (0.03, 0)], n=20))
    L["belt_z"] = c[2] + 0.009 + 0.02
    pr = 0.06 * s
    p.add(turned("raw_steel", add(c, (0, 0, 0.023)), fwd, [(0, 0), (0, pr), (0.002, pr), (0.007, pr - 0.009), (0.008, pr - 0.009), (0.013, pr), (0.015, pr), (0.015, 0)], n=32))
    # The inlet spigot for the bottom hose, low on her side.
    # (On the side away from her dynamo, so the hose clears the belt.)
    sg = -1 if L["chg"][0] > c[0] else 1
    inl = add(c, (sg * 0.06 * s, -0.045 * s, -0.04))
    p.add(cyl("paint_engine", inl, add(inl, (sg * 0.05 * s, -0.01 * s, 0)), 0.02 * s, n=16))
    L["pump_in"] = add(inl, (sg * 0.048 * s, -0.01 * s, 0))
    L["pump_side"] = sg
    L["pump_pulley"] = (c[0], c[1], pr)
    for k in range(4):
        t = math.pi / 4 + k * math.pi / 2
        bp = add(c, (0.062 * s * math.cos(t), 0.062 * s * math.sin(t), 0.004))
        p.bolts.append(bp)
    p.grip = add(c, (0, 0, 0.03))
    return [p]


def fan_belt(L):
    s, lo, hi, cx = L["s"], L["lo"], L["hi"], L["cx"]
    z = L["belt_z"]
    px, py, pr = L["pump_pulley"]
    crank = (cx, lo[1] + 0.18 * (hi[1] - lo[1]), 0.075 * s)
    ch = L["chg"]
    dyn = (ch[0], ch[1], 0.04 * s)
    pulleys = [(px, py, pr), (crank[0], crank[1], crank[2]), dyn]
    # The belt's centre line round the three pulleys: their convex hull of circles, sampled.
    cen = (sum(p[0] for p in pulleys) / 3, sum(p[1] for p in pulleys) / 3)
    pts = []
    for k in range(120):
        t = 2 * math.pi * k / 120
        d = (math.cos(t), math.sin(t))
        # The support point of the hull in direction d: the pulley that reaches furthest that way.
        best = max(pulleys, key=lambda q: q[0] * d[0] + q[1] * d[1] + q[2])
        pts.append((best[0] + d[0] * best[2], best[1] + d[1] * best[2], z))
    # (Thin out repeats where one pulley holds a run of directions: keep them, they are its arc.)
    p = Part("fanBelt", "Fan belt", (cen[0], cen[1], z), round(0.25 * s, 2), fixing="hand", on=["engine"], under=["fan"])
    p.meets = ["charging"]
    tw, bw, hh = 0.0065 * s, 0.003 * s, 0.008 * s
    shape = [(-hh / 2, -bw), (hh / 2, -tw), (hh / 2, tw), (-hh / 2, bw)]
    # Section: u radial (outward from the pulleys), v along her length (z).
    path = pts
    verts, faces = [], []
    m = len(path)
    for i in range(m):
        a, b = path[i - 1], path[(i + 1) % m]
        t = norm(sub(b, a))
        out = norm(cross(t, (0, 0, 1)))
        out = (-out[0], -out[1], 0) if dot(out, sub(path[i], (cen[0], cen[1], z))) < 0 else out
        for (u, v) in shape:
            verts.append(add(path[i], add(mul(out, u + hh / 2), (0, 0, v))))
    n = len(shape)
    for i in range(m):
        i1 = (i + 1) % m
        for k in range(n):
            k1 = (k + 1) % n
            faces.append([i * n + k, i * n + k1, i1 * n + k1, i1 * n + k])
    p.add(Piece("rubber", verts, faces, smooth=True))
    p.grip = path[0]
    p.bolts = [path[len(path) // 4]]
    L["pulleys"] = pulleys
    return [p]


def hoses(L):
    s, lo, hi = L["s"], L["lo"], L["hi"]
    rlo, rhi = L["rlo"], L["rhi"]
    r = 0.022 * s
    a = L["stat_out"]
    F = L["P"].get("fan", {}).get("bounds")
    fan_top = F["max"][1] if F else -9
    fan_low = F["min"][1] if F else 9
    fan_front = F["max"][2] if F else rlo[2] - 0.06
    rin = (a[0], min(rhi[1] - r - 0.012, max(rhi[1] - 0.09 * s, fan_top + r + 0.015)), rlo[2] - 0.006)
    rin = (rin[0], min(rin[1], L["ceil"](rin[0], rin[2] - 0.05, rlo[1], r) - r - 0.01, a[1]), rin[2])
    top_pts = [add(a, (0, 0, -0.012)), add(a, (0, 0, 0.02)), lerp(add(a, (0, 0, 0.02)), add(rin, (0, 0, -0.03)), 0.5), add(rin, (0, 0, -0.03)), add(rin, (0, 0, 0.0))]
    top = Part("hoseTop", "Top hose", top_pts[2], round(0.6 * s, 2), fixing="screws", on=["engine", "radiator"])
    top.add(hose("rubber", top_pts, r))
    top.add(clip_band(top_pts[1], (0, 0, 1), r))
    top.add(clip_band(add(rin, (0, 0, -0.018)), (0, 0, 1), r))
    top.bolts = [add(top_pts[1], (0, r + 0.008, 0)), add(rin, (0, r + 0.008, -0.018))]
    top.grip = top_pts[2]
    top.meets = ["thermostat"]
    b = L["pump_in"]
    sg = L["pump_side"]
    rout = (rhi[0] - 0.12 * s if sg > 0 else rlo[0] + 0.12 * s, rlo[1] + 0.08 * s, rlo[2] - 0.006)
    # Out sideways off the pump's spigot, down under her fan, forward, and up into the radiator's bottom.
    ylow = min(b[1] - 0.03, fan_low - r - 0.015, rout[1])
    zrise = max(b[2] + 0.06, min(rout[2] - 0.04, (fan_front + rlo[2]) / 2))
    bx = b[0] + sg * 0.05 * s
    bot_pts = [sub(b, (sg * 0.012, 0, 0)), add(b, (sg * 0.015, 0, 0)), (bx, (b[1] + ylow) / 2, b[2]), (bx, ylow, b[2] + 0.01),
               (rout[0], ylow, zrise - 0.03), (rout[0], rout[1], zrise), add(rout, (0, 0, -0.035)), add(rout, (0, 0, 0.0))]
    bot = Part("hoseBottom", "Bottom hose", bot_pts[4], round(0.7 * s, 2), fixing="screws", on=["engine", "radiator"], opened=False)
    bot.add(hose("rubber", bot_pts, r))
    bot.add(clip_band(bot_pts[1], (sg, 0, 0), r))
    bot.add(clip_band(add(rout, (0, 0, -0.025)), (0, 0, 1), r))
    bot.bolts = [add(bot_pts[1], (0, r + 0.008, 0)), add(rout, (0, r + 0.008, -0.025))]
    bot.grip = bot_pts[4]
    bot.meets = ["waterPump"]
    return [top, bot]


def ignition(L):
    """A petrol engine's: the coil, the distributor and its cap, rotor, points and condenser, the plug leads."""
    s, lo, hi, cx, w = L["s"], L["lo"], L["hi"], L["cx"], L["w"]
    P = L["P"]
    side = -1 if (P.get("plug0", {}).get("pivot", [cx - 1])[0] < cx) else 1
    edge = lo[0] if side < 0 else hi[0]
    up = (0, 1, 0)
    out = []
    # The distributor: a body low on her side, its shaft up, the cap on top.
    db = (edge + side * 0.045, hi[1] - 0.2, lo[2] + 0.62 * (hi[2] - lo[2]))
    d = Part("distributor", "Distributor", db, 1.6, on=["engine"], fuel="petrol")
    d.add(turned("raw_steel", sub(db, (0, 0.05, 0)), up, [(0, 0), (0, 0.016), (0.05, 0.016), (0.055, 0.03), (0.1, 0.03), (0.1, 0)], n=24))
    d.add(beam("raw_steel", add(db, (-side * 0.03, -0.035, 0)), add(db, (-side * 0.055, -0.035, 0)), 0.03, 0.008))
    d.bolts = [add(db, (-side * 0.045, -0.03, 0))]
    d.grip = add(db, (0, 0.0, 0))
    out.append(d)
    ctop = add(db, (0, 0.05, 0))
    cond = Part("condenser", "Condenser", add(db, (0, 0.0, 0.04)), 0.06, fixing="screws", on=["distributor"], fuel="petrol")
    cond.add(cyl("raw_steel", add(db, (0, -0.02, 0.04)), add(db, (0, 0.012, 0.04)), 0.009, n=14))
    cond.add(beam("raw_steel", add(db, (0, -0.004, 0.031)), add(db, (0, -0.004, 0.024)), 0.003, 0.014, up=(1, 0, 0)))
    cond.bolts = [add(db, (0, 0.013, 0.04))]
    cond.grip = cond.pivot
    out.append(cond)
    pts = Part("points", "Contact points", add(ctop, (0, 0.006, 0)), 0.03, fixing="screws", on=["distributor"], under=["distCap", "rotor"], fuel="petrol")
    pts.add(box("raw_steel", add(ctop, (-0.02, 0.001, -0.006)), add(ctop, (0.012, 0.004, 0.006))))
    pts.add(cyl("raw_steel", add(ctop, (0.012, 0.004, 0)), add(ctop, (0.012, 0.012, 0)), 0.0025, n=8))
    pts.bolts = [add(ctop, (-0.012, 0.006, 0))]
    pts.grip = pts.pivot
    out.append(pts)
    rot = Part("rotor", "Rotor arm", add(ctop, (0, 0.03, 0)), 0.02, fixing="hand", on=["distributor"], under=["distCap"], fuel="petrol")
    rot.add(turned("ceramic", add(ctop, (0, 0.014, 0)), up, [(0, 0), (0, 0.008), (0.02, 0.008), (0.02, 0)], n=14))
    rot.add(beam("ceramic", add(ctop, (0, 0.03, 0)), add(ctop, (0.022, 0.03, 0)), 0.008, 0.006))
    rot.add(beam("brass", add(ctop, (0.006, 0.0345, 0)), add(ctop, (0.024, 0.0345, 0)), 0.004, 0.0015))
    rot.grip = add(ctop, (0, 0.03, 0))
    rot.bolts = [rot.grip]
    out.append(rot)
    cap = Part("distCap", "Distributor cap", add(ctop, (0, 0.04, 0)), 0.18, fixing="hand", on=["distributor"], fuel="petrol")
    # The cap: a dome over the rotor, the king tower in the middle and a tower per lead round it.
    cap.add(turned("ceramic", add(ctop, (0, 0.002, 0)), up, [(0, 0), (0, 0.04), (0.004, 0.041), (0.04, 0.038), (0.052, 0.028), (0.056, 0.0)], n=28))
    towers = []
    ncy = L["cyls"]
    for k in range(ncy):
        t = 2 * math.pi * k / ncy
        tp = add(ctop, (0.024 * math.cos(t), 0.046, 0.024 * math.sin(t)))
        cap.add(turned("ceramic", sub(tp, (0, 0.004, 0)), up, [(0, 0), (0, 0.0075), (0.02, 0.0075), (0.02, 0)], n=12))
        towers.append(add(tp, (0, 0.014, 0)))
    king = add(ctop, (0, 0.056, 0))
    cap.add(turned("ceramic", sub(king, (0, 0.004, 0)), up, [(0, 0), (0, 0.008), (0.018, 0.008), (0.018, 0)], n=12))
    for k in (-1, 1):
        cl = add(ctop, (k * 0.042, -0.004, 0))
        cap.add(beam("raw_steel", add(cl, (0, -0.03, 0)), add(cl, (0, 0.012, 0)), 0.006, 0.0015, up=(0, 0, 1)))
    cap.bolts = [add(ctop, (0.042, 0.0, 0)), add(ctop, (-0.042, 0.0, 0))]
    cap.grip = king
    out.append(cap)
    # The coil on its bracket on the block, near the distributor, and its king lead.
    # (If her air filter is on this side, the coil goes on the other side of the block, its lead over the top.)
    cside = -side if L["air_side"] == side else side
    cedge = lo[0] if cside < 0 else hi[0]
    cb = (cedge + cside * 0.04, hi[1] - 0.06, lo[2] + 0.3 * (hi[2] - lo[2]))
    coil = Part("coil", "Ignition coil", cb, 1.2, on=["engine"], fuel="petrol")
    coil.add(turned("black_metal", sub(cb, (0, 0.06, 0)), up, [(0, 0), (0, 0.028), (0.11, 0.028), (0.115, 0.022), (0.115, 0)], n=24))
    coil.add(turned("ceramic", add(cb, (0, 0.055, 0)), up, [(0, 0), (0, 0.016), (0.02, 0.01), (0.022, 0)], n=16))
    coil.add(turned("raw_steel", sub(cb, (0, 0.03, 0)), up, [(0, 0), (0, 0.031), (0.016, 0.031), (0.016, 0)], n=24))
    coil.add(beam("raw_steel", add(cb, (-cside * 0.03, -0.022, 0)), add(cb, (-cside * 0.05, -0.022, 0)), 0.03, 0.016))
    for k in (-1, 1):
        coil.add(cyl("brass", add(cb, (k * 0.014, 0.052, 0.012)), add(cb, (k * 0.014, 0.062, 0.012)), 0.003, n=8))
    coil.bolts = [add(cb, (-cside * 0.045, -0.022, 0))]
    coil.grip = cb
    coil.meets = ["distCap"]
    out.append(coil)
    # The king lead (part of the coil: it comes with it) and a lead from each tower to its plug.
    over = min(max(cb[1] + 0.11, king[1] + 0.05, hi[1] + 0.1), L["cap"] - 0.012)
    kl = [add(cb, (0, 0.075, 0)), (cb[0], over, cb[2] + 0.03), lerp((cb[0], over, cb[2]), (king[0], over, king[2]), 0.5), (king[0], over, king[2]), add(king, (0, 0.012, 0))]
    coil.add(hose("rubber", kl, 0.0035, per=5))
    for c in range(ncy):
        plug = P.get("plug%d" % c)
        if not plug:
            continue
        pv = plug["pivot"]
        ptop = (pv[0], plug["bounds"]["max"][1] + 0.004, pv[2])
        tw = towers[c % len(towers)]
        mid = lerp(add(ptop, (0, 0.06, 0)), add(tw, (0, 0.06, 0)), 0.5)
        mid = (mid[0], min(mid[1], L["ceil"](mid[0], mid[2], hi[1] - 0.05, 0.02) - 0.012), mid[2])
        up1 = min(0.03, L["ceil"](ptop[0], ptop[2], ptop[1], 0.01) - 0.01 - ptop[1])
        # (Every bend kept under her lid or bonnet, the tower's too: the Scout's lid sits low over her cap.)
        up2 = min(0.035, L["ceil"](tw[0], tw[2], tw[1], 0.02) - 0.012 - tw[1])
        mid = (mid[0], min(mid[1], L["ceil"](mid[0], mid[2], hi[1] - 0.05, 0.06) - 0.016), mid[2])
        lead_pts = [add(ptop, (0, -0.012, 0)), add(ptop, (0, max(0.0, up1), 0)), mid, add(tw, (0, max(0.008, up2), 0)), sub(tw, (0, 0.006, 0))]
        lp = Part("lead%d" % c, "Plug lead %d" % (c + 1), lead_pts[2], 0.05, fixing="hand", on=["distCap", "plug%d" % c], swap="lead", fuel="petrol")
        lp.add(hose("rubber", lead_pts, 0.0035, per=6))
        lp.add(turned("rubber", add(ptop, (0, -0.02, 0)), up, [(0, 0), (0, 0.009), (0.03, 0.007), (0.03, 0)], n=12))
        lp.grip = lead_pts[2]
        lp.bolts = [lp.grip]
        out.append(lp)
    return out


def ceiling_of(kind, v):
    """Her covers' undersides (bonnet, lid, cab, grille, wings) over a point: f(x, z, y0, r) -> the lowest
    glTF y above y0 of any of them over a disc of radius r round (x, z) (9 if none). Ray casts in Blender."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    verts, polys = [], []
    for p in v["parts"]:
        if p.get("addon") or not p.get("file") or not p["id"].startswith(COVERS + ("grille",)):
            continue
        path = os.path.join(VEH, kind, p["file"])
        if not os.path.exists(path):
            continue
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        for o in set(bpy.data.objects) - before:
            if o.type == "MESH":
                base = len(verts)
                off = to_blender(p["pivot"])
                mw = o.matrix_world
                verts += [(mw @ q.co) + Vector(off) if o.parent is None else (mw @ q.co) for q in o.data.vertices]
                polys += [tuple(base + i for i in f.vertices) for f in o.data.polygons]
        for o in set(bpy.data.objects) - before:
            bpy.data.objects.remove(o, do_unlink=True)
    if not polys:
        return lambda x, z, y0, r=0.0: 9.0
    tree = BVHTree.FromPolygons(verts, polys)

    def ceil(x, z, y0, r=0.0):
        low = 9.0
        for dx, dz in [(0, 0)] + [(r * math.cos(t), r * math.sin(t)) for t in [k * math.pi / 4 for k in range(8)]] * (r > 0):
            hit = tree.ray_cast(Vector(to_blender((x + dx, y0, z + dz))), Vector((0, 0, 1)), 3.0)
            if hit[0] is not None:
                low = min(low, hit[0].z)
        return low
    return ceil


def build_kind(kind):
    v, sim, works = load_kind(kind)
    if sim.get("trailer") or not any(p["id"] == "engine" for p in v["parts"]):
        return None, None
    L = layout(kind, v, sim, works)
    L["ceil"] = ceiling_of(kind, v)
    L["glow_top"] = max([p["bounds"]["max"][1] for p in v["parts"] if p["id"].startswith(("glow", "plug")) and p.get("bounds") and not p.get("addon")] or [9.0])
    parts = []
    parts += air_filter(L)
    parts += intake_hose(L)
    parts += oil_pump(L)
    parts += relief_valve(L)
    parts += tank_gauze(L)
    parts += fuel_line(L)
    if not L["petrol"]:
        parts += injectors(L)
    parts += thermostat(L)
    parts += water_pump(L)
    parts += fan_belt(L)
    parts += hoses(L)
    if L["petrol"]:
        parts += ignition(L)
    return parts, L


# ---------------------------------------------------------------------------------------------
# Z-fighting: no two faces of different pieces on one plane overlapping (as the vehicles' exporter checks).

def face_normal(pts):
    n = (0.0, 0.0, 0.0)
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        n = add(n, ((a[1] - b[1]) * (a[2] + b[2]), (a[2] - b[2]) * (a[0] + b[0]), (a[0] - b[0]) * (a[1] + b[1])))
    return n


def area2(poly):
    return 0.5 * sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))


def clip(subject, clipper):
    out = subject
    for i in range(len(clipper)):
        a, b = clipper[i], clipper[(i + 1) % len(clipper)]
        inp, out = out, []
        if not inp:
            break
        side_ = lambda p: (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
        for j in range(len(inp)):
            p, q = inp[j], inp[(j + 1) % len(inp)]
            sp, sq = side_(p), side_(q)
            if sp >= 0:
                out.append(p)
            if (sp >= 0) != (sq >= 0):
                t = sp / (sp - sq)
                out.append((p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])))
    return out


def z_fighting(parts, min_area=2e-5, tol=3e-4):
    faces = []
    for pi, part in enumerate(parts):
        for ki, piece in enumerate(part.pieces):
            for f in piece.faces:
                pts = [piece.verts[i] for i in f]
                n = face_normal(pts)
                a = length(n) / 2
                if a < min_area:
                    continue
                n = norm(n)
                faces.append(((pi, ki), n, dot(n, pts[0]), pts))
    bins = {}
    for i, (_, n, d, _) in enumerate(faces):
        bins.setdefault((round(n[0], 2), round(n[1], 2), round(n[2], 2), round(d / tol)), []).append(i)
    found = []
    for key, idx in bins.items():
        cand = list(idx)
        for dd in (-1, 1):
            cand += [j for j in bins.get((key[0], key[1], key[2], key[3] + dd), []) if j > max(idx)]
        for i in idx:
            for j in cand:
                if j <= i:
                    continue
                (pa, n1, d1, p1), (pb, n2, d2, p2) = faces[i], faces[j]
                if pa == pb or dot(n1, n2) < 0.9995 or abs(d1 - d2) > tol:
                    continue
                ax = max(range(3), key=lambda k: abs(n1[k]))
                u, v = [k for k in range(3) if k != ax]
                A = [(p[u], p[v]) for p in p1]
                B = [(p[u], p[v]) for p in p2]
                if area2(A) < 0: A = A[::-1]
                if area2(B) < 0: B = B[::-1]
                ov = clip(A, B)
                if len(ov) >= 3 and abs(area2(ov)) >= min_area:
                    found.append((parts[pa[0]].id, pa[1], parts[pb[0]].id, pb[1]))
    return found


# ---------------------------------------------------------------------------------------------
# Into Blender and out as glTF.

def to_blender(p):
    return (p[0], -p[2], p[1])


def material(tag):
    m = bpy.data.materials.get(tag)
    if m:
        return m
    finish, paintable, col, metal, rough = TAGS[tag]
    m = bpy.data.materials.new(tag)
    if not m.node_tree:
        m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (col[0], col[1], col[2], 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    if tag == "glass":
        try:
            b.inputs["Transmission Weight"].default_value = 0.9
        except KeyError:
            pass
    return m


def make_object(part, name=None):
    verts, faces, tags, smooth, uvs = [], [], [], [], []
    tag_list = sorted({pc.tag for pc in part.pieces})
    for pc in part.pieces:
        base = len(verts)
        verts += [to_blender(sub(v, part.pivot)) for v in pc.verts]
        for f in pc.faces:
            faces.append([base + i for i in f])
            tags.append(tag_list.index(pc.tag))
            smooth.append(pc.smooth)
            pts = [pc.verts[i] for i in f]
            n = norm(face_normal(pts))
            ax = max(range(3), key=lambda k: abs(n[k]))
            uu, vv = [k for k in range(3) if k != ax]
            uvs.append([(p[uu] * 4, p[vv] * 4) for p in pts])
    me = bpy.data.meshes.new(name or part.id)
    me.from_pydata(verts, [], faces)
    me.update()
    for t in tag_list:
        me.materials.append(material(t))
    me.polygons.foreach_set("material_index", tags)
    me.polygons.foreach_set("use_smooth", smooth)
    me.uv_layers.new(name="UVMap")
    me.color_attributes.new(name="Col", type="BYTE_COLOR", domain="CORNER")
    uv = me.uv_layers["UVMap"]
    ca = me.color_attributes["Col"]
    flat_uv, flat_col = [], []
    for pi_, poly in enumerate(me.polygons):
        for k in range(poly.loop_total):
            flat_uv += uvs[pi_][k]
            flat_col += (1.0, 1.0, 1.0, 1.0)
    uv.data.foreach_set("uv", flat_uv)
    ca.data.foreach_set("color", flat_col)
    me.color_attributes.active_color = ca
    me.validate()
    ob = bpy.data.objects.new(name or part.id, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def export(objs, path):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    kw = dict(filepath=path, export_format="GLB", use_selection=True, export_yup=True, export_apply=True,
              export_materials="EXPORT", export_texcoords=True, export_normals=True, export_cameras=False,
              export_lights=False, export_extras=False)
    try:
        bpy.ops.export_scene.gltf(export_vertex_color="ACTIVE", **kw)
    except TypeError:
        bpy.ops.export_scene.gltf(export_colors=True, **kw)


def r4(v):
    return [round(x, 4) for x in v]


def entry(part):
    pts = [v for pc in part.pieces for v in pc.verts]
    e = {
        "id": part.id, "label": part.label, "pivot": r4(part.pivot),
        "bounds": {"min": r4([min(p[k] for p in pts) for k in range(3)]), "max": r4([max(p[k] for p in pts) for k in range(3)])},
        "triangles": sum(len(f) - 2 for pc in part.pieces for f in pc.faces),
        "surfaces": [{"tag": t, "finish": TAGS[t][0], "paintable": TAGS[t][1], "color": list(TAGS[t][2]), "metallic": TAGS[t][3], "roughness": TAGS[t][4]}
                     for t in sorted({pc.tag for pc in part.pieces})],
        "fixing": part.fixing, "mass": part.mass,
        "grip": r4(sub(part.grip or part.pivot, part.pivot)),
        "bolts": [r4(sub(b, part.pivot)) for b in (part.bolts or [part.pivot])],
        "on": part.on, "under": part.under, "open": part.open,
    }
    if part.swap:
        e["swap"] = part.swap
    if part.fuel:
        e["fuel"] = part.fuel
    return e


COVERS = ("bonnet", "lid", "roof", "cab", "door", "screen", "wing", "innerWing", "mirror", "headboard", "hoops", "upg_", "load", "bed",
          "tailgate", "grille", "rearWing", "scuttle", "body", "seat", "canopy", "hood", "panel", "deck", "side")


def import_context(kind, mine):
    """The rest of her as she is (for the render only): everything but what covers her engine."""
    objs = []
    v = json.load(open(os.path.join(VEH, kind, "vehicle.json")))
    for p in v["parts"]:
        if p["id"] in mine or p.get("addon") or p.get("maker") or not p.get("file") or not os.path.exists(os.path.join(VEH, kind, p["file"])):
            continue
        cover = p["id"].startswith(COVERS)
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(VEH, kind, p["file"]))
        for o in set(bpy.data.objects) - before:
            if o.parent is None:
                o.location = to_blender(p["pivot"])
            o["di_part"] = p["id"]
            o["di_cover"] = cover
            if cover:
                o.hide_render = True
            objs.append(o)
    return objs


def clashes(kind, parts, objs):
    """Faces of a new part cutting through her existing parts (or each other): (new part, other, faces)."""
    from mathutils.bvhtree import BVHTree
    ctx = import_context(kind, set(o.name for o in objs))
    bpy.context.view_layer.update()

    def tree(o):
        mw = o.matrix_world
        return BVHTree.FromPolygons([mw @ v.co for v in o.data.vertices], [tuple(f.vertices) for f in o.data.polygons])
    trees = [(o.name, tree(o)) for o in objs]
    others = [(str(o.get("di_part", o.name)), tree(o)) for o in ctx if o.type == "MESH"] + trees
    out = []
    by = {q.id: q for q in parts}
    seen = set()
    for p, (name, t) in zip(parts, trees):
        for oname, ot in others:
            q = by.get(oname)
            near = set(p.on + p.under + p.meets) | (set(q.on + q.under + q.meets) if q else set())
            if "engine" in near:   # her engine split into pieces (the leaks stage): sitting on the engine is sitting on them
                near |= {"cylinderHead", "rockerCover", "sump"}
            if oname == name or oname in near or name in near or (oname, name) in seen or oname.startswith(("fixtures", "fixed", "shell")):
                continue
            seen.add((name, oname))
            n = len(t.overlap(ot))
            if n:
                out.append((name, oname, n))
    return out, ctx


def render(kind, L, objs, out_dir, ctx=None):
    ctx = ctx if ctx is not None else import_context(kind, set(o.name for o in objs))
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 24
    sc.render.resolution_x, sc.render.resolution_y = 1200, 800
    world = bpy.data.worlds.new("sky")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.6, 0.65, 0.7, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 1.0
    sc.world = world
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.0
    sun.rotation_euler = (math.radians(40), math.radians(15), math.radians(30))
    sc.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = 35
    sc.collection.objects.link(cam)
    sc.camera = cam
    lo, hi = L["lo"], L["hi"]
    c = to_blender(((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2))
    size = max(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2])

    def shot(dirn, suffix):
        loc = add(c, mul(norm(dirn), size * 2.1))
        cam.location = loc
        d = sub(c, loc)
        cam.rotation_euler = (math.atan2(math.hypot(d[0], d[1]), -d[2]), 0, math.atan2(d[1], d[0]) - math.pi / 2)
        sc.render.filepath = os.path.join(out_dir, "%s_%s.png" % (kind, suffix))
        bpy.ops.render.render(write_still=True)

    # Blender frame: glTF (x, y, z) is (x, -z, y): her front is Blender -y.
    shot((1.0, -1.2, 0.9), "front_left")
    shot((-1.0, -1.2, 0.7), "front_right")
    shot((1.4, 0.4, 0.6), "left")
    shot((-1.4, 0.4, 0.6), "right")
    shot((1.3, 0.2, -0.5), "under_left")
    # Her front with the radiator, fan and what is in front of them out of the way: the belt and the pump.
    for o in ctx:
        if str(o.get("di_part", "")).startswith(("fan", "radiator", "bumper", "grille", "winch")):
            o.hide_render = True
    shot((0.15, -1.6, 0.25), "front")
    for o in ctx:
        bpy.data.objects.remove(o, do_unlink=True)


def main(argv):
    render_dir = None
    if "--render" in argv:
        render_dir = argv[argv.index("--render") + 1]
        argv = [a for a in argv if a not in ("--render", render_dir)]
        os.makedirs(render_dir, exist_ok=True)
    only = None
    if "--only" in argv:
        only = set(argv[argv.index("--only") + 1].split(","))
        argv = [a for a in argv if a not in ("--only", argv[argv.index("--only") + 1])]
    index = json.load(open(os.path.join(VEH, "index.json")))
    kinds = argv or sorted(index["kinds"])
    manifest_path = os.path.join(VEH, "engine_parts.json")
    manifest = json.load(open(manifest_path)) if os.path.exists(manifest_path) else {"_note": "", "kinds": {}}
    manifest["_note"] = ("The engine's smaller parts of fault-finding stage D3 (Docs/EngineFaults.md), as Tools/vehicles/blender/engine_parts.py "
                         "made them in Blender: each part's pivot, bounds, triangles, surfaces, fixings and bolts (vehicle.json's frame). "
                         "Tools/vehicles/engine_parts.py writes them into each kind's vehicle.json, slots and the parts book.")
    bad = 0
    for kind in kinds:
        if kind not in index["kinds"] or not os.path.exists(os.path.join(SIM, kind + ".json")):
            continue
        parts, L = build_kind(kind)
        if parts is None:
            continue
        fights = z_fighting(parts)
        for f in fights:
            print("%s: z-fighting: %s piece %d with %s piece %d" % (kind, f[0], f[1], f[2], f[3]))
        bad += len(fights)
        if only:
            keep = {e["id"]: e for e in manifest["kinds"].get(kind, [])}
            parts = [p for p in parts if p.id in only]
            mine = {p.id: entry(p) for p in parts}
        bpy.ops.wm.read_factory_settings(use_empty=True)
        objs = []
        for p in parts:
            ob = make_object(p)
            objs.append(ob)
            export([ob], os.path.join(VEH, kind, "parts", p.id + ".glb"))
        if only:
            manifest["kinds"][kind] = [mine.get(i, e) for i, e in keep.items()]
        else:
            manifest["kinds"][kind] = [entry(p) for p in parts]
        print("%s: %d parts, %d triangles" % (kind, len(parts), sum(e["triangles"] for e in manifest["kinds"][kind])))
        for o, p in zip(objs, parts):
            o.location = to_blender(p.pivot)
        found, ctx = clashes(kind, parts, objs)
        for f in found:
            print("%s: clash: %s cuts %s (%d faces)" % (kind, f[0], f[1], f[2]))
        if render_dir:
            render(kind, L, objs, render_dir, ctx)
    manifest["kinds"] = dict(sorted(manifest["kinds"].items()))
    with open(manifest_path, "w") as f:
        json.dump(manifest, f, indent=1)
        f.write("\n")
    if bad:
        print("FAILED: %d faces would z-fight" % bad)
        sys.exit(1)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)

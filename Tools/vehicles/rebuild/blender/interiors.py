"""Fit a truck's cab with its 1970s interior (the person, 7 Dec 2026; Docs/CabInteriors.md).

Each cab gets the style of a real kind of 1970s military vehicle (Data/Vehicles/interiors.json: a Land
Rover-like Scout, a Bedford-like Ranger, a US-like Wayfarer and Surveyor, Soviet-like Carrier and Colossus,
a British heavy wrecker's Drover, a tracked carrier's Thane). Reference only: nothing is copied from a
photograph or a maker; the shapes are made here from the kit (kit_cab.py) in the rebuild's style.

What it does to Data/Vehicles/<kind>:
  fixtures.glb    Dead Iron's flat steering wheel, switch blocks and dial rims taken out; the style's wheel,
                  dial bezels, switch bushes, warning lamps, data plates, shift plate, labels and the
                  switches the game doesn't work ("INOP" sticker under each, the person's rule) put in.
  lever_<id>.glb  every lever's knob in the style (its own colour kept: players know the levers by it), and
                  a lever mesh of its own for each dash switch, knob and button (master, lamps, cab light,
                  wipers, work lights, stop, starter), which the truck turns, flicks, pulls and presses as
                  it is set (Sim/Dash/Levers: "notch" with "switch": true, and "pull").
  vehicle.json    the new switch levers, and the parts' surfaces.

    python3 Tools/vehicles/rebuild/blender/interiors.py scout          (needs pip bpy; ~1 min a truck)
    python3 Tools/vehicles/rebuild/finish_vehicle.py scout              (measures the meshes again)

Run it again after a truck's own Blender script rewrites `fixtures` or its levers: it finds Dead Iron's
pieces (or its own, from a run before) by where they are, takes them out, and fits the style afresh.
"""
import json
import math
import os
import sys

import bpy  # noqa: F401 (first: it makes bmesh and mathutils importable)
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import kit_cab as K  # noqa: E402
import kit_vehicle as kv  # noqa: E402
from kit_shapes import Part  # noqa: E402
from meshes import load_mesh  # noqa: E402

ROOT = kv.ROOT
DATA = os.path.join(ROOT, "Data")
STYLE_FILE = os.path.join(DATA, "Vehicles", "interiors.json")

# The new surfaces (Data/Vehicles/index.json; Tools/ue_build_vehicle_materials.py draws them):
NEW_TAGS = ("bakelite", "alu_plate", "label_white", "knob_red", "bakelite_worn", "label_faded")
# Every tag a fitted cab may use, in slot order.
CAB_TAGS = ["black_metal", "raw_steel", "chrome", "rubber", "paint", "bakelite", "alu_plate", "label_white", "knob_red",
            "bakelite_worn", "label_faded",
            "lamp_red", "lamp_amber", "lamp_lens", "glass", "paint_trim", "brass"]
# Dash switches that get a moving mesh of their own (cabs.json ids).
SWITCHES = ("master", "lamps", "cabLight", "wipers", "workLights", "stop", "starter")
LABEL = {"master": "MASTER", "lamps": "LIGHTS", "cabLight": "CAB LT", "wipers": "WIPER", "workLights": "WORK LT",
         "stop": "STOP", "starter": "START"}


def cab_to_veh(p):
    """cabs.json / works.json (x right, -z forward) to vehicle.json (glTF: x left, z forward)."""
    return Vector((-p[0], p[1], -p[2]))


def veh_to_cab(p):
    return [round(-p[0], 4), round(p[1], 4), round(-p[2], 4)]


# ---- the cab's surfaces, for finding the dash ----------------------------------------------------------------

class Surfaces:
    """Her parts near the cab as one BVH (design frame), for rays from the driver's eye."""

    def __init__(self, kind, v, centre, extra=None, skip=()):
        Vs, Fs, base = [], [], 0
        d = os.path.join(DATA, "Vehicles", kind)
        for p in v["parts"]:
            if p["id"] in skip or not p.get("file") or p.get("instances") or p.get("onPlates"):
                continue
            b = p.get("bounds")
            if b and (any(b["min"][k] > centre[k] + 1.8 for k in range(3)) or any(b["max"][k] < centre[k] - 1.8 for k in range(3))):
                continue
            path = os.path.join(d, p["file"])
            if not os.path.exists(path):
                continue
            m = load_mesh(path)
            Vs.append(m.V + np.array(p["pivot"]))
            Fs.append(m.F + base)
            base += len(m.V)
        for (V, F) in (extra or []):
            Vs.append(V)
            Fs.append(F + base)
            base += len(V)
        V = np.concatenate(Vs) if Vs else np.zeros((0, 3))
        F = np.concatenate(Fs) if Fs else np.zeros((0, 3), dtype=int)
        self.bvh = BVHTree.FromPolygons([tuple(x) for x in V], [tuple(int(i) for i in f) for f in F], epsilon=0.0)

    def ray(self, o, d, far=3.0):
        loc, nrm, _i, dist = self.bvh.ray_cast(Vector(o), Vector(d).normalized(), far)
        return (loc, nrm, dist) if loc is not None else None

    def face_at(self, eye, at, near=0.06):
        """Where a look from the eye at `at` meets the dash near it: (point, outward normal)."""
        d = (Vector(at) - Vector(eye))
        h = self.ray(eye, d, d.length + 0.25)
        if h and (h[0] - Vector(at)).length < near:
            n = h[1] if h[1].dot(d) < 0 else -h[1]
            return h[0], n.normalized()
        # (looked at from in front of it, a little way out)
        n0 = (Vector(eye) - Vector(at)).normalized()
        h = self.ray(Vector(at) + n0 * 0.08, -n0, 0.2)
        if h and (h[0] - Vector(at)).length < near * 1.5:
            n = h[1] if h[1].dot(n0) > 0 else -h[1]
            return h[0], n.normalized()
        return None


# ---- fixtures: take out the old pieces ----------------------------------------------------------------------

def components_of(ob):
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bm.faces.ensure_lookup_table()
    out = []
    for comp in kv.components(bm):
        pts = [kv.d_of(vv.co, [0, 0, 0]) for f in comp for vv in f.verts]
        out.append(pts)
    bm.free()
    return out


def old_piece_rules(cab, works, styled):
    """keep(tag, points) for fixtures' pieces: False for the old wheel, switch blocks, dial rims, and a
    previous run's fittings (by their places)."""
    wheel = cab.get("steering")
    rules = []
    if wheel:
        c = cab_to_veh(wheel["centre"])
        t = wheel["tilt"]
        f = Vector((0, -math.sin(t), -math.cos(t)))
        r = wheel["radius"]
        rules.append(lambda pts, c=c, f=f, r=r: all(abs((p - c).dot(f)) < 0.075 and (p - c).length < r + 0.05 for p in pts))
    for ctl in cab["controls"]:
        if ctl["id"] in SWITCHES:
            a = cab_to_veh(ctl["at"])
            R = ctl.get("reach", 0.045) + 0.02
            rules.append(lambda pts, a=a, R=R: _small(pts, 0.09) and (_mid(pts) - a).length < R)
    dash = works.get("dash", {})
    for k in ("oil", "water", "volts", "fuel", "rev", "air"):
        if k in dash:
            p = cab_to_veh(dash[k])
            r = dash.get("revRadius" if k == "rev" else "radius", 0.04)
            rules.append(lambda pts, p=p, r=r: _small(pts, 2.7 * r) and (_mid(pts) - p).length < 1.25 * r)
    for (c, size) in styled:
        rules.append(lambda pts, c=c, size=size: _small(pts, size) and (_mid(pts) - c).length < size * 0.6)

    def keep(tag, pts):
        return not any(rule(pts) for rule in rules)
    return keep


def _mid(pts):
    lo = Vector([min(p[i] for p in pts) for i in range(3)])
    hi = Vector([max(p[i] for p in pts) for i in range(3)])
    return (lo + hi) / 2


def _small(pts, size):
    lo = [min(p[i] for p in pts) for i in range(3)]
    hi = [max(p[i] for p in pts) for i in range(3)]
    return max(hi[i] - lo[i] for i in range(3)) < size


# ---- free places on the dash --------------------------------------------------------------------------------

class Dash:
    def __init__(self, S, eye, ref, n, a, taken, wheel=None):
        self.S, self.eye, self.ref, self.n = S, Vector(eye), Vector(ref), Vector(n)
        self.a, self.up, _ = K.frame(n, a)
        self.taken = list(taken)    # (point, radius)
        self.wheel = wheel           # (centre, radius)

    def free(self, w, h, prefer=(0.0, 0.0), rows=None, cols=None):
        """The nearest free place to `prefer` (across, up from ref) for a w x h fitting: on her dash face,
        clear of the controls, dials and fittings already placed, and not behind the wheel."""
        rows = rows or [i * 0.028 for i in range(-6, 6)]
        cols = cols or [i * 0.03 for i in range(-26, 27)]
        cand = sorted(((x, y) for x in cols for y in rows), key=lambda q: (q[0] - prefer[0]) ** 2 + 2.5 * (q[1] - prefer[1]) ** 2)
        R = math.hypot(w, h) / 2
        for (x, y) in cand:
            p = self.ref + self.a * x + self.up * y
            got = self.flat(p, w, h)
            if not got:
                continue
            c, n = got
            if any((c - q).length < R + r + 0.008 for (q, r) in self.taken):
                continue
            if self.behind_wheel(c, R):
                continue
            self.taken.append((c, R))
            return c, n
        return None

    def flat(self, p, w, h):
        """p's place on her face, if the face is there and flat under all of a w x h fitting."""
        pts = []
        for (sx, sy) in ((0, 0), (-1, -1), (1, -1), (-1, 1), (1, 1)):
            q = p + self.a * sx * w / 2 + self.up * sy * h / 2
            hit = self.S.ray(q + self.n * 0.06, -self.n, 0.12)
            if not hit or abs(hit[1].dot(self.n)) < 0.9:
                return None
            pts.append(hit[0])
        dev = [(q - pts[0]).dot(self.n) for q in pts[1:]]
        if max(abs(x) for x in dev) > 0.004:
            return None
        # (and the eye sees it)
        to = pts[0] - self.eye
        hit = self.S.ray(self.eye, to, to.length + 0.02)
        if hit and (hit[0] - pts[0]).length > 0.01:
            return None
        return pts[0], self.n

    def behind_wheel(self, c, R):
        if not self.wheel:
            return False
        wc, wr = self.wheel
        d = (c - self.eye).normalized()
        t = (wc - self.eye).dot(d)
        if t <= 0:
            return False
        miss = (self.eye + d * t - wc).length
        return miss < wr + 0.03 + R * 0.5


# ---- the style's fittings -----------------------------------------------------------------------------------

def cap(P, c, r, ang, tag, n=12, squash=1.0):
    """The top of a sphere (to `ang` rad from its pole) as a thin shell of its own surface."""
    pts = [Vector(c) + Vector((0, r * squash, 0))]
    for i in (1, 2, 3):
        ph = ang * i / 3
        for j in range(n):
            th = 2 * math.pi * j / n
            pts.append(Vector(c) + Vector((math.cos(th) * r * math.sin(ph), r * squash * math.cos(ph), math.sin(th) * r * math.sin(ph))))
    P.hull(pts, tag, 0.0)


def sphere(P, c, r, tag, n=12, squash=1.0, axis=(0, 1, 0)):
    ax = Vector(axis).normalized()
    u, v = K.frame(ax, Vector((1, 0, 0)) if abs(ax.x) < 0.9 else Vector((0, 0, 1)))[:2]
    pts = []
    for i in range(1, n // 2):
        ph = math.pi * i / (n // 2)
        for j in range(n):
            th = 2 * math.pi * j / n
            pts.append(Vector(c) + (u * math.cos(th) + v * math.sin(th)) * r * math.sin(ph) + ax * r * squash * math.cos(ph))
    pts += [Vector(c) + ax * r * squash, Vector(c) - ax * r * squash]
    P.hull(pts, tag, 0.0)


def lever_knob(P, top, kind_of, colour_tag, st):
    """A lever's knob at its top (upright, +y)."""
    top = Vector(top)
    up = Vector((0, 1, 0))
    shape = st["knobs"].get(kind_of, "ball")
    worn = "bakelite_worn" if colour_tag == "bakelite" else None
    if shape == "ball":
        r = 0.021 if kind_of == "gear" else 0.016
        sphere(P, top - up * r, r, colour_tag)
        if worn:    # (its top polished by the palm)
            cap(P, top - up * r, r * 1.004, 0.75, worn)
    elif shape == "pear":          # a tall turned knob (Soviet)
        r = 0.019 if kind_of == "gear" else 0.015
        P.cyl(top - up * (2.4 * r), up, r * 0.55, 1.1 * r, colour_tag, n=14, r2=r, centred=False)
        sphere(P, top - up * r, r, colour_tag, squash=0.9)
        if worn:
            cap(P, top - up * r, r * 1.004, 0.7, worn, squash=0.9)
    elif shape == "mushroom":      # a flat-topped mushroom (US)
        r = 0.02 if kind_of == "gear" else 0.016
        P.cyl(top - up * 0.03, up, 0.008, 0.016, colour_tag, n=12, r2=r * 0.8, centred=False)
        P.cyl(top - up * 0.014, up, r, 0.014, colour_tag, n=18, r2=r * 0.9, centred=False)
        if worn:
            P.cyl(top - up * 0.0002, up, r * 0.75, 0.0006, worn, n=18, centred=False)
    elif shape == "tee":
        P.obox(top - up * 0.011, Vector((1, 0, 0)), up, Vector((0, 0, 1)), (0.03, 0.01, 0.011), colour_tag, 0.003)
    elif shape == "grip":          # a handbrake's rubber grip with its ratchet button
        P.cyl(top - up * 0.11, up, 0.016, 0.1, "rubber", n=12, r2=0.015, centred=False)
        P.cyl(top - up * 0.01, up, 0.007, 0.01, "chrome", n=10, centred=False)
    elif shape == "tiller":        # a tracked vehicle's tiller bar: a rubber-gripped steel handle
        P.cyl(top - up * 0.12, up, 0.017, 0.12, "rubber", n=12, centred=False)


def build_lever(kind, entry, st, old_len):
    """A new mesh for an existing lever (upright about its pivot, as the old one)."""
    lid = entry["id"]
    tags = [s["tag"] for s in entry["surfaces"]]
    colour = next((t for t in tags if t not in ("raw_steel",)), "black_metal")
    kind_of = {"gear": "gear", "handbrake": "handbrake", "handThrottle": "throttle", "leverL": "tiller", "leverR": "tiller"}.get(lid, "transfer")
    use_tag = "bakelite" if kind_of in ("gear", "throttle") and st["knobs"].get(kind_of) not in ("grip",) else colour
    P = Part(entry["mesh"], entry["pivot"], list(dict.fromkeys(tags + ["bakelite", "bakelite_worn", "rubber", "chrome", "raw_steel"])))
    piv = Vector(entry["pivot"])
    top = piv + Vector((0, old_len, 0))
    shape = st["knobs"].get(kind_of, "ball")
    if kind_of == "handbrake":
        # A ratchet handbrake: a flat steel bar with its pawl rod alongside.
        P.beam(piv, top - Vector((0, 0.11, 0)), 0.03, 0.01, "raw_steel", up=(0, 0, 1), bevel=0.0015)
        P.beam(piv + Vector((0.017, 0.03, 0)), top - Vector((0, 0.1, 0)) + Vector((0.017, 0, 0)), 0.005, 0.005, "raw_steel", bevel=0.0008)
        lever_knob(P, top, "handbrake", "rubber", dict(knobs={"handbrake": "grip"}))
    elif kind_of == "tiller":
        P.beam(piv, top - Vector((0, 0.12, 0)), 0.026, 0.016, "raw_steel", up=(0, 0, 1), bevel=0.002)
        lever_knob(P, top, "tiller", "rubber", dict(knobs={"tiller": "tiller"}))
    else:
        r = 0.0065 if kind_of == "gear" else 0.0055
        knob_h = {"ball": 0.03, "pear": 0.06, "mushroom": 0.03, "tee": 0.02}.get(shape, 0.03)
        P.cyl(piv, (0, 1, 0), r, old_len - knob_h + 0.004, "raw_steel" if kind_of != "gear" else "chrome" if st.get("chromeStick") else "raw_steel", n=10, centred=False)
        lever_knob(P, top, kind_of, use_tag, st)
    return P


def bat_axes(n, a):
    """A switch's axes (glTF frame): x the turn axis (across the dash), y out of the dash, z = x cross y."""
    ax, up, n = K.frame(n, a)
    x = ax
    y = n
    z = x.cross(y)
    return x, y, z


def ue(p):
    return [round(p[2] * 100), round(-p[0] * 100), round(p[1] * 100)]


def fit(kind, dry=False):
    styles = json.load(open(STYLE_FILE))
    st = dict(styles["styles"][styles["kinds"][kind]["style"]])
    st.update(styles["kinds"][kind].get("override", {}))
    T = kv.Truck(kind)
    v = T.v
    cab = json.load(open(os.path.join(DATA, "Vehicles", "cabs.json")))[kind]
    works = json.load(open(os.path.join(DATA, "Fix", "works.json"))).get(kind, {})
    eye = cab_to_veh(cab["eye"])
    across = Vector((-1, 0, 0))      # the driver's right, facing forward (+z)

    # 1. Fixtures without the old wheel, switch blocks, dial rims (or a run before's fittings).
    prev = styles.get("_placed", {}).get(kind, [])
    styled = [(Vector(p["at"]), p["size"]) for p in prev]
    ob = T.import_old("fixtures")
    T.drop_pieces(ob, "fixtures", old_piece_rules(cab, works, styled))
    # (old switch levers of a run before are rebuilt below: drop them from the list)
    v["levers"] = [l for l in v.get("levers", []) if not l.get("switch")]
    me = ob.data
    V = np.array([tuple(kv.d_of(x.co, [0, 0, 0])) for x in me.vertices])
    F = np.array([list(p.vertices)[:3] for p in me.polygons if len(p.vertices) == 3] or np.zeros((0, 3), dtype=int))
    S = Surfaces(kind, v, eye, extra=[(V, F)], skip=("fixtures",))

    tags = list(dict.fromkeys(T.tags("fixtures") + CAB_TAGS))
    P = Part("fixtures", T.pivot("fixtures"), tags)
    placed = []

    def mark(c, size):
        placed.append({"at": [round(x, 4) for x in c], "size": round(size, 3)})

    # 2. The steering wheel.
    wheel = cab.get("steering")
    wheel_disc = None
    if wheel and st.get("wheel"):
        wc = cab_to_veh(wheel["centre"])
        t = wheel["tilt"]
        face = Vector((0, -math.sin(t), -math.cos(t)))
        twelve = Vector((0, math.cos(t), -math.sin(t)))
        w = st["wheel"]
        K.wheel(P, wc, face, wheel["radius"], w["spokes"], w["rim"], w["spokes_tag"], w["hub"], style=w["style"], twelve=twelve,
                worn_tag="bakelite_worn" if w["rim"] == "bakelite" else None)
        mark(wc, wheel["radius"] * 2 + 0.06)
        wheel_disc = (wc, wheel["radius"])

    # 3. Dial bezels round the game's dials (it draws their faces and needles: Data/Dash/dash.json).
    dash = works.get("dash", {})
    taken = []
    dial_pts = []
    for k in ("rev", "oil", "water", "volts", "fuel", "air"):
        if k not in dash:
            continue
        p = cab_to_veh(dash[k])
        r = dash["revRadius"] if k == "rev" else dash["radius"]
        hit = S.face_at(eye, p, near=0.03)
        n = hit[1] if hit else (eye - p).normalized()
        K.bezel(P, p, n, r, st["bezel"]["style"], st["bezel"]["tag"])
        taken.append((p, r + 0.012))
        dial_pts.append((p, r, n))
        mark(p, 2 * r + 0.03)
    for ctl in cab["controls"]:
        taken.append((cab_to_veh(ctl["at"]), 0.035 if ctl["id"] in SWITCHES else 0.06))

    # The dash's frame: the dials' plane, else the switches'.
    if dial_pts:
        ref = sum((p for p, _r, _n in dial_pts), Vector()) / len(dial_pts)
        n_dash = sum((n for _p, _r, n in dial_pts), Vector()).normalized()
    else:
        sw = [c for c in cab["controls"] if c["id"] in SWITCHES]
        ref = sum((cab_to_veh(c["at"]) for c in sw), Vector()) / max(1, len(sw))
        hit = S.face_at(eye, ref, near=0.1)
        n_dash = hit[1] if hit else (eye - ref).normalized()
    D = Dash(S, eye, ref, n_dash, across, taken, wheel_disc)

    # Warning lamps by the dials (ignition, oil, main beam: drawn lit by nothing yet: as fitted).
    lamps = st.get("lamps", [])
    for i, lens in enumerate(lamps):
        got = D.free(0.022, 0.022, prefer=(0.03 * i - 0.03 * (len(lamps) - 1) / 2, -0.07))
        if got:
            K.lamp(P, got[0], got[1], across, 0.007, lens, body=st["lampBody"], square=st.get("squareLamps", False))
            mark(got[0], 0.03)

    # Dials the game doesn't drive yet (the Surveyor III's air gauge, for the V3 thread to drive later):
    # placed by the dials; their places are kept in interiors.json's _placed.
    for g in st.get("extraGauges", []):
        r = g.get("r", 0.04)
        got = D.free(2 * r + 0.02, 2 * r + 0.02, prefer=tuple(g.get("at", (0.0, 0.0))))
        if not got:
            print("%s: no room for the %s gauge" % (kind, g["name"]))
            continue
        K.gauge(P, got[0], got[1], across, r, g["name"], st["bezel"]["style"], st["bezel"]["tag"])
        placed.append({"at": [round(x, 4) for x in got[0]], "size": round(2 * r + 0.03, 3), "gauge": g["name"],
                       "normal": [round(x, 4) for x in got[1]], "radius": r})

    # 4. The working switches, where the game clicks them (cabs.json): each on a steel switch panel that
    # stands out from her dash to it (Dead Iron's stood free in front of it), its bush and label fixed here,
    # its moving part a lever mesh of its own.
    _ax, up, _n = K.frame(n_dash, across)
    new_levers = []
    sw_parts = {}
    row = []          # (point on the row, panel depth)

    def backing(c, n, w, h, below=0.0):
        """A steel panel box w x h behind c (its face through c), back to her dash: False if no dash behind."""
        hits = []
        for (sx, sy) in ((0, 0), (-1, -1), (1, -1), (-1, 1), (1, 1)):
            q = c + D.a * sx * w * 0.45 + D.up * (sy * h * 0.45 - below)
            hit = S.ray(q + n * 0.002, -n, 0.16)
            hits.append(hit[2] - 0.002 if hit else None)
        got = [x for x in hits if x is not None]
        if hits[0] is None or len(got) < 3:
            return None
        depth = max(got)
        if depth > 0.003:
            P.obox(c - n * (depth / 2) - D.up * below, D.a, D.up, n, (w / 2, h / 2, depth / 2 + 0.0015), st.get("panelTag", "black_metal"), 0.0015)
            for sx in (-1, 1):
                P.bolt(c + D.a * sx * (w / 2 - 0.007) + D.up * (h / 2 - 0.007 - below) + n * 0.0015, n, "raw_steel", s=0.007, h=0.003, washer=False, stud=0.0)
        return depth

    for ctl in cab["controls"]:
        sid = ctl["id"]
        if sid not in SWITCHES:
            continue
        c = cab_to_veh(ctl["at"])
        n = n_dash
        dep = backing(c, n, 0.06, 0.07, below=0.008)
        if dep is None:
            hit = S.face_at(eye, c)
            if not hit:
                print("%s: %s: nothing behind it to stand on; left as it was" % (kind, sid))
                continue
            c, n = hit
        else:
            row.append(c)
        how = st["switches"].get(sid, st["switches"].get("default", "toggle"))
        x, y, z = bat_axes(n, across)
        mesh = "lever_" + sid
        Lp = Part(mesh, list(c), ["chrome", "bakelite", "bakelite_worn", "raw_steel", "knob_red", "label_white", "rubber", "black_metal"])
        entry = {"id": sid, "switch": True, "mesh": mesh, "file": "parts/%s.glb" % mesh, "pivot": [round(q, 4) for q in c],
                 "pivotUE": ue(c), "axes": {"x": [round(q, 4) for q in x], "y": [round(q, 4) for q in y], "z": [round(q, 4) for q in z]}}
        turn = {"x": [round(q, 4) for q in y], "y": [round(q, 4) for q in x], "z": [round(q, 4) for q in y.cross(x)]}
        if how in ("toggle", "tumbler", "guarded"):
            K.toggle_base(P, c, n, across, tag=st["toggleTag"], guard=how == "guarded")
            K.toggle_bat(Lp, c, n, across, tag=st["toggleTag"] if how != "tumbler" else "bakelite", style="tumbler" if how == "tumbler" else "bat")
            entry.update(control="notch", notches=[{"value": 0, "angle": 0.32}, {"value": 1, "angle": -0.32}])
        elif how in ("rotary", "rotary_lock", "rotary_round"):
            K.bush(P, c, n, 0.012, st["toggleTag"])
            K.rotary_knob(Lp, c, n, across, 0.017, "bakelite", style={"rotary": "bar", "rotary_lock": "lock", "rotary_round": "round"}[how])
            entry.update(axes=turn, control="notch", notches=[{"value": 0, "angle": 0.0}, {"value": 1, "angle": -0.9}])
        elif how == "key":
            K.bush(P, c, n, 0.014, "chrome")
            K.key_isolator(Lp, c, n, across)
            entry.update(axes=turn, control="notch", notches=[{"value": 0, "angle": 0.0}, {"value": 1, "angle": -1.5708}])
        elif how in ("pull", "tee"):
            K.bush(P, c, n, 0.009, "chrome")
            K.pull_knob(Lp, c, n, across, 0.013, "bakelite" if sid != "stop" else st.get("stopTag", "knob_red"), style="tee" if how == "tee" else "knob")
            entry.update(control="pull", travel=0.025)
        elif how == "button":
            K.bush(P, c, n, 0.013, "chrome", depth=0.006)
            K.pull_knob(Lp, c + n * 0.004, n, across, 0.009, "rubber" if st.get("rubberButton") else "bakelite", style="button")
            entry.update(control="pull", travel=-0.005)
        mark(c, 0.07)
        if dep is not None:
            # Wear and tear (the person, 7 Dec): the panel's paint rubbed to the steel round the switch by
            # fingers, and chipped on its edges.
            seed = hash_seed(kind, sid)
            K.worn_patch(P, c + n * 0.0015, n, across, 0.016, "raw_steel", seed=seed)
            K.chips(P, c - D.up * 0.008 + n * 0.0015, n, across, 0.06, 0.07, "raw_steel", seed=seed + 1)
        sw_parts[mesh] = Lp
        new_levers.append(entry)
        if st.get("labels") and dep is not None:
            K.plate(P, c - D.up * 0.031 + n * 0.0015, n, across, 0.05, 0.011, "alu_plate", [LABEL[sid]], rivets=False, t=0.0008)

    # 5. The row's free places, outward from its middle: for the switches the game doesn't work (an INOP
    # sticker under each, the person's rule, 7 Dec) and the data plates.
    busy = [(cab_to_veh(c["at"]), 0.04 if c["id"] in SWITCHES else 0.07) for c in cab["controls"]]

    def row_slot(w, h):
        if not row:
            return None
        mid = sum(row, Vector()) / len(row)
        for k in range(0, 70):
            for s in ((1, -1) if k else (1,)):
                off = s * k * 0.012
                c = mid + D.a * off
                if any((c - q).length < r + w / 2 + 0.008 for (q, r) in busy):
                    continue
                if D.behind_wheel(c, w / 2):
                    continue
                dep = backing(c, n_dash, w + 0.008, h + 0.01)
                if dep is None:
                    continue
                busy.append((c, max(w, h) / 2))
                return c + n_dash * 0.0015      # (on the panel's face)
        return None

    for name in st.get("inop", []):
        c = row_slot(0.05, 0.07)
        if c is None:
            print("%s: no room for the %s switch" % (kind, name))
            continue
        sw = c + D.up * 0.006
        K.toggle_base(P, sw, n_dash, across, tag=st["toggleTag"])
        tumbler = st["switches"].get("default") == "tumbler"
        K.toggle_bat(P, sw, n_dash, across, tag="bakelite" if tumbler else st["toggleTag"], style="tumbler" if tumbler else "bat")
        K.plate(P, c + D.up * 0.03, n_dash, across, 0.046, 0.009, "alu_plate", [name], rivets=False, t=0.0008)
        K.sticker(P, c - D.up * 0.024, n_dash, across, 0.03, 0.012, "label_faded", "INOP", seed=hash_seed(kind, name))
        K.chips(P, c, n_dash, across, 0.058, 0.08, "raw_steel", seed=hash_seed(kind, name) + 1, k=3)
        mark(c, 0.08)

    # 6. The shift plate and data plates: on her dash where it is free and flat, else on the switch row.
    gears = None
    for lv in v.get("levers", []):
        if lv["id"] == "gear":
            gears = lv.get("forward", 4)
    if gears and st.get("shiftPlate", True):
        got = D.free(0.07, 0.05, prefer=st.get("shiftAt", (-0.25, 0.0)))
        c = got[0] if got else row_slot(0.07, 0.05)
        if c is not None:
            K.shift_pattern(P, c, got[1] if got else n_dash, across, 0.07, 0.05, "alu_plate", gears)
            mark(c, 0.09)
    for lines in st.get("plates", []):
        w, h = (0.085, 0.045) if len(lines) > 2 else (0.07, 0.032)
        got = D.free(w, h, prefer=st.get("platesAt", (0.3, 0.06)))
        c = got[0] if got else row_slot(w, h)
        if c is None:
            print("%s: no room for the plate %s" % (kind, "/".join(lines)))
            continue
        K.plate(P, c, got[1] if got else n_dash, across, w, h, "alu_plate", lines)
        mark(c, math.hypot(w, h) + 0.01)

    # 7. Write fixtures (the old pieces kept, the new joined on), the levers, and vehicle.json's entries.
    new = P.build()
    new.location = (0, 0, 0)
    ob.location = (0, 0, 0)
    fx = kv.join([ob, new])
    cols = colours(v)
    if dry:
        return placed
    out = os.path.join(T.out, "parts")
    kv.finish_mesh(fx, cols)
    kv.export(fx, "fixtures", out)
    for l in v.get("levers", []):
        if l.get("control") in ("carHandbrake",):
            continue
        b = l.get("bounds")
        old_len = round(b["max"][1] - l["pivot"][1], 4) if b else 0.3
        if l["id"] in ("leverL", "leverR"):
            old_len = round(math.sqrt(sum((b["max"][k] - l["pivot"][k]) ** 2 for k in range(3))), 4) if b else 0.44
        Lp = build_lever(kind, l, st, old_len)
        o = Lp.build()
        o.location = (0, 0, 0)
        kv.finish_mesh(o, cols)
        kv.export(o, l["mesh"], out)
        used = mesh_tags(o)
        l["surfaces"] = [surface(t, cols, l) for t in used]
    for e in new_levers:
        o = sw_parts[e["mesh"]].build()
        o.location = (0, 0, 0)
        kv.finish_mesh(o, cols)
        kv.export(o, e["mesh"], out)
        e["surfaces"] = [surface(t, cols, None) for t in mesh_tags(o)]
        v["levers"].append(e)
    for p in v["parts"]:
        if p["id"] == "fixtures":
            p["surfaces"] = [surface(t, cols, p) for t in mesh_tags(fx)]
    with open(os.path.join(T.out, "vehicle.json"), "w") as f:
        json.dump(v, f, indent=1)
        f.write("\n")
    styles.setdefault("_placed", {})[kind] = placed
    with open(STYLE_FILE, "w") as f:
        json.dump(styles, f, indent=1)
        f.write("\n")
    print("%s: %s cab fitted: %d switch levers, %d levers, %d fittings" % (kind, styles["kinds"][kind]["style"], len(new_levers), len(v["levers"]) - len(new_levers), len(placed)))
    return placed


def hash_seed(*words):
    """A steady seed from words (Python's hash() changes from run to run)."""
    return sum((i + 1) * ord(ch) for i, ch in enumerate("/".join(words)))


def mesh_tags(ob):
    """The tags the mesh's faces use (the exporter leaves out an unused slot)."""
    used = {p.material_index for p in ob.data.polygons}
    return list(dict.fromkeys(m.name.split(".")[0] for i, m in enumerate(ob.data.materials) if i in used))


def colours(v):
    """Each tag's colour: the truck's own where it has it, else Data/Vehicles/index.json's."""
    idx = json.load(open(os.path.join(DATA, "Vehicles", "index.json")))["surfaces"]
    out = {t: s.get("color") for t, s in idx.items() if s.get("color")}
    for p in v["parts"] + v.get("levers", []):
        for s in p.get("surfaces", []):
            out.setdefault(s["tag"], s.get("color", [0.5, 0.5, 0.5]))
    return out


def surface(tag, cols, part):
    """A part's surface entry for a tag: as the part had it, else from index.json with its colour."""
    for s in (part or {}).get("surfaces", []):
        if s["tag"] == tag:
            return s
    idx = json.load(open(os.path.join(DATA, "Vehicles", "index.json")))["surfaces"][tag]
    s = {k: idx[k] for k in ("tag", "finish", "paintable")}
    s["color"] = [round(c, 4) for c in (idx.get("color") or cols.get(tag) or [0.5, 0.5, 0.5])]
    s["metallic"], s["roughness"] = idx["metallic"], idx["roughness"]
    if "alpha" in idx:
        s["alpha"] = idx["alpha"]
    return s


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    for k in args:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        fit(k)

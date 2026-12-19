"""The estate's story scenes and landmark pieces (environment plan E6, Docs/EstateScenes.md), built in Blender into
Data/Env/Scenes/<id>.glb. Tools/map/make_scenes.py places them by the map's rules (and the hand-picked landmarks), on
the estate and on every baked map; Tools/map/ue_foliage.py place_scenes draws them (a second ADIBarriers).

    python3.11 -m venv .bpy && .bpy/bin/pip install bpy        (once)
    .bpy/bin/python Tools/env/scenes/scene_models.py           all of them
    .bpy/bin/python Tools/env/scenes/scene_models.py -- hut    just these
    blender -b --factory-startup -P Tools/env/scenes/scene_models.py -- ...

A 1970s Scottish hill estate, worked and half abandoned: sheep fanks are the dyke kit's walls (make_scenes), the rest
is here. Every model in the map kit's frame (metres, x along its length, y up, z across; glTF's frame as exported), its
origin on the ground under its middle, so make_scenes stands it with a yaw. Pieces are bevelled and box-UV'd in metres
(Tools/env/torque_shed/props/kit.py), so the real tileable maps of the vehicle surface library and the FredDibnah
patterns (Data/Env/Scenes/materials.json) land at their true size. Stones and the standing stone are jittered from a
fixed seed: the same script writes the same files. Data/Env/Scenes/models.json gets each model's size for the map tools.

The kit:
    trough          a galvanised sheep feed trough on legs, 2.4 m
    hurdles         a stack of five wooden sheep hurdles leant on a post
    peat_stack      a peat rickle: cut peats stacked to dry in a ridge, and a row laid out flat beside it
    grouse_butt     a grouse butt: a horseshoe of dry stone with a turf cap, open to the back
    timber_stack    a forestry stack of 4 m spruce lengths on two bearers
    forestry_hut    a tarred timber hut with a rusty corrugated roof, a door and a stove pipe
    fire_beaters    an A-frame rack of fire beaters
    drums           four 45-gallon drums, one lying
    tractor_wreck   a small grey tractor left to rust, one rear tyre gone flat
    harrow          a rusting spike harrow, tipped
    trailer_wreck   a farm trailer collapsed onto one corner, its deck boards rotted
    wire_coils      coils of fence wire and a bundle of stobs
    culvert         one end of a culvert pipe in its dry stone headwall (+x out along the burn)
    pole            a telegraph pole with its crossarm and insulators (8 m)
    pole_wire       a line's wire, 1 m along x (make_scenes stretches it pole to pole)
    water_tank      a galvanised tank on stone piers
    ram_pump        a hydraulic ram on its concrete pad, its drive pipe and delivery pipe
    trig_point      a triangulation pillar (landmark)
    standing_stone  a tall rough standing stone (landmark)
    bothy           a stone bothy with a slate roof and a chimney (landmark)
    jetty           a timber jetty on piles, 12 m out from its land end at x 0 (landmark)
"""
import json
import math
import os
import random
import sys

import bpy  # noqa: F401  (first: with bpy from pip, bmesh and mathutils come with it)
import bmesh
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
REPO = os.path.dirname(ROOT)
sys.path.insert(0, os.path.join(ROOT, "env", "torque_shed", "props"))
import kit  # noqa: E402
from kit import box, span, cyl, tube, torus  # noqa: E402

OUT = os.path.join(REPO, "Data", "Env", "Scenes")
MODELS = {}


def model(pid):
    def wrap(fn):
        MODELS[pid] = fn
        return fn
    return wrap


def rot_y(x, z, deg):
    a = math.radians(deg)
    return x * math.cos(a) - z * math.sin(a), x * math.sin(a) + z * math.cos(a)


def stone(name, at, size, mat, rng, yaw=0.0, tilt=6.0):
    """One field stone: a bevelled box, a little turned and tipped."""
    return box(name, at, size, mat, bevel=min(size) * 0.3,
               rot=(rng.uniform(-tilt, tilt), yaw + rng.uniform(-tilt, tilt), rng.uniform(-tilt, tilt)))


def dry_stone(name, pts, height, thick, mat, rng, cap=None, course=0.2):
    """A dry stone wall along the (x, z) polyline pts: courses of jittered face stones on both sides, thinning to
    the top (a batter), and a row of upright cope stones, or a turf cap when cap names its material."""
    k = 0
    for (x0, z0), (x1, z1) in zip(pts[:-1], pts[1:]):
        L = math.hypot(x1 - x0, z1 - z0)
        if L < 1e-3:
            continue
        ux, uz = (x1 - x0) / L, (z1 - z0) / L
        nx, nz = -uz, ux
        yaw = -math.degrees(math.atan2(uz, ux))
        rows = max(1, int(height / course))
        for r in range(rows):
            y = (r + 0.5) * height / rows
            w = thick * (1.0 - 0.35 * r / rows)
            s = rng.uniform(0, 0.3)
            while s < L:
                ln = rng.uniform(0.28, 0.5)
                c = min(L, s + ln * 0.5)
                for side in (-1, 1):
                    d = side * w * 0.27
                    stone("%s_%d" % (name, k), (x0 + ux * c + nx * d, y, z0 + uz * c + nz * d),
                          (ln * 0.95, height / rows * rng.uniform(0.85, 1.05), w * rng.uniform(0.42, 0.52)), mat, rng, yaw)
                    k += 1
                s += ln
        if cap:
            box("%s_cap%d" % (name, k), ((x0 + x1) / 2, height + 0.06, (z0 + z1) / 2), (L + 0.05, 0.14, thick * 0.7), cap,
                bevel=0.05, rot=(0, yaw, 0))
            k += 1
        else:
            s = 0.1
            while s < L:
                t = rng.uniform(0.09, 0.16)
                stone("%s_cope%d" % (name, k), (x0 + ux * s, height + 0.14, z0 + uz * s),
                      (t, rng.uniform(0.24, 0.32), thick * 0.62), mat, rng, yaw, tilt=10)
                k += 1
                s += t + 0.01


def corrugated(name, x0, x1, z0, z1, y0, y1, mat, pitch=0.076, depth=0.018):
    """A corrugated sheet from (x0, y0, z0) up to (x1, y1, z1), the corrugations running down the slope (along z)."""
    bm = bmesh.new()
    nx = max(2, int((x1 - x0) / pitch * 8))
    rows = []
    for zi in range(2):
        z = z0 if zi == 0 else z1
        y = y0 if zi == 0 else y1
        row = []
        for i in range(nx + 1):
            x = x0 + (x1 - x0) * i / nx
            row.append(bm.verts.new(kit.B((x, y + depth * 0.5 * math.sin(2 * math.pi * (x - x0) / pitch), z))))
        rows.append(row)
    for i in range(nx):
        bm.faces.new((rows[0][i], rows[0][i + 1], rows[1][i + 1], rows[1][i]))
    bmesh.ops.solidify(bm, geom=bm.faces[:], thickness=0.002)
    obj = kit._new(name, bm)
    return kit._finish(obj, mat, 0.0)


def rough_rock(name, centre, size, mat, rng, subdiv=4, amount=0.12, taper=0.0):
    """An irregular stone (the standing stone): a subdivided box, narrowed toward its top by taper, pushed in and out
    along its normals by a few fixed waves (amount: of its thinnest size)."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=subdiv, use_grid_fill=True)
    waves = [(Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1))).normalized() * rng.uniform(3, 9),
              rng.uniform(0, 6.28), rng.uniform(0.4, 1.0)) for _ in range(9)]
    for v in bm.verts:
        p = v.co.copy()                        # (-0.5 .. 0.5; Blender z is up)
        t = p.z + 0.5
        k = 1.0 - taper * t
        q = Vector((p.x * size[0] * k, p.y * size[2] * k, p.z * size[1]))
        n = sum(a * math.sin(p.dot(w) + ph) for w, ph, a in waves) / 4.0
        d = Vector((p.x / max(size[0], 1e-3), p.y / max(size[2], 1e-3), p.z / max(size[1], 1e-3) * 0.3)).normalized()
        v.co = q + d * n * amount * min(size)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    obj = kit._new(name, bm)
    kit._place(obj, centre, None)
    return kit._finish(obj, mat, 0.0)


def wheel(name, at, r, width, tyre="rubber", rim="rust", axis="z", flat=0.0):
    """A wheel on an axle along axis: the tyre a ring, the rim a disc, the hub."""
    x, y, z = at
    torus(name + "_Tyre", (x, y - flat, z), r - width * 0.32, width * 0.32 * (1.0 + flat * 2.0), tyre, axis=axis, verts=40)
    cyl(name + "_Rim", (x, y - flat, z), r * 0.6, width * 0.7, rim, axis=axis, verts=28, bevel=0.01)
    cyl(name + "_Hub", (x, y - flat, z), r * 0.18, width * 0.95, rim, axis=axis, verts=12, bevel=0.005)


# --- The kit -------------------------------------------------------------------------------------

@model("trough")
def trough():
    L, W = 2.4, 0.42
    for s in (-1, 1):
        span("Side%d" % s, (-L / 2, 0.38, s * W / 2 - 0.004), (L / 2, 0.62, s * W / 2 + 0.004), "galv_old", bevel=0.003)
    span("Bottom", (-L / 2, 0.36, -W / 2), (L / 2, 0.38, W / 2), "galv_old", bevel=0.003)
    for s in (-1, 1):
        span("End%d" % s, (s * L / 2 - 0.004, 0.36, -W / 2), (s * L / 2 + 0.004, 0.62, W / 2), "galv_old", bevel=0.003)
        tube("Rim%d" % s, [(-L / 2, 0.625, s * W / 2), (L / 2, 0.625, s * W / 2)], 0.012, "galvanised", sides=8)
        for e in (-1, 1):
            tube("Leg%d%d" % (s, e), [(e * (L / 2 - 0.15), 0.0, s * (W / 2 + 0.05)), (e * (L / 2 - 0.15), 0.4, s * W / 2)],
                 0.016, "rust_light", sides=8)
    span("Water", (-L / 2 + 0.02, 0.5, -W / 2 + 0.01), (L / 2 - 0.02, 0.52, W / 2 - 0.01), "soil", bevel=0.0)


@model("hurdles")
def hurdles():
    """Five wooden hurdles (1.8 m, four rails on three stiles) leant against a post, each a little steeper."""
    cyl("Post", (0.0, 0.6, -0.45), 0.06, 1.2, "timber_dark", verts=10)
    for k in range(5):
        lean = math.radians(22 - k * 3)
        foot = 0.05 + k * 0.07          # the hurdle's foot, out from the post (+z)
        def at(h, x=0.0):
            return (x, h * math.cos(lean), -0.4 + foot + (1.0 - h) * math.sin(lean) * 1.0)
        for b in range(4):
            h = 0.15 + b * 0.27
            box("Rail%d_%d" % (k, b), at(h), (1.8, 0.07, 0.025), "timber", bevel=0.005, rot=(math.degrees(lean), 0, 0))
        for e in (-0.85, 0.0, 0.85):
            box("Stile%d_%.1f" % (k, e), at(0.55, e), (0.06, 1.1, 0.03), "timber", bevel=0.005, rot=(math.degrees(lean), 0, 0))
        box("Brace%d" % k, at(0.55, -0.42), (0.9, 0.05, 0.022), "timber", bevel=0.004, rot=(math.degrees(lean), 0, 32))


@model("peat_stack")
def peat_stack():
    rng = random.Random(3)
    # The rickle: a ridge of peats leant together, 2 m long, built up in four layers.
    for layer in range(4):
        n = 9 - layer
        half = 0.55 - layer * 0.12
        for i in range(n):
            x = -0.95 + layer * 0.12 + i * (1.9 - layer * 0.24) / max(1, n - 1)
            for side in (-1, 1):
                box("P%d_%d_%d" % (layer, i, side), (x, 0.12 + layer * 0.17, side * half * 0.5),
                    (0.3, 0.13, 0.15), "peat", bevel=0.02, rot=(side * 35 + rng.uniform(-8, 8), rng.uniform(-10, 10), 0))
    # Peats laid out flat to dry, a row beside it.
    for i in range(12):
        box("Flat%d" % i, (-1.2 + i * 0.22, 0.05, 1.0 + rng.uniform(-0.05, 0.05)), (0.15, 0.08, 0.3), "peat", bevel=0.02,
            rot=(0, rng.uniform(-15, 15), rng.uniform(-6, 6)))


@model("grouse_butt")
def grouse_butt():
    rng = random.Random(7)
    R = 1.5
    pts = [(R * math.cos(math.radians(a)), R * math.sin(math.radians(a))) for a in range(200, 341, 20)]
    pts = [(x, -z) for x, z in pts]
    dry_stone("Wall", pts, 1.0, 0.62, "stone_dark", rng, cap="turf")
    box("Floor", (0.0, 0.02, -0.4), (1.8, 0.04, 1.3), "soil", bevel=0.02)


@model("timber_stack")
def timber_stack():
    rng = random.Random(5)
    L = 4.0
    for s in (-1, 1):
        box("Bearer%d" % s, (s * 1.3, 0.08, 0.0), (0.16, 0.16, 2.2), "bark", bevel=0.03)
    y = 0.16
    for layer, n in enumerate((7, 6, 5, 4)):
        r = 0.13
        for i in range(n):
            z = (i - (n - 1) / 2) * 2.05 * r
            rr = r * rng.uniform(0.85, 1.1)
            x = rng.uniform(-0.15, 0.15)
            cyl("Log%d_%d" % (layer, i), (x, y + rr, z), rr, L, "bark", axis="x", verts=14, bevel=0.0)
            for e in (-1, 1):
                cyl("End%d_%d_%d" % (layer, i, e), (x + e * L / 2, y + rr, z), rr * 0.97, 0.01, "log_end", axis="x", verts=14, bevel=0.0)
        y += 2 * r * 0.88


@model("forestry_hut")
def forestry_hut():
    W, D, H, R = 3.0, 2.4, 2.1, 2.55
    # Walls: vertical tarred boards on a frame, on a concrete sill.
    span("Sill", (-W / 2 - 0.05, 0.0, -D / 2 - 0.05), (W / 2 + 0.05, 0.12, D / 2 + 0.05), "concrete_old", bevel=0.02)
    for side, (z, along) in enumerate(((-D / 2, W), (D / 2, W))):
        n = int(along / 0.15)
        for i in range(n):
            x = -along / 2 + (i + 0.5) * along / n
            if side == 1 and -0.45 < x < 0.45:
                continue   # the door
            top = H + (R - H) * 0.0
            span("Board%d_%d" % (side, i), (x - 0.072, 0.12, z - 0.012), (x + 0.072, top, z + 0.012), "timber_tar", bevel=0.004)
    for side, x in enumerate((-W / 2, W / 2)):
        n = int(D / 0.15)
        for i in range(n):
            z = -D / 2 + (i + 0.5) * D / n
            top = H + (R - H) * (1.0 - abs(z) / (D / 2))
            if side == 0 and -0.3 < z < 0.3 and 1.0 < top:
                span("BoardW%d_%d" % (side, i), (x - 0.012, 0.12, z - 0.072), (x + 0.012, 1.0, z + 0.072), "timber_tar", bevel=0.004)
                span("BoardW%d_%dh" % (side, i), (x - 0.012, 1.55, z - 0.072), (x + 0.012, top, z + 0.072), "timber_tar", bevel=0.004)
                continue
            span("BoardE%d_%d" % (side, i), (x - 0.012, 0.12, z - 0.072), (x + 0.012, top, z + 0.072), "timber_tar", bevel=0.004)
    span("Window", (-W / 2 - 0.004, 1.0, -0.3), (-W / 2 + 0.004, 1.55, 0.3), "paint_black", bevel=0.0)
    span("WinFrame", (-W / 2 - 0.02, 0.97, -0.33), (-W / 2 - 0.004, 1.58, 0.33), "timber", bevel=0.005)
    # The door, a little open, its ledges and a padlock hasp.
    box("Door", (0.42, 1.0, D / 2 + 0.25), (0.88, 1.9, 0.035), "timber_dark", bevel=0.006, rot=(0, 60, 0))
    # The roof: rafters and a ridge, corrugated sheets, rusty.
    for s in (-1, 1):
        corrugated("Roof%d" % s, -W / 2 - 0.2, W / 2 + 0.2, s * (D / 2 + 0.2), 0.0, H - 0.05, R + 0.02, "rust")
    tube("Ridge", [(-W / 2 - 0.2, R + 0.04, 0.0), (W / 2 + 0.2, R + 0.04, 0.0)], 0.04, "rust", sides=8)
    tube("Stove", [(W / 2 - 0.5, 1.6, -0.6), (W / 2 - 0.5, R + 0.7, -0.6)], 0.06, "iron", sides=12)
    cyl("StoveCap", (W / 2 - 0.5, R + 0.75, -0.6), 0.12, 0.04, "iron", verts=12)


@model("fire_beaters")
def fire_beaters():
    for s in (-1, 1):
        tube("Leg%dA" % s, [(s * 1.0, 0.0, -0.4), (s * 1.0, 1.6, 0.0)], 0.035, "timber_dark", sides=8)
        tube("Leg%dB" % s, [(s * 1.0, 0.0, 0.4), (s * 1.0, 1.6, 0.0)], 0.035, "timber_dark", sides=8)
    tube("Bar", [(-1.05, 1.55, 0.0), (1.05, 1.55, 0.0)], 0.03, "timber_dark", sides=8)
    for i in range(6):
        x = -0.75 + i * 0.3
        tube("Handle%d" % i, [(x, 1.62, -0.02), (x + 0.03, 0.35, 0.25)], 0.018, "timber", sides=8)
        box("Flap%d" % i, (x + 0.03, 0.2, 0.28), (0.3, 0.38, 0.012), "rubber", bevel=0.004, rot=(-12, 0, 0))
    span("Board", (-0.4, 1.68, -0.02), (0.4, 1.9, 0.0), "paint_red", bevel=0.005)


@model("drums")
def drums():
    rng = random.Random(9)
    places = [(-0.35, -0.3, "paint_blue"), (0.32, -0.32, "paint_red"), (0.0, 0.3, "paint_green")]
    for i, (x, z, paint) in enumerate(places):
        cyl("Drum%d" % i, (x, 0.44, z), 0.29, 0.88, paint, verts=28, bevel=0.01)
        for y in (0.3, 0.6):
            cyl("Rib%d_%.1f" % (i, y), (x, y, z), 0.293, 0.025, "rust", verts=28, bevel=0.005)
        cyl("Top%d" % i, (x, 0.885, z), 0.283, 0.01, "rust", verts=28, bevel=0.0)
        cyl("Bung%d" % i, (x + 0.15, 0.89, z), 0.03, 0.02, "iron", verts=8)
        cyl("Rust%d" % i, (x, 0.06, z), 0.292, 0.12, "rust", verts=28, bevel=0.005)
    cyl("Lying", (1.1, 0.29, 0.1), 0.29, 0.88, "rust", axis="x", verts=28, bevel=0.01, rot=(0, rng.uniform(20, 40), 0))


@model("tractor_wreck")
def tractor_wreck():
    """A small grey tractor of the 1950s, left by a dyke: no maker's badge. x forward (its nose at +x)."""
    # Engine and gearbox, one long block, the bonnet and the fuel tank over it.
    span("Block", (-0.9, 0.42, -0.22), (1.05, 0.82, 0.22), "rust", bevel=0.03)
    span("Sump", (0.1, 0.32, -0.18), (1.0, 0.45, 0.18), "rust", bevel=0.02)
    span("Bonnet", (0.05, 0.82, -0.3), (1.25, 1.12, 0.3), "paint_grey", bevel=0.06)
    span("BonnetTop", (0.1, 1.1, -0.26), (1.2, 1.16, 0.26), "paint_grey", bevel=0.04)
    span("Grille", (1.25, 0.55, -0.27), (1.31, 1.1, 0.27), "rust", bevel=0.02)
    for i in range(7):
        span("GrilleBar%d" % i, (1.305, 0.6 + i * 0.07, -0.25), (1.32, 0.62 + i * 0.07, 0.25), "paint_grey", bevel=0.0)
    span("Tank", (-0.35, 1.0, -0.24), (0.1, 1.2, 0.24), "paint_grey", bevel=0.04)
    tube("Exhaust", [(0.85, 1.1, 0.2), (0.85, 1.75, 0.2)], 0.035, "rust", sides=10)
    tube("AirPipe", [(0.6, 1.12, -0.2), (0.6, 1.45, -0.2)], 0.04, "rust", sides=10)
    # The front axle and its small wheels, one turned.
    tube("FrontAxle", [(1.0, 0.36, -0.7), (1.0, 0.36, 0.7)], 0.05, "rust", sides=8)
    wheel("FL", (1.0, 0.36, -0.75), 0.36, 0.14, axis="z")
    wheel("FR", (1.0, 0.33, 0.78), 0.36, 0.14, axis="z", flat=0.04)
    # The back end: axle housing, big wheels (one flat and sunk), mudguards, seat, the steering wheel.
    span("Diff", (-1.05, 0.38, -0.32), (-0.75, 0.75, 0.32), "rust", bevel=0.04)
    tube("RearAxle", [(-0.9, 0.62, -0.75), (-0.9, 0.62, 0.75)], 0.07, "rust", sides=10)
    wheel("RL", (-0.9, 0.62, -0.78), 0.64, 0.28, axis="z")
    wheel("RR", (-0.9, 0.52, 0.82), 0.64, 0.28, axis="z", flat=0.1)
    for s in (-1, 1):
        pts = [(-0.9 + 0.78 * math.cos(math.radians(a)), 0.62 + 0.78 * math.sin(math.radians(a)), s * 0.8) for a in range(10, 171, 16)]
        tube("Guard%d" % s, pts, 0.03, "paint_grey", sides=6, caps=True)
        for k in range(len(pts) - 1):
            (x0, y0, _), (x1, y1, _) = pts[k], pts[k + 1]
            box("GuardSkin%d_%d" % (s, k), ((x0 + x1) / 2, (y0 + y1) / 2, s * 0.8), (math.hypot(x1 - x0, y1 - y0) + 0.01, 0.012, 0.32),
                "paint_grey" if (k + s) % 3 else "rust", bevel=0.003, rot=(0, 0, math.degrees(math.atan2(y1 - y0, x1 - x0))))
    tube("SeatStalk", [(-0.75, 0.75, 0.0), (-1.15, 1.05, 0.0)], 0.03, "rust", sides=8)
    span("SeatPan", (-1.35, 1.02, -0.22), (-1.0, 1.08, 0.22), "rust", bevel=0.02)
    tube("Column", [(0.0, 1.15, 0.0), (-0.45, 1.45, 0.0)], 0.025, "rust", sides=8)
    torus("SteeringWheel", (-0.45, 1.47, 0.0), 0.2, 0.014, "paint_black", axis="x", verts=28)
    span("Linkage", (-1.3, 0.4, -0.35), (-1.05, 0.48, 0.35), "rust", bevel=0.02)


@model("harrow")
def harrow():
    W, D = 2.4, 1.8
    for i in range(5):
        z = -D / 2 + i * D / 4
        span("Bar%d" % i, (-W / 2, 0.12, z - 0.025), (W / 2, 0.17, z + 0.025), "rust", bevel=0.006)
        for j in range(8):
            x = -W / 2 + 0.15 + j * (W - 0.3) / 7 + (0.08 if i % 2 else 0.0)
            cyl("Tine%d_%d" % (i, j), (x, 0.06, z), 0.012, 0.13, "rust", verts=6, radius2=0.004, rot=(180, 0, 0))
    for s in (-1, 1):
        span("Side%d" % s, (s * W / 2 - 0.03, 0.12, -D / 2), (s * W / 2 + 0.03, 0.17, D / 2), "rust", bevel=0.006)
    tube("Chain", [(0.0, 0.17, D / 2), (-0.4, 0.05, D / 2 + 0.6), (-0.6, 0.03, D / 2 + 1.0)], 0.015, "rust", sides=6)


@model("trailer_wreck")
def trailer_wreck():
    rng = random.Random(13)
    L, W = 3.6, 1.8
    for s in (-1, 1):
        span("Rail%d" % s, (-L / 2, 0.42, s * 0.6 - 0.05), (L / 2, 0.55, s * 0.6 + 0.05), "rust", bevel=0.01)
    n = 14
    for i in range(n):
        if rng.random() < 0.22:
            continue
        x = -L / 2 + (i + 0.5) * L / n
        rot = rng.uniform(-3, 3)
        span_w = W * rng.uniform(0.7, 1.0)
        box("Board%d" % i, (x, 0.58, (W - span_w) * 0.5 * rng.choice((-1, 1))), (L / n * 0.92, 0.035, span_w),
            "timber_dark" if rng.random() < 0.6 else "timber", bevel=0.004, rot=(rot, 0, rng.uniform(-2, 2)))
    for s in (-1, 1):
        span("Side%d" % s, (-L / 2, 0.6, s * W / 2 - 0.02), (L / 2 * rng.uniform(0.3, 1.0), 0.9, s * W / 2 + 0.02), "timber_dark", bevel=0.005)
    tube("Draw", [(L / 2, 0.5, -0.6), (L / 2 + 1.1, 0.05, 0.0), (L / 2, 0.5, 0.6)], 0.04, "rust", sides=8)
    tube("Axle", [(0.0, 0.38, -0.9), (0.0, 0.38, 0.9)], 0.04, "rust", sides=8)
    wheel("Wheel", (0.0, 0.38, -0.98), 0.38, 0.17, axis="z", flat=0.08)
    cyl("Hub", (0.0, 0.1, 1.0), 0.09, 0.15, "rust", axis="z", verts=10)   # the other wheel's gone: the stub on a stone
    box("Prop", (0.0, 0.05, 1.0), (0.3, 0.12, 0.25), "stone_dark", bevel=0.04)


@model("wire_coils")
def wire_coils():
    rng = random.Random(17)
    for i, (x, z) in enumerate(((-0.5, 0.0), (0.2, 0.25), (0.15, -0.4))):
        for k in range(6):
            torus("Coil%d_%d" % (i, k), (x, 0.02 + k * 0.012, z), 0.28 + rng.uniform(-0.01, 0.01), 0.005, "wire", axis="y", verts=36)
    for k in range(8):
        a = rng.uniform(-8, 8)
        cyl("Stob%d" % k, (1.1 + (k % 4) * 0.09, 0.05 + (k // 4) * 0.08, 0.0), 0.04, 1.6, "timber", axis="z", verts=8, rot=(0, a, 0))


@model("culvert")
def culvert():
    """One end of a culvert under a track (make_scenes places one at each side): a 1 m concrete pipe, its
    invert at y 0, running back into the bank along -x and standing 0.4 m proud of a dry stone headwall (x 0),
    with a few apron stones in the burn's bed before it. Scaled to the pipe's own size."""
    # (Only 0.3 m of it behind the headwall: the rest is under the track's embankment, and drawn there it lay on the verge.)
    cyl("Pipe", (0.3, 0.5, 0.0), 0.5, 1.2, "concrete_old", axis="x", verts=32, bevel=0.0)
    cyl("Bore", (0.35, 0.5, 0.0), 0.42, 1.32, "soil", axis="x", verts=32, bevel=0.0)
    rng = random.Random(19)
    dry_stone("Head", [(0.25, -1.5), (0.25, 1.5)], 1.25, 0.5, "stone", rng, cap="turf", course=0.25)
    for k in range(7):
        stone("Apron%d" % k, (rng.uniform(0.9, 1.9), 0.05, rng.uniform(-0.9, 0.9)),
              (rng.uniform(0.25, 0.45), rng.uniform(0.12, 0.2), rng.uniform(0.25, 0.4)), "stone_dark", rng, rng.uniform(0, 180))


@model("pole")
def pole():
    cyl("Pole", (0.0, 4.0, 0.0), 0.12, 8.0, "timber_tar", verts=16, radius2=0.09, bevel=0.0)
    span("Arm", (-0.04, 7.45, -0.75), (0.04, 7.55, 0.75), "timber_tar", bevel=0.01)
    for k, z in enumerate((-0.65, -0.25, 0.25, 0.65)):
        tube("Pin%d" % k, [(0.0, 7.55, z), (0.0, 7.68, z)], 0.008, "iron", sides=6)
        cyl("Ins%d" % k, (0.0, 7.72, z), 0.035, 0.09, "ceramic", verts=12, radius2=0.025)
    for k in range(8):
        tube("Step%d" % k, [(0.0, 2.4 + k * 0.45, 0.0), (0.2 * (1 if k % 2 else -1), 2.42 + k * 0.45, 0.0)], 0.01, "iron", sides=6)
    cyl("Cap", (0.0, 8.0, 0.0), 0.095, 0.02, "iron", verts=16)


@model("pole_wire")
def pole_wire():
    tube("Wire", [(-0.5, 0.0, 0.0), (0.5, 0.0, 0.0)], 0.004, "wire", sides=6, caps=False)


@model("water_tank")
def water_tank():
    for x in (-0.7, 0.7):
        for z in (-0.45, 0.45):
            span("Pier%.1f%.1f" % (x, z), (x - 0.18, 0.0, z - 0.18), (x + 0.18, 0.9, z + 0.18), "stone", bevel=0.04)
    span("Tank", (-0.9, 0.9, -0.6), (0.9, 2.1, 0.6), "galv_old", bevel=0.01)
    for k in range(4):
        span("Seam%d" % k, (-0.91, 1.1 + k * 0.3, -0.61), (0.91, 1.12 + k * 0.3, 0.61), "rust", bevel=0.0)
    span("Lid", (-0.92, 2.1, -0.62), (0.4, 2.14, 0.62), "rust", bevel=0.005)
    tube("Outlet", [(0.6, 1.0, 0.6), (0.6, 0.6, 0.9), (0.6, 0.0, 1.1)], 0.03, "rust_light", sides=8)


@model("ram_pump")
def ram_pump():
    span("Pad", (-0.6, 0.0, -0.4), (0.6, 0.15, 0.4), "concrete_old", bevel=0.02)
    cyl("Body", (0.0, 0.35, 0.0), 0.14, 0.4, "iron", verts=16)
    cyl("Vessel", (0.0, 0.85, 0.0), 0.16, 0.7, "paint_green", verts=20)
    from kit import sphere
    sphere("Dome", (0.0, 1.2, 0.0), 0.16, "paint_green")
    tube("Drive", [(-0.15, 0.3, 0.0), (-3.0, 0.25, 0.0)], 0.05, "rust", sides=10)
    tube("Delivery", [(0.12, 0.6, 0.0), (0.5, 0.6, 0.0), (0.6, 0.1, 0.0), (2.5, 0.05, 0.2)], 0.018, "galv_old", sides=8)
    cyl("Waste", (0.0, 0.58, 0.18), 0.05, 0.1, "iron", axis="z", verts=10)


@model("trig_point")
def trig_point():
    # A tapered pillar: four sloped faces from 0.62 m square at the foot to 0.42 m at the top, 1.22 m high.
    lo, hi, H = 0.31, 0.21, 1.22
    bm = bmesh.new()
    vs = [bm.verts.new(kit.B((sx * r, y, sz * r))) for y, r in ((0.0, lo), (H, hi)) for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new((vs[i], vs[j], vs[4 + j], vs[4 + i]))
    bm.faces.new(vs[4:8])
    bm.faces.new(list(reversed(vs[0:4])))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    obj = kit._new("Pillar", bm)
    kit._finish(obj, "paint_white", 0.02)
    span("Base", (-0.5, -0.1, -0.5), (0.5, 0.08, 0.5), "concrete_old", bevel=0.03)
    cyl("TopPlate", (0.0, H + 0.01, 0.0), 0.08, 0.02, "galv_old", verts=16)
    for k in range(3):
        a = math.radians(k * 120)
        span("Groove%d" % k, (0.06 * math.cos(a) - 0.01, H, 0.06 * math.sin(a) - 0.06), (0.06 * math.cos(a) + 0.01, H + 0.012, 0.06 * math.sin(a) + 0.06),
             "concrete_old", bevel=0.0)
    span("Bracket", (-0.06, 0.6, lo - 0.035), (0.06, 0.75, lo - 0.02), "galv_old", bevel=0.004)


@model("standing_stone")
def standing_stone():
    rng = random.Random(23)
    rough_rock("Stone", (0.0, 1.45, 0.0), (0.55, 3.2, 1.05), "rock", rng, subdiv=8, amount=0.45, taper=0.45)
    for k in range(5):
        a = rng.uniform(0, 6.28)
        box("Packer%d" % k, (0.7 * math.cos(a), 0.05, 0.7 * math.sin(a)), (0.3, 0.14, 0.22), "stone", bevel=0.05,
            rot=(rng.uniform(-10, 10), rng.uniform(0, 90), rng.uniform(-10, 10)))


@model("bothy")
def bothy():
    """A one-room stone bothy, 6 by 4.5 m: rubble walls with dressed quoins, gables, a slate roof, a chimney on the east
    gable, a door and two small windows on the front (+z)."""
    W, D, T, H, R = 6.0, 4.5, 0.6, 2.1, 4.2
    span("Back", (-W / 2, 0.0, -D / 2), (W / 2, H, -D / 2 + T), "stone", bevel=0.03)
    for (a, b) in ((-W / 2, -1.85), (-1.25, -0.45), (0.45, 1.25), (1.85, W / 2)):
        span("Front%.2f" % a, (a, 0.0, D / 2 - T), (b, H, D / 2), "stone", bevel=0.03)
    span("Front_DoorHead", (-0.45, 1.9, D / 2 - T), (0.45, H, D / 2), "stone", bevel=0.03)
    for (a, b) in ((-1.85, -1.25), (1.25, 1.85)):
        span("Front_Below%.2f" % a, (a, 0.0, D / 2 - T), (b, 0.9, D / 2), "stone", bevel=0.03)
        span("Front_Above%.2f" % a, (a, 1.6, D / 2 - T), (b, H, D / 2), "stone", bevel=0.03)
        span("Lintel%.2f" % a, (a - 0.1, 1.55, D / 2 - 0.02), (b + 0.1, 1.7, D / 2 + 0.02), "stone_dark", bevel=0.02)
        span("Glass%.2f" % a, (a, 0.9, D / 2 - T * 0.5), (b, 1.6, D / 2 - T * 0.5 + 0.02), "paint_black", bevel=0.0)
        span("Sill%.2f" % a, (a - 0.05, 0.85, D / 2 - 0.05), (b + 0.05, 0.92, D / 2 + 0.06), "stone_dark", bevel=0.01)
    span("DoorLintel", (-0.6, 1.85, D / 2 - 0.02), (0.6, 2.0, D / 2 + 0.02), "stone_dark", bevel=0.02)
    span("Door", (-0.42, 0.02, D / 2 - T * 0.4), (0.42, 1.88, D / 2 - T * 0.4 + 0.05), "timber_tar", bevel=0.01)
    for s in (-1, 1):
        x0 = s * W / 2 - (T if s > 0 else 0)
        span("End%d" % s, (x0, 0.0, -D / 2), (x0 + T, H, D / 2), "stone", bevel=0.03)
        # The gable: a stack of courses stepping in to the ridge.
        for k in range(12):
            y0 = H + k * (R - H) / 12
            half = (D / 2) * (1.0 - (k + 1) / 12.0)
            span("Gable%d_%d" % (s, k), (x0, y0, -half - 0.05), (x0 + T, y0 + (R - H) / 12 + 0.01, half + 0.05), "stone", bevel=0.02)
        for k in range(7):
            for q in (-1, 1):
                span("Quoin%d_%d_%d" % (s, k, q), (s * W / 2 - 0.02 * s - (0.35 if s > 0 else 0), k * 0.3, q * D / 2 - (0.02 if q > 0 else -0.02) - (0.25 if q > 0 else 0)),
                     (s * W / 2 + (0 if s > 0 else 0.35), k * 0.3 + 0.28, q * D / 2 + (0.02 if q > 0 else -0.02) + (0 if q > 0 else 0.25)), "stone_dark", bevel=0.03)
    # The roof: two slate slopes on the wall heads, with a lead-grey ridge.
    import math as _m
    slope = _m.degrees(_m.atan2(R - H, D / 2))
    half_len = _m.hypot(R - H, D / 2) + 0.35
    for s in (-1, 1):
        box("Roof%d" % s, (0.0, (H + R) / 2 + 0.06, s * (D / 4 + 0.08)), (W + 0.3, 0.06, half_len), "slate", bevel=0.01,
            rot=(s * slope, 0, 0))
        for k in range(9):
            t = (k + 0.5) / 9
            box("Course%d_%d" % (s, k), (0.0, H + 0.08 + (R - H) * (1 - t) + 0.045, s * (D / 2 + 0.25) * t), (W + 0.3, 0.012, 0.04), "slate", bevel=0.0,
                rot=(s * slope, 0, 0))
    tube("RidgeCap", [(-W / 2 - 0.15, R + 0.12, 0.0), (W / 2 + 0.15, R + 0.12, 0.0)], 0.07, "iron", sides=8)
    span("Chimney", (W / 2 - T, R - 0.2, -0.35), (W / 2, R + 0.8, 0.35), "stone", bevel=0.03)
    cyl("Pot", (W / 2 - T / 2, R + 0.95, 0.0), 0.1, 0.3, "ceramic", verts=14, radius2=0.08)


@model("jetty")
def jetty():
    L, W = 12.0, 2.0
    for i in range(int(L / 0.25)):
        x = 0.12 + i * 0.25
        span("Plank%d" % i, (x - 0.115, 1.0, -W / 2), (x + 0.115, 1.05, W / 2), "timber" if i % 5 else "timber_dark", bevel=0.005)
    for s in (-1, 1):
        span("Stringer%d" % s, (0.0, 0.8, s * (W / 2 - 0.15) - 0.06), (L, 1.0, s * (W / 2 - 0.15) + 0.06), "timber_tar", bevel=0.01)
    for k in range(5):
        x = 0.4 + k * (L - 0.8) / 4
        for s in (-1, 1):
            cyl("Pile%d_%d" % (k, s), (x, -1.75, s * (W / 2 - 0.1)), 0.13, 5.6, "timber_tar", verts=12, bevel=0.0)   # (driven 4.5 m down: into the bed where it shelves)
        if k:
            tube("Brace%d" % k, [(x, 0.85, -W / 2 + 0.1), (x - 0.5, -1.0, W / 2 - 0.1)], 0.04, "timber_tar", sides=6)
    for s in (-1, 1):
        cyl("Bollard%d" % s, (L - 0.4, 1.25, s * (W / 2 - 0.25)), 0.11, 0.4, "iron", verts=14)
    span("Ladder", (L + 0.0, -1.0, -0.25), (L + 0.05, 1.0, 0.25), "rust", bevel=0.005)


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    spec = json.load(open(os.path.join(OUT, "materials.json")))
    kit.set_materials(spec["materials"])
    want = [a for a in args if not a.startswith("-")] or sorted(MODELS)
    os.makedirs(OUT, exist_ok=True)
    info_path = os.path.join(OUT, "models.json")
    info = json.load(open(info_path)) if os.path.exists(info_path) else {"models": {}}
    info["about"] = ("The estate scenes' models (Tools/env/scenes/scene_models.py writes them and this): each one's size in "
                     "its own frame (x along, y up, z across, metres; low its lowest point) for Tools/map/make_scenes.py.")
    for pid in want:
        kit.reset()
        MODELS[pid]()
        obj = kit.finish("SM_Scene_" + pid)
        lo, hi = kit.bounds(obj)
        kit.export(os.path.join(OUT, pid + ".glb"))
        # (kit.bounds is in Torque Shed's frame: x right, y up, z front; ours is the same.)
        info["models"][pid] = {"length": round(hi[0] - lo[0], 3), "height": round(hi[1] - lo[1], 3),
                               "width": round(hi[2] - lo[2], 3), "low": round(lo[1], 3),
                               "x": [round(lo[0], 3), round(hi[0], 3)], "z": [round(lo[2], 3), round(hi[2], 3)],
                               "faces": len(obj.data.polygons)}
        print("%s: %d faces, %.2f x %.2f x %.2f m" % (pid, len(obj.data.polygons), hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]))
    info["models"] = dict(sorted(info["models"].items()))
    json.dump(info, open(info_path, "w"), indent=1)


if __name__ == "__main__":
    main()

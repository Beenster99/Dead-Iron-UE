"""The Torridon Thane rebuilt in Blender (vehicle rebuild stage B3; Docs/VehicleRebuild.md).

A tank with no cab: a welded plate hull with sponsons over the tracks, an open driver's well at the front, an
engine deck behind the turret, a faceted welded turret with its gun, and the running gear (drive sprockets at
the front, idlers at the back, twin rubber-tyred road wheels, return rollers, cast steel track shoes).

Each part is made here to the place, pivot and outline of the part it replaces (Data/Vehicles/thane), in the
raw industrial style: flat plate with its edges showing, hard chamfered corners, weld beads at every plate
joint, bolts and rivets; round only where the real thing is round (gun, wheels, rollers, sprocket, cupola,
pipes, bolts).

    python3 Tools/vehicles/rebuild/blender/thane.py [--render DIR]     (pip bpy 5.3 on Python 3.13)
    python3 Tools/vehicles/rebuild/finish_vehicle.py thane
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind thane

Writes Data/VehiclesRebuild/thane/parts/<partId>.glb. --render DIR also saves the truck as a .blend there.
"""
import math
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)
import bmesh  # noqa: E402
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_vehicle as kv  # noqa: E402
from kit_vehicle import slab  # noqa: E402
from kit_shapes import Part  # noqa: E402

T = kv.Truck("thane")

# Surfaces the rebuilt parts gain (real materials where Dead Iron painted everything): Docs/VehicleRebuild.md;
# allowed in Data/VehiclesRebuild/thane/changes.json, written into vehicle.json by thane_finish.py.
EXTRA_TAGS = {
    "shell": ["raw_steel", "black_metal", "rubber", "glass", "canvas", "lamp_red", "lamp_amber"],
    "lampL": ["lamp_lens", "raw_steel", "rubber", "chrome"], "lampR": ["lamp_lens", "raw_steel", "rubber", "chrome"],
    "binL": ["raw_steel", "rubber"], "binR": ["raw_steel", "rubber"],
    "guardL": ["rubber", "raw_steel"], "guardR": ["rubber", "raw_steel"],
    "skirtL": ["raw_steel"], "skirtR": ["raw_steel"],
    "starter": ["brass", "raw_steel"],
    "upg_roofRack": ["raw_steel"], "upg_roofLampBar": ["chrome"], "upg_workLamps": ["chrome"],
}
for _pid, _tags in EXTRA_TAGS.items():
    for _t in _tags:
        if _t not in T.tags(_pid):
            T.parts[_pid]["surfaces"].append({"tag": _t})
SEAT_TOP = 1.62        # the driver's cushion: 76 cm under the eye (cabs.json eye y 2.38), head out of the well
TRACK_PITCH = 0.1645   # metres between track pins (the copies' spacing in vehicle.json `instances`)
N_ROUND = 64        # sides on a big round thing (wheels, sprocket, idler, gun): reads as round up close
PL = 0.025          # armour plate thickness shown at the edges (m)


def welds_on_hull(P, pts, tag, min_deg=12.0, w=0.009, h=0.0035, skip=None):
    """Weld beads along every hard edge of the convex solid of pts (a welded plate box: the turret)."""
    bm = bmesh.new()
    for p in pts:
        bm.verts.new(Vector(p))
    bmesh.ops.convex_hull(bm, input=bm.verts)
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(2), verts=bm.verts, edges=bm.edges)
    bm.normal_update()
    for e in bm.edges:
        if len(e.link_faces) != 2:
            continue
        if e.calc_face_angle(0) < math.radians(min_deg):
            continue
        a, b = e.verts[0].co.copy(), e.verts[1].co.copy()
        n = (e.link_faces[0].normal + e.link_faces[1].normal).normalized()
        if skip and skip(a, b, n):
            continue
        bead(P, a, b, tag, w=w, h=h, n=n)
    bm.free()


def sweep_tube(P, path, r, tag, n=6):
    """One connected round tube along a polyline (a rope strand, a cable): one piece, not a chain."""
    path = [Vector(q) for q in path]
    bm = bmesh.new()
    rings = []
    for i, c in enumerate(path):
        a = path[max(0, i - 1)]
        b = path[min(len(path) - 1, i + 1)]
        t = (b - a).normalized()
        u = Vector((0, 1, 0)) if abs(t.y) < 0.9 else Vector((1, 0, 0))
        u = (u - t * u.dot(t)).normalized()
        v = t.cross(u)
        rings.append([bm.verts.new(c + (u * math.cos(2 * math.pi * k / n) + v * math.sin(2 * math.pi * k / n)) * r) for k in range(n)])
    for A, B in zip(rings[:-1], rings[1:]):
        for k in range(n):
            bm.faces.new((A[k], A[(k + 1) % n], B[(k + 1) % n], B[k]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return P._add(bm, tag, 0.0)


def bead(P, a, b, tag, w=0.009, h=0.0035, n=(0, 1, 0), ripple=0.012):
    """A weld bead from a to b as one connected solid: a low lens section swept along the seam, its crown
    rippled every `ripple` metres (the stitch marks of a run of weld)."""
    a, b = Vector(a), Vector(b)
    L = (b - a).length
    if L < 1e-4:
        return
    d = (b - a).normalized()
    nn = Vector(n)
    nn = (nn - d * nn.dot(d)).normalized()
    side = d.cross(nn).normalized()
    k = max(2, int(L / (ripple / 2)) + 1)
    prof = [(-1.0, 0.0), (-0.6, 0.75), (0.0, 1.0), (0.6, 0.75), (1.0, 0.0)]
    bm = bmesh.new()
    rings = []
    for i in range(k + 1):
        t = i / k
        c = a + (b - a) * t
        hh = h * (0.82 + 0.18 * (i % 2)) * (0.6 if i in (0, k) else 1.0)
        rings.append([bm.verts.new(c + side * (x * w / 2) + nn * (y * hh - 0.0006)) for (x, y) in prof])
    m = len(prof)
    for A, B in zip(rings[:-1], rings[1:]):
        for j in range(m - 1):
            bm.faces.new((A[j], A[j + 1], B[j + 1], B[j]))
        bm.faces.new((A[m - 1], A[0], B[0], B[m - 1]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return P._add(bm, tag, 0.0)


def ring_pts(c, r, n, axis="y", phase=0.0):
    out = []
    for i in range(n):
        t = 2 * math.pi * (i + phase) / n
        if axis == "y":
            out.append(Vector((c[0] + r * math.cos(t), c[1], c[2] + r * math.sin(t))))
        elif axis == "x":
            out.append(Vector((c[0], c[1] + r * math.sin(t), c[2] + r * math.cos(t))))
        else:
            out.append(Vector((c[0] + r * math.cos(t), c[1] + r * math.sin(t), c[2])))
    return out


def bolt_ring(P, c, axis, r, k, n_out, tag, s=0.014, h=0.006, phase=0.5):
    for p in ring_pts(c, r, k, axis, phase):
        P.bolt(p, n_out, tag, s=s, h=h, stud=0)


def toothed_disc(P, cx0, cx1, cy, cz, r_root, r_tip, teeth, tag):
    """A sprocket ring: flat plate cut with square-flanked teeth (real teeth: hard edges)."""
    poly = []
    for i in range(teeth):
        t0 = 2 * math.pi * i / teeth
        dt = 2 * math.pi / teeth
        for (f, r) in ((0.0, r_root), (0.22, r_root), (0.34, r_tip), (0.66, r_tip), (0.78, r_root)):
            t = t0 + f * dt
            poly.append((cz + r * math.cos(t), cy + r * math.sin(t)))
    return P.prism(poly, "x", cx0, cx1, tag, bevel=0.0)


# ---------------------------------------------------------------------------------------------------------
# Shell: hull, sponsons, engine bay, driver's well, turret, gun, sprockets, return rollers, idler axles, and
# the brackets the upgrades bolt to (turret roof rails, the hatch console, the rear fitting beam).
# ---------------------------------------------------------------------------------------------------------
TURRET = {
    1.78: [(0.48, 1.828), (0.48, 2.184), (0.372, 1.72), (0.264, 2.4)],
    1.30: [(1.0, 1.816), (1.0, 2.128), (0.784, 1.6), (0.568, 2.56)],
    0.45: [(1.28, 1.804), (1.28, 2.171), (1.026, 1.55), (0.771, 2.68)],
    -0.30: [(1.3, 1.809), (1.3, 2.182), (1.041, 1.55), (0.783, 2.7)],
    -1.05: [(1.22, 1.854), (1.22, 2.192), (0.986, 1.62), (0.752, 2.66)],
    -1.95: [(1.0, 2.102), (1.0, 2.277), (0.878, 1.98), (0.757, 2.52)],
}
GUN_Y = 2.14
ROOF_Y = 2.77          # the turret-top upgrades' fitting height (points.json "roof")
CUPOLA = (-0.42, -0.27)
GLACIS_A, GLACIS_B = (1.55, 2.9), (1.08, 3.75)    # (y, z) of the upper glacis' top and nose edges


def glacis_y(z):
    (y0, z0), (y1, z1) = GLACIS_A, GLACIS_B
    return y0 + (y1 - y0) * (z - z0) / (z1 - z0)


def turret_pts():
    pts = []
    for z, ring in TURRET.items():
        for (x, y) in ring:
            pts += [(x, y, z), (-x, y, z)]
    return pts


def turret_top_y(x, z):
    """The turret's top surface height at (x, z) (by sampling its convex solid from above)."""
    pts = [Vector(p) for p in turret_pts()]
    bm = bmesh.new()
    for p in pts:
        bm.verts.new(p)
    bmesh.ops.convex_hull(bm, input=bm.verts)
    bm.faces.ensure_lookup_table()
    best = None
    o, d = Vector((x, 5.0, z)), Vector((0, -1, 0))
    for f in bm.faces:
        n = f.normal
        if n.y <= 1e-6:
            continue
        p0 = f.verts[0].co
        t = (p0 - o).dot(n) / d.dot(n)
        hit = o + d * t
        # inside the face (convex polygon): same side of every edge
        ok = True
        vs = [v.co for v in f.verts]
        for i in range(len(vs)):
            a, b = vs[i], vs[(i + 1) % len(vs)]
            if (b - a).cross(hit - a).dot(n) < -1e-7:
                ok = False
                break
        if ok and (best is None or hit.y > best):
            best = hit.y
    bm.free()
    return best


def build_hull(P):
    t = PL
    # Lower hull sides, belly and rear plate (side plates run past the belly and rear: their edges show).
    for s in (1, -1):
        P.box((s * (1.02 - t), 0.50, -3.56), (s * 1.02, 1.12, 3.2), "paint")
    P.box((-(1.02 - t), 0.50, -3.53), (1.02 - t, 0.50 + t, 3.2), "paint")
    P.box((-(1.02 - t), 0.50, -3.56), (1.02 - t, 1.38, -3.56 + t), "paint")
    # Lower front plate (belly to nose) and the nose beam, upper glacis to the hull top.
    for (a, b) in (((0.502, 3.2), (1.0, 3.75)),):
        d = Vector((0, b[0] - a[0], b[1] - a[1])).normalized()
        n = Vector((0, -d.z, d.y)) * -1     # outward (forward-down)
        q = [(-1.018, a[0], a[1]), (1.018, a[0], a[1]), (1.018, b[0], b[1]), (-1.018, b[0], b[1])]
        slab(P, q, n, t + 0.01, "paint", 0.002)
    P.box((-1.018, 0.995, 3.71), (1.018, 1.085, 3.75), "paint")
    d = Vector((0, GLACIS_B[0] - GLACIS_A[0], GLACIS_B[1] - GLACIS_A[1])).normalized()
    ng = Vector((0, d.z, -d.y))
    if ng.y < 0:
        ng = -ng
    q = [(-1.018, GLACIS_A[0], GLACIS_A[1]), (1.018, GLACIS_A[0], GLACIS_A[1]),
         (1.018, GLACIS_B[0], GLACIS_B[1]), (-1.018, GLACIS_B[0], GLACIS_B[1])]
    slab(P, q, ng, t + 0.01, "paint", 0.002)
    # Glacis side cheeks (close the wedge between the side plates and the glacis).
    for s in (1, -1):
        P.prism([(3.2, 0.502), (3.71, 0.98), (3.71, 1.06), (2.92, 1.50), (2.92, 1.12), (3.2, 1.12)], "x",
                s * (1.02 - t), s * 1.018, "paint", 0.0)
    # Hull top (y 1.55) from the engine bulkhead to the glacis, with the driver's well left open.
    P.box((-1.02, 1.55 - t, -1.53), (1.02, 1.55, 1.95), "paint")
    for s in (1, -1):
        P.box((s * 0.45, 1.55 - t, 1.95), (s * 1.02, 1.55, 2.9), "paint")
    # Driver's well: walls and the lip round its opening.
    for s in (1, -1):
        P.box((s * 0.45, 1.12, 1.95), (s * (0.45 - 0.012), 1.55, 2.86), "paint", 0.001)
    P.box((-0.45, 1.12, 1.95), (0.45, 1.55, 1.962), "paint", 0.001)
    P.box((-0.45, 1.12, 2.848), (0.45, glacis_y(2.86), 2.86), "paint", 0.001)
    # Weld seams: glacis to cheeks and top, lower plate to belly, the side plates' top edges.
    for s in (1, -1):
        bead(P, (s * 1.018, GLACIS_A[0], GLACIS_A[1]), (s * 1.018, GLACIS_B[0], GLACIS_B[1]), "paint", w=0.012, h=0.004, n=(s, 1, 0.5))
        bead(P, (s * 1.018, 0.502, 3.2), (s * 1.018, 1.0, 3.75), "paint", w=0.012, h=0.004, n=(s, -0.3, 1))
        bead(P, (s * 1.02, 0.505, -3.54), (s * 1.02, 0.505, 3.19), "paint", w=0.010, h=0.004, n=(s, -1, 0))
    bead(P, (-1.0, GLACIS_A[0], GLACIS_A[1] + 0.004), (1.0, GLACIS_A[0], GLACIS_A[1] + 0.004), "paint", w=0.012, h=0.004, n=(0, 1, 0.4))
    bead(P, (-1.0, 1.085, 3.752), (1.0, 1.085, 3.752), "paint", w=0.012, h=0.004, n=(0, 0.5, 1))
    bead(P, (-1.0, 0.995, 3.752), (1.0, 0.995, 3.752), "paint", w=0.012, h=0.004, n=(0, -0.5, 1))
    bead(P, (-1.0, 0.505, 3.205), (1.0, 0.505, 3.205), "paint", w=0.012, h=0.004, n=(0, -1, 0.4))
    # Belly: escape hatch (bolted ring of plate) and drain plugs, seen from underneath.
    P.box((-0.25, 0.488, -0.9), (0.25, 0.50, -0.4), "paint", 0.002)
    for x in (-0.22, 0.0, 0.22):
        for z in (-0.88, -0.42):
            P.bolt((x, 0.488, z), (0, -1, 0), "paint", s=0.016, h=0.005, stud=0)
    P.box((0.09, 0.52, -2.46), (0.21, 0.539, -2.34), "paint", 0.003)     # the sump's drain boss (the plug screws in)
    for z in (-2.9, -1.2, 1.6):
        P.cyl((0.0, 0.495, z), (0, -1, 0), 0.03, 0.012, "paint", n=12)
        P.cyl((0.0, 0.485, z), (0, -1, 0), 0.018, 0.012, "paint", n=6, bevel=0.0005)
    # Front towing lugs on the lower plate (hard plate lugs, welded).
    for s in (1, -1):
        for dx in (-0.06, 0.06):
            P.prism([(3.5, 0.74), (3.62, 0.86), (3.66, 0.82), (3.56, 0.70)], "x", s * (0.6 + dx) - 0.012, s * (0.6 + dx) + 0.012, "paint", 0.002)
    # Push-arm mounts under the nose (the dozer blade's arms pin to them): box beams off the lower front plate.
    for s in (1, -1):
        P.box((s * 0.90, 0.44, 3.12), (s * 0.985, 0.54, 3.822), "paint", 0.004)
        P.box((s * 0.885, 0.425, 3.79), (s * 1.0, 0.555, 3.822), "paint", 0.003)
        P.cyl((s * 0.9425, 0.49, 3.80), (1, 0, 0), 0.022, 0.13, "raw_steel", n=16)
        bead(P, (s * 0.90, 0.54, 3.25), (s * 0.985, 0.54, 3.25), "paint", w=0.01, h=0.004, n=(0, 1, 1))
    # Access panel on the left of the well (bolted plate) and the hull top's lifting eyes.
    P.box((0.5, 1.546, 2.03), (1.0, 1.552, 2.82), "paint", 0.001)
    for i in range(6):
        z = 2.06 + i * (0.73 / 5)
        for x in (0.525, 0.975):
            P.bolt((x, 1.552, z), (0, 1, 0), "paint", s=0.012, h=0.004, washer=False, stud=0)
    for x in (0.6, 0.75, 0.9):
        for z in (2.055, 2.795):
            P.bolt((x, 1.552, z), (0, 1, 0), "paint", s=0.012, h=0.004, washer=False, stud=0)


def build_sponsons(P):
    t = PL
    for s in (1, -1):
        X = lambda x: s * x  # noqa: E731
        # Outer plate: full height forward of the engine bay, lower over it.
        P.box((X(1.72 - t), 1.12, -1.5), (X(1.72), 1.55 - t, 2.9), "paint")
        P.box((X(1.72 - t), 1.12, -3.6), (X(1.72), 1.42 - t, -1.5), "paint")
        # Bottom plate (over the track), end plates, the step at the engine bay.
        P.box((X(1.02), 1.12, -3.6), (X(1.72 - t), 1.12 + t, 2.9), "paint")
        P.box((X(1.02), 1.12, 2.9 - t), (X(1.72 - t), 1.55 - t, 2.9), "paint")
        P.box((X(1.02), 1.12, -3.6), (X(1.72 - t), 1.42 - t, -3.6 + t), "paint")
        P.box((X(1.02), 1.42 - t, -1.5 - t), (X(1.72 - t), 1.55, -1.5), "paint")
        # Top plates; the right sponson has a stowage well (its cover is in the fixtures).
        if s > 0:
            P.box((X(1.02), 1.55 - t, -1.5), (X(1.72), 1.55, 2.9), "paint")
        else:
            P.box((X(1.02), 1.55 - t, -1.5), (X(1.72), 1.55, 0.8), "paint")
            P.box((X(1.02), 1.55 - t, 1.4), (X(1.72), 1.55, 2.9), "paint")
            P.box((X(1.02), 1.55 - t, 0.8), (X(1.34), 1.55, 1.4), "paint")
            P.box((X(1.34), 1.19, 0.8), (X(1.72), 1.19 + 0.012, 1.4), "paint", 0.001)
            P.box((X(1.34), 1.19, 0.8), (X(1.352), 1.55, 1.4), "paint", 0.001)
            for z in (0.8, 1.388):
                P.box((X(1.34), 1.19, z), (X(1.72 - t), 1.55, z + 0.012), "paint", 0.001)
        P.box((X(1.02), 1.42 - t, -3.6), (X(1.72), 1.42, -1.5), "paint")
        # Welds along the sponson's outer top and bottom edges and its front corner.
        bead(P, (X(1.72), 1.55, -1.48), (X(1.72), 1.55, 2.88), "paint", w=0.011, h=0.004, n=(s, 1, 0))
        bead(P, (X(1.72), 1.42, -3.58), (X(1.72), 1.42, -1.52), "paint", w=0.011, h=0.004, n=(s, 1, 0))
        bead(P, (X(1.72), 1.12, -3.58), (X(1.72), 1.12, 2.88), "paint", w=0.011, h=0.004, n=(s, -1, 0))
        bead(P, (X(1.72), 1.13, 2.9), (X(1.72), 1.54, 2.9), "paint", w=0.011, h=0.004, n=(s, 0, 1))
        bead(P, (X(1.03), 1.12, 2.9), (X(1.71), 1.12, 2.9), "paint", w=0.011, h=0.004, n=(0, -1, 1))
        if s < 0:      # the stowage well cover's catch plate on the sponson side
            P.box((X(1.72), 1.50, 1.06), (X(1.734), 1.54, 1.14), "paint", 0.002)
        # Rivet line where the skirt hangers bear (the skirt bolts through it).
        P.rivets((X(1.7205), 1.20, -3.5), (X(1.7205), 1.20, 2.8), 0.16, (s, 0, 0), "paint", r=0.006)
        # Tie-down cleats on the sponson top (flat plate with a hard slot look).
        for z in (-1.0, 0.25, 2.4):
            if s < 0 and 0.75 < z < 1.45:
                continue
            P.box((X(1.62), 1.55, z - 0.05), (X(1.67), 1.585, z - 0.035), "paint", 0.001)
            P.box((X(1.62), 1.55, z + 0.035), (X(1.67), 1.585, z + 0.05), "paint", 0.001)
            P.box((X(1.62), 1.575, z - 0.05), (X(1.67), 1.585, z + 0.05), "paint", 0.001)
    # Fuel filler neck on the left rear sponson (the cap is drawn by Unreal: Fix/DIFillerLook).
    P.cyl((1.38, 1.432, -2.4), (0, 1, 0), 0.05, 0.05, "paint", n=32)
    P.cyl((1.38, 1.421, -2.4), (0, 1, 0), 0.068, 0.004, "paint", n=32)
    bolt_ring(P, (1.38, 1.423, -2.4), "y", 0.06, 6, (0, 1, 0), "paint", s=0.009, h=0.003)


def build_engine_bay(P):
    t = PL
    # Bay walls (the sponsons' inner plates), floor, bulkhead and the lid's seating ledges.
    for s in (1, -1):
        P.box((s * 1.02, 1.12, -3.56), (s * (1.02 + t), 1.395, -1.5), "paint")
        P.box((s * 0.95, 1.375, -3.5), (s * 1.02, 1.385, -1.53), "paint", 0.001)
    P.box((-1.02, 1.10, -3.53), (1.02, 1.12, -1.53), "paint")
    P.box((-1.02, 1.12, -1.53), (1.02, 1.55, -1.5), "paint")
    P.box((-1.02, 1.38, -3.6), (1.02, 1.42, -3.44), "paint", 0.002)
    P.box((-1.02, 1.38, -1.56), (1.02, 1.42, -1.5), "paint", 0.002)
    bead(P, (-1.0, 1.42, -3.44), (1.0, 1.42, -3.44), "paint", w=0.008, h=0.003, n=(0, 1, 1))
    # The cross shaft through the bulkhead (Dead Iron's), now a round tube with flanges.
    P.cyl((-0.03, 1.27, -1.66), (1, 0, 0), 0.08, 0.46, "paint", n=32)
    for x in (-0.27, 0.21):
        P.cyl((x, 1.27, -1.66), (1, 0, 0), 0.105, 0.02, "paint", n=32)


def build_turret(P):
    pts = turret_pts()
    P.hull(pts, "paint", 0.004)
    welds_on_hull(P, pts, "paint", skip=lambda a, b, n: a.y < 1.6 and b.y < 1.6)
    # Turret ring and its splash guard on the hull top.
    P.cyl((0, 1.575, -0.2), (0, 1, 0), 1.0, 0.05, "paint", n=N_ROUND)
    P.cyl((0, 1.553, -0.2), (0, 1, 0), 1.03, 0.006, "paint", n=N_ROUND)
    bolt_ring(P, (0, 1.556, -0.2), "y", 1.015, 36, (0, 1, 0), "paint", s=0.012, h=0.004)
    # Mantlet: a thick plate block with chamfered corners, bolted round the gun.
    mz0, mz1 = 1.7, 1.95
    P.hull([(sx * x, y, z) for (x, y) in ((0.3, 1.96), (0.3, 2.30), (0.24, 1.9), (0.24, 2.36)) for sx in (1, -1) for z in (mz0, mz1)], "paint", 0.006)
    bolt_ring(P, (0, GUN_Y, mz1), "z", 0.155, 10, (0, 0, 1), "paint", s=0.016, h=0.006)
    for s in (1, -1):
        P.bolt((s * 0.27, 2.30, mz1 - 0.04), (0, 1, 0), "paint", s=0.014, h=0.005, stud=0)
        P.bolt((s * 0.27, 1.96, mz1 - 0.04), (0, -1, 0), "paint", s=0.014, h=0.005, stud=0)
    # Gun: barrel collar, the barrel, the fume extractor (cones at its ends), the muzzle brake (baffles).
    P.cyl((0, GUN_Y, 1.95), (0, 0, 1), 0.105, 0.10, "paint", n=N_ROUND, centred=False)
    P.cyl((0, GUN_Y, 1.85), (0, 0, 1), 0.081, 2.08, "paint", n=N_ROUND, centred=False, r2=0.076)
    P.cyl((0, GUN_Y, 3.925), (0, 0, 1), 0.077, 0.08, "paint", n=N_ROUND, centred=False, r2=0.119)
    P.cyl((0, GUN_Y, 4.005), (0, 0, 1), 0.119, 0.59, "paint", n=N_ROUND, centred=False)
    P.cyl((0, GUN_Y, 4.595), (0, 0, 1), 0.119, 0.08, "paint", n=N_ROUND, centred=False, r2=0.075)
    P.cyl((0, GUN_Y, 4.675), (0, 0, 1), 0.075, 1.60, "paint", n=N_ROUND, centred=False, r2=0.068)
    for z in (4.05, 4.55):
        P.cyl((0, GUN_Y, z), (0, 0, 1), 0.123, 0.015, "paint", n=N_ROUND)
    P.box((-0.095, 2.04, 6.27), (0.095, 2.06, 6.39), "black_metal", 0.002)
    P.box((-0.095, 2.22, 6.27), (0.095, 2.24, 6.39), "black_metal", 0.002)
    for z in (6.27, 6.325, 6.37):
        P.box((-0.095, 2.06, z), (0.095, 2.22, z + 0.02), "black_metal", 0.002)
    for s in (1, -1):
        P.box((s * 0.06, 2.06, 6.27), (s * 0.095, 2.22, 6.29), "black_metal", 0.001)
    P.cyl((0, GUN_Y, 6.39), (0, 0, 1), 0.05, 0.003, "black_metal", n=32)
    # Coaxial machine-gun port and the sight aperture on the mantlet.
    P.cyl((0.2, 2.05, 1.95), (0, 0, 1), 0.026, 0.07, "paint", n=12, centred=False)
    P.cyl((0.2, 2.05, 2.02), (0, 0, 1), 0.014, 0.03, "paint", n=10, centred=False)
    P.box((-0.25, 2.24, 1.95), (-0.17, 2.30, 1.975), "paint", 0.002)
    # Commander's hatch: a low round ring with three periscopes and a flat lid, all under the roof rails'
    # height (the roof rack, the stack and the horns fit over and beside it: it was a tall cupola with its
    # lid open, which stood in the rack and under the stack's foot).
    cx, cz = CUPOLA
    yb = turret_top_y(cx, cz) - 0.015
    P.cyl((cx, yb, cz), (0, 1, 0), 0.31, 2.70 - yb, "paint", n=N_ROUND, centred=False)
    P.cyl((cx, 2.70, cz), (0, 1, 0), 0.285, 0.03, "paint", n=N_ROUND, centred=False)
    P.tube((cx, 2.701, cz), (0, 1, 0), 0.292, 0.28, 0.006, "rubber", n=N_ROUND)
    for i in (-1, 0, 1):
        a = math.radians(90 + i * 42)
        d = Vector((math.cos(a), 0, math.sin(a)))
        c = Vector((cx, 2.745, cz)) + d * 0.215
        P.obox(c, Vector((-d.z, 0, d.x)), (0, 1, 0), d, (0.055, 0.017, 0.022), "paint", 0.002)
        P.obox(c + d * 0.0225, Vector((-d.z, 0, d.x)), (0, 1, 0), d, (0.045, 0.011, 0.001), "glass", 0.0)
    for dx in (-0.09, 0.09):
        P.box((cx + dx - 0.006, 2.73, cz - 0.24), (cx + dx + 0.006, 2.738, cz + 0.12), "paint", 0.0)
        P.box((cx + dx - 0.03, 2.70, cz - 0.31), (cx + dx + 0.03, 2.735, cz - 0.27), "paint", 0.001)
        P.cyl((cx + dx, 2.735, cz - 0.29), (1, 0, 0), 0.015, 0.07, "paint", n=12)
    P.cyl((cx, 2.735, cz - 0.29), (1, 0, 0), 0.008, 0.26, "paint", n=8)
    for dx in (-0.05, 0.05):
        P.box((cx + dx - 0.005, 2.73, cz - 0.11), (cx + dx + 0.005, 2.758, cz - 0.10), "paint", 0.0)
    P.cyl((cx, 2.756, cz - 0.105), (1, 0, 0), 0.006, 0.11, "raw_steel", n=8)
    # Loader's hatch: an octagonal lid on a ring, two stiffeners, a hinge and a grab handle.
    hx, hz = 0.55, -0.4
    P.cyl((hx, 2.672, hz), (0, 1, 0), 0.31, 0.03, "paint", n=8, centred=False)
    P.cyl((hx, 2.70, hz), (0, 1, 0), 0.285, 0.035, "paint", n=8, centred=False)
    P.cyl((hx, 2.698, hz), (0, 1, 0), 0.292, 0.006, "rubber", n=8, centred=False)
    for dx in (-0.08, 0.08):
        P.box((hx + dx - 0.006, 2.735, hz - 0.22), (hx + dx + 0.006, 2.735 + 0.0, hz + 0.22), "paint", 0.0)
    P.cyl((hx, 2.72, hz - 0.29), (1, 0, 0), 0.015, 0.3, "paint", n=12)
    P.beam((hx - 0.08, 2.735, hz + 0.18), (hx + 0.08, 2.735, hz + 0.18), 0.012, 0.004, "paint")
    for dx in (-0.08, 0.08):
        P.box((hx + dx - 0.006, 2.70, hz + 0.174), (hx + dx + 0.006, 2.735, hz + 0.186), "paint", 0.0)
    # Periscope head and its armoured hood ahead of the loader's hatch.
    y0 = turret_top_y(0.24, 0.30)
    P.box((0.15, y0 - 0.01, 0.22), (0.33, y0 + 0.06, 0.36), "paint", 0.003)
    P.box((0.17, y0 + 0.012, 0.36), (0.31, y0 + 0.048, 0.362), "glass", 0.0)
    P.box((0.14, y0 + 0.06, 0.21), (0.34, y0 + 0.072, 0.38), "paint", 0.002)
    # Lifting eyes: rings on welded pads at the four corners of the roof.
    for (x, z) in ((0.62, 0.95), (-0.62, 0.95), (0.62, -1.45), (-0.62, -1.45)):
        y = turret_top_y(x, z)
        P.box((x - 0.05, y - 0.01, z - 0.03), (x + 0.05, y + 0.012, z + 0.03), "paint", 0.002)
        P.tube((x, y + 0.045, z), (1, 0, 0), 0.04, 0.02, 0.018, "paint", n=12)
    # Smoke dischargers: three cups on a plate bracket on each front cheek.
    for s in (1, -1):
        base = Vector((s * 1.12, 2.02, 0.92))
        out = Vector((s * 0.45, 0.25, 1.0)).normalized()
        side = Vector((0, 1, 0)).cross(out).normalized()
        P.obox(base, side, out.cross(side).normalized(), out, (0.1, 0.06, 0.01), "paint", 0.002)
        for k in (-1, 0, 1):
            c = base + side * (k * 0.065) + out * 0.01
            P.cyl(c, out, 0.028, 0.14, "paint", n=12, centred=False)
            P.cyl(c + out * 0.14, out, 0.031, 0.012, "paint", n=12, centred=False)
    # Bustle rack: two rails behind the turret on welded brackets.
    for y in (2.12, 2.20):
        P.box((-0.993, y, -2.134), (0.993, y + 0.014, -2.106), "paint", 0.001)
    for x in (-0.98, -0.33, 0.33, 0.98):
        P.box((x - 0.007, 2.104, -2.134), (x + 0.007, 2.214, -2.106), "paint", 0.001)
        P.box((x - 0.007, 2.18, -2.12), (x + 0.007, 2.194, -1.94), "paint", 0.001)
        bead(P, (x - 0.007, 2.187, -1.96), (x + 0.007, 2.187, -1.96), "paint", w=0.006, h=0.003, n=(0, 1, -1))
    # Aerial base pad (the aerial is in the fixed parts).
    P.box((0.86, turret_top_y(0.9, -1.3) - 0.01, -1.34), (0.94, turret_top_y(0.9, -1.3) + 0.012, -1.26), "paint", 0.002)
    P.cyl((0.9, turret_top_y(0.9, -1.3), -1.3), (0, 1, 0), 0.035, 2.635 - turret_top_y(0.9, -1.3), "paint", n=24, centred=False)


def build_roof_rails(P):
    """Box-section rails on welded posts across the turret roof, their tops at the roof fitting height, so the
    roof upgrades (lamp bar, rack, wireless, horns) bolt to steel instead of hanging over the roof."""
    w = 0.025
    xs = (-0.92, 0.92)
    zs = (0.04, 0.58, -0.76)
    for z in zs:
        P.box((-0.92 - w, ROOF_Y - 0.05, z - w), (0.92 + w, ROOF_Y, z + w), "paint", 0.003)
    for x in xs:
        P.box((x - w, ROOF_Y - 0.05, -0.76 - w), (x + w, ROOF_Y, 0.58 + w), "paint", 0.003)
    for x in xs:
        for z in zs:
            y = turret_top_y(x, z)
            P.box((x - 0.02, y - 0.02, z - 0.02), (x + 0.02, ROOF_Y - 0.05, z + 0.02), "paint", 0.002)
            P.box((x - 0.045, y - 0.01, z - 0.045), (x + 0.045, y + 0.008, z + 0.045), "paint", 0.002)
    for x in (-0.46, 0.0, 0.46):
        for z in zs:
            y = turret_top_y(x, z)
            if y is None or y > ROOF_Y - 0.06:
                continue
            P.box((x - 0.02, y - 0.02, z - 0.02), (x + 0.02, ROOF_Y - 0.05, z + 0.02), "paint", 0.002)
    P.box((0.44, ROOF_Y - 0.015, -0.30), (0.66, ROOF_Y, 0.04), "paint", 0.002)     # the wireless set's tray
    for x in (0.45, 0.65):
        P.box((x - 0.01, ROOF_Y - 0.04, -0.30), (x + 0.01, ROOF_Y - 0.015, 0.02), "paint", 0.001)
    for z in zs:
        for x in (-0.7, -0.35, 0.35, 0.7):
            P.bolt((x, ROOF_Y, z), (0, 1, 0), "paint", s=0.012, h=0.004, washer=False, stud=0)


def build_console(P):
    """The driver's dash board, standing on the glacis on two gussets, and the head-out gauge console above
    it (the hatch-console gauges sit on its shelf)."""
    # Dash board in Dead Iron's plane, carried down to meet the glacis.
    up = Vector((0, 0.21, 0.115)).normalized()
    a0, b0 = Vector((0, 1.525, 2.994)), Vector((0, 1.549, 2.951))
    a0 -= up * 0.035
    b0 -= up * 0.035
    a1, b1 = Vector((0, 1.735, 3.109)), Vector((0, 1.759, 3.066))
    back = Vector((0, 0.115, -0.21)).normalized() * 0.004     # (4 mm thicker toward the driver: the gauges sit in it)
    b0 += back
    b1 += back
    P.hull([Vector((sx * 0.65, 0, 0)) + p for sx in (1, -1) for p in (a0, b0, a1, b1)], "paint", 0.002)
    for s in (1, -1):
        x = s * 0.56
        P.prism([(3.0, glacis_y(3.0) - 0.01), (3.1, glacis_y(3.1) - 0.01), (3.07, 1.70), (3.02, 1.62)], "x", x - 0.006, x + 0.006, "paint", 0.0)
    bead(P, (-0.64, glacis_y(2.98) + 0.003, 2.98), (0.64, glacis_y(2.98) + 0.003, 2.98), "paint", w=0.008, h=0.003, n=(0, 1, -1))
    # Console post from the board's top edge, its arm back over the driver and the shelf.
    px, pz = -0.126, 3.085
    P.box((px - 0.02, 1.74, pz - 0.02), (px + 0.02, 2.215, pz + 0.02), "paint", 0.002)
    P.box((px - 0.02, 2.175, 2.80), (px + 0.02, 2.215, pz + 0.02), "paint", 0.002)
    P.box((-0.26, 2.205, 2.73), (0.01, 2.227, 2.855), "paint", 0.002)
    P.box((-0.26, 2.19, 2.73), (0.01, 2.205, 2.742), "paint", 0.001)
    bead(P, (px - 0.02, 1.76, pz - 0.02), (px + 0.02, 1.76, pz - 0.02), "paint", w=0.006, h=0.003, n=(0, 1, -1))
    for x in (-0.23, -0.02):
        for z in (2.75, 2.835):
            P.bolt((x, 2.227, z), (0, 1, 0), "paint", s=0.01, h=0.003, washer=False, stud=0)


def build_pedestals(P):
    """Welded pedestals under the tool clips and brackets Dead Iron drew hanging over the decks (`fixtures`)."""
    for (x, z, y0, y1, hx, hz) in ((0.33, -3.52, 1.42, 1.48, 0.02, 0.04), (0.67, -3.52, 1.42, 1.48, 0.02, 0.04),
                                   (-1.69, -1.90, 1.42, 1.476, 0.03, 0.014), (-1.69, -1.0, 1.55, 1.601, 0.03, 0.014),
                                   (1.40, -1.675, 1.42, 1.501, 0.03, 0.025), (1.40, -1.855, 1.42, 1.52, 0.03, 0.007)):
        P.box((x - hx, y0 - 0.002, z - hz), (x + hx, y1, z + hz), "paint", 0.002)
        P.box((x - hx - 0.012, y0 - 0.002, z - hz - 0.012), (x + hx + 0.012, y0 + 0.006, z + hz + 0.012), "paint", 0.001)


def build_rear_beam(P):
    """The rear fitting beam: a box-section beam on two welded brackets off the hull's rear plate, its back face
    at the rear fitting point (points.json "rear", z -3.83), so the rear upgrades bolt to it."""
    P.box((-0.99, 0.59, -3.83), (0.99, 0.88, -3.70), "paint", 0.004)     # (to the hull sides: the spade's arms bolt to its ends)
    for x in (-0.6, 0.6):
        P.box((x - 0.12, 0.62, -3.70), (x + 0.12, 0.86, -3.56), "paint", 0.003)
        bead(P, (x - 0.12, 0.86, -3.565), (x + 0.12, 0.86, -3.565), "paint", w=0.008, h=0.003, n=(0, 1, -1))
    for x in (-0.66, -0.33, 0.0, 0.33, 0.66):
        for y in (0.65, 0.83):
            P.bolt((x, y, -3.83), (0, 0, -1), "paint", s=0.016, h=0.006, stud=0)


def build_running_shell(P):
    """Sprockets with their final drives, return rollers on hull brackets, idler axles and tensioners."""
    for s in (1, -1):
        X = lambda x: s * x  # noqa: E731
        cy, cz = 0.70, 3.30
        # Final drive housing (round drum) bolted to the hull side.
        P.cyl((X(1.095), cy, cz), (1, 0, 0), 0.17, 0.15, "paint", n=N_ROUND)
        bolt_ring(P, (X(1.04), cy, cz), "x", 0.19, 12, (s, 0, 0), "paint", s=0.014, h=0.005)
        P.cyl((X(1.03), cy, cz), (1, 0, 0), 0.21, 0.02, "paint", n=N_ROUND)
        # Sprocket: two toothed rings, the drum between, the hub cap with its bolts.
        for (a, b) in ((1.17, 1.21), (1.51, 1.55)):
            toothed_disc(P, X(a), X(b), cy, cz, 0.309, 0.326, 12, "paint")
        P.cyl((X(1.36), cy, cz), (1, 0, 0), 0.18, 0.30, "paint", n=N_ROUND)
        P.cyl((X(1.56), cy, cz), (1, 0, 0), 0.12, 0.02, "paint", n=48)
        bolt_ring(P, (X(1.57), cy, cz), "x", 0.09, 8, (s, 0, 0), "paint", s=0.014, h=-0.0, phase=0.0) if False else None
        for p in ring_pts((X(1.565), cy, cz), 0.085, 8, "x"):
            P.bolt(p, (s, 0, 0), "paint", s=0.012, h=0.003, washer=False, stud=0)
        # Return rollers: twin discs on a stub axle from a bolted bracket on the hull side.
        for z in (1.9, 0.2, -1.5):
            y = 0.92
            for (a, b) in ((1.21, 1.32), (1.40, 1.51)):
                P.cyl((X((a + b) / 2), y, z), (1, 0, 0), 0.11, b - a - 0.02, "rubber", n=N_ROUND)
                P.cyl((X((a + b) / 2), y, z), (1, 0, 0), 0.095, b - a, "paint", n=N_ROUND)
                P.cyl((X(b if s > 0 else a) if False else X((a + b) / 2), y, z), (1, 0, 0), 0.07, b - a + 0.006, "paint", n=32)
            P.cyl((X(1.36), y, z), (1, 0, 0), 0.05, 0.08, "paint", n=32)
            P.cyl((X(1.115), y, z), (1, 0, 0), 0.035, 0.19, "paint", n=12)
            P.box((X(1.02), y - 0.09, z - 0.09), (X(1.045), y + 0.09, z + 0.09), "paint", 0.002)
            for dy in (-0.06, 0.06):
                for dz in (-0.06, 0.06):
                    P.bolt((X(1.045), y + dy, z + dz), (s, 0, 0), "paint", s=0.012, h=0.004, stud=0)
            P.cyl((X(1.515), y, z), (1, 0, 0), 0.04, 0.01, "paint", n=12)
        # Idler axle, its crank and the tensioner block with the adjuster bolt.
        iy, iz = 0.72, -3.25
        P.box((X(1.02), iy - 0.12, iz - 0.12), (X(1.10), iy + 0.12, iz + 0.12), "paint", 0.004)
        P.cyl((X(1.13), iy, iz), (1, 0, 0), 0.06, 0.06, "paint", n=32)
        P.cyl((X(1.59), iy, iz), (1, 0, 0), 0.10, 0.04, "paint", n=48)
        for p in ring_pts((X(1.61), iy, iz), 0.07, 6, "x"):
            P.bolt(p, (s, 0, 0), "paint", s=0.012, h=0.003, washer=False, stud=0)
        P.box((X(1.02), iy + 0.12, iz - 0.04), (X(1.08), iy + 0.2, iz + 0.04), "paint", 0.002)
        P.cyl((X(1.05), iy + 0.2, iz), (0, 1, 0), 0.016, 0.05, "paint", n=6, centred=False)


def tread_field(P, s, x0, x1, z0, z1, y, tag="paint", pitch=0.034, skip=None):
    """Raised anti-slip tread (alternating lozenges, as on rolled tread plate) over a walkway at height y, on
    the side s (x0 < x1 measured outward from the middle)."""
    i = 0
    z = z0 + pitch / 2
    while z < z1 - pitch / 2:
        j = 0
        x = x0 + pitch / 2 + (pitch / 2 if i % 2 else 0)
        while x < x1 - pitch / 2:
            if not (skip and skip(x, z)):
                a = math.radians(45 if (i + j) % 2 else -45)
                ax = Vector((math.cos(a), 0, math.sin(a)))
                az = Vector((-math.sin(a), 0, math.cos(a)))
                P.obox((s * x, y + 0.0012, z), ax, (0, 1, 0), az, (0.011, 0.0016, 0.0032), tag, 0.0)
            x += pitch
            j += 1
        z += pitch
        i += 1


def build_walkways(P):
    """Tread plate on the sponson tops (the crew's walkways), round the bins, cleats and the stowage well."""
    for s in (1, -1):
        def skip(x, z, s=s):
            if 1.27 < x < 1.67 and -0.75 < z < 0.55:
                return True     # (under the bin)
            if 1.58 < x < 1.71 and any(abs(z - c) < 0.08 for c in (-1.0, 0.25, 2.4)):
                return True     # (cleats)
            if s < 0 and 1.30 < x and 0.76 < z < 1.44:
                return True     # (the stowage well)
            return False
        tread_field(P, s, 1.045, 1.69, -1.47, 2.87, 1.55, skip=skip)


def build_tow_cable(P):
    """A steel tow rope (three twisted strands) coiled flat on the right rear sponson in welded clips, its
    two eyes over the hooks at the front of the coil."""
    path = []
    xa, xb, y = -1.60, -1.46, 1.42 + 0.014
    za, zb = -1.66, -3.38
    for k in range(41):
        path.append(Vector((xa, y, za + (zb - za) * k / 40)))
    for k in range(1, 12):
        t = math.pi * k / 12
        path.append(Vector(((xa + xb) / 2 - (xb - xa) / 2 * math.cos(t), y, zb - 0.07 * math.sin(t))))
    for k in range(41):
        path.append(Vector((xb, y, zb + (za - zb) * k / 40)))
    rope_r, strand_r = 0.013, 0.0072
    pts, Ls = [path[0]], [0.0]
    for q in path[1:]:
        seg = (q - pts[-1]).length
        k = max(1, int(seg / 0.008))
        for i in range(1, k + 1):
            pts.append(pts[-1] + (q - pts[-1]) * (1.0 / (k - i + 1)))
            Ls.append(Ls[-1] + seg / k)
    for st in range(3):
        strand = []
        for i, c in enumerate(pts):
            a = pts[max(0, i - 1)]
            b = pts[min(len(pts) - 1, i + 1)]
            dn = (b - a).normalized()
            u = Vector((0, 1, 0))
            v = dn.cross(u).normalized()
            ph = Ls[i] / 0.09 * 2 * math.pi + st * 2 * math.pi / 3
            strand.append(c + (u * math.cos(ph) + v * math.sin(ph)) * (rope_r - strand_r))
        sweep_tube(P, strand, strand_r, "raw_steel", n=8)
    # Eyes (thimbles) at the front ends and the hooks they sit on; clips along the runs.
    for x in (xa, xb):
        P.tube((x, y + 0.004, za + 0.05), (0, 1, 0), 0.042, 0.024, 0.02, "raw_steel", n=24)
        P.cyl((x, 1.44, za + 0.05), (0, 1, 0), 0.016, 0.06, "paint", n=12, centred=False)
        P.box((x - 0.03, 1.42, za + 0.02), (x + 0.03, 1.44, za + 0.08), "paint", 0.002)
    for z in (-2.0, -2.6, -3.2):
        for x in (xa, xb):
            P.box((x - 0.028, 1.42, z - 0.015), (x - 0.02, 1.462, z + 0.015), "paint", 0.001)
            P.box((x + 0.02, 1.42, z - 0.015), (x + 0.028, 1.462, z + 0.015), "paint", 0.001)
            P.box((x - 0.028, 1.454, z - 0.015), (x + 0.028, 1.462, z + 0.015), "raw_steel", 0.001)


def build_rear_fittings(P):
    """Exhaust silencers on the rear plate (blackened steel, heat shields over them), the rear lamp clusters
    in steel guards, and the work-lamp shelves (the rear work lamps sit on them)."""
    for s in (1, -1):
        x = s * 0.30
        P.box((x - 0.12, 0.98, -3.80), (x + 0.12, 1.24, -3.585), "black_metal", 0.006)
        for z in (-3.62, -3.76):
            P.box((x - 0.125, 0.975, z - 0.012), (x + 0.125, 1.245, z + 0.012), "black_metal", 0.002)
        for y in (1.04, 1.18):
            P.box((x - 0.03, y - 0.02, -3.585), (x + 0.03, y + 0.02, -3.56), "paint", 0.002)
        # tailpipe: up out of the silencer and back, a cut lip, a raw steel clamp
        tx = s * 0.6
        P.cyl((x + s * 0.08, 1.27, -3.70), (0, 1, 0), 0.045, 0.07, "black_metal", n=32)
        P.beam((x + s * 0.08, 1.30, -3.70), (tx, 1.30, -3.70), 0.09, 0.09, "black_metal") if False else None
        P.cyl(((x + s * 0.08 + tx) / 2, 1.30, -3.70), (1, 0, 0), 0.045, abs(tx - x - s * 0.08) + 0.09, "black_metal", n=32)
        P.cyl((tx, 1.30, -3.70), (0, 0, 1), 0.045, 0.26, "black_metal", n=32)
        P.tube((tx, 1.30, -3.83), (0, 0, 1), 0.05, 0.04, 0.01, "black_metal", n=32)
        P.tube((tx, 1.30, -3.62), (0, 0, 1), 0.054, 0.045, 0.03, "raw_steel", n=32)
        P.box((tx - 0.012, 1.10, -3.635), (tx + 0.012, 1.255, -3.605), "paint", 0.002)
        # heat shield over the silencer: raw steel with pressed slots
        P.box((x - 0.13, 1.248, -3.81), (x + 0.13, 1.256, -3.58), "raw_steel", 0.001)
        for k in range(5):
            zz = -3.785 + k * 0.045
            P.box((x - 0.10, 1.256, zz - 0.006), (x + 0.10, 1.259, zz + 0.006), "raw_steel", 0.0)
        # lamp cluster: a red and an amber lens in a box guard, on the rear plate's top corner
        lx = s * 0.85
        P.box((lx - 0.09, 1.20, -3.59), (lx + 0.09, 1.34, -3.56), "paint", 0.003)
        P.cyl((lx - 0.04, 1.27, -3.59), (0, 0, -1), 0.032, 0.012, "lamp_red", n=40, centred=False)
        P.cyl((lx + 0.04, 1.27, -3.59), (0, 0, -1), 0.032, 0.012, "lamp_amber", n=40, centred=False)
        for xx in (lx - 0.04, lx + 0.04):
            P.tube((xx, 1.27, -3.596), (0, 0, 1), 0.036, 0.031, 0.008, "raw_steel", n=40)
        for (a, b) in (((-0.09, 1.20), (-0.09, 1.34)), ((0.09, 1.20), (0.09, 1.34)), ((-0.09, 1.34), (0.09, 1.34)), ((0, 1.20), (0, 1.34))):
            P.beam((lx + a[0], a[1], -3.65), (lx + b[0], b[1], -3.65), 0.008, 0.008, "paint", up=(0, 0, 1))
        for (a, y) in ((-0.09, 1.20), (0.09, 1.20), (-0.09, 1.34), (0.09, 1.34)):
            P.beam((lx + a, y, -3.59), (lx + a, y, -3.65), 0.008, 0.008, "paint")
        # work-lamp shelf
        wx = s * 0.55
        P.box((wx - 0.09, 0.925, -4.04), (wx + 0.09, 0.9385, -3.585), "paint", 0.002)
        P.prism([(-3.585, 0.925), (-3.585, 0.80), (-3.70, 0.925)], "x", wx - 0.006, wx + 0.006, "paint", 0.0)
        P.box((wx - 0.09, 0.80, -3.585), (wx + 0.09, 0.94, -3.56), "paint", 0.002)
        for dx in (-0.06, 0.06):
            P.bolt((wx + dx, 0.9385, -3.95), (0, 1, 0), "raw_steel", s=0.012, h=0.004, washer=False, stud=0)


def build_bustle_tarp(P):
    """A rolled tarpaulin strapped in the bustle rack."""
    c = Vector((0.0, 2.17, -2.03))
    P.cyl(c, (1, 0, 0), 0.075, 1.6, "canvas", n=24)
    for x in (-0.79, 0.79):
        P.cyl((x, c.y, c.z), (1, 0, 0), 0.065, 0.03, "canvas", n=24)
    for x in (-0.55, 0.0, 0.55):
        P.tube((x, c.y, c.z), (1, 0, 0), 0.081, 0.074, 0.035, "black_metal", n=24)
        P.box((x - 0.02, c.y + 0.07, c.z - 0.012), (x + 0.02, c.y + 0.085, c.z + 0.012), "raw_steel", 0.001)


def build_grab_handles(P):
    """Round-bar grab handles welded to the turret roof's rear corners and the glacis, for climbing on."""
    for (x0, x1, z) in ((0.45, 0.70, -1.75), (-0.70, -0.45, -1.75)):
        y = turret_top_y((x0 + x1) / 2, z)
        for x in (x0, x1):
            P.cyl((x, y + 0.03, z), (0, 1, 0), 0.011, 0.07, "paint", n=12)
        P.cyl(((x0 + x1) / 2, y + 0.065, z), (1, 0, 0), 0.011, x1 - x0 + 0.022, "paint", n=12)
    for s in (1, -1):
        z = 3.05
        y = glacis_y(z)
        for dz in (-0.12, 0.12):
            P.cyl((s * 0.96, y + 0.03, z + dz), (0, 1, 0), 0.011, 0.08, "paint", n=12)
        P.cyl((s * 0.96, y + 0.068, z), (0, 0, 1), 0.011, 0.26, "paint", n=12)


def build_shell():
    P = T.part("shell")
    build_hull(P)
    build_sponsons(P)
    build_engine_bay(P)
    build_turret(P)
    build_roof_rails(P)
    build_console(P)
    build_rear_beam(P)
    build_pedestals(P)
    build_running_shell(P)
    build_walkways(P)
    build_tow_cable(P)
    build_rear_fittings(P)
    build_bustle_tarp(P)
    build_grab_handles(P)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Skirts, bins, mudguards, headlamps
# ---------------------------------------------------------------------------------------------------------
def build_skirt(P, s):
    X = lambda x: s * x  # noqa: E731
    x0, x1 = 1.722, 1.743
    for (z0, z1, front) in ((0.86, 2.85, True), (-1.19, 0.855, False), (-3.3, -1.195, False)):
        z0b = z0 + (0.0 if not (z0 < -3) else 0.14)
        z1b = z1 - (0.18 if front else 0.0)
        P.prism([(z0b, 0.62), (z1b, 0.62), (z1, 0.62 + (0.18 if front else 0.0)), (z1, 1.14), (z0, 1.14), (z0, 0.62 + (0.14 if z0 < -3 else 0.0))],
                "x", X(x0), X(x1), "paint", 0.002)
        # Inner stiffeners: a bottom lip and uprights.
        P.box((X(1.70), 0.62, z0b + 0.02), (X(x0), 0.66, z1b - 0.02), "paint", 0.001)
        for z in (z0 + 0.25, (z0 + z1) / 2, z1 - 0.25):
            P.box((X(1.70), 0.66, z - 0.015), (X(x0), 1.12, z + 0.015), "paint", 0.001)
        # Bolts along the top into the sponson, and a lifting slot plate.
        k = max(2, int((z1 - z0) / 0.3))
        for i in range(k + 1):
            z = z0 + 0.08 + (z1 - z0 - 0.16) * i / k
            P.bolt((X(x1), 1.10, z), (s, 0, 0), "raw_steel", s=0.014, h=0.004, washer=False, stud=0)
    for b in T.bolts("skirtL" if s > 0 else "skirtR"):
        P.bolt((X(x1), b.y, b.z), (s, 0, 0), "raw_steel", s=0.016, h=0.005, washer=False, stud=0)


def build_bin(P, s):
    X = lambda x: s * x  # noqa: E731
    xi, xo = 1.30, 1.62
    y0, y1 = 1.55, 1.90
    z0, z1 = -0.70, 0.50
    t = 0.003
    # Folded sheet box: walls, floor, foot flanges bolted to the sponson top.
    P.box((X(xi), y0, z0), (X(xo), y0 + t, z1), "paint", 0.001)
    P.box((X(xo - t), y0, z0), (X(xo), y1, z1), "paint", 0.001)
    P.box((X(xi), y0, z0), (X(xi + t), y1, z1), "paint", 0.001)
    P.box((X(xi + t), y0 + t, z0), (X(xo - t), y1, z0 + t), "paint", 0.001)
    P.box((X(xi + t), y0 + t, z1 - t), (X(xo - t), y1, z1), "paint", 0.001)
    # Pressed stiffening swages on the outer face (shallow, flat topped).
    for z in (-0.4, -0.1, 0.2):
        P.prism([(z - 0.03, 0), (z - 0.02, 0.004), (z + 0.02, 0.004), (z + 0.03, 0)], "y", 0, 0, "paint") if False else None
        P.hull([(X(xo), y, zz) for y in (1.60, 1.85) for zz in (z - 0.03, z + 0.03)] +
               [(X(xo + 0.004), y, zz) for y in (1.61, 1.84) for zz in (z - 0.02, z + 0.02)], "paint", 0.0)
    # Lid with its lip turned down, hinged on the inboard side, two hasps outboard.
    P.box((X(xi), 1.90, -0.72), (X(1.64), 1.925, 0.52), "paint", 0.002)
    P.box((X(1.636), 1.875, -0.72), (X(1.64), 1.90, 0.52), "paint", 0.001)
    for z in (-0.5, 0.3):
        P.cyl((X(xi + 0.01), 1.905, z), (0, 0, 1), 0.01, 0.16, "paint", n=12)
        P.cyl((X(xi + 0.01), 1.905, z), (0, 0, 1), 0.0045, 0.18, "raw_steel", n=8)
        P.box((X(xi + 0.01), 1.925, z - 0.07), (X(xi + 0.12), 1.928, z + 0.07), "paint", 0.0)
        for dz in (-0.04, 0.04):
            P.rivet((X(xi + 0.08), 1.928, z + dz), (0, 1, 0), "paint", r=0.005)
    for z in (-0.45, 0.25):
        P.box((X(1.62), 1.83, z - 0.025), (X(1.632), 1.895, z + 0.025), "raw_steel", 0.001)
        P.box((X(1.62), 1.79, z - 0.02), (X(1.634), 1.82, z + 0.02), "raw_steel", 0.001)
    P.box((X(xi + t), 1.897, z0 + t), (X(xo - t), 1.90, z1 - t), "rubber", 0.0)
    for zb in T.bolts("binL" if s > 0 else "binR"):
        P.bolt((X(xo), zb.y, zb.z), (s, 0, 0), "paint", s=0.014, h=0.005, washer=False, stud=0)


def build_guard(P, s):
    X = lambda x: s * x  # noqa: E731
    # Top plate, the front lip folded down, side flanges, stiffeners underneath, bolts at the sponson.
    P.box((X(1.04), 1.13, 2.9), (X(1.72), 1.15, 3.62), "paint", 0.002)
    P.hull([(X(x), y, z) for x in (1.04, 1.72) for (y, z) in ((1.13, 3.62), (1.15, 3.62), (0.98, 3.64), (0.98, 3.66), (1.15, 3.66))], "paint", 0.002)
    for x in (1.04, 1.70):
        P.box((X(x), 1.08, 2.92), (X(x + 0.02), 1.13, 3.62), "paint", 0.001)
    for z in (3.12, 3.38):
        P.box((X(1.06), 1.10, z - 0.012), (X(1.70), 1.13, z + 0.012), "paint", 0.001)
    P.box((X(1.04), 1.12, 2.9), (X(1.72), 1.13, 2.94), "paint", 0.001)
    P.box((X(1.06), 0.80, 3.652), (X(1.70), 0.985, 3.664), "rubber", 0.002)
    P.box((X(1.06), 0.965, 3.664), (X(1.70), 1.0, 3.669), "raw_steel", 0.001)
    for k in range(6):
        P.bolt((X(1.10 + k * 0.11), 0.982, 3.669), (0, 0, 1), "raw_steel", s=0.012, h=0.004, washer=False, stud=0)
    tread_field(P, s, 1.06, 1.70, 2.95, 3.60, 1.15)
    for b in T.bolts("guardL" if s > 0 else "guardR"):
        P.bolt((b.x, 1.15, b.z), (0, 1, 0), "paint", s=0.014, h=0.003, washer=False, stud=0)
    for x in (1.1, 1.4, 1.66):
        P.bolt((X(x), 1.15, 2.92), (0, 1, 0), "paint", s=0.012, h=0.003, washer=False, stud=0)


def build_lamp(P, s):
    """Headlamp: a round steel body, a chrome-steel bezel with its rubber seal, a fluted glass lens with the
    reflector behind it, a square bar guard on four struts, a stem to a foot plate on the glacis."""
    cx, cy = s * 0.8, 1.44
    P.cyl((cx, cy, 3.30), (0, 0, 1), 0.085, 0.085, "paint", n=N_ROUND, centred=False)
    P.cyl((cx, cy, 3.296), (0, 0, 1), 0.06, 0.006, "paint", n=48, centred=False, r2=0.084)
    P.tube((cx, cy, 3.389), (0, 0, 1), 0.083, 0.074, 0.006, "rubber", n=N_ROUND)
    P.tube((cx, cy, 3.398), (0, 0, 1), 0.092, 0.070, 0.014, "chrome", n=N_ROUND)
    P.cyl((cx, cy, 3.384), (0, 0, 1), 0.071, 0.004, "raw_steel", n=N_ROUND, centred=False)
    P.cyl((cx, cy, 3.388), (0, 0, 1), 0.071, 0.006, "lamp_lens", n=N_ROUND, centred=False)
    for k in range(-5, 6):      # the lens' flutes (vertical prisms)
        x = cx + k * 0.0115
        h = math.sqrt(max(0.0, 0.066 ** 2 - (k * 0.0115) ** 2))
        if h > 0.01:
            P.box((x - 0.004, cy - h, 3.394), (x + 0.004, cy + h, 3.3965), "lamp_lens", 0.001)
    P.cyl((cx, cy, 3.394), (0, 0, 1), 0.012, 0.004, "lamp_lens", n=24, centred=False)
    for k in range(6):          # bezel screws
        t = 2 * math.pi * (k + 0.5) / 6
        P.bolt((cx + 0.081 * math.cos(t), cy + 0.081 * math.sin(t), 3.405), (0, 0, 1), "raw_steel", s=0.007, h=0.0025, washer=False, stud=0)
    g = 0.103
    for (a, b) in (((-g, -g), (g, -g)), ((-g, g), (g, g)), ((-g, -g), (-g, g)), ((g, -g), (g, g)), ((0, -g), (0, g)), ((-g, 0), (g, 0))):
        P.beam((cx + a[0], cy + a[1], 3.409), (cx + b[0], cy + b[1], 3.409), 0.008, 0.010, "paint", up=(0, 0, 1))
    for (a, b) in ((-g, -g), (g, -g), (-g, g), (g, g)):
        P.beam((cx + a, cy + b, 3.31), (cx + a, cy + b, 3.409), 0.008, 0.008, "paint")
        P.beam((cx + a, cy + b, 3.32), (cx + a * 0.8, cy + b * 0.8, 3.32), 0.008, 0.008, "paint")
        bead(P, (cx + a * 0.8, cy + b * 0.8, 3.315), (cx + a * 0.8, cy + b * 0.8, 3.325), "paint", w=0.005, h=0.002, n=(a, b, 0))
    # Stem and a foot plate lying on the glacis, two screws in it, the cable gland under the body.
    P.box((cx - 0.015, 1.30, 3.33), (cx + 0.015, 1.36, 3.38), "paint", 0.002)
    foot = [(cx - 0.04, glacis_y(3.32) + 0.002, 3.32), (cx + 0.04, glacis_y(3.32) + 0.002, 3.32),
            (cx + 0.04, glacis_y(3.36) + 0.002, 3.36), (cx - 0.04, glacis_y(3.36) + 0.002, 3.36)]
    d = Vector((0, GLACIS_B[0] - GLACIS_A[0], GLACIS_B[1] - GLACIS_A[1])).normalized()
    n = Vector((0, d.z, -d.y))
    if n.y < 0:
        n = -n
    slab(P, [Vector(q) + n * 0.008 for q in foot], n, 0.008, "paint", 0.001)
    for dx in (-0.025, 0.025):
        P.bolt(Vector((cx + dx, glacis_y(3.34) + 0.002, 3.34)) + n * 0.008, n, "raw_steel", s=0.01, h=0.003, washer=False, stud=0)
    P.cyl((cx + s * 0.03, cy - 0.085, 3.33), (0, 1, 0), 0.008, 0.02, "rubber", n=12)
    for b in T.bolts("lampL" if s > 0 else "lampR"):
        if b.y > 1.5:
            P.bolt((cx, cy + 0.085, 3.35), (0, 1, 0), "raw_steel", s=0.01, h=0.003, washer=False, stud=0)
        else:
            P.bolt((cx + s * 0.085, cy, 3.35), (s, 0, 0), "raw_steel", s=0.01, h=0.003, washer=False, stud=0)


# ---------------------------------------------------------------------------------------------------------
# Engine deck lid, radiator, fan, starter
# ---------------------------------------------------------------------------------------------------------
def build_lid():
    P = T.part("lid")
    y0, y1 = 1.42, 1.44
    # Frame: border strips, a spine down the middle, solid plate front and back of the grilles.
    P.box((-0.99, y0, -1.86), (0.99, y1, -1.56), "paint", 0.002)
    P.box((-0.99, y0, -3.44), (0.99, y1, -3.18), "paint", 0.002)
    for s in (1, -1):
        P.box((s * 0.85, y0, -3.18), (s * 0.99, y1, -1.86), "paint", 0.002)
    P.box((-0.08, y0, -3.18), (0.08, y1, -1.86), "paint", 0.002)
    # Louvres in the two grilles: slats tipped 35 degrees, on rails.
    ang = math.radians(35)
    ay = Vector((0, math.cos(ang), math.sin(ang)))
    az = Vector((0, -math.sin(ang), math.cos(ang)))
    for s in (1, -1):
        xa, xb = s * 0.08, s * 0.85
        z = -3.15
        while z < -1.89:
            P.obox(((xa + xb) / 2, 1.44, z), (1, 0, 0), ay, az, (abs(xb - xa) / 2, 0.002, 0.026), "paint", 0.0005)
            z += 0.045
        for x in (0.32, 0.6):
            P.box((s * x - 0.01, y0 - 0.0, -3.18), (s * x + 0.01, 1.462, -1.86), "paint", 0.001)
        xa2, xb2 = sorted((s * 0.09, s * 0.84))
        P.mesh_grid(xa2, xb2, -3.17, -1.87, 0, 0.025, 0.0025, "raw_steel", depth=0.002) if False else None
        k = 0
        while xa2 + k * 0.025 <= xb2:
            x = xa2 + k * 0.025
            P.box((x - 0.0012, 1.462, -3.17), (x + 0.0012, 1.4645, -1.87), "raw_steel", 0.0)
            k += 1
        z = -3.17
        while z <= -1.87:
            P.box((xa2, 1.4645, z - 0.0012), (xb2, 1.467, z + 0.0012), "raw_steel", 0.0)
            z += 0.025
    # Raised edge strips (top hat) round the grilles and a rivet line on each.
    for z in (-1.86, -3.18):
        P.box((-0.99, y1, z - 0.02), (0.99, 1.455, z + 0.02), "paint", 0.002)
        P.rivets((-0.95, 1.455, z), (0.95, 1.455, z), 0.09, (0, 1, 0), "paint", r=0.005)
    for x in (-0.95, 0.95):
        P.box((x - 0.02, y1, -3.42), (x + 0.02, 1.455, -1.58), "paint", 0.002)
    # Hinge straps and knuckles at the front edge, the bolt heads (Dead Iron's bolt points).
    for x in (-0.7, -0.25, 0.25, 0.7):
        P.box((x - 0.03, y1, -1.70), (x + 0.03, 1.448, -1.566), "paint", 0.001)
        P.cyl((x, 1.438, -1.572), (1, 0, 0), 0.011, 0.07, "raw_steel", n=10)
    for b in T.bolts("lid"):
        P.bolt((b.x, 1.44, b.z), (0, 1, 0), "raw_steel", s=0.016, h=0.007, washer=True, stud=0.003)
    # Lifting handles at the back edge (round bar on welded feet).
    for x in (-0.35, 0.35):
        for dx in (-0.08, 0.08):
            P.box((x + dx - 0.012, y1, -3.41), (x + dx + 0.012, 1.445, -3.37), "raw_steel", 0.001)
            P.beam((x + dx, 1.445, -3.39), (x + dx, 1.495, -3.39), 0.012, 0.012, "raw_steel", up=(1, 0, 0))
        P.beam((x - 0.086, 1.489, -3.39), (x + 0.086, 1.489, -3.39), 0.012, 0.012, "raw_steel")
    return [P]


def build_radiator():
    P = T.part("radiator")
    x0, x1 = -0.90, -0.52
    # Core: fins between thin tubes (black), side channels and header tanks (engine paint).
    z = -2.995
    while z < -2.205:
        P.box((x0, 1.16, z), (x1, 1.33, z + 0.0012), "black_metal", 0.0)
        z += 0.008
    for x in [x0 + 0.02 + i * 0.034 for i in range(11)]:
        P.box((x - 0.004, 1.16, -3.0), (x + 0.004, 1.33, -2.20), "black_metal", 0.0)
    P.box((x0 - 0.02, 1.15, -3.32), (x0, 1.36, -2.18), "paint_engine", 0.002)
    P.box((x1, 1.15, -3.32), (x1 + 0.02, 1.36, -2.18), "paint_engine", 0.002)
    P.box((x0, 1.15, -3.32), (x1, 1.36, -3.0), "paint_engine", 0.003)
    P.box((x0, 1.15, -2.20), (x1, 1.36, -2.18), "paint_engine", 0.002)
    P.box((x0, 1.15, -3.0), (x1, 1.16, -2.20), "paint_engine", 0.0)
    # Seams and bolts on the header tank, the filler neck (the cap is drawn by Unreal), hose outlets.
    bead(P, (x0, 1.36, -3.0), (x1, 1.36, -3.0), "paint_engine", w=0.006, h=0.002, n=(0, 1, 1))
    P.cyl((-0.70, 1.37, -3.10), (0, 1, 0), 0.024, 0.03, "paint_engine", n=32)
    P.cyl((-0.70, 1.361, -3.10), (0, 1, 0), 0.034, 0.004, "paint_engine", n=32)
    P.cyl((-0.86, 1.25, -3.322), (0, 0, 1), 0.025, 0.004, "paint_engine", n=12)
    P.box((x0, 1.34, -2.27), (x1, 1.36, -2.20), "paint_engine", 0.002)
    for b in T.bolts("radiator"):
        P.bolt((b.x, 1.36, b.z), (0, 1, 0), "paint_engine", s=0.013, h=0.004, stud=0)
    for x in (x0 + 0.03, x1 - 0.03):
        for z in (-3.29, -3.03):
            P.rivet((x, 1.36, z), (0, 1, 0), "paint_engine", r=0.005)
    return [P]


def build_fan():
    P = T.part("fan")
    c = Vector((0.72, 1.26, -3.3088))
    P.cyl(c, (0, 0, 1), 0.035, 0.04, "paint_engine", n=32)
    P.cyl(c + Vector((0, 0, -0.008)), (0, 0, 1), 0.052, 0.004, "paint_engine", n=6)
    for i in range(6):
        a = 2 * math.pi * i / 6 + math.pi / 2
        d = Vector((math.cos(a), math.sin(a), 0))
        side = Vector((0, 0, 1)).cross(d).normalized()
        tw = math.radians(28)
        ay = (side * math.cos(tw) + Vector((0, 0, 1)) * math.sin(tw)).normalized()
        az = d.cross(ay).normalized()
        P.obox(c + d * 0.077, d, ay, az, (0.041, 0.024, 0.0016), "paint_engine", 0.0005)
        for k in (0.045, 0.06):
            P.rivet(c + d * k + Vector((0, 0, 0.003)), (0, 0, 1), "paint_engine", r=0.0035)
    return [P]


def build_starter():
    P = T.part("starter")
    c = Vector((-0.27, 1.2, 0))
    P.cyl((c.x, c.y, -3.33), (0, 0, 1), 0.052, 0.225, "paint_engine", n=48, centred=False)
    P.cyl((c.x, c.y, -3.37), (0, 0, 1), 0.04, 0.04, "paint_engine", n=32, centred=False)
    P.cyl((c.x, c.y, -3.335), (0, 0, 1), 0.056, 0.01, "paint_engine", n=48, centred=False)
    P.box((c.x - 0.06, c.y - 0.06, -3.105), (c.x + 0.06, c.y + 0.06, -3.09), "paint_engine", 0.003)
    for (dx, dy) in ((-0.045, -0.045), (0.045, -0.045), (-0.045, 0.045), (0.045, 0.045)):
        P.bolt((c.x + dx, c.y + dy, -3.09), (0, 0, 1), "paint_engine", s=0.012, h=0.006, stud=0.004)
    for a in (math.radians(135), math.radians(-45)):
        d = Vector((math.cos(a), math.sin(a), 0))
        P.beam(Vector((c.x, c.y, -3.33)) + d * 0.054, Vector((c.x, c.y, -3.105)) + d * 0.054, 0.006, 0.006, "raw_steel")
    P.cyl((c.x, c.y + 0.050, -3.2), (0, 1, 0), 0.008, 0.01, "brass", n=12, centred=False)
    P.cyl((c.x, c.y + 0.054, -3.2), (0, 1, 0), 0.006, 0.006, "brass", n=6, centred=False)
    for b in T.bolts("starter"):
        P.bolt(b, (0, 0, -1), "paint_engine", s=0.01, h=0.003, washer=False, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# Running gear meshes (one each, drawn at every copy's place: vehicle.json `instances`)
# ---------------------------------------------------------------------------------------------------------
def build_road_wheel():
    """Twin rubber-tyred road wheel about local x (+x is inboard at every copy), with its hub, the arm up to the
    suspension housing bolted on the hull side."""
    P = T.part("roadWheel")
    for s in (1, -1):
        a0, a1 = s * 0.045, s * 0.175
        lo, hi = min(a0, a1), max(a0, a1)
        P.sweep_ring((0, 0, 0), (1, 0, 0), [(0.300, lo + 0.004), (0.350, lo), (0.360, lo + 0.012), (0.360, hi - 0.012), (0.350, hi), (0.300, hi - 0.004)], "rubber", n=N_ROUND)
        P.tube(((lo + hi) / 2, 0, 0), (1, 0, 0), 0.303, 0.27, hi - lo + 0.006, "paint", n=N_ROUND)
        P.cyl(((lo + hi) / 2, 0, 0), (1, 0, 0), 0.27, 0.012, "paint", n=N_ROUND)
        # Pressed disc: a raised flat ring and six flats (no curves) between hub and rim.
        P.cyl(((lo + hi) / 2 - s * 0.0, 0, 0), (1, 0, 0), 0.17, 0.03, "paint", n=48)
    P.cyl((0, 0, 0), (1, 0, 0), 0.10, 0.38, "paint", n=32)
    P.cyl((-0.195, 0, 0), (1, 0, 0), 0.075, 0.03, "paint", n=48)
    for p in ring_pts((-0.21, 0, 0), 0.05, 6, "x"):
        P.bolt(p, (-1, 0, 0), "paint", s=0.012, h=0.004, washer=False, stud=0)
    for p in ring_pts((-0.125, 0, 0), 0.13, 8, "x"):
        P.bolt(p, (-1, 0, 0), "paint", s=0.014, h=0.004, washer=False, stud=0)
    # Arm and housing (paint_frame): boss on the axle, a plate arm, the housing against the hull side.
    P.cyl((0.215, 0, 0), (1, 0, 0), 0.07, 0.06, "paint_frame", n=48)
    P.beam((0.225, 0.0, 0.0), (0.33, 0.26, 0.0), 0.09, 0.05, "paint_frame", up=(0, 0, 1))
    P.box((0.30, 0.16, -0.12), (0.36, 0.36, 0.12), "paint_frame", 0.004)
    for dy in (0.19, 0.33):
        for dz in (-0.09, 0.09):
            P.bolt((0.30, dy, dz), (-1, 0, 0), "paint_frame", s=0.014, h=0.005, stud=0)
    return [P]


def build_track_plate():
    """A cast steel track shoe: plate, grouser, guide horn, hinge knuckles and pins (local: y +0.1 the horn side,
    toward the wheels; z along the track)."""
    P = T.part("trackPlate")
    P.hull([(x, y, z) for x in (-0.305, 0.305) for (y, z) in ((-0.02, -0.055), (0.012, -0.06), (0.02, -0.05), (0.02, 0.05), (0.012, 0.06), (-0.02, 0.055))], "raw_steel", 0.003)
    P.prism([(-0.022, -0.02), (-0.012, -0.05), (0.012, -0.05), (0.022, -0.02)], "x", -0.30, 0.30, "raw_steel", 0.003)
    P.hull([(x, 0.02, z) for x in (-0.025, 0.025) for z in (-0.038, 0.038)] + [(x, 0.1, z) for x in (-0.012, 0.012) for z in (-0.02, 0.02)], "raw_steel", 0.003)
    hp = TRACK_PITCH / 2      # the pin line: this shoe's knuckles and the next one's interleave on it
    for (z, segs) in ((hp, ((-0.30, -0.19), (-0.07, 0.07), (0.19, 0.30))), (-hp, ((-0.185, -0.075), (0.075, 0.185)))):
        sg = 1 if z > 0 else -1
        for (a, b) in segs:
            P.cyl(((a + b) / 2, 0.0, z), (1, 0, 0), 0.015, b - a, "raw_steel", n=12)
            P.box((a, -0.012, sg * 0.05), (b, 0.012, z), "raw_steel", 0.002)
    P.cyl((0, 0.0, hp), (1, 0, 0), 0.007, 0.612, "raw_steel", n=8)
    for x in (-0.306, 0.306):
        P.cyl((x, 0.0, hp), (1, 0, 0), 0.011, 0.006, "raw_steel", n=6)
    for x in (-0.25, 0.25):
        for z in (-0.025, 0.025):
            P.bolt((x, 0.02, z), (0, 1, 0), "raw_steel", s=0.014, h=0.006, washer=False, stud=0)
    return [P]


# ---------------------------------------------------------------------------------------------------------
# fixed: Dead Iron's (engine, driver's seat and floor, tow eyes, vision block), its rear idlers rebuilt.
# ---------------------------------------------------------------------------------------------------------
def build_idlers(P):
    for s in (1, -1):
        X = lambda x: s * x  # noqa: E731
        c = (0.72, -3.25)
        for (a, b) in ((1.15, 1.28), (1.44, 1.57)):
            m = (a + b) / 2
            P.tube((X(m), c[0], c[1]), (1, 0, 0), 0.34, 0.28, b - a, "paint_frame", n=N_ROUND)
            P.cyl((X(m), c[0], c[1]), (1, 0, 0), 0.28, 0.016, "paint_frame", n=N_ROUND)
            for i in range(6):
                t = 2 * math.pi * i / 6
                d = Vector((0, math.sin(t), math.cos(t)))
                P.obox(Vector((X(m), c[0], c[1])) + d * 0.18, (1, 0, 0), d, Vector((1, 0, 0)).cross(d), ((b - a) / 2 - 0.01, 0.1, 0.008), "paint_frame", 0.002)
        P.cyl((X(1.36), c[0], c[1]), (1, 0, 0), 0.11, 0.42, "paint_frame", n=32)


def build_driver(P):
    """The driver's station in the open well: a tube-frame seat with a stitched canvas cushion and back, the
    pedals with rubber pads, tread plate on the floor, a foot rest bar."""
    # The seat is raised for driving head-out (the driver's eye is over the hull top: Data/Vehicles/cabs.json), its
    # cushion a sitting man's height under that eye: a square-tube frame on runners bolted to the floor, a
    # cross-braced pedestal, a foot bar half way up.
    U = SEAT_TOP - 1.36          # how far the cushion is raised over a floor-level seat
    for x in (-0.18, 0.18):
        P.box((x - 0.015, 1.14, 1.99), (x + 0.015, 1.16, 2.47), "paint_frame", 0.002)
        for z in (2.02, 2.42):
            P.box((x - 0.012, 1.16, z - 0.012), (x + 0.012, 1.30 + U, z + 0.012), "paint_frame", 0.002)
            P.bolt((x, 1.16, z + 0.03 if z < 2.2 else z - 0.03), (0, 1, 0), "raw_steel", s=0.012, h=0.004, stud=0)
        P.box((x - 0.012, 1.30 + U, 1.99), (x + 0.012, 1.524 + U, 2.02), "paint_frame", 0.002)
        P.beam((x, 1.17, 2.03), (x, 1.29 + U, 2.41), 0.018, 0.006, "paint_frame", up=(1, 0, 0))
    for z in (2.02, 2.42):
        P.box((-0.18, 1.36, z - 0.01), (0.18, 1.38, z + 0.01), "paint_frame", 0.002)
    P.box((-0.21, 1.29 + U, 2.0), (0.21, 1.305 + U, 2.46), "paint_frame", 0.002)
    P.box((-0.21, 1.30 + U, 1.995), (0.21, 1.524 + U, 2.01), "paint_frame", 0.002)
    # cushion and back: canvas over padding, in stitched panels (flat, hard edged)
    for (x0, x1) in ((-0.20, -0.07), (-0.065, 0.065), (0.07, 0.20)):
        P.box((x0, 1.305 + U, 2.03), (x1, 1.36 + U, 2.45), "canvas", 0.008)
        P.box((x0, 1.33 + U, 2.012), (x1, 1.52 + U, 2.065), "canvas", 0.008)
    P.box((-0.205, 1.30 + U, 2.44), (0.205, 1.345 + U, 2.462), "canvas", 0.006)
    # pedals: arms from the front wall, rubber treads
    for x in (-0.07, 0.07):
        P.beam((x, 1.20, 2.84), (x, 1.30, 2.72), 0.02, 0.012, "paint_frame", up=(0, 1, 1))
        P.box((x - 0.04, 1.29, 2.70), (x + 0.04, 1.30, 2.75), "paint_frame", 0.001)
        P.box((x - 0.038, 1.30, 2.702), (x + 0.038, 1.306, 2.748), "rubber", 0.001)
        for k in range(4):
            zz = 2.708 + k * 0.012
            P.box((x - 0.036, 1.306, zz), (x + 0.036, 1.309, zz + 0.005), "rubber", 0.0)
        P.cyl((x, 1.20, 2.835), (1, 0, 0), 0.015, 0.04, "raw_steel", n=16)
    P.beam((-0.44, 1.16, 2.62), (0.44, 1.16, 2.62), 0.02, 0.02, "paint_frame")
    # floor tread plate (lozenges) and the drain plug
    tf = Part("tf", (0, 0, 0), ["paint_frame"])
    for s in (1, -1):
        tread_field(tf, s, 0.0, 0.43, 2.48, 2.84, 1.14, tag="paint_frame")
    P.pieces += tf.pieces
    P.cyl((0.3, 1.142, 2.2), (0, 1, 0), 0.025, 0.006, "raw_steel", n=6)


def build_fixed():
    ob = T.import_old("fixed")

    def keep(tag, pts):
        if tag == "paint_frame" and all(abs(p.x) > 1.1 and p.z < -2.8 for p in pts):
            return False      # the old idlers (rebuilt below)
        if tag == "raw_steel" and all(0.5 < abs(p.x) < 0.7 and p.z < -3.5 for p in pts):
            return False      # the old tailpipes (the shell's exhausts now)
        if tag == "canvas":
            return False      # the old seat back (the seat is rebuilt below)
        return True
    T.drop_pieces(ob, "fixed", keep)
    P = T.part("fixed")
    build_idlers(P)
    build_driver(P)
    # The fan's bearing housing on an arm off the engine's front cover (the fan hung in the air behind it).
    P.cyl((0.72, 1.26, -3.288), (0, 0, 1), 0.032, 0.05, "paint_engine", n=24, centred=False)
    P.box((0.49, 1.20, -3.28), (0.74, 1.245, -3.245), "paint_engine", 0.003)
    P.box((0.40, 1.20, -1.94), (0.475, 1.29, -1.86), "paint_engine", 0.003)      # manifold flange (the turbo kit bolts on)
    P.cyl((0.43, 1.303, -1.90), (0, 1, 0), 0.022, 0.03, "black_metal", n=20)             # its blackened outlet stub
    for x in (0.52, 0.58):
        P.bolt((x, 1.245, -3.262), (0, 1, 0), "raw_steel", s=0.012, h=0.004, stud=0)
    new = P.build()
    new.location = (0, 0, 0)
    return kv.join([ob, new])

# ---------------------------------------------------------------------------------------------------------
# Upgrades (round 2): rebuilt with the shared kit (kit_upgrades.py) where it has the piece, each standing on
# the steel the shell gives it (roof rails, rear beam, lamp shelves, push-arm mounts).
# ---------------------------------------------------------------------------------------------------------


def old_box(pid):
    b = T.parts[pid]["bounds"]
    return list(b["min"]), list(b["max"])


def square_lamp(P, at, axis, w, h, depth, foot_y, body="black_metal", lens="lamp_lens", rim="chrome", bolt="raw_steel"):
    """A square work or flood lamp, its lens centred on `at` and facing along `axis`: a pressed box body with
    cooling fins behind, a bright bezel, a fluted lens, on a U-bracket standing at foot_y. (The kit has only
    the round lamp: asked for there.)"""
    at, ax = Vector(at), Vector(axis).normalized()
    side = Vector((0, 1, 0)).cross(ax).normalized()
    up = ax.cross(side).normalized()
    c = at - ax * (depth / 2)
    P.obox(c, side, up, ax, (w / 2, h / 2, depth / 2), body, 0.004)
    for k in (-1, 0, 1):
        P.obox(c - ax * (depth / 2 + 0.006) + up * (k * h * 0.28), side, up, ax, (w * 0.42, 0.004, 0.008), body, 0.0)
    rim = rim if rim in P.tags else bolt
    b = 0.008
    for sgn in (-1, 1):
        P.obox(at + up * (sgn * (h / 2 - b / 2)) + ax * 0.002, side, up, ax, (w / 2 + 0.003, b / 2, 0.005), rim, 0.001)
        P.obox(at + side * (sgn * (w / 2 - b / 2)) + ax * 0.002, side, up, ax, (b / 2, h / 2 + 0.003, 0.005), rim, 0.001)
    P.obox(at + ax * 0.001, side, up, ax, (w / 2 - b + 0.001, h / 2 - b + 0.001, 0.003), lens, 0.0)
    for k in range(-3, 4):
        P.obox(at + ax * 0.004 + side * (k * (w - 2 * b) / 7.5), side, up, ax, (0.003, h / 2 - b - 0.002, 0.002), lens, 0.0)
    # U-bracket: a strap each side from the trunnion bolt down to a base strap at foot_y.
    hz = Vector((ax.x, 0, ax.z))
    hz = hz.normalized() if hz.length > 1e-6 else Vector((0, 0, 1))
    feet = []
    for sgn in (-1, 1):
        p = c + side * (sgn * (w / 2 + 0.004))
        P.beam((p.x, foot_y, p.z), (p.x, p.y + 0.014, p.z), 0.026, 0.006, body, up=tuple(side))
        P.cyl(tuple(p + side * (sgn * 0.004)), tuple(side), 0.009, 0.012, bolt, n=10)
        feet.append(p)
    P.beam((feet[0].x, foot_y + 0.003, feet[0].z), (feet[1].x, foot_y + 0.003, feet[1].z), 0.03, 0.006, body)
    m = (feet[0] + feet[1]) / 2
    P.bolt((m.x, foot_y + 0.006, m.z), (0, 1, 0), bolt, s=0.013, h=0.006, washer=True, stud=0.004)


def upg_roof_rack():
    import kit_upgrades as ku
    P = T.part("upg_roofRack")
    lo, hi = old_box("upg_roofRack")
    hi[2] = 0.04     # (16 cm shorter than Dead Iron's: it shared its front corner with the air horns)
    ku.roof_rack(P, lo, hi, ROOF_Y, feet_x=(-0.4, 0.4), feet_z=(-0.74, 0.0))
    return P


def upg_lamp_bar():
    """Four lamps on a flat bar clamped to the roof's front rail: two round long-range lamps in the middle,
    a square flood lamp at each end turned 30 degrees out (the lamps' beams in vehicle.json)."""
    import kit_upgrades as ku
    P = T.part("upg_roofLampBar")
    y0, y1 = ROOF_Y + 0.05, ROOF_Y + 0.09
    for x in (-0.36, 0.36):
        ku.clamp_foot(P, x, 0.56, ROOF_Y, y0, "paint_frame", None, w=0.05, d=0.08)
    P.box((-0.61, y0, 0.52), (0.61, y1, 0.60), "paint_frame", 0.003)
    for b in T.parts["upg_roofLampBar"]["beams"]:
        at = Vector(b["at"])
        if abs(b["yaw"]) < 1:
            c = (at.x, at.y, at.z - 0.012)
            ku.round_lamp(P, c, (0, 0, 1), 0.068, 0.07, "black_metal", "lamp_lens", "chrome", bracket=(at.x, y1, at.z - 0.047))
        else:
            sx = 1.0 if at.x > 0 else -1.0
            a = math.radians(30)
            ax = Vector((sx * math.sin(a), 0, math.cos(a)))
            square_lamp(P, at - ax * 0.012 - Vector((0, 0, 0.012)), ax, 0.12, 0.085, 0.07, y1)
    P.cyl((0.0, y0 + 0.02, 0.516), (1, 0, 0), 0.006, 1.12, "black_metal", n=8)     # the loom along the bar's back
    return P


def upg_rear_winch():
    """Slung under the rear beam on a plate bolted to the hull's rear plate; the hook hangs from the fairlead
    (the can rack's tray is straight behind it)."""
    import kit_upgrades as ku
    P = T.part("upg_rearWinch")
    lo, hi = old_box("upg_rearWinch")
    hi[1] = 0.585
    ku.winch(P, lo, hi, -3.56, (0.50, 0.58), direction=-1, hook_out=False)
    yc = (lo[1] + hi[1]) / 2
    depth = abs(lo[2] + 3.56)
    r_drum = min((hi[1] - lo[1]) * 0.22, depth * 0.22)
    zl = -3.56 - (0.012 + depth * 0.45) - r_drum * 2.2
    P.cyl((0.0, yc - 0.035, zl - 0.02), (0, 1, 0), 0.0055, 0.07, "raw_steel", n=10)
    ku.hook(P, (0.0, yc - 0.066, zl - 0.02), (0, 1, 0), "raw_steel", size=0.045)
    return P


def upg_work_lamps():
    """Two square work lamps tipped 40 degrees down, on a bar across the two lamp shelves."""
    P = T.part("upg_workLamps")
    P.box((-0.63, 0.9385, -4.034), (0.63, 0.979, -3.986), "paint_frame", 0.003)
    for b in T.bolts("upg_workLamps"):
        P.bolt((b.x, 0.979, -4.01), (0, 1, 0), "raw_steel", s=0.014, h=0.006, washer=True, stud=0.004)
    for x in (-0.55, 0.55):
        for dx in (-0.06, 0.06):
            P.bolt((x + dx, 0.9585, -3.986), (0, 0, 1), "raw_steel", s=0.012, h=0.005, washer=False, stud=0)
    for bm_ in T.parts["upg_workLamps"]["beams"]:
        at = Vector(bm_["at"])
        d = math.radians(bm_["dip"])
        ax = Vector((0, -math.sin(d), -math.cos(d)))
        square_lamp(P, at + ax * 0.004 + Vector((0, -0.012, 0.012)), ax, 0.13, 0.10, 0.075, 0.979)
    P.cyl((0.0, 0.982, -3.992), (1, 0, 0), 0.005, 1.0, "black_metal", n=8)
    return P


def jerry_can(P, x0, x1, y0, y1, z0, z1, tag, steel):
    """A 20-litre can: pressed body with the X pressing on its face, sloped shoulders, three-bar handle, a
    cam-lever cap on its spout."""
    ys = y1 - 0.055
    P.box((x0, y0, z0), (x1, ys, z1), tag, 0.01)
    P.hull([(x0 + 0.004, ys - 0.01, z0 + 0.004), (x1 - 0.004, ys - 0.01, z0 + 0.004), (x0 + 0.004, ys - 0.01, z1 - 0.004), (x1 - 0.004, ys - 0.01, z1 - 0.004),
            (x0 + 0.03, ys + 0.022, z0 + 0.02), (x1 - 0.03, ys + 0.022, z0 + 0.02), (x0 + 0.03, ys + 0.022, z1 - 0.02), (x1 - 0.03, ys + 0.022, z1 - 0.02)], tag, 0.003)
    zf = z0
    P.box((x0 + 0.02, y0 + 0.02, zf - 0.003), (x1 - 0.02, y0 + 0.03, zf + 0.002), tag, 0.0)
    P.box((x0 + 0.02, ys - 0.03, zf - 0.003), (x1 - 0.02, ys - 0.02, zf + 0.002), tag, 0.0)
    for (a, b) in (((x0 + 0.025, y0 + 0.03), (x1 - 0.025, ys - 0.03)), ((x0 + 0.025, ys - 0.03), (x1 - 0.025, y0 + 0.03))):
        P.beam((a[0], a[1], zf - 0.0005), (b[0], b[1], zf - 0.0005), 0.014, 0.005, tag, up=(0, 0, 1), bevel=0.0)
    zc = (z0 + z1) / 2
    xa, xb = x0 + 0.04, x0 + 0.15
    for dz in (-0.03, 0.0, 0.03):
        P.box((xa, y1 - 0.016, zc + dz - 0.006), (xb, y1 - 0.004, zc + dz + 0.006), tag, 0.002)
    for x in (xa, xb - 0.012):
        P.box((x, ys + 0.015, zc - 0.04), (x + 0.012, y1 - 0.01, zc + 0.04), tag, 0.002)
    xs = x1 - 0.06
    P.cyl((xs, ys + 0.03, zc), (0, 1, 0), 0.022, 0.03, tag, n=20)
    P.cyl((xs, ys + 0.05, zc), (0, 1, 0), 0.026, 0.012, steel, n=20)
    P.box((xs - 0.03, ys + 0.054, zc - 0.006), (xs + 0.03, ys + 0.06, zc + 0.006), steel, 0.001)


def upg_jerry_rack():
    """Two cans in an angle-iron rack on a back plate bolted to the rear beam, a retaining bar across them,
    the hand pump standing between with its hose."""
    P = T.part("upg_jerryRack")
    lo, hi = old_box("upg_jerryRack")
    fr = "paint_frame"
    P.box((-0.37, 0.60, -3.842), (0.37, 0.86, -3.83), fr, 0.002)
    for x in (-0.3, 0.3):
        for y in (0.63, 0.83):
            P.bolt((x, y, -3.842), (0, 0, -1), "raw_steel", s=0.016, h=0.007, washer=True, stud=0.004)
    for s in (1, -1):
        P.box((s * 0.33, 0.60, -3.868), (s * 0.37, 0.86, -3.842), fr, 0.002)
    P.box((-0.37, 0.493, -4.095), (0.37, 0.513, -3.865), fr, 0.002)
    P.box((-0.37, 0.513, -4.095), (0.37, 0.545, -4.089), fr, 0.001)
    for s in (1, -1):
        for z in (-3.865 - 0.01, -4.095 + 0.01):
            P.box((s * 0.37 - s * 0.02, 0.513, z - 0.01), (s * 0.37, 0.941, z + 0.01), fr, 0.002)
        P.box((s * 0.37 - s * 0.02, 0.921, -4.095), (s * 0.37, 0.941, -3.865), fr, 0.002)
        P.box((s * 0.37 - s * 0.006, 0.70, -4.085), (s * 0.37, 0.72, -3.875), fr, 0.001)
    P.box((-0.37, 0.941, -3.885), (0.37, 0.961, -3.865), fr, 0.002)
    for s in (1, -1):
        jerry_can(P, s * 0.19 - 0.14, s * 0.19 + 0.14, 0.513, 0.905, -4.055, -3.895, "paint", "raw_steel")
    # Retaining bar across the cans' faces, on a hinge at one post and a wing nut at the other.
    P.box((-0.35, 0.74, -4.072), (0.35, 0.765, -4.064), "raw_steel", 0.001)
    for s in (1, -1):
        P.box((s * 0.35 - 0.012, 0.735, -4.085), (s * 0.35 + 0.012, 0.77, -4.064), "raw_steel", 0.001)
    P.bolt((0.35, 0.7525, -4.085), (0, 0, -1), "raw_steel", s=0.018, h=0.008, washer=True, stud=0.006)
    # Hand pump between the cans: barrel on the tray, T-handle, spout and the hose looped to the top rail.
    P.cyl((0.0, 0.685, -3.975), (0, 1, 0), 0.019, 0.345, "raw_steel", n=20)
    P.cyl((0.0, 0.52, -3.975), (0, 1, 0), 0.028, 0.014, "raw_steel", n=20)
    P.cyl((0.0, 0.875, -3.975), (0, 1, 0), 0.006, 0.04, "raw_steel", n=8)
    P.cyl((0.0, 0.897, -3.975), (0, 0, 1), 0.008, 0.07, "rubber", n=10)
    P.cyl((0.0, 0.80, -3.948), (0, 0, 1), 0.008, 0.02, "raw_steel", n=10)
    sweep_tube(P, [(0.0, 0.80, -3.94), (0.0, 0.80, -3.915), (0.0, 0.84, -3.895), (0.0, 0.90, -3.885), (0.0, 0.945, -3.878)], 0.007, "rubber", n=8)
    return P


def upg_plank_mounts():
    """Two uprights bolted to the rear beam (each passes the work-lamp shelf: split at it), a cross bar and a
    cradle on each with its clamp screw."""
    P = T.part("upg_plankMounts")
    fr = "paint_frame"
    for s in (1, -1):
        x0, x1 = sorted((s * 0.58, s * 0.62))
        P.box((x0, 0.688, -3.95), (x1, 0.925, -3.83), fr, 0.003)
        P.box((x0, 0.9385, -3.95), (x1, 1.012, -3.84), fr, 0.003)
        P.box((s * 0.55, 1.051, -3.965), (s * 0.65, 1.065, -3.84), fr, 0.002)
        for z in (-3.965, -3.846):
            P.box((s * 0.55, 1.065, z), (s * 0.65, 1.081, z + 0.006), fr, 0.001)
        P.cyl((s * 0.60, 1.072, -3.895), (0, 1, 0), 0.008, 0.018, "raw_steel", n=10)
        P.box((s * 0.60 - 0.03, 1.076, -3.899), (s * 0.60 + 0.03, 1.081, -3.891), "raw_steel", 0.001)
    for b in T.bolts("upg_plankMounts"):
        s = 1.0 if b.x > 0 else -1.0
        P.bolt((s * 0.62, b.y, b.z), (s, 0, 0), "raw_steel", s=0.016, h=0.007, washer=True, stud=0.004)
    P.box((-0.66, 1.011, -3.935), (0.66, 1.051, -3.905), fr, 0.003)
    return P


def blade_profile():
    """The moldboard's face, (y, z) from its foot up: flat plates along the curve a real blade is rolled to."""
    return [(0.378, 4.310), (0.46, 4.278), (0.56, 4.256), (0.66, 4.247), (0.76, 4.250), (0.835, 4.262), (0.882, 4.278)]


def upg_dozer_blade():
    """A push blade: mount plates bolted to the push-arm mounts under the nose, box arms forward to a push
    beam, the moldboard in flat plates on five ribs, end plates, a bolted cutting edge, and a lift ram a side."""
    P = T.part("upg_dozerBlade")
    fr = "paint_frame"
    prof = blade_profile()
    t = 0.014
    X = 1.536
    for (a, b) in zip(prof[:-1], prof[1:]):
        P.hull([(sx * X, y, z - dz) for sx in (1, -1) for (y, z) in (a, b) for dz in (0, t)], fr, 0.0)
    for (y, z) in prof[1:-1]:
        bead(P, (-X + 0.01, y, z + 0.001), (X - 0.01, y, z + 0.001), fr, w=0.007, h=0.0025, n=(0, 0, 1))
    back = [(z - t + 0.002, y) for (y, z) in prof if 0.40 < y < 0.86]
    rib = [(4.12, 0.42), (4.12, 0.80)] + [(z, y) for (z, y) in reversed(back)]
    for x in (-1.336, -0.668, 0.0, 0.668, 1.336):
        P.prism(rib, "x", x - 0.012, x + 0.012, fr, 0.0)
    P.box((-X, 0.41, 4.13), (X, 0.50, 4.215), fr, 0.004)                 # the push beam
    P.box((-X, 0.79, 4.14), (X, 0.84, 4.20), fr, 0.003)                  # the top stiffener
    end = [(4.12, 0.36), (4.19, 0.303), (4.346, 0.303), (4.346, 0.42), (4.30, 0.888), (4.16, 0.888), (4.12, 0.80)]
    for s in (1, -1):
        a, b = sorted((s * 1.538, s * 1.57))
        P.prism(end, "x", a, b, fr, 0.002, convex=True)
    # Cutting edge: a bright wear bar bolted along the foot.
    P.box((-X, 0.298, 4.308), (X, 0.40, 4.326), "raw_steel", 0.002)
    for i in range(12):
        x = -X + 0.13 + i * (2 * X - 0.26) / 11
        P.bolt((x, 0.355, 4.326), (0, 0, 1), "black_metal", s=0.022, h=0.006, washer=False, stud=0)
    for s in (1, -1):
        x0, x1 = sorted((s * 0.852, s * 1.032))
        P.box((x0, 0.358, 3.822), (x1, 0.619, 3.848), fr, 0.003)
        a0, a1 = sorted((s * 0.882, s * 1.002))
        P.box((a0, 0.389, 3.848), (a1, 0.508, 4.14), fr, 0.004)
        bead(P, (a0, 0.508, 3.851), (a1, 0.508, 3.851), fr, w=0.009, h=0.0035, n=(0, 1, 1))
        xr = s * 0.942
        P.box((xr - 0.03, 0.528, 3.848), (xr + 0.03, 0.60, 3.872), fr, 0.002)
        P.cyl((xr, 0.564, 3.965), (0, 0, 1), 0.034, 0.19, "black_metal", n=28)
        P.cyl((xr, 0.564, 4.065), (0, 0, 1), 0.038, 0.016, "black_metal", n=28)
        P.cyl((xr, 0.564, 4.125), (0, 0, 1), 0.017, 0.12, "raw_steel", n=20)
        P.box((xr - 0.03, 0.50, 4.165), (xr + 0.03, 0.605, 4.21), fr, 0.003)
        P.cyl((xr, 0.564, 4.188), (1, 0, 0), 0.012, 0.075, "raw_steel", n=12)
    for b in T.bolts("upg_dozerBlade"):
        P.bolt((b.x, b.y, 3.848), (0, 0, 1), "raw_steel", s=0.022, h=0.009, washer=True, stud=0.006)
    return P


def upg_recovery_spade():
    """A spade behind the tail: mount plates bolted to the rear beam's ends, box arms back to the spade plate
    with its ribs and six bolted teeth, a cross bar, and a ram a side."""
    P = T.part("upg_recoverySpade")
    fr = "paint_frame"
    P.box((-0.97, 0.398, -4.70), (0.97, 0.70, -4.675), fr, 0.003)
    P.hull([(sx * 0.97, y, z) for sx in (1, -1) for (y, z) in ((0.695, -4.70), (0.695, -4.675), (0.849, -4.665), (0.849, -4.64))], fr, 0.002)
    P.box((-0.97, 0.815, -4.64), (0.97, 0.849, -4.60), fr, 0.003)
    bead(P, (-0.96, 0.70, -4.701), (0.96, 0.70, -4.701), fr, w=0.008, h=0.003, n=(0, 0, -1))
    for x in (-0.80, -0.267, 0.267, 0.80):
        P.prism([(-4.676, 0.419), (-4.57, 0.50), (-4.57, 0.60), (-4.676, 0.70)], "x", x - 0.02, x + 0.02, fr, 0.0)
    for x in (-0.85, -0.51, -0.17, 0.17, 0.51, 0.85):
        P.hull([(x + sx * 0.05, 0.44, z) for sx in (1, -1) for z in (-4.708, -4.70)] +
               [(x + sx * 0.03, 0.268, z) for sx in (1, -1) for z in (-4.704, -4.696)], "raw_steel", 0.002)
        for dx in (-0.025, 0.025):
            P.bolt((x + dx, 0.415, -4.708), (0, 0, -1), "black_metal", s=0.018, h=0.006, washer=False, stud=0)
    P.cyl((0.0, 0.508, -4.53), (1, 0, 0), 0.03, 1.66, "raw_steel", n=24)
    for s in (1, -1):
        x0, x1 = sorted((s * 0.78, s * 0.98))
        P.box((x0, 0.419, -3.858), (x1, 0.719, -3.83), fr, 0.003)
        a0, a1 = sorted((s * 0.81, s * 0.95))
        P.box((a0, 0.448, -4.676), (a1, 0.568, -3.858), fr, 0.004)
        bead(P, (a0, 0.568, -3.861), (a1, 0.568, -3.861), fr, w=0.009, h=0.0035, n=(0, 1, -1))
        xr = s * 0.88
        P.box((xr - 0.03, 0.61, -3.885), (xr + 0.03, 0.69, -3.858), fr, 0.002)
        P.cyl((xr, 0.648, -4.05), (0, 0, 1), 0.036, 0.33, "black_metal", n=28)
        P.cyl((xr, 0.648, -4.22), (0, 0, 1), 0.04, 0.016, "black_metal", n=28)
        P.cyl((xr, 0.648, -4.36), (0, 0, 1), 0.018, 0.27, "raw_steel", n=20)
        P.box((xr - 0.03, 0.568, -4.53), (xr + 0.03, 0.69, -4.485), fr, 0.003)
        P.cyl((xr, 0.648, -4.508), (1, 0, 0), 0.012, 0.075, "raw_steel", n=12)
    for b in T.bolts("upg_recoverySpade"):
        P.bolt((b.x, b.y, -3.858), (0, 0, -1), "raw_steel", s=0.022, h=0.009, washer=True, stud=0.006)
    return P


def upg_air_horns():
    """Two trumpets (a long and a short note) on a base plate off the roof rail, each with its diaphragm
    housing and a black air line to the valve."""
    P = T.part("upg_airHorns")
    P.box((-0.49, ROOF_Y, 0.045), (-0.31, ROOF_Y + 0.012, 0.40), "paint_frame", 0.002)
    yt = turret_top_y(-0.40, 0.37)
    P.box((-0.42, yt - 0.01, 0.35), (-0.38, ROOF_Y, 0.39), "paint_frame", 0.002)
    for (x, z1) in ((-0.445, 0.48), (-0.355, 0.38)):
        y = ROOF_Y + 0.062
        z0 = 0.10
        L = z1 - z0
        prof = [(0.010, 0.0), (0.013, 0.0), (0.016, L * 0.55), (0.026, L * 0.82), (0.048, L), (0.045, L),
                (0.022, L * 0.82), (0.012, L * 0.55)]
        P.sweep_ring((x, y, z0), (0, 0, 1), prof, "raw_steel", n=28)
        P.cyl((x, y, z0 - 0.012), (0, 0, 1), 0.03, 0.03, "raw_steel", n=28)
        P.cyl((x, y, z0 - 0.03), (0, 0, 1), 0.034, 0.008, "black_metal", n=28)
        for z in (z0 + 0.0, z0 + L * 0.6):
            P.box((x - 0.012, ROOF_Y + 0.012, z - 0.008), (x + 0.012, y - 0.008, z + 0.008), "black_metal", 0.001)
        P.cyl((x, y - 0.02, z0 - 0.02), (0, 1, 0), 0.006, 0.05, "black_metal", n=8)
    P.box((-0.43, ROOF_Y + 0.012, 0.05), (-0.37, ROOF_Y + 0.05, 0.085), "black_metal", 0.003)       # the air valve
    P.cyl((-0.40, ROOF_Y + 0.026, 0.075), (1, 0, 0), 0.006, 0.10, "black_metal", n=8)
    return P


def upg_stack_exhaust():
    """A stack off the turret top: a flanged foot on a stub from the roof, the pipe (open at the top) with a
    clamp, a perforated heat guard round its lower half and a rain flap on its hinge."""
    P = T.part("upg_stackExhaust")
    x, z = -0.70, -0.55
    yt = turret_top_y(x, z)
    P.cyl((x, (yt + 2.78) / 2 - 0.004, z), (0, 1, 0), 0.04, 2.78 - yt + 0.012, "black_metal", n=28)
    P.box((x - 0.065, 2.78, z - 0.065), (x + 0.065, 2.792, z + 0.065), "paint_frame", 0.002)
    for b in T.bolts("upg_stackExhaust"):
        P.bolt((b.x, 2.792, b.z), (0, 1, 0), "raw_steel", s=0.012, h=0.005, washer=True, stud=0.003)
    P.tube((x, 2.916, z), (0, 1, 0), 0.035, 0.030, 0.248, "black_metal", n=28)
    P.tube((x, 2.87, z), (0, 1, 0), 0.041, 0.034, 0.02, "raw_steel", n=28)
    P.box((x + 0.036, 2.862, z - 0.008), (x + 0.055, 2.878, z + 0.008), "raw_steel", 0.001)
    for k in range(8):
        a = 2 * math.pi * (k + 0.5) / 8
        cx, cz = x + 0.043 * math.cos(a), z + 0.043 * math.sin(a)
        P.obox((cx, 2.94, cz), (-math.sin(a), 0, math.cos(a)), (0, 1, 0), (math.cos(a), 0, math.sin(a)), (0.012, 0.05, 0.0015), "black_metal", 0.0)
    for y in (2.895, 2.985):
        P.tube((x, y, z), (0, 1, 0), 0.046, 0.034, 0.008, "black_metal", n=28)
    # Rain flap: a disc tipped open on its hinge, a counterweight behind.
    P.box((x - 0.047, 3.02, z - 0.008), (x - 0.033, 3.046, z + 0.008), "raw_steel", 0.001)
    P.cyl((x - 0.04, 3.046, z), (0, 0, 1), 0.005, 0.03, "raw_steel", n=8)
    n = Vector((0.26, 0.966, 0)).normalized()
    P.cyl((x + 0.002, 3.050, z), tuple(n), 0.043, 0.004, "raw_steel", n=28)
    return P


UPGRADES = {
    "upg_roofRack": upg_roof_rack, "upg_roofLampBar": upg_lamp_bar, "upg_rearWinch": upg_rear_winch,
    "upg_workLamps": upg_work_lamps, "upg_jerryRack": upg_jerry_rack, "upg_plankMounts": upg_plank_mounts,
    "upg_dozerBlade": upg_dozer_blade, "upg_recoverySpade": upg_recovery_spade, "upg_airHorns": upg_air_horns,
    "upg_stackExhaust": upg_stack_exhaust,
}


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    render = argv[argv.index("--render") + 1] if "--render" in argv else None
    only = set(argv[argv.index("--only") + 1].split(",")) if "--only" in argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    makers = {
        "shell": build_shell,
        "skirtL": lambda: T.pair("skirtL", "skirtR", build_skirt), "binL": lambda: T.pair("binL", "binR", build_bin),
        "guardL": lambda: T.pair("guardL", "guardR", build_guard), "lampL": lambda: T.pair("lampL", "lampR", build_lamp),
        "lid": build_lid, "radiator": build_radiator, "fan": build_fan, "starter": build_starter,
        "roadWheel": build_road_wheel, "trackPlate": build_track_plate,
    }
    objs = {}
    for key, fn in makers.items():
        if only and key not in only and key.replace("L", "R") not in only:
            continue
        for P in fn():
            objs[P.id] = P.build()
    for pid, fn in UPGRADES.items():
        if not only or pid in only or "upgrades" in only:
            objs[pid] = fn().build()
    if not only or "fixed" in only:
        objs["fixed"] = build_fixed()
    # Every other part (the mechanical parts and the upgrades not modelled anew): the old mesh refined, its
    # round pieces turned truly round and its plates chamfered (kit_refine.py). Nothing moves.
    import kit_refine as kf
    modelled = set(UPGRADES) | {"fixed", "shell", "lid", "radiator", "fan", "starter", "roadWheel", "trackPlate"} | \
        {k + side for k in ("skirt", "bin", "guard", "lamp") for side in "LR"}
    tally = {}
    for p in T.v["parts"]:
        pid = p["id"]
        if pid in modelled or not p.get("file") or p.get("onPlates") or p.get("instances"):
            continue
        if only and pid not in only and "refined" not in only:
            continue
        P = T.part(pid)
        kf.refine(P, os.path.join(T.old_dir, p["file"]), tally)
        if P.pieces:
            objs[pid] = P.build()
    if tally:
        print("refined: %s" % tally)
    T.write(objs)
    if render:
        T.save_blend(objs, os.path.join(render, "thane_rebuild.blend"))


if __name__ == "__main__":
    main()

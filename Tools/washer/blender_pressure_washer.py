"""The wash bay's pressure washer, made in Blender from a script (Docs/Washer.md; the person, 2026-12-01:
"please make the power washer look like one", with pictures of an upright domestic washer).

Our own generic design in the form every upright domestic washer shares, no maker's shapes, badge or
lettering anywhere:

  pressure_washer   the machine: a tall yellow moulded shell, narrower and sloping back toward its top,
                    a raised spine down its front with black cooling slots above and below a plain
                    yellow boss, the rotary on/off dial in a yellow collar and the high-pressure outlet
                    under it, a black base skid, two wheels at the back on a black chassis, a telescopic
                    black carry handle, a cable hook high on the left side (the game hangs the lead and its
                    UK 3-pin plug on it) and the gun holster on the right (the game puts the gun and lance
                    in it), a hose reel low on the back and the garden hose inlet beside it.
  washer_lance      the trigger gun and lance the game hands you: a black pistol grip with a yellow insert
                    and trigger, the trigger guard, the steel lance and a pointed (zero degree) nozzle.
                    Its origin is in the grip, the lance along glTF +z (forward), the grip hanging down, so
                    the game finds the nozzle end as the far end of its longest axis.

Both are shed props in torque-shed-ue's prop frame (metres, y up, front +z; a floor prop's origin on the
floor at its middle), so Tools/shed/make_layout.py places the machine and Tools/shed/ue_shed.py imports both
as /Game/Shed/Props/<id>/SM_<id>. Every material slot is named by a key of
Data/Env/TorqueShed/Props/materials.json (the shed's scanned surfaces dress them: no flat colours). No two
faces share a plane: every piece laid on another stands at least 1.5 mm proud of it.

    python3.11 -m pip install bpy        (once: Blender as a Python module)
    python3.11 Tools/washer/blender_pressure_washer.py

Writes Data/Washer/Models/pressure_washer.glb and Data/Washer/Models/Parts/washer_lance.glb (committed; the
PC never needs Blender). Blender's frame here: x right, z up, -y the machine's front (glTF's +z front).
"""
import math
import os

import bpy
import bmesh  # (after bpy)

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "Data", "Washer", "Models")


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def mat(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


def link(name, bm, material, smooth=True):
    me = bpy.data.meshes.new(name)
    bm.normal_update()
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat(material))
    for p in me.polygons:
        p.use_smooth = smooth
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def box(name, material, lo, hi, bevel=0.0, seg=2):
    """An axis-aligned box from lo to hi (Blender frame, m), its edges rounded by `bevel`."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x = lo[0] if v.co.x < 0 else hi[0]
        v.co.y = lo[1] if v.co.y < 0 else hi[1]
        v.co.z = lo[2] if v.co.z < 0 else hi[2]
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=seg, affect="EDGES", profile=0.5)
    return link(name, bm, material, smooth=bevel > 0)


def rod(name, material, a, b, r, verts=16, r2=None, caps=True):
    """A round rod (or cone, with r2) from point a to point b."""
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=caps, cap_tris=False, segments=verts, radius1=r, radius2=r if r2 is None else r2, depth=1.0)
    ax = [b[i] - a[i] for i in range(3)]
    L = math.sqrt(sum(c * c for c in ax))
    d = [c / L for c in ax]
    # (The cone's own axis is z, from -0.5 to 0.5: stretched to L, turned onto d, moved to the middle.)
    from mathutils import Vector
    q = Vector((0, 0, 1)).rotation_difference(Vector(d))
    mid = Vector([(a[i] + b[i]) / 2 for i in range(3)])
    for v in bm.verts:
        v.co.z *= L
        v.co = q @ v.co + mid
    return link(name, bm, material)


def ring(name, material, centre, axis, R, r, segs=32, tube=8, sx=1.0, sz=1.0):
    """A torus of radius R (tube r) round `axis` ('x' or 'y') at centre; sx, sz stretch it (a coil's loop)."""
    bm = bmesh.new()
    rows = []
    for i in range(segs):
        a = 2 * math.pi * i / segs
        row = []
        for j in range(tube):
            b = 2 * math.pi * j / tube
            rr = R + r * math.cos(b)
            u, w, h = rr * math.cos(a) * sx, r * math.sin(b), rr * math.sin(a) * sz
            if axis == "x":
                co = (centre[0] + w, centre[1] + u, centre[2] + h)
            else:
                co = (centre[0] + u, centre[1] + w, centre[2] + h)
            row.append(bm.verts.new(co))
        rows.append(row)
    for i in range(segs):
        for j in range(tube):
            a, b = rows[i][j], rows[i][(j + 1) % tube]
            c, d = rows[(i + 1) % segs][(j + 1) % tube], rows[(i + 1) % segs][j]
            bm.faces.new((a, b, c, d))
    return link(name, bm, material)


def loft(name, material, sections, corner=0.05, per_corner=5, cap_top=True, cap_bottom=True):
    """A moulded shell: rounded rectangles stacked up z. Each section is (z, x0, x1, y0, y1), y0 its front
    (most negative y). The corners are quarter circles of `corner` (less where a side is too short)."""
    bm = bmesh.new()
    rings = []
    for z, x0, x1, y0, y1 in sections:
        c = min(corner, (x1 - x0) * 0.45, (y1 - y0) * 0.45)
        pts = []
        # Round the four corners, front-left first, going round anticlockwise seen from above.
        for cx, cy, a0 in ((x0 + c, y0 + c, math.pi), (x1 - c, y0 + c, 1.5 * math.pi), (x1 - c, y1 - c, 0.0), (x0 + c, y1 - c, 0.5 * math.pi)):
            for k in range(per_corner + 1):
                a = a0 + 0.5 * math.pi * k / per_corner
                pts.append((cx + c * math.cos(a), cy + c * math.sin(a), z))
        rings.append([bm.verts.new(p) for p in pts])
    n = len(rings[0])
    for r0, r1 in zip(rings, rings[1:]):
        for i in range(n):
            bm.faces.new((r0[i], r0[(i + 1) % n], r1[(i + 1) % n], r1[i]))
    if cap_bottom:
        bm.faces.new(list(reversed(rings[0])))
    if cap_top:
        bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return link(name, bm, material)


def export(path_parts, objects=None):
    os.makedirs(os.path.dirname(os.path.join(OUT, *path_parts)), exist_ok=True)
    obs = objects or list(bpy.context.scene.objects)
    for ob in bpy.context.scene.objects:
        ob.select_set(ob in obs)
    bpy.context.view_layer.objects.active = obs[0]
    bpy.ops.object.join()
    path = os.path.join(OUT, *path_parts)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=True, export_materials="EXPORT")
    tris = sum(len(p.vertices) - 2 for p in bpy.context.view_layer.objects.active.data.polygons)
    print("wrote", os.path.relpath(path, ROOT), "(%d triangles)" % tris)


# ---- the machine -----------------------------------------------------------------------------------------

# The shell's sections (z up from the floor; x half across; front y and back y): it stands 0.30 m wide and
# 0.33 deep at its foot, its front sloping back and its sides drawing in to 0.25 by 0.23 at its top.
SHELL = [
    # z      half-width  front     back
    (0.050, 0.150, -0.168, 0.138),
    (0.120, 0.152, -0.172, 0.140),
    (0.260, 0.150, -0.168, 0.140),
    (0.400, 0.143, -0.150, 0.138),
    (0.520, 0.135, -0.128, 0.134),
    (0.610, 0.128, -0.108, 0.128),
    (0.650, 0.122, -0.098, 0.122),
    (0.668, 0.112, -0.088, 0.112),
]


def front_at(z):
    """The shell's front (y) at height z: straight between the sections."""
    for (za, _, fa, _), (zb, _, fb, _) in zip(SHELL, SHELL[1:]):
        if za <= z <= zb:
            return fa + (fb - fa) * (z - za) / (zb - za)
    return SHELL[0][2] if z < SHELL[0][0] else SHELL[-1][2]


def half_at(z):
    for (za, ha, _, _), (zb, hb, _, _) in zip(SHELL, SHELL[1:]):
        if za <= z <= zb:
            return ha + (hb - ha) * (z - za) / (zb - za)
    return SHELL[0][1] if z < SHELL[0][0] else SHELL[-1][1]


def on_front(name, material, x0, x1, z0, z1, proud, thick=0.004, bevel=0.0015):
    """A flat piece on the sloping front between z0 and z1, `proud` m out of it, `thick` thick."""
    fa, fb = front_at(z0), front_at(z1)
    bm = bmesh.new()
    vs = []
    for z, f in ((z0, fa), (z1, fb)):
        for x in (x0, x1):
            for out in (proud, proud + thick):
                vs.append(bm.verts.new((x, f - out, z)))
    # (0..7: z0 x0 in/out, z0 x1 in/out, z1 x0 in/out, z1 x1 in/out)
    quads = [(0, 2, 6, 4), (1, 5, 7, 3), (0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6)]
    for q in quads:
        bm.faces.new([vs[i] for i in q])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=1, affect="EDGES", profile=0.5)
    return link(name, bm, material, smooth=False)


def pressure_washer():
    clear()
    # The shell, and its top rim (a lip where the black handle housing sits in it).
    loft("shell", "plastic_yellow", [(z, -h, h, f, b) for z, h, f, b in SHELL], corner=0.055, per_corner=6)
    # The raised spine down the front: a band 13 cm wide, 5 mm proud, from the skid nearly to the top.
    spine = []
    for z in (0.075, 0.16, 0.26, 0.36, 0.46, 0.55, 0.62):
        f = front_at(z)
        hw = 0.065 - 0.012 * (z - 0.075) / 0.545
        spine.append((z, -hw, hw, f - 0.006, f + 0.02))
    loft("spine", "plastic_yellow", spine, corner=0.012, per_corner=3)
    # Its cooling slots, black, above and below the boss (each a slot 2 mm proud of the spine).
    for k in range(9):
        z = 0.40 + k * 0.022
        w = 0.042 - 0.0016 * k
        on_front("slot_hi_%d" % k, "plastic_black", -w, w, z, z + 0.008, 0.0075, thick=0.002, bevel=0.0)
    for k in range(5):
        z = 0.225 + k * 0.022
        on_front("slot_lo_%d" % k, "plastic_black", -0.036, 0.036, z, z + 0.008, 0.0075, thick=0.002, bevel=0.0)
    # The plain boss between them (no badge: our own machine), proud of the spine.
    on_front("boss", "plastic_yellow", -0.03, 0.03, 0.345, 0.385, 0.0075, thick=0.006, bevel=0.002)
    # The on/off dial: a yellow collar on the spine, the black knob in it, its pointer bar.
    fz = 0.175
    f = front_at(fz)
    ring("dial collar", "plastic_yellow", (0.0, f - 0.012, fz), "y", 0.040, 0.008, segs=28, tube=8)
    rod("dial base", "plastic_grey", (0.0, f - 0.006, fz), (0.0, f - 0.014, fz), 0.036, verts=28)
    rod("dial knob", "plastic_black", (0.0, f - 0.014, fz), (0.0, f - 0.032, fz), 0.026, verts=24)
    box("dial pointer", "plastic_black", (-0.006, f - 0.045, fz - 0.026), (0.006, f - 0.031, fz + 0.026), bevel=0.002)
    # The high-pressure outlet under it: a black boss with a brass coupling.
    oz = 0.105
    f = front_at(oz)
    rod("outlet boss", "plastic_black", (0.0, f - 0.004, oz), (0.0, f - 0.018, oz), 0.020, verts=20)
    rod("outlet coupling", "brass", (0.0, f - 0.018, oz), (0.0, f - 0.042, oz), 0.0085, verts=6)
    # The base: a black skid under the front, the chassis plate up the back, and the feet.
    box("skid", "plastic_black", (-0.13, -0.19, 0.0), (0.13, -0.10, 0.052), bevel=0.008)
    box("skid nose", "plastic_black", (-0.10, -0.205, 0.008), (0.10, -0.188, 0.046), bevel=0.006)
    box("base pan", "plastic_black", (-0.145, -0.10, 0.012), (0.145, 0.13, 0.054), bevel=0.006)
    box("chassis", "plastic_black", (-0.112, 0.118, 0.06), (0.112, 0.160, 0.70), bevel=0.01)
    for s in (-1, 1):
        box("chassis rib %d" % s, "plastic_black", (s * 0.105 - 0.012, 0.150, 0.08), (s * 0.105 + 0.012, 0.176, 0.66), bevel=0.004)
    # The wheels at the back: tyres, rims with five spokes, and the axle through them.
    wy, wz, wr = 0.120, 0.085, 0.085
    rod("axle", "steel", (-0.188, wy, wz), (0.188, wy, wz), 0.008, verts=10)
    for s in (-1, 1):
        x0, x1 = s * 0.155, s * 0.198
        a, b = (min(x0, x1), wy, wz), (max(x0, x1), wy, wz)
        tyre = rod("tyre %d" % s, "rubber", a, b, wr, verts=32)
        bm = bmesh.new()
        bm.from_mesh(tyre.data)
        bmesh.ops.bevel(bm, geom=[e for e in bm.edges if len(e.link_faces) == 2 and abs(e.calc_face_angle(0.0)) > 1.0],
                        offset=0.012, segments=3, affect="EDGES", profile=0.5)
        bm.to_mesh(tyre.data)
        bm.free()
        hx = s * 0.200
        rod("hub %d" % s, "plastic_black", (s * 0.192, wy, wz), (hx, wy, wz), 0.030, verts=16)
        rod("hub cap %d" % s, "plastic_grey", (hx, wy, wz), (s * 0.203, wy, wz), 0.016, verts=12)
        ring("rim %d" % s, "plastic_black", (s * 0.1985, wy, wz), "x", 0.058, 0.006, segs=28, tube=6)
        for k in range(5):
            a = 2 * math.pi * k / 5 + 0.3
            rod("spoke %d %d" % (s, k), "plastic_black", (s * 0.1985, wy + 0.030 * math.cos(a), wz + 0.030 * math.sin(a)),
                (s * 0.1985, wy + 0.056 * math.cos(a), wz + 0.056 * math.sin(a)), 0.0055, verts=6)
    # The telescopic carry handle: two black rails out of the chassis and a tapered grip loop on top.
    for s in (-1, 1):
        rod("rail %d" % s, "plastic_black", (s * 0.075, 0.155, 0.60), (s * 0.075, 0.155, 0.93), 0.012, verts=12)
        rod("rail sleeve %d" % s, "plastic_black", (s * 0.075, 0.155, 0.64), (s * 0.075, 0.155, 0.72), 0.017, verts=14)
        # The loop's sides lean in to the grip.
        rod("loop side %d" % s, "plastic_black", (s * 0.075, 0.155, 0.92), (s * 0.052, 0.155, 1.02), 0.012, verts=12)
    rod("grip", "plastic_black", (-0.058, 0.155, 1.025), (0.058, 0.155, 1.025), 0.016, verts=16)
    rod("crossbar", "plastic_black", (-0.075, 0.155, 0.86), (0.075, 0.155, 0.86), 0.010, verts=10)
    # The housing the handle comes out of, set into the shell's top.
    box("top housing", "plastic_black", (-0.095, 0.02, 0.645), (0.095, 0.150, 0.69), bevel=0.012)
    # The cable hook high on the left side (the game hangs the coiled lead and its plug here).
    lx = -half_at(0.52)
    box("hook root", "plastic_yellow", (lx - 0.016, -0.05, 0.47), (lx + 0.004, 0.02, 0.57), bevel=0.006)
    box("hook arm", "plastic_yellow", (lx - 0.060, -0.035, 0.535), (lx - 0.014, 0.005, 0.56), bevel=0.006)
    box("hook lip", "plastic_yellow", (lx - 0.066, -0.035, 0.535), (lx - 0.050, 0.005, 0.59), bevel=0.005)
    # The gun holster on the right side: a pocket high up for the gun, a clip low down for the lance.
    rx = half_at(0.55)
    box("holster back", "plastic_yellow", (rx - 0.004, -0.06, 0.48), (rx + 0.012, 0.04, 0.63), bevel=0.005)
    box("holster front", "plastic_yellow", (rx + 0.012, -0.06, 0.48), (rx + 0.06, -0.048, 0.60), bevel=0.004)
    box("holster rear", "plastic_yellow", (rx + 0.012, 0.028, 0.48), (rx + 0.06, 0.04, 0.60), bevel=0.004)
    box("holster foot", "plastic_yellow", (rx + 0.012, -0.06, 0.475), (rx + 0.06, 0.04, 0.49), bevel=0.004)
    rx2 = half_at(0.16)
    box("lance clip", "plastic_black", (rx2 - 0.004, -0.03, 0.14), (rx2 + 0.04, 0.0, 0.18), bevel=0.004)
    # The hose reel low on the back, the high-pressure hose wound on it, and its crank.
    ry, rz = 0.215, 0.33
    for x in (-0.085, 0.085):
        rod("reel side %+.2f" % x, "plastic_black", (x - 0.006, ry, rz), (x + 0.006, ry, rz), 0.105, verts=28)
    rod("reel drum", "plastic_grey", (-0.08, ry, rz), (0.08, ry, rz), 0.05, verts=20)
    for k in range(5):
        ring("hose wound %d" % k, "rubber", (-0.064 + k * 0.032, ry, rz), "x", 0.066, 0.0125, segs=28, tube=6)
    rod("reel axle", "steel", (-0.1, ry, rz), (0.1, ry, rz), 0.009, verts=10)
    for s in (-1, 1):
        box("reel arm %d" % s, "plastic_black", (s * 0.098 - 0.008, 0.15, rz - 0.015), (s * 0.098 + 0.008, ry, rz + 0.015), bevel=0.003)
    rod("crank arm", "plastic_yellow", (0.105, ry, rz), (0.105, ry + 0.07, rz + 0.04), 0.007, verts=8)
    rod("crank knob", "plastic_yellow", (0.105, ry + 0.07, rz + 0.04), (0.14, ry + 0.07, rz + 0.04), 0.011, verts=10)
    # The garden hose inlet at the back, low.
    rod("inlet", "plastic_black", (-0.05, 0.16, 0.12), (-0.05, 0.20, 0.12), 0.014, verts=14)
    rod("inlet coupling", "brass", (-0.05, 0.20, 0.12), (-0.05, 0.225, 0.12), 0.011, verts=6)
    export(["pressure_washer.glb"])


# ---- the gun and lance -----------------------------------------------------------------------------------

def washer_lance():
    """In Blender's frame for the export: the lance along -y (glTF +z), the grip down -z; the origin in the
    grip where the hand holds it."""
    clear()
    # The gun's body: a black barrel over the grip, the grip sloping back.
    box("gun body", "plastic_black", (-0.016, -0.135, 0.0), (0.016, 0.03, 0.045), bevel=0.012, seg=3)
    bm = bmesh.new()
    pts = [(-0.015, 0.0, 0.01), (0.015, 0.0, 0.01), (0.015, 0.045, -0.12), (-0.015, 0.045, -0.12),
           (-0.015, 0.0 + 0.04, 0.01), (0.015, 0.04, 0.01), (0.015, 0.085, -0.12), (-0.015, 0.085, -0.12)]
    vs = [bm.verts.new(p) for p in pts]
    for q in ((0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)):
        bm.faces.new([vs[i] for i in q])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.bevel(bm, geom=list(bm.edges), offset=0.008, segments=2, affect="EDGES", profile=0.5)
    link("grip", bm, "plastic_black")
    # The yellow insert down the back of the grip.
    bm = bmesh.new()
    pts = [(-0.0105, 0.041, 0.0), (0.0105, 0.041, 0.0), (0.0105, 0.087, -0.112), (-0.0105, 0.087, -0.112),
           (-0.0105, 0.047, 0.0), (0.0105, 0.047, 0.0), (0.0105, 0.093, -0.112), (-0.0105, 0.093, -0.112)]
    vs = [bm.verts.new(p) for p in pts]
    for q in ((0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)):
        bm.faces.new([vs[i] for i in q])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    link("grip insert", bm, "plastic_yellow", smooth=False)
    # The trigger in front of the grip, and its guard.
    box("trigger", "plastic_yellow", (-0.007, -0.03, -0.075), (0.007, -0.008, -0.005), bevel=0.004)
    rod("guard front", "plastic_black", (0.0, -0.05, -0.002), (0.0, -0.04, -0.11), 0.006, verts=8)
    rod("guard foot", "plastic_black", (0.0, -0.04, -0.11), (0.0, 0.05, -0.12), 0.006, verts=8)
    # The hose's swivel coupling at the grip's foot.
    rod("swivel", "brass", (0.0, 0.065, -0.12), (0.0, 0.075, -0.15), 0.008, verts=8)
    # The lance: a coupling, the steel tube, the nozzle (a pointed zero-degree jet: a black cone).
    rod("coupling", "plastic_black", (0.0, -0.135, 0.022), (0.0, -0.175, 0.022), 0.013, verts=14)
    rod("lance", "steel", (0.0, -0.175, 0.022), (0.0, -0.66, 0.022), 0.0055, verts=10)
    rod("nozzle", "plastic_black", (0.0, -0.66, 0.022), (0.0, -0.73, 0.022), 0.014, verts=14, r2=0.0075)
    rod("nozzle tip", "brass", (0.0, -0.73, 0.022), (0.0, -0.736, 0.022), 0.0045, verts=8)
    export(["Parts", "washer_lance.glb"])


if __name__ == "__main__":
    pressure_washer()
    washer_lance()

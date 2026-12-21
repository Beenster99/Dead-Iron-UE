"""The motorbike rider's helmet (Docs/Bikes.md "Rider and crashes (M3)"): a motocross helmet built in Blender, written
to Data/Bikes/rider/helmet.glb, which Tools/bikes/ue_import_bikes.py imports as /Game/Bikes/Rider/SM_Helmet and
Avatar/DIAvatarComponent puts on the rider's head while they ride.

    <blender python> Tools/bikes/make_helmet.py          (here: /home/user/.bpy/bin/python, the bpy module)

Its frame is the avatar's head joint (Data/Avatar/avatar.json "head": its head at [1, 0, 157] cm in his body frame),
Blender's x forward, y left, z up, metres. The shapes, from a modern motocross helmet's (a shell about 30 cm long, 25
across, over the head to its crown at 181 cm; a chin bar well forward of the mouth; a peak over the brow; goggles in
the eye port on a strap round the back):
  * shell: the head's shape grown 3 cm all round, open below the jaw and in the eye port (bakelite: the glb's own
    colour, a gloss white plastic),
  * chin bar (the shell run forward into a beak below the eye port) and peak: in a red plastic, as the Corvano's,
  * goggles: their foam frame and strap (rubber) and a tinted lens (glass).
The slots are "<tag>__s<n>" as split_bike.py's: the trucks' bare materials dress them (ue_build_vehicle_materials.py).
"""
import json
import math
import os
import sys

import bpy
import bmesh
from mathutils import Vector

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "Data", "Bikes", "rider")
HEAD = Vector((0.01, 0.0, 1.57))   # the head joint in his body frame (m): the helmet's origin

# (Body frame, m: the shell's middle and half sizes; the eye port's band of height and how far round it opens.)
SHELL_MID = Vector((0.015, 0.0, 1.69))
SHELL_HALF = Vector((0.155, 0.125, 0.135))
JAW_CUT = 1.545          # open below here at the back and sides
PORT_LOW, PORT_HIGH = 1.615, 1.71
PORT_ROUND = math.radians(62.0)   # either side of straight ahead
EYE = Vector((0.10, 0.0, 1.683))


def material(name, rgba, metal, rough):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = rgba
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    if rgba[3] < 1.0:
        b.inputs["Alpha"].default_value = rgba[3]
    return m


def to_local(v):
    return v - HEAD


def shell(bm):
    """An ellipsoid round the head, run forward below the eye port into the chin bar's beak, the eye port and below the
    jaw cut away. Faces of the beak: material 1 (the coloured plastic)."""
    res = bmesh.ops.create_uvsphere(bm, u_segments=48, v_segments=28, radius=1.0)
    for v in res["verts"]:
        p = Vector((v.co.x * SHELL_HALF.x, v.co.y * SHELL_HALF.y, v.co.z * SHELL_HALF.z)) + SHELL_MID
        ang = math.atan2(-p.y, p.x - SHELL_MID.x)
        front = max(0.0, math.cos(ang)) ** 2
        # (A little longer at the back, as a helmet's shell runs down over the nape.)
        if p.x < SHELL_MID.x and p.z < SHELL_MID.z:
            p.z -= 0.02 * (SHELL_MID.z - p.z) / SHELL_HALF.z
        # The chin bar: below the eye port the front runs forward and down into a beak.
        below = min(1.0, max(0.0, (PORT_LOW + 0.005 - p.z) / 0.07))
        p.x += 0.06 * front * below
        p.z -= 0.02 * front * below
        v.co = to_local(p)
    gone = []
    for f in bm.faces:
        c = f.calc_center_median() + HEAD
        ang = math.atan2(-c.y, c.x - SHELL_MID.x)
        front = max(0.0, math.cos(ang)) ** 2
        port = PORT_LOW < c.z < PORT_HIGH and abs(ang) < PORT_ROUND
        if port or c.z < JAW_CUT - 0.04 * front:
            gone.append(f)
    bmesh.ops.delete(bm, geom=gone, context="FACES")
    for f in bm.faces:
        c = f.calc_center_median() + HEAD
        ang = math.atan2(-c.y, c.x - SHELL_MID.x)
        f.material_index = 1 if c.z < PORT_LOW - 0.005 and abs(ang) < math.radians(58.0) else 0


def peak(bm):
    """The peak over the brow: a broad shallow wedge standing out forward and a little up."""
    pts = []
    n = 9
    for i in range(n):
        a = math.radians(-48.0 + 96.0 * i / (n - 1))
        inner = Vector((SHELL_MID.x + 0.13 * math.cos(a), -0.11 * math.sin(a), 1.735))
        outer = Vector((SHELL_MID.x + 0.235 * math.cos(a) ** 1.5, -0.13 * math.sin(a), 1.755 - 0.012 * abs(math.sin(a))))
        pts.append((inner, outer))
    top, bot = [], []
    for inner, outer in pts:
        top.append((bm.verts.new(to_local(inner)), bm.verts.new(to_local(outer))))
        bot.append((bm.verts.new(to_local(inner - Vector((0, 0, 0.008)))), bm.verts.new(to_local(outer - Vector((0, 0, 0.006))))))
    for i in range(n - 1):
        bm.faces.new((top[i][0], top[i][1], top[i + 1][1], top[i + 1][0]))
        bm.faces.new((bot[i + 1][0], bot[i + 1][1], bot[i][1], bot[i][0]))
        bm.faces.new((top[i][1], bot[i][1], bot[i + 1][1], top[i + 1][1]))
    for e in (0, n - 1):
        bm.faces.new((top[e][0], top[e][1], bot[e][1], bot[e][0]))


def goggles(frame_bm, lens_bm):
    """Goggles in the eye port: a foam frame round a curved lens, and the strap round the back of the shell."""
    n = 15
    lens = []
    for i in range(n):
        a = math.radians(-58.0 + 116.0 * i / (n - 1))
        col = []
        for z in (1.628, 1.700):
            r = 0.142
            col.append(lens_bm.verts.new(to_local(Vector((SHELL_MID.x + r * math.cos(a), -r * math.sin(a) * 0.92, z)))))
        lens.append(col)
    for i in range(n - 1):
        lens_bm.faces.new((lens[i][0], lens[i + 1][0], lens[i + 1][1], lens[i][1]))
    # (The frame: a band above and below the lens, a little proud of it; the strap round the shell's back.)
    for z0, z1 in ((1.618, 1.630), (1.698, 1.712)):
        ring = []
        for i in range(n):
            a = math.radians(-60.0 + 120.0 * i / (n - 1))
            r = 0.146
            ring.append((frame_bm.verts.new(to_local(Vector((SHELL_MID.x + r * math.cos(a), -r * math.sin(a) * 0.92, z0)))),
                         frame_bm.verts.new(to_local(Vector((SHELL_MID.x + r * math.cos(a), -r * math.sin(a) * 0.92, z1))))))
        for i in range(n - 1):
            frame_bm.faces.new((ring[i][0], ring[i + 1][0], ring[i + 1][1], ring[i][1]))
    m = 21
    strap = []
    for i in range(m):
        a = math.radians(60.0 + 240.0 * i / (m - 1))
        sx, sy = SHELL_HALF.x + 0.004, SHELL_HALF.y + 0.004
        col = []
        for z in (1.652, 1.682):
            col.append(frame_bm.verts.new(to_local(Vector((SHELL_MID.x + sx * math.cos(a), -sy * math.sin(a), z)))))
        strap.append(col)
    for i in range(m - 1):
        frame_bm.faces.new((strap[i][0], strap[i + 1][0], strap[i + 1][1], strap[i][1]))


def part(name, build, mat, thick=0.0, mat2=None):
    me = bpy.data.meshes.new(name)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    bm = bmesh.new()
    build(bm)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat)
    if mat2:
        me.materials.append(mat2)
    if thick:
        sol = ob.modifiers.new("thick", "SOLIDIFY")
        sol.thickness = thick
        sol.offset = -1.0
    for p in me.polygons:
        p.use_smooth = True
    return ob


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    os.makedirs(OUT, exist_ok=True)
    white = material("bakelite__s0", (0.86, 0.86, 0.84, 1.0), 0.0, 0.25)
    red = material("bakelite__s1", (0.62, 0.05, 0.04, 1.0), 0.0, 0.3)
    foam = material("rubber__s2", (0.03, 0.03, 0.03, 1.0), 0.0, 0.9)
    lens = material("glass__s3", (0.35, 0.28, 0.12, 0.35), 0.0, 0.05)
    obs = [part("shell", shell, white, 0.012, red), part("peak", peak, red)]
    frame_me, lens_me = bmesh.new(), bmesh.new()
    goggles(frame_me, lens_me)
    for nm, bm, mat, th in (("goggle_frame", frame_me, foam, 0.006), ("goggle_lens", lens_me, lens, 0.0)):
        me = bpy.data.meshes.new(nm)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(me)
        bm.free()
        me.materials.append(mat)
        ob = bpy.data.objects.new(nm, me)
        bpy.context.scene.collection.objects.link(ob)
        if th:
            s = ob.modifiers.new("thick", "SOLIDIFY")
            s.thickness = th
        obs.append(ob)
    bpy.ops.object.select_all(action="DESELECT")
    for ob in obs:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    bpy.ops.object.convert(target="MESH")   # (the thickness applied)
    bpy.ops.object.join()
    helmet = bpy.context.view_layer.objects.active
    helmet.name = "helmet"
    tris = sum(len(p.vertices) - 2 for p in helmet.data.polygons)
    path = os.path.join(OUT, "helmet.glb")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=True,
                              export_yup=True, export_normals=True, export_texcoords=False, export_materials="EXPORT")
    lo = [min(v.co[i] for v in helmet.data.vertices) for i in range(3)]
    hi = [max(v.co[i] for v in helmet.data.vertices) for i in range(3)]
    info = {"_note": "Made by Tools/bikes/make_helmet.py: the rider's helmet, its origin the avatar's head joint "
                     "(Blender x forward, y left, z up, m). ue_import_bikes.py imports it as /Game/Bikes/Rider/SM_Helmet.",
            "file": "helmet.glb", "triangles": tris, "slots": [m.name for m in helmet.data.materials],
            "bounds": [[round(x, 4) for x in lo], [round(x, 4) for x in hi]], "head": [1.0, 0.0, 157.0]}
    with open(os.path.join(OUT, "helmet.json"), "w") as f:
        json.dump(info, f, indent=1)
    print("DONE helmet: %d triangles, bounds %s .. %s" % (tris, info["bounds"][0], info["bounds"][1]))


if __name__ == "__main__":
    main()

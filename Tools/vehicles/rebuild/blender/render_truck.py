"""Quick look at a whole truck in Blender (Eevee or Cycles, CPU): every part's .glb at its pivot, coloured by the
part's own surface colours (vehicle.json `surfaces[].color`), from the side, front, back, top, two three-quarter
views and any close-ups asked for. For checking a rebuild in the cloud before the Unreal capture run, which is
what the person judges (Docs/VehicleRebuild.md).

    python3 Tools/vehicles/rebuild/blender/render_truck.py <kind> --out DIR [--old] [--views side,front,...]
            [--samples 32] [--size 1600x1000] [--engine cycles|eevee] [--hide upg_] [--studio] [--fit upg_winchUprated]

--old draws Data/Vehicles/<kind> (today's truck); otherwise Data/Vehicles/<kind> (parts not rebuilt there
are the old ones, as finish_vehicle.py copies them). Upgrades (upg_*) are hidden unless --upgrades.
"""
import argparse
import json
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))

VIEWS = {
    # name: (direction from the truck's centre to the camera in the design frame (x left, y up, z fwd), ortho?)
    "side": ((1, 0.06, 0), True),
    "sideR": ((-1, 0.06, 0), True),
    "front": ((0, 0.05, 1), True),
    "back": ((0, 0.05, -1), True),
    "top": ((0, 1, 0.0001), True),
    "q_front": ((1, 0.45, 1.1), False),
    "q_rear": ((-1, 0.5, -1.1), False),
}


def D(p):
    return Vector((p[0], -p[2], p[1]))


def load(kind, old):
    base = os.path.join(ROOT, "Data", "Vehicles", kind)
    v = json.load(open(os.path.join(base, "vehicle.json")))
    return base, v


def material(name, col, metal, rough):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    if "glass" in name:
        b.inputs["Base Color"].default_value = (0.02, 0.025, 0.03, 1)
        b.inputs["Roughness"].default_value = 0.05
        b.inputs["Metallic"].default_value = 0.0
        return m
    b.inputs["Base Color"].default_value = (col[0], col[1], col[2], 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    if name.startswith("lamp"):
        b.inputs["Roughness"].default_value = 0.15
    return m


def place(kind, old, upgrades, hide, fit=()):
    base, v = load(kind, old)
    mats = {}
    objs = []
    for p in v["parts"]:
        if p["id"].startswith("upg_") and not upgrades and p["id"] not in fit:
            continue
        if any(p["id"].startswith(h) for h in hide):
            continue
        f = p.get("file")
        if not f or p.get("instances"):
            continue
        # (A part's own moving meshes, as stowed: a crane's column and boom, legs, at their pivots.)
        pieces = [(f, p["pivot"], p.get("surfaces", []))] + [(m["file"], m["pivot"], m.get("surfaces", p.get("surfaces", [])))
                                                             for m in p.get("moving", []) if isinstance(m, dict) and m.get("file")]
        for (f, piv, surfs) in pieces:
            path = os.path.join(base, f)
            if not os.path.exists(path):
                continue
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=path)
            new = [o for o in bpy.data.objects if o not in before]
            surf = {s["tag"]: s for s in surfs}
            for o in new:
                if o.parent is None:
                    o.location = D(piv)
                if o.type != "MESH":
                    continue
                for i, slot in enumerate(o.material_slots):
                    tag = (slot.material.name if slot.material else "paint").split(".")[0]
                    s = surf.get(tag, {"color": [0.5, 0.5, 0.5], "metallic": 0, "roughness": 0.6})
                    key = (p["id"], tag)
                    if key not in mats:
                        mats[key] = material(tag + "_" + p["id"], s.get("color", [0.5] * 3), s.get("metallic", 0), s.get("roughness", 0.6))
                    slot.material = mats[key]
                objs.append(o)
    bpy.context.view_layer.update()
    return objs


def bbox(objs):
    mn = Vector((1e9, 1e9, 1e9))
    mx = -mn
    for o in objs:
        for c in o.bound_box:
            w = o.matrix_world @ Vector(c)
            mn = Vector(map(min, mn, w))
            mx = Vector(map(max, mx, w))
    return mn, mx


def scene(engine, samples, size):
    sc = bpy.context.scene
    if engine == "cycles":
        sc.render.engine = "CYCLES"
        sc.cycles.device = "CPU"
        sc.cycles.samples = samples
        sc.cycles.use_denoising = True
    else:
        sc.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items] else "BLENDER_EEVEE"
    w, h = size
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.view_settings.view_transform = "AgX" if "AgX" in [x.identifier for x in sc.view_settings.bl_rna.properties["view_transform"].enum_items] else "Filmic"
    world = bpy.data.worlds.new("w")
    sc.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.55, 0.6, 0.68, 1)
    bg.inputs["Strength"].default_value = 0.7
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.2
    sun.data.angle = math.radians(3)
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(35))
    sc.collection.objects.link(sun)
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, 0))
    g = bpy.context.active_object
    gm = bpy.data.materials.new("ground")
    gm.use_nodes = True
    gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.25, 0.25, 0.24, 1)
    g.data.materials.append(gm)
    return g


def studio(objs, ground):
    """Light the vehicle on a neutral sweep and let the cab show through the glass."""
    sc = bpy.context.scene
    for look in ("Medium High Contrast", "AgX - Medium High Contrast"):
        try:
            sc.view_settings.look = look
            break
        except TypeError:
            continue
    sc.world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.28
    bpy.data.objects["sun"].hide_render = True
    ground.location.z = bbox(objs)[0].z + 0.003
    ground.scale = (40, 40, 1)
    floor = ground.active_material.node_tree.nodes["Principled BSDF"]
    floor.inputs["Base Color"].default_value = (0.14, 0.16, 0.18, 1)
    floor.inputs["Roughness"].default_value = 0.64
    for mat in {s.material for o in objs for s in o.material_slots if s.material}:
        shader = mat.node_tree.nodes.get("Principled BSDF")
        if not shader:
            continue
        if mat.name.startswith("glass_"):
            shader.inputs["Base Color"].default_value = (0.105, 0.165, 0.19, 1)
            shader.inputs["Alpha"].default_value = 0.36
            shader.inputs["Roughness"].default_value = 0.12
            shader.inputs["Metallic"].default_value = 0.42
        elif mat.name.startswith("paint_"):
            shader.inputs["Coat Weight"].default_value = 0.21
            shader.inputs["Coat Roughness"].default_value = 0.30
        elif mat.name.startswith("lamp_"):
            shader.inputs["Coat Weight"].default_value = 0.55
    # Tall cards light both flanks, with a strip above to catch the folds.
    for position, size, power, color in (
            ((3, -4, 5), (4, 3), 530, (1, .89, .76)),
            ((-4, 2, 4), (4, 3), 475, (.78, .88, 1)),
            ((0, 1, 6), (2, 5), 460, (1, .97, .9)),
            ((-2, -4, 1.6), (1, 3), 130, (.74, .89, 1)),
            ((2, 4, 2.6), (1, 4), 220, (1, .90, .8))):
        panel = bpy.data.lights.new("Softbox", "AREA")
        panel.energy, panel.color, panel.shape = power, color, "RECTANGLE"
        panel.size, panel.size_y = size
        ob = bpy.data.objects.new(panel.name, panel)
        sc.collection.objects.link(ob)
        ob.location = Vector(position)
        ob.rotation_euler = (Vector((0, 0, 0.8)) - ob.location).to_track_quat("-Z", "Y").to_euler()


def shoot(name, objs, out, dirn, ortho, frame=None, lens=50):
    sc = bpy.context.scene
    mn, mx = frame or bbox(objs)
    c = (mn + mx) / 2
    ext = (mx - mn)
    cam = bpy.data.objects.new("cam_" + name, bpy.data.cameras.new("cam_" + name))
    sc.collection.objects.link(cam)
    d = D(dirn).normalized()
    r = ext.length * (1.6 if not ortho else 2.0) + 2
    cam.location = c + d * r
    cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
    if ortho:
        cam.data.type = "ORTHO"
        aspect = sc.render.resolution_x / sc.render.resolution_y
        # the extent across the view
        right = (-d).cross(Vector((0, 0, 1)) if abs(d.z) < 0.99 else Vector((0, 1, 0))).normalized()
        up = right.cross(-d).normalized()
        wx = max(abs(right.x) * ext.x + abs(right.y) * ext.y + abs(right.z) * ext.z, 0.1)
        wy = max(abs(up.x) * ext.x + abs(up.y) * ext.y + abs(up.z) * ext.z, 0.1)
        cam.data.ortho_scale = max(wx, wy * aspect) * 1.12
    else:
        cam.data.lens = lens
    cam.data.clip_end = 500
    sc.camera = cam
    sc.render.filepath = os.path.join(out, name + ".png")
    bpy.ops.render.render(write_still=True)
    print("render", sc.render.filepath, flush=True)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    ap = argparse.ArgumentParser()
    ap.add_argument("kind")
    ap.add_argument("--out", required=True)
    ap.add_argument("--studio", action="store_true", help="Softboxes, transparent glazing and floor at tread height")
    ap.add_argument("--old", action="store_true")
    ap.add_argument("--upgrades", action="store_true")
    ap.add_argument("--fit", action="append", default=[], help="Show one upgrade by part ID, repeat for more")
    ap.add_argument("--hide", default="")
    ap.add_argument("--views", default="side,front,back,top,q_front,q_rear")
    ap.add_argument("--close", default="", help="name=x0,y0,z0,x1,y1,z1@dx,dy,dz;... (design frame box and view direction)")
    ap.add_argument("--samples", type=int, default=24)
    ap.add_argument("--size", default="1600x1000")
    ap.add_argument("--engine", default="cycles")
    a = ap.parse_args(argv)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    a.out = os.path.abspath(a.out)
    os.makedirs(a.out, exist_ok=True)
    ground = scene(a.engine, a.samples, tuple(int(x) for x in a.size.split("x")))
    objs = place(a.kind, a.old, a.upgrades, [h for h in a.hide.split(",") if h], a.fit)
    if a.studio:
        studio(objs, ground)
    for v in [v for v in a.views.split(",") if v]:
        dirn, ortho = VIEWS[v]
        shoot(v, objs, a.out, dirn, ortho, lens=61 if a.studio else 50)
    for spec in [s for s in a.close.split(";") if s]:
        name, rest = spec.split("=")
        box, dirn = rest.split("@")
        b = [float(x) for x in box.split(",")]
        frame = (D(b[0:3]), D(b[3:6]))
        frame = (Vector(map(min, *frame)), Vector(map(max, *frame)))
        shoot(name, objs, a.out, [float(x) for x in dirn.split(",")], False, frame=frame, lens=50)


if __name__ == "__main__":
    main()

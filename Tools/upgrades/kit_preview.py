"""Preview renders of the Blender kit models (Tools/upgrades/blender_kit_models.py --preview): each slot gets a
plain Principled material from materials.json's tint/rough/metal (no scans), CPU Cycles, a 3/4 front view.
Writes Saved/KitPreviews/<id>.png. For checking shapes only; the game's look comes from the scanned materials."""
import json
import math
import os

import bpy
from mathutils import Vector

from blender_kit import ROOT

MATS = json.load(open(os.path.join(ROOT, "Data", "Env", "TorqueShed", "Props", "materials.json")))["materials"]
OUT = os.path.join(ROOT, "Saved", "KitPreviews")
VIEWS = {"parts_washer": (-1.0, -1.2, 0.8), "impact_wrench": (1.2, -0.6, 0.3)}


def _mat(slot):
    if slot in bpy.data.materials:
        return bpy.data.materials[slot]
    d = MATS.get(slot, {"tint": [0.5, 0.5, 0.5], "rough": 0.5, "metal": 0.0})
    mt = bpy.data.materials.new(slot)
    mt.use_nodes = True
    p = mt.node_tree.nodes["Principled BSDF"]
    t = list(d.get("tint", [0.5, 0.5, 0.5]))[:3]
    p.inputs["Base Color"].default_value = (min(t[0], 1), min(t[1], 1), min(t[2], 1), 1)
    p.inputs["Roughness"].default_value = d.get("rough", 0.5)
    p.inputs["Metallic"].default_value = d.get("metal", 0.0)
    if d.get("base") == "emissive":
        p.inputs["Emission Color"].default_value = (t[0], t[1], t[2], 1)
        p.inputs["Emission Strength"].default_value = 2.0
    return mt


def render(name, model, res=(900, 700), view=(1.0, -1.25, 0.75)):
    view = VIEWS.get(name, view)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    objs = []
    for slot, bm in model.bms.items():
        me = bpy.data.meshes.new(slot)
        bm.to_mesh(me)
        me.set_sharp_from_angle(angle=math.radians(35))
        ob = bpy.data.objects.new(slot, me)
        me.materials.append(_mat(slot))
        sc.collection.objects.link(ob)
        objs.append(ob)
    lo = Vector((1e9, 1e9, 1e9))
    hi = -lo
    for ob in objs:
        for v in ob.data.vertices:
            lo = Vector(map(min, lo, v.co))
            hi = Vector(map(max, hi, v.co))
    c = (lo + hi) / 2
    size = (hi - lo).length
    # Floor, sun, sky.
    bpy.ops.mesh.primitive_plane_add(size=size * 8, location=(c.x, c.y, lo.z))
    floor = bpy.context.object
    fm = bpy.data.materials.new("floor")
    fm.use_nodes = True
    fm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.25, 0.25, 0.26, 1)
    floor.data.materials.append(fm)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.0
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(30))
    sc.collection.objects.link(sun)
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs["Color"].default_value = (0.55, 0.57, 0.6, 1)
    w.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.8
    sc.world = w
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = 50
    d = Vector(view).normalized()
    cam.location = c + d * size * 1.9
    cam.rotation_euler = (c - cam.location).to_track_quat("-Z", "Y").to_euler()
    sc.collection.objects.link(cam)
    sc.camera = cam
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 24
    sc.cycles.use_denoising = False
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.film_transparent = False
    os.makedirs(OUT, exist_ok=True)
    sc.render.filepath = os.path.join(OUT, name + ".png")
    bpy.ops.render.render(write_still=True)

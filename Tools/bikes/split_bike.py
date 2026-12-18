"""Splits a Torque Shed Bike Models V2 bike (torque-shed-ue Data/BikesV2/<model>.glb and .json) into the pieces
Dead Iron draws and moves (Docs/Bikes.md), with each surface's look as a Dead Iron bare-surface tag.

    .bpy/bin/python Tools/bikes/split_bike.py <torque-shed-ue>/Data/BikesV2/corvano_mx.glb corvano_mx

Writes Data/Bikes/<id>/parts/<group>.glb and Data/Bikes/<id>/model.json:
  groups   body (the frame and all that is fixed to it), steer (bars, top of the fork), front_hub (fork lowers,
           calliper, mudguard: slide up the legs), front_wheel, swingarm (with chain and calliper), rear_wheel,
           shock_top, shock_bottom, shock_spring, side_stand. Each group's glb has its origin at its pivot
           (model.json "pivots"), in the model's frame: x forward from the rear axle, z up from the ground, y left
           (glTF's own axes after Blender: Unreal takes it as X forward, Y right, Z up, so y is mirrored back).
  slots    "<tag>__<surface>": tag is the bare kind's tag that Tools/ue_build_vehicle_materials.py draws
           (raw_steel, black_metal, chrome, alu_plate, rubber, bakelite, glass, lamp_lens, lamp_amber), the
           surface's colour, metallic and roughness as Torque Shed's model has them.
Needs Blender's Python (pip install bpy). Nothing here reads the bought bikes: they never come into the repo.
"""
import json
import math
import os
import sys

import bpy
import bmesh
from mathutils import Vector

FINISH_TAG = {
    "cat_brushed_steel": "raw_steel", "cat_rubber": "rubber", "grip": "rubber", "cat_plastic": "bakelite",
    "leather": "bakelite", "cat_anodised": "alu_plate", "cat_cast_alloy": "alu_plate", "paint_silver": "alu_plate",
    "cat_titanium": "alu_plate", "cat_black_metal": "black_metal", "cat_powder": "black_metal", "chrome": "chrome",
    "cat_polished_alloy": "chrome", "lens_clear": "lamp_lens", "lens_amber": "lamp_amber", "v2glass": "glass",
}
GROUPS = ["body", "steer", "front_hub", "front_wheel", "swingarm", "rear_wheel", "shock_top", "shock_bottom",
          "shock_spring", "side_stand"]


def group_of(surface):
    if surface["slot"] == "side_stand":
        return "side_stand"
    return surface["node"] or "body"


def main(argv):
    glb, bike_id = argv[0], argv[1]
    here = os.path.dirname(os.path.abspath(__file__))
    out_dir = os.path.join(here, "..", "..", "Data", "Bikes", bike_id)
    parts_dir = os.path.join(out_dir, "parts")
    os.makedirs(parts_dir, exist_ok=True)
    info = json.load(open(os.path.splitext(glb)[0] + ".json"))
    surfaces = info["surfaces"]
    pts = info["points_mm"]

    def at(key):
        p = pts[key]
        return Vector((p[0] / 1000.0, p[1] / 1000.0, p[2] / 1000.0))   # model frame: Torque Shed's points have +y on the left, as Blender does

    pivots = {
        "body": Vector((0, 0, 0)), "steer": at("steer_bottom"), "front_hub": at("front_axle"),
        "front_wheel": at("front_axle"), "swingarm": at("swing_pivot"), "rear_wheel": at("rear_axle"),
        "shock_top": at("shock_top"), "shock_bottom": at("shock_bottom"), "shock_spring": at("shock_top"),
        "side_stand": Vector([x / 1000.0 for x in pts["stand"]["pivot"]]),
    }

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=glb)
    src = [o for o in bpy.data.objects if o.type == "MESH"]
    assert len(src) == 1, "one mesh expected"
    src = src[0]
    lo = Vector([min(v.co[i] for v in src.data.vertices) for i in range(3)])
    hi = Vector([max(v.co[i] for v in src.data.vertices) for i in range(3)])
    print("bike bounds", tuple(round(x, 3) for x in lo), tuple(round(x, 3) for x in hi))

    # Each slot's group, its new name and its look.
    slot_group, slot_name = {}, {}
    for i, m in enumerate(src.data.materials):
        s = surfaces.get(m.name)
        if not s:
            raise SystemExit("surface %s not in the model's json" % m.name)
        tag = FINISH_TAG.get(s["ue"])
        if not tag:
            raise SystemExit("no Dead Iron tag for finish %s (%s)" % (s["ue"], m.name))
        slot_group[i] = group_of(s)
        slot_name[i] = "%s__%s" % (tag, m.name)
        m.name = slot_name[i]
        bsdf = m.node_tree.nodes.get("Principled BSDF")
        c = s.get("color", [0.5, 0.5, 0.5])
        alpha = 0.35 if tag == "glass" else 1.0
        bsdf.inputs["Base Color"].default_value = (c[0], c[1], c[2], alpha)
        bsdf.inputs["Metallic"].default_value = float(s.get("metallic", 0.0))
        bsdf.inputs["Roughness"].default_value = float(s.get("roughness", 0.5))
        if tag == "glass":
            bsdf.inputs["Alpha"].default_value = alpha

    model = {"id": bike_id, "source": "torque-shed-ue Data/BikesV2/%s (%s)" % (os.path.basename(glb), info.get("name", "")),
             "frame": "x forward from the rear axle, y left, z up from the ground, m (Unreal: X forward, Y right, Z up)",
             "points": {k: [round(x, 4) for x in at(k)] for k in ("front_axle", "rear_axle", "steer_top", "steer_bottom",
                        "fork_top", "swing_pivot", "hip", "peg", "grip", "shock_top", "shock_bottom", "tank_cap")},
             "forkDir": pts["fork_dir"],
             "stand": {"pivot": [round(x, 4) for x in pivots["side_stand"]],
                       "axis": pts["stand"]["axis"],
                       "angleDownDeg": pts["stand"]["angle_down_deg"]},
             "pivots": {g: [round(x, 4) for x in pivots[g]] for g in GROUPS},
             "groups": [], "triangles": 0}
    for g in GROUPS:
        bpy.ops.object.select_all(action="DESELECT")
        dup = src.copy()
        dup.data = src.data.copy()
        bpy.context.collection.objects.link(dup)
        bm = bmesh.new()
        bm.from_mesh(dup.data)
        kill = [f for f in bm.faces if slot_group.get(f.material_index) != g]
        bmesh.ops.delete(bm, geom=kill, context="FACES")
        loose = [v for v in bm.verts if not v.link_faces]
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
        p = pivots[g]
        for v in bm.verts:
            v.co -= p
        tris = sum(len(f.verts) - 2 for f in bm.faces)
        bm.to_mesh(dup.data)
        bm.free()
        # Only the slots this group uses.
        used = sorted({poly.material_index for poly in dup.data.polygons})
        keep = [dup.data.materials[i] for i in used]
        remap = {old: new for new, old in enumerate(used)}
        for poly in dup.data.polygons:
            poly.material_index = remap[poly.material_index]
        dup.data.materials.clear()
        for m in keep:
            dup.data.materials.append(m)
        dup.name = "%s_%s" % (bike_id, g)
        if tris == 0:
            bpy.data.objects.remove(dup)
            continue
        dup.select_set(True)
        bpy.context.view_layer.objects.active = dup
        path = os.path.join(parts_dir, g + ".glb")
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=False,
                                  export_yup=True, export_normals=True, export_texcoords=False, export_materials="EXPORT")
        model["groups"].append({"id": g, "file": "parts/%s.glb" % g, "triangles": tris,
                                "slots": [m.name for m in keep]})
        model["triangles"] += tris
        bpy.data.objects.remove(dup)
        print("%-13s %7d triangles, %d slots" % (g, tris, len(keep)))
    with open(os.path.join(out_dir, "model.json"), "w") as f:
        json.dump(model, f, indent=1)
    print("DONE %s: %d groups, %d triangles" % (bike_id, len(model["groups"]), model["triangles"]))


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])

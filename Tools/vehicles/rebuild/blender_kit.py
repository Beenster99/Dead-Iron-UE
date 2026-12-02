"""Blender side of the vehicle rebuild (Docs/VehicleRebuild.md): import a truck's old parts as a guide,
make materials named by surface tag, and export each new part the way the game and the checks expect.

Use from a truck's script (Tools/vehicles/rebuild/blender/<kind>.py), Blender 4.2+ or `pip install bpy`:

    import blender_kit as kit
    kit.reference("scout")                         # old parts, in place, in a hidden "Old" collection
    obj = ...build the new roof from flat plate, folded sheet, welds and rivets...
    kit.export_part("scout", "roof", [obj])        # -> Data/VehiclesRebuild/scout/parts/roof.glb
    ...then: python3 Tools/vehicles/rebuild/finish_vehicle.py scout && python3 Tools/vehicles/rebuild/check_rebuild.py --kind scout

Frames. The game's data is glTF: metres, x the truck's left, y up, z forward. Blender's exporter (y up)
maps Blender (X, Y, Z) to glTF (X, Z, -Y), so in Blender model the truck with X to its left, Z up, facing
-Y (Blender's Front view looks at its nose). `gl_to_blender` and `blender_to_gl` convert points.
"""
import json
import os

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OLD = os.path.join(ROOT, "Data", "Vehicles")
NEW = os.path.join(ROOT, "Data", "VehiclesRebuild")


def gl_to_blender(p):
    return (p[0], -p[2], p[1])


def blender_to_gl(p):
    return (p[0], p[2], -p[1])


def vehicle(kind):
    with open(os.path.join(OLD, kind, "vehicle.json")) as f:
        return json.load(f)


def part(kind, pid):
    return next(p for p in vehicle(kind)["parts"] if p["id"] == pid)


def material(tag):
    """The material for a surface tag (its name IS the tag: the importer and checks match by name).
    Base colour etc. here are only for looking in Blender; Unreal's look comes from the surface library."""
    m = bpy.data.materials.get(tag) or bpy.data.materials.new(tag)
    return m


def reference(kind, collection="Old"):
    """Import every old part in place (at its pivot) into a hidden collection, to build round."""
    col = bpy.data.collections.get(collection) or bpy.data.collections.new(collection)
    if col.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(col)
    for p in vehicle(kind)["parts"]:
        f = os.path.join(OLD, kind, p.get("file") or "")
        if not p.get("file") or not os.path.exists(f) or p.get("instances"):
            continue
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=f)
        for o in set(bpy.data.objects) - before:
            if o.parent is None:
                o.location = gl_to_blender(p["pivot"])
                o.name = "old_" + p["id"]
            for c in o.users_collection:
                c.objects.unlink(o)
            col.objects.link(o)
    col.hide_render = True
    return col


def export_part(kind, pid, objs):
    """Export objs (built in place on the truck) as the part's mesh, origin at the part's pivot.
    Fails if a material isn't one of the part's surface tags."""
    p = part(kind, pid)
    tags = {s["tag"] for s in p["surfaces"]}
    for o in objs:
        for slot in o.material_slots:
            if slot.material is None or slot.material.name not in tags:
                raise SystemExit("%s %s: material %r is not one of its surface tags %s"
                                 % (kind, pid, slot.material and slot.material.name, sorted(tags)))
    pv = gl_to_blender(p["pivot"])
    out = os.path.join(NEW, kind, p["file"])
    os.makedirs(os.path.dirname(out), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    moved = []
    for o in objs:
        o.location = (o.location[0] - pv[0], o.location[1] - pv[1], o.location[2] - pv[2])
        moved.append(o)
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    kw = dict(filepath=out, export_format="GLB", use_selection=True, export_yup=True, export_apply=True,
              export_materials="EXPORT", export_texcoords=True, export_normals=True, export_cameras=False,
              export_lights=False, export_extras=False)
    try:
        bpy.ops.export_scene.gltf(export_vertex_color="ACTIVE", **kw)
    except TypeError:
        bpy.ops.export_scene.gltf(export_colors=True, **kw)
    for o in moved:
        o.location = (o.location[0] + pv[0], o.location[1] + pv[1], o.location[2] + pv[2])
    return out

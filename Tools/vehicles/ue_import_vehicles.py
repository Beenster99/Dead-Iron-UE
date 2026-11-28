"""Dead Iron's vehicles in Unreal: imports every part mesh in Data/Vehicles (made by
Tools/vehicles/export_vehicles.py) as a static mesh. Run in the editor on the PC:

    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="Tools/vehicles/ue_import_vehicles.py"
    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="Tools/vehicles/ue_import_vehicles.py all"
    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="Tools/vehicles/ue_import_vehicles.py ranger scout"

With no words, only parts not yet in the project; 'all' re-imports everything; kinds re-import those.

Each part lands at /Game/Vehicles/<Kind>/SM_<Kind>_<part> (the assembled look-at mesh at
/Game/Vehicles/<Kind>/SM_<Kind>_Assembled), with:
  * Nanite off: a part is a few hundred triangles, a whole truck about 30 thousand, and several have
    glass, which Nanite can't draw.
  * Its material slots as exported, named by surface tag (paint, paint_frame, paint_engine,
    paint_trim, raw_steel, rubber, glass, ...: Data/Vehicles/index.json 'surfaces'). If the paint
    system's materials exist (/Game/Vehicles/Materials/MI_Vehicle_<tag>), each slot gets its own;
    otherwise the slot keeps the material the importer made from the glTF (flat colour, metal, rough).
    The paint system drives the "paint*" slots per part (Color, Rust, Grime...; finish 'paint' in the
    index) and leaves the rest alone, as torque-shed-ue's bikes do.
  * Sockets from vehicle.json: Grip (where a hand takes it), Bolt_0.. (its fixings), Eye (a crane's
    lifting eye), Hinge (on hinged parts, at the pivot, its X along the hinge line).
  * A simple collision: a box for a small part (<12 kg or a panel), else a 26-sided hull.

The frames: a part's pivot is its origin (hinge, wheel hub or grip). vehicle.json's pivotUE is where
that pivot sits on the vehicle in Unreal's own frame (cm, x forward, y right, z up) with the meshes
turned yaw -90: Unreal's glTF importer lays glTF's (x, y, z) on its (x, z, y), so the vehicle (which
faces glTF +z) faces Unreal +Y as imported. check_frame() measures that on the Ranger's bumper and
says if this importer does it differently.
"""
import json
import os
import sys

import unreal

ROOT = os.path.abspath(unreal.Paths.project_dir())
DATA = os.path.join(ROOT, "Data", "Vehicles")
DEST = "/Game/Vehicles"
MATS = DEST + "/Materials"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def log(msg):
    unreal.log("[DeadIron] vehicles: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] vehicles: " + msg)


def title(s):
    return s[:1].upper() + s[1:]


def mesh_path(kind, part):
    return "%s/%s/SM_%s_%s" % (DEST, title(kind), title(kind), part)


def import_mesh(src, kind, name):
    dest = "%s/%s" % (DEST, title(kind))
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", src)
    t.set_editor_property("destination_path", dest)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    asset_tools.import_asset_tasks([t])
    path = dest + "/" + name
    mesh = unreal.load_asset(path)
    if not isinstance(mesh, unreal.StaticMesh):
        # (An importer that makes a folder of assets for a glb: the mesh is the one static mesh in it.)
        for p in eal.list_assets(dest, recursive=True, include_folder=False):
            a = unreal.load_asset(p)
            if isinstance(a, unreal.StaticMesh) and a.get_name().endswith(name.split("_", 1)[-1]):
                mesh = a
                break
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError("no static mesh from " + src)
    return mesh


def no_nanite(mesh):
    try:
        ns = mesh.get_editor_property("nanite_settings")
        if ns.get_editor_property("enabled"):
            ns.set_editor_property("enabled", False)
            sme.set_nanite_settings(mesh, ns, True)
    except Exception as e:
        warn("%s: couldn't turn Nanite off (%s)" % (mesh.get_name(), e))


def give_materials(mesh):
    """Each slot the paint system's instance for its tag, where there is one."""
    changed = False
    mats = mesh.get_editor_property("static_materials")
    for i, s in enumerate(mats):
        tag = str(s.get_editor_property("material_slot_name"))
        mi = MATS + "/MI_Vehicle_" + tag
        if eal.does_asset_exist(mi):
            mesh.set_material(i, unreal.load_asset(mi))
            changed = True
    return changed


def to_ue(v):
    """A point in the part's glTF frame (m) as the imported mesh has it (cm): glTF (x, y, z) -> (x, z, y)."""
    return unreal.Vector(v[0] * 100.0, v[2] * 100.0, v[1] * 100.0)


def add_sockets(mesh, part):
    want = []
    if "grip" in part:
        want.append(("Grip", part["grip"]))
    for i, b in enumerate(part.get("bolts", [])):
        want.append(("Bolt_%d" % i, b))
    if "eye" in part:
        want.append(("Eye", part["eye"]))
    if "hinge" in part:
        want.append(("Hinge", [0.0, 0.0, 0.0]))
    for name, at in want:
        if mesh.find_socket(name):
            continue
        s = unreal.StaticMeshSocket(mesh)
        s.set_editor_property("socket_name", name)
        s.set_editor_property("relative_location", to_ue(at))
        if name == "Hinge":
            ax = to_ue(part["hinge"]["axis"])
            s.set_editor_property("relative_rotation", unreal.MathLibrary.make_rot_from_x(ax))
        mesh.add_socket(s)


def collision(mesh, part):
    try:
        if sme.get_simple_collision_count(mesh):
            return
        small = part.get("mass", 0) < 12 or part.get("drawn") in ("door", "bonnet", "lid")
        shape = unreal.ScriptCollisionShapeType.BOX if small else unreal.ScriptCollisionShapeType.NDOP26
        sme.add_simple_collisions(mesh, shape)
    except Exception as e:
        warn("%s: no collision (%s)" % (mesh.get_name(), e))


def import_kind(kind, force):
    folder = os.path.join(DATA, kind)
    manifest = json.load(open(os.path.join(folder, "vehicle.json")))
    n = 0
    for part in manifest["parts"]:
        path = mesh_path(kind, part["id"])
        if not force and eal.does_asset_exist(path):
            continue
        mesh = import_mesh(os.path.join(folder, part["file"]), kind, "SM_%s_%s" % (title(kind), part["id"]))
        no_nanite(mesh)
        give_materials(mesh)
        add_sockets(mesh, part)
        if part["group"] in ("part", "running"):
            collision(mesh, part)
        eal.save_loaded_asset(mesh)
        n += 1
    whole = mesh_path(kind, "Assembled")
    if force or not eal.does_asset_exist(whole):
        mesh = import_mesh(os.path.join(folder, "%s_assembled.glb" % kind), kind, "SM_%s_Assembled" % title(kind))
        no_nanite(mesh)
        give_materials(mesh)
        eal.save_loaded_asset(mesh)
    log("%s: %d parts imported (%d in the manifest)" % (kind, n, len(manifest["parts"])))


def check_frame():
    """The Ranger's bumper is all ahead of her: imported, her assembled mesh must reach furthest along +Y."""
    m = unreal.load_asset(mesh_path("ranger", "Assembled"))
    if not m:
        return
    b = m.get_bounding_box()
    lo, hi = b.min, b.max
    if abs(hi.y - lo.y) < abs(hi.x - lo.x):
        warn("the importer laid the Ranger along X, not Y: pivotUE in vehicle.json assumes glTF (x, y, z) -> UE (x, z, y)")
    else:
        log("frame as expected: vehicles face +Y as imported (turn them yaw -90 to face +X)")


def main(args):
    force = "all" in args
    index = json.load(open(os.path.join(DATA, "index.json")))
    kinds = [a for a in args if a in index["kinds"]] or sorted(index["kinds"])
    for k in kinds:
        try:
            import_kind(k, force or k in args)
        except Exception as e:
            warn("%s: %s" % (k, e))
    check_frame()


if __name__ == "__main__":
    main(sys.argv[1:])

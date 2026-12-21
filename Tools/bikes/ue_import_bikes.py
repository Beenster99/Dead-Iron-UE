"""Dead Iron's motorbikes in Unreal (Docs/Bikes.md): imports each bike's moving groups (Data/Bikes/<id>/parts/*.glb,
made by Tools/bikes/split_bike.py) as static meshes and dresses their slots in the trucks' bare materials. Run in
the editor on the PC, after Tools/ue_build_vehicle_materials.py has built M_DIVehicle_<kind>:

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/bikes/ue_import_bikes.py"
    ... -ExecutePythonScript="<full path>/Tools/bikes/ue_import_bikes.py all"        (import again)

Each group lands at /Game/Bikes/<Title>/SM_<Title>_<group> (corvano_mx: /Game/Bikes/CorvanoMx/SM_CorvanoMx_steer),
where ADIBike loads it. Unreal's glTF import lays the parts' frame (x forward from the rear axle, y right, z up from
the ground: split_bike.py exports Blender's +y left as glTF -z) on its own X, Y, Z, so the group's origin is its pivot.
  * Nanite on, except groups with glass or a lamp lens (drawn see-through); the fallback keeps every triangle.
  * Each slot is "<tag>__s<n>" (split_bike.py FINISH_TAG): its tag's bare material (raw_steel, black_metal, chrome,
    alu_plate, rubber, bakelite, glass, lamp_*), in the glb's own colour, metal and roughness, through the trucks'
    instance() (ue_build_vehicle_materials.py), so the bikes take the same wet, mud and oil marks.
  * No collision on the meshes: the bike's body is its own welded shapes (ADIBike::SetupBody).
  * Every mesh gets three sockets, AxisX, AxisY and AxisZ, 1 cm along where Blender's x (forward), y (left) and
    z (up) landed, measured on Data/Tools/axis_probe.glb as the hand tools and the crane do, so ADIBike::BuildModel
    lays each part right whatever frame the glTF importer used (0.20.1: assumed, not measured).

The rider's helmet (Data/Bikes/rider/helmet.glb, Tools/bikes/make_helmet.py) lands at /Game/Bikes/Rider/SM_Helmet.

Bought models (Data/Bikes/bought.json on the PC, never in git: the person's CGTrader bikes) go through the same.
"""
import json
import os
import sys

import unreal

ROOT = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
DATA = os.path.join(ROOT, "Data", "Bikes")
# (M4) The person's bought bikes, split on their PC (Tools/bikes/bought/install.py), never in git.
BOUGHT = os.path.join(DATA, "Bought")
DEST = "/Game/Bikes"
sys.path.insert(0, os.path.join(ROOT, "Tools"))
import ue_build_vehicle_materials as look  # noqa: E402
sys.path.insert(0, os.path.join(ROOT, "Tools", "tools"))
import ue_import_tools as T  # noqa: E402  (the hand tools' importer: its axis probe)

T.TEMP = DEST + "/_Import"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SEE_THROUGH = ("glass", "lamp_")


def log(msg):
    unreal.log("[DeadIron] bikes: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] bikes: " + msg)


def title(bike_id):
    return "".join(w[:1].upper() + w[1:] for w in bike_id.split("_"))


def import_mesh(src, folder, name):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", src)
    t.set_editor_property("destination_path", folder)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    asset_tools.import_asset_tasks([t])
    path = folder + "/" + name
    mesh = unreal.load_asset(path) if eal.does_asset_exist(path) else None
    if not isinstance(mesh, unreal.StaticMesh):
        # (Interchange makes <folder>/<file>/StaticMeshes/...: the one static mesh in it.)
        stem = os.path.splitext(os.path.basename(src))[0]
        found = [a for a in (unreal.load_asset(p) for p in eal.list_assets(folder + "/" + stem, recursive=True, include_folder=False))
                 if isinstance(a, unreal.StaticMesh)]
        if len(found) == 1:
            mesh = found[0]
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError("no static mesh from " + src)
    at = mesh.get_path_name().split(".")[0]
    if at != path:
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        if eal.rename_asset(at, path):
            mesh = unreal.load_asset(path)
        else:
            warn("couldn't move %s to %s" % (at, path))
    return mesh


def set_nanite(mesh, see_through):
    try:
        ns = mesh.get_editor_property("nanite_settings")
        ns.set_editor_property("enabled", not see_through)
        if not see_through:
            ns.set_editor_property("fallback_percent_triangles", 1.0)
        sme.set_nanite_settings(mesh, ns, True)
    except Exception as e:
        warn("%s: couldn't set Nanite (%s)" % (mesh.get_name(), e))


def parents():
    out = {}
    for kind in look.KINDS:
        p = "%s/M_DIVehicle_%s" % (look.MAT_DIR, kind)
        if eal.does_asset_exist(p):
            out[kind] = unreal.load_asset(p)
    missing = [k for k in look.KINDS if k not in out]
    if missing:
        warn("no M_DIVehicle_%s (run Tools/ue_build_vehicle_materials.py first): those slots keep the glb's own material" % ", ".join(missing))
    return out


def dress(mesh, glb, mats):
    looks = look.glb_materials(glb)
    done = 0
    for i, s in enumerate(mesh.get_editor_property("static_materials")):
        slot = str(s.get_editor_property("material_slot_name"))
        tag = slot.split("__")[0]
        kind = look.kind_of(tag)
        if not kind or kind not in mats or slot not in looks:
            continue
        mesh.set_material(i, look.instance(tag, looks[slot], mats))
        done += 1
    return done


def axis_sockets(mesh, frame):
    for name, v in (("AxisX", (1.0, 0.0, 0.0)), ("AxisY", (0.0, 1.0, 0.0)), ("AxisZ", (0.0, 0.0, 1.0))):
        old = mesh.find_socket(name)
        if old:
            mesh.remove_socket(old)
        sk = unreal.StaticMeshSocket(mesh)
        sk.set_editor_property("socket_name", name)
        sk.set_editor_property("relative_location", T.to_ue(frame, v))
        mesh.add_socket(sk)


def bike_dir(bike_id):
    own = os.path.join(DATA, bike_id)
    return own if os.path.exists(os.path.join(own, "model.json")) else os.path.join(BOUGHT, bike_id)


def import_bike(bike_id, force, mats, frame):
    folder = bike_dir(bike_id)
    model = json.load(open(os.path.join(folder, "model.json")))
    t = title(bike_id)
    dest = "%s/%s" % (DEST, t)
    n = slots = 0
    for g in model["groups"]:
        name = "SM_%s_%s" % (t, g["id"])
        path = dest + "/" + name
        glb = os.path.join(folder, g["file"])
        if eal.does_asset_exist(path) and not force:
            mesh = unreal.load_asset(path)
            if isinstance(mesh, unreal.StaticMesh) and not mesh.find_socket("AxisX"):
                axis_sockets(mesh, frame)
                eal.save_loaded_asset(mesh)
            continue
        mesh = import_mesh(glb, dest, name)
        axis_sockets(mesh, frame)
        set_nanite(mesh, any(s.split("__")[0].startswith(SEE_THROUGH) for s in g.get("slots", [])))
        slots += dress(mesh, glb, mats)
        eal.save_loaded_asset(mesh)
        n += 1
    log("%s: %d groups imported, %d slots dressed" % (bike_id, n, slots))
    return n


def main(args):
    force = "all" in args
    mats = parents()
    frame = T.measure_frame()
    log("glTF frame: Blender x -> %s, y -> %s, z -> %s" % tuple(str(T.to_ue(frame, v)) for v in ((1, 0, 0), (0, 1, 0), (0, 0, 1))))
    ids = [d for d in sorted(os.listdir(DATA)) if os.path.exists(os.path.join(DATA, d, "model.json"))]
    if os.path.isdir(BOUGHT):
        ids += [d for d in sorted(os.listdir(BOUGHT)) if os.path.exists(os.path.join(BOUGHT, d, "model.json")) and d not in ids]
    total = sum(import_bike(i, force, mats, frame) for i in ids)
    helmet = import_helmet(force, mats, frame)
    log("DI BIKES IMPORTED: %d groups on %d bikes%s" % (total, len(ids), ", the rider's helmet" if helmet else ""))


def import_helmet(force, mats, frame):
    """(M3) The rider's helmet (Tools/bikes/make_helmet.py: Data/Bikes/rider/helmet.glb, its origin the avatar's head
    joint) as /Game/Bikes/Rider/SM_Helmet, which Avatar/DIAvatarComponent wears while riding: the bikes' sockets and
    bare materials; Nanite off (its goggle lens is see-through)."""
    glb = os.path.join(DATA, "rider", "helmet.glb")
    path = DEST + "/Rider/SM_Helmet"
    if not os.path.exists(glb):
        warn("no Data/Bikes/rider/helmet.glb (Tools/bikes/make_helmet.py): the rider rides bare-headed")
        return False
    if eal.does_asset_exist(path) and not force:
        return True
    mesh = import_mesh(glb, DEST + "/Rider", "SM_Helmet")
    axis_sockets(mesh, frame)
    set_nanite(mesh, True)
    slots = dress(mesh, glb, mats)
    eal.save_loaded_asset(mesh)
    log("helmet imported, %d slots dressed" % slots)
    return True


if __name__ == "__main__":
    main(sys.argv[1:])

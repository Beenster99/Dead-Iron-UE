"""Dead Iron UE's engine crane in Unreal: imports the crane's moving parts (made by
Tools/crane/blender_engine_crane.py, listed in Data/Crane/crane.json) as /Game/Workshop/Crane/SM_Crane<Part>.
Run in the editor on the PC, with both paths in full:

    UnrealEditor-Cmd G:\\Dev\\Dead-Iron-UE\\DeadIron.uproject -ExecutePythonScript="G:\\Dev\\Dead-Iron-UE\\Tools\\crane\\ue_import_crane.py" -unattended

Each part (Frame, Boom, RamBody, RamRod, Pump, Tackle, Castor, Wheel) gets, as the hand tools do
(Tools/tools/ue_import_tools.py, whose helpers this uses):
  * its own material MI_Crane<Part> (a child of /Game/Tools/M_DITool) on every slot of every LOD,
    wearing the three textures baked into its .glb (checked: the script fails if a slot wears anything else),
  * LOD1 and LOD2 (screen sizes 0.3 and 0.1), Nanite off,
  * collision: convex hulls for the frame (what bumps into things and what a player's aim finds), a
    simple shape for the boom, the ram's body and the pump handle (the aim only), none for the rest.
The frame's mesh also gets three sockets, AxisX, AxisY and AxisZ, 1 cm along where Blender's x, y and z
landed (measured on Data/Crane/axis_probe.glb), so the game (Workshop/DIEngineCrane.cpp) turns each
part about its pin whatever frame the glTF importer used. Every part's origin is its pivot.

The game loads /Game/Workshop/Crane by path; Config/DefaultGame.ini cooks it. It ends with
"[DeadIron] crane PASS: 8 meshes" or "[DeadIron] crane FAILED: why".
"""
import json
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "tools"))
import ue_import_tools as T  # noqa: E402  (the hand tools' importer: its helpers)

ROOT = T.ROOT
DATA = os.path.join(ROOT, "Data", "Crane")
DEST = "/Game/Workshop/Crane"
TEMP = DEST + "/_Import"
PARTS = ["frame", "boom", "ramBody", "ramRod", "pump", "tackle", "castor", "wheel"]
HULLS = {"frame": 12}
AIM_ONLY = {"boom": "BOX", "ramBody": "NDOP10_Z", "pump": "NDOP10_Y"}

# The tools' helpers write their textures and the probe under the tools' folders: point them here.
T.DATA = DATA
T.TEX = DEST + "/Textures"
T.TEMP = TEMP


def log(msg):
    unreal.log("[DeadIron] crane: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] crane: " + msg)


def asset_name(part):
    return "SM_Crane" + part[:1].upper() + part[1:]


def part_material(part, src, parent):
    """MI_Crane<Part> wearing the three maps out of the part's LOD0 .glb (named crane_<part>_colour...)."""
    name = asset_name(part)[3:]
    work = os.path.join(ROOT, "Saved", "CraneTextures")
    os.makedirs(work, exist_ok=True)
    images = T.glb_images(src)
    texs = {}
    for kind, param in (("colour", "Colour"), ("orm", "ORM"), ("normal", "Normal")):
        key = "crane_%s_%s" % (part, kind)
        if key not in images:
            raise RuntimeError("%s has no image %s (has %s)" % (src, key, ", ".join(sorted(images))))
        data, ext = images[key]
        path = os.path.join(work, key + ext)
        with open(path, "wb") as f:
            f.write(data)
        texs[param] = T.import_texture(path, "T_%s_%s" % (name, param), kind)
    mi_path = DEST + "/MI_" + name
    mi = unreal.load_asset(mi_path) if T.eal.does_asset_exist(mi_path) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        if mi is not None:
            T.eal.delete_asset(mi_path)
        mi = T.asset_tools.create_asset("MI_" + name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    for param, tex in texs.items():
        T.mel.set_material_instance_texture_parameter_value(mi, param, tex)
    T.eal.save_loaded_asset(mi)
    return mi, texs["Colour"]


def lods(mesh, part, rec):
    for i, key in ((1, "lod1"), (2, "lod2")):
        src = T.import_mesh(os.path.join(DATA, rec[key]), TEMP, "%s_LOD%d" % (asset_name(part), i))
        got = T.sme.set_lod_from_static_mesh(mesh, i, src, 0, True)
        if got != i:
            warn("%s: LOD%d not set (%s)" % (part, i, got))
    try:
        mesh.set_editor_property("auto_compute_lod_screen_size", False)
        T.sme.set_lod_screen_sizes(mesh, T.SCREEN)
    except Exception as e:  # noqa: BLE001
        warn("%s: LOD screen sizes left automatic (%s)" % (part, e))
    return T.sme.get_lod_count(mesh)


def collision(mesh, part):
    try:
        T.sme.remove_collisions(mesh)
    except Exception:  # noqa: BLE001
        pass
    if part in HULLS:
        try:
            T.sme.set_convex_decomposition_collisions(mesh, HULLS[part], 24, 200000)
        except Exception as e:  # noqa: BLE001
            warn("%s: convex hulls failed (%s); a box instead" % (part, e))
            T.sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    elif part in AIM_ONLY:
        T.sme.add_simple_collisions(mesh, getattr(unreal.ScriptCollisionShapeType, AIM_ONLY[part]))
    return T.sme.get_simple_collision_count(mesh)


def axis_sockets(mesh, frame):
    for name, v in (("AxisX", (1.0, 0.0, 0.0)), ("AxisY", (0.0, 1.0, 0.0)), ("AxisZ", (0.0, 0.0, 1.0))):
        old = mesh.find_socket(name)
        if old:
            mesh.remove_socket(old)
        s = unreal.StaticMeshSocket(mesh)
        s.set_editor_property("socket_name", name)
        s.set_editor_property("relative_location", T.to_ue(frame, v))
        mesh.add_socket(s)


def main():
    index = json.load(open(os.path.join(DATA, "crane.json")))
    parts = index.get("parts", {})
    missing = [p for p in PARTS if p not in parts]
    if missing:
        raise RuntimeError("crane.json has no %s (run Tools/crane/blender_engine_crane.py)" % ", ".join(missing))
    frame = T.measure_frame()
    log("frame: Blender x -> %s, y -> %s, z -> %s" % tuple(str(T.to_ue(frame, v)) for v in ((1, 0, 0), (0, 1, 0), (0, 0, 1))))
    parent = T.master()
    done = []
    for part in PARTS:
        rec = parts[part]
        name = asset_name(part)
        mesh = T.import_mesh(os.path.join(DATA, rec["lod0"]), DEST, name)
        T.no_nanite(mesh)
        n_lods = lods(mesh, part, rec)
        shapes = collision(mesh, part)
        if part == "frame":
            axis_sockets(mesh, frame)
        mi, colour = part_material(part, os.path.join(DATA, rec["lod0"]), parent)
        T.wear(mesh, part, mi, colour)
        T.eal.save_loaded_asset(mesh)
        b = mesh.get_bounding_box()
        size = (b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z)
        want = sorted(100.0 * (rec["bounds_m"]["max"][i] - rec["bounds_m"]["min"][i]) for i in range(3))
        if any(abs(g - w) > 1.0 for g, w in zip(sorted(size), want)):
            warn("%s: size %s cm, expected %s cm" % (part, [round(v, 1) for v in size], [round(v, 1) for v in want]))
        log("%s -> %s/%s: %d LODs, %d collision shapes, %.0f x %.0f x %.0f cm" % (part, DEST, name, n_lods, shapes, size[0], size[1], size[2]))
        done.append(part)
    if T.eal.does_directory_exist(TEMP):
        T.eal.delete_directory(TEMP)
    T.eal.save_directory(DEST, only_if_is_dirty=True, recursive=True)
    if len(done) != len(PARTS):
        unreal.log_error("[DeadIron] crane FAILED: not imported: %s" % ", ".join(p for p in PARTS if p not in done))
    else:
        unreal.log("[DeadIron] crane PASS: %d meshes" % len(done))


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        unreal.log_error("[DeadIron] crane FAILED: %s" % e)
        raise

"""Dead Iron UE's hand tools in Unreal: imports every tool in Data/Tools/tools.json (made by
Tools/tools/blender_hand_tools.py) as /Game/Tools/SM_<Id>. Run in the editor on the PC:

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/tools/ue_import_tools.py"
    ... -ExecutePythonScript="<full path>/Tools/tools/ue_import_tools.py spanner jack"

Give both paths in full (the editor resolves relative ones against its own folder). With no words,
every tool is imported again. Each mesh gets:
  * its baked material as the glTF importer makes it (base colour, roughness/metallic, normal maps;
    the textures land beside it in /Game/Tools/<file>/),
  * LOD1 and LOD2 from <id>_LOD1.glb and <id>_LOD2.glb (half and a fifth of the triangles), switched
    at screen sizes 0.3 and 0.1,
  * Nanite off (a few thousand triangles, held close; LODs do the work at a distance),
  * a simple collision: a box for the small ones, convex hulls for the jack, the pump and the guns,
  * a "Grip" socket: where the hand holds it, its X along the tool's working end and its Z the tool's
    top. Kit/DIKitItem.cpp puts that socket in the player's hand, so the frame the glTF importer
    lays the mesh in doesn't matter: this script measures it first on Data/Tools/axis_probe.glb.

The game (Kit/DIKitItem.cpp, ModelOf) loads /Game/Tools/SM_<Id> by path; Config/DefaultGame.ini
cooks /Game/Tools. It ends with "[DeadIron] tools PASS: N meshes" or "[DeadIron] tools FAILED: why".
"""
import json
import os
import sys

import unreal

ROOT = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
DATA = os.path.join(ROOT, "Data", "Tools")
DEST = "/Game/Tools"
TEMP = "/Game/Tools/_Import"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)

HULLS = {"jack": 8, "pump": 6, "blaster": 5, "primerGun": 5, "sprayGun": 5, "multimeter": 1}
SCREEN = [1.0, 0.3, 0.1]


def log(msg):
    unreal.log("[DeadIron] tools: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] tools: " + msg)


def asset_name(tool_id):
    return "SM_" + tool_id[:1].upper() + tool_id[1:]


def import_mesh(src, dest, name):
    """Import a .glb and return its static mesh, moved to dest/name."""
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
        # Interchange (UE 5.8) makes a folder of assets for a glb, <dest>/<file>/StaticMeshes/...
        stem = os.path.splitext(os.path.basename(src))[0]
        found = [a for a in (unreal.load_asset(p) for p in eal.list_assets(dest + "/" + stem, recursive=True, include_folder=False))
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


def measure_frame():
    """How a Blender point (m) lands in an imported mesh (cm): a list of three (ue_axis, sign), one
    per Blender axis. The probe is 1 x 2 x 3 cm along Blender x, y, z with its corner at the origin."""
    probe = import_mesh(os.path.join(DATA, "axis_probe.glb"), TEMP, "SM_AxisProbe")
    b = probe.get_bounding_box()
    lo = [b.min.x, b.min.y, b.min.z]
    hi = [b.max.x, b.max.y, b.max.z]
    out = []
    for size in (1.0, 2.0, 3.0):
        best = None
        for j in range(3):
            if abs((hi[j] - lo[j]) - size) < 0.3:
                sign = 1.0 if abs(lo[j]) < 0.3 else -1.0
                best = (j, sign)
        if best is None:
            raise RuntimeError("probe bounds %s / %s don't match a 1 x 2 x 3 cm box" % (lo, hi))
        out.append(best)
    if sorted(j for j, _ in out) != [0, 1, 2]:
        raise RuntimeError("probe axes ambiguous: %s" % out)
    log("frame: Blender x -> UE %s%s, y -> %s%s, z -> %s%s" % tuple(
        v for (j, s) in out for v in ("+" if s > 0 else "-", "XYZ"[j])))
    return out


def to_ue(frame, v):
    """A Blender vector (any units) in the imported mesh's frame (same units)."""
    r = [0.0, 0.0, 0.0]
    for i, (j, s) in enumerate(frame):
        r[j] += s * v[i]
    return unreal.Vector(r[0], r[1], r[2])


def no_nanite(mesh):
    try:
        ns = mesh.get_editor_property("nanite_settings")
        if ns.get_editor_property("enabled"):
            ns.set_editor_property("enabled", False)
            sme.set_nanite_settings(mesh, ns, True)
    except Exception as e:
        warn("%s: couldn't turn Nanite off (%s)" % (mesh.get_name(), e))


def add_lods(mesh, tool_id, rec):
    for i, key in ((1, "lod1"), (2, "lod2")):
        src = import_mesh(os.path.join(DATA, rec[key]), TEMP, "%s_LOD%d" % (asset_name(tool_id), i))
        got = sme.set_lod_from_static_mesh(mesh, i, src, 0, True)
        if got != i:
            warn("%s: LOD%d not set (%s)" % (tool_id, i, got))
    try:
        mesh.set_editor_property("auto_compute_lod_screen_size", False)
        sme.set_lod_screen_sizes(mesh, SCREEN)
    except Exception:
        try:
            models = mesh.get_editor_property("source_models")
            for i, m in enumerate(models[:len(SCREEN)]):
                ss = m.get_editor_property("screen_size")
                ss.set_editor_property("default", SCREEN[i])
                m.set_editor_property("screen_size", ss)
            mesh.set_editor_property("source_models", models)
        except Exception as e:
            warn("%s: LOD screen sizes left automatic (%s)" % (tool_id, e))
    return sme.get_lod_count(mesh)


def collision(mesh, tool_id):
    try:
        sme.remove_collisions(mesh)
    except Exception:
        pass
    hulls = HULLS.get(tool_id, 0)
    try:
        if hulls > 1:
            sme.set_convex_decomposition_collisions(mesh, hulls, 24, 100000)
        elif hulls == 1:
            sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.NDOP26)
        else:
            sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    except Exception as e:
        warn("%s: convex hulls failed (%s); a 26-sided hull instead" % (tool_id, e))
        sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.NDOP26)
    return sme.get_simple_collision_count(mesh)


def grip_socket(mesh, frame):
    for s in list(mesh.get_editor_property("sockets") or []):
        if str(s.get_editor_property("socket_name")) == "Grip":
            mesh.remove_socket(s)
    s = unreal.StaticMeshSocket(mesh)
    s.set_editor_property("socket_name", "Grip")
    s.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, 0.0))
    x = to_ue(frame, (1.0, 0.0, 0.0))
    z = to_ue(frame, (0.0, 0.0, 1.0))
    s.set_editor_property("relative_rotation", unreal.MathLibrary.make_rot_from_xz(x, z))
    mesh.add_socket(s)


def main(argv):
    index = json.load(open(os.path.join(DATA, "tools.json")))
    tools = index["tools"]
    ids = [a for a in argv if a in tools] or list(tools)
    unknown = [a for a in argv if a not in tools]
    if unknown:
        warn("not in tools.json: %s" % ", ".join(unknown))
    frame = measure_frame()
    done = []
    for tool_id in ids:
        rec = tools[tool_id]
        name = asset_name(tool_id)
        mesh = import_mesh(os.path.join(DATA, rec["lod0"]), DEST, name)
        no_nanite(mesh)
        lods = add_lods(mesh, tool_id, rec)
        hulls = collision(mesh, tool_id)
        grip_socket(mesh, frame)
        eal.save_loaded_asset(mesh)
        b = mesh.get_bounding_box()
        size = (b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z)
        want = [100.0 * (rec["bounds_blender_m"]["max"][i] - rec["bounds_blender_m"]["min"][i]) for i in range(3)]
        got_sorted, want_sorted = sorted(size), sorted(want)
        if any(abs(g - w) > 1.0 for g, w in zip(got_sorted, want_sorted)):
            warn("%s: size %s cm, expected %s cm" % (tool_id, [round(v, 1) for v in size], [round(v, 1) for v in want]))
        log("%s -> %s/%s: %d LODs, %d collision shapes, %.0f x %.0f x %.0f cm" % (tool_id, DEST, name, lods, hulls, size[0], size[1], size[2]))
        done.append(tool_id)
    if eal.does_directory_exist(TEMP):
        eal.delete_directory(TEMP)
    eal.save_directory(DEST, only_if_is_dirty=True, recursive=True)
    missing = [t for t in ids if t not in done]
    if missing:
        unreal.log_error("[DeadIron] tools FAILED: not imported: %s" % ", ".join(missing))
    else:
        unreal.log("[DeadIron] tools PASS: %d meshes" % len(done))


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except Exception as e:
        unreal.log_error("[DeadIron] tools FAILED: %s" % e)
        raise

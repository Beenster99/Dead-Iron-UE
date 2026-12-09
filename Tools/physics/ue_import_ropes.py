"""The ropes' models in Unreal (Docs/Physics.md): imports Data/Physics/Models/<name>.glb (made by
Tools/physics/make_rope_models.py) as /Game/Physics/Ropes/<name>. Run in the editor on the PC:

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/physics/ue_import_ropes.py"

Each mesh gets:
  * Nanite off (spline meshes bend it along a rope),
  * LOD1 and LOD2 by the engine's reduction (a half and a fifth of the triangles), switched at screen sizes
    0.15 and 0.05: a winch line 40 m long is mostly far away,
  * no collision of its own (the rope's Chaos beads are its collision, Physics/DIRope).
Its look is set by the game (a material instance per rope, Data/Physics/ropes.json material and colour).
The game loads /Game/Physics/Ropes/<name> by path; Config/DefaultGame.ini cooks /Game/Physics. It ends with
"[DeadIron] ropes PASS: N meshes" or "[DeadIron] ropes FAILED: why".
"""
import json
import os
import sys

import unreal

ROOT = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
sys.path.insert(0, os.path.join(ROOT, "Tools", "tools"))
import ue_import_tools as T  # noqa: E402  (the hand tools' importer: same glb pipeline)

DATA = os.path.join(ROOT, "Data", "Physics")
DEST = "/Game/Physics/Ropes"
eal = unreal.EditorAssetLibrary
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SCREEN = [1.0, 0.15, 0.05]


def log(msg):
    unreal.log("[DeadIron] ropes: " + msg)


def lods(mesh):
    opts = unreal.EditorScriptingMeshReductionOptions()
    settings = []
    for pct, size in ((1.0, SCREEN[0]), (0.5, SCREEN[1]), (0.2, SCREEN[2])):
        s = unreal.EditorScriptingMeshReductionSettings()
        s.set_editor_property("percent_triangles", pct)
        s.set_editor_property("screen_size", size)
        settings.append(s)
    opts.set_editor_property("auto_compute_lod_screen_size", False)
    opts.set_editor_property("reduction_settings", settings)
    return sme.set_lods(mesh, opts)


LEAD_LOOK = "/Game/Lights/M_DILead"   # (made by Tools/lights/ue_import_lights.py)


def spline_usage(path):
    """The material at path (or an instance's parent material) usable on spline meshes, saved; False if missing."""
    asset = path.split(".")[0]
    if not eal.does_asset_exist(asset):
        unreal.log_error("[DeadIron] ropes FAILED: %s isn't there (its builder hasn't run)" % asset)
        return False
    m = unreal.load_asset(asset)
    while isinstance(m, unreal.MaterialInstance):
        m = m.get_editor_property("parent")
    if not isinstance(m, unreal.Material):
        unreal.log_error("[DeadIron] ropes FAILED: %s has no material under it" % asset)
        return False
    if not m.get_editor_property("used_with_spline_meshes"):
        m.set_editor_property("used_with_spline_meshes", True)
        unreal.MaterialEditingLibrary.recompile_material(m)
        eal.save_loaded_asset(m)
        log("%s: now usable on spline meshes" % m.get_path_name())
    return True


def main():
    if sme is None:
        # (-run=pythonscript, the commandlet, has no editor subsystems.)
        unreal.log_error("[DeadIron] ropes FAILED: no StaticMeshEditorSubsystem: run it with -ExecutePythonScript=\"<full path>\", not -run=pythonscript")
        return 1
    ropes = json.load(open(os.path.join(DATA, "ropes.json"), encoding="utf-8"))["ropes"]
    names = sorted({r["model"] for r in ropes.values()})
    # A rope's pieces are spline meshes: a material without that usage is drawn as the engine's default (the
    # mains leads came out pale grey on screen, "M_DILead missing usage flag SplineMeshes"). Every rope's
    # material, and M_DILead the machines lay over their mains leads, gets it.
    looks = sorted({r["material"] for r in ropes.values() if r.get("material")} | {LEAD_LOOK})
    for path in looks:
        if not spline_usage(path):
            return 1
    done = []
    for name in names:
        src = os.path.join(DATA, "Models", name + ".glb")
        if not os.path.exists(src):
            unreal.log_error("[DeadIron] ropes FAILED: %s missing (run Tools/physics/make_rope_models.py)" % src)
            return 1
        mesh = T.import_mesh(src, DEST, name)
        # (Its slot on its rope's own material: the glb's, imported into the folder deleted below, would be a
        # missing package every time the game loads the mesh.)
        own = next((r["material"] for r in ropes.values() if r["model"] == name and r.get("material")), None)
        if own and eal.does_asset_exist(own.split(".")[0]):
            for i in range(len(mesh.get_editor_property("static_materials"))):
                mesh.set_material(i, unreal.load_asset(own))
        T.no_nanite(mesh)
        sme.remove_collisions(mesh)
        bs = mesh.get_editor_property("body_setup")
        if bs:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        n = lods(mesh)
        eal.save_loaded_asset(mesh)
        b = mesh.get_bounding_box()
        log("%s: %d LODs, %.1f x %.1f x %.1f cm" % (name, n, b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z))
        done.append(name)
    for stem in names:
        # (Interchange's own folders for each glb, emptied by the move.)
        if eal.does_directory_exist(DEST + "/" + stem):
            eal.delete_directory(DEST + "/" + stem)
    log("PASS: %d meshes" % len(done))
    return 0


if __name__ == "__main__":
    main()

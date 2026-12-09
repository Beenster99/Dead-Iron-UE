"""Dead Iron UE's CB sets in Unreal (Docs/Director.md "The sets"): imports both sets in
Data/Radio/Models/models.json (made by Tools/radio/blender_cb_sets.py) to /Game/Radio. Run in the editor on
the PC, after the hand tools' import (it shares their material, /Game/Tools/M_DITool, and their glTF axis
probe):

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/radio/ue_import_radio.py"

Per set it makes SM_CBShed / SM_CBCab: its baked maps on MI_CBShed / MI_CBCab (a child of M_DITool), LODs 1
and 2, a simple collision (convex hulls for the shed's shelf and things on it, a box for the cab's), Nanite
off, and a "Mount" socket at the set's origin (the shed's: on the wall at the shelf's back edge; the cab's:
the bracket's top, under the dash) with its X along the set's front and its Z up. The game
(Director/DIDirectorSubsystem.cpp) loads them by path and lines the Mount socket up with where each set
goes, so the importer's frame doesn't matter.

It checks every slot wears its own material and ends "[DeadIron] radio PASS: 2 sets" or
"[DeadIron] radio FAILED: why". Config/DefaultGame.ini cooks /Game/Radio.
"""
import json
import os
import struct
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import ue_import_tools as T  # noqa: E402  (the hand tools' importer: same pipeline)

T.struct = struct

ROOT = T.ROOT
DATA = os.path.join(ROOT, "Data", "Radio", "Models")
DEST = "/Game/Radio"
TEMP = DEST + "/_Import"
HULLS = {"shed": 6, "cab": 0}

eal = unreal.EditorAssetLibrary
sme = T.sme


def log(msg):
    unreal.log("[DeadIron] radio: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] radio: " + msg)


def cap(s):
    return s[:1].upper() + s[1:]


def add_lods(mesh, rec, name):
    for i, key in ((1, "lod1"), (2, "lod2")):
        src = T.import_mesh(os.path.join(DATA, rec[key]), TEMP, "%s_LOD%d" % (name, i))
        got = sme.set_lod_from_static_mesh(mesh, i, src, 0, True)
        if got != i:
            warn("%s: LOD%d not set (%s)" % (name, i, got))
    try:
        mesh.set_editor_property("auto_compute_lod_screen_size", False)
        sme.set_lod_screen_sizes(mesh, [1.0, 0.3, 0.1])
    except Exception as e:  # noqa: BLE001
        warn("%s: LOD screen sizes left automatic (%s)" % (name, e))


def mount_socket(mesh, at_m, frame):
    old = mesh.find_socket("Mount")
    if old:
        mesh.remove_socket(old)
    s = unreal.StaticMeshSocket(mesh)
    s.set_editor_property("socket_name", "Mount")
    s.set_editor_property("relative_location", T.to_ue(frame, [100.0 * v for v in at_m]))
    s.set_editor_property("relative_rotation", unreal.MathLibrary.make_rot_from_xz(T.to_ue(frame, (1.0, 0.0, 0.0)), T.to_ue(frame, (0.0, 0.0, 1.0))))
    mesh.add_socket(s)


def collide(mesh, hulls):
    try:
        sme.remove_collisions(mesh)
    except Exception:
        pass
    try:
        if hulls > 1:
            sme.set_convex_decomposition_collisions(mesh, hulls, 16, 100000)
        else:
            sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    except Exception as e:  # noqa: BLE001
        warn("%s: collision failed (%s); a box instead" % (mesh.get_name(), e))
        sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    if sme.get_simple_collision_count(mesh) == 0:
        # (The shed's set on the office desk has no shelf now: the decomposition can come back empty. A box,
        # so it doesn't sit on the desk as nothing to bump into.)
        warn("%s: no hulls came back; a box instead" % mesh.get_name())
        sme.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    return sme.get_simple_collision_count(mesh)


def main(argv):
    index = json.load(open(os.path.join(DATA, "models.json")))["sets"]
    ids = [a for a in argv if a in index] or list(index)
    frame = T.measure_frame()
    T.master()
    parent = unreal.load_asset(T.MASTER)
    T.DEST, T.TEX = DEST, DEST + "/Textures"
    done = []
    for sid in ids:
        rec = index[sid]
        name = "SM_CB%s" % cap(sid)
        src = os.path.join(DATA, rec["lod0"])
        mesh = T.import_mesh(src, DEST, name)
        T.no_nanite(mesh)
        add_lods(mesh, rec, name)
        n = collide(mesh, HULLS.get(sid, 0))
        mount_socket(mesh, rec["mount_m"], frame)
        mi, colour = T.tool_material(rec["images"], src, parent)
        T.wear(mesh, rec["images"], mi, colour)
        eal.save_loaded_asset(mesh)
        log("%s: %d LODs, %d collision shapes, %d triangles" % (name, sme.get_lod_count(mesh), n, rec["triangles"][0]))
        done.append(sid)
    for d in (TEMP, T.TEMP):
        if eal.does_directory_exist(d):
            eal.delete_directory(d)
    eal.save_directory(DEST, only_if_is_dirty=True, recursive=True)
    missing = [i for i in ids if i not in done]
    if missing:
        unreal.log_error("[DeadIron] radio FAILED: not imported: %s" % ", ".join(missing))
    else:
        unreal.log("[DeadIron] radio PASS: %d sets (%s)" % (len(done), ", ".join(done)))


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except Exception as e:
        unreal.log_error("[DeadIron] radio FAILED: %s" % e)
        raise

"""Dead Iron UE's small fittings in Unreal (Docs/Tools.md "Fittings"): imports every piece in
Data/Fittings/fittings.json (made by Tools/fittings/blender_fittings.py) to /Game/Fittings. Run in the
editor on the PC, after the hand tools' import (it shares their material, /Game/Tools/M_DITool):

    UnrealEditor-Cmd <full path>/DeadIron.uproject -ExecutePythonScript="<full path>/Tools/fittings/ue_import_fittings.py"

(or with piece ids after the script's path, inside the quotes, to import only those). Per piece it makes
SM_<Name> (the record's "asset"): LOD0 with LODs 1 and 2 at screen sizes 1.0 / 0.3 / 0.1, its baked maps on
MI_<Id> (a child of M_DITool), Nanite off, no collision (the game draws every fitting with collision off),
a "Frame" socket on the model's origin (X Blender's +x, Z Blender's +z) and the record's other sockets
(sockets_m, Blender metres, turned as the Frame). A plain piece (the cab lamp's lens) is LOD0 alone with
its single slot left for the game's own material. The game (Look/DIFittings) loads them by path and places
the Frame socket, so the glTF importer's axes don't matter.

It checks each mesh's size against the record's bounds and that every slot wears its material, and ends
"[DeadIron] fittings PASS: N pieces" or "[DeadIron] fittings FAILED: why". Config/DefaultGame.ini cooks
/Game/Fittings.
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
DATA = os.path.join(ROOT, "Data", "Fittings")
DEST = "/Game/Fittings"
TEMP = DEST + "/_Import"
SCREEN = [1.0, 0.3, 0.1]
SIZE_TOL_CM = 0.25

eal = unreal.EditorAssetLibrary
sme = T.sme


def log(msg):
    unreal.log("[DeadIron] fittings: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] fittings: " + msg)


def add_lods(mesh, rec, name):
    for i, key in ((1, "lod1"), (2, "lod2")):
        src = T.import_mesh(os.path.join(DATA, rec[key]), TEMP, "%s_LOD%d" % (name, i))
        got = sme.set_lod_from_static_mesh(mesh, i, src, 0, True)
        if got != i:
            raise RuntimeError("%s: LOD%d not set (%s)" % (name, i, got))
    try:
        mesh.set_editor_property("auto_compute_lod_screen_size", False)
        sme.set_lod_screen_sizes(mesh, SCREEN)
    except Exception as e:  # noqa: BLE001
        warn("%s: LOD screen sizes left automatic (%s)" % (name, e))


def socket(mesh, name, at_m, frame):
    old = mesh.find_socket(name)
    if old:
        mesh.remove_socket(old)
    s = unreal.StaticMeshSocket(mesh)
    s.set_editor_property("socket_name", name)
    s.set_editor_property("relative_location", T.to_ue(frame, [100.0 * v for v in at_m]))
    s.set_editor_property("relative_rotation", unreal.MathLibrary.make_rot_from_xz(T.to_ue(frame, (1.0, 0.0, 0.0)), T.to_ue(frame, (0.0, 0.0, 1.0))))
    mesh.add_socket(s)
    if not mesh.find_socket(name):
        raise RuntimeError("%s: socket %s not kept" % (mesh.get_name(), name))


def check_size(mesh, rec, frame):
    """The imported LOD0's bounds (cm) against the record's (Blender m) carried through the frame."""
    b = mesh.get_bounding_box()
    got_lo, got_hi = [b.min.x, b.min.y, b.min.z], [b.max.x, b.max.y, b.max.z]
    lo = T.to_ue(frame, [100.0 * v for v in rec["bounds_m"]["min"]])
    hi = T.to_ue(frame, [100.0 * v for v in rec["bounds_m"]["max"]])
    want_lo = [min(lo.x, hi.x), min(lo.y, hi.y), min(lo.z, hi.z)]
    want_hi = [max(lo.x, hi.x), max(lo.y, hi.y), max(lo.z, hi.z)]
    bad = [k for k in range(3) if abs(got_lo[k] - want_lo[k]) > SIZE_TOL_CM or abs(got_hi[k] - want_hi[k]) > SIZE_TOL_CM]
    if bad:
        raise RuntimeError("%s: bounds %s..%s cm, its record says %s..%s" % (
            mesh.get_name(), ["%.2f" % v for v in got_lo], ["%.2f" % v for v in got_hi],
            ["%.2f" % v for v in want_lo], ["%.2f" % v for v in want_hi]))


def import_piece(pid, rec, frame, parent):
    name = rec["asset"]
    src = os.path.join(DATA, rec["lod0"])
    mesh = T.import_mesh(src, DEST, name)
    T.no_nanite(mesh)
    plain = rec.get("plain", False)
    if not plain:
        add_lods(mesh, rec, name)
    try:
        sme.remove_collisions(mesh)
    except Exception:  # noqa: BLE001
        pass
    socket(mesh, "Frame", (0.0, 0.0, 0.0), frame)
    for sname, at in sorted(rec.get("sockets_m", {}).items()):
        socket(mesh, sname, at, frame)
    check_size(mesh, rec, frame)
    if not plain:
        mi, colour = T.tool_material(rec["images"], src, parent)
        T.wear(mesh, rec["images"], mi, colour)
    eal.save_loaded_asset(mesh)
    log("%s: %d LODs, sockets %s, %d triangles%s" % (
        name, sme.get_lod_count(mesh), ", ".join(["Frame"] + sorted(rec.get("sockets_m", {}))),
        rec["triangles"][0] if isinstance(rec.get("triangles"), list) else rec.get("triangles", 0),
        " (plain: the game gives its material)" if plain else ""))


def main(argv):
    index = json.load(open(os.path.join(DATA, "fittings.json")))["pieces"]
    ids = [a for a in argv if a in index] or list(index)
    unknown = [a for a in argv if a not in index and not a.startswith("-")]
    if unknown:
        warn("not in fittings.json: %s" % ", ".join(unknown))
    # The glTF axes measured on this pipeline's own probe (Data/Fittings/axis_probe.glb).
    T.DATA = DATA
    frame = T.measure_frame()
    T.master()
    parent = unreal.load_asset(T.MASTER)
    T.DEST, T.TEX = DEST, DEST + "/Textures"
    done, failed = [], []
    for pid in ids:
        try:
            import_piece(pid, index[pid], frame, parent)
            done.append(pid)
        except Exception as e:  # noqa: BLE001
            unreal.log_error("[DeadIron] fittings: %s: %s" % (pid, e))
            failed.append(pid)
    for d in (TEMP, T.TEMP):
        if eal.does_directory_exist(d):
            eal.delete_directory(d)
    eal.save_directory(DEST, only_if_is_dirty=True, recursive=True)
    if failed:
        unreal.log_error("[DeadIron] fittings FAILED: not imported: %s" % ", ".join(failed))
    else:
        unreal.log("[DeadIron] fittings PASS: %d pieces (%s)" % (len(done), ", ".join(done)))


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except Exception as e:
        unreal.log_error("[DeadIron] fittings FAILED: %s" % e)
        raise

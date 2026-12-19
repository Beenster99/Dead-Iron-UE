"""Our own larch, shaped in the Procedural Vegetation Editor (PVE) from its free Norway spruce graph.

No free scan of a larch exists (Docs/Foliage.md), so this copies Epic's Norway spruce graph
(PVE_Norway_Spruce_01, a Megaplants preset) into the git-ignored scan folder and grows it as a larch: fewer
branches to a whorl and longer, more open limbs whose tips turn up, sparser shoots hanging from them, and
needles on our own material (ue_foliage.larch_master: blue-grey-green in summer, gold in autumn, dropped in
winter). Then it presses the editor's own Export for each of the graph's four trees, A to D: PVE's export is
the editor's command and nothing else (its graph's Export node does nothing when the graph runs on its own).

So it runs in the full editor, not -unattended (that cancels the export's dialog), on copy A's machine:

    UnrealEditor.exe DeadIron.uproject -ExecCmds="py Tools/map/ue_pve_larch.py" -LiveCoding=0

It quits the editor when done (DI_PVE_STAY=1 to keep it open). Then the foliage build
(Tools/map/ue_foliage.py) finds Tree_DI_Larch_A..D by scanned.json's "larch" words and copies them to Nanite
static meshes like the other scans. Needs the ProceduralVegetationEditor plugin and DeadIron's editor module
(UDIPlantTools: PVE's settings aren't open to Python).

Everything it makes is in /Game/Megaplant_Library/_DIStatic/Larch (Epic's assets made over: never in git),
remade from nothing on each run.
"""
import os
import re
import sys
import time

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ue_foliage as F  # noqa: E402

T = unreal.DIPlantTools
eal = unreal.EditorAssetLibrary
SPRUCE = "/Game/Megaplant_Library/Tree_Norway_Spruce/Tree_Norway_Spruce_01/PVE_Norway_Spruce_01"
DIR = F.LARCH_COPIES
PVE = DIR + "/PVE_DI_Larch"
INSTANCES = DIR + "/Instances"   # (scanned_skeletons never takes anything in an Instances folder for a plant)
NAME = "Tree_DI_Larch_"
SEC_COMPUTE = 75.0               # for PVE to grow the selected tree before its Export
SEC_EXPORT = 400.0


def L(msg):
    unreal.log("[DeadIron] larch: " + msg)


# The larch's growth, by the spruce's own values: (path, how). A number replaces; ("x", k) multiplies.
SHAPE = (
    ("GrowerParams.Phyllotaxy.Min", 1),                          # 1 to 3 branches a whorl, not 2 to 5
    ("GrowerParams.Phyllotaxy.Max", 3),
    ("GrowerParams.TrunkGrowth.BranchTargetLength", ("x", 1.3)),  # longer limbs: a wider, more open crown
    ("GrowerParams.BranchPhototropism.Apical", ("x", 2.5)),      # the limbs' tips turn up
    ("GrowerParams.Foliage.Density", 2),                         # sparser shoots
    ("GrowerParams.GravityParams.FoliageWeight", ("x", 2.0)),    # hanging from the limbs
)


def clear():
    """Our larch's old copies: its folder and its static copies in the scan folder."""
    if eal.does_directory_exist(DIR):
        eal.delete_directory(DIR)
    for a in eal.list_assets(F.SCAN_COPIES, False):
        a = a.split(".")[0]
        if "larch" in a.split("/")[-1].lower() and eal.does_asset_exist(a):
            eal.delete_asset(a)


def needle_slot(mi):
    """Whether a slot's material is the scan's needles (not its bark or its cones)."""
    return mi is not None and "foliage" in mi.get_name().lower()


def larch_mesh(path):
    """Our copy of one of the spruce's shoots, its needles on the larch's material."""
    name = path.split(".")[-1]
    dest = INSTANCES + "/" + name.replace("Norway_Spruce", "DI_Larch")
    mesh = eal.duplicate_asset(path.split(".")[0], dest)
    if mesh is None:
        raise RuntimeError("couldn't copy " + path)
    for i, slot in enumerate(mesh.get_editor_property("static_materials")):
        mi = slot.get_editor_property("material_interface")
        if needle_slot(mi):
            mesh.set_material(i, F.larch_needles(mi))
    eal.save_loaded_asset(mesh)
    return dest + "." + dest.split("/")[-1]


def shape(settings, path, how):
    was = T.get_property_text(settings, path)
    if isinstance(how, tuple):
        v = float(was) * how[1]
        new = ("%d" % round(v)) if "." not in was else ("%.6f" % v)
    else:
        new = str(how)
    if not T.set_property_text(settings, path, new):
        raise RuntimeError("couldn't set %s (was %s)" % (path, was))
    return was, new


def make_graph():
    """PVE_DI_Larch: the spruce's graph grown as a larch, its exports named Tree_DI_Larch_A..D. The export nodes'
    names, A to D."""
    t0 = time.time()
    clear()
    pv = eal.duplicate_asset(SPRUCE, PVE)
    if pv is None:
        raise RuntimeError("couldn't copy %s: is Epic's Norway spruce (Megaplants) in the project?" % SPRUCE)
    graph = T.vegetation_graph(pv)
    settings, names = T.graph_node_settings(graph)
    copies, exports, growers, swapped = {}, [], 0, 0
    for s, n in zip(settings, names):
        kind = s.get_class().get_name()
        if kind == "PVFoliagePaletteSettings":
            # (Its shoots are FoliageInfos[i].Mesh: its FoliageMeshes list is an old one PVE no longer reads.)
            for i in range(256):
                txt = T.get_property_text(s, "FoliageInfos[%d].Mesh" % i)
                if not txt:
                    break
                m = re.search(r"(/Game/[^'\"]+)", txt)
                if not m:
                    continue   # (an empty entry, or a mask)
                p = m.group(1)
                if p not in copies:
                    copies[p] = larch_mesh(p)
                if not T.set_property_text(s, "FoliageInfos[%d].Mesh" % i, txt.replace(p, copies[p])):
                    raise RuntimeError("couldn't set %s's shoot %d" % (n, i))
                swapped += 1
        elif kind == "PVExportSettings":
            was = T.get_property_text(s, "ExportSettings.MeshName")
            mesh = NAME + was.rsplit("_", 1)[-1]
            T.set_property_text(s, "ExportSettings.MeshName", mesh)
            T.set_property_text(s, "ExportSettings.ContentBrowserFolder.Path", DIR)
            exports.append((mesh, n))
        elif kind == "PVGrowerSettings":
            growers += 1
            L("%s: %s" % (n, ", ".join("%s %s->%s" % ((p.split(".")[-1],) + shape(s, p, h)) for p, h in SHAPE)))
    eal.save_loaded_asset(pv)
    exports.sort()
    L("graph made in %.0f s: %d growers, %d shoots copied (%d palette entries), exports %s" % (
        time.time() - t0, growers, len(copies), swapped, ", ".join(m for m, _ in exports)))
    if not swapped:
        raise RuntimeError("no palette shoots found to swap for the larch's: PVE's palettes have changed")
    return pv, exports


# (A copy without the scans gets them first, as the foliage build would: Tools/release/install_scans.ps1.)
F.scanned_spec()
st = {"step": "make", "t": time.time(), "busy": False, "done": []}


def tick(dt):
    """PVE's editor needs Slate ticking between steps (growing the tree, its export dialog): one step a tick."""
    if st["busy"]:
        return   # (the export's dialog ticks Slate inside the call below: this comes back in)
    now = time.time()
    try:
        if st["step"] == "make":
            st["busy"] = True   # (saving and compiling tick Slate too)
            st["pv"], st["exports"] = make_graph()
            st["busy"] = False
            unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([st["pv"]])
            st["i"], st["step"], st["t"] = 0, "select", now + 20.0
        elif st["step"] == "select" and now > st["t"]:
            mesh, node = st["exports"][st["i"]]
            if not T.select_graph_node(st["pv"], node):
                raise RuntimeError("couldn't select %s in PVE" % node)
            st["step"], st["t"] = "export", now + SEC_COMPUTE
        elif st["step"] == "export" and now > st["t"]:
            mesh, node = st["exports"][st["i"]]
            st["busy"] = True
            t0 = time.time()
            T.answer_dialogs(["Export"], SEC_EXPORT)
            T.run_asset_editor_command(st["pv"], "PVPCGEditor", "Export")
            T.answer_dialogs([], 0.0)
            ok = eal.does_asset_exist(DIR + "/" + mesh)
            L("%s %s in %.0f s" % (mesh, "exported" if ok else "NOT exported", time.time() - t0))
            if ok:
                st["done"].append(mesh)
            st["busy"] = False
            st["i"] += 1
            st["step"], st["t"] = ("select", now + 5.0) if st["i"] < len(st["exports"]) else ("end", now + 5.0)
        elif st["step"] == "end" and now > st["t"]:
            st["step"] = "quit"   # (saving ticks Slate: never twice)
            T.close_asset_editors(st["pv"])
            unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
            L("%s %d of %d trees: %s" % ("PASS" if len(st["done"]) == len(st["exports"]) else "FAIL",
                                         len(st["done"]), len(st["exports"]), ", ".join(st["done"])))
            finish()
    except Exception as e:  # noqa: BLE001
        st["busy"] = False
        L("FAIL: %s" % e)
        finish()


def finish():
    st["step"] = "quit"
    unreal.unregister_slate_post_tick_callback(st["handle"])
    if os.environ.get("DI_PVE_STAY") != "1":
        unreal.SystemLibrary.quit_editor()


st["handle"] = unreal.register_slate_post_tick_callback(tick)
L("armed")

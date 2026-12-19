"""Our own gorse, broom, juniper and bramble, grown in the Procedural Vegetation Editor (PVE) from Epic's free graphs.

No free scan of any of the four exists (Docs/Foliage.md), so this copies a Megaplants graph per shrub into the git-ignored
scan folder and grows it as that shrub: the desert greasewood (a dense twiggy bush) as gorse, broom and juniper, the beach
rose (thorny canes, leaflets on a stalk) as bramble. SHRUBS below says how: which of the graph's plants, how much its
branches bend up or down (PVE's own Gravity node, put in before each plant's Scale), its size, its twigs' size and angle,
and whose twigs they are (juniper wears the Utah juniper's sprays). The leaves are on our own material
(ue_foliage.shrub_leaves: each shrub's green, yellow flowers on gorse and broom in their season). Then it presses the
editor's own Export for each plant, as Tools/map/ue_pve_larch.py does, and for the same reasons runs in the full editor:

    UnrealEditor.exe DeadIron.uproject -ExecCmds="py <repo>/Tools/map/ue_pve_shrubs.py" -LiveCoding=0

It quits the editor when done (DI_PVE_STAY=1 to keep it open; DI_SHRUBS=gorse,broom to make only those). Then the foliage
build (Tools/map/ue_foliage.py) finds Shrub_DI_<Kind>_A.. by scanned.json's words and copies them to Nanite static meshes.

Everything it makes is in /Game/Megaplant_Library/_DIStatic/Shrubs (Epic's assets made over: never in git), each shrub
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
LIB = "/Game/Megaplant_Library/"
GREASEWOOD = LIB + "Shrub_Greasewood/Shrub_Greasewood_01/PVE_Greasewood_01"
ROSE = LIB + "Shrub_Beach_Rose/Shrub_Beach_Rose_01/PVE_Beach_Rose_01"
JUNIPER_SPRAYS = [LIB + "Tree_Utah_Juniper/Instances/Branch_Utah_Juniper_0%d" % i for i in (1, 2)]
DIR = F.SHRUB_COPIES
GRAVITY = "/Script/ProceduralVegetation.PVGravitySettings"
HORMONE = "HormoneBasedSettings."
SEC_COMPUTE = 45.0
SEC_EXPORT = 400.0

# graph; plants: which of its A to D; bend: (strength 0 to 10, up +1 or down -1, how much of its angle a branch keeps);
# size: times the plant's Scale; twig: times the twigs' BaseScale; angle: degrees the twigs stand off their branch (None:
# the graph's own); sprays: meshes in place of the graph's live twigs; space: the least spacing between twigs (a juniper
# spray is 40 cm of dense leaf: as close as the greasewood's twigs, 0.004, one plant's export ran past ten minutes, and the
# biggest broom, 3,643 twigs, took the foliage build another ten).
SHRUBS = {
    "gorse": {"graph": GREASEWOOD, "plants": "ABCD", "bend": (1.2, 1, 0.5), "size": 0.85, "twig": 1.0, "angle": 40, "space": 0.009},
    "broom": {"graph": GREASEWOOD, "plants": "ABC", "bend": (5.0, 1, 0.1), "size": 0.95, "twig": 1.35, "angle": 14, "space": 0.011},
    "juniper": {"graph": GREASEWOOD, "plants": "ABCD", "bend": (2.6, 1, 0.3), "size": 0.8, "twig": 0.7, "angle": 30,
                "sprays": JUNIPER_SPRAYS, "space": 0.05},
    "bramble": {"graph": ROSE, "plants": "ABCD", "bend": (3.2, -1, 0.15), "size": 0.75, "twig": 0.5, "angle": None},
}


def L(msg):
    unreal.log("[DeadIron] shrubs: " + msg)


def clear(kind):
    """The shrub's old copies: its folder, and the foliage build's static copies of it."""
    if eal.does_directory_exist(folder(kind)):
        eal.delete_directory(folder(kind))
    for root in (F.SCAN_COPIES, F.PLANT_COPIES):
        for a in eal.list_assets(root, False):
            a = a.split(".")[0]
            if ("_di_%s_" % kind) in a.split("/")[-1].lower() and eal.does_asset_exist(a):
                eal.delete_asset(a)


def folder(kind):
    return "%s/%s" % (DIR, kind.capitalize())


def twig_mesh(path, kind):
    """Our copy of one of the graph's twigs, its leaves on the shrub's material. (In an Instances folder: the foliage
    build never takes anything there for a plant.)"""
    # (Named for the shrub too: the foliage build keeps one static copy per twig name, and broom wore gorse's.)
    dest = "%s/Instances/%s_DI_%s" % (folder(kind), path.split("/")[-1].split(".")[0], kind.capitalize())
    mesh = eal.duplicate_asset(path.split(".")[0], dest)
    if mesh is None:
        raise RuntimeError("couldn't copy " + path)
    for i, slot in enumerate(mesh.get_editor_property("static_materials")):
        mi = slot.get_editor_property("material_interface")
        if mi is not None and "foliage" in mi.get_name().lower():
            mesh.set_material(i, F.shrub_leaves(mi, kind))
    eal.save_loaded_asset(mesh)
    return dest + "." + dest.split("/")[-1]


def setp(s, path, value):
    if not T.set_property_text(s, path, str(value)):
        raise RuntimeError("couldn't set %s to %s" % (path, value))


def times(s, path, k):
    was = float(T.get_property_text(s, path))
    setp(s, path, "%.6f" % (was * k))
    return was


def feeds(node):
    """The nodes that feed this one: [(node, its output pin's name, our input pin's name)]."""
    out = []
    for pin in node.get_editor_property("input_pins"):
        for e in pin.get_editor_property("edges"):
            # (An edge runs from its InputPin, the giving node's output, to its OutputPin.)
            src = e.get_editor_property("input_pin")
            if src is not None:
                out.append((src.get_editor_property("node"), label(src), label(pin)))
    return out


def label(pin):
    return str(pin.get_editor_property("properties").get_editor_property("label"))


def upstream(node):
    """Every node above this one."""
    seen, todo = [], [node]
    while todo:
        for n, _, _ in feeds(todo.pop()):
            if n not in seen:
                seen.append(n)
                todo.append(n)
    return seen


def make_graph(kind):
    """The shrub's own graph, with its exports: (the asset, [(mesh name, export node's name)])."""
    t0, how = time.time(), SHRUBS[kind]
    clear(kind)
    pv = eal.duplicate_asset(how["graph"], "%s/PVE_DI_%s" % (folder(kind), kind.capitalize()))
    if pv is None:
        raise RuntimeError("couldn't copy %s: is the shrub (Megaplants) in the project?" % how["graph"])
    graph = T.vegetation_graph(pv)
    settings, names = T.graph_node_settings(graph)
    copies, exports, swapped, used = {}, [], 0, []
    for s, n in zip(settings, names):
        if s.get_class().get_name() != "PVExportSettings":
            continue
        letter = T.get_property_text(s, "ExportSettings.MeshName").rsplit("_", 1)[-1]
        if letter not in how["plants"]:
            continue
        mesh = "Shrub_DI_%s_%s" % (kind.capitalize(), letter)
        setp(s, "ExportSettings.MeshName", mesh)
        setp(s, "ExportSettings.ContentBrowserFolder.Path", folder(kind))
        exports.append((mesh, n))
        used += [x for x in upstream(s.get_outer()) if x not in used]
    bends = 0
    for s, n in zip(settings, names):
        if s.get_outer() not in used:
            continue
        cls = s.get_class().get_name()
        if cls == "PVFoliagePaletteSettings":
            live = 0
            for i in range(256):
                txt = T.get_property_text(s, "FoliageInfos[%d].Mesh" % i)
                if not txt:
                    break
                m = re.search(r"(/Game/[^'\"]+)", txt)
                if not m:
                    continue
                p = new = m.group(1)
                if "dead" not in p.lower():
                    if how.get("sprays"):
                        new = how["sprays"][live % len(how["sprays"])]
                    elif "_flower_" in p.lower():   # (the rose's pink flowers: its plain branch instead)
                        new = re.sub(r"_Flower_0(\d)", lambda q: "_0%d" % (1 + int(q.group(1)) % 2), p.split(".")[0])
                    live += 1
                new = new.split(".")[0]
                if new not in copies:
                    copies[new] = twig_mesh(new, kind)
                setp(s, "FoliageInfos[%d].Mesh" % i, txt.replace(p, copies[new]))
                swapped += 1
        elif cls == "PVFoliageDistributorSettings":
            times(s, HORMONE + "ScaleSettings.BaseScale", how["twig"])
            times(s, "ParametricSettings.ScaleSettings.BaseScale", how["twig"])
            if how.get("space"):
                at = HORMONE + "DistributionSettings.InstanceSpacing"
                setp(s, at, "%.6f" % max(how["space"], float(T.get_property_text(s, at))))
            if how["angle"] is not None:
                setp(s, HORMONE + "AngleSettings.OverrideAxilAngle", "True")
                setp(s, HORMONE + "AngleSettings.AxilAngle", "%.1f" % how["angle"])
                setp(s, HORMONE + "AngleSettings.AxilAngleRampUpperValue", "%.1f" % how["angle"])
        elif cls == "PVScaleSettings":
            times(s, "Scale", how["size"])
            for src, out, into in feeds(s.get_outer())[:1]:
                made = graph.add_node_of_type(unreal.load_class(None, GRAVITY))
                node, gs = made if isinstance(made, tuple) else (made, made.get_editor_property("settings_interface"))
                power, up, keep = how["bend"]
                setp(gs, "GravitySettings.Mode", "Gravity")
                setp(gs, "GravitySettings.Gravity", power)
                for axis, v in (("X", 0), ("Y", 0), ("Z", up)):
                    setp(gs, "GravitySettings.Direction." + axis, v)
                setp(gs, "GravitySettings.AngleCorrection", keep)
                graph.remove_edge(src, out, s.get_outer(), into)
                graph.add_edge(src, out, node, "In")
                graph.add_edge(node, "Out", s.get_outer(), into)
                bends += 1
    eal.save_loaded_asset(pv)
    exports.sort()
    L("%s: graph made in %.0f s: %d twigs copied (%d palette entries), %d plants bent, exports %s" % (
        kind, time.time() - t0, len(copies), swapped, bends, ", ".join(m for m, _ in exports)))
    if not swapped or not exports or not bends:
        raise RuntimeError("%s: no twigs, exports or scales found to change: Epic's graph has changed" % kind)
    return pv, exports


F.scanned_spec()   # (a copy without the scans gets them first, as the foliage build would)
WANT = [k for k in os.environ.get("DI_SHRUBS", ",".join(SHRUBS)).split(",") if k in SHRUBS]
st = {"step": "make", "t": time.time(), "busy": False, "done": [], "all": 0, "kinds": list(WANT)}


def tick(dt):
    """PVE's editor needs Slate ticking between steps (growing the plant, its export dialog): one step a tick."""
    if st["busy"]:
        return   # (the export's dialog ticks Slate inside the call below: this comes back in)
    now = time.time()
    try:
        if st["step"] == "make":
            st["busy"] = True
            st["pv"], st["exports"] = make_graph(st["kinds"].pop(0))
            st["all"] += len(st["exports"])
            unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([st["pv"]])
            st["i"], st["step"], st["t"] = 0, "select", time.time() + 20.0
            st["busy"] = False   # (only now: opening the editor ticks Slate too)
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
            path = "%s/%s" % (st["pv"].get_path_name().rsplit("/", 1)[0], mesh)
            ok = eal.does_asset_exist(path)
            e = unreal.load_asset(path).get_bounds().box_extent if ok else None
            L("%s %s in %.0f s%s" % (mesh, "exported" if ok else "NOT exported", time.time() - t0,
                                     ": %.0f x %.0f x %.0f cm" % (2 * e.x, 2 * e.y, 2 * e.z) if ok else ""))
            if ok:
                st["done"].append(mesh)
            st["busy"] = False
            st["i"] += 1
            st["step"], st["t"] = ("select", now + 5.0) if st["i"] < len(st["exports"]) else ("next", now + 5.0)
        elif st["step"] == "next" and now > st["t"]:
            st["busy"] = True   # (saving ticks Slate)
            T.close_asset_editors(st["pv"])
            unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
            st["busy"] = False
            if st["kinds"]:
                st["step"] = "make"
                return
            L("%s %d of %d plants: %s" % ("PASS" if len(st["done"]) == st["all"] else "FAIL",
                                          len(st["done"]), st["all"], ", ".join(st["done"])))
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
L("armed: " + ", ".join(WANT))

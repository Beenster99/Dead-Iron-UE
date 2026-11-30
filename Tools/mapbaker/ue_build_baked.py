"""The one level every baked map is drawn in: /Game/Maps/Baked (map baker M1, Docs/Map.md "Drawing a
baked map"). Run in the editor on the PC after the estate's builders (it borrows the estate's ground
layers, water and stone, and its virtual texture):

    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\mapbaker\\ue_build_baked.py"

The level holds no ground of its own: ADIBakedGround builds the chosen map's ground, bridges and water
from its pack while the game loads it (Source/DeadIron/MapBaker). Here it gets what can't be made at run
time: the materials, and the actors that read the pack (ADIEstate, ADIBakedGround, the trees and the
ground plants), the sky, a ground virtual texture volume, and the player starts and truck bay.

The starts, the truck bay and the title's camera are placed round the estate's yard (features.json start
and sites.yard) and tagged DIYardRig; at load ADIBakedGround carries them to the map's own yard
(Sim/Map/YardRig, Docs/MapBaker.md). Logs "[DeadIron] baked level: PASS" or "FAILED: ...".
"""
import json
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "map"))
os.environ["DI_ESTATE_LIBRARY"] = "1"
import ue_build_estate as E  # noqa: E402  (its makers; no estate built)

MAP = "/Game/Maps/Baked"
DEST = "/Game/MapBaker"
REACH = 12000.0   # m round the yard the ground virtual texture covers (a baked field is at most 10 km)
problems = []


def log(msg):
    unreal.log("[DeadIron] baked level: " + msg)


def problem(msg):
    problems.append(msg)
    unreal.log_warning("[DeadIron] baked level: " + msg)


def new_level():
    """A plain (not World Partition) level: nothing in it streams; the ground is built by ADIBakedGround."""
    if E.eal.does_asset_exist(MAP):
        unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
        unreal.SystemLibrary.collect_garbage()
        E.eal.delete_asset(MAP)
    if not E.levels.new_level(MAP):
        raise RuntimeError("couldn't make " + MAP)


def places_frame(b):
    """The importer's frame for the environment set's models (as the estate's sites find it), on the baked
    ground, which stands a made map's places up with it (places.json: Tools/mapbaker/make_places.py)."""
    pid = "context.farm.tin_shed"
    props = json.load(open(os.path.join(E.project(), "Data", "Env", "FredDibnah", "env_props.json")))["props"]
    p = props[pid]
    path = "/Game/Env/FredDibnah/%s/%s" % (p["category"], p["asset"])
    if not E.eal.does_asset_exist(path):
        problem("no %s (Tools/env/ue_import_env.py first): a made map's places won't stand up" % path)
        return
    yaw, mirror, scale = E.find_frame(unreal.load_asset(path), os.path.join(E.project(), p["file"]))
    b.set_editor_property("places_yaw", float(yaw))
    b.set_editor_property("places_mirror", float(mirror))
    b.set_editor_property("places_scale", float(scale))
    log("places' frame: yaw %d, mirror %d, scale %g" % (yaw, mirror, scale))


def build():
    data = os.path.join(E.project(), "Data", "Maps", "Estate")
    feats = json.load(open(os.path.join(data, "features.json")))
    tex, spec = E.import_textures()
    mpc, mpc_names = E.weather_mpc()
    rvt, kind = E.ground_rvt()
    # (The estate's MF_GroundSurface, stone and water are reused as they are: the estate's level refers to them.)
    ground = E.ground_material(tex, spec, rvt, kind, None, mpc, mpc_names, weights="params", name="M_BakedGround")
    E.must_compile(ground)

    def have(name):
        p = E.MAT_DIR + "/" + name
        return unreal.load_asset(p) if E.eal.does_asset_exist(p) else None
    stone = have("M_EstateStone") or E.stone_material(tex)
    burn, sea = have("MI_Burn"), have("MI_Sea")
    if burn is None or sea is None:
        waters = E.water_material(mpc, mpc_names)
        burn, sea = waters["MI_Burn"], waters["MI_Sea"]

    new_level()
    est = unreal.load_class(None, "/Script/DeadIron.DIEstate")
    baked = unreal.load_class(None, "/Script/DeadIron.DIBakedGround")
    if est is None or baked is None:
        problem("no ADIEstate or ADIBakedGround class: compile the C++ first")
    else:
        E.spawn(est, (0, 0, 0), label="Estate", folder="Map")
        b = E.spawn(baked, (0, 0, 0), label="Baked ground", folder="Map")
        b.set_editor_property("ground_material", ground)
        b.set_editor_property("stone_material", stone)
        b.set_editor_property("burn_material", burn)
        b.set_editor_property("sea_material", sea)
        if rvt is not None:
            b.set_editor_property("ground_rvt", rvt)
        places_frame(b)
    # The ground's virtual texture over everything a baked field can cover round the yard.
    if rvt is not None:
        yard = feats["sites"]["yard"]
        lo, hi = -20000.0, 150000.0
        vol = E.spawn(unreal.RuntimeVirtualTextureVolume, ((yard["x"] - REACH) * 100.0, (yard["z"] - REACH) * 100.0, lo),
                      label="Ground virtual texture", folder="Map")
        vol.set_actor_scale3d(unreal.Vector(2 * REACH * 100.0, 2 * REACH * 100.0, hi - lo))
        vol.get_component_by_class(unreal.RuntimeVirtualTextureComponent).set_editor_property("virtual_texture", rvt)
    E.sky(mpc is not None)
    E.starts(feats)
    # The starts, the bay and the title's camera are placed round the estate's yard; ADIBakedGround carries
    # everything tagged DIYardRig to the map's own yard at load (Sim/Map/YardRig), so they must be movable.
    rig = 0
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if str(a.get_folder_path()) == "Starts":
            a.set_editor_property("tags", list(a.get_editor_property("tags")) + [unreal.Name("DIYardRig")])
            root = a.get_editor_property("root_component")
            if root is not None:
                root.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
            rig += 1
    if rig < 10:
        problem("only %d yard rig actors (8 starts, the bay, the title camera)" % rig)
    # The trees and ground plants: the same actors as the estate's, reading the current map's pack.
    try:
        import ue_foliage
        ue_foliage.place(None, rvt=rvt, rvt_kind=kind)
    except Exception as e:  # noqa: BLE001
        problem("no trees or plants placed (%s)" % e)
    if not E.levels.save_current_level():
        problem("couldn't save " + MAP)
    if problems:
        unreal.log_error("[DeadIron] baked level: FAILED: " + "; ".join(problems))
    else:
        log("PASS: %s built" % MAP)


build()

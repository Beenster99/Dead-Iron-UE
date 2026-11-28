"""The estate's sites in the level (Data/Maps/Estate/sites.json, made by Tools/map/make_sites.py): the
yard's shed spot (skipped: Tools/shed builds it), the quarry, the shieling's ruin, the fords' gravel.

Called by Tools/map/ue_build_estate.py once its level is made (not run on its own). The models must be
imported first (Tools/env/ue_import_env.py: /Game/Env/FredDibnah/<category>/SM_<id>,
/Game/Env/TorqueShed/Ford/SM_GravelWash_<n>_Stone); a missing one is skipped with a warning.

  static  walls, buildings, rock faces, gravel: static mesh actors, streamed with their World Partition cell
  dynamic loose things (drums, bales, troughs, stones): Chaos bodies simulated from the start, with the
          mass env_props.json gives them (SetMassOverrideInKg), replicated from the host
  heavy   parked tractors and big stones: the same, but asleep until something hits them

The sim's frame is turned into Unreal's with the importer's frame (yaw, mirror, scale) that the level
builder found from the terrain: the same importer brought the environment models in.
"""
import json
import os

import unreal

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
eal = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("[DeadIron] " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001
        warn("couldn't set %s: %s" % (prop, e))
        return False


def asset_path(it):
    if it["set"] == "FredDibnah":
        return "/Game/Env/FredDibnah/%s/%s" % (it["category"], it["asset"])
    return "/Game/Env/%s/%s" % (it["set"], it["id"])


def find_mesh(path):
    """The mesh named like `path` anywhere under its folder (UE 5.8's Interchange may file it in a subfolder)."""
    folder, name = path.rsplit("/", 1)
    if not eal.does_directory_exist(folder):
        return None
    for p in eal.list_assets(folder, recursive=True):
        if p.split("/")[-1].split(".")[0] == name:
            a = unreal.load_asset(p)
            if isinstance(a, unreal.StaticMesh):
                return a
    return None


def place(feats, frame, mats=None):
    path = os.path.join(os.path.abspath(unreal.Paths.project_dir()), "Data", "Maps", "Estate", "sites.json")
    if not os.path.exists(path):
        warn("no sites.json (python Tools/map/make_sites.py): the sites are bare")
        return
    items = json.load(open(path))["items"]
    yaw0, mirror, scale = frame
    meshes, missing, n = {}, set(), {}
    for it in items:
        if it.get("set") == "Shed":
            continue   # (the shed's spot: Tools/shed/ue_shed.py builds the shed there)
        p = asset_path(it)
        if p not in meshes:
            meshes[p] = unreal.load_asset(p) if eal.does_asset_exist(p) else find_mesh(p)
        mesh = meshes[p]
        if mesh is None:
            missing.add(p)
            continue
        loc = unreal.Vector(it["x"] * 100.0, it["z"] * 100.0, it["y"] * 100.0)
        a = actors.spawn_actor_from_object(mesh, loc, unreal.Rotator(0.0, 0.0, float(yaw0 + it["yaw"])))
        a.set_actor_scale3d(unreal.Vector(scale, scale * mirror, scale))
        a.set_actor_label("%s %s" % (it["site"], it["id"]))
        a.set_folder_path("Sites/" + it["site"])
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        if it["physics"] in ("dynamic", "heavy"):
            c.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
            c.set_simulate_physics(True)
            try:
                c.set_mass_override_in_kg(unreal.Name("None"), float(it["mass_kg"]), True)
            except Exception as e:  # noqa: BLE001
                warn("no mass on %s: %s" % (it["id"], e))
            bi = c.get_editor_property("body_instance")
            try_set(bi, "start_awake", it["physics"] != "heavy")
            c.set_editor_property("body_instance", bi)
            try_set(a, "replicates", True)
            try_set(a, "static_mesh_replicate_movement", True)
            try_set(a, "replicate_movement", True)
        else:
            c.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
            if it["site"] == "ford":
                c.set_collision_profile_name("NoCollision")
                c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                try_set(c, "can_ever_affect_navigation", False)
        n[it["site"]] = n.get(it["site"], 0) + 1
    log("sites: " + ", ".join("%s %d" % kv for kv in sorted(n.items())))
    if missing:
        warn("%d models not imported (Tools/env/ue_import_env.py), e.g. %s" % (len(missing), sorted(missing)[0]))

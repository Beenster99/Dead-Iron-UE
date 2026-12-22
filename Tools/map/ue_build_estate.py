"""Build the estate level, /Game/Maps/Estate, in the Unreal editor (Docs/Map.md, "Building the level").

Before it, once on the PC (Python 3 with numpy and Pillow; not the editor's Python):
    python Tools/map/fetch_far.py          # the far hills' heights (Copernicus, 11 MB)
    python Tools/map/fetch_textures.py     # the ground's scanned textures (ambientCG, CC0)
    python Tools/map/make_terrain.py       # build/map/terrain: tiles, far hills, bridges, water (about a minute)
and the editor builders it uses, if they are there: Tools/ue_build_ground.py (the ruts' MF_GroundRuts and
MF_GroundPatchHole) and the weather's Tools/ue_build_weather.py (/Game/Weather/MPC_Weather).

Then:
    UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript=Tools/map/ue_build_estate.py -unattended
and the far view (World Partition's HLODs, the same Nanite tiles drawn without collision beyond the
streaming range):
    UnrealEditor-Cmd.exe DeadIron.uproject /Game/Maps/Estate -run=WorldPartitionBuilderCommandlet -Builder=WorldPartitionHLODsBuilder -AllowCommandletRendering -unattended
It then runs Tools/ue_build_ground.py again itself, so its rut patch uses this map's MF_GroundSurface under the ruts.

Safe to run again. Meshes already imported are kept while their glb is unchanged (a changed one, such as a tile
with the shed's pit cut out, is imported afresh; DI_ESTATE_REIMPORT=1 imports them all afresh);
materials and the level are made afresh. Nothing it makes is tracked in Git (/Content is ignored).

What it makes:
  /Game/Map/Terrain/T_<i>_<j>   the field's 400 tiles (500 m, every 2 m point): Nanite, with a full-detail
                                fallback so the collision is the ground itself; tagged DIEstateGround
  /Game/Map/Far, Bridges, Water  the far hills (Nanite, no collision), the bridges, the water's surfaces
  /Game/Map/RVT_EstateGround    a runtime virtual texture of the ground's look over the field: the eight
                                scanned layers are blended into it once per page, not every frame
  /Game/Map/MF_GroundSurface    the ground's look (BaseColor, Roughness) at any world point, worked out
                                as M_EstateGround works it (ground_look): the rut patch's material draws
                                it under its ruts, so the patch and the base ground match at its rim
  /Game/Map/M_EstateGround      the terrain: the layers into the virtual texture; on screen the virtual
                                texture, wet with the weather (MPC_Weather Wetness), through the ruts'
                                MF_GroundRuts (a "RutTex" texture parameter, Painted 1; ADIEstate hands
                                its instance to UGroundMemorySubsystem::AddGroundMaterial), with
                                MF_GroundPatchHole's drop where the rut patch lies
  /Game/Map/M_EstateWater       single layer water: the burns (MI_Burn: raised by MPC_Weather FloodRise)
                                and the sea and lochs (MI_Sea)
  /Game/Maps/Estate             World Partition: the tiles stream with the players; the far hills, the
                                water, the estate actor (ADIEstate), the weather (ADIWeather), sun, sky,
                                clouds and fog always there; eight player starts at the yard

Frames: the sim's metres (x east, y up, z south) are Unreal's (100 x, 100 z, 100 y) cm. The importer's
own turn of the glb frame is worked out from one tile's bounds (find_frame), as torque-shed-ue does.

Z-fighting: the terrain is one surface; the water lies across its banks, never in their plane
(make_terrain.py check_water); bridge decks stand 2 cm proud of the ramps; the far hills sink 0.5 m
under the field's edge.
"""
import hashlib
import json
import math
import os
import struct
import sys

import unreal

MAP = "/Game/Maps/Estate"
DEST = "/Game/Map"
TEX_DEST = DEST + "/Textures"
MAT_DIR = DEST
WEATHER_MPC = "/Game/Weather/MPC_Weather"
GROUND_RUTS = "/Game/Ground/MF_GroundRuts"
GROUND_HOLE = "/Game/Ground/MF_GroundPatchHole"
BLACK = "/Engine/EngineResources/Black.Black"
TERRAIN_TAG = "DIEstateGround"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def log(msg):
    unreal.log("[DeadIron] " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] " + msg)


def try_set(obj, prop, value):
    """Set an editor property if this engine version has it; log (don't fail) when it doesn't."""
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001 - an engine version without it
        warn("couldn't set %s: %s" % (prop, e))
        return False


def enum(path):
    v = unreal
    try:
        for part in path.split("."):
            v = getattr(v, part)
        return v
    except AttributeError:
        return None


def project():
    return os.path.abspath(unreal.Paths.project_dir())


def terrain_dir():
    return os.path.join(project(), "build", "map", "terrain")


def must_compile(m):
    """Raise unless material `m` compiled: one that doesn't has no pixel shader, and the game draws Unreal's
    grey checker in its place (0.5.1's estate ground, the person 2026-11-30)."""
    try:
        n = mel.get_statistics(m).get_editor_property("num_pixel_shader_instructions")
    except Exception as e:
        warn("couldn't read %s's statistics (%s)" % (m.get_name(), e))
        return m
    log("%s: %d pixel shader instructions" % (m.get_name(), n))
    if n <= 0:
        raise RuntimeError("%s doesn't compile (no pixel shader; open it in the editor for the error): the game "
                           "would draw the grey checker in its place" % m.get_name())
    return m


def fresh(name, folder, cls, factory):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return asset_tools.create_asset(name, folder, cls, factory)


# ---- Meshes --------------------------------------------------------------------------------------

def glb_bounds(path):
    with open(path, "rb") as f:
        head = f.read(20)
        js = json.loads(f.read(struct.unpack("<I", head[12:16])[0]))
    acc = js["accessors"][js["meshes"][0]["primitives"][0]["attributes"]["POSITION"]]
    return acc["min"], acc["max"]


SETUP_REV = "/setup2"   # bump when setup_mesh changes what a mesh is built with


SETUP_REV = "/setup2"   # bump when setup_mesh changes what a mesh is built with


def import_glbs(entries, dest, want_slot=None, setup=None):
    """{name: StaticMesh} for terrain.json entries, importing those not yet in `dest` (or, given want_slot,
    those whose mesh has no material slot of that name: an older build of the file). setup(mesh) runs on each
    new import in its batch, before its note is written: a stopped run never leaves a mesh imported but not set up."""
    folder = terrain_dir()
    again = os.environ.get("DI_ESTATE_REIMPORT", "") == "1"
    meshes, tasks = {}, []
    # (UE 5.8's Interchange may put each mesh under its file's own StaticMeshes folder: look for it by name.)
    have = {}
    if not again and eal.does_directory_exist(dest):
        for p in eal.list_assets(dest, recursive=True):
            nm = p.split("/")[-1].split(".")[0]
            have.setdefault(nm, []).append(p)

    def fits(a):
        return isinstance(a, unreal.StaticMesh) and (not want_slot or any(
            want_slot in str(sm.get_editor_property("material_slot_name")) for sm in a.get_editor_property("static_materials")))
    # A mesh is kept only while its glb is the one it was imported from: make_terrain.py changes tiles (the
    # shed's pit cut out of its tiles, #198), and 0.5.1 kept the old, uncut ones. Each import's file hash is
    # noted in Saved/DeadIron/estate_imports.json; a mesh with no note is imported afresh once.
    record_path = os.path.join(project(), "Saved", "DeadIron", "estate_imports.json")
    try:
        with open(record_path) as f:
            record = json.load(f)
    except (OSError, ValueError):
        record = {}
    # (The note carries SETUP_REV: a change to setup_mesh, or a run stopped between import and set-up before
    # 9 Dec, imports afresh.)
    sums = {e["name"]: file_sum(os.path.join(folder, e["file"])) + SETUP_REV for e in entries}
    stale = 0
    # (Paths only until the end, each mesh loaded once all are in: 9 Dec, the old meshes loaded to be checked
    # and then imported over, each import task holding its new mesh, grew the editor 78 MB a tile to 38 GB.)
    paths = {}
    for e in entries:
        key = dest + "/" + e["name"]
        if have.get(e["name"]) and record.get(key) != sums[e["name"]]:
            stale += 1
        elif have.get(e["name"]):
            found = next((p for p in have[e["name"]] if fits(unreal.load_asset(p))), None)
            if found is not None:
                paths[e["name"]] = found
                continue
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", os.path.join(folder, e["file"]))
        t.set_editor_property("destination_path", dest)
        t.set_editor_property("destination_name", e["name"])
        t.set_editor_property("automated", True)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", True)
        tasks.append((e["name"], t))
    if stale:
        log("%d meshes in %s changed since they were imported (or have no note of it): importing them afresh" % (stale, dest))

    def settle(batch):
        for name, t in batch:
            got = None
            for p in t.get_editor_property("imported_object_paths") or []:
                a = unreal.load_asset(p)
                if isinstance(a, unreal.StaticMesh):
                    got = a
                    break
            if got is None:
                for p in eal.list_assets(dest, recursive=True):
                    if p.split("/")[-1].split(".")[0] != name:
                        continue
                    a = unreal.load_asset(p)
                    if isinstance(a, unreal.StaticMesh) and fits(a):
                        got = a
                        break
            if got is None:
                warn("no static mesh imported from %s" % name)
                continue
            if setup:
                setup(got)
            paths[name] = got.get_path_name()
            record[dest + "/" + name] = sums[name]
        os.makedirs(os.path.dirname(record_path), exist_ok=True)
        with open(record_path, "w") as f:
            json.dump(record, f, indent=0, sort_keys=True)

    if tasks:
        log("importing %d meshes into %s..." % (len(tasks), dest))
        # In small batches, each one's import noted as it lands (a stopped run picks up where it stopped), its
        # tasks let go and the editor's garbage collected after each. (9 Dec: 298 changed tiles in batches of 20
        # with no collect grew to 44 GB on Si-Beast, and the note was only written at the very end.)
        B_ = int(os.environ.get("DI_ESTATE_IMPORT_BATCH", "5"))
        for k in range(0, len(tasks), B_):
            batch = tasks[k:k + B_]
            asset_tools.import_asset_tasks([t for _, t in batch])
            settle(batch)
            tasks[k:k + B_] = [(n, None) for n, _ in batch]
            del batch
            unreal.SystemLibrary.collect_garbage()
            log("  %d of %d" % (min(k + B_, len(tasks)), len(tasks)))
    unreal.SystemLibrary.collect_garbage()
    for name, p in paths.items():
        meshes[name] = unreal.load_asset(p)
    return meshes, set(n for n, _ in tasks)


def bay_at():
    """Where the truck stands in the shed (cm, the shed's frame): over the pit, its nose clear of the steps
    (Data/Shed/layout.json, the estate shed's pit "bay_at"; Tools/shed/bays.py checks it)."""
    with open(os.path.join(project(), "Data", "Shed", "layout.json")) as f:
        pit = json.load(f)["sheds"]["estate"].get("pit") or {}
    x, y = pit.get("bay_at") or (500.0, 1300.0)
    return float(x), float(y)


def file_sum(path):
    """The file's SHA-1, or "" when it isn't there."""
    h = hashlib.sha1()
    try:
        with open(path, "rb") as f:
            for block in iter(lambda: f.read(1 << 20), b""):
                h.update(block)
    except OSError:
        return ""
    return h.hexdigest()


def check_weights(tiles):
    """The ground's layer weights ride in the tiles' vertex colours and UV channels 1 and 2: say if they're lost."""
    sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for name in sorted(tiles)[:1]:
        m = tiles[name]
        try:
            vc = sme.has_vertex_colors(m)
            uvs = sme.get_num_uv_channels(m, 0)
        except Exception as e:  # noqa: BLE001
            warn("ground weights not checked on %s: %s" % (name, e))
            return
        log("ground weights: %s has vertex colours %s, %d UV channels" % (name, vc, uvs))
        if not vc or uvs < 3:
            warn("the tiles lost their layer weights on import (vertex colours %s, %d of 3 UV channels): "
                 "the ground draws one layer" % (vc, uvs))


def set_nanite(mesh, on, full_fallback=False):
    """Nanite on or off. With full_fallback the fallback mesh (what collision and the HLOD's far copy are
    built from) keeps every triangle: the ground the characters stand on is the survey itself."""
    try:
        ns = mesh.get_editor_property("nanite_settings")
        ns.set_editor_property("enabled", on)
        if on:
            try_set(ns, "keep_percent_triangles", 1.0)
            # (5.8 has shape_preservation, an enum, where 5.4 had the bool preserve_area.)
            shape = getattr(unreal, "NaniteShapePreservation", None)
            if not (shape and try_set(ns, "shape_preservation", shape.NONE)):
                try_set(ns, "preserve_area", False)
            try_set(ns, "position_precision", -3)    # 1/8 cm: the rut patch meets the tiles exactly
            if full_fallback:
                tgt = enum("NaniteFallbackTarget.PERCENT_TRIANGLES")
                if tgt is not None:
                    try_set(ns, "fallback_target", tgt)
                try_set(ns, "fallback_percent_triangles", 1.0)
                try_set(ns, "fallback_relative_error", 0.0)
        try:
            unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, ns, True)
        except Exception:  # noqa: BLE001
            mesh.set_editor_property("nanite_settings", ns)
    except Exception as e:  # noqa: BLE001
        warn("couldn't set Nanite on %s: %s" % (mesh.get_name(), e))


def ensure_estate_fallback(mesh):
    ns = mesh.get_editor_property("nanite_settings")
    target = unreal.NaniteFallbackTarget.PERCENT_TRIANGLES
    def complete(n):
        return (n.get_editor_property("fallback_target") == target
                and n.get_editor_property("fallback_percent_triangles") == 1.0
                and n.get_editor_property("fallback_relative_error") == 0.0)
    if not complete(ns):
        ns.set_editor_property("fallback_target", target)
        ns.set_editor_property("fallback_percent_triangles", 1.0)
        ns.set_editor_property("fallback_relative_error", 0.0)
        mesh.set_editor_property("nanite_settings", ns)
        if not complete(mesh.get_editor_property("nanite_settings")) or not eal.save_loaded_asset(mesh, False):
            raise RuntimeError("Could not preserve the Estate ray tracing underlay")


def setup_mesh(mesh, nanite, collision, full_fallback=False):
    set_nanite(mesh, nanite, full_fallback)
    sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    try:
        s = sme.get_lod_build_settings(mesh, 0)
        s.set_editor_property("recompute_normals", False)
        s.set_editor_property("recompute_tangents", True)
        s.set_editor_property("generate_lightmap_u_vs", False)
        s.set_editor_property("use_full_precision_u_vs", True)
        sme.set_lod_build_settings(mesh, 0, s)
    except Exception as e:  # noqa: BLE001
        warn("build settings not changed for %s: %s" % (mesh.get_name(), e))
    body = mesh.get_editor_property("body_setup")
    if collision:
        if body:
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    else:
        try:
            sme.remove_collisions(mesh)
        except Exception:  # noqa: BLE001
            pass
        if body:
            try_set(body, "collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    eal.save_loaded_asset(mesh)


def transform_box(bmin, bmax, yaw_deg, mirror_y, scale):
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    pts = []
    for x in (bmin[0], bmax[0]):
        for y in (bmin[1], bmax[1]):
            for z in (bmin[2], bmax[2]):
                x1, y1, z1 = x * scale, y * scale * mirror_y, z * scale
                pts.append((x1 * c - y1 * s, x1 * s + y1 * c, z1))
    return [min(p[i] for p in pts) for i in range(3)], [max(p[i] for p in pts) for i in range(3)]


def find_frame(mesh, glb_path):
    """(yaw, mirror, scale) that turn the imported mesh into Unreal's (100 x, 100 z, 100 y) of the glb."""
    box = mesh.get_bounding_box()
    imin, imax = [box.min.x, box.min.y, box.min.z], [box.max.x, box.max.y, box.max.z]
    gmin, gmax = glb_bounds(glb_path)
    emin, emax = [gmin[0] * 100, gmin[2] * 100, gmin[1] * 100], [gmax[0] * 100, gmax[2] * 100, gmax[1] * 100]
    best = None
    for scale in (1.0, 100.0, 0.01):
        for yaw in (0, 90, 180, 270):
            for mirror in (1, -1):
                tmin, tmax = transform_box(imin, imax, yaw, mirror, scale)
                err = sum(abs(a - b) for a, b in zip(tmin + tmax, emin + emax))
                if best is None or err < best[0]:
                    best = (err, yaw, mirror, scale)
    err, yaw, mirror, scale = best
    log("importer frame: yaw %d, mirror y %d, scale %g (fit error %.1f cm)" % (yaw, mirror, scale, err))
    if err > 100:
        warn("the imported tile doesn't match its expected bounds; the level may be off")
    return yaw, mirror, scale


# ---- Textures --------------------------------------------------------------------------------------

def fetch_missing(spec, root):
    """Downloads the scans not yet in build/map/textures (Tools/map/fetch_textures.py), so a fresh PC doesn't
    build a ground of plain colours."""
    missing = sorted({r["id"] for r in spec.values() if not os.path.exists(os.path.join(root, r["id"], "color.jpg"))})
    if not missing:
        return
    log("textures: fetching %d scans from ambientCG: %s" % (len(missing), ", ".join(missing)))
    try:
        sys.path.insert(0, os.path.join(project(), "Tools", "map"))
        import fetch_textures
        for asset in missing:
            try:
                fetch_textures.fetch(asset, "2K", root)
            except Exception as e:  # noqa: BLE001
                warn("texture %s not fetched: %s" % (asset, e))
    except Exception as e:  # noqa: BLE001
        warn("textures not fetched (%s): run python Tools/map/fetch_textures.py" % e)


def import_weights(man):
    """(Weights_A, Weights_B, the field's corner and size in cm) from make_terrain.py's pictures, or None
    (an older terrain.json: the weights come from the tiles' vertex colours and UV channels)."""
    info = man.get("weights")
    if not info:
        warn("terrain.json has no weight pictures (make_terrain.py before PR 'estate ground weights'): "
             "the ground reads the tiles' vertex colours")
        return None
    out = []
    macro = man.get("macro")
    files = list(info["files"]) + ([macro["file"]] if macro else [])
    for f in files:
        name = "T_Estate" + os.path.splitext(f)[0]
        path = DEST + "/" + name
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", os.path.join(terrain_dir(), f))
        t.set_editor_property("destination_path", DEST)
        t.set_editor_property("destination_name", name)
        t.set_editor_property("automated", True)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", False)
        asset_tools.import_asset_tasks([t])
        tex = unreal.load_asset(path)
        if not isinstance(tex, unreal.Texture2D):
            warn("couldn't import the ground weights %s" % f)
            return None
        try_set(tex, "srgb", False)
        try_set(tex, "compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        try_set(tex, "address_x", unreal.TextureAddress.TA_CLAMP)
        try_set(tex, "address_y", unreal.TextureAddress.TA_CLAMP)
        try_set(tex, "lod_group", unreal.TextureGroup.TEXTUREGROUP_TERRAIN_WEIGHTMAP)
        # Never streamed: the ground samples these by world position, which the streamer can't size, so in the
        # game they sat at their 32 x 32 mip (about 300 m a texel over the 10 km field): every layer, the yard and
        # the heather smeared into broad bands (Si-Beast, 9 Dec). About 50 MB for the three with their mips.
        try_set(tex, "never_stream", True)
        eal.save_loaded_asset(tex)
        out.append(tex)
    log("ground weights: %s from the pictures (%d cm over the field)" % (", ".join(t.get_name() for t in out), info["size"]))
    info = dict(info)
    if macro:
        # (make_terrain.py macro_map: heather, bracken, wetness and swathes over the same field.)
        info["macro_tex"] = out[2]
    else:
        warn("terrain.json has no macro picture (make_terrain.py before 9 Dec): the hills keep one colour per layer")
    return out[0], out[1], info


def import_textures():
    """{role: {"color", "normal", "rough", "ao": Texture2D}} and the roles' spec (Tools/map/textures.json)."""
    spec = json.load(open(os.path.join(project(), "Tools", "map", "textures.json")))["roles"]
    root = os.path.join(project(), "build", "map", "textures")
    out = {}
    fetch_missing(spec, root)
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    for role, r in spec.items():
        if "ue_find" in r:
            # (A name or a list, best first: the first Megascans surface found wins over a fixed 'ue' block, which
            # stays the fallback, so a copy without the newer scans still draws the older one.)
            surfaces = [str(a.package_name) for a in ar.get_assets_by_path("/Game/Fab/Megascans/Surfaces", recursive=True)]
            for want in ([r["ue_find"]] if isinstance(r["ue_find"], str) else r["ue_find"]):
                found = {}
                for path in sorted(surfaces):
                    folder = path.split("/")[-2] if path.count("/") >= 2 else ""
                    if not folder.lower().startswith(want.lower() + "_"):
                        continue
                    # (Fab's newer surfaces, 18 Dec: T_<id>_4K_B, _N, _ORM (occlusion, roughness, metal) and _H.)
                    for key, suffix in (("color", "_BaseColor"), ("normal", "_Normal"), ("rough", "_Roughness"), ("ao", "_AO"),
                                        ("height", "_Displacement"), ("height", "_Height"),
                                        ("color", "_B"), ("normal", "_N"), ("orm", "_ORM"), ("height", "_H")):
                        if path.endswith(suffix) and key not in found:
                            found[key] = path
                if "color" in found:
                    r["ue"] = found
                    break
        if "ue" in r:
            maps = {}
            for k, v in r["ue"].items():
                if eal.does_asset_exist(v):
                    t = unreal.load_asset(v)
                    if isinstance(t, unreal.Texture):
                        maps[k] = t
            if "color" in maps:
                out[role] = maps
                log("%s: Megascans %s" % (role, r["ue"]["color"]))
                continue
        folder = os.path.join(root, r["id"])
        if not os.path.exists(os.path.join(folder, "color.jpg")):
            warn("texture %s for %s not downloaded (python Tools/map/fetch_textures.py)" % (r["id"], role))
            continue
        maps = {}
        dest = TEX_DEST + "/" + r["id"]
        for name in ("color", "normal", "rough", "ao", "height"):
            f = os.path.join(folder, name + ".jpg")
            if not os.path.exists(f):
                continue
            path = dest + "/T_%s_%s" % (r["id"], name)
            if not eal.does_asset_exist(path):
                t = unreal.AssetImportTask()
                t.set_editor_property("filename", f)
                t.set_editor_property("destination_path", dest)
                t.set_editor_property("destination_name", "T_%s_%s" % (r["id"], name))
                t.set_editor_property("automated", True)
                t.set_editor_property("replace_existing", True)
                t.set_editor_property("save", False)
                asset_tools.import_asset_tasks([t])
                tex = unreal.load_asset(path)
                if not tex:
                    warn("couldn't import " + f)
                    continue
                if name != "color":
                    tex.set_editor_property("srgb", False)
                if name == "normal":
                    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                    try_set(tex, "flip_green_channel", True)   # ambientCG's are OpenGL's (y up)
                eal.save_loaded_asset(tex)
            maps[name] = unreal.load_asset(path)
        if "color" in maps:
            out[role] = maps
    log("textures: " + ", ".join(sorted(out)))
    return out, spec


# ---- Material graphs ----------------------------------------------------------------------------------

class Graph:
    """Material graph building from Python, nodes laid out in columns (torque-shed-ue's, grown)."""

    def __init__(self, owner, function=False):
        self.m = owner
        self.f = function
        self.y = -2400

    def node(self, cls, x=-1400, **props):
        make = mel.create_material_expression_in_function if self.f else mel.create_material_expression
        e = make(self.m, cls, x, self.y)
        self.y += 130
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(self, a, b, pin="", out=""):
        if mel.connect_material_expressions(a, out, b, pin):
            return True
        if out == "" and mel.connect_material_expressions(a, "RGB", b, pin):
            return True
        warn("couldn't link %s.%s to %s.%s" % (a.get_name(), out, b.get_name(), pin))
        return False

    def const(self, v):
        if isinstance(v, (tuple, list)):
            return self.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(v[0], v[1], v[2], 1.0))
        return self.node(unreal.MaterialExpressionConstant, r=float(v))

    def op(self, cls, a, b=None, a_out="", b_out="", **props):
        e = self.node(cls, -700, **props)
        self.link(a, e, "A", a_out)
        if b is not None:
            self.link(b, e, "B", b_out)
        return e

    def mul(self, a, b, a_out="", b_out=""):
        return self.op(unreal.MaterialExpressionMultiply, a, b, a_out, b_out)

    def lerp(self, a, b, alpha, a_out="", b_out="", alpha_out=""):
        e = self.node(unreal.MaterialExpressionLinearInterpolate, -500)
        self.link(a, e, "A", a_out)
        self.link(b, e, "B", b_out)
        self.link(alpha, e, "Alpha", alpha_out)
        return e

    def world_xy(self):
        if not hasattr(self, "_wp"):
            wp = self.node(unreal.MaterialExpressionWorldPosition)
            self._wp = self.node(unreal.MaterialExpressionComponentMask, r=True, g=True, b=False, a=False)
            self.link(wp, self._wp)
        return self._wp

    def world_uv(self, metres):
        return self.op(unreal.MaterialExpressionDivide, self.world_xy(), const_b=metres * 100.0)

    def turned_uv(self, metres, degrees):
        """World UVs every `metres`, turned `degrees` about the vertical."""
        import math as _m
        c, sn = _m.cos(_m.radians(degrees)), _m.sin(_m.radians(degrees))
        e = self.custom("return float2(P.x * C - P.y * S, P.x * S + P.y * C);", ["P", "C", "S"],
                        unreal.CustomMaterialOutputType.CMOT_FLOAT2, "Turned world UV")
        self.link(self.world_uv(metres), e, "P")
        self.link(self.const(c), e, "C")
        self.link(self.const(sn), e, "S")
        return e

    def sample(self, tex, uv, kind):
        e = self.node(unreal.MaterialExpressionTextureSample, -1000, texture=tex, sampler_type=sampler_for(tex, kind),
                      sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        self.link(uv, e, "UVs")
        return e

    def hex_sample(self, tex, uv, kind, layer, weights):
        """(E1, 18 Dec) A scan sampled without its repeat showing: hex tiling (Mikkelsen 2022, "Practical
        Real-Time Hex-Tiling"). Each point blends three samples, one per corner of the hex cell round it, each
        turned and shifted at random, with weights sharpened so the blend keeps the scan's contrast. Gradients
        from the unturned UVs, so the mips don't jump at the cells' edges. kind "normal" turns each sample's
        slope back and rebuilds z. (From 30 m up the bog's Mossy Swamp Ground showed its 3.5 m tile as a grid:
        one pale stone and the dark hollows on every repeat; Si-Beast 18 Dec.)"""
        normal = kind == "normal"
        # (kind "ao": the occlusion alone, the R of a scan's AO or packed ORM, as a grey.)
        channel = ".rrr" if kind == "ao" else ".rgb"
        code = HEX_TILE % {"init": "float2 acc = 0;" if normal else "float3 acc = 0;",
                           "take": "{ float2 n = Tex.SampleGrad(TexSampler, u, mul(R, dx), mul(R, dy)).rg * 2.0 - 1.0; "
                                   "acc += mul(transpose(R), n) * wk; }" if normal else
                                   "{ acc += Tex.SampleGrad(TexSampler, u, mul(R, dx), mul(R, dy))%s * wk; }" % channel,
                           "out": "return float3(acc, sqrt(saturate(1.0 - dot(acc, acc))));" if normal else "return acc;"}
        bindings = []
        if weights is not None:
            from terrain_hex import guarded_hex
            code, bindings = guarded_hex(code, layer)
        e = self.custom(code, ["Tex", "UV"] + [pin for pin, _ in bindings], F3, "Hex-tiled " + kind)
        for pin, i in bindings:
            src, out = weights[i]
            if not self.link(src, e, pin, out):
                raise RuntimeError("Missing hex weight " + pin)
        to = self.node(unreal.MaterialExpressionTextureObject, -1100, texture=tex)
        try_set(to, "sampler_type", sampler_for(tex, kind))
        self.link(to, e, "Tex")
        self.link(uv, e, "UV")
        return e

    def mean(self, tex, kind):
        """The texture's average colour: its smallest mip (the GPU clamps the level asked to the last one)."""
        e = self.node(unreal.MaterialExpressionTextureSample, -1000, texture=tex, sampler_type=sampler_for(tex, kind),
                      sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS,
                      mip_value_mode=unreal.TextureMipValueMode.TMVM_MIP_LEVEL, const_mip_value=16)
        self.link(self.const2((0.5, 0.5)), e, "UVs")
        return e

    def const2(self, v):
        return self.node(unreal.MaterialExpressionConstant2Vector, r=float(v[0]), g=float(v[1]))

    def calibrated(self, col, mean, albedo, tint=None, col_out=""):
        """col held to the mean colour `albedo` (linear RGB): col / mean x albedo; without one, col x tint."""
        if albedo:
            e = self.custom("return (float3)Col / max((float3)Mean, 0.004) * Target;", ["Col", "Mean", "Target"], F3, "Held to its albedo")
            self.link(col, e, "Col", col_out)
            self.link(mean, e, "Mean")
            self.link(self.const(tuple(albedo)), e, "Target")
            return e
        if tint:
            return self.mul(col, self.const(tuple(tint)), a_out=col_out)
        return col

    def custom(self, code, inputs, out_type, desc=""):
        e = self.node(unreal.MaterialExpressionCustom, -600)
        e.set_editor_property("code", code)
        e.set_editor_property("description", desc)
        e.set_editor_property("output_type", out_type)
        ins = []
        for n in inputs:   # (UE 5.8's struct constructors take no keywords)
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            ins.append(ci)
        e.set_editor_property("inputs", ins)
        return e

    def scalar_param(self, name, v):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=float(v))

    def collection(self, mpc, name):
        return self.node(unreal.MaterialExpressionCollectionParameter, collection=mpc, parameter_name=name)


def sampler_for(tex, kind):
    """The sampler type a texture's compression asks for (UE refuses a material whose sampler doesn't match):
    a packed ORM is Masks, a height Alpha or Grayscale, a normal Normal, a colour Color or Linear Color."""
    S = unreal.MaterialSamplerType
    try:
        cs = tex.get_editor_property("compression_settings")
        srgb = bool(tex.get_editor_property("srgb"))
    except Exception:  # noqa: BLE001
        cs, srgb = None, kind == "color"
    T = unreal.TextureCompressionSettings
    table = {T.TC_NORMALMAP: S.SAMPLERTYPE_NORMAL, T.TC_MASKS: S.SAMPLERTYPE_MASKS, T.TC_ALPHA: S.SAMPLERTYPE_ALPHA,
             T.TC_GRAYSCALE: S.SAMPLERTYPE_GRAYSCALE if srgb else S.SAMPLERTYPE_LINEAR_GRAYSCALE}
    if cs in table:
        return table[cs]
    if kind == "normal":
        return S.SAMPLERTYPE_NORMAL
    return S.SAMPLERTYPE_COLOR if srgb else S.SAMPLERTYPE_LINEAR_COLOR


F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3

# (E1) Hex tiling (Graph.hex_sample): the hex cell round UV, its three corners' random turns and shifts, and
# their samples blended by sharpened barycentric weights. One cell is about one repeat of the scan.
HEX_TILE = """
float2 uv = UV;
float2 dx = ddx(uv), dy = ddy(uv);
float2 st = mul(float2x2(1.0, 0.0, -0.57735027, 1.15470054), uv * 3.4641016);
float2 b = floor(st);
float3 t = float3(frac(st), 0.0);
t.z = 1.0 - t.x - t.y;
float3 w;
float2 v1, v2, v3;
if (t.z > 0.0) { w = float3(t.z, t.y, t.x); v1 = b; v2 = b + float2(0, 1); v3 = b + float2(1, 0); }
else { w = float3(-t.z, 1.0 - t.y, 1.0 - t.x); v1 = b + float2(1, 1); v2 = b + float2(1, 0); v3 = b + float2(0, 1); }
w = w * w * w;
w /= max(w.x + w.y + w.z, 1e-5);
float2 vs[3] = {v1, v2, v3};
float ws[3] = {w.x, w.y, w.z};
%(init)s
[unroll] for (int k = 0; k < 3; ++k)
{
    float2 q = vs[k];
    float3 p3 = frac(float3(q.x, q.y, q.x) * float3(0.1031, 0.1030, 0.0973));   // (Hoskins' hash: no sin, so far
    p3 += dot(p3, p3.yzx + 33.33);                                                  // from the origin it stays random)
    float2 h = frac((p3.xx + p3.yz) * p3.zy);
    float a = h.x * 6.2831853;
    float c = cos(a), sn = sin(a);
    float2x2 R = float2x2(c, -sn, sn, c);
    float2 u = mul(R, uv) + h;
    float wk = ws[k];
    %(take)s
}
%(out)s
"""


# The eight layers' blend: each weight over the sum (the vertex weights are a 3 x 3 box of the classes, so
# they sum to 1 already; the division only guards their compression).
BLEND = """
float w[8] = {W0.x, W0.y, W0.z, W0.w, W1.x, W1.y, W2.x, W2.y};
float3 v[8] = {(float3)L0, (float3)L1, (float3)L2, (float3)L3, (float3)L4, (float3)L5, (float3)L6, (float3)L7};   // (roughness layers are scalars)
float3 s = 0; float t = 0;
[unroll] for (int k = 0; k < 8; ++k) { s += v[k] * w[k]; t += w[k]; }
// No weights at all (a mesh imported without its vertex colours or UVs): the first layer, grass, not black.
if (t < 1e-3) return (float3)L0;
return s / t;
"""


def weather_mpc():
    if eal.does_asset_exist(WEATHER_MPC):
        m = unreal.load_asset(WEATHER_MPC)
        names = [str(p.get_editor_property("parameter_name")) for p in m.get_editor_property("scalar_parameters")]
        log("weather: %s (%s)" % (WEATHER_MPC, ", ".join(names)))
        return m, names
    warn("no %s yet (the weather's Tools/ue_build_weather.py): the ground and water are built dry and still" % WEATHER_MPC)
    return None, []


def ground_layers(g, tex, spec, weights):
    """(colour, normal, roughness) nodes of the eight layers, in layer order (a plain colour where a role is missing).
    Each layer's colour is held to its 'albedo' in textures.json (Docs/Map.md "The ground's colours"): the
    scan over its own average (its smallest mip, a 1 x 1 picture of the whole scan) times the albedo, so the
    layer is the same brightness and hue whatever scan paints it. (0.9.0 drew the moor and the bog near black
    from a dark grass scan, and the forest floor as orange soil: a dark hillside with orange patches.)"""
    plain = {k: (0.12, 0.12, 0.08) for k in range(8)}
    for r in spec.values():
        if r.get("layer", -1) >= 0 and r.get("albedo"):
            plain[r["layer"]] = tuple(r["albedo"])
    out = {}
    for role, r in spec.items():
        k = r.get("layer", -1)
        if k < 0 or role not in tex:
            continue
        maps = tex[role]
        uv = g.world_uv(r["tile_m"])
        hexed = r.get("hex", False)
        col = g.hex_sample(maps["color"], uv, "color", k, weights) if hexed else g.sample(maps["color"], uv, "color")
        # (Fab's packed _ORM: occlusion in R, roughness in G.)
        if "orm" in maps:
            maps = dict(maps)
            maps.setdefault("ao", maps["orm"])
            maps.setdefault("rough", maps["orm"])
        # The repeat hidden from afar: larger samples of the same colour. (14 Dec) One sample at 5.3 x, on
        # the world's axes, drew its own repeat as faint parallel lines across a far treeless wood slope
        # (Si-Beast run3): now two, each turned (31 and -58 degrees) and at unrelated sizes (5.3 x, 13.7 x),
        # so neither repeat lines up with the other or with the map's grid.
        far_a = g.sample(maps["color"], g.turned_uv(r["tile_m"] * 5.3, 31.0), "color")
        far_b = g.sample(maps["color"], g.turned_uv(r["tile_m"] * 13.7, -58.0), "color")
        far = g.lerp(far_a, far_b, g.const(0.5))
        col = g.lerp(col, far, g.const(0.35))
        mean = g.mean(maps["color"], "color")
        if "ao" in maps and hexed:
            col = g.mul(col, g.hex_sample(maps["ao"], uv, "ao", k, weights))
            mean = g.mul(mean, g.mean(maps["ao"], "ao"), b_out="R")
        elif "ao" in maps:
            col = g.mul(col, g.sample(maps["ao"], uv, "ao"), b_out="R")
            mean = g.mul(mean, g.mean(maps["ao"], "ao"), b_out="R")
        col = g.calibrated(col, mean, r.get("albedo"), r.get("tint"))
        if "normal" in maps:
            nrm = g.hex_sample(maps["normal"], uv, "normal", k, weights) if hexed else g.sample(maps["normal"], uv, "normal")
        else:
            nrm = g.const((0.0, 0.0, 1.0))
        rough = g.sample(maps["rough"], uv, "rough") if "rough" in maps else g.const(0.85)
        rough_out = ("G" if maps.get("rough") is maps.get("orm") else "R") if "rough" in maps else ""
        if r.get("rough"):
            # A vegetated layer: the scan's roughness laid into its range (textures.json 'rough'), matt
            # whatever the scan (build 23's grass, a wet grass scan, shone and mirrored the tree line).
            lo, hi = r["rough"]
            e = g.custom("return Lo + (Hi - Lo) * saturate(S);", ["S", "Lo", "Hi"], F1, "Roughness into its range")
            g.link(rough, e, "S", rough_out)
            g.link(g.const(float(lo)), e, "Lo")
            g.link(g.const(float(hi)), e, "Hi")
            rough, rough_out = e, ""
        out[k] = (col, nrm, rough, rough_out)
    matt = {r["layer"]: 0.5 * (r["rough"][0] + r["rough"][1]) for r in spec.values() if r.get("layer", -1) >= 0 and r.get("rough")}
    layers = []
    for k in range(8):
        if k in out:
            layers.append(out[k])
        else:
            layers.append((g.const(plain[k]), g.const((0.0, 0.0, 1.0)), g.const(matt.get(k, 0.85)), ""))
    return layers


def blend(g, layers, which, w):
    e = g.custom(BLEND, ["W0", "W1", "W2"] + ["L%d" % k for k in range(8)], F3, "Layers: " + ("colour", "normal", "roughness")[which])
    for i, src in enumerate(w):
        g.link(src[0], e, "W%d" % i, src[1])
    for k, L in enumerate(layers):
        g.link(L[which], e, "L%d" % k, L[3] if which == 2 else "")
    return e


def ground_rvt():
    """RVT_EstateGround: base colour, normal and roughness, over the field (10 km)."""
    try:
        path = DEST + "/RVT_EstateGround"
        # (Reused when there: the level and the patch's materials refer to it, and UE 5.8 won't delete a
        # referenced asset to make it afresh.)
        rvt = unreal.load_asset(path) if eal.does_asset_exist(path) else \
            asset_tools.create_asset("RVT_EstateGround", DEST, unreal.RuntimeVirtualTexture, unreal.RuntimeVirtualTextureFactory())
        kind = enum("RuntimeVirtualTextureMaterialType.BASE_COLOR_NORMAL_ROUGHNESS") or \
            enum("RuntimeVirtualTextureMaterialType.BASE_COLOR_NORMAL_SPECULAR")
        try_set(rvt, "material_type", kind)
        try_set(rvt, "tile_count", 10)          # 2^10 tiles of 256 px over 10 km: about 4 cm a texel (the patch's base under its ruts)
        try_set(rvt, "tile_size", 2)
        try_set(rvt, "adaptive", True)
        try_set(rvt, "compress_textures", True)
        eal.save_loaded_asset(rvt)
        return rvt, kind
    except Exception as e:  # noqa: BLE001
        warn("no runtime virtual texture (%s): the terrain blends its layers every frame" % e)
        return None, None


def surface_function(tex, spec, weights, mpc, mpc_names):
    """/Game/Map/MF_GroundSurface: the ground's BaseColor and Roughness at the pixel's world point (no inputs),
    worked out as M_EstateGround works them (the layers by the weight pictures, and the weather's wetness),
    so the rut patch and the ground beside it match at the rim; plain earth without the weight pictures.
    (Until 0.3.0 it read RVT_EstateGround. In the packaged game that texture's pages came back unwritten,
    black and glossy, and the patch round a truck showed as black and mirror-like polygons.)"""
    # Rebuilt in place, never deleted: the rut patch's M_GroundPatch calls it, and a deleted function leaves
    # that call pointing at nothing ("Missing function input 'BaseColor'").
    path = DEST + "/MF_GroundSurface"
    mf = unreal.load_asset(path) if eal.does_asset_exist(path) else None
    if isinstance(mf, unreal.MaterialFunction):
        mel.delete_all_material_expressions_in_function(mf)
        # (What UE 5.8 leaves behind: see Tools/ue_build_ground.py fresh().)
        for e in list(mel.get_material_function_expressions(mf)):
            mel.delete_material_expression_in_function(mf, e)
    else:
        mf = fresh("MF_GroundSurface", DEST, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    mf.set_editor_property("description", "The estate ground's look at this world point, as M_EstateGround draws it (Docs/Map.md). The rut patch draws it under its ruts.")
    g = Graph(mf, True)
    if weights:
        look = ground_look(g, tex, spec, weights_by_position(g, weights), mpc, mpc_names)
        col, col_out, rough, rough_out = look[0], look[1], look[2], look[3]
    else:
        col, col_out, rough, rough_out = g.const((0.16, 0.14, 0.09)), "", g.const(0.9), ""
    o1 = g.node(unreal.MaterialExpressionFunctionOutput, 0, output_name="BaseColor", sort_priority=0)
    o2 = g.node(unreal.MaterialExpressionFunctionOutput, 0, output_name="Roughness", sort_priority=1)
    g.link(col, o1, "", col_out)
    g.link(rough, o2, "", rough_out)
    mel.update_material_function(mf)
    eal.save_loaded_asset(mf)
    return mf


def weights_by_position(g, weights):
    """The eight layers' weights from the two pictures over the field, by world position, as [(node, out)] x 3.
    weights: (Weights_A, Weights_B, info) from import_weights, or "params": the pictures and the field's corner
    and size as parameters WeightsA, WeightsB, FieldX0, FieldZ0, FieldSize, set at run time (a baked map)."""
    if weights == "params":
        # (A Linear Color sampler needs a linear default: UE 5.8 refuses the engine's sRGB black there.)
        lin_path = DEST + "/T_LinearBlack"
        black = unreal.load_asset(lin_path) if eal.does_asset_exist(lin_path) else eal.duplicate_asset(BLACK.split(".")[0], lin_path)
        if black:
            black.set_editor_property("srgb", False)
            eal.save_loaded_asset(black)
        else:
            black = unreal.load_asset(BLACK)
        wa, wb = black, black
        corner = g.node(unreal.MaterialExpressionAppendVector)
        g.link(g.scalar_param("FieldX0", 0.0), corner, "A")
        g.link(g.scalar_param("FieldZ0", 0.0), corner, "B")
        size = g.scalar_param("FieldSize", 1000000.0)
        uv = g.op(unreal.MaterialExpressionSubtract, g.world_xy(), corner)
        uv = g.op(unreal.MaterialExpressionDivide, uv, size)
    else:
        wa, wb, info = weights
        uv = g.op(unreal.MaterialExpressionSubtract, g.world_xy(),
                  g.node(unreal.MaterialExpressionConstant2Vector, r=float(info["x0"]), g=float(info["z0"])))
        uv = g.op(unreal.MaterialExpressionDivide, uv, const_b=float(info["size"]))
    names = iter(("WeightsA", "WeightsB"))

    def rgba(t):
        if weights == "params":
            s = g.node(unreal.MaterialExpressionTextureSampleParameter2D, -1000, texture=t, parameter_name=next(names),
                       sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR,
                       sampler_source=unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
        else:
            s = g.node(unreal.MaterialExpressionTextureSample, -1000, texture=t,
                       sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR,
                       sampler_source=unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
        g.link(uv, s, "UVs")
        four = g.node(unreal.MaterialExpressionAppendVector)
        g.link(s, four, "A")
        g.link(s, four, "B", "A")
        return four
    a4, b4 = rgba(wa), rgba(wb)
    if weights != "params" and info.get("macro_tex") is not None:
        # (The macro picture lies over the same field, so the same uv.)
        mac = g.node(unreal.MaterialExpressionTextureSample, -1000, texture=info["macro_tex"],
                     sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR,
                     sampler_source=unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
        g.link(uv, mac, "UVs")
        m4 = g.node(unreal.MaterialExpressionAppendVector)
        g.link(mac, m4, "A")
        g.link(mac, m4, "B", "A")
        g._macro = m4
    elif weights == "params":
        # A baked map's macro picture (Tools/mapbaker/bake.py writes Macro.png into the pack; ADIBakedGround sets
        # Macro and MacroOn 1 once it's read): until then, and for an older pack, an even ground (lightness 0.5).
        mac = g.node(unreal.MaterialExpressionTextureSampleParameter2D, -1000, texture=wa, parameter_name="Macro",
                     sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR,
                     sampler_source=unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
        g.link(uv, mac, "UVs")
        m4 = g.node(unreal.MaterialExpressionAppendVector)
        g.link(mac, m4, "A")
        g.link(mac, m4, "B", "A")
        neutral = g.node(unreal.MaterialExpressionConstant4Vector, constant=unreal.LinearColor(0.5, 0.0, 0.0, 0.0))
        g._macro = g.lerp(neutral, m4, g.scalar_param("MacroOn", 0.0))
    b_hi = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=True)
    g.link(b4, b_hi)
    return [(a4, ""), (b4, ""), (b_hi, "")]


def macro_tint(g, colour, w):
    """The macro picture laid on a ground colour (the plants take it too: ue_foliage.py ground_colour)."""
    macro = getattr(g, "_macro", None)
    if macro is None:
        return colour
    e = g.custom(MACRO, ["C", "M", "W0", "W1", "W2"] + list(MACRO_TINTS), F3, "Ground: macro (heather, bracken, wet, swathes)")
    g.link(colour, e, "C")
    g.link(macro, e, "M")
    for i, src in enumerate(w):
        g.link(src[0], e, "W%d" % i, src[1])
    for pin, v in MACRO_TINTS.items():
        g.link(g.const(v), e, pin)
    return e


def ground_look(g, tex, spec, w, mpc, mpc_names, guard_hex=False):
    """The ground's look from the weights w: (base, base_out, rough, rough_out, normal_ts, colour, rough1),
    base and rough with the weather's wetness laid on. Shared by M_EstateGround and MF_GroundSurface."""
    layers = ground_layers(g, tex, spec, w if guard_hex else None)
    colour = blend(g, layers, 0, w)
    colour = macro_tint(g, colour, w)
    normal_ts = blend(g, layers, 1, w)
    rough = blend(g, layers, 2, w)
    rough1 = g.node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    g.link(rough, rough1)
    base, base_out, r_, r_out = colour, "", rough1, ""
    # The weather's wetness (MPC_Weather Wetness), after the virtual texture so a shower needs no redraw.
    if mpc is not None and "Wetness" in mpc_names:
        wet = g.collection(mpc, "Wetness")
        bare = g.custom(BARE, ["W0", "W1", "W2"], F1, "Bare ground share")
        for i, src in enumerate(w):
            g.link(src[0], bare, "W%d" % i, src[1])
        # (0.3.0: every layer went glossy in the rain, and the grass looked like wet concrete. Build 8: wet
        # grass and moor read pale and silvery; a grassy bog in rain is darker and only a little sheened.)
        wet_bare = g.mul(wet, bare)
        dark = g.lerp(g.const(1.0), g.const(0.62), g.mul(wet, g.lerp(g.const(0.75), g.const(1.0), bare)))
        base = g.mul(base, dark, a_out=base_out); base_out = ""
        # Bare ground shines (down to 0.35); grass and moor keep their roughness, at most down to 0.8 (wet
        # grass darkens, it doesn't mirror: build 23's grass reflected the tree line).
        r_ = g.lerp(r_, g.op(unreal.MaterialExpressionMin, r_, g.const(0.35), a_out=r_out), wet_bare, a_out=r_out); r_out = ""
        sheen = g.mul(wet, g.lerp(g.const(1.0), g.const(0.0), bare))
        r_ = g.lerp(r_, g.op(unreal.MaterialExpressionMin, r_, g.const(0.8)), sheen)
    return base, base_out, r_, r_out, normal_ts, colour, rough1


# Bare layers (gravel, rock, tarmac, stones) shine when wet; grass, heather, the bog and the forest floor
# only darken a little. The weights' share of bare ground, 0..1.
BARE = """
float t = W0.x + W0.y + W0.z + W0.w + W1.x + W1.y + W2.x + W2.y;
return t > 1e-3 ? (W1.x + W1.y + W2.x + W2.y) / t : 0.0;
"""
# The macro picture (make_terrain.py macro_map) on the natural ground: the moor goes russet-brown where heather
# holds it, rust where dead bracken does, straw in the wet flats; the pasture greener in its wet hollows and
# yellower on dry knolls; every natural layer lighter or darker in big soft swathes. Ratios to each layer's
# own albedo, so the calibrated colours (textures.json) stay the middle of the range. (Until 9 Dec a hill was
# one flat tan from a few hundred metres off.)
MACRO = """
float t = max(W0.x + W0.y + W0.z + W0.w + W1.x + W1.y + W2.x + W2.y, 1e-3);
float grass = W0.x / t, moor = (W0.y + 0.6 * W0.z) / t, nat = (W0.x + W0.y + W0.z + W0.w + W1.y) / t;
float4 m = M;
float3 r = 1.0;
r = lerp(r, Heather, saturate(m.g));
r = lerp(r, Bracken, saturate(m.b) * (1.0 - 0.5 * saturate(m.g)));
r = lerp(r, Straw, 0.55 * saturate(m.a));
float3 c = (float3)C * lerp(1.0, r, moor);
float3 gr = lerp(1.0, Rush, saturate(m.a)) * lerp(1.0, Dry, saturate(m.g) * 0.5);
c *= lerp(1.0, gr, grass);
c *= lerp(1.0, 0.8 + 0.4 * saturate(m.r), nat);
return c;
"""
MACRO_TINTS = {"Heather": (0.68, 0.58, 0.68), "Bracken": (1.2, 0.7, 0.5), "Straw": (1.3, 1.28, 1.15),
               "Rush": (0.8, 0.95, 0.75), "Dry": (1.15, 1.05, 0.75)}


def _lay_snow(m, kind, displace=None):
    """The lying snow in this material too (Tools/weather/snow_surfaces.py, Docs/Weather.md "Lying snow")."""
    import os as _os
    import sys as _sys
    here = _os.path.join(_os.path.abspath(unreal.Paths.project_dir()), "Tools", "weather")
    if here not in _sys.path:
        _sys.path.insert(0, here)
    try:
        import snow_surfaces
        snow_surfaces.add_snow(m, kind, displace)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] no snow of its own in %s: %s" % (m.get_name(), e))


def ground_material(tex, spec, rvt, kind, surface, mpc, mpc_names, weights=None, far=False, name=None):
    """M_EstateGround (the tiles), or with far=True M_EstateFieldFar: the same look on the field's coarse copy
    (Far_Field_*), drawn everywhere (it lies wholly under the tiles: make_terrain.py field_under), without the
    virtual texture, ruts or hole. (Until 0.10.0 it was masked out within 600 m of the camera, so wherever a
    tile wasn't streamed in yet there was nothing under it: holes to the sky, trees standing on nothing. And it
    was allowed 2 m over the survey, so it poked through the tiles on steep ground beyond 600 m as smooth
    blotches of another shade.)
    weights: (Weights_A, Weights_B, info) from import_weights, None (the tiles' vertex weights), or "params":
    the pictures and the field's corner and size as parameters WeightsA, WeightsB, FieldX0, FieldZ0, FieldSize,
    set at run time (a baked map's ground, Tools/mapbaker/ue_build_baked.py, Source/DeadIron/MapBaker);
    name: the material's own name instead (M_BakedGround)."""
    m = fresh(name or ("M_EstateFieldFar" if far else "M_EstateGround"), MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    # Streamed Estate terrain can also be drawn as instanced static meshes.
    if not far:
        m.set_editor_property("used_with_instanced_static_meshes", True)
    try_set(m, "used_with_nanite", True)
    try_set(m, "used_with_static_lighting", False)
    if far:
        rvt = None
    g = Graph(m)
    if weights:
        # The weights from the two pictures over the field, by world position (0.2.0's ground drew no layers:
        # the tiles' vertex colours and UV channels didn't survive UE 5.8's import).
        w = weights_by_position(g, weights)
    else:
        vc = g.node(unreal.MaterialExpressionVertexColor)
        uv1 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
        uv2 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=2)
        # The vertex colour as one float4 (R grass, G moor, B peat, A forest floor).
        vc4 = g.node(unreal.MaterialExpressionAppendVector)
        g.link(vc, vc4, "A")   # (its first output, RGB: UE 5.8 no longer names it "RGB")
        g.link(vc, vc4, "B", "A")
        w = [(vc4, ""), (uv1, ""), (uv2, "")]
    base, base_out, r_, r_out, normal_ts, colour, rough1 = ground_look(g, tex, spec, w, mpc, mpc_names, guard_hex=name is None)
    if rvt is not None:
        # Into the virtual texture: colour, roughness, and the normal in world space (the tile's own normal
        # bent by the layers' detail). Nothing reads it now (MF_GroundSurface works the look itself since
        # 0.3.0); it is still written for anything that may want it.
        to_world = g.node(unreal.MaterialExpressionTransform, -400,
                          transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT,
                          transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        g.link(normal_ts, to_world)
        out = g.node(unreal.MaterialExpressionRuntimeVirtualTextureOutput, -200)
        g.link(colour, out, "BaseColor")
        g.link(rough1, out, "Roughness")
        g.link(to_world, out, "Normal")
        g.link(g.const(0.5), out, "Specular")
    # On screen: the layers blended here, every frame. (It drew what the virtual texture held until 0.1.0:
    # on Si-Beast under UE 5.8 the ground near the camera came out black, its pages not written or not
    # kept, so the picture no longer hangs on it.)
    nrm, nrm_out = normal_ts, ""
    if far:
        mel.connect_material_property(base, base_out, unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(r_, r_out, unreal.MaterialProperty.MP_ROUGHNESS)
        mel.recompile_material(m)
        eal.save_loaded_asset(m)
        return m
    # The ruts (Tools/ue_build_ground.py): MF_GroundRuts with the RutTex parameter that ADIEstate's instance
    # gets from UGroundMemorySubsystem::AddGroundMaterial; Painted 1 (the base ground's walls are painted).
    if eal.does_asset_exist(GROUND_RUTS):
        ruts = g.node(unreal.MaterialExpressionMaterialFunctionCall, -300, material_function=unreal.load_asset(GROUND_RUTS))
        rut_tex = g.node(unreal.MaterialExpressionTextureObjectParameter, -600, parameter_name="RutTex",
                         texture=unreal.load_asset(BLACK))
        try_set(rut_tex, "sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        g.link(base, ruts, "BaseColor", base_out)
        g.link(r_, ruts, "Roughness", r_out)
        g.link(rut_tex, ruts, "RutTex")
        # Deep mud (Docs/Ground.md): the ruts are really there now (Nanite displacement, Tools/weather/snow_surfaces.py
        # _displace adds their Depth), so their walls are lit as they stand (Painted 0) by their own normal, and
        # churned ground wears the scanned wet mud (the rut_mud role) and its relief.
        g.link(g.const(0.0), ruts, "Painted")
        mud = tex.get("rut_mud")
        if mud and "color" in mud:
            g.link(g.const(1.0), ruts, "MudOn")
            g.link(g.const(float(spec.get("rut_mud", {}).get("tile_m", 1.5))), ruts, "MudTile")
            g.link(g.node(unreal.MaterialExpressionTextureObject, -600, texture=mud["color"]), ruts, "MudColor")
            if "height" in mud:
                g.link(g.node(unreal.MaterialExpressionTextureObject, -600, texture=mud["height"]), ruts, "MudHeight")
        else:
            warn("no rut_mud texture (python Tools/map/fetch_textures.py): churned ground keeps the ground's own look")
        # The normal: the ruts' walls (world, to tangent), the scanned mud's where churned, the ground's own.
        rut_n = g.node(unreal.MaterialExpressionTransform, -500,
                       transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                       transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
        g.link(ruts, rut_n, "", "RutNormal")
        # (Whiteout blend: the ground's own slopes added to the walls'; none under standing water, which is flat.)
        blend = g.custom("float2 d = Detail.xy * (1.0 - saturate(Water));\nreturn normalize(float3(Walls.xy + d, Walls.z * lerp(Detail.z, 1.0, saturate(Water))));",
                         ["Walls", "Detail", "Water"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, "Ruts: normal")
        g.link(rut_n, blend, "Walls")
        g.link(normal_ts, blend, "Detail")
        g.link(ruts, blend, "Water", "Water")
        normal_ts = blend
        if mud and "normal" in mud:
            # Churned ground wears the scanned mud's relief, projected three ways by the ruts' slope and
            # whiteout-blended onto it in world space (a top-down projection streaked down the steep displaced
            # walls like thatch, 8 Dec, Si-Beast), then back to tangent space.
            tile = float(spec.get("rut_mud", {}).get("tile_m", 1.5)) * 100.0
            wp = g.node(unreal.MaterialExpressionWorldPosition)
            planes = []
            for r, gg, b_ in ((False, True, True), (True, False, True), (True, True, False)):
                mk = g.node(unreal.MaterialExpressionComponentMask, r=r, g=gg, b=b_, a=False)
                g.link(wp, mk)
                planes.append(g.sample(mud["normal"], g.op(unreal.MaterialExpressionDivide, mk, const_b=tile), "normal"))
            flat_w = g.node(unreal.MaterialExpressionTransform, -400,
                            transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT,
                            transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
            g.link(blend, flat_w)
            tri = g.custom("""
float3 n = normalize(N);
float3 bw = pow(abs(n), 4.0);
bw /= bw.x + bw.y + bw.z;
// (Each plane's uv is (y,z), (x,z), (x,y): its tangent's u and v are those world axes, its z the third.)
float3 tx = float3(X.x + n.y, X.y + n.z, abs(X.z) * n.x);
float3 ty = float3(Y.x + n.x, Y.y + n.z, abs(Y.z) * n.y);
float3 tz = float3(Z.x + n.x, Z.y + n.y, abs(Z.z) * n.z);
float3 w = normalize(tx.zxy * bw.x + ty.xzy * bw.y + tz.xyz * bw.z);
// (None under standing water: it is flat, with the rain's rings on it; the mud's relief over the water hid them, 19 Dec.)
return normalize(lerp(Flat, w, saturate(Churn) * (1.0 - saturate(Water))));
""", ["Flat", "N", "X", "Y", "Z", "Churn", "Water"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, "Ruts: mud normal (world)")
            g.link(flat_w, tri, "Flat")
            g.link(ruts, tri, "N", "RutNormal")
            g.link(planes[0], tri, "X")
            g.link(planes[1], tri, "Y")
            g.link(planes[2], tri, "Z")
            g.link(ruts, tri, "Churn", "Churn")
            g.link(ruts, tri, "Water", "Water")
            back = g.node(unreal.MaterialExpressionTransform, -300,
                          transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                          transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
            g.link(tri, back)
            normal_ts = back
        nrm, nrm_out = normal_ts, ""
        base, base_out, r_, r_out = ruts, "BaseColor", ruts, "Roughness"
    else:
        warn(GROUND_RUTS + " not made (Tools/ue_build_ground.py): no ruts drawn on the estate's ground")
    if eal.does_asset_exist(GROUND_HOLE):
        hole = g.node(unreal.MaterialExpressionMaterialFunctionCall, -300, material_function=unreal.load_asset(GROUND_HOLE))
        mel.connect_material_property(hole, "WorldPositionOffset", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    mel.connect_material_property(base, base_out, unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(r_, r_out, unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(nrm, nrm_out, unreal.MaterialProperty.MP_NORMAL)
    _lay_snow(m, 0, "nanite")
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def far_material(tex, spec):
    """M_EstateFar: the far hills, cheap: one grass scan at 40 m (its texture only: the colours are the field's
    own layers' albedos), heather on the tops, rock on the steeps, stones at the shore. (0.9.0's far hills were
    the dark grass scan times khaki: a near black ring round the field.)"""
    m = fresh("M_EstateFar", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "used_with_nanite", True)
    g = Graph(m)
    alb = {role: tuple(r["albedo"]) for role, r in spec.items() if r.get("albedo")}
    grass, moor = alb.get("far", alb.get("grass", (0.105, 0.14, 0.045))), alb.get("moor", (0.12, 0.105, 0.06))
    rock, shore = alb.get("rock", (0.17, 0.165, 0.15)), alb.get("stones", (0.11, 0.105, 0.09))
    if "far" in tex:
        # The scan's own variation about 1 (scan over its average): the hills' grain without its colour.
        sample = g.sample(tex["far"]["color"], g.world_uv(spec["far"]["tile_m"]), "color")
        grain = g.calibrated(sample, g.mean(tex["far"]["color"], "color"), (1.0, 1.0, 1.0))
    else:
        grain = g.const((1.0, 1.0, 1.0))
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    nz = g.node(unreal.MaterialExpressionVertexNormalWS)
    code = """
float h = WP.z / 100.0;                  // metres above OD
float steep = saturate((0.85 - N.z) * 4.0);
float heather = saturate((h - 120.0) / 120.0);
float shore = saturate((4.0 - h) / 3.0);
float3 g = clamp((float3)Grain, 0.4, 1.8);
float3 c = lerp(Grass, Moor, heather);
c = lerp(c, Rock, steep);
return lerp(c, Shore, shore) * g;
"""
    e = g.custom(code, ["WP", "N", "Grain", "Grass", "Moor", "Rock", "Shore"], F3, "Far hills")
    g.link(wp, e, "WP")
    g.link(nz, e, "N")
    g.link(grain, e, "Grain")
    for pin, v in (("Grass", grass), ("Moor", moor), ("Rock", rock), ("Shore", shore)):
        g.link(g.const(v), e, pin)
    mel.connect_material_property(e, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(g.const(0.92), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


# Three planar projections of a scan, weighted by the face's world normal: the bridges' walls take the scan
# square-on, not smeared down their sides (0.4.0's stone drew in vertical stripes). Z, the top, gets Top.
TRIPLANAR_W = """
float3 n = pow(abs(N), 4.0);
return n / (n.x + n.y + n.z + 1e-5);
"""
TRIPLANAR_MIX = """
return (float3)Side * (W.x + W.y) + (float3)Top * W.z;
"""


def triplanar(g, side, top, metres, kind, out=""):
    """The node mixing three world-planar samples: `side` (a texture) on the walls, `top` on the decks."""
    if not hasattr(g, "_tri_w"):
        g._tri_w = g.custom(TRIPLANAR_W, ["N"], F3, "Triplanar weights")
        g.link(g.node(unreal.MaterialExpressionVertexNormalWS), g._tri_w, "N")
        wp = g.node(unreal.MaterialExpressionWorldPosition)
        g._tri_uv = {}
        for name, mask in (("xz", (True, False, True)), ("yz", (False, True, True)), ("xy", (True, True, False))):
            m = g.node(unreal.MaterialExpressionComponentMask, r=mask[0], g=mask[1], b=mask[2], a=False)
            g.link(wp, m)
            g._tri_uv[name] = m
    scale = metres * 100.0
    sx = g.sample(side, g.op(unreal.MaterialExpressionDivide, g._tri_uv["yz"], const_b=scale), kind)
    sy = g.sample(side, g.op(unreal.MaterialExpressionDivide, g._tri_uv["xz"], const_b=scale), kind)
    sz = g.sample(top, g.op(unreal.MaterialExpressionDivide, g._tri_uv["xy"], const_b=scale), kind)
    walls = g.custom("return (float3)A * W.x + (float3)B * W.y;", ["A", "B", "W"], F3, "Walls")
    g.link(sx, walls, "A", out); g.link(sy, walls, "B", out); g.link(g._tri_w, walls, "W")
    mix = g.custom("return (float3)S + (float3)T * W.z;", ["S", "T", "W"], F3, "Walls and top")
    g.link(walls, mix, "S"); g.link(sz, mix, "T", out); g.link(g._tri_w, mix, "W")
    return mix


def stone_material(tex):
    """M_EstateStone: the bridges (the estate's, and a baked map's): old weathered concrete, the deck's scan on
    top and the walls' on the sides, each planar in world space."""
    m = fresh("M_EstateStone", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "used_with_nanite", True)
    try_set(m, "used_with_instanced_static_meshes", True)  # the far view's instanced HLODs (14 Dec)
    g = Graph(m)
    wall = tex.get("bridge_wall") or tex.get("rock")
    deck = tex.get("bridge_deck") or wall
    if wall:
        col = triplanar(g, wall["color"], deck["color"], 2.5, "color")
        mel.connect_material_property(g.mul(col, g.const((0.92, 0.9, 0.86))), "", unreal.MaterialProperty.MP_BASE_COLOR)
        if "rough" in wall and "rough" in deck:
            r = triplanar(g, wall["rough"], deck["rough"], 2.5, "rough")
            one = g.node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
            g.link(r, one)
            mel.connect_material_property(one, "", unreal.MaterialProperty.MP_ROUGHNESS)
        else:
            mel.connect_material_property(g.const(0.85), "", unreal.MaterialProperty.MP_ROUGHNESS)
    else:
        mel.connect_material_property(g.const((0.36, 0.34, 0.31)), "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(g.const(0.85), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def bridge_mud_material(tex, spec):
    """M_EstateBridgeMud: the mud along the bridges' feet (make_terrain's BridgeMud slot): dark, damp, planar."""
    m = fresh("M_EstateBridgeMud", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "used_with_nanite", True)
    try_set(m, "used_with_instanced_static_meshes", True)  # the far view's instanced HLODs (14 Dec)
    g = Graph(m)
    mud = tex.get("bridge_mud")
    if mud:
        tint = tuple(spec.get("bridge_mud", {}).get("tint", (1.0, 1.0, 1.0)))
        col = triplanar(g, mud["color"], mud["color"], spec["bridge_mud"]["tile_m"], "color")
        mel.connect_material_property(g.mul(col, g.const(tint)), "", unreal.MaterialProperty.MP_BASE_COLOR)
    else:
        mel.connect_material_property(g.const((0.11, 0.085, 0.06)), "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(g.const(0.55), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


# The water's surface: a few travelling waves (world space, cm), choppier with the wind; on the burns
# they run downstream (UV0.x is metres along the burn).
WAVES = """
float2 p = WP.xy / 100.0;
float2 wind = normalize(float2(WindX, WindY) + 1e-4);
float2 dirs[4] = {wind, float2(wind.y, -wind.x) * 0.7 + wind * 0.7, float2(-wind.y, wind.x) * 0.6 + wind * 0.8, float2(0.8, 0.6)};
float lens[4] = {4.0, 2.3, 1.3, 0.7};
float2 grad = 0;
[unroll] for (int k = 0; k < 4; ++k)
{
    float L = lens[k] * lerp(1.0, 0.25, Burn);
    float kk = 6.2831853 / L;
    float c = sqrt(9.81 / kk);
    float2 d = normalize(dirs[k]);
    float ph = Burn > 0.5 ? (UV.x - Time * 0.8) * kk + UV.y * kk * 0.3 * (k - 1.5) : dot(d, p) * kk - Time * c * kk;
    float a = 0.012 * L * (0.5 + 0.5 * Wind) * lerp(1.0, 0.6, Burn);
    float dd = a * kk * cos(ph);
    grad += (Burn > 0.5 ? float2(dd, dd * 0.3) : d * dd);
}
return normalize(float3(-grad.x, -grad.y, 1.0));
"""


def water_material(mpc, mpc_names):
    # The water thread's material (Tools/water/water_material.py, Docs/Water.md): ripples, flow, foam, rain.
    try:
        sys.path.insert(0, os.path.join(project(), "Tools", "water"))
        import water_material as wm
        # (This file's own names, handed over as they are: run by -ExecutePythonScript it is __main__, and
        # sys.modules["__main__"] is then the editor's, not this file, so it had none of them.)
        import types
        return wm.build(types.SimpleNamespace(**globals()), mpc, mpc_names)
    except Exception as e:  # noqa: BLE001
        import traceback
        warn("the water's own material failed (%s); building the plain one:\n%s" % (e, traceback.format_exc()))
    m = fresh("M_EstateWater", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    water = enum("MaterialShadingModel.MSM_SINGLE_LAYER_WATER")
    if water is not None:
        try_set(m, "shading_model", water)
    m.set_editor_property("tangent_space_normal", False)
    g = Graph(m)
    burn = g.scalar_param("Burn", 0.0)
    wind = g.collection(mpc, "Wind") if mpc is not None and "Wind" in mpc_names else g.const(1.0)
    wx = g.collection(mpc, "WindX") if mpc is not None and "WindX" in mpc_names else g.const(0.78)
    wy = g.collection(mpc, "WindY") if mpc is not None and "WindY" in mpc_names else g.const(-0.62)
    e = g.custom(WAVES, ["WP", "UV", "Time", "Wind", "WindX", "WindY", "Burn"], F3, "Waves")
    g.link(g.node(unreal.MaterialExpressionWorldPosition), e, "WP")
    g.link(g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0), e, "UV")
    g.link(g.node(unreal.MaterialExpressionTime), e, "Time")
    g.link(wind, e, "Wind")
    g.link(wx, e, "WindX")
    g.link(wy, e, "WindY")
    g.link(burn, e, "Burn")
    mel.connect_material_property(e, "", unreal.MaterialProperty.MP_NORMAL)
    # Peaty brown in the burns, the sea's grey-green; the single layer water's own scattering does the rest.
    colour = g.lerp(g.const((0.02, 0.05, 0.05)), g.const((0.06, 0.035, 0.015)), burn)
    mel.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(g.const(0.06), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(g.const(0.0), "", unreal.MaterialProperty.MP_METALLIC)
    # (Clear: Single Layer Water's Opacity is how much of the base colour covers the water; unwired it is 1.)
    mel.connect_material_property(g.const(0.0), "", unreal.MaterialProperty.MP_OPACITY)
    try:
        so = g.node(unreal.MaterialExpressionSingleLayerWaterMaterialOutput, 0)
        # (Per centimetre, as Single Layer Water takes them: the per-metre values times 0.01.)
        per_cm = g.const(0.01)
        g.link(g.mul(g.lerp(g.const((0.05, 0.09, 0.08)), g.const((0.06, 0.04, 0.02)), burn), per_cm), so, "ScatteringCoefficients")
        g.link(g.mul(g.lerp(g.const((0.35, 0.12, 0.07)), g.const((1.6, 2.2, 3.2)), burn), per_cm), so, "AbsorptionCoefficients")
    except Exception as e2:  # noqa: BLE001
        warn("single layer water output not set: %s" % e2)
    # A spate raises the burns (MPC_Weather FloodRise, metres).
    if mpc is not None and "FloodRise" in mpc_names:
        lift = g.mul(g.collection(mpc, "FloodRise"), g.mul(burn, g.const(100.0)))
        up = g.node(unreal.MaterialExpressionAppendVector)
        g.link(g.const(0.0), up, "A")
        xy0 = g.node(unreal.MaterialExpressionAppendVector)
        g.link(g.const(0.0), xy0, "A")
        g.link(lift, xy0, "B")
        g.link(xy0, up, "B")
        mel.connect_material_property(up, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    insts = {}
    for name, b in (("MI_Burn", 1.0), ("MI_Sea", 0.0)):
        mi = fresh(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", m)
        mel.set_material_instance_scalar_parameter_value(mi, "Burn", b)
        eal.save_loaded_asset(mi)
        insts[name] = mi
    return insts


# ---- The level -------------------------------------------------------------------------------------

def umap_file(map_path):
    return os.path.abspath(os.path.join(unreal.Paths.project_content_dir(), map_path[len("/Game/"):] + ".umap"))


def new_level():
    """A new World Partition level at MAP (made afresh). Returns whether it is partitioned."""
    if eal.does_asset_exist(MAP):
        unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
        unreal.SystemLibrary.collect_garbage()
        eal.delete_asset(MAP)
    try:
        if levels.new_level(MAP, True):
            log("new World Partition level " + MAP)
            return True
    except Exception as e:  # noqa: BLE001
        warn("no World Partition level (%s): every tile stays loaded" % e)
    if not levels.new_level(MAP):
        raise RuntimeError("couldn't make " + MAP)
    return False


def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0), label=None, folder=None):
    a = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(*rot))
    if label:
        a.set_actor_label(label)
    if folder:
        a.set_folder_path(folder)
    return a


# The tiles within this far of the yard (m, the nearest point of the tile) stay loaded, not streamed: the hills
# seen from the yard are always the tiles themselves. (The person, 2026-12-07, a screenshot from the yard: "the
# ground opposite the yard continues to look strange with a straight edge, like its a tile". With World
# Partition's default 256 m loading range only the yard's own tiles were loaded; the hillside opposite, about a
# kilometre off, was the tile next to a far copy drawn another way, a straight line between them.)
NEAR_YARD_M = 1600.0


def near_yard(feats):
    """entry -> whether a tile (its 'at' its corner, sim x and z in cm; 'size' m) is within NEAR_YARD_M of the yard."""
    yard = ((feats.get("sites") or {}).get("yard")) if feats else None
    if not yard:
        return lambda e: False

    def keep(e):
        size = float(e.get("size", 500.0))
        x0, z0 = e["at"][0] / 100.0, e["at"][1] / 100.0
        dx = max(x0 - yard["x"], 0.0, yard["x"] - (x0 + size))
        dz = max(z0 - yard["z"], 0.0, yard["z"] - (z0 + size))
        return math.hypot(dx, dz) <= NEAR_YARD_M
    return keep


def always_loaded(a):
    try_set(a, "is_spatially_loaded", False)


def hlod_layer():
    """The far field's HLOD layer: far away, the same Nanite tiles drawn as instances.
    (14 Dec) UE 5.8 only takes a layer the level's own partition settings list: ours
    (/Game/Map/HLOD_Instanced) was dropped on all 354 tiles and 11 bridges ("invalid HLOD layer"), so the
    far hills had no HLODs. Use the level's own instancing layer (made with the level, from the engine's
    template), its Merged parent cut off: instances of the same Nanite tiles, no merged bakes. Call it after
    new_level()."""
    own = MAP + "_HLODLayer_Instanced"
    try:
        if eal.does_asset_exist(own):
            layer = unreal.load_asset(own)
            for prop in ("parent_layer", "parent_hlod_layer"):
                try:
                    layer.set_editor_property(prop, None)
                    break
                except Exception:  # noqa: BLE001
                    continue
            eal.save_loaded_asset(layer)
            log("HLOD layer: the level's own %s (no merged parent)" % own)
            return layer
        warn("no %s with the level: falling back to our own HLOD layer, which UE 5.8 may reject" % own)
        factory = unreal.HLODLayerFactory() if hasattr(unreal, "HLODLayerFactory") else None
        layer = fresh("HLOD_Instanced", DEST, unreal.HLODLayer, factory)
        kind = enum("HLODLayerType.INSTANCING") or enum("WorldPartitionHLODLayerType.INSTANCING")
        if kind is not None:
            try_set(layer, "layer_type", kind)
        try_set(layer, "is_spatially_loaded", False)
        eal.save_loaded_asset(layer)
        return layer
    except Exception as e:  # noqa: BLE001
        warn("no HLOD layer (%s): beyond the streaming range the field is not drawn" % e)
        return None


def place_meshes(entries, meshes, frame, folder, material, tag=None, collision=True, streamed=True,
                 hlod=None, rvt=None, shadows=True, keep=None):
    """keep: entry -> True for one that stays loaded in a streamed set (the tiles round the yard, near_yard)."""
    yaw, mirror, scale = frame
    rot = unreal.Rotator(0.0, 0.0, float(yaw))
    n = 0
    for e in entries:
        mesh = meshes.get(e["name"])
        if mesh is None:
            continue
        a = actors.spawn_actor_from_object(mesh, unreal.Vector(*e["at"]), rot)
        a.set_actor_scale3d(unreal.Vector(scale, scale * mirror, scale))
        a.set_actor_label(e["name"])
        a.set_folder_path(folder)
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        c.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        if isinstance(material, dict) and any(isinstance(k, str) for k in material):
            # By slot name (the glTF material's): the first key the slot's name contains, else "".
            for k, slot in enumerate(c.get_material_slot_names() or []):
                nm = str(slot)
                c.set_material(k, next((v for key, v in material.items() if key and key in nm), material.get("")))
        elif material is not None:
            for k in range(max(1, c.get_num_materials())):
                c.set_material(k, material if not isinstance(material, dict) else material.get(k, material.get(0)))
        if tag:
            c.set_editor_property("component_tags", [unreal.Name(tag)])
        if not collision:
            c.set_collision_profile_name("NoCollision")
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            try_set(c, "can_ever_affect_navigation", False)
        if not shadows:
            try_set(c, "cast_shadow", False)
        if rvt is not None:
            try_set(c, "runtime_virtual_textures", [rvt])
        if not streamed or (keep is not None and keep(e)):
            always_loaded(a)
        elif hlod is not None:
            try_set(a, "hlod_layer", hlod)
        n += 1
    log("%s: %d placed" % (folder, n))


def sky(mpc_present):
    """Sun, sky, air, clouds, fog and the camera's grade: a west-coast afternoon. The weather (ADIWeather)
    adopts them and moves the sun through the day."""
    sun = spawn(unreal.DirectionalLight, (0, 0, 60000), (0, -35, -40), "Sun", "Lighting")
    sun.set_editor_property("tags", [unreal.Name("DISun")])
    sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    sc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    for k, v in (("atmosphere_sun_light", True), ("intensity", 4700.0), ("light_source_angle", 0.53),
                 ("cast_cloud_shadows", True), ("cast_shadows_on_clouds", True), ("cast_shadows_on_atmosphere", True),
                 ("dynamic_shadow_distance_movable_light", 40000.0),
                 ("light_color", unreal.Color(255, 246, 232, 255))):
        try_set(sc, k, v)
    atm = spawn(unreal.SkyAtmosphere, (0, 0, -2000), label="Sky atmosphere", folder="Lighting")
    ac = atm.get_component_by_class(unreal.SkyAtmosphereComponent)
    mode = enum("SkyAtmosphereTransformMode.PLANET_TOP_AT_COMPONENT_TRANSFORM")
    if mode is not None:
        try_set(ac, "transform_mode", mode)
    # West Highland air: wetter than the default, so Arran goes blue-grey.
    for k, v in (("mie_scattering_scale", 0.005), ("rayleigh_scattering_scale", 0.045),
                 ("aerial_pespective_view_distance_scale", 0.7), ("height_fog_contribution", 1.0)):
        try_set(ac, k, v)
    skl = spawn(unreal.SkyLight, (0, 0, 30000), label="Sky light", folder="Lighting")
    skc = skl.get_component_by_class(unreal.SkyLightComponent)
    skc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    skc.set_editor_property("real_time_capture", True)
    fog = spawn(unreal.ExponentialHeightFog, (0, 0, 0), label="Height fog", folder="Lighting")
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    for k, v in (("fog_density", 0.002), ("fog_height_falloff", 0.12), ("enable_volumetric_fog", True),
                 ("volumetric_fog_scattering_distribution", 0.2), ("volumetric_fog_extinction_scale", 0.6),
                 ("volumetric_fog_distance", 8000.0), ("start_distance", 2000.0),
                 ("fog_inscattering_luminance", unreal.LinearColor(0.45, 0.47, 0.5, 1.0))):
        try_set(fc, k, v)
    try:
        cl = spawn(unreal.VolumetricCloud, label="Clouds", folder="Lighting")
        cc = cl.get_component_by_class(unreal.VolumetricCloudComponent)
        # The weather's cloud material saved on her (a cloud saved with None goes back to None whenever
        # her construction runs again: "sky: the cloud lost its material (it wore None)").
        if eal.does_asset_exist("/Game/Weather/M_DICloud"):
            try_set(cc, "material", unreal.load_asset("/Game/Weather/M_DICloud"))
        else:
            warn("/Game/Weather/M_DICloud not built yet (Tools/ue_build_weather.py): the clouds keep the engine's")
        for k, v in (("layer_bottom_altitude", 0.9), ("layer_height", 4.0), ("tracing_max_distance", 60.0),
                     ("shadow_tracing_distance", 12.0)):
            try_set(cc, k, v)
    except Exception as e:  # noqa: BLE001
        warn("no volumetric clouds: %s" % e)
    ppv = spawn(unreal.PostProcessVolume, label="Post process", folder="Lighting")
    ppv.set_editor_property("unbound", True)
    pp = ppv.get_editor_property("settings")
    for k, v in (("auto_exposure_method", enum("AutoExposureMethod.AEM_HISTOGRAM")),
                 ("auto_exposure_min_brightness", 8.5), ("auto_exposure_max_brightness", 11.5),
                 ("auto_exposure_bias", 0.9), ("bloom_intensity", 0.35), ("vignette_intensity", 0.3),
                 ("white_temp", 6400.0), ("color_saturation", unreal.Vector4(1.08, 1.08, 1.08, 1.0)),
                 ("lumen_final_gather_quality", 1.5), ("lumen_scene_lighting_quality", 1.0),
                 ("lumen_scene_detail", 1.0), ("lumen_scene_view_distance", 40000.0),
                 ("lumen_max_trace_distance", 40000.0)):
        if v is not None and try_set(pp, k, v):
            try_set(pp, "override_" + k, True)
    ppv.set_editor_property("settings", pp)
    always_loaded(ppv)
    for a in (sun, atm, skl, fog):
        always_loaded(a)
    cls = unreal.load_class(None, "/Script/DeadIron.DIWeather")
    if cls:
        always_loaded(spawn(cls, (0, 0, 0), label="Weather", folder="Lighting"))
        log("weather: ADIWeather placed")
    else:
        warn("no ADIWeather class yet: the level keeps this afternoon (the weather spawns itself on the host when it exists)")


def starts(feats):
    """The players start standing inside the yard's shed, on its floor; the noticeboard there orders the
    truck they start in, which stands on the truck bay inside the shed, nose out of its open front
    (Docs/Spawn.md: player starts in the shed, an actor tagged DITruckBay where the truck stands). The
    title's camera up over the yard.

    The shed is the Yard map's barn (Tools/ue_build_yard.py), built here by Tools/shed/ue_shed.py at the
    spot make_sites.py writes ("shed.yard_barn"): its middle at (u, v) = SHED_UV from the yard's middle,
    u along the way out (features.json start yaw), v to its right; the barn's own +x along -u, its back
    (+y) along -v, its open front facing +v, the yard. The starts and the bay are the Yard map's, in that
    frame: starts in two rows of four at x -1000..-400, y 920 and 1120, facing +x; the bay at (500, 1300),
    facing -y. The floor is the levelled yard, yard y, plus the shed's 5 cm slab.
    Sim yaw (about +y, 0 faces -z) to Unreal yaw (0 faces +x)."""
    st, yard = feats["start"], feats["sites"]["yard"]
    a = st["yaw"]
    f = (-math.sin(a), -math.cos(a))                   # the way out, sim x, z
    r = (-f[1], f[0])                                  # to its right
    yaw_out = math.degrees(math.atan2(f[1], f[0]))     # Unreal: x = sim x, y = sim z
    yaw_shed = math.degrees(math.atan2(-f[1], -f[0]))  # the shed's own +x (along -u)
    SHED_UV = (1.0, -22.0)                             # (as Tools/map/make_sites.py)

    def at(u, v):
        return ((yard["x"] + f[0] * u + r[0] * v) * 100.0, (yard["z"] + f[1] * u + r[1] * v) * 100.0)

    def local(lx, ly):
        return at(SHED_UV[0] - lx / 100.0, SHED_UV[1] + 13.0 - ly / 100.0)

    floor = yard["y"] * 100.0 + 5.0
    k = 0
    for ly in (920.0, 1120.0):
        for lx in (-1000.0, -800.0, -600.0, -400.0):
            k += 1
            x, y = local(lx, ly)
            s = spawn(unreal.PlayerStart, (x, y, floor + 92.0), (0.0, 0.0, yaw_shed), "Start %d" % k, "Starts")
            always_loaded(s)
    x, y = local(*bay_at())
    bay = spawn(unreal.TargetPoint, (x, y, floor), (0.0, 0.0, yaw_shed - 90.0), "Truck bay", "Starts")
    bay.set_editor_property("tags", [unreal.Name("DITruckBay")])
    always_loaded(bay)
    back = at(-60.0, 0.0)
    t = spawn(unreal.PlayerStart, (back[0], back[1], floor + 2500.0), (0.0, -14.0, yaw_out), "Title camera", "Starts")
    t.set_editor_property("player_start_tag", "Title")
    always_loaded(t)


def rvt_volume(rvt, meta):
    if rvt is None:
        return
    half = meta["sizeX"] * 50.0
    lo, hi = (meta.get("baseHeight", -10) - 50) * 100.0, 60000.0
    vol = spawn(unreal.RuntimeVirtualTextureVolume, (-half, -half, lo), label="Ground virtual texture", folder="Terrain")
    vol.set_actor_scale3d(unreal.Vector(2 * half, 2 * half, hi - lo))
    vol.get_component_by_class(unreal.RuntimeVirtualTextureComponent).set_editor_property("virtual_texture", rvt)
    always_loaded(vol)


def build():
    man_path = os.path.join(terrain_dir(), "terrain.json")
    if not os.path.exists(man_path):
        raise RuntimeError("no %s: run python Tools/map/make_terrain.py first (Docs/Map.md)" % man_path)
    man = json.load(open(man_path))
    data = os.path.join(project(), "Data", "Maps", "Estate")
    meta = json.load(open(os.path.join(data, "estate_ground.json")))
    feats = json.load(open(os.path.join(data, "features.json")))

    # (Each mesh set up in its import batch, garbage collected with it: 9 Dec, set up in one pass after all
    # 298 tiles' imports it grew another 56 MB a tile, to 35 GB and on.)
    tiles, new_tiles = import_glbs(man["tiles"], DEST + "/Terrain",
                                   setup=lambda m: setup_mesh(m, nanite=True, collision=True, full_fallback=True))
    check_weights(tiles)
    far, new_far = import_glbs(man["far"], DEST + "/Far", setup=lambda m: setup_mesh(m, nanite=True, collision=False))
    # The automatically simplified underlay crossed the Estate shed floor
    # in hardware Lumen and the path tracer. Also repair reused imports.
    if "Far_Field_NE" in far:
        ensure_estate_fallback(far["Far_Field_NE"])

    bridges, new_bridges = import_glbs(man["bridges"], DEST + "/Bridges", want_slot="BridgeMud",
                                       setup=lambda m: setup_mesh(m, nanite=True, collision=True, full_fallback=True))
    water, new_water = import_glbs(man.get("water", []), DEST + "/Water",
                                   setup=lambda m: setup_mesh(m, nanite=False, collision=False))
    if not tiles:
        raise RuntimeError("no terrain tiles imported; see the Output Log")
    first = sorted(tiles)[0]
    frame = find_frame(tiles[first], os.path.join(terrain_dir(), first + ".glb"))

    tex, spec = import_textures()
    # The layers' colours are a real ground's (Tools/map/check_ground_look.py): else no ground is built.
    sys.path.insert(0, os.path.join(project(), "Tools", "map"))
    import check_ground_look
    bad = check_ground_look.check(out=log)
    if bad:
        raise RuntimeError("GROUND LOOK FAILED: " + "; ".join(bad))
    log("ground look: PASS (every layer held to its albedo, %s)" % ", ".join(
        "%s %.0f%%" % (role, 100 * check_ground_look.lum(r["albedo"])) for role, r in spec.items() if r.get("layer", -1) >= 0 and r.get("albedo")))
    weights = import_weights(man)
    mpc, mpc_names = weather_mpc()
    rvt, kind = ground_rvt()
    surface = surface_function(tex, spec, weights, mpc, mpc_names)
    # The ground builder (MF_GroundRuts, M_GroundPatch) runs here, BEFORE the ground's material: it makes
    # MF_GroundRuts afresh, and run after M_EstateGround it left that material calling a deleted function, so
    # the ground drew base colour 0 and roughness 0 (black and glossy: the sky's pale grey-white in it, Si-Beast
    # 0.4.0). MF_GroundSurface is rebuilt in place above, so the patch's call to it survives either way.
    ground_builder = os.path.join(project(), "Tools", "ue_build_ground.py")
    if os.path.exists(ground_builder):
        log("running Tools/ue_build_ground.py first, so the ground's material calls the MF_GroundRuts it makes")
        import runpy
        runpy.run_path(ground_builder, run_name="__main__")
    ground = ground_material(tex, spec, rvt, kind, surface, mpc, mpc_names, weights)
    farm = far_material(tex, spec)
    field_far = ground_material(tex, spec, None, None, None, mpc, mpc_names, weights, far=True) if weights else farm
    stone = stone_material(tex)
    bridge = {"BridgeMud": bridge_mud_material(tex, spec), "": stone}
    waters = water_material(mpc, mpc_names)
    for m_ in (ground, farm, field_far, stone, bridge["BridgeMud"]):
        must_compile(m_)

    # The photo-scanned trees' static copies first, while no level is open (the first time: a quarter of an hour,
    # 35 GB; better in its own run before this: DI_SCANS=only, ue_foliage.py).
    try:
        import ue_foliage as _foliage
        _foliage.prepare_scans()
    except ImportError:
        pass
    partitioned = new_level()
    hlod = hlod_layer()
    keep = near_yard(feats)
    place_meshes(man["tiles"], tiles, frame, "Terrain", ground, tag=TERRAIN_TAG, collision=True,
                 streamed=partitioned, hlod=hlod, rvt=rvt, keep=keep)
    log("tiles always loaded round the yard: %d (within %.0f m)" % (sum(1 for e in man["tiles"] if keep(e)), NEAR_YARD_M))
    ring = [e for e in man["far"] if not e["name"].startswith("Far_Field")]
    field = [e for e in man["far"] if e["name"].startswith("Far_Field")]
    place_meshes(ring, far, frame, "Far", farm, collision=False, streamed=False)
    place_meshes(field, far, frame, "Far", field_far, collision=False, streamed=False)
    place_meshes(man["bridges"], bridges, frame, "Bridges", bridge, collision=True, streamed=partitioned, hlod=hlod)
    for kind_ in ("burn", "sea", "loch"):
        ents = [e for e in man.get("water", []) if e.get("kind") == kind_]
        place_meshes(ents, water, frame, "Water", waters["MI_Burn" if kind_ == "burn" else "MI_Sea"],
                     collision=False, streamed=False, shadows=False)
    if man.get("water_bodies"):
        # The sea, the lochs and the rivers as the Water plugin's bodies (Tools/water/ue_build_water_bodies.py,
        # Docs/Water.md); the hill burns stay the meshes above.
        try:
            import sys as _sys
            here = os.path.join(project(), "Tools", "water")
            if here not in _sys.path:
                _sys.path.insert(0, here)
            os.environ["DI_ESTATE_LIBRARY"] = "1"
            import ue_build_water_bodies
            ue_build_water_bodies.place(os.path.join(terrain_dir(), man["water_bodies"] if isinstance(man["water_bodies"], str) else "water_bodies.json"))
        except Exception as e:  # noqa: BLE001
            warn("water bodies not placed: %s" % e)
    rvt_volume(rvt, meta)
    est = unreal.load_class(None, "/Script/DeadIron.DIEstate")
    if est:
        always_loaded(spawn(est, (0, 0, 0), label="Estate", folder="Estate"))
    else:
        warn("no ADIEstate class: compile the C++ first (the trucks will drive on traces of the tiles)")
    sky(mpc is not None)
    starts(feats)
    # The sites (the yard, the quarry, the shieling, the ford): Tools/map/ue_estate_sites.py, when it's there.
    sys.path.insert(0, os.path.join(project(), "Tools", "map"))
    try:
        import ue_estate_sites
    except ImportError:
        ue_estate_sites = None
    if ue_estate_sites is not None:
        ue_estate_sites.place(feats, frame, {"stone": stone})
    # The trees and the ground plants (the foliage's Tools/map/ue_foliage.py, when it's there): they take
    # their colour at the root from the ground's weight pictures. DI_TREES=off leaves the trees out.
    try:
        import ue_foliage
    except ImportError:
        ue_foliage = None
    if ue_foliage is not None:
        ue_foliage.place(frame)
    else:
        warn("no Tools/map/ue_foliage.py: the estate is bare of trees and plants")
    if not levels.save_current_level():
        raise RuntimeError("couldn't save " + MAP)
    log("estate built: %d tiles, %d far pieces, %d bridges, %d water pieces; %s" % (
        len(tiles), len(far), len(bridges), len(water),
        "now build its HLODs (the WorldPartitionHLODsBuilder line in this file's notes)" if partitioned else "not partitioned"))
    # (The ground builder ran before the ground's material, above. Don't run it again after: it makes
    # MF_GroundRuts afresh, which leaves M_EstateGround calling a deleted function.)


# (Tools/mapbaker/ue_build_baked.py borrows this file's makers with DI_ESTATE_LIBRARY=1: no estate built then.)
if os.environ.get("DI_ESTATE_LIBRARY") != "1":
    build()

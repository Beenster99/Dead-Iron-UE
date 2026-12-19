"""The estate's trees and ground plants, in the Unreal editor (Docs/Foliage.md).

Called by Tools/map/ue_build_estate.py once the level is made:

    import ue_foliage
    ue_foliage.place(frame)

or on its own, on the estate level as it is (it opens /Game/Maps/Estate, replaces its trees and plants,
and saves it):

    UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript=Tools/map/ue_foliage.py -unattended

Before it, once on the PC (Python 3 with numpy; not the editor's Python):
    python Tools/map/make_trees.py --models-only   # the tree meshes into build/map/trees (about 3 minutes,
                                                   # 0.5 GB; this script runs it itself if they're missing)
The trees' and plants' placement (Data/Maps/Estate/Trees, Data/Maps/Estate/Foliage) is in the repository.

What it makes:
  /Game/Map/Trees/SM_Tree_<sp>_<n>, SM_TreeFar_<sp>_<n>, SM_Tree_<sp>_<n>_bare   Nanite, no collision
  /Game/Map/Foliage/<plant>         the ground plants (torque-shed-ue's moor plants and the estate's new
                                    cotton grass, fern and brash), Nanite, no collision
  /Game/Map/Foliage/M_Tree          the trees (torque-shed-ue's M_Tree): vertex colour, two-sided foliage
                                    shading, wind (MPC_Weather Wind, WindX, WindY), the seasons (LeafFresh,
                                    LeafTurn, LeafDrop), leaf glow under the sky (LeafGlow), wet bark (WetForest)
  /Game/Map/Foliage/M_Foliage*      the plants: vertex colour, the ground's colour at their roots and
                                    from afar (the ground's weight pictures), wind, wet (Wetness)
  in the level: "Trees" (ADIFoliage) and "GroundPlants" (ADIFoliageCover), always loaded; they plant
                everything at Play and keep it near the camera themselves.

Z-fighting: none of this lies flat on anything. Plants and trees are standing geometry; mats and moss
cushions are sunk 2 cm into the ground and drawn as blades and domes, never as a plane on the terrain.
"""
import hashlib
import json
import math
import os
import re
import struct
import subprocess
import sys
import time

import unreal

MAP = "/Game/Maps/Estate"
TREE_DEST = "/Game/Map/Trees"
FOLIAGE_DEST = "/Game/Map/Foliage"
WEATHER_MPC = "/Game/Weather/MPC_Weather"
# The weather's scalars these materials read, and their defaults (a dry late-summer day, the usual breeze),
# made if the weather's builder hasn't made them (it keeps them and their ids: Docs/Weather.md).
WEATHER_PARAMS = (("Wind", 1.0), ("WindX", 0.78), ("WindY", -0.62), ("Wetness", 0.0), ("WetForest", 0.35),
                  ("Snow", 0.0), ("LeafGlow", 1.0), ("LeafFresh", 0.0), ("LeafTurn", 0.0), ("LeafDrop", 0.0))

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)



# (Q2, Docs/Lighting.md) Leaves' energy: the most a leaf or blade reflects (linear, each channel), and the share
# of that it lets through (two-sided foliage's subsurface colour). Together they stay near 0.5 at most.
LEAF_MOST = 0.3
LEAF_THROUGH = (0.45, 0.55, 0.2)

# How much of the ground's colour a plant takes by 100 m, and how much of its own normal it's lit by (the rest: straight up).
GROUND_FAR = 0.85
BLADE_NORMAL = 0.2

# How many of a scanned kind's whole plants are used (each takes a minute or more to convert, and memory in game).
SCAN_VARIANTS = 2
# A ground plant's scanned variants drawn (ADIFoliageCover picks one per plant; MaxVariants there): all a pack offers.
PLANT_VARIANTS = 6

def log(msg):
    unreal.log("[DeadIron] foliage: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] foliage: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001
        warn("couldn't set %s: %s" % (prop, e))
        return False


def project():
    return os.path.abspath(unreal.Paths.project_dir())


def fresh(name, folder, cls, factory):
    """The asset made afresh. A material the open level's plants still use can't be deleted (14 Dec: run on
    its own this stopped there), so an existing one of the right class is emptied and reused."""
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        old = unreal.load_asset(path)
        if isinstance(old, cls):
            if isinstance(old, unreal.Material):
                unreal.MaterialEditingLibrary.delete_all_material_expressions(old)
            return old
        if not eal.delete_asset(path):
            raise RuntimeError("couldn't replace " + path)
    return asset_tools.create_asset(name, folder, cls, factory)


# ---- Meshes --------------------------------------------------------------------------------------

def glb_bounds(path):
    with open(path, "rb") as f:
        head = f.read(20)
        js = json.loads(f.read(struct.unpack("<I", head[12:16])[0]))
    acc = js["accessors"][js["meshes"][0]["primitives"][0]["attributes"]["POSITION"]]
    return acc["min"], acc["max"]


def import_glbs(files, dest, again=False):
    """{name: StaticMesh} for (name, path) pairs, importing those not yet in `dest` (all with `again`)."""
    meshes, tasks = {}, []
    for name, path in files:
        if not again and eal.does_asset_exist(dest + "/" + name):
            a = unreal.load_asset(dest + "/" + name)
            if isinstance(a, unreal.StaticMesh):
                meshes[name] = a
                continue
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", path)
        t.set_editor_property("destination_path", dest)
        t.set_editor_property("destination_name", name)
        t.set_editor_property("automated", True)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", True)
        tasks.append((name, t))
    if tasks:
        log("importing %d meshes into %s..." % (len(tasks), dest))
        for k in range(0, len(tasks), 10):
            asset_tools.import_asset_tasks([t for _, t in tasks[k:k + 10]])
            log("  %d of %d" % (min(k + 10, len(tasks)), len(tasks)))
    for name, t in tasks:
        for p in t.get_editor_property("imported_object_paths") or []:
            a = unreal.load_asset(p)
            if isinstance(a, unreal.StaticMesh):
                meshes[name] = a
                break
        if name not in meshes:
            want = dest + "/" + name
            for p in eal.list_assets(dest, recursive=True):
                a = unreal.load_asset(p)
                if isinstance(a, unreal.StaticMesh) and name in a.get_name():
                    if a.get_path_name().split(".")[0] != want:
                        eal.rename_asset(a.get_path_name().split(".")[0], want)
                        a = unreal.load_asset(want)
                    meshes[name] = a
                    break
        if name not in meshes:
            warn("no static mesh imported from " + name)
    # The importer makes materials and textures of its own beside the meshes: ours replace them.
    for p in eal.list_assets(dest, recursive=True):
        a = unreal.load_asset(p)
        if isinstance(a, (unreal.MaterialInterface, unreal.Texture)) and not a.get_name().startswith("M_"):
            eal.delete_asset(p.split(".")[0])
    return meshes, set(n for n, _ in tasks)


def plant_nanite(mesh, tree=False, material=None, area=True):
    """Nanite on, keeping the blades' and leaves' coverage as they simplify with distance (preserve area),
    a cap on how far simplified edges grow (so a crown's shadow stays leafy, not shards), Nanite's voxel
    foliage where this engine has it (DI_TREE_VOXEL=on), our material on every slot, no collision.
    area=False: plain Nanite (fence wire: preserving its area thickened 2.5 mm strands into a striped board
    wall seen from 100 m and more, 16 Dec)."""
    sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    try:
        ns = mesh.get_editor_property("nanite_settings")
        ns.set_editor_property("enabled", True)
        shape = getattr(unreal, "NaniteShapePreservation", None)
        if not area:
            if not (shape and try_set(ns, "shape_preservation", shape.NONE)):
                try_set(ns, "preserve_area", False)
        elif not (shape and try_set(ns, "shape_preservation", shape.PRESERVE_AREA)):
            try_set(ns, "preserve_area", True)
        if tree:
            if os.environ.get("DI_TREE_VOXEL", "off").lower() == "on" and shape and hasattr(shape, "VOXELIZE"):
                try_set(ns, "shape_preservation", shape.VOXELIZE)
            try_set(ns, "max_edge_length_factor", 2.0)
        try:
            sme.set_nanite_settings(mesh, ns, True)
        except Exception:  # noqa: BLE001
            mesh.set_editor_property("nanite_settings", ns)
    except Exception as e:  # noqa: BLE001
        warn("couldn't set Nanite on %s: %s" % (mesh.get_name(), e))
    try:
        sme.remove_collisions(mesh)
    except Exception:  # noqa: BLE001
        pass
    if material is not None:
        for k in range(max(1, len(mesh.get_editor_property("static_materials") or []))):
            try:
                mesh.set_material(k, material)
            except Exception as e:  # noqa: BLE001
                warn("couldn't set %s's material: %s" % (mesh.get_name(), e))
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
    return yaw, mirror, scale


# ---- Materials (torque-shed-ue's Tools/ue_build_level.py: foliage_material, tree_material) ----------

class Graph:
    def __init__(self, mat):
        self.m = mat
        self.y = -2000

    def node(self, cls, x=-1200, **props):
        e = mel.create_material_expression(self.m, cls, x, self.y)
        self.y += 140
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(self, a, b, pin="", out=""):
        if mel.connect_material_expressions(a, out, b, pin):
            return
        if out == "" and mel.connect_material_expressions(a, "RGB", b, pin):
            return
        warn("couldn't link %s.%s to %s.%s" % (a.get_name(), out, b.get_name(), pin))

    def op(self, cls, a, b=None, a_out="", b_out="", **props):
        e = self.node(cls, -600, **props)
        one_input = tuple(getattr(unreal, n) for n in (
            "MaterialExpressionSaturate", "MaterialExpressionOneMinus", "MaterialExpressionFrac",
            "MaterialExpressionFloor", "MaterialExpressionAbs", "MaterialExpressionSine",
            "MaterialExpressionCosine", "MaterialExpressionSquareRoot") if hasattr(unreal, n))
        self.link(a, e, "A" if b is not None or cls not in one_input else "", a_out)
        if b is not None:
            self.link(b, e, "B", b_out)
        return e

    def const(self, v):
        if isinstance(v, (tuple, list)):
            return self.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(v[0], v[1], v[2], 1.0))
        return self.node(unreal.MaterialExpressionConstant, r=float(v))

    def lerp(self, a, b, alpha, a_out="", b_out="", alpha_out=""):
        e = self.node(unreal.MaterialExpressionLinearInterpolate, -400)
        self.link(a, e, "A", a_out)
        self.link(b, e, "B", b_out)
        self.link(alpha, e, "Alpha", alpha_out)
        return e

    def mul(self, a, b, a_out="", b_out=""):
        return self.op(unreal.MaterialExpressionMultiply, a, b, a_out, b_out)

    def add(self, a, b, a_out="", b_out=""):
        return self.op(unreal.MaterialExpressionAdd, a, b, a_out, b_out)

    def k(self, a, v, cls=None):
        return self.op(cls or unreal.MaterialExpressionMultiply, a, const_b=v)

    def mask(self, a, r=False, g=False, b=False, al=False):
        e = self.node(unreal.MaterialExpressionComponentMask, r=r, g=g, b=b, a=al)
        self.link(a, e)
        return e

    def sine(self, a):
        s = self.node(unreal.MaterialExpressionSine, period=1.0)
        self.link(a, s)
        return s

    def custom(self, code, names, out_type):
        e = self.node(unreal.MaterialExpressionCustom, -400)
        try_set(e, "code", code)
        try_set(e, "output_type", out_type)
        ins = []
        for n in names:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            ins.append(ci)
        try_set(e, "inputs", ins)
        return e


_mpc = None


def weather_mpc():
    """/Game/Weather/MPC_Weather with the scalars this needs (added, with their defaults, if missing; the
    ones there are kept, ids and all, so materials built against them keep working)."""
    global _mpc
    if _mpc is not None:
        return _mpc or None
    try:
        if eal.does_asset_exist(WEATHER_MPC):
            mpc = unreal.load_asset(WEATHER_MPC)
        else:
            folder, name = WEATHER_MPC.rsplit("/", 1)
            mpc = asset_tools.create_asset(name, folder, unreal.MaterialParameterCollection,
                                           unreal.MaterialParameterCollectionFactoryNew())
            warn("no %s yet (the weather's Tools/ue_build_weather.py): made it with the plants' scalars" % WEATHER_MPC)
        params = list(mpc.get_editor_property("scalar_parameters") or [])
        have = set(str(p.get_editor_property("parameter_name")) for p in params)
        added = []
        for name, default in WEATHER_PARAMS:
            if name not in have:
                p = unreal.CollectionScalarParameter()
                p.set_editor_property("parameter_name", name)
                p.set_editor_property("default_value", default)
                params.append(p)
                added.append(name)
        if added:
            mpc.set_editor_property("scalar_parameters", params)
            eal.save_loaded_asset(mpc)
            log("added %s to %s" % (", ".join(added), WEATHER_MPC))
        _mpc = mpc
    except Exception as e:  # noqa: BLE001
        warn("no weather collection (%s): the plants are built still and dry" % e)
        _mpc = False
    return _mpc or None


def wp(g, name):
    mpc = weather_mpc()
    if mpc is None:
        return g.const(dict(WEATHER_PARAMS)[name])
    return g.node(unreal.MaterialExpressionCollectionParameter, collection=mpc, parameter_name=name)


def wind_dir(g, dip):
    xy = g.op(unreal.MaterialExpressionAppendVector, wp(g, "WindX"), wp(g, "WindY"))
    return g.op(unreal.MaterialExpressionAppendVector, xy, g.const(dip))


def foliage_flags(m):
    m.set_editor_property("two_sided", True)
    try_set(m, "shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "used_with_nanite", True)


def foliage_wind(g, h, pir):
    """A plant's sway (cm): h is how far up the plant a vertex is (m). Two waves and slow gusts rolling
    across the hill with the weather's wind."""
    amp = g.k(g.mul(h, h), 20.0)
    wpos = g.node(unreal.MaterialExpressionWorldPosition)
    along = g.op(unreal.MaterialExpressionDotProduct, wpos, g.const((0.0035, 0.0028, 0.0)))
    t = g.node(unreal.MaterialExpressionTime)
    s1 = g.sine(g.op(unreal.MaterialExpressionSubtract, g.k(t, 0.9), along))
    s2 = g.sine(g.add(g.op(unreal.MaterialExpressionSubtract, g.k(t, 2.3), g.k(along, 2.1)), pir))
    sway = g.k(g.add(g.k(s1, 0.6), g.k(s2, 0.25)), 0.55, unreal.MaterialExpressionAdd)
    gs = g.sine(g.op(unreal.MaterialExpressionSubtract, g.k(t, 0.12), g.k(along, 0.08)))
    gust = g.k(g.k(gs, 0.4), 0.75, unreal.MaterialExpressionAdd)
    mag = g.mul(g.mul(g.mul(amp, sway), gust), wp(g, "Wind"))
    return g.mul(wind_dir(g, -0.08), mag)


def wet_darken(g, base, which):
    """Wet plants and bark: darker (and a little glossier: the caller's roughness)."""
    w = wp(g, which)
    return g.lerp(base, g.k(base, 0.62), g.k(w, 0.8))


def grade_green(g, base):
    """Grass blades, as torque-shed graded them against the person's drone footage: darker, a little
    richer, blue at most 0.4 of green. Only green plants (14 Dec): the grade used to crush every plant,
    so ling's purple (blue over 0.4 green) and bracken's rust went near black on the hill in Si-Beast's
    pictures. How green a plant is (green over red and blue, x8) sets how much of the grade it takes."""
    src = base
    graded = g.k(base, 0.65)
    grey = g.node(unreal.MaterialExpressionDesaturation, -600)
    g.link(graded, grey)
    g.link(g.const(1.0), grey, "Fraction")
    graded = g.lerp(grey, graded, g.const(1.25))
    rg = g.mask(graded, r=True, g=True)
    cap = g.op(unreal.MaterialExpressionMin, g.mask(graded, b=True), g.k(g.mask(graded, g=True), 0.4))
    graded = g.op(unreal.MaterialExpressionAppendVector, rg, cap)
    top = g.op(unreal.MaterialExpressionMax, g.mask(src, r=True), g.mask(src, b=True))
    green = g.op(unreal.MaterialExpressionSaturate, g.k(g.op(unreal.MaterialExpressionSubtract, g.mask(src, g=True), top), 8.0))
    # Not green: a milder darkening only (x0.85), the old grade's brightness without its colour shift.
    return g.lerp(g.k(src, 0.85), graded, green)


def estate_library():
    """Tools/map/ue_build_estate.py's makers (imported without building the estate)."""
    was = os.environ.get("DI_ESTATE_LIBRARY")
    os.environ["DI_ESTATE_LIBRARY"] = "1"
    try:
        here = os.path.join(project(), "Tools", "map")
        if here not in sys.path:
            sys.path.insert(0, here)
        import ue_build_estate
        return ue_build_estate
    finally:
        if was is None:
            del os.environ["DI_ESTATE_LIBRARY"]
        else:
            os.environ["DI_ESTATE_LIBRARY"] = was


def ground_colour(m):
    """The estate ground's colour at a plant's place: each layer's calibrated albedo (textures.json) by the
    ground's own weight pictures, with the macro picture's heather, bracken and swathes. Raises without
    the pictures. (14 Dec) The plants read RVT_EstateGround until then, which came back far too dark in the game:
    far mats wearing it alone drew at 0.28 of the ground's brightness, against 0.51 in plain grass colour."""
    E = estate_library()
    man = json.load(open(os.path.join(E.terrain_dir(), "terrain.json")))
    tex = [unreal.load_asset("/Game/Map/T_Estate" + n) if eal.does_asset_exist("/Game/Map/T_Estate" + n) else None
           for n in ("Weights_A", "Weights_B", "Macro")]
    if not man.get("weights") or tex[0] is None or tex[1] is None:
        raise RuntimeError("no ground weight pictures (Tools/map/ue_build_estate.py)")
    info = dict(man["weights"], macro_tex=tex[2])
    roles = json.load(open(os.path.join(project(), "Tools", "map", "textures.json")))["roles"]
    plain = {r["layer"]: tuple(r["albedo"]) for r in roles.values() if r.get("layer", -1) >= 0 and r.get("albedo")}
    g = E.Graph(m)
    g.y = 2500
    w = E.weights_by_position(g, (tex[0], tex[1], info))
    return E.macro_tint(g, E.blend(g, [(g.const(plain.get(k, (0.12, 0.12, 0.08))),) for k in range(8)], 0, w), w)


def foliage_material(blend, name, baked=False):
    """The plants: vertex colour (a little varied per plant), the ground's colour at the roots and more of it
    with distance (ground_colour; not on a baked map, whose ground the estate's pictures don't show), two-sided
    foliage shading, occlusion from the vertex alpha, wind (UV y is how far each vertex may move), darker and
    glossier in the wet. Lit mostly as the ground they stand on is: thin blades by their own normals drew a
    field's far mats as dark stripes, half the ground's brightness in the same colour (14 Dec, Si-Beast)."""
    m = fresh(name, FOLIAGE_DEST, unreal.Material, unreal.MaterialFactoryNew())
    g = Graph(m)
    foliage_flags(m)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    pir = g.node(unreal.MaterialExpressionPerInstanceRandom)
    base = g.mul(vc, g.lerp(g.const((0.86, 0.9, 0.8)), g.const((1.12, 1.06, 0.92)), pir))
    h = g.mask(g.node(unreal.MaterialExpressionTextureCoordinate), g=True)
    base = grade_green(g, base)
    if not baked and blend > 0:
        try:
            s = ground_colour(m)
            f = g.op(unreal.MaterialExpressionSaturate, g.op(unreal.MaterialExpressionDivide, h, const_b=0.35))
            near = g.lerp(g.const(0.75 * blend), g.const(0.22 * blend), f)
            # (From 25 m to 100 m a plant melts into the ground's colour: its own far share, GROUND_FAR.)
            d = g.k(g.k(g.node(unreal.MaterialExpressionPixelDepth), -2500.0, unreal.MaterialExpressionAdd), 1.0 / 7500.0)
            far = g.op(unreal.MaterialExpressionSaturate, d)
            base = g.lerp(base, s, g.lerp(near, g.const(max(GROUND_FAR * blend, 0.22 * blend)), far))
        except Exception as e:  # noqa: BLE001
            warn("no ground colour at the plants' roots (%s)" % e)
    base = wet_darken(g, base, "Wetness")
    # (Q2) Energy: a leaf reflects and passes on together well under all the light it gets (real green leaves
    # about 0.1 to 0.3 each). At 0.5 linear reflected plus 0.45 passed through, Lumen's bounces between leaves
    # and the ground beside them added up about tenfold: woods and fields glowed green at night (Si-Beast, 8 Dec).
    base = g.op(unreal.MaterialExpressionMin, base, g.const((LEAF_MOST, LEAF_MOST, LEAF_MOST)))
    sss = g.mul(base, g.const(LEAF_THROUGH))
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(sss, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    mel.connect_material_property(vc, "A", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    # (Build 8: 0.55 when soaked made the grass and moor silvery in the rain; wet blades darken, a little sheen.)
    rough = g.lerp(g.const(0.92), g.const(0.74), wp(g, "Wetness"))
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(g.const(0.1), "", unreal.MaterialProperty.MP_SPECULAR)
    try_set(m, "tangent_space_normal", False)
    up = g.lerp(g.const((0.0, 0.0, 1.0)), g.node(unreal.MaterialExpressionVertexNormalWS), g.const(BLADE_NORMAL))
    mel.connect_material_property(up, "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(foliage_wind(g, h, pir), "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def tree_wind(g, w, leaf):
    """A tree's sway: limbs downwind in gusts (w: UV y, 0 at the trunk, 1 at the twigs), and a quick
    flutter of the leaves."""
    wpos = g.node(unreal.MaterialExpressionWorldPosition)
    along = g.op(unreal.MaterialExpressionDotProduct, wpos, g.const((0.0011, 0.0009, 0.0)))
    t = g.node(unreal.MaterialExpressionTime)
    s1 = g.sine(g.op(unreal.MaterialExpressionSubtract, g.k(t, 0.45), along))
    gs = g.sine(g.op(unreal.MaterialExpressionSubtract, g.k(t, 0.09), g.k(along, 0.3)))
    gust = g.k(g.k(gs, 0.35), 0.65, unreal.MaterialExpressionAdd)
    sway = g.k(g.k(s1, 0.5), 0.6, unreal.MaterialExpressionAdd)
    amp = g.k(g.mul(w, w), 22.0)
    wind = wp(g, "Wind")
    limb = g.mul(wind_dir(g, -0.05), g.mul(g.mul(g.mul(amp, sway), gust), wind))
    fs = g.sine(g.add(g.k(t, 3.1), g.op(unreal.MaterialExpressionDotProduct, wpos, g.const((0.031, 0.027, 0.043)))))
    fl = g.mul(g.mul(fs, leaf), g.mul(g.k(gust, 1.6), wind))
    flutter = g.mul(g.node(unreal.MaterialExpressionVertexNormalWS), fl)
    return g.add(limb, flutter)


# The seasons on the broadleaves (torque-shed-ue's tree_season): spring's fresh green, autumn colour by
# species (UV3 x), the leaves dropping in turn (UV2 y) into a speck at their middle; evergreens unchanged.
TREE_SEASON_COLOUR_HLSL = """float dec = saturate(Kind) * (1.0 - saturate(Kind - 1.0));
float l = dot(Base, float3(0.3, 0.59, 0.11));
float3 c = lerp(Base, l * float3(1.5, 2.1, 0.55), saturate(Fresh * dec) * 0.55);
float t = saturate(Hue) * 3.0;
float3 a0 = float3(0.62, 0.48, 0.06), a1 = float3(0.55, 0.30, 0.05), a2 = float3(0.55, 0.12, 0.03), a3 = float3(0.30, 0.17, 0.04);
float3 a = t < 1.0 ? lerp(a0, a1, t) : (t < 2.0 ? lerp(a1, a2, t - 1.0) : lerp(a2, a3, t - 2.0));
float al = max(dot(a, float3(0.3, 0.59, 0.11)), 0.01);
float h = frac(sin(dot(floor(Pos / 40.0), float3(12.9898, 78.233, 37.719))) * 43758.5453);
c = lerp(c, a * (l / al) * 1.15, saturate(Turn * dec * (0.75 + 0.5 * h)));
float gone = (Rank > 0.0 && Rank <= min(Drop, 1.0 - Keep) * dec) ? 1.0 : 0.0;
float3 twig = lerp(float3(0.06, 0.05, 0.045), lerp(c, float3(0.075, 0.062, 0.058), 0.85), saturate((Depth - 18000.0) / 3000.0));
c = lerp(c, twig, gone);
float far = Rank < 0.0 ? 1.0 : 0.0;
return lerp(c, float3(0.075, 0.062, 0.058), saturate(Drop * dec * far * (1.0 - Keep)) * 0.85);
"""
TREE_SEASON_OFFSET_HLSL = """float dec = saturate(Kind) * (1.0 - saturate(Kind - 1.0));
float gone = (Rank > 0.0 && Rank <= min(Drop, 1.0 - Keep) * dec) ? 0.88 : 0.0;
float3 o = Off * gone;
return float3(dot(float3(%s), o), dot(float3(%s), o), dot(float3(%s), o));
"""


def tree_local_matrix(frame):
    """glTF metres (x east, y up, z south) to the imported mesh's own frame (the importer's undone)."""
    yaw, mirror, scale = frame
    c, s_ = math.cos(math.radians(-yaw)), math.sin(math.radians(-yaw))
    R = [[c, -s_, 0.0], [s_, c, 0.0], [0.0, 0.0, 1.0]]
    P = [[100.0, 0.0, 0.0], [0.0, 0.0, 100.0], [0.0, 100.0, 0.0]]
    D = [[1.0, 0.0, 0.0], [0.0, float(mirror), 0.0], [0.0, 0.0, 1.0]]
    mul = lambda A, B: [[sum(A[i][k] * B[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    M = mul(D, mul(R, P))
    return [[v / float(scale) for v in row] for row in M]


def tree_material(frame):
    """The trees (torque-shed-ue's M_Tree): vertex colour, a little different per tree, two-sided foliage
    shading so the sun glows through the leaves, occlusion from the vertex alpha, the seasons, the wind;
    a wood goes darker and greyer with distance; the leaves' glow follows the sky; wet bark darkens."""
    m = fresh("M_Tree", FOLIAGE_DEST, unreal.Material, unreal.MaterialFactoryNew())
    g = Graph(m)
    foliage_flags(m)
    try_set(m, "max_world_position_offset_displacement", 60.0)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    kind = g.mask(uv, r=True)
    leaf = g.op(unreal.MaterialExpressionSaturate, kind)
    w = g.mask(uv, g=True)
    pir = g.node(unreal.MaterialExpressionPerInstanceRandom)
    tint = g.lerp(g.const((0.84, 0.9, 0.86)), g.const((1.14, 1.08, 0.86)), pir)
    tint = g.lerp(g.const((0.95, 0.95, 0.95)), tint, g.k(g.k(leaf, 0.8), 0.2, unreal.MaterialExpressionAdd))
    base = g.mul(vc, tint)
    # The seasons.
    def uvset(i, r, gg):
        return g.mask(g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=i), r=r, g=gg)
    uv1 = uvset(1, True, True); off_z = uvset(2, True, False); rank = uvset(2, False, True)
    hue = uvset(3, True, False); keep = uvset(3, False, True)
    O = unreal.CustomMaterialOutputType
    c = g.custom(TREE_SEASON_COLOUR_HLSL, ("Base", "Kind", "Hue", "Keep", "Rank", "Fresh", "Turn", "Drop", "Pos", "Depth"), O.CMOT_FLOAT3)
    for src, pin in ((base, "Base"), (kind, "Kind"), (hue, "Hue"), (keep, "Keep"), (rank, "Rank"), (wp(g, "LeafFresh"), "Fresh"),
                     (wp(g, "LeafTurn"), "Turn"), (wp(g, "LeafDrop"), "Drop"), (g.node(unreal.MaterialExpressionWorldPosition), "Pos"),
                     (g.node(unreal.MaterialExpressionPixelDepth), "Depth")):
        g.link(src, c, pin)
    base = c
    off = g.node(unreal.MaterialExpressionAppendVector)
    g.link(uv1, off, "A")
    g.link(off_z, off, "B")
    rows = tuple(", ".join("%.6g" % v for v in row) for row in tree_local_matrix(frame))
    o = g.custom(TREE_SEASON_OFFSET_HLSL % rows, ("Off", "Kind", "Rank", "Keep", "Drop"), O.CMOT_FLOAT3)
    for src, pin in ((off, "Off"), (kind, "Kind"), (rank, "Rank"), (keep, "Keep"), (wp(g, "LeafDrop"), "Drop")):
        g.link(src, o, pin)
    season_wpo = g.node(unreal.MaterialExpressionTransform)
    try_set(season_wpo, "transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    try_set(season_wpo, "transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(o, season_wpo)
    # Wet bark (and leaves) under the trees: the forest floor's wetness.
    bark = g.op(unreal.MaterialExpressionOneMinus, leaf)
    base = g.lerp(base, wet_darken(g, base, "WetForest"), g.k(g.k(bark, 0.7), 0.3, unreal.MaterialExpressionAdd))
    # With distance a wood goes darker and greyer, from about 200 m to 1.7 km, so far plantations sit in
    # the haze instead of glowing green.
    depth = g.node(unreal.MaterialExpressionPixelDepth)
    far = g.op(unreal.MaterialExpressionSaturate, g.op(unreal.MaterialExpressionDivide,
               g.op(unreal.MaterialExpressionSubtract, depth, const_b=20000.0), const_b=150000.0))
    grey = g.node(unreal.MaterialExpressionDesaturation, -600)
    g.link(base, grey)
    g.link(g.const(0.65), grey, "Fraction")
    base = g.lerp(base, g.k(grey, 0.52), far)
    near = g.op(unreal.MaterialExpressionOneMinus, far)
    # (Q2) The same energy cap as the plants' (LEAF_MOST, LEAF_THROUGH): no runaway bounce in Lumen.
    base = g.op(unreal.MaterialExpressionMin, base, g.const((LEAF_MOST, LEAF_MOST, LEAF_MOST)))
    sss = g.mul(g.mul(g.mul(base, g.const(LEAF_THROUGH)), leaf), near)
    sss = g.mul(sss, wp(g, "LeafGlow"))
    rough = g.lerp(g.lerp(g.const(0.88), g.const(0.58), leaf), g.const(0.95), far)
    spec = g.lerp(g.const(0.32), g.const(0.12), far)
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(sss, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    mel.connect_material_property(vc, "A", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(g.add(tree_wind(g, w, leaf), season_wpo), "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


# ---- The trees and plants --------------------------------------------------------------------------

def tree_models():
    """The tree meshes' folder (build/map/trees), made with the PC's own Python if it isn't there."""
    folder = os.path.join(project(), "build", "map", "trees")
    spec = json.load(open(os.path.join(project(), "Data", "Maps", "Estate", "Trees", "trees.json")))
    missing = [m["name"] for m in spec["models"] if not os.path.exists(os.path.join(folder, m["name"] + ".glb"))]
    if missing:
        log("%d tree models missing: making them (python Tools/map/make_trees.py --models-only, a few minutes)" % len(missing))
        script = os.path.join(project(), "Tools", "map", "make_trees.py")
        for exe in (["py", "-3"], ["python"], ["python3"]):
            try:
                r = subprocess.run(exe + ["-I", script, "--models-only"], cwd=project(), capture_output=True, text=True, timeout=3600)
                if r.returncode == 0:
                    log("tree models made")
                    break
                warn("%s: %s" % (" ".join(exe), (r.stderr or r.stdout)[-600:]))
            except Exception as e:  # noqa: BLE001
                warn("%s: %s" % (" ".join(exe), e))
    return folder, spec


_SCANS_TRIED = []


def scanned_spec():
    """Data/Foliage/scanned.json; the scans copied in first (Tools/release/install_scans.ps1) when this copy
    hasn't got them and the PC has (they're never in git: Fab Standard License)."""
    p = os.path.join(project(), "Data", "Foliage", "scanned.json")
    if not os.path.exists(p):
        return None
    spec = json.load(open(p))
    if not eal.does_directory_exist(spec["root"]) and os.name == "nt" and not _SCANS_TRIED:
        _SCANS_TRIED.append(1)
        script = os.path.join(project(), "Tools", "release", "install_scans.ps1")
        try:
            r = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", script],
                               capture_output=True, text=True, timeout=3600)
            last = (r.stdout.strip().splitlines() or [""])[-1]
            log("scans: " + last)
            if "PASS" in last:
                unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(
                    [spec["root"]] + list(spec.get("alsoRoots", [])), True)
        except Exception as e:  # noqa: BLE001
            warn("scans not copied in: %s (the game's own trees and plants stay)" % e)
    return spec


def scanned_skeletons(root, find, skip, roots=None, limit=SCAN_VARIANTS):
    """The scans under `root` (and any other `roots`) whose names hold every word in `find` and none in
    `skip`, by name: the whole skeletal plants (the first SCAN_VARIANTS of them) and the static meshes."""
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    statics, skels = [], []
    for r in [root] + list(roots or []):
        if not eal.does_directory_exist(r):
            continue
        for ad in reg.get_assets_by_path(r, recursive=True):
            cls = str(ad.asset_class_path.asset_name) if hasattr(ad, "asset_class_path") else str(ad.asset_class)
            nm = str(ad.asset_name).lower()
            if not all(w in nm for w in find) or any(w in nm for w in skip):
                continue
            path = str(ad.package_name) + "." + str(ad.asset_name)
            if "/instances/" in str(ad.package_name).lower():
                continue  # a Megaplants tree's loose branch and twig parts, never a whole plant
            if cls == "SkeletalMesh":
                skels.append(path)
            elif cls == "StaticMesh" and not nm.endswith("_static"):
                statics.append(path)
    return sorted(skels)[:limit], sorted(statics)


def scanned_meshes(root, find, skip, roots=None, limit=SCAN_VARIANTS):
    """scanned_skeletons as static meshes. A Megaplants tree is a skeletal mesh (its wind is its skeleton);
    each is copied once into a Nanite static mesh (static_copy) for the instanced trees. Where a kind has
    whole skeletal plants, their loose static parts (twigs, leaf cards) are never taken for the plant."""
    skels, statics = scanned_skeletons(root, find, skip, roots, limit)
    if skels:
        return sorted(static_copy(p) for p in skels if static_copy(p))
    return statics


# The scans' own working copies, in the git-ignored scan folder (Fab and Epic assets: never in git, never in /Game/Map).
SCAN_COPIES = "/Game/Megaplant_Library/_DIStatic"
_STATIC_COPIES = {}
_SCAN_PARTS = {}
_SCAN_MATS = {}


def scan_material(m):
    """A scan's material on our own copy of its master, usable by instanced Nanite meshes. The master
    (MA_Foliage_Trees) is the Procedural Vegetation Editor plugin's, in the engine's own folder: never changed there."""
    if m is None:
        return None
    path = m.get_path_name()
    if path.startswith(SCAN_COPIES):
        return m
    if path in _SCAN_MATS:
        return _SCAN_MATS[path]
    dest = SCAN_COPIES + "/Materials/" + m.get_name()
    if eal.does_asset_exist(dest):
        out = unreal.load_asset(dest)
    elif isinstance(m, unreal.MaterialInstanceConstant):
        parent = scan_material(m.get_editor_property("parent"))
        if parent is None:
            raise RuntimeError("%s has no parent material: is the ProceduralVegetationEditor plugin on?" % path)
        out = eal.duplicate_asset(path, dest)
        mel.set_material_instance_parent(out, parent)
        eal.save_loaded_asset(out)
    else:
        out = eal.duplicate_asset(path, dest)
        try_set(out, "used_with_nanite", True)
        try_set(out, "used_with_instanced_static_meshes", True)
        mel.recompile_material(out)
        eal.save_loaded_asset(out)
    if out.get_base_material().get_name() == "WorldGridMaterial":
        raise RuntimeError("%s draws as the engine's grid: its master material is missing" % path)
    _SCAN_MATS[path] = out
    return out


def scan_part(path, save=True, dest=None):
    """A Nanite static mesh of a skeletal mesh's own triangles (a tree's trunk, or one branch), in SCAN_COPIES."""
    if path in _SCAN_PARTS and dest is None:
        return _SCAN_PARTS[path]
    name = path.split(".")[-1]
    dest = dest or SCAN_COPIES + "/" + name + "_Static"
    if eal.does_asset_exist(dest):
        sm = unreal.load_asset(dest)
    else:
        src = unreal.load_asset(path)
        if src is None:
            raise RuntimeError("no mesh " + path)
        if isinstance(src, unreal.StaticMesh):
            sm = src
        else:
            dm = unreal.DynamicMesh()
            unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(
                src, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
            mats = [scan_material(m.get_editor_property("material_interface"))
                    for m in src.get_editor_property("materials")]
            opts = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
            try_set(opts, "enable_collision", False)
            try_set(opts, "enable_nanite", True)
            nanite = opts.get_editor_property("nanite_settings")
            try_set(nanite, "enabled", True)
            try_set(nanite, "shape_preservation", unreal.NaniteShapePreservation.VOXELIZE)
            try_set(opts, "nanite_settings", nanite)
            sm, _ = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dm, dest, opts)
            if not sm:
                raise RuntimeError("no static mesh made for " + path)
            slots = len(sm.get_editor_property("static_materials"))
            for i, m in enumerate(mats):
                if i < slots:
                    sm.set_material(i, m)
                else:
                    sm.add_material(m)
            if save:
                eal.save_loaded_asset(sm)
    if save and dest == SCAN_COPIES + "/" + name + "_Static":   # (a whole plant's trunk isn't a part: it becomes the plant)
        _SCAN_PARTS[path] = sm
    return sm


def bare_copy(static_path):
    """A scanned tree's bare winter model: its trunk and limbs (the skeletal mesh's own triangles, without the
    shoots its Nanite Assembly hangs on them), a Nanite static mesh beside its static copy. None if the static copy
    isn't one of static_copy's."""
    skel = next((k for k, v in _STATIC_COPIES.items() if v == static_path), None)
    if skel is None:
        return None
    name = skel.split(".")[-1]
    dest = SCAN_COPIES + "/" + name + "_Bare"
    if not eal.does_asset_exist(dest):
        scan_part(skel, True, dest)
        log("  %s: its bare winter model (trunk and limbs)" % name)
    return unreal.load_asset(dest)


def scan_branches(skel):
    """A Megaplant's branches: its parts' mesh paths, and {part index: [transform]}. They are its Nanite Assembly
    (the mesh itself is the bare trunk), which Python can only read as the settings' exported text."""
    text = skel.get_editor_property("nanite_settings").export_text()
    at = text.find("Nodes=")
    parts = re.findall(r'MeshObjectPath="([^"]+)"', text[:at])
    nodes = {}

    def numbers(seg, key, names, default):
        m = re.search(key + r"=\(([^)]*)\)", seg)
        if not m:
            return list(default)
        kv = dict(x.split("=") for x in m.group(1).split(","))
        return [float(kv.get(k, d)) for k, d in zip(names, default)]

    for seg in re.split(r"\(PartIndex=", text[at:])[1:]:
        if "BoneRelative" in seg:
            raise RuntimeError("a branch placed relative to a bone (not handled)")
        rot = numbers(seg, "Rotation", "XYZW", (0, 0, 0, 1))
        pos = numbers(seg, "Translation", "XYZ", (0, 0, 0))
        size = numbers(seg, "Scale3D", "XYZ", (1, 1, 1))
        nodes.setdefault(int(re.match(r"\d+", seg).group()), []).append(
            unreal.Transform(unreal.Vector(*pos), unreal.Quat(*rot).rotator(), unreal.Vector(*size)))
    return parts, nodes


def static_copy(skel_path):
    """A Megaplant (a skeletal trunk with its branches as a Nanite Assembly) as one Nanite static mesh the
    instanced trees can draw, made once in SCAN_COPIES; None, with a warning, if it can't be made (the game's
    own model stays: never a bare trunk). Needs r.Nanite.Foliage=1 and the NaniteAssemblyEditorUtils and
    ProceduralVegetationEditor plugins."""
    if skel_path in _STATIC_COPIES:
        return _STATIC_COPIES[skel_path]
    name = skel_path.split(".")[-1]
    dest = SCAN_COPIES + "/" + name + "_Static"
    out = mesh = None
    try:
        if not eal.does_asset_exist(dest):
            if not unreal.SystemLibrary.get_console_variable_int_value("r.Nanite.Foliage"):
                raise RuntimeError("r.Nanite.Foliage is off (Config/DefaultEngine.ini): its branches wouldn't be built")
            t0 = time.time()
            parts, nodes = scan_branches(unreal.load_asset(skel_path))
            branch = {i: scan_part(parts[i]) for i in nodes}
            mesh = scan_part(skel_path, save=False)
            if nodes:
                b = unreal.NaniteAssemblyStaticMeshBuilder.begin_edit_static_mesh_assembly_build(mesh)
                for i, at in nodes.items():
                    if not b.add_assembly_parts(branch[i], at):
                        raise RuntimeError("branch %s refused" % parts[i])
                if not b.finish_assembly_build():
                    raise RuntimeError("the assembly wasn't built")
            eal.save_loaded_asset(mesh)
            log("  %s: a Nanite static mesh of %d branches of %d kinds, %.0f s" % (
                name, sum(len(v) for v in nodes.values()), len(nodes), time.time() - t0))
        out = dest + "." + name + "_Static"
    except Exception as e:  # noqa: BLE001
        warn("couldn't copy %s to a static mesh: %s (Geometry Scripting offers: %s; the assembly builder: %s)" % (
            skel_path, e, ", ".join(n for n in dir(getattr(unreal, "GeometryScript_NewAssetUtils", None)) if "mesh" in n.lower()),
            "yes" if hasattr(unreal, "NaniteAssemblyStaticMeshBuilder") else "missing"))
        if mesh is not None:
            eal.delete_asset(dest)   # (the bare trunk, never saved)
    _STATIC_COPIES[skel_path] = out
    return out


def prepare_scans():
    """Every scan's static copy, made before a level is open: a big conifer takes minutes and gigabytes, so
    memory is emptied after each (a new blank level collects garbage there and then). The editor still grows to
    some 35 GB by the last (14 Dec, Si-Beast), so on a busy PC make them in a run of their own: DI_SCANS=only.
    Quick once they exist."""
    spec = scanned_spec()
    if not spec:
        return
    for section, root_key in (("trees", "root"), ("plants", "plantsRoot")):
        for e in spec.get(section, {}).values():
            if not e.get("find"):
                continue   # (an entry of Fab ids alone: static meshes, nothing to copy here)
            sk = [w.lower() for w in spec.get("skip", []) if w.lower() not in [x.lower() for x in e.get("allow", [])]]
            limit = PLANT_VARIANTS if section == "plants" else SCAN_VARIANTS
            for path in scanned_skeletons(spec[root_key], [w.lower() for w in e["find"]], sk, spec.get("alsoRoots", []), limit)[0]:
                name = path.split(".")[-1]
                if path in _STATIC_COPIES or eal.does_asset_exist(SCAN_COPIES + "/" + name + "_Static"):
                    continue
                static_copy(path)
                _SCAN_PARTS.clear()
                _SCAN_MATS.clear()
                unreal.EditorLoadingAndSavingUtils.new_blank_map(False)


GRASS_COPIES = SCAN_COPIES + "/Grass"
_GRASS_MATS = {}


def grass_textures(path):
    """The pictures Fab puts beside a Megascans plant ({BaseColor, Opacity, Normal, Roughness, Translucency, AO:
    path}), or {} when the colour and the cut-out aren't both there."""
    folder = path.split(".")[0].rsplit("/", 1)[0]
    out = {}
    for a in eal.list_assets(folder, False):
        a = a.split(".")[0]
        out[a.rsplit("_", 1)[-1]] = a
    if "BaseColor" in out and "Opacity" in out:
        return out
    # Fab's newer plants (18 Dec: Clovers, Cotton Grass, Bilberry...): the meshes in StaticMeshes, the pictures
    # in Textures beside it as T_<id>_4K_B (colour), _N (normal) and _ORT (opacity, roughness, translucency in
    # red, green, blue), with a material of Fab's own whose cut-out our instanced Nanite copy lost. A value may
    # be (picture, channel).
    if folder.endswith("/StaticMeshes"):
        new = {}
        for a in eal.list_assets(folder.rsplit("/", 1)[0] + "/Textures", False):
            a = a.split(".")[0]
            if "billboard" not in a.lower():
                new[a.rsplit("_", 1)[-1]] = a
        if "B" in new and "ORT" in new:
            out = {"BaseColor": new["B"], "Opacity": (new["ORT"], "r"), "Roughness": (new["ORT"], "g"),
                   "Translucency": (new["ORT"], "b")}
            if "N" in new:
                out["Normal"] = new["N"]
            return out
    return {}


def grass_chan(g, v, rgb=False):
    """A picture's channel for grass_material: v is a picture (its red, or its colour with rgb) or (picture, channel)."""
    if isinstance(v, tuple):
        c = v[1]
        return g.mask(grass_sample(g, v[0]), r=c == "r", g=c == "g", b=c == "b", al=c == "a")
    return g.mask(grass_sample(g, v), r=True, g=rgb, b=rgb)


def hidden_material():
    """A material that draws nothing: for the billboard cards Fab's newer plants carry as a second section (for a
    far view we draw with our own far plants), which showed near as flat dark squares (18 Dec)."""
    if "hidden" in _GRASS_MATS:
        return _GRASS_MATS["hidden"]
    m = fresh("M_DIHidden", GRASS_COPIES, unreal.Material, unreal.MaterialFactoryNew())
    g = Graph(m)
    foliage_flags(m)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mel.connect_material_property(g.const(0.0), "", unreal.MaterialProperty.MP_OPACITY_MASK)
    try_set(m, "cast_shadow_as_masked", True)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    _GRASS_MATS["hidden"] = m
    return m


def grass_sample(g, path):
    """A texture sample with the sampler type its texture needs (the wrong one doesn't compile)."""
    t = unreal.load_asset(path)
    c = t.get_editor_property("compression_settings")
    srgb = bool(t.get_editor_property("srgb"))
    C, S = unreal.TextureCompressionSettings, unreal.MaterialSamplerType
    if c == C.TC_NORMALMAP:
        kind = "NORMAL"
    elif c == C.TC_MASKS:
        kind = "MASKS"
    elif c == C.TC_GRAYSCALE:
        kind = "GRAYSCALE" if srgb else "LINEAR_GRAYSCALE"
    elif c == C.TC_ALPHA:
        kind = "ALPHA"
    else:
        kind = "COLOR" if srgb else "LINEAR_COLOR"
    if t.get_editor_property("virtual_texture_streaming"):
        kind = "VIRTUAL_" + kind
    return g.node(unreal.MaterialExpressionTextureSample, texture=t, sampler_type=getattr(S, "SAMPLERTYPE_" + kind))


# Fab's newer plants by their Megascans id (a word in the path): a tint on the scan's own colour, the most of the
# ground's colour the plant takes at its roots (the rest have 0.6, right for a grass that grows out of the sward but
# not for a leaf 5 cm up), and the light it lets through (the rest LEAF_THROUGH, a thin blade's yellow). (19 Dec) The clovers were lost in the pasture's yellow green.
GRASS_LOOK = {
    "rbdjz": ((0.45, 0.72, 0.85), 0.2, (0.2, 0.42, 0.2)),
    "rbpof": ((0.45, 0.72, 0.85), 0.2, (0.2, 0.42, 0.2)),
}
PALE_MOST = 0.4                          # white heads (cotton grass): brighter than a leaf may be...
PALE_THROUGH = (0.2, 0.2, 0.2)           # ...and passing less, all colours alike: together under 0.5 still


def grass_material(path):
    """A material for a Megascans grass, which comes from Fab with its pictures but none (14 Dec): its colour cut
    out by its opacity, taking the ground's colour at the roots and with distance, the wind, the wet and the
    leaves' energy cap as the game's own plants do (foliage_material). Made in the git-ignored scan folder."""
    folder = path.split(".")[0].rsplit("/", 1)[0]
    if folder in _GRASS_MATS:
        return _GRASS_MATS[folder]
    tex = grass_textures(path)
    # (Fab's newer plants keep their meshes in a folder called StaticMeshes, every one of them: named by the folder
    # above it, <id>_tier_1. 19 Dec: as M_StaticMeshes they all wore the last one's pictures, the cotton grass the clover's.)
    parts = folder.split("/")
    name = parts[-2] if parts[-1] == "StaticMeshes" else parts[-1]
    m = fresh("M_" + name, GRASS_COPIES, unreal.Material, unreal.MaterialFactoryNew())
    g = Graph(m)
    foliage_flags(m)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("opacity_mask_clip_value", 0.33)
    P = unreal.MaterialProperty
    pir = g.node(unreal.MaterialExpressionPerInstanceRandom)
    # How far up the plant (m): its own height, as a scan's UVs are its picture's (our plants keep it in UV y).
    local = g.node(unreal.MaterialExpressionTransformPosition)
    local.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    local.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE)
    g.link(g.node(unreal.MaterialExpressionWorldPosition), local)
    h = g.op(unreal.MaterialExpressionMax, g.k(g.mask(local, b=True), 0.01), g.const(0.0))
    own = grass_chan(g, tex["BaseColor"], rgb=True)
    fab = isinstance(tex["Opacity"], tuple)      # (Fab's newer plants, their light passing in one channel)
    tint, roots, through = next((v for k, v in GRASS_LOOK.items() if k in path.lower()), ((1.0, 1.0, 1.0), 0.6, LEAF_THROUGH))
    if tint != (1.0, 1.0, 1.0):
        own = g.mul(own, g.const(tint))
    base = g.mul(own, g.lerp(g.const((0.86, 0.9, 0.8)), g.const((1.12, 1.06, 0.92)), pir))
    s = ground_colour(m)
    root = g.op(unreal.MaterialExpressionSaturate, g.op(unreal.MaterialExpressionDivide, h, const_b=0.2))
    d = g.k(g.k(g.node(unreal.MaterialExpressionPixelDepth), -2500.0, unreal.MaterialExpressionAdd), 1.0 / 7500.0)
    far = g.op(unreal.MaterialExpressionSaturate, d)
    share = g.lerp(g.const(roots), g.const(min(roots, 0.15)), root)
    most, passes = g.const((LEAF_MOST, LEAF_MOST, LEAF_MOST)), g.const(through)
    if fab:
        # The white parts, by their darkest channel: whiter than a leaf, and no yellow light through them.
        dark = g.op(unreal.MaterialExpressionMin, g.op(unreal.MaterialExpressionMin, g.mask(own, r=True), g.mask(own, g=True)), g.mask(own, b=True))
        pale = g.op(unreal.MaterialExpressionSaturate, g.k(g.k(dark, -0.22, unreal.MaterialExpressionAdd), 6.0))
        most = g.lerp(most, g.const((PALE_MOST,) * 3), pale)
        passes = g.lerp(passes, g.const(PALE_THROUGH), pale)
        share = g.mul(share, g.op(unreal.MaterialExpressionOneMinus, pale))
    base = g.lerp(base, s, g.lerp(share, g.const(GROUND_FAR), far))
    base = wet_darken(g, base, "Wetness")
    base = g.op(unreal.MaterialExpressionMin, base, most)
    through = base
    if fab:
        # (One channel says how MUCH passes, not its colour: used as a colour, with LEAF_THROUGH, every leaf and
        # every white head glowed the same yellow, 18 Dec. The leaf's own colour, by that much.)
        t = g.op(unreal.MaterialExpressionSaturate, g.k(grass_chan(g, tex["Translucency"]), 1.5))
        through = g.lerp(g.mul(base, t), base, far)
    elif "Translucency" in tex:
        t = grass_chan(g, tex["Translucency"], rgb=not isinstance(tex["Translucency"], tuple))
        through = g.lerp(g.op(unreal.MaterialExpressionMin, t, most), base, far)
    mel.connect_material_property(base, "", P.MP_BASE_COLOR)
    mel.connect_material_property(g.mul(through, passes), "", P.MP_SUBSURFACE_COLOR)
    mel.connect_material_property(grass_chan(g, tex["Opacity"]), "", P.MP_OPACITY_MASK)
    if "AO" in tex:
        mel.connect_material_property(grass_chan(g, tex["AO"]), "", P.MP_AMBIENT_OCCLUSION)
    dry = grass_chan(g, tex["Roughness"]) if "Roughness" in tex else g.const(0.9)
    dry = g.op(unreal.MaterialExpressionMax, dry, g.const(0.6))
    mel.connect_material_property(g.lerp(dry, g.k(dry, 0.82), wp(g, "Wetness")), "", P.MP_ROUGHNESS)
    mel.connect_material_property(g.const(0.1), "", P.MP_SPECULAR)
    try_set(m, "tangent_space_normal", False)
    if "Normal" in tex:
        own = g.node(unreal.MaterialExpressionTransform)
        own.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT)
        own.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        g.link(grass_chan(g, tex["Normal"], rgb=True), own)
    else:
        own = g.node(unreal.MaterialExpressionVertexNormalWS)
    mel.connect_material_property(g.lerp(g.const((0.0, 0.0, 1.0)), own, g.const(BLADE_NORMAL)), "", P.MP_NORMAL)
    mel.connect_material_property(foliage_wind(g, h, pir), "", P.MP_WORLD_POSITION_OFFSET)
    try_set(m, "max_world_position_offset_displacement", 30.0)
    mel.recompile_material(m)
    estate_library().must_compile(m)
    eal.save_loaded_asset(m)
    _GRASS_MATS[folder] = m
    return m


def grass_copy(path):
    """Our own Nanite copy of a scanned grass, wearing grass_material."""
    name = path.split(".")[-1]
    dest = GRASS_COPIES + "/" + name
    mat = grass_material(path)
    mesh = unreal.load_asset(dest) if eal.does_asset_exist(dest) else eal.duplicate_asset(path, dest)
    if mesh is None:
        raise RuntimeError("couldn't copy the grass " + path)
    plant_nanite(mesh, material=mat)
    src = unreal.load_asset(path)
    for i, slot in enumerate(src.get_editor_property("static_materials")):
        own = slot.get_editor_property("material_interface")
        bill = own is not None and "billboard" in own.get_name().lower()
        mesh.set_material(i, hidden_material() if bill else mat)
    eal.save_loaded_asset(mesh)
    e = mesh.get_bounds().box_extent
    log("  grass %s: %.0f x %.0f x %.0f cm, %d triangles" % (name, 2 * e.x, 2 * e.y, 2 * e.z, mesh.get_num_triangles(0)))
    return mesh


PLANT_COPIES = SCAN_COPIES + "/Plants"
PVE_MASTER = "/ProceduralVegetationEditor/SampleAssets/Materials/MasterMaterials/MA_Foliage_Trees"
# Every attribute the master hands on (BreakMaterialAttributes' outputs and MakeMaterialAttributes' inputs).
ATTRS = ("BaseColor", "Metallic", "Specular", "Roughness", "Anisotropy", "EmissiveColor", "Opacity", "OpacityMask",
         "Normal", "Tangent", "WorldPositionOffset", "SubsurfaceColor", "ClearCoat", "ClearCoatRoughness",
         "AmbientOcclusion", "Refraction", "PixelDepthOffset", "ShadingModel", "Displacement")
_PLANT = {}


def plant_master():
    """MA_DIPlant: a copy of the Procedural Vegetation Editor's foliage master (never changed in the engine's
    folder) with its attributes taken apart and put back with the game's own plants' far look: from 25 m to 100 m
    the colour melts into the ground's (ground_colour, GROUND_FAR of it by 100 m, the roots more), lit more and more
    as the ground is (the normal turned up), and the leaves' energy cap (LEAF_MOST, LEAF_THROUGH). (16 Dec) The
    scanned bulrush, reed, bracken and heather wore the master as it is: dark upright dots over the far fields,
    their own colour and their thin blades' own normals at 300 m, where the grass beside them had melted away."""
    if "master" in _PLANT:
        return _PLANT["master"]
    dest = PLANT_COPIES + "/Materials/MA_DIPlant"
    if eal.does_asset_exist(dest):
        eal.delete_asset(dest)
    m = eal.duplicate_asset(PVE_MASTER, dest)
    if m is None:
        raise RuntimeError("couldn't copy %s: is the ProceduralVegetationEditor plugin on?" % PVE_MASTER)
    try_set(m, "used_with_nanite", True)
    try_set(m, "used_with_instanced_static_meshes", True)
    P = unreal.MaterialProperty
    src = mel.get_material_property_input_node(m, P.MP_MATERIAL_ATTRIBUTES)
    src_out = mel.get_material_property_input_node_output_name(m, P.MP_MATERIAL_ATTRIBUTES) if src else ""
    if src is None or not m.get_editor_property("use_material_attributes"):
        raise RuntimeError("%s doesn't hand on material attributes: its far look can't be added" % PVE_MASTER)
    g = Graph(m)
    g.y = 6000
    brk = g.node(unreal.MaterialExpressionBreakMaterialAttributes, 2400)
    g.link(src, brk, "", src_out)
    mk = g.node(unreal.MaterialExpressionMakeMaterialAttributes, 3400)
    swap = {}
    # How far up the plant (m), as grass_material: its roots take more of the ground.
    local = g.node(unreal.MaterialExpressionTransformPosition)
    local.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    local.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE)
    g.link(g.node(unreal.MaterialExpressionWorldPosition), local)
    h = g.op(unreal.MaterialExpressionMax, g.k(g.mask(local, b=True), 0.01), g.const(0.0))
    root = g.op(unreal.MaterialExpressionSaturate, g.op(unreal.MaterialExpressionDivide, h, const_b=0.2))
    d = g.k(g.k(g.node(unreal.MaterialExpressionPixelDepth), -2500.0, unreal.MaterialExpressionAdd), 1.0 / 7500.0)
    far = g.op(unreal.MaterialExpressionSaturate, d)
    base = g.op(unreal.MaterialExpressionMin, brk, g.const((LEAF_MOST,) * 3), a_out="BaseColor")
    s = ground_colour(m)
    base = g.lerp(base, s, g.lerp(g.lerp(g.const(0.6), g.const(0.0), root), g.const(GROUND_FAR), far))
    base = wet_darken(g, base, "Wetness")
    swap["BaseColor"] = g.op(unreal.MaterialExpressionMin, base, g.const((LEAF_MOST,) * 3))
    sss = g.op(unreal.MaterialExpressionMin, brk, g.const((LEAF_MOST,) * 3), a_out="SubsurfaceColor")
    swap["SubsurfaceColor"] = g.lerp(sss, g.mul(swap["BaseColor"], g.const(LEAF_THROUGH)), far)
    # Straight up, in the tangent space the master's normal is in, more of it with distance.
    up = g.node(unreal.MaterialExpressionTransform)
    up.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
    up.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
    g.link(g.const((0.0, 0.0, 1.0)), up)
    nrm = g.node(unreal.MaterialExpressionLinearInterpolate, 2800)
    g.link(brk, nrm, "A", "Normal")
    g.link(up, nrm, "B")
    g.link(g.k(far, 1.0 - BLADE_NORMAL), nrm, "Alpha")
    swap["Normal"] = nrm
    # (And lit as the game's own plants are far off: no occlusion of their own, matt, little specular. Their own
    # normals alone left them 0.24 of the field's brightness under cloud, against 0.30 for the grass round them.)
    for a, v in (("AmbientOcclusion", 1.0), ("Roughness", 0.92), ("Specular", 0.1)):
        e = g.node(unreal.MaterialExpressionLinearInterpolate, 2800)
        g.link(brk, e, "A", a)
        g.link(g.const(v), e, "B")
        g.link(far, e, "Alpha")
        swap[a] = e
    for a in ATTRS:
        if a in swap:
            g.link(swap[a], mk, a)
        elif not mel.connect_material_expressions(brk, a, mk, a):
            warn("MA_DIPlant: attribute %s not handed on" % a)
    mel.connect_material_property(mk, "", P.MP_MATERIAL_ATTRIBUTES)
    mel.recompile_material(m)
    estate_library().must_compile(m)
    eal.save_loaded_asset(m)
    _PLANT["master"] = m
    return m


# ---- Our own larch (Tools/map/ue_pve_larch.py shapes it in the Procedural Vegetation Editor) -----------

LARCH_COPIES = SCAN_COPIES + "/Larch"
# The needles' seasons, on the scan's own needle picture (its brightness kept, its colour replaced): a soft
# blue-grey-green in summer, a fresh bright green as they flush in spring, gold to russet in autumn (a little
# different per tree). In winter the trees are their own bare model (bare_copy: the trunk and limbs, no shoots),
# drawn while the leaves are down as the broadleaves' are. (The needles stay opaque, as the scan's are: a masked
# drop a tuft at a time would make every larch's needles masked all year, dear in Nanite for 223,000 trees.)
LARCH_COLOUR_HLSL = """float l = dot(Base, float3(0.3, 0.59, 0.11));
float3 c = l * float3(0.62, 0.86, 0.74) / 0.774 * Gain;
c = lerp(c, l * float3(0.72, 1.0, 0.36) / 0.846 * Gain * 1.25, saturate(Fresh) * 0.8);
float h = frac(sin(dot(floor(Pos / 600.0), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float3 gold = lerp(float3(0.85, 0.58, 0.12), float3(0.80, 0.40, 0.08), h);
c = lerp(c, gold * (l / 0.61) * Gain * 1.7, saturate(Turn * (0.8 + 0.4 * h)));
return c;
"""
_LARCH = {}


def larch_master():
    """MA_DILarch: a copy of the Procedural Vegetation Editor's foliage master (never changed in the engine's
    folder) with the needles' colour taken over by the seasons (LARCH_COLOUR_HLSL) and the leaves' energy cap (LEAF_MOST, LEAF_THROUGH: albedo plus transmission under about 0.5)."""
    if "master" in _LARCH:
        return _LARCH["master"]
    dest = LARCH_COPIES + "/Materials/MA_DILarch"
    if eal.does_asset_exist(dest):
        eal.delete_asset(dest)
    m = eal.duplicate_asset(PVE_MASTER, dest)
    if m is None:
        raise RuntimeError("couldn't copy %s: is the ProceduralVegetationEditor plugin on?" % PVE_MASTER)
    try_set(m, "used_with_nanite", True)
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "used_with_skeletal_mesh", True)
    P = unreal.MaterialProperty
    src = mel.get_material_property_input_node(m, P.MP_MATERIAL_ATTRIBUTES)
    src_out = mel.get_material_property_input_node_output_name(m, P.MP_MATERIAL_ATTRIBUTES) if src else ""
    if src is None or not m.get_editor_property("use_material_attributes"):
        raise RuntimeError("%s doesn't hand on material attributes: the larch's seasons can't be added" % PVE_MASTER)
    g = Graph(m)
    g.y = 6000
    brk = g.node(unreal.MaterialExpressionBreakMaterialAttributes, 2400)
    g.link(src, brk, "", src_out)
    mk = g.node(unreal.MaterialExpressionMakeMaterialAttributes, 3400)
    O = unreal.CustomMaterialOutputType
    gain = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="LarchGain", default_value=1.35)
    c = g.custom(LARCH_COLOUR_HLSL, ("Base", "Fresh", "Turn", "Pos", "Gain"), O.CMOT_FLOAT3)
    g.link(brk, c, "Base", "BaseColor")
    for src_, pin in ((wp(g, "LeafFresh"), "Fresh"), (wp(g, "LeafTurn"), "Turn"),
                      (g.node(unreal.MaterialExpressionObjectPositionWS), "Pos"), (gain, "Gain")):
        g.link(src_, c, pin)
    base = wet_darken(g, c, "WetForest")
    base = g.op(unreal.MaterialExpressionMin, base, g.const((LEAF_MOST,) * 3))
    swap = {"BaseColor": base,
            "SubsurfaceColor": g.mul(g.mul(base, g.const(LEAF_THROUGH)), wp(g, "LeafGlow"))}
    for a in ATTRS:
        if a in swap:
            g.link(swap[a], mk, a)
        elif not mel.connect_material_expressions(brk, a, mk, a):
            warn("MA_DILarch: attribute %s not handed on" % a)
    mel.connect_material_property(mk, "", P.MP_MATERIAL_ATTRIBUTES)
    mel.recompile_material(m)
    estate_library().must_compile(m)
    eal.save_loaded_asset(m)
    _LARCH["master"] = m
    return m


def larch_needles(mi):
    """The larch's needle material: a copy of a scan's needle instance (every value it draws with, its parents'
    included) on larch_master."""
    key = mi.get_path_name()
    if key not in _LARCH:
        _LARCH[key] = leaves_onto(mi, larch_master(), LARCH_COPIES + "/Materials/" + mi.get_name().replace("Norway_Spruce", "DI_Larch"))
    return _LARCH[key]


def leaves_onto(mi, master, dest):
    """A copy, at `dest`, of a scan's leaf instance (every value it draws with, its parents' included) on `master`."""
    if eal.does_asset_exist(dest):
        eal.delete_asset(dest)
    out = eal.duplicate_asset(mi.get_path_name(), dest)
    vals = [(n, mel.get_material_instance_scalar_parameter_value(mi, n)) for n in mel.get_scalar_parameter_names(mi)]
    vecs = [(n, mel.get_material_instance_vector_parameter_value(mi, n)) for n in mel.get_vector_parameter_names(mi)]
    texs = [(n, mel.get_material_instance_texture_parameter_value(mi, n)) for n in mel.get_texture_parameter_names(mi)]
    mel.set_material_instance_parent(out, master)
    for n, v in vals:
        mel.set_material_instance_scalar_parameter_value(out, n, v)
    for n, v in vecs:
        mel.set_material_instance_vector_parameter_value(out, n, v)
    for n, v in texs:
        if v is not None:
            mel.set_material_instance_texture_parameter_value(out, n, v)
    mel.update_material_instance(out)
    eal.save_loaded_asset(out)
    return out


# ---- Our own shrubs (Tools/map/ue_pve_shrubs.py grows them in the Procedural Vegetation Editor) ---------

SHRUB_COPIES = SCAN_COPIES + "/Shrubs"
# Gorse, broom, juniper and bramble: the scan's own leaf picture, its brightness kept and its colour the shrub's.
# Flowers are yellow flecks, one cell of the plant in so many (BloomYear all year, BloomSpring more while the trees'
# leaves are fresh, mid-April to late June: when gorse and broom are out), melting to their mean colour far off, where a
# fleck is smaller than a pixel. (Whole numbers pick the cells: a sine this far from the map's middle runs out of
# precision, and juniper, with no flowers, came out with some.) Alpha: how much of the pixel is flower.
SHRUB_COLOUR_HLSL = """float l = dot(Base, float3(0.3, 0.59, 0.11));
float3 c = l * Leaf / max(dot(Leaf, float3(0.3, 0.59, 0.11)), 0.01) * Gain;
float plant = frac(sin(dot(floor(Object / 50.0), float3(12.9898, 78.233, 37.719))) * 43758.5453);
c *= 0.88 + 0.24 * plant;
float bloom = saturate((BloomYear + BloomSpring * saturate(Fresh)) * (0.4 + 1.2 * plant));
float3 cell = floor(Pos / 3.5);
uint3 q = uint3(cell - 1024.0 * floor(cell / 1024.0));
uint n = (q.x * 73856093u) ^ (q.y * 19349663u) ^ (q.z * 83492791u);
n = (n ^ (n >> 13)) * 1274126177u;
float h = float((n >> 8) & 65535u) / 65536.0;
float f = lerp(h < bloom ? 1.0 : 0.0, bloom * 0.65, saturate((Dist - 1200.0) / 2500.0));
return float4(lerp(c, Flower * (0.75 + 0.5 * saturate(l * 3.0)), f), f);
"""
# kind: leaf colour (linear), gain, flowers all the year, flowers more in spring
SHRUB_LOOK = {"gorse": ((0.062, 0.105, 0.030), 0.85, 0.04, 0.30), "broom": ((0.075, 0.150, 0.034), 1.0, 0.0, 0.34),
              "juniper": ((0.052, 0.092, 0.058), 0.75, 0.0, 0.0), "bramble": ((0.060, 0.125, 0.032), 1.0, 0.0, 0.0)}
FLOWER_YELLOW = (0.58, 0.37, 0.012)
FLOWER_MOST, FLOWER_THROUGH = 0.6, (0.15, 0.13, 0.02)
_SHRUB = {}


def shrub_master():
    """MA_DIShrub: a copy of the Procedural Vegetation Editor's foliage master with the leaves' colour and flowers
    taken over (SHRUB_COLOUR_HLSL) and the leaves' energy cap (LEAF_MOST, LEAF_THROUGH; petals are brighter, and let
    little through)."""
    if "master" in _SHRUB:
        return _SHRUB["master"]
    dest = SHRUB_COPIES + "/Materials/MA_DIShrub"
    if eal.does_asset_exist(dest):
        eal.delete_asset(dest)
    m = eal.duplicate_asset(PVE_MASTER, dest)
    if m is None:
        raise RuntimeError("couldn't copy %s: is the ProceduralVegetationEditor plugin on?" % PVE_MASTER)
    for u in ("used_with_nanite", "used_with_instanced_static_meshes", "used_with_skeletal_mesh"):
        try_set(m, u, True)
    P = unreal.MaterialProperty
    src = mel.get_material_property_input_node(m, P.MP_MATERIAL_ATTRIBUTES)
    src_out = mel.get_material_property_input_node_output_name(m, P.MP_MATERIAL_ATTRIBUTES) if src else ""
    if src is None or not m.get_editor_property("use_material_attributes"):
        raise RuntimeError("%s doesn't hand on material attributes: the shrubs' colours can't be added" % PVE_MASTER)
    g = Graph(m)
    g.y = 6000
    brk = g.node(unreal.MaterialExpressionBreakMaterialAttributes, 2400)
    g.link(src, brk, "", src_out)
    mk = g.node(unreal.MaterialExpressionMakeMaterialAttributes, 3400)

    def number(name, v):
        return g.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=v)

    leaf = g.node(unreal.MaterialExpressionVectorParameter, parameter_name="ShrubLeaf", default_value=unreal.LinearColor(0.06, 0.12, 0.035, 1.0))
    pos = g.node(unreal.MaterialExpressionWorldPosition)   # (where the twig stands at rest: its flowers stay on it in the wind)
    pos.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    c = g.custom(SHRUB_COLOUR_HLSL, ("Base", "Leaf", "Gain", "BloomYear", "BloomSpring", "Fresh", "Pos", "Object", "Dist", "Flower"),
                 unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    g.link(brk, c, "Base", "BaseColor")
    for src_, pin in ((g.mask(leaf, r=True, g=True, b=True), "Leaf"), (number("ShrubGain", 1.0), "Gain"), (number("BloomYear", 0.0), "BloomYear"),
                      (number("BloomSpring", 0.0), "BloomSpring"), (wp(g, "LeafFresh"), "Fresh"), (pos, "Pos"),
                      (g.node(unreal.MaterialExpressionObjectPositionWS), "Object"), (g.node(unreal.MaterialExpressionPixelDepth), "Dist"),
                      (g.const(FLOWER_YELLOW), "Flower")):
        g.link(src_, c, pin)
    petal = g.mask(c, al=True)
    base = wet_darken(g, g.mask(c, r=True, g=True, b=True), "Wetness")
    base = g.op(unreal.MaterialExpressionMin, base, g.lerp(g.const((LEAF_MOST,) * 3), g.const((FLOWER_MOST,) * 3), petal))
    through = g.lerp(g.const(LEAF_THROUGH), g.const(FLOWER_THROUGH), petal)
    swap = {"BaseColor": base, "SubsurfaceColor": g.mul(g.mul(base, through), wp(g, "LeafGlow"))}
    for a in ATTRS:
        if a in swap:
            g.link(swap[a], mk, a)
        elif not mel.connect_material_expressions(brk, a, mk, a):
            warn("MA_DIShrub: attribute %s not handed on" % a)
    mel.connect_material_property(mk, "", P.MP_MATERIAL_ATTRIBUTES)
    mel.recompile_material(m)
    estate_library().must_compile(m)
    eal.save_loaded_asset(m)
    _SHRUB["master"] = m
    return m


def shrub_leaves(mi, kind):
    """The shrub `kind`'s leaf material: a scan's leaf instance on shrub_master in SHRUB_LOOK's colours."""
    key = (mi.get_path_name(), kind)
    if key not in _SHRUB:
        out = leaves_onto(mi, shrub_master(), "%s/Materials/MI_DI_%s_%s" % (SHRUB_COPIES, kind.capitalize(), mi.get_name()[3:]))
        leaf, gain, year, spring = SHRUB_LOOK[kind]
        mel.set_material_instance_vector_parameter_value(out, "ShrubLeaf", unreal.LinearColor(*leaf, 1.0))
        for n, v in (("ShrubGain", gain), ("BloomYear", year), ("BloomSpring", spring)):
            mel.set_material_instance_scalar_parameter_value(out, n, v)
        mel.update_material_instance(out)
        eal.save_loaded_asset(out)
        _SHRUB[key] = out
    return _SHRUB[key]


def plant_copy(path):
    """Our own copy of a scanned plant that comes with a material of its own (the Megaplants: bulrush, reed,
    bracken, heather), each slot's instance copied onto plant_master. In the git-ignored scan folder."""
    if path in _PLANT:
        return _PLANT[path]
    name = path.split(".")[-1]
    dest = PLANT_COPIES + "/" + name
    src = unreal.load_asset(path)
    mesh = unreal.load_asset(dest) if eal.does_asset_exist(dest) else eal.duplicate_asset(path, dest)
    if mesh is None:
        raise RuntimeError("couldn't copy the plant " + path)
    master = plant_master()
    for i, slot in enumerate(src.get_editor_property("static_materials")):
        mi = slot.get_editor_property("material_interface")
        if not isinstance(mi, unreal.MaterialInstanceConstant) or mi.get_base_material().get_name() == "MA_DIShrub":
            continue   # (our grown shrubs' leaves: colours of their own, and tall enough to stand out far off)
        mdest = PLANT_COPIES + "/Materials/" + mi.get_name()
        out = unreal.load_asset(mdest) if eal.does_asset_exist(mdest) else eal.duplicate_asset(mi.get_path_name(), mdest)
        # (Every value the scan's instance draws with, its parents' included, set on the copy: an instance of an
        # instance would otherwise lose what its own parent set when it's put straight onto the master.)
        vals = [(n, mel.get_material_instance_scalar_parameter_value(mi, n)) for n in mel.get_scalar_parameter_names(mi)]
        vecs = [(n, mel.get_material_instance_vector_parameter_value(mi, n)) for n in mel.get_vector_parameter_names(mi)]
        texs = [(n, mel.get_material_instance_texture_parameter_value(mi, n)) for n in mel.get_texture_parameter_names(mi)]
        mel.set_material_instance_parent(out, master)
        for n, v in vals:
            mel.set_material_instance_scalar_parameter_value(out, n, v)
        for n, v in vecs:
            mel.set_material_instance_vector_parameter_value(out, n, v)
        for n, v in texs:
            if v is not None:
                mel.set_material_instance_texture_parameter_value(out, n, v)
        mel.update_material_instance(out)
        eal.save_loaded_asset(out)
        mesh.set_material(i, out)
    eal.save_loaded_asset(mesh)
    log("  plant %s: on %s" % (name, master.get_name()))
    _PLANT[path] = mesh
    return mesh


def drawable(path):
    """Whether a scan has a real material in every slot. Megascans' grasses come from Fab without one (Torque Shed
    gives them its own): they'd draw as the engine's grid, so the game's own plant stays (14 Dec)."""
    mesh = unreal.load_asset(path)
    slots = [m.get_editor_property("material_interface") for m in mesh.get_editor_property("static_materials")] if mesh else []
    for m in slots or [None]:
        base = m.get_base_material() if m is not None else None
        if base is None or base.get_name() in ("WorldGridMaterial", "DefaultMaterial"):
            warn("scan %s has no material of its own: the game's own model stays" % path.split(".")[-1])
            return False
    return True


ROCK_COPIES = SCAN_COPIES + "/Rocks"
BARRIER_COPIES = SCAN_COPIES + "/Barriers"


def rock_copy(path, into=None):
    """Our own copy of a scanned rock (in the git-ignored scan folder; `into` another folder there, for the walls
    and posts), its material a copy that instances can use (Fab's masters lack the Nanite and instanced usage:
    the game would draw the engine's grey default instead, 16 Dec). The mossy Megascans come from Fab with their fuzz texture (T_*_F) beside them but not connected, so
    the copy's material is given it (the parameter FuzzTexture of M_MS_Base_Fuzz)."""
    name = path.split(".")[-1]
    dest = (into or ROCK_COPIES) + "/" + name
    folder = path.split(".")[0].rsplit("/StaticMeshes/", 1)[0] + "/Textures"
    src = unreal.load_asset(path)
    mesh = unreal.load_asset(dest) if eal.does_asset_exist(dest) else eal.duplicate_asset(path, dest)
    if mesh is None:
        raise RuntimeError("couldn't copy the rock " + path)
    fuzz = [a.split(".")[0] for a in eal.list_assets(folder, False)] if eal.does_directory_exist(folder) else []
    fuzz = sorted(a for a in fuzz if a.lower().endswith("_f"))
    said = "plain"
    for i, slot in enumerate(src.get_editor_property("static_materials")):
        m = scan_material(slot.get_editor_property("material_interface"))
        names = [str(n) for n in mel.get_texture_parameter_names(m)] if m else []
        if fuzz and "FuzzTexture" in names:
            mel.set_material_instance_texture_parameter_value(m, "FuzzTexture", unreal.load_asset(fuzz[0]))
            mel.update_material_instance(m)
            eal.save_loaded_asset(m)
            got = mel.get_material_instance_texture_parameter_value(m, "FuzzTexture")
            said = "fuzz " + (got.get_name() if got else "NOT SET")
        mesh.set_material(i, m)
    nanite = mesh.get_editor_property("nanite_settings")
    if not nanite.get_editor_property("enabled"):
        nanite.set_editor_property("enabled", True)
        mesh.set_editor_property("nanite_settings", nanite)
    eal.save_loaded_asset(mesh)
    e = mesh.get_bounds().box_extent
    log("  rock %s: %.0f x %.0f x %.0f cm, %s" % (name, 2 * e.x, 2 * e.y, 2 * e.z, said))
    return dest + "." + name


def is_rock(path):
    """Whether a scan stands up as a rock. Some Megascans "rocks" are patches of stony ground, a tenth as tall as
    they're wide: set down as a single stone they'd be a slab, or sunk out of sight on a slope."""
    e = unreal.load_asset(path).get_bounds().box_extent
    if e.z >= 0.2 * max(e.x, e.y):
        return True
    log("  scan %s is a patch of ground (%.0f x %.0f x %.0f cm), not a rock: left out" % (
        path.split(".")[-1], 2 * e.x, 2 * e.y, 2 * e.z))
    return False


def rock_fit(scan, own, scale):
    """A scanned rock's scale to fill the place of ours: by overall size (the mean of all three ways)."""
    a, b = scan.get_bounds().box_extent, own.get_bounds().box_extent
    return float(scale) * ((b.x * b.y * b.z) / max(a.x * a.y * a.z, 1e-3)) ** (1.0 / 3.0)


def lies(path):
    """Whether a scanned trunk or log lies along the ground (longer than it is tall), as a fallen one must."""
    e = unreal.load_asset(path).get_bounds().box_extent
    if e.z <= max(e.x, e.y):
        return True
    warn("dead wood scan %s stands upright (%.0f cm tall, %.0f long): left out" % (
        path.split(".")[-1], 2 * e.z, 2 * max(e.x, e.y)))
    return False


SCREE_SPREAD = 2.5   # a scanned scree patch spreads this many times as wide as our heap (flat: a spread, not a pile)


def patch_fit(scan, own, scale):
    """A scanned patch of stony ground's scale to cover the ground ours does: by its width, not its bulk (a patch
    is a tenth as tall as it is wide; by bulk it would sprawl far past the stones the wheels climb)."""
    a, b = scan.get_bounds().box_extent, own.get_bounds().box_extent
    return float(scale) * SCREE_SPREAD * max(b.x, b.y) / max(a.x, a.y, 1e-3)


def foot(mesh):
    """cm, a mesh's lowest point from its own origin."""
    b = mesh.get_bounds()
    return float(b.origin.z) - float(b.box_extent.z)


def mesh_height(mesh):
    """cm, the mesh's own bounding box height (before any instance scale)."""
    try:
        b = mesh.get_bounds()
        return float(b.box_extent.z) * 2.0
    except Exception:  # noqa: BLE001
        bb = mesh.get_bounding_box()
        return float(bb.max.z - bb.min.z)


def scanned_one(pick, nm, meshes, frame, section, hug=False):
    """One scan for the game model `nm`: (our copy of it, its fit), or None if no material could be made."""
    if section == "plants" and grass_textures(pick):
        try:
            scan = grass_copy(pick)
        except Exception as e:  # noqa: BLE001
            warn("no material made for %s (%s): the game's own plant stays" % (pick.split(".")[-1], e))
            return None
    elif section == "plants" and "/Fab/Megascans/" in pick:
        # A Megascans scan with a material of its own: a stone or branch among the plants (the litter), or one of
        # Fab's newer plants (18 Dec: Bilberry, Cotton Grass, Clovers...; their instances are Fab's foliage master,
        # whose parameters the leaf master doesn't share). Our copy, its own material made usable by instances.
        scan = unreal.load_asset(rock_copy(pick, into=PLANT_COPIES + "/Megascans"))
    elif section == "plants":
        try:
            scan = plant_copy(pick)
        except Exception as e:  # noqa: BLE001
            warn("no far look for %s (%s): it draws in its own material" % (pick.split(".")[-1], e))
            scan = unreal.load_asset(pick)
    else:
        scan = unreal.load_asset(pick)
    own = meshes.get(nm)
    sh = mesh_height(scan) if scan else 0.0
    oh = mesh_height(own) * float(frame[2]) if own else 0.0
    fit = oh / sh if sh > 1.0 and oh > 1.0 else 1.0
    if section == "rocks" and scan and own:
        fit = patch_fit(scan, own, frame[2]) if hug else rock_fit(scan, own, frame[2])
        e = scan.get_bounds().box_extent
        log("    %s -> %s: x%.2f, %.0f x %.0f x %.0f cm" % (nm, scan.get_name(), fit, 2 * e.x * fit, 2 * e.y * fit, 2 * e.z * fit))
    return scan, fit


def scanned_set(models, meshes, frame, kind_of, section, root_key, many=1):
    """Per game model (name list `models`), (scan mesh or None, fit): the scan standing as tall as the model it
    replaces in game (the model's own height times the glb frame's scale). With many > 1, per model a list of up to
    `many` such pairs (the kind's variants, starting at the model's own), [] where there's none."""
    spec = scanned_spec()
    none = [] if many > 1 else (None, 1.0)
    if not spec:
        return [none] * len(models)
    root = spec[root_key]
    skip = [w.lower() for w in spec.get("skip", [])]
    found, out, used = {}, [], {}
    for nm in models:
        kind, idx = kind_of(nm)
        e = spec.get(section, {}).get(kind)
        if e is None:
            out.append(none)
            continue
        if kind not in found:
            sk = [w for w in skip if w not in [x.lower() for x in e.get("allow", [])]]
            sk += [w.lower() for w in e.get("skip", [])]   # (an entry's own: a sawn stump is not a burnt one)
            # "find": every word in the asset's name; "any": each word on its own (a list of Megascans ids). Both
            # may be given: Fab's newer downloads are named by their id alone (SM_<id>_VarA, <id>_tier_1), 18 Dec.
            finds = ([[w.lower() for w in e["find"]]] if e.get("find") else []) + [[w.lower()] for w in e.get("any", [])]
            hits = []
            for f in finds:
                # (Also a section's own extra roots, "<section>AlsoRoots": the dead wood's logs from the Medieval
                # Village sample's /Game/Megascans/3D_Assets, 19 Dec.)
                hits += [p for p in scanned_meshes(root, f, sk, spec.get("alsoRoots", []) + spec.get(section + "AlsoRoots", []),
                                                   PLANT_VARIANTS if section == "plants" else SCAN_VARIANTS) if p not in hits
                         and not p.startswith((ROCK_COPIES, GRASS_COPIES, PLANT_COPIES))   # (our own copies:
                         # 18 Dec a stale copy of Fab's clover in PLANT_COPIES was picked instead of Fab's own)
                         and ((section == "plants" and grass_textures(p)) or drawable(p))]
            hits = sorted(set(hits))   # (a folder under two of the roots is found twice)
            if e.get("lying"):
                # (A lying kind's scans standing upright are dropped before the picking, so the lying ones fill
                # its models: picked after, an upright trunk sorted first would leave its model with none.)
                hits = [p for p in hits if lies(p)]
            # (Scree "hug": patches of stony ground are kept, and lie on the slope: ADIFoliage tilts them.)
            found[kind] = [rock_copy(p) for p in hits if e.get("hug") or is_rock(p)] if section == "rocks" else hits
        var = found[kind]
        if not var:
            out.append(none)
            continue
        pairs = []
        for k in range(min(many, len(var))):
            pair = scanned_one(var[(idx + k) % len(var)], nm, meshes, frame, section, bool(e.get("hug")))
            if pair is not None:
                pairs.append(pair)
        if many > 1 and pairs:
            # One scale for the whole pack (its median fit), so its plants keep their own sizes against each other
            # (each fitted on its own, a small one was blown up 3x and a big one shrunk); "size": "own" keeps a
            # species at the scan's own size (a plant we have no model of: our stand-in's size means nothing).
            fits = sorted(f for _, f in pairs)
            one = 1.0 if e.get("size") == "own" else fits[len(fits) // 2]
            pairs = [(sc, one) for sc, _ in pairs]
        if many > 1:
            out.append(pairs)
        else:
            out.append(pairs[0] if pairs else (None, 1.0))
        used[kind] = len(var)
    for kind in sorted(set(kind_of(nm)[0] for nm in models)):
        if kind in used:
            log("  scanned %s: %d variants under %s" % (kind, used[kind], root))
        elif spec.get(section, {}).get(kind) is not None:
            log("  scanned %s: none found under %s (the game's own stays)" % (kind, root))
    return out


def place_trees(frame, again):
    folder, spec = tree_models()
    files = []
    for m in spec["models"]:
        for nm in (m["name"], m["name"].replace("SM_Tree_", "SM_TreeFar_"), m["name"] + "_bare"):
            p = os.path.join(folder, nm + ".glb")
            if os.path.exists(p):
                files.append((nm, p))
    if not files:
        warn("no tree models in %s: python Tools/map/make_trees.py --models-only" % folder)
        return None
    meshes, new = import_glbs(files, TREE_DEST, again)
    if frame is None:
        first = spec["models"][0]["name"]
        frame = find_frame(meshes[first], os.path.join(folder, first + ".glb"))
    mat = tree_material(frame)
    for nm, mesh in meshes.items():
        plant_nanite(mesh, tree=not nm.startswith("SM_TreeFar"), material=mat)
    cls = unreal.load_class(None, "/Script/DeadIron.DIFoliage")
    if cls is None:
        warn("no ADIFoliage class: compile the C++ first, then run this again")
        return frame
    models = []
    for m in spec["models"]:
        e = unreal.DITreeModel()
        e.set_editor_property("name", m["name"])
        e.set_editor_property("near", meshes.get(m["name"]))
        e.set_editor_property("far", meshes.get(m["name"].replace("SM_Tree_", "SM_TreeFar_")))
        e.set_editor_property("bare", meshes.get(m["name"] + "_bare"))
        models.append(e)
    # The photo-scanned set (Data/Foliage/scanned.json), entry for entry; one with no scan keeps the game's own.
    def tree_kind(nm):
        parts = nm.split("_")   # SM_Tree_<kind>_<i>
        return parts[2], int(parts[3]) if len(parts) > 3 and parts[3].isdigit() else 0
    names = [m["name"] for m in spec["models"]]
    scans = scanned_set(names, meshes, frame, tree_kind, "trees", "root")
    scanned = []
    kinds = (scanned_spec() or {}).get("trees", {})
    for nm, (scan, fit) in zip(names, scans):
        e = unreal.DITreeModel()
        e.set_editor_property("name", nm)
        if scan is not None:
            e.set_editor_property("near", scan)
            e.set_editor_property("fit", float(fit))
            # "winter": "bare": a deciduous scan (our larch) with its own bare model, its trunk and limbs, drawn
            # while the leaves are down instead of the game's bare one.
            if kinds.get(tree_kind(nm)[0], {}).get("winter") == "bare":
                bare = bare_copy(scan.get_path_name())
                if bare is not None:
                    e.set_editor_property("bare", bare)
                else:
                    warn("no bare model for the scanned %s: the game's own bare one stays" % nm)
        scanned.append(e)
    log("trees: %d of %d models have a scanned stand-in" % (sum(1 for sc, _ in scans if sc is not None), len(names)))
    a = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    a.set_actor_label("Trees")
    a.set_folder_path("Foliage")
    try_set(a, "is_spatially_loaded", False)
    a.set_editor_property("models", models)
    try_set(a, "scanned_models", scanned)
    a.set_editor_property("frame_yaw", float(frame[0]))
    a.set_editor_property("frame_mirror", float(frame[1]))
    a.set_editor_property("frame_scale", float(frame[2]))
    cyl = unreal.load_asset("/Engine/BasicShapes/Cylinder")
    if cyl:
        a.set_editor_property("trunk_collider", cyl)
    if weather_mpc():
        a.set_editor_property("weather", weather_mpc())
    log("trees: %d models, %s trees (planted at Play)" % (len(models), spec.get("counts", {}).get("total")))
    return frame


def place_plants(frame, baked, again):
    spec_path = os.path.join(project(), "Data", "Maps", "Estate", "Foliage", "foliage.json")
    spec = json.load(open(spec_path))
    files = [(s["name"], os.path.join(project(), s["mesh"])) for s in spec["species"]]
    files = [(n, p) for n, p in files if os.path.exists(p) or warn("no plant mesh " + p)]
    meshes, new = import_glbs(files, FOLIAGE_DEST, again)
    if frame is None and meshes:
        n0, p0 = files[0]
        frame = find_frame(meshes[n0], p0)
    mats = {}
    species = []
    for s in spec["species"]:
        gb = round(float(s.get("ground_blend", 1.0)), 2)
        if gb not in mats:
            name = "M_BakedFoliage" if baked else "M_Foliage"
            mats[gb] = foliage_material(gb, name if gb == 1.0 else "%s_Blend%02d" % (name, round(gb * 100)), baked)
        mesh = meshes.get(s["name"])
        if mesh is not None:
            plant_nanite(mesh, material=mats[gb])
        e = unreal.DICoverSpecies()
        e.set_editor_property("name", s["name"])
        e.set_editor_property("mesh", mesh)
        e.set_editor_property("material", mats[gb])
        species.append(e)
    # The photo-scanned plants (Data/Foliage/scanned.json "plants"), species by species.
    pnames = [s["name"] for s in spec["species"]]
    # Each species draws all its pack's variants (up to PLANT_VARIANTS), one per plant by where it stands.
    pscans = scanned_set(pnames, meshes, frame or (0.0, 1.0, 1.0), lambda nm: (nm, pnames.index(nm)), "plants",
                         "plantsRoot", PLANT_VARIANTS)
    for e, pairs in zip(species, pscans):
        if pairs:
            try_set(e, "scanned", pairs[0][0])
            try_set(e, "fit", float(pairs[0][1]))
            try_set(e, "scanned_more", [sc for sc, _ in pairs[1:]])
            try_set(e, "fit_more", [float(f) for _, f in pairs[1:]])
    for nm, pairs in zip(pnames, pscans):
        log("  %s: %s" % (nm, ", ".join("%s x%.2f" % (sc.get_name(), f) for sc, f in pairs) if pairs
                          else "the game's own (no scan)"))
    log("ground plants: %d of %d species have a scanned stand-in, %d scanned variants in all" % (
        sum(1 for p in pscans if p), len(pnames), sum(len(p) for p in pscans)))
    cls = unreal.load_class(None, "/Script/DeadIron.DIFoliageCover")
    if cls is None:
        warn("no ADIFoliageCover class: compile the C++ first, then run this again")
        return frame
    a = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    a.set_actor_label("GroundPlants")
    a.set_folder_path("Foliage")
    try_set(a, "is_spatially_loaded", False)
    a.set_editor_property("species", species)
    a.set_editor_property("frame_yaw", float(frame[0]))
    a.set_editor_property("frame_mirror", float(frame[1]))
    a.set_editor_property("frame_scale", float(frame[2]))
    log("ground plants: %d species in %d communities (scattered near the camera at Play)" % (len(species), len(spec["communities"])))
    return frame


def place_rocks(again):
    """The estate's rocks (Tools/map/make_rocks.py: Data/Maps/Estate/Rocks): a second ADIFoliage drawing them
    the same way as the trees, from our own rocks (the HouseBuilder set, Tools/env/ue_import_env.py) or the
    person's Megascans boulders (Data/Foliage/scanned.json "rocks") by the same Settings switch."""
    spec_path = os.path.join(project(), "Data", "Maps", "Estate", "Rocks", "rocks.json")
    if not os.path.exists(spec_path):
        warn("no %s: python Tools/map/make_rocks.py" % spec_path)
        return
    spec = json.load(open(spec_path))
    meshes = {}
    for m in spec["models"]:
        if not eal.does_asset_exist(m["mesh"]):
            warn("no %s: run Tools/env/ue_import_env.py landscape.rock first; no rocks drawn" % m["mesh"])
            return
        meshes[m["name"]] = unreal.load_asset(m["mesh"])
    first = spec["models"][0]
    glb = os.path.join(project(), "Data", "Env", "FredDibnah", "Models", "landscape", first["name"][3:] + ".glb")
    frame = find_frame(meshes[first["name"]], glb)
    cls = unreal.load_class(None, "/Script/DeadIron.DIFoliage")
    if cls is None:
        warn("no ADIFoliage class: compile the C++ first")
        return
    models = []
    for m in spec["models"]:
        e = unreal.DITreeModel()
        e.set_editor_property("name", m["name"])
        e.set_editor_property("near", meshes[m["name"]])
        e.set_editor_property("far", meshes[m["name"]])
        models.append(e)
    names = [m["name"] for m in spec["models"]]
    kind_of_name = {m["name"]: m["species"] for m in spec["models"]}
    seen = {}

    def rock_kind(nm):
        k = kind_of_name[nm]
        seen[k] = seen.get(k, -1) + 1
        return k, seen[k]
    scans = scanned_set(names, meshes, frame, rock_kind, "rocks", "rocksRoot")
    rock_spec = (scanned_spec() or {}).get("rocks", {})
    scanned = []
    for nm, (scan, fit) in zip(names, scans):
        e = unreal.DITreeModel()
        e.set_editor_property("name", nm)
        if scan is not None:
            e.set_editor_property("near", scan)
            e.set_editor_property("far", scan)
            e.set_editor_property("fit", float(fit))
            hug = bool(rock_spec.get(kind_of_name[nm], {}).get("hug"))
            # (A patch lies with its underside on the ground under its middle; a rock's foot where ours is.)
            lift = -foot(scan) if hug else foot(meshes[nm]) * float(frame[2]) / fit - foot(scan)
            e.set_editor_property("lift", lift)
            if hug:
                try_set(e, "hug", True)
            log("    %s: foot %.0f cm, ours %.0f cm: raised %.0f cm" % (scan.get_name(), foot(scan), foot(meshes[nm]), lift))
        scanned.append(e)
    log("rocks: %d of %d models have a scanned stand-in" % (sum(1 for sc, _ in scans if sc is not None), len(names)))
    a = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    a.set_actor_label("Rocks")
    a.set_folder_path("Foliage")
    try_set(a, "is_spatially_loaded", False)
    a.set_editor_property("trees_dir", "Rocks")
    try_set(a, "is_trees", False)
    try_set(a, "collider_fits_height", True)
    a.set_editor_property("models", models)
    try_set(a, "scanned_models", scanned)
    a.set_editor_property("frame_yaw", float(frame[0]))
    a.set_editor_property("frame_mirror", float(frame[1]))
    a.set_editor_property("frame_scale", float(frame[2]))
    cyl = unreal.load_asset("/Engine/BasicShapes/Cylinder")
    if cyl:
        a.set_editor_property("trunk_collider", cyl)
    log("rocks: %d models, %s rocks (placed at Play)" % (len(models), spec.get("counts", {}).get("total")))


DEADWOOD_DEST = "/Game/Env/DeadWood"
DEADWOOD_COPIES = SCAN_COPIES + "/DeadWood"


def deadwood_material(slot, rgb, rough):
    """M_DI<slot>: one of our own dead wood's flat materials (bark, cut wood, soil, moss: Tools/map/deadwood_models.py
    MATS), darker when wet; a little world-position noise so a stack of the same log isn't one colour."""
    m = fresh("M_DI" + slot, DEADWOOD_DEST, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "used_with_nanite", True)
    g = Graph(m)
    # (Noise unlinked samples the world position itself; 5.8 refuses a WorldPosition link to its Position pin.)
    noise = g.node(unreal.MaterialExpressionNoise, scale=0.02, levels=3, output_min=0.8, output_max=1.15)
    base = g.mul(g.const(tuple(float(c) for c in rgb)), noise)
    base = wet_darken(g, base, "Wetness")
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(g.const(float(rough)), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


DW_FIT_MOST = (0.4, 2.5)   # a lying scan's scale to our model's length, within which it may stand in for it


def deadwood_fit(scan, own, shape, frame_scale):
    """(fit, turn) for a scanned piece of dead wood standing in for ours: a lying one by its length (its long
    axis turned onto +x), a stump by overall size, as the rocks."""
    a, b = scan.get_bounds().box_extent, own.get_bounds().box_extent
    if shape in ("log", "windblow"):
        turn = 0.0 if a.x >= a.y else -90.0
        return float(frame_scale) * max(b.x, b.y) / max(a.x, a.y, 1e-3), turn
    return rock_fit(scan, own, frame_scale), 0.0


def place_deadwood(again):
    """The estate's dead wood (Tools/map/make_rocks.py: Data/Maps/Estate/DeadWood, Docs/RocksAndDeadWood.md): a third
    ADIFoliage drawing stumps, logs, windblow and bog pine near the camera (none far off: a stump is nothing at
    600 m), from our own models (Data/Env/DeadWood, Tools/map/deadwood_models.py) or the person's Megascans
    (Data/Foliage/scanned.json "deadwood") by the same Settings switch. Solid pieces get colliders as the rocks:
    lying ones laid along their yaw, a windblow's root plate upright (ADIFoliage::BuildColliders)."""
    spec_path = os.path.join(project(), "Data", "Maps", "Estate", "DeadWood", "deadwood.json")
    if not os.path.exists(spec_path):
        warn("no %s: python Tools/map/make_rocks.py" % spec_path)
        return
    spec = json.load(open(spec_path))
    sys.path.insert(0, os.path.join(project(), "Tools", "map"))
    from deadwood_mats import MATS   # (numpy-free: deadwood_models itself needs numpy, which the editor lacks)
    mats = {k: deadwood_material(v["name"].replace("DeadWood_", "DeadWood"), v["rgb"], v["rough"]) for k, v in MATS.items()}
    by_slot = {v["name"]: mats[k] for k, v in MATS.items()}
    files = [(m["name"], os.path.join(project(), m["glb"])) for m in spec["models"]]
    # (Interchange files each import in a subfolder of its own: find those already there anywhere under the folder.)
    have = {}
    if not again and eal.does_directory_exist(DEADWOOD_DEST):
        for p_ in eal.list_assets(DEADWOOD_DEST, recursive=True):
            a_ = unreal.load_asset(p_)
            if isinstance(a_, unreal.StaticMesh) and a_.get_name() in dict(files):
                # (Only if made from the glb as it is now: its hash is kept on the mesh.)
                h = hashlib.sha1(open(dict(files)[a_.get_name()], "rb").read()).hexdigest()
                if eal.get_metadata_tag(a_, "DI.GlbHash") == h:
                    have[a_.get_name()] = a_
    meshes, fresh_ = import_glbs([f for f in files if f[0] not in have], DEADWOOD_DEST, True)   # (a mesh not current is made afresh)
    meshes.update(have)
    for nm, mesh in meshes.items():
        if nm not in have:
            eal.set_metadata_tag(mesh, "DI.GlbHash", hashlib.sha1(open(dict(files)[nm], "rb").read()).hexdigest())
    for nm, mesh in meshes.items():
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            sn = str(slot.get_editor_property("material_slot_name"))
            mi = by_slot.get(sn) or next((v for k, v in by_slot.items() if k.lower() in sn.lower()), None)
            if mi:
                mesh.set_material(i, mi)
        nanite = mesh.get_editor_property("nanite_settings")
        if not nanite.get_editor_property("enabled"):
            nanite.set_editor_property("enabled", True)
            mesh.set_editor_property("nanite_settings", nanite)
        eal.save_loaded_asset(mesh)
    if len(meshes) < len(files):
        warn("dead wood: %d of %d models imported; none drawn" % (len(meshes), len(files)))
        return
    first = spec["models"][0]
    frame = find_frame(meshes[first["name"]], os.path.join(project(), first["glb"]))
    cls = unreal.load_class(None, "/Script/DeadIron.DIFoliage")
    if cls is None:
        warn("no ADIFoliage class: compile the C++ first")
        return
    models, scanned = [], []
    names = [m["name"] for m in spec["models"]]
    kind_of_name = {m["name"]: m["species"] for m in spec["models"]}
    shape_of = {m["name"]: m["shape"] for m in spec["models"]}
    seen = {}

    def kind(nm):
        k = kind_of_name[nm]
        seen[k] = seen.get(k, -1) + 1
        return k, seen[k]
    scans = scanned_set(names, meshes, frame, kind, "deadwood", "deadwoodRoot")
    for nm, (scan, _fit) in zip(names, scans):
        e = unreal.DITreeModel()
        e.set_editor_property("name", nm)
        e.set_editor_property("near", meshes[nm])
        e.set_editor_property("far", meshes[nm])
        models.append(e)
        s_ = unreal.DITreeModel()
        s_.set_editor_property("name", nm)
        if scan is not None and shape_of[nm] in ("log", "windblow"):
            ex_ = scan.get_bounds().box_extent
            if ex_.z > max(ex_.x, ex_.y):
                # (A scanned trunk standing up is not a fallen one: ours stays rather than one stood on end.)
                warn("dead wood scan %s stands upright (%.0f cm tall, %.0f long): not used for %s" % (
                    scan.get_name(), 2 * ex_.z, 2 * max(ex_.x, ex_.y), nm))
                scan = None
        if scan is not None:
            try:
                scan = unreal.load_asset(rock_copy(scan.get_path_name(), into=DEADWOOD_COPIES))
            except Exception as ex:  # noqa: BLE001
                warn("dead wood scan %s not copied (%s): drawn as it is" % (scan.get_name(), ex))
            fit, turn = deadwood_fit(scan, meshes[nm], shape_of[nm], frame[2])
            if shape_of[nm] in ("log", "windblow") and not (DW_FIT_MOST[0] <= fit / float(frame[2]) <= DW_FIT_MOST[1]):
                # (A short scanned log stretched to our long one grows as fat as a tree: ours stays.)
                warn("dead wood scan %s would be scaled x%.2f to %s's length: not used" % (scan.get_name(), fit, nm))
                scanned.append(s_)
                continue
            s_.set_editor_property("near", scan)
            s_.set_editor_property("far", scan)
            s_.set_editor_property("fit", float(fit))
            s_.set_editor_property("turn", float(turn))
            s_.set_editor_property("lift", foot(meshes[nm]) * float(frame[2]) / fit - foot(scan))
            log("    %s -> %s: x%.2f, turned %.0f" % (nm, scan.get_name(), fit, turn))
        scanned.append(s_)
    log("dead wood: %d of %d models have a scanned stand-in" % (sum(1 for s_ in scanned if s_.get_editor_property("near")), len(names)))
    a = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    a.set_actor_label("DeadWood")
    a.set_folder_path("Foliage")
    try_set(a, "is_spatially_loaded", False)
    a.set_editor_property("trees_dir", "DeadWood")
    try_set(a, "is_trees", False)
    try_set(a, "collider_fits_height", True)
    # (Near only: three quarters of a million stumps; within 600 m a chunk draws them, beyond nothing.)
    try_set(a, "near_distance", 60000.0)
    try_set(a, "far_keep", 0.0)
    a.set_editor_property("models", models)
    try_set(a, "scanned_models", scanned)
    a.set_editor_property("frame_yaw", float(frame[0]))
    a.set_editor_property("frame_mirror", float(frame[1]))
    a.set_editor_property("frame_scale", float(frame[2]))
    cyl = unreal.load_asset("/Engine/BasicShapes/Cylinder")
    if cyl:
        a.set_editor_property("trunk_collider", cyl)
    log("dead wood: %d models (%d imported now), %s pieces (placed at Play)" % (len(models), len(fresh_), spec.get("counts", {}).get("total")))


def wire_material():
    """M_DIGalvanisedWire: galvanised fence wire, dull zinc going to rust in patches along the fence (world
    position), darker when wet."""
    folder = "/Game/Env/Barriers"
    m = fresh("M_DIGalvanisedWire", folder, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "used_with_nanite", True)
    g = Graph(m)
    wpos = g.node(unreal.MaterialExpressionWorldPosition)
    noise = g.node(unreal.MaterialExpressionNoise, scale=0.004, levels=3, output_min=0.0, output_max=1.0)
    g.link(wpos, noise, "Position")
    c = g.custom("return saturate((N - 0.55) * 4.0);", ["N"], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    g.link(noise, c, "N")
    zinc, ox = g.const((0.42, 0.43, 0.44)), g.const((0.16, 0.07, 0.03))
    base = g.lerp(zinc, ox, c)
    metal = g.lerp(g.const(0.9), g.const(0.1), c)
    rough = g.lerp(g.const(0.45), g.const(0.85), c)
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def barrier_scans(spec_models, meshes, frame, section="barriers"):
    """{name: (scan, yaw, fit (x, y, z) in the scan's own axes, lift cm)} from Data/Foliage/scanned.json
    "barriers" (kind: {"find" | "any", ...}), each fitted to the game model's length, height and width
    (a stone's own proportions kept across: the width by the mean of the other two)."""
    spec = scanned_spec()
    out = {}
    if not spec or section not in spec:
        return out
    root = spec.get(section + "Root", spec.get("barriersRoot", spec.get("rocksRoot", spec["root"])))
    also = spec.get(section + "AlsoRoots", spec.get("alsoRoots", []))
    skip = [w.lower() for w in spec.get("skip", [])]
    found, seen = {}, {}
    for m in spec_models:
        kind = m["kind"]
        e = spec[section].get(kind)
        if not e or m["name"] not in meshes:
            continue
        if kind not in found:
            sk = [w for w in skip if w not in [x.lower() for x in e.get("allow", [])]]
            finds = [[w.lower() for w in e["find"]]] if e.get("find") else [[w.lower()] for w in e.get("any", [])]
            hits = []
            for f in finds:
                hits += [p for p in scanned_meshes(root, f, sk, also) if p not in hits and drawable(p)]
            # A Megascans fence comes as its parts (posts and rails, 16 Dec): a post kind takes only the upright ones,
            # a wall only the long ones.
            want = e.get("shape")
            keep = []
            for p in sorted(set(hits)):
                x = unreal.load_asset(p).get_bounds().box_extent
                up = x.z >= 1.5 * max(x.x, x.y)
                if want == "upright" and not up or want == "long" and up:
                    log("  barriers: %s: %s (%.0f x %.0f x %.0f cm) is not %s: left out" % (
                        kind, p.split(".")[-1], 2 * x.x, 2 * x.y, 2 * x.z, want))
                    continue
                keep.append(rock_copy(p, BARRIER_COPIES))
            found[kind] = keep
            log("%s: %s: %d scans%s" % (section, kind, len(found[kind]), (" (" + ", ".join(h.split(".")[-1] for h in found[kind][:4]) + ")") if found[kind] else ""))
        var = found[kind]
        if not var:
            continue
        seen[kind] = seen.get(kind, -1) + 1
        scan = unreal.load_asset(var[seen[kind] % len(var)])
        if scan is None:
            continue
        a = scan.get_bounds().box_extent
        yaw = 0.0 if a.x >= a.y else 90.0
        sl, sw, sh = (2 * a.x, 2 * a.y, 2 * a.z) if yaw == 0.0 else (2 * a.y, 2 * a.x, 2 * a.z)
        fs = float(frame[2])
        # The game model's size in cm (glb: length x, height y, width z), its visible height above its footing.
        L, H, W = m["length"] * 100 * fs, (m["height"] + min(m["low"], 0.0)) * 100 * fs, m["width"] * 100 * fs
        fl, fh = L / max(sl, 1.0), H / max(sh, 1.0)
        fw = (fl * fh) ** 0.5
        fit = (fl, fw, fh) if yaw == 0.0 else (fw, fl, fh)
        lift = -8.0 / fh - foot(scan)   # (its foot 8 cm into the ground)
        out[m["name"]] = (scan, yaw, fit, lift)
    return out


def place_barriers(baked=False):
    """The map's walls, fences, gates and ruins (Tools/map/make_barriers.py: <pack>/Barriers/barriers.json): one
    ADIBarriers drawing them from our own models (the environment set's, imported by Tools/env/ue_import_env.py;
    the wire spans from Data/Env/Barriers) or the person's Megascans walls and ruins (Data/Foliage/scanned.json
    "barriers") by the Settings switch. The model list is the kit's (the same in every map), so the baked maps'
    level draws whatever its pack lists."""
    spec_path = os.path.join(project(), "Data", "Maps", "Estate", "Barriers", "barriers.json")
    if not os.path.exists(spec_path):
        warn("no %s: python Tools/map/make_barriers.py" % spec_path)
        return
    spec = json.load(open(spec_path))
    cls = unreal.load_class(None, "/Script/DeadIron.DIBarriers")
    if cls is None:
        warn("no ADIBarriers class: compile the C++ first")
        return
    wire = wire_material()
    wires = [(m["name"], os.path.join(project(), m["file"])) for m in spec["models"] if m["category"] == "Barriers"]
    wmesh, _ = import_glbs(wires, "/Game/Env/Barriers", again=True)
    for nm, mesh in wmesh.items():
        plant_nanite(mesh, material=wire, area=False)
    meshes, missing = {}, []
    for m in spec["models"]:
        if m["name"] in wmesh:
            meshes[m["name"]] = wmesh[m["name"]]
        elif eal.does_asset_exist(m["mesh"]):
            meshes[m["name"]] = unreal.load_asset(m["mesh"])
        else:
            missing.append(m["mesh"])
    if missing:
        warn("%d barrier models not imported (Tools/env/ue_import_env.py boundary. landscape.), e.g. %s: those aren't drawn" % (len(missing), missing[0]))
    first = next(m for m in spec["models"] if m["category"] != "Barriers" and m["name"] in meshes)
    frame = find_frame(meshes[first["name"]], os.path.join(project(), first["file"]))
    scans = barrier_scans(spec["models"], meshes, frame)
    coll = {"all": unreal.DIBarrierCollision.ALL, "pawn": unreal.DIBarrierCollision.PAWN, "none": unreal.DIBarrierCollision.NONE}
    models = []
    for m in spec["models"]:
        e = unreal.DIBarrierModel()
        e.set_editor_property("name", m["name"])
        if m["name"] in meshes:
            e.set_editor_property("mesh", meshes[m["name"]])
        e.set_editor_property("collision", coll[m["collision"]])
        e.set_editor_property("draw_metres", float(m["draw"]))
        e.set_editor_property("shadow", not m["kind"].startswith("wire"))
        e.set_editor_property("traced", m["kind"] in ("dyke", "dyke_end", "ruin"))
        if m["name"] in scans:
            scan, yaw, fit, lift = scans[m["name"]]
            e.set_editor_property("scanned", scan)
            e.set_editor_property("scan_yaw", float(yaw))
            e.set_editor_property("scan_fit", unreal.Vector(*[float(v) for v in fit]))
            e.set_editor_property("scan_lift", float(lift))
        models.append(e)
    for a in actors.get_all_level_actors():
        # (Only ours: the scenes' ADIBarriers (place_scenes, BarriersDir Scenes) stays.)
        if a.get_class().get_name() == "DIBarriers" and str(a.get_editor_property("barriers_dir")) == "Barriers":
            actors.destroy_actor(a)
    a = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    a.set_actor_label("Barriers")
    a.set_folder_path("Foliage")
    try_set(a, "is_spatially_loaded", False)
    a.set_editor_property("models", models)
    a.set_editor_property("frame_yaw", float(frame[0]))
    a.set_editor_property("frame_mirror", float(frame[1]))
    a.set_editor_property("frame_scale", float(frame[2]))
    log("barriers: %d models (%d scanned), %s pieces on the estate (placed at Play)" % (
        len(models), len(scans), spec.get("counts", {}).get("items")))



SCENES_DEST = "/Game/Env/Scenes"
SURFACES = "/Game/Vehicles/Surfaces"


def scene_materials():
    """{slot key: material} for the scenes' models (Data/Env/Scenes/materials.json): a "surface" key an instance of the
    vehicle surface library's M_DISurfaceSet (Tools/surfaces/ue_build_surfaces.py; real tileable colour, normal and
    ARMH maps, UV0 in metres) with that set's textures, its tint and its tile; an "fd" key the environment set's own
    slot material (Tools/env/ue_import_env.py: /Game/Env/Materials/FredDibnah/MI_Env_<slot>)."""
    spec = json.load(open(os.path.join(project(), "Data", "Env", "Scenes", "materials.json")))["materials"]
    parent = unreal.load_asset(SURFACES + "/M_DISurfaceSet") if eal.does_asset_exist(SURFACES + "/M_DISurfaceSet") else None
    if parent is None:
        warn("scenes: no %s/M_DISurfaceSet (run Tools/surfaces/ue_build_surfaces.py first): wood, paint and rust keys left as imported" % SURFACES)
    out = {}
    surfaces = scan_surfaces()
    for key, m in spec.items():
        mi = scene_scan_material(key, m, surfaces)
        if mi is not None:
            out[key] = mi
            continue
        if m.get("fd"):
            path = "/Game/Env/Materials/FredDibnah/MI_Env_" + m["fd"]
            if eal.does_asset_exist(path):
                out[key] = unreal.load_asset(path)
            else:
                warn("scenes: no %s (Tools/env/ue_import_env.py)" % path)
            continue
        src_path = SURFACES + "/MI_DISurf_" + m["surface"]
        if parent is None or not eal.does_asset_exist(src_path):
            warn("scenes: no %s for %s" % (src_path, key))
            continue
        src = unreal.load_asset(src_path)
        path = SCENES_DEST + "/Materials/MI_Scene_" + key
        mi = unreal.load_asset(path) if eal.does_asset_exist(path) else None
        if not isinstance(mi, unreal.MaterialInstanceConstant):
            mi = asset_tools.create_asset("MI_Scene_" + key, SCENES_DEST + "/Materials", unreal.MaterialInstanceConstant,
                                          unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, parent)
        for t in ("Color", "ARMH", "Normal"):
            tex = mel.get_material_instance_texture_parameter_value(src, t)
            if tex:
                mel.set_material_instance_texture_parameter_value(mi, t, tex)
        r, g, b = m.get("tint", [1, 1, 1])
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(r, g, b, 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "TilesPerMetreInv", float(m.get("tile_m", 0.5)))
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        out[key] = mi
    return out


def scan_surfaces():
    """Every Fab/Megascans surface texture's package path (the person's library, copied in by install_scans)."""
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    return sorted(str(a.package_name) for a in ar.get_assets_by_path("/Game/Fab/Megascans/Surfaces", recursive=True))


def find_scan_surface(wants, surfaces):
    """The first of `wants` (folder name prefixes, best first) found among the surfaces: {color, normal, orm | rough, ao}
    textures (Fab's older _BaseColor/_Normal/_Roughness/_AO and newer _B/_N/_ORM names, as ue_build_estate's ue_find)."""
    for want in wants:
        found = {}
        for path in surfaces:
            folder = path.split("/")[-2] if path.count("/") >= 2 else ""
            if not folder.lower().startswith(want.lower() + "_"):
                continue
            for key, suffix in (("color", "_BaseColor"), ("normal", "_Normal"), ("rough", "_Roughness"), ("ao", "_AO"),
                                ("color", "_B"), ("normal", "_N"), ("orm", "_ORM")):
                if path.endswith(suffix) and key not in found:
                    found[key] = path
        if "color" in found and "normal" in found:
            return want, {k: unreal.load_asset(v) for k, v in found.items()}
    return None, None


def acg_surface(asset):
    """An ambientCG CC0 surface's {color, normal, rough, ao} textures in /Game/Env/Scenes/Textures, fetched to
    build/map/textures like the ground's (Tools/map/fetch_textures.py) and imported once; None if it can't be had."""
    root = os.path.join(project(), "build", "map", "textures")
    folder = os.path.join(root, asset)
    if not os.path.exists(os.path.join(folder, "color.jpg")):
        try:
            sys.path.insert(0, os.path.join(project(), "Tools", "map"))
            import fetch_textures
            fetch_textures.fetch(asset, "2K", root)
        except Exception as e:  # noqa: BLE001
            warn("scenes: ambientCG %s not fetched (%s)" % (asset, e))
            return None
    dest = SCENES_DEST + "/Textures/" + asset
    out = {}
    for name in ("color", "normal", "rough", "ao"):
        f = os.path.join(folder, name + ".jpg")
        if not os.path.exists(f):
            continue
        path = dest + "/T_%s_%s" % (asset, name)
        if not eal.does_asset_exist(path):
            t = unreal.AssetImportTask()
            t.set_editor_property("filename", f)
            t.set_editor_property("destination_path", dest)
            t.set_editor_property("destination_name", "T_%s_%s" % (asset, name))
            t.set_editor_property("automated", True)
            t.set_editor_property("replace_existing", True)
            t.set_editor_property("save", False)
            asset_tools.import_asset_tasks([t])
            tex = unreal.load_asset(path)
            if not tex:
                warn("scenes: couldn't import " + f)
                continue
            if name != "color":
                tex.set_editor_property("srgb", False)
            if name == "normal":
                tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                try_set(tex, "flip_green_channel", True)   # (ambientCG's normals are OpenGL's, y up)
            eal.save_loaded_asset(tex)
        out[name] = unreal.load_asset(path)
    return out if "color" in out and "normal" in out else None


def scan_sampler(tex, kind):
    """The sampler a texture's compression asks for (ue_build_estate.sampler_for: UE refuses a mismatch)."""
    S = unreal.MaterialSamplerType
    T = unreal.TextureCompressionSettings
    try:
        cs, srgb = tex.get_editor_property("compression_settings"), bool(tex.get_editor_property("srgb"))
    except Exception:  # noqa: BLE001
        cs, srgb = None, kind == "color"
    table = {T.TC_NORMALMAP: S.SAMPLERTYPE_NORMAL, T.TC_MASKS: S.SAMPLERTYPE_MASKS, T.TC_ALPHA: S.SAMPLERTYPE_ALPHA,
             T.TC_GRAYSCALE: S.SAMPLERTYPE_GRAYSCALE if srgb else S.SAMPLERTYPE_LINEAR_GRAYSCALE}
    if cs in table:
        return table[cs]
    if kind == "normal":
        return S.SAMPLERTYPE_NORMAL
    return S.SAMPLERTYPE_COLOR if srgb else S.SAMPLERTYPE_LINEAR_COLOR


def scene_scan_material(key, m, surfaces):
    """M_Scene_<key>: the key's best Fab/Megascans surface (materials.json "scan"), UV0 in metres at "scan_tile_m" a
    tile, or None when the person's library has none of them. Painted keys keep their paint colour: the scan's
    lightness times the tint, so a chipped, dirty painted metal reads in the estate's own colours."""
    want, tex, tile = None, None, float(m.get("scan_tile_m", 2.0))
    if m.get("scan"):
        want, tex = find_scan_surface(m["scan"], surfaces)
    if not tex and m.get("acg"):
        want, tex, tile = m["acg"], acg_surface(m["acg"]), float(m.get("acg_tile_m", 1.0))
    if not tex:
        return None
    mat = fresh("M_Scene_" + key, SCENES_DEST + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
    try_set(mat, "used_with_instanced_static_meshes", True)
    try_set(mat, "used_with_nanite", True)
    g = Graph(mat)
    tc = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv = g.op(unreal.MaterialExpressionDivide, tc, g.const(tile))

    def sample(t, kind):
        e = g.node(unreal.MaterialExpressionTextureSample, texture=t, sampler_type=scan_sampler(t, kind))
        g.link(uv, e, "UVs")
        return e
    col = sample(tex["color"], "color")
    if key.startswith("paint"):
        r, gg, b = m.get("tint", [1, 1, 1])
        lum = g.custom("return saturate(dot(C, float3(0.3, 0.59, 0.11)) / 0.35);", ["C"], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        g.link(col, lum, "C", "RGB")
        base = g.mul(lum, g.const((r, gg, b)))
    elif m.get("scan_tint"):
        base = g.mul(col, g.const(tuple(m["scan_tint"])), a_out="RGB")
    else:
        base = col
    M = unreal.MaterialProperty
    mel.connect_material_property(base, "RGB" if base is col else "", M.MP_BASE_COLOR)
    mel.connect_material_property(sample(tex["normal"], "normal"), "RGB", M.MP_NORMAL)
    if "orm" in tex:
        orm = sample(tex["orm"], "data")
        mel.connect_material_property(orm, "R", M.MP_AMBIENT_OCCLUSION)
        mel.connect_material_property(orm, "G", M.MP_ROUGHNESS)
        mel.connect_material_property(orm, "B", M.MP_METALLIC)
    else:
        if "rough" in tex:
            mel.connect_material_property(sample(tex["rough"], "data"), "R", M.MP_ROUGHNESS)
        else:
            mel.connect_material_property(g.const(float(m.get("rough", 0.85))), "", M.MP_ROUGHNESS)
        if "ao" in tex:
            mel.connect_material_property(sample(tex["ao"], "data"), "R", M.MP_AMBIENT_OCCLUSION)
        mel.connect_material_property(g.const(float(m.get("metal", 0.0))), "", M.MP_METALLIC)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("scenes: %s wears the scanned %s" % (key, want) if m.get("scan") and want in m["scan"] else "scenes: %s wears ambientCG %s" % (key, want))
    return mat


def place_scenes(baked=False):
    """The map's story scenes and landmarks (environment plan E6, Tools/map/make_scenes.py: <pack>/Scenes/barriers.json,
    Docs/EstateScenes.md): a second ADIBarriers (BarriersDir "Scenes") drawing culvert ends, telegraph poles and their
    wires, fanks, peat stacks, grouse butts, log stacks, forestry huts, farm wrecks, the yard's water, a trig point,
    standing stones, a bothy and a jetty from our own Blender models (Data/Env/Scenes, Tools/env/scenes/scene_models.py)
    and the walls' dry stone lengths. Its model list is the kit's (the same in every map): a baked map's level draws
    whatever its pack's Scenes lists."""
    spec_path = os.path.join(project(), "Data", "Maps", "Estate", "Scenes", "barriers.json")
    if not os.path.exists(spec_path):
        warn("no %s: python Tools/map/make_scenes.py" % spec_path)
        return
    spec = json.load(open(spec_path))
    cls = unreal.load_class(None, "/Script/DeadIron.DIBarriers")
    if cls is None:
        warn("no ADIBarriers class: compile the C++ first")
        return
    files = [(m["name"], os.path.join(project(), m["file"])) for m in spec["models"] if m["category"] == "Scenes"]
    have = {}
    if eal.does_directory_exist(SCENES_DEST):
        for p_ in eal.list_assets(SCENES_DEST, recursive=True):
            a_ = unreal.load_asset(p_)
            if isinstance(a_, unreal.StaticMesh) and a_.get_name() in dict(files):
                h = hashlib.sha1(open(dict(files)[a_.get_name()], "rb").read()).hexdigest()
                if eal.get_metadata_tag(a_, "DI.GlbHash") == h:
                    have[a_.get_name()] = a_
    smesh, _ = import_glbs([f for f in files if f[0] not in have], SCENES_DEST, True)
    for nm, mesh in smesh.items():
        eal.set_metadata_tag(mesh, "DI.GlbHash", hashlib.sha1(open(dict(files)[nm], "rb").read()).hexdigest())
    smesh.update(have)
    mats = scene_materials()
    wire = wire_material()
    for nm, mesh in smesh.items():
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            sn = str(slot.get_editor_property("material_slot_name"))
            mi = wire if nm == "SM_Scene_pole_wire" else (mats.get(sn) or next((v for k, v in sorted(mats.items(), key=lambda kv: -len(kv[0]))
                                                                                  if sn.lower().startswith(k.lower())), None))
            if mi:
                mesh.set_material(i, mi)
            else:
                warn("scenes: %s slot %s has no material" % (nm, sn))
        nanite = mesh.get_editor_property("nanite_settings")
        want = nm != "SM_Scene_pole_wire"      # (a wire is a few triangles: as the walls' wire spans)
        if bool(nanite.get_editor_property("enabled")) != want:
            nanite.set_editor_property("enabled", want)
            mesh.set_editor_property("nanite_settings", nanite)
        eal.save_loaded_asset(mesh)
    meshes, missing = dict(smesh), []
    for m in spec["models"]:
        if m["name"] in meshes:
            continue
        if eal.does_asset_exist(m["mesh"]):
            meshes[m["name"]] = unreal.load_asset(m["mesh"])
        else:
            missing.append(m["mesh"])
    if missing:
        warn("scenes: %d models not imported, e.g. %s: those aren't drawn" % (len(missing), missing[0]))
    first = next((m for m in spec["models"] if m["category"] == "Scenes" and m["name"] in meshes and m["name"] != "SM_Scene_pole_wire"), None)
    if first is None:
        warn("scenes: no models imported; none drawn")
        return
    frame = find_frame(meshes[first["name"]], os.path.join(project(), first["file"]))
    # (The person's Fab objects standing in for ours, by the same Settings switch as the walls': scanned.json "scenes".)
    scans = barrier_scans(spec["models"], meshes, frame, "scenes")
    coll = {"all": unreal.DIBarrierCollision.ALL, "pawn": unreal.DIBarrierCollision.PAWN, "none": unreal.DIBarrierCollision.NONE}
    models = []
    for m in spec["models"]:
        e = unreal.DIBarrierModel()
        e.set_editor_property("name", m["name"])
        if m["name"] in meshes:
            e.set_editor_property("mesh", meshes[m["name"]])
        e.set_editor_property("collision", coll[m["collision"]])
        e.set_editor_property("draw_metres", float(m["draw"]))
        e.set_editor_property("shadow", m["kind"] != "wire")
        e.set_editor_property("traced", m["kind"] in ("dyke", "dyke_end", "bothy", "hut", "stone"))
        if m["name"] in scans:
            scan, yaw, fit, lift = scans[m["name"]]
            e.set_editor_property("scanned", scan)
            e.set_editor_property("scan_yaw", float(yaw))
            e.set_editor_property("scan_fit", unreal.Vector(*[float(v) for v in fit]))
            e.set_editor_property("scan_lift", float(lift))
        models.append(e)
    for a in actors.get_all_level_actors():
        if a.get_class().get_name() == "DIBarriers" and str(a.get_editor_property("barriers_dir")) == "Scenes":
            actors.destroy_actor(a)
    a = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    a.set_actor_label("Scenes")
    a.set_folder_path("Foliage")
    try_set(a, "is_spatially_loaded", False)
    a.set_editor_property("barriers_dir", "Scenes")
    a.set_editor_property("models", models)
    a.set_editor_property("frame_yaw", float(frame[0]))
    a.set_editor_property("frame_mirror", float(frame[1]))
    a.set_editor_property("frame_scale", float(frame[2]))
    log("scenes: %d models (%d scanned), %s pieces on the estate (placed at Play)" % (len(models), len(scans), spec.get("counts", {}).get("items")))

def clear_old():
    n = 0
    for a in actors.get_all_level_actors():
        cn = a.get_class().get_name()
        if cn in ("DIFoliage", "DIFoliageCover"):
            actors.destroy_actor(a)
            n += 1
    if n:
        log("removed %d old foliage actors" % n)


def place(frame=None, baked=False):
    """Into the level open now: imports the meshes (those not yet imported, or all with DI_FOLIAGE_REIMPORT=1),
    makes the materials and adds the Trees and GroundPlants actors (removing old ones). `frame` is the
    importer's (yaw, mirror, scale) as the level builder found it (worked out here when None);
    `baked`: for a baked map's level (the plants keep their own colours there). Returns the frame used."""
    again = os.environ.get("DI_FOLIAGE_REIMPORT", "") == "1"
    clear_old()
    weather_mpc()
    if os.environ.get("DI_TREES", "on").lower() != "off":
        frame = place_trees(frame, again) or frame
    frame = place_plants(frame, baked, again) or frame
    if os.environ.get("DI_ROCKS", "on").lower() != "off":
        place_rocks(again)   # (a baked map's pack has its own Rocks: Tools/mapbaker/bake.py runs make_rocks --pack)
        place_deadwood(again)   # (and its DeadWood, from the same tool)
    if os.environ.get("DI_BARRIERS", "on").lower() != "off":
        place_barriers(baked)
    if os.environ.get("DI_SCENES", "on").lower() != "off":
        place_scenes(baked)   # (environment plan E6: a baked map's pack has its own Scenes, bake.py runs make_scenes --pack)
    # The wildlife (environment plan E7, Docs/Wildlife.md): its models, materials, midges and the ADIWildlife that reads the
    # pack's Wildlife/wildlife.json (a baked map's own, from Tools/mapbaker/bake.py's make_wildlife --pack).
    if os.environ.get("DI_WILDLIFE", "on").lower() != "off":
        import ue_wildlife
        ue_wildlife.place(again)
    return frame


def main():
    """On its own: the estate level as it is, its foliage replaced, saved."""
    prepare_scans()
    if os.environ.get("DI_SCANS", "").lower() == "only":
        log("scans copied (DI_SCANS=only): now run the builders")
        return
    if not eal.does_asset_exist(MAP):
        raise RuntimeError("no %s: build the estate first (Tools/map/ue_build_estate.py)" % MAP)
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    place()
    if not levels.save_current_level():
        raise RuntimeError("couldn't save " + MAP)
    log("done")


if __name__ == "__main__":
    main()

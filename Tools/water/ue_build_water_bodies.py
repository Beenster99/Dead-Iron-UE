"""The estate's Water plugin bodies (Docs/Water.md, "Unreal's Water plugin"): the sea, the lochs and the rivers.

Run by Tools/map/ue_build_estate.py after the terrain and the burns' ribbons (it calls place()); on its own:

    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>/Tools/water/ue_build_water_bodies.py"

opens /Game/Maps/Estate, replaces the bodies and saves. Reads build/map/terrain/water_bodies.json, which
Tools/map/make_terrain.py writes (Tools/water/water_bodies.py). Sim metres become Unreal cm as everywhere on
the estate: (100 x, 100 z, 100 y).

What it makes (every actor labelled "DIWater_*", in the outliner folder "Water/Bodies", tagged
"DIWaterBody"; all are rebuilt each run):
- one Water Zone over the field and the far sea, tessellated only round the camera;
- the sea: one Water plugin ocean at sea level, its spline along the field's coast;
- each loch: a lake at its level;
- each run of Saddell Water and Glenlussa Water: a river on its own line and water line, with the width,
  depth and current of every kept point (the trucks wade in the same surface: water:match in water_test).
The hill burns stay make_terrain's ribbons (M_EstateWater): the plugin can't stand water on a fall.

Materials: each body gets a material instance of the plugin's own material for its kind under
/Game/Water/Plugin, with the burns' peat colour (per metre in Docs/Water.md, handed over as the
plugin's material takes them: plugin_colour). Rivers' sea/loch transition and far materials get it too. Every parameter each plugin material has is logged, so the on-screen pass
can tune by name.
The rivers' three near materials hang on our own copies of the plugin's (Copy_*), which add the ripples and
the rain rings (RIVER_TOP); if a copy can't be made the rivers keep the plugin's own, with a warning.

The Water plugin (Experimental in 5.8) must be enabled (DeadIron.uproject). Nothing here writes into
Content/Authored (Docs/Authoring.md).
"""
import json
import os
import sys
import traceback

import unreal

MAP = "/Game/Maps/Estate"
MAT_DIR = "/Game/Water/Plugin"
LABEL = "DIWater_"
FOLDER = "Water/Bodies"
TAG = "DIWaterBody"
FAR_HALF_CM = 25000.0 * 100        # the far sea's reach (make_terrain FAR_HALF), cm
LOCAL_TESSELLATION_CM = 600.0 * 100  # the water's mesh is tessellated this far round the camera, cm
RIVER_DRAWN_M = 20.48               # a river is drawn at least this wide: its edges must end under the banks.
                                    # At the channel's own 8.6 m they stood in the open bed as a brown wall
INFO_RESOLUTION = 2048              # the water info texture: ~29 cm a texel over the local square

# The water's colour (Docs/Water.md "The water's look"): per metre, handed over per centimetre.
# (14 Dec) (0.8, 1.7, 3.6) with next to no scattering drew blood-red to purple in the deeper river once the
# plugin took it properly: closer together and more scattering (fine peat silt) for tea-brown in the shallows,
# dark umber deep down.
PEAT_ABSORPTION = (0.9, 1.3, 1.9)
PEAT_SCATTERING = (0.03, 0.024, 0.016)
SEA_ABSORPTION = (0.45, 0.09, 0.07)
SEA_SCATTERING = (0.010, 0.012, 0.011)


def log(msg):
    unreal.log("[DeadIron] water bodies: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] water bodies: " + msg)


def project():
    return os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))


def props_of(obj):
    """The editor property names an object answers to (for the log when a name doesn't fit this engine)."""
    out = []
    for n in dir(obj):
        if n.startswith("_"):
            continue
        try:
            obj.get_editor_property(n)
            out.append(n)
        except Exception:  # noqa: BLE001
            pass
    return out


def set_any(obj, names, value, what=""):
    """Sets the first of names obj has; warns (with what it does have) if none fits."""
    for n in names:
        try:
            obj.set_editor_property(n, value)
            return n
        except Exception:  # noqa: BLE001
            continue
    warn("%s: none of %s on %s; it has: %s" % (what or "property", names, obj.get_class().get_name(),
                                               ", ".join(props_of(obj))))
    return None


def get_any(obj, names):
    for n in names:
        try:
            return obj.get_editor_property(n)
        except Exception:  # noqa: BLE001
            continue
    return None


def cls(name):
    c = getattr(unreal, name, None)
    if c is None:
        raise RuntimeError("no unreal.%s: enable the Water plugin (DeadIron.uproject) and restart the editor" % name)
    return c


def ue(x, z, y=0.0):
    return unreal.Vector(x * 100.0, z * 100.0, y * 100.0)


# ---- the level ----------------------------------------------------------------------------------

def clear_old(world):
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    gone = 0
    for a in sub.get_all_level_actors():
        if a.get_actor_label().startswith(LABEL):
            sub.destroy_actor(a)
            gone += 1
    if gone:
        log("removed %d old bodies" % gone)


def spawn(c, at, label):
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    a = sub.spawn_actor_from_class(c, at, unreal.Rotator(0, 0, 0))
    if a is None:
        raise RuntimeError("couldn't spawn %s" % c.get_name() if hasattr(c, "get_name") else c)
    a.set_actor_label(LABEL + label)
    a.set_folder_path(FOLDER)
    tags = list(a.tags)
    tags.append(TAG)
    a.tags = tags
    # Always loaded, like the old water meshes (the ripples and the spate find them all at once).
    try:
        a.set_editor_property("is_spatially_loaded", False)
    except Exception:  # noqa: BLE001
        pass
    return a


def body_component(actor):
    c = None
    for getter in ("get_water_body_component",):
        f = getattr(actor, getter, None)
        if f:
            try:
                c = f()
            except Exception:  # noqa: BLE001
                c = None
    if c is None:
        comps = actor.get_components_by_class(cls("WaterBodyComponent"))
        c = comps[0] if comps else None
    return c


def spline_of(actor):
    f = getattr(actor, "get_water_spline", None)
    s = f() if f else None
    if s is None:
        comps = actor.get_components_by_class(unreal.SplineComponent)
        s = comps[0] if comps else None
    if s is None:
        raise RuntimeError("%s has no spline" % actor.get_actor_label())
    return s


def lay_spline(spline, pts, closed, linear=True):
    """pts: Unreal world points. Linear points: the plugin's surface is the line the sim interpolates."""
    spline.clear_spline_points(False)
    for p in pts:
        spline.add_spline_point(p, unreal.SplineCoordinateSpace.WORLD, False)
    if linear:
        for k in range(len(pts)):
            spline.set_spline_point_type(k, unreal.SplinePointType.LINEAR, False)
    spline.set_closed_loop(closed, False)
    spline.update_spline()


def curve(values, scale):
    """An InterpCurveFloat over the spline's point indices (the plugin's per-point metadata)."""
    pts = []
    for k, v in enumerate(values):
        p = unreal.InterpCurvePointFloat()
        p.set_editor_property("in_val", float(k))
        p.set_editor_property("out_val", float(v) * scale)
        try:
            p.set_editor_property("interp_mode", unreal.InterpCurveMode.CIM_LINEAR)
        except Exception:  # noqa: BLE001
            pass
        pts.append(p)
    c = unreal.InterpCurveFloat()
    c.set_editor_property("points", pts)
    return c


def set_metadata(actor, comp, rv):
    # 5.8: the metadata is an Instanced property Python can't reach; our module sets it
    # (ADIWaterBodies::SetRiverCurves, Source/DeadIron/Water/DIWaterBodies.h).
    width = [max(float(v), RIVER_DRAWN_M) for v in rv["width"]]
    setter = getattr(getattr(unreal, "DIWaterBodies", None), "set_river_curves", None)
    if setter is not None:
        if setter(actor, [v * 100.0 for v in width], [float(v) * 100.0 for v in rv["depth"]],
                  [float(v) * 100.0 for v in rv["velocity"]]):
            return True
        warn("river %s: SetRiverCurves found no spline metadata" % actor.get_actor_label())
    md = None
    for o in (actor, comp):
        if o is None:
            continue
        f = getattr(o, "get_water_spline_metadata", None)
        if f:
            try:
                md = f()
            except Exception:  # noqa: BLE001
                md = None
        if md is None:
            md = get_any(o, ["water_spline_metadata", "spline_metadata"])
        if md is not None:
            break
    if md is None:
        warn("river %s: no spline metadata found; its width and depth are the plugin's defaults" % actor.get_actor_label())
        return False
    ok = set_any(md, ["river_width"], curve(width, 100.0), "river width")
    set_any(md, ["depth"], curve(rv["depth"], 100.0), "river depth")
    # (WaterVelocityScalar is in the plugin's units: cm/s along the spline.)
    set_any(md, ["water_velocity_scalar"], curve(rv["velocity"], 100.0), "river current")
    return ok is not None


# ---- materials ----------------------------------------------------------------------------------

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # (water_material, beside this file)

_logged = set()


# Every material a body draws with (Si-Beast probe, 14 Dec): the river at the ford is drawn with its
# ocean transition material (the sea's extent covers the map, so river tiles count as meeting the sea), and
# far off with its static mesh material; each one needs the colour, or the river shows the plugin's
# turquoise.
BODY_MATERIALS = (
    ("water_material", ""),
    ("ocean_transition_material", "_ToSea"),
    ("lake_transition_material", "_ToLoch"),
    ("water_static_mesh_material", "_Far"),
)


def plugin_colour(absorption, scattering):
    """Our coefficients per metre as the plugin's water material takes them. Its material works out,
    per cm, absorption = 1 / (RGB x A) and scattering = RGB x A / 1000 (Si-Beast probe, 14 Dec; its
    defaults are absorption (10, 150, 350, A 8) and scattering (1, 1, 1, A 0.5)). With A = 1:
    absorption RGB = 1 / (per m x 0.01), scattering RGB = per m x 0.01 x 1000. (We used to hand over the
    per-cm values themselves: the reciprocal, so nearly clear water: turquoise.)"""
    ab = unreal.LinearColor(*(1.0 / max(v * 0.01, 1e-6) for v in absorption), 1.0)
    sc = unreal.LinearColor(*(v * 10.0 for v in scattering), 1.0)
    return ab, sc


# ---- the rivers' own copy of the plugin's material ---------------------------------------------

# The plugin's river materials are instances of one material: Water_Material, Water_Material_Inst,
# Water_Material_River, then the two transitions (read from 5.8's assets, 14 Dec). None of them has the ripples' parameters, so
# the rivers draw with our copies: the material with RIVER_TOP put in front of its output, and the instances
# copied as they are and hung on it. Made afresh each build, never in git (it's engine content).
COPY = "Copy_"

RIVER_TOP = """
// The ripples round the action and the rain's rings, on top of the plugin's own waves. N is its normal, up
// (or down, seen from under the water): as a slope the two add.
float side = N.z < 0.0 ? -1.0 : 1.0;
float2 grad = -N.xy / (side * max(abs(N.z), 0.15));
float foam = 0.0;
// (The rings are a few centimetres: below a pixel past ~40 m. The river's own current isn't reachable here:
// the rings stay where they fall, gone in about a second.)
float2 rp = WP.xy / 100.0; float rt = Time; float rrain = Rain; float2 rflow = 0;
#RAIN_RINGS#
grad += rg * (1.0 - saturate((Dist - 3000.0) / 3000.0));
float2 ru = (WP.xy - float2(X0, Y0)) / max(Size, 1.0);
if (On > 0.5 && all(ru > 0.0) && all(ru < 1.0))
{
    float4 s = Texture2DSampleLevel(Tex, View.MaterialTextureBilinearClampedSampler, ru, 0);
    float edge = saturate(min(min(ru.x, 1.0 - ru.x), min(ru.y, 1.0 - ru.y)) * 25.0);
    grad += s.yz * edge;
    foam = saturate(s.w * edge);
}
grad = clamp(grad, -2.0, 2.0);
return float4(side * normalize(float3(-grad, 1.0)), foam);
"""

_copies = {}
_copy_failed = []


def ripple_top(m):
    """Puts RIVER_TOP between material m's attributes and its output. Raises if any wire won't go in."""
    import water_material
    mel = unreal.MaterialEditingLibrary
    split = getattr(getattr(unreal, "DIWaterBodies", None), "split_material_output", None)
    if split is None:
        raise RuntimeError("this editor's DeadIron module has no SplitMaterialOutput: compile it")
    pair = list(split(m))
    if len(pair) != 2:
        raise RuntimeError("%s doesn't use material attributes" % m.get_name())
    get, join = pair
    outs = [str(n) for n in mel.get_material_expression_output_names(get)][1:5]
    ins = [str(n) for n in mel.get_material_expression_input_names(join)][1:5]
    if len(outs) != 4 or len(ins) != 4:
        raise RuntimeError("the split has pins %s, the join %s" % (outs, ins))

    def node(c, x, y, **props):
        e = mel.create_material_expression(m, c, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(a, out, b, pin):
        if not mel.connect_material_expressions(a, out, b, pin):
            raise RuntimeError("couldn't link %s.%s to %s.%s" % (a.get_name(), out, b.get_name(), pin))

    def custom(code, names, kind, desc, x, y):
        e = node(unreal.MaterialExpressionCustom, x, y, code=code, description=desc, output_type=kind)
        cs = []
        for n in names:
            c = unreal.CustomInput()
            c.set_editor_property("input_name", n)
            cs.append(c)
        e.set_editor_property("inputs", cs)
        return e

    kinds = unreal.CustomMaterialOutputType
    feeds = [("N", get, outs[0]),
             ("WP", node(unreal.MaterialExpressionWorldPosition, 1200, 3000), ""),
             ("Time", node(unreal.MaterialExpressionTime, 1200, 3100), ""),
             ("Dist", node(unreal.MaterialExpressionPixelDepth, 1200, 3200), "")]
    rain = None
    if unreal.EditorAssetLibrary.does_asset_exist("/Game/Weather/MPC_Weather"):
        mpc = unreal.load_asset("/Game/Weather/MPC_Weather")
        if "Rain" in [str(p.get_editor_property("parameter_name")) for p in mpc.get_editor_property("scalar_parameters")]:
            rain = node(unreal.MaterialExpressionCollectionParameter, 1200, 3300, collection=mpc, parameter_name="Rain")
    if rain is None:
        warn("no MPC_Weather Rain (Tools/ue_build_weather.py): the rivers are built without rain rings")
        rain = node(unreal.MaterialExpressionConstant, 1200, 3300, r=0.0)
    feeds.append(("Rain", rain, ""))
    for k, (pin, name, v) in enumerate((("X0", "RippleX0", 0.0), ("Y0", "RippleY0", 0.0), ("Size", "RippleSize", 3200.0), ("On", "RippleOn", 0.0))):
        feeds.append((pin, node(unreal.MaterialExpressionScalarParameter, 1200, 3400 + 100 * k, parameter_name=name,
                                default_value=v, group="Dead Iron ripples"), ""))
    tex = node(unreal.MaterialExpressionTextureObjectParameter, 1200, 3800, parameter_name="Ripples",
               texture=unreal.load_asset(water_material.DEFAULT_RIPPLES), group="Dead Iron ripples")
    tex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    feeds.append(("Tex", tex, ""))
    top = custom(RIVER_TOP.replace("#RAIN_RINGS#", water_material.RAIN_RINGS), [f[0] for f in feeds], kinds.CMOT_FLOAT4,
                 "Dead Iron: ripples and rain rings", 1600, 3000)
    for pin, e, out in feeds:
        link(e, out, top, pin)
    nrm = node(unreal.MaterialExpressionComponentMask, 1900, 3000, r=True, g=True, b=True, a=False)
    foam = node(unreal.MaterialExpressionComponentMask, 1900, 3150, r=False, g=False, b=False, a=True)
    link(top, "", nrm, "")
    link(top, "", foam, "")
    link(nrm, "", join, ins[0])
    # The churned water: a little of the burns' creamy froth, matt, over the water's own colour.
    for k, (code, kind) in enumerate((("return lerp(V, float3(0.78, 0.74, 0.66), F * 0.6);", kinds.CMOT_FLOAT3),
                                      ("return saturate(V + F * 0.6);", kinds.CMOT_FLOAT1),
                                      ("return lerp(V, 0.6, F * 0.6);", kinds.CMOT_FLOAT1))):
        e = custom(code, ["V", "F"], kind, "Dead Iron: froth on " + outs[k + 1], 2100, 3100 + 150 * k)
        link(get, outs[k + 1], e, "V")
        link(foam, "", e, "F")
        link(e, "", join, ins[k + 1])
    errors = [str(x) for x in (mel.recompile_material(m) or [])]
    if errors:
        raise RuntimeError("%s doesn't compile: %s" % (m.get_name(), "; ".join(errors[:4])))


def values_of(mat):
    """Every scalar and vector value the material or instance draws with, by name (to prove a copy is the same)."""
    mel = unreal.MaterialEditingLibrary
    if not isinstance(mat, unreal.MaterialInstanceConstant):
        return {}
    out = {str(n): round(mel.get_material_instance_scalar_parameter_value(mat, n), 5) for n in mel.get_scalar_parameter_names(mat)}
    for n in mel.get_vector_parameter_names(mat):
        c = mel.get_material_instance_vector_parameter_value(mat, n)
        out[str(n)] = tuple(round(v, 5) for v in (c.r, c.g, c.b, c.a))
    return out


def copy_of(mat):
    """Our copy of a plugin material or instance, its parents copied first."""
    path = mat.get_path_name()
    if path.startswith(MAT_DIR):
        return mat
    if path in _copies:
        return _copies[path]
    eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
    instance = isinstance(mat, unreal.MaterialInstanceConstant)
    parent = copy_of(mat.get_editor_property("parent")) if instance else None
    to = MAT_DIR + "/" + COPY + mat.get_name()
    c = eal.duplicate_asset(path.split(".")[0], to)
    if c is None:
        raise RuntimeError("couldn't copy %s to %s" % (path, to))
    if instance:
        want = values_of(mat)
        mel.set_material_instance_parent(c, parent)
        mel.update_material_instance(c)
        got = values_of(c)
        off = [n for n in want if got.get(n) != want[n]]
        if off:
            raise RuntimeError("%s lost its own values when hung on our copy: %s" % (to, ", ".join(off[:8])))
    else:
        ripple_top(c)
    eal.save_loaded_asset(c)
    _copies[path] = c
    return c


def clear_copies():
    """Last build's copies go, the instances before what they hang on."""
    eal = unreal.EditorAssetLibrary
    _copies.clear()
    del _copy_failed[:]
    old = [str(p).split(".")[0] for p in eal.list_assets(MAT_DIR, recursive=False) if ("/" + COPY) in str(p)]
    kids = {p: isinstance(unreal.load_asset(p), unreal.MaterialInstanceConstant) for p in old}
    for p in sorted(old, key=lambda q: (not kids[q], -len(q))):
        if not eal.delete_asset(p):
            warn("couldn't delete last build's " + p)


def river_material(base):
    """base, or our copy of it with the ripples and rain rings. If that can't be made the rivers keep the
    plugin's own material: no ripples, but never a broken build (the water test says so)."""
    if _copy_failed:
        return base
    try:
        return copy_of(base)
    except Exception as e:  # noqa: BLE001
        _copy_failed.append(str(e))
        warn("the rivers are built WITHOUT ripples and rain rings (%s): %s\n%s" % (base.get_path_name(), e, traceback.format_exc()))
        return base


def tinted_from(base, name, kind, absorption, scattering):
    """A material instance of base with the water's colour set by name. Returns it."""
    # (Our own tinted instance, met again: back to what it hangs on. Our copies of the plugin's stay.)
    if isinstance(base, unreal.MaterialInstanceConstant) and base.get_path_name().startswith(MAT_DIR + "/MI_DIWater_"):
        base = base.get_editor_property("parent")
    if base is None:
        return None
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    path = MAT_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = tools.create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel = unreal.MaterialEditingLibrary
    mel.set_material_instance_parent(mi, base)
    vec = [str(n) for n in mel.get_vector_parameter_names(base)]
    sca = [str(n) for n in mel.get_scalar_parameter_names(base)]
    if base.get_path_name() not in _logged:
        _logged.add(base.get_path_name())
        log("%s material %s: vectors %s; scalars %s" % (kind, base.get_path_name(), vec, sca))
    ab, sc = plugin_colour(absorption, scattering)
    hit = []
    for n in vec:
        low = n.lower()
        if "foam" in low:
            continue  # Foam Scattering is the foam's, not the water's
        if "absorption" in low:
            mel.set_material_instance_vector_parameter_value(mi, n, ab)
            hit.append(n)
        elif "scattering" in low:
            mel.set_material_instance_vector_parameter_value(mi, n, sc)
            hit.append(n)
    if not hit:
        warn("%s (%s): the plugin material has no absorption/scattering parameter by those names; colour left at its default"
             % (kind, name))
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    return mi


def tint_body(comp, kind, absorption, scattering):
    """Every material the body draws with, coloured: the water itself, its transitions into the sea and
    lochs, and its far static mesh."""
    n = 0
    for prop, suffix in BODY_MATERIALS:
        base = None
        if prop == "water_material":
            f = getattr(comp, "get_water_material", None)
            if f:
                try:
                    base = f()
                except Exception:  # noqa: BLE001
                    base = None
        if base is None:
            base = get_any(comp, [prop])
        if base is None:
            if prop == "water_material":
                warn("%s: no plugin water material to start from" % kind)
            continue
        if kind == "River" and suffix != "_Far":
            base = river_material(base)
        mi = tinted_from(base, "MI_DIWater_" + kind + suffix, kind, absorption, scattering)
        if mi is None:
            continue
        if prop == "water_material" and getattr(comp, "set_water_material", None):
            comp.set_water_material(mi)
        else:
            set_any(comp, [prop], mi, prop.replace("_", " "))
        n += 1
    return n


# ---- the bodies ---------------------------------------------------------------------------------

def zone():
    z = spawn(cls("WaterZone"), unreal.Vector(0, 0, 0), "Zone")
    half = FAR_HALF_CM
    set_any(z, ["zone_extent"], unreal.Vector2D(2 * half, 2 * half), "zone extent")
    set_any(z, ["render_target_resolution"], unreal.IntPoint(INFO_RESOLUTION, INFO_RESOLUTION), "water info resolution")
    set_any(z, ["enable_local_only_tessellation", "b_enable_local_only_tessellation"], True, "local tessellation")
    set_any(z, ["local_tessellation_extent"], unreal.Vector(LOCAL_TESSELLATION_CM, LOCAL_TESSELLATION_CM, 100000.0),
            "local tessellation extent")
    return z


def join_zone(z):
    """Every body tied to zone z. Raises if one isn't: it would be in the level but never drawn.

    Left to itself the plugin asks the saved level's actor list as well, which still holds the zone clear_old
    has just destroyed (until the level is saved), and ties the bodies to that one: no river, sea or lochs in
    the game (found on the ford, 14 Dec). So each is told its zone."""
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    want, lost, flat, n = z.get_path_name(), [], [], 0
    for a in sub.get_all_level_actors():
        if not isinstance(a, unreal.WaterBody) or not a.get_actor_label().startswith(LABEL):
            continue
        c = body_component(a)
        c.set_water_zone_override(z)
        # Beyond the zone's tessellation round the camera a body draws with its own far mesh. The plugin
        # switches that on when it finds a live zone at the spawn, so not here: it's set by hand.
        far = c.get_editor_property("static_mesh_settings")
        far.set_editor_property("enable_water_body_static_mesh", True)
        c.set_editor_property("static_mesh_settings", far)
        if not a.get_components_by_class(cls("WaterBodyStaticMeshComponent")):
            flat.append(a.get_actor_label())
        got = c.get_editor_property("owning_water_zone")
        n += 1
        if got is None or got.get_path_name() != want:
            lost.append("%s (%s)" % (a.get_actor_label(), got.get_path_name() if got else "no zone"))
    if lost:
        raise RuntimeError("%d of %d water bodies aren't in our zone, so they wouldn't be drawn: %s" % (len(lost), n, ", ".join(lost[:6])))
    if flat:
        raise RuntimeError("%d of %d water bodies have no far mesh, so they'd vanish far off: %s" % (len(flat), n, ", ".join(flat[:6])))
    log("all %d bodies are in the zone, each with its far mesh" % n)


def no_landscape(comp):
    # The beds are cut in the map's own data: the bodies must not try to carve a landscape (there is none).
    set_any(comp, ["affects_landscape", "b_affects_landscape"], False, "affects landscape")


def ocean(o):
    if not o or not o.get("loops"):
        return None
    level = o["level"]
    a = spawn(cls("WaterBodyOcean"), ue(0, 0, level), "Sea")
    coast = o["loops"][0]
    lay_spline(spline_of(a), [ue(x, z, level) for x, z in coast], closed=True, linear=False)
    comp = body_component(a)
    if comp is not None:
        no_landscape(comp)
        set_any(comp, ["ocean_extents"], unreal.Vector2D(2 * FAR_HALF_CM, 2 * FAR_HALF_CM), "ocean extents")
        tint_body(comp, "Sea", SEA_ABSORPTION, SEA_SCATTERING)
    return a


def lakes(ls):
    out = []
    for k, lk in enumerate(ls):
        a = spawn(cls("WaterBodyLake"), ue(lk["loop"][0][0], lk["loop"][0][1], lk["level"]), "Loch_%02d" % k)
        lay_spline(spline_of(a), [ue(x, z, lk["level"]) for x, z in lk["loop"]], closed=True, linear=False)
        comp = body_component(a)
        if comp is not None:
            no_landscape(comp)
            tint_body(comp, "Loch", PEAT_ABSORPTION, PEAT_SCATTERING)
        out.append(a)
    return out


def rivers(rs):
    out, meta_ok = [], 0
    for k, rv in enumerate(rs):
        p0 = rv["points"][0]
        a = spawn(cls("WaterBodyRiver"), ue(p0[0], p0[1], p0[2]), "River_%02d_%s" % (k, rv["name"].replace(" ", "")))
        lay_spline(spline_of(a), [ue(x, z, y) for x, z, y in rv["points"]], closed=False, linear=True)
        comp = body_component(a)
        if comp is not None:
            no_landscape(comp)
            tint_body(comp, "River", PEAT_ABSORPTION, PEAT_SCATTERING)
        meta_ok += 1 if set_metadata(a, comp, rv) else 0
        out.append(a)
    log("%d river runs, %d with their own width, depth and current" % (len(out), meta_ok))
    return out


def place(bodies_path=None):
    """Builds the bodies into the current level (the estate builder calls this). Returns the actors' count."""
    bodies_path = bodies_path or os.path.join(project(), "build", "map", "terrain", "water_bodies.json")
    if not os.path.exists(bodies_path):
        warn("no %s: run python Tools/map/make_terrain.py (the sea, lochs and rivers are missing)" % bodies_path)
        return 0
    b = json.load(open(bodies_path))
    unreal.EditorAssetLibrary.make_directory(MAT_DIR)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    clear_old(world)
    clear_copies()
    z = zone()
    sea = ocean(b.get("ocean"))
    lk = lakes(b.get("lakes", []))
    rs = rivers(b.get("rivers", []))
    join_zone(z)
    n = 1 + (1 if sea else 0) + len(lk) + len(rs)
    if rs:
        log("rivers: ripples and rain rings %s" % ("NOT in their material: " + "; ".join(_copy_failed) if _copy_failed
                                                   else "in our copies: " + ", ".join(sorted(c.get_name() for c in _copies.values()))))
    log("PASS: zone, %s, %d lochs, %d river runs" % ("the sea" if sea else "no sea", len(lk), len(rs)))
    return n


def main():
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not les.load_level(MAP):
        raise RuntimeError("couldn't open " + MAP + ": build the estate first (Tools/map/ue_build_estate.py)")
    try:
        place()
    except Exception as e:  # noqa: BLE001
        unreal.log_error("[DeadIron] water bodies FAILED: %s\n%s" % (e, traceback.format_exc()))
        raise
    if not les.save_current_level():
        raise RuntimeError("couldn't save " + MAP)


if __name__ == "__main__" and os.environ.get("DI_ESTATE_LIBRARY") != "1":
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    main()

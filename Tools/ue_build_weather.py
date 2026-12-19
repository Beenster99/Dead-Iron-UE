"""Editor Python: the weather's and the sky's assets (Docs/Weather.md). Run it once on the PC before the
level builders, and again after changing anything here:

    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_weather.py"

It makes, in /Game/Weather:
  MPC_Weather    what the ground, foliage and water materials read (ADIWeather sets it every frame):
                 the ground's wetness, puddles, rain, the burns' spate, the wind, night and day
  MPC_Sky        what the sky's materials read (ADISky sets it): the cloud layers and their looks, the
                 stars' clock, the moon and sun, lightning, the rare skies
  M_DICloud      the volumetric clouds, two layers of kinds of cloud following the weather, lit by the
                 sun, the moon and lightning (torque-shed-ue's M_RideCloudV2)
  M_DIHighCloud  the cirrus sheet over the sky
  M_DIStars      the stars, the Milky Way, the moon and the towns' glow, on a dome round the camera
  M_DIRainbow    the rainbow, fogbow and glory opposite the sun
  M_DIRainShaft  a curtain of rain under a far shower
  M_DIBolt       a lightning fork
  M_DIRainSprite the rain's splashes, drips off roofs (ADIWeatherFx)
  M_DIRainField  the fallback rain and snow, moved on the graphics card (Tools/weather/rain_field.hlsl)
  M_DISnowCover  the lying snow over everything, a post-process (Tools/weather/snow_cover.hlsl)
  M_DIRainDrop, M_DIRainRing, M_DISnowFlake, M_DIMist
                 the Niagara sprites' materials: drops and droplets, splash rings, flakes, mist banks
  NS_DIRain, NS_DIRainSplash, NS_DISnow, NS_DIMist
                 the Niagara GPU systems round the camera (ADIWeatherFx), made by the game's editor code
                 (UDIWeatherNiagaraBuilder) from Tools/weather/niagara_weather.hlsl: build the editor first
and the textures from Data/Sky (cloud noise sheets, the star map, the cirrus).

The levels need nothing of this: ADISky finds the level's sun, sky light, atmosphere, fog, cloud and
post-process volume (or makes its own), puts M_DICloud on the cloud, and spawns the dome, sheet,
rainbow and bolts itself. The materials are torque-shed-ue's (Tools/ue_build_level.py at commit
456b80e), renamed; see Tools/weather/SOURCES.md.
"""
import json
import os

import unreal

SKY_DIR = "/Game/Weather"
MAT_DIR = SKY_DIR

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("[DeadIron] weather: " + msg)


def try_set(obj, prop, value):
    """Set an editor property if this engine version has it; log (don't fail) when it doesn't."""
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] weather: couldn't set %s: %s" % (prop, e))
        return False


def enum(cls_name, *names):
    """The first of names that the enum has (they're spelt differently across engine versions)."""
    cls = getattr(unreal, cls_name, None)
    for n in names:
        if cls is not None and hasattr(cls, n):
            return getattr(cls, n)
    return None


def sky_data_dir():
    return os.path.join(os.path.abspath(unreal.Paths.project_dir()), "Data", "Sky")


def _material_nodes(m):
    """The material's nodes, by whichever way this engine's Python lets them be listed ([] if none)."""
    for get in (lambda: mel.get_material_expressions(m),
                lambda: m.get_editor_only_data().get_editor_property("expression_collection").get_editor_property("expressions"),
                lambda: m.get_editor_property("expressions")):
        try:
            nodes = get()
            if nodes is not None:
                return [n for n in nodes if n is not None]
        except Exception:  # noqa: BLE001
            pass
    return []


def _node_count(m):
    try:
        return int(mel.get_num_material_expressions(m))
    except Exception:  # noqa: BLE001
        return len(_material_nodes(m))


def new_material(name, folder=MAT_DIR):
    """The material, empty: made if it isn't there, otherwise emptied and filled again in place, never
    deleted. The levels save M_DICloud on their cloud (and anything may reference the others), and
    deleting a referenced asset fails ("ForceDeleteObject failed ... potentially corrupt", build 8).
    In UE 5.8 delete_all_material_expressions leaves some nodes behind (the ground thread's PR #217),
    and each run then added duplicates until M_DICloud stopped compiling (0.5.1): whatever is left is
    deleted one by one, and if anything still is, the material is made afresh and every reference to
    the old one moved onto it (consolidated), then given the old name."""
    path = folder + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        m = unreal.load_asset(path)
        if isinstance(m, unreal.Material):
            mel.delete_all_material_expressions(m)
            for n in _material_nodes(m):
                try:
                    mel.delete_material_expression(m, n)
                except Exception:  # noqa: BLE001
                    pass
            left = _node_count(m)
            if left == 0:
                return m
            unreal.log_warning("[DeadIron] weather: %s kept %d nodes after emptying: made afresh" % (name, left))
            fresh = asset_tools.create_asset(name + "_Fresh", folder, unreal.Material, unreal.MaterialFactoryNew())
            if fresh and unreal.EditorAssetLibrary.consolidate_assets(fresh, [m]):
                unreal.EditorAssetLibrary.rename_asset(folder + "/" + name + "_Fresh", path)
                return unreal.load_asset(path)
            unreal.log_error("[DeadIron] weather: %s couldn't be made afresh" % name)
            return m
        unreal.EditorAssetLibrary.delete_asset(path)
    return asset_tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())


def compiles(m, name):
    """False (logged) when the material has no shader instructions: it failed to compile, and the
    engine would draw it as the default material."""
    try:
        st = mel.get_statistics(m)
        n = int(st.get_editor_property("num_pixel_shader_instructions"))
    except Exception as e:  # noqa: BLE001
        log("%s: statistics unavailable (%s)" % (name, e))
        return True
    if n <= 0:
        unreal.log_error("[DeadIron] weather: %s doesn't compile (0 pixel shader instructions): open it in the editor for the error" % name)
        return False
    log("%s: %d pixel shader instructions, %d nodes" % (name, n, _node_count(m)))
    return True


class Graph:
    """A little helper for building material graphs from Python, laying nodes out in a column."""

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
        unreal.log_warning("[DeadIron] weather: couldn't link %s.%s to %s.%s" % (a.get_name(), out, b.get_name(), pin))

    def const(self, v):
        if isinstance(v, (tuple, list)):
            return self.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(v[0], v[1], v[2], 1.0))
        return self.node(unreal.MaterialExpressionConstant, r=float(v))


# --- The parameter collections ------------------------------------------------------------------------

WEATHER_MPC = SKY_DIR + "/MPC_Weather"
# ADIWeather sets these every frame (Source/DeadIron/Weather/DIWeather.cpp). The defaults are a normal dry
# day, so a level opened in the editor (no game running) looks as it was built. The names the ground,
# foliage and water threads agreed (Docs/Weather.md); where torque-shed-ue has the same name it means the same.
WEATHER_PARAMS = (
    ("WetOpen", 0.35),       # Dead Iron's wetness of open ground, 0 bone dry .. 1 waterlogged (0.35 as the map was made)
    ("WetForest", 0.35),     # and of the forest floor
    ("Wetness", 0.33),       # how wet open ground looks, 0 dry .. 1 soaked (from WetOpen)
    ("Puddles", 0.0),        # standing water in the low spots and ruts, 0 .. 1
    ("Rain", 0.0),           # how hard it's raining for the eye, 0 .. 1
    ("Flood", 0.0),          # the burns' spate, 0 as designed .. 1 full
    ("FloodRise", 0.0),      # metres the burns stand above their designed level now (Flood x 0.5)
    ("Wind", 1.0),           # the grass and trees' sway: 1 the usual breeze, 0.15 calm .. 2.5 a gale
    ("WindX", 0.71),         # the way the wind blows (towards; x east, y south): from the south west by default
    ("WindY", -0.71),
    ("Night", 0.0),          # 0 day .. 1 night (lamps, lit windows)
    ("DayLight", 1.0),       # 1 day .. 0 night (the sky model's day light)
    ("Fog", 0.0),            # Dead Iron's fog, 0 .. 1
    ("CloudShadow", 1.0),    # torque-shed-ue's noise cloud shadows: 1 none .. 0.45 most of the ground
    ("LeafGlow", 1.0),       # how much of the light through leaves is left (less under a dull sky)
    ("Snow", 0.0),           # lying snow's cover where the camera is, 0 none .. 1 white (Sim/Weather/Snow.h)
    ("LeafFresh", 0.0),      # spring's paler green on broadleaves, 0 .. 1 (from the date; the trees thread's)
    ("LeafTurn", 0.0),       # autumn's colour, 0 .. 1
    ("LeafDrop", 0.0),       # the share of broadleaf leaves gone, 0 .. 1 (over 0.5 the trees go bare)
    ("Time", 0.0),           # the server's seconds, under an hour (for anything that animates in step)
    # [snow] (Docs/Weather.md "Snow") the lying snow's depth (m) at 0, 120, 240, 360 and 480 m above OD; thaw
    # to slush and refrozen ice (0..1); snow fallen here in the last hours (m: tracks fill in); snow falling
    # now (0..1 of a heavy fall); the air at the camera (C).
    ("SnowB0", 0.0), ("SnowB1", 0.0), ("SnowB2", 0.0), ("SnowB3", 0.0), ("SnowB4", 0.0),
    ("Slush", 0.0), ("Ice", 0.0), ("SnowFresh", 0.0), ("SnowFall", 0.0), ("Air", 10.0),
)

SKY_MPC = SKY_DIR + "/MPC_Sky"
SKY_PARAMS = (
    ("Cover", 0.3),     # the cloud cover drawn, 0 clear .. 1 overcast (the real cover, remapped for the view from the saddle)
    ("Density", 0.8),   # how dense the cloud is: x 0.1 per metre of extinction (0.6 a fair day, 1 a deck, 1.6 rain cloud)
    ("Albedo", 1.0),    # the cloud's own colour: 1 white, 0.7 the grey of rain cloud
    ("Shape", 0.3),     # 0 heaped (cumulus) .. 1 a flat deck (stratus)
    ("DriftX", 0.0),    # how far the wind at cloud height has carried the clouds, metres along x (east)
    ("DriftY", 0.0),    # and along y (south)
    # Stage 3: the kinds of cloud. The figures above are the low layer's; the volume also holds a middle
    # layer, each in its own band (0 .. 1 of the volume's height), and a high sheet over the sky.
    ("LowBottom", 0.0), ("LowTop", 1.0), ("CellBase", 0.0), ("CellPerA", 0.0), ("CellMax", 0.0),
    ("LowLumps", 0.5),  # 0 big shapes .. 1 small ones
    ("LowRagged", 0.4), # how much the fine noise eats the edges
    ("LowBaseDark", 0.2),   # how much darker the base is than the top
    ("MidCover", 0.0), ("MidBottom", 0.8), ("MidTop", 1.0), ("MidDensity", 0.6), ("MidShape", 0.6),
    ("MidLumps", 1.0), ("MidRagged", 0.6), ("MidAlbedo", 1.0), ("MidBaseDark", 0.1),
    ("MidDriftX", 0.0), ("MidDriftY", 0.0),
    ("HighCover", 0.1),     # the high sheet: how much of the sky it covers
    ("HighSheet", 0.0),     # 0 wisps (cirrus) .. 1 a veil (cirrostratus)
    ("HighOpacity", 0.75),  # how solid it is at full cover
    ("HighDriftX", 0.0), ("HighDriftY", 0.0),
    ("Halo", 0.0),          # the 22 degree halo round the sun in a veil
    # Stage 4: the weather map (a texture ADISky paints from the real weather round about: R low
    # cover, G middle, B rain), centred on MapX/MapY (metres along x and y), MapSize metres across;
    # MapOn 0 off .. 1 (live weather); the cloud draws the map's difference from the covers at its centre.
    ("MapX", 0.0), ("MapY", 0.0), ("MapSize", 90000.0), ("MapOn", 0.0), ("MapHereLow", 0.0), ("MapHereMid", 0.0),
    ("Rainbow", 0.0),       # how bright the rainbow is drawn, 0 none
    ("ShaftLight", 0.012),  # how much of the sun's light a rain shaft gives back (its grey)
    # Stage 5, the night: the stars' clock (local sidereal time, degrees) and the latitude; how much of
    # the stars and the Milky Way shows (nits for Sirius, and at the Milky Way's brightest); the moon
    # and the sun as unit vectors east / north / up; the moon disc's brightness (nits) and earthshine
    # (of it); the towns' glow round the horizon (nits).
    ("Lst", 0.0), ("Lat", 54.3), ("Stars", 0.0), ("MilkyWay", 0.0),
    ("MoonE", 0.0), ("MoonN", 0.0), ("MoonU", -1.0), ("SunE", 0.0), ("SunN", 0.0), ("SunU", 1.0),
    ("MoonDisc", 0.0), ("EarthShine", 0.004), ("SkyGlow", 0.0),
    # Stage 7, storms: the storm cloud's anvil (0 .. 1); a lightning flash's glow in the cloud (nits), where
    # (metres from the camera along x and y) and how wide (metres).
    ("StarLowM", 1000.0), ("StarMidM", 3500.0), ("CloudFillR", 0.0), ("CloudFillG", 0.0), ("CloudFillB", 0.0), ("Anvil", 0.0), ("Flash", 0.0), ("FlashX", 0.0), ("FlashY", 0.0), ("FlashR", 5000.0),
    # Rare skies: sun dogs, contrails, the fogbow and the glory (0 .. 1 each); the aurora (nits), the height
    # of its top (degrees) and its bearing (degrees from north); noctilucent cloud (nits); the meteor in
    # the sky now: where it starts (degrees up, bearing), its way (degrees from straight down), how long
    # (degrees), how far along (0 .. 1) and how bright (nits, 0 none).
    ("SunDogs", 0.0), ("Contrails", 0.0), ("Fogbow", 0.0), ("Glory", 0.0),
    ("Aurora", 0.0), ("AuroraTop", 20.0), ("AuroraBearing", 345.0), ("Nlc", 0.0),
    ("MeteorEl", 45.0), ("MeteorAz", 0.0), ("MeteorDir", 0.0), ("MeteorLen", 10.0), ("MeteorAlong", 0.0), ("Meteor", 0.0),
    # How the cloud scatters the sun (build 147's grey cumulus): the forward and back lobes and their blend,
    # and the light bounced about inside the cloud: its share, how much the cloud shades it, how forward.
    ("CloudPhaseG", 0.6), ("CloudPhaseG2", -0.3), ("CloudPhaseBlend", 0.3),
    ("CloudMsContribution", 0.6), ("CloudMsOcclusion", 0.35), ("CloudMsEccentricity", 0.6),
    # The rebuilt clouds (M_DICloud, Nov 16): each layer's form size and edge-detail size (metres; the
    # form's by its lumps), the weather's patches' size, how patchy, how much the detail eats the edges
    # (and more for ragged kinds), how crisp the skins, how much of the billows, the extinction per metre at
    # density 1, and each layer's density.
    ("V2LowShapeM", 8000.0), ("V2LowDetailM", 600.0), ("V2MidShapeM", 5000.0), ("V2MidDetailM", 400.0),
    ("V2BroadM", 40000.0), ("V2Patchy", 0.35), ("V2Erode", 0.5), ("V2ErodeRagged", 0.3), ("V2EdgeSharp", 3.0),
    ("V2Billow", 0.3), ("V2Extinction", 0.1), ("V2DeckThin", 0.5), ("V2ClosedFrom", 0.85), ("V2ClosedFull", 0.92), ("V2DetailFadeKm", 10.0), ("V2LowDeepErode", 1.0), ("V2MidDeepErode", 1.0), ("V2LowDensity", 0.8), ("V2MidDensity", 0.6),
)


def sky_look(name, default):
    """A figure from Data/Sky/sky_looks.json (any group), for what has to be built into a material."""
    f = os.path.join(sky_data_dir(), "sky_looks.json")
    try:
        def find(o):
            if isinstance(o, dict):
                if name in o and isinstance(o[name], (int, float)):
                    return o[name]
                for v in o.values():
                    r = find(v)
                    if r is not None:
                        return r
            return None
        r = find(json.load(open(f)))
        return default if r is None else r
    except Exception as e:
        unreal.log_warning("[DeadIron] weather: couldn't read %s from %s: %s" % (name, f, e))
        return default
_sky_mpc = None


def sky_mpc():
    """The sky's material parameter collection, as MPC_Weather (parameters kept with their ids)."""
    global _sky_mpc
    if _sky_mpc is None:
        try:
            _sky_mpc = make_mpc(SKY_MPC, SKY_PARAMS)
            log("MPC_Sky made (%d scalars)" % len(SKY_PARAMS))
        except Exception as e:  # noqa: BLE001
            unreal.log_warning("[DeadIron] weather: no MPC_Sky: %s" % e)
            _sky_mpc = False
    return _sky_mpc or None


def sky_param(g, name):
    """One of the sky's scalars in a material (its default when the collection couldn't be made)."""
    mpc = sky_mpc()
    if mpc is None:
        return g.const(dict(SKY_PARAMS)[name])
    return g.node(unreal.MaterialExpressionCollectionParameter, collection=mpc, parameter_name=name)




def make_mpc(path, wanted):
    """A material parameter collection with these scalars (name, default). Left exactly as it is when it
    already has them all with those defaults: nothing written, nothing saved. Materials find a collection's
    parameter by its id, and writing the parameter list back from Python lost the ids that other builders'
    materials were made against (0.9.0: M_EstateWater, M_GroundPatch and M_FloorPaint "CollectionParameter
    has invalid parameter None" at the cook, MPC_Weather being rewritten every run). Missing ones are
    appended and defaults set on the parameters themselves; any another builder added are kept."""
    mpc = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if mpc is None:
        folder, name = path.rsplit("/", 1)
        mpc = asset_tools.create_asset(name, folder, unreal.MaterialParameterCollection,
                                       unreal.MaterialParameterCollectionFactoryNew())
    params = list(mpc.get_editor_property("scalar_parameters") or [])
    have = {str(p.get_editor_property("parameter_name")): i for i, p in enumerate(params)}
    changed = []
    for name, default in wanted:
        i = have.get(name)
        if i is None:
            p = unreal.CollectionScalarParameter()
            p.set_editor_property("parameter_name", name)
            p.set_editor_property("default_value", default)
            params.append(p)
            changed.append(name + " (new)")
        elif abs(float(params[i].get_editor_property("default_value")) - float(default)) > 1e-6:
            params[i].set_editor_property("default_value", default)
            changed.append(name)
    if changed:
        mpc.set_editor_property("scalar_parameters", params)
        unreal.EditorAssetLibrary.save_loaded_asset(mpc)
        log("%s: changed %s" % (path.rsplit("/", 1)[1], ", ".join(changed)))
    else:
        log("%s: unchanged (%d scalars), not written" % (path.rsplit("/", 1)[1], len(params)))
    return mpc


_weather_mpc = None


def weather_mpc():
    global _weather_mpc
    if _weather_mpc is None:
        try:
            _weather_mpc = make_mpc(WEATHER_MPC, WEATHER_PARAMS)
            log("MPC_Weather made (%d scalars)" % len(WEATHER_PARAMS))
        except Exception as e:  # noqa: BLE001
            unreal.log_warning("[DeadIron] weather: no MPC_Weather: %s" % e)
            _weather_mpc = False
    return _weather_mpc or None


# --- The sky's materials (torque-shed-ue's, renamed) ---------------------------------------------------

CLOUD_FLASH_HLSL = r"""
float2 d = P - float2(FlashX, FlashY);
float fall = exp(-dot(d, d) / max(FlashR * FlashR, 1.0));
// [L4+ one picture, 19 Dec] + the diffuse fill (ADISky from the light budget, cd/m2): the light bounced round
// inside the cloud from every side, which the engine's few octaves leave out; emitted per unit extinction, so
// deep in a deck the radiance tends to the budget's base luminance and thin wisps add almost nothing.
// (the engine adds a volume's emissive once in each multiple-scattering octave: Si-Beast round 15 drew the
// base 4.24x the fill with 2 octaves, 3 passes; so the fill is shared out over the passes, built in)
float3 fill = max(float3(FillR, FillG, FillB), 0.0) * max(Ext, 0.0) / FillPasses;
return Flash * fall * saturate(Ext * 40.0) * float3(0.82, 0.86, 1.0) + fill;
"""

CLOUD_ALBEDO_HLSL = r"""
float hl = (NormAlt - LowBottom) / max(LowTop - LowBottom, 0.001);
float hm = (NormAlt - MidBottom) / max(MidTop - MidBottom, 0.001);
bool inMid = hm >= 0.0 && MidCover > 0.001 && (hl > 1.0 || Cover <= 0.001);
float h = saturate(inMid ? hm : hl);
float a = inMid ? MidAlbedo : Albedo;
float dark = inMid ? MidBaseDark : LowBaseDark;
// [L4] a shower far off is a raining cloud too: greyer and darker underneath where the weather map rains,
// beside how the camera's own sky already is (Albedo and LowBaseDark are the camera's)
float2 edge = min(MapUV, 1.0 - MapUV);
float inMap = saturate(MapOn) * saturate(min(edge.x, edge.y) / 0.08);
float rainThere = WeatherMap.SampleLevel(WeatherMapSampler, saturate(MapUV), 0).b;
float rainHere = WeatherMap.SampleLevel(WeatherMapSampler, saturate(float2(MapX, MapY) / max(MapSize, 1.0) + 0.5), 0).b;
float wetter = inMid ? 0.0 : inMap * saturate((rainThere - rainHere) * 4.0);
a *= 1.0 - 0.35 * wetter;
dark = max(dark, 0.75 * wetter);
return a * (1.0 - saturate(dark) * (1.0 - h));
"""


def cloud_advanced_output(g):
    """The cloud material's advanced volume output: how it scatters the sun (see the comment inside)."""
    # How the cloud scatters the sun (build 147: fair weather cumulus came out grey and blotchy, lit by
    # single scattering only). The advanced output: two lobes (the silver lining towards the sun) and the
    # light bounced about inside, its figures from MPC_Sky (sky_looks.json, no rebuild); the number of
    # bounces (cloud_ms_octaves, 0 .. 2) and the ground's light on the base are built in.
    adv_cls = getattr(unreal, "MaterialExpressionVolumetricAdvancedMaterialOutput", None)
    if adv_cls is None:
        unreal.log_warning("[DeadIron] weather: cloud material: no advanced volume output in this engine (single scattering only)")
    else:
        adv = g.node(adv_cls, -300)
        octaves = int(max(0, min(2, round(sky_look("cloud_ms_octaves", 2)))))
        # (the ground's light on the base: off by default, build 148's flickering sky)
        for k, v in (("multi_scattering_approximation_octave_count", octaves), ("ground_contribution", bool(sky_look("cloud_ground_light", 0))),
                     ("clamp_multi_scattering_contribution", True)):
            if not try_set(adv, k, v):
                unreal.log_warning("[DeadIron] weather: cloud material: advanced output has no %s" % k)
        pins = (("CloudPhaseG", "const_phase_g", ("PhaseG", "Phase G")),
                ("CloudPhaseG2", "const_phase_g2", ("PhaseG2", "Phase G2")),
                ("CloudPhaseBlend", "const_phase_blend", ("PhaseBlend", "Phase Blend")),
                ("CloudMsContribution", "const_multi_scattering_contribution", ("MultiScatteringContribution", "Multi-Scattering Contribution", "Multi Scattering Contribution")),
                ("CloudMsOcclusion", "const_multi_scattering_occlusion", ("MultiScatteringOcclusion", "Multi-Scattering Occlusion", "Multi Scattering Occlusion")),
                ("CloudMsEccentricity", "const_multi_scattering_eccentricity", ("MultiScatteringEccentricity", "Multi-Scattering Eccentricity", "Multi Scattering Eccentricity")))
        wired = 0
        for name, const, names in pins:
            json_name = {"CloudPhaseG": "cloud_phase_g", "CloudPhaseG2": "cloud_phase_g2", "CloudPhaseBlend": "cloud_phase_blend",
                         "CloudMsContribution": "cloud_ms_contribution", "CloudMsOcclusion": "cloud_ms_occlusion",
                         "CloudMsEccentricity": "cloud_ms_eccentricity"}[name]
            try_set(adv, const, float(sky_look(json_name, dict(SKY_PARAMS)[name])))   # (the figure built in, if no pin takes the parameter)
            p = sky_param(g, name)
            if any(mel.connect_material_expressions(p, "", adv, pin) for pin in names):
                wired += 1
        log("cloud material: multiple scattering %d octaves, %d of 6 figures from MPC_Sky (the rest built in from sky_looks.json)" % (octaves, wired))




# ---- The clouds rebuilt (option A, beenster Nov 16 2026: "splattery, undefined, shimmers") --------------
# The way Horizon Zero Dawn and Frostbite build clouds: the forms from a 128-cube shape noise (Perlin-Worley
# carved by Worley, evened out so a cover of c leaves c of the sky covered), the same forms a third the size
# for billows, a height profile per kind (heaped: a flat base and rounded tops narrowing up; a sheet), the
# weather's cover cutting the shapes, a 32-cube Worley detail eroding only the edges (wispy at the base,
# billowy at the top), crisp skins, and a real cloud's extinction (about 0.08 per metre, where the old cloud
# had up to 1.28 and sparkled). Tools/cloud_preview.py runs the same function in the cloud for pictures.
# The only cloud since beenster Nov 17 ("remove the old clouds to save on confusion"): M_RideCloud and its
# code are gone; both levels' clouds wear this.
CLOUD_V2_DIR = SKY_DIR

CLOUD_V2_HLSL = r"""
struct TorqueVol
{
    float4 S(Texture2D T, SamplerState Smp, float3 w, float n, float cols, float rows)
    {
        w = frac(w);
        float z = w.z * n - 0.5;
        float z0 = floor(z);
        float zf = z - z0;
        float s0 = fmod(z0 + n, n);
        float s1 = fmod(z0 + 1.0, n);
        float2 inTile = (1.0 + w.xy * n) / (n + 2.0);
        float2 sheet = float2(cols, rows);
        float2 t0 = float2(fmod(s0, cols), floor(s0 / cols));
        float2 t1 = float2(fmod(s1, cols), floor(s1 / cols));
        return lerp(T.SampleLevel(Smp, (t0 + inTile) / sheet, 0), T.SampleLevel(Smp, (t1 + inTile) / sheet, 0), zf);
    }
};
TorqueVol V;
float3 shapes3[2] = { LS, MS };
float3 billows3[2] = { LB, MB };
float3 details3[2] = { LD, MD };
float bottoms[2] = { LowBottom, MidBottom };
float4 mp = WeatherMap.SampleLevel(WeatherMapSampler, saturate(MapUV), 0);
float2 edge = min(MapUV, 1.0 - MapUV);
float inMap = saturate(MapOn) * saturate(min(edge.x, edge.y) / 0.08);
// (the map's own value over the camera, read from the same texture: the cover here is the camera's, and the
// map only adds how other places differ from here. The CPU's MapHereLow/Mid stood in for this until 18 Dec,
// and whatever the GPU's copy held differently from it opened holes over a closed sheet.)
float2 hereUV = saturate(float2(MapX, MapY) / max(MapSize, 1.0) + 0.5);
float4 mh = WeatherMap.SampleLevel(WeatherMapSampler, hereUV, 0);
float covers[2] = { saturate(Cover + inMap * (mp.r - mh.r)), saturate(MidCover + inMap * (mp.g - mh.g)) };
// [L4] a shower is a tower wherever it is: where the map's low cloud is closed and unstable (mp.a = CAPE /
// 2000) the low layer heaps up to the shower's own top (CellBase + CAPE share x CellPerA, ADISky)
float lift = inMap * saturate(mp.a * 8.0) * smoothstep(0.8, 0.95, covers[0]);
float towerTop = min(CellBase + mp.a * CellPerA, CellMax);
float tops[2] = { max(LowTop, lerp(LowTop, towerTop, lift)), MidTop };
float kinds[2] = { lerp(Shape, 0.0, lift), MidShape };
float raggeds[2] = { LowRagged, MidRagged };
float densities[2] = { LowDensity, MidDens };
float broad = V.S(ShapeTex, ShapeTexSampler, float3(BR.xy, 0.0), 128.0, 16.0, 8.0).r;
float best = 0.0;
[unroll] for (int ly = 0; ly < 2; ly++)
{
    float h = (NormAlt - bottoms[ly]) / max(tops[ly] - bottoms[ly], 0.001);
    float cv = covers[ly];
    [branch] if (h >= 0.0 && h <= 1.0 && cv > 0.001)
    {
        // the weather's own patches: a little more and less cover across tens of km
        float cvl = saturate(cv + (broad - 0.5) * Patchy * 2.0 * min(cv, 1.0 - cv));
        // the height profile: heaped (a flat base, rounded tops narrowing up) .. a flat sheet
        float heaped = saturate(h / 0.03) * (1.0 - 0.9 * smoothstep(0.15, 1.0, h));
        float deck = saturate(h / 0.12) * saturate((1.0 - h) / 0.3);
        float profile = lerp(heaped, deck, saturate(kinds[ly]));
        // (a thunderstorm's anvil: the low layer's top spreading out flat)
        float anv = ly == 0 ? saturate(Anvil) * smoothstep(0.80, 0.87, h) * (1.0 - smoothstep(0.95, 1.0, h)) : 0.0;
        profile = max(profile, anv * 1.2);
        cvl = max(cvl, anv * 0.8);
        float base = V.S(ShapeTex, ShapeTexSampler, shapes3[ly], 128.0, 16.0, 8.0).r;
        float bil = V.S(ShapeTex, ShapeTexSampler, billows3[ly] + float3(0.37, 0.71, 0.0), 128.0, 16.0, 8.0).r;
        base = lerp(base, bil, saturate(Billow));
        // (a shower's tower above the sky's own layer: heaped cloud carved by the noise, not a closed
        // column, so it stands up as cauliflower towers over the deck; Si-Beast 18 Dec saw only a ceiling)
        float above = ly == 0 ? smoothstep(LowTop, LowTop + 0.04, NormAlt) * lift : 0.0;
        // (round 7 pictures: 0.6 with the heaped profile carved the towers away entirely; a tower keeps
        // most of its cover and narrows only in its upper part, cauliflower at the edges)
        profile = lerp(profile, saturate(h / 0.03) * (1.0 - 0.6 * smoothstep(0.3, 1.0, h)), above);
        cvl *= lerp(1.0, 0.85, above);
        float bc = saturate((base * profile - (1.0 - cvl)) / max(cvl, 0.001));
        // (a closed sky: cloud everywhere in the sheet, lumpy, no holes)
        float closedK = smoothstep(ClosedFrom, max(ClosedFull, ClosedFrom + 0.01), cvl) * (1.0 - above);
        bc = max(bc, profile * (0.45 + 0.55 * base) * closedK);
        [branch] if (bc > 0.0)
        {
            float3 d = V.S(DetailTex, DetailTexSampler, details3[ly], 32.0, 8.0, 4.0).rgb;
            float df = d.r * 0.625 + d.g * 0.25 + d.b * 0.125;
            float md = lerp(df, 1.0 - df, saturate(h * 4.0));
            // (the fine detail fades out with distance: far off it is finer than a pixel and only
            // sparkles from frame to frame, build 155 "a constant shimmering")
            float er = md * (Erode + ErodeRagged * saturate(raggeds[ly])) * (ly == 0 ? LowDeepErode : MidDeepErode) * (1.0 - 0.5 * saturate(DistKm / max(DetailFadeKm, 0.1)));
            bc = saturate((bc - er) / max(1.0 - er, 0.001));
            // (the edge detail never eats through a closed sheet: Si-Beast 18 Dec saw holes in rain cloud)
            bc = max(bc, profile * 0.3 * closedK);
        }
        // (soft skins far off, and on a deep layer: it is marched in long steps, and crisp skins between
        // them only sparkle)
        float sharp = lerp(1.0, EdgeSharp, ly == 0 ? LowDeepErode : MidDeepErode);
        bc = saturate(bc * lerp(sharp, 1.0, saturate(DistKm / max(DetailFadeKm, 0.1))));
        // (a deck is thinner stuff than a heaped cloud: lighter underneath, as real stratocumulus)
        best = max(best, bc * densities[ly] * lerp(1.0, DeckThin, saturate(kinds[ly])));
    }
}
return best * Extinction;
"""


def cloud_v2_texture(file_name, asset_name):
    """One of the rebuilt clouds' noise sheets (Tools/make_cloud_volumes.py): linear, no mips, uncompressed
    (the material picks the slices itself; they must not bleed)."""
    f = os.path.join(sky_data_dir(), file_name)
    if not os.path.exists(f):
        unreal.log_warning("[DeadIron] weather: no %s: run Tools/make_cloud_volumes.py" % f)
        return None
    t = unreal.AssetImportTask()
    for k, v in (("filename", f), ("destination_path", CLOUD_V2_DIR), ("destination_name", asset_name),
                 ("automated", True), ("replace_existing", True), ("save", False)):
        t.set_editor_property(k, v)
    asset_tools.import_asset_tasks([t])
    tex = unreal.load_asset(CLOUD_V2_DIR + "/" + asset_name)
    if tex:
        tex.set_editor_property("srgb", False)
        try_set(tex, "mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        try_set(tex, "compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
        try_set(tex, "lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS_NOT_FILTERED)
        try_set(tex, "never_stream", True)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def cloud_material_v2():
    """M_DICloud in /Game/Sky (always cooked): the clouds (the old M_RideCloud removed Nov 17), worn by
    both levels' cloud. None when any part didn't go together."""
    shape_tex = cloud_v2_texture("cloud_shape.png", "T_CloudShape")
    detail_tex = cloud_v2_texture("cloud_detail.png", "T_CloudDetail")
    if shape_tex is None or detail_tex is None or sky_mpc() is None:
        return None
    g = Graph(new_material("M_DICloud", CLOUD_V2_DIR))
    bad = []
    def link(a, b, pin="", out=""):
        if not (mel.connect_material_expressions(a, out, b, pin)):
            bad.append("%s.%s -> %s" % (a.get_name(), out, pin))
    # (blend first: a Volume domain on an opaque material compiles once with "Volume materials must use an
    # Additive blend mode", a harmless in-between error the 155 log showed)
    if not try_set(g.m, "blend_mode", unreal.BlendMode.BLEND_ADDITIVE):
        bad.append("blend")
    if not try_set(g.m, "material_domain", unreal.MaterialDomain.MD_VOLUME):
        bad.append("domain")
    try:
        mel.set_material_usage(g.m, unreal.MaterialUsage.MATUSAGE_VOLUMETRIC_CLOUD)
    except Exception as e:
        bad.append("usage VolumetricCloud (%s)" % e)
    try_set(g.m, "used_with_volumetric_cloud", True)
    floats = ("NormAlt", "Cover", "Shape", "LowBottom", "LowTop", "LowRagged", "LowDensity",
              "MidCover", "MidBottom", "MidTop", "MidShape", "MidRagged", "MidDens",
              "MapOn", "MapHereLow", "MapHereMid", "MapX", "MapY", "MapSize", "Anvil", "CellBase", "CellPerA", "CellMax",
              "Patchy", "Erode", "ErodeRagged", "EdgeSharp", "Billow", "Extinction", "DeckThin", "ClosedFrom", "ClosedFull", "DetailFadeKm", "LowDeepErode", "MidDeepErode")
    # (MPC_Sky's names for the inputs that aren't the same)
    mpc_name = {"LowDensity": "V2LowDensity", "MidDens": "V2MidDensity", "Patchy": "V2Patchy", "Erode": "V2Erode",
                "ErodeRagged": "V2ErodeRagged", "EdgeSharp": "V2EdgeSharp", "Billow": "V2Billow", "Extinction": "V2Extinction",
                "DeckThin": "V2DeckThin", "ClosedFrom": "V2ClosedFrom", "ClosedFull": "V2ClosedFull",
                "DetailFadeKm": "V2DetailFadeKm", "LowDeepErode": "V2LowDeepErode", "MidDeepErode": "V2MidDeepErode"}
    names = ("LS", "LB", "LD", "MS", "MB", "MD", "BR") + floats + ("DistKm", "ShapeTex", "DetailTex", "MapUV", "WeatherMap")
    c = _custom(g, CLOUD_V2_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT1, names)
    alb = _custom(g, CLOUD_ALBEDO_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                  ("NormAlt", "Cover", "Albedo", "LowBottom", "LowTop", "LowBaseDark", "MidCover", "MidBottom", "MidTop",
                   "MidAlbedo", "MidBaseDark", "MapOn", "MapX", "MapY", "MapSize", "MapUV", "WeatherMap"))
    # The point, metres, carried back along each layer's drift, over each size (MPC_Sky, set by ADISky
    # from sky_looks.json and the layer's lumps), frac'd here so the code sees small floats only.
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    q = g.node(unreal.MaterialExpressionDivide, -900, const_b=100.0)
    link(wp, q, "A")
    for dx, dy, pins in (("DriftX", "DriftY", (("LS", "V2LowShapeM", 1.0), ("LB", "V2LowShapeM", 0.31), ("LD", "V2LowDetailM", 1.0),
                                                ("BR", "V2BroadM", 1.0))),
                         ("MidDriftX", "MidDriftY", (("MS", "V2MidShapeM", 1.0), ("MB", "V2MidShapeM", 0.31), ("MD", "V2MidDetailM", 1.0)))):
        drift = g.node(unreal.MaterialExpressionAppendVector, -900)
        link(sky_param(g, dx), drift, "A")
        link(sky_param(g, dy), drift, "B")
        drift3 = g.node(unreal.MaterialExpressionAppendVector, -800)
        link(drift, drift3, "A")
        link(g.const(0.0), drift3, "B")
        qd = g.node(unreal.MaterialExpressionSubtract, -700)
        link(q, qd, "A")
        link(drift3, qd, "B")
        for pin, param, times in pins:
            size = sky_param(g, param)
            if times != 1.0:
                sz = g.node(unreal.MaterialExpressionMultiply, -680, const_b=times)
                link(size, sz, "A")
                size = sz
            d = g.node(unreal.MaterialExpressionDivide, -650)
            link(qd, d, "A")
            link(size, d, "B")
            f = g.node(unreal.MaterialExpressionFrac, -600)
            link(d, f, "")
            link(f, c, pin)
    # The weather map's place (camera-relative, + MapX/MapY, over MapSize, + 0.5).
    cwp = g.node(unreal.MaterialExpressionWorldPosition, -1000)
    rel_ok = False
    wpo = getattr(unreal, "WorldPositionIncludedOffsets", None)
    if wpo is not None:
        for nm in ("WPT_CAMERA_RELATIVE", "WPT_CAMERA_RELATIVE_WORLD_POSITION"):
            if hasattr(wpo, nm) and try_set(cwp, "world_position_shader_offset", getattr(wpo, nm)):
                rel_ok = True
                break
    cq = g.node(unreal.MaterialExpressionDivide, -950, const_b=100.0)
    link(cwp, cq, "A")
    src = cq
    if not rel_ok:
        cam = g.node(unreal.MaterialExpressionCameraPositionWS, -1000)
        camq = g.node(unreal.MaterialExpressionDivide, -950, const_b=100.0)
        link(cam, camq, "A")
        src = g.node(unreal.MaterialExpressionSubtract, -900)
        link(q, src, "A")
        link(camq, src, "B")
    mq = g.node(unreal.MaterialExpressionComponentMask, -850, r=True, g=True, b=False, a=False)
    link(src, mq, "")
    mc = g.node(unreal.MaterialExpressionAppendVector, -900)
    link(sky_param(g, "MapX"), mc, "A")
    link(sky_param(g, "MapY"), mc, "B")
    ms = g.node(unreal.MaterialExpressionAdd, -800)
    link(mq, ms, "A")
    link(mc, ms, "B")
    md = g.node(unreal.MaterialExpressionDivide, -750)
    link(ms, md, "A")
    link(sky_param(g, "MapSize"), md, "B")
    mu = g.node(unreal.MaterialExpressionAdd, -700, const_b=0.5)
    link(md, mu, "A")
    if not rel_ok:
        mf = g.node(unreal.MaterialExpressionFrac, -650)
        link(mu, mf, "")
        mu = mf
    link(mu, c, "MapUV")
    link(mu, alb, "MapUV")
    # (how far the point is from the camera, km: a small float, for the detail's fade)
    dist = g.node(unreal.MaterialExpressionDistance, -800)
    link(src, dist, "A")
    link(g.const((0.0, 0.0, 0.0)), dist, "B")
    dkm = g.node(unreal.MaterialExpressionDivide, -750, const_b=1000.0)
    link(dist, dkm, "A")
    link(dkm, c, "DistKm")
    flash = _custom(g, CLOUD_FLASH_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, ("P", "FlashX", "FlashY", "FlashR", "Flash", "Ext", "FillR", "FillG", "FillB", "FillPasses"))
    link(mq, flash, "P")
    for n in ("FlashX", "FlashY", "FlashR", "Flash"):
        link(sky_param(g, n), flash, n)
    for n, mpc_n in (("FillR", "CloudFillR"), ("FillG", "CloudFillG"), ("FillB", "CloudFillB")):
        link(sky_param(g, mpc_n), flash, n)
    link(g.const(float(1 + int(max(0, min(2, round(sky_look("cloud_ms_octaves", 2))))))), flash, "FillPasses")
    link(c, flash, "Ext")
    # (the weather map's slot: ADISky's instance puts its painted map in it)
    wmap = g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="WeatherMap", texture=detail_tex)
    link(wmap, c, "WeatherMap")
    link(wmap, alb, "WeatherMap")
    link(g.node(unreal.MaterialExpressionTextureObject, texture=shape_tex), c, "ShapeTex")
    link(g.node(unreal.MaterialExpressionTextureObject, texture=detail_tex), c, "DetailTex")
    attr = g.node(unreal.MaterialExpressionCloudSampleAttribute)
    link(attr, c, "NormAlt", "NormAltitudeInLayer")
    link(attr, alb, "NormAlt", "NormAltitudeInLayer")
    for n in floats[1:]:
        link(sky_param(g, mpc_name.get(n, n)), c, n)
    for n in ("Cover", "Albedo", "LowBottom", "LowTop", "LowBaseDark", "MidCover", "MidBottom", "MidTop", "MidAlbedo", "MidBaseDark", "MapOn", "MapX", "MapY", "MapSize"):
        link(sky_param(g, n), alb, n)
    for src_node, prop in ((alb, unreal.MaterialProperty.MP_BASE_COLOR),
                           (c, unreal.MaterialProperty.MP_SUBSURFACE_COLOR),
                           (flash, unreal.MaterialProperty.MP_EMISSIVE_COLOR)):
        if not mel.connect_material_property(src_node, "", prop):
            bad.append(str(prop))
    cloud_advanced_output(g)
    mel.recompile_material(g.m)
    unreal.EditorAssetLibrary.save_loaded_asset(g.m)
    try:
        st = mel.get_statistics(g.m)
        log("cloud material V2 stats: pixel %s, samplers %s" % (st.get_editor_property("num_pixel_shader_instructions"),
                                                                 st.get_editor_property("num_samplers")))
    except Exception as e:
        log("cloud material V2 stats: unavailable (%s)" % e)
    if g.m.get_editor_property("material_domain") != unreal.MaterialDomain.MD_VOLUME:
        bad.append("domain")
    if bad:
        unreal.log_warning("[DeadIron] weather: cloud material M_DICloud NOT made right: %s" % "; ".join(bad))
        return None
    log("cloud material M_DICloud made (Volume, all links made)")
    return g.m


def high_cloud_texture():
    """Data/Sky/high_cloud.png (Tools/make_high_cloud.py): the high cloud's four tiling sheets (wisps,
    veil, ripples, detail), linear, with mips (it is seen from far off)."""
    f = os.path.join(sky_data_dir(), "high_cloud.png")
    if not os.path.exists(f):
        unreal.log_warning("[DeadIron] weather: no %s: run Tools/make_high_cloud.py" % f)
        return None
    t = unreal.AssetImportTask()
    for k, v in (("filename", f), ("destination_path", SKY_DIR), ("destination_name", "T_HighCloud"),
                 ("automated", True), ("replace_existing", True), ("save", False)):
        t.set_editor_property(k, v)
    asset_tools.import_asset_tasks([t])
    tex = unreal.load_asset(SKY_DIR + "/T_HighCloud")
    if tex:
        tex.set_editor_property("srgb", False)
        try_set(tex, "compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        try_set(tex, "never_stream", True)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


# The high sheet's look (stage 3): how much of each sheet shows, and its light. The light is the sun's at
# the sheet's height (the atmosphere's own figure, so it reddens at sunset and is the last cloud to lose
# the light), brightest looking towards the sun, with a faint ring 22 degrees from it in a veil.
HIGH_OPACITY_HLSL = r"""
float wisp = Big.r * (0.55 + 0.45 * Fine.a);
float veil = Big.g * (0.8 + 0.2 * Fine.a);
float p = lerp(wisp, veil, saturate(Sheet));
p = max(p, Fine.b * 0.6 * (1.0 - saturate(Sheet)) * saturate(Cover * 2.0 - 0.6));
float cv = saturate(Cover);
float o = saturate((p - (1.0 - cv) * 0.9) / 0.35) * Opacity;
// (stage 7) contrails that linger: long straight trails along a few flight paths, some spread wide
float trails = 0.0;
float2 dirs[3] = { float2(0.94, 0.34), float2(0.26, 0.97), float2(-0.77, 0.64) };
[unroll] for (int k = 0; k < 3; k++)
{
    float2 tg = dirs[k];
    float2 nm = float2(-tg.y, tg.x);
    float across = dot(P, nm) / 4000.0 + k * 0.37;
    float lane = floor(across);
    float hsh = frac(sin(lane * 12.9898 + k * 78.233) * 43758.5453);
    float hsh2 = frac(hsh * 91.17 + 0.31);
    float w = 0.012 + 0.05 * hsh2;
    float ln = exp(-pow((frac(across) - 0.5) / w, 2.0));
    float along = dot(P, tg) / 60000.0 + hsh * 7.0;
    float seg = smoothstep(0.0, 0.05, frac(along)) * (1.0 - smoothstep(0.55 + 0.3 * hsh2, 0.6 + 0.3 * hsh2, frac(along)));
    trails = max(trails, ln * seg * step(0.45, hsh) * lerp(0.9, 0.35, hsh2));
}
o = max(o, saturate(Contrails) * trails);
// (far off, the sheet fades into the haze as real cirrus does, over a long way: a cut at 110-150 km stood as a
// hard horizontal edge 3-4 degrees up with the bare sky's glow under it: Si-Beast round 11, 19 Dec)
o *= 1.0 - smoothstep(30000.0, 140000.0, Dist);
// (it is above the low and middle cloud: a closing deck hides it, rather than the dark sheet lying over the
// deck as streaks, 0.20.1)
o *= 1.0 - smoothstep(0.7, 0.97, max(LowCover, MidCover));
return o;
"""
HIGH_LIGHT_HLSL = r"""
float c = clamp(CosA, -1.0, 1.0);
float g = 0.6;
float hg = (1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * c, 1e-4), 1.5) / 12.566;
float iso = 0.0796;
float a = acos(c);
float ring = exp(-pow((a - 0.384) / 0.02, 2.0)) * Halo;
float3 lit = Illum * (iso * 0.7 + hg * 0.3 + ring * 0.3);
// (stage 7) sun dogs: a bright patch each side of a low sun, at its height, 22 degrees out (farther as it
// climbs), red on the side towards the sun
float3 v = normalize(V);
float3 l = normalize(Ld);
float ev = asin(clamp(v.z, -1.0, 1.0));
float es = asin(clamp(l.z, -1.0, 1.0));
float az = atan2(v.y, v.x) - atan2(l.y, l.x);
az = atan2(sin(az), cos(az));
float off = 0.384 / max(cos(es), 0.5);
float dx = (abs(az) - off) * cos(es);
float dy = ev - es;
float spread = exp(-dy * dy / (0.02 * 0.02));
float3 dog = float3(exp(-pow((dx + 0.004) / 0.008, 2.0)), exp(-pow(dx / 0.01, 2.0)), exp(-pow((dx - 0.006) / 0.014, 2.0)));
lit += Illum * SunDogs * 0.6 * dog * spread;
return lit + Illum * float3(0.35, 0.45, 0.6) * 0.015;
"""


def high_cloud_material():
    """M_DIHighCloud (skies plan stage 3): the cirrus sheet over the sky, a translucent sheet 9 km up
    that ADISky keeps over the camera. It reads MPC_Sky's High* figures. None if it didn't go together."""
    tex = high_cloud_texture()
    if tex is None or sky_mpc() is None:
        return None
    g = Graph(new_material("M_DIHighCloud"))
    bad = []
    def link(a, b, pin="", out=""):
        if not mel.connect_material_expressions(a, out, b, pin):
            bad.append("%s.%s -> %s" % (a.get_name(), out, pin))
    for k, v in (("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT),
                 ("two_sided", True)):
        if not try_set(g.m, k, v):
            bad.append(k)
    # (far behind the low clouds: the volumetric cloud is laid over it; fogged per pixel, not per corner)
    for k in ("apply_cloud_fogging", "compute_fog_per_pixel"):
        try_set(g.m, k, True)
    # The sheet's place on the sky, metres, carried along the high wind, in repeats of 20 km and 5 km.
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    q = g.node(unreal.MaterialExpressionDivide, -900, const_b=100.0)
    link(wp, q, "A")
    q2 = g.node(unreal.MaterialExpressionComponentMask, -850, r=True, g=True, b=False, a=False)
    link(q, q2, "")
    drift = g.node(unreal.MaterialExpressionAppendVector, -900)
    link(sky_param(g, "HighDriftX"), drift, "A")
    link(sky_param(g, "HighDriftY"), drift, "B")
    qd = g.node(unreal.MaterialExpressionSubtract, -700)
    link(q2, qd, "A")
    link(drift, qd, "B")
    samples = []
    for metres in (20000.0, 5000.0):
        d = g.node(unreal.MaterialExpressionDivide, -650, const_b=metres)
        link(qd, d, "A")
        # (no Frac: the texture wraps by itself. A Frac before the sample broke the mip choice at every
        # repeat, which drew thin straight lines across the sky: Si-Beast round 11, 19 Dec.)
        smp = g.node(unreal.MaterialExpressionTextureSample, -550, texture=tex,
                     sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        link(d, smp, "UVs")
        samples.append(smp)
    # How far from the camera across the ground (the sheet fades into the horizon's haze well before its edge).
    cam = g.node(unreal.MaterialExpressionCameraPositionWS)
    rel = g.node(unreal.MaterialExpressionSubtract, -700)
    link(wp, rel, "A")
    link(cam, rel, "B")
    rel2 = g.node(unreal.MaterialExpressionComponentMask, -650, r=True, g=True, b=False, a=False)
    link(rel, rel2, "")
    dist = g.node(unreal.MaterialExpressionLength, -600)
    link(rel2, dist, "")
    dist_m = g.node(unreal.MaterialExpressionDivide, -550, const_b=100.0)
    link(dist, dist_m, "A")
    op = g.node(unreal.MaterialExpressionCustom, -400)
    try_set(op, "code", HIGH_OPACITY_HLSL)
    try_set(op, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for n in ("Big", "Fine", "Cover", "Sheet", "Opacity", "Dist", "P", "Contrails", "LowCover", "MidCover"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    try_set(op, "inputs", ins)
    link(sky_param(g, "Cover"), op, "LowCover")
    link(sky_param(g, "MidCover"), op, "MidCover")
    link(samples[0], op, "Big", "RGBA")
    link(samples[1], op, "Fine", "RGBA")
    link(sky_param(g, "HighCover"), op, "Cover")
    link(sky_param(g, "HighSheet"), op, "Sheet")
    link(sky_param(g, "HighOpacity"), op, "Opacity")
    link(dist_m, op, "Dist")
    link(qd, op, "P")
    link(sky_param(g, "Contrails"), op, "Contrails")
    # Its light: the sun's at that height, through the atmosphere, if this engine has the node.
    lt = g.node(unreal.MaterialExpressionCustom, -400)
    try_set(lt, "code", HIGH_LIGHT_HLSL)
    try_set(lt, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for n in ("Illum", "CosA", "Halo", "V", "Ld", "SunDogs"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    try_set(lt, "inputs", ins)
    illum_cls = getattr(unreal, "MaterialExpressionSkyAtmosphereLightIlluminance", None)
    dir_cls = getattr(unreal, "MaterialExpressionSkyAtmosphereLightDirection", None)
    if illum_cls is not None and dir_cls is not None:
        link(g.node(illum_cls), lt, "Illum")
        view = g.node(unreal.MaterialExpressionCameraVectorWS)   # (from the point towards the camera)
        neg = g.node(unreal.MaterialExpressionMultiply, -650, const_b=-1.0)
        link(view, neg, "A")
        dot = g.node(unreal.MaterialExpressionDotProduct, -600)
        link(neg, dot, "A")
        link(g.node(dir_cls), dot, "B")
        link(dot, lt, "CosA")
        link(neg, lt, "V")
        link(g.node(dir_cls), lt, "Ld")
    else:
        unreal.log_warning("[DeadIron] weather: no sky atmosphere light nodes: the high cloud is lit flat")
        link(g.const((300.0, 290.0, 280.0)), lt, "Illum")
        link(g.const(0.0), lt, "CosA")
        link(g.const((0.0, 0.0, 1.0)), lt, "V")
        link(g.const((0.0, 0.0, 1.0)), lt, "Ld")
    link(sky_param(g, "Halo"), lt, "Halo")
    link(sky_param(g, "SunDogs"), lt, "SunDogs")
    for src, prop in ((lt, unreal.MaterialProperty.MP_EMISSIVE_COLOR), (op, unreal.MaterialProperty.MP_OPACITY)):
        if not mel.connect_material_property(src, "", prop):
            bad.append(str(prop))
    mel.recompile_material(g.m)
    unreal.EditorAssetLibrary.save_loaded_asset(g.m)
    if bad:
        unreal.log_warning("[DeadIron] weather: high cloud material M_DIHighCloud NOT used: %s" % "; ".join(bad))
        return None
    log("high cloud material M_DIHighCloud made")
    return g.m


# A rain shaft (stage 4): a grey curtain under a far shower, thickest in the middle, streaked, fading at
# its sides (seen edge on) and at the top (into the cloud base) and bottom (into the land).
RAIN_SHAFT_HLSL = r"""
float side = pow(saturate(abs(NdotV)), 1.5);
float h = saturate(LocalZ / 100.0 + 0.5);
float vert = saturate(h / 0.15) * saturate((1.0 - h) / 0.1);
float streak = lerp(0.55 + 0.45 * Streaks, 0.8 + 0.2 * Streaks, saturate(White));
return saturate(Strength) * side * vert * streak * (1.0 + 0.35 * saturate(White));
"""
RAINBOW_HLSL = r"""
float c = clamp(CosA, -1.0, 1.0);
float a = degrees(acos(c));
float3 p = float3(exp(-pow((a - 42.0) / 0.55, 2.0)), exp(-pow((a - 41.2) / 0.55, 2.0)), exp(-pow((a - 40.5) / 0.55, 2.0)));
float3 s2 = float3(exp(-pow((a - 50.6) / 0.8, 2.0)), exp(-pow((a - 51.5) / 0.8, 2.0)), exp(-pow((a - 52.4) / 0.8, 2.0))) * 0.35;
float inside = (1.0 - smoothstep(30.0, 41.0, a)) * smoothstep(20.0, 30.0, a) * 0.08;
float3 bow = saturate(Strength) * (p + s2 + inside);
// (stage 7) a fogbow: broad and white, a little inside the rainbow, faintly red outside, blue in
float3 fb = exp(-pow((a - 39.0) / 2.6, 2.0)) * float3(1.0, 0.98, 0.97) + exp(-pow((a - 41.8) / 1.0, 2.0)) * float3(0.25, 0.08, 0.02)
          + exp(-pow((a - 35.5) / 1.2, 2.0)) * float3(0.02, 0.05, 0.15);
// and a glory: small coloured rings round the point opposite the sun (round your shadow on fog below)
float3 gl = float3(exp(-pow((a - 2.6) / 0.45, 2.0)) + exp(-pow((a - 5.4) / 0.6, 2.0)) * 0.5,
                   exp(-pow((a - 2.2) / 0.45, 2.0)) + exp(-pow((a - 4.8) / 0.6, 2.0)) * 0.5,
                   exp(-pow((a - 1.6) / 0.4, 2.0)) + exp(-pow((a - 4.1) / 0.6, 2.0)) * 0.5) + exp(-a / 0.8) * 0.6;
return Illum * 0.05 * (bow + saturate(Fogbow) * 0.6 * fb + saturate(Glory) * 0.8 * gl);
"""


def _custom(g, code, out_type, names):
    c = g.node(unreal.MaterialExpressionCustom, -400)
    try_set(c, "code", code)
    try_set(c, "output_type", out_type)
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    try_set(c, "inputs", ins)
    return c


def cloud_noise_texture():
    """Data/Sky/cloud_noise.png (torque-shed-ue's Tools/make_cloud_noise.py): 3D noise as 64 slices in an
    8 x 8 sheet, linear, no mips (the rain shafts' streaks)."""
    f = os.path.join(sky_data_dir(), "cloud_noise.png")
    if not os.path.exists(f):
        unreal.log_warning("[DeadIron] weather: no %s" % f)
        return None
    t = unreal.AssetImportTask()
    for k, v in (("filename", f), ("destination_path", SKY_DIR), ("destination_name", "T_CloudNoise"),
                 ("automated", True), ("replace_existing", True), ("save", False)):
        t.set_editor_property(k, v)
    asset_tools.import_asset_tasks([t])
    tex = unreal.load_asset(SKY_DIR + "/T_CloudNoise")
    if tex:
        tex.set_editor_property("srgb", False)
        try_set(tex, "mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        try_set(tex, "compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
        try_set(tex, "lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS_NOT_FILTERED)
        try_set(tex, "never_stream", True)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def rain_shaft_material():
    """M_DIRainShaft (skies stage 4): the curtain of rain under a far shower, on a cylinder. Its
    Strength (a parameter: ADISky gives each shaft its own instance) fades it in and out."""
    nt = cloud_noise_texture()
    g = Graph(new_material("M_DIRainShaft"))
    bad = []
    def link(a, b, pin="", out=""):
        if not mel.connect_material_expressions(a, out, b, pin):
            bad.append("%s.%s -> %s" % (a.get_name(), out, pin))
    for k, v in (("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)):
        if not try_set(g.m, k, v):
            bad.append(k)
    try_set(g.m, "compute_fog_per_pixel", True)
    op = _custom(g, RAIN_SHAFT_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT1, ("NdotV", "LocalZ", "Streaks", "Strength", "White"))
    white = g.node(unreal.MaterialExpressionScalarParameter, parameter_name="White", default_value=0.0)
    link(white, op, "White")
    nrm = g.node(unreal.MaterialExpressionVertexNormalWS)
    view = g.node(unreal.MaterialExpressionCameraVectorWS)
    dot = g.node(unreal.MaterialExpressionDotProduct, -600)
    link(nrm, dot, "A")
    link(view, dot, "B")
    link(dot, op, "NdotV")
    lp = g.node(unreal.MaterialExpressionLocalPosition)
    lz = g.node(unreal.MaterialExpressionComponentMask, -650, r=False, g=False, b=True, a=False)
    link(lp, lz, "")
    link(lz, op, "LocalZ")
    # Streaks: the noise stretched down the shaft, falling (local x and z of the 1 m cylinder, frac'd).
    if nt is not None:
        lx = g.node(unreal.MaterialExpressionComponentMask, -650, r=True, g=False, b=False, a=False)
        link(lp, lx, "")
        ux = g.node(unreal.MaterialExpressionMultiply, -600, const_b=0.08)
        link(lx, ux, "A")
        tm = g.node(unreal.MaterialExpressionTime)
        fall = g.node(unreal.MaterialExpressionMultiply, -600, const_b=0.05)
        link(tm, fall, "A")
        vz = g.node(unreal.MaterialExpressionMultiply, -600, const_b=0.004)
        link(lz, vz, "A")
        vy = g.node(unreal.MaterialExpressionAdd, -550)
        link(vz, vy, "A")
        link(fall, vy, "B")
        uv = g.node(unreal.MaterialExpressionAppendVector, -500)
        link(ux, uv, "A")
        link(vy, uv, "B")
        # (no Frac: the noise wraps by itself; a Frac breaks the mip choice at each wrap, a seam and grain,
        # as it drew lines across the high sheet before 19 Dec)
        smp = g.node(unreal.MaterialExpressionTextureSample, -450, texture=nt)
        link(uv, smp, "UVs")
        link(smp, op, "Streaks", "R")
    else:
        link(g.const(0.5), op, "Streaks")
    link(g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Strength", default_value=0.0), op, "Strength")
    # Softly into the land (no hard line where it meets the ground).
    fade = g.node(unreal.MaterialExpressionDepthFade, -350)
    link(op, fade, "Opacity")
    try_set(fade, "fade_distance_default", 30000.0)
    # Its grey: [L4+ one picture, 19 Dec] the light under its own cloud, from the light budget (ADISky sets
    # "Light", lux per channel: the sun and sky above mixed white through the shower's depth). Before, the
    # clear-air sun's illuminance: a pink-white shaft glowing under a black storm at dusk.
    col = g.node(unreal.MaterialExpressionMultiply, -350)
    light = g.node(unreal.MaterialExpressionVectorParameter, -400, parameter_name="Light",
                   default_value=unreal.LinearColor(10000.0, 10000.0, 10000.0, 1.0))
    link(light, col, "A")
    # (stage 7: snow and hail are white curtains, giving back several times the light rain does)
    whiten = g.node(unreal.MaterialExpressionMultiply, -380, const_b=5.0)
    link(white, whiten, "A")
    whiten1 = g.node(unreal.MaterialExpressionAdd, -370, const_b=1.0)
    link(whiten, whiten1, "A")
    shaft_light = g.node(unreal.MaterialExpressionMultiply, -360)
    link(sky_param(g, "ShaftLight"), shaft_light, "A")
    link(whiten1, shaft_light, "B")
    link(shaft_light, col, "B")
    for src, prop in ((col, unreal.MaterialProperty.MP_EMISSIVE_COLOR), (fade, unreal.MaterialProperty.MP_OPACITY)):
        if not mel.connect_material_property(src, "", prop):
            bad.append(str(prop))
    mel.recompile_material(g.m)
    unreal.EditorAssetLibrary.save_loaded_asset(g.m)
    if bad:
        unreal.log_warning("[DeadIron] weather: rain shaft material M_DIRainShaft NOT used: %s" % "; ".join(bad))
        return None
    log("rain shaft material M_DIRainShaft made")
    return g.m


def rainbow_material():
    """M_DIRainbow (skies stage 4): the bow 42 degrees from the point opposite the sun (and the faint
    second one at 51, colours turned round), added over the view on a sphere round the camera; MPC_Sky's
    Rainbow says how bright (0 none)."""
    g = Graph(new_material("M_DIRainbow"))
    bad = []
    def link(a, b, pin="", out=""):
        if not mel.connect_material_expressions(a, out, b, pin):
            bad.append("%s.%s -> %s" % (a.get_name(), out, pin))
    for k, v in (("blend_mode", unreal.BlendMode.BLEND_ADDITIVE), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT),
                 ("two_sided", True)):
        if not try_set(g.m, k, v):
            bad.append(k)
    illum_cls = getattr(unreal, "MaterialExpressionSkyAtmosphereLightIlluminance", None)
    dir_cls = getattr(unreal, "MaterialExpressionSkyAtmosphereLightDirection", None)
    if illum_cls is None or dir_cls is None:
        unreal.log_warning("[DeadIron] weather: no sky atmosphere light nodes: no rainbow")
        return None
    c = _custom(g, RAINBOW_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, ("Illum", "CosA", "Strength", "Fogbow", "Glory"))
    link(g.node(illum_cls), c, "Illum")
    # The angle from the antisolar point: the view (away from the camera) against the sun's way, turned round.
    view = g.node(unreal.MaterialExpressionCameraVectorWS)   # (from the point towards the camera)
    dot = g.node(unreal.MaterialExpressionDotProduct, -600)
    link(view, dot, "A")
    link(g.node(dir_cls), dot, "B")
    link(dot, c, "CosA")
    link(sky_param(g, "Rainbow"), c, "Strength")
    link(sky_param(g, "Fogbow"), c, "Fogbow")
    link(sky_param(g, "Glory"), c, "Glory")
    if not mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        bad.append("emissive")
    mel.recompile_material(g.m)
    unreal.EditorAssetLibrary.save_loaded_asset(g.m)
    if bad:
        unreal.log_warning("[DeadIron] weather: rainbow material M_DIRainbow NOT used: %s" % "; ".join(bad))
        return None
    log("rainbow material M_DIRainbow made")
    return g.m


# The night sky (stage 5), drawn over the sky on a sphere round the camera: each point of the view turned
# into right ascension and declination by the stars' clock and the latitude, the stars and the Milky Way
# read from Data/Sky/stars.png there; the moon a disc lit on its sun side, with earthshine; the towns'
# glow low round the horizon. (Level x east, y south, z up.)
STARS_HLSL = r"""
float3 d = normalize(-View);
float3 enu = float3(d.x, -d.y, d.z);
float sl = sin(radians(Lat)), cl = cos(radians(Lat));
float xm = dot(enu, float3(0.0, -sl, cl));
float xp = dot(enu, float3(0.0, cl, sl));
float dec = asin(clamp(xp, -1.0, 1.0));
float ha = atan2(-enu.x, xm);
float ra = radians(Lst) - ha;
float2 uv = float2(frac(ra / 6.28318530718), 0.5 - dec / 3.14159265359);
float4 t = StarTex.SampleLevel(StarTexSampler, uv, 0);
float up = enu.z;
float thick = smoothstep(-0.02, 0.2, up);
// (The more detailed night sky, the person's 3 Dec 2026 list: "Add a more detailed night sky".)
// The point on the sky in the stars' own frame (equatorial, fixed to them), for noise with no seam.
float3 eq = float3(cos(dec) * cos(ra), cos(dec) * sin(ra), sin(dec));
// Twinkling: each catalogue star's light flickers, the more the lower it is (more air in the way).
float2 tc = floor(uv * float2(4096.0, 2048.0));
float tw = frac(sin(dot(tc, float2(12.9898, 78.233))) * 43758.5453);
float twinkle = 1.0 + (0.12 + 0.55 * pow(saturate(1.0 - up), 3.0)) * sin(Clock * (9.0 + 13.0 * tw) + tw * 40.0);
// The Milky Way's grain: its glow broken by clouds of stars and dark dust lanes (value noise on the sky).
float mwn = 0.0, mwa = 0.5;
float3 mp = eq * 7.0;
[unroll] for (int o = 0; o < 5; o++)
{
    float3 ip = floor(mp), fp = frac(mp);
    fp = fp * fp * (3.0 - 2.0 * fp);
    float n000 = frac(sin(dot(ip, float3(127.1, 311.7, 74.7))) * 43758.5453);
    float n100 = frac(sin(dot(ip + float3(1, 0, 0), float3(127.1, 311.7, 74.7))) * 43758.5453);
    float n010 = frac(sin(dot(ip + float3(0, 1, 0), float3(127.1, 311.7, 74.7))) * 43758.5453);
    float n110 = frac(sin(dot(ip + float3(1, 1, 0), float3(127.1, 311.7, 74.7))) * 43758.5453);
    float n001 = frac(sin(dot(ip + float3(0, 0, 1), float3(127.1, 311.7, 74.7))) * 43758.5453);
    float n101 = frac(sin(dot(ip + float3(1, 0, 1), float3(127.1, 311.7, 74.7))) * 43758.5453);
    float n011 = frac(sin(dot(ip + float3(0, 1, 1), float3(127.1, 311.7, 74.7))) * 43758.5453);
    float n111 = frac(sin(dot(ip + float3(1, 1, 1), float3(127.1, 311.7, 74.7))) * 43758.5453);
    float nx0 = lerp(lerp(n000, n100, fp.x), lerp(n010, n110, fp.x), fp.y);
    float nx1 = lerp(lerp(n001, n101, fp.x), lerp(n011, n111, fp.x), fp.y);
    mwn += lerp(nx0, nx1, fp.z) * mwa;
    mwa *= 0.5;
    mp *= 2.1;
}
float lanes = smoothstep(0.38, 0.62, mwn);
float mw = pow(t.a, 2.2) * (0.35 + 0.95 * lanes) * (0.85 + 0.3 * mwn);
float3 col = pow(t.rgb, 2.2) * Stars * thick * twinkle + mw * MilkyWay * float3(0.82, 0.84, 0.92) * thick;
// The faint stars past the catalogue's (to about the eighth magnitude): a star or none in each small patch
// of sky (equal-area cells of right ascension and sine of declination), thicker in the Milky Way, each a
// point the size of a pixel, its own brightness and colour, twinkling as the rest.
[branch] if (Stars > 0.0 && abs(eq.z) < 0.985)
{
    float2 cells = float2(3600.0, 1150.0);
    float2 cuv = float2(frac(ra / 6.28318530718), eq.z * 0.5 + 0.5) * cells;
    float2 ci = floor(cuv);
    float h1 = frac(sin(dot(ci, float2(41.37, 289.13))) * 43758.5453);
    float h2 = frac(sin(dot(ci, float2(93.71, 17.29))) * 24634.6345);
    float h3 = frac(sin(dot(ci, float2(15.17, 47.91))) * 35791.2468);
    float keep = 0.10 + 0.55 * saturate(t.a * 2.2);
    [branch] if (h1 < keep)
    {
        float2 sc = ci + 0.25 + 0.5 * float2(h2, h3);
        float sra = sc.x / cells.x * 6.28318530718;
        float sz = clamp(sc.y / cells.y * 2.0 - 1.0, -1.0, 1.0);
        float sdc = sqrt(1.0 - sz * sz);
        float3 sp = float3(sdc * cos(sra), sdc * sin(sra), sz);
        float pix = max(length(fwidth(eq)), 1e-5);
        float dd = length(eq - sp) / pix;
        float b = pow(h1 / keep, 3.0);
        float tint = frac(h2 * 7.31 + h3 * 3.17);
        float3 c = lerp(float3(0.75, 0.85, 1.0), float3(1.0, 0.82, 0.62), tint);
        float fl = 1.0 + 0.3 * sin(Clock * (11.0 + 9.0 * h3) + h2 * 30.0);
        col += Stars * thick * (0.002 + 0.03 * b) * exp(-dd * dd * 2.2) * c * fl;
    }
}
// The airglow: the faint green of the high air, low all round on the darkest nights.
col += Stars * 0.00025 * float3(0.45, 0.85, 0.5) * exp(-max(up, 0.0) * 5.0) * smoothstep(-0.02, 0.03, up);
col += SkyGlow * float3(1.0, 0.62, 0.32) * exp(-max(up, 0.0) * 9.0) * smoothstep(-0.06, 0.0, up);
float3 m = normalize(float3(MoonE, MoonN, MoonU));
float3 sun = normalize(float3(SunE, SunN, SunU));
float cm = dot(enu, m);
float ang = acos(clamp(cm, -1.0, 1.0));
float rm = 0.00454;
[branch] if (ang < rm * 1.6 && MoonDisc > 0.0)
{
    float rr = saturate(ang / rm);
    float3 side = enu - m * cm;
    float sl2 = length(side);
    side = sl2 > 1e-7 ? side / sl2 : float3(0.0, 0.0, 1.0);
    float3 n = -m * sqrt(saturate(1.0 - rr * rr)) + side * rr;
    float shade = smoothstep(-0.02, 0.06, dot(n, sun));
    float disc = 1.0 - smoothstep(rm * 0.96, rm * 1.04, ang);
    float limb = 0.8 + 0.2 * sqrt(saturate(1.0 - rr * rr));
    // (the seas: a few soft darker patches, fixed to the face we see)
    float3 east = normalize(cross(float3(0.0, 0.0, 1.0), m) + float3(1e-5, 0.0, 0.0));
    float3 north = cross(m, east);
    float2 f = float2(dot(side, east), dot(side, north)) * rr;
    float seas = 1.0 - 0.25 * exp(-dot(f - float2(-0.25, 0.3), f - float2(-0.25, 0.3)) / 0.04)
                     - 0.2 * exp(-dot(f - float2(0.2, 0.15), f - float2(0.2, 0.15)) / 0.03)
                     - 0.18 * exp(-dot(f - float2(-0.1, -0.2), f - float2(-0.1, -0.2)) / 0.05);
    col += disc * MoonDisc * (shade * limb * seas + EarthShine) * float3(1.0, 0.97, 0.92);
}
col += MoonDisc * 0.0015 * exp(-ang / 0.05) * float3(0.9, 0.92, 1.0) * thick;
// (stage 7) The aurora: curtains over the geomagnetic pole's way, green below and red above, rippling.
float az = atan2(enu.x, enu.y);
float el = degrees(asin(clamp(up, -1.0, 1.0)));
[branch] if (Aurora > 0.0 && el > -1.0)
{
    float daz = atan2(sin(az - radians(AuroraBearing)), cos(az - radians(AuroraBearing)));
    float spreadA = exp(-daz * daz / (0.9 * 0.9));
    float tm = Clock;
    float folds = sin(daz * 9.0 + tm * 0.21 + sin(daz * 3.0 - tm * 0.07) * 2.5) * 0.5 + 0.5;
    float rays = sin(daz * 70.0 + tm * 0.9 + sin(daz * 23.0 + tm * 0.3) * 3.0) * 0.5 + 0.5;
    float curtain = pow(folds, 3.0) * (0.5 + 0.5 * rays);
    float h = saturate(el / max(AuroraTop, 3.0));
    float green = smoothstep(0.0, 0.08, h) * (1.0 - smoothstep(0.35, 0.75, h));
    float red = smoothstep(0.45, 0.7, h) * (1.0 - smoothstep(0.9, 1.15, h));
    float base = exp(-max(el, 0.0) / max(AuroraTop * 0.35, 1.0)) * 0.35;
    col += Aurora * spreadA * (curtain * (green * float3(0.25, 1.0, 0.45) + red * float3(0.9, 0.2, 0.35) * 0.6) + base * float3(0.3, 0.9, 0.5));
}
// Noctilucent cloud: silver-blue wisps low over the sun's way (below the horizon), lit from below.
[branch] if (Nlc > 0.0 && el > 0.0 && el < 20.0)
{
    float saz = atan2(sun.x, sun.y);
    float dn = atan2(sin(az - saz), cos(az - saz));
    float bandN = exp(-dn * dn / (0.8 * 0.8)) * smoothstep(1.0, 3.0, el) * (1.0 - smoothstep(9.0, 16.0, el));
    float waves = sin(az * 60.0 + el * 2.0) * 0.5 + 0.5;
    float billows = sin(az * 17.0 - el * 0.7 + sin(az * 5.0) * 2.0) * 0.5 + 0.5;
    col += Nlc * bandN * (0.35 + 0.65 * waves * billows) * float3(0.72, 0.86, 1.0);
}
// A meteor: a short bright streak along its way across the sky, brightening and dying as it goes.
[branch] if (Meteor > 0.0)
{
    float me = radians(MeteorEl), ma = radians(MeteorAz);
    float3 m0 = float3(cos(me) * sin(ma), cos(me) * cos(ma), sin(me));
    float3 eastM = normalize(cross(m0, float3(0.0, 0.0, 1.0)) + float3(1e-5, 0.0, 0.0));
    float3 downM = normalize(cross(m0, eastM));
    float md = radians(MeteorDir);
    float3 way = normalize(downM * cos(md) + eastM * sin(md));
    float len = radians(MeteorLen);
    float headT = saturate(MeteorAlong);
    float3 rel3 = enu - m0;
    float along = dot(rel3, way);
    float across = length(rel3 - way * along);
    float onTrail = smoothstep(0.0, len * 0.1, along) * (1.0 - smoothstep(len * headT * 0.95, len * headT, along));
    float tailFade = saturate(1.0 - (len * headT - along) / max(len * 0.6, 1e-4));
    float life = sin(3.14159 * headT);
    col += Meteor * life * onTrail * tailFade * exp(-across * across / (0.0006 * 0.0006)) * float3(0.92, 0.95, 1.0);
}
// [L4+ one picture, 19 Dec] Behind the cloud drawn where the eye looks: up the view to the low and middle
// bases, the weather map's cover there (R low, G middle; camera-relative metres + MapX/MapY over MapSize, as
// M_DICloud). The moon and stars go out behind a storm far off, not only under the cover overhead.
[branch] if (MapOn > 0.0 && MapSize > 1.0)
{
    float3 dw = normalize(-View);
    float upw = max(dw.z, 0.02);
    float2 pl = dw.xy * (StarLowM / upw), pm = dw.xy * (StarMidM / upw);
    float2 ul = (pl + float2(MapX, MapY)) / MapSize + 0.5, um = (pm + float2(MapX, MapY)) / MapSize + 0.5;
    float2 el = min(ul, 1.0 - ul), em = min(um, 1.0 - um);
    float inl = saturate(min(el.x, el.y) / 0.05) * step(0.0, min(el.x, el.y));
    float inm = saturate(min(em.x, em.y) / 0.05) * step(0.0, min(em.x, em.y));
    float cl = WeatherMap.SampleLevel(WeatherMapSampler, saturate(ul), 0).r * inl;
    float cmid = WeatherMap.SampleLevel(WeatherMapSampler, saturate(um), 0).g * inm;
    col *= 1.0 - smoothstep(0.25, 0.75, max(cl, cmid));
}
return col;
"""


def stars_texture():
    """Data/Sky/stars.png (Tools/make_stars.py): the stars (RGB) and the Milky Way (A), linear, no mips
    (read at full size: faint stars must not be filtered away)."""
    f = os.path.join(sky_data_dir(), "stars.png")
    if not os.path.exists(f):
        unreal.log_warning("[DeadIron] weather: no %s: run Tools/make_stars.py" % f)
        return None
    t = unreal.AssetImportTask()
    for k, v in (("filename", f), ("destination_path", SKY_DIR), ("destination_name", "T_Stars"),
                 ("automated", True), ("replace_existing", True), ("save", False)):
        t.set_editor_property(k, v)
    asset_tools.import_asset_tasks([t])
    tex = unreal.load_asset(SKY_DIR + "/T_Stars")
    if tex:
        tex.set_editor_property("srgb", False)
        try_set(tex, "compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        try_set(tex, "mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        try_set(tex, "never_stream", True)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def stars_material():
    """M_DIStars (skies stage 5): the stars, the Milky Way, the moon and the towns' glow, added over
    the sky on a sphere round the camera (behind the cirrus and the cloud: cloud fogging on). None if it
    didn't go together."""
    tex = stars_texture()
    if tex is None or sky_mpc() is None:
        return None
    g = Graph(new_material("M_DIStars"))
    bad = []
    def link(a, b, pin="", out=""):
        if not mel.connect_material_expressions(a, out, b, pin):
            bad.append("%s.%s -> %s" % (a.get_name(), out, pin))
    for k, v in (("blend_mode", unreal.BlendMode.BLEND_ADDITIVE), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT),
                 ("two_sided", True)):
        if not try_set(g.m, k, v):
            bad.append(k)
    for k in ("apply_cloud_fogging", "compute_fog_per_pixel"):
        try_set(g.m, k, True)
    names = ("View", "Lat", "Lst", "Stars", "MilkyWay", "SkyGlow", "MoonE", "MoonN", "MoonU", "SunE", "SunN", "SunU",
             "MoonDisc", "EarthShine", "Aurora", "AuroraTop", "AuroraBearing", "Nlc",
             "MeteorEl", "MeteorAz", "MeteorDir", "MeteorLen", "MeteorAlong", "Meteor",
             "StarLowM", "StarMidM", "MapOn", "MapX", "MapY", "MapSize", "Clock", "StarTex", "WeatherMap")
    c = _custom(g, STARS_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, names)
    link(g.node(unreal.MaterialExpressionCameraVectorWS), c, "View")
    for n in names[1:-3]:
        link(sky_param(g, n), c, n)
    link(g.node(unreal.MaterialExpressionTime), c, "Clock")
    link(g.node(unreal.MaterialExpressionTextureObject, texture=tex), c, "StarTex")
    # (ADISky's instance puts the painted weather map here; the default is the star texture, MapOn 0 until then)
    link(g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="WeatherMap", texture=tex), c, "WeatherMap")
    if not mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        bad.append("emissive")
    mel.recompile_material(g.m)
    unreal.EditorAssetLibrary.save_loaded_asset(g.m)
    if bad:
        unreal.log_warning("[DeadIron] weather: stars material M_DIStars NOT used: %s" % "; ".join(bad))
        return None
    log("stars material M_DIStars made")
    return g.m


# A lightning fork (stage 7), drawn on a plane ADISky stands up between the cloud base and the ground
# facing the camera: a jagged channel (straight between kinks, the kinks smaller as they get finer) and two
# branches splitting off it, glowing; Seed picks its shape, Strength how bright (nits), both per flash.
# (Local position: the 1 m plane's x runs up the bolt once stood up, its y across.)
BOLT_HLSL = r"""
float v = saturate(0.5 - LP.x / 100.0);
float u = LP.y / 100.0;
float s = frac(Seed * 0.000173 + 0.123);
float path = 0.0;
float amp = 0.16;
float freq = 3.0;
[unroll] for (int i = 0; i < 5; i++)
{
    float x = v * freq + s * (17.0 + i * 5.3);
    float i0 = floor(x);
    float fr = frac(x);
    float a = frac(sin(i0 * 12.9898 + s * 78.233 + i * 3.1) * 43758.5453);
    float b = frac(sin((i0 + 1.0) * 12.9898 + s * 78.233 + i * 3.1) * 43758.5453);
    path += (lerp(a, b, fr) - 0.5) * amp;
    amp *= 0.5;
    freq *= 2.3;
}
float w = 0.003 + 0.002 * (1.0 - v);
float core = exp(-pow((u - path) / w, 2.0));
float glow = exp(-pow((u - path) / (w * 14.0), 2.0)) * 0.22;
float br = 0.0;
[unroll] for (int k = 0; k < 2; k++)
{
    float v0 = 0.15 + 0.35 * frac(s * (31.1 + k * 7.0));
    float len = 0.12 + 0.22 * frac(s * (57.7 + k * 3.0));
    float dir = frac(s * (73.3 + k * 11.0)) < 0.5 ? -1.0 : 1.0;
    float tb = (v - v0) / len;
    [branch] if (tb > 0.0 && tb < 1.0)
    {
        float jag = (frac(sin(floor(v * 45.0) * 91.7 + s * 13.0 + k) * 4375.5) - 0.5) * 0.012;
        float bx = path + dir * (v - v0) * 0.55 + jag;
        br += exp(-pow((u - bx) / (w * 0.7), 2.0)) * (1.0 - tb) * 0.6;
    }
}
float ends = smoothstep(0.0, 0.04, v) * (1.0 - smoothstep(0.985, 1.0, v));
return (core + glow + br) * ends * Strength * float3(0.82, 0.87, 1.0);
"""


def bolt_material():
    """M_DIBolt (skies stage 7): a lightning fork, added over the view on a plane. Seed and Strength are
    parameters (ADISky gives each bolt its own instance). None if it didn't go together."""
    g = Graph(new_material("M_DIBolt"))
    bad = []
    def link(a, b, pin="", out=""):
        if not mel.connect_material_expressions(a, out, b, pin):
            bad.append("%s.%s -> %s" % (a.get_name(), out, pin))
    for k, v in (("blend_mode", unreal.BlendMode.BLEND_ADDITIVE), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT),
                 ("two_sided", True)):
        if not try_set(g.m, k, v):
            bad.append(k)
    try_set(g.m, "compute_fog_per_pixel", True)
    c = _custom(g, BOLT_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3, ("LP", "Seed", "Strength"))
    link(g.node(unreal.MaterialExpressionLocalPosition), c, "LP")
    link(g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Seed", default_value=1.0), c, "Seed")
    link(g.node(unreal.MaterialExpressionScalarParameter, parameter_name="Strength", default_value=0.0), c, "Strength")
    if not mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        bad.append("emissive")
    mel.recompile_material(g.m)
    unreal.EditorAssetLibrary.save_loaded_asset(g.m)
    if bad:
        unreal.log_warning("[DeadIron] weather: bolt material M_DIBolt NOT used: %s" % "; ".join(bad))
        return None
    log("bolt material M_DIBolt made")
    return g.m



# --- M_DIRainSprite (torque-shed-ue's M_RainSprite, Tools/ue_build_spray.py) --------------------------
# Each instance's custom data: colour (3), alpha, softness (0 a crisp droplet .. 1 a soft puff; 2 a rain
# streak, the plane stretched along U), seed.
RAIN_HLSL = """
float2 q = UV * 2.0 - 1.0;
if (Soft > 1.5)
{
    float across = exp(-6.0 * q.y * q.y);
    float along = 1.0 - smoothstep(0.35, 1.0, abs(q.x));
    return across * along;
}
float d = length(q);
float crisp = 1.0 - smoothstep(0.55, 1.0, d);
float soft = pow(saturate(1.0 - d), 1.6);
return lerp(crisp, soft, Soft);
"""


def rain_material():
    M = unreal.MaterialProperty
    m = new_material("M_DIRainSprite")
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mode = enum("TranslucencyLightingMode", "TLM_SURFACE_PER_PIXEL_LIGHTING", "TLM_SURFACE")
    if mode is not None:
        try_set(m, "translucency_lighting_mode", mode)
    try_set(m, "two_sided", True)
    try_set(m, "used_with_instanced_static_meshes", True)
    # Output velocity off (5.8 turns it on for new translucent materials): it writes depth, and the
    # DepthFade below reads depth. If it can't be turned off, the DepthFade is left out.
    velocity_off = try_set(m, "output_translucent_velocity", False)

    def expr(cls, x, y, **props):
        e = mel.create_material_expression(m, cls, x, y)
        for k, v in props.items():
            try_set(e, k, v)
        return e

    def data(i, y, default):
        return expr(unreal.MaterialExpressionPerInstanceCustomData, -1400, y, data_index=i, const_default_value=default)

    r, g, b = data(0, 0, 0.52), data(1, 100, 0.56), data(2, 200, 0.62)
    alpha, soft = data(3, 300, 0.3), data(4, 400, 2.0)
    rg = expr(unreal.MaterialExpressionAppendVector, -1200, 50)
    mel.connect_material_expressions(r, "", rg, "A")
    mel.connect_material_expressions(g, "", rg, "B")
    rgb = expr(unreal.MaterialExpressionAppendVector, -1000, 100)
    mel.connect_material_expressions(rg, "", rgb, "A")
    mel.connect_material_expressions(b, "", rgb, "B")
    mel.connect_material_property(rgb, "", M.MP_BASE_COLOR)
    em = expr(unreal.MaterialExpressionMultiply, -700, 200, const_b=0.18)
    mel.connect_material_expressions(rgb, "", em, "A")
    mel.connect_material_property(em, "", M.MP_EMISSIVE_COLOR)
    mel.connect_material_property(expr(unreal.MaterialExpressionConstant, -700, 300, r=0.15), "", M.MP_ROUGHNESS)
    mel.connect_material_property(expr(unreal.MaterialExpressionConstant, -700, 380, r=0.9), "", M.MP_SPECULAR)
    uv = expr(unreal.MaterialExpressionTextureCoordinate, -1400, 650)
    shape = expr(unreal.MaterialExpressionCustom, -1100, 600)
    try_set(shape, "code", RAIN_HLSL)
    try_set(shape, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for n in ("UV", "Soft"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    try_set(shape, "inputs", ins)
    mel.connect_material_expressions(uv, "", shape, "UV")
    mel.connect_material_expressions(soft, "", shape, "Soft")
    op = expr(unreal.MaterialExpressionMultiply, -800, 500)
    mel.connect_material_expressions(shape, "", op, "A")
    mel.connect_material_expressions(alpha, "", op, "B")
    if velocity_off:
        fade = expr(unreal.MaterialExpressionDepthFade, -550, 500)
        try_set(fade, "fade_distance_default", 4.0)
        mel.connect_material_expressions(op, "", fade, "Opacity")
        mel.connect_material_property(fade, "", M.MP_OPACITY)
    else:
        mel.connect_material_property(op, "", M.MP_OPACITY)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("M_DIRainSprite made (depth fade %s)" % ("on" if velocity_off else "off"))
    return m


# --- M_DIRainField: the falling rain and snow on the graphics card (Tools/weather/rain_field.hlsl) -------------
BLACK = "/Engine/EngineResources/Black.Black"


def _hlsl_parts(file_name):
    """The //== sections of a .hlsl file in Tools/weather, by name (the comments above the first dropped)."""
    path = os.path.join(os.path.abspath(unreal.Paths.project_dir()), "Tools", "weather", file_name)
    parts, name = {}, None
    for line in open(path).read().splitlines():
        if line.startswith("//=="):
            name = line[4:].strip()
            parts[name] = []
        elif name is not None:
            parts[name].append(line)
    return {k: "\n".join(v) + "\n" for k, v in parts.items()}


def rain_field_material():
    """M_DIRainField: one quad per drop, placed, stretched and kept out from under cover in the vertex
    shader; lit by the lights round it through the translucency volume (headlamps, floodlights, the work
    lights, lightning's flash); soft where it meets things. ADIWeatherFx sets its parameters per layer."""
    M = unreal.MaterialProperty
    code = _hlsl_parts("rain_field.hlsl")
    m = new_material("M_DIRainField")
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mode = enum("TranslucencyLightingMode", "TLM_VOLUMETRIC_PER_VERTEX_NON_DIRECTIONAL", "TLM_VOLUMETRIC_NON_DIRECTIONAL")
    if mode is not None:
        try_set(m, "translucency_lighting_mode", mode)
    try_set(m, "two_sided", True)
    velocity_off = try_set(m, "output_translucent_velocity", False)
    g = Graph(m)

    def vec(name, default, x=-1700):
        return g.node(unreal.MaterialExpressionVectorParameter, x, parameter_name=name,
                      default_value=unreal.LinearColor(default[0], default[1], default[2], default[3] if len(default) > 3 else 0.0))

    def vec4(name, default):
        p = vec(name, default)
        a = g.node(unreal.MaterialExpressionAppendVector, -1500)
        g.link(p, a, "A", "")
        g.link(p, a, "B", "A")
        return a

    def scalar(name, default):
        return g.node(unreal.MaterialExpressionScalarParameter, -1700, parameter_name=name, default_value=default)

    wp_pre = g.node(unreal.MaterialExpressionWorldPosition)
    off = enum("WorldPositionIncludedOffsets", "WPT_EXCLUDE_ALL_SHADER_OFFSETS")
    if off is not None:
        try_set(wp_pre, "world_position_shader_offset", off)
    wp_pix = g.node(unreal.MaterialExpressionWorldPosition)
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv1 = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    col = g.node(unreal.MaterialExpressionAppendVector, -1500)
    g.link(vc, col, "A", "")
    g.link(vc, col, "B", "A")
    eye = vec("Eye", (0.0, 0.0, 0.0))
    box = vec4("Box", (1300.0, 1300.0, 400.0, 1000.0))
    drift = vec("Drift", (0.0, 0.0, 0.0))
    vel = vec("Vel", (0.0, 0.0, 900.0))
    eye_vel = vec("EyeVel", (0.0, 0.0, 0.0))
    shape = vec4("Shape", (0.25, 0.0012, 0.035, 150.0))
    look = vec4("Look", (0.0, 0.0, 0.0, 0.0))
    cover = vec("Cover", (50.0, 128.0, 0.0))
    fade = vec4("Fade", (150.0, 300.0, 1100.0, 1300.0))
    gust = vec4("Gust", (0.0, 0.71, -0.71, 0.0))
    alpha = scalar("Alpha", 0.0)
    tex = g.node(unreal.MaterialExpressionTextureObjectParameter, -1700, parameter_name="CoverTex")
    try_set(tex, "texture", unreal.load_asset(BLACK))
    linear = enum("MaterialSamplerType", "SAMPLERTYPE_LINEAR_COLOR")
    if linear is not None:
        try_set(tex, "sampler_type", linear)

    wpo = _custom(g, code["WPO"], unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                  ["WP", "UV", "Seed", "Col", "Eye", "Box", "Drift", "Vel", "EyeVel", "Shape", "Look", "Cover", "CoverTex"])
    for name, src in (("WP", wp_pre), ("UV", uv0), ("Seed", uv1), ("Col", col), ("Eye", eye), ("Box", box), ("Drift", drift),
                      ("Vel", vel), ("EyeVel", eye_vel), ("Shape", shape), ("Look", look), ("Cover", cover), ("CoverTex", tex)):
        g.link(src, wpo, name)
    mel.connect_material_property(wpo, "", M.MP_WORLD_POSITION_OFFSET)

    op = _custom(g, code["OPACITY"], unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                 ["UV", "Col", "WP", "Eye", "Fade", "Look", "Alpha", "Gust"])
    for name, src in (("UV", uv0), ("Col", col), ("WP", wp_pix), ("Eye", eye), ("Fade", fade), ("Look", look), ("Alpha", alpha), ("Gust", gust)):
        g.link(src, op, name)
    # The drops' colour (grey water, white snow), lit by the translucency volume (every light near them,
    # lightning's flash too). (Until 2026-12 a constant touch of their own light, Glow 0.12, so they read in the
    # dark: under the lit exposure that glowed at night where nothing lit them. Glow stays, 0, for an instance.)
    tint = vec("Tint", (0.52, 0.56, 0.62))
    glow = scalar("Glow", 0.0)
    mel.connect_material_property(tint, "", M.MP_BASE_COLOR)
    em = g.node(unreal.MaterialExpressionMultiply)
    g.link(tint, em, "A")
    g.link(glow, em, "B")
    mel.connect_material_property(em, "", M.MP_EMISSIVE_COLOR)
    if velocity_off:
        soft = g.node(unreal.MaterialExpressionDepthFade)
        g.link(op, soft, "Opacity")
        g.link(scalar("Soft", 4.0), soft, "FadeDistance")
        mel.connect_material_property(soft, "", M.MP_OPACITY)
    else:
        mel.connect_material_property(op, "", M.MP_OPACITY)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("M_DIRainField made (depth fade %s)" % ("on" if velocity_off else "off"))
    return m


# --- The Niagara rain, splashes, snow and mist's materials (Tools/weather/niagara_weather.hlsl) --------------
# Each particle gives its material its colour and opacity (Particles.Color), its age (the particle's
# relative time: a ring spreads with it) and a random number of its own (the particle random: a flake's
# arms, the mist's noise). The drops, rings and flakes are lit per pixel (forward
# shading on the translucent surface: every headlamp, floodlight, work light and lightning flash glints
# in each drop, with a specular highlight off a drop's curved face and the scene bent behind it); the mist
# is lit through the translucency volume (it glows in the lamps, shadowed by the sun).
DROP_SHAPE = """
float2 q = UV * 2.0 - 1.0;
// A streak: thin across, tapered at both ends (a droplet is a short one).
return exp(-5.0 * q.x * q.x) * (1.0 - smoothstep(0.3, 1.0, abs(q.y)));
"""
DROP_NORMAL = """
float2 q = UV * 2.0 - 1.0;
// A falling drop's face is round across the streak: the highlight runs down it.
float x = clamp(q.x, -0.95, 0.95);
return normalize(float3(x * 0.9, 0.0, sqrt(saturate(1.0 - 0.81 * x * x))));
"""
FLAKE_SHAPE = """
// A falling snowflake as it is seen: a loose clump of crystals, not a ball (the person, 0.13.0: "the snow looks
// like slow rain drops"). Five lobes of different sizes round its middle, placed by its own random number, each
// feathered by six fine arms; a little see-through between them; soft edged. Matte: no glint of a drop.
float2 q = UV * 2.0 - 1.0;
float o = 0.0;
for (int k = 0; k < 5; ++k)
{
    float h1 = frac(sin((Seed + k * 0.173) * 91.7) * 43758.5453);
    float h2 = frac(sin((Seed + k * 0.291) * 47.3) * 24634.6345);
    float h3 = frac(sin((Seed + k * 0.517) * 13.9) * 31415.9265);
    float2 c = k == 0 ? float2(0.0, 0.0) : (float2(cos(h1 * 6.2831853), sin(h1 * 6.2831853)) * lerp(0.22, 0.48, h2));
    float rk = k == 0 ? 0.46 : lerp(0.18, 0.34, h3);
    float2 d = q - c;
    float r = length(d) / rk;
    float a = atan2(d.y, d.x) + h1 * 6.2831853;
    float arms = 0.72 + 0.28 * pow(abs(cos(3.0 * a)), 6.0);
    o = max(o, saturate(1.0 - pow(saturate(r / arms), 2.5)) * lerp(0.75, 1.0, h2));
}
return saturate(o * 1.15) * saturate(1.0 - pow(saturate(length(q)), 8.0));
"""
FLAKE_NORMAL = """
// Near flat to the eye: a flake scatters light softly, it doesn't curve a highlight round itself as a drop does.
float2 q = UV * 2.0 - 1.0;
return normalize(float3(q * 0.15, 1.0));
"""
RING_SHAPE = """
float2 q = UV * 2.0 - 1.0;
float r = length(q);
float r0 = 0.25 + 0.65 * Age;
float d = (r - r0) / 0.09;
return exp(-d * d) * saturate(1.0 - r);
"""
RING_NORMAL = """
float2 q = UV * 2.0 - 1.0;
float r = max(length(q), 0.001);
float r0 = 0.25 + 0.65 * Age;
float d = (r - r0) / 0.09;
// The ripple's slope: the light catches its two faces.
float slope = -2.0 * d * exp(-d * d);
return normalize(float3(q / r * slope * 0.6, 1.0));
"""
# (0.12 storm shots at midday: the banks read as white blobs, a round sprite's outline lit full by the sun. Now
# the falloff is long and the noise eats the body away, so a bank is torn wisps with no outline of its own.)
MIST_SHAPE = """
float2 q = UV * 2.0 - 1.0;
float r = length(q);
float edge = saturate(1.0 - r);
edge = edge * edge * edge;
float n = N1 * 0.6 + N2 * 0.4;
return saturate(edge * 1.6 * smoothstep(0.35, 0.95, n));
"""


def niagara_material(name, shape_code, normal_code, lighting, base, rough, spec, refract=False, extra=None, soft_cm=4.0, sky_glow=0.0, night_bounce=None):
    """A translucent material for Niagara sprites: shape (opacity) and normal from custom code over the
    sprite's UV, the particle's colour and opacity, soft where it meets things (depth fade over soft cm).
    base: multiplier on the particle colour for the base colour. sky_glow: the share of the sky light (its cube map,
    looking up) added as emissive: the light a flake or a drop scatters from the whole sky, which the surface
    lighting of a thin translucent sprite leaves out (without it a white flake is the grey of an overcast sky)."""
    M = unreal.MaterialProperty
    m = new_material(name)
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mode = enum("TranslucencyLightingMode", *lighting)
    if mode is not None:
        try_set(m, "translucency_lighting_mode", mode)
    try_set(m, "used_with_niagara_sprites", True)
    try_set(m, "two_sided", True)
    # Not in the front layer (as the glass, Tools/ue_build_vehicle_materials.py): in rain every drop near the eye would
    # have its own ray-traced, hit-lit reflections, 3 to 4 ms of the frame at 4K for a glint a pixel wide.
    try_set(m, "allow_front_layer_translucency", False)
    velocity_off = try_set(m, "output_translucent_velocity", False)
    g = Graph(m)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    pc = g.node(unreal.MaterialExpressionParticleColor)
    rnd = g.node(unreal.MaterialExpressionParticleRandom)
    age = g.node(unreal.MaterialExpressionParticleRelativeTime)
    ins = {"UV": (uv, ""), "Seed": (rnd, ""), "Age": (age, "")}
    if extra:
        ins.update(extra(g, uv, rnd))
    names = [n for n in ("UV", "Seed", "Age", "N1", "N2") if n in ins and n in shape_code]
    shape = _custom(g, shape_code, unreal.CustomMaterialOutputType.CMOT_FLOAT1, names)
    for n in names:
        src, out = ins[n]
        g.link(src, shape, n, out)
    op = g.node(unreal.MaterialExpressionMultiply)
    g.link(shape, op, "A")
    g.link(pc, op, "B", "A")
    if velocity_off:
        soft = g.node(unreal.MaterialExpressionDepthFade)
        try_set(soft, "fade_distance_default", float(soft_cm))
        g.link(op, soft, "Opacity")
        mel.connect_material_property(soft, "", M.MP_OPACITY)
    else:
        mel.connect_material_property(op, "", M.MP_OPACITY)
    col = g.node(unreal.MaterialExpressionMultiply, const_b=base)
    g.link(pc, col, "A")
    mel.connect_material_property(col, "", M.MP_BASE_COLOR)
    by_day = None
    if night_bounce is not None:
        # (Ambient occlusion: on a see-through surface it dims the bounced light and the reflections, and no lamp.)
        by_day = g.node(unreal.MaterialExpressionLinearInterpolate, const_a=float(night_bounce), const_b=1.0)
        g.link(weather_param(g, "DayLight"), by_day, "Alpha")
        mel.connect_material_property(by_day, "", M.MP_AMBIENT_OCCLUSION)
    sky_cls = getattr(unreal, "MaterialExpressionSkyLightEnvMapSample", None)
    if sky_glow > 0.0 and sky_cls is not None:
        sky = g.node(sky_cls)
        g.link(g.const((0.0, 0.0, 1.0)), sky, "Direction")
        g.link(g.const(1.0), sky, "Roughness")
        glow = g.node(unreal.MaterialExpressionMultiply, const_b=float(sky_glow))
        g.link(sky, glow, "A")
        lit = g.node(unreal.MaterialExpressionMultiply)
        g.link(col, lit, "A")
        g.link(glow, lit, "B")
        if by_day is not None:
            dim = g.node(unreal.MaterialExpressionMultiply)
            g.link(lit, dim, "A")
            g.link(by_day, dim, "B")
            lit = dim
        mel.connect_material_property(lit, "", M.MP_EMISSIVE_COLOR)
    elif sky_glow > 0.0:
        unreal.log_warning("[DeadIron] weather: no SkyLightEnvMapSample: %s has no sky glow" % name)
    if normal_code:
        nnames = [n for n in ("UV", "Seed", "Age") if n in normal_code]
        nrm = _custom(g, normal_code, unreal.CustomMaterialOutputType.CMOT_FLOAT3, nnames)
        for n in nnames:
            src, out = ins[n]
            g.link(src, nrm, n, out)
        mel.connect_material_property(nrm, "", M.MP_NORMAL)
    mel.connect_material_property(g.const(rough), "", M.MP_ROUGHNESS)
    mel.connect_material_property(g.const(spec), "", M.MP_SPECULAR)
    if refract:
        # The scene bent through the drop (its normal, water's 1.33).
        rm = enum("RefractionMode", "RM_PIXEL_NORMAL_OFFSET")
        if rm is not None and try_set(m, "refraction_method", rm):
            # (At night only near the eye, gone between refract's two distances, cm: the bend is the same share of the screen however
            # far off the drop is, so a far one showed a piece of the lit field or a lit wall against the dark sky, as
            # bright as a lamp: the rain seen all round, far out of the beam, 14 Dec 2026.)
            near_cm, far_cm = refract
            # (And none by a drop that isn't drawn: the bend takes no notice of the opacity, so the drops hidden in a cab
            # still showed there, as bright or dark streaks over her dash of whatever was beside them.)
            bend = _custom(g, "return lerp(1.0, 1.33, saturate(Seen * 4.0) * (1.0 - smoothstep(%.1f, %.1f, Depth) * (1.0 - saturate(Day))));" % (near_cm, far_cm),
                           unreal.CustomMaterialOutputType.CMOT_FLOAT1, ["Depth", "Day", "Seen"])
            g.link(pc, bend, "Seen", "A")
            g.link(weather_param(g, "DayLight"), bend, "Day")
            g.link(g.node(unreal.MaterialExpressionPixelDepth), bend, "Depth")
            mel.connect_material_property(bend, "", M.MP_REFRACTION)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("%s made (depth fade %s)" % (name, "on" if velocity_off else "off"))
    return m


PER_PIXEL = ("TLM_SURFACE_PER_PIXEL_LIGHTING", "TLM_SURFACE")


# Rain in the dark shows only where a lamp really shines on it (the person, 14 Dec 2026: "The rain should only be picked
# out when its in the beam of light or when its picking up reflections of light"): what is left at night of the light
# bounced about (niagara_material night_bounce: Lumen's comes in cells metres across, so by a lit field or wall it lit
# every drop round it, however far out of the beam).
NIGHT_BOUNCE = 0.03


def rain_drop_material():
    # (Rough for water: a sprite is a whole drop, whose curved face spreads a lamp's glint all round. At 0.06 and full
    # specular each drop in the headlamps was a white-hot streak.)
    return niagara_material("M_DIRainDrop", DROP_SHAPE, DROP_NORMAL, PER_PIXEL, base=0.35, rough=0.3, spec=0.4, refract=(60.0, 250.0), soft_cm=6.0, sky_glow=0.35,
                            night_bounce=NIGHT_BOUNCE)


def rain_ring_material():
    return niagara_material("M_DIRainRing", RING_SHAPE, RING_NORMAL, PER_PIXEL, base=0.3, rough=0.05, spec=1.0, refract=(300.0, 800.0), soft_cm=1.0, night_bounce=NIGHT_BOUNCE)


def snow_flake_material():
    return niagara_material("M_DISnowFlake", FLAKE_SHAPE, FLAKE_NORMAL, PER_PIXEL, base=1.0, rough=0.95, spec=0.08, soft_cm=3.0, sky_glow=2.4)


def mist_material():
    def noise(g, uv, rnd):
        tex = unreal.load_asset(SKY_DIR + "/T_CloudNoise") if unreal.EditorAssetLibrary.does_asset_exist(SKY_DIR + "/T_CloudNoise") else None
        if tex is None:
            unreal.log_warning("[DeadIron] weather: no T_CloudNoise: the mist is plain")
            half = g.const(0.5)
            return {"N1": (half, ""), "N2": (half, "")}
        t = g.node(unreal.MaterialExpressionTime)
        out = {}
        for key, scale, speed in (("N1", 0.12, 0.004), ("N2", 0.31, -0.007)):
            # One slice of the noise sheet (an eighth of it), drifting slowly, offset by the particle.
            sc = g.node(unreal.MaterialExpressionMultiply, const_b=scale)
            g.link(uv, sc, "A")
            pan = g.node(unreal.MaterialExpressionMultiply, const_b=speed)
            g.link(t, pan, "A")
            off = g.node(unreal.MaterialExpressionAdd)
            g.link(pan, off, "A")
            g.link(rnd, off, "B")
            at = g.node(unreal.MaterialExpressionAdd)
            g.link(sc, at, "A")
            g.link(off, at, "B")
            s = g.node(unreal.MaterialExpressionTextureSample, texture=tex)
            st = enum("MaterialSamplerType", "SAMPLERTYPE_LINEAR_COLOR")
            if st is not None:
                try_set(s, "sampler_type", st)
            g.link(at, s, "UVs")
            out[key] = (s, "R")
        return out

    # Lit by the light round it with no side turned to the sun (a bank of mist is a volume, not a card), and
    # grey: under a storm's sky it takes the sky's grey and the sun's dimmed light, never a white glare.
    return niagara_material("M_DIMist", MIST_SHAPE, None,
                            ("TLM_VOLUMETRIC_NON_DIRECTIONAL", "TLM_VOLUMETRIC_PER_VERTEX_DIRECTIONAL", "TLM_VOLUMETRIC_DIRECTIONAL"),
                            base=0.6, rough=0.9, spec=0.0, extra=noise, soft_cm=300.0)


def weather_niagara():
    """NS_DIRain, NS_DIRainSplash, NS_DISnow, NS_DIMist: made by the game's editor code
    (Source/DeadIron/Weather/DIWeatherNiagaraBuilder.cpp) from Tools/weather/niagara_weather.hlsl."""
    builder = getattr(unreal, "DIWeatherNiagaraBuilder", None)
    if builder is None:
        unreal.log_error("[DeadIron] weather: no DIWeatherNiagaraBuilder (build the editor first)")
        return False
    err = builder.build_weather_niagara()
    if err:
        unreal.log_error("[DeadIron] weather: Niagara weather: " + err)
        return False
    log("NS_DIRain, NS_DIRainSplash, NS_DISnow, NS_DIMist, NS_DIRunoff made")
    return True


def weather_param(g, name):
    """One of MPC_Weather's scalars in a material (its default when the collection couldn't be made)."""
    mpc = weather_mpc()
    if mpc is None:
        return g.const(dict(WEATHER_PARAMS)[name])
    return g.node(unreal.MaterialExpressionCollectionParameter, collection=mpc, parameter_name=name)


def snow_cover_material():
    """M_DISnowCover: the lying snow as a post-process over the lit scene (Tools/weather/snow_cover.hlsl).
    ADIWeatherFx puts it on an unbound post-process component while snow lies and sets Eye, Cover,
    CoverTex, and the ground's RutTex, RutWindow and PatchGrid (copied from MPC_Ground)."""
    M = unreal.MaterialProperty
    code = _hlsl_parts("snow_cover.hlsl")
    m = new_material("M_DISnowCover")
    try_set(m, "material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    loc = enum("BlendableLocation", "BL_SCENE_COLOR_BEFORE_DOF", "BL_BEFORE_TRANSLUCENCY", "BL_SCENE_COLOR_BEFORE_BLOOM")
    if loc is not None:
        try_set(m, "blendable_location", loc)
    g = Graph(m)

    def scene(*ids):
        n = g.node(unreal.MaterialExpressionSceneTexture)
        v = enum("SceneTextureId", *ids)
        if v is not None:
            try_set(n, "scene_texture_id", v)
        else:
            unreal.log_warning("[DeadIron] weather: no scene texture %s" % (ids,))
        return n

    def vec(name, default):
        p = g.node(unreal.MaterialExpressionVectorParameter, -1700, parameter_name=name,
                   default_value=unreal.LinearColor(default[0], default[1], default[2], default[3]))
        a = g.node(unreal.MaterialExpressionAppendVector, -1500)
        g.link(p, a, "A", "")
        g.link(p, a, "B", "A")
        return a

    def tex(name):
        t = g.node(unreal.MaterialExpressionTextureObjectParameter, -1700, parameter_name=name)
        try_set(t, "texture", unreal.load_asset(BLACK))
        linear = enum("MaterialSamplerType", "SAMPLERTYPE_LINEAR_COLOR")
        if linear is not None:
            try_set(t, "sampler_type", linear)
        return t

    col = scene("PPI_POST_PROCESS_INPUT0")
    base = scene("PPI_BASE_COLOR")
    nrm = scene("PPI_WORLD_NORMAL")
    depth = scene("PPI_SCENE_DEPTH")
    model = scene("PPI_SHADING_MODEL_ID")
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    eye = g.node(unreal.MaterialExpressionVectorParameter, -1700, parameter_name="Eye", default_value=unreal.LinearColor(0, 0, 0, 0))
    cover = g.node(unreal.MaterialExpressionVectorParameter, -1700, parameter_name="Cover", default_value=unreal.LinearColor(50, 128, 0, 0))
    ins = ["Col", "Base", "N", "WP", "Depth", "Model", "Eye", "B0", "B1", "B2", "B3", "B4", "Slush", "Fresh",
           "Cover", "CoverTex", "RutTex", "RutWindow", "PatchGrid", "Spec"]
    c = _custom(g, code["SNOW"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, ins)

    def mask(n, comps):
        k = g.node(unreal.MaterialExpressionComponentMask, r=True, g=comps > 1, b=comps > 2, a=False)
        g.link(n, k, "", "Color")
        return k

    for name, src in (("Col", mask(col, 3)), ("Base", mask(base, 3)), ("N", mask(nrm, 3)), ("WP", wp), ("Depth", mask(depth, 1)),
                      ("Model", mask(model, 1)), ("Eye", eye), ("B0", weather_param(g, "SnowB0")), ("B1", weather_param(g, "SnowB1")),
                      ("B2", weather_param(g, "SnowB2")), ("B3", weather_param(g, "SnowB3")), ("B4", weather_param(g, "SnowB4")),
                      ("Slush", weather_param(g, "Slush")), ("Fresh", weather_param(g, "SnowFresh")), ("Cover", cover),
                      ("CoverTex", tex("CoverTex")), ("RutTex", tex("RutTex")), ("RutWindow", vec("RutWindow", (0, 0, 0, 0))),
                      ("PatchGrid", vec("PatchGrid", (25, 1024, 0, 0))), ("Spec", mask(scene("PPI_SPECULAR"), 1))):
        g.link(src, c, name)
    mel.connect_material_property(c, "", M.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("M_DISnowCover made")
    return m


# --- The lying snow in the surfaces' own materials (Tools/weather/snow_surfaces.py) -------------------------

def snow_target(name, size, fmt, clear):
    """A render target ADIWeatherFx writes the snow's marks or the cover picture into (DIWeatherSnow.cpp)."""
    path = SKY_DIR + "/" + name
    rt = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if rt is None:
        rt = asset_tools.create_asset(name, SKY_DIR, unreal.TextureRenderTarget2D, unreal.TextureRenderTargetFactoryNew())
    for k, v in (("size_x", size), ("size_y", size), ("render_target_format", fmt), ("clear_color", clear),
                 ("address_x", unreal.TextureAddress.TA_WRAP), ("address_y", unreal.TextureAddress.TA_WRAP),
                 ("auto_generate_mips", False), ("srgb", False)):
        try_set(rt, k, v)
    unreal.EditorAssetLibrary.save_loaded_asset(rt)
    log("%s made (%dx%d)" % (name, size, size))
    return rt


def snow_targets():
    """RT_DISnowTracks (1024 RG8: the snow pressed, prints in the mud) and RT_DISnowCover (128 RG32F: the
    cover picture's heights and the wind's drifts), Docs/Weather.md "Lying snow"."""
    fmt = unreal.TextureRenderTargetFormat
    a = snow_target("RT_DISnowTracks", 1024, fmt.RTF_RG8, unreal.LinearColor(0, 0, 0, 0))
    b = snow_target("RT_DISnowCover", 128, fmt.RTF_RG32F, unreal.LinearColor(-1.0e7, 0, 0, 0))
    return a is not None and b is not None


def snow_surfaces():
    """The snow in the ground's, the rut patch's, the yard's, the shed's and the trucks' own materials."""
    import sys
    here = os.path.join(os.path.abspath(unreal.Paths.project_dir()), "Tools", "weather")
    if here not in sys.path:
        sys.path.insert(0, here)
    import snow_surfaces as ss
    done, missing = ss.apply_all()
    bad = [p for p in missing if unreal.EditorAssetLibrary.does_asset_exist(p)]
    for p in bad:
        unreal.log_warning("[DeadIron] weather: %s has no snow of its own" % p)
    for p in done:
        m = unreal.load_asset(p)
        if not compiles(m, p.rsplit("/", 1)[1]):
            bad.append(p)
    return not bad



def build():
    made = {}
    made["MPC_Weather"] = weather_mpc() is not None
    made["MPC_Sky"] = sky_mpc() is not None
    try:
        made["Snow render targets"] = snow_targets()
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] weather: snow render targets failed: %s" % e)
        made["Snow render targets"] = False
    for name, fn in (("M_DICloud", cloud_material_v2), ("M_DIHighCloud", high_cloud_material),
                     ("M_DIRainShaft", rain_shaft_material), ("M_DIRainbow", rainbow_material),
                     ("M_DIStars", stars_material), ("M_DIBolt", bolt_material), ("M_DIRainSprite", rain_material),
                     ("M_DIRainField", rain_field_material),
                     ("M_DISnowCover", snow_cover_material), ("M_DIRainDrop", rain_drop_material),
                     ("M_DIRainRing", rain_ring_material), ("M_DISnowFlake", snow_flake_material),
                     ("M_DIMist", mist_material)):
        try:
            m = fn()
            made[name] = m is not None and compiles(m, name)
        except Exception as e:  # noqa: BLE001
            unreal.log_warning("[DeadIron] weather: %s failed: %s" % (name, e))
            made[name] = False
    try:
        made["Niagara weather"] = weather_niagara()
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] weather: Niagara weather failed: %s" % e)
        made["Niagara weather"] = False
    try:
        made["Snow surfaces"] = snow_surfaces()
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] weather: snow surfaces failed: %s" % e)
        made["Snow surfaces"] = False
    bad = [k for k, v in made.items() if not v]
    log("built %d of %d%s" % (len(made) - len(bad), len(made), (": NOT " + ", ".join(bad)) if bad else ""))
    unreal.log("[DeadIron] weather assets %s" % ("PASS" if not bad else "FAILED"))


build()

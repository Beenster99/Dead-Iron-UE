"""Build the proving ground, /Game/Maps/Proving, in the Unreal editor (Docs/Recovery.md, "In Unreal").

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_proving.py" -unattended

Run Tools/ue_build_ground.py first (this material uses its MF_GroundRuts and MF_GroundPatchHole). Safe
to run again: it makes the assets afresh. Nothing it makes is tracked in Git (/Content is ignored).

  /Game/Proving/M_ProvingGround  the ground's material: its vertex colours (grass, gravel, concrete,
                                 mud, as ADIProvingGround paints them) under the mud look
                                 (MF_GroundRuts, RutTex parameter, Painted 1), dropped out of the rut
                                 patch's way by MF_GroundPatchHole (no z-fighting). Two-sided.
  /Game/Maps/Proving             one ADIProvingGround at the origin (it builds the ground, posts and
                                 trees from Data/Maps/Proving as play begins, and stands the jobs),
                                 sun, sky, fog and clouds as in the yard, eight player starts on the
                                 pad at the field's south end (sim z 74 m, Unreal y 7400 cm).

Units: centimetres, Unreal's x = the sim's x, Unreal's y = the sim's z, z up.
"""
import unreal

MAP = "/Game/Maps/Proving"
DIR = "/Game/Proving"
RUTS = "/Game/Ground/MF_GroundRuts"
HOLE = "/Game/Ground/MF_GroundPatchHole"
BLACK = "/Engine/EngineResources/Black.Black"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def cloud_material(cloud_actor):
    """Saves the weather's M_DICloud on the cloud (Tools/ue_build_weather.py, run first): a cloud saved with
    None goes back to None whenever its construction runs again."""
    path = "/Game/Weather/M_DICloud"
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.log_warning("[DeadIron] %s not built yet (Tools/ue_build_weather.py): the clouds keep the engine's" % path)
        return
    cc = cloud_actor.get_component_by_class(unreal.VolumetricCloudComponent)
    try:
        cc.set_editor_property("material", unreal.load_asset(path))
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] cloud material not set: %s" % e)


def log(msg):
    unreal.log("[DeadIron] " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001 - an engine version without it
        unreal.log_warning("[DeadIron] couldn't set %s: %s" % (prop, e))
        return False


def material():
    path = DIR + "/M_ProvingGround"
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    m = asset_tools.create_asset("M_ProvingGround", DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "two_sided", True)
    colour = mel.create_material_expression(m, unreal.MaterialExpressionVertexColor, -900, -200)
    rough = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -900, -50)
    rough.set_editor_property("r", 0.9)
    if assets.does_asset_exist(RUTS) and assets.does_asset_exist(HOLE):
        ruts = mel.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, -400, -150)
        ruts.set_editor_property("material_function", unreal.load_asset(RUTS))
        tex = mel.create_material_expression(m, unreal.MaterialExpressionTextureObjectParameter, -900, 50)
        tex.set_editor_property("parameter_name", "RutTex")
        tex.set_editor_property("texture", unreal.load_asset(BLACK))
        painted = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -900, 200)
        painted.set_editor_property("r", 1.0)
        mel.connect_material_expressions(colour, "", ruts, "BaseColor")
        mel.connect_material_expressions(rough, "", ruts, "Roughness")
        mel.connect_material_expressions(tex, "", ruts, "RutTex")
        mel.connect_material_expressions(painted, "", ruts, "Painted")
        mel.connect_material_property(ruts, "BaseColor", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(ruts, "Roughness", unreal.MaterialProperty.MP_ROUGHNESS)
        hole = mel.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, -400, 200)
        hole.set_editor_property("material_function", unreal.load_asset(HOLE))
        mel.connect_material_property(hole, "WorldPositionOffset", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    else:
        unreal.log_warning("[DeadIron] run Tools/ue_build_ground.py first: the proving ground is drawn without ruts")
        mel.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    assets.save_loaded_asset(m)


def lights():
    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 2000), unreal.Rotator(0.0, -38.0, 135.0))
    sun.set_actor_label("Sun")
    sun.set_folder_path("Lighting")
    lc = sun.light_component
    try_set(lc, "mobility", unreal.ComponentMobility.MOVABLE)
    try_set(lc, "intensity", 10.0)
    try_set(lc, "atmosphere_sun_light", True)
    sky = actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))
    sky.set_folder_path("Lighting")
    skylight = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 500))
    skylight.set_folder_path("Lighting")
    slc = skylight.light_component
    try_set(slc, "mobility", unreal.ComponentMobility.MOVABLE)
    try_set(slc, "real_time_capture", True)
    fog = actors.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0))
    fog.set_folder_path("Lighting")
    try:
        clouds = actors.spawn_actor_from_class(unreal.VolumetricCloud, unreal.Vector(0, 0, 0))
        clouds.set_folder_path("Lighting")
        cloud_material(clouds)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] no volumetric clouds: %s" % e)


def build():
    material()
    if assets.does_asset_exist(MAP):
        assets.delete_asset(MAP)
    levels.new_level(MAP)
    cls = unreal.load_class(None, "/Script/DeadIron.DIProvingGround")
    ground = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0))
    ground.set_actor_label("Proving ground")
    lights()
    # The pad at the south end (flat, height 0): eight starts 2 m apart, facing up the field (-y).
    # Python's Rotator is (roll, pitch, yaw).
    for i in range(8):
        s = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-700.0 + i * 200.0, 7400.0, 97.0), unreal.Rotator(0.0, 0.0, -90.0))
        s.set_actor_label("Start %d" % (i + 1))
        s.set_folder_path("Starts")
    t = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-2500.0, 9000.0, 1200.0), unreal.Rotator(0.0, -15.0, -60.0))
    t.set_actor_label("Title camera")
    t.set_folder_path("Starts")
    t.set_editor_property("player_start_tag", "Title")
    pp = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
    pp.set_actor_label("Post process")
    try_set(pp, "unbound", True)
    levels.save_current_level()
    log("proving ground built and saved to " + MAP)


build()

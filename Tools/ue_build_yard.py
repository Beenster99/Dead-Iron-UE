"""Build the grey-box yard, /Game/Maps/Yard, in the Unreal editor (Stage 0's level).

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_yard.py" -unattended

Safe to run again: it rebuilds the map from scratch. Nothing it makes is tracked in Git (/Content is
ignored); this script is the level's source.

The yard: a 200 m square of field around a 60 x 40 m concrete pad, an open-fronted barn on the pad's
north side, a ramp and loading bank, a row of crates and drums, a truck bay in the barn (the Ranger
stands there) and eight player starts inside the barn (plus one tagged "Title" for the title menu's
camera). Sun, sky atmosphere, sky light, height fog and volumetric clouds, lit by Lumen (no baked lighting).

Z-fighting (Docs/LAYOUT.md): no two visible faces share a plane. The pad stands 5 cm proud of the
field, every block sits on top of what's under it rather than in its face, and walls meet at their
edges with one wall running past the other.

Units: centimetres, x east, y north, z up (Unreal's). The engine cube is 100 cm, pivot at its centre.
"""
import math

import unreal

MAP = "/Game/Maps/Yard"
MAT_DIR = "/Game/Yard/Materials"
CUBE = "/Engine/BasicShapes/Cube.Cube"
CYLINDER = "/Engine/BasicShapes/Cylinder.Cylinder"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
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
    """Set an editor property if this engine version has it; log (don't fail) when it doesn't."""
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001 - an engine version without it
        unreal.log_warning("[DeadIron] couldn't set %s: %s" % (prop, e))
        return False


# ---- Materials -------------------------------------------------------------------------------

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


def base_material():
    """M_GreyBox: a colour parameter, roughness, and a faint 1 m world-aligned grid so distances read."""
    path = MAT_DIR + "/M_GreyBox"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = asset_tools.create_asset("M_GreyBox", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    colour = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -800, 0)
    colour.set_editor_property("parameter_name", "Colour")
    colour.set_editor_property("default_value", unreal.LinearColor(0.5, 0.5, 0.5, 1.0))
    rough = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -800, 300)
    rough.set_editor_property("parameter_name", "Roughness")
    rough.set_editor_property("default_value", 0.8)
    # Grid: frac(world position / 100) near 0 on x or y darkens the colour a little.
    world = mel.create_material_expression(m, unreal.MaterialExpressionWorldPosition, -1400, -300)
    scale = mel.create_material_expression(m, unreal.MaterialExpressionDivide, -1200, -300)
    scale.set_editor_property("const_b", 100.0)
    mel.connect_material_expressions(world, "", scale, "A")
    frac = mel.create_material_expression(m, unreal.MaterialExpressionFrac, -1050, -300)
    mel.connect_material_expressions(scale, "", frac, "")
    mask = mel.create_material_expression(m, unreal.MaterialExpressionComponentMask, -900, -300)
    mask.set_editor_property("r", True)
    mask.set_editor_property("g", True)
    mask.set_editor_property("b", False)
    mel.connect_material_expressions(frac, "", mask, "")
    line = mel.create_material_expression(m, unreal.MaterialExpressionStep, -750, -300)
    line.set_editor_property("const_y", 0.985)   # Step(Y, X): 1 where frac >= 0.985 (a 1.5 cm line)
    mel.connect_material_expressions(mask, "", line, "X")
    any_line = mel.create_material_expression(m, unreal.MaterialExpressionDotProduct, -600, -300)
    ones = mel.create_material_expression(m, unreal.MaterialExpressionConstant2Vector, -750, -150)
    ones.set_editor_property("r", 1.0)
    ones.set_editor_property("g", 1.0)
    mel.connect_material_expressions(line, "", any_line, "A")
    mel.connect_material_expressions(ones, "", any_line, "B")
    sat = mel.create_material_expression(m, unreal.MaterialExpressionSaturate, -450, -300)
    mel.connect_material_expressions(any_line, "", sat, "")
    darken = mel.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -300, 0)
    dark = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -500, 100)
    dark.set_editor_property("const_b", 0.75)
    mel.connect_material_expressions(colour, "", dark, "A")
    mel.connect_material_expressions(colour, "", darken, "A")
    mel.connect_material_expressions(dark, "", darken, "B")
    mel.connect_material_expressions(sat, "", darken, "Alpha")
    mel.connect_material_property(darken, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    _lay_snow(m, 1)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_asset(path)
    return m


def colour_instance(parent, name, rgb, roughness=0.8):
    path = MAT_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mi = asset_tools.create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    mel.set_material_instance_vector_parameter_value(mi, "Colour", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", roughness)
    unreal.EditorAssetLibrary.save_asset(path)
    return mi


# ---- Level -----------------------------------------------------------------------------------

def new_map():
    # The yard is the editor's startup map, so it is open: leave it for a blank map first, or UE 5.8 can't
    # delete it ("An asset already exists at this location") and the new level has no file to save to.
    try:
        unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] no blank map first: %s" % e)
    if unreal.EditorAssetLibrary.does_asset_exist(MAP):
        unreal.EditorAssetLibrary.delete_asset(MAP)
    if not levels.new_level(MAP):
        unreal.log_warning("[DeadIron] new_level(%s) refused: building in a blank map, saved there at the end" % MAP)


def save_map():
    if levels.save_current_level():
        return True
    # (No file behind the level: save the open world to the yard's path.)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    return bool(unreal.EditorLoadingAndSavingUtils.save_map(world, MAP))


def block(label, centre, size, material, mesh_path=CUBE, yaw=0.0, folder="Yard"):
    """A static mesh actor: an engine shape scaled to size (cm), centred at centre (cm)."""
    mesh = unreal.load_asset(mesh_path)
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*centre), unreal.Rotator(0.0, 0.0, yaw))
    a.set_actor_label(label)
    a.set_folder_path(folder)
    smc = a.static_mesh_component
    smc.set_static_mesh(mesh)
    smc.set_world_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    smc.set_material(0, material)
    try_set(smc, "mobility", unreal.ComponentMobility.STATIC)
    return a


def on(top_z, size):
    """The centre z for a block of this size standing on a surface at top_z."""
    return top_z + size[2] / 2.0


def build():
    parent = base_material()
    mats = {
        "field": colour_instance(parent, "MI_Field", (0.16, 0.20, 0.09), 0.95),
        "concrete": colour_instance(parent, "MI_Concrete", (0.42, 0.41, 0.38), 0.85),
        "wall": colour_instance(parent, "MI_Wall", (0.55, 0.52, 0.47)),
        "roof": colour_instance(parent, "MI_Roof", (0.22, 0.24, 0.25), 0.6),
        "timber": colour_instance(parent, "MI_Timber", (0.35, 0.24, 0.14)),
        "crate": colour_instance(parent, "MI_Crate", (0.45, 0.33, 0.18)),
        "drum": colour_instance(parent, "MI_Drum", (0.20, 0.27, 0.12), 0.5),
        "truck": colour_instance(parent, "MI_Truck", (0.24, 0.28, 0.16), 0.55),
        "hivis": colour_instance(parent, "MI_HiVis", (0.95, 0.45, 0.05), 0.6),
    }
    new_map()

    # Field: 200 m square, top at z = 0. The pad stands on it, 5 cm proud (not in its plane).
    block("Field", (0.0, 0.0, on(-50.0, (1, 1, 50.0))), (20000.0, 20000.0, 50.0), mats["field"], folder="Yard/Ground")
    PAD_TOP = 5.0
    block("Pad", (0.0, 0.0, on(-20.0, (1, 1, PAD_TOP + 20.0))), (6000.0, 4000.0, PAD_TOP + 20.0), mats["concrete"], folder="Yard/Ground")

    # Barn: 24 x 12 m, 7 m to the eaves, open to the south, at the pad's north edge. (6 m until 2026-12-01:
    # the person had the roof and walls lifted a metre for the hanging pendants over the hoist's bridge;
    # Tools/shed/make_shed_models.py RAISE, Data/Shed/layout.json's estate shell the same.)
    bx, by, bw, bd, bh, t = 0.0, 1300.0, 2400.0, 1200.0, 700.0, 30.0
    # Back wall runs 2 cm past the side walls at each end, and the side walls run 2 cm into it, so no
    # two faces end in the same plane.
    block("Barn back", (bx, by + bd / 2.0 - t / 2.0, on(PAD_TOP, (1, 1, bh))), (bw + 4.0, t, bh), mats["wall"], folder="Yard/Barn")
    for side, sx in (("west", -1), ("east", 1)):
        block("Barn " + side, (bx + sx * (bw / 2.0 - t / 2.0), by - t / 2.0 + 1.0, on(PAD_TOP, (1, 1, bh))), (t, bd - t + 2.0, bh), mats["wall"], folder="Yard/Barn")
    # Roof: a slab sunk 1 cm onto the walls' tops, overhanging them by 30 cm.
    block("Barn roof", (bx, by, PAD_TOP + bh + 9.0), (bw + 60.0, bd + 60.0, 20.0), mats["roof"], folder="Yard/Barn")
    # Bench along the back wall, standing 2 cm off it.
    block("Bench", (bx - 600.0, by + bd / 2.0 - t - 2.0 - 40.0, on(PAD_TOP, (1, 1, 90.0))), (300.0, 80.0, 90.0), mats["timber"], folder="Yard/Barn")

    # Ramp and loading bank on the pad's east side: a 1.2 m bank, a 1 in 4 ramp up to it.
    bank = (800.0, 1000.0, 120.0)
    block("Loading bank", (2400.0, -800.0, on(PAD_TOP, bank)), bank, mats["concrete"], folder="Yard/Ramp")
    run = 480.0
    slope = math.degrees(math.atan2(120.0, run))
    length = math.hypot(run, 120.0)
    ramp = block("Ramp", (2000.0 - run / 2.0, -800.0, PAD_TOP + 60.0 - 10.0), (length, 400.0, 20.0), mats["concrete"], folder="Yard/Ramp")
    ramp.set_actor_rotation(unreal.Rotator(0.0, slope, 0.0), False)   # Python's Rotator is (roll, pitch, yaw): nose up to the east

    # Crates (1 m and 0.6 m) and fuel drums along the west side, on the pad.
    for i in range(5):
        s = 100.0 if i % 2 == 0 else 60.0
        block("Crate %d" % i, (-2600.0, -1500.0 + i * 160.0, on(PAD_TOP, (1, 1, s))), (s, s, s), mats["crate"], yaw=7.0 * i, folder="Yard/Props")
    for i in range(4):
        block("Drum %d" % i, (-2200.0 + (i % 2) * 70.0, -1500.0 + (i // 2) * 70.0, on(PAD_TOP, (1, 1, 88.0))), (58.0, 58.0, 88.0), mats["drum"], mesh_path=CYLINDER, folder="Yard/Props")
    # One crate stacked on another: it rests on the lower one's top, inset so the sides don't meet.
    block("Crate stacked", (-2600.0, -1500.0, on(PAD_TOP + 100.0, (1, 1, 60.0))), (60.0, 60.0, 60.0), mats["crate"], yaw=20.0, folder="Yard/Props")

    # (Stage 0 stood a truck-sized block of boxes here to walk round. The real Ranger stands in the yard now
    # (UDITruckSubsystem), and the block looked like a second, broken truck beside her: gone.)

    # Hi-vis posts at the pad's corners (to judge distance and scale from the title camera).
    for cx in (-3000.0, 3000.0):
        for cy in (-2000.0, 2000.0):
            block("Post", (cx, cy, on(PAD_TOP, (1, 1, 120.0))), (12.0, 12.0, 120.0), mats["hivis"], mesh_path=CYLINDER, folder="Yard/Props")

    lights()
    starts()
    pp = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
    pp.set_actor_label("Post process")
    try_set(pp, "unbound", True)
    if not save_map():
        unreal.log_error("[DeadIron] the yard was built but NOT saved to %s" % MAP)
    log("yard built and saved to " + MAP)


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


def starts():
    # Inside the barn (24 x 12 m at x 0, y 1300, open to the south): eight starts in two rows of four, 2 m
    # apart, in its west half, standing on the pad (capsule half-height 90 cm, 2 cm spare), facing east to the
    # Ranger. Shed fit-out keeps this floor clear (x -1100 to -350, y 820 to 1200).
    for i in range(8):
        x, y = -1000.0 + (i % 4) * 200.0, 920.0 + (i // 4) * 200.0
        s = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x, y, 5.0 + 92.0), unreal.Rotator(0.0, 0.0, 0.0))
        s.set_actor_label("Start %d" % (i + 1))
        s.set_folder_path("Starts")
    # The truck bay: the Ranger stands here (UDITruckSubsystem, the actor tagged DITruckBay), in the barn's east
    # half, her nose (the bay's +X) south out of its open front. Kept clear: x 0 to 1050, y 820 to 1780.
    bay = actors.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(500.0, 1300.0, 5.0), unreal.Rotator(0.0, 0.0, -90.0))
    bay.set_actor_label("Truck bay")
    bay.set_folder_path("Starts")
    bay.set_editor_property("tags", [unreal.Name("DITruckBay")])
    # The title's camera: high over the pad's south-west corner, looking across the yard.
    t = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-3800.0, -3400.0, 900.0), unreal.Rotator(0.0, -12.0, 40.0))
    t.set_actor_label("Title camera")
    t.set_folder_path("Starts")
    t.set_editor_property("player_start_tag", "Title")


build()

"""The working rear-view mirrors' material (Source/DeadIron/Vehicle/DITruckMirrors, the person's build 26 playtest,
7 Dec 2026), built in the Unreal editor.

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\vehicles\\ue_build_mirror.py" -unattended
(an absolute path). Safe to run again. Nothing it makes is tracked in Git (/Content is ignored); this script is
its source.

  /Game/Vehicles/M_DIMirror
        the picture a mirror's capture took (the texture parameter "View", the scene's light before the camera's
        exposure), shown unlit on the glass, a little darker ("Gain") as silvered glass is. Both sides.

Its last line is "[DeadIron] mirror assets PASS" (or FAILED and why).
"""

import unreal

DIR = "/Game/Vehicles"
NAME = "M_DIMirror"
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
M = unreal.MaterialProperty


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:
        unreal.log_warning("[DeadIron] mirror: couldn't set %s: %s" % (prop, e))
        return False


def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


def build():
    path = DIR + "/" + NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = asset_tools.create_asset(NAME, DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    try_set(m, "two_sided", True)
    tex = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0, parameter_name="View")
    default = unreal.load_asset("/Engine/EngineResources/Black")
    if default:
        try_set(tex, "texture", default)
    gain = expr(m, unreal.MaterialExpressionScalarParameter, -700, 300, parameter_name="Gain", default_value=0.85)
    mul = expr(m, unreal.MaterialExpressionMultiply, -300, 100)
    mel.connect_material_expressions(tex, "RGB", mul, "A")
    mel.connect_material_expressions(gain, "", mul, "B")
    mel.connect_material_property(mul, "", M.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    if mel.get_material_property_input_node(m, M.MP_EMISSIVE_COLOR) is None:
        unreal.log_error("[DeadIron] mirror: M_DIMirror has nothing wired to its emissive")
        return False
    try:
        n = mel.get_statistics(m).get_editor_property("num_pixel_shader_instructions")
        if n <= 0:
            unreal.log_error("[DeadIron] mirror: M_DIMirror doesn't compile (no pixel shader)")
            return False
    except Exception as e:
        unreal.log_warning("[DeadIron] mirror: couldn't read M_DIMirror's statistics (%s)" % e)
    return unreal.EditorAssetLibrary.does_asset_exist(path)


ok = False
try:
    ok = build()
except Exception as e:
    unreal.log_error("[DeadIron] mirror: " + str(e))
unreal.log("[DeadIron] mirror assets " + ("PASS" if ok else "FAILED"))

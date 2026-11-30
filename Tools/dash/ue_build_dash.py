"""The cab dials' material (Source/DeadIron/Dash, Docs/Dash.md), built in the Unreal editor.

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\dash\\ue_build_dash.py" -unattended
(an absolute path). Safe to run again. Nothing it makes is tracked in Git (/Content is ignored); this script is
its source.

  /Game/Dash/M_DIDialFace
        the dials' faces and warning lamps on every truck's dash: the faces' picture is painted in the game
        (Sim/Dash Paint) and handed over as the texture parameter "Face". Masked by the picture's alpha (the
        round faces), both sides. Base colour: the picture times the vertex colour's alpha (how much light
        it takes); emissive: the picture times the vertex colour's rgb times "Glow" (the panel lamps with the
        master switch on, a warning lamp lit).

Its last line is "[DeadIron] dash assets PASS" (or FAILED and why).
"""

import unreal

DASH_DIR = "/Game/Dash"
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
M = unreal.MaterialProperty


def log(msg):
    unreal.log("[DeadIron] dash: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:
        unreal.log_warning("[DeadIron] dash: couldn't set %s: %s" % (prop, e))
        return False


def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


def face_material():
    name = "M_DIDialFace"
    path = DASH_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = asset_tools.create_asset(name, DASH_DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_MASKED)
    try_set(m, "two_sided", True)
    try_set(m, "opacity_mask_clip_value", 0.5)
    tex = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -900, 0, parameter_name="Face")
    default = unreal.load_asset("/Engine/EngineResources/DefaultTexture")
    if default:
        try_set(tex, "texture", default)
    vc = expr(m, unreal.MaterialExpressionVertexColor, -900, 300)
    glow = expr(m, unreal.MaterialExpressionScalarParameter, -900, 450, parameter_name="Glow", default_value=0.0)
    vc_rgb = expr(m, unreal.MaterialExpressionComponentMask, -650, 300, r=True, g=True, b=True, a=False)
    mel.connect_material_expressions(vc, "", vc_rgb, "")
    vc_a = expr(m, unreal.MaterialExpressionComponentMask, -650, 400, r=False, g=False, b=False, a=True)
    mel.connect_material_expressions(vc, "", vc_a, "")
    # Base colour: the picture, as lit as the vertex colour's alpha says.
    base = expr(m, unreal.MaterialExpressionMultiply, -400, 0)
    mel.connect_material_expressions(tex, "RGB", base, "A")
    mel.connect_material_expressions(vc_a, "", base, "B")
    # Emissive: the picture glowing the vertex colour's rgb, times Glow.
    tint = expr(m, unreal.MaterialExpressionMultiply, -400, 200)
    mel.connect_material_expressions(tex, "RGB", tint, "A")
    mel.connect_material_expressions(vc_rgb, "", tint, "B")
    emis = expr(m, unreal.MaterialExpressionMultiply, -200, 250)
    mel.connect_material_expressions(tint, "", emis, "A")
    mel.connect_material_expressions(glow, "", emis, "B")
    mel.connect_material_property(base, "", M.MP_BASE_COLOR)
    mel.connect_material_property(emis, "", M.MP_EMISSIVE_COLOR)
    mel.connect_material_property(tex, "A", M.MP_OPACITY_MASK)
    # (A glass-fronted gauge: a little shine.)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -200, 450, r=0.35), "", M.MP_ROUGHNESS)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("face material at " + path)
    return unreal.EditorAssetLibrary.does_asset_exist(path)


def build():
    ok = True
    try:
        ok = face_material()
    except Exception as e:
        unreal.log_error("[DeadIron] dash: face material failed: %s" % e)
        ok = False
    unreal.log("[DeadIron] dash assets %s" % ("PASS" if ok else "FAILED"))


build()

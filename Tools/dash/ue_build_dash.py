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
    # (The vertex colour's first output is its RGB only: a mask of its alpha on that doesn't compile, and a
    # material that doesn't compile is drawn as the engine's grey checker. Build 9's cab dials were. Its
    # own "A" output is the alpha.)
    # Base colour: the picture, as lit as the vertex colour's alpha says.
    base = expr(m, unreal.MaterialExpressionMultiply, -400, 0)
    mel.connect_material_expressions(tex, "RGB", base, "A")
    mel.connect_material_expressions(vc, "A", base, "B")
    # Emissive: the picture glowing the vertex colour's rgb, times Glow.
    tint = expr(m, unreal.MaterialExpressionMultiply, -400, 200)
    mel.connect_material_expressions(tex, "RGB", tint, "A")
    mel.connect_material_expressions(vc, "", tint, "B")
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
    # Every input it needs wired (a connection that didn't take leaves it unwired, and the faces grey).
    want = {M.MP_BASE_COLOR: "base colour", M.MP_EMISSIVE_COLOR: "emissive", M.MP_OPACITY_MASK: "opacity mask"}
    missing = []
    for prop, name in want.items():
        try:
            if mel.get_material_property_input_node(m, prop) is None:
                missing.append(name)
        except Exception:
            pass
    if missing:
        unreal.log_error("[DeadIron] dash: M_DIDialFace has nothing wired to its " + ", ".join(missing))
        return False
    # And it compiles: a material that doesn't has no shader instructions (and is drawn as the grey checker).
    try:
        stats = mel.get_statistics(m)
        n = stats.get_editor_property("num_pixel_shader_instructions")
        log("face material: %d pixel shader instructions" % n)
        if n <= 0:
            unreal.log_error("[DeadIron] dash: M_DIDialFace doesn't compile (no pixel shader): open it in the editor for the error")
            return False
    except Exception as e:
        unreal.log_warning("[DeadIron] dash: couldn't read M_DIDialFace's statistics (%s)" % e)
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

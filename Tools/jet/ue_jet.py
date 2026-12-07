"""The jets' materials (the sandblaster's, the spray guns', the oil can's and the pressure washer's:
Jet/DIJetFx, Docs/Workshop.md). They were the blast and paint rooms' until the rooms went (1 Dec 2026),
and stay in /Game/Rooms so a PC that has them keeps them. Run in the editor (any time):

    UnrealEditor-Cmd.exe G:\\Dev\\Dead-Iron-UE\\DeadIron.uproject -ExecutePythonScript="G:\\Dev\\Dead-Iron-UE\\Tools\\jet\\ue_jet.py" -unattended

  /Game/Rooms/M_JetStreak   a jet's grit or paint droplets (Jet/DIJetFx, instanced cylinders along their
                            flight): translucent, lit by the shed's lights through the volume, colour from
                            each instance's custom data 0..2 and opacity from 3, soft across its width
  /Game/Rooms/M_JetPuff     dust, overspray mist and water mist (instanced spheres): the same, soft to
                            its rim and faded where it meets a wall or the floor (depth fade), so no hard
                            edge shows
  /Game/Rooms/M_JetCone     the stream itself (the clip's: a soft, misty cone from the nozzle to the work):
                            one cone a jet, faint, thickest through its middle and gone at its edges,
                            churning a little, faded where it meets the work (depth fade); colour and
                            opacity from the parameters Color and Opacity
  /Game/Rooms/M_JetDust     the film of the finest dust under the specks (the same discs a little wider):
                            translucent, soft to its rim, mottled, as thick as the heap's cover (the
                            rim worked out in the world from custom data 4..6, the disc's middle and
                            radius in cm)
  /Game/Rooms/M_JetPile     what comes off the work and lands under it (Workshop/DISprayFx, Sim/Jet/Pile:
                            one flat disc a heap): a fine speckle of 2 mm specks (masked), as many as
                            custom data 3 says, thinning to the disc's rim (custom data 4..6: its
                            middle and radius); colour from custom data 0..2

Ends "[DeadIron] rooms assets PASS" or "[DeadIron] rooms assets FAILED: ...".
"""
import unreal

ROOMS_DIR = "/Game/Rooms"
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
M = unreal.MaterialProperty
problems = []


def log(msg):
    unreal.log("[DeadIron] rooms: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:
        unreal.log_warning("[DeadIron] rooms: couldn't set %s: %s" % (prop, e))
        return False


def enum(cls_name, *names):
    cls = getattr(unreal, cls_name, None)
    for n in names:
        if cls is not None and hasattr(cls, n):
            return getattr(cls, n)
    return None


def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


def custom(m, x, y, code, inputs, out=None):
    c = expr(m, unreal.MaterialExpressionCustom, x, y)
    try_set(c, "code", code)
    try_set(c, "output_type", out or unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    try_set(c, "inputs", ins)
    return c


def jet_material(name, soft_code, depth_fade):
    path = ROOMS_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = asset_tools.create_asset(name, ROOMS_DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mode = enum("TranslucencyLightingMode", "TLM_VOLUMETRIC_NON_DIRECTIONAL", "TLM_VOLUMETRIC_PER_VERTEX_NON_DIRECTIONAL")
    if mode is not None:
        try_set(m, "translucency_lighting_mode", mode)
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "two_sided", False)
    cd = [expr(m, unreal.MaterialExpressionPerInstanceCustomData, -1100, 120 * k, data_index=k) for k in range(4)]
    normal = expr(m, unreal.MaterialExpressionVertexNormalWS, -1100, 520)
    camera = expr(m, unreal.MaterialExpressionCameraVectorWS, -1100, 620)
    c = custom(m, -650, 200, soft_code, ["R", "G", "B", "A", "N", "V"])
    for k, n in enumerate(("R", "G", "B", "A")):
        mel.connect_material_expressions(cd[k], "", c, n)
    mel.connect_material_expressions(normal, "", c, "N")
    mel.connect_material_expressions(camera, "", c, "V")
    rgb = expr(m, unreal.MaterialExpressionComponentMask, -350, 100, r=True, g=True, b=True, a=False)
    mel.connect_material_expressions(c, "", rgb, "")
    a = expr(m, unreal.MaterialExpressionComponentMask, -350, 300, r=False, g=False, b=False, a=True)
    mel.connect_material_expressions(c, "", a, "")
    mel.connect_material_property(rgb, "", M.MP_BASE_COLOR)
    if depth_fade:
        df = expr(m, unreal.MaterialExpressionDepthFade, -150, 320)
        try_set(df, "fade_distance_default", 25.0)
        mel.connect_material_expressions(a, "", df, "Opacity")
        mel.connect_material_property(df, "", M.MP_OPACITY)
    else:
        mel.connect_material_property(a, "", M.MP_OPACITY)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -350, 450, r=0.9), "", M.MP_ROUGHNESS)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        problems.append("%s wasn't saved" % path)
    else:
        log("%s built" % path)


STREAK = "\n".join([
    # A streak is a thin cylinder: solid where you look across its middle, fading to its sides, a little
    # brighter than its colour (grit catches the light).
    "float facing = saturate(abs(dot(normalize(N), normalize(V))));",
    "float soft = facing * (2.0 - facing);",
    "return float4(float3(R, G, B) * 1.15, saturate(A) * soft * 0.9);",
])
PUFF = "\n".join([
    # A puff is a sphere: thick through its middle, nothing at its rim.
    "float facing = saturate(dot(normalize(N), normalize(V)));",
    "float soft = facing * facing * (3.0 - 2.0 * facing);",
    "return float4(float3(R, G, B), saturate(A) * soft);",
])


PILE = "\n".join([
    # Dust and overspray as a fine speckle (the person, 0.9.0: "super fine spray, not great globs"): the
    # floor under the disc cut into squares `speck` cm across (Sim/Jet/Pile.h Speck, checked by
    # SimTest/Jet), a round speck somewhere in each, kept or not by the heap's cover (A), thinning out to
    # the disc's rim. Squares in the world's frame, so neighbouring discs speckle as one.
    "float speck = 0.2;",
    "float2 w = P.xy / speck;",
    "float2 q = floor(w);",
    "float h = frac(sin(dot(q, float2(12.9898, 78.233))) * 43758.5453);",
    "float2 j = frac(sin(float2(dot(q, float2(39.35, 11.13)), dot(q, float2(26.65, 91.71)))) * 24634.6345);",
    "float2 c = q + 0.3 + 0.4 * j;",
    "float dot2 = length(w - c);",
    "float rad = 0.22 + 0.16 * h;",
    # (The rim from the disc's middle and radius in the world, custom data 4..6: the plane's UVs drew build
    # 21's dust as hard squares.)
    "float rim = saturate(length(P.xy - float2(CX, CY)) / max(Rad, 1.0));",
    "float cover = saturate(A) * (1.0 - rim * rim) * (1.0 - rim);",
    "float keep = step(h, cover) * step(dot2, rad);",
    "float shade = 0.8 + 0.4 * frac(h * 7.31);",
    "return float4(float3(R, G, B) * shade, keep);",
])


def pile_material():
    name = "M_JetPile"
    path = ROOMS_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = asset_tools.create_asset(name, ROOMS_DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_MASKED)
    try_set(m, "used_with_instanced_static_meshes", True)
    cd = [expr(m, unreal.MaterialExpressionPerInstanceCustomData, -1100, 120 * k, data_index=k) for k in range(7)]
    wp = expr(m, unreal.MaterialExpressionWorldPosition, -1100, 880)
    c = custom(m, -650, 200, PILE, ["R", "G", "B", "A", "CX", "CY", "Rad", "P"])
    for k, n in enumerate(("R", "G", "B", "A", "CX", "CY", "Rad")):
        mel.connect_material_expressions(cd[k], "", c, n)
    mel.connect_material_expressions(wp, "", c, "P")
    rgb = expr(m, unreal.MaterialExpressionComponentMask, -350, 100, r=True, g=True, b=True, a=False)
    mel.connect_material_expressions(c, "", rgb, "")
    a = expr(m, unreal.MaterialExpressionComponentMask, -350, 300, r=False, g=False, b=False, a=True)
    mel.connect_material_expressions(c, "", a, "")
    mel.connect_material_property(rgb, "", M.MP_BASE_COLOR)
    mel.connect_material_property(a, "", M.MP_OPACITY_MASK)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -350, 450, r=0.95), "", M.MP_ROUGHNESS)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        problems.append("%s wasn't saved" % path)
    else:
        log("%s built" % path)


CONE = "\n".join([
    # Soft to its edge (looking through more of it in its middle), churning a little as the grit or the
    # paint rushes through.
    "float facing = saturate(abs(dot(normalize(N), normalize(V))));",
    "float soft = facing * facing;",
    "float churn = 0.75 + 0.25 * sin(dot(P, float3(0.31, 0.27, 0.23)) + T * 40.0) * sin(dot(P, float3(-0.17, 0.41, 0.13)) - T * 27.0);",
    "return float4(C.rgb, saturate(A) * soft * churn);",
])


DUST = "\n".join([
    # A film, not a sheet: soft to the disc's rim, mottled (in the world's frame, so neighbours mottle
    # as one), never thicker than about half.
    "float rim = saturate(length(P.xy - float2(CX, CY)) / max(Rad, 1.0));",
    "float edge = 1.0 - rim * rim * (3.0 - 2.0 * rim);",
    "float m = 0.65 + 0.35 * sin(P.x * 0.9 + sin(P.y * 0.7)) * sin(P.y * 1.1 + sin(P.x * 0.5));",
    "return float4(float3(R, G, B), saturate(A) * 0.5 * edge * m);",
])


def dust_material():
    name = "M_JetDust"
    path = ROOMS_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = asset_tools.create_asset(name, ROOMS_DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    try_set(m, "used_with_instanced_static_meshes", True)
    cd = [expr(m, unreal.MaterialExpressionPerInstanceCustomData, -1100, 120 * k, data_index=k) for k in range(7)]
    wp = expr(m, unreal.MaterialExpressionWorldPosition, -1100, 880)
    c = custom(m, -650, 200, DUST, ["R", "G", "B", "A", "CX", "CY", "Rad", "P"])
    for k, n in enumerate(("R", "G", "B", "A", "CX", "CY", "Rad")):
        mel.connect_material_expressions(cd[k], "", c, n)
    mel.connect_material_expressions(wp, "", c, "P")
    rgb = expr(m, unreal.MaterialExpressionComponentMask, -350, 100, r=True, g=True, b=True, a=False)
    mel.connect_material_expressions(c, "", rgb, "")
    a = expr(m, unreal.MaterialExpressionComponentMask, -350, 300, r=False, g=False, b=False, a=True)
    mel.connect_material_expressions(c, "", a, "")
    mel.connect_material_property(rgb, "", M.MP_BASE_COLOR)
    mel.connect_material_property(a, "", M.MP_OPACITY)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -350, 450, r=0.95), "", M.MP_ROUGHNESS)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        problems.append("%s wasn't saved" % path)
    else:
        log("%s built" % path)


def cone_material():
    name = "M_JetCone"
    path = ROOMS_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = asset_tools.create_asset(name, ROOMS_DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mode = enum("TranslucencyLightingMode", "TLM_VOLUMETRIC_NON_DIRECTIONAL", "TLM_VOLUMETRIC_PER_VERTEX_NON_DIRECTIONAL")
    if mode is not None:
        try_set(m, "translucency_lighting_mode", mode)
    try_set(m, "two_sided", False)
    col = expr(m, unreal.MaterialExpressionVectorParameter, -1100, 0, parameter_name="Color", default_value=unreal.LinearColor(0.8, 0.75, 0.65, 1))
    op = expr(m, unreal.MaterialExpressionScalarParameter, -1100, 140, parameter_name="Opacity", default_value=0.15)
    normal = expr(m, unreal.MaterialExpressionVertexNormalWS, -1100, 260)
    camera = expr(m, unreal.MaterialExpressionCameraVectorWS, -1100, 360)
    wp = expr(m, unreal.MaterialExpressionWorldPosition, -1100, 460)
    tm = expr(m, unreal.MaterialExpressionTime, -1100, 560)
    c = custom(m, -650, 200, CONE, ["C", "A", "N", "V", "P", "T"])
    for src, n in ((col, "C"), (op, "A"), (normal, "N"), (camera, "V"), (wp, "P"), (tm, "T")):
        mel.connect_material_expressions(src, "", c, n)
    rgb = expr(m, unreal.MaterialExpressionComponentMask, -350, 100, r=True, g=True, b=True, a=False)
    mel.connect_material_expressions(c, "", rgb, "")
    a = expr(m, unreal.MaterialExpressionComponentMask, -350, 300, r=False, g=False, b=False, a=True)
    mel.connect_material_expressions(c, "", a, "")
    mel.connect_material_property(rgb, "", M.MP_BASE_COLOR)
    df = expr(m, unreal.MaterialExpressionDepthFade, -150, 320)
    try_set(df, "fade_distance_default", 12.0)
    mel.connect_material_expressions(a, "", df, "Opacity")
    mel.connect_material_property(df, "", M.MP_OPACITY)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -350, 450, r=0.9), "", M.MP_ROUGHNESS)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        problems.append("%s wasn't saved" % path)
    else:
        log("%s built" % path)


def build():
    unreal.EditorAssetLibrary.make_directory(ROOMS_DIR)
    try:
        dust_material()
    except Exception as e:
        problems.append("M_JetDust: %s" % e)
    try:
        cone_material()
    except Exception as e:
        problems.append("M_JetCone: %s" % e)
    try:
        pile_material()
    except Exception as e:
        problems.append("M_JetPile: %s" % e)
    for name, code, fade in (("M_JetStreak", STREAK, False), ("M_JetPuff", PUFF, True)):
        try:
            jet_material(name, code, fade)
        except Exception as e:
            problems.append("%s: %s" % (name, e))
    if problems:
        for p in problems:
            unreal.log_error("[DeadIron] rooms: " + p)
        unreal.log_error("[DeadIron] rooms assets FAILED: " + "; ".join(problems))
    else:
        unreal.log("[DeadIron] rooms assets PASS")


if __name__ == "__main__":
    build()

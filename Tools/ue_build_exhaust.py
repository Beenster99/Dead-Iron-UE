"""Builds the exhaust's materials (Docs/Exhaust.md). Run in the editor, before packaging:

    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="G:/Dev/Dead-Iron-UE/Tools/ue_build_exhaust.py" -unattended

(an absolute path: a relative one fails). Ends "[DeadIron] exhaust assets PASS" (or FAILED, naming what).

  /Game/Exhaust/M_DIExhaustSmoke
        the puffs of exhaust smoke and radiator steam (UDIExhaustComponent, one instanced mesh of spheres):
        translucent, lit by the translucency volume with the sun's direction (so black smoke reads black
        and grey smoke is lit on its sunny side), soft at the rim, broken up by drifting 3D noise, soft
        where it meets the ground or the truck (depth fade). Each puff's opacity, colour (linear albedo)
        and seed in its instance's custom data 0..4.
  /Game/Exhaust/M_DIHeatHaze
        the shimmer over a hot stack and radiator: refraction only (nothing drawn of itself), rising
        ripples from noise, strongest at the pane's middle and bottom, scaled by the Strength parameter
        (0..1, set every frame from the engine model) and offset by Seed.
  /Game/Exhaust/M_DIExhaustSmokeFx, M_DIHeatHazeFx
        the same two on Niagara sprites: colour and opacity (strength) from the particle's colour, the
        seed from the particle's random.
  /Game/Exhaust/NS_DIExhaust
        the Niagara GPU system that draws them (Puffs, Wisps, Haze): made by the editor code
        UDIFxNiagaraBuilder from Tools/exhaust/niagara_exhaust.hlsl. UDIExhaustComponent draws with it;
        the instanced puffs and the haze panes are only its stand-ins when it is missing.
"""

import unreal

EXHAUST_DIR = "/Game/Exhaust"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
M = unreal.MaterialProperty


def log(msg):
    unreal.log("[DeadIron] exhaust: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] exhaust: couldn't set %s: %s" % (prop, e))
        return False


def enum(cls_name, *names):
    cls = getattr(unreal, cls_name, None)
    for n in names:
        if cls is not None and hasattr(cls, n):
            return getattr(cls, n)
    return None


def new_material(name):
    path = EXHAUST_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    return asset_tools.create_asset(name, EXHAUST_DIR, unreal.Material, unreal.MaterialFactoryNew())


def custom(m, x, y, code, inputs, out):
    c = mel.create_material_expression(m, unreal.MaterialExpressionCustom, x, y)
    try_set(c, "code", code)
    try_set(c, "output_type", out)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    try_set(c, "inputs", ins)
    return c


def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


# Value noise in 3D from eight hashed corners, into a float named `out` (no functions in a Custom node,
# so a loop in its own block, once per use).
def noise(q, out):
    return """
float %(out)s;
{
    float3 nq = %(q)s;
    float3 cell = floor(nq);
    float3 f = frac(nq);
    f = f * f * (3.0 - 2.0 * f);
    float h[8];
    for (int k = 0; k < 8; k++)
    {
        float3 o = float3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
        h[k] = frac(sin(dot(cell + o, float3(127.1, 311.7, 74.7))) * 43758.5453);
    }
    float x0 = lerp(lerp(h[0], h[1], f.x), lerp(h[2], h[3], f.x), f.y);
    float x1 = lerp(lerp(h[4], h[5], f.x), lerp(h[6], h[7], f.x), f.y);
    %(out)s = lerp(x0, x1, f.z);
}
""" % {"q": q, "out": out}


# A puff as a soft billowing sprite: only the sprite's UV, the time and the puff's own numbers go in (no
# world position: a large-world double in a Custom node won't compile, which is what left 0.3.0's puffs
# on the engine's checker-board default).
SMOKE_HLSL = ("""
float2 c = UV - 0.5;
// The pattern turned by the puff's seed, so no two look alike.
float sn = sin(Seed * 6.2831), cs = cos(Seed * 6.2831);
float2 r = float2(c.x * cs - c.y * sn, c.x * sn + c.y * cs);
// A soft round body.
float d = length(c) * 2.0;
float body = saturate(1.0 - d);
body = body * body * (3.0 - 2.0 * body);
// Billows: three octaves of slowly churning noise eat the body away at its edge.
""" + noise("float3(r * 2.6 + Seed * 7.3, T * 0.16 + Seed)", "n1")
    + noise("float3(r * 5.4 + Seed * 3.1 + 11.0, T * 0.28)", "n2")
    + noise("float3(r * 11.0 + Seed * 1.7 + 23.0, T * 0.45)", "n3") + """
float billow = n1 * 0.55 + n2 * 0.3 + n3 * 0.15;
float a = saturate(Op) * saturate(body * (0.45 + 1.25 * billow) - 0.08 * (1.0 - body));
// The thick middles a touch darker than the wisps (light scattered out of them).
float shade = lerp(1.08, 0.82, saturate(body * billow * 1.6));
return float4(float3(R, G, B) * shade, a);
""")


def smoke_material():
    m = new_material("M_DIExhaustSmoke")
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mode = enum("TranslucencyLightingMode", "TLM_VOLUMETRIC_DIRECTIONAL", "TLM_VOLUMETRIC_PER_VERTEX_DIRECTIONAL",
                "TLM_VOLUMETRIC_NON_DIRECTIONAL")
    if mode is not None:
        try_set(m, "translucency_lighting_mode", mode)
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "two_sided", True)
    # (5.8 turns translucent velocity on for new materials: it writes depth, which the depth fade reads.)
    velocity_off = try_set(m, "output_translucent_velocity", False)

    def data(i, y, default):
        return expr(m, unreal.MaterialExpressionPerInstanceCustomData, -1300, y, data_index=i, const_default_value=default)

    ins = {"Op": data(0, 0, 0.5), "R": data(1, 100, 0.46), "G": data(2, 200, 0.46), "B": data(3, 300, 0.47),
           "Seed": data(4, 400, 0.0),
           "UV": expr(m, unreal.MaterialExpressionTextureCoordinate, -1300, 600),
           "T": expr(m, unreal.MaterialExpressionTime, -1300, 800)}
    c = custom(m, -800, 300, SMOKE_HLSL, list(ins.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    for name, e in ins.items():
        mel.connect_material_expressions(e, "", c, name)
    rgb = expr(m, unreal.MaterialExpressionComponentMask, -500, 200, r=True, g=True, b=True, a=False)
    mel.connect_material_expressions(c, "", rgb, "")
    a = expr(m, unreal.MaterialExpressionComponentMask, -500, 400, r=False, g=False, b=False, a=True)
    mel.connect_material_expressions(c, "", a, "")
    mel.connect_material_property(rgb, "", M.MP_BASE_COLOR)
    if velocity_off:
        fade = expr(m, unreal.MaterialExpressionDepthFade, -250, 400)
        try_set(fade, "fade_distance_default", 40.0)
        mel.connect_material_expressions(a, "", fade, "Opacity")
        mel.connect_material_property(fade, "", M.MP_OPACITY)
    else:
        mel.connect_material_property(a, "", M.MP_OPACITY)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -250, 550, r=1.0), "", M.MP_ROUGHNESS)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -250, 620, r=0.0), "", M.MP_SPECULAR)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("M_DIExhaustSmoke made (depth fade %s)" % ("on" if velocity_off else "off"))
    return m


HAZE_HLSL = ("""
// Fine, quick shimmer rising off the hot metal (the person, build 26: "not very subtle"; their reference, a
// jet's exhaust, is a fine fast ripple close behind the outlet that fades out quickly). Small ripples moving
// fast up the pane (its X runs up from the hot metal), a finer octave over them, two fields for the two
// directions of the bend.
""" + noise("float3(UV.y * 22.0, UV.x * 14.0 - T * 6.5, Seed + T * 0.9)", "nx")
    + noise("float3(UV.y * 22.0 + 7.3, UV.x * 14.0 - T * 6.5 + 3.1, Seed * 1.3 + T * 0.9)", "ny")
    + noise("float3(UV.y * 47.0 + 2.1, UV.x * 31.0 - T * 9.0, Seed * 0.7 + T * 1.7)", "fx")
    + noise("float3(UV.y * 47.0 + 5.9, UV.x * 31.0 - T * 9.0 + 1.7, Seed * 0.9 + T * 1.7)", "fy") + """
// Nothing at the pane's sides; strongest just over the metal and gone well before its top.
float side = sin(3.14159 * saturate(UV.y));
float rise = saturate(UV.x * 8.0) * pow(saturate(1.0 - UV.x), 2.5);
float amount = 0.16 * saturate(Strength) * side * side * rise;
return float3(((nx - 0.5) + 0.6 * (fx - 0.5)) * amount, ((ny - 0.5) + 0.6 * (fy - 0.5)) * amount, 1.0);
""")


def haze_material():
    m = new_material("M_DIHeatHaze")
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    try_set(m, "two_sided", True)
    try_set(m, "output_translucent_velocity", False)
    method = enum("RefractionMode", "RM_PIXEL_NORMAL_OFFSET")
    if method is not None:
        if not try_set(m, "refraction_method", method):
            try_set(m, "refraction_mode", method)
    lighting = enum("TranslucencyLightingMode", "TLM_SURFACE", "TLM_VOLUMETRIC_NON_DIRECTIONAL")
    if lighting is not None:
        try_set(m, "translucency_lighting_mode", lighting)
    strength = expr(m, unreal.MaterialExpressionScalarParameter, -1300, 0, parameter_name="Strength", default_value=0.0)
    seed = expr(m, unreal.MaterialExpressionScalarParameter, -1300, 100, parameter_name="Seed", default_value=0.0)
    ins = {"UV": expr(m, unreal.MaterialExpressionTextureCoordinate, -1300, 200),
           "T": expr(m, unreal.MaterialExpressionTime, -1300, 300),
           "Strength": strength, "Seed": seed}
    c = custom(m, -800, 200, HAZE_HLSL, list(ins.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    for name, e in ins.items():
        mel.connect_material_expressions(e, "", c, name)
    norm = expr(m, unreal.MaterialExpressionNormalize, -500, 200)
    mel.connect_material_expressions(c, "", norm, "")
    mel.connect_material_property(norm, "", M.MP_NORMAL)
    # Refraction strength: 1 bends nothing.
    refr = expr(m, unreal.MaterialExpressionAdd, -500, 400, const_a=1.0)
    k = expr(m, unreal.MaterialExpressionMultiply, -700, 400, const_b=0.12)
    mel.connect_material_expressions(strength, "", k, "A")
    mel.connect_material_expressions(k, "", refr, "B")
    mel.connect_material_property(refr, "", M.MP_REFRACTION)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -500, 550, r=0.0), "", M.MP_OPACITY)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -500, 620, r=0.0), "", M.MP_BASE_COLOR)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -500, 690, r=0.0), "", M.MP_SPECULAR)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("M_DIHeatHaze made (refraction %s)" % ("pixel normal offset" if method is not None else "engine default"))
    return m


def smoke_fx_material():
    """M_DIExhaustSmokeFx: the same puff on a Niagara sprite (NS_DIExhaust's Puffs and Wisps): its colour and
    opacity from the particle's colour, its seed from the particle's random."""
    m = new_material("M_DIExhaustSmokeFx")
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mode = enum("TranslucencyLightingMode", "TLM_VOLUMETRIC_DIRECTIONAL", "TLM_VOLUMETRIC_PER_VERTEX_DIRECTIONAL",
                "TLM_VOLUMETRIC_NON_DIRECTIONAL")
    if mode is not None:
        try_set(m, "translucency_lighting_mode", mode)
    try_set(m, "used_with_niagara_sprites", True)
    try_set(m, "two_sided", True)
    velocity_off = try_set(m, "output_translucent_velocity", False)
    pc = expr(m, unreal.MaterialExpressionParticleColor, -1500, 100)
    ins = {"Op": (pc, "A"), "R": (pc, "R"), "G": (pc, "G"), "B": (pc, "B"),
           "Seed": (expr(m, unreal.MaterialExpressionParticleRandom, -1300, 400), ""),
           "UV": (expr(m, unreal.MaterialExpressionTextureCoordinate, -1300, 600), ""),
           "T": (expr(m, unreal.MaterialExpressionTime, -1300, 800), "")}
    # Wispier than the instanced puff's, inside as well as at its edge: the billows warp where the body is
    # looked up (so its outline curls, never a circle), and the smoke is a threshold of the billows, the
    # body only raising it: thin smoke breaks into torn strands with clear air between, and even a thick
    # curl keeps holes, and none is more than 0.6 opaque of itself. (Eaten away only at its edge and each
    # opaque in its middle, a dense black plume of many curls stacked up into one
    # solid dark lump: the person: "the exhaust smoke looked like a round ball".) Its thick middles darker
    # and its strands paler, so a dense plume shows its rolls.
    code = SMOKE_HLSL.replace(
        "float d = length(c) * 2.0;",
        noise("float3(c * 3.1 + Seed * 5.9 + 41.0, T * 0.2 + Seed * 2.0)", "w1")
        + noise("float3(c * 3.1 + Seed * 4.3 + 57.0, T * 0.2 + Seed * 3.0)", "w2")
        + "float d = length(c + (float2(w1, w2) - 0.5) * 0.34) * 2.0;")
    code = code.replace(
        "float a = saturate(Op) * saturate(body * (0.45 + 1.25 * billow) - 0.08 * (1.0 - body));",
        "float a = saturate(Op) * 0.6 * smoothstep(0.6 - 0.3 * body, 0.78 - 0.18 * body, billow) * saturate(body * 3.0);")
    code = code.replace(
        "float shade = lerp(1.08, 0.82, saturate(body * billow * 1.6));",
        "float shade = lerp(1.2, 0.7, saturate(body * billow * 1.8));")
    assert code.count("w1") >= 2 and "0.6 * smoothstep(0.6" in code and "lerp(1.2, 0.7" in code
    c = custom(m, -800, 300, code, list(ins.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    for name, (e, out) in ins.items():
        mel.connect_material_expressions(e, out, c, name)
    rgb = expr(m, unreal.MaterialExpressionComponentMask, -500, 200, r=True, g=True, b=True, a=False)
    mel.connect_material_expressions(c, "", rgb, "")
    a = expr(m, unreal.MaterialExpressionComponentMask, -500, 400, r=False, g=False, b=False, a=True)
    mel.connect_material_expressions(c, "", a, "")
    mel.connect_material_property(rgb, "", M.MP_BASE_COLOR)
    if velocity_off:
        fade = expr(m, unreal.MaterialExpressionDepthFade, -250, 400)
        try_set(fade, "fade_distance_default", 40.0)
        mel.connect_material_expressions(a, "", fade, "Opacity")
        mel.connect_material_property(fade, "", M.MP_OPACITY)
    else:
        mel.connect_material_property(a, "", M.MP_OPACITY)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -250, 550, r=1.0), "", M.MP_ROUGHNESS)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -250, 620, r=0.0), "", M.MP_SPECULAR)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("M_DIExhaustSmokeFx made")
    return m


def haze_fx_material():
    """M_DIHeatHazeFx: the shimmer on a Niagara sprite (NS_DIExhaust's Haze), standing up (custom alignment):
    its strength from the particle colour's alpha, its seed from the particle's random. The sprite's v runs
    down it, so the pane's "up" is 1 - v."""
    m = new_material("M_DIHeatHazeFx")
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    try_set(m, "two_sided", True)
    try_set(m, "used_with_niagara_sprites", True)
    try_set(m, "output_translucent_velocity", False)
    method = enum("RefractionMode", "RM_PIXEL_NORMAL_OFFSET")
    if method is not None:
        if not try_set(m, "refraction_method", method):
            try_set(m, "refraction_mode", method)
    lighting = enum("TranslucencyLightingMode", "TLM_SURFACE", "TLM_VOLUMETRIC_NON_DIRECTIONAL")
    if lighting is not None:
        try_set(m, "translucency_lighting_mode", lighting)
    pc = expr(m, unreal.MaterialExpressionParticleColor, -1500, 0)
    seed = expr(m, unreal.MaterialExpressionMultiply, -1300, 100, const_b=10.0)
    mel.connect_material_expressions(expr(m, unreal.MaterialExpressionParticleRandom, -1500, 100), "", seed, "A")
    ins = {"UV": (expr(m, unreal.MaterialExpressionTextureCoordinate, -1300, 200), ""),
           "T": (expr(m, unreal.MaterialExpressionTime, -1300, 300), ""),
           "Strength": (pc, "A"), "Seed": (seed, "")}
    # (The pane's UV turned for a sprite: x up from the bottom, y across.) A blob, not a column: soft all round.
    code = "UV = float2(1.0 - UV.y, UV.x);\n" + HAZE_HLSL.replace(
        "float rise = saturate(UV.x * 8.0) * pow(saturate(1.0 - UV.x), 2.5);",
        "float rise = sin(3.14159 * saturate(UV.x)); rise *= rise;")
    c = custom(m, -800, 200, code, list(ins.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    for name, (e, out) in ins.items():
        mel.connect_material_expressions(e, out, c, name)
    norm = expr(m, unreal.MaterialExpressionNormalize, -500, 200)
    mel.connect_material_expressions(c, "", norm, "")
    mel.connect_material_property(norm, "", M.MP_NORMAL)
    refr = expr(m, unreal.MaterialExpressionAdd, -500, 400, const_a=1.0)
    k = expr(m, unreal.MaterialExpressionMultiply, -700, 400, const_b=0.12)
    mel.connect_material_expressions(pc, "A", k, "A")
    mel.connect_material_expressions(k, "", refr, "B")
    mel.connect_material_property(refr, "", M.MP_REFRACTION)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -500, 550, r=0.0), "", M.MP_OPACITY)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -500, 620, r=0.0), "", M.MP_BASE_COLOR)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -500, 690, r=0.0), "", M.MP_SPECULAR)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("M_DIHeatHazeFx made")
    return m


def exhaust_niagara():
    """NS_DIExhaust: made by the game's editor code (Source/DeadIron/Fx/DIFxNiagaraBuilder.cpp) from
    Tools/exhaust/niagara_exhaust.hlsl, after M_DIExhaustSmokeFx and M_DIHeatHazeFx."""
    builder = getattr(unreal, "DIFxNiagaraBuilder", None)
    if builder is None:
        unreal.log_error("[DeadIron] exhaust: no DIFxNiagaraBuilder (build the editor first)")
        return None
    err = builder.build_exhaust_niagara()
    if err:
        unreal.log_error("[DeadIron] exhaust: NS_DIExhaust: " + err)
        return None
    log("NS_DIExhaust made")
    return True


def build():
    made = {}
    for name, fn in (("M_DIExhaustSmoke", smoke_material), ("M_DIHeatHaze", haze_material),
                     ("M_DIExhaustSmokeFx", smoke_fx_material), ("M_DIHeatHazeFx", haze_fx_material),
                     ("NS_DIExhaust", exhaust_niagara)):
        try:
            made[name] = fn() is not None
        except Exception as e:  # noqa: BLE001
            unreal.log_error("[DeadIron] exhaust: %s failed: %s" % (name, e))
            made[name] = False
    bad = [k for k, v in made.items() if not v]
    unreal.log("[DeadIron] exhaust assets %s" % ("PASS" if not bad else "FAILED: " + ", ".join(bad)))


build()

"""The leaks' own material (Docs/Leaks.md "How it looks"; Leak/DILeakSubsystem draws with it).

    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\leak\\ue_build_leak_look.py"

(an ABSOLUTE path; run any time after the project compiles; safe to run again). Nothing it makes is
tracked in Git (/Content is ignored); this script is its source. Makes:

  /Game/Leak/M_DILeakFluid
        every fluid's puddles and drops (one instanced mesh per fluid for each): translucent, lit per
        pixel so it shines like a wet floor (its shine faded with its opacity, so it never glows white past
        its edge), ALLOWED ON INSTANCED MESHES (without that a cooked game
        draws the engine's grey checker: 0.10.0's diesel pool in the shed). Parameters, set from
        Data/Leaks/leaks.json by the game:
          Color      the fluid's colour (linear)
          Opacity    how much of the floor it hides (oil near 1, water a little)
          Roughness  wet and glossy, low
          Sheen      0..1 the rainbow film on top, seen in its reflection in thin swirled bands (diesel
                     strongest, old oil some, coolant and water none)
          Rim        1 on a puddle: the disc fades out at a wavy edge, so it soaks into the floor rather
                     than sitting on it as a hard ellipse; 0 on a drop (a round bead)

Ends "[DeadIron] leak look PASS" (or FAILED with why).
"""
import unreal

DIR = "/Game/Leak"
NAME = "M_DILeakFluid"
mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty
ok = True


def log(msg):
    unreal.log("[DeadIron] leak look: " + msg)


def fail(msg):
    global ok
    ok = False
    unreal.log_error("[DeadIron] leak look: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] leak look: couldn't set %s: %s" % (prop, e))
        return False


def fresh(name):
    path = DIR + "/" + name
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    return asset_tools.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())


def node(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


def scalar(m, name, x, y, v):
    return node(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=float(v))


def custom(m, x, y, code, inputs, out):
    c = node(m, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", out)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


# Two octaves of value noise over the floor (world cm): where the film is thicker or thinner. x is the
# broad swirl, y the finer one.
NOISE = """
float2 res = 0;
float scales[2] = { 0.045, 0.16 };
[unroll] for (int o = 0; o < 2; o++)
{
    float2 p = W.xy * scales[o] + o * 17.3;
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = frac(sin(dot(i, float2(127.1, 311.7))) * 43758.5453);
    float b = frac(sin(dot(i + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);
    float c = frac(sin(dot(i + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);
    float d = frac(sin(dot(i + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);
    float n = lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
    if (o == 0) res.x = n; else res.y = n;
}
return res;
"""

# The colour: the fluid's own, barely changed. The film is drawn in its REFLECTION (Metallic below), not
# as paint on top: build 23's diesel showed the film as a milky grey veil over the floor. A film's colour
# turns with its thickness (fine swirled bands, the noise) and the angle it is seen at.
FILM = """
float facing = saturate(dot(normalize(N), normalize(V)));
float t = Nz.x * 2.6 + Nz.y * 1.3 + (1.0 - facing) * 0.8;
return 0.5 + 0.5 * cos(6.28318 * (t * 1.6 + float3(0.0, 0.33, 0.67)));
"""

# Where the film shows: only in thin bands and patches, never the whole pool (0..1, times Sheen).
FILM_AMOUNT = """
float bands = smoothstep(0.35, 0.75, Nz.y) * (0.5 + 0.5 * sin(Nz.x * 18.0));
return saturate(Sheen) * bands;
"""

COLOUR = """
return lerp(C, Film * 0.25, Amt * 0.35);
"""

# How much floor it hides: its opacity, faded out over the last third of a puddle's disc to a wavy edge
# (the engine's cylinder is 100 across: its rim is at 50 from the middle).
OPACITY = """
float r = length(L.xy) / 50.0;
float edge = 0.62 + 0.16 * (Nz.x - 0.5) + 0.08 * (Nz.y - 0.5);
float keep = 1.0 - saturate(Rim) * smoothstep(edge, 1.0, r);
float body = 0.85 + 0.15 * Nz.x;
return saturate(Op * keep * lerp(1.0, body, saturate(Rim)));
"""

# Its shine, faded with its opacity. Lit per pixel, a translucent surface's specular is NOT faded by its
# opacity, so build 23's pool showed a soft white glow wider than the puddle itself (the shed's bright
# reflection over the whole disc, out past its faded edge). x: Specular, y: Metallic (the film's tint).
SHINE = """
float o = saturate(O);
return float2(0.5 * o * o, saturate(Amt * 0.6) * o);
"""


def build():
    m = fresh(NAME)
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    try:
        m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] leak look: translucency lighting: %s" % e)
    try_set(m, "shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    # THE FIX: the game draws it on instanced meshes. A cooked game can't add this usage itself.
    if not try_set(m, "used_with_instanced_static_meshes", True):
        fail("couldn't allow it on instanced meshes: the packaged game would draw the checker")

    colour = node(m, unreal.MaterialExpressionVectorParameter, -1400, -300, parameter_name="Color",
                  default_value=unreal.LinearColor(0.03, 0.025, 0.018, 1.0))
    opacity = scalar(m, "Opacity", -1400, 200, 0.6)
    rough = scalar(m, "Roughness", -1400, 0, 0.03)
    sheen = scalar(m, "Sheen", -1400, -150, 0.0)
    rim = scalar(m, "Rim", -1400, 300, 1.0)
    world = node(m, unreal.MaterialExpressionWorldPosition, -1800, -500)
    local = node(m, unreal.MaterialExpressionLocalPosition, -1800, 400)
    normal = node(m, unreal.MaterialExpressionVertexNormalWS, -1800, -650)
    view = node(m, unreal.MaterialExpressionCameraVectorWS, -1800, -750)

    noise = custom(m, -1100, -500, NOISE, ["W"], unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    mel.connect_material_expressions(world, "", noise, "W")

    film = custom(m, -1000, -800, FILM, ["Nz", "N", "V"], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    mel.connect_material_expressions(noise, "", film, "Nz")
    mel.connect_material_expressions(normal, "", film, "N")
    mel.connect_material_expressions(view, "", film, "V")
    amt = custom(m, -1000, -650, FILM_AMOUNT, ["Sheen", "Nz"], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    mel.connect_material_expressions(sheen, "", amt, "Sheen")
    mel.connect_material_expressions(noise, "", amt, "Nz")

    col = custom(m, -700, -300, COLOUR, ["C", "Film", "Amt"], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    mel.connect_material_expressions(colour, "", col, "C")
    mel.connect_material_expressions(film, "", col, "Film")
    mel.connect_material_expressions(amt, "", col, "Amt")
    mel.connect_material_property(col, "", P.MP_BASE_COLOR)

    op = custom(m, -700, 200, OPACITY, ["Op", "Rim", "Nz", "L"], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    mel.connect_material_expressions(opacity, "", op, "Op")
    mel.connect_material_expressions(rim, "", op, "Rim")
    mel.connect_material_expressions(noise, "", op, "Nz")
    mel.connect_material_expressions(local, "", op, "L")
    mel.connect_material_property(op, "", P.MP_OPACITY)

    shine = custom(m, -500, 100, SHINE, ["O", "Amt"], unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    mel.connect_material_expressions(op, "", shine, "O")
    mel.connect_material_expressions(amt, "", shine, "Amt")
    spec = node(m, unreal.MaterialExpressionComponentMask, -300, 80, r=True, g=False, b=False, a=False)
    metal = node(m, unreal.MaterialExpressionComponentMask, -300, 0, r=False, g=True, b=False, a=False)
    mel.connect_material_expressions(shine, "", spec, "")
    mel.connect_material_expressions(shine, "", metal, "")
    mel.connect_material_property(rough, "", P.MP_ROUGHNESS)
    mel.connect_material_property(metal, "", P.MP_METALLIC)
    mel.connect_material_property(spec, "", P.MP_SPECULAR)

    mel.recompile_material(m)
    assets.save_loaded_asset(m)

    path = DIR + "/" + NAME
    if not assets.does_asset_exist(path):
        fail("%s was not made" % path)
        return
    got = unreal.load_asset(path)
    if not got.get_editor_property("used_with_instanced_static_meshes"):
        fail("%s isn't allowed on instanced meshes" % path)
    try:
        st = mel.get_statistics(got)
        if st.get_editor_property("num_pixel_shader_instructions") <= 0:
            fail("%s doesn't compile (it would draw the checker)" % path)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] leak look: couldn't read the shader statistics: %s" % e)
    log("%s built" % path)


try:
    build()
except Exception as e:  # noqa: BLE001
    fail(str(e))
unreal.log("[DeadIron] leak look PASS" if ok else "[DeadIron] leak look FAILED")

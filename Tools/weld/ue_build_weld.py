"""The welded plates' and beads' looks in Unreal (Docs/Weld.md), built in the editor.

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\weld\\ue_build_weld.py" -unattended
Safe to run again: each material's graph is rebuilt in place. Nothing it makes is tracked in Git; this script is
their source. Runs after the surfaces builder (it uses the library's blasted steel, /Game/Vehicles/Surfaces).

  /Game/Weld/M_DIWeldPlate
        a steel patch plate (Sim/Weld/Drape.h PlateOf, drawn by Condition/DIConditionLook): blasted steel at its
        true size (UV0 in metres), or the panel's coat once painted over (vertex colour rgb the coat, a 1)
  /Game/Weld/M_DIWeldBead
        a weld bead (Drape.h BeadOf): UV0.x metres along it, UV0.y across it (-1..1 its crown, out to +-2.4 the heat
        tint), UV1.x when its run was laid (s, on the clock of the scalar Now). The ripples' colour follows the
        geometry's (RipplePitch, the same chevrons), grey steel on the crown, straw to blue to grey either side
        (the weld_bead surface's stops, Tools/surfaces/make_library.py). Heat: Now - laid is the run's age; white-
        orange when laid, dull red by GlowSeconds, cold by CoolSeconds (weld.json bead), glowing as a black body
        (EmissiveStrength) and dark with oxide while hot. Painted over, the coat.

The person, 14 Dec 2026: "The welds should appear as a weld does in 'ripples' (see pic) and continue to glow red
with heat and then cool through to a natural colour."

Its log lines start "[DeadIron] weld:"; the last is "DI WELD LOOKS DONE".
"""
import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
DIR = "/Game/Weld"
SURF = "/Game/Vehicles/Surfaces"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
M = unreal.MaterialProperty


def log(msg):
    unreal.log("[DeadIron] weld: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] weld: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:
        warn("couldn't set %s: %s" % (prop, e))
        return False


def material(name):
    path = DIR + "/" + name
    if eal.does_asset_exist(path):
        m = unreal.load_asset(path)
        if isinstance(m, unreal.Material):
            mel.delete_all_material_expressions(m)
            return m
        eal.delete_asset(path)
    return asset_tools.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())


class Graph:
    def __init__(self, m):
        self.m = m

    def node(self, cls, x, y, **props):
        e = mel.create_material_expression(self.m, cls, x, y)
        for k, v in props.items():
            try_set(e, k, v)
        return e

    def link(self, a, b, pin="", out=""):
        if not mel.connect_material_expressions(a, out, b, pin):
            warn("%s: couldn't wire %s" % (self.m.get_name(), pin or "?"))

    def num(self, name, x, y, v):
        return self.node(unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)

    def mask(self, src, x, y, r=False, g=False, b=False, a=False):
        e = self.node(unreal.MaterialExpressionComponentMask, x, y, r=r, g=g, b=b, a=a)
        self.link(src, e)
        return e

    def vertex_colour(self, x, y):
        """The vertex colour as rgba (the node's own first output is only rgb)."""
        v = self.node(unreal.MaterialExpressionVertexColor, x, y)
        e = self.node(unreal.MaterialExpressionAppendVector, x + 150, y)
        self.link(v, e, "A")
        self.link(v, e, "B", "A")
        return e

    def custom(self, code, inputs, x, y, out):
        c = self.node(unreal.MaterialExpressionCustom, x, y)
        try_set(c, "code", code)
        try_set(c, "output_type", out)
        ins = []
        for n, _ in inputs:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", n)
            ins.append(ci)
        try_set(c, "inputs", ins)
        for n, (e, pin) in inputs:
            self.link(e, c, n, pin)
        return c

    def sample(self, name, path, uv, kind, x, y):
        st = {"color": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
              "normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL}.get(
                  kind, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        e = self.node(unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name, sampler_type=st,
                      sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        tex = unreal.load_asset(path) if eal.does_asset_exist(path) else None
        if tex:
            try_set(e, "texture", tex)
        else:
            warn("%s missing (run Tools/surfaces/ue_build_surfaces.py first): plain steel" % path)
        self.link(uv, e, "UVs")
        return e, tex is not None


broken = []


def finish(m):
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    # (A material that failed to compile draws the default checker in the game. Needs graphics: not with -nullrhi.)
    if mel.get_statistics(m).get_editor_property("num_pixel_shader_instructions") <= 0:
        broken.append(m.get_name())


F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1

# The bead's colour across it: the crown's grey steel with the ripples brighter on their crests, and either side the
# heat tint's stops (make_library.py weld_bead, as linear colours).
BEAD_COMMON = r"""
float at = abs(T);
float rip = pow(0.5 + 0.5 * cos(6.2831853 * S / max(Pitch, 1e-4) + 2.2 * T * T), 3.0);
float on = 1.0 - smoothstep(0.92, 1.08, at);
float d = saturate((at - 1.0) / 1.4);
float3 c0 = float3(0.048, 0.042, 0.038), c1 = float3(0.042, 0.051, 0.080), c2 = float3(0.074, 0.051, 0.065);
float3 c3 = float3(0.156, 0.102, 0.058), c4 = float3(0.332, 0.287, 0.188), c5 = float3(0.323, 0.314, 0.296);
float3 tint = lerp(c0, c1, smoothstep(0.0, 0.18, d));
tint = lerp(tint, c2, smoothstep(0.18, 0.32, d));
tint = lerp(tint, c3, smoothstep(0.32, 0.5, d));
tint = lerp(tint, c4, smoothstep(0.5, 0.72, d));
tint = lerp(tint, c5, smoothstep(0.72, 1.0, d));
float3 crown = lerp(float3(0.270, 0.258, 0.235), float3(0.509, 0.491, 0.456), rip * 0.6 + 0.2);
float age = Now - Laid;
float heat = saturate(1.0 - age / max(Cool, 0.1));
"""

BEAD_BASE = BEAD_COMMON + r"""
float3 c = lerp(tint, crown, on);
// Hot: dark with fresh oxide under the glow.
c = lerp(c, float3(0.015, 0.012, 0.01), saturate(heat * 1.4) * 0.85);
return lerp(c, Coat.rgb, Coat.a);
"""

BEAD_ROUGH = BEAD_COMMON + r"""
float r = lerp(0.5, 0.42 + 0.2 * (1.0 - rip), on);
return lerp(r, 0.45, Coat.a);
"""

BEAD_METAL = BEAD_COMMON + r"""
return lerp(lerp(0.3, 1.0, on), 0.0, Coat.a);
"""

# The glow: a black body cooling from about 1600 K (white-orange) when laid to 900 K (dull red) by Glow, out by
# Cool. Its colour from the temperature (a fit to the Planckian locus), its brightness rising steeply with it.
BEAD_EMIT = BEAD_COMMON + r"""
if (age < 0.0 || Coat.a > 0.5) return float3(0, 0, 0);
float k = age < Glow ? lerp(1600.0, 900.0, age / max(Glow, 0.1)) : lerp(900.0, 620.0, saturate((age - Glow) / max(Cool - Glow, 0.1)));
float t = k / 100.0;
float3 col;
col.r = 1.0;
col.g = saturate((0.39008157876901960784 * log(max(t, 1.0)) - 0.63184144378862745098));
col.b = t < 19.0 ? 0.0 : saturate(0.54320678911019607843 * log(t - 10.0) - 1.19625408914);
col = pow(col, 2.2);
float bright = pow(saturate((k - 620.0) / 980.0), 3.0) * Strength;
// The crown glows most; the tinted metal beside it a little (it was hot too).
return col * bright * lerp(0.3, 1.0, on);
"""


def bead_material():
    m = material("M_DIWeldBead")
    try_set(m, "used_with_nanite", False)
    g = Graph(m)
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate, -1400, 0, coordinate_index=0)
    uv1 = g.node(unreal.MaterialExpressionTextureCoordinate, -1400, 200, coordinate_index=1)
    s = g.mask(uv0, -1200, 0, r=True)
    t = g.mask(uv0, -1200, 80, g=True)
    laid = g.mask(uv1, -1200, 200, r=True)
    vc = g.vertex_colour(-1400, 400)
    now = g.num("Now", -1400, 600, -1000.0)
    glow = g.num("GlowSeconds", -1400, 680, 6.0)
    cool = g.num("CoolSeconds", -1400, 760, 30.0)
    pitch = g.num("RipplePitch", -1400, 840, 0.0035)
    strength = g.num("EmissiveStrength", -1400, 920, 60.0)
    ins = [("S", (s, "")), ("T", (t, "")), ("Laid", (laid, "")), ("Coat", (vc, "")), ("Now", (now, "")),
           ("Glow", (glow, "")), ("Cool", (cool, "")), ("Pitch", (pitch, ""))]
    base = g.custom(BEAD_BASE, ins, -700, 0, F3)
    rough = g.custom(BEAD_ROUGH, ins, -700, 200, F1)
    metal = g.custom(BEAD_METAL, ins, -700, 400, F1)
    emit = g.custom(BEAD_EMIT, ins + [("Strength", (strength, ""))], -700, 600, F3)
    mel.connect_material_property(base, "", M.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", M.MP_ROUGHNESS)
    mel.connect_material_property(metal, "", M.MP_METALLIC)
    mel.connect_material_property(emit, "", M.MP_EMISSIVE_COLOR)
    finish(m)
    return m


PLATE_BASE = r"""
return lerp(Steel, Coat.rgb, Coat.a);
"""


def plate_material():
    m = material("M_DIWeldPlate")
    g = Graph(m)
    uv0 = g.node(unreal.MaterialExpressionTextureCoordinate, -1600, 0, coordinate_index=0)
    per = g.node(unreal.MaterialExpressionDivide, -1400, 0)
    g.link(uv0, per, "A")
    g.link(g.num("TileMetres", -1600, 120, 0.12), per, "B")    # steel_blasted's tile (Data/Surfaces/library.json)
    col, ok_c = g.sample("Color", SURF + "/T_steel_blasted_C", per, "color", -1100, 0)
    armh, ok_a = g.sample("ARMH", SURF + "/T_steel_blasted_ARMH", per, "data", -1100, 250)
    nrm, ok_n = g.sample("Normal", SURF + "/T_steel_blasted_N", per, "normal", -1100, 500)
    vc = g.vertex_colour(-1100, 750)
    steel = g.mask(col, -850, 0, r=True, g=True, b=True) if ok_c else g.node(
        unreal.MaterialExpressionConstant3Vector, -850, 0, constant=unreal.LinearColor(0.33, 0.34, 0.35, 1))
    base = g.custom(PLATE_BASE, [("Steel", (steel, "")), ("Coat", (vc, ""))], -600, 0, F3)
    mel.connect_material_property(base, "", M.MP_BASE_COLOR)
    alpha = g.mask(vc, -850, 800, a=True)
    if ok_a:
        r = g.mask(armh, -850, 250, g=True)
        lr = g.node(unreal.MaterialExpressionLinearInterpolate, -600, 250, const_b=0.45)
        g.link(r, lr, "A")
        g.link(alpha, lr, "Alpha")
        mel.connect_material_property(lr, "", M.MP_ROUGHNESS)
        mt = g.mask(armh, -850, 330, b=True)
        lm = g.node(unreal.MaterialExpressionLinearInterpolate, -600, 330, const_b=0.0)
        g.link(mt, lm, "A")
        g.link(alpha, lm, "Alpha")
        mel.connect_material_property(lm, "", M.MP_METALLIC)
        mel.connect_material_property(g.mask(armh, -850, 410, r=True), "", M.MP_AMBIENT_OCCLUSION)
    if ok_n:
        mel.connect_material_property(nrm, "", M.MP_NORMAL)
    finish(m)
    return m


def main():
    if not eal.does_directory_exist(DIR):
        eal.make_directory(DIR)
    b = bead_material()
    p = plate_material()
    if broken:
        unreal.log_error("[DeadIron] weld: FAILED: %s didn't compile (see LogShaderCompilers / LogMaterial above)" % ", ".join(broken))
        return
    unreal.log("DI WELD LOOKS DONE: %s, %s" % (b.get_path_name(), p.get_path_name()))


main()

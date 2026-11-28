"""Build the ground's rut materials in the Unreal editor (Docs/Ground.md, "Drawing the ruts").

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript=Tools/ue_build_ground.py -unattended

Safe to run again: it makes the assets afresh. Nothing it makes is tracked in Git (/Content is
ignored); this script is their source.

  /Game/Ground/MPC_Ground          PatchBox (middle x, y; half width; hole's half width, all cm) and
                                   PatchGrid (cell cm, texels, fade cm, drop cm), set each frame by
                                   ARutPatch (Source/DeadIron/Ground/RutPatch.cpp)
  /Game/Ground/MF_GroundPatchHole  for the BASE ground's material: a World Position Offset that drops
                                   its vertices inside the patch's hole out of the way, so the patch
                                   and the base never share a plane (no z-fighting). Add its output to
                                   the base material's World Position Offset.
  /Game/Ground/M_GroundPatch       the patch: heights from the survey and change textures by World
                                   Position Offset, the change faded out toward the rim, world-space
                                   normals from the textures (sharp rut walls), mud darker and wetter
                                   in the ruts. Textures ChangeTex and SurveyTex are set by ARutPatch.

Units: centimetres; the textures hold metres. Sim grid: 12.5 cm; texel (i, j) of the survey is the
point (i, j) x 12.5 cm, of the change the point (i + 0.5, j + 0.5) x 12.5 cm (the dig map's own).
"""
import unreal

DIR = "/Game/Ground"
BLACK = "/Engine/EngineResources/Black.Black"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("[DeadIron] " + msg)


def fresh(name, cls, factory):
    path = DIR + "/" + name
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    return asset_tools.create_asset(name, DIR, cls, factory)


def custom(owner, code, inputs, out_type, x, y, in_function=False, desc=""):
    """A Custom HLSL node with named inputs."""
    if in_function:
        node = mel.create_material_expression_in_function(owner, unreal.MaterialExpressionCustom, x, y)
    else:
        node = mel.create_material_expression(owner, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("description", desc)
    node.set_editor_property("output_type", out_type)
    node.set_editor_property("inputs", [unreal.CustomInput(input_name=n) for n in inputs])
    return node


def collection_param(owner, mpc, name, x, y, in_function=False):
    make = mel.create_material_expression_in_function if in_function else mel.create_material_expression
    node = make(owner, unreal.MaterialExpressionCollectionParameter, x, y)
    node.set_editor_property("collection", mpc)
    node.set_editor_property("parameter_name", name)
    return node


def world_pos(owner, x, y, in_function=False):
    make = mel.create_material_expression_in_function if in_function else mel.create_material_expression
    node = make(owner, unreal.MaterialExpressionWorldPosition, x, y)
    # Where the vertex is before any offset (the flat grid, or the base ground as built).
    try:
        node.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    except Exception as e:  # noqa: BLE001 - engine versions name it differently
        unreal.log_warning("[DeadIron] world position offsets setting: %s" % e)
    return node


# ---- The collection ---------------------------------------------------------------------------

mpc = fresh("MPC_Ground", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
mpc.set_editor_property("vector_parameters", [
    unreal.CollectionVectorParameter(parameter_name="PatchBox", default_value=unreal.LinearColor(0, 0, 0, -1)),
    unreal.CollectionVectorParameter(parameter_name="PatchGrid", default_value=unreal.LinearColor(12.5, 1024, 300, 150)),
])
assets.save_loaded_asset(mpc)

# ---- The base ground's hole ---------------------------------------------------------------------

HOLE = """
// Inside the hole (PatchBox.w is its half width; -1 when there is no patch): drop out of the way.
float2 d = abs(WorldPos.xy - PatchBox.xy);
float inside = (PatchBox.w > 0 && max(d.x, d.y) < PatchBox.w) ? 1.0 : 0.0;
return float3(0, 0, -PatchGrid.w * inside);
"""
mf = fresh("MF_GroundPatchHole", unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
mf.set_editor_property("description", "Base ground: drops vertices under the rut patch (Docs/Ground.md). Into World Position Offset.")
hole = custom(mf, HOLE, ["WorldPos", "PatchBox", "PatchGrid"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 0, True, "Patch hole")
mel.connect_material_expressions(world_pos(mf, -700, -100, True), "", hole, "WorldPos")
mel.connect_material_expressions(collection_param(mf, mpc, "PatchBox", -700, 0, True), "", hole, "PatchBox")
mel.connect_material_expressions(collection_param(mf, mpc, "PatchGrid", -700, 100, True), "", hole, "PatchGrid")
out = mel.create_material_expression_in_function(mf, unreal.MaterialExpressionFunctionOutput, 0, 0)
out.set_editor_property("output_name", "WorldPositionOffset")
mel.connect_material_expressions(hole, "", out, "")
mel.update_material_function(mf)
assets.save_loaded_asset(mf)

# ---- The patch ---------------------------------------------------------------------------------

# Shared by the vertex and pixel code: the ground's height (cm) at a world point p (cm).
COMMON = """
float cell = PatchGrid.x, n = PatchGrid.y, fade = PatchGrid.z;
float2 dd = abs(p - PatchBox.xy);
float k = saturate((PatchBox.z - max(dd.x, dd.y)) / fade);
"""

WPO = COMMON.replace("p -", "WorldPos.xy -") + """
float2 p = WorldPos.xy;
// The survey at this vertex's own grid point (vertices stand on whole 12.5 cm steps).
int2 idx = int2(round(p / cell));
int2 t = int2(fmod(fmod((float2)idx, n) + n, n));
float survey = SurveyTex.Load(int3(t, 0)).r * 100.0;
// The change, blended as the dig map blends it (its points are at the texel centres).
float change = ChangeTex.SampleLevel(ChangeTexSampler, p / (cell * n), 0).r * 100.0;
return float3(0, 0, survey + change * k - WorldPos.z);
"""

NORMAL = COMMON.replace("p -", "WorldPos.xy -") + """
float2 p = WorldPos.xy;
float2 e = float2(cell, 0);
float2 uvC = p / (cell * n);
float2 uvS = (p / cell + 0.5) / n;
float inv = 1.0 / n;
#define H(o) ((SurveyTex.SampleLevel(SurveyTexSampler, uvS + (o) * inv, 0).r + ChangeTex.SampleLevel(ChangeTexSampler, uvC + (o) * inv, 0).r * k) * 100.0)
float dx = (H(float2(1, 0)) - H(float2(-1, 0))) / (2 * cell);
float dy = (H(float2(0, 1)) - H(float2(0, -1))) / (2 * cell);
#undef H
return normalize(float3(-dx, -dy, 1));
"""

# How dug the ground is here (0 none .. 1 very), for the colour: deep ruts dark and wet.
DUG = """
float n = PatchGrid.y;
float c = ChangeTex.SampleLevel(ChangeTexSampler, WorldPos.xy / (PatchGrid.x * n), 0).r;
return saturate(-c / 0.25);
"""

# Whether the base ground is drawn under this pixel (ChangeTex.g; 0 under a bridge's deck). Texel (i, j)
# is the middle of the patch's quad (i, j), so the gap's edge falls exactly on the base cell's edge.
MASK = """
float n = PatchGrid.y;
int2 idx = int2(floor(WorldPos.xy / PatchGrid.x));
int2 t = int2(fmod(fmod((float2)idx, n) + n, n));
return ChangeTex.Load(int3(t, 0)).g;
"""

mat = fresh("M_GroundPatch", unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("tangent_space_normal", False)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)


def tex_param(name, x, y):
    node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", unreal.load_asset(BLACK))
    try:
        node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] sampler type: %s" % e)
    return node


change_tex = tex_param("ChangeTex", -1200, -200)
survey_tex = tex_param("SurveyTex", -1200, 0)
box = collection_param(mat, mpc, "PatchBox", -1200, 200)
grid = collection_param(mat, mpc, "PatchGrid", -1200, 300)
wp = world_pos(mat, -1200, 400)

F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
wpo = custom(mat, WPO, ["WorldPos", "ChangeTex", "SurveyTex", "PatchBox", "PatchGrid"], F3, -600, 300, desc="Patch height")
nrm = custom(mat, NORMAL, ["WorldPos", "ChangeTex", "SurveyTex", "PatchBox", "PatchGrid"], F3, -600, 0, desc="Patch normal")
dug = custom(mat, DUG, ["WorldPos", "ChangeTex", "PatchGrid"], F1, -600, -300, desc="How dug")
for node in (wpo, nrm):
    mel.connect_material_expressions(wp, "", node, "WorldPos")
    mel.connect_material_expressions(change_tex, "", node, "ChangeTex")
    mel.connect_material_expressions(survey_tex, "", node, "SurveyTex")
    mel.connect_material_expressions(box, "", node, "PatchBox")
    mel.connect_material_expressions(grid, "", node, "PatchGrid")
mask = custom(mat, MASK, ["WorldPos", "ChangeTex", "PatchGrid"], F1, -600, -150, desc="Ground drawn")
for name, src in (("WorldPos", wp), ("ChangeTex", change_tex), ("PatchGrid", grid)):
    mel.connect_material_expressions(src, "", mask, name)
mel.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY_MASK)
mel.connect_material_expressions(wp, "", dug, "WorldPos")
mel.connect_material_expressions(change_tex, "", dug, "ChangeTex")
mel.connect_material_expressions(grid, "", dug, "PatchGrid")
mel.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
mel.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)

# Mud: a dry earth brown, darker and glossier where pressed. (The full M_Ground layers come later.)
dry = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -600, -600)
dry.set_editor_property("constant", unreal.LinearColor(0.20, 0.15, 0.10, 1))
wet = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -600, -500)
wet.set_editor_property("constant", unreal.LinearColor(0.07, 0.05, 0.035, 1))
colour = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -300, -550)
mel.connect_material_expressions(dry, "", colour, "A")
mel.connect_material_expressions(wet, "", colour, "B")
mel.connect_material_expressions(dug, "", colour, "Alpha")
mel.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
rough_dry = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, -400)
rough_dry.set_editor_property("r", 0.95)
rough_wet = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, -350)
rough_wet.set_editor_property("r", 0.45)
rough = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -300, -400)
mel.connect_material_expressions(rough_dry, "", rough, "A")
mel.connect_material_expressions(rough_wet, "", rough, "B")
mel.connect_material_expressions(dug, "", rough, "Alpha")
mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

mel.recompile_material(mat)
assets.save_loaded_asset(mat)
log("ground materials built in " + DIR)

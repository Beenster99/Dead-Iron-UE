"""The water's own small assets (Docs/Water.md, W3): the spray's drop and mist materials.

    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\water\\ue_build_water.py"

(an ABSOLUTE path; run any time after the project compiles; safe to run again). Makes:
  /Game/Water/M_WaterDrop   a drop of water: lit, see-through, glinting (ADIWaterSpray's drops, a cube
                            stretched along its flight into a streak)
  /Game/Water/M_WaterMist   fine spray: a soft white puff, faded at its rim and as it ages (ADIWaterSpray
                            puts each puff's age in the instance's first custom value)
The water's surface material, M_EstateWater, is built with the estate (Tools/water/water_material.py).
Ends "[DeadIron] water assets PASS".
"""
import unreal

DIR = "/Game/Water"
mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
ok = True


def log(msg):
    unreal.log("[DeadIron] " + msg)


def fresh(name):
    path = DIR + "/" + name
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    return asset_tools.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())


def node(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def const(m, v, x, y):
    if isinstance(v, tuple):
        return node(m, unreal.MaterialExpressionConstant3Vector, x, y, constant=unreal.LinearColor(v[0], v[1], v[2], 1.0))
    return node(m, unreal.MaterialExpressionConstant, x, y, r=float(v))


def translucent(m):
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    try:
        m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] translucency lighting: %s" % e)
    m.set_editor_property("used_with_instanced_static_meshes", True)


# ---- A drop ----
drop = fresh("M_WaterDrop")
translucent(drop)
mel.connect_material_property(const(drop, (0.62, 0.68, 0.70), -400, -200), "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(const(drop, 0.05, -400, -100), "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(const(drop, 1.0, -400, 0), "", unreal.MaterialProperty.MP_SPECULAR)
# Clearer face on, brighter at the rim (a drop catches the light at its edge).
fres = node(drop, unreal.MaterialExpressionFresnel, -600, 100)
op = node(drop, unreal.MaterialExpressionLinearInterpolate, -300, 100)
mel.connect_material_expressions(const(drop, 0.35, -500, 200), "", op, "A")
mel.connect_material_expressions(const(drop, 0.85, -500, 260), "", op, "B")
mel.connect_material_expressions(fres, "", op, "Alpha")
mel.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
mel.recompile_material(drop)
assets.save_loaded_asset(drop)

# ---- Mist ----
mist = fresh("M_WaterMist")
translucent(mist)
mist.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
mel.connect_material_property(const(mist, (0.85, 0.88, 0.9), -400, -200), "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(const(mist, 1.0, -400, -100), "", unreal.MaterialProperty.MP_ROUGHNESS)
code = """
float facing = saturate(dot(normalize(N), normalize(V)));
float age = saturate(Age);
return 0.32 * pow(facing, 2.5) * (1.0 - age) * smoothstep(0.0, 0.12, age);
"""
c = node(mist, unreal.MaterialExpressionCustom, -400, 100)
c.set_editor_property("code", code)
c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
ins = []
for n in ("N", "V", "Age"):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", n)
    ins.append(ci)
c.set_editor_property("inputs", ins)
mel.connect_material_expressions(node(mist, unreal.MaterialExpressionVertexNormalWS, -700, 50), "", c, "N")
mel.connect_material_expressions(node(mist, unreal.MaterialExpressionCameraVectorWS, -700, 120), "", c, "V")
try:
    pcd = node(mist, unreal.MaterialExpressionPerInstanceCustomData, -700, 190)
    pcd.set_editor_property("data_index", 0)
    mel.connect_material_expressions(pcd, "", c, "Age")
except Exception as e:  # noqa: BLE001
    unreal.log_warning("[DeadIron] mist age (per-instance custom data): %s" % e)
    mel.connect_material_expressions(const(mist, 0.5, -700, 190), "", c, "Age")
mel.connect_material_property(c, "", unreal.MaterialProperty.MP_OPACITY)
mel.recompile_material(mist)
assets.save_loaded_asset(mist)

for p in (DIR + "/M_WaterDrop", DIR + "/M_WaterMist"):
    if not assets.does_asset_exist(p):
        ok = False
        unreal.log_error("[DeadIron] %s was not made" % p)
log("water assets PASS" if ok else "water assets FAILED")

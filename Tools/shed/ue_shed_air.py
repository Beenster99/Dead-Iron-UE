r"""The shed's air (Docs/Shed.md "The air"): M_DIShedAir and NS_DIShedAir. Run by Tools/shed/ue_shed.py (and on
its own, safe to run again):
    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\Tools\shed\ue_shed_air.py" -unattended
  /Game/Shed/M_DIShedAir   a volume-domain material for Niagara sprites: the volumetric fog takes each in as a ball
                           of haze, albedo 0.6, extinction (per metre, as the engine's fog voxelisation reads it) 0.004 (many overlap)
                           times the particle's alpha at its heart, thinning smoothly to nothing at its edge
  /Game/Shed/NS_DIShedAir  the lumps (UDIFxNiagaraBuilder.build_shed_air_niagara, Tools/shed/niagara_shed_air.hlsl)
Ends "[DeadIron] shed air PASS".
"""
import unreal

mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
DIR = "/Game/Shed"


def log(msg):
    unreal.log("[DeadIron] " + msg)


def build():
    ok = True
    path = DIR + "/M_DIShedAir"
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_DIShedAir", DIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)   # (first: a volume material must be additive)
    m.set_editor_property("material_domain", unreal.MaterialDomain.MD_VOLUME)
    m.set_editor_property("used_with_niagara_sprites", True)

    def node(cls, x, y):
        return mel.create_material_expression(m, cls, x, y)

    code = node(unreal.MaterialExpressionCustom, -500, 100)
    code.set_editor_property("code", "\n".join([
        "// A ball of haze: the particle's alpha its share, thinning from its heart to nothing at its edge,",
        "// a slow lumpiness through it so its face is never a clean sphere.",
        "float d = length(W - C) / max(R, 1.0);",
        "float n = sin(W.x * 0.011 + W.z * 0.007) * sin(W.y * 0.013 - W.z * 0.009);",
        "float f = 1.0 - smoothstep(0.0, 1.0, d + n * 0.06);",
        "return A * f * 0.004;"]))
    code.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for n in ("W", "C", "R", "A"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    code.set_editor_property("inputs", ins)
    mel.connect_material_expressions(node(unreal.MaterialExpressionWorldPosition, -800, 0), "", code, "W")
    mel.connect_material_expressions(node(unreal.MaterialExpressionParticlePositionWS, -800, 80), "", code, "C")
    mel.connect_material_expressions(node(unreal.MaterialExpressionParticleRadius, -800, 160), "", code, "R")
    pc = node(unreal.MaterialExpressionParticleColor, -800, 240)
    mel.connect_material_expressions(pc, "A", code, "A")
    alb = node(unreal.MaterialExpressionConstant3Vector, -500, -60)
    alb.set_editor_property("constant", unreal.LinearColor(0.6, 0.6, 0.58, 1.0))
    mel.connect_material_property(alb, "", unreal.MaterialProperty.MP_BASE_COLOR)       # albedo
    mel.connect_material_property(code, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)  # extinction, per metre
    mel.recompile_material(m)
    assets.save_loaded_asset(m)
    log("shed air: M_DIShedAir made (volume domain, albedo 0.6, extinction up to 0.004/m, many overlapping)")
    b = getattr(unreal, "DIFxNiagaraBuilder", None)
    if b is None:
        unreal.log_error("[DeadIron] shed air: no DIFxNiagaraBuilder (build the editor first)")
        return False
    err = b.build_shed_air_niagara()
    if err:
        unreal.log_error("[DeadIron] shed air: NS_DIShedAir: " + err)
        ok = False
    else:
        log("shed air: NS_DIShedAir made")
    log("shed air PASS" if ok else "shed air FAILED")
    return ok


if __name__ == "__main__":
    build()

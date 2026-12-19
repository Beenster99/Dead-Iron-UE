r"""The map's wildlife in the editor (environment plan E7, Docs/Wildlife.md). Run by Tools/map/ue_foliage.py's place()
(the estate's builder and the baked maps' level builder both call it), or on its own into the estate level:
    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\Tools\map\ue_wildlife.py" -unattended

  /Game/Wildlife/Beasts/SM_Beast_*   Data/Env/Wildlife/Beasts (Tools/wildlife/make_beasts.py): no collision, no Nanite
  /Game/Wildlife/Birds/SM_Bird_*     Data/Env/Wildlife/Birds (Tools/wildlife/make_birds.py): small moving instances;
                                     each with its hand-made _LOD1 and _LOD2 as its LODs (beasts.json/birds.json hand_lods)
  /Game/Wildlife/M_DIWildlife        masked, two-sided: the vertex colour the coat or plumage; its alpha the dirt (beasts)
                                     or the surface (birds: feathers rough, beak and legs less, the eye wet); the fade
                                     (per-instance custom data 0) dithered, so nothing pops; MI_DIWildlifeBeast/_Bird
  /Game/Wildlife/M_DIMidge           unlit translucent specks for Niagara sprites (the particle's colour and alpha)
  /Game/Wildlife/NS_DIMidges         the midges' cloud (UDIFxNiagaraBuilder.build_midges_niagara,
                                     Tools/wildlife/niagara_midges.hlsl)
and one ADIWildlife in the open level (labelled "Wildlife") listing them. DI_WILDLIFE=off leaves it out;
DI_FOLIAGE_REIMPORT=1 imports the models again. Ends "[DeadIron] wildlife PASS".
"""
import json
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import ue_foliage as F   # noqa: E402

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
DIR = "/Game/Wildlife"
SETS = (("Beasts", "beasts.json"), ("Birds", "birds.json"))


def log(msg):
    unreal.log("[DeadIron] wildlife: " + msg)


def warn(msg):
    unreal.log_warning("[DeadIron] wildlife: " + msg)


def node(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, a_out, b, b_in, quiet=False):
    if mel.connect_material_expressions(a, a_out, b, b_in):
        return True
    if not quiet:
        warn("couldn't link %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))
    return False


# UE 5.8 has DitherTemporalAA only as an engine material function (no MaterialExpressionDitherTemporalAA in Python).
DITHER_FN = "/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA.DitherTemporalAA"


def wildlife_material():
    """M_DIWildlife: base = vertex colour x (1 - Dirt x alpha); roughness lerp(RoughLo, RoughHi, alpha); opacity mask the
    fade (per-instance custom data 0, default 1) dithered."""
    m = F.fresh("M_DIWildlife", DIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    vc = node(m, unreal.MaterialExpressionVertexColor, -900, 0)
    dirt = node(m, unreal.MaterialExpressionScalarParameter, -900, 200, parameter_name="Dirt", default_value=0.0)
    da = node(m, unreal.MaterialExpressionMultiply, -650, 200)
    link(vc, "A", da, "A")
    link(dirt, "", da, "B")
    keep = node(m, unreal.MaterialExpressionOneMinus, -450, 200)
    link(da, "", keep, "")
    base = node(m, unreal.MaterialExpressionMultiply, -250, 0)
    link(vc, "", base, "A")
    link(keep, "", base, "B")
    mel.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lo = node(m, unreal.MaterialExpressionScalarParameter, -650, 400, parameter_name="RoughLo", default_value=0.85)
    hi = node(m, unreal.MaterialExpressionScalarParameter, -650, 500, parameter_name="RoughHi", default_value=0.85)
    rough = node(m, unreal.MaterialExpressionLinearInterpolate, -250, 400)
    link(lo, "", rough, "A")
    link(hi, "", rough, "B")
    link(vc, "A", rough, "Alpha")
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    fade = node(m, unreal.MaterialExpressionPerInstanceCustomData, -650, 700, data_index=0)
    try:
        fade.set_editor_property("default_value", 1.0)
    except Exception:
        pass
    fn = unreal.load_asset(DITHER_FN)
    if fn is None:
        raise RuntimeError("no " + DITHER_FN)
    dith = node(m, unreal.MaterialExpressionMaterialFunctionCall, -250, 700)
    dith.set_editor_property("material_function", fn)
    if not any(link(fade, "", dith, pin, quiet=True) for pin in ("Alpha Threshold", "AlphaThreshold", "Alpha")):
        raise RuntimeError("couldn't link the fade into DitherTemporalAA")
    if not mel.connect_material_property(dith, "", unreal.MaterialProperty.MP_OPACITY_MASK):
        raise RuntimeError("couldn't link DitherTemporalAA to the opacity mask")
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    out = {}
    for name, params in (("MI_DIWildlifeBeast", {"Dirt": 0.35, "RoughLo": 0.88, "RoughHi": 0.88}),
                         ("MI_DIWildlifeBird", {"Dirt": 0.0, "RoughLo": 0.15, "RoughHi": 0.8})):
        mi = F.fresh(name, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, m)
        for k, v in params.items():
            mel.set_material_instance_scalar_parameter_value(mi, k, v)
        eal.save_loaded_asset(mi)
        out[name] = mi
    return out


def midge_material():
    """M_DIMidge: unlit translucent specks, the particle's colour, its alpha faded off round the sprite's edge."""
    m = F.fresh("M_DIMidge", DIR, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("used_with_niagara_sprites", True)
    pc = node(m, unreal.MaterialExpressionParticleColor, -700, 0)
    mel.connect_material_property(pc, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    code = node(m, unreal.MaterialExpressionCustom, -400, 200)
    code.set_editor_property("code", "float d = length(UV - 0.5) * 2.0;\nreturn A * (1.0 - smoothstep(0.4, 1.0, d));")
    code.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ins = []
    for n in ("UV", "A"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    code.set_editor_property("inputs", ins)
    link(node(m, unreal.MaterialExpressionTextureCoordinate, -700, 200), "", code, "UV")
    link(pc, "A", code, "A")
    mel.connect_material_property(code, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def import_set(folder_name, spec_name, mat, again):
    """{name: mesh} of one set (the LOD0 models), the hand-made LODs set in, collision off, Nanite off, the material."""
    folder = os.path.join(F.project(), "Data", "Env", "Wildlife", folder_name)
    spec_path = os.path.join(folder, spec_name)
    if not os.path.exists(spec_path):
        warn("no %s: python Tools/wildlife/make_%s.py" % (spec_path, folder_name.lower()))
        return {}
    hand = json.load(open(spec_path)).get("hand_lods", [0.06, 0.015])
    files = sorted((n[:-4], os.path.join(folder, n)) for n in os.listdir(folder) if n.endswith(".glb"))
    meshes, _ = F.import_glbs(files, DIR + "/" + folder_name, again)   # ({name: mesh}, names newly imported)
    sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    out = {}
    for name, mesh in sorted(meshes.items()):
        try:
            sme.remove_collisions(mesh)
        except Exception:
            pass
        try:
            ns = mesh.get_editor_property("nanite_settings")
            if ns.get_editor_property("enabled"):
                ns.set_editor_property("enabled", False)
                mesh.set_editor_property("nanite_settings", ns)
        except Exception as e:
            warn("Nanite of %s not turned off (%s)" % (name, e))
        if name.endswith("_LOD1") or name.endswith("_LOD2"):
            continue
        if (name + "_LOD1") in meshes:
            try:
                if sme.get_lod_count(mesh) > 1:
                    sme.remove_lods(mesh)
                sme.set_lod_from_static_mesh(mesh, 1, meshes[name + "_LOD1"], 0, True)
                screens = [1.0, float(hand[0])]
                if (name + "_LOD2") in meshes:
                    sme.set_lod_from_static_mesh(mesh, 2, meshes[name + "_LOD2"], 0, True)
                    screens.append(float(hand[1]))
                sme.set_lod_screen_sizes(mesh, screens)
            except Exception as e:
                warn("hand-made LODs of %s not set (%s)" % (name, e))
        try:
            for k in range(len(mesh.get_editor_property("static_materials"))):
                mesh.set_material(k, mat)
        except Exception as e:
            warn("material of %s not set (%s)" % (name, e))
        eal.save_loaded_asset(mesh)
        out[name] = (mesh, os.path.join(folder, name + ".glb"))
    log("%s: %d models" % (folder_name, len(out)))
    return out


def place(again=None):
    """place_all(), with any error logged as a failure (False) rather than lost."""
    try:
        return place_all(again)
    except Exception:
        import traceback
        unreal.log_error("[DeadIron] wildlife: " + traceback.format_exc())
        log("FAILED")
        return False


def place_all(again=None):
    """Imports the models (those not yet imported, or all with DI_FOLIAGE_REIMPORT=1), makes the materials and the midges,
    and puts one ADIWildlife in the open level (removing old ones). True when it all went in."""
    if os.environ.get("DI_WILDLIFE", "on").lower() == "off":
        log("DI_WILDLIFE=off: none")
        return True
    if again is None:
        again = os.environ.get("DI_FOLIAGE_REIMPORT", "") == "1"
    cls = unreal.load_class(None, "/Script/DeadIron.DIWildlife")
    if cls is None:
        unreal.log_error("[DeadIron] wildlife: no ADIWildlife class: compile the C++ first")
        return False
    ok = True
    mis = wildlife_material()
    models = {}
    models.update(import_set("Beasts", "beasts.json", mis["MI_DIWildlifeBeast"], again))
    models.update(import_set("Birds", "birds.json", mis["MI_DIWildlifeBird"], again))
    if not models:
        unreal.log_error("[DeadIron] wildlife: no models imported")
        return False
    midge_material()
    ns = None
    b = getattr(unreal, "DIFxNiagaraBuilder", None)
    if b is None:
        unreal.log_error("[DeadIron] wildlife: no DIFxNiagaraBuilder (build the editor first)")
        ok = False
    else:
        err = b.build_midges_niagara()
        if err:
            unreal.log_error("[DeadIron] wildlife: NS_DIMidges: " + err)
            ok = False
        else:
            ns = unreal.load_asset(DIR + "/NS_DIMidges")
            log("NS_DIMidges made")
    first = sorted(models)[0]
    frame = F.find_frame(models[first][0], models[first][1])
    for a in F.actors.get_all_level_actors():
        if a.get_class().get_name() == "DIWildlife":
            F.actors.destroy_actor(a)
    a = F.actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0))
    a.set_actor_label("Wildlife")
    entries = []
    for name in sorted(models):
        e = unreal.DIWildlifeModel()
        e.set_editor_property("name", name)
        e.set_editor_property("mesh", models[name][0])
        entries.append(e)
    a.set_editor_property("models", entries)
    if ns is not None:
        a.set_editor_property("midges", ns)
    a.set_editor_property("frame_yaw", float(frame[0]))
    a.set_editor_property("frame_mirror", float(frame[1]))
    a.set_editor_property("frame_scale", float(frame[2]))
    log("ADIWildlife placed: %d models, frame %s" % (len(entries), frame))
    log("PASS" if ok else "FAILED")
    return ok


def main():
    if not eal.does_asset_exist(F.MAP):
        raise RuntimeError("no %s: build the estate first (Tools/map/ue_build_estate.py)" % F.MAP)
    unreal.EditorLoadingAndSavingUtils.load_map(F.MAP)
    if not place():
        return False
    if not F.levels.save_current_level():
        unreal.log_error("[DeadIron] wildlife: couldn't save " + F.MAP)
        return False
    return True


if __name__ == "__main__":
    try:
        good = main()
    except Exception:
        import traceback
        unreal.log_error("[DeadIron] wildlife: " + traceback.format_exc())
        good = False
    if not good:
        # The editor's Python runner returns 0 whatever a script does, so a failure ends the process with 1 itself
        # (after the log lines above are written out).
        unreal.log_error("[DeadIron] wildlife FAILED: exiting with code 1")
        sys.stdout.flush()
        sys.stderr.flush()
        os._exit(1)

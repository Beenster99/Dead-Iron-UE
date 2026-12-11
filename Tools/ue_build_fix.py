"""Find, fix and start's sounds and smoke (Source/DeadIron/Fix, Docs/Fix.md), built in the Unreal editor.

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_fix.py" -unattended
Run it after Tools/ue_build_workshop.py (the primer's strokes and the solenoid's click use its tool sounds).

Safe to run again. Nothing it makes is tracked in Git (/Content is ignored); this script is their source.

  /Game/Fix/Sounds
        Dead Iron's engine recordings (Data/Sounds/DeadIron/Engine: idle, low, mid, high, load and
        starter as loops; starterOff and gear1..4 once), the Scout's petrol loops (Data/Sounds/Petrol:
        petrol_idle, petrol_mid, petrol_high, the soundscape's), the V3 pilot's loops (Data/Sounds/V3:
        v3_idle, v3_mid, v3_high), every truck's engine from the person's own recordings (Data/Sounds/Engines:
        loops, cranks and knock/tap as loops, catches/stop/stall once; engines.json), and a few of its tool sounds the fixing uses
        (hit-A for a knock, spray-B for air at the bleed screw), named with _ for -. UDIEngineAudio
        plays the loops at the engine model's revs and fuel (Dead Iron's engineVoice.ts).
  /Game/Fix/M_FluidShell, /Game/Fix/M_FluidLiquid
        the see-through cans and the fluid sloshing in them (Kit/DIFluidCan, Kit/DIFluidDraw; from the
        person's Torque Shed UE, Tools/ue_build_fluids.py there). M_FluidShell: translucent two-sided
        plastic lit per pixel (Color, LabelColor where the vertex colour's red is 1, Opacity, Roughness).
        M_FluidLiquid: masked two-sided, cut flat at the plane the game tips every frame (PlaneP, a point
        on it in world space, PlaneN its normal up out of the fluid); the far wall's inside seen through
        the cut reads as the surface (SurfaceColor, SurfaceRoughness). Without them the cans are opaque.
  /Game/Fix/M_Void
        the void down an open filler (Fix/UDIFillerLook: the radiator's and the oil filler's bore with the cap
        off): unlit, two-sided, black. Lit black still shines and catches a torch; this shows no surface at all
        (the person, 0.9.0: "When we take a cap off they should look hollow").
  /Game/Fix/M_StackSmoke
        no longer used: the smoke is Exhaust/DIExhaustComponent's now (Tools/ue_build_exhaust.py). Was the stack's puffs (one instanced mesh): translucent, lit by the volume, soft at
        the edge; each puff's opacity and darkness from its instance's custom data 0 and 1.
"""

import glob
import json
import os

import unreal

FIX_DIR = "/Game/Fix"
SOUND_DIR = FIX_DIR + "/Sounds"
PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
M = unreal.MaterialProperty

LOOPS = ("idle", "low", "mid", "high", "load", "starter", "petrol_idle", "petrol_mid", "petrol_high", "v3_idle", "v3_mid", "v3_high")
TOOLS = ("hit-A_*", "spray-B")


def log(msg):
    unreal.log("[DeadIron] fix: " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:
        unreal.log_warning("[DeadIron] fix: couldn't set %s: %s" % (prop, e))
        return False


def enum(cls_name, *names):
    cls = getattr(unreal, cls_name, None)
    for n in names:
        if cls is not None and hasattr(cls, n):
            return getattr(cls, n)
    return None


def recorded_loops():
    """The looping sounds of Data/Sounds/Engines/engines.json: every set's loops and cranks, the knock and the tap."""
    try:
        with open(os.path.join(PROJECT, "Data", "Sounds", "Engines", "engines.json")) as f:
            plan = json.load(f)
    except (OSError, ValueError):
        return ()
    out = [m.get("name") for m in plan.get("mech", {}).values()]
    for st in plan.get("sets", {}).values():
        out += [l["name"] for l in st.get("loops", [])] + [c["name"] for c in st.get("cranks", [])]
    return tuple(n for n in out if n)


def sounds():
    files = sorted(glob.glob(os.path.join(PROJECT, "Data", "Sounds", "DeadIron", "Engine", "*.wav")))
    files += sorted(glob.glob(os.path.join(PROJECT, "Data", "Sounds", "Petrol", "*.wav")))
    files += sorted(glob.glob(os.path.join(PROJECT, "Data", "Sounds", "V3", "*.wav")))
    # (11 Dec 2026) every truck's engine from the person's own recordings (Tools/sound/make_recorded_engines.py)
    files += sorted(glob.glob(os.path.join(PROJECT, "Data", "Sounds", "Engines", "*.wav")))
    for pat in TOOLS:
        files += sorted(glob.glob(os.path.join(PROJECT, "Data", "Sounds", "DeadIron", "Tools", pat + ".wav")))
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", f)
        t.set_editor_property("destination_path", SOUND_DIR)
        t.set_editor_property("destination_name", os.path.splitext(os.path.basename(f))[0].replace("-", "_"))
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("automated", True)
        t.set_editor_property("save", True)
        tasks.append(t)
    asset_tools.import_asset_tasks(tasks)
    for name in LOOPS + recorded_loops():
        s = unreal.load_asset(SOUND_DIR + "/" + name)
        if s:
            try_set(s, "looping", True)
            unreal.EditorAssetLibrary.save_loaded_asset(s)
    log("%d sounds imported to %s" % (len(tasks), SOUND_DIR))


def expr(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


def smoke_material():
    name = "M_StackSmoke"
    path = FIX_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    m = asset_tools.create_asset(name, FIX_DIR, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mode = enum("TranslucencyLightingMode", "TLM_VOLUMETRIC_NON_DIRECTIONAL", "TLM_VOLUMETRIC_PER_VERTEX_NON_DIRECTIONAL")
    if mode is not None:
        try_set(m, "translucency_lighting_mode", mode)
    try_set(m, "used_with_instanced_static_meshes", True)
    try_set(m, "two_sided", False)
    opacity = expr(m, unreal.MaterialExpressionPerInstanceCustomData, -900, 0, data_index=0)
    dark = expr(m, unreal.MaterialExpressionPerInstanceCustomData, -900, 200, data_index=1)
    normal = expr(m, unreal.MaterialExpressionVertexNormalWS, -900, 400)
    camera = expr(m, unreal.MaterialExpressionCameraVectorWS, -900, 500)
    c = expr(m, unreal.MaterialExpressionCustom, -500, 200)
    # A puff is a sphere: thick where you look through its middle, nothing at its rim, with a little
    # noise of the world so a row of them doesn't read as balls.
    try_set(c, "code", "\n".join([
        "float facing = saturate(dot(normalize(N), normalize(V)));",
        "float soft = facing * facing * (3.0 - 2.0 * facing);",
        "float3 col = lerp(float3(0.78, 0.78, 0.8), float3(0.035, 0.03, 0.03), saturate(Dark));",
        "return float4(col, saturate(Opacity) * soft * lerp(0.55, 0.9, saturate(Dark)));",
    ]))
    try_set(c, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n in ("Opacity", "Dark", "N", "V"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    try_set(c, "inputs", ins)
    mel.connect_material_expressions(opacity, "", c, "Opacity")
    mel.connect_material_expressions(dark, "", c, "Dark")
    mel.connect_material_expressions(normal, "", c, "N")
    mel.connect_material_expressions(camera, "", c, "V")
    rgb = expr(m, unreal.MaterialExpressionComponentMask, -250, 100, r=True, g=True, b=True, a=False)
    mel.connect_material_expressions(c, "", rgb, "")
    a = expr(m, unreal.MaterialExpressionComponentMask, -250, 300, r=False, g=False, b=False, a=True)
    mel.connect_material_expressions(c, "", a, "")
    mel.connect_material_property(rgb, "", M.MP_BASE_COLOR)
    mel.connect_material_property(a, "", M.MP_OPACITY)
    mel.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -250, 450, r=1.0), "", M.MP_ROUGHNESS)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("smoke material at " + path)


def new_material(name):
    path = FIX_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    return asset_tools.create_asset(name, FIX_DIR, unreal.Material, unreal.MaterialFactoryNew())


def link(a, a_pin, b, b_pin):
    if not mel.connect_material_expressions(a, a_pin, b, b_pin):
        raise RuntimeError("couldn't connect %s.%s to %s.%s" % (a.get_name(), a_pin, b.get_name(), b_pin))


def out(e, pin, prop):
    if not mel.connect_material_property(e, pin, prop):
        raise RuntimeError("couldn't connect %s to %s" % (e.get_name(), prop))


def vec(m, name, x, y, rgb, a=1.0):
    return expr(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], a))


def num(m, name, x, y, v):
    return expr(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)


def lerp(m, x, y, a, b, alpha):
    e = expr(m, unreal.MaterialExpressionLinearInterpolate, x, y)
    link(a, "", e, "A")
    link(b, "", e, "B")
    link(alpha, "", e, "Alpha")
    return e


def fluid_shell():
    m = new_material("M_FluidShell")
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mode = enum("TranslucencyLightingMode", "TLM_SURFACE_PER_PIXEL_LIGHTING", "TLM_SURFACE")
    if mode is not None:
        try_set(m, "translucency_lighting_mode", mode)
    try_set(m, "two_sided", True)
    try_set(m, "used_with_static_lighting", False)
    vc = expr(m, unreal.MaterialExpressionVertexColor, -900, 0)
    label = expr(m, unreal.MaterialExpressionComponentMask, -750, 0, r=True, g=False, b=False, a=False)
    link(vc, "", label, "")
    tint = vec(m, "Color", -900, -250, (0.85, 0.82, 0.75))
    label_col = vec(m, "LabelColor", -900, -100, (0.75, 0.6, 0.08))
    out(lerp(m, -500, -200, tint, label_col, label), "", M.MP_BASE_COLOR)
    op = num(m, "Opacity", -900, 200, 0.3)
    one = expr(m, unreal.MaterialExpressionConstant, -900, 300, r=0.97)
    out(lerp(m, -500, 200, op, one, label), "", M.MP_OPACITY)
    rough = num(m, "Roughness", -900, 400, 0.32)
    label_rough = expr(m, unreal.MaterialExpressionConstant, -900, 500, r=0.45)
    out(lerp(m, -500, 400, rough, label_rough, label), "", M.MP_ROUGHNESS)
    out(expr(m, unreal.MaterialExpressionConstant, -500, 600, r=0.5), "", M.MP_SPECULAR)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("fluid shell material at %s/M_FluidShell" % FIX_DIR)


def fluid_liquid():
    m = new_material("M_FluidLiquid")
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_MASKED)
    try_set(m, "two_sided", True)
    try_set(m, "opacity_mask_clip_value", 0.5)
    try_set(m, "used_with_static_lighting", False)
    # Cut at the plane: keep where (world position - PlaneP) . PlaneN <= 0, the mask 0.5 - d (d in cm).
    wp = expr(m, unreal.MaterialExpressionWorldPosition, -1300, 400)
    pp = vec(m, "PlaneP", -1300, 550, (0.0, 0.0, 0.0), 0.0)
    pp_rgb = expr(m, unreal.MaterialExpressionComponentMask, -1150, 550, r=True, g=True, b=True, a=False)
    link(pp, "", pp_rgb, "")
    d = expr(m, unreal.MaterialExpressionSubtract, -1000, 450)
    link(wp, "", d, "A")
    link(pp_rgb, "", d, "B")
    pn = vec(m, "PlaneN", -1300, 700, (0.0, 0.0, 1.0), 0.0)
    pn_rgb = expr(m, unreal.MaterialExpressionComponentMask, -1150, 700, r=True, g=True, b=True, a=False)
    link(pn, "", pn_rgb, "")
    dot = expr(m, unreal.MaterialExpressionDotProduct, -850, 500)
    link(d, "", dot, "A")
    link(pn_rgb, "", dot, "B")
    keep = expr(m, unreal.MaterialExpressionConstantBiasScale, -700, 500, bias=-0.5, scale=-1.0)
    link(dot, "", keep, "")
    out(keep, "", M.MP_OPACITY_MASK)
    # The walls in the fluid's colour; the surface (the far wall's inside seen through the cut: the back
    # faces) a touch lighter and glossier.
    side = expr(m, unreal.MaterialExpressionTwoSidedSign, -900, -350)
    front = expr(m, unreal.MaterialExpressionConstantBiasScale, -750, -350, bias=1.0, scale=0.5)
    link(side, "", front, "")
    col = vec(m, "Color", -900, -200, (0.55, 0.4, 0.1))
    surf = vec(m, "SurfaceColor", -900, -50, (0.7, 0.55, 0.2))
    out(lerp(m, -500, -150, surf, col, front), "", M.MP_BASE_COLOR)
    rough = num(m, "Roughness", -900, 150, 0.25)
    surf_rough = num(m, "SurfaceRoughness", -900, 250, 0.08)
    out(lerp(m, -500, 150, surf_rough, rough, front), "", M.MP_ROUGHNESS)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("fluid liquid material at %s/M_FluidLiquid" % FIX_DIR)


def void_material():
    m = new_material("M_Void")
    try_set(m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    try_set(m, "two_sided", True)
    try_set(m, "used_with_static_lighting", False)
    out(expr(m, unreal.MaterialExpressionConstant3Vector, -400, 0, constant=unreal.LinearColor(0.0, 0.0, 0.0, 1.0)), "", M.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    log("void material at %s/M_Void" % FIX_DIR)


def build():
    for name, fn in (("sounds", sounds), ("smoke", smoke_material), ("fluid shell", fluid_shell), ("fluid liquid", fluid_liquid),
                     ("void", void_material)):
        try:
            fn()
            log("%s done" % name)
        except Exception as e:
            unreal.log_error("[DeadIron] fix: %s failed: %s" % (name, e))


if __name__ == "__main__":
    build()

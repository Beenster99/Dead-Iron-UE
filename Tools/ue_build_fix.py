"""Find, fix and start's sounds and smoke (Source/DeadIron/Fix, Docs/Fix.md), built in the Unreal editor.

In the editor: Tools > Execute Python Script... and pick this file. Or without the editor open:
  UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_fix.py" -unattended
Run it after Tools/ue_build_workshop.py (the primer's strokes and the solenoid's click use its tool sounds).

Safe to run again. Nothing it makes is tracked in Git (/Content is ignored); this script is their source.

  /Game/Fix/Sounds
        Dead Iron's engine recordings (Data/Sounds/DeadIron/Engine: idle, low, mid, high, load and
        starter as loops; starterOff and gear1..4 once), and a few of its tool sounds the fixing uses
        (hit-A for a knock, spray-B for air at the bleed screw), named with _ for -. UDIEngineAudio
        plays the loops at the engine model's revs and fuel (Dead Iron's engineVoice.ts).
  /Game/Fix/M_StackSmoke
        no longer used: the smoke is Exhaust/DIExhaustComponent's now (Tools/ue_build_exhaust.py). Was the stack's puffs (one instanced mesh): translucent, lit by the volume, soft at
        the edge; each puff's opacity and darkness from its instance's custom data 0 and 1.
"""

import glob
import os

import unreal

FIX_DIR = "/Game/Fix"
SOUND_DIR = FIX_DIR + "/Sounds"
PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
M = unreal.MaterialProperty

LOOPS = ("idle", "low", "mid", "high", "load", "starter")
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


def sounds():
    files = sorted(glob.glob(os.path.join(PROJECT, "Data", "Sounds", "DeadIron", "Engine", "*.wav")))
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
    for name in LOOPS:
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


def build():
    for name, fn in (("sounds", sounds), ("smoke", smoke_material)):
        try:
            fn()
            log("%s done" % name)
        except Exception as e:
            unreal.log_error("[DeadIron] fix: %s failed: %s" % (name, e))


if __name__ == "__main__":
    build()

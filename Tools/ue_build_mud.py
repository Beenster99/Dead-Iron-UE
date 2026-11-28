"""The flung mud's assets (Docs/Mud.md).

    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_mud.py" -unattended

(an ABSOLUTE path; run any time after the project compiles, BEFORE ue_build_workshop.py and
ue_build_vehicle_materials.py, whose truck materials read the coat's atlas; safe to run again). Makes:
  /Game/Mud/SM_MudGlob    a lumpy glob (Data/Mud/glob.obj, from Tools/mud/make_mud_meshes.py)
  /Game/Mud/SM_MudFleck   a fleck of spray (Data/Mud/fleck.obj)
  /Game/Mud/M_MudFlung    their material: wet peaty mud, each bit a little different (two sided, instanced)
  /Game/Mud/RT_MudCoat    the trucks' mud coats, one tile each (Tools/mud/mud_nodes.py; 2048 square RGBA8)
Ends "[DeadIron] mud assets PASS".
"""
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "mud"))
import mud_nodes  # noqa: E402

DIR = "/Game/Mud"
DATA = os.path.normpath(os.path.join(HERE, "..", "Data", "Mud"))
mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
ok = True


def log(msg):
    unreal.log("[DeadIron] " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # noqa: BLE001 - engine versions differ
        unreal.log_warning("[DeadIron] mud: %s.%s: %s" % (obj.get_name(), prop, e))
        return False


def node(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        try_set(e, k, v)
    return e


# ---- The meshes ----
def import_mesh(obj, name):
    global ok
    path = os.path.join(DATA, obj)
    if not os.path.exists(path):
        unreal.log_error("[DeadIron] mud: %s missing (python3 Tools/mud/make_mud_meshes.py)" % path)
        ok = False
        return None
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", DIR)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", True)
    asset_tools.import_asset_tasks([t])
    mesh = unreal.load_asset(DIR + "/" + name)
    if not isinstance(mesh, unreal.StaticMesh):
        unreal.log_error("[DeadIron] mud: %s didn't import as a static mesh" % obj)
        ok = False
        return None
    # Bits of mud: no collision, no shadow of their own, no lightmap.
    try:
        unreal.EditorStaticMeshLibrary.remove_collisions(mesh)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] mud: %s collision: %s" % (name, e))
    return mesh


glob = import_mesh("glob.obj", "SM_MudGlob")
fleck = import_mesh("fleck.obj", "SM_MudFleck")

# ---- Their material ----
mpath = DIR + "/M_MudFlung"
if assets.does_asset_exist(mpath):
    assets.delete_asset(mpath)
m = asset_tools.create_asset("M_MudFlung", DIR, unreal.Material, unreal.MaterialFactoryNew())
try_set(m, "two_sided", True)
try_set(m, "used_with_instanced_static_meshes", True)
# Wet peat and clay: dark brown, each bit a little lighter or darker, redder or greyer.
rnd = node(m, unreal.MaterialExpressionPerInstanceRandom, -900, 0)
dark = node(m, unreal.MaterialExpressionConstant3Vector, -700, -150, constant=unreal.LinearColor(0.040, 0.030, 0.020, 1))
light = node(m, unreal.MaterialExpressionConstant3Vector, -700, -50, constant=unreal.LinearColor(0.095, 0.072, 0.050, 1))
mix = node(m, unreal.MaterialExpressionLinearInterpolate, -450, -100)
mel.connect_material_expressions(dark, "", mix, "A")
mel.connect_material_expressions(light, "", mix, "B")
mel.connect_material_expressions(rnd, "", mix, "Alpha")
mel.connect_material_property(mix, "", unreal.MaterialProperty.MP_BASE_COLOR)
# Wet: it catches the light (rougher on the drier bits).
r_lo = node(m, unreal.MaterialExpressionConstant, -700, 100, r=0.28)
r_hi = node(m, unreal.MaterialExpressionConstant, -700, 180, r=0.55)
rough = node(m, unreal.MaterialExpressionLinearInterpolate, -450, 120)
mel.connect_material_expressions(r_lo, "", rough, "A")
mel.connect_material_expressions(r_hi, "", rough, "B")
mel.connect_material_expressions(rnd, "", rough, "Alpha")
mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(m)
assets.save_loaded_asset(m)

for mesh in (glob, fleck):
    if mesh:
        mesh.set_material(0, m)
        assets.save_loaded_asset(mesh)

# ---- The trucks' coats ----
rt = mud_nodes.atlas()
if rt is None:
    ok = False
else:
    log("mud: %s %dx%d" % (rt.get_path_name(), rt.get_editor_property("size_x"), rt.get_editor_property("size_y")))

log("mud assets PASS" if ok else "mud assets FAILED")

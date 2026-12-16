"""The flung mud's assets (Docs/Mud.md).

    UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\\Tools\\ue_build_mud.py" -unattended

(an ABSOLUTE path; run any time after the project compiles, BEFORE ue_build_workshop.py and
ue_build_vehicle_materials.py, whose truck materials read the coat's atlas; safe to run again). Makes:
  /Game/Mud/SM_MudGlob0..2  three smooth, lumpy globs, 320 triangles each (Data/Mud/glob*.obj, from
                            Tools/mud/make_mud_meshes.py, with their own smooth normals)
  /Game/Mud/SM_MudFleck     a droplet of spray, 80 triangles (Data/Mud/fleck.obj)
  /Game/Mud/M_MudFlung      their material: wet peat and clay, glossy, each glob its own shade (Tools/mud/flung.hlsl)
  /Game/Mud/M_MudLump       the lumps that gather in treads and arches: packed earth (Tools/mud/lump.hlsl)
  /Game/Mud/SM_MudClump0-2  their shapes: squeezed, torn lumps (Data/Mud/clump*.obj)
  /Game/Mud/SM_MudPat0-2    the mud caked on her arches and flaps, flat pats (Data/Mud/pat*.obj)
  /Game/Mud/SM_MudBand      the mud packed round a tyre's tread, one hoop (Data/Mud/band.obj)
  /Game/Mud/SM_WashDrop     the pressure washer's water drop (the fleck's shape) and M_WashDrop, clear water, glossy
  /Game/Mud/NS_DIMudFling   the Niagara GPU system that throws the mud off the tyres (clods, globs, spray),
                            flies it, strikes the scene's distance fields with it, splats it on the trucks and
                            keeps their coats: UDIFxNiagaraBuilder, from Tools/mud/niagara_mud.hlsl
  /Game/Mud/M_MudStuck      the mud stuck on walls, posts and buildings: a deferred (DBuffer) decal material, its
                            streak's shape from the decal's colour (Tools/mud/stuck.hlsl; Mud/DIMudStuck.cpp)
  /Game/Mud/RT_MudCoat    the trucks' mud coats, one tile each, written by NS_DIMudFling (Tools/mud/mud_nodes.py;
                            2048 square RGBA8, a UAV)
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
    # Keep the file's own smooth normals (a glob is round, never faceted).
    try:
        sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        bs = sme.get_lod_build_settings(mesh, 0)
        bs.set_editor_property("recompute_normals", False)
        bs.set_editor_property("recompute_tangents", True)
        try:
            bs.set_editor_property("remove_degenerates", False)
        except Exception:  # noqa: BLE001
            pass
        sme.set_lod_build_settings(mesh, 0, bs)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] mud: %s build settings: %s" % (name, e))
    # No Nanite: these are tiny, moving instances, and Nanite's fallback mesh (what the triangle count and
    # the instanced draw see) thinned the globs from 320 to under 300 triangles on the PC (0.4.0).
    try:
        ns = mesh.get_editor_property("nanite_settings")
        if ns.get_editor_property("enabled"):
            ns.set_editor_property("enabled", False)
            try:
                sme.set_nanite_settings(mesh, ns, True)
            except Exception:  # noqa: BLE001
                mesh.set_editor_property("nanite_settings", ns)
            log("mud: %s Nanite turned off" % name)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] mud: %s nanite: %s" % (name, e))
    # Bits of mud: no collision, no shadow of their own, no lightmap.
    try:
        unreal.EditorStaticMeshLibrary.remove_collisions(mesh)
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("[DeadIron] mud: %s collision: %s" % (name, e))
    return mesh


globs = [import_mesh("glob%d.obj" % i, "SM_MudGlob%d" % i) for i in range(3)]
fleck = import_mesh("fleck.obj", "SM_MudFleck")
# (The first build's single faceted glob, replaced by the three smooth ones.)
if assets.does_asset_exist(DIR + "/SM_MudGlob"):
    assets.delete_asset(DIR + "/SM_MudGlob")
for mesh in globs + [fleck]:
    if mesh:
        tris = mesh.get_num_triangles(0) if hasattr(mesh, "get_num_triangles") else -1
        log("mud: %s %d triangles" % (mesh.get_name(), tris))

# ---- Their material ----
mpath = DIR + "/M_MudFlung"
if assets.does_asset_exist(mpath):
    assets.delete_asset(mpath)
m = asset_tools.create_asset("M_MudFlung", DIR, unreal.Material, unreal.MaterialFactoryNew())
try_set(m, "two_sided", True)
try_set(m, "used_with_instanced_static_meshes", True)
try_set(m, "used_with_niagara_mesh_particles", True)
# Wet peat and clay (Tools/mud/flung.hlsl): each glob its own shade, grit, glossy wet patches.
with open(os.path.join(HERE, "mud", "flung.hlsl"), "r", encoding="utf-8") as f:
    code = f.read()
pos = node(m, unreal.MaterialExpressionLocalPosition, -900, -100)
# Each glob's own random: the instance's (the instanced stand-in) or the particle's (NS_DIMudFling); the
# other reads 0 where it doesn't apply, so their sum is whichever drew it.
rnd = node(m, unreal.MaterialExpressionAdd, -900, 50)
mel.connect_material_expressions(node(m, unreal.MaterialExpressionPerInstanceRandom, -1100, 0), "", rnd, "A")
mel.connect_material_expressions(node(m, unreal.MaterialExpressionParticleRandom, -1100, 100), "", rnd, "B")
look = node(m, unreal.MaterialExpressionCustom, -600, 0)
try_set(look, "code", code)
try_set(look, "description", "Mud: wet peat and clay")
try_set(look, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
ins = []
for n in ("P", "R"):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", n)
    ins.append(ci)
try_set(look, "inputs", ins)
mel.connect_material_expressions(pos, "", look, "P")
mel.connect_material_expressions(rnd, "", look, "R")
col = node(m, unreal.MaterialExpressionComponentMask, -350, -50, r=True, g=True, b=True, a=False)
mel.connect_material_expressions(look, "", col, "")
rough = node(m, unreal.MaterialExpressionComponentMask, -350, 80, r=False, g=False, b=False, a=True)
mel.connect_material_expressions(look, "", rough, "")
mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
spec = node(m, unreal.MaterialExpressionConstant, -350, 180, r=0.35)  # (wet: water's own 0.5 is a mirror; rough clay keeps it dull)
mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
mel.recompile_material(m)
assets.save_loaded_asset(m)

for mesh in globs + [fleck]:
    if mesh:
        mesh.set_material(0, m)
        assets.save_loaded_asset(mesh)
    else:
        ok = False

# ---- The mud that gathers: lumps packed in her treads, caked in her arches (Mud/DIMudClumps.cpp) ----
lpath = DIR + "/M_MudLump"
if assets.does_asset_exist(lpath):
    assets.delete_asset(lpath)
lm = asset_tools.create_asset("M_MudLump", DIR, unreal.Material, unreal.MaterialFactoryNew())
try_set(lm, "used_with_instanced_static_meshes", True)
# Packed earth, browner and lighter than the flung peat (Tools/mud/lump.hlsl).
with open(os.path.join(HERE, "mud", "lump.hlsl"), "r", encoding="utf-8") as f:
    lcode = f.read()
lpos = node(lm, unreal.MaterialExpressionLocalPosition, -900, -100)
lrnd = node(lm, unreal.MaterialExpressionPerInstanceRandom, -900, 50)
llook = node(lm, unreal.MaterialExpressionCustom, -600, 0)
try_set(llook, "code", lcode)
try_set(llook, "description", "Mud: packed lumps")
try_set(llook, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
lins = []
for n in ("P", "R"):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", n)
    lins.append(ci)
try_set(llook, "inputs", lins)
mel.connect_material_expressions(lpos, "", llook, "P")
mel.connect_material_expressions(lrnd, "", llook, "R")
lcol = node(lm, unreal.MaterialExpressionComponentMask, -350, -50, r=True, g=True, b=True, a=False)
mel.connect_material_expressions(llook, "", lcol, "")
lrough = node(lm, unreal.MaterialExpressionComponentMask, -350, 80, r=False, g=False, b=False, a=True)
mel.connect_material_expressions(llook, "", lrough, "")
mel.connect_material_property(lcol, "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(lrough, "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(node(lm, unreal.MaterialExpressionConstant, -350, 180, r=0.4), "", unreal.MaterialProperty.MP_SPECULAR)
mel.recompile_material(lm)
assets.save_loaded_asset(lm)
log("mud: M_MudLump built")
# Their shapes: squeezed and torn lumps (Data/Mud/clump*.obj, Tools/mud/make_mud_meshes.py), in M_MudLump.
for i in range(3):
    cm = import_mesh("clump%d.obj" % i, "SM_MudClump%d" % i)
    if cm:
        cm.set_material(0, lm)
        assets.save_loaded_asset(cm)
        log("mud: SM_MudClump%d %d triangles" % (i, cm.get_num_triangles(0) if hasattr(cm, "get_num_triangles") else -1))
    else:
        ok = False
# The mud caked on her arches and flaps: flat pats of a layer that run together (Data/Mud/pat*.obj).
for i in range(3):
    pm = import_mesh("pat%d.obj" % i, "SM_MudPat%d" % i)
    if pm:
        pm.set_material(0, lm)
        assets.save_loaded_asset(pm)
        log("mud: SM_MudPat%d built" % i)
    else:
        ok = False
# The mud packed round a tyre's tread: one smooth hoop (Data/Mud/band.obj), drawn at the mud's level (DIMudClumps::Tread).
bm = import_mesh("band.obj", "SM_MudBand")
if bm:
    bm.set_material(0, lm)
    assets.save_loaded_asset(bm)
    log("mud: SM_MudBand built")
else:
    ok = False

# ---- The washer's water (its drops are NS_DIMudFling's: Mud/UDIMudSubsystem::JetWater) ----
drop = import_mesh("fleck.obj", "SM_WashDrop")
wpath = DIR + "/M_WashDrop"
if assets.does_asset_exist(wpath):
    assets.delete_asset(wpath)
w = asset_tools.create_asset("M_WashDrop", DIR, unreal.Material, unreal.MaterialFactoryNew())
try_set(w, "used_with_niagara_mesh_particles", True)
# Lit (never emissive: the shed's exposure would leave a glow too dim or too bright), pale and glossy, so the sun and
# the shed's lamps catch it as a white streak of water.
mel.connect_material_property(node(w, unreal.MaterialExpressionConstant3Vector, -350, -50, constant=unreal.LinearColor(0.62, 0.68, 0.74, 1.0)), "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(node(w, unreal.MaterialExpressionConstant, -350, 60, r=0.06), "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(node(w, unreal.MaterialExpressionConstant, -350, 140, r=0.6), "", unreal.MaterialProperty.MP_SPECULAR)
mel.recompile_material(w)
assets.save_loaded_asset(w)
if drop:
    drop.set_material(0, w)
    assets.save_loaded_asset(drop)
else:
    ok = False

# ---- The mud stuck on walls, posts and buildings (Mud/DIMudStuck.cpp places the decals) ----
spath = DIR + "/M_MudStuck"
if assets.does_asset_exist(spath):
    assets.delete_asset(spath)
sm = asset_tools.create_asset("M_MudStuck", DIR, unreal.Material, unreal.MaterialFactoryNew())
try_set(sm, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
try_set(sm, "material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
with open(os.path.join(HERE, "mud", "stuck.hlsl"), "r", encoding="utf-8") as f:
    scode = f.read()
uv = node(sm, unreal.MaterialExpressionTextureCoordinate, -1100, 0)
decal_color_cls = getattr(unreal, "MaterialExpressionDecalColor", None)
if decal_color_cls is None:
    unreal.log_error("[DeadIron] mud: no MaterialExpressionDecalColor in this engine: M_MudStuck can't read its splat's state")
    ok = False
dcol = node(sm, decal_color_cls, -1100, 150) if decal_color_cls else node(sm, unreal.MaterialExpressionConstant4Vector, -1100, 150)
# (Its face's way and its box's: it draws only on faces looking out the way its box was laid, stuck.hlsl.)
wp = node(sm, unreal.MaterialExpressionWorldPosition, -1100, 300)
wpt = getattr(getattr(unreal, "WorldPositionIncludedOffsets", None), "WPT_CAMERA_RELATIVE", None)
if wpt is None or not try_set(wp, "world_position_shader_offset", wpt):
    unreal.log_error("[DeadIron] mud: M_MudStuck can't take a camera-relative world position: its decals draw on every face in their box")
    ok = False
axc = node(sm, unreal.MaterialExpressionConstant3Vector, -1300, 420, constant=unreal.LinearColor(1.0, 0.0, 0.0, 0.0))
ax = node(sm, unreal.MaterialExpressionTransform, -1100, 420)
try_set(ax, "transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
try_set(ax, "transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
mel.connect_material_expressions(axc, "", ax, "")
outs = []
for mode, y in ((0, -100), (1, 200)):
    c = node(sm, unreal.MaterialExpressionCustom, -700, y)
    try_set(c, "code", scode)
    try_set(c, "description", "Mud stuck: look" if mode == 0 else "Mud stuck: relief")
    try_set(c, "output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n in ("UV", "C", "Mode", "WP", "Ax"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    try_set(c, "inputs", ins)
    mel.connect_material_expressions(uv, "", c, "UV")
    mel.connect_material_expressions(dcol, "RGBA" if decal_color_cls else "", c, "C")  # (its first pin is RGB: A, the box's shape, is only on RGBA)
    mel.connect_material_expressions(node(sm, unreal.MaterialExpressionConstant, -900, y + 80, r=float(mode)), "", c, "Mode")
    mel.connect_material_expressions(wp, "", c, "WP")
    mel.connect_material_expressions(ax, "", c, "Ax")
    outs.append(c)
scol = node(sm, unreal.MaterialExpressionComponentMask, -400, -150, r=True, g=True, b=True, a=False)
mel.connect_material_expressions(outs[0], "", scol, "")
sop = node(sm, unreal.MaterialExpressionComponentMask, -400, -50, r=False, g=False, b=False, a=True)
mel.connect_material_expressions(outs[0], "", sop, "")
snrm = node(sm, unreal.MaterialExpressionComponentMask, -400, 150, r=True, g=True, b=True, a=False)
mel.connect_material_expressions(outs[1], "", snrm, "")
srough = node(sm, unreal.MaterialExpressionComponentMask, -400, 260, r=False, g=False, b=False, a=True)
mel.connect_material_expressions(outs[1], "", srough, "")
mel.connect_material_property(scol, "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(sop, "", unreal.MaterialProperty.MP_OPACITY)
mel.connect_material_property(snrm, "", unreal.MaterialProperty.MP_NORMAL)
mel.connect_material_property(srough, "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(sm)
assets.save_loaded_asset(sm)
# (A material that fails to compile is drawn as the default one: no instructions, so not a PASS.)
sn = mel.get_statistics(sm).get_editor_property("num_pixel_shader_instructions")
if sn > 0:
    log("mud: M_MudStuck made (decals for mud on walls and posts), %d pixel instructions" % sn)
else:
    unreal.log_error("[DeadIron] mud: M_MudStuck did not compile (see LogShaderCompilers above)")
    ok = False

# ---- The trucks' coats ----
rt = mud_nodes.atlas()
if rt is None:
    ok = False
else:
    log("mud: %s %dx%d" % (rt.get_path_name(), rt.get_editor_property("size_x"), rt.get_editor_property("size_y")))


# ---- The Niagara system: the fling and the coats ----
builder = getattr(unreal, "DIFxNiagaraBuilder", None)
if builder is None:
    unreal.log_error("[DeadIron] mud: no DIFxNiagaraBuilder (build the editor first)")
    ok = False
else:
    err = builder.build_mud_niagara()
    if err:
        unreal.log_error("[DeadIron] mud: NS_DIMudFling: " + err)
        ok = False
    else:
        log("mud: NS_DIMudFling made (the fling and the coats, GPU)")

log("mud assets PASS" if ok else "mud assets FAILED")

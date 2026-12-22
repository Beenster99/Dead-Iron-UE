import sys,unreal
from pathlib import Path
root=Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
import runpy
if not (root/"Tools/graphics/make_inserts.py").exists():
    raise RuntimeError("Expected the graphics integration project")
sys.path.insert(0,str(root/"Tools"))
runpy.run_path(str(root/"Tools/graphics/make_inserts.py"))
sys.path.insert(0,str(root/"Tools/vehicles"))
import ue_import_vehicles as imp
imp.DEST="/Game/ScoutCombinedStaging"
def slots(mesh):
    return {str(v.get_editor_property("material_slot_name")).lower():i for i,v in enumerate(mesh.get_editor_property("static_materials"))}
pending=[]
for path in sorted((root/"Saved/ScoutInserts").glob("*.glb")):
    pid=path.stem
    name="SM_Scout_"+pid
    base=unreal.load_asset("/Game/Vehicles/Scout/"+name)
    src=imp.import_mesh(str(path),"scout",name)
    assert src != base
    imp.rust_uvs(src)
    imp.wear_uvs(src)
    orig=slots(base)
    if set(orig)!=set(slots(src)): raise RuntimeError(str((orig,slots(src))))
    mats={k:base.get_material(i) for k,i in orig.items()}
    for key,i in slots(src).items():
        src.set_material(i,mats[key])
    old=base.get_num_triangles(0)
    collisions=imp.sme.get_simple_collision_count(base)
    if imp.sme.set_lod_from_static_mesh(base,0,src,0,True)!=0:raise RuntimeError(pid+" LOD0")
    imp.rust_uvs(base)
    imp.wear_uvs(base)
    new=base.get_num_triangles(0)
    if orig!=slots(base) or any(base.get_material(i)!=mats[k] for k,i in orig.items()):raise RuntimeError(pid+" materials")
    if imp.sme.get_simple_collision_count(base)!=collisions:raise RuntimeError(pid+" collision")
    if new<old or not imp.has_fine_uvs(base):raise RuntimeError(str((pid,old,new,"geometry")))
    unreal.log("SCOUT INSERT "+pid+" "+str((old,new,orig,collisions)))
    pending.append(base)
if len(pending)!=10:raise RuntimeError("mesh count")
for mesh in pending:
    if not imp.eal.save_loaded_asset(mesh,False):raise RuntimeError(mesh.get_name())
unreal.log("SCOUT FITTINGS READY")

"""Update the fitted and loose fasteners shared by all vehicles."""
from pathlib import Path
import sys, unreal
root=Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
sys.path.insert(0,str(root/"Tools"))
import ue_build_workshop as workshop
import struct,json
sme=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for stem,name in workshop.BOLTS:
    glb=root/"Data/Workshop/Bolts"/(stem+".glb")
    raw=glb.read_bytes()
    doc=json.loads(raw[20:20+struct.unpack_from("<I",raw,12)[0]])
    triangles=sum(doc["accessors"][prim["indices"]]["count"]//3 for prim in doc["meshes"][0]["primitives"])
    workshop.import_small(str(glb),"/Game/FittingStage",name,stem)
    src=unreal.load_asset("/Game/FittingStage/"+name)
    base=unreal.load_asset("/Game/Workshop/"+name)
    mat=base.get_material(0)
    # The copy reuses a slot only where the material matches: else it adds one with the staging material, which then ships.
    src.set_material(0,mat)
    if sme.set_lod_from_static_mesh(base,0,src,0,True)!=0: raise RuntimeError(name)
    sme.set_lod_material_slot(base,0,0,0)
    base.set_editor_property("static_materials",list(base.get_editor_property("static_materials"))[:1])
    base.set_material(0,mat)
    if (sme.get_number_materials(base),sme.get_lod_material_slot(base,0,0))!=(1,0) or base.get_material(0)!=mat or "/FittingStage/" in mat.get_path_name():
        raise RuntimeError((name,"material slots"))
    if base.get_num_triangles(0)!=triangles: raise RuntimeError((name,base.get_num_triangles(0),triangles))
    if not unreal.EditorAssetLibrary.save_loaded_asset(base,False): raise RuntimeError(name)
    unreal.log("HARDWARE "+name+" "+str(triangles))
unreal.log("HARDWARE READY")

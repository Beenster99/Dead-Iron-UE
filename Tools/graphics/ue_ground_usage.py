"""Bring an already-built Estate ground parent up to date without rebuilding the map."""
import unreal

ground = unreal.load_asset("/Game/Map/M_EstateGround")
if not ground.get_editor_property("used_with_instanced_static_meshes"):
    ground.set_editor_property("used_with_instanced_static_meshes", True)
    unreal.MaterialEditingLibrary.recompile_material(ground)
    if not unreal.EditorAssetLibrary.save_loaded_asset(ground, False):
        raise RuntimeError("Failed to save M_EstateGround")
unreal.log("GROUND USAGE READY")

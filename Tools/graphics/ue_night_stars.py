"""Refresh just the star shader in the existing weather material."""
import ast
from pathlib import Path
import unreal

source = Path(unreal.Paths.project_dir()) / "Tools/ue_build_weather.py"
tree = ast.parse(source.read_text(encoding="utf-8-sig"))
code = next(ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign)
            and getattr(n.targets[0], "id", None) == "STARS_HLSL")
mat = unreal.load_asset("/Game/Weather/M_DIStars")
mel = unreal.MaterialEditingLibrary
node = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
if not isinstance(node, unreal.MaterialExpressionCustom) or "StarTex" not in node.get_editor_property("code"):
    raise RuntimeError("Unexpected star material graph")
node.modify()
node.set_editor_property("code", code)
mel.recompile_material(mat)
if not unreal.EditorAssetLibrary.save_loaded_asset(mat, False):
    raise RuntimeError("Could not save stars")
unreal.log("Updated M_DIStars")

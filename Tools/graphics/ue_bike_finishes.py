"""Refresh existing bike materials, including local purchases, without reimporting geometry."""
import json
from pathlib import Path
import sys
import unreal

root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
sys.path.insert(0, str(root/"Tools/bikes"))
import ue_import_bikes as bikes

materials = bikes.parents()
data = Path(bikes.DATA)
ids = {p.parent.name for folder in (data, Path(bikes.BOUGHT)) for p in folder.glob("*/model.json")}
for bike in sorted(ids):
    folder = Path(bikes.bike_dir(bike))
    name = bikes.title(bike)
    meshes = slots = 0
    for part in json.loads((folder/"model.json").read_text())["groups"]:
        path = f"{bikes.DEST}/{name}/SM_{name}_{part['id']}"
        if not bikes.eal.does_asset_exist(path):
            unreal.log_warning("Unbuilt bike group " + path)
            continue
        mesh = unreal.load_asset(path)
        slots += bikes.dress(mesh, str(folder/part["file"]), materials)
        meshes += 1
        if not bikes.eal.save_loaded_asset(mesh, False):
            raise RuntimeError(path)
    if meshes and not slots:
        raise RuntimeError(bike)
    unreal.log(f"BIKE FINISH {bike} {meshes} groups, {slots} slots")
unreal.log("BIKE FINISH READY")

"""Rebuild the optional graphics assets after stock builders. Never alter wall tint."""
from pathlib import Path
import unreal, runpy, os, sys
root=Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
tools=root/"Tools"
sys.path.insert(0, str(tools/"map"))
old = os.environ.get("DI_ESTATE_LIBRARY")
try:
    os.environ["DI_ESTATE_LIBRARY"]="1"
    estate=runpy.run_path(str(tools/"map/ue_build_estate.py"))
    estate["ensure_estate_fallback"](unreal.load_asset("/Game/Map/Far/Far_Field_NE/StaticMeshes/Far_Field_NE"))
finally:
    if old is None:
        os.environ.pop("DI_ESTATE_LIBRARY", None)
    else:
        os.environ["DI_ESTATE_LIBRARY"]=old
for script in ("graphics/ue_fasteners.py", "lights/ue_import_glare.py", "shed/ue_shed_air.py", "graphics/ue_scout.py"):
    runpy.run_path(str(tools/script),run_name="__main__")
import ue_build_workshop as workshop
import ue_build_vehicle_materials as vehicle
import json
workshop.vehicle_surface_material()
parents = {k:vehicle.bare_material(k) for k in vehicle.KINDS}
parents["Paint"] = unreal.load_asset(vehicle.PAINT)
assert parents["Paint"]
for kind in sorted(json.loads((root/"Data/Vehicles/index.json").read_text())["kinds"]):
    meshes, slots = vehicle.dress_all(parents, only=kind)
    if not meshes or not slots:
        raise RuntimeError(kind)
    unreal.log("FLEET DETAIL %s %d meshes, %d slots" % (kind, meshes, slots))
runpy.run_path(str(tools/"graphics/ue_splines.py"),run_name="__main__")
runpy.run_path(str(tools/"graphics/ue_bike_finishes.py"),run_name="__main__")
runpy.run_path(str(tools/"graphics/ue_ground_usage.py"),run_name="__main__")
unreal.log("INTEGRATION READY")

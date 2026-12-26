"""Keep all rope parents usable after rebuilding shared materials."""
import json
from pathlib import Path
import sys
import unreal

root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
sys.path.insert(0, str(root/"Tools/physics"))
import ue_import_ropes as ropes

models = json.loads((root/"Data/Physics/ropes.json").read_text())["ropes"]
for path in sorted({r["material"] for r in models.values() if r.get("material")} | {ropes.LEAD_LOOK}):
    if not ropes.spline_usage(path):
        raise RuntimeError(path)
unreal.log("SPLINES READY")

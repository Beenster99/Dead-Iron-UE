"""Produce repeatable fleet inspection cameras in the vehicle design frame."""
from pathlib import Path
import json

root = Path(__file__).resolve().parents[2]
vehicles = root / "Data/Vehicles"
cabs = json.loads((vehicles / "cabs.json").read_text())
moments = []
for kind in sorted(json.loads((vehicles / "index.json").read_text())["kinds"]):
    truck = dict(kind=kind, frame="shed", at=[500, 1300, 0], yaw=0)
    common = dict(map="Estate", frame="truck", clock=13.3, day=254,
                  weather="dry 24", truck=truck, proves="Inspect material and exposure")
    scale = 0.73 if kind in ("scout", "wayfarer", "boxtrailer") else (1.75 if kind == "sixty" else 1)
    moments.append(dict(common, id=kind, title=kind, fov=70, wait=6, look=[0, -45, 112*scale],
                        **{"from": [-410*scale, -650*scale, 188*scale]}))
    if kind in cabs:
        x, y, z = (round(v*100, 2) for v in cabs[kind]["eye"])
        moments.append(dict(common, id=kind+"-cab", title=kind+" cab", fov=89, wait=4,
                            look=[x+40, z-165, y-48], **{"from": [x, z, y]}))
(root/"Saved/FleetMoments.json").write_text(json.dumps(dict(moments=moments), indent=2))

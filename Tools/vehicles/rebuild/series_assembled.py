"""Refresh the two station wagon preview models after splitting wipers and baking wear.

Use bpy 5.3.0. In each blender/<kind>.py --only list, take the
corresponding PARTS below except wiperL, wiperR and spareWheel. Those
are separate parts. Keep the rear spare on the Scout as built.

After both Blender exports, in order from the root of the repository:

    python Tools/vehicles/rebuild/rust_boxes.py
    python Tools/vehicles/rebuild/finish_vehicle.py scout
    python Tools/vehicles/rebuild/finish_vehicle.py wayfarer
    python Tools/vehicles/wipers.py
    python Tools/vehicles/rebuild/finish_vehicle.py scout
    python Tools/vehicles/rebuild/finish_vehicle.py wayfarer
    python Tools/vehicles/roof_kit.py

The second measurement counts the wipers once after the split. Bake
each changed part (including the wipers) with wear/bake_wear.py <kind>
--only <ids>. Then refresh the assembly, collision and radio mounts:

    python Tools/vehicles/rebuild/series_assembled.py
    python Tools/vehicles/part_collision.py scout wayfarer
    python Tools/radio/place_cab_sets.py

The legacy node lists predate the rear passenger doors and wipers. Reuse all
existing part names, add the missing nodes at their own pivots and compact
the geometry with the same kit writer used by the other rebuilt trucks.
"""

import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "kit"))
from swap_assembled import read_glb, swap, write_glb  # noqa: E402

PANELS = (
    "wingL",
    "wingR",
    "grille",
    "lid",
    "lampL",
    "lampR",
    "bumper",
    "screenFrame",
    "wiperL",
    "wiperR",
    "doorL",
    "doorR",
    "sideL",
    "sideR",
    "tailgate",
)
PARTS = {
    "scout": PANELS + ("spareWheel",),
    "wayfarer": PANELS
    + ("innerWingL", "innerWingR", "scuttle", "screen", "roof", "doorRL", "doorRR", "tailWindow", "fixtures"),
}


def refresh(kind, ids):
    root = HERE.parents[2] / "Data" / "Vehicles" / kind
    vehicle = json.loads((root / "vehicle.json").read_text(encoding="utf-8"))
    path = root / (kind + "_assembled.glb")
    doc, binary = read_glb(path)
    nodes = doc["nodes"]
    existing = {n.get("name") for n in nodes}
    slots = doc["scenes"][doc.get("scene", 0)]["nodes"]
    for pid in ids:
        if pid not in existing:
            slots.append(len(nodes))
            nodes.append({"name": pid})
    # Reuse existing slots and take new colours from the game swatches.
    materials = {m["name"]: m for m in doc["materials"]}
    for p in vehicle["parts"]:
        if p["id"] not in ids:
            continue
        for surface in p["surfaces"]:
            tag = surface["tag"]
            if tag not in materials:
                mat = {
                    "name": tag,
                    "pbrMetallicRoughness": {
                        "baseColorFactor": surface["color"] + [0.32 if tag == "glass" else 1],
                        "roughnessFactor": surface["roughness"],
                        "metallicFactor": surface["metallic"],
                    },
                }
                if tag == "glass":
                    mat["alphaMode"] = "BLEND"
                materials[tag] = mat
                doc["materials"].append(mat)
    write_glb(path, doc, binary)
    swap(kind, ids)


if __name__ == "__main__":
    for kind, ids in PARTS.items():
        refresh(kind, ids)

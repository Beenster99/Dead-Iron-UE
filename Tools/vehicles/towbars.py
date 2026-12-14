"""Towbars with a 50 mm ball on the Scout and the Kintail Wayfarer (the person, 9 Dec 2026: "I was thinking of the
scout and kin tail using this trailer, please add towbars to both vehicles"). Docs/CarTrailer.md.

Each is a part of its own, `towbar`, bolted to the truck's rear crossmember, made in Blender with the rebuild's
shapes (Tools/vehicles/rebuild/blender/kit_shapes.py), in the period way of a 1970s British 4x4:

  * the Scout: a square cross tube bolted by an end plate to each end of her rear crossmember (her crossmember is
    open in the middle), a drilled drop plate at its middle, a tongue and the ball on its neck;
  * the Wayfarer: a drilled drop plate bolted to the middle of her rear crossmember, gussets, a tongue and the ball.

The ball's centre is the truck's rear tow point (Data/Sim/Vehicles/<kind>.json towPoints.rear), where a trailer's
coupling head rides. Writes parts/towbar.glb, the part's place in vehicle.json (bolts, 14 or 11 kg, "hiddenBy":
the upgrades bolted in the same place, which carry their own towing jaw), its "added" allowance in changes.json,
then run Tools/vehicles/rebuild/finish_vehicle.py <kind> for its bounds and triangles.

    python3.11 Tools/vehicles/towbars.py          (Blender's bpy module, as the rebuild scripts)
    python3 Tools/vehicles/rebuild/finish_vehicle.py scout; python3 Tools/vehicles/rebuild/finish_vehicle.py wayfarer

Running it again rebuilds the same part in the same place. (glTF frame, as every rebuild script: x left, y up,
z forward; her tail is -z.)
"""
import json
import os
import sys

import bpy  # noqa: F401  (first: it makes bmesh and mathutils importable)

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "rebuild", "blender"))
import kit_vehicle as kv  # noqa: E402
from kit_shapes import Part  # noqa: E402

ROOT = kv.ROOT
WHY = ("The person, 9 Dec 2026: \"I was thinking of the scout and kin tail using this trailer, please add towbars to both "
       "vehicles\" (the Carradale car transporter, Docs/CarTrailer.md). A new bolted part, towbar: a 50 mm ball on a drop "
       "plate at her rear crossmember, its centre her rear tow point.")
TAGS = ["paint_frame", "raw_steel", "black_metal"]
SURF = {
    "paint_frame": {"tag": "paint_frame", "finish": "paint", "paintable": True, "color": [0.0252, 0.0273, 0.0284], "metallic": 0, "roughness": 0.7},
    "raw_steel": {"tag": "raw_steel", "finish": "cat_raw_steel", "paintable": False, "color": [0.2705, 0.2961, 0.3231], "metallic": 1, "roughness": 0.55},
    "black_metal": {"tag": "black_metal", "finish": "cat_black_metal", "paintable": False, "color": [0.0075, 0.008, 0.0086], "metallic": 0.6, "roughness": 0.6},
}

# Each kind: the ball's centre (glTF), the crossmember face the drop plate (or the cross tube's end plates) bolt to.
SPEC = {
    "scout": {"ball": (0.0, 0.505, -2.015), "face": -1.8737, "tube": True, "mass": 14, "hiddenBy": ["upg_rearWinch"]},
    "wayfarer": {"ball": (0.0, 0.47, -2.80), "face": -2.62, "tube": False, "mass": 11, "hiddenBy": ["upg_towPack", "upg_rearWinch"]},
}


def ball(P, c):
    """The 50 mm ball on its neck, standing on the tongue; a nut under the tongue."""
    x, y, z = c
    P.cyl((x, y - 0.034, z), (0, 1, 0), 0.016, 0.02, "raw_steel", n=20, centred=False, bevel=0.002, r2=0.013)
    P.sweep_ring((x, y, z), (0, 1, 0), [(0.0, -0.023), (0.012, -0.0215), (0.0215, -0.012), (0.025, 0.0), (0.0215, 0.012),
                                       (0.012, 0.0215), (0.0, 0.025)], "raw_steel", n=28)
    P.bolt((x, y - 0.0555, z), (0, -1, 0), "raw_steel", s=0.024, h=0.012, washer=True, stud=0.006)


def build(kind, s):
    bx, by, bz = s["ball"]
    f = s["face"]
    P = Part("towbar", kv.Vector((0.0, by, f)), TAGS)
    bolts = []
    ty0 = by - 0.0555        # the tongue's underside (the ball's nut against it)
    ty1 = by - 0.034         # its top, under the ball's neck
    if s["tube"]:
        # End plates bolted to the crossmember's face either side of its open middle, the cross tube between them.
        for sx in (-1, 1):
            x0, x1 = sorted((sx * 0.52, sx * 0.62))
            P.box((x0, 0.40, f - 0.014), (x1, 0.56, f - 0.0005), "paint_frame", 0.002)
            for y in (0.43, 0.53):
                P.bolt(((x0 + x1) / 2, y, f - 0.014), (0, 0, -1), "raw_steel", s=0.017, h=0.009)
                bolts.append(((x0 + x1) / 2, y, f))
        tz0, tz1 = f - 0.014, f - 0.074
        P.box((-0.62, 0.45, tz1), (0.62, 0.51, tz0), "paint_frame", 0.003)
        for sx in (-1, 1):
            P.box((sx * 0.62 - 0.003, 0.452, tz1 + 0.002), (sx * 0.62 + 0.003, 0.508, tz0 - 0.002), "paint_frame", 0.001)  # end caps
        pz = tz1
    else:
        pz = f
    # The drop plate: drilled for three heights, bolted on (to the tube, or to her crossmember).
    pz1 = pz - 0.012
    P.box((-0.075, ty0 - 0.05, pz1), (0.075, max(ty1 + 0.06, 0.52), pz - 0.0005), "paint_frame", 0.002)
    for y in (ty0 - 0.025, ty1 + 0.035):
        for x in (-0.045, 0.045):
            P.bolt((x, y, pz1), (0, 0, -1), "raw_steel", s=0.017, h=0.009)
            if not s["tube"]:
                bolts.append((x, y, f))
    for y in (ty0 - 0.025, (ty0 + ty1) / 2, ty1 + 0.035):
        P.cyl((0.0, y, pz1 - 0.0005), (0, 0, -1), 0.009, 0.002, "black_metal", n=14, bevel=0.0)   # the spare holes
    # Tongue out to the ball, two gussets under it.
    P.box((-0.035, ty0, bz - 0.04), (0.035, ty1, pz1), "paint_frame", 0.003)
    for x in (-0.03, 0.03):
        P.hull([(x - 0.004, ty0, pz1), (x + 0.004, ty0, pz1), (x - 0.004, ty0 - 0.045, pz1), (x + 0.004, ty0 - 0.045, pz1),
                (x - 0.004, ty0, bz + 0.02), (x + 0.004, ty0, bz + 0.02)], "paint_frame", 0.001)
    ball(P, (bx, by, bz))
    return P, bolts


def place_entry(v, kind, s, bolts, pivot):
    piv = [round(c, 4) for c in pivot]
    e = {"id": "towbar", "group": "part", "label": "Towbar and ball", "file": "parts/towbar.glb", "triangles": 0,
         "pivot": piv, "pivotUE": [round(piv[2] * 100, 4), round(-piv[0] * 100, 4), round(piv[1] * 100, 4)],
         "bounds": {"min": piv, "max": piv}, "surfaces": [SURF[t] for t in TAGS],
         "fixing": "bolts", "drawn": "body", "mass": s["mass"], "grip": [0, 0, round(s["ball"][2] - piv[2], 4)],
         "bolts": [[round(b[0] - piv[0], 4), round(b[1] - piv[1], 4), round(b[2] - piv[2], 4)] for b in bolts],
         "on": [], "under": [], "open": False, "addon": False, "maker": "towbars", "hiddenBy": s["hiddenBy"]}
    parts = [p for p in v["parts"] if p["id"] != "towbar"]
    # (After her chassis frame, where the old parts list keeps it.)
    at = next((i + 1 for i, p in enumerate(parts) if p["id"] == "fixtures"), len(parts))
    parts.insert(at, e)
    v["parts"] = parts


def allow(kind):
    path = os.path.join(ROOT, "Data", "Vehicles", kind, "changes.json")
    ch = json.load(open(path)) if os.path.exists(path) else {"kind": kind, "allow": []}
    ch["allow"] = [a for a in ch.get("allow", []) if a.get("part") != "towbar"]
    ch["allow"].append({"part": "towbar", "fields": ["added"], "why": WHY})
    with open(path, "w") as f:
        f.write(json.dumps(ch, indent=1) + "\n")


def main():
    for kind, s in SPEC.items():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        path = os.path.join(ROOT, "Data", "Vehicles", kind, "vehicle.json")
        v = json.load(open(path))
        P, bolts = build(kind, s)
        place_entry(v, kind, s, bolts, P.pivot)
        with open(path, "w") as fh:
            json.dump(v, fh, indent=1)
            fh.write("\n")
        allow(kind)
        T = kv.Truck(kind)
        T.write({"towbar": P.build()})


if __name__ == "__main__":
    main()

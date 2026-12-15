"""New parts of the Carrick Surveyor III (15 Dec 2026, the person's list for the Surveyor III, Docs/V3.md), made in
Blender with the rebuild's shapes (Tools/vehicles/rebuild/blender/kit_shapes.py) in her raw industrial style:

  * spareCarrier: an upright carrier on the right-hand side of her bed, behind the bed winch: two box-section
    uprights on foot plates bolted through the deck, braced back to it, a cross beam at hub height with the
    wheel's mounting plate and its four carrier studs, a top rail, and rubber-faced chocks the tyre stands in;
  * spareWheel: a whole road wheel (the person: "a fully realistic spare wheel") stood in it, its outer face out,
    its four nuts on the carrier studs: the same mesh as her road wheels (parts/wheel1.glb), the same "swap" as
    her six road wheels, so it goes on any empty hub and any road wheel goes in the carrier
    (Workshop/DITeardownComponent FitPlace, as the Scout's spare: Tools/vehicles/spare_wheel.py).

Both are on her as she comes ("addon": false). Writes parts/<id>.glb, the places in vehicle.json (maker
"surveyor3"), the six road wheels' swap, their allowances in changes.json; then:

    python3.11 Tools/vehicles/surveyor3_parts.py      (Blender's bpy module, as the rebuild scripts)
    python3 Tools/vehicles/rebuild/finish_vehicle.py surveyor
    python3 Tools/vehicles/wear/bake_wear.py surveyor --only spareCarrier,spareWheel

Running it again rebuilds the same parts in the same places. (glTF frame: x her left, y up, z forward.)
"""
import json
import math
import os
import shutil
import sys

import bpy  # noqa: F401  (first: it makes bmesh and mathutils importable)

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "rebuild", "blender"))
import kit_vehicle as kv  # noqa: E402
from kit_shapes import Part  # noqa: E402

ROOT = kv.ROOT
KIND = "surveyor"
MAKER = "surveyor3"
ASK = "The person, 15 Dec 2026, for the Surveyor III: "
SURF = {
    "paint_frame": {"tag": "paint_frame", "finish": "paint", "paintable": True, "color": [0.0252, 0.0273, 0.0284], "metallic": 0, "roughness": 0.7},
    "raw_steel": {"tag": "raw_steel", "finish": "cat_raw_steel", "paintable": False, "color": [0.2582, 0.2789, 0.2961], "metallic": 1, "roughness": 0.55},
    "black_metal": {"tag": "black_metal", "finish": "cat_black_metal", "paintable": False, "color": [0.0075, 0.008, 0.0086], "metallic": 0.6, "roughness": 0.6},
    "rubber": {"tag": "rubber", "finish": "cat_rubber", "paintable": False, "color": [0.0137, 0.0144, 0.0152], "metallic": 0, "roughness": 0.9},
}
SWAP = "wheel_surveyor"

DECK = 1.47                 # her bed's top
# The spare: a right-hand road wheel (outer face to her right, -x) stood upright on the right of her bed behind
# the winch, its tyre in the chocks just clear of the deck.
TYRE_R = 0.612
W_X, W_Z = -0.95, -3.20
W_Y = DECK + 0.02 + TYRE_R
DISC_IN = 0.095             # its disc's inner face, inboard of the wheel's middle
STUD_R = 0.141              # the wheel's four studs (vehicle.json wheel bolts)
U_X0, U_X1 = -0.70, -0.64   # the carrier's uprights, inboard of the tyre (its inner wall at x -0.76)
U_DZ = 0.36                 # each side of the wheel's middle


def carrier():
    P = Part("spareCarrier", kv.Vector((U_X1, DECK, W_Z)), ["paint_frame", "black_metal", "raw_steel", "rubber"])
    bolts = []
    top = W_Y + 0.36
    for s in (-1, 1):
        z = W_Z + s * U_DZ
        # Foot plate through the deck, the upright on it (60 mm box), a gusset each way.
        P.box((U_X0 - 0.07, DECK, z - 0.07), (U_X1 + 0.20, DECK + 0.012, z + 0.07), "paint_frame", 0.002)
        for dx in (-0.045, 0.175):
            for dz in (-0.045, 0.045):
                P.bolt((U_X1 + dx, DECK + 0.012, z + dz), (0, 1, 0), "raw_steel", s=0.016, h=0.008)
                bolts.append((U_X1 + dx, DECK, z + dz))
        P.box((U_X0, DECK + 0.012, z - 0.03), (U_X1, top, z + 0.03), "paint_frame", 0.003)
        P.box((U_X0 - 0.004, top, z - 0.034), (U_X1 + 0.004, top + 0.008, z + 0.034), "paint_frame", 0.001)
        P.hull([(U_X1, DECK + 0.012, z - 0.004), (U_X1, DECK + 0.012, z + 0.004), (U_X1 + 0.12, DECK + 0.012, z - 0.004),
                (U_X1 + 0.12, DECK + 0.012, z + 0.004), (U_X1, DECK + 0.13, z - 0.004), (U_X1, DECK + 0.13, z + 0.004)], "paint_frame", 0.0008)
        # A diagonal brace from high on the upright back down to the deck, on its own bolted shoe.
        a = (U_X1, W_Y + 0.12, z)
        b = (U_X1 + 0.42, DECK + 0.03, z)
        P.beam(a, b, 0.04, 0.04, "paint_frame")
        P.box((b[0] - 0.05, DECK, z - 0.05), (b[0] + 0.07, DECK + 0.012, z + 0.05), "paint_frame", 0.002)
        for dx in (-0.025, 0.045):
            P.bolt((b[0] + dx, DECK + 0.012, z), (0, 1, 0), "raw_steel", s=0.014, h=0.007)
            bolts.append((b[0] + dx, DECK, z))
        P.weld((U_X1, DECK + 0.012, z - 0.03), (U_X1, DECK + 0.012, z + 0.03), "paint_frame")
        # The chocks the tyre stands in: angle cradles with rubber faces, either side of its foot.
        zc = W_Z + s * 0.30
        yc = W_Y - math.sqrt(TYRE_R ** 2 - 0.30 ** 2)          # the tyre's face there
        P.hull([(W_X - 0.20, DECK, zc - s * 0.07), (W_X + 0.20, DECK, zc - s * 0.07), (W_X - 0.20, DECK, zc + s * 0.06),
                (W_X + 0.20, DECK, zc + s * 0.06), (W_X - 0.20, yc - 0.012, zc + s * 0.06), (W_X + 0.20, yc - 0.012, zc + s * 0.06),
                (W_X - 0.20, DECK + 0.02, zc - s * 0.07), (W_X + 0.20, DECK + 0.02, zc - s * 0.07)], "paint_frame", 0.002)
        P.hull([(W_X - 0.19, DECK + 0.02, zc - s * 0.06), (W_X + 0.19, DECK + 0.02, zc - s * 0.06),
                (W_X - 0.19, yc - 0.012, zc + s * 0.05), (W_X + 0.19, yc - 0.012, zc + s * 0.05),
                (W_X - 0.19, DECK + 0.034, zc - s * 0.06), (W_X + 0.19, DECK + 0.034, zc - s * 0.06),
                (W_X - 0.19, yc + 0.002, zc + s * 0.05), (W_X + 0.19, yc + 0.002, zc + s * 0.05)], "rubber", 0.002)
        for dx in (-0.15, 0.15):
            P.bolt((W_X + dx, DECK + 0.004, zc + s * 0.085), (0, 1, 0), "raw_steel", s=0.012, h=0.006, washer=False)
    # Rubber pad under the tyre's foot.
    P.box((W_X - 0.18, DECK, W_Z - 0.12), (W_X + 0.18, DECK + 0.018, W_Z + 0.12), "rubber", 0.003)
    # Top rail and the cross beam at hub height.
    P.box((U_X0, top - 0.06, W_Z - U_DZ - 0.03), (U_X1, top, W_Z + U_DZ + 0.03), "paint_frame", 0.003)
    P.box((U_X0, W_Y - 0.05, W_Z - U_DZ - 0.03), (U_X1, W_Y + 0.05, W_Z + U_DZ + 0.03), "paint_frame", 0.003)
    for y in (top - 0.06, W_Y - 0.05, W_Y + 0.05):
        P.weld((U_X0, y, W_Z - U_DZ + 0.03), (U_X0, y, W_Z + U_DZ - 0.03), "paint_frame", n=(-1, 0, 0))
    # The mounting plate on the beam's outer face, and four square spigots out to the wheel's disc (between its
    # hub barrel and its rim well), each with a carrier stud through the disc where the wheel's nut runs on.
    x_disc = W_X + DISC_IN
    P.box((U_X0 - 0.014, W_Y - 0.25, W_Z - 0.25), (U_X0, W_Y + 0.25, W_Z + 0.25), "paint_frame", 0.002)
    for i in range(4):
        t = math.pi / 4 + i * math.pi / 2
        cy, cz = W_Y + 0.215 * math.sin(t), W_Z + 0.215 * math.cos(t)
        P.box((x_disc + 0.004, cy - 0.022, cz - 0.022), (U_X0 - 0.014, cy + 0.022, cz + 0.022), "paint_frame", 0.002)
        P.weld((U_X0 - 0.014, cy - 0.022, cz), (U_X0 - 0.014, cy + 0.022, cz), "paint_frame", n=(-1, 0, 0))
        P.rivet((U_X0 - 0.014, cy + 0.12 * math.sin(t), cz + 0.12 * math.cos(t)), (-1, 0, 0), "paint_frame", r=0.008, h=0.004)
    for i in range(4):
        t = i * math.pi / 2
        P.cyl((x_disc - 0.035, W_Y + STUD_R * math.sin(t), W_Z + STUD_R * math.cos(t)), (1, 0, 0), 0.008, 0.07, "raw_steel", n=10)
    # A stencilled-style tag plate on the top rail.
    P.box((U_X0 - 0.003, top - 0.05, W_Z - 0.10), (U_X0, top - 0.01, W_Z + 0.10), "raw_steel", 0.0008)
    for dz in (-0.085, 0.085):
        P.rivet((U_X0 - 0.003, top - 0.03, W_Z + dz), (-1, 0, 0), "raw_steel", r=0.004, h=0.002)
    return P, bolts


def entry(pid, label, piv, bolts, mass, tags, on, extra=None):
    piv = [round(c, 4) for c in piv]
    e = {"id": pid, "group": "part", "label": label, "file": "parts/%s.glb" % pid, "triangles": 0,
         "pivot": piv, "pivotUE": [round(piv[2] * 100, 4), round(-piv[0] * 100, 4), round(piv[1] * 100, 4)],
         "bounds": {"min": piv, "max": piv}, "surfaces": [SURF[t] for t in tags] if tags else None,
         "fixing": "bolts", "drawn": "body", "mass": mass, "grip": [0, 0, 0],
         "bolts": [[round(b[0] - piv[0], 4), round(b[1] - piv[1], 4), round(b[2] - piv[2], 4)] for b in bolts],
         "on": on, "under": [], "open": False, "addon": False, "maker": MAKER}
    e.update(extra or {})
    return e


def allow(changes):
    """changes: [(part, fields, why)] replacing any this script wrote before."""
    path = os.path.join(ROOT, "Data", "Vehicles", KIND, "changes.json")
    ch = json.load(open(path))
    ch["allow"] = [a for a in ch.get("allow", []) if not a.get("why", "").startswith(ASK)]
    for pid, fields, why in changes:
        ch["allow"].append({"part": pid, "fields": fields, "why": ASK + why})
    with open(path, "w") as f:
        f.write(json.dumps(ch, indent=1) + "\n")


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    vdir = os.path.join(ROOT, "Data", "Vehicles", KIND)
    path = os.path.join(vdir, "vehicle.json")
    v = json.load(open(path))
    parts = [p for p in v["parts"] if p.get("maker") != MAKER]
    by = {p["id"]: p for p in parts}
    wheels = ["wheel%d" % i for i in range(6)]
    for w in wheels:
        by[w]["swap"] = SWAP
    cP, cBolts = carrier()
    road = by["wheel1"]
    spare = entry("spareWheel", "Spare wheel", (W_X, W_Y, W_Z), [], road["mass"], None, ["spareCarrier"],
                  {"swap": SWAP})
    spare["surfaces"] = road["surfaces"]
    spare["bolts"] = road["bolts"]                 # (its four nuts on the carrier studs, as on a hub)
    made = [entry("spareCarrier", "Spare wheel carrier", cP.pivot, cBolts, 38, ["paint_frame", "black_metal", "raw_steel", "rubber"], []),
            spare]
    # (After her running gear's own parts, before her vehicle upgrades.)
    at = next((i for i, p in enumerate(parts) if "upgrade" in p), len(parts))
    parts[at:at] = made
    v["parts"] = parts
    with open(path, "w") as fh:
        json.dump(v, fh, indent=1)
        fh.write("\n")
    why_spare = ("\"Can we mount a fully realistic spare wheel to it somewhere\". A whole road wheel stood in a bolted "
                 "carrier on the right of her bed; it and the six road wheels go in one another's places.")
    allow([("spareCarrier", ["added"], why_spare), ("spareWheel", ["added"], why_spare)]
          + [(w, ["swap"], why_spare) for w in wheels]
          + [("_truck", ["upgradeAllowanceKg"], why_spare + " What she may carry in upgrades is counted afresh.")])
    T = kv.Truck(KIND)
    T.write({"spareCarrier": cP.build()})
    # The spare is her road wheel's own mesh (its frame is the wheel's: its middle, outer face to her right).
    shutil.copyfile(os.path.join(vdir, "parts", "wheel1.glb"), os.path.join(vdir, "parts", "spareWheel.glb"))


if __name__ == "__main__":
    main()

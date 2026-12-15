"""The Surveyor III's air brake kit (V3 M7b, Docs/V3.md "Air-assisted brakes"): three bolted parts of the Carrick
Surveyor, made in Blender with the rebuild's shapes (Tools/vehicles/rebuild/blender/kit_shapes.py), as a 1970s 6x6
army lorry's air-over-hydraulic brakes have them:

  * airCompressor: a twin-cylinder brake air compressor on a flange plate on the left side of her engine, gear
    driven off her timing case (its cover at the front), finned barrels, its head and the delivery union;
  * airTank: the reservoir under her cab outside her right frame rail: a welded drum with dished ends on two
    clamped straps and their brackets, the drain cock under it and a safety valve on its end;
  * airLine: the steel pipe from the compressor's union down the left of her gearbox, across under her, into the
    tank, and on from the tank's front end up to the air booster at her master cylinder, held by P clips.

Each is an addon ("addon": true: not on her as she comes), so every plain Surveyor is exactly as before; the
Surveyor III comes with all three on (Workshop/DITeardownComponent) and its brakes plumbed for air
(TruckState::AirKit). The parts book sells them (Data/Shop/prices.json airCompressor, airTank, airLine). Writes
parts/<id>.glb, the places in vehicle.json (maker "v3_air_brakes"), their "added" allowances in changes.json,
then run Tools/vehicles/rebuild/finish_vehicle.py surveyor for their bounds and triangles.

    python3.13 Tools/vehicles/v3_air_brakes.py      (Blender's bpy module, as the rebuild scripts)
    python3 Tools/vehicles/rebuild/finish_vehicle.py surveyor

Running it again rebuilds the same parts in the same places. (glTF frame: x her left, y up, z forward.)
"""
import json
import math
import os
import sys

import bpy  # noqa: F401  (first: it makes bmesh and mathutils importable)

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "rebuild", "blender"))
import kit_vehicle as kv  # noqa: E402
from kit_shapes import Part  # noqa: E402

ROOT = kv.ROOT
KIND = "surveyor"
MAKER = "v3_air_brakes"
WHY = ("V3 M7b (Docs/V3.md): the Surveyor III's air-assisted brakes, from the research workbook (F068 air compressor, "
       "F069 air line). New bolted addon parts airCompressor, airTank and airLine: off every plain Surveyor, on the "
       "Surveyor III as it comes.")
SURF = {
    "paint_engine": {"tag": "paint_engine", "finish": "paint", "paintable": True, "color": [0.1206, 0.1661, 0.1423], "metallic": 0, "roughness": 0.6},
    "paint_frame": {"tag": "paint_frame", "finish": "paint", "paintable": True, "color": [0.0252, 0.0273, 0.0284], "metallic": 0, "roughness": 0.7},
    "raw_steel": {"tag": "raw_steel", "finish": "cat_raw_steel", "paintable": False, "color": [0.2582, 0.2789, 0.2961], "metallic": 1, "roughness": 0.55},
    "black_metal": {"tag": "black_metal", "finish": "cat_black_metal", "paintable": False, "color": [0.0075, 0.008, 0.0086], "metallic": 0.6, "roughness": 0.6},
    "brass": {"tag": "brass", "finish": "brass", "paintable": False, "color": [0.3916, 0.2423, 0.0482], "metallic": 1, "roughness": 0.4},
    "rubber": {"tag": "rubber", "finish": "cat_rubber", "paintable": False, "color": [0.0137, 0.0144, 0.0152], "metallic": 0, "roughness": 0.9},
}
PIPE_R = 0.0065

# The compressor: its flange against her block's left side (x 0.316), above her injection pump, behind her timing case.
C_X0, C_Y, C_Z = 0.318, 1.565, 1.97
# The reservoir: outside her right frame rail under her cab, its axis along her.
T_X, T_Y, T_Z0, T_Z1, T_R = -0.70, 0.92, 0.26, 0.86, 0.105
# The air line's two runs (design points: the compressor's union to the tank's side; the tank's front to the booster).
RUN_IN = [(0.392, 1.700, 1.900), (0.380, 1.700, 1.830), (0.380, 1.050, 1.820), (0.380, 0.970, 1.500), (0.330, 0.950, 1.400),
          (0.330, 0.950, 0.620), (-0.400, 0.950, 0.620), (-0.592, 0.950, 0.620)]
RUN_OUT = [(-0.700, 0.950, 0.875), (-0.700, 0.950, 1.200), (-0.360, 0.950, 1.240), (-0.360, 1.250, 1.450), (-0.400, 1.318, 1.550)]


def compressor():
    P = Part("airCompressor", kv.Vector((C_X0, C_Y, C_Z)), ["paint_engine", "black_metal", "raw_steel", "brass"])
    x0, x1 = C_X0, C_X0 + 0.016
    bolts = []
    # The flange plate on her block, four bolts.
    P.box((x0, C_Y - 0.075, C_Z - 0.10), (x1, C_Y + 0.07, C_Z + 0.10), "paint_engine", 0.002)
    for dy in (-0.055, 0.05):
        for dz in (-0.08, 0.08):
            P.bolt((x1, C_Y + dy, C_Z + dz), (1, 0, 0), "raw_steel", s=0.015, h=0.008)
            bolts.append((x0, C_Y + dy, C_Z + dz))
    # The crankcase: a cast box with a ribbed foot along the flange, the drive's gear cover forward.
    P.box((x1, C_Y - 0.065, C_Z - 0.085), (x1 + 0.105, C_Y + 0.02, C_Z + 0.085), "paint_engine", 0.004)
    for dz in (-0.06, 0.0, 0.06):
        P.box((x1, C_Y - 0.068, C_Z + dz - 0.004), (x1 + 0.09, C_Y - 0.06, C_Z + dz + 0.004), "paint_engine", 0.001)
    P.cyl((x1 + 0.052, C_Y - 0.02, C_Z + 0.098), (0, 0, 1), 0.048, 0.026, "paint_engine", n=24, bevel=0.002)
    for i in range(6):
        t = 2 * math.pi * (i + 0.5) / 6
        P.bolt((x1 + 0.052 + 0.038 * math.cos(t), C_Y - 0.02 + 0.038 * math.sin(t), C_Z + 0.111), (0, 0, 1), "raw_steel", s=0.009, h=0.005, washer=False, stud=0)
    # Two finned barrels, upright, and the head bolted over both.
    cx = x1 + 0.055
    for dz in (-0.042, 0.042):
        P.cyl((cx, C_Y + 0.06, C_Z + dz), (0, 1, 0), 0.034, 0.09, "black_metal", n=20, bevel=0.001)
        for k in range(6):
            P.cyl((cx, C_Y + 0.026 + 0.0135 * k, C_Z + dz), (0, 1, 0), 0.043, 0.004, "black_metal", n=20, bevel=0.0)
    P.box((cx - 0.05, C_Y + 0.105, C_Z - 0.088), (cx + 0.05, C_Y + 0.128, C_Z + 0.088), "black_metal", 0.003)
    for dx in (-0.034, 0.034):
        for dz in (-0.07, 0.0, 0.07):
            P.bolt((cx + dx, C_Y + 0.128, C_Z + dz), (0, 1, 0), "raw_steel", s=0.011, h=0.006)
    # The unloader valve on the head, the delivery union at its back end.
    P.cyl((cx, C_Y + 0.140, C_Z + 0.04), (0, 1, 0), 0.012, 0.024, "raw_steel", n=12, bevel=0.001)
    P.cyl((cx, C_Y + 0.135, C_Z - 0.07), (0, 1, 0), 0.010, 0.018, "brass", n=6, bevel=0.0008)
    return P, bolts


def tank():
    P = Part("airTank", kv.Vector((T_X, T_Y, (T_Z0 + T_Z1) / 2)), ["paint_frame", "black_metal", "raw_steel", "brass", "rubber"])
    L = T_Z1 - T_Z0
    # The drum, rolled and welded, its dished ends.
    P.cyl((T_X, T_Y, (T_Z0 + T_Z1) / 2), (0, 0, 1), T_R, L - 0.05, "paint_frame", n=36, bevel=0.0)
    for z, s in ((T_Z1 - 0.025, 1), (T_Z0 + 0.025, -1)):
        P.cyl((T_X, T_Y, z), (0, 0, s), T_R, 0.025, "paint_frame", n=36, bevel=0.0, r2=T_R * 0.72, centred=False)
    # The seam weld along its top, and round each end.
    P.weld((T_X, T_Y + T_R, T_Z0 + 0.03), (T_X, T_Y + T_R, T_Z1 - 0.03), "paint_frame")
    bolts = []
    # Two straps round it, clamped by a bolt under, hung from brackets bolted to her rail's outer face (x -0.557).
    for z in (T_Z0 + 0.13, T_Z1 - 0.13):
        P.tube((T_X, T_Y, z), (0, 0, 1), T_R + 0.006, T_R + 0.0005, 0.032, "black_metal", n=36)
        P.box((T_X - 0.012, T_Y - T_R - 0.03, z - 0.016), (T_X + 0.012, T_Y - T_R - 0.004, z + 0.016), "black_metal", 0.002)
        P.bolt((T_X, T_Y - T_R - 0.03, z), (0, -1, 0), "raw_steel", s=0.013, h=0.007)
        # The bracket: an angle from the strap's top to a plate on her rail, gusseted.
        P.box((T_X, T_Y + T_R - 0.004, z - 0.018), (-0.562, T_Y + T_R + 0.006, z + 0.018), "black_metal", 0.0015)
        P.box((-0.574, T_Y - 0.03, z - 0.035), (-0.562, T_Y + T_R + 0.025, z + 0.035), "black_metal", 0.002)
        P.hull([(-0.574, T_Y + T_R + 0.006, z - 0.003), (-0.574, T_Y + T_R + 0.006, z + 0.003), (-0.574, T_Y + 0.02, z - 0.003),
                (-0.574, T_Y + 0.02, z + 0.003), (-0.62, T_Y + T_R + 0.006, z - 0.003), (-0.62, T_Y + T_R + 0.006, z + 0.003)], "black_metal", 0.0008)
        for dy in (0.0, 0.07):
            P.bolt((-0.574, T_Y - 0.01 + dy, z), (-1, 0, 0), "raw_steel", s=0.014, h=0.007)
            bolts.append((-0.562, T_Y - 0.01 + dy, z))
    # The drain cock under it (a brass tap with its tommy bar), the safety valve on its back end, the
    # inlet union on its inner side and the outlet at its front end.
    P.cyl((T_X, T_Y - T_R + 0.003, T_Z0 + 0.06), (0, -1, 0), 0.009, 0.031, "brass", n=6, bevel=0.0008, centred=False)
    P.box((T_X - 0.022, T_Y - T_R - 0.03, T_Z0 + 0.057), (T_X + 0.022, T_Y - T_R - 0.024, T_Z0 + 0.063), "brass", 0.0008)
    P.cyl((T_X, T_Y + 0.03, T_Z0), (0, 0, -1), 0.011, 0.03, "brass", n=6, bevel=0.0008, centred=False)
    P.cyl((T_X, T_Y + 0.03, T_Z0 - 0.03), (0, 0, -1), 0.016, 0.012, "raw_steel", n=14, bevel=0.0008, centred=False)
    P.cyl((T_X + T_R - 0.003, T_Y + 0.03, 0.62), (1, 0, 0), 0.010, 0.022, "brass", n=6, bevel=0.0008, centred=False)
    P.cyl((T_X, T_Y + 0.03, T_Z1), (0, 0, 1), 0.010, 0.018, "brass", n=6, bevel=0.0008, centred=False)
    return P, bolts


def pipe(P, pts, tag="raw_steel", r=PIPE_R):
    """A bent steel pipe through the points: straight lengths, a short round knuckle at each bend."""
    for a, b in zip(pts, pts[1:]):
        a, b = kv.Vector(a), kv.Vector(b)
        d = b - a
        P.cyl(a, d.normalized(), r, d.length, tag, n=12, bevel=0.0, centred=False)
    for c in pts[1:-1]:
        P.cyl(c, (0, 1, 0), r * 1.02, r * 2.0, tag, n=12, bevel=0.0)


def line():
    P = Part("airLine", kv.Vector(RUN_IN[4]), ["raw_steel", "brass", "black_metal"])
    pipe(P, RUN_IN)
    pipe(P, RUN_OUT)
    bolts = []
    # Unions (brass hex nuts) at each end of each run.
    for pts in (RUN_IN, RUN_OUT):
        for end, nxt in ((pts[0], pts[1]), (pts[-1], pts[-2])):
            d = (kv.Vector(end) - kv.Vector(nxt)).normalized()
            P.cyl(kv.Vector(end) - d * 0.012, d, 0.0105, 0.016, "brass", n=6, bevel=0.0008)
    # P clips with their bolts: down the left of her gearbox and under her, and up to the booster.
    for c, n in (((0.380, 1.30, 1.82), (0, 0, 1)), ((0.330, 0.95, 1.00), (1, 0, 0)), ((0.0, 0.95, 0.62), (0, 0, 1)),
                 ((-0.36, 1.10, 1.32), (1, 0, 0)), ((-0.53, 0.95, 1.22), (0, 0, 1))):
        c = kv.Vector(c)
        n = kv.Vector(n)
        P.tube(c, (kv.Vector(n).cross(kv.Vector((0, 1, 0))) if abs(n.y) < 0.9 else kv.Vector((1, 0, 0))), PIPE_R + 0.004, PIPE_R + 0.0005, 0.012, "black_metal", n=12)
        P.bolt(c + n * (PIPE_R + 0.004), n, "raw_steel", s=0.01, h=0.005, washer=False, stud=0)
        bolts.append(tuple(c + n * (PIPE_R + 0.004)))
    return P, bolts


# The cab-interiors thread's air gauge on her dash (its middle, its face's normal, its radius).
GAUGE_AT, GAUGE_N, GAUGE_R = (-0.658, 1.902, 1.2132), [0.0, 0.3429, -0.9394], 0.0435


def entry(pid, label, P, bolts, mass, tags, open_):
    piv = [round(c, 4) for c in P.pivot]
    return {"id": pid, "group": "part", "label": label, "file": "parts/%s.glb" % pid, "triangles": 0,
            "pivot": piv, "pivotUE": [round(piv[2] * 100, 4), round(-piv[0] * 100, 4), round(piv[1] * 100, 4)],
            "bounds": {"min": piv, "max": piv}, "surfaces": [SURF[t] for t in tags],
            "fixing": "bolts", "drawn": "body", "mass": mass, "grip": [0, 0, 0],
            "bolts": [[round(b[0] - piv[0], 4), round(b[1] - piv[1], 4), round(b[2] - piv[2], 4)] for b in bolts],
            "on": ["engine"] if pid == "airCompressor" else [], "under": [], "open": open_, "addon": True, "maker": MAKER}


def allow(ids):
    path = os.path.join(ROOT, "Data", "Vehicles", KIND, "changes.json")
    ch = json.load(open(path)) if os.path.exists(path) else {"kind": KIND, "allow": []}
    ch["allow"] = [a for a in ch.get("allow", []) if a.get("part") not in ids]
    for pid in ids:
        ch["allow"].append({"part": pid, "fields": ["added"], "why": WHY})
    with open(path, "w") as f:
        f.write(json.dumps(ch, indent=1) + "\n")


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    path = os.path.join(ROOT, "Data", "Vehicles", KIND, "vehicle.json")
    v = json.load(open(path))
    made = [("airCompressor", "Brake air compressor", compressor(), 14, ["paint_engine", "black_metal", "raw_steel", "brass"], True),
            ("airTank", "Brake air reservoir", tank(), 16, ["paint_frame", "black_metal", "raw_steel", "brass"], False),
            ("airLine", "Brake air line", line(), 1.6, ["raw_steel", "brass", "black_metal"], False)]
    ids = [m[0] for m in made]
    parts = [p for p in v["parts"] if p.get("maker") != MAKER]
    # (After her running gear's own parts, before her vehicle upgrades.)
    at = next((i for i, p in enumerate(parts) if "upgrade" in p), len(parts))
    parts[at:at] = [entry(pid, label, P, bolts, mass, tags, open_) for pid, label, (P, bolts), mass, tags, open_ in made]
    # Her cab's AIR gauge (the cab-interiors' dial, Data/Vehicles/interiors.json _placed) reads her reservoir:
    # its live face is drawn by Dash/DIDashSubsystem over the modelled one (7.5 mm out, inside its bezel).
    tank_entry = next(p for p in parts if p["id"] == "airTank")
    tank_entry["gauges"] = [{"dial": "air", "at": [round(c + n * 0.0075, 4) for c, n in zip(GAUGE_AT, GAUGE_N)],
                             "normal": GAUGE_N, "radius": GAUGE_R}]
    v["parts"] = parts
    with open(path, "w") as fh:
        json.dump(v, fh, indent=1)
        fh.write("\n")
    allow(ids)
    T = kv.Truck(KIND)
    T.write({pid: P.build() for pid, _l, (P, _b), _m, _t, _o in made})


if __name__ == "__main__":
    main()

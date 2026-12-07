"""The Kilbrannan box trailer brought up to the rebuilt trucks' detail (the vehicle rebuild; Docs/VehicleRebuild.md,
Docs/Trailer.md).

The trailer was made in Blender already (Tools/vehicles/blender/box_trailer.py), in the old plain style. Here
every part's mesh is refined (kit_refine: round pieces truly round, plates chamfered; nothing moves) and gets
the detail the person asked of every vehicle (2 Dec 2026 17:49: "the wheels and tyres need to be more
realistic, more circular ... more details in everything and a more noticeable difference in materials. Like
headlight lenses, chrome edhes, trim lights ... rivets"):

  * wheels: the shared round wheel and tyre (kit_running), on the old wheel's studs;
  * rear lamp clusters: a pressed back plate, round amber and red lamps with chrome rims on rubber gaskets and
    fluted lenses;
  * side and front marker lamps (amber on the sides, white on the front), chrome rims on rubber gaskets;
  * rivet lines round every panel, along the pressed ribs and round the doors; a rubber strip where the doors meet;
  * rubber mud flaps on steel clamp strips behind the rear wheels.

    python3 Tools/vehicles/rebuild/blender/boxtrailer.py [--only id,id]
    python3 Tools/vehicles/rebuild/finish_vehicle.py boxtrailer
    python3 Tools/vehicles/rebuild/check_rebuild.py --kind boxtrailer
"""
import json
import os
import sys

import bpy  # (first: it makes bmesh and mathutils importable)

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit_vehicle as kv  # noqa: E402
import kit_refine as kf  # noqa: E402
import kit_running as kr  # noqa: E402
import kit_upgrades as ku  # noqa: E402

KIND = "boxtrailer"
WORDS = ("Detail (the person, 2 Dec 2026 17:49: \"the wheels and tyres need to be more realistic, more circular (not "
         "with edges) ... more details in everything and a more noticeable difference in materials. Like headlight "
         "lenses, chrome edhes, trim lights ... rivets\"). ")
ADDS = {
    "sideL": ["lamp_amber", "chrome", "rubber"], "sideR": ["lamp_amber", "chrome", "rubber"],
    "front": ["lamp_lens", "chrome", "rubber"],
    "lampL": ["chrome", "rubber"], "lampR": ["chrome", "rubber"],
    "wingL": ["rubber", "raw_steel"], "wingR": ["rubber", "raw_steel"],
    "doorL": ["rubber"], "doorR": ["rubber"],
}


def write_changes(v, floating):
    """changes.json: every part's box and outline may move by the detail; the new tags; what still hangs."""
    allow = [{"part": p["id"], "fields": ["bounds", "outline"],
              "why": WORDS + "Its old mesh refined (round pieces truly round, plates chamfered) and detailed; nothing moves."}
             for p in v["parts"] if p.get("file")]
    allow.append({"part": "_truck", "fields": ["outline"], "why": WORDS + "Marker lamps, rivet heads and mud flaps stand a few millimetres proud."})
    adds = [{"part": pid, "tag": t, "why": WORDS + "Lenses, chrome rims, rubber gaskets and flaps."} for pid, ts in ADDS.items() for t in ts]
    out = os.path.join(kv.ROOT, "Data", "VehiclesRebuild", KIND)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "changes.json"), "w") as f:
        f.write(json.dumps({"kind": KIND, "allow": allow, "addSurfaces": adds, "floating": floating}, indent=1) + "\n")


def marker(P, c, axis, lens, r=0.028):
    """A round marker lamp on a face: rubber gasket, chrome rim, fluted lens."""
    ku.round_lamp(P, c, axis, r, 0.02, "chrome", lens, "chrome", n=32)
    cx, cy, cz = c
    ax = [a for a in axis]
    P.cyl((cx - ax[0] * 0.018, cy - ax[1] * 0.018, cz - ax[2] * 0.018), axis, r * 1.2, 0.004, "rubber", n=32, bevel=0.0008)


def crown(x):
    """The roof sheet's top at x (the old roof: eleven flats across a 30 mm crown)."""
    def y(v):
        return 1.986 + 0.03 * (1 - (v / 0.77) ** 2)
    j = min(9, max(0, int((x + 0.77) / 0.154)))
    x0 = -0.77 + 0.154 * j
    return y(x0) + (y(x0 + 0.154) - y(x0)) * (x - x0) / 0.154 + 0.0003


def detail(P, T):
    pid = P.id
    s = -1.0 if pid.endswith("R") else 1.0
    if pid in ("sideL", "sideR"):
        x = s * 0.7203
        n = (s, 0, 0)
        for y in (0.61, 1.91):
            P.rivets((x, y, -1.47), (x, y, 1.47), 0.105, n, "paint", r=0.0045)
        for z in (-1.475, 1.475):
            P.rivets((x, 0.72, z), (x, 1.80, z), 0.108, n, "paint", r=0.0045)
        for z in (-0.75, 0.0, 0.75):
            P.rivets((s * 0.7353, 0.68, z), (s * 0.7353, 1.85, z), 0.13, n, "paint", r=0.004)
        for z in (-1.25, 1.25):
            marker(P, (s * 0.74, 0.70, z), n, "lamp_amber")
    elif pid == "front":
        z = 1.5303
        for y in (0.61, 1.90):
            P.rivets((-0.66, y, z), (0.66, y, z), 0.11, (0, 0, 1), "paint", r=0.0045)
        for x in (-0.675, 0.675):
            P.rivets((x, 0.70, z), (x, 1.80, z), 0.11, (0, 0, 1), "paint", r=0.0045)
        for y in (0.90, 1.30, 1.70):
            P.rivets((-0.6, y, 1.5453), (0.6, y, 1.5453), 0.15, (0, 0, 1), "paint", r=0.004)
        for x in (-0.6, 0.6):
            marker(P, (x, 1.80, 1.55), (0, 0, 1), "lamp_lens")
    elif pid == "roof":
        # The roof is crowned: each rivet sits on the sheet where it is.
        for x in (-0.74, 0.74):
            P.rivets((x, crown(x), -1.54), (x, crown(x), 1.54), 0.11, (0, 1, 0), "paint", r=0.0045)
        for z in (-1.55, 1.55):
            for i in range(13):
                x = -0.66 + 0.11 * i
                P.rivet((x, crown(x), z), (0, 1, 0), "paint", 0.0045)
    elif pid in ("doorL", "doorR"):
        z = -1.5723
        xa, xb = sorted((s * 0.02, s * 0.735))
        for y in (0.625, 1.915):
            P.rivets((xa, y, z), (xb, y, z), 0.1, (0, 0, -1), "paint", r=0.0045)
        for x in (s * 0.02, s * 0.59):
            P.rivets((x, 0.72, z), (x, 1.82, z), 0.11, (0, 0, -1), "paint", r=0.0045)
        # Rubber strip down the meeting edge.
        x0, x1 = sorted((s * 0.002, s * 0.012))
        P.box((x0, 0.61, -1.5745), (x1, 1.93, -1.5715), "rubber", 0.001)
    elif pid in ("wingL", "wingR"):
        P.rivets((s * 0.9493, 0.668, -0.6), (s * 0.9493, 0.668, 0.6), 0.1, (s, 0, 0), "paint", r=0.004)
        # Mud flap behind the rear wheel: rubber sheet under a steel clamp strip bolted to the wing's tail.
        x0, x1 = sorted((s * 0.745, s * 0.945))
        P.box((x0, 0.25, -0.868), (x1, 0.50, -0.861), "rubber", 0.0015)
        P.box((x0, 0.47, -0.873), (x1, 0.50, -0.868), "raw_steel", 0.001)
        for k in range(4):
            P.bolt((x0 + 0.025 + k * 0.05, 0.485, -0.873), (0, 0, -1), "raw_steel", s=0.01, h=0.004, washer=False, stud=0)
        for k in range(5):
            P.box((x0 + 0.01, 0.27 + k * 0.035, -0.8695), (x1 - 0.01, 0.275 + k * 0.035, -0.868), "rubber", 0.0)   # moulded ribs
    elif pid in ("axle0", "axle1"):
        # The axle hung on its springs: a seat pad under each spring and a clamp plate under the beam that the
        # U-bolts pass through (the old axle sat 9 mm clear of the springs).
        az = P.pivot[2]
        for sx in (-0.53, 0.53):
            P.box((sx - 0.03, 0.323, az - 0.05), (sx + 0.03, 0.3336, az + 0.05), "raw_steel", 0.001)
            P.box((sx - 0.038, 0.2645, az - 0.052), (sx + 0.038, 0.2745, az + 0.052), "raw_steel", 0.0015)
            for dx in (-0.028, 0.028):
                for dz in (-0.04, 0.04):
                    P.bolt((sx + dx, 0.2645, az + dz), (0, -1, 0), "raw_steel", s=0.011, h=0.006, washer=False, stud=0)
    elif pid == "upg_liftBlocks":
        # Each block clamped: a plate under it and one over the spring, on the long U-bolts.
        for sx in (-0.53, 0.53):
            for az in (-0.4, 0.4):
                P.box((sx - 0.056, 0.179, az - 0.11), (sx + 0.056, 0.1905, az + 0.11), "raw_steel", 0.0015)
                P.box((sx - 0.03, 0.2655, az - 0.05), (sx + 0.03, 0.2742, az + 0.05), "paint_frame", 0.001)
                for dz in (-0.1, 0.1):
                    P.box((sx - 0.056, 0.357, az + dz - 0.012), (sx + 0.056, 0.365, az + dz + 0.012), "raw_steel", 0.001)
                    for dx in (-0.045, 0.045):
                        P.bolt((sx + dx, 0.179, az + dz), (0, -1, 0), "raw_steel", s=0.018, h=0.009, washer=False, stud=0)
    elif pid == "upg_workLamps":
        # The lamp bar on two flat steel straps down to the rear sill, bolted; each lamp on a pivot stud.
        for sx in (-0.45, 0.45):
            P.box((sx - 0.016, 0.572, -1.733), (sx + 0.016, 0.837, -1.727), "paint_frame", 0.001)
            P.box((sx - 0.016, 0.572, -1.733), (sx + 0.016, 0.578, -1.5475), "paint_frame", 0.001)
            P.bolt((sx, 0.86, -1.754), (0, 0, -1), "raw_steel", s=0.013, h=0.006)
            P.bolt((sx, 0.572, -1.6), (0, -1, 0), "raw_steel", s=0.013, h=0.006)
        for sx in (-0.55, 0.55):
            P.cyl((sx, 0.948, -1.7425), (0, 1, 0), 0.006, 0.012, "raw_steel", n=16)
    elif pid == "upg_workshopFitOut":
        # The tool chest on two bearers between its frame's legs (it sat 10 mm clear of them).
        for (z0, z1) in ((0.329, 0.345), (0.655, 0.671)):
            P.box((0.109, 0.66, z0), (0.521, 0.6895, z1), "paint_frame", 0.001)
    elif pid == "upg_tyreChains":
        # Side links from each cross chain down to the side rings.
        import math
        cy, cz = P.pivot[1], P.pivot[2]
        for k in range(10):
            a = math.radians(1.6 + 36 * k)
            dy, dz = -math.cos(a), math.sin(a)
            for x in (0.748, 0.932):
                p0 = (x, cy + dy * 0.240, cz + dz * 0.240)
                p1 = (x, cy + dy * 0.303, cz + dz * 0.303)
                P.cyl(tuple((p + q) / 2 for p, q in zip(p0, p1)), (0, dy, dz), 0.0045, 0.063, "raw_steel", n=10)


def build_lamp(P, s):
    """Rear lamp cluster: a pressed back plate with a raised rim, the amber and the red lamp."""
    x0, x1 = sorted((s * 0.48, s * 0.70))
    P.box((x0, 0.41, -1.57), (x1, 0.49, -1.532), "black_metal", 0.003)
    P.box((x0 + 0.004, 0.414, -1.573), (x1 - 0.004, 0.486, -1.57), "black_metal", 0.001)
    for (x, lens, r) in ((s * 0.53, "lamp_amber", 0.028), (s * 0.635, "lamp_red", 0.034)):
        P.cyl((x, 0.45, -1.5745), (0, 0, -1), r * 1.12, 0.003, "rubber", n=32, bevel=0.0008)
        P.tube((x, 0.45, -1.579), (0, 0, -1), r, r * 0.84, 0.006, "chrome", n=32)
        P.cyl((x, 0.45, -1.5795), (0, 0, -1), r * 0.86, 0.006, lens, n=32, bevel=0.0012)
        for k in range(5):
            y = 0.45 + (k - 2) * r * 0.3
            P.box((x - r * 0.6, y - 0.0015, -1.5832), (x + r * 0.6, y + 0.0015, -1.5825), lens, 0.0)
    for x in (x0 + 0.008, x1 - 0.008):
        P.bolt((x, 0.45, -1.573), (0, 0, -1), "black_metal", s=0.008, h=0.003, washer=False, stud=0)


def build_wheel(P, T):
    p = T.parts[P.id]
    lo, hi = p["bounds"]["min"], p["bounds"]["max"]
    piv = T.pivot(P.id)
    side = 1 if piv[0] > 0 else -1
    kr.build_wheel(P, tuple(piv), side, (hi[1] - lo[1]) / 2, hi[0] - lo[0], rim_r=0.15, studs=[tuple(b) for b in T.bolts(P.id)],
                   holes=4, rim_tag="paint_trim", valve_tag="raw_steel",
                   hub_face=-0.042, hole_r=0.017)      # the disc's hub barrel back to the brake drum's face: the wheel bears on it


def main():
    only = kv.only_arg()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    old = json.load(open(os.path.join(kv.ROOT, "Data", "Vehicles", KIND, "vehicle.json")))
    ch = os.path.join(kv.ROOT, "Data", "VehiclesRebuild", KIND, "changes.json")
    floating = json.load(open(ch)).get("floating", []) if os.path.exists(ch) else []
    write_changes(old, floating)
    T = kv.Truck(KIND)
    objs, tally = {}, {}
    for p in old["parts"]:
        pid = p["id"]
        if not p.get("file") or (only and pid not in only):
            continue
        P = T.part(pid)
        if pid.startswith("wheel"):
            build_wheel(P, T)
        elif pid in ("lampL", "lampR"):
            build_lamp(P, 1.0 if pid == "lampL" else -1.0)
        else:
            kf.refine(P, os.path.join(T.old_dir, p["file"]), tally)
            detail(P, T)
        objs[pid] = P.build()
    print("refined: %s" % tally)
    T.write(objs, only)


if __name__ == "__main__":
    main()

"""The Carradale car transporter brought up to the rebuilt trucks' detail (Docs/CarTrailer.md, Docs/VehicleRebuild.md).

The trailer is made in Blender by Tools/vehicles/blender/car_trailer.py in the plain style; here, as the box
trailer's rebuild does (boxtrailer.py), every part's mesh is refined (kit_refine: round pieces truly round,
plates chamfered; nothing moves) and given the detail the person asked of every vehicle:

  * wheels: the shared round wheel and tyre (kit_running) on the old wheel's four studs;
  * rear lamp clusters: a pressed back plate, round amber and red lamps with chrome rims on rubber gaskets;
  * amber side marker lamps on the bed's edge channels, front and back;
  * rivet lines along the edge channels and the headboard lip; the deck boards' coach bolts;
  * the lashing ring plates bolted, a chequer tread on the skids' ends.

    python3.11 Tools/vehicles/rebuild/blender/cartrailer.py [--only id,id]
    python3 Tools/vehicles/rebuild/finish_vehicle.py cartrailer

(glTF frame here, as every rebuild script: x left, y up, z forward; the bed's tail is at z = -2.45.)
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

KIND = "cartrailer"
WORDS = ("Detail (the person, 2 Dec 2026 17:49: \"the wheels and tyres need to be more realistic, more circular (not "
         "with edges) ... more details in everything and a more noticeable difference in materials. Like headlight "
         "lenses, chrome edhes, trim lights ... rivets\"). ")
ADDS = {
    "bed": ["lamp_amber", "chrome", "rubber"],
    "lampL": ["chrome", "rubber"], "lampR": ["chrome", "rubber"],
}
BED_TAIL, BED_FRONT, DECK, EDGE = -2.45, 2.55, 0.66, 1.0
LASH_Z = (2.05, 0.85, -0.75, -1.95)


def write_changes(v, floating):
    allow = [{"part": p["id"], "fields": ["bounds", "outline"],
              "why": WORDS + "Its old mesh refined (round pieces truly round, plates chamfered) and detailed; nothing moves."}
             for p in v["parts"] if p.get("file")]
    allow.append({"part": "_truck", "fields": ["outline"], "why": WORDS + "Marker lamps and rivet heads stand a few millimetres proud."})
    adds = [{"part": pid, "tag": t, "why": WORDS + "Lenses, chrome rims, rubber gaskets."} for pid, ts in ADDS.items() for t in ts]
    out = os.path.join(kv.ROOT, "Data", "Vehicles", KIND)
    with open(os.path.join(out, "changes.json"), "w") as f:
        f.write(json.dumps({"kind": KIND, "allow": allow, "addSurfaces": adds, "floating": floating}, indent=1) + "\n")


def marker(P, c, axis, lens, r=0.022):
    """A round marker lamp on a face: rubber gasket, chrome rim, fluted lens."""
    ku.round_lamp(P, c, axis, r, 0.018, "chrome", lens, "chrome", n=32)
    cx, cy, cz = c
    P.cyl((cx - axis[0] * 0.016, cy - axis[1] * 0.016, cz - axis[2] * 0.016), axis, r * 1.2, 0.004, "rubber", n=32, bevel=0.0008)


def detail(P, T):
    pid = P.id
    if pid == "bed":
        for s in (-1, 1):
            x = s * (EDGE + 0.0003)
            n = (s, 0, 0)
            # Rivets along the edge channel's web, top and bottom, between the ring plates.
            for y in (0.578, 0.656):
                P.rivets((x, y, BED_TAIL + 0.08), (x, y, BED_FRONT - 0.06), 0.16, n, "paint_frame", r=0.004)
            # Amber side markers near each end.
            marker(P, (s * (EDGE + 0.02), 0.612, BED_TAIL + 0.20), n, "lamp_amber")
            marker(P, (s * (EDGE + 0.02), 0.612, BED_FRONT - 0.20), n, "lamp_amber")
            # The ring plates' two bolts each.
            for z in LASH_Z:
                for dz in (-0.024, 0.024):
                    P.bolt((s * (EDGE + 0.009), 0.632, z + dz), n, "raw_steel", s=0.009, h=0.004, washer=False, stud=0)
        # Coach bolts down each deck board's run over every cross member.
        for zc in (2.1, 1.5, 0.9, 0.3, -0.3, -0.9, -1.5, -2.05):
            for k in range(10):
                x = -0.94 + 0.002 + (k + 0.5) * (1.88 - 0.004) / 10
                P.cyl((x, DECK + 0.0008, zc), (0, 1, 0), 0.009, 0.0016, "raw_steel", n=12, bevel=0.0004)
        # Rivets along the headboard lip.
        P.rivets((-0.94, 0.70, BED_FRONT + 0.0125), (0.94, 0.70, BED_FRONT + 0.0125), 0.12, (0, 0, 1), "paint_frame", r=0.0045)
        P.rivets((-0.94, 0.76, BED_FRONT + 0.0125), (0.94, 0.76, BED_FRONT + 0.0125), 0.12, (0, 0, 1), "paint_frame", r=0.0045)


def build_lamp(P, s):
    """Rear lamp cluster: a pressed back plate, the amber and the red lamp (round, chrome rimmed)."""
    x0, x1 = sorted((s * 0.875, s * 0.998))
    z = BED_TAIL - 0.001
    P.box((x0, 0.568, z - 0.029), (x1, 0.652, z), "black_metal", 0.003)
    for (x, lens, r) in ((s * 0.906, "lamp_amber", 0.022), (s * 0.962, "lamp_red", 0.026)):
        P.cyl((x, 0.61, z - 0.031), (0, 0, -1), r * 1.12, 0.003, "rubber", n=32, bevel=0.0008)
        P.tube((x, 0.61, z - 0.035), (0, 0, -1), r, r * 0.84, 0.006, "chrome", n=32)
        P.cyl((x, 0.61, z - 0.0355), (0, 0, -1), r * 0.86, 0.006, lens, n=32, bevel=0.0012)
    for x in (x0 + 0.006, x1 - 0.006):
        P.bolt((x, 0.64, z - 0.029), (0, 0, -1), "black_metal", s=0.007, h=0.003, washer=False, stud=0)


def build_wheel(P, T):
    p = T.parts[P.id]
    lo, hi = p["bounds"]["min"], p["bounds"]["max"]
    kr.build_wheel(P, tuple(T.pivot(P.id)), 1 if T.pivot(P.id)[0] > 0 else -1, (hi[1] - lo[1]) / 2, hi[0] - lo[0], rim_r=0.165,
                   hub_r=0.0825,   # (the box trailer's: a wider centre stood its edge beside the studs, wheel_nuts.py)
                   studs=[tuple(b) for b in T.bolts(P.id)], holes=4, rim_tag="paint_trim", valve_tag="raw_steel",
                   hub_face=-0.042, hole_r=0.017)


def main():
    only = kv.only_arg()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    old = json.load(open(os.path.join(kv.ROOT, "Data", "Vehicles", KIND, "vehicle.json")))
    ch = os.path.join(kv.ROOT, "Data", "Vehicles", KIND, "changes.json")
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

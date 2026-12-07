#!/usr/bin/env python3
"""The rebuilt Wayfarer's roof back at Dead Iron's height: what moves with it, after the Blender build
(Tools/vehicles/rebuild/blender/wayfarer.py; Docs/WayfarerRebuild.md, Docs/VehicleRebuild.md).

    python3 Tools/vehicles/rebuild/wayfarer_roof.py [--check]

raise_cab.py (#271) lifted the Wayfarer's roof 11 cm over a cut at 1.50 m for the player's head; the person
chose (2 Dec 2026) to put the raised roofs back and make the player smaller instead. The rebuilt roof, cab and
seats are the Blender script's; this moves the upgrade meshes (Data/Vehicles/wayfarer's) that stood on the
raised roof or hung under it into Data/VehiclesRebuild/wayfarer/parts (pivots kept: the mesh moves in its
pivot's frame):

  * upgrades on the roof: down until they stand on the hoops' top (1.873 m, Dead Iron's), each by its own
    lowest point (on the old truck they stood 2 mm over the raised hoops);
  * upgrades hung under the roof at the front of the cab (gauges, the heater): up against the new roof's
    inside (Dead Iron's roof was a 6 cm slab, the rebuilt one a pressed sheet).

It also writes points.json (the roof's and the cab console's fitting points) and changes.json (every change,
with the person's words), then runs finish_vehicle.py wayfarer for vehicle.json. --check fails if any file
this writes is not as it would write it. Shared with scout_roof.py: its glb mover.
"""
import argparse
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from scout_roof import move_mesh  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
OLD = os.path.join(ROOT, "Data", "Vehicles", "wayfarer")
NEW = os.path.join(ROOT, "Data", "VehiclesRebuild", "wayfarer")
CUT, UP = 1.50, 0.11
HOOP_TOP = 1.873              # the rebuilt roof hoops' top (blender/wayfarer.py HOOP_TOP)
ROOF_INSIDE = 1.8175          # the rebuilt roof's underside (top 1.82, its skin 2.5 mm)
CUSHION_TOP = 0.95            # the rebuilt front seats' cushion (blender/wayfarer.py CUSHION_TOP)
ON_ROOF = 1.95                # an upgrade whose lowest point was over this stood on the raised roof

ROOF_WORDS = ("The person, 2 Dec 2026: put the raised roofs back to their original height and make the avatar "
              "smaller with a proper seating position instead (raise_cab.py, #271, had raised the Wayfarer's 11 cm).")
WHY = {
    "roof": ROOF_WORDS + " A thin pressed roof (Dead Iron's was a 6 cm slab); its four hoops and two rails on bolted feet and saddles.",
    "doorL": ROOF_WORDS + " Its window frame back at the original height.",
    "doorR": ROOF_WORDS + " Its window frame back at the original height.",
    "sideL": ROOF_WORDS + " Pillars, top rail and gutter back at the original height; the rear door cut round the arch, a bolted flare.",
    "sideR": ROOF_WORDS + " Pillars, top rail and gutter back at the original height; the rear door cut round the arch, a bolted flare.",
    "tailWindow": ROOF_WORDS + " Back at the original height.",
    "screen": ROOF_WORDS + " Back at the original height, in two panes.",
    "screenFrame": ROOF_WORDS + " Back at the original height; a centre post and foot rail added.",
    "fixtures": ROOF_WORDS + " Lowered with the roof; the six loose bars that hung in the air over the roof taken off (the person: nothing should hang in the air).",
    "fixed": ROOF_WORDS + " Dead Iron's seat blocks replaced by modelled seats; the front cushions 6 cm lower (0.95 m) so the player sits under the roof.",
    "shell": ROOF_WORDS + " Seat boxes under the new front seats (0.85 m) and the rear bench.",
}
DETAIL = {
    "bumper": "Rebuilt as a C-channel with cut and capped ends and brackets to the dumb irons.",
    "innerWingL": "Rebuilt with the wheel arch cut out of it (Dead Iron's ran through the tyre) and pressed stiffeners.",
    "innerWingR": "Rebuilt with the wheel arch cut out of it (Dead Iron's ran through the tyre) and pressed stiffeners.",
    "wingL": "Rebuilt from folded sheet: the arch's corners cut at 45 degrees, a bolted flare, rivets.",
    "wingR": "Rebuilt from folded sheet: the arch's corners cut at 45 degrees, a bolted flare, rivets.",
    "lid": "Rebuilt with a nose cut at 45 degrees, skirts, hinges and catches.",
    "grille": "Rebuilt: lamp holes, flat bars, mesh, steel surround, framed indicators.",
    "lampL": "Rebuilt with a stepped steel bezel and a fluted lens.",
    "lampR": "Rebuilt with a stepped steel bezel and a fluted lens.",
    "scuttle": "Rebuilt with louvred vents and folded edges.",
    "tailgate": "Rebuilt with pressed panels, a capping rail, strap hinges and the grab bar.",
    "wheel0": "Rebuilt truly round (the person, 2 Dec 17:49: \"more circular (not with edges)\"): the shared kit_running wheel.",
    "wheel1": "Rebuilt truly round (the person, 2 Dec 17:49: \"more circular (not with edges)\"): the shared kit_running wheel.",
    "wheel2": "Rebuilt truly round (the person, 2 Dec 17:49: \"more circular (not with edges)\"): the shared kit_running wheel.",
    "wheel3": "Rebuilt truly round (the person, 2 Dec 17:49: \"more circular (not with edges)\"): the shared kit_running wheel.",
    "mirrorL": "Rectangular head (the person, 2 Dec 2026: rear view mirrors rectangular, rugged and industrial).",
    "mirrorR": "Rectangular head (the person, 2 Dec 2026: rear view mirrors rectangular, rugged and industrial).",
}

RAISED = "Detail (the person, 2 Dec 17:49): seals, chrome bright work, handles, nozzles, wipers, steps and clamps may stand out of the old box."
EXTRA_TAGS = ("chrome", "rubber", "black_metal", "raw_steel", "lamp_amber", "lamp_red")   # (blender/wayfarer.py)
ADD = [{"part": "*", "tag": t, "why": "The person, 2 Dec 17:49: \"a more noticeable difference in materials\" (chrome edges, rubber round windows, "
        "trim lights): a rebuilt part may carry %s where the real part has it." % t} for t in EXTRA_TAGS]

# Upgrades rebuilt in Blender with the shared kit (blender/wayfarer.py build_upgrades, kit_upgrades.py): made
# there, standing on what they bolt to, not moved here.
DETAIL_WORDS = ("The person, 2 Dec 2026 17:49: \"I was expecting more details in everything and a more noticeable "
                "difference in materials\" (roof bar mounting clamps, roof bar raised above roof, vertical parts of roof bar "
                "for strapping onto, winch with rolled up cable, chrome edges, headlight lenses).")
BLENDER_UPGRADES = {
    "upg_roofRack": "clamped to the two middle roof hoops",
    "upg_roofLampBar": "clamped to the front roof hoop",
    "upg_winchElectric": "on a plate bolted to the bumper", "upg_winchUprated": "on a plate bolted to the bumper",
    "upg_cableLong": "a hank on a peg plate bolted to the bumper's face", "upg_ropeSynthetic": "a hank on a peg plate bolted to the bumper's face",
    "upg_spotLamps": "on bracket plates bolted to the bumper's top", "upg_floodLamps": "on bracket plates bolted to the bumper's top",
    "upg_workLamps": "on stalks bolted to the rear cross-beam", "upg_rearWinch": "on a plate bolted to the chassis's rear crossmember",
    "upg_oilCooler": "on legs bolted to the bumper's top", "upg_bullbar": "on plates bolted to the bumper's face",
    "upg_wirelessSet": "on rubber feet on the roof, the aerial on its top", "upg_airHorns": "on a foot plate bolted to the roof",
    "upg_jerryRack": "bolted to the rear cross-beam", "upg_towPack": "bolted to the rear cross-beam",
    "upg_sumpGuard": "hung on straps bolted under the chassis rails", "upg_rockSliders": "on outriggers bolted to the chassis rails",
}

LATER = ("Carried over unchanged from the old Wayfarer; it hung in the air there too (the lock's floatingBefore). "
         "Fixed when its part is rebuilt in the running gear, engine bay and upgrades round: Docs/WayfarerRebuild.md.")
FLOATING = [
    {"parts": ["damper0", "damper1", "reliefValve"], "why": "Running gear and engine pieces. " + LATER},
    {"parts": ["engine"], "why": "Pieces of the engine that stood up into Dead Iron's 9 cm bonnet slab (the rebuilt bonnet is a sheet, so it shows they were never "
     "fixed to the block below), and its front pad. " + LATER},
    {"parts": ["fixed"], "why": "The front of the old chassis (the dumb irons and a towing jaw). " + LATER},
    {"parts": ["fixtures", "fixed"], "why": "Dash switches, the accelerator pedal and the rear grab handles carried over from Dead Iron's fixtures. " + LATER},
    {"parts": ["upg_brakeServo", "upg_breathers", "upg_turboKit", "upg_coldStart", "upg_waterTrap", "upg_winchBar"],
     "why": "Upgrades with no bracket to the truck. " + LATER},
]


def make():
    v = json.load(open(os.path.join(OLD, "vehicle.json")))
    out = {}
    allow = [{"part": p, "fields": ["bounds", "outline"], "why": w} for p, w in WHY.items()]
    allow += [{"part": p, "fields": ["bounds", "outline"], "why": w + " " + RAISED} for p, w in DETAIL.items()]
    cab_down = 0.0
    for p in v["parts"]:
        pid, lo, hi = p["id"], p["bounds"]["min"][1], p["bounds"]["max"][1]
        if not pid.startswith("upg_"):
            continue
        path = os.path.join(OLD, p["file"])
        if pid in BLENDER_UPGRADES:
            allow.append({"part": pid, "fields": ["bounds", "outline"], "why": DETAIL_WORDS + " Rebuilt with the shared kit, %s." % BLENDER_UPGRADES[pid]})
            continue
        if pid == "upg_compressor":
            # It stood on Dead Iron's passenger seat block (top 1.0); the rebuilt seat's cushion is at 0.95.
            down = round(lo - CUSHION_TOP, 4)
            out["parts/%s.glb" % pid] = move_mesh(path, p["pivot"][1], down)
            allow.append({"part": pid, "fields": ["bounds", "outline"], "why": "It stands on the passenger seat, so it comes down with the lowered cushion (%.1f cm). " % (down * 100) + ROOF_WORDS})
        elif lo >= ON_ROOF:
            down = round(lo - HOOP_TOP, 4)
            out["parts/%s.glb" % pid] = move_mesh(path, p["pivot"][1], down)
            allow.append({"part": pid, "fields": ["bounds", "outline"], "why": ROOF_WORDS + " It stands on the roof hoops, so it comes down with them (%.1f cm)." % (down * 100)})
        elif lo >= CUT:
            down = round(hi - ROOF_INSIDE, 4)
            cab_down = max(cab_down, down)
            out["parts/%s.glb" % pid] = move_mesh(path, p["pivot"][1], down)
            allow.append({"part": pid, "fields": ["bounds", "outline"], "why": ROOF_WORDS + " It hangs under the roof at the front of the cab, so it comes up under the new roof's inside (%.1f cm lower)." % (down * 100)})
    # Parts carried over with their old mesh refined (blender/kit_refine.py): round pieces turned truly round,
    # plates chamfered. Their boxes and outlines move by millimetres.
    named = {e["part"] for e in allow}
    for p in v["parts"]:
        f = p.get("file")
        new = os.path.join(NEW, f) if f else None
        if f and p["id"] not in named and "parts/%s.glb" % p["id"] not in out and os.path.exists(new) \
                and open(new, "rb").read() != open(os.path.join(OLD, f), "rb").read():
            allow.append({"part": p["id"], "fields": ["bounds", "outline"],
                          "why": "detail (the person, 2 Dec 17:49: \"more circular (not with edges)\"): the old mesh refined, its round pieces truly round and its plates chamfered."})
    pts = json.load(open(os.path.join(OLD, "points.json")))
    for q in pts["points"]:
        if q["type"] == "roof":
            q["at"][1] = HOOP_TOP
        elif q["type"] == "cab":
            q["at"][1] = round(q["at"][1] - cab_down, 4)
    pts["source"] = "Tools/vehicles/rebuild/wayfarer_roof.py, from Data/Vehicles/wayfarer/points.json (Tools/vehicle_upgrades/upgrades.py)"
    out["points.json"] = (json.dumps(pts, indent=1) + "\n").encode()
    allow.append({"part": "_truck", "fields": ["points", "outline"], "why": ROOF_WORDS + " The roof's fitting point is on the hoops' top, the cab console's under the new roof."})
    out["changes.json"] = (json.dumps({"kind": "wayfarer", "allow": allow, "addSurfaces": ADD, "floating": FLOATING}, indent=1) + "\n").encode()
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    files = make()
    if a.check:
        bad = [rel for rel, data in sorted(files.items()) if not os.path.exists(os.path.join(NEW, rel)) or open(os.path.join(NEW, rel), "rb").read() != data]
        if bad:
            sys.exit("Data/VehiclesRebuild/wayfarer not as Tools/vehicles/rebuild/wayfarer_roof.py writes it: " + ", ".join(bad))
        print("wayfarer roof: %d files as written" % len(files))
        return
    for rel, data in files.items():
        path = os.path.join(NEW, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as fh:
            fh.write(data)
    print("wayfarer roof: %d files written" % len(files))
    for f in os.listdir(os.path.join(NEW, "parts")):
        old = os.path.join(OLD, "parts", f)
        if os.path.exists(old) and open(old, "rb").read() == open(os.path.join(NEW, "parts", f), "rb").read():
            os.remove(os.path.join(NEW, "parts", f))
    subprocess.run([sys.executable, os.path.join(HERE, "finish_vehicle.py"), "wayfarer"], check=True)


if __name__ == "__main__":
    main()

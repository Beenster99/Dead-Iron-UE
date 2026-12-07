#!/usr/bin/env python3
"""The rebuilt Surveyor's last steps after the Blender build (Tools/vehicles/rebuild/blender/surveyor.py;
Docs/VehicleRebuild.md).

    python3 Tools/vehicles/rebuild/surveyor_finish.py [--check]

  * The roof kit (lamp bar, wireless set, air horns, stack exhaust, rack) bolts to welded mounting bosses
    the rebuilt roof now has under each of its bolts (they hung in the air 8 cm over Dead Iron's roof), so its
    own meshes stay where they were; the rack is rebuilt (blender/surveyor.py build_roof_rack).
  * changes.json: every part whose outline the new detail changes, with the reason, and what still hangs in
    the air because its part is not rebuilt yet (round 2, as on the Scout).
  * Then Tools/vehicles/rebuild/finish_vehicle.py surveyor writes vehicle.json.

--check fails if any file this writes is not as it would write it.
"""
import argparse
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
OLD = os.path.join(ROOT, "Data", "Vehicles", "surveyor")
NEW = os.path.join(ROOT, "Data", "VehiclesRebuild", "surveyor")
WHEEL = ("The person, 2 Dec 2026: \"the wheels and tyres need to be more realistic, more circular (not with edges)\": a round "
         "tyre with a cross-country tread on a pressed steel disc wheel with hand holes, a lock ring and the hub cap.")
DETAIL = {
    "roof": "Rebuilt as pressed sheet with raised ribs, drip rails, riveted seams, a bolted crew hatch, amber clearance lamps, and welded mounting bosses under the roof kit's bolts (it hung 8 cm in the air over Dead Iron's roof); the dome lamp's bezel and the sun visor's hinge inside.",
    "cabSideL": "Rebuilt as folded box-section pillars with rivet heads, a ribbed sill, hinge leaves and bolted mirror brackets.",
    "cabSideR": "Rebuilt as folded box-section pillars with rivet heads, a ribbed sill, hinge leaves and bolted mirror brackets.",
    "cabBack": "Rebuilt with pressed ribs, a rubber-and-steel window frame, rivets and grab handles.",
    "doorL": "Rebuilt as a box door with a pressed swage rib, strap hinges on the pin line, rivets, the pull handle and lock.",
    "doorR": "Rebuilt as a box door with a pressed swage rib, strap hinges on the pin line, rivets, the pull handle and lock.",
    "scuttle": "Rebuilt with end plates, a rivet line and louvred vent flaps on hinges with turn-button latches.",
    "screenFrame": "Rebuilt with the posts raked along the glass, rubber glazing, rivets and the wipers parked along the foot.",
    "screenL": "The glass set in the plane of Dead Iron's raked screen.",
    "screenR": "The glass set in the plane of Dead Iron's raked screen.",
    "bonnetTop": "Rebuilt as pressed facets with turned-down edges, a centre piano hinge and bolted hold-down straps.",
    "bonnetL": "Rebuilt with pressed louvre hoods, folded edges, rivets and the catches with their T handle.",
    "bonnetR": "Rebuilt with pressed louvre hoods, folded edges, rivets and the catches with their T handle.",
    "grille": "Rebuilt in flat plate and channel bars with welds, a woven mesh, the starting-handle ring and bolts.",
    "wingL": "Rebuilt from folded sheet with a turned-down skirt, a swage bead and rivet heads; the side lamp in a steel box.",
    "wingR": "Rebuilt from folded sheet with a turned-down skirt, a swage bead and rivet heads; the side lamp in a steel box.",
    "innerWingL": "Rebuilt with pressed ribs and rivet lines.",
    "innerWingR": "Rebuilt with pressed ribs and rivet lines.",
    "lampL": "Rebuilt as a faceted steel bowl with a bolted rim, a bolted stalk bracket and a welded guard cage.",
    "lampR": "Rebuilt as a faceted steel bowl with a bolted rim, a bolted stalk bracket and a welded guard cage.",
    "bumper": "Rebuilt as 8 mm channel with capped ends, a treaded top plate, welded brackets and bolts, mounting plates onto the chassis rails and stand-off pads for the bull bar.",
    "mirrorL": "Rectangular head (the person, 2 Dec 2026: \"make rear view mirrors rectangular again (remember rugged and industrial)\") on flat-bar arms bolted to the A pillar's brackets, so it no longer hangs in the air.",
    "mirrorR": "Rectangular head (the person, 2 Dec 2026: \"make rear view mirrors rectangular again (remember rugged and industrial)\") on flat-bar arms bolted to the A pillar's brackets, so it no longer hangs in the air.",
    "guardL": "Rebuilt as folded sheet with pressed ribs, brackets bolted up to the bed and a clamped rubber mudflap.",
    "guardR": "Rebuilt as folded sheet with pressed ribs, brackets bolted up to the bed and a clamped rubber mudflap.",
    "lockers": "Rebuilt with a ribbed lid and drip edge, ribbed end walls, framed door openings, hinges, stays and hasps.",
    "snorkel": "Rebuilt as round tube with a mitred elbow, a square ram-air head with mesh, and stand-off clamps bolted to the cab front.",
    "shell": "The cab front, dash and tunnels rebuilt (stiffened bulkhead, faceted crash roll, bolted engine cover with handles); the rest carried over.",
    "wheel0": WHEEL, "wheel1": WHEEL, "wheel2": WHEEL, "wheel3": WHEEL, "wheel4": WHEEL, "wheel5": WHEEL,
    "upg_roofRack": "The person, 2 Dec 2026, asked for \"roof bar mounting clamps, roof bar raised above roof, vertical parts of roof bar for strapping onto\": the frame raised on legs with gussets and U-bolt clamps, timber slats, upright posts with lashing eyes.",
    "fixed": "The seats rebuilt (pleated canvas on tube frames, at Dead Iron's heights), the cab floor in chequer plate, the cab steps in grip strut and the crane's winch with its coiled rope, gears and brake (the person, 2 Dec 2026: \"side steps with grippers, winch with rolled up cable\"); the rest carried over.",
}
ROUND2 = ("Round 2 (the person, 2 Dec 2026: \"Nothing should 'hang in the air'\"; 17:49: \"more details in everything\"): "
          "it hung in the air on Dead Iron's truck, so it now stands on the truck by a spacer, a stay or a box-section "
          "arm bolted at each end (find_brackets.py), its shape refined (kit_refine) or rebuilt from the shared kit "
          "(kit_upgrades: the lamps, air horns and bull bar).")
for _p in ['upg_floodLamps', 'upg_spotLamps', 'upg_airHorns', 'upg_bullbar', 'upg_cableLong', 'upg_ropeSynthetic', 'upg_winchElectric', 'upg_winchHeavy', 'upg_winchUprated', 'upg_oilCooler', 'upg_longRangeTank', 'upg_jerryRack', 'upg_surveyorJib', 'upg_plankMounts', 'upg_secondBattery', 'upg_workLamps', 'upg_partsDavit', 'upg_crawlerBox', 'upg_overdrive', 'upg_exhaustBrake', 'upg_stabiliserLegs', 'reliefValve', 'charging', 'glow0', 'glow1', 'glow2', 'glow3', 'glow4', 'damper1', 'damper2', 'damper3', 'damper4', 'damper5']:
    DETAIL[_p] = ROUND2
DETAIL["fixtures"] = ROUND2
DETAIL["shaft1"] = ROUND2
TRUCK = ("detail (the person, 2 Dec 17:49): the whole truck's outline grows by the rear guards' rubber mudflaps "
         "(the most, about 0.18 m² from the side), the roof rack raised on its legs with upright lashing posts, the bonnet "
         "sides' louvre hoods, the wipers and washer jets; it loses a little where the wings, grille and tyres are now "
         "folded sheet, flat bars and a round tyre in place of Dead Iron's blocks (each part's own change is listed above).")



ADDED = "detail (the person, 2 Dec 17:49: \"a more noticeable difference in materials. Like headlight lenses, chrome edges, trim lights, rubber around windows\")"


def added_surfaces():
    """Each rebuilt part's surfaces its mesh now uses that the old part had not (chrome trim, rubber seals,
    lamp lenses): changes.json addSurfaces, so finish_vehicle.py gives the part the truck's entry for each."""
    sys.path.insert(0, HERE)
    from finish_vehicle import mesh_tags
    old = json.load(open(os.path.join(OLD, "vehicle.json")))
    out = []
    for p in old["parts"] + old.get("levers", []):
        f = p.get("file")
        if not f or not os.path.exists(os.path.join(NEW, f)):
            continue
        new = os.path.join(NEW, f)
        if os.path.exists(os.path.join(OLD, f)) and open(os.path.join(OLD, f), "rb").read() == open(new, "rb").read():
            continue
        have = {x["tag"] for x in p.get("surfaces", [])}
        for t in sorted(set(mesh_tags(new)) - have):
            out.append({"part": p["id"], "tag": t, "why": ADDED})
    return out


def make(floating, adds):
    out = {}
    allow = [{"part": p, "fields": ["bounds", "outline"], "why": w} for p, w in DETAIL.items()]
    allow.append({"part": "_truck", "fields": ["outline"], "why": TRUCK})
    out["changes.json"] = (json.dumps({"kind": "surveyor", "allow": allow, "addSurfaces": adds, "floating": floating}, indent=1) + "\n").encode()
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    floating = json.load(open(os.path.join(HERE, "surveyor_floating.json")))
    files = make(floating, added_surfaces())
    if a.check:
        bad = [rel for rel, data in sorted(files.items()) if not os.path.exists(os.path.join(NEW, rel)) or open(os.path.join(NEW, rel), "rb").read() != data]
        if bad:
            sys.exit("Data/VehiclesRebuild/surveyor not as Tools/vehicles/rebuild/surveyor_finish.py writes it: " + ", ".join(bad))
        print("surveyor finish: %d files as written" % len(files))
        return
    for rel, data in files.items():
        path = os.path.join(NEW, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as fh:
            fh.write(data)
    print("surveyor finish: %d files written" % len(files))
    for f in os.listdir(os.path.join(NEW, "parts")):
        old = os.path.join(OLD, "parts", f)
        if os.path.exists(old) and open(old, "rb").read() == open(os.path.join(NEW, "parts", f), "rb").read():
            os.remove(os.path.join(NEW, "parts", f))
    subprocess.run([sys.executable, os.path.join(HERE, "finish_vehicle.py"), "surveyor"], check=True)


if __name__ == "__main__":
    main()

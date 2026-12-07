#!/usr/bin/env python3
"""The rebuilt Colossus's changes.json, then its vehicle.json (after Tools/vehicles/rebuild/blender/colossus.py;
Docs/VehicleRebuild.md, project files vehicle-rebuild/truck-brief.md).

    python3 Tools/vehicles/rebuild/colossus_finish.py [--check]

changes.json says every way the rebuilt Colossus differs from the old one, each with its reason: the surfaces
the person's detail list adds (lenses, chrome, rubber seals, marker lamps), the outlines and boxes that detail
grows, the upgrades given brackets so they no longer hang in the air, and (`floating`) what still hangs in the
air because its part is not rebuilt yet. --check fails if changes.json is not as this writes it.
"""
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
NEW = os.path.join(ROOT, "Data", "VehiclesRebuild", "colossus")

DETAIL = "Detail (the person, 2 Dec 17:49): "
WORDS = ("\"the wheels and tyres need to be more realistic, more circular (not with edges) ... headlight lenses, chrome "
         "edges, trim lights, rubber around windows, windscreen wipers, more detailed grills, nozzles for windscreen "
         "cleaning, door handle detail, rivets, roof bar mounting clamps, roof bar raised above roof, vertical parts of "
         "roof bar for strapping onto. under window vents that flap, side steps with grippers, winch with rolled up cable\"")

# Surfaces each rebuilt part gains (the same list as blender/colossus.py ADD).
ADD = {
    "lampL": ["lamp_lens", "chrome"], "lampR": ["lamp_lens", "chrome"],
    "doorL": ["rubber", "chrome", "black_metal"], "doorR": ["rubber", "chrome", "black_metal"],
    "screen": ["rubber", "black_metal", "raw_steel"],
    "cabBack": ["rubber"],
    "roof": ["lamp_amber", "chrome"],
    "cabSideL": ["lamp_amber", "chrome", "rubber"], "cabSideR": ["lamp_amber", "chrome", "rubber"],
    "shell": ["lamp_amber", "chrome", "rubber", "black_metal", "raw_steel"],
    "grille": ["chrome", "black_metal"],
    "wingL": ["lamp_amber", "chrome", "rubber"], "wingR": ["lamp_amber", "chrome", "rubber"],
    "upg_roofRack": ["raw_steel"],
}
WHY_TAG = {
    "lamp_lens": "a fluted glass lens in the headlamp", "chrome": "chrome bright work (bezels, handles, trim)",
    "rubber": "rubber seals round the glass and lamps", "black_metal": "black wiper arms, keyholes, vent mesh",
    "raw_steel": "bare steel fittings (washer jets, stays, bolts)", "lamp_amber": "amber marker and clearance lamps",
}

# Bounds and outlines the detail grows (each part's own box and silhouette; the truck's stays the same).
ALLOW = {
    "roof": "Clearance lamps on the visor, a headlining inside, the work lamps' yokes and guards.",
    "cabSideL": "The side repeater lamp, the closed front post beside the door hinges, the mirror bracket in box section.",
    "cabSideR": "The side repeater lamp, the closed front post beside the door hinges, the mirror bracket in box section.",
    "doorL": "Rubber seals round the glass, the shut-edge weather strip, hinge knuckles, the chromed handle.",
    "doorR": "Rubber seals round the glass, the shut-edge weather strip, hinge knuckles, the chromed handle.",
    "cabBack": "The posts either side of the rear window (Dead Iron left the cab open there), rubber seals, stiffeners.",
    "screen": "Wipers parked on the bottom rail, washer jets, rubber seals.",
    "lid": "Pressed louvres open to the back, hinge knuckles, side catches.",
    "wingL": "Pressed beads, the marker lamp, a rubber beading on the outer edge.",
    "wingR": "Pressed beads, the marker lamp, a rubber beading on the outer edge.",
    "innerWingL": "Turned flanges and stiffening ribs.",
    "innerWingR": "Turned flanges and stiffening ribs.",
    "grille": "Heavy flat bars, chrome trim round the opening, the mesh behind.",
    "lampL": "Fluted lens, chrome bezel, stone guard, the trunnion stand.",
    "lampR": "Fluted lens, chrome bezel, stone guard, the trunnion stand.",
    "bumper": "Chamfered capped ends, gussets, raised tread on the top.",
    "mirrorL": "Rectangular head (fleet rule) on tube arms and clamp blocks.",
    "mirrorR": "Rectangular head (fleet rule) on tube arms and clamp blocks.",
    "shell": "Vent flaps propped open under the screen, the ballast box's channel stiffeners, rub rail, corner posts and marker lamps.",
    "fixed": "Modelled seats for Dead Iron's solid blocks, grip-tread steps, the steering column the wheel hung from, the exhaust stack's clamps.",
}
for i in range(6):
    ALLOW["wheel%d" % i] = "Round tyre (128 facets, smooth) with staggered chevron lugs for Dead Iron's 36-sided one; split rim, disc, nuts, hub cap."

# Upgrades given what holds them (the person: nothing hangs in the air); their boxes change with it.
BRACKETS = {
    "upg_roofRack": "Raised on clamped, bolted feet down to the roof (it stood 18 cm over the roof on nothing), with upright stakes and lashing eyes for straps.",
    "upg_winchUprated": "A drum with its wire rope wound on, a roller fairlead, end frames and a mounting plate on the bumper's face (it hung 4 mm off it).",
    "upg_winchHeavy": "A drum with its wire rope wound on, a roller fairlead, end frames and a mounting plate on the bumper's face (it hung 4 mm off it).",
    "upg_winchElectric": "A drum with its wire rope wound on, the motor, a roller fairlead, end frames and a mounting plate on the bumper's face (it hung 4 mm off it).",
    "upg_twinWinch": "Two drums with their wire ropes wound on, roller fairleads, end frames and mounting plates on the bumper's face (it hung 4 mm off it).",
    "upg_rearWinch": "A drum with its wire rope wound on, a roller fairlead, and brackets out to the chassis rails' ends (it hung 5 cm off them).",
}

NEXT = ("Carried over unchanged from the old Colossus in this round of the rebuild; it hung in the air there too (the "
        "lock's floatingBefore). Fixed when its part is rebuilt (engine bay, running gear, upgrade brackets: the next round).")
FLOATING = [
    {"parts": ["damper0", "damper1", "damper5", "brakeHose0", "brakeHose1", "fan", "radiator", "starter", "fuelFilter"],
     "why": "Running gear and engine pieces. " + NEXT + " (damper5 rested inside Dead Iron's solid box rail, now a hollow section.)"},
    {"parts": ["airFilter", "intakeHose"], "why": "The air filter and its hose, in the engine bay. " + NEXT},
    {"parts": ["fixed", "fixtures", "fuelFilter"], "why": "Pieces of the chassis, engine bay and dash fittings (fixed, fixtures). " + NEXT},
    {"parts": ["axle0", "axle1", "drum0", "drum1", "drum2", "drum3", "hub0", "hub1", "hub2", "hub3", "joint0", "joint1",
               "halfShaft2", "halfShaft3", "shackle0", "shackle1", "shackle2", "shackle3", "shoes0", "shoes1", "shoes2", "shoes3",
               "spring0", "spring1", "spring2", "spring3", "steeringBox", "trackRodEnd0", "trackRodEnd1",
               "wheel0", "wheel1", "wheel2", "wheel3", "upg_heavySprings", "upg_liftBlocks", "upg_allTerrainTyres",
               "upg_mudTyres", "upg_roadTyres", "upg_tyreChains"],
     "why": "The front and middle axles with their springs, brakes and steering: Dead Iron's spring shackles stop short of the chassis. "
            "The rebuilt wheels now sit on their brake drums (they stood 2 to 4 cm off them), so they hang with their axle. " + NEXT},
    {"parts": ["upg_cableLong", "upg_ropeSynthetic", "upg_winchElectric", "upg_winchUprated", "upg_twinWinch", "upg_winchHeavy",
               "upg_tyrePressureKit", "upg_jerryRack", "upg_longBoom", "upg_tyreChains", "upg_recoverySpade", "upg_airHorns",
               "upg_plankMounts", "upg_dozerBlade", "upg_secondBattery", "upg_brakeServo", "upg_oilCooler", "upg_heavyDrawbar",
               "upg_outriggers", "upg_stabiliserLegs", "upg_breathers", "upg_turboKit", "upg_workLamps", "upg_coldStart",
               "upg_stackExhaust", "upg_crawlerBox", "upg_overdrive", "upg_trailerAirBrakes", "upg_roofLampBar", "upg_wirelessSet",
               "upg_twinRears", "upg_rearWinch"],
     "why": "Upgrades with no bracket to the truck yet. " + NEXT + " (The turbo kit sat inside Dead Iron's solid bonnet block; the tyre pressure kit touched its solid roof slab.)"},
]


def changes():
    allow = []
    for pid, why in ALLOW.items():
        allow.append({"part": pid, "fields": ["bounds", "outline"], "why": DETAIL + why})
    for pid, why in BRACKETS.items():
        allow.append({"part": pid, "fields": ["bounds", "outline"], "why": "The person, 2 Dec 2026: nothing should hang in the air; " + WORDS + ". " + why})
    allow.append({"part": "_truck", "fields": ["outline"], "why": DETAIL + "the wheels' round tyres and lugs, lamps, seals, wipers and vent flaps change the truck's silhouette by a few cm² at its edges; " + WORDS})
    adds = []
    for pid, tags in ADD.items():
        for t in tags:
            adds.append({"part": pid, "tag": t, "why": DETAIL + WHY_TAG[t] + "; " + WORDS})
    adds.append({"part": "fixed", "tag": "black_metal",
                 "why": "The exhaust stack ends in an open pipe with a soot-black bore (the person, 2 Dec 2026: "
                        "\"engine exhausts need to be hollow\"; #477 gave the old truck's part this surface after the lock was taken)"})
    return {"kind": "colossus", "allow": allow, "addSurfaces": adds, "floating": FLOATING}


def main():
    data = (json.dumps(changes(), indent=1) + "\n").encode()
    path = os.path.join(NEW, "changes.json")
    if "--check" in sys.argv:
        if not os.path.exists(path) or open(path, "rb").read() != data:
            sys.exit("Data/VehiclesRebuild/colossus/changes.json not as Tools/vehicles/rebuild/colossus_finish.py writes it")
        print("colossus: changes.json as written")
        return
    os.makedirs(NEW, exist_ok=True)
    with open(path, "wb") as fh:
        fh.write(data)
    subprocess.run([sys.executable, os.path.join(HERE, "finish_vehicle.py"), "colossus"], check=True)


if __name__ == "__main__":
    main()

"""Puts the person's bought bikes into the game on their PC (motorbikes plan M4, Docs/Bikes.md "The bought bikes").
The models are bought (CGTrader): nothing this makes goes into git (Data/Bikes/Bought/ is ignored).

For each bike: Torque Shed's own split of the bought model (torque-shed-ue BikesV2/foundry/bought_auto.py, run
7 Dec 2026: a V2 .glb with its .json beside it) is split again into Dead Iron's moving groups by
Tools/bikes/split_bike.py in Blender, into Data/Bikes/Bought/<id>/; its ride (Tools/bikes/bought/<id>/ride.json,
make_rides.py) is copied beside it; and Data/Bikes/Bought/places.json lists them for the lean-to. Then
Tools/bikes/ue_import_bikes.py (in the editor) imports them as it does the Corvano.

    python Tools/bikes/bought/install.py --blender "G:/Blender Foundation/Blender 5.2/blender.exe" \
        [--treads G:/Dev/torque-shed-ue/Data/Parts/Redrawn/tyre] kawasaki_kle500="G:/CGTrader Models/game/kawasaki_kle500.glb" ...

The exports have rims only: the game bends Torque Shed's tread round each (--treads: torque-shed-ue's tyre treads,
when the exports are not inside torque-shed-ue's Data). A bike with a Tools/bikes/bought/<id>/shock.json (the
Kawasakis: their exports fused the rear shock into other surfaces) has its shock carved out to move (--shock).
"""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(ROOT, "Data", "Bikes", "Bought")
SPLIT = os.path.join(ROOT, "Tools", "bikes", "split_bike.py")


def main(argv):
    blender = None
    if "--blender" in argv:
        i = argv.index("--blender")
        blender = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
    treads = []
    if "--treads" in argv:
        i = argv.index("--treads")
        treads = ["--treads", argv[i + 1]]
        argv = argv[:i] + argv[i + 2:]
    if not blender or not argv:
        raise SystemExit(__doc__)
    done = []
    for pair in argv:
        bike_id, glb = pair.split("=", 1)
        ride = os.path.join(HERE, bike_id, "ride.json")
        if not os.path.exists(ride):
            raise SystemExit("no ride for %s (%s): add it to make_rides.py" % (bike_id, ride))
        if not os.path.exists(os.path.splitext(glb)[0] + ".json"):
            raise SystemExit("no Torque Shed json beside %s" % glb)
        dest = os.path.join(OUT, bike_id)
        if os.path.isdir(os.path.join(dest, "parts")):
            shutil.rmtree(os.path.join(dest, "parts"))
        os.makedirs(dest, exist_ok=True)
        # (M4) A bike whose shock the export fused into other surfaces has its own measured in shock.json: carved out.
        shock = os.path.join(HERE, bike_id, "shock.json")
        shock = ["--shock", shock] if os.path.exists(shock) else []
        r = subprocess.run([blender, "-b", "--factory-startup", "-P", SPLIT, "--", glb, bike_id, "--out", dest] + treads + shock)
        if r.returncode != 0 or not os.path.exists(os.path.join(dest, "model.json")):
            raise SystemExit("split_bike.py failed on %s" % bike_id)
        shutil.copyfile(ride, os.path.join(dest, "ride.json"))
        done.append(bike_id)
        print("INSTALLED %s -> %s" % (bike_id, dest))
    places = os.path.join(OUT, "places.json")
    have = json.load(open(places)).get("bikes", []) if os.path.exists(places) else []
    for b in done:
        if b not in have:
            have.append(b)
    with open(places, "w") as f:
        json.dump({"about": "The person's bought bikes in the lean-to, after the repo's own (Tools/bikes/bought/install.py; never in git).",
                   "bikes": have}, f, indent=1)
    print("DONE: %d bikes, lean-to list %s" % (len(done), have))


if __name__ == "__main__":
    main(sys.argv[1:])

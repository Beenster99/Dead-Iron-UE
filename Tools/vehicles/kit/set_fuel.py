#!/usr/bin/env python3
"""
Give a kit-made vehicle the other fuel's engine (new vehicles plan N2, Docs/NewVehicles.md).

    python3 Tools/vehicles/kit/set_fuel.py gunner --fuel petrol --like scout --cylinders 8 [--engine engine.json]

A kind started from a diesel donor (the Gunner from the Ranger) keeps the donor's fuel system as stand-ins.
This makes it the other fuel's, the way the game already tells a petrol engine from a diesel
(Data/Sim/Vehicles/<kind>.json engine.fuel, VehicleSpec::Engine.Petrol):

  * its tuning: engine.fuel, engine.cylinders and, with --engine, the engine's own numbers (a JSON object
    merged over `engine`: torque curve, idle and top revs, starter ...); the fuel's slots in place of the
    other fuel's (the --like kind's slot entries: carburettor, distributor, plugs ... or injection, glow
    plugs, injectors);
  * the parts book's slots (Data/Shop/prices.json) the same way;
  * its parts (vehicle.json): the other fuel's own parts come off (injection pump, injectors, glow plugs;
    or carburettor, ignition parts, spark plugs), and the --like kind's carburettor (or injection pump)
    goes where the old one sat, its model copied (a stand-in until N3 models its own); the lift pump,
    filter and engine are tagged with the fuel.

Then the scripts that write the rest from the fuel and cylinders are run again for the kind: plugs.py
(a plug in every cylinder), the Blender engine_parts.py (the ignition parts or injectors, needs the bpy
module: .bpy/bin/python, Docs/Tools.md) and engine_parts.py (their entries), baked_parts.py, the
kind's lock. Then bake the wear of the kind's new and changed parts
(Tools/vehicles/wear/bake_wear.py <kind> --only ...) and lock it again.

plugs.py and engine_parts.py write every kind, and the older kinds' meshes have moved on since (their wear
bake): keep only this kind's changes (git checkout the other kinds' files) before committing.
"""
import argparse, copy, json, os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))

DIESEL_ONLY = re.compile(r"^(injection|injector\d*|injectors|glow\d*|glowPlugs|fuelPumpDiesel|fuelFilterDiesel|engineDiesel)$")
PETROL_ONLY = re.compile(r"^(carburettor|plug\d*|plugs|distributor|condenser|points|rotor|distCap|coil|lead\d*|leads)$")
# The fuel's own pump in place of the other's, where it sat.
FUEL_PUMP = {"petrol": "carburettor", "diesel": "injection"}


def load(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return json.load(f)


def save(rel, data):
    with open(os.path.join(ROOT, rel), "w", encoding="utf-8") as f:
        json.dump(data, f, indent=1, ensure_ascii=False)
        f.write("\n")


def swap_slots(slots, donor_slots, fuel):
    """The other fuel's slots out, the donor's for this fuel in (in the donor's order, after the engine's)."""
    gone = DIESEL_ONLY if fuel == "petrol" else PETROL_ONLY
    keep = PETROL_ONLY if fuel == "petrol" else DIESEL_ONLY
    out = {}
    for k, v in slots.items():
        if gone.match(k):
            continue
        if k in ("fuelPump", "fuelFilter") and k in donor_slots:
            v = donor_slots[k]
        out[k] = v
    for k, v in donor_slots.items():
        if keep.match(k) and k not in out:
            out[k] = v
    return out


def run(args, py=None):
    subprocess.run([py or sys.executable] + args, cwd=ROOT, check=True)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("kind")
    ap.add_argument("--fuel", choices=("petrol", "diesel"), required=True)
    ap.add_argument("--like", required=True, help="a kind with this fuel whose fuel parts it borrows")
    ap.add_argument("--cylinders", type=int, required=True)
    ap.add_argument("--engine", help="a JSON file: the engine's own numbers, merged over its tuning's engine")
    ap.add_argument("--bpy", default=os.path.join(ROOT, ".bpy", "bin", "python"))
    ap.add_argument("--no-regen", action="store_true", help="only the data, none of the scripts after")
    a = ap.parse_args(argv)
    kind, fuel, like = a.kind, a.fuel, a.like
    kinds = load("Data/Vehicles/kinds.json")["kinds"]
    if kind not in kinds or kinds[kind].get("stage") == "in game":
        sys.exit("%s: only a kit-made kind (Data/Vehicles/kinds.json, not \"in game\")" % kind)

    # Its tuning.
    sim_rel = "Data/Sim/Vehicles/%s.json" % kind
    sim, lsim = load(sim_rel), load("Data/Sim/Vehicles/%s.json" % like)
    if lsim["engine"].get("fuel") != fuel:
        sys.exit("%s's engine is not %s" % (like, fuel))
    eng = sim["engine"]
    if a.engine:
        with open(a.engine, encoding="utf-8") as f:
            eng.update(json.load(f))
    eng["fuel"], eng["cylinders"] = fuel, a.cylinders
    sim["slots"] = swap_slots(sim["slots"], lsim["slots"], fuel)
    save(sim_rel, sim)

    # The parts book's slots.
    prices = load("Data/Shop/prices.json")
    pk = prices["kinds"] if "kinds" in prices else prices
    pk[kind]["slots"] = swap_slots(pk[kind]["slots"], pk[like]["slots"], fuel)
    save("Data/Shop/prices.json", prices)

    # Its parts.
    man_rel = "Data/Vehicles/%s/vehicle.json" % kind
    man, lman = load(man_rel), load("Data/Vehicles/%s/vehicle.json" % like)
    lparts = {p["id"]: p for p in lman["parts"]}
    gone = DIESEL_ONLY if fuel == "petrol" else PETROL_ONLY
    other = FUEL_PUMP["diesel" if fuel == "petrol" else "petrol"]
    mine = FUEL_PUMP[fuel]
    old = next((p for p in man["parts"] if p["id"] == other), None)
    parts = []
    for p in man["parts"]:
        if gone.match(p["id"]):
            if p["id"] == other and mine in lparts and not any(q["id"] == mine for q in man["parts"]):
                n = copy.deepcopy(lparts[mine])
                d = [old["pivot"][i] - n["pivot"][i] for i in range(3)]
                n["pivot"] = list(old["pivot"])
                n["pivotUE"] = [round(old["pivot"][2] * 100, 2), round(-old["pivot"][0] * 100, 2), round(old["pivot"][1] * 100, 2)]
                n["bounds"] = {k: [round(v[i] + d[i], 4) for i in range(3)] for k, v in n["bounds"].items()}
                n["on"], n["addon"], n["fuel"] = ["engine"], False, fuel
                shutil.copyfile(os.path.join(ROOT, "Data/Vehicles", like, n["file"]), os.path.join(ROOT, "Data/Vehicles", kind, n["file"]))
                parts.append(n)
            continue
        if p["id"] in ("engine", "fuelPump", "fuelFilter"):
            p["fuel"] = fuel
        parts.append(p)
    man["parts"] = parts
    save(man_rel, man)
    for f in os.listdir(os.path.join(ROOT, "Data/Vehicles", kind, "parts")):
        if gone.match(f[:-4]) and f.endswith(".glb"):
            os.remove(os.path.join(ROOT, "Data/Vehicles", kind, "parts", f))

    if a.no_regen:
        return 0
    run(["Tools/vehicles/plugs.py"])
    run(["Tools/vehicles/blender/engine_parts.py", kind], py=a.bpy)
    run(["Tools/vehicles/engine_parts.py"])
    run(["Tools/vehicles/baked_parts.py"])
    run(["Tools/vehicles/rebuild/check_rebuild.py", "--lock", kind])
    print("%s: %s engine, %d cylinders, fuel parts from %s" % (kind, fuel, a.cylinders, like))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

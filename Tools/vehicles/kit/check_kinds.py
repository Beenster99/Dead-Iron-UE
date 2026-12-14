#!/usr/bin/env python3
"""The new-vehicle kit's check (new vehicles plan N0, Docs/NewVehicles.md).

Every kind in Data/Vehicles/index.json must be in Data/Vehicles/kinds.json with a known class, and listed in
every place Tools/vehicles/kit/places.json says its class needs, unless kinds.json gives a reason under the
kind's `skip`. A find-only vehicle is never on the order sheet: no job type sends it and it is never a
start vehicle. Prints each gap and fails if there is one.

    python3 Tools/vehicles/kit/check_kinds.py [--root DIR] [--table]
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kitlib  # noqa: E402


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=kitlib.REPO)
    ap.add_argument("--table", action="store_true", help="print every kind against every place")
    a = ap.parse_args(argv)
    root = os.path.abspath(a.root)
    reg = kitlib.places(root)
    known = kitlib.kinds(root)
    idx = kitlib.index(root)["kinds"]
    problems = []
    classes = reg["classes"]
    ids = {p["id"] for p in reg["places"]}
    for kind in sorted(set(idx) | set(known["kinds"])):
        info = known["kinds"].get(kind)
        if info is None:
            problems.append("%s: not in Data/Vehicles/kinds.json (give it a class)" % kind)
            continue
        cls = info.get("class")
        if cls not in classes:
            problems.append("%s: class '%s' is not one of %s" % (kind, cls, ", ".join(classes)))
            continue
        if info.get("rarity") not in (None, "common", "uncommon", "rare"):
            problems.append("%s: rarity '%s' is not common, uncommon or rare" % (kind, info.get("rarity")))
        skip = info.get("skip", {})
        for s, why in skip.items():
            if s not in ids:
                problems.append("%s: skips '%s', which is no place in places.json" % (kind, s))
            elif not str(why).strip():
                problems.append("%s: skips '%s' without saying why" % (kind, s))
        row = []
        for p in reg["places"]:
            there = kitlib.has(root, p, kind)
            row.append("x" if there else ("s" if p["id"] in skip else "."))
            if cls in p["need"] and not there and p["id"] not in skip:
                problems.append("%s (%s): not in %s (%s: %s; written by %s)" % (kind, cls, p["id"], p["file"].replace("{kind}", kind), p["what"], p["writer"].replace("{kind}", kind)))
            if there and p["id"] in skip:
                problems.append("%s: skips %s but is in it (drop the skip)" % (kind, p["id"]))
        if a.table:
            print("%-11s %-8s %s" % (kind, cls, "".join(row)))
        if info.get("findOnly"):
            # (Never on the order sheet, never a job's truck, never the start: found only. The order sheet
            # leaves it out by itself, Sim/Shed/Orders.cpp ReadOffers.)
            for p in reg["places"]:
                if p["id"] == "director" and kitlib.has(root, p, kind):
                    problems.append("%s: find-only, but a job type in Data/Director/director.json sends it" % kind)
            if kind == "scout":
                problems.append("scout: the start vehicle can't be find-only")
            if not info.get("rarity"):
                problems.append("%s: find-only, so give it a rarity (common, uncommon, rare)" % kind)
    if a.table:
        print("places: " + " ".join("%d=%s" % (i + 1, p["id"]) for i, p in enumerate(reg["places"])))
    for p in problems:
        print("  " + p)
    n = len(idx)
    print("vehicle kit: %d kinds against %d places, %d problem(s)" % (n, len(reg["places"]), len(problems)))
    print("KIT CHECK: " + ("PASS" if not problems else "FAILED"))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

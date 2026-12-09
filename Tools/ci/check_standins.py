#!/usr/bin/env python3
"""Engine basic shapes in the game's code are listed and owned (Data/Quality/standins.json).

Fails when a source file draws /Engine/BasicShapes/{Cube,Cylinder,Sphere,Plane,Cone} and isn't in the
register (a new stand-in nobody owns), or when a listed file no longer draws one (the entry is stale:
take it out, so the register shows only debt that is real). Tests (*Test*.cpp) are left out.
Prints the stand-ins and effects still owed, by owner.
"""
import json
import pathlib
import re
import sys
from collections import defaultdict

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "Source" / "DeadIron"
SHAPE = re.compile(r"/Engine/BasicShapes/(Cube|Cylinder|Sphere|Plane|Cone)\.")

register = json.loads((ROOT / "Data" / "Quality" / "standins.json").read_text())["files"]
using = {}
for path in sorted(SRC.rglob("*.cpp")):
    if "Test" in path.name:
        continue
    text = path.read_text(errors="ignore")
    if SHAPE.search(text):
        using[path.relative_to(SRC).as_posix()] = True

problems = []
for rel in using:
    if rel not in register:
        problems.append(f"{rel} draws an engine basic shape and isn't in Data/Quality/standins.json: "
                        "model it, or list it with its kind, owner and why")
for rel, e in register.items():
    if rel not in using:
        problems.append(f"{rel} is listed in Data/Quality/standins.json but draws no basic shape now: take it out")
    if e.get("kind") not in ("stand-in", "effect", "fallback", "hidden", "canvas"):
        problems.append(f"{rel}: unknown kind {e.get('kind')!r}")
    if e.get("kind") in ("stand-in", "effect") and not e.get("owner"):
        problems.append(f"{rel}: a {e['kind']} needs an owner")

owed = defaultdict(list)
for rel, e in register.items():
    if e.get("kind") in ("stand-in", "effect"):
        owed[e["owner"]].append(rel)
print(f"{len(using)} files draw engine basic shapes; stand-ins and effects still owed:")
for owner in sorted(owed):
    print(f"  {owner}: {len(owed[owner])} ({', '.join(owed[owner])})")
if problems:
    print("Stand-ins check FAILED:")
    print("\n".join("  " + p for p in problems))
    sys.exit(1)
print("Stand-ins check passed")

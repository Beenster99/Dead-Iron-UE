#!/usr/bin/env python3
"""Nothing the game spawns, sells or delivers is an engine box (the person, 2026-11-30: "a grey box has
been delivered which should obviously have looked like the item"). Plain Python, no Unreal; CI runs it on
every pull request (.github/workflows/tools.yml). The packaged game's own check (-DIPropCheck,
Source/DeadIron/Props/DIPropCheck) then makes one of everything the shop sells and judges what it sees.

It fails when:
  * a kind of kit (Data/Kit/items.json) has no model of its own: Data/Tools/<id>/<id>_LOD0.glb listed in
    Data/Tools/tools.json (made by Tools/tools/blender_hand_tools.py), unless its actor draws itself
    (SELF_DRAWN below, each with what it draws from)
  * a consumable for sale (Data/Shop/shop.json) comes as no kit and isn't for the shelf
  * a class of the shelf's supplies has no stock prop on the supplies shelves, or a stock prop isn't a
    known model
  * a vehicle upgrade (Data/VehicleUpgrades/upgrades.json) has no model on any truck
  * Data/Shed/placeholder_allow.json excuses a class that the shop delivers or the player carries
  * a truck part's .glb has a material (surface tag) that Tools/ue_build_vehicle_materials.py gives no
    material: that slot draws Unreal's checker in the game (0.20.1: the Gunner GS's paint_yellow)

    python3 Tools/ci/check_models.py
"""
import ast
import json
import os
import struct
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))

# Kinds whose actor class draws them from something other than a Data/Tools model, and what that is
# (a path that must exist, or a source file that holds the shape).
SELF_DRAWN = {
    "jerry": ("DIFluidCan", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    "petrol": ("DIFluidCan", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    "water": ("DIFluidCan", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    "engineOil": ("DIFluidCan", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    "gearOil": ("DIFluidCan", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    "brakeFluid": ("DIFluidCan", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    # (The drain tub and waste drum are fluid cans of their own shapes: Fluids DrainTub, WasteDrum.)
    "drainTub": ("DIDrainTub", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    "wasteDrum": ("DIDrainTub", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    "fuelCap": ("DIFillerCap", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    "radCap": ("DIFillerCap", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    "oilCap": ("DIFillerCap", "Source/DeadIron/Sim/Kit/Fluids.cpp"),
    "hoistRemote": ("DIHoistRemote", "Data/Shed/Models/hoist_remote.glb"),
}
# Classes the placeholder check may never excuse: what the shop delivers and what the player carries.
NEVER_EXCUSED = {"DIKitItem", "DIFluidCan", "DIDrainTub", "DIFillerCap", "DIRecoveryPiece", "DIHoistRemote", "DILoosePart", "DIEngineCrane"}


def load(rel):
    with open(os.path.join(ROOT, rel)) as f:
        return json.load(f)


def material_tags():
    """The tags ue_build_vehicle_materials.py dresses (its kind_of, read without Unreal)."""
    tree = ast.parse(open(os.path.join(ROOT, "Tools", "ue_build_vehicle_materials.py")).read())
    found = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name):
            if node.targets[0].id in ("TAG_KIND", "PAINT_TAGS"):
                found[node.targets[0].id] = ast.literal_eval(node.value)
    return set(found["TAG_KIND"]) | set(found["PAINT_TAGS"])


def glb_materials(path):
    with open(path, "rb") as f:
        head = f.read(20)
        if len(head) < 20 or head[:4] != b"glTF":
            return []
        n = struct.unpack("<I", head[12:16])[0]
        doc = json.loads(f.read(n))
    return [m.get("name", "") for m in doc.get("materials", [])]


def check_vehicle_tags(bad):
    known = material_tags()
    vdir = os.path.join(ROOT, "Data", "Vehicles")
    seen = {}
    for kind in sorted(os.listdir(vdir)):
        man = os.path.join(vdir, kind, "vehicle.json")
        if not os.path.exists(man):
            continue
        m = json.load(open(man))
        files = [p["file"] for p in m.get("parts", [])] + [l["file"] for l in m.get("levers", [])]
        for rel in files:
            glb = os.path.join(vdir, kind, rel)
            if not os.path.exists(glb):
                continue
            for tag in glb_materials(glb):
                if tag and not tag.startswith("lamp_") and tag not in known:
                    seen.setdefault(tag, []).append("%s/%s" % (kind, os.path.basename(rel)))
    for tag, where in sorted(seen.items()):
        bad.append("vehicle material %s (%s%s): Tools/ue_build_vehicle_materials.py gives it no material, so it draws the checker"
                   % (tag, ", ".join(where[:3]), " and %d more" % (len(where) - 3) if len(where) > 3 else ""))


def main():
    bad = []
    check_vehicle_tags(bad)
    tools = load("Data/Tools/tools.json")["tools"]
    kit = load("Data/Kit/items.json")["items"]
    modelled = drawn = 0
    for item in kit:
        kid = item["id"]
        actor = (item.get("actor") or "").rsplit(".", 1)[-1]
        if kid in SELF_DRAWN:
            cls, src = SELF_DRAWN[kid]
            if actor != cls:
                bad.append("kit %s: said to be drawn by %s, but its actor is %s" % (kid, cls, actor or "the plain kit item (an engine box)"))
            elif not os.path.exists(os.path.join(ROOT, src)):
                bad.append("kit %s: %s draws it from %s, which isn't there" % (kid, cls, src))
            drawn += 1
            continue
        rec = tools.get(kid)
        glb = os.path.join(ROOT, "Data", "Tools", kid, "%s_LOD0.glb" % kid)
        if not rec or not os.path.exists(glb):
            bad.append("kit %s (%s): no model (Data/Tools/%s/%s_LOD0.glb from Tools/tools/blender_hand_tools.py); it would be an engine box"
                       % (kid, item.get("name", kid), kid, kid))
            continue
        modelled += 1

    kit_ids = {i["id"] for i in kit}
    shop = load("Data/Shop/shop.json")
    shelf = set()
    for c in shop["consumables"]:
        if c.get("later"):
            continue
        if c.get("shelf"):
            shelf.add(c["id"])
        elif not c.get("kit"):
            bad.append("shop %s: for sale, but comes as nothing (no kit, not for the shelf)" % c["id"])
        elif c["kit"] not in kit_ids:
            bad.append("shop %s: comes as kit %s, which isn't in Data/Kit/items.json" % (c["id"], c["kit"]))

    layout = json.dumps(load("Data/Shed/layout.json"))
    classes = {s.rstrip("0123456789") if s.startswith("paint") else ("coat" if s.startswith("coat_") else s) for s in shelf}
    for cls in sorted(classes):
        if "DIShopStock_%s" % cls not in layout:
            bad.append("shelf %s: nothing stands on the supplies shelves for it (a prop tagged DIShopStock_%s)" % (cls, cls))
    if "DIShopStock_grit" in layout:
        bad.append("shelf: a grit stock prop is back; grit is endless and never stocked (the person, 2026-11-30)")
    if any(c["id"] == "grit" for c in shop["consumables"]):
        bad.append("shop: blast grit is sold again; grit is endless (the person, 2026-11-30)")

    upgrades = load("Data/VehicleUpgrades/upgrades.json")["upgrades"]
    vdir = os.path.join(ROOT, "Data", "Vehicles")
    kinds = [k for k in os.listdir(vdir) if os.path.isdir(os.path.join(vdir, k, "parts"))]
    for u in upgrades:
        if not any(os.path.exists(os.path.join(vdir, k, "parts", "upg_%s.glb" % u["id"])) for k in kinds):
            bad.append("vehicle upgrade %s: no model on any truck (Tools/vehicle_upgrades)" % u["id"])

    for a in load("Data/Shed/placeholder_allow.json")["allowed"]:
        if a["class"] in NEVER_EXCUSED:
            bad.append("placeholder_allow.json excuses %s, which the shop delivers or the player carries: it must have its real model" % a["class"])

    for b in bad:
        print("  " + b)
    print("models: %d kit kinds modelled, %d drawn by their own actors, %d sold consumables, %d shelf classes stocked, %d vehicle upgrades"
          % (modelled, drawn, sum(1 for c in shop["consumables"] if not c.get("later")), len(classes), len(upgrades)))
    if bad:
        print("check_models: FAILED (%d)" % len(bad))
        sys.exit(1)
    print("check_models: PASS")


if __name__ == "__main__":
    main()

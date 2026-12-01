#!/usr/bin/env python3
"""The shed's layout: turns Data/Shed/layout.json (where each prop goes, by hand) into
Data/Shed/placed.json (each prop's exact actor transform, which Tools/shed/ue_shed.py spawns), and
checks it. Plain Python + numpy; CI runs the check on every pull request (.github/workflows/shed.yml).

    python3 Tools/shed/make_layout.py            check, and write placed.json
    python3 Tools/shed/make_layout.py --check    check, and that placed.json is up to date (CI)
    python3 Tools/shed/make_layout.py --measure  re-measure every prop's model into measured.json
                                                 (needs the Poly Haven ones: Tools/shed/fetch_shed.py)

Every prop is measured once into Data/Shed/measured.json (its bounds and the heights of its flat tops,
from the model itself), so the check needs no downloads. The check fails when:
  * a prop isn't known (not a torque-shed-ue prop, one of ours in Data/Shed/Models, Data/Upgrades/Models or
    Data/Shop/Models, or in polyhaven.json)
  * anything stands in a clear box (the truck bay, the player starts, the way out: the spawn thread's)
  * anything inside the shed pokes through its walls or roof
  * two props overlap by more than 1 cm, unless one stands on the other or they're marked as meant to
    (the frame, things hanging from it, the pegboard's tools on the bench)
  * something stood on a bench or shelf isn't over it, or the height it says isn't one of the
    supporter's real flat tops (within 5 mm)
  * a prop is laid exactly in the floor's or another's plane (z-fighting): every floor prop stands
    2 mm proud, everything on a top 1 mm proud

An item may carry "tags" (actor tags the game finds it by, e.g. DINoticeboard), and a "marker" item is a
spot rather than a prop (an actor tagged with its name, e.g. DIShedSupplies: see resolve()). Group
"inside" (the default) is checked against the shed's inside; "yard" stands outside it; "structure" (the
shed's own walls and frame) is neither.

A shed with "items_from" is another shed again (the estate's is the yard's): it takes that one's items,
lights, inside, clear boxes and floor, in the same frame, at its own anchor. "shell" lists blocks
(engine cubes: "centre", "size" in cm, a "skin" from skins.json) that ue_shed.py builds as the shed's
walls, roof and floor where no level builder made them. A shed with "like" is another map's copy of a
shed entry whole (the baked maps' is the estate's: Docs/MapBaker.md "The shed"): that entry's anchor,
shell, items_from, upgrades and rooms, with its own "map" and anything else it says. "rig_tag" is an actor
tag ue_shed.py gives everything it places in that shed (DIYardRig: carried to a baked map's own yard).

"bays" are the yellow bay lines painted on the floor and "pit" the inspection pit (Tools/shed/bays.py, which
checks them: paint never runs under anything standing on the floor or across the pit, the pit lies in the
truck bay between every truck's wheels with nothing standing on it, its steps are steps, its pieces and the
cut floor slab never overlap, and the estate's ground cut away under it stays under the slab). placed.json
carries them worked out: "paint" (each decal) and "pit" (its blocks, lamps, spots and hole), with the slab
already cut in "shell".

Frames: Unreal centimetres, x east, y north, z up. A prop's own frame is torque-shed-ue's (metres, y up,
its right +x, its front +z); yaw 0 faces its front to +y, -90 to +x, 90 to -x, 180 to -y.
"""
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bays  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DATA = os.path.join(ROOT, "Data", "Shed")
TS_DIR = os.path.join(ROOT, "Data", "Env", "TorqueShed", "Props", "Blender")
OWN_DIR = os.path.join(DATA, "Models")
UPGRADES_DIR = os.path.join(ROOT, "Data", "Upgrades", "Models")   # the shed upgrades' own models (Tools/upgrades)
SHOP_DIR = os.path.join(ROOT, "Data", "Shop", "Models")           # the Shed Shop's own models (Tools/shop)
DIAG_DIR = os.path.join(ROOT, "Data", "Diagnosis", "Models")      # the fault-finding board's (Tools/diagnosis/blender_board.py)
WASHER_DIR = os.path.join(ROOT, "Data", "Washer", "Models")       # the wash bay's pressure washer (Tools/washer/blender_pressure_washer.py)
PH_DIR = os.path.join(ROOT, "build", "shed")

FLOOR_LIFT = 0.2      # cm a floor prop stands proud of the floor
TOP_LIFT = 0.1        # cm a prop stands proud of the top it's on
OVERLAP_CM = 1.0


def props_index():
    ph = json.load(open(os.path.join(DATA, "polyhaven.json")))["models"]
    out = {}
    for f in sorted(os.listdir(TS_DIR)):
        if f.endswith(".glb"):
            out[f[:-4]] = {"set": "torqueshed", "file": "Data/Env/TorqueShed/Props/Blender/" + f}
    for f in sorted(os.listdir(OWN_DIR)):
        if f.endswith(".glb"):
            out[f[:-4]] = {"set": "shed", "file": "Data/Shed/Models/" + f}
    if os.path.isdir(UPGRADES_DIR):
        for f in sorted(os.listdir(UPGRADES_DIR)):
            if f.endswith(".glb"):
                out[f[:-4]] = {"set": "upgrades", "file": "Data/Upgrades/Models/" + f}
    if os.path.isdir(SHOP_DIR):
        for f in sorted(os.listdir(SHOP_DIR)):
            if f.endswith(".glb"):
                out[f[:-4]] = {"set": "shop", "file": "Data/Shop/Models/" + f}
    if os.path.isdir(DIAG_DIR):
        for f in sorted(os.listdir(DIAG_DIR)):
            if f.endswith(".glb"):
                out[f[:-4]] = {"set": "diagnosis", "file": "Data/Diagnosis/Models/" + f}
    if os.path.isdir(WASHER_DIR):
        for f in sorted(os.listdir(WASHER_DIR)):
            if f.endswith(".glb"):
                out[f[:-4]] = {"set": "washer", "file": "Data/Washer/Models/" + f}
    for pid, res in ph.items():
        out[pid] = {"set": "polyhaven", "file": "build/shed/%s/%s.gltf" % (pid, pid), "res": res}
    return out


def measure(index, only=None):
    sys.path.insert(0, HERE)
    import gltf_mesh as G
    path = os.path.join(DATA, "measured.json")
    old = json.load(open(path))["props"] if os.path.exists(path) else {}
    for pid in sorted(only or index):
        f = os.path.join(ROOT, index[pid]["file"])
        if not os.path.exists(f):
            print("measure: %s isn't here (%s)" % (pid, index[pid]["file"]))
            continue
        t, _ = G.triangles(f)
        lo, hi = G.bounds(t)
        old[pid] = {"min": [round(float(v), 4) for v in lo], "max": [round(float(v), 4) for v in hi],
                    "tops": [[round(float(h), 3), round(float(a), 3)] for h, a in G.tops(t, 0.004)[:24]],
                    "tris": int(len(t))}
    json.dump({"about": "Each shed prop's bounds (its own frame: metres, y up, front +z), the heights of its flat tops with their areas (m^2), and triangles. Written by Tools/shed/make_layout.py --measure.",
               "props": old}, open(path, "w"), indent=1, sort_keys=True)
    print("measured %d props into Data/Shed/measured.json" % len(old))


def rot(x, z, yaw):
    """A prop-frame (x right, z front) offset in metres to Unreal (x, y) cm at this yaw."""
    a = math.radians(yaw)
    return (100.0 * (x * math.cos(a) - z * math.sin(a)), 100.0 * (x * math.sin(a) + z * math.cos(a)))


def footprint(m, yaw, loc):
    xs, ys = [], []
    for x in (m["min"][0], m["max"][0]):
        for z in (m["min"][2], m["max"][2]):
            dx, dy = rot(x, z, yaw)
            xs.append(loc[0] + dx)
            ys.append(loc[1] + dy)
    return [min(xs), min(ys), loc[2] + 100.0 * m["min"][1], max(xs), max(ys), loc[2] + 100.0 * m["max"][1]]


def to_world(frame, x, y):
    """A shed-local point (cm) to the level's frame; the yard's frame is the level's own."""
    ox, oy, _ = frame.get("origin", [0, 0, 0])
    a = math.radians(frame.get("yaw", 0.0))
    return ox + x * math.cos(a) - y * math.sin(a), oy + x * math.sin(a) + y * math.cos(a)


def resolve(shed, index, meas, errors):
    actors, by_label = [], {}
    floor = shed["floor"]
    for n, it in enumerate(shed["items"]):
        if "marker" in it:
            # A spot, not a prop: an actor tagged with the marker's name (Unreal's TargetPoint) where the
            # game lays something at run time, e.g. DIShedSupplies, where the fix area lays the bench's
            # things. "size" is its footprint [across, along] in cm (along is its own +y at yaw 0), kept
            # clear of everything else like a floor prop's, "height" how high (cm) what's laid there stands.
            label = it.get("label") or it["marker"]
            yaw = float(it.get("yaw", 0.0))
            # "zo" lays it up off the floor at that height (cm), e.g. the hoist's runway ends under the beam.
            w, d = it.get("size", [2, 2])
            m = {"min": [-w / 200.0, 0.0, -d / 200.0], "max": [w / 200.0, it.get("height", 50) / 100.0, d / 200.0]}
            loc = [float(it["at"][0]), float(it["at"][1]), float(it["zo"]) if "zo" in it else floor + FLOOR_LIFT]
            a = {"label": label, "prop": "", "marker": it["marker"], "set": "marker", "loc": [round(v, 2) for v in loc], "yaw": yaw,
                 "collide": "none", "cull": 0, "box": [round(v, 2) for v in footprint(m, yaw, loc)], "on": "",
                 "overlap_ok": bool(it.get("overlap_ok")), "group": it.get("group", "inside"), "clear_ok": bool(it.get("clear_ok")), "tags": [it["marker"]]}
            actors.append(a)
            by_label[label] = a
            continue
        label = it.get("label") or "%s_%d" % (it["prop"], n)
        pid = it["prop"]
        if pid not in index:
            errors.append("%s: no prop %s" % (label, pid))
            continue
        if pid not in meas:
            errors.append("%s: %s not measured (make_layout.py --measure)" % (label, pid))
            continue
        m = meas[pid]
        yaw = float(it.get("yaw", 0.0))
        if "same_as" in it:
            ref = by_label.get(it["same_as"])
            if not ref:
                errors.append("%s: same_as %s isn't placed before it" % (label, it["same_as"]))
                continue
            loc, yaw = list(ref["loc"]), ref["yaw"]
        else:
            cx = (m["min"][0] + m["max"][0]) / 2.0
            cz = (m["min"][2] + m["max"][2]) / 2.0
            dx, dy = (0.0, 0.0) if it.get("origin") else rot(cx, cz, yaw)
            x, y = it["at"][0] - dx, it["at"][1] - dy
            support = None
            if "z" in it:
                z = it["z"] - 100.0 * m["min"][1]
            elif "zc" in it:
                z = it["zc"] - 100.0 * (m["min"][1] + m["max"][1]) / 2.0
            elif "zo" in it:
                z = it["zo"]
            elif "on" in it:
                sup_label, h = it["on"].split("@")
                support = by_label.get(sup_label)
                if not support:
                    errors.append("%s: stands on %s, which isn't placed before it" % (label, sup_label))
                    continue
                h = float(h)
                tops = meas[support["prop"]]["tops"]
                if not any(abs(t[0] - h) <= 0.005 for t in tops):
                    errors.append("%s: %s has no flat top at %.3f m (it has %s)" % (label, support["prop"], h, [t[0] for t in tops[:8]]))
                z = support["loc"][2] + 100.0 * h + TOP_LIFT - 100.0 * m["min"][1]
            else:
                z = floor + FLOOR_LIFT - 100.0 * m["min"][1]
            loc = [x, y, z]
        box = footprint(m, yaw, loc)
        # What holds it up: the floor or a top (the game checks these stand on something, -DIPropCheck),
        # or a wall, a hook or the frame (left alone).
        if "same_as" in it or it.get("group") == "structure" or any(k in it for k in ("zc", "zo")):
            stands = ""
        elif "on" in it:
            stands = "top"
        elif "z" in it:
            stands = "floor" if abs(it["z"] - floor) < 2.0 else ""
        else:
            stands = "floor"
        if "on" in it and "same_as" not in it:
            sb = support["box"]
            if box[0] < sb[0] - 1 or box[1] < sb[1] - 1 or box[3] > sb[3] + 1 or box[4] > sb[4] + 1:
                errors.append("%s: hangs off %s" % (label, support["label"]))
        size = [m["max"][k] - m["min"][k] for k in range(3)]
        big = max(size)
        collide = it.get("collide") or ("none" if big < 0.35 else "box")
        a = {"label": label, "prop": pid, "set": index[pid]["set"], "loc": [round(v, 2) for v in loc], "yaw": yaw,
             "collide": collide, "cull": it.get("cull", 3000 if big < 0.5 else 8000 if big < 1.5 else 0),
             "box": [round(v, 2) for v in box], "on": it.get("on", "").split("@")[0] if "on" in it else "",
             "overlap_ok": bool(it.get("overlap_ok") or "same_as" in it), "group": it.get("group", "inside"), "clear_ok": bool(it.get("clear_ok")),
             "tags": list(it.get("tags", [])) + (["DIStands"] if stands else [])}
        if "same_as" in it:
            a["on"] = it["same_as"]
        actors.append(a)
        by_label[label] = a
    if len(by_label) != len(actors):
        errors.append("two props share a label")
    return actors


def check_flush(name, shed, actors, errors):
    """An item with "flush" lies in the ground, not on it (the yard's hardstanding, the person 2026-12-01:
    "cover the whole frontage of the shed and be flush with the ground - not raised"): its top within 1 cm
    over the shed's ground ("ground", cm), and it spans "spans" [x0, x1] edge to edge and reaches back to
    "front_edge" (the floor slab's front, y), so nothing in front of the shed is left off it and no step or
    lip is there for a wheel or a boot to catch."""
    for it in shed["items"]:
        f = it.get("flush")
        if not f:
            continue
        a = next((a for a in actors if a["label"] == it["label"]), None)
        if not a:
            errors.append("%s/%s: not placed" % (name, it["label"]))
            continue
        x0, y0, z0, x1, y1, z1 = a["box"]
        up = z1 - f["ground"]
        if not (0.0 < up <= 1.0):
            errors.append("%s/%s: its top is %.2f cm over the ground, not flush (0..1 cm)" % (name, it["label"], up))
        if x0 > f["spans"][0] + 0.5 or x1 < f["spans"][1] - 0.5:
            errors.append("%s/%s: x %.0f..%.0f doesn't span the frontage %s" % (name, it["label"], x0, x1, f["spans"]))
        if y1 < f["front_edge"] - 0.5:
            errors.append("%s/%s: its back edge at y %.0f falls short of the floor slab's front (y %s)" % (name, it["label"], y1, f["front_edge"]))


# The yard barn's steel columns (Tools/shed/make_shed_models.py shed_frame_yard: its frame's own metres, x
# across, z front; 15 cm wide I-beams): the back row 1 cm off the back wall, the front row along the open
# front. Nothing may stand in one (the person, 2026-12-01: the fault-finding board "placed behind a steel
# column"), though the frame's own props pass through each other.
FRAME_COLUMNS = {"shed_frame_yard": [(x, z0, z1) for x in (-11.615, -3.0, 4.5, 11.615) for z0, z1 in ((5.45, 5.69),)]
                 + [(x, z0, z1) for x in (-11.615, -3.0, 11.615) for z0, z1 in ((-5.98, -5.73),)]}
COLUMN_HALF_M = 0.075


def check_columns(name, actors, errors):
    """No prop in a frame's column (a box in the frame's own frame, turned by its yaw)."""
    for f in actors:
        cols = FRAME_COLUMNS.get(f["prop"] or "")
        if not cols:
            continue
        fx, fy, fz = f["loc"]
        c, s = math.cos(math.radians(f["yaw"])), math.sin(math.radians(f["yaw"]))
        for x, z0, z1 in cols:
            pts = [(px * 100.0, pz * 100.0) for px in (x - COLUMN_HALF_M, x + COLUMN_HALF_M) for pz in (z0, z1)]
            # (yaw 0: the frame's x is the level's x, its front z the level's y; yaw turns that about z.)
            w = [(fx + px * c - pz * s, fy + px * s + pz * c) for px, pz in pts]
            cx0, cx1 = min(p[0] for p in w), max(p[0] for p in w)
            cy0, cy1 = min(p[1] for p in w), max(p[1] for p in w)
            for a in actors:
                if a is f or a["group"] != "inside" or not a["prop"] or a["prop"] in FRAME_COLUMNS:
                    continue
                b = a["box"]
                if a["overlap_ok"] and a.get("collide") == "none":
                    continue
                if b[0] < cx1 - OVERLAP_CM and b[3] > cx0 + OVERLAP_CM and b[1] < cy1 - OVERLAP_CM and b[4] > cy0 + OVERLAP_CM:
                    errors.append("%s/%s: stands in the steel column at x %.0f, y %.0f" % (name, a["label"], (cx0 + cx1) / 2, (cy0 + cy1) / 2))


def check(name, shed, actors, errors):
    ins = shed["inside"]   # [x0, y0, x1, y1, z_top]
    for a in actors:
        b = a["box"]
        for c in ([] if a["clear_ok"] else shed.get("clear", [])):
            x0, y0, x1, y1 = c["box"]
            if b[0] < x1 and b[3] > x0 and b[1] < y1 and b[4] > y0 and b[2] < c.get("top", 1e9):
                errors.append("%s/%s: stands in the %s" % (name, a["label"], c["name"]))
        if a["group"] == "inside" and (b[0] < ins[0] - 0.01 or b[1] < ins[1] - 0.01 or b[3] > ins[2] + 0.01 or b[4] > ins[3] + 0.01 or b[5] > ins[4] + 0.01):
            errors.append("%s/%s: pokes through the shed (%s outside %s)" % (name, a["label"], [round(v) for v in b], ins))
        if b[2] < shed["floor"] - 0.01 and a["group"] == "inside":
            errors.append("%s/%s: below the floor" % (name, a["label"]))
    for i, a in enumerate(actors):
        for b in actors[i + 1:]:
            if a["overlap_ok"] or b["overlap_ok"] or a["on"] == b["label"] or b["on"] == a["label"]:
                continue
            A, B = a["box"], b["box"]
            ov = [min(A[3], B[3]) - max(A[0], B[0]), min(A[4], B[4]) - max(A[1], B[1]), min(A[5], B[5]) - max(A[2], B[2])]
            if min(ov) > OVERLAP_CM:
                errors.append("%s: %s and %s overlap by %s cm" % (name, a["label"], b["label"], [round(v) for v in ov]))


def with_upgrades(name, shed, items_from=None):
    """The shed upgrades (Data/Upgrades/layout_upgrades.json, Docs/Upgrades.md): each upgrade's props, which
    stand hidden until the team buys it. "tag" names items already in the layout that belong to an
    upgrade (they get the actor tag DIUpgrade_<id>); "items" are its new props and spots, tagged by their
    own "upgrade". A shed with no entry of its own (the estate's) takes the one it has its items from."""
    path = os.path.join(ROOT, "Data", "Upgrades", "layout_upgrades.json")
    sheds = json.load(open(path))["sheds"] if os.path.exists(path) else {}
    add = sheds.get(name) or (sheds.get(items_from) if items_from else None)
    if not add:
        return shed
    shed = dict(shed)
    tag = add.get("tag", {})
    items = []
    for it in shed.get("items", []):
        if it.get("label") in tag:
            it = dict(it, tags=list(it.get("tags", [])) + ["DIUpgrade_" + tag[it["label"]]])
        items.append(it)
    for it in add.get("items", []):
        it = dict(it)
        up = it.pop("upgrade", None)
        instead = it.pop("instead_of", None)   # stands in the upgrade's place until it's bought (DIUpgradeNot_)
        if instead:
            it["tags"] = list(it.get("tags", [])) + ["DIUpgradeNot_" + instead]
        elif "marker" not in it:
            it["tags"] = list(it.get("tags", [])) + ["DIUpgrade_" + up]
        items.append(it)
    shed["items"] = items
    return shed


def with_rooms(name, shed, like=None):
    """The blast and paint rooms behind the barn's back wall (Tools/rooms/make_rooms.py writes
    Data/Rooms/layout_rooms.json, Docs/Rooms.md): their items, lights and clear ways added to this shed,
    their walls, floor and roof added to its shell, the shell's back wall swapped for the pieces round
    their doors, the level builder's own back wall taken out."""
    path = os.path.join(ROOT, "Data", "Rooms", "layout_rooms.json")
    rooms = json.load(open(path))["sheds"] if os.path.exists(path) else {}
    add = rooms.get(name) or (rooms.get(like) if like else None)
    if not add:
        return shed
    shed = dict(shed)
    for k in ("items", "lights", "clear", "remove"):
        if k in add:
            shed[k] = list(shed.get(k, [])) + add[k]
    shell = []
    for b in shed.get("shell", []):
        shell.extend(add.get("replace_shell", {}).get(b["label"], [b]))
    shed["shell"] = shell + add.get("shell", [])
    if "skins_drop" in add and "skins" in shed:
        shed["skins"] = {k: v for k, v in shed["skins"].items() if k not in add["skins_drop"]}
    return shed


def main():
    index = props_index()
    if "--measure" in sys.argv:
        measure(index, [a for a in sys.argv[2:] if not a.startswith("--")] or None)
    layout = json.load(open(os.path.join(DATA, "layout.json")))
    meas = json.load(open(os.path.join(DATA, "measured.json")))["props"]
    skins = json.load(open(os.path.join(DATA, "skins.json")))["skins"]
    errors = []
    out = {"about": "Written by Tools/shed/make_layout.py from layout.json: don't edit. Each actor's 'loc' is where its prop's own origin goes (Unreal cm, the level's frame for the yard, the anchor's frame on the estate) at 'yaw'; Tools/shed/ue_shed.py spawns them.",
           "props": {}, "sheds": {}}
    used = set()
    for name, shed in layout["sheds"].items():
        like = shed.get("like")
        if like:
            # Another map's copy of a shed entry whole (the baked maps' is the estate's).
            shed = dict({k: v for k, v in layout["sheds"][like].items() if k not in ("about", "map")}, **shed)
        if "items_from" in shed:
            # The same shed again on another map (the estate's is the yard's): its fit-out, lights, inside,
            # clear boxes and floor, in the same frame, at this shed's anchor.
            base = layout["sheds"][shed["items_from"]]
            shed = dict({k: base[k] for k in ("floor", "inside", "clear", "lights", "items", "bays", "delivery") if k in base}, **shed)
        shed = with_rooms(name, shed, like)
        shed = with_upgrades(name, shed, shed.get("items_from"))   # (after the rooms: their fittings are upgrades too)
        for b in shed.get("shell", []):
            if b.get("skin") and b["skin"] not in skins:
                errors.append("%s/%s: no skin %s in skins.json" % (name, b["label"], b["skin"]))
        actors = resolve(shed, index, meas, errors)
        check(name, shed, actors, errors)
        check_flush(name, shed, actors, errors)
        check_columns(name, actors, errors)
        # The painted bays and the inspection pit (Tools/shed/bays.py): checked against what stands on the
        # floor; the pit's floor block is built as pieces round it.
        bays.check(name, shed, actors, shed.get("shell", []), errors)
        built = bays.pit(shed)
        if built:
            shed = dict(shed, shell=bays.cut_shell(shed.get("shell", []), built))
            for b in built["blocks"]:
                if b["skin"] not in skins:
                    errors.append("%s/%s: no skin %s in skins.json" % (name, b["label"], b["skin"]))
        decals = bays.paint(shed)
        for a in actors:
            if a["prop"]:
                used.add(a["prop"])
            del a["box"]
            del a["clear_ok"]
        s = {k: v for k, v in shed.items() if k not in ("items", "about", "bays", "pit", "delivery")}
        s["actors"] = actors
        if decals:
            s["paint"] = decals
        if built:
            s["pit"] = built
        out["sheds"][name] = s
    bays.check_estate_ground(out["sheds"], errors)
    for pid in sorted(used):
        out["props"][pid] = dict(index[pid], tris=meas[pid]["tris"])
    text = json.dumps(out, indent=1, sort_keys=True) + "\n"
    path = os.path.join(DATA, "placed.json")
    if "--check" in sys.argv:
        if not os.path.exists(path) or open(path).read() != text:
            errors.append("Data/Shed/placed.json is out of date: run python3 Tools/shed/make_layout.py and commit it")
    elif not errors:
        open(path, "w").write(text)
    for e in errors:
        print("  " + e)
    n = sum(len(s["actors"]) for s in out["sheds"].values())
    print("shed layout: %d props placed in %d sheds, %d kinds; %s" % (n, len(out["sheds"]), len(used), "FAILED" if errors else "PASS"))
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()

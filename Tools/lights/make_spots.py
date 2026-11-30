"""Where the work lights start (Docs/Lights.md): checks Data/Lights/spots.json against each shed's props
and clear boxes (Data/Shed/layout.json, resolved the way Tools/shed/make_layout.py does) and writes
Data/Lights/placed.json, each level's lights in that level's frame (and its shed's walls, for the sockets), which the game reads
(UDIWorkLightSubsystem).

    python3 Tools/lights/make_spots.py           # check and write
    python3 Tools/lights/make_spots.py --check   # check, and fail if placed.json is out of date (CI)

A light's footprint is its body's bounds from Data/Lights/models.json (the Blender script's), turned to
its yaw. It fails when a light stands in a clear box (the truck bay, the starts, the way out), outside
the shed's walls, or within 5 cm of a prop on the floor (things on a bench or hung from the frame
above the light's height don't count).
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "Tools", "shed"))
import make_layout as ML  # noqa: E402

LIGHTS = os.path.join(ROOT, "Data", "Lights")
GAP = 5.0   # cm kept between a light and a prop


def footprint(model, at, yaw):
    fp = model["footprint_m"]
    xs, ys = [], []
    a = math.radians(yaw)
    for x in (fp["min"][0], fp["max"][0]):
        for y in (fp["min"][1], fp["max"][1]):
            xs.append(at[0] + 100.0 * (x * math.cos(a) - y * math.sin(a)))
            ys.append(at[1] + 100.0 * (x * math.sin(a) + y * math.cos(a)))
    return [min(xs), min(ys), max(xs), max(ys)]


def anchor(shed):
    """(x, y, z cm, yaw) of a shed's frame in its level: the yard's is the level's own; the estate's is
    where Data/Maps/Estate/sites.json stands its barn (as Tools/shed/ue_shed.py anchor_of)."""
    a = shed.get("anchor")
    if not a:
        return 0.0, 0.0, 0.0, 0.0
    sid = a.get("sites_id")
    items = json.load(open(os.path.join(ROOT, "Data", "Maps", "Estate", "sites.json")))["items"]
    hit = [i for i in items if i["id"] == sid]
    if not hit:
        raise SystemExit("no %s in Data/Maps/Estate/sites.json" % sid)
    it = hit[0]
    return it["x"] * 100.0, it["z"] * 100.0, it["y"] * 100.0, float(it["yaw"]) + float(a.get("yaw", 0.0))


def floor_at(shed):
    """A place in the shed's frame always clear down to the floor: the middle of its players' starts (a clear box),
    else of its truck bay, else of the inside."""
    clear = {c["name"]: c["box"] for c in shed.get("clear", [])}
    for n in ("player starts", "truck bay"):
        if n in clear:
            b = clear[n]
            return [round((b[0] + b[2]) / 2.0, 1), round((b[1] + b[3]) / 2.0, 1)]
    ins = shed["inside"]
    return [round((ins[0] + ins[2]) / 2.0, 1), round((ins[1] + ins[3]) / 2.0, 1)]


def main():
    check = "--check" in sys.argv
    layout = json.load(open(os.path.join(ML.DATA, "layout.json")))
    meas = json.load(open(os.path.join(ML.DATA, "measured.json")))["props"]
    index = ML.props_index()
    spots_all = json.load(open(os.path.join(LIGHTS, "spots.json")))
    spots = spots_all["sheds"]
    sockets = spots_all.get("sockets", {})
    models = json.load(open(os.path.join(LIGHTS, "models.json")))["lights"]
    kinds = json.load(open(os.path.join(LIGHTS, "lights.json")))["kinds"]
    errors = []
    shed_props = {}
    for sname, sh in json.load(open(os.path.join(ML.DATA, "placed.json")))["sheds"].items():
        for pa in sh.get("actors", []):
            m = meas.get(pa.get("prop", ""))
            if not m or pa.get("collide") == "none" or pa.get("group") != "inside":
                continue
            shed_props.setdefault(sname, []).append(dict(pa, box=ML.footprint(m, pa["yaw"], pa["loc"])))
    # (For the sockets: every prop, whatever its collision, a wall's too.)
    shed_props_all = {}
    for sname, sh in json.load(open(os.path.join(ML.DATA, "placed.json")))["sheds"].items():
        for pa in sh.get("actors", []):
            m = meas.get(pa.get("prop", ""))
            if m:
                shed_props_all.setdefault(sname, []).append(dict(pa, box=ML.footprint(m, pa["yaw"], pa["loc"])))
    out = {"about": "Written by Tools/lights/make_spots.py from spots.json: don't edit. Each level's work lights in its own frame: "
                    "'at' is the light's origin (cm, z the shed floor's height), 'yaw' its beam's heading. 'sheds': each level's shed "
                    "walls, whose sockets power the lights inside them (Sim/Lights/Power.h ShedBox): the shed frame's origin 'at' and "
                    "'yaw' in the level, and in that frame the inside 'box' [x0, y0, x1, y1], 'floor' and 'roof' (cm), and 'floorAt' [x, y], a place there "
                    "always clear down to the floor (the middle of the players' starts: the game finds the floor's real height there). 'sockets': "
                    "each level's double wall sockets, 'at' the middle of the socket's back on the wall (cm), 'yaw' the way its face looks.", "maps": {}, "sheds": {}, "sockets": {}}
    for name, shed in layout["sheds"].items():
        like = shed.get("like")
        if like:
            # Another map's copy of a shed whole, as make_layout.py reads it (the baked maps' is the estate's:
            # placed round the estate's yard in its level, and carried to the map's own yard at load).
            shed = dict({k: v for k, v in layout["sheds"][like].items() if k not in ("about", "map")}, **shed)
        base_name = shed.get("items_from", name)
        base = layout["sheds"][base_name]
        if base_name not in spots:
            continue
        full = dict({k: base[k] for k in ("floor", "inside", "clear", "items") if k in base}, **{k: v for k, v in shed.items() if k != "items"})
        full["items"] = base["items"]
        actors = ML.resolve(full, index, meas, errors)
        ins = full["inside"]
        ox, oy, oz, ayaw = anchor(shed)
        ca, sa = math.cos(math.radians(ayaw)), math.sin(math.radians(ayaw))
        placed = []
        for s in spots[base_name]:
            k = s["kind"]
            if k not in kinds or k not in models:
                errors.append("%s: no light kind %s in lights.json and models.json" % (name, k))
                continue
            b = footprint(models[k], s["at"], s.get("yaw", 0.0))
            h = float(kinds[k]["heightCm"])
            if b[0] < ins[0] or b[1] < ins[1] or b[2] > ins[2] or b[3] > ins[3]:
                errors.append("%s: the %s pokes out of the shed (%s outside %s)" % (name, k, [round(v) for v in b], ins[:4]))
            for c in full.get("clear", []):
                x0, y0, x1, y1 = c["box"]
                if b[0] < x1 and b[2] > x0 and b[1] < y1 and b[3] > y0:
                    errors.append("%s: the %s stands in the %s" % (name, k, c["name"]))
            for a in actors:
                if a["group"] != "inside":
                    continue
                pb = a["box"]
                if pb[2] > full["floor"] + h:    # above the light (on the frame, high shelves)
                    continue
                if pb[5] - pb[2] > 500 and a["label"] == "frame":
                    continue   # (the barn's own frame: its columns are walls)
                if b[0] < pb[3] + GAP and b[2] > pb[0] - GAP and b[1] < pb[4] + GAP and b[3] > pb[1] - GAP:
                    errors.append("%s: the %s is within %d cm of %s" % (name, k, GAP, a["label"]))
            # Every prop Data/Shed/placed.json stands in this shed, the shed upgrades' too (hidden till bought, then
            # there: 0.5.2's lights stood on top of the body press and the timber stack).
            for pa in shed_props.get(name, []):
                pb = pa["box"]
                if pb[2] > full["floor"] + h or (pb[5] - pb[2] > 500 and pa["label"] == "frame"):
                    continue
                if b[0] < pb[3] + GAP and b[2] > pb[0] - GAP and b[1] < pb[4] + GAP and b[3] > pb[1] - GAP:
                    errors.append("%s: the %s is within %d cm of %s (%s)" % (name, k, GAP, pa["label"], pa["prop"]))
            for o in placed:
                ob = o["box"]
                if b[0] < ob[2] + GAP and b[2] > ob[0] - GAP and b[1] < ob[3] + GAP and b[3] > ob[1] - GAP:
                    errors.append("%s: the %s and the %s stand on each other" % (name, k, o["kind"]))
            x, y = s["at"]
            placed.append({"kind": k, "box": b,
                           "at": [round(ox + x * ca - y * sa, 1), round(oy + x * sa + y * ca, 1), round(oz + full["floor"], 1)],
                           "yaw": round(float(s.get("yaw", 0.0)) + ayaw, 2)})
        for p in placed:
            del p["box"]
        out["maps"][shed["map"]] = placed
        # The wall sockets: on the inside of a wall, clear of every prop there (a 14 x 9 cm face, 4.5 cm deep).
        socks = []
        for k, so in enumerate(sockets.get(base_name, [])):
            x, y, z = so["at"]
            yaw = float(so.get("yaw", 0.0))
            if not (ins[0] - 1 <= x <= ins[2] + 1 and ins[1] - 1 <= y <= ins[3] + 1):
                errors.append("%s: socket %d isn't on the shed's walls (%s)" % (name, k, so["at"]))
            fx, fy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            sb = [min(x, x + fx * 4.5) - abs(fy) * 7, min(y, y + fy * 4.5) - abs(fx) * 7, z - 4.5,
                  max(x, x + fx * 4.5) + abs(fy) * 7, max(y, y + fy * 4.5) + abs(fx) * 7, z + 4.5]
            for pa in shed_props_all.get(name, []):
                pb = pa["box"]
                if pa["label"] == "frame" or (pb[5] - pb[2] > 500):
                    continue
                if sb[0] < pb[3] + GAP and sb[3] > pb[0] - GAP and sb[1] < pb[4] + GAP and sb[4] > pb[1] - GAP and sb[2] < pb[5] + GAP and sb[5] > pb[2] - GAP:
                    errors.append("%s: socket %d is within %d cm of %s (%s)" % (name, k, GAP, pa["label"], pa["prop"]))
            socks.append({"at": [round(ox + x * ca - y * sa, 1), round(oy + x * sa + y * ca, 1), round(oz + z, 1)], "yaw": round(yaw + ayaw, 2)})
        out["sockets"][shed["map"]] = socks
        out["sheds"][shed["map"]] = {"at": [round(ox, 1), round(oy, 1), round(oz, 1)], "yaw": round(ayaw, 2),
                                     "box": [float(v) for v in ins[:4]], "floor": float(full["floor"]),
                                     "roof": float(ins[4]) if len(ins) > 4 else float(full["floor"]) + 500.0,
                                     "floorAt": floor_at(full)}
    text = json.dumps(out, indent=1, sort_keys=True) + "\n"
    path = os.path.join(LIGHTS, "placed.json")
    if check:
        if not os.path.exists(path) or open(path).read() != text:
            errors.append("Data/Lights/placed.json is out of date: run python3 Tools/lights/make_spots.py and commit it")
    elif not errors:
        open(path, "w").write(text)
    for e in errors:
        print("  " + e)
    n = sum(len(v) for v in out["maps"].values())
    print("work light spots: %d lights in %d levels; %s" % (n, len(out["maps"]), "FAILED" if errors else "PASS"))
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()

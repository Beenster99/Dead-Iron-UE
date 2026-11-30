"""Raise a truck's cab roof so the player's body sits under it (Docs/Avatar.md; the person's choice,
2026-11-30, after 0.6.0: his head came through the wayfarer's and scout's roofs, which are lower than a
1.75 m man sat on their seats).

Everything of the cab above a cut a little under the eye is lifted: parts wholly above it (the roof, what
stands on the roof, gauges hung from the screen's top rail) move up; the cab's walls that cross it (doors,
screen and its frame, sides, tail window, the fixed body and fixtures) are stretched, their points above
the cut moving up, so the windows grow taller. Things that only pass the cut on the outside (mirrors, the
snorkel) are left as they are.

    python3 Tools/vehicles/raise_cab.py          # after Tools/vehicles/export_vehicles.py and upgrades.py

Changes, per kind: parts/*.glb, <kind>_assembled.glb, vehicle.json (pivots, bounds, "cabRaised"),
points.json (upgrade points over the cut) and Data/Vehicles/cabs.json (controls over the cut). A kind
already raised (vehicle.json "cabRaised") is left alone, so it can be run again.
"""
import json
import os
import struct
import sys

import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
VEH = os.path.join(ROOT, "Data", "Vehicles")

# kind: (cut height, m in the design frame (y up, ground 0), lift in m). The lifts put a 1.75 m man's hat
# at least 1 cm under the roof at the seat (SimTest/Avatar "his head under her roof").
RAISE = {"wayfarer": (1.50, 0.11), "scout": (1.55, 0.18)}
LEAVE = ("mirrorL", "mirrorR", "snorkel")   # outside the cab: kept whole where they are


def read_glb(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + n])
    rest = b[20 + n:]
    blen = struct.unpack("<I", rest[0:4])[0]
    bin_ = bytearray(rest[8:8 + blen])
    return j, bin_


def write_glb(path, j, bin_):
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    bn = bytes(bin_) + b"\0" * ((4 - len(bin_) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(bn)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<I4s", len(js), b"JSON") + js)
        f.write(struct.pack("<I4s", len(bn), b"BIN\0") + bn)


def positions(j, bin_, acc_i):
    a = j["accessors"][acc_i]
    bv = j["bufferViews"][a["bufferView"]]
    assert a["componentType"] == 5126 and a["type"] == "VEC3"
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = bv.get("byteStride", 12)
    assert stride == 12, "interleaved positions not handled"
    return np.frombuffer(bin_, dtype=np.float32, count=a["count"] * 3, offset=off).reshape(-1, 3).copy(), off


def node_y(node):
    if "rotation" in node or "scale" in node or "matrix" in node:
        raise SystemExit("node %s is turned or scaled: not handled" % node.get("name"))
    return (node.get("translation") or [0, 0, 0])[1]


def lift_node(j, bin_, node, cut, up, mode, done):
    """mode: 'move' (every point up) or 'stretch' (points above the cut up). Each accessor once."""
    if "mesh" not in node:
        return
    base = node_y(node)
    for prim in j["meshes"][node["mesh"]]["primitives"]:
        ai = prim["attributes"]["POSITION"]
        if ai in done:
            continue
        done.add(ai)
        p, off = positions(j, bin_, ai)
        if mode == "move":
            p[:, 1] += up
        else:
            p[p[:, 1] + base > cut, 1] += up
        bin_[off:off + p.nbytes] = p.astype(np.float32).tobytes()
        j["accessors"][ai]["min"] = [float(v) for v in p.min(axis=0)]
        j["accessors"][ai]["max"] = [float(v) for v in p.max(axis=0)]


def mode_of(part, cut):
    if part["id"] in LEAVE:
        return None
    lo, hi = part["bounds"]["min"][1], part["bounds"]["max"][1]
    if lo >= cut:
        return "move"
    if hi > cut:
        return "stretch"
    return None


def raise_kind(kind, cut, up):
    folder = os.path.join(VEH, kind)
    vpath = os.path.join(folder, "vehicle.json")
    v = json.load(open(vpath))
    if v.get("cabRaised"):
        print("%s: already raised %.2f m" % (kind, v["cabRaised"]))
        return False
    modes = {}
    for part in v["parts"]:
        m = mode_of(part, cut)
        if not m:
            continue
        modes[part["id"]] = m
        path = os.path.join(folder, part["file"])
        j, bin_ = read_glb(path)
        done = set()
        for node in j["nodes"]:
            # A part's own file is in its pivot's frame: its node sits at the origin, the pivot is its place.
            n = dict(node)
            n["translation"] = [0, part["pivot"][1], 0]
            if m == "move":
                lift_node(j, bin_, n, cut, 0.0, "move", done)   # (the pivot moves instead, below)
            else:
                lift_node(j, bin_, n, cut, up, "stretch", done)
        write_glb(path, j, bin_)
        b = part["bounds"]
        if m == "move":
            part["pivot"][1] = round(part["pivot"][1] + up, 4)
            if "pivotUE" in part:
                part["pivotUE"][2] = round(part["pivotUE"][2] + up * 100.0, 2)
            b["min"][1] = round(b["min"][1] + up, 4)
        b["max"][1] = round(b["max"][1] + up, 4)
    # The whole truck in one file (the cab-view tests and the radio's cab sets ray it): the same, part by part.
    apath = os.path.join(folder, "%s_assembled.glb" % kind)
    if os.path.exists(apath):
        j, bin_ = read_glb(apath)
        done = set()
        for node in j["nodes"]:
            m = modes.get(node.get("name"))
            if m == "move":
                t = node.setdefault("translation", [0, 0, 0])
                t[1] = t[1] + up
            elif m == "stretch":
                lift_node(j, bin_, node, cut, up, "stretch", done)
        write_glb(apath, j, bin_)
    v["cabRaised"] = up
    v["cabRaisedOver"] = cut
    with open(vpath, "w") as fh:   # as running_gear.py writes it (its --check compares)
        fh.write(json.dumps(v, indent=1) + "\n")
    # Upgrade points over the cut (the roof's).
    ppath = os.path.join(folder, "points.json")
    if os.path.exists(ppath):
        pts = json.load(open(ppath))
        for pt in pts.get("points", []):
            if pt["at"][1] > cut:
                pt["at"][1] = round(pt["at"][1] + up, 4)
        json.dump(pts, open(ppath, "w"), indent=1)
    print("%s: %d parts raised %.2f m over %.2f m (%s)" % (kind, len(modes), up, cut, ", ".join("%s %s" % kv for kv in sorted(modes.items()))))
    return True


def raise_cabs_json(kinds):
    path = os.path.join(VEH, "cabs.json")
    if not os.path.exists(path):
        return
    c = json.load(open(path))
    changed = False
    for kind in kinds:
        cut, up = RAISE[kind]
        seat = c.get(kind)
        if not seat:
            continue
        for ctl in seat.get("controls", []):
            if ctl["at"][1] > cut:
                ctl["at"][1] = round(ctl["at"][1] + up, 4)
                changed = True
    if changed:   # (none are, today: her switches are all on the dash)
        json.dump(c, open(path, "w"), indent=1)


def main():
    kinds = [k for k in (sys.argv[1:] or RAISE.keys())]
    raised = [k for k in kinds if raise_kind(k, *RAISE[k])]
    raise_cabs_json(raised)


if __name__ == "__main__":
    main()

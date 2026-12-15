#!/usr/bin/env python3
"""The Wetherby Drover's fit-out after the person's feedback of 15 Dec 2026 (the "Wetherby" list):

   1  four stabiliser legs of her own, worked from an UP / DOWN control box on each side of her bed, that put
      their feet down and lift her a little off her springs for heavy lifts;
   2  her crane's boom luffs (goes up and down on its ram) as well as turning and running out;
   3  a clear holder for the crane's remote on the side of her bed;
   6  her side lockers' six doors open one by one (top hinged), and what is put in them stays there;
   7  a spare wheel like her road wheels, that comes off and goes on in place of one;
   (4, 5, 8-11 are the model's: Tools/vehicles/rebuild/blender/drover.py.)

One place for the numbers, so the Blender script (drover.py imports this) and the game's data agree. This also
writes them into her data, and running it again changes nothing:

    python3 Tools/vehicles/rebuild/drover_fit.py [--check]

  Data/Vehicles/drover/vehicle.json   the six locker doors, the spare wheel (and the road wheels' swap group),
                                     the crane's luff and new moving meshes (ram, rod), the legs on `fixed`,
                                     the remote's holder, new surface tags;
  Data/Vehicles/index.json           the new surface tags (paint_yellow, knob_green);
  Data/Sim/Vehicles/drover.json      `lockers`: each locker's floor as a load space while its door is open.

Frames: vehicle.json's (glTF: x her left, y up, z forward, metres).
"""
import argparse
import copy
import json
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
VEH = os.path.join(ROOT, "Data", "Vehicles", "drover", "vehicle.json")
INDEX = os.path.join(ROOT, "Data", "Vehicles", "index.json")
SIM = os.path.join(ROOT, "Data", "Sim", "Vehicles", "drover.json")

# ---------------------------------------------------------------------------------------------------------
# Lockers: the carcass as drover.py has always built it (z0..z1 along her bed, x 0.70..1.27 out to her side),
# three bays, each with its own door now, hinged along its top edge (it lifts up and out, clear of the side
# carriers under it, and stays up on its stays).
# ---------------------------------------------------------------------------------------------------------
LOCKER_Z = (-2.35, -0.05)
BAYS = ((-2.30, -1.605), (-1.555, -0.845), (-0.795, -0.10))   # each bay's door opening (z)
DOOR_Y = (1.536, 2.114)       # the door's bottom and top edges
DOOR_X = 1.252                # its outer face (her left; mirrored on her right)
HINGE = (1.256, 2.118)        # the piano hinge's pin (x out, y up)
DOOR_OPEN = 95.0              # degrees it lifts (left +, right - about +z)
BAY_X = (0.735, 1.236)        # inside the locker: from its back wall to inside the door
BAY_FLOOR = 1.531
BAY_WORD = ("front", "middle", "back")   # bays from her front (bay 2 is the front one: z nearest 0)

# ---------------------------------------------------------------------------------------------------------
# Spare wheel: stood up behind her cab across her (on its carrier), its outer face looking back along her bed,
# where Dead Iron had a plain tyre. Same tyre and rim as her road wheels (drover.py build_wheel).
# ---------------------------------------------------------------------------------------------------------
SPARE = [0.58, 2.175, 1.18]
SPARE_HUB = -0.178            # its hub face from its middle along its axis (+z: toward the cab), as a road wheel's
SPARE_STUD_R, SPARE_NUT = 0.156, -0.10   # the studs' circle and how far back of its middle the nuts sit
SWAP = "wheel_drover"
ROAD = tuple("wheel%d" % i for i in range(6))

# ---------------------------------------------------------------------------------------------------------
# Legs: two outrigger boxes across her frame (front behind her cab, rear behind her back wheels), an inner beam
# in each end that runs out to her side, and on it a square jack whose ram lets its pad down to the ground.
# ---------------------------------------------------------------------------------------------------------
LEG_Z = {"F": 0.45, "R": -4.55}
LEG_Y = 0.95                  # the boxes' middle (through her frame rails, y 0.80..1.10)
BOX = (0.19, 0.17)            # the outer box's section (z, y)
BEAM = (0.15, 0.13)           # the inner beam's
BEAM_X = (0.16, 1.30)         # the inner beam stowed, from its inner end to its end plate
JACK_X = 1.38                 # the jack's middle (stowed)
JACK_W = 0.13                 # the jack's square body
JACK_Y = (0.50, 1.42)         # its body, bottom to top
RAM_W = 0.10
RAM_TOP = 1.38                # the ram's top inside the body, stowed
PAD_Y = (0.40, 0.43)          # the pad, stowed (its underside is the foot)
PAD_W = 0.36
LEG_OUT = 0.55                # how far each beam runs out
LEG_DROP = 0.75               # the most the ram lets its pad down
LEG_LIFT = 0.12               # how far they lift her once their pads are down
# The control boxes: on her bed's side board by the front legs, one each side, UP (green) over DOWN (red).
CTRL_Z = 0.15
CTRL = {"x": (1.252, 1.322), "y": (1.17, 1.39), "z": (CTRL_Z - 0.09, CTRL_Z + 0.09)}
BUTTON_UP_Y, BUTTON_DOWN_Y = 1.325, 1.235
BUTTON_R = 0.026

# ---------------------------------------------------------------------------------------------------------
# The crane: Dead Iron's turret and folded boom remade, with its luffing ram. Its slewing ring, the pin, its
# reach and drop as before (Tools/vehicles/drover_crane.py), so the hook hangs where it did; the boom's foot
# pin is on the turret behind the slewing axis, and the ram from the turret's front to under the boom lifts it.
# ---------------------------------------------------------------------------------------------------------
PIVOT = [0.0, 1.76, -3.5]
PITCH = 7.8                   # the boom's rise as drawn (degrees)
SHEAVE = [0.0, 3.25, 0.755]   # the head's sheave as drawn (boom folded forward, run out)
SHEAVE_R = 0.085
FOOT_PIN = [0.0, 3.25 - (0.755 + 3.80) * math.tan(math.radians(PITCH)), -3.80]
RAM_BASE = [0.0, 2.00, -3.25]
RAM_AT = 1.40                 # the ram's pin on the boom: this far along it from the foot pin, under it
RAM_DROP = 0.20               # and this far under the boom's middle line
RAM_LEN, ROD_LEN = 1.00, 0.98
LUFF = (-5.0, 60.0)           # degrees from as drawn: down, up
LUFF_RATE = 6.0               # degrees a second
LUFF_REST = 30.0              # within this of its rest's slew the boom won't go below as drawn (it rests on its post)
BOOM_W, BOOM_H = 0.26, 0.30
STAGE_W, STAGE_H = 0.20, 0.235
BOOM_S = (-0.24, 2.85)        # the outer boom along its line from the foot pin
STAGE_S = (1.30, 4.52)        # the stage as drawn (run out)
RUN = 1.486                   # the stage runs back in this far

# The crane's remote holder: a yellow holster on her bed's left side board, ahead of her back wheels, open at
# the top; the remote stands in it upright, its buttons facing out.
HOLDER_Z = -2.86
HOLDER = {"x": (1.252, 1.345), "y": (1.16, 1.66), "z": (HOLDER_Z - 0.085, HOLDER_Z + 0.085)}
REMOTE_AT = [1.300, 1.388, HOLDER_Z]   # the remote's middle (its grip) standing in it
REMOTE_YAW = -90.0                     # its buttons turned from forward to her left (Unreal yaw)

NEW_TAGS = {
    "paint_yellow": {"tag": "paint_yellow", "finish": "paint", "paintable": False, "metallic": 0, "roughness": 0.55, "color": [0.62, 0.42, 0.02]},
    "knob_green": {"tag": "knob_green", "finish": "bakelite", "paintable": False, "metallic": 0, "roughness": 0.35, "color": [0.03, 0.28, 0.06]},
}


def unit(v):
    L = math.sqrt(sum(x * x for x in v))
    return [x / L for x in v]


def boom_dir():
    a = math.radians(PITCH)
    return [0.0, math.sin(a), math.cos(a)]


def along(s, off=0.0):
    """A point on the boom's middle line s metres from the foot pin (off: that far under it), as drawn."""
    u = boom_dir()
    n = [0.0, u[2], -u[1]]      # up, square to the boom
    return [FOOT_PIN[i] + u[i] * s - n[i] * off for i in range(3)]


RAM_PIN = along(RAM_AT, RAM_DROP)
SHEAVE_S = math.dist(FOOT_PIN, SHEAVE)


def r4(v):
    return [round(float(x), 4) for x in v]


def ue(p):
    return [round(p[2] * 100, 2), round(-p[0] * 100, 2), round(p[1] * 100, 2)]


def door_id(side, k):
    return "lockerDoor%s%d" % ("L" if side > 0 else "R", k)


def door_pivot(side, k):
    za, zb = BAYS[k]
    return [side * HINGE[0], HINGE[1], round((za + zb) / 2, 4)]


def leg_names(end, side):
    s = "L" if side > 0 else "R"
    return "leg%s%s" % (end, s), "foot%s%s" % (end, s)


def crane_block():
    return {"luff": {"pin": r4(FOOT_PIN), "min": LUFF[0], "max": LUFF[1], "rate": LUFF_RATE, "rest": LUFF_REST,
                     "ramBase": r4(RAM_BASE), "ramBoom": r4(RAM_PIN)},
            "remote": {"at": r4(REMOTE_AT), "yaw": REMOTE_YAW}}


def legs_block():
    feet, controls = [], []
    for end in ("F", "R"):
        for side in (1, -1):
            feet.append(r4([side * JACK_X, PAD_Y[0], LEG_Z[end]]))
    for side in (1, -1):
        x = side * CTRL["x"][1]
        controls.append({"side": side, "up": r4([x, BUTTON_UP_Y, CTRL_Z]), "down": r4([x, BUTTON_DOWN_Y, CTRL_Z])})
    return {"pivot": r4([0.0, LEG_Y, (LEG_Z["F"] + LEG_Z["R"]) / 2]), "out": LEG_OUT, "drop": LEG_DROP, "lift": LEG_LIFT,
            "feet": feet, "own": {"label": "Stabiliser legs", "share": 1.0}, "controls": controls}


def surf(tags, like):
    """Surfaces for these tags, taken from the truck's own where it has them (its colours and finishes)."""
    out = []
    for t in tags:
        s = like.get(t) or NEW_TAGS.get(t)
        if s:
            out.append(copy.deepcopy(s))
    return out


def all_surfaces(v):
    have = {}
    for p in v["parts"]:
        for s in p.get("surfaces", []):
            have.setdefault(s["tag"], s)
    return have


def glb_triangles(rel):
    """Triangles in one of her meshes (0 until the Blender script has written it)."""
    path = os.path.join(os.path.dirname(VEH), rel)
    if not os.path.exists(path):
        return 0
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    g = json.loads(b[20:20 + n])
    return sum(g["accessors"][p["indices"]]["count"] // 3 for m in g["meshes"] for p in m["primitives"])


def mover(name, mesh, pivot, tags, like):
    return {"name": name, "mesh": mesh, "file": "parts/%s.glb" % mesh, "triangles": glb_triangles("parts/%s.glb" % mesh), "pivot": r4(pivot), "pivotUE": ue(pivot),
            "surfaces": surf(tags, like)}


def door_entry(side, k, like):
    za, zb = BAYS[k]
    piv = door_pivot(side, k)
    w = (zb - za) / 2
    lab = "%s locker door, %s" % ("Left" if side > 0 else "Right", BAY_WORD[2 - k])
    return {
        "id": door_id(side, k), "group": "part", "label": lab, "file": "parts/%s.glb" % door_id(side, k), "triangles": 0,
        "pivot": piv, "pivotUE": ue(piv),
        "bounds": {"min": r4([min(side * 1.24, side * 1.265), DOOR_Y[0], za]), "max": r4([max(side * 1.24, side * 1.265), HINGE[1] + 0.006, zb])},
        "surfaces": surf(["paint", "raw_steel", "black_metal", "rubber"], like),
        "fixing": "bolts", "drawn": "door", "mass": 7, "grip": [0, -0.52, 0],
        # (Two bolts through each end of its hinge leaf: it lifts off once they're out.)
        "bolts": [[side * 0.004, -0.018, round(w - 0.05, 4)], [side * 0.004, -0.018, round(-(w - 0.05), 4)]],
        "on": ["lockersL" if side > 0 else "lockersR"], "under": [], "open": False, "addon": False,
        "hinge": {"axis": [0, 0, 1], "openDeg": side * DOOR_OPEN},
    }


def spare_entry(like_wheel):
    bolts = []
    for k in range(5):
        t = 2 * math.pi * k / 5
        bolts.append([round(SPARE_STUD_R * math.sin(t), 4), round(SPARE_STUD_R * math.cos(t), 4), SPARE_NUT])
    lo = [SPARE[0] - 0.64, SPARE[1] - 0.64, SPARE[2] - 0.207]
    hi = [SPARE[0] + 0.64, SPARE[1] + 0.64, SPARE[2] + 0.207]
    return {
        "id": "spareWheel", "group": "part", "label": "Spare wheel", "file": "parts/spareWheel.glb", "triangles": 0,
        "pivot": SPARE, "pivotUE": ue(SPARE), "bounds": {"min": r4(lo), "max": r4(hi)},
        "surfaces": copy.deepcopy(like_wheel["surfaces"]), "fixing": "bolts", "drawn": "body", "mass": like_wheel.get("mass", 95),
        "grip": [0, 0, 0], "bolts": bolts, "boltOut": [0, 0, -1], "on": [], "under": [], "open": False, "addon": False, "swap": SWAP,
    }


def fit_vehicle(v):
    lines = []
    parts = {p["id"]: p for p in v["parts"]}
    like = all_surfaces(v)
    # The road wheels and the spare go in one another's places.
    for pid in ROAD:
        if parts[pid].get("swap") != SWAP:
            parts[pid]["swap"] = SWAP
            lines.append("%s: swap %s" % (pid, SWAP))
    if "spareWheel" not in parts:
        e = spare_entry(parts["wheel0"])
        v["parts"].insert(v["parts"].index(parts["wheel5"]) + 1, e)
        parts["spareWheel"] = e
        lines.append("spareWheel: added behind her cab")
    # The locker doors, after each locker body.
    for side, body in ((1, "lockersL"), (-1, "lockersR")):
        at = v["parts"].index(parts[body]) + 1
        for k in range(3):
            pid = door_id(side, k)
            if pid in parts:
                # (Drawn as a door, not a lid: a lid counts as her bonnet, and the Drover's cab tips because she
                # has none: Sim/Workshop PartsRegister BonnetOpen, DITeardownComponent HostSetCabUp.)
                if parts[pid].get("drawn") != "door":
                    parts[pid]["drawn"] = "door"
                    lines.append("%s: drawn as a door" % pid)
                continue
            e = door_entry(side, k, like)
            v["parts"].insert(at + k, e)
            parts[pid] = e
            lines.append("%s: added" % pid)
    # The lockers' own surfaces: rubber for the door seals.
    for body in ("lockersL", "lockersR"):
        if not any(s["tag"] == "rubber" for s in parts[body]["surfaces"]):
            parts[body]["surfaces"] += surf(["rubber"], like)
            lines.append("%s: rubber seals" % body)
    # The crane: its luff, its remote's holder, its ram and rod.
    fx = parts["fixtures"]
    cr = fx["crane"]
    for k, val in crane_block().items():
        if cr.get(k) != val:
            cr[k] = val
            lines.append("fixtures: crane %s" % k)
    tags = ["paint", "paint_frame", "raw_steel", "black_metal", "rubber"]
    have = {m["name"]: m for m in fx["moving"]}
    want = [("column", "crane_column", PIVOT), ("boom", "crane_boom", PIVOT), ("stage1", "crane_stage1", PIVOT), ("head", "crane_head", PIVOT),
            ("ram", "crane_ram", RAM_BASE), ("rod", "crane_rod", RAM_PIN)]
    moving = []
    for name, mesh, piv in want:
        m = have.get(name)
        e = mover(name, mesh, piv, tags, like)
        if m != e:
            lines.append("fixtures: crane mover %s" % name)
        moving.append(e)
    fx["moving"] = moving
    # Her own legs on `fixed` (one rig a part: the crane is on `fixtures`).
    fd = parts["fixed"]
    lb = legs_block()
    if fd.get("legs") != lb:
        fd["legs"] = lb
        lines.append("fixed: legs")
    have = {m["name"]: m for m in fd.get("moving", [])}
    moving = []
    for end in ("F", "R"):
        for side in (1, -1):
            leg, foot = leg_names(end, side)
            for name, piv in ((leg, [side * JACK_X, LEG_Y, LEG_Z[end]]), (foot, [side * JACK_X, PAD_Y[0], LEG_Z[end]])):
                e = mover(name, "drover_" + name, piv, ["paint_frame", "raw_steel", "black_metal", "rubber", "paint_yellow"], like)
                if have.get(name) != e:
                    lines.append("fixed: mover %s" % name)
                moving.append(e)
    fd["moving"] = moving
    # New tags on `fixed` (the holder, the control boxes' buttons).
    for t in ("paint_yellow", "knob_green", "knob_red", "label_white"):
        if not any(s["tag"] == t for s in fd["surfaces"]):
            fd["surfaces"] += surf([t], like) or [copy.deepcopy(json.load(open(INDEX))["surfaces"][t])]
            lines.append("fixed: surface %s" % t)
    return lines


def fit_index(ix):
    lines = []
    for t, s in NEW_TAGS.items():
        if ix["surfaces"].get(t) != s:
            ix["surfaces"][t] = s
            lines.append("index: surface %s" % t)
    return lines


def lockers_line():
    want = []
    for side in (1, -1):
        for k in range(3):
            za, zb = BAYS[k]
            # (Her sim's frame: x her right, z back: the cargo floor's, as loadFloor has it.)
            want.append({"door": door_id(side, k), "x": sorted([round(-side * BAY_X[0], 4), round(-side * BAY_X[1], 4)]),
                         "z": sorted([round(-za, 4), round(-zb, 4)]), "y": BAY_FLOOR,
                         "word": "the %s %s locker" % ("left" if side > 0 else "right", BAY_WORD[2 - k])})
    return '  "lockers": [\n' + ",\n".join("   " + json.dumps(w) for w in want) + "\n  ]"


def fit_sim(text):
    """Her sim's JSON is laid out by hand: `lockers` goes in as its own block before the end, as text."""
    want = lockers_line()
    if want in text:
        return text, []
    j = json.loads(text)
    if "lockers" in j:
        a = text.index('  "lockers": [')
        b = text.index("\n  ]", a) + 4
        text = text[:a] + want + text[b:]
    else:
        end = text.rstrip().rindex("}")
        text = text[:end].rstrip() + ",\n" + want + "\n}\n"
    json.loads(text)
    return text, ["sim: lockers"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="say what would change and fail if anything would")
    a = ap.parse_args()
    v = json.load(open(VEH))
    ix = json.load(open(INDEX))
    sim, sim_lines = fit_sim(open(SIM).read())
    lines = fit_index(ix) + fit_vehicle(v) + sim_lines
    for l in lines:
        print(l)
    if a.check:
        if lines:
            print("drover_fit: her data is not up to date (run Tools/vehicles/rebuild/drover_fit.py)")
            return 1
        print("drover_fit: up to date")
        return 0
    if lines:
        for path, data in ((VEH, v), (INDEX, ix)):
            with open(path, "w") as f:
                json.dump(data, f, indent=1)
                f.write("\n")
        with open(SIM, "w") as f:
            f.write(sim)
    return 0


if __name__ == "__main__":
    sys.exit(main())

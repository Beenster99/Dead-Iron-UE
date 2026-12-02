"""Her battery locker, made in Blender from a script (the person, 1 Dec 2026: "Please make the battery
locker door open and shut so that I can see the battery and the terminals").

Every kind's locker is a box on one side of her (Data/Fix/works.json "locker"). Fix/UDIBatteryLocker draws it
from these pieces, placed by Source/DeadIron/Sim/Fix/Locker (its LockerModel sizes are these models'):

    lockerBox        a pressed steel box open on its outboard face, a rubber mat on its floor, the fixed
                     half of the door's hinge along the bottom of the opening (made at the Ranger's size,
                     0.60 across x 0.40 up x 0.60 along her, and stretched to each kind's)
    lockerDoor       its door: a pressed panel with two swaged ribs, a turn-button catch at its top, the
                     door's half of the hinge along its foot, a printed "BATTERIES 24 V" plate (stretched too)
    lockerBatteries  the pair of 12 V batteries in series, standing in it: black cases and lids, six cell
                     caps each, lead posts and clamps, the link strap between them, a red lead from the
                     outboard one's plus and a black from the inboard one's minus, a hold-down bar across
                     them on two J-bolts (scaled evenly to fit the smaller lockers)
    meterProbeRed    the multimeter's two probes as they are held on her terminals: a steel point, a
    meterProbeBlack  ribbed grip with its finger guard and a tail of its lead

Frames (Blender's, metres): x outboard (toward the door), z up, y along her. The box and door: the origin
the middle of the door's hinge line (the bottom of the open face). The batteries: the middle of their
foot; the free posts are at x 0.176 (plus) and -0.056 (minus), y 0.215, their tops at z 0.264 ("Plus" and
"Minus" sockets). A probe: the origin its point, its grip along +x.

They go into Data/Tools like the hand tools (the same materials, z-fighting check, bake, LODs and import,
Tools/tools/ue_import_tools.py: /Game/Tools/SM_LockerBox ...), marked "fitted": true in tools.json (not
held: SimTest/Avatar/grip_test leaves them out).

    python3.11 Tools/fix/blender_battery_locker.py [ids...] [--quick] [--no-render]
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS_DIR = os.path.join(HERE, "..", "tools")
sys.path.insert(0, TOOLS_DIR)
import blender_hand_tools as H  # noqa: E402
import toolkit as K  # noqa: E402

# Source/DeadIron/Sim/Fix/Locker.h LockerModel (SimTest/Fix/locker_test checks they agree).
BOX_X, BOX_Y, BOX_Z = 0.60, 0.60, 0.40  # across, along, up (Blender x, y, z)
SHEET = 0.002
PAIR = {"x": 0.464, "z": 0.264, "y": 0.514}
PLUS_X, MINUS_X, POST_Y, POST_Z = 0.176, -0.056, 0.215, 0.264
CELL_X, CELL_SEP = 0.22, 0.116


def with_locker(M):
    """The hand tools' materials (H.materials, made fresh for each piece) and the locker's own paint and mat."""
    M["lockerpaint"] = K.m_paint("lockerpaint", (0.035, 0.04, 0.038), 0.55, wear=0.55, grime=0.5)
    M["mat"] = K.m_rubber("mat", (0.03, 0.03, 0.03), 0.9, grime=0.6)
    return M


def build_box(M):
    """The box, open on its outboard face (+x), its hinge line along the bottom of that face at the origin."""
    p = M["lockerpaint"]
    x0, x1 = -BOX_X, 0.0
    parts = [
        K.box("floor", (BOX_X, BOX_Y, SHEET), at=(-BOX_X / 2, 0, SHEET / 2), mat=p),
        K.box("top", (BOX_X, BOX_Y, SHEET), at=(-BOX_X / 2, 0, BOX_Z - SHEET / 2), mat=p),
        K.box("back", (SHEET, BOX_Y - 0.0002, BOX_Z - 2 * SHEET - 0.0002), at=(x0 + SHEET / 2, 0, BOX_Z / 2), mat=p),
    ]
    for s in (1, -1):
        parts.append(K.box("end", (BOX_X - SHEET - 0.0002, SHEET, BOX_Z - 2 * SHEET - 0.0002), at=(x0 + SHEET + (BOX_X - SHEET) / 2, s * (BOX_Y / 2 - SHEET / 2), BOX_Z / 2), mat=p))
    # The opening's turned-in lip round three sides (the door shuts on it) and a drip edge over it.
    lip = 0.018
    parts.append(K.box("lipTop", (lip, BOX_Y - 2 * SHEET - 0.001, SHEET), at=(x1 - lip / 2, 0, BOX_Z - SHEET * 1.5 - 0.0005), mat=p))
    for s in (1, -1):
        parts.append(K.box("lipSide", (lip, SHEET, BOX_Z - 4 * SHEET - 0.002), at=(x1 - lip / 2, s * (BOX_Y / 2 - SHEET * 1.5 - 0.0005), BOX_Z / 2), mat=p))
    parts.append(K.box("drip", (0.024, BOX_Y + 0.02, 0.003), at=(x1 + 0.006, 0, BOX_Z + 0.0015 + 0.0003), mat=p, bev=0.0008))
    # Pressed stiffening beads along the back.
    for z in (0.13, 0.27):
        parts.append(K.box("bead", (0.006, BOX_Y - 0.08, 0.016), at=(x0 - 0.002, 0, z), mat=p, bev=0.002))
    # The rubber mat the batteries stand on, ribbed.
    parts.append(K.box("mat", (BOX_X - 0.03, BOX_Y - 0.03, 0.003), at=(-BOX_X / 2, 0, SHEET + 0.0015 + 0.0001), mat=M["mat"], bev=0.001))
    # The hinge's fixed knuckles along the bottom of the opening (the door's sit between them).
    for i in range(4):
        y = -0.24 + i * 0.16
        parts.append(K.cyl("knuckle", 0.006, 0.05, 20, M["blacksteel"], axis="Y", at=(0.006, y, 0.0)))
    parts.append(K.cyl("pin", 0.0025, BOX_Y - 0.02, 12, M["steel"], axis="Y", at=(0.006, 0, 0.0)))
    # Two brackets that bolt it to her chassis, under the back.
    for s in (1, -1):
        parts.append(K.box("bracket", (0.06, 0.04, 0.006), at=(x0 - 0.02, s * 0.2, 0.03), mat=M["blacksteel"], bev=0.001))
        parts.append(K.cyl("bolt", 0.008, 0.008, 6, M["steel"], axis="Z", at=(x0 - 0.035, s * 0.2, 0.0365)))
    return parts, {"name": "Battery locker", "grip": "not held: bolted to her", "lying": "as fitted", "zoom": 2.2}


def door_plate():
    w, h = 0.16, 0.06
    blk, yel = (0.03, 0.03, 0.03), (0.85, 0.62, 0.05)
    items = [("rect", (0, 0, w, h), yel),
             ("rect", (0.003, 0.003, w - 0.003, h - 0.003), yel),
             ("text", "BATTERIES", (w / 2, 0.038), 0.016, blk, True),
             ("text", "24 V  -  NO NAKED FLAMES", (w / 2, 0.016), 0.0085, blk, True)]
    return K.label_image("locker_plate", 800, 300, w, h, yel, items, os.path.join(H.LABELS, "locker_plate.png")), w, h


def build_door(M):
    """The door, shut: its inner face on the box's open face (x 0.001), up from its hinge line at the origin."""
    p = M["lockerpaint"]
    t = 0.014
    x_in, x_out = 0.001, 0.001 + t
    W, Hh = BOX_Y + 0.004, BOX_Z + 0.002
    skin = K.box("skin", (t, W, Hh - 0.012), at=((x_in + x_out) / 2, 0, 0.012 + (Hh - 0.012) / 2), mat=p, bev=0.003)
    parts = [skin]
    # Two swaged ribs pressed out along it.
    for z in (0.13, 0.27):
        parts.append(K.box("rib", (0.006, W - 0.09, 0.02), at=(x_out + 0.002, 0, z), mat=p, bev=0.0025))
    # The printed plate between the ribs.
    img, lw, lh = door_plate()
    plate = K.box("plate", (0.002, lw, lh), at=(x_out + 0.0022, 0, 0.2), mat=M["steel"], bev=0.0004)
    face = K.m_image("locker_plate", img, "Label", rough=0.5)
    on_face = lambda c: c.x > x_out + 0.0015
    K.paint_faces(plate, face, on_face)
    K.uv_planar(plate, "Label", (x_out + 0.002, -lw / 2, 0.2 - lh / 2), (0, 1, 0), (0, 0, 1), lw, lh, on_face)
    parts.append(plate)
    # The turn-button catch at its top, a T handle on a boss.
    boss = K.cyl("boss", 0.016, 0.006, 32, M["chrome"], axis="X", at=(x_out + 0.0035, 0, Hh - 0.04), chamfer=0.0015)
    stem = K.cyl("stem", 0.005, 0.016, 16, M["chrome"], axis="X", at=(x_out + 0.012, 0, Hh - 0.04))
    tee = K.box("tee", (0.008, 0.05, 0.010), at=(x_out + 0.022, 0, Hh - 0.04), mat=M["chrome"], bev=0.003)
    parts += [boss, stem, tee]
    # The door's knuckles, between the box's (and a strip joining them to the skin).
    for i in range(3):
        y = -0.16 + i * 0.16
        parts.append(K.cyl("knuckle", 0.006, 0.1, 20, M["blacksteel"], axis="Y", at=(0.006, y, 0.0)))
        parts.append(K.box("leaf", (0.004, 0.1, 0.016), at=(x_out - 0.004, y, 0.01), mat=M["blacksteel"]))
    return parts, {"name": "Battery locker door", "grip": "not held: hinged on her locker", "lying": "as fitted", "zoom": 2.2}


def battery_label_small():
    img, w, h = H.battery_label()
    return img, w, h


def build_pair(M):
    """Her two 12 V batteries in series standing in the locker, long sides along her (y)."""
    parts = []
    img, lw, lh = battery_label_small()
    label = K.m_image("battery_label", img, "Label", rough=0.45)
    case_h, lid_h = 0.213, 0.032
    lid_top = case_h + lid_h - 0.007  # (the lid sits down over the case's top)
    posts = {}
    for name, xc, plus_y in (("A", CELL_SEP, POST_Y), ("B", -CELL_SEP, -POST_Y)):
        case = K.box("case", (CELL_X, 0.51, case_h), at=(xc, 0, case_h / 2), mat=M["batterycase"], bev=0.006)
        # The label on its outboard side (A's faces the door; B's is hidden behind A, its inboard side then).
        sx = 1 if name == "A" else -1
        outer = lambda c, sx=sx, xc=xc: (c.x - xc) * sx > CELL_X / 2 - 0.002 and 0.04 < c.z < 0.19 and abs(c.y) < 0.17
        K.paint_faces(case, label, outer)
        K.uv_planar(case, "Label", (xc + sx * CELL_X / 2, -sx * lw / 2, 0.06), (0, sx, 0), (0, 0, 1), lw, lh, outer)
        lid = K.box("lid", (CELL_X + 0.004, 0.514, lid_h), at=(xc, 0, lid_top - lid_h / 2), mat=M["darkgrey"], bev=0.004)
        parts += [case, lid]
        for i in range(6):
            parts.append(K.cyl("cellcap", 0.012, 0.008, 20, M["plastic"], at=(xc - 0.05, -0.15 + 0.06 * i, lid_top + 0.003), chamfer=0.002))
        px = xc + 0.06
        for y in (POST_Y, -POST_Y):
            post = K.lathe("post", [(0.0, lid_top - 0.004), (0.0105, lid_top - 0.004), (0.0095, POST_Z), (0.0, POST_Z)], 24, M["lead"])
            K.place(post, loc=(px, y, 0))
            parts.append(post)
            posts[(name, y == plus_y)] = (px, y)
    # Clamps on every post (a lead clamp below the post's top), the link strap A- to B+.
    for (name, plus), (px, y) in posts.items():
        clamp = K.box("clamp", (0.036, 0.03, 0.012), at=(px, y, lid_top + 0.007), mat=M["lead"], bev=0.002)
        bolt = K.cyl("clampbolt", 0.004, 0.03, 12, M["steel"], axis="X", at=(px, y + (0.02 if y > 0 else -0.02), lid_top + 0.007))
        parts += [clamp, bolt]
    (ax, ay), (bx, _) = posts[("A", False)], posts[("B", True)]
    strap = K.box("strap", (abs(ax - bx) + 0.03, 0.022, 0.006), at=((ax + bx) / 2, ay, lid_top + 0.0165), mat=M["copper"], bev=0.0015)
    parts.append(strap)
    # The leads away: red from A+, black from B-, over the inboard edge and down through the floor.
    (rx, ry), (kx, ky) = posts[("A", True)], posts[("B", False)]
    for (x, y, mat, dy) in ((rx, ry, M["redplastic"], 0.03), (kx, ky, M["plastic"], -0.03)):
        parts.append(K.pipe("lead", [(x, y + 0.022, lid_top + 0.008), (x - 0.03, y + dy, lid_top + 0.03), (-0.20, y + dy, lid_top + 0.03),
                                     (-0.24, y + dy, lid_top - 0.03), (-0.24, y + dy, 0.01)], 0.008, mat, res=10, segs_per=8))
        parts.append(K.cyl("boot", 0.016, 0.022, 20, mat, axis="Y", at=(x, y + 0.03, lid_top + 0.008)))
    # The hold-down: an angle across both lids at their middle, J-bolts each end down to the floor.
    parts.append(K.box("holddown", (PAIR["x"] + 0.03, 0.03, 0.008), at=(0, 0.0, lid_top + 0.0045), mat=M["blacksteel"], bev=0.0015))
    for s in (1, -1):
        parts.append(K.cyl("jbolt", 0.004, lid_top + 0.01, 12, M["steel"], axis="Z", at=(s * (PAIR["x"] / 2 + 0.008), 0.0, (lid_top + 0.01) / 2)))
        parts.append(K.cyl("nut", 0.008, 0.007, 6, M["steel"], axis="Z", at=(s * (PAIR["x"] / 2 + 0.008), 0.0, lid_top + 0.0125)))
    sockets = {
        "Plus": {"at": [PLUS_X, POST_Y, POST_Z], "x": [1, 0, 0], "z": [0, 0, 1]},
        "Minus": {"at": [MINUS_X, POST_Y, POST_Z], "x": [1, 0, 0], "z": [0, 0, 1]},
    }
    return parts, {"name": "Her batteries", "grip": "not held: in her locker", "lying": "as fitted", "zoom": 1.8, "sockets": sockets}


def probe(M, colour):
    """A multimeter probe as held on a terminal: its point at the origin, its grip up +x."""
    m = M[colour]
    tip = K.lathe("tip", [(0.0, 0.0), (0.0006, 0.0), (0.0012, 0.004), (0.0012, 0.020), (0.0, 0.020)], 16, M["chrome"], axis="X")
    body = K.lathe("body", [(0.0, 0.019), (0.0034, 0.019), (0.0036, 0.024), (0.0068, 0.028), (0.0068, 0.031), (0.0040, 0.034),
                            (0.0042, 0.110), (0.0030, 0.118), (0.0022, 0.128), (0.0, 0.128)], 32, m, axis="X")
    lead = K.pipe("lead", [(0.124, 0, 0), (0.150, 0, -0.004), (0.180, 0, -0.02), (0.205, 0, -0.05)], 0.0019, m, res=8)
    return [tip, body, lead], {"name": "Meter probe", "grip": "not held: on her terminals", "lying": "as fitted", "zoom": 1.2}


FITTED = {
    "lockerBox": (build_box, 1024, 6.0),
    "lockerDoor": (build_door, 1024, 2.5),
    "lockerBatteries": (build_pair, 1024, 82.0),
    "meterProbeRed": (lambda M: probe(M, "redplastic"), 256, 0.02),
    "meterProbeBlack": (lambda M: probe(M, "plastic"), 256, 0.02),
}


def main(argv):
    for k, (builder, tex, kg) in FITTED.items():
        H.TOOLS[k] = ((lambda b: (lambda M: b(with_locker(M))))(builder), tex, kg)
    ids = [a for a in argv if not a.startswith("--")] or list(FITTED)
    for i in ids:
        if i not in FITTED:
            raise SystemExit("unknown piece %s (have %s)" % (i, ", ".join(FITTED)))
    flags = [a for a in argv if a.startswith("--")]
    H.main(ids + flags)
    if "--quick" in flags:
        return
    path = os.path.join(H.OUT, "tools.json")
    index = json.load(open(path))
    for i in ids:
        if i in index["tools"]:
            index["tools"][i]["fitted"] = True
    with open(path, "w") as f:
        json.dump(index, f, indent=1)
        f.write("\n")


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    main(args)

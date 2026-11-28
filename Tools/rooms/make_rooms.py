#!/usr/bin/env python3
"""The blast room and the paint room, joined to the shed behind its back wall (Docs/Rooms.md).
Plain Python + numpy. Writes:

  Data/Shed/Models/<id>.glb     the rooms' fittings (the wire on its S-hooks, the wall hooks on their
                                rail, the door frames, the blast pot, the paint booth's filter wall and
                                fan, the floor grating), props the shed's tools import and place
  Data/Rooms/layout_rooms.json  what Tools/shed/make_layout.py adds to each shed's layout: the rooms'
                                walls, floor and roof as shell blocks (the barn's back wall in pieces round
                                the two doorways), their fittings, a marker in each room the game finds it
                                by, their lights, and a clear way to each door
  Data/Rooms/rooms.json         each room as the game reads it (Source/DeadIron/Sim/Rooms): its inside,
                                its doorway and its hooks, in its marker's frame

    python3 Tools/rooms/make_rooms.py          write them
    python3 Tools/rooms/make_rooms.py --check  check that what's committed is what this makes (CI)

Frames: the shed's (the Yard barn's, which the estate's shed shares: Unreal cm, x east, y north, z up,
the barn's middle at x 0, y 1300, its floor at z 5, its back wall's faces at y 1870 and 1900). The
rooms stand behind that wall, west of the middle, clear of the bench, the frame's columns and the tool
chest (agreed with the shed thread): the blast room x -1190 .. -690, the paint room x -450 .. 50, both
y 1900 .. 2400. A room's marker is at its middle on the floor, yaw 0, so its frame is the shed's moved
there: rooms.json and the fittings' models are in it (the models in the shed props' frame: metres,
y up, +x right = Unreal +x, +z front = Unreal +y).

Z-fighting: no two faces in one plane facing the same way. The shell blocks overlap by whole
centimetres where they meet (a room's side walls run into the barn's back wall, its back wall sits
1 cm inside its side walls' ends, its floor 1 cm above the barn's floor), and check_coplanar() proves
the models.
"""
import hashlib
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "Tools", "shed"))
from meshkit import Mesh, check_coplanar  # noqa: E402

MODELS_DIR = os.path.join(ROOT, "Data", "Shed", "Models")
ROOMS_DIR = os.path.join(ROOT, "Data", "Rooms")

FLOOR = 5.0          # the shed's floor (cm)
MARK_Z = FLOOR + 0.2  # a marker stands 2 mm proud (make_layout's FLOOR_LIFT)
BACK_IN, BACK_OUT = 1870.0, 1900.0   # the barn's back wall's faces
Y1 = 2400.0          # the rooms' back walls' outer face
T = 15.0             # their walls
TOP = 330.0          # their walls' tops (under the roof)
ROOF = (329.0, 344.0)
ROOM_FLOOR = 6.0     # their floor's top: 1 cm above the shed's
DOOR_W, DOOR_H = 150.0, 245.0
WIRE_Z = 236.0       # the wire above the shed's floor
HOOK_DROP = 9.0      # an S-hook's lower loop under the wire
RAIL_Z = 190.0       # the wall hooks' rail

ROOMS = [
    {"id": "room_blast", "kind": "blast", "name": "Blast room", "marker": "DIRoomBlast", "x0": -1190.0, "x1": -690.0, "door": -1045.0,
     "wall_skin": "shed_wall", "lumens": 5000.0},
    {"id": "room_paint", "kind": "paint", "name": "Paint room", "marker": "DIRoomPaint", "x0": -450.0, "x1": 50.0, "door": -200.0,
     "wall_skin": "booth_wall", "lumens": 9000.0},
]
CY = 2150.0          # the markers' y (the wire runs across the room here)


def cx(r):
    return (r["x0"] + r["x1"]) / 2.0


# --- the model frame -------------------------------------------------------------------------------

class U:
    """A Mesh written in a room's marker frame, Unreal cm (x, y, z up): to the props' frame (m, y up)."""

    def __init__(self, ox, oy, oz=MARK_Z):
        self.m = Mesh()
        self.o = (ox, oy, oz)

    def p(self, x, y, z):
        return ((x - self.o[0]) / 100.0, (z - self.o[2]) / 100.0, (y - self.o[1]) / 100.0)

    def box(self, slot, lo, hi):
        a, b = self.p(*lo), self.p(*hi)
        self.m.box(slot, tuple(min(u, v) for u, v in zip(a, b)), tuple(max(u, v) for u, v in zip(a, b)))

    def cyl(self, slot, a, b, r, segs=16):
        self.m.cylinder(slot, self.p(*a), self.p(*b), r / 100.0, segs=segs)

    def torus(self, slot, c, u, v, R, r, segs=14, tube=6):
        # Directions map like points without the origin.
        def d(w):
            return (w[0], w[2], w[1])
        self.m.torus(slot, self.p(*c), d(u), d(v), R / 100.0, r / 100.0, segs=segs, tube=tube)


def wire_hooks(r):
    """The S-hooks along the wire, 50 cm apart, clear of the walls."""
    xs = np.arange(r["x0"] + 80.0, r["x1"] - 80.0 + 1.0, 50.0)
    return [float(x) for x in xs]


def wall_hooks(r):
    xs = np.arange(r["x0"] + 70.0, r["x1"] - 70.0 + 1.0, 60.0)
    return [float(x) for x in xs]


def sag_at(r, x):
    """The wire's sag under no load (cm), a centimetre and a half at its middle."""
    a, b = r["x0"] + T, r["x1"] - T
    u = (x - a) / (b - a)
    return 6.0 * u * (1.0 - u)


def fittings(r):
    """A room's fittings: the wire and its hooks, the wall hooks' rail, the door's frames, the floor
    grating (blast room) and the room's own kit."""
    u = U(cx(r), CY)
    x0, x1 = r["x0"] + T, r["x1"] - T          # inner faces of its side walls
    yb = Y1 - T                                # inner face of its back wall
    steel, dark, galv = "steel", "steel_dark", "galvanised"
    # The wire: eye plates on the side walls, a turnbuckle near the west end, the wire in segments
    # following its sag.
    for xw, s in ((x0, 1), (x1, -1)):
        u.box(galv, (xw + (0.0 if s > 0 else -1.2), CY - 6, WIRE_Z - 6), (xw + (1.2 if s > 0 else 0.0), CY + 6, WIRE_Z + 6))
        u.torus(steel, (xw + s * 3.2, CY, WIRE_Z), (1, 0, 0), (0, 0, 1), 1.8, 0.35)
    tb0 = x0 + 12.0
    u.cyl(dark, (tb0, CY, WIRE_Z), (tb0 + 14.0, CY, WIRE_Z), 0.9, segs=10)
    pts = [x0 + 4.6, tb0, None] + [float(v) for v in np.linspace(tb0 + 14.0, x1 - 4.6, 17)]
    for a, b in zip(pts[:-1], pts[1:]):
        if a is None or b is None:
            continue   # (through the turnbuckle)
        u.cyl(steel, (a, CY, WIRE_Z - sag_at(r, a)), (b, CY, WIRE_Z - sag_at(r, b)), 0.25, segs=8)
    for x in wire_hooks(r):
        z = WIRE_Z - sag_at(r, x)
        # An S-hook: its top loop over the wire, its bottom loop open to take a part.
        u.torus(steel, (x, CY, z - 1.6), (0, 1, 0), (0, 0, 1), 1.9, 0.3)
        u.cyl(steel, (x, CY + 1.9, z - 1.6), (x, CY - 1.9, z - HOOK_DROP + 2.0), 0.3, segs=8)
        u.torus(steel, (x, CY, z - HOOK_DROP + 2.0), (0, 1, 0), (0, 0, 1), 2.0, 0.3)
    # The wall hooks: a timber rail on the back wall, a bent steel hook out of it every 60 cm.
    u.box("crate_wood_dark", (x0 + 30.0, yb - 3.0, RAIL_Z - 7.0), (x1 - 30.0, yb + 0.0, RAIL_Z + 7.0))
    for x in wall_hooks(r):
        u.box(dark, (x - 2.5, yb - 3.6, RAIL_Z - 4.0), (x + 2.5, yb - 3.0, RAIL_Z + 4.0))
        u.cyl(dark, (x, yb - 3.6, RAIL_Z), (x, yb - 11.0, RAIL_Z + 1.5), 0.6, segs=8)
        u.cyl(dark, (x, yb - 11.0, RAIL_Z + 1.5), (x, yb - 11.5, RAIL_Z + 5.5), 0.6, segs=8)
    # The doorway: a steel frame round it on both faces of the barn's wall, a sill plate on the floor.
    d0, d1 = r["door"] - DOOR_W / 2.0, r["door"] + DOOR_W / 2.0
    for y0, y1 in ((BACK_IN - 2.0, BACK_IN), (BACK_OUT, BACK_OUT + 2.0)):
        u.box(dark, (d0 - 6.0, y0, FLOOR + 1.0), (d0, y1, FLOOR + DOOR_H + 6.0))
        u.box(dark, (d1, y0, FLOOR + 1.0), (d1 + 6.0, y1, FLOOR + DOOR_H + 6.0))
        u.box(dark, (d0 + 0.0, y0, FLOOR + DOOR_H), (d1 + 0.0, y1, FLOOR + DOOR_H + 6.0))
    u.box(steel, (d0 + 0.5, BACK_IN - 1.0, FLOOR - 0.5), (d1 - 0.5, BACK_OUT + 3.0, ROOM_FLOOR + 0.6))
    # A sign over the door, on the shed's side.
    u.box("paint_white" if r["kind"] == "paint" else "paint_yellow", (r["door"] - 40.0, BACK_IN - 2.6, FLOOR + DOOR_H + 14.0), (r["door"] + 40.0, BACK_IN - 0.4, FLOOR + DOOR_H + 34.0))
    u.box("ink_black", (r["door"] - 34.0, BACK_IN - 2.9, FLOOR + DOOR_H + 19.0), (r["door"] + 34.0, BACK_IN - 2.6, FLOOR + DOOR_H + 29.0))
    if r["kind"] == "blast":
        # A steel grating over the floor under the wire (the grit falls through), 1.5 cm proud.
        g0, g1 = x0 + 40.0, x1 - 40.0
        gy0, gy1 = CY - 110.0, CY + 110.0
        u.box(dark, (g0, gy0, ROOM_FLOOR + 0.2), (g1, gy0 + 3.0, ROOM_FLOOR + 1.8))
        u.box(dark, (g0, gy1 - 3.0, ROOM_FLOOR + 0.2), (g1, gy1, ROOM_FLOOR + 1.8))
        for x in np.arange(g0 + 6.0, g1 - 3.0, 6.0):
            u.box(dark, (x, gy0 + 3.0, ROOM_FLOOR + 0.3), (x + 0.8, gy1 - 3.0, ROOM_FLOOR + 1.7))
        # The dust extractor's grille high on the east wall.
        u.box(galv, (x1 - 2.0, CY - 40.0, 250.0), (x1, CY + 40.0, 300.0))
        for z in np.arange(254.0, 298.0, 6.0):
            u.box(dark, (x1 - 3.2, CY - 37.0, z), (x1 - 2.0, CY + 37.0, z + 2.0))
    else:
        # Strip lights in the ceiling, both sides of the wire.
        for yy in (CY - 110.0, CY + 110.0):
            u.box("plastic_white", (x0 + 60.0, yy - 7.0, ROOF[0] - 6.0), (x1 - 60.0, yy + 7.0, ROOF[0] - 0.5))
            u.box("led_white", (x0 + 62.0, yy - 5.0, ROOF[0] - 6.6), (x1 - 62.0, yy + 5.0, ROOF[0] - 6.0))
    return u.m


def blast_pot(r):
    """The blast pot by the blast room's door: a red pressure vessel on legs with its valve, gauge and
    the hose coiled on a hook by it."""
    u = U(cx(r), CY)
    px, py = r["x1"] - T - 45.0, BACK_OUT + 55.0
    for a in (0.0, 2.1, 4.2):
        lx, ly = px + 24.0 * math.cos(a), py + 24.0 * math.sin(a)
        u.cyl("steel_dark", (lx, ly, ROOM_FLOOR + 0.3), (px + 15.0 * math.cos(a), py + 15.0 * math.sin(a), 40.0), 1.6, segs=8)
    u.cyl("paint_red", (px, py, 36.0), (px, py, 112.0), 24.0, segs=28)
    u.cyl("paint_red", (px, py, 112.0), (px, py, 121.0), 15.0, segs=24)
    u.cyl("steel_dark", (px, py, 121.0), (px, py, 130.0), 7.0, segs=16)
    u.cyl("steel_dark", (px, py, 30.0), (px, py, 36.0), 9.0, segs=16)
    u.cyl("brass", (px + 23.5, py, 90.0), (px + 30.0, py, 90.0), 1.2, segs=8)
    u.cyl("chrome", (px + 30.0, py, 90.0), (px + 31.5, py, 90.0), 4.0, segs=16)
    u.cyl("rubber", (px, py - 9.0, 31.0), (px, py - 40.0, 12.0), 2.0, segs=10)
    # The hose, coiled on the east wall by it.
    for k in range(5):
        u.torus("rubber", (r["x1"] - T - 4.0 - k * 1.1, py + 70.0, 150.0 - k * 0.7), (0, 1, 0), (0, 0, 1), 26.0 - k * 1.2, 1.9, segs=24, tube=6)
    u.box("steel_dark", (r["x1"] - T - 6.0, py + 67.0, 172.0), (r["x1"] - T, py + 73.0, 178.0))
    return u.m


def paint_extractor(r):
    """The paint room's extraction: a filter wall across its east end (filter mats in a galvanised
    frame) with the fan's housing behind its top."""
    u = U(cx(r), CY)
    x1 = r["x1"] - T
    f0, f1 = CY - 170.0, CY + 170.0
    u.box("galvanised", (x1 - 12.0, f0 - 4.0, ROOM_FLOOR + 0.3), (x1 - 1.0, f0, 290.0))
    u.box("galvanised", (x1 - 12.0, f1, ROOM_FLOOR + 0.3), (x1 - 1.0, f1 + 4.0, 290.0))
    u.box("galvanised", (x1 - 12.0, f0, 286.0), (x1 - 1.0, f1, 290.0))
    u.box("galvanised", (x1 - 12.0, f0, ROOM_FLOOR + 0.3), (x1 - 1.0, f1, 30.0))
    for k, y in enumerate(np.linspace(f0, f1, 5)[:-1]):
        u.box("filter_media", (x1 - 9.0, y + 1.0, 30.0), (x1 - 4.0, y + 84.0, 286.0))
        if k:
            u.box("galvanised", (x1 - 10.0, y - 1.0, 30.0), (x1 - 3.0, y + 1.0, 286.0))
    # The fan's housing over the filters and its duct up through the roof.
    u.box("paint_grey", (x1 - 60.0, CY - 40.0, 292.0), (x1 - 13.0, CY + 40.0, 322.0))
    u.cyl("galvanised", (x1 - 36.0, CY, 322.0), (x1 - 36.0, CY, 360.0), 15.0, segs=20)
    return u.m


def models():
    out = {}
    for r in ROOMS:
        out[r["id"] + "_fittings"] = fittings(r)
    out["blast_pot"] = blast_pot(ROOMS[0])
    out["paint_extractor"] = paint_extractor(ROOMS[1])
    return out


# --- the shell, the layout, the game's data ------------------------------------------------------------

def block(label, lo, hi, skin):
    c = [round((a + b) / 2.0, 2) for a, b in zip(lo, hi)]
    s = [round(b - a, 2) for a, b in zip(lo, hi)]
    return {"label": label, "centre": c, "size": s, "skin": skin}


def back_wall():
    """The barn's back wall in pieces round the two doorways (it was one block, x -1202 .. 1202,
    z 5 .. 605)."""
    doors = sorted((r["door"] - DOOR_W / 2.0, r["door"] + DOOR_W / 2.0) for r in ROOMS)
    out, x = [], -1202.0
    for k, (d0, d1) in enumerate(doors):
        out.append(block("Barn back %d" % (2 * k), (x, BACK_IN, FLOOR), (d0, BACK_OUT, 605.0), "shed_wall"))
        out.append(block("Barn back %d" % (2 * k + 1), (d0, BACK_IN, FLOOR + DOOR_H), (d1, BACK_OUT, 605.0), "shed_wall"))
        x = d1
    out.append(block("Barn back %d" % (2 * len(doors)), (x, BACK_IN, FLOOR), (1202.0, BACK_OUT, 605.0), "shed_wall"))
    return out


def room_blocks(r):
    x0, x1, n = r["x0"], r["x1"], r["name"]
    w = r["wall_skin"]
    return [
        block(n + " floor", (x0 + 1.0, BACK_OUT - 4.0, -24.0), (x1 - 1.0, Y1 - 2.0, ROOM_FLOOR), "yard_concrete"),
        block(n + " west wall", (x0, BACK_OUT - 5.0, -25.0), (x0 + T, Y1 - 1.0, TOP), w),
        block(n + " east wall", (x1 - T, BACK_OUT - 5.0, -25.0), (x1, Y1 - 1.0, TOP), w),
        block(n + " back wall", (x0 + 2.0, Y1 - T, -26.0), (x1 - 2.0, Y1, TOP + 1.0), w),
        block(n + " roof", (x0 - 5.0, BACK_OUT - 10.0, ROOF[0]), (x1 + 5.0, Y1 + 10.0, ROOF[1]), "shed_roof"),
    ]


def layout_rooms():
    items, lights, clear, shell = [], [], [], []
    for r in ROOMS:
        n = r["name"].lower()
        items.append({"label": n, "marker": r["marker"], "at": [cx(r), CY], "yaw": 0, "size": [1, 1], "group": "structure"})
        items.append({"label": n + " fittings", "prop": r["id"] + "_fittings", "at": [cx(r), CY], "origin": True, "zo": MARK_Z,
                      "group": "structure", "overlap_ok": True, "clear_ok": True, "collide": "none"})
        if r["kind"] == "blast":
            items.append({"label": "blast pot", "prop": "blast_pot", "at": [cx(r), CY], "origin": True, "zo": MARK_Z, "group": "structure", "collide": "box"})
        else:
            items.append({"label": "paint extractor", "prop": "paint_extractor", "at": [cx(r), CY], "origin": True, "zo": MARK_Z, "group": "structure", "collide": "box"})
        for yy in (CY - 110.0, CY + 110.0):
            lights.append({"at": [cx(r), yy, 300.0], "kind": "lamp", "lumens": r["lumens"]})
        clear.append({"name": "way to the " + n, "box": [r["door"] - DOOR_W / 2.0, 1700, r["door"] + DOOR_W / 2.0, BACK_IN], "top": DOOR_H + 5.0})
        shell.extend(room_blocks(r))
    back = back_wall()
    return {
        "about": "Written by Tools/rooms/make_rooms.py: don't edit. What Tools/shed/make_layout.py adds to each shed: the blast and paint rooms behind the barn's back wall (Docs/Rooms.md). 'shell' blocks are added to the shed's shell; 'replace_shell' swaps a shell block for these; 'remove' takes a level builder's block out (the Yard's own back wall, built again here in pieces round the doors).",
        "sheds": {
            "yard": {"items": items, "lights": lights, "clear": clear, "shell": back + shell, "remove": ["Barn back"],
                     "skins_drop": ["Barn back"]},
            # (The estate's shed is the yard's again: the same fit-out, and its own shell.)
            "estate": {"items": items, "lights": lights, "clear": clear, "shell": shell, "replace_shell": {"Barn back": back}},
        },
    }


def rooms_json():
    out = []
    for r in ROOMS:
        ox, oy, oz = cx(r), CY, MARK_Z

        def loc(x, y, z):
            return [round(x - ox, 2), round(y - oy, 2), round(z - oz, 2)]
        hooks = []
        for x in wire_hooks(r):
            hooks.append({"kind": "wire", "at": loc(x, CY, WIRE_Z - sag_at(r, x) - HOOK_DROP), "out": [0, -1, 0], "kg": 45})
        for x in wall_hooks(r):
            hooks.append({"kind": "wall", "at": loc(x, Y1 - T - 10.0, RAIL_Z + 4.0), "out": [0, -1, 0], "kg": 30})
        out.append({
            "id": r["id"], "kind": r["kind"], "marker": r["marker"],
            "inside": loc(r["x0"] + T, BACK_OUT, ROOM_FLOOR) + loc(r["x1"] - T, Y1 - T, ROOF[0]),
            "door": loc(r["door"] - DOOR_W / 2.0, BACK_IN, FLOOR) + loc(r["door"] + DOOR_W / 2.0, BACK_OUT, FLOOR + DOOR_H),
            "lamp": loc(cx(r), CY, 300.0),
            "hooks": hooks,
        })
    return {"about": "Written by Tools/rooms/make_rooms.py: don't edit. The blast and paint rooms as the game reads them (Source/DeadIron/Sim/Rooms): each in its marker's frame (the actor tagged 'marker': Unreal cm from it, its yaw 0 the shed's), 'inside' and 'door' as [x0, y0, z0, x1, y1, z1], each hook's 'at' where a hung part's top goes, 'out' the way it faces, 'kg' the most it takes.",
            "rooms": out}


def main():
    check = "--check" in sys.argv
    bad = 0
    os.makedirs(MODELS_DIR, exist_ok=True)
    os.makedirs(ROOMS_DIR, exist_ok=True)
    for name, m in models().items():
        tris = m.triangles()
        z = check_coplanar(tris)
        lo, hi = tris.reshape(-1, 3).min(0), tris.reshape(-1, 3).max(0)
        path = os.path.join(MODELS_DIR, name + ".glb")
        tmp = path + ".check"
        m.write_glb(tmp if check else path, name)
        if check:
            same = os.path.exists(path) and hashlib.sha1(open(path, "rb").read()).digest() == hashlib.sha1(open(tmp, "rb").read()).digest()
            os.remove(tmp)
            if not same:
                print("%s: Data/Shed/Models/%s.glb isn't what make_rooms.py makes: run it and commit" % (name, name))
                bad += 1
        print("%-22s %6d triangles, %s to %s m, %d coplanar pairs" % (name, len(tris), np.round(lo, 2), np.round(hi, 2), z))
        bad += 1 if z else 0
    for fname, data in (("layout_rooms.json", layout_rooms()), ("rooms.json", rooms_json())):
        text = json.dumps(data, indent=1, sort_keys=True) + "\n"
        path = os.path.join(ROOMS_DIR, fname)
        if check:
            if not os.path.exists(path) or open(path).read() != text:
                print("Data/Rooms/%s isn't what make_rooms.py makes: run it and commit" % fname)
                bad += 1
        else:
            open(path, "w").write(text)
    # The shell's own check: no two blocks share a face plane facing the same way where they overlap.
    blocks = layout_rooms()["sheds"]["yard"]["shell"]
    for i, a in enumerate(blocks):
        for b in blocks[i + 1:]:
            lo_a = [c - s / 2 for c, s in zip(a["centre"], a["size"])]
            hi_a = [c + s / 2 for c, s in zip(a["centre"], a["size"])]
            lo_b = [c - s / 2 for c, s in zip(b["centre"], b["size"])]
            hi_b = [c + s / 2 for c, s in zip(b["centre"], b["size"])]
            for k in range(3):
                o = [j for j in range(3) if j != k]
                ov = all(min(hi_a[j], hi_b[j]) - max(lo_a[j], lo_b[j]) > 0.01 for j in o)
                if ov and (abs(lo_a[k] - lo_b[k]) < 0.01 or abs(hi_a[k] - hi_b[k]) < 0.01):
                    print("shell: %s and %s share a face plane (axis %d): they'd z-fight" % (a["label"], b["label"], k))
                    bad += 1
    print("make_rooms: %s" % ("FAILED" if bad else "PASS"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()

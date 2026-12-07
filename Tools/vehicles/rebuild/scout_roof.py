#!/usr/bin/env python3
"""The rebuilt Scout's roof back at Dead Iron's height: what moves with it, after the Blender build
(Tools/vehicles/rebuild/blender/scout.py; Docs/ScoutRebuild.md, Docs/VehicleRebuild.md).

    python3 Tools/vehicles/rebuild/scout_roof.py [--check]

raise_cab.py (#271) lifted the Scout's roof 18 cm over a cut at 1.55 m for the player's head; the person
chose (2 Dec 2026) to put it back and make the player smaller instead. The rebuilt roof, cab and seats are
the Blender script's; this moves what stood on the raised roof or hung from the raised screen rail, which
are Data/Vehicles/scout's upgrade meshes, writing them into Data/VehiclesRebuild/scout/parts (pivots are
kept, as the lock wants: the mesh moves in its pivot's frame):

  * upgrades on the roof: down until they stand on the new roof's top (1.951 m), each by its own lowest
    point (on the old truck they hung 5 cm over the roof slab, Data/VehiclesRebuild/_lock floatingBefore);
  * upgrades hung under the roof at the front of the cab (gauges, the heater): up against the new roof's
    inside (the old roof was a 15 cm slab, so they come down a little more than 15 cm);
  * the roll cage: its top 4 cm down, under the new roof's bows.

It also writes points.json (the roof's fitting point on the new roof) and changes.json (every change the
person asked for, with their words), then runs Tools/vehicles/rebuild/finish_vehicle.py scout for
vehicle.json. --check fails if any file this writes is not as it would write it.
"""
import argparse
import json
import os
import struct
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
OLD = os.path.join(ROOT, "Data", "Vehicles", "scout")
NEW = os.path.join(ROOT, "Data", "VehiclesRebuild", "scout")
CUT = 1.55                    # raise_cab.py's cut for the scout
ROOF_TOP = 1.951              # the rebuilt roof's top skin (blender/scout.py build_roof: 1.95)
ROOF_INSIDE = 1.9475         # the rebuilt roof's underside (its skin is 2.5 mm)
ON_ROOF = 2.10                # an upgrade whose lowest point was over this stood on the raised roof
CAGE_DOWN = 0.04              # the roll cage's top under the new roof's bows (1.916 m)

ROOF_WORDS = ("The person, 2 Dec 2026: put the Scout's roof back to its original height and make the avatar "
              "smaller with a proper seating position instead (raise_cab.py, #271, had raised it 18 cm).")
WHY = {
    "roof": ROOF_WORDS + " A thin pressed roof (Dead Iron's was a 15 cm slab); its hoops now sit on it (they hung 2 cm over it).",
    "doorL": ROOF_WORDS + " Its window frame back at the original height.",
    "doorR": ROOF_WORDS + " Its window frame back at the original height.",
    "sideL": ROOF_WORDS + " Window pillars and top rail back at the original height.",
    "sideR": ROOF_WORDS + " Window pillars and top rail back at the original height.",
    "tailgate": ROOF_WORDS + " Back at the original height.",
    "screen": ROOF_WORDS + " Back at the original height.",
    "screenFrame": ROOF_WORDS + " Back at the original height.",
    "fixtures": ROOF_WORDS + " Lowered with the roof; the six loose bars that hung in the air over the roof taken off (the person: nothing should hang in the air).",
    "fixed": ROOF_WORDS + " Dead Iron's flat seats replaced by modelled seats, the cushion 6 cm lower (0.98 m), so the player sits under the roof.",
    "engine": "The person, 2 Dec 2026: nothing should hang in the air. A pad cast on the block's left side, bolted, for the oil pump, relief valve and distributor (they were 5 cm off the block, bolted to nothing).",
    "engineDiesel": "The person, 2 Dec 2026: nothing should hang in the air. A pad cast on the block's left side, bolted, for the oil pump, relief valve and distributor (they were 5 cm off the block, bolted to nothing).",
    "shell": ROOF_WORDS + " The front seat boxes 6 cm lower (0.88 m) under the new seats.",
}

# Rebuilt at the old size, but the new detail (rivet heads, rolled edges, rims, hinges) changes the outline by a
# few square centimetres.
from scout_adds import BODY_ADDS, BODY_GROWS  # noqa: E402

DETAIL = {
    "bumper": "Rebuilt from flat plate with chamfered ends: 2 cm² less from the top.",
    "innerWingL": "Rebuilt with folded return flanges at the front and back: 4 cm² more from the side.",
    "innerWingR": "Rebuilt with folded return flanges at the front and back: 4 cm² more from the side.",
    "lampL": "Rebuilt with a rolled rim and a bolted bracket: 4 cm² more from the side and top.",
    "lampR": "Rebuilt with a rolled rim and a bolted bracket: 4 cm² more from the side and top.",
    "lid": "Rebuilt with stiffeners, rubber buffers and exposed hinges: a few cm² different from the side and front.",
    "scuttle": "Rebuilt with louvred vents and a rain lip: a few cm² different from the side.",
    "wingL": "Rebuilt from folded sheet with rivet heads along the edge: 12 cm² more from the side.",
    "wingR": "Rebuilt from folded sheet with rivet heads along the edge: 12 cm² more from the side and 2 cm² from the front.",
    "damper0": "Rebuilt as one telescopic damper (body, shroud, rubber-bushed eyes): a few cm² more from the front.",
    "damper1": "Rebuilt as one telescopic damper (body, shroud, rubber-bushed eyes): a few cm² more from the front.",
    "damper2": "Rebuilt as one telescopic damper (body, shroud, rubber-bushed eyes): a few cm² more from the front.",
    "damper3": "Rebuilt as one telescopic damper (body, shroud, rubber-bushed eyes): a few cm² more from the front.",
}


# Upgrades rebuilt in Blender with the shared kit (blender/scout.py build_upgrades, kit_upgrades.py): made there
# (on the new roof where they stand on it), not moved here; their extra surface tags and why their box changed.
DETAIL_WORDS = ("The person, 2 Dec 2026 17:49: \"I was expecting more details in everything and a more noticeable "
                "difference in materials\" (roof bar mounting clamps, roof bar raised above roof, vertical parts of roof bar "
                "for strapping onto, winch with rolled up cable, chrome edges, headlight lenses).")
BLENDER_UPGRADES = {
    "upg_roofRack": ["raw_steel", "rubber"],
    "upg_roofLampBar": ["chrome", "rubber"],
    "upg_winchElectric": [], "upg_winchUprated": [], "upg_cableLong": [], "upg_ropeSynthetic": [],
    "upg_capstan": [], "upg_spotLamps": ["chrome"], "upg_floodLamps": ["chrome"], "upg_workLamps": ["chrome"],
    "upg_rearWinch": [], "upg_oilCooler": [], "upg_rollCage": ["raw_steel"], "upg_bullbar": [],
}


# Not yet right, and said so: pieces that hung in the air on the old Scout too (the lock's floatingBefore) and
# are carried over unchanged in this first round, the chassis, running gear, engine bay and upgrades being the
# next round's. Each must come off this list as its part is rebuilt (Docs/ScoutRebuild.md "Round 2").
ROUND2 = ("Carried over unchanged from the old Scout in round 1 of the rebuild; it hung in the air there too "
          "(the lock's floatingBefore). Fixed when its part is rebuilt in round 2: Docs/ScoutRebuild.md.")
FLOATING = []                 # nothing on the Scout hangs in the air


def read_glb(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + n])
    rest = b[20 + n:]
    blen = struct.unpack("<I", rest[0:4])[0]
    return j, bytearray(rest[8:8 + blen])


def glb_bytes(j, bin_):
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    bn = bytes(bin_) + b"\0" * ((4 - len(bin_) % 4) % 4)
    total = 12 + 8 + len(js) + 8 + len(bn)
    return struct.pack("<III", 0x46546C67, 2, total) + struct.pack("<I4s", len(js), b"JSON") + js + struct.pack("<I4s", len(bn), b"BIN\0") + bn


def move_mesh(path, pivot_y, down, over=None):
    """The part's points (all, or those above `over`, design y) lowered by `down`: the new glb."""
    j, bin_ = read_glb(path)
    done = set()
    for mesh in j["meshes"]:
        for prim in mesh["primitives"]:
            ai = prim["attributes"]["POSITION"]
            if ai in done:
                continue
            done.add(ai)
            a = j["accessors"][ai]
            bv = j["bufferViews"][a["bufferView"]]
            off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
            assert bv.get("byteStride", 12) == 12
            p = np.frombuffer(bytes(bin_), dtype=np.float32, count=a["count"] * 3, offset=off).reshape(-1, 3).copy()
            if over is None:
                p[:, 1] -= down
            else:
                p[p[:, 1] + pivot_y > over, 1] -= down
            bin_[off:off + p.nbytes] = p.astype(np.float32).tobytes()
            a["min"] = [float(v) for v in p.min(axis=0)]
            a["max"] = [float(v) for v in p.max(axis=0)]
    for node in j["nodes"]:
        assert not any(k in node for k in ("rotation", "scale", "matrix")) and not any(node.get("translation") or [0])
    return glb_bytes(j, bin_)


def make():
    """{path relative to Data/VehiclesRebuild/scout: bytes}, and the roof's drop."""
    v = json.load(open(os.path.join(OLD, "vehicle.json")))
    out = {}
    allow = [{"part": p, "fields": ["bounds", "outline"], "why": w} for p, w in WHY.items()]
    allow += [{"part": p, "fields": ["outline"], "why": w} for p, w in DETAIL.items()]
    roof_drop = None
    for p in v["parts"]:
        pid, lo = p["id"], p["bounds"]["min"][1]
        if not p.get("upgrade") and not pid.startswith("upg_"):
            continue
        path = os.path.join(OLD, p["file"])
        if pid in BLENDER_UPGRADES:
            allow.append({"part": pid, "fields": ["bounds", "outline"],
                          "why": DETAIL_WORDS + " Rebuilt with the shared kit, standing on what it bolts to" +
                          (" (and down on the new roof)." if lo >= ON_ROOF else ".")})
            continue
        if lo >= ON_ROOF:
            down = round(lo - ROOF_TOP, 4)
            roof_drop = down if roof_drop is None else min(roof_drop, down)
            out["parts/%s.glb" % pid] = move_mesh(path, p["pivot"][1], down)
            allow.append({"part": pid, "fields": ["bounds", "outline"], "why": ROOF_WORDS + " It stands on the roof, so it comes down with it, onto the roof's top (it hung %d cm over the old one)." % round((lo - 2.13) * 100)})
        elif lo >= CUT:
            down = round(p["bounds"]["max"][1] - ROOF_INSIDE, 4)
            out["parts/%s.glb" % pid] = move_mesh(path, p["pivot"][1], down)
            allow.append({"part": pid, "fields": ["bounds", "outline"], "why": ROOF_WORDS + " It hangs under the roof at the front of the cab, so it comes up under the new roof's inside (%d cm lower)." % round(down * 100)})
        elif pid == "upg_rollCage":
            out["parts/%s.glb" % pid] = move_mesh(path, p["pivot"][1], CAGE_DOWN, over=CUT)
            allow.append({"part": pid, "fields": ["bounds", "outline"], "why": ROOF_WORDS + " Its top 4 cm lower, under the new roof's bows."})
    pts = json.load(open(os.path.join(OLD, "points.json")))
    for q in pts["points"]:
        if q["at"][1] >= ON_ROOF:
            q["at"][1] = ROOF_TOP
    pts["source"] = "Tools/vehicles/rebuild/scout_roof.py, from Data/Vehicles/scout/points.json (Tools/vehicle_upgrades/upgrades.py)"
    out["points.json"] = (json.dumps(pts, indent=1) + "\n").encode()
    allow.append({"part": "_truck", "fields": ["points", "outline"], "why": ROOF_WORDS + " The roof's fitting point is on the new roof's top."})
    adds = [{"part": pid, "tag": t, "why": DETAIL_WORDS} for pid, ts in list(BLENDER_UPGRADES.items()) + list(BODY_ADDS.items()) for t in ts]
    allow += [{"part": pid, "fields": ["bounds", "outline"], "why": "detail (the person, 2 Dec 17:49): seals, bezels, wipers, washer jets, handles, steps, over-riders."} for pid in BODY_GROWS]
    # The spare wheel (Tools/vehicles/spare_wheel.py): a part of its own that goes on as a road wheel.
    SPARE = "The person, 7 Dec 2026 (build 26): \"The rear wheel on the back door of the Lochaber Scout should be removable and fit to the wheels in case of a puncture\"."
    allow.append({"part": "spareWheel", "fields": ["added"], "why": SPARE + " Taken out of the tail door as a part of its own, on the door's carrier."})
    allow.append({"part": "_truck", "fields": ["upgradeAllowanceKg"], "why": SPARE + " The spare is a part of its own now, so what it may carry in upgrades is counted afresh (304 to 320 kg)."})
    allow += [{"part": w, "fields": ["swap"], "why": SPARE + " The four road wheels and the spare go in one another's places."} for w in ("wheel0", "wheel1", "wheel2", "wheel3")]
    allow += [{"part": w, "fields": ["outline"], "why": "The person, 7 Dec 2026 (build 26): \"make the wheels smaller again as they were previously\": the rim back to Dead Iron's 0.21 m, a deeper tyre wall."} for w in ("wheel0", "wheel1", "wheel2", "wheel3", "spareWheel")]
    # Parts carried over with their old mesh refined (blender/kit_refine.py): round pieces turned truly round,
    # plates chamfered. Their boxes and outlines move by millimetres.
    named = {e["part"] for e in allow}
    for p in v["parts"]:
        f = p.get("file")
        new = os.path.join(NEW, f) if f else None
        if f and p["id"] not in named and "parts/%s.glb" % p["id"] not in out and os.path.exists(new) \
                and open(new, "rb").read() != open(os.path.join(OLD, f), "rb").read():
            allow.append({"part": p["id"], "fields": ["bounds", "outline"],
                          "why": "detail (the person, 2 Dec 17:49: \"more circular (not with edges)\"): the old mesh refined, its round pieces truly round and its plates chamfered."})
    # (Today's tail door lost its spare's tyre and rim to the spare wheel part; the rebuilt door keeps its seal
    # rubber and the carrier's steel studs.)
    adds += [{"part": "tailgate", "tag": t, "why": SPARE + " The door's own rubber seal and the carrier's steel studs."} for t in ("raw_steel", "rubber")]
    out["changes.json"] = (json.dumps({"kind": "scout", "allow": allow, "addSurfaces": adds, "floating": FLOATING}, indent=1) + "\n").encode()
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    files = make()
    if a.check:
        bad = [rel for rel, data in sorted(files.items()) if not os.path.exists(os.path.join(NEW, rel)) or open(os.path.join(NEW, rel), "rb").read() != data]
        if bad:
            sys.exit("Data/VehiclesRebuild/scout not as Tools/vehicles/rebuild/scout_roof.py writes it: " + ", ".join(bad))
        print("scout roof: %d files as written" % len(files))
        return
    for rel, data in files.items():
        path = os.path.join(NEW, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as fh:
            fh.write(data)
    print("scout roof: %d files written" % len(files))
    # (finish_vehicle copies across every old mesh with no new one; drop the copies a last run made, so its
    # count of new and old meshes is true.)
    for f in os.listdir(os.path.join(NEW, "parts")):
        old = os.path.join(OLD, "parts", f)
        if os.path.exists(old) and open(old, "rb").read() == open(os.path.join(NEW, "parts", f), "rb").read():
            os.remove(os.path.join(NEW, "parts", f))
    subprocess.run([sys.executable, os.path.join(HERE, "finish_vehicle.py"), "scout"], check=True)


if __name__ == "__main__":
    main()

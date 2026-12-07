#!/usr/bin/env python3
"""Self-test of the rebuild checks (CI): a copy of the Scout (the Blender rebuild) passes; the same copy with a part moved,
a surface tag changed, a panel reshaped or a part gone fails; a mirror made rectangular passes (the
person's fleet-wide change); and the floating check finds a box 3 cm off another and not one touching.

    python3 Tools/vehicles/rebuild/test_check_rebuild.py
"""
import json
import os
import shutil
import struct
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
TMP = tempfile.mkdtemp(prefix="rebuild_test_")
os.environ["DI_REBUILD_DIR"] = TMP

import check_rebuild as cr  # noqa: E402
import floating  # noqa: E402
from meshes import VEH, Mesh, read_glb  # noqa: E402

KIND = "scout"
fails = []


def write_glb(path, j, bin_):
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    bn = bytes(bin_) + b"\0" * ((4 - len(bin_) % 4) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(bn)))
        f.write(struct.pack("<I4s", len(js), b"JSON") + js)
        f.write(struct.pack("<I4s", len(bn), b"BIN\0") + bn)


def scale_mesh(path, s):
    """Scale every position of a .glb about its origin by s (x, y, z)."""
    j, bin_ = read_glb(path)
    bin_ = bytearray(bin_)
    for mesh in j["meshes"]:
        for prim in mesh["primitives"]:
            a = j["accessors"][prim["attributes"]["POSITION"]]
            bv = j["bufferViews"][a["bufferView"]]
            off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
            P = np.frombuffer(bytes(bin_[off:off + a["count"] * 12]), dtype=np.float32).reshape(-1, 3) * np.array(s, dtype=np.float32)
            bin_[off:off + a["count"] * 12] = P.astype(np.float32).tobytes()
            a["min"] = P.min(0).tolist()
            a["max"] = P.max(0).tolist()
    write_glb(path, j, bin_)


def fresh():
    d = os.path.join(TMP, KIND)
    shutil.rmtree(d, ignore_errors=True)
    shutil.copytree(os.path.join(VEH, KIND), d, ignore=shutil.ignore_patterns("*_assembled.glb"))
    return d


def edit_vehicle(d, fn):
    p = os.path.join(d, "vehicle.json")
    v = json.load(open(p))
    fn(v)
    json.dump(v, open(p, "w"))


def part(v, pid):
    return next(p for p in v["parts"] if p["id"] == pid)


def expect(name, ok, bad):
    print("%-58s %s" % (name, "ok" if ok else "WRONG"))
    if not ok:
        fails.append(name)
        for b in bad[:6]:
            print("    " + b)


def run(name, want_pass, word=None):
    bad = cr.check_kind(KIND, do_floating=False)
    ok = (not bad) if want_pass else (bool(bad) and (word is None or any(word in b for b in bad)))
    expect(name, ok, bad)


fresh()
run("a copy of the old Scout passes", True)

d = fresh()
edit_vehicle(d, lambda v: part(v, "doorL")["pivot"].__setitem__(1, part(v, "doorL")["pivot"][1] + 0.02))
run("a door's pivot moved 2 cm fails", False, "pivot")

d = fresh()
edit_vehicle(d, lambda v: part(v, "bumper")["surfaces"][0].__setitem__("tag", "raw_steel"))
run("a surface tag changed fails", False, "tags")

d = fresh()
edit_vehicle(d, lambda v: part(v, "doorL").__setitem__("mass", part(v, "doorL")["mass"] + 5))
run("a door 5 kg heavier fails", False, "mass")

d = fresh()
edit_vehicle(d, lambda v: v["parts"].remove(part(v, "grille")))
run("a part gone fails", False, "gone")

d = fresh()
scale_mesh(os.path.join(d, "parts", "doorL.glb"), (1.0, 1.06, 1.0))
run("a door's mesh 6% taller (vehicle.json not told) fails", False, "box")

def disallow(d, pid):
    """The Scout is the rebuild now, with its own allowed changes: take a part's out, as if it never had them."""
    for f in ("changes.json", "refined.json"):
        fp = os.path.join(d, f)
        if os.path.exists(fp):
            c = json.load(open(fp))
            c["allow"] = [a for a in c.get("allow", []) if a.get("part") != pid]
            json.dump(c, open(fp, "w"))


d = fresh()
disallow(d, "doorL")
scale_mesh(os.path.join(d, "parts", "doorL.glb"), (1.0, 1.06, 1.0))
def grow(v):
    b = part(v, "doorL")["bounds"]
    pv = part(v, "doorL")["pivot"]
    b["min"][1] = pv[1] + (b["min"][1] - pv[1]) * 1.06
    b["max"][1] = pv[1] + (b["max"][1] - pv[1]) * 1.06
edit_vehicle(d, grow)
run("a door 6% taller, bounds updated, fails on bounds/outline", False, "outline")

d = fresh()
with open(os.path.join(d, "changes.json"), "w") as f:
    json.dump({"allow": [{"part": "doorL", "fields": ["pivot"]}]}, f)
try:
    cr.check_kind(KIND, do_floating=False)
    expect("an allowed change without a why is refused", False, ["no error"])
except SystemExit:
    expect("an allowed change without a why is refused", True, [])

d = fresh()
mp = os.path.join(d, "parts", "mirrorL.glb")
scale_mesh(mp, (1.0, 0.7, 1.4))
def mirror(v):
    from meshes import load_mesh
    m = load_mesh(mp)
    p = part(v, "mirrorL")
    p["bounds"] = {"min": (m.V.min(0) + p["pivot"]).tolist(), "max": (m.V.max(0) + p["pivot"]).tolist()}
edit_vehicle(d, mirror)
run("a mirror reshaped (rectangular, fleet change) passes", True)

# Floating: two 10 cm boxes, 3 cm apart then touching.
def box(c, s=0.1):
    c = np.array(c, dtype=float)
    V = np.array([[x, y, z] for x in (0, s) for y in (0, s) for z in (0, s)]) + c
    F = np.array([[0, 1, 3], [0, 3, 2], [4, 6, 7], [4, 7, 5], [0, 4, 5], [0, 5, 1],
                  [2, 3, 7], [2, 7, 6], [0, 2, 6], [0, 6, 4], [1, 5, 7], [1, 7, 3]])
    return V, F

def pm_of(*boxes):
    out = []
    for i, b in enumerate(boxes):
        V, F = box(*b)
        out.append(({"id": "p%d" % i, "pivot": [0, 0, 0]}, Mesh(V, F, np.array(["paint"] * len(F), dtype=object), ["paint"])))
    return out

big = ([0, 0, 0], 1.0)
g, _ = floating.check(pm_of(big, ([0.2, 1.03, 0.2],)))
expect("a box 3 cm above a plate hangs in the air", len(g) == 1, [str(g)])
g, _ = floating.check(pm_of(big, ([0.2, 1.002, 0.2],)))
expect("a box 2 mm above a plate (a part's gap) is on", len(g) == 0, [str(g)])
g, _ = floating.check(pm_of(big, ([0.4, 0.4, 0.4],)))
expect("a box set inside another is on", len(g) == 0, [str(g)])
g, _ = floating.check(pm_of(big, ([0.95, 0.5, 0.2], 0.1), ([1.05, 0.5, 0.2], 0.1)))
expect("a chain of touching boxes is on", len(g) == 0, [str(g)])

shutil.rmtree(TMP, ignore_errors=True)
print("FAILED: %d" % len(fails) if fails else "all rebuild check self-tests pass")
sys.exit(1 if fails else 0)

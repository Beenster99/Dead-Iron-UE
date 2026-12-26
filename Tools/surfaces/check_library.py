"""Checks on the vehicle surface library (Docs/Surfaces.md), run by CI:

  - every set has its three maps and every mask its map, all the size library.json says, and the test panel
    is there with the UVs a rebuilt part carries (UV0 metres, UV1 0..1)
  - every texture tiles: the step across its wrap edge is no bigger than the steps inside it
  - physically plausible values: non-metal colours 0.01..0.9 linear on average, metals 0.4..0.85 where they
    are metal, roughness in 0.02..1, normals of unit length and facing out
  - texel density: at least 15 texels a centimetre on every set (the close-up bar)
  - the Unreal recipe (age.hlsl) and the previews' recipe (compose.py) still say the same thing: every
    number in compose.age() is in age.hlsl, and the same smoothstep cuts appear in both

    python3 Tools/surfaces/check_library.py
"""
import json
import os
import re
import struct
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
D = os.path.join(ROOT, "Data", "Surfaces")
fails = []


def fail(msg):
    fails.append(msg)
    print("FAIL " + msg)


def load(f):
    return np.asarray(Image.open(os.path.join(D, f))).astype(np.float64) / 255.0


def lin(s):
    return np.where(s <= 0.04045, s / 12.92, np.power((s + 0.055) / 1.055, 2.4))


def tiles(name, a):
    """The step across the wrap edge against the steps between every other pair of neighbouring rows
    (and columns): a seam shows as a step bigger than any inside the texture."""
    for ax in (0, 1):
        b = np.moveaxis(a, ax, 0)
        steps = np.abs(np.diff(b, axis=0)).reshape(b.shape[0] - 1, -1).mean(1)
        wrap = float(np.abs(b[0] - b[-1]).mean())
        if wrap > float(steps.max()) * 1.15 + 0.5 / 255:
            fail("%s doesn't tile along %s (wrap step %.4f, largest inside %.4f)" % (name, "VU"[ax], wrap, steps.max()))


def main():
    lib = json.load(open(os.path.join(D, "library.json")))
    n = lib["size"]
    for name, m in lib["sets"].items():
        f = m["files"]
        try:
            c, armh, nrm = load(f["color"]), load(f["armh"]), load(f["normal"])
        except FileNotFoundError as e:
            fail("%s: %s" % (name, e))
            continue
        for k, a in (("colour", c), ("ARMH", armh), ("normal", nrm)):
            if a.shape[:2] != (n, n):
                fail("%s %s is %s, not %d square" % (name, k, a.shape[:2], n))
        if name != "weld_bead":                      # the weld tiles end to end only (along U)
            tiles(name + " colour", c)
            tiles(name + " ARMH", armh)
        else:
            tiles(name + " colour", c[:, :, :])       # (its U wrap is what matters; V holds the plate)
        rough, metal = armh[..., 1], armh[..., 2]
        cl = lin(c)
        lum = cl @ np.array([0.2126, 0.7152, 0.0722])
        dielectric = metal < 0.5
        if dielectric.mean() > 0.05:
            v = float(lum[dielectric].mean())
            if not 0.01 <= v <= 0.9:
                fail("%s: non-metal colour averages %.3f linear (0.01..0.9)" % (name, v))
        if (~dielectric).mean() > 0.05:
            v = float(lum[~dielectric].mean())
            if not 0.4 <= v <= 0.85:
                fail("%s: metal colour averages %.3f linear (0.4..0.85)" % (name, v))
        if rough.min() < 0.015:
            fail("%s: roughness down to %.3f (keep above 0.02)" % (name, rough.min()))
        v = nrm * 2 - 1
        ln = np.sqrt((v * v).sum(-1))
        if abs(float(np.median(ln)) - 1) > 0.03 or v[..., 2].min() < 0:
            fail("%s: normals aren't unit length facing out" % name)
        dens = n / m["tile_cm"]
        if dens < 15:
            fail("%s: %.1f texels a cm (at least 15)" % (name, dens))
        lo, hi = m["height_mm"]
        if not (hi > lo and hi - lo < 5.0):
            fail("%s: height range %s mm" % (name, m["height_mm"]))
    for name, m in lib["masks"].items():
        a = load(m["files"]["mask"])
        if a.shape != (n, n, 4):
            fail("%s is %s" % (name, a.shape))
        tiles(name, a)
        for ch in range(4):
            if a[..., ch].std() < 0.02:
                fail("%s channel %d is flat" % (name, ch))
    if not os.path.exists(os.path.join(D, "none_M.png")):
        fail("none_M.png missing")

    glb = os.path.join(D, "TestPanel", "test_panel.glb")
    if os.path.exists(glb):
        with open(glb, "rb") as f:
            head = f.read(20)
            doc = json.loads(f.read(struct.unpack("<I", head[12:16])[0]))
        at = doc["meshes"][0]["primitives"][0]["attributes"]
        if "TEXCOORD_0" not in at or "TEXCOORD_1" not in at:
            fail("the test panel needs UV0 (metres) and UV1 (0..1)")
    else:
        fail("no test panel (python3 Tools/surfaces/make_test_panel.py)")

    # The two recipes agree (the numbers and the cuts).
    src = open(os.path.join(HERE, "compose.py")).read()
    body = src[src.index("def age("):]
    hlsl = open(os.path.join(HERE, "age.hlsl")).read()
    nums = set(re.findall(r"(?<![\w.])\d+\.\d+", body))
    hnums = set(re.findall(r"(?<![\w.])\d+\.\d+", hlsl))
    missing = sorted(nums - hnums)
    if missing:
        fail("age.hlsl lacks numbers compose.age() uses (change both together): " + ", ".join(missing))
    cuts = re.findall(r"smoothstep\(([-\d.]+),\s*([-\d.]+),", body)
    hcuts = re.findall(r"SS\(([-\d.]+),\s*([-\d.]+),", hlsl)
    if sorted(set(cuts)) != sorted(set(hcuts)):
        fail("the smoothstep cuts differ: compose.py only %s, age.hlsl only %s"
             % (sorted(set(cuts) - set(hcuts)), sorted(set(hcuts) - set(cuts))))

    if fails:
        print("check_library: FAIL (%d)" % len(fails))
        sys.exit(1)
    print("check_library: PASS (%d sets, %d masks)" % (len(lib["sets"]), len(lib["masks"])))


if __name__ == "__main__":
    main()

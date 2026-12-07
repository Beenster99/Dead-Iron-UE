#!/usr/bin/env python3
"""The ground's colours are a real ground's (Docs/Map.md "The ground's colours"): fails (exit 1) if not.

    python3 -I Tools/map/check_ground_look.py [--textures build/map/textures]

Every ground layer in Tools/map/textures.json (and the far hills') must give its mean colour on screen as
'albedo' (linear RGB, before light), which the ground's material holds each scan to (ue_build_estate.py
ground_layers: the scan over its own smallest mip, times the albedo), and that albedo must be what real
ground is: 6% to 30% bright, not orange (red over green at most 1.35), not darker than the bog.
0.9.0 drew its moor at 5% and its bog at 3% (a dark navy hillside through the haze) and the forest floor
as a bright orange soil (red 1.8 x green): that is what this stops. The vegetated layers (grass, moor, peat,
forest floor) must also be matt: a 'rough' range whose low end is 0.7 or more (build 23's grass, painted
from a wet grass scan, shone and mirrored the tree line, and the far hills read pale at a low angle).

With the scans downloaded (Tools/map/fetch_textures.py) it also prints each scan's own mean and the factor
the material puts on it, and fails a scan that would need more than 8 x or less than 1/8 (one that can't
be made to look right by scaling: a wrong download, a normal map in the colour's place).
Run by CI (Map job), by Tools/map/ue_build_estate.py before it builds a material, and by bake.py.
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

LUM = (0.2126, 0.7152, 0.0722)
MIN_LUM, MAX_LUM = 0.06, 0.30
MAX_RED_OVER_GREEN = 1.35
MAX_FACTOR = 8.0
MIN_MATT = 0.7          # the vegetated layers' least roughness: grass and heather never mirror the sky
VEGETATED = (0, 1, 2, 3)   # grass, moor, peat, forest floor


def lum(c):
    return sum(a * b for a, b in zip(c, LUM))


def scan_mean(path):
    """The scan's mean colour, linear RGB (None without Pillow or the file)."""
    try:
        from PIL import Image
    except ImportError:
        return None
    if not os.path.exists(path):
        return None
    im = Image.open(path).convert("RGB").resize((64, 64))
    b = im.tobytes()
    px = [b[k:k + 3] for k in range(0, len(b), 3)]

    def lin(v):
        v /= 255.0
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    n = float(len(px))
    return [sum(lin(p[k]) for p in px) / n for k in range(3)]


def check(spec_path=None, textures=None, out=print):
    """[] when the ground's colours are right, else what is wrong (each a line)."""
    spec = json.load(open(spec_path or os.path.join(HERE, "textures.json")))["roles"]
    textures = textures or os.path.join(REPO, "build", "map", "textures")
    bad = []
    for role, r in sorted(spec.items(), key=lambda kv: kv[1].get("layer", 99)):
        if r.get("layer", -1) < 0 and role != "far":
            continue
        a = r.get("albedo")
        if not (isinstance(a, list) and len(a) == 3 and all(isinstance(v, (int, float)) and v > 0 for v in a)):
            bad.append("%s: no albedo (its mean colour on screen, linear RGB)" % role)
            continue
        line = "%-7s albedo %.3f %.3f %.3f, %4.1f%% bright" % (role, a[0], a[1], a[2], 100 * lum(a))
        if not MIN_LUM <= lum(a) <= MAX_LUM:
            bad.append("%s: %.1f%% bright (real ground is %d%% to %d%%)" % (role, 100 * lum(a), 100 * MIN_LUM, 100 * MAX_LUM))
        if a[0] / a[1] > MAX_RED_OVER_GREEN:
            bad.append("%s: orange (red %.2f x green, at most %.2f)" % (role, a[0] / a[1], MAX_RED_OVER_GREEN))
        m = scan_mean(os.path.join(textures, r["id"], "color.jpg"))
        if m:
            f = [a[k] / max(m[k], 1e-4) for k in range(3)]
            line += "; scan %s %.3f %.3f %.3f, x %.2f %.2f %.2f" % (r["id"], m[0], m[1], m[2], f[0], f[1], f[2])
            if max(f) > MAX_FACTOR or min(f) < 1.0 / MAX_FACTOR:
                bad.append("%s: the scan %s is too far from its albedo to scale (x %.2f..%.2f)" % (role, r["id"], min(f), max(f)))
        if r.get("layer", -1) in VEGETATED:
            rr = r.get("rough")
            if not (isinstance(rr, list) and len(rr) == 2 and MIN_MATT <= rr[0] <= rr[1] <= 1.0):
                bad.append("%s: no matt 'rough' range [lo, hi] with lo at least %.1f (a vegetated layer shines: build 23's"
                           " grass mirrored the tree line)" % (role, MIN_MATT))
            else:
                line += ", rough %.2f..%.2f" % (rr[0], rr[1])
        out("  " + line)
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--spec", default=os.path.join(HERE, "textures.json"))
    ap.add_argument("--textures", default=os.path.join(REPO, "build", "map", "textures"))
    a = ap.parse_args()
    print("ground look: the layers' colours (Tools/map/textures.json)")
    bad = check(a.spec, a.textures)
    for b in bad:
        print("  BAD " + b)
    print("GROUND LOOK: " + ("PASS" if not bad else "FAILED"))
    return 0 if not bad else 1


if __name__ == "__main__":
    sys.exit(main())

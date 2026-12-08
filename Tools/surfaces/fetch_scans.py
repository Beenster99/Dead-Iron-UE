#!/usr/bin/env python3
"""The vehicle surface library's scanned sets (Tools/surfaces/scans.json, Docs/Surfaces.md 'Scanned sets').

Fetches each listed Poly Haven photoscan (CC0) at scans.json's resolution into build/surfaces/download/<id>/,
turns it into the library's own form in build/surfaces/scanned/ (<set>_C.png sRGB, <set>_N.png DirectX,
<set>_ARMH.png linear: AO, roughness, metallic, height), and writes build/surfaces/library.json: Data/Surfaces'
library.json with those sets pointing at the scans (paths from the repo root) at the scan's real size.
Nothing it writes is committed. The Unreal builders (Tools/surfaces/ue_build_surfaces.py,
Tools/ue_build_workshop.py, Tools/ue_build_vehicle_materials.py) read build/surfaces/library.json when it is
there, Data/Surfaces/library.json when not, so a PC without the scans still builds (generated look).

    python -I Tools/surfaces/fetch_scans.py            fetch what's missing and convert (safe to run again)
    python -I Tools/surfaces/fetch_scans.py --list     what it would fetch, and how big
    python -I Tools/surfaces/fetch_scans.py --res 1k   smaller, for a quick look (the cloud's previews)

Needs numpy and Pillow (the PC's map-baker Python has both: Tools/release/package.ps1).
"""
import argparse
import json
import os
import sys
import urllib.request

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
DATA = os.path.join(ROOT, "Data", "Surfaces")
BUILD = os.path.join(ROOT, "build", "surfaces")
DOWN = os.path.join(BUILD, "download")
OUT = os.path.join(BUILD, "scanned")
UA = {"User-Agent": "DeadIronUE-texture-fetch/1.0"}
# Poly Haven's map names -> ours. arm is AO, roughness, metal; nor_dx is DirectX (Unreal's).
MAPS = {"Diffuse": "diff", "nor_dx": "nor_dx", "arm": "arm", "Displacement": "disp"}
FORMAT = {"diff": "jpg", "nor_dx": "png", "arm": "png", "disp": "png"}
Image.MAX_IMAGE_PIXELS = None


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=300) as r:
        return r.read()


def plan(asset, res):
    f = json.loads(get("https://api.polyhaven.com/files/" + asset))
    out = []
    for key, name in MAPS.items():
        by = f.get(key, {})
        r = by.get(res) or by.get("4k") or by.get("2k")
        fmt = FORMAT[name]
        if not r or fmt not in r:
            raise RuntimeError("%s has no %s map at %s" % (asset, key, res))
        out.append((r[fmt]["url"], os.path.join(DOWN, res, asset, "%s.%s" % (name, fmt)), r[fmt]["size"]))
    return out


def save(url, path, size):
    if os.path.exists(path) and os.path.getsize(path) == size:
        return 0
    os.makedirs(os.path.dirname(path), exist_ok=True)
    data = get(url)
    with open(path + ".part", "wb") as fh:
        fh.write(data)
    os.replace(path + ".part", path)
    return len(data)


# --- conversion ----------------------------------------------------------------------------------------

def square(im, n=None):
    """A scan as a square of n (its shorter side when not given): some come a texel off (hessian_380's
    4k diffuse is 4095 x 4096), and everything here assumes one size both ways. A power of two, so Unreal
    gives it mips and streams it."""
    n = n or 2 ** int(round(np.log2(min(im.size))))
    return im if im.size == (n, n) else im.resize((n, n), Image.LANCZOS)


def load(path, mode, n=None):
    return np.asarray(square(Image.open(path).convert(mode), n), dtype=np.float32) / 255.0


def load16(path, n):
    """A PNG as floats 0..1 at n x n, keeping 16 bits where it has them (Pillow reads 16-bit RGB as 8)."""
    im = Image.open(path)
    if im.mode.startswith("I"):
        im = square(im.convert("F"), n)
        return np.asarray(im, dtype=np.float32) / 65535.0
    return np.asarray(square(im.convert("RGB" if im.mode not in ("L",) else "L"), n), dtype=np.float32) / 255.0


def srgb_to_lin(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lin_to_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def lum(c):
    return c[..., 0] * 0.2126 + c[..., 1] * 0.7152 + c[..., 2] * 0.0722


def low_pass_ratio(x, size):
    """x over its own large-scale average (a box blur a sixth of the tile wide, wrapped), so a scan's
    uneven lighting and big blotches don't paint the same patch on every repeat; its detail stays."""
    k = max(3, size // 6)
    pad = np.pad(x, k, mode="wrap")
    c = np.cumsum(np.cumsum(pad, 0), 1)
    c = np.pad(c, ((1, 0), (1, 0)))
    n = x.shape[0]
    s = c[2 * k + 1:2 * k + 1 + n, 2 * k + 1:2 * k + 1 + n] - c[:n, 2 * k + 1:2 * k + 1 + n] \
        - c[2 * k + 1:2 * k + 1 + n, :n] + c[:n, :n]
    avg = s / float((2 * k + 1) ** 2)
    return x / np.maximum(avg, 1e-4)


def generated_stats(meta):
    """The generated set's mean linear colour, roughness and metallic (what the recipe is tuned to)."""
    c = srgb_to_lin(load(os.path.join(DATA, meta["files"]["color"]), "RGB"))
    a = load(os.path.join(DATA, meta["files"]["armh"]), "RGBA")
    return c.reshape(-1, 3).mean(0), float(a[..., 1].mean()), float(a[..., 2].mean())


def convert(name, spec, meta, res):
    src = os.path.join(DOWN, res, spec["ph"])
    want_c, want_r, want_m = generated_stats(meta)
    diff = srgb_to_lin(load(os.path.join(src, "diff.jpg"), "RGB"))
    n = diff.shape[0]   # (every other map is brought to this size)
    if spec["colour"] == "luma":
        l = lum(diff)
        l = low_pass_ratio(l, n) ** spec.get("contrast", 1.0)
        l = l / l.mean()
        col = want_c[None, None, :] * l[..., None]
    else:
        if spec.get("warm_only"):
            # (Flecks of some other truck's blue paint in a rust scan: only rust's own warm hues kept, the
            # rest given the scan's mean hue at their own lightness. This truck's paint is the recipe's.)
            l = lum(diff)[..., None]
            hue = diff / np.maximum(l, 1e-4)
            mean_hue = hue.reshape(-1, 3).mean(0)
            cool = np.clip((hue[..., 2:3] - hue[..., 0:1]) * 4.0 + 0.5, 0.0, 1.0)
            diff = l * (hue * (1.0 - cool) + mean_hue[None, None, :] * cool)
        col = diff * (lum(want_c[None, None, :]) / max(lum(diff).mean(), 1e-4))
    arm = load16(os.path.join(src, "arm.png"), n)
    if arm.ndim == 2:
        arm = np.repeat(arm[..., None], 3, -1)
    rough = arm[..., 1] * (want_r / max(float(arm[..., 1].mean()), 1e-4))
    rough = np.clip(rough, 0.05, 1.0)
    ao = arm[..., 0]
    disp = load16(os.path.join(src, "disp.png"), n)
    if disp.ndim == 3:
        disp = disp[..., 0]
    lo, hi = np.percentile(disp, 0.5), np.percentile(disp, 99.5)
    height = np.clip((disp - lo) / max(hi - lo, 1e-4), 0.0, 1.0)
    nrm = load16(os.path.join(src, "nor_dx.png"), n)
    rot = spec.get("rotate", 0) // 90
    out = {}
    c8 = (lin_to_srgb(col) * 255.0 + 0.5).astype(np.uint8)
    armh = np.stack([ao, rough, np.full_like(ao, want_m), height], -1)
    a8 = (np.clip(armh, 0, 1) * 255.0 + 0.5).astype(np.uint8)
    n8 = (np.clip(nrm[..., :3], 0, 1) * 255.0 + 0.5).astype(np.uint8)
    if rot:
        c8, a8, n8 = (np.rot90(x, rot) for x in (c8, a8, n8))
        # (Turning the picture turns its normals' x and y with it.)
        x = n8[..., 0].astype(np.int16) - 128
        y = n8[..., 1].astype(np.int16) - 128
        for _ in range(rot % 4):
            x, y = -y, x
        n8 = np.stack([np.clip(x + 128, 0, 255), np.clip(y + 128, 0, 255), n8[..., 2]], -1).astype(np.uint8)
    os.makedirs(OUT, exist_ok=True)
    for suffix, arr, mode in (("C", c8, "RGB"), ("N", n8, "RGB"), ("ARMH", a8, "RGBA")):
        f = os.path.join(OUT, "%s_%s.png" % (name, suffix))
        Image.fromarray(np.ascontiguousarray(arr), mode).save(f + ".part.png", "PNG", compress_level=6)
        os.replace(f + ".part.png", f)
        out[suffix] = os.path.relpath(f, ROOT).replace(os.sep, "/")
    return out, n


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--res", default=None)
    args = ap.parse_args()
    scans = json.load(open(os.path.join(HERE, "scans.json")))
    res = args.res or scans["res"]
    lib = json.load(open(os.path.join(DATA, "library.json")))
    failed, done = [], []
    for name, spec in scans["sets"].items():
        try:
            p = plan(spec["ph"], res)
        except Exception as e:  # noqa: BLE001 - one failed lookup is reported, the rest go on
            print("  %s (%s): lookup FAILED (%s)" % (name, spec["ph"], e))
            failed.append(name)
            continue
        if args.list:
            print("%-16s %-20s %6.1f MB" % (name, spec["ph"], sum(x[2] for x in p) / 1e6))
            continue
        try:
            got = sum(save(*x) for x in p)
            files, n = convert(name, spec, lib["sets"][name], res)
        except Exception as e:  # noqa: BLE001
            print("  %s (%s): FAILED (%s)" % (name, spec["ph"], e))
            failed.append(name)
            continue
        meta = lib["sets"][name]
        meta["files"] = {"color": files["C"], "normal": files["N"], "armh": files["ARMH"]}
        meta["tile_cm"] = spec["tile_cm"]
        meta["what"] = spec["what"]
        meta["scan"] = {"source": "Poly Haven (CC0)", "id": spec["ph"], "texels": n}
        done.append(name)
        print("%-16s %-20s %d px over %d cm (%.0f texels a cm)%s" % (
            name, spec["ph"], n, spec["tile_cm"], n / spec["tile_cm"], ", %.0f MB fetched" % (got / 1e6) if got else ""))
    if args.list:
        return 0
    # Every other file stays Data/Surfaces' own: name it from the repo root too, so one rule reads both.
    for group in ("sets", "masks"):
        for name, meta in lib[group].items():
            for k, v in meta["files"].items():
                if "/" not in v:
                    meta["files"][k] = "Data/Surfaces/" + v
    lib["scanned"] = sorted(done)
    lib["root"] = "repo"
    os.makedirs(BUILD, exist_ok=True)
    with open(os.path.join(BUILD, "library.json"), "w") as fh:
        json.dump(lib, fh, indent=1, sort_keys=True)
    print("surface scans: %d of %d sets scanned at %s into %s%s" % (
        len(done), len(scans["sets"]), res, OUT, "; FAILED: " + ", ".join(failed) if failed else ""))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

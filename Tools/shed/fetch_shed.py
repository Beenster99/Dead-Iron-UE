#!/usr/bin/env python3
"""Downloads the shed's free scans from Poly Haven (all CC0) into build/shed (not kept in git).
Tools/shed/ue_shed.py runs it itself on the PC, so nobody needs to; by hand:

    python Tools/shed/fetch_shed.py          everything the shed needs
    python Tools/shed/fetch_shed.py --list   what it would fetch, and how big, without fetching

  * the props in Data/Shed/polyhaven.json, as glTF at each one's resolution: build/shed/<id>/<id>.gltf
    with its .bin and textures beside it, as Poly Haven lays them out
  * the scanned surfaces the props' materials tile (Data/Env/TorqueShed/Props/materials.json 'scans',
    less the two drawn ones kept in git) and the barn's own skins (Data/Shed/skins.json), 4k:
    build/shed/_tex/<id>/color.jpg, normal.jpg (OpenGL) and rough.jpg

Already-fetched files are skipped (a file is only kept once it's complete), so it's safe to run again.
"""
import json
import os
import sys
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, "build", "shed")
UA = {"User-Agent": "DeadIronUE-shed-fetch/1.0"}
MAPS = {"Diffuse": "color.jpg", "nor_gl": "normal.jpg", "Rough": "rough.jpg"}
KEPT_SCANS = os.path.join(ROOT, "Data", "Env", "TorqueShed", "Props", "Scans")


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=180) as r:
        return r.read()


# The scanned surfaces at 4k (8 Dec 2026, quality plan Q3: "proper textures"): 2k over a 2-3 m scan was
# 7-10 texels a centimetre, soft with your face at a wall; 4k is twice that.
TEX_RES = "4k"


def files(asset):
    return json.loads(get("https://api.polyhaven.com/files/" + asset))


def save(url, path, size=0):
    """Fetches url into path unless it is already there at that size (so a scan fetched at 2k before is
    fetched again at 4k)."""
    if os.path.exists(path) and os.path.getsize(path) > 0 and (not size or os.path.getsize(path) == size):
        return 0
    os.makedirs(os.path.dirname(path), exist_ok=True)
    data = get(url)
    with open(path + ".part", "wb") as f:
        f.write(data)
    os.replace(path + ".part", path)
    return len(data)


def model_plan(asset, res):
    g = files(asset)["gltf"]
    r = g.get(res) or g.get("2k") or g[sorted(g)[0]]
    main = r["gltf"]
    plan = [(main["url"], os.path.join(OUT, asset, asset + ".gltf"), main["size"])]
    for rel, inc in main.get("include", {}).items():
        plan.append((inc["url"], os.path.join(OUT, asset, rel), inc["size"]))
    return plan


def texture_plan(asset, res=TEX_RES):
    f = files(asset)
    plan = []
    for key, name in MAPS.items():
        r = f.get(key, {}).get(res) or f.get(key, {}).get("1k")
        if r and "jpg" in r:
            plan.append((r["jpg"]["url"], os.path.join(OUT, "_tex", asset, name), r["jpg"]["size"]))
    return plan


def wanted():
    models = json.load(open(os.path.join(ROOT, "Data", "Shed", "polyhaven.json")))["models"]
    mats = json.load(open(os.path.join(ROOT, "Data", "Env", "TorqueShed", "Props", "materials.json")))
    skins = json.load(open(os.path.join(ROOT, "Data", "Shed", "skins.json")))["skins"]
    tex = set(mats["scans"].values()) | {m["scan"] for m in mats["materials"].values() if m.get("scan")}
    for s in skins.values():
        tex.add(s["texture"])
        if s.get("lower"):
            tex.add(s["lower"]["texture"])
    tex = sorted(t for t in tex if not os.path.isdir(os.path.join(KEPT_SCANS, t)))
    return models, tex


def fetch(listing=False, say=print):
    """Fetches what's missing. Returns the assets that failed (empty when all is here)."""
    models, tex = wanted()
    jobs = [("model", a, lambda a=a: model_plan(a, models[a])) for a in sorted(models)]
    jobs += [("texture", a, lambda a=a: texture_plan(a)) for a in tex]
    total, got, failed = 0, 0, []
    for kind, a, planner in jobs:
        try:
            plan = planner()
        except Exception as e:  # noqa: BLE001 - a lookup that failed is reported, the rest go on
            say("  %s %s: lookup FAILED (%s)" % (kind, a, e))
            failed.append(a)
            continue
        size = sum(p[2] for p in plan)
        total += size
        if listing:
            say("%-8s %-32s %6.1f MB" % (kind, a, size / 1e6))
            continue
        try:
            n = sum(save(url, path, size) for url, path, size in plan)
            got += n
            if n:
                say("%-8s %-32s %.1f MB" % (kind, a, n / 1e6))
        except Exception as e:  # noqa: BLE001
            say("  %s %s: FAILED (%s)" % (kind, a, e))
            failed.append(a)
    say("shed fetch: %d models, %d textures, %.0f MB in all, %.0f MB fetched now into %s%s" % (
        len(models), len(tex), total / 1e6, got / 1e6, OUT, "; not fetched: " + ", ".join(failed) if failed else ""))
    return failed


if __name__ == "__main__":
    sys.exit(1 if fetch("--list" in sys.argv) else 0)

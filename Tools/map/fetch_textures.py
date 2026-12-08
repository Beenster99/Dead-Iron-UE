#!/usr/bin/env python3
"""Download the estate's scanned CC0 ground textures (Tools/map/textures.json) from ambientCG, 2K JPG,
into build/map/textures/<id>/ as color.jpg, normal.jpg (OpenGL), rough.jpg, ao.jpg. Not committed: run
it once on the PC before Tools/map/ue_build_estate.py. torque-shed-ue's Tools/fetch_textures.py, copied.

    python3 -I Tools/map/fetch_textures.py [--res 2K]
"""
import argparse, io, json, os, urllib.request, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
MAPS = {"_Color": "color", "_NormalGL": "normal", "_Roughness": "rough", "_AmbientOcclusion": "ao", "_Displacement": "height"}
UA = {"User-Agent": "DeadIronUE-texture-fetch/1.0"}


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=180) as r:
        return r.read()


def zip_url(asset, res):
    try:
        j = json.loads(get("https://ambientcg.com/api/v2/full_json?id=%s&include=downloadData" % asset))
        for a in j.get("foundAssets", []):
            for cat in a.get("downloadFolders", {}).values():
                for d in cat.get("downloadFiletypeCategories", {}).get("zip", {}).get("downloads", []):
                    if d.get("attribute") == "%s-JPG" % res:
                        return d["downloadLink"]
    except Exception as e:  # noqa: BLE001
        print("  api lookup failed (%s), trying the usual address" % e)
    return "https://ambientcg.com/get?file=%s_%s-JPG.zip" % (asset, res)


def fetch(asset, res, out_root):
    out = os.path.join(out_root, asset)
    if os.path.exists(os.path.join(out, "color.jpg")):
        return
    os.makedirs(out, exist_ok=True)
    print("fetching", asset)
    z = zipfile.ZipFile(io.BytesIO(get(zip_url(asset, res))))
    for name in z.namelist():
        for suffix, short in MAPS.items():
            if name.endswith(suffix + ".jpg"):
                open(os.path.join(out, short + ".jpg"), "wb").write(z.read(name))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--res", default="2K")
    ap.add_argument("--out", default=os.path.join(REPO, "build", "map", "textures"))
    a = ap.parse_args()
    roles = json.load(open(os.path.join(HERE, "textures.json")))["roles"]
    for asset in sorted({r["id"] for r in roles.values()}):
        fetch(asset, a.res, a.out)
    print("textures in", a.out)


if __name__ == "__main__":
    main()

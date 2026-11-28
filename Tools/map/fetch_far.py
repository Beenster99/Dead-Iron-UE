#!/usr/bin/env python3
"""Download the Copernicus GLO-30 tiles the far hills need (Tools/map/estate.json "far") into
build/map/far/ (not committed). Run once before Tools/map/make_terrain.py. Copernicus DEM (ESA),
free to use with credit (CREDITS.md).

    python3 -I Tools/map/fetch_far.py
"""
import json, math, os, sys, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from geo import osgb_to_wgs  # noqa: E402


def main():
    cfg = json.load(open(os.path.join(HERE, "estate.json")))
    f, far = cfg["field"], cfg["far"]
    e0, n0 = (f["e0"] + f["e1"]) / 2, (f["n0"] + f["n1"]) / 2
    h = far["half"]
    tiles = set()
    for de in (-h, 0, h):
        for dn in (-h, 0, h):
            lat, lon = osgb_to_wgs(e0 + de, n0 + dn)
            tiles.add((math.floor(lat), math.floor(lon)))
    out = os.path.join(REPO, "build", "map", "far")
    os.makedirs(out, exist_ok=True)
    for lat, lon in sorted(tiles):
        ns, ew = ("N" if lat >= 0 else "S"), ("E" if lon >= 0 else "W")
        name = "%s%02d%s%03d.tif" % (ns, abs(lat), ew, abs(lon))
        path = os.path.join(out, name)
        if os.path.exists(path):
            print("have", name)
            continue
        url = far["url"].format(ns=ns, lat=abs(lat), ew=ew, lon=abs(lon))
        print("fetching", url)
        req = urllib.request.Request(url, headers={"User-Agent": "DeadIronUE-map-fetch/1.0"})
        with urllib.request.urlopen(req, timeout=300) as r:
            data = r.read()
        open(path, "wb").write(data)
        print("  %s, %.1f MB" % (name, len(data) / 1e6))


if __name__ == "__main__":
    main()

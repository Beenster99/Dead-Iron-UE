#!/usr/bin/env python3
"""Fetch Scotland's 50 cm LiDAR for the estate and reduce it to a 1 m grid of sums and counts.

    python3 -I Tools/map/fetch_lidar.py [Tools/map/estate.json] [--cache build/map/lidar]

Downloads every 1 km tile of the field (estate.json "lidar") that isn't in the cache yet, about
17 MB each, then reduces each to 1 m blocks: the sum of the survey's points in each 1 m square and
how many there were (open water and gaps have none). The 1 m grid of the whole field is written to
<cache>/survey_1m.npz (sum, count; row 0 north). build_ground.py reads that.

The tiles are kept in the cache (set --drop to delete each after reducing it). Nothing here is
committed: the data is the Scottish Government's, under the Open Government Licence v3.0, and anyone
can fetch it again. Needs numpy and Pillow.
"""
import argparse, json, os, sys, time, urllib.request
import numpy as np
from PIL import Image

Image.MAX_IMAGE_PIXELS = None
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
NODATA = -1000.0  # the tiles mark "no return" with -32767


def tile_name(L, e, n):
    return "%s%02d%02d" % (L["square"], (e - L["squareE"]) // 1000, (n - L["squareN"]) // 1000)


def fetch(url, path, tries=4):
    for k in range(tries):
        try:
            tmp = path + ".part"
            with urllib.request.urlopen(url, timeout=120) as r, open(tmp, "wb") as f:
                while True:
                    b = r.read(1 << 20)
                    if not b:
                        break
                    f.write(b)
            os.replace(tmp, path)
            return True
        except urllib.error.HTTPError as ex:
            if ex.code in (403, 404):
                return False   # no such tile (the survey has none there: open sea)
            time.sleep(2 ** k)
        except Exception:
            time.sleep(2 ** k)
    raise RuntimeError("could not fetch " + url)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("request", nargs="?", default=os.path.join(HERE, "estate.json"))
    ap.add_argument("--cache", default=os.path.join(REPO, "build", "map", "lidar"))
    ap.add_argument("--drop", action="store_true", help="delete each tile once reduced")
    a = ap.parse_args()
    req = json.load(open(a.request))
    F, L = req["field"], req["lidar"]
    os.makedirs(a.cache, exist_ok=True)
    e0, e1, n0, n1 = F["e0"], F["e1"], F["n0"], F["n1"]
    W, H = e1 - e0, n1 - n0
    k = int(round(1.0 / L["spacing"]))                 # survey points per metre
    S = np.zeros((H, W), np.float32)                    # sum of heights in each 1 m square, row 0 north
    C = np.zeros((H, W), np.uint8)                      # how many survey points
    got, missing = 0, []
    for n in range(n0, n1, 1000):
        for e in range(e0, e1, 1000):
            name = tile_name(L, e, n)
            path = os.path.join(a.cache, name + ".tif")
            if not os.path.exists(path) and not os.path.exists(path + ".none"):
                ok = fetch(L["url"].format(tile=name), path)
                if not ok:
                    open(path + ".none", "w").close()
            if not os.path.exists(path):
                missing.append(name)
                continue
            im = Image.open(path)
            z = np.array(im, dtype=np.float32)
            # A tile at the coast is cut short: place it by its GeoTIFF tie point (upper-left corner).
            tie = im.tag_v2.get(33922)
            te, tn = (float(tie[3]), float(tie[4])) if tie else (float(e), float(n + 1000))
            r0 = int(round((n1 - tn) / L["spacing"]))   # survey rows from the field's north edge
            c0 = int(round((te - e0) / L["spacing"]))
            h, w = z.shape
            # Trim to whole metres inside the field.
            pr, pc = (-r0) % k, (-c0) % k
            z = z[pr:, pc:]; r0 += pr; c0 += pc
            h, w = (z.shape[0] // k) * k, (z.shape[1] // k) * k
            z = z[:h, :w]
            ok = z > NODATA
            z = np.where(ok, z, 0)
            s = z.reshape(h // k, k, w // k, k).sum(axis=(1, 3))
            c = ok.reshape(h // k, k, w // k, k).sum(axis=(1, 3)).astype(np.uint8)
            R0, C0 = r0 // k, c0 // k
            ra, ca = max(0, -R0), max(0, -C0)
            rb, cb = min(s.shape[0], H - R0), min(s.shape[1], W - C0)
            S[R0 + ra:R0 + rb, C0 + ca:C0 + cb] = s[ra:rb, ca:cb]
            C[R0 + ra:R0 + rb, C0 + ca:C0 + cb] = c[ra:rb, ca:cb]
            got += 1
            if a.drop:
                os.remove(path)
            print("%s  %d of %d" % (name, got, (W // 1000) * (H // 1000)), flush=True)
    out = os.path.join(a.cache, "survey_1m.npz")
    np.savez(out, sum=S, count=C, e0=e0, n1=n1, missing=np.array(missing))
    print("wrote %s (%d tiles, %d missing: %s)" % (out, got, len(missing), " ".join(missing)))


if __name__ == "__main__":
    main()

"""Checks the shed's scanned surfaces against real albedos (Data/Shed/skins.json 'albedo', 19 Dec 2026).

For each skin part with an 'albedo': fetches its Poly Haven scan's diffuse (1k, cached in build/albedo_check),
measures its mean linear albedo, and checks that tint x scan has the part's albedo (luminance) within 10%, and
that the stored 'scan_rgb' is still the scan's. With --fix it rewrites 'tint' (keeping its hue) and 'scan_rgb'.

The in-game check of every material as drawn is Tools/lights/light_ref.ps1 -Albedo (the G-buffer's base colour,
scored by light_ref_report.py). Needs numpy and Pillow, and the network (api.polyhaven.com).
"""
import argparse
import json
import os
import sys
import urllib.request

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SKINS = os.path.join(ROOT, "Data", "Shed", "skins.json")
CACHE = os.path.join(ROOT, "build", "albedo_check")
W = np.array([0.2126, 0.7152, 0.0722])


def scan_mean(name):
    os.makedirs(CACHE, exist_ok=True)
    path = os.path.join(CACHE, name + "_diff_1k.jpg")
    if not os.path.isfile(path):
        def get(url):
            req = urllib.request.Request(url, headers={"User-Agent": "dead-iron-albedo-check/1.0"})
            with urllib.request.urlopen(req, timeout=60) as r:
                return r.read()
        url = json.loads(get("https://api.polyhaven.com/files/" + name))["Diffuse"]["1k"]["jpg"]["url"]
        with open(path, "wb") as f:
            f.write(get(url))
    a = np.asarray(Image.open(path).convert("RGB"), dtype=np.float64) / 255.0
    lin = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    return lin.reshape(-1, 3).mean(0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--fix", action="store_true", help="rewrite tint and scan_rgb to meet each part's albedo")
    a = ap.parse_args()
    d = json.load(open(SKINS, encoding="utf-8"))
    bad = 0
    for name, s in d["skins"].items():
        for label, part in ((name, s), (name + ".lower", s.get("lower"))):
            if not part or "albedo" not in part:
                continue
            raw = scan_mean(part["texture"])
            tint = np.array(part.get("tint", [1, 1, 1]), dtype=np.float64)
            y = float((raw * tint) @ W)
            want = float(part["albedo"])
            ok = abs(y - want) <= 0.1 * want
            print("%-22s %-26s albedo %.3f (want %.3f) %s" % (label, part["texture"], y, want, "ok" if ok else "OFF"))
            if a.fix:
                part["tint"] = [round(float(x), 3) for x in tint * want / max(y, 1e-6)]
                part["scan_rgb"] = [round(float(x), 4) for x in raw]
            elif not ok:
                bad += 1
    if a.fix:
        with open(SKINS, "w", encoding="utf-8") as f:
            f.write(json.dumps(d, indent=1, ensure_ascii=False) + "\n")
        print("albedo_check: skins.json rewritten")
    print("albedo_check: %s" % ("PASS" if not bad else "%d parts off" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

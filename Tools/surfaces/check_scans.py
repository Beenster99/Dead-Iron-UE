#!/usr/bin/env python3
"""Checks Tools/surfaces/scans.json (the library's scanned sets, Docs/Surfaces.md 'Scanned sets') without
fetching anything: every entry names a set the library has, a Poly Haven id, a colour mode the converter
knows and a real tile size, and lands at 15 texels a centimetre or more at the file's resolution (the same
floor check_library.py holds the generated sets to). Exit 1 on a failure."""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
PX = {"1k": 1024, "2k": 2048, "4k": 4096, "8k": 8192}


def main():
    scans = json.load(open(os.path.join(HERE, "scans.json")))
    lib = json.load(open(os.path.join(ROOT, "Data", "Surfaces", "library.json")))
    bad = []
    px = PX.get(scans.get("res"))
    if not px:
        bad.append("res %r is not one of %s" % (scans.get("res"), ", ".join(PX)))
        px = 4096
    for name, s in scans["sets"].items():
        if name not in lib["sets"]:
            bad.append("%s: not a library set" % name)
        if not re.fullmatch(r"[a-z0-9_]+", s.get("ph", "")):
            bad.append("%s: 'ph' must be a Poly Haven id" % name)
        if s.get("colour") not in ("true", "luma"):
            bad.append("%s: colour must be 'true' or 'luma'" % name)
        if s.get("colour") == "luma" and not lib["sets"].get(name, {}).get("tint", True) and name != "rubber_worn":
            bad.append("%s: 'luma' throws the scan's colour away on a set the game doesn't tint" % name)
        t = s.get("tile_cm", 0)
        if not 5 <= t <= 400:
            bad.append("%s: tile_cm %s isn't a real scan's size" % (name, t))
        elif px / t < 15:
            bad.append("%s: %d px over %d cm is %.1f texels a cm (15 or more)" % (name, px, t, px / t))
        if s.get("rotate", 0) % 90:
            bad.append("%s: rotate goes in quarter turns" % name)
        if not s.get("what"):
            bad.append("%s: say what it is" % name)
    for b in bad:
        print("FAIL", b)
    print("scans.json: %s (%d scanned sets at %s)" % ("FAIL" if bad else "PASS", len(scans["sets"]), scans.get("res")))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

"""Every /Game folder the game's C++ loads from at run time is cooked (Config/DefaultGame.ini).

Build 9 shipped without /Game/Dash: the dash builder made M_DIDialFace, the editor found it, the packaged
game didn't, and the cabs' dials had needles but no faces. This catches a new folder before the PC run.
    python3 Tools/ci/cook_lint.py
"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# Editor-only maps and their assets (only the baked maps ship, Docs/Map.md).
EDITOR_ONLY = {"Proving", "Yard"}


def main():
    ini = open(os.path.join(ROOT, "Config", "DefaultGame.ini"), encoding="utf-8").read()
    cooked = set(re.findall(r'DirectoriesToAlwaysCook=\(Path="(/Game/[^"]+)"\)', ini))
    cooked |= set(re.findall(r'MapsToCook=\(FilePath="(/Game/[^"]+)"\)', ini))
    bad = []
    for d, _, files in os.walk(os.path.join(ROOT, "Source")):
        for f in files:
            if not f.endswith((".cpp", ".h")):
                continue
            p = os.path.join(d, f)
            for n, line in enumerate(open(p, encoding="utf-8", errors="replace"), 1):
                for path in re.findall(r'TEXT\("(/Game/[^".]+)', line):
                    if "%" in path:      # built at run time (a format), checked where it is made
                        continue
                    top = path.split("/")[2]
                    if top in EDITOR_ONLY:
                        continue
                    if not any(path == c or path.startswith(c.rstrip("/") + "/") for c in cooked):
                        bad.append("%s:%d: %s is not under any cooked folder" % (os.path.relpath(p, ROOT), n, path))
    for b in bad:
        print(b)
    if bad:
        print("cook lint: %d asset path(s) the package won't have; add +DirectoriesToAlwaysCook to Config/DefaultGame.ini" % len(bad))
        sys.exit(1)
    print("cook lint: every /Game path the C++ loads is cooked (%d folders)" % len(cooked))


if __name__ == "__main__":
    main()

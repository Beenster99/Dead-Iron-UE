#!/usr/bin/env python3
"""The map baker as the packaged game has it (CI's mapbaker job, Tools/release/package.ps1; Docs/MapBaker.md).

The packaged game only carries the folders Config/DefaultGame.ini stages beside it
(DirectoriesToAlwaysStageAsNonUFS). 0.8.0 shipped without Tools/water, so every bake stopped at
"the places" with "No module named 'ford_water'" while the repo's own checks passed.

This copies just those staged folders into an empty folder, laid out as the packaged game has them, and runs
the baker's whole checks (test_bake.py, a whole bake included) from there with python -I. Any module, table
or data file a bake needs that isn't staged fails it here, not on a player's PC.

    python3 Tools/mapbaker/test_staged.py

Ends with "map baker staged: PASS" or "map baker staged: FAIL ...".
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
INI = os.path.join(REPO, "Config", "DefaultGame.ini")


def staged_dirs(ini=INI):
    """The repo folders the packaged game carries, from DefaultGame.ini (paths there are from Content/)."""
    out = []
    for line in open(ini, encoding="utf-8"):
        m = re.match(r'\s*\+DirectoriesToAlwaysStageAsNonUFS=\(Path="([^"]+)"\)', line)
        if m:
            rel = os.path.normpath(os.path.join("Content", m.group(1).replace("\\", "/")))
            out.append(rel)
    return out


def stage(root):
    """Copies the staged folders (the ones in the repo; Python/ is made on the PC) into root."""
    have = []
    for rel in staged_dirs():
        src = os.path.join(REPO, rel)
        if not os.path.isdir(src):
            continue
        shutil.copytree(src, os.path.join(root, rel),
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        have.append(rel.replace(os.sep, "/"))
    return have


def main():
    dirs = staged_dirs()
    for need in ("Tools/map", "Tools/mapbaker"):
        if need not in [d.replace(os.sep, "/") for d in dirs]:
            print("map baker staged: FAIL (DefaultGame.ini doesn't stage %s)" % need)
            return 1
    with tempfile.TemporaryDirectory(prefix="di_staged_") as root:
        have = stage(root)
        print("staged: " + ", ".join(have))
        test = os.path.join(root, "Tools", "mapbaker", "test_bake.py")
        p = subprocess.run([sys.executable, "-I", "-u", test] + sys.argv[1:], cwd=root,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        lines = p.stdout.rstrip().splitlines()
        last = lines[-1] if lines else "?"
        if p.returncode == 0 and last.strip() == "map baker: PASS":
            print("map baker staged: PASS")
            return 0
        print("\n".join(lines[-25:]))
        missing = re.findall(r"No module named '([^']+)'", p.stdout)
        why = ("a module the bake needs isn't staged: %s (add its folder to DefaultGame.ini)" % ", ".join(sorted(set(missing)))
               if missing else last)
        print("map baker staged: FAIL (%s)" % why)
        return 1


if __name__ == "__main__":
    sys.exit(main())

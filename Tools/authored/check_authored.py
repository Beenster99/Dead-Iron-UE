#!/usr/bin/env python3
"""Guards for hand-made editor assets (Docs/Authoring.md).

1. Every tracked .uasset/.umap sits under Content/Authored/ and is a Git LFS pointer,
   not the raw binary (a raw push would bloat the repo for good).
2. No build script under Tools/ deletes, creates or saves over /Game/Authored:
   those assets are made by hand and a rebuild must never wipe them.
3. Editor C++ builders (Source/**/*Builder*.cpp) obey the same rule.
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
LFS_HEAD = b"version https://git-lfs.github.com/spec/v1"
WRITE = re.compile(r"delete_|create_asset|save_asset|save_directory|duplicate_asset|rename_asset|"
                   r"DeleteAsset|CreateAsset|SavePackage|DeleteDirectory", re.I)

problems = []
files = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, capture_output=True, check=True).stdout
for name in filter(None, files.decode().split("\0")):
    if not name.lower().endswith((".uasset", ".umap")):
        continue
    if not name.startswith("Content/Authored/"):
        problems.append(f"{name}: Unreal assets are only tracked under Content/Authored/")
        continue
    blob = subprocess.run(["git", "cat-file", "-p", f":{name}"], cwd=ROOT, capture_output=True).stdout
    if not blob.startswith(LFS_HEAD):
        problems.append(f"{name}: not stored in Git LFS (run `git lfs install` and re-add it)")

sources = list((ROOT / "Tools").rglob("*.py")) + list((ROOT / "Tools").rglob("*.ps1")) \
    + [p for p in (ROOT / "Source").rglob("*.cpp") if "Builder" in p.name]
for path in sources:
    if path.resolve() == pathlib.Path(__file__).resolve():
        continue
    for n, line in enumerate(path.read_text(errors="ignore").splitlines(), 1):
        if "/Game/Authored" in line and WRITE.search(line):
            problems.append(f"{path.relative_to(ROOT)}:{n}: build code must not write to /Game/Authored")

if problems:
    print("Authored assets check FAILED:")
    print("\n".join("  " + p for p in problems))
    sys.exit(1)
print("Authored assets check passed")

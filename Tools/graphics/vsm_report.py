"""Summarise the 40–52 s Virtual Shadow Map counters for packaged KTM diagnostics."""
import csv
import re
import sys
from pathlib import Path
from statistics import mean, median


def report(folder):
    settings = (folder / "Saved/BikeSettings.txt").read_text().splitlines()
    for entry in ("Passed=1", "Viewport=3840x2160", "Quality=3", "UpscaleMode=1",
                  "r.Shadow.Virtual.Enable=1", "r.NGX.DLSS.Enable=1"):
        if entry not in settings:
            raise ValueError(f"{folder}: missing {entry}")
    path, = (folder / "Saved/Profiling").glob("VSMStats*.csv")
    with path.open(encoding="utf-8-sig") as stream:
        rows = list(csv.DictReader(stream))
    log = (folder / "run.log").read_text(errors="replace")
    start, end = [log.index(f'r.Shadow.Virtual.AccumulateStats = "{x}"') for x in (-1, 0)]
    sun = re.findall(r"KTM sun step ([0-9.]+)", log[start:end])
    if len(rows) < 100 or any(int(r["OVERFLOW_FLAGS"]) for r in rows):
        raise ValueError("Short sample or shadow page overflow")
    resets = [i for i, r in enumerate(rows) if int(r["ALLOCATED_NEW"]) > 0
              and r["ALLOCATED_NEW"] == r["REQUESTED_THIS_FRAME_PAGES"]]
    if sun:
        # UE log frame IDs wrap at 1000. The window is only 12 seconds here.
        lines = log[start:end].splitlines()
        pattern = r"\]\[ *([0-9]+)\]"
        first = int(re.findall(pattern, log[:start].splitlines()[-1])[-1])
        turns = [(int(re.search(pattern, line)[1]) - first) % 1000
                 for line in lines if "KTM sun step" in line]
        pairs = {a % 1000 for a, b in zip(resets, resets[1:]) if b == a + 1}
        print("Light steps coinciding with a double rebuild", sum(i in pairs for i in turns), "/", len(turns))
    print(folder.name, len(rows), "frames,", len(resets), "full allocations,",
          sum(b == a+1 for a, b in zip(resets, resets[1:])), "adjacent pairs,",
          len(sun) if sun else "unlogged", "light steps")
    for key in ("REQUESTED_THIS_FRAME_PAGES", "STATIC_INVALIDATED_PAGES",
                "DYNAMIC_INVALIDATED_PAGES", "NUM_PAGES_TO_CLEAR", "NUM_PAGES_TO_MERGE",
                "ALLOCATED_NEW", "NON_NANITE_INSTANCES_DRAWN"):
        x = [int(r[key]) for r in rows]
        print(key, f"mean {mean(x):.2f} median {median(x):g} max {max(x)}")


if __name__ == "__main__":
    for directory in sys.argv[1:]:
        report(Path(directory))

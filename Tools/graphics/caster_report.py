"""Waypoint-level VSM page counters, sun motion and caster candidates (Development)."""
import csv
from collections import Counter
from pathlib import Path
import re
from statistics import mean
import sys


def timing(folder):
    from shipping_report import report as verify, rows, BUDGET

    label = verify(folder)
    if not label.startswith("render trial"):
        raise ValueError(label)
    print(label)
    ride = rows(folder / "Saved/BikeRide.csv")
    if any(len(r) < 32 for r in ride):
        raise ValueError("rebuild the benchmark for sun markers")
    # Column 32 refers to the previous world tick. GPU readback can trail the CPU.
    turns = [j-1 for j, row in enumerate(ride) if row[31] and 5 <= row[0] < 69.7]
    if not turns:
        raise ValueError("no sun turns")
    print("turns", len(turns), "mean frame/GPU time for offsets 0..8 from sun update")
    for col in (1, 5):
        print(*(round(mean(ride[j+k][col] for j in turns), 3) for k in range(9)))
    # The baseline shows a delayed pair at +4/+5. Use identical offsets for all tests.
    delayed = {j+k for j in turns for k in (4, 5)}
    for display, indices in (("44-48", [j for j, row in enumerate(ride) if 44 <= row[0] < 48]),
                             ("wp196", [j for j, row in enumerate(ride) if row[6] == 196])):
        other = [ride[i][1] for i in indices if i not in delayed]
        if other:
            print("outside +4/+5", len(other), f"{1000/mean(other):.2f} FPS",
                  f"{mean(t > BUDGET for t in other):.1%} late")
        j = max(indices, key=lambda i: ride[i][1])
        print(display, len(indices), f"{1000/mean(ride[i][1] for i in indices):.2f} FPS",
              f"{mean(ride[i][1] > BUDGET for i in indices):.1%} late",
              "worst (time, frame, GPU ms)", ride[j][0], ride[j][1], ride[j][5],
              "ticks since sun", j-max(i for i in turns if i <= j))
    print("nearby turns", [(ride[j][0], int(ride[j][6])) for j in turns if 45.35 <= ride[j][0] <= 46.4])


def report(folder):
    print(folder.name)
    if folder.name.startswith("Shipping_"):
        return timing(folder)
    settings = (folder / "Saved/BikeSettings.txt").read_text().splitlines()
    for key in ("Passed=1", "Shipping=0", "Viewport=3840x2160", "Quality=3",
                "r.Shadow.Virtual.Enable=1", "UpscaleMode=1", "r.NGX.DLSS.Enable=1"):
        if key not in settings:
            raise ValueError(key)
    path, = (folder / "Saved/Profiling").glob("VSMStats*.csv")
    with path.open(encoding="utf-8-sig") as f:
        data = [{k: int(v) for k, v in row.items() if k} for row in csv.DictReader(f)]
    log = (folder / "run.log").read_text(errors="replace")
    start = log.index('r.Shadow.Virtual.AccumulateStats = "-1"')
    end = log.index('r.Shadow.Virtual.AccumulateStats = "0"', start)
    log = log[log.rfind("\n", 0, start):end]
    frames = [(int(i), float(t), int(w)) for i, t, w in re.findall(
        r"\]\[ *(\d+)\].*KTM pages ([\d.]+) (\d+)", log)]
    if len(frames) != len(data) or not frames or any(
            row["OVERFLOW_FLAGS"] for row in data):
        raise ValueError(f"Check frame alignment or page overflow {len(frames)} vs {len(data)}")
    # UE can assign the same log prefix to queued lines. Pair ticks by order.
    if any(b[1] <= a[1] for a, b in zip(frames, frames[1:])):
        raise ValueError("unordered ride")
    if any((i-frames[0][0]) % 1000 != j for j, (i, _, _) in enumerate(frames)):
        print("Delayed log prefixes. Use the separate scan-free run for sun alignment.")
    frames = [((frames[0][0]+j) % 1000, t, w) for j, (_, t, w) in enumerate(frames)]
    sun = {int(i) for i in re.findall(r"\]\[ *(\d+)\].*KTM sun step", log)}
    full = {i for i, row in enumerate(data) if row["ALLOCATED_NEW"] > 0 and
            row["ALLOCATED_NEW"] == row["REQUESTED_THIS_FRAME_PAGES"]}
    print("sun", len(sun), "full allocations", len(full), "sun matching pairs",
          sum(frames[i][0] in sun and i+1 in full for i in full))
    keys = ("REQUESTED_THIS_FRAME_PAGES", "ALLOCATED_NEW", "STATIC_INVALIDATED_PAGES",
            "DYNAMIC_INVALIDATED_PAGES", "NUM_PAGES_TO_CLEAR", "NUM_PAGES_TO_MERGE",
            "NON_NANITE_INSTANCES_DRAWN", "NANITE_CLUSTERS_HW", "NANITE_CLUSTERS_SW", "NANITE_TRIANGLES")
    print(*keys)
    for label, group in (("44-48", [j for j, (_, t, w) in enumerate(frames) if 44 <= t < 48]),
                         ("wp196", [j for j, (_, t, w) in enumerate(frames) if w == 196])):
        for kind, indices in (("normal", set(group)-full), ("rebuild", set(group)&full)):
            if indices:
                print(label, kind, len(indices), *(round(mean(data[j][k] for j in indices), 1) for k in keys))
    centre = min(range(len(frames)), key=lambda j: abs(frames[j][1]-45.9))
    for j, (i, t, w) in enumerate(frames):
        if abs(j-centre) <= 2 or (45.5 <= t < 46.3 and j in full):
            print(t, w, "sun" if i in sun else "-", *(data[j][k] for k in keys))
    warnings = re.findall(r"Non-Nanite VSM page overlap performance Warning, (\d+), (.+)", log)
    if "KTM caster " in log:
        print("overlap warnings", len(warnings))
    for size, name in sorted(((int(n), s) for n, s in warnings), reverse=True)[:6]:
        print(size, name[:180])
    casters = [line.split("KTM caster ")[1].split() for line in log.splitlines() if "KTM caster " in line]
    for time in sorted({row[0] for row in casters}):
        parts = [r for r in casters if r[0] == time]
        dirty = [r for r in parts if r[3:6] != ["0"]*3]
        print(time, len(parts), "candidates, dirty", len(dirty), Counter(r[9] for r in dirty).most_common(6))
        if time == "45.9":
            print("owners", Counter(r[9].split("_")[0] for r in parts).most_common(8))
            if dirty:
                print("largest dirty bounds (radius m, owner, component, mesh)")
            for r in sorted(dirty, key=lambda r: -float(r[2]))[:6]:
                print(r[2], r[9], r[10], r[12])


if __name__ == "__main__":
    for location in sys.argv[1:]:
        report(Path(location))

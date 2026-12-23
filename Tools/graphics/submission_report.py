"""Summarise ExportRide -Submission traces and matching ShippingKTM runs."""
import argparse
from bisect import bisect_right
from collections import defaultdict
import csv
from pathlib import Path
from statistics import mean, quantiles

from shipping_report import BUDGET, report, rows


def p99(values):
    return quantiles(values, n=100, method="inclusive")[-1] if len(values) > 1 else values[0]


def shipping(folder):
    result = report(folder)
    if not result.startswith("render trial"):
        raise ValueError(result)
    data = [row for row in rows(folder / "Saved/BikeRide.csv") if 44 <= row[0] < 48]
    frames = [row[1] for row in data]
    gpu = [row[5] for row in data]
    worst = max(data, key=lambda row: row[1])
    print(result)
    print(f"44-48s n={len(frames)} {1000/mean(frames):.2f} fps, p99 {p99(frames):.2f}, "
          f"worst {worst[1]:.2f} at {worst[0]:.3f}s, GPU mean/p99 {mean(gpu):.2f}/{p99(gpu):.2f}, "
          f"{mean(x > BUDGET for x in frames):.1%} late")


def trace(folder):
    def read(name):
        with (folder / name).open(encoding="utf-8-sig") as stream:
            yield from csv.DictReader(stream)

    if "Passed=1" not in (folder / "Saved/BikeSettings.txt").read_text().splitlines():
        raise ValueError("unverified ride")
    marks = {int(r["TimerName"][-2:]): float(r["StartTime"]) for r in read("markers.csv")}
    start, stop = marks[44], marks[48]
    graphics = "GPU0-Graphics0"
    queues = defaultdict(list)
    for row in read("queues.csv"):
        queues[row["ThreadName"]].append((float(row["StartTime"]), float(row["EndTime"]), row["TimerName"]))
    for thread, events in sorted(queues.items()):
        frames = sorted((a, b) for a, b, name in events if name == "Frame" and start <= a < stop)
        if not frames:
            continue
        times = [(b-a)*1000 for a, b in frames]
        print(f"{thread} {len(times)} frames, mean {mean(times):.3f}, p99 {p99(times):.3f}, max {max(times):.3f}")
        # Sum separate occurrences of each scope per queue frame. Parents include children.
        lookup = [a for a, b in frames]
        totals = defaultdict(lambda: [0.0]*len(times))
        for a, b, name in events:
            i = bisect_right(lookup, a)-1
            if i >= 0 and b <= frames[i][1] + 1e-6:
                totals[name][i] += (b-a)*1000
        order = sorted(range(len(times)), key=times.__getitem__)
        names = ("ShadowDepths", "RenderVirtualShadowMaps", "Nanite::VisBuffer", "BasePass", "DLSS",
                 "VolumetricCloudShadow", "LumenScreenProbeGather", "LocalExposure")
        for name in names:
            if name in totals:
                t = totals[name]
                print(f"  {name} mean {mean(t):.3f}, fastest/slowest ten "
                      f"{mean(t[i] for i in order[:10]):.3f}/{mean(t[i] for i in order[-10:]):.3f}")
        if thread == graphics:
            edges = sorted({x for a, b, n in events for x in (a, b) if start <= x < stop})
            print(f"  max scope boundary gap {max(b-a for a,b in zip(edges,edges[1:]))*1000:.3f}")
    if graphics not in queues:
        raise ValueError("missing graphics events")
    if (folder / "queries.csv").exists():
        waits = [(float(r["StartTime"]), float(r["EndTime"])) for r in read("queries.csv")
                 if r["TimerName"].startswith("GPUBound_") and start <= float(r["StartTime"]) < stop]
        visibility = [(float(r["StartTime"]), float(r["EndTime"])) for r in read("pipeline.csv")
                      if r["TimerName"] == "WaitForVisibilityTasks" and start <= float(r["StartTime"]) < stop]
        if waits and visibility:
            overlaps = [max(0, max(min(b, y)-max(a, x) for x, y in waits)) for a, b in visibility]
            print(f"GPU occlusion waits {len(waits)}, mean {1000*mean(b-a for a,b in waits):.3f}, "
                  f"longest overlap per visibility wait {1000*mean(overlaps):.3f} ms on average")
    for file in ("submission.csv", "pipeline.csv"):
        timers = defaultdict(list)
        for row in read(file):
            a = float(row["StartTime"])
            if start <= a < stop:
                timers[row["ThreadName"], row["TimerName"]].append((float(row["EndTime"])-a)*1000)
        for (thread, name), v in sorted(timers.items(), key=lambda pair: -max(pair[1]))[:10]:
            print(f"{thread} {name} n={len(v)}, mean {mean(v):.3f}, p99 {p99(v):.3f}, max {max(v):.3f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    for folder in parser.parse_args().folders:
        print(folder.name)
        if folder.name.startswith("Trace_"):
            trace(folder)
        else:
            shipping(folder)

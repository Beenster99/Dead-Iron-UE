"""Read the exported Insights windows. Times in ms, including nested work."""
from collections import Counter
import csv
from statistics import median
import numpy as np
from pathlib import Path
import sys


def events(path):
    with path.open(encoding="utf-8-sig") as stream:
        yield from csv.DictReader(stream)


def inspect(ride):
    marks = {int(row["TimerName"].split("_")[-1]): float(row["StartTime"])
             for row in events(ride / "markers.csv")}
    samples = [list(map(float, line.split(",")))
               for line in (ride / "Saved/BikeRide.csv").read_text().splitlines()]
    print("waypoint ride_s reported_rt visibility query_wait")
    for wp in (49, 94, 139, 184, 223, 266):
        peak = max((r for r in samples if abs(r[6] - wp) <= 3), key=lambda r: r[4])
        sec = int(peak[0])
        t = marks[sec] + peak[0] - next(r[0] for r in samples if r[0] >= sec)
        intervals = []
        for row in events(ride / f"worker{wp}.csv"):
            name = row["TimerName"]
            if name in ("ProcessVisibilityTasks", "RHIGetRenderQueryResult_GPU_Wait"):
                intervals.append((float(row["StartTime"]), float(row["EndTime"]), name))
        visible = [(a, b) for a, b, name in intervals if name == "ProcessVisibilityTasks"
                   and t - .060 < a < t + .010]
        if not visible:
            raise ValueError(f"Missing render timing near {wp}")
        a, b = max(visible, key=lambda ab: ab[1] - ab[0])
        wait = max((e - s for s, e, name in intervals if name == "RHIGetRenderQueryResult_GPU_Wait"
                    and e > a and s < b), default=0)
        print(wp, round(peak[0], 3), peak[4], round(1000*(b-a), 2), round(1000*wait, 2))
    audio = [1000*(float(row["EndTime"]) - float(row["StartTime"]))
             for row in events(ride / "wp156.csv") if row["TimerName"] == "DIWaterSound"]
    print("Max DIWaterSound near wp156", round(max(audio), 3) if audio else "missing")


def water_frames(ride):
    keys = ("WaterViewExtensionQuadtreeUpdate", "CustomRenderPasses",
            "FRDGBuilder::AllocateTransientResources", "CreateCommittedResource")
    print("wp render frame / quadtree / custom / transient / committed, adjacent transient median")
    for wp in (49, 94, 139, 184, 223, 266):
        timers = [(row["TimerName"], float(row["StartTime"]), float(row["EndTime"]))
                  for row in events(ride / f"wp{wp}.csv")
                  if row["ThreadName"].startswith("RenderThread")
                  and row["TimerName"] in ("Frame", *keys)]
        frames = []
        for name, a, b in timers:
            if name == "Frame":
                frames.append([(b-a)*1000] + [
                    sum((y-x)*1000 for tag, x, y in timers if tag == key and a <= x <= y <= b)
                    for key in keys])
        typical = [f[3] for f in frames if not f[1]]
        print(wp, [[round(v, 3) for v in f] for f in frames if f[1]],
              round(median(typical), 3) if typical else "missing")


def gpu_window(ride):
    marks = {int(r["TimerName"][-2:]): float(r["StartTime"])
             for r in events(ride / "markers.csv")}
    frames = []
    for row in events(ride / "gpu_events.csv"):
        if row["ThreadName"] != "GPU0-Graphics0":
            continue
        a, b = float(row["StartTime"]), float(row["EndTime"])
        name = row["TimerName"]
        if name == "Frame":
            if row["Depth"] == "0":
                frames.append((a, Counter(Frame=(b-a)*1000)))
        elif frames:
            frames[-1][1][name] += (b-a)*1000
    window = sorted((v for t, v in frames if marks[44] <= t < marks[48] and v["Frame"] > 1),
                    key=lambda v: v["Frame"])
    if len(window) < 20 or not any(v["DLSS"] for v in window):
        raise ValueError("Missing GPU frames or DLSS pass")
    print(len(window), "graphics frames, mean / p95 / peak / slowest ten mean / fastest ten mean")
    for key in ("Frame", "DLSS", "ShadowDepths", "Nanite::VisBuffer", "BasePass",
                "Lights", "RenderVirtualShadowMaps", "RenderDeferredLighting"):
        values = np.array([v[key] for v in window])
        print(key, np.round([values.mean(), np.percentile(values, 95), values.max(),
                             values[-10:].mean(), values[:10].mean()], 3))


if __name__ == "__main__":
    path = Path(sys.argv[1])
    inspect(path)
    water_frames(path)
    gpu_window(path)

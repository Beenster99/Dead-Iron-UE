"""Align late ride waits with the KTM clock. Do not sum independent queue scopes."""
import argparse
import csv
from bisect import bisect_right
from pathlib import Path

from shipping_report import rows


def read(folder, name):
    with (folder / (name + ".csv")).open(encoding="utf-8-sig") as stream:
        for row in csv.DictReader(stream):
            yield row["ThreadName"], row["TimerName"], float(row["StartTime"]), float(row["EndTime"])


def summarize(folder):
    data = rows(folder / "Saved/BikeRide.csv")
    stamps = {int(row[0]): row[0] for row in reversed(data)}
    marks = sorted((a, stamps[int(k.rsplit("_", 1)[1])]) for _, k, a, _ in read(folder, "markers"))
    starts = [a for a, _ in marks]
    expected = 82 if (folder / "pace.txt").exists() else 70
    if [int(t) for _, t in marks] != list(range(1, expected + 1)):
        raise ValueError("missing ride markers")

    def seconds(a):
        t, s = marks[max(0, bisect_right(starts, a) - 1)]
        return s + a - t

    print(folder.name, "markers", len(marks))
    events = {}
    for source in ["submission", "pipeline", "resources", "queries", "queues"]:
        for thread, key, a, b in read(folder, "late_" + source):
            if source == "queues" and key != "Frame":
                continue
            # Millions of per-draw PSO events can occur here. Retain only the
            # longest span of each kind in each comparison window.
            t = seconds(a)
            window = 66 if 66 <= t < 70 else 75 if 75 <= t < 81 else None
            if window:
                k = (window, source, thread, key)
                events[k] = max(events.get(k, (0, a)), ((b - a) * 1000, a))
    for lo, hi in [(66, 70), (75, 81)]:
        subset = [r for r in data if lo <= r[0] < hi]
        if not subset:
            continue
        peak = max(subset, key=lambda r: r[1])
        print(f"{lo}-{hi}s road {subset[0][6]:g}-{subset[-1][6]:g}, worst {peak[1]:.2f} ms at {peak[0]:.3f}s road {peak[6]:g}")
        for source in ["queues", "queries", "pipeline", "submission", "resources"]:
            spans = []
            for (window, src, thread, name), (worst, when) in events.items():
                if src == source and window == lo:
                    spans.append((worst, when, thread, name))
            for worst, when, thread, name in sorted(spans, reverse=True)[:3]:
                print(f"  {thread} {name} max {worst:.3f} ms at {seconds(when):.3f}s")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    for folder in parser.parse_args().folders:
        summarize(folder)

"""Summarise ShippingKTM -Memory or exported Insights -Memory directories."""
import argparse
import csv
import re
from collections import defaultdict
from pathlib import Path

MIB = 1024 ** 2


def snapshots(folder):
    log = (folder / "run.log").read_text(errors="replace")
    pool = [tuple(map(int, row)) for row in re.findall(
        r"KTM pool (\d+) (-?\d+) (-?\d+) (-?\d+) (\d+)", log)]
    if [row[0] for row in pool] != list(range(1, 71)):
        raise ValueError("expected one pool sample per second for 70 seconds")
    print(f"pool {pool[0][1]/MIB:g} MiB, peak required {max(p[2] for p in pool)/MIB:.2f} MiB, "
          f"peak excess {max(p[3] for p in pool)/MIB:.2f} MiB, "
          f"{sum(p[3] > 0 for p in pool)}/70 over, peak wanting {max(p[4] for p in pool)}")
    buffers = defaultdict(dict)
    for second, size, name in re.findall(r"KTM memory (\d+) (\d+) (.+)", log):
        buffers[name][int(second)] = int(size) / MIB
    if not buffers:
        print("No RHI resource samples available")
    for name, sizes in sorted(buffers.items()):
        if max(sizes.values()) >= 16:
            changes = [(i, v) for i, v in sizes.items() if sizes.get(i-1) != v]
            print(name, f"{len(sizes)} samples, {len(changes)} spans, first 5 (second, MiB)", changes[:5])


def traces(folder):
    def rows(name):
        with (folder / name).open(encoding="utf-8-sig") as file:
            yield from csv.DictReader(file)

    markers = {int(r["TimerName"].split("_")[-1]): float(r["StartTime"]) for r in rows("markers.csv")}
    if sorted(markers) != list(range(1, 71)):
        raise ValueError("incomplete marker export")
    for source in ("commits.csv", "stream.csv"):
        timers = defaultdict(list)
        for row in rows(source):
            start = float(row["StartTime"])
            if markers[5] <= start < markers[70]:
                timers[row["TimerName"]].append((1000*(float(row["EndTime"])-start), start-markers[1]+1))
        print(source, "by start time between ride markers 5 and 70")
        for name, events in sorted(timers.items(), key=lambda item: max(item[1]), reverse=True)[:8]:
            ms, sec = max(events)
            print(f"{name} x{len(events)} max {ms:.3f} ms at ~{sec:.2f}s, "
                  f"last start ~{max(e[1] for e in events):.2f}s")

    # Scope boundaries bracket possible submission bubbles, not measured idle time.
    for path in sorted(folder.glob("stall*.csv")):
        with path.open(encoding="utf-8-sig") as stream:
            queue = defaultdict(list)
            commits = []
            for row in csv.DictReader(stream):
                a, b = float(row["StartTime"]), float(row["EndTime"])
                if row["TimerName"] == "CommitReservedResource" and b-a > 0.010:
                    commits.append((a, b))
                if row["ThreadName"].startswith("GPU"):
                    for point in (a, b):
                        queue[row["ThreadName"]].append((point, row["TimerName"]))
        for start, end in commits:
            for name, events in queue.items():
                events.sort()
                gaps = [(min(end, b)-max(start, a), x, y)
                        for (a, x), (b, y) in zip(events, events[1:])]
                overlap, left, right = max(gaps, default=(0, "", ""))
                if overlap > 0.010:
                    print(f"{path.name} {name} {overlap*1000:.2f} ms without scope boundaries "
                          f"during commit ({left} to {right})")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", nargs="+", type=Path)
    for folder in parser.parse_args().folders:
        print(folder.name)
        if "Passed=1" not in (folder / "Saved/BikeSettings.txt").read_text().splitlines():
            raise ValueError("ride did not pass")
        if (folder / "commits.csv").is_file():
            traces(folder)
        else:
            snapshots(folder)

"""Score a Shipping KTM package without trimming any in-ride stalls."""
import argparse
import csv
from pathlib import Path
from statistics import mean, quantiles

from shipping_report import BUDGET, report, rows


def score(data):
    frames = sorted(r[1] for r in data)
    n = len(frames)
    if n < 2:
        raise ValueError("insufficient samples")
    worst = max(data, key=lambda r: r[1])
    late = sum(ms > BUDGET for ms in frames)
    return (n, 1000 / mean(frames), 1000 / mean(frames[-max(1, n // 100):]),
            mean(r[5] for r in data), quantiles(frames, n=100, method="inclusive")[-1],
            worst[1], worst[0], late, 100 * late / n)


def windows(folder):
    validation = report(folder)
    if " ms p99" not in validation:
        raise ValueError(f"{folder.name} {validation}")
    exit_file = folder / "exit.txt"
    if exit_file.exists() and exit_file.read_text().strip() != "0":
        raise ValueError(f"{folder.name} game exited abnormally")
    data = rows(folder / "Saved/BikeRide.csv")
    ride = [r for r in data if r[0] >= 5]
    yield "ride", ride
    yield "44-48", [r for r in ride if 44 <= r[0] < 48]
    yield "wp196", [r for r in ride if r[6] == 196]
    yield "66-70", [r for r in ride if 66 <= r[0] <= 70]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    args = parser.parse_args()
    print("run window frames fps low1 gpu_ms p99_ms worst_ms at_s late late_pct")
    for folder in args.folders:
        for name, samples in windows(folder):
            print(folder.name, name, *(round(x, 2) for x in score(samples)))
        with (folder / "gpu.csv").open(encoding="utf-8-sig") as stream:
            print("Peak device MiB", max(int(r[2]) for r in csv.reader(stream)))
        print(report(folder))

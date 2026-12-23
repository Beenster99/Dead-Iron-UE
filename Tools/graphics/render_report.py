"""Inspect the 31- or 32-column Shipping KTM telemetry. Thread counters can lag a frame."""
import argparse
from pathlib import Path
from statistics import mean, quantiles

from shipping_report import report, rows


def p99(values):
    return quantiles(values, n=100, method="inclusive")[-1]


def describe(folder, threshold):
    summary = report(folder)
    if not summary.startswith("render trial "):
        raise ValueError(f"{folder.name} is not a verified render trial: {summary}")
    data = [r for r in rows(folder / "Saved/BikeRide.csv") if r[0] >= 5]
    if any(len(r) not in (31, 32) for r in data):
        raise ValueError("Expected the extended Shipping frame timing columns")
    if any(min(r[22:25]) < 0 or abs(sum(r[22:25])-r[13]) > .005 for r in data):
        raise ValueError("Outside-world timing split is incomplete")
    peak = [r[5] for r in data if 44 <= r[0] < 48]
    print(folder.name, summary)
    print("GPU p99 %.2f, 44–48 GPU mean/p99 %.2f/%.2f, rut mean/p99 %.2f/%.2f ms" %
          (p99([r[5] for r in data]), mean(peak), p99(peak),
           mean(r[19] for r in data), p99([r[19] for r in data])))
    print("  sec frame gpu actor rut foliage gc tail gap lead gameWait renderWait RHI swap gameCritical renderCritical")
    for r in data:
        if r[1] >= threshold:
            print(" ", *(f"{r[i]:.2f}" for i in (0, 1, 5, 11, 19, 20, 14, *range(22, 31))))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    parser.add_argument("--threshold", type=float, default=30)
    args = parser.parse_args()
    for folder in args.folders:
        describe(folder, args.threshold)

"""Compare Shipping ride CPU intervals, GPU tails and route-specific stalls."""
import sys
from statistics import mean, median, quantiles
from shipping_report import ROOT, BUDGET, rows, report


def p99(values):
    return quantiles(values, n=100, method="inclusive")[-1]


def summarize(folder):
    status = report(folder)
    if " fps," not in status:
        print(folder.name, status)
        return
    print(folder.name, status)
    data = [r for r in rows(folder / "Saved/BikeRide.csv") if r[0] >= 5]
    stretch = [r[5] for r in data if 44 <= r[0] < 48]
    print(f" GPU p99 {p99([r[5] for r in data]):.2f}, 44-48s mean {mean(stretch):.2f}, "
          f"over budget {100*mean(r[5] > BUDGET for r in data):.1f}%")
    for i, name in [(3, "game"), (4, "render")]:
        peak = max(data, key=lambda r: r[i])
        print(f" {name} p99 {p99([r[i] for r in data]):.2f}, "
              f"{sum(r[i] > BUDGET for r in data)} over, max {peak[i]:.2f} at {peak[0]:.3f}s wp{int(peak[6])}")
    if min(map(len, data)) < 15:
        return
    valid = [r for r in data if min(r[10:14]) >= 0]
    if not valid:
        print(" no valid phase intervals")
        return
    print(f" {len(valid)}/{len(data)} valid. Peak ms before, actors, after, outside, GC",
          *(round(max(r[i] for r in valid), 2) for i in range(10, 15)))
    # Locations of the repeating 32 m crossing pattern on the original straight.
    crossings = [max((r[3] for r in data if int(r[6]) == wp), default=None)
                 for wp in range(42, 183, 10)]
    if None not in crossings:
        print(f" median game peak over {len(crossings)} crossings {median(crossings):.2f}")
    print(" render spikes (time, waypoint)", [(round(r[0], 2), int(r[6])) for r in data if r[4] > BUDGET][:12])
    names = ("foliage", "collision build", "collision retire", "collision append", "rut", "cover", "tracks")
    for i, name in enumerate(names, 15):
        if min(map(len, valid)) <= i:
            break
        worst = max(valid, key=lambda row: row[i])
        print(f" {name} max {worst[i]:.2f} at {worst[0]:.3f}s wp{int(worst[6])}")
    for r in sorted(valid, key=lambda r: -r[3])[:3]:
        print(f" {r[0]:.3f}s wp{int(r[6])} game {r[3]:.2f} frame {r[1]:.2f} intervals",
              *(round(v, 2) for v in r[10:]))


if __name__ == "__main__":
    for pattern in sys.argv[1:] or ["Shipping_*"]:
        for directory in sorted(ROOT.glob(pattern)):
            summarize(directory)

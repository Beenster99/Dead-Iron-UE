"""Compare instrumented Development captures only. Never use them to score FPS."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path
from statistics import mean


def audit(folder):
    mode = (folder / "cover_mode.txt").read_text().strip()
    settings = (folder / "Saved/BikeSettings.txt").read_text().splitlines()
    if any(k not in settings for k in ("Passed=1", "Shipping=0", "Viewport=3840x2160",
            "Quality=3", "UpscaleMode=1", "r.NGX.DLSS.Enable=1", "r.ViewDistanceScale=2",
            "sg.FoliageQuality=3", "r.Shadow.Virtual.Enable=1", "di.SunRayStep=0")):
        raise ValueError(f"Check settings in {folder}")
    with (folder / "engines.csv").open(encoding="utf-8-sig") as file:
        other = [float(row[2]) for row in csv.reader(file) if row and float(row[1]) > 50]
    if not other or max(other) > 5:
        print(folder.name, "excluded, competing or unmeasured 3D load", max(other, default=None))
        return None, []
    entries = [line.split("CoverAudit ")[1].split() for line in
               (folder / "run.log").read_text(errors="replace").splitlines() if "LogDIFoliageCover: Display: CoverAudit " in line]
    if not entries or any(len(r) != 13 for r in entries):
        raise ValueError("Missing cover records")
    if {r[5] for r in entries} != ({"0"} if mode == "SkipDraw" else {"1"}) or (
            any(r[6] == "1" for r in entries) != (mode == "Full")):
        raise ValueError("Mode did not apply")
    # The log records the first component of each species, band and variant.
    # A slot assignment is not proof of a draw. In particular billboard slots
    # can be unused by Nanite.
    mats = {r[-1] for r in entries}
    print(folder.name, mode, "species/meshes/materials",
          len({r[10] for r in entries}), len({r[11] for r in entries}), len(mats))
    print("Nanite meshes", len({r[11] for r in entries if r[4] == "1"}),
          "masked, two-sided, WPO materials",
          *(len({r[12] for r in entries if r[k] == "1"}) for k in (7, 8, 9)))

    def read(name):
        with (folder / name).open(encoding="utf-8-sig") as f:
            yield from csv.DictReader(f)

    marks = {int(r["TimerName"][-2:]): float(r["StartTime"]) for r in read("markers.csv")}
    if len(marks) != 70:
        raise ValueError("Incomplete markers")
    durations = defaultdict(float)
    frames = 0
    for row in read("queues.csv"):
        if row["ThreadName"] != "GPU0-Graphics0":
            continue
        t = float(row["StartTime"])
        if marks[44] <= t < marks[48]:
            name = row["TimerName"]
            frames += name == "Frame"
            durations[name] += (float(row["EndTime"])-t)*1000
    if frames < 100:
        raise ValueError("Incomplete graphics data")
    keys = ("Frame", "ShadowDepths", "RenderVirtualShadowMaps", "Nanite::VisBuffer",
            "BasePass", "Nanite::BasePass", "DLSS")
    if not all(durations[k] for k in keys):
        raise ValueError("Check GPU scopes")
    print(frames, "graphics frames", *(f"{k} {durations[k]/frames:.3f}" for k in keys))
    return mode, [durations[k]/frames for k in keys]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+")
    results = defaultdict(list)
    for directory in parser.parse_args().folders:
        mode, values = audit(directory)
        if mode:
            results[mode].append(values)
    if "Full" in results:
        baseline = list(map(mean, zip(*results["Full"])))
        for mode, samples in results.items():
            if mode != "Full":
                print("Full minus", mode, *(round(x-mean(y), 3) for x, y in zip(baseline, zip(*samples))))

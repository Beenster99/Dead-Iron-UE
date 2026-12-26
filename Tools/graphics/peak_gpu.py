"""Print inclusive per-queue GPU timings for the five focused KTM captures."""
import re
import sys
from pathlib import Path
from statistics import mean


def captures(log):
    queues = {"Graphics": [], "Compute": []}
    current = None
    for line in log.read_text(encoding="utf-8-sig", errors="replace").splitlines():
        if "LogRHI: Display:" not in line:
            continue
        header = re.search(r"(\w+) pipeline \d+ - GPU 0", line)
        if header:
            q = queues.get(header[1])
            current = None
            if q is not None:
                current = {}
                q.append(current)
            continue
        row = re.search(r"%\s+([\d.]+)ms\s+(.+?)\s*$", line)
        if row and current is not None:
            current.setdefault(row[2], []).append(float(row[1]))
    return queues


if __name__ == "__main__":
    log = Path(sys.argv[1])
    for queue, frames in captures(log).items():
        if len(frames) != 5:
            raise SystemExit(f"Expected five {queue} captures in {log}, got {len(frames)}")
        print(queue, "44s 45s 46s 47s 48s mean_ms")
        for name in ("<root>", "DLSS", "BasePass", "Nanite::VisBuffer", "ShadowDepths",
                     "DiffuseIndirectAndAO", "LumenScreenProbeGather", "VolumetricCloud", "Lights"):
            if all(len(f.get(name, [])) == 1 for f in frames):
                times = [f[name][0] for f in frames]
                print(name, *times, f"{mean(times):.2f}")

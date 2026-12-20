"""Splits the frame-rate sweep's CSV capture by try (Docs/Performance.md; Tools/perf_sweep.ps1).

The sweep (Source/DeadIron/Game/DIPerfProbe.cpp) marks each try with CSV events "try:<label>" and "end:<label>";
the unchanged picture is "base". For each try this prints, after its 2 s settle, what moved against the base before
it: the frame, each thread, the GPU's passes (-csvGpuStats) and the draw counts. First, the base's own costliest
passes. Plain Python 3, no packages.

    python -I Tools/perf/csv_sweep.py <capture.csv> [--out passes.txt] [--settle-ms 2000] [--min-ms 0.3]
"""
import argparse
import csv
import sys

KEY = ["FrameTime", "GameThreadTime", "RenderThreadTime", "RHIThreadTime", "GPUTime",
       "RHI/DrawCalls", "RHI/PrimitivesDrawn"]


def load(path):
    with open(path, newline="", encoding="utf-8", errors="replace") as f:
        rows = list(csv.reader(f))
    head = rows[0]
    # (UE 5.8 adds columns as it goes and writes the whole header again at the end: [HasHeaderRowAtEnd].)
    for r in rows[:0:-1]:
        if r and r[0] == head[0] and len(r) >= len(head) and "FrameTime" in r:
            head = r
            break
    ev = head.index("EVENTS") if "EVENTS" in head else -1
    data = []
    for r in rows[1:]:
        if not r or r[0].startswith("[") or r is head:
            break
        # (Rows from before a column was added are shorter; the columns they have are the same.)
        data.append(r)
    return head, ev, data


def segments(head, ev, data, settle_ms):
    ft = head.index("FrameTime") if "FrameTime" in head else None
    segs, cur, label, since = [], None, None, 0.0
    # The capture starts just after the first base's "try:", so its first mark can be that base's "end:".
    marks = (e.strip() for r in data if ev >= 0 and ev < len(r) for e in r[ev].split(";"))
    if next((e for e in marks if e.startswith(("try:", "end:"))), "").startswith("end:base"):
        label, cur = "base", []
    for r in data:
        events = r[ev].split(";") if ev >= 0 and ev < len(r) and r[ev] else []
        for e in events:
            e = e.strip().split("##")[0]  # (UE 5.8 puts "##<seconds>" after each event: [EventTimestamps])
            if e.startswith("try:"):
                label, cur, since = e[4:], [], 0.0
            elif e.startswith("end:") and cur is not None:
                segs.append((label, cur))
                cur = None
        if cur is None:
            continue
        ms = float(r[ft]) if ft is not None and r[ft] else 16.0
        since += ms
        if since >= settle_ms:
            cur.append(r)
    return segs


def means(head, rows, ev):
    out = {}
    for i, name in enumerate(head):
        if i == ev:
            continue
        vals = []
        for r in rows:
            try:
                vals.append(float(r[i]))
            except (ValueError, IndexError):
                pass
        if vals:
            out[name] = sum(vals) / len(vals)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("csv")
    ap.add_argument("--out")
    ap.add_argument("--settle-ms", type=float, default=2000.0)
    ap.add_argument("--min-ms", type=float, default=0.3)
    a = ap.parse_args()
    head, ev, data = load(a.csv)
    segs = segments(head, ev, data, a.settle_ms)
    lines = []
    if not segs:
        lines.append("no try:/end: events in %s (was the sweep run?)" % a.csv)
    base = None
    first_base = True
    for label, rows in segs:
        if not rows:
            continue
        m = means(head, rows, ev)
        if label == "base":
            base = m
            if first_base:
                first_base = False
                gpu = sorted(((v, k) for k, v in m.items() if k.startswith("GPU/")), reverse=True)
                lines.append("BASE (%d frames): %s" % (len(rows), ", ".join("%s %.2f" % (k, m[k]) for k in KEY if k in m)))
                lines.append("  costliest GPU passes: " + ", ".join("%s %.2f" % (k[4:], v) for v, k in gpu[:30]))
                vsm = [(k, v) for k, v in m.items() if "VSM" in k or "VirtualShadow" in k]
                if vsm:
                    lines.append("  shadows: " + ", ".join("%s %.0f" % (k, v) for k, v in vsm[:20]))
            continue
        if base is None:
            continue
        moved = []
        for k, v in m.items():
            if k not in base:
                continue
            d = v - base[k]
            is_ms = k.startswith("GPU/") or k in KEY[:5]
            if is_ms and abs(d) >= a.min_ms:
                moved.append((abs(d), "%s %+.2f" % (k, d)))
            elif not is_ms and k in KEY and abs(d) >= max(1.0, 0.05 * abs(base[k])):
                moved.append((0.0, "%s %+.0f" % (k, d)))
        moved.sort(reverse=True)
        lines.append("%s (%d frames): %s" % (label, len(rows), ", ".join(t for _, t in moved[:16]) or "nothing moved"))
    text = "\n".join(lines)
    if a.out:
        with open(a.out, "w", encoding="utf-8") as f:
            f.write(text + "\n")
    print(text)


if __name__ == "__main__":
    sys.exit(main())

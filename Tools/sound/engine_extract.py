"""Working from recordings that do not fit the checklist (engine plan, 12 Dec 2026; E1-E3, 14 Dec 2026).

The person (12 Dec): they can't record every engine to the checklist and will bring whatever they can find, so "develop a
technique to extract sounds from a rev of an engine". This takes ANY recording of one engine (a start, some revving, a
drive past, a slow sweep) and gets out of it what the game's granular engine needs (Sim/TruckSound/Granular, played by
the MetaSound node DI Granular Engine):

  1. TRACK THE REVS. An engine's sound is a train of firing pulses; their rate is the revs (Hz x 120 / cylinders for a
     four-stroke). A comb of harmonics is scored at every candidate rate in short windows (a few firings long), and the
     best path through them is followed (a dynamic programme that will not let the revs jump further than an engine's
     flywheel allows between two windows), so every instant gets a measured rpm and a confidence.
  2. CUT IT INTO GRAINS at the firing pulses: each grain is one whole engine cycle (as many firings as cylinders,
     starting at a pulse), tagged with its own rpm and whether the revs were rising (PULLING: under throttle) or falling
     (COASTING: foot off), and its loudness.
  3. FIND THE EVENTS by their shape: the starter turning before the first firings (cranking), the catch (firing begins),
     and the shut-off (firing ends, running down to silence).
  4. REPORT what it covers: the speed range, seconds at each speed pulling and coasting, gaps, how clean it is, and
     whether it is usable (right cylinder count assumed; wide rev travel; engine dominant; not clipped).
  5. Optionally WRITE A GRAIN BANK (--bank NAME): Data/Sounds/Engines/NAME_grains.wav (mono 16-bit, 48 kHz, the grains end
     to end) and NAME_grains.json (each grain's start, length, rpm, pull/coast, gain), which the game reads at run time.
     Several recordings of the same engine can go into one bank (their loudness and tone matched to the first).

    python3 Tools/sound/engine_extract.py REC.wav --cyl 4 [--idle 650] [--max 4200] [--report out.json]
    python3 Tools/sound/engine_extract.py A.wav B.m4a --cyl 6 --bank wayfarer --idle 600 --max 3200

Needs numpy and ffmpeg (reads any format ffmpeg does). Deterministic. A recording's licence must allow reuse before a bank
made from it is committed (the repository is public): log it in Data/Sounds/Engines/CREDITS.md.
"""
import argparse
import json
import os
import subprocess
import sys

import numpy as np
from numpy.fft import rfft, irfft

R = 48000
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(ROOT, "Data", "Sounds", "Engines")


# ---- reading and writing ----------------------------------------------------------------------------------------
def read(path):
    pcm = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-ac", "1", "-ar", str(R), "-f", "s16le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(pcm, dtype=np.int16).astype(np.float64) / 32768.0


def write(path, x):
    pcm = (np.clip(x, -1, 1) * 32767).astype("<i2").tobytes()
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "s16le", "-ar", str(R), "-ac", "1", "-i", "-", path],
                   input=pcm, check=True)


def db(x):
    return 20 * np.log10(np.sqrt(np.mean(x * x)) + 1e-12)


# ---- 1. tracking the revs ---------------------------------------------------------------------------------------
def comb_scores(x, cands, win, hop, top_hz=1400.0):
    """For each window, how strongly each candidate firing rate's harmonics stand out: subharmonic summation on the
    whitened log spectrum (its peaks above the local mean, its troughs below), harmonics up to top_hz. A true firing rate
    gathers every peak; twice it only every other one; half of it the troughs between as well: so the firing rate itself
    wins, which a plain on/off contrast did not (it took a four-cylinder's idle, whose fundamental the microphone barely
    caught, for three times its revs)."""
    seg = int(win * R)
    N = 1 << int(np.ceil(np.log2(seg * 4)))
    fr = R / N
    han = np.hanning(seg)
    starts = list(range(0, max(1, len(x) - seg), int(hop * R)))
    S = np.zeros((len(starts), len(cands)))
    K = np.arange(1, 25)
    idx = np.rint(np.outer(cands, K) / fr).astype(int)
    F = np.outer(cands, K)
    use = F <= top_hz
    # (Weighted by frequency, not harmonic number, so every candidate is judged over the same stretch of spectrum: the
    # true rate then gathers every peak there, its double only every other one, its half the troughs between too.)
    w = use / (1.0 + F / 500.0)
    sm = max(3, int(40.0 / fr)) | 1
    box = np.ones(sm) / sm
    for i, s in enumerate(starts):
        L = np.log(np.abs(rfft(x[s:s + seg] * han, n=N)) + 1e-9)
        Lw = L - np.convolve(L, box, "same")
        S[i] = (Lw[np.minimum(idx, len(Lw) - 1)] * w).sum(1)
    return np.array(starts), S


def track(x, cyl, lo_rpm, hi_rpm, win=0.18, hop=0.03, max_jump=0.12, start_rpm=0.0):
    """The revs through the recording: (times s, rpm, confidence 0..1, level dB) per window. start_rpm: the revs at the
    start if known (the rev counter read out, the engine's idle): the path starts there, and as it can never jump an
    octave, that settles which octave the whole recording is read in (a four-cylinder's firing and its second harmonic
    can score alike)."""
    rpm_c = np.exp(np.linspace(np.log(lo_rpm), np.log(hi_rpm), 260))
    f_c = rpm_c * cyl / 120.0
    starts, S = comb_scores(x, f_c, win, hop)
    T, C = S.shape
    # Each window's scores against its own spread: a strong peak is a sure reading, a flat row none.
    Z = (S - S.mean(1, keepdims=True)) / (S.std(1, keepdims=True) + 1e-9)
    step = np.log(rpm_c[1] / rpm_c[0])
    reach = max(1, int(np.ceil(np.log(1 + max_jump) / step)))
    # Viterbi: the best path with moves of at most `reach` bins a window (an octave jump is never allowed, which is
    # what keeps the harmonics' half and double rates from being taken), a small cost for moving at all.
    D = Z[0].copy()
    if start_rpm > 0:
        D += 8.0 * np.exp(-np.log(rpm_c / start_rpm) ** 2 / (2 * 0.08 ** 2)) - 8.0
    back = np.zeros((T, C), dtype=np.int32)
    for t in range(1, T):
        best = np.full(C, -1e18)
        arg = np.zeros(C, dtype=np.int32)
        for d in range(-reach, reach + 1):
            sh = np.roll(D, d) - 0.04 * abs(d)
            if d > 0:
                sh[:d] = -1e18
            elif d < 0:
                sh[d:] = -1e18
            m = sh > best
            best[m] = sh[m]
            arg[m] = (np.arange(C) - d)[m]
        D = best + Z[t]
        back[t] = arg
    path = np.zeros(T, dtype=np.int32)
    path[-1] = int(np.argmax(D))
    for t in range(T - 1, 0, -1):
        path[t - 1] = back[t, path[t]]
    rpm = rpm_c[path]
    conf = np.clip(Z[np.arange(T), path] / 4.0, 0, 1)
    seg = int(win * R)
    lev = np.array([db(x[s:s + seg]) for s in starts])
    times = (starts + seg / 2) / R
    return times, rpm, conf, lev


# ---- 2. grains ---------------------------------------------------------------------------------------------------
def pulses(x, times, rpm, cyl, conf, min_conf):
    """The firing pulses: on the envelope, the strongest point in each firing interval the track says is there."""
    k = R // 2000
    env = np.convolve(np.abs(x), np.ones(k) / k, "same")
    out = []
    t = 0.0
    end = len(x) / R
    while t < end:
        i = min(len(times) - 1, max(0, int(np.searchsorted(times, t))))
        if conf[i] < min_conf:
            t += 0.02
            continue
        period = 120.0 / (rpm[i] * cyl)
        a, b = int(t * R), int((t + period) * R)
        if b >= len(x):
            break
        p = a + int(np.argmax(env[a:b]))
        if out and p - out[-1] < 0.5 * period * R:
            t = (p + 0.6 * period * R) / R
            continue
        out.append(p)
        t = (p + 0.6 * period * R) / R
    return np.array(out, dtype=np.int64)


def grains(x, times, rpm, conf, lev, cyl, min_conf=0.35, whole=False):
    """One engine cycle per grain, from a firing pulse to the pulse `cyl` firings on. whole: every cycle of the take
    end to end (a take bank's marks: none left out, so the recording runs on unbroken; tagged with the track's revs)."""
    P = pulses(x, times, rpm, cyl, conf, 0.0 if whole else min_conf)
    out = []
    i = 0
    while i + cyl < len(P):
        a, b = int(P[i]), int(P[i + cyl])
        L = b - a
        g_rpm = 120.0 * R / L          # (a whole cycle: two turns)
        mid = (a + b) / 2 / R
        j = min(len(times) - 1, int(np.searchsorted(times, mid)))
        # (The tracker's reading must agree with the pulses' within 8 %: else it is a missed or a doubled pulse.)
        if whole and abs(g_rpm / rpm[j] - 1) >= 0.08:
            g_rpm = float(rpm[j])   # (a missed or doubled pulse: the track's reading, the cycle as cut)
        if whole or (conf[j] >= min_conf and abs(g_rpm / rpm[j] - 1) < 0.08):
            # Pulling or coasting: the revs over the half second about it.
            j0, j1 = max(0, j - 8), min(len(times) - 1, j + 8)
            slope = (np.log(rpm[j1]) - np.log(rpm[j0])) / max(1e-6, times[j1] - times[j0])
            out.append({"a": a, "len": L, "rpm": float(g_rpm), "pull": bool(slope >= -0.05), "db": float(db(x[a:b])),
                        "conf": float(conf[j]), "slope": float(slope)})
        i += cyl
    return out


# ---- 3. events ---------------------------------------------------------------------------------------------------
def events(x, times, rpm, conf, lev, min_conf=0.35):
    """Cranking (sound but no confident firing, before the first run), the catch, and the shut-off."""
    loud = lev > (np.percentile(lev, 95) - 35)
    firing = (conf >= min_conf) & loud
    ev = []
    run = None
    for t in range(len(times)):
        if firing[t] and run is None:
            run = t
        if (not firing[t] or t == len(times) - 1) and run is not None:
            if t - run > 15:   # (half a second and more of firing)
                ev.append(("run", float(times[run]), float(times[t])))
            run = None
    out = []
    for k, (_, a, b) in enumerate(ev):
        before = (times < a) & (times > (ev[k - 1][2] if k else -1)) & loud
        if before.sum() > 8:
            out.append({"kind": "crank", "from": float(times[before][0]), "to": a})
            out.append({"kind": "catch", "at": a})
        after = (times > b) & loud
        if b < times[-1] - 0.5 and after.sum() > 4:
            out.append({"kind": "shutoff", "at": b})
    return [{"kind": "running", "from": a, "to": b} for (_, a, b) in ev] + out


# ---- 4. the report -----------------------------------------------------------------------------------------------
def report(name, x, cyl, G, times, rpm, conf, lev, ev, idle, top):
    bins = np.arange(int(min(idle, 400) // 100) * 100, int(top * 1.15 // 100) * 100 + 100, 100)
    pull = np.zeros(len(bins) - 1)
    coast = np.zeros(len(bins) - 1)
    for g in G:
        k = np.searchsorted(bins, g["rpm"]) - 1
        if 0 <= k < len(pull):
            (pull if g["pull"] else coast)[k] += g["len"] / R
    have = [(int(bins[k]), round(pull[k], 2), round(coast[k], 2)) for k in range(len(pull)) if pull[k] + coast[k] > 0]
    gaps = []
    want = [(int(bins[k]), int(bins[k + 1])) for k in range(len(pull)) if bins[k] >= idle * 0.9 and bins[k + 1] <= top * 1.02]
    for lo, hi in want:
        k = np.searchsorted(bins, lo)
        if pull[k] + coast[k] < 0.25:
            gaps.append([lo, hi])
    sure = conf >= 0.35
    lo_rpm = float(np.percentile(rpm[sure], 2)) if sure.any() else 0
    hi_rpm = float(np.percentile(rpm[sure], 98)) if sure.any() else 0
    clipped = float(np.mean(np.abs(x) > 0.985))
    noise = float(np.percentile(lev, 5))
    usable = []
    if hi_rpm < lo_rpm * 1.6:
        usable.append("narrow rev travel (%.0f-%.0f rpm): mostly one speed" % (lo_rpm, hi_rpm))
    if clipped > 1e-4:
        usable.append("clipped (%.2f %% of samples at full scale)" % (clipped * 100))
    if sure.mean() < 0.4:
        usable.append("the firing is hard to follow (%.0f %% of the recording sure): other sounds over the engine?" % (sure.mean() * 100))
    return {
        "file": name, "cylinders": cyl, "seconds": round(len(x) / R, 2),
        "rpm_range": [round(lo_rpm), round(hi_rpm)], "sure_share": round(float(sure.mean()), 2),
        "grains": len(G), "grain_seconds": round(sum(g["len"] for g in G) / R, 2),
        "coverage_100rpm": have, "gaps": gaps, "events": ev,
        "level_db": round(db(x), 1), "quietest_5pc_db": round(noise, 1), "clipped": round(clipped, 6),
        "problems": usable, "usable": not usable or (len(usable) == 1 and "narrow" in usable[0]),
        "track": [[round(float(t), 3), round(float(r)), round(float(c), 2)] for t, r, c in zip(times[::5], rpm[::5], conf[::5])],
    }


# ---- 5. the bank -------------------------------------------------------------------------------------------------
def bank(name, items, idle, top, cyl, keep_per_bin=24):
    """The grains of every recording, the best of each 2 % band of revs (pull and coast kept apart), end to end."""
    picked = []
    ref_db = None
    for x, G in items:
        lvl = np.array([g["db"] for g in G]) if G else np.array([0.0])
        if ref_db is None:
            ref_db = float(np.median(lvl))
        trim = ref_db - float(np.median(lvl))   # (a second recording at the first one's loudness)
        for g in G:
            picked.append((g, x, trim))
    if not picked:
        raise SystemExit("no grains to bank")
    # Not engine: a cycle cut from the hush between takes (under -45 dBFS), or one far quieter or louder than the cycles
    # recorded at about its revs (a hand over the microphone, a door, the starter's whine), is left out.
    def level(e):
        return e[0]["db"] + e[2]
    kept = []
    for e in picked:
        if level(e) < -45:
            continue
        near = [level(o) for o in picked if abs(np.log(o[0]["rpm"] / e[0]["rpm"])) < np.log(1.15) and level(o) >= -45]
        if len(near) >= 3 and abs(level(e) - float(np.median(near))) > 6:
            continue
        kept.append(e)
    print("bank %s: %d of %d cycles kept (%d too quiet or out of step with their neighbours)" % (name, len(kept), len(picked), len(picked) - len(kept)))
    picked = kept
    band = lambda r: int(np.floor(np.log(r) / np.log(1.02)))
    by = {}
    for g, x, trim in picked:
        by.setdefault((band(g["rpm"]), g["pull"]), []).append((g, x, trim))
    pcm = []
    meta = []
    at = 0
    xf = int(0.002 * R)   # (each grain keeps 2 ms of the next cycle's start after it, for the join's crossfade)
    for key in sorted(by):
        L = sorted(by[key], key=lambda e: -e[0]["conf"])[:keep_per_bin]
        for g, x, trim in L:
            seg = x[g["a"]: g["a"] + g["len"] + xf] * 10 ** (trim / 20)
            if len(seg) < g["len"] + xf:
                continue
            pcm.append(seg)
            meta.append({"start": at, "len": int(g["len"]), "rpm": round(g["rpm"], 1), "pull": g["pull"], "db": round(g["db"] + trim, 1)})
            at += len(seg)
    data = np.concatenate(pcm)
    peak = np.max(np.abs(data))
    if peak > 0.97:
        data *= 0.97 / peak
    os.makedirs(OUT, exist_ok=True)
    write(os.path.join(OUT, name + "_grains.wav"), data)
    rp = [m["rpm"] for m in meta]
    plan = {"bank": name, "rate": R, "cylinders": cyl, "xfade": xf, "idle_rpm": idle, "top_rpm": top,
            "lowest_rpm": min(rp), "highest_rpm": max(rp), "grains": sorted(meta, key=lambda m: (not m["pull"], m["rpm"]))}
    with open(os.path.join(OUT, name + "_grains.json"), "w") as f:
        json.dump(plan, f, indent=1)
    return plan


def take_bank(name, x, G, idle, top, cyl):
    """ONE recording kept whole, in its own order (the person, 14 Dec 2026: cycles mixed from many takes came out
    "incoherent, different rates, tones and amplitude"). The whole take is the bank's sound; each cycle is a mark in it,
    so the engine plays the take forward as recorded and only moves within it when the revs asked for are elsewhere."""
    G = [g for g in G if g["db"] > -45]
    if not G:
        raise SystemExit("no grains to bank")
    a0 = max(0, G[0]["a"] - int(0.01 * R))
    a1 = min(len(x), G[-1]["a"] + G[-1]["len"] + int(0.05 * R))
    data = np.array(x[a0:a1], dtype=np.float64)
    peak = np.max(np.abs(data))
    if peak > 0.97:
        data *= 0.97 / peak
    os.makedirs(OUT, exist_ok=True)
    write(os.path.join(OUT, name + "_grains.wav"), data)
    meta = [{"start": int(g["a"] - a0), "len": int(g["len"]), "rpm": round(g["rpm"], 1), "pull": g["pull"], "db": round(g["db"], 1)} for g in G]
    rp = [m["rpm"] for m in meta]
    plan = {"bank": name, "mode": "take", "rate": R, "cylinders": cyl, "xfade": int(0.005 * R), "idle_rpm": idle, "top_rpm": top,
            "lowest_rpm": min(rp), "highest_rpm": max(rp), "seconds": round(len(data) / R, 2), "grains": meta}
    with open(os.path.join(OUT, name + "_grains.json"), "w") as f:
        json.dump(plan, f, indent=1)
    return plan


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("files", nargs="+")
    ap.add_argument("--cyl", type=int, required=True, help="cylinders (a four-stroke)")
    ap.add_argument("--idle", type=float, default=0, help="the engine's idle, rpm (0: taken from the recording)")
    ap.add_argument("--max", type=float, default=0, help="the engine's governed top, rpm (0: 2600 diesel-like, or the recording's)")
    ap.add_argument("--lo", type=float, default=300)
    ap.add_argument("--hi", type=float, default=5500)
    ap.add_argument("--start", default="", help="each file's revs at its start, comma separated (0: unknown)")
    ap.add_argument("--report", default="", help="write the report(s) here as JSON")
    ap.add_argument("--bank", default="", help="write a grain bank Data/Sounds/Engines/<bank>_grains.wav + .json")
    ap.add_argument("--take", action="store_true", help="the bank is the FIRST file alone, kept whole and in order (the way to make one)")
    a = ap.parse_args()
    reps, items = [], []
    starts = [float(v) for v in a.start.split(",")] if a.start else []
    for n, path in enumerate(a.files):
        x = read(path)
        times, rpm, conf, lev = track(x, a.cyl, a.lo, a.hi, start_rpm=starts[n] if n < len(starts) else 0.0)
        # The octave: the tracker reads the strongest periodicity, which on some engines (a cross-plane V8's burble, a
        # four whose fundamental the microphone missed) is half or twice the firing. Where the engine's idle is known,
        # the recording's slowest steady revs (its 5th percentile) are taken to be at or above it, never under 0.7 of it.
        sure = conf >= 0.35
        anchor = (starts[n] if n < len(starts) and starts[n] > 0 else 0) or a.idle
        if anchor and sure.any():
            low = float(np.percentile(rpm[sure], 5))
            k = 0
            while low * 2 ** k < 0.7 * anchor and k < 2:
                k += 1
            while low * 2 ** k > 2.2 * anchor and k > -2:
                k -= 1
            if k:
                print("%s: read an octave %s (x%g): its slowest %.0f rpm against an idle of %.0f" % (
                    os.path.basename(path), "up" if k > 0 else "down", 2.0 ** k, low, anchor))
                rpm = rpm * 2.0 ** k
        G = grains(x, times, rpm, conf, lev, a.cyl, whole=a.take and n == 0)
        ev = events(x, times, rpm, conf, lev)
        if n == 0:
            first_ev = ev
        sure = conf >= 0.35
        idle = a.idle or (float(np.percentile(rpm[sure], 5)) if sure.any() else 600)
        top = a.max or (float(np.percentile(rpm[sure], 99)) if sure.any() else 2600)
        rep = report(os.path.basename(path), x, a.cyl, G, times, rpm, conf, lev, ev, idle, top)
        reps.append(rep)
        items.append((x, G))
        print("%s: %.1f s, %d grains (%.1f s), %s-%s rpm, %.0f %% sure, gaps %s%s" % (
            rep["file"], rep["seconds"], rep["grains"], rep["grain_seconds"], rep["rpm_range"][0], rep["rpm_range"][1],
            rep["sure_share"] * 100, rep["gaps"][:6], (" PROBLEMS: " + "; ".join(rep["problems"])) if rep["problems"] else ""))
        for e in ev:
            print("    ", e)
    if a.report:
        with open(a.report, "w") as f:
            json.dump(reps if len(reps) > 1 else reps[0], f, indent=1)
    if a.bank:
        idle = a.idle or min(r["rpm_range"][0] for r in reps)
        top = a.max or max(r["rpm_range"][1] for r in reps)
        if a.take:
            # Only where the engine is running steadily on its own: not its crank, catch or run-down (a take's events).
            run = [(e["from"], e["to"]) for e in first_ev if e["kind"] == "running"]
            G0 = [g for g in items[0][1] if any(f + 0.3 <= g["a"] / R and g["a"] / R + g["len"] / R <= t - 0.3 for f, t in run)] if run else items[0][1]
            plan = take_bank(a.bank, items[0][0], G0, idle, top, a.cyl)
        else:
            plan = bank(a.bank, items, idle, top, a.cyl)
        print("bank %s: %d grains, %.0f-%.0f rpm" % (a.bank, len(plan["grains"]), plan["lowest_rpm"], plan["highest_rpm"]))


if __name__ == "__main__":
    main()

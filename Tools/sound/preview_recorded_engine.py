#!/usr/bin/env python3
"""Offline preview of a kind's engine as the game plays it (Sim/TruckSound/RecordedEngine + V3/EngineBed): a start
(crank, then its catch with the loops coming up under its tail), idle, a rev up to her governed top, held, back down to
idle, shut off. Same maths as the game: her revs put into the set's (SetRpm), each loop's share at equal power between
the two either side on a scale of ratios (Weights), each loop's rate her pitch x set rpm / its own (clamped 0.25..1.6),
her body (the loops an octave down under a 450 Hz low-pass).

    python3 Tools/sound/preview_recorded_engine.py ranger drover scout --out /mnt/project-files/soundscape/mixed
"""
import argparse
import json
import math
import os
import re
import subprocess
import sys

import numpy as np
from scipy.signal import butter, lfilter

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
ENG = os.path.join(ROOT, "Data", "Sounds", "Engines")
R = 48000
CRANK_RPM = 165


def read(name):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", os.path.join(ENG, name + ".wav"), "-ac", "1", "-ar", str(R), "-f", "f32le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(np.float64)


def kind_range(kind):
    s = open(os.path.join(ROOT, "Data", "Sim", "Vehicles", kind + ".json")).read()
    g = lambda k: float(re.search(r'"%s"\s*:\s*([0-9.]+)' % k, s).group(1))
    return g("idleRpm"), g("maxRpm")


def set_rpm(S, rpm, kidle, kmax):
    idle, top = S["idle_rpm"], S["loops"][-1]["rpm"] * 1.1
    if rpm <= kidle:
        return idle * rpm / kidle
    k = math.log(top / idle) / math.log(kmax / kidle)
    return idle * (rpm / kidle) ** k


def weights(S, r):
    L = [l["rpm"] for l in S["loops"]]
    w = [0.0] * len(L)
    if r <= L[0]:
        w[0] = 1
    elif r >= L[-1]:
        w[-1] = 1
    else:
        i = 0
        while r > L[i + 1]:
            i += 1
        u = math.log(r / L[i]) / math.log(L[i + 1] / L[i])
        w[i], w[i + 1] = math.cos(u * math.pi / 2), math.sin(u * math.pi / 2)
    return w


def play_loop(x, rate, pos0=0.0):
    """x read round and round at a rate per output sample."""
    ph = pos0 + np.cumsum(rate)
    i = np.floor(ph).astype(np.int64)
    f = ph - i
    return x[i % len(x)] * (1 - f) + x[(i + 1) % len(x)] * f


def preview(kind, J):
    K = J["kinds"][kind]
    S = J["sets"][K["set"]]
    kidle, kmax = kind_range(kind)
    loops = [read(l["name"]) for l in S["loops"]]
    # her revs through the take (s, rpm): idle 3 s, up to the top over 6 s, held 2 s, down over 4 s, idle 3 s
    legs = [(3, kidle, kidle), (6, kidle, kmax), (2, kmax, kmax), (4, kmax, kidle), (3, kidle, kidle)]
    rpm = np.concatenate([np.exp(np.linspace(math.log(a), math.log(b), int(t * R))) for t, a, b in legs])
    sr = np.array([set_rpm(S, r, kidle, kmax) for r in rpm[::480]])
    sr = np.interp(np.arange(len(rpm)) / 480, np.arange(len(sr)), sr)
    run = np.zeros(len(rpm))
    for i, (l, x) in enumerate(zip(S["loops"], loops)):
        w = np.array([weights(S, r)[i] for r in sr[::480]])
        w = np.interp(np.arange(len(rpm)) / 480, np.arange(len(w)), w)
        if w.max() < 1e-4:
            continue
        rate = np.clip(K["pitch"] * sr / l["rpm"], 0.25, 1.6)
        run += play_loop(x, rate) * w * l.get("gain", 1.0)
    if K.get("body", 0) > 0:
        b, a = butter(2, 450 / (R / 2))
        oct_down = np.interp(np.arange(len(run)) * 0.5, np.arange(len(run)), run)
        run += lfilter(b, a, oct_down) * K["body"]
    # the start: 1.6 s of crank at a healthy speed, then the warm catch with the loops coming up under its tail
    ck = [c for c in S["cranks"] if abs(c["speed"] - 0.9) < 0.01][0]
    crank = play_loop(read(ck["name"]), np.full(int(1.6 * R), K.get("crank_pitch", 1.0)))
    cat = [c for c in S["catches"] if c["when"] == "warm"][0]
    catch = read(cat["name"])
    share = np.clip(np.arange(len(catch)) / len(catch), 0, 1)
    head = catch * (1 - share) ** 0.5
    run[:len(catch)] *= share[:len(run)] ** 0.5
    run[:len(catch)] += head[:len(run)]
    stop = read(S["shots"]["stop"])
    out = np.concatenate([crank, run, stop])
    pk = np.abs(out).max()
    return out / pk * 0.89 if pk > 0.89 else out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("kinds", nargs="+")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "engine_previews"))
    a = ap.parse_args()
    J = json.load(open(os.path.join(ENG, "engines.json")))
    os.makedirs(a.out, exist_ok=True)
    for k in a.kinds:
        y = preview(k, J)
        pcm = (np.clip(y, -1, 1) * 32767).astype("<i2").tobytes()
        p = os.path.join(a.out, k + ".mp3")
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(R), "-ac", "1", "-i", "-", "-b:a", "160k", p], input=pcm, check=True)
        n = len(y) // 2400
        lv = 20 * np.log10(np.sqrt((y[:n * 2400].reshape(n, 2400) ** 2).mean(1)) + 1e-9)
        t = lambda s: int(s * R / 2400)
        c0 = 1.6   # crank
        print("%-9s %s  idle %.1f dB, top held %.1f dB (+%.1f)" % (k, p, np.median(lv[t(c0 + 1.5):t(c0 + 3)]), np.median(lv[t(c0 + 9.2):t(c0 + 10.8)]),
                                                                   np.median(lv[t(c0 + 9.2):t(c0 + 10.8)]) - np.median(lv[t(c0 + 1.5):t(c0 + 3)])))


if __name__ == "__main__":
    main()

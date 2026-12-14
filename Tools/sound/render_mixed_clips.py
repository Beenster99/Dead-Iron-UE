#!/usr/bin/env python3
"""The person's own mixes, rendered for the game (engine plan, 14 Dec 2026).

The person trimmed every recording in the Engine clip mixer (Tools/sound/clipmix, the artifact "Engine clip mixer") and
saved each with a name (Tools/sound/clipmix/saved_clips.json). This renders each saved sound from the ORIGINAL
recording (Tools/sound/recordings) exactly as the mixer plays it, so what they heard is what the game gets:

  - the stretch they marked; a loop's last 'fade' ms blended into its start (the mixer's seam), a one-shot with 5 ms
    fades at its ends;
  - speed as the browser's playback rate (linear interpolation, the rhythm and pitch together);
  - the mixer's filters, as Web Audio defines them: bass low shelf 120 Hz, mid peaking 800 Hz (Q 0.8), high high shelf
    3 kHz, tone (-6 dB x tone low shelf 400 Hz, +8 dB x tone high shelf 1.5 kHz); a loop is filtered as it repeats, so
    its seam stays seamless;
  - grit (the tanh curve, 2x drive) and level.
Each file is scaled down to peak at -1 dBFS where the mix went over (the mixer's own limiter caught those peaks when
they heard it; clipping them here would add distortion they never heard). Wobble is left out of the file: the game adds its own slow wander while it plays (its depth is in the report).

    python3 Tools/sound/render_mixed_clips.py            # every saved sound -> build/sound_mixed/<id>.wav
    python3 Tools/sound/render_mixed_clips.py --only diesel-6cyl-idle
"""
import argparse
import json
import math
import os
import subprocess
import sys

import numpy as np
from scipy.signal import lfilter

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
REC = os.path.join(ROOT, "Tools", "sound", "recordings")
SAVED = os.path.join(ROOT, "Tools", "sound", "clipmix", "saved_clips.json")
OUT = os.path.join(ROOT, "build", "sound_mixed")   # (working files: the game gets the sets make_mixed_engines.py makes from them)
SR = 48000


def read(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(np.float64)


def write(path, x):
    x = np.clip(x, -1, 1)
    pcm = (x * 32767).astype("<i2").tobytes()
    with open(path, "wb") as f:
        n = len(pcm)
        f.write(b"RIFF" + (36 + n).to_bytes(4, "little") + b"WAVEfmt " + (16).to_bytes(4, "little"))
        f.write((1).to_bytes(2, "little") + (1).to_bytes(2, "little") + SR.to_bytes(4, "little"))
        f.write((SR * 2).to_bytes(4, "little") + (2).to_bytes(2, "little") + (16).to_bytes(2, "little"))
        f.write(b"data" + n.to_bytes(4, "little") + pcm)


def biquad(kind, f0, gain_db, q=None):
    """Web Audio's BiquadFilterNode coefficients (the Audio EQ Cookbook, as the spec gives them)."""
    A = 10 ** (gain_db / 40)
    w0 = 2 * math.pi * f0 / SR
    c, s = math.cos(w0), math.sin(w0)
    if kind == "peaking":
        al = s / (2 * q)
        b = [1 + al * A, -2 * c, 1 - al * A]
        a = [1 + al / A, -2 * c, 1 - al / A]
    else:
        al = s / 2 * math.sqrt(2)   # S = 1
        sa = 2 * math.sqrt(A) * al
        if kind == "lowshelf":
            b = [A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa)]
            a = [(A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa]
        else:
            b = [A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa)]
            a = [(A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa]
    return np.array(b) / a[0], np.array(a) / a[0]


def shape(x, s):
    for kind, f0, g, q in (("lowshelf", 120, s["bass"], None), ("peaking", 800, s["mid"], 0.8),
                           ("highshelf", 3000, s["high"], None), ("lowshelf", 400, -s["tone"] * 6, None),
                           ("highshelf", 1500, s["tone"] * 8, None)):
        if abs(g) > 1e-9:
            b, a = biquad(kind, f0, g, q)
            x = lfilter(b, a, x)
    q = round(s["grit"] * 20) / 20
    if q > 0:
        k = 1 + q * 30
        x = np.tanh(k * np.clip(x * (1 + q * 2), -1, 1)) / math.tanh(k)
    return x * 10 ** (s["level"] / 20) / (1 + q if q > 0 else 1)


def render(c):
    x = read(os.path.join(REC, c["recording"]))
    s = c["settings"]
    a, b = int(c["start"] * SR), min(len(x), int(c["end"] * SR))
    L = max(64, b - a)
    if c["play"] == "loop":
        F = min(int(s["fade"] / 1000 * SR), L // 2, len(x) - b)
        o = x[a:a + L].copy()
        if F > 0:
            u = (np.arange(F) + 0.5) / F * math.pi / 2
            o[:F] = x[a:a + F] * np.sin(u) + x[b:b + F] * np.cos(u)
        n = int(round(L / s["speed"]))
        pos = np.arange(n) * s["speed"]                  # read on round the loop
        i = np.floor(pos).astype(int)
        f = pos - i
        o = o[i % L] * (1 - f) + o[(i + 1) % L] * f
        y = shape(np.tile(o, 3), s)[n:2 * n]            # the middle pass: its filters have run round once already
    else:
        o = x[a:a + L].copy()
        fl = min(240, L // 4)
        o[:fl] *= np.arange(fl) / fl
        o[-fl:] *= (fl - np.arange(fl)) / fl
        n = int(L / s["speed"])
        pos = np.arange(n) * s["speed"]
        o = np.interp(pos, np.arange(L), o)
        y = shape(o, s)
    return y


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    rows = []
    for c in json.load(open(SAVED))["clips"]:
        if c.get("superseded_by") or (a.only and c["id"] != a.only):
            continue
        y = render(c)
        pk = float(np.max(np.abs(y)))
        if pk > 0.89:   # (as heard in the mixer, whose limiter caught its peaks: scaled, never clipped)
            y = y * 0.89 / pk
        write(os.path.join(OUT, c["id"] + ".wav"), y)
        rms = 20 * math.log10(math.sqrt(float(np.mean(y * y))) + 1e-9)
        rows.append((c["id"], c["play"], len(y) / SR, rms, 20 * math.log10(float(np.max(np.abs(y))) + 1e-9)))
    for r in rows:
        print("%-28s %-4s %6.2f s  rms %6.1f dBFS  peak %5.1f" % r)
    if not rows:
        sys.exit("nothing rendered")


if __name__ == "__main__":
    main()

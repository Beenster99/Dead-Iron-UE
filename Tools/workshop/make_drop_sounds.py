"""A part put down or dropped on the shed floor (Data/Sounds/Workshop/metal_drop_*.wav): a metal drop, as
the person asked for in 0.5.2 ("change put down noise to metal drop sound"; it was Dead Iron's bolt
dropping, a small tinkle).

  metal_drop_0..3   a steel panel or part landing on concrete: a hard first strike (Dead Iron's hammer on
                    a straight panel, slowed a little to sound heavier), the sheet's own ring (a few
                    inharmonic partials, as a plate rings), one smaller bounce and a short rattle of it
                    settling (Dead Iron's spanners clanging, quieter).

Run with any Python 3 with numpy:  python Tools/workshop/make_drop_sounds.py
Seeded, so the files come out the same every time. Tools/ue_build_workshop.py imports them with the rest.
"""
import os
import wave

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(ROOT, "Data", "Sounds", "DeadIron", "Tools")
OUT = os.path.join(ROOT, "Data", "Sounds", "Workshop")
RATE = 44100


def read(name):
    with wave.open(os.path.join(SRC, name)) as w:
        n, ch, sw = w.getnframes(), w.getnchannels(), w.getsampwidth()
        raw = w.readframes(n)
    a = np.frombuffer(raw, dtype=np.int16 if sw == 2 else np.int32).astype(np.float64)
    a /= 32768.0 if sw == 2 else 2147483648.0
    if ch > 1:
        a = a.reshape(-1, ch).mean(axis=1)
    return a / max(1e-6, np.max(np.abs(a)))


def slowed(a, rate):
    n = int(len(a) / rate)
    return np.interp(np.arange(n) * rate, np.arange(len(a)), a)


def ring(rng, base, seconds):
    # A steel sheet's ring: partials at a plate's inharmonic ratios, each with its own decay.
    t = np.arange(int(seconds * RATE)) / RATE
    out = np.zeros_like(t)
    for ratio, amp, decay in ((1.0, 1.0, 5.0), (2.32, 0.7, 7.5), (3.86, 0.5, 10.0), (6.3, 0.32, 15.0), (9.5, 0.2, 22.0)):
        f = base * ratio * rng.uniform(0.97, 1.03)
        out += amp * np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * np.exp(-decay * t)
    return out / np.max(np.abs(out))


def add(dst, src, at, gain):
    i = int(at * RATE)
    n = min(len(src), len(dst) - i)
    if n > 0:
        dst[i:i + n] += src[:n] * gain


def write(name, a):
    a = a / max(1e-6, np.max(np.abs(a))) * 0.85
    fade = int(0.02 * RATE)
    a[-fade:] *= np.linspace(1, 0, fade)
    with wave.open(os.path.join(OUT, name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((np.clip(a, -1, 1) * 32767).astype(np.int16).tobytes())


def main():
    rng = np.random.default_rng(5202)
    hits = [read("hit-A_%02d.wav" % i) for i in range(10)]
    clinks = [read("clink-A_%02d.wav" % i) for i in range(8)]
    clinks = [c for c in clinks if len(c) > 200]
    for k in range(4):
        out = np.zeros(int(1.1 * RATE))
        strike = slowed(hits[(k * 3) % len(hits)], rng.uniform(0.78, 0.9))
        add(out, strike, 0.0, 1.0)
        add(out, ring(rng, rng.uniform(170, 260), 1.0), 0.002, 0.55)
        bounce_at = rng.uniform(0.09, 0.15)
        add(out, slowed(hits[(k * 3 + 5) % len(hits)], rng.uniform(0.95, 1.1)), bounce_at, 0.35)
        add(out, ring(rng, rng.uniform(200, 300), 0.6), bounce_at, 0.2)
        at = bounce_at + rng.uniform(0.05, 0.08)
        for j in range(3):
            add(out, clinks[(k + j) % len(clinks)], at, 0.18 / (j + 1))
            at += rng.uniform(0.03, 0.06)
        write("metal_drop_%d.wav" % k, out)
    print("4 metal drops written to %s" % OUT)


if __name__ == "__main__":
    main()

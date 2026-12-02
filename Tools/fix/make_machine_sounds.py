"""The special machines' fault sounds (Data/Sounds/Workshop, fault-finding stage D5, Docs/Diagnosis.md
"Special machines (D5)"). Each is an extra layer played over her own sounds while the fault is there; none
replaces, re-records or re-mixes an existing sound (the person: keep the start sounds).

  sprocket_clack_0..1   a worn sprocket letting the track jump a tooth: a heavy steel clack (Dead Iron's
                        hammer on a straight panel, slowed right down) with the track's links rattling after
  coupling_clunk_0..1   a worn towing eye's play taken up: a dull knock of steel on steel (Dead Iron's
                        heavy hit, slowed) and a short low ring of the drawbar
  winch_squeal_0        a slipping winch clutch: Dead Iron's squeal, slowed and roughened, a second long
  air_hiss_0            a split air line coupling: filtered noise with a slight flutter (loops)
  cable_ping_0          a frayed cable's strand going: a sharp high ping and a short buzz

Run with any Python 3 with numpy:  python Tools/fix/make_machine_sounds.py
Seeded, so the files come out the same every time. Tools/ue_build_workshop.py imports them with the rest
(every .wav in Data/Sounds/Workshop) to /Game/Workshop/Sounds.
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


def ring(rng, base, seconds, decay=6.0):
    t = np.arange(int(seconds * RATE)) / RATE
    out = np.zeros_like(t)
    for ratio, amp, d in ((1.0, 1.0, 1.0), (2.32, 0.6, 1.5), (3.86, 0.35, 2.2)):
        f = base * ratio * rng.uniform(0.97, 1.03)
        out += amp * np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * np.exp(-decay * d * t)
    return out / np.max(np.abs(out))


def lowpass(a, k):
    # A simple one-pole low-pass, k in 0..1 (smaller: darker).
    out = np.empty_like(a)
    y = 0.0
    for i, x in enumerate(a):
        y += k * (x - y)
        out[i] = y
    return out


def add(dst, src, at, gain):
    i = int(at * RATE)
    n = min(len(src), len(dst) - i)
    if n > 0:
        dst[i:i + n] += src[:n] * gain


def write(name, a, loop=False):
    a = a / max(1e-6, np.max(np.abs(a))) * 0.85
    fade = int(0.02 * RATE)
    if not loop:
        a[-fade:] *= np.linspace(1, 0, fade)
    with wave.open(os.path.join(OUT, name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((np.clip(a, -1, 1) * 32767).astype(np.int16).tobytes())


def main():
    rng = np.random.default_rng(5505)
    hits = [read("hit-A_%02d.wav" % i) for i in range(10)]
    heavy = [read("hit-D_%02d.wav" % i) for i in range(5)]
    clinks = [c for c in (read("clink-A_%02d.wav" % i) for i in range(8)) if len(c) > 200]
    squeal = read("squeal-A_00.wav")

    for k in range(2):
        out = np.zeros(int(0.9 * RATE))
        add(out, slowed(heavy[k], rng.uniform(0.55, 0.65)), 0.0, 1.0)
        add(out, slowed(hits[k * 4], 0.6), 0.004, 0.5)
        add(out, ring(rng, rng.uniform(90, 120), 0.6, 5.0), 0.003, 0.4)
        at = 0.08
        for j in range(5):
            add(out, slowed(clinks[(k + j) % len(clinks)], 0.8), at, 0.25 / (1 + 0.4 * j))
            at += rng.uniform(0.035, 0.06)
        write("sprocket_clack_%d.wav" % k, out)

    for k in range(2):
        out = np.zeros(int(0.6 * RATE))
        add(out, lowpass(slowed(heavy[k + 2], rng.uniform(0.7, 0.8)), 0.25), 0.0, 1.0)
        add(out, ring(rng, rng.uniform(140, 180), 0.45, 9.0), 0.002, 0.25)
        write("coupling_clunk_%d.wav" % k, out)

    s = slowed(squeal, 0.8)
    s = np.tile(s, int(np.ceil(1.1 * RATE / len(s))))[: int(1.1 * RATE)]
    t = np.arange(len(s)) / RATE
    s = s * (0.75 + 0.25 * np.sin(2 * np.pi * 13 * t)) + 0.08 * rng.standard_normal(len(s))
    env = np.minimum(1, t / 0.05) * np.minimum(1, (t[-1] - t) / 0.15)
    write("winch_squeal_0.wav", s * env)

    n = int(2.0 * RATE)
    t = np.arange(n) / RATE
    noise = rng.standard_normal(n)
    hiss = noise - lowpass(noise, 0.08)  # high-passed: a thin hiss, not a roar
    flutter = 0.85 + 0.15 * np.sin(2 * np.pi * 0.5 * t) + 0.05 * np.sin(2 * np.pi * 7 * t)
    hiss *= flutter
    # Loop seam: cross-fade the tail into the head.
    x = int(0.1 * RATE)
    hiss[:x] = hiss[:x] * np.linspace(0, 1, x) + hiss[-x:] * np.linspace(1, 0, x)
    write("air_hiss_0.wav", hiss[:-x], loop=True)

    out = np.zeros(int(0.5 * RATE))
    add(out, ring(rng, 1850, 0.4, 10.0), 0.0, 1.0)
    add(out, slowed(hits[7], 1.4), 0.0, 0.4)
    buzz = rng.standard_normal(int(0.12 * RATE)) * np.exp(-np.arange(int(0.12 * RATE)) / RATE * 30)
    add(out, buzz, 0.01, 0.3)
    write("cable_ping_0.wav", out)
    print("machine fault sounds written to %s" % OUT)


if __name__ == "__main__":
    main()

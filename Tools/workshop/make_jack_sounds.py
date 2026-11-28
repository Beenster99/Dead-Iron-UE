"""The trolley jack's sounds (Data/Sounds/Workshop/jack_*.wav), made from Dead Iron's CC0 tool
recordings (Data/Sounds/DeadIron/Tools) so they sit with the rest of the workshop:

  jack_stroke_0..3  one stroke of the pump handle: the hydraulic pump's squelch, low and heavy (Dead
                    Iron's hand primer slowed), the handle's pawl clicking twice, a dull knock at the
                    bottom of the stroke.
  jack_creak_0..1   her weight coming onto the saddle: a slow metal groan (Dead Iron's squeal, slowed).
  jack_lower_0      the release valve cracked: oil hissing back, slow and soft (Dead Iron's spray, slowed).

Run with any Python 3 with numpy:  python Tools/workshop/make_jack_sounds.py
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
    return a


def slowed(a, rate):
    # Played slower (rate < 1): lower and longer, as a heavier thing.
    n = int(len(a) / rate)
    return np.interp(np.arange(n) * rate, np.arange(len(a)), a)


def lowpass(a, cut):
    k = np.exp(-2.0 * np.pi * cut / RATE)
    out = np.empty_like(a)
    y = 0.0
    for i, x in enumerate(a):
        y = (1 - k) * x + k * y
        out[i] = y
    return out


def at(buf, a, t, gain):
    i = int(t * RATE)
    end = min(len(buf), i + len(a))
    buf[i:end] += a[: end - i] * gain


def fade(a, fin=0.005, fout=0.05):
    a = a.copy()
    ni, no = int(fin * RATE), int(fout * RATE)
    if ni:
        a[:ni] *= np.linspace(0, 1, ni)
    if no:
        a[-no:] *= np.linspace(1, 0, no)
    return a


def write(name, a, peak=0.7):
    a = a / max(1e-9, np.max(np.abs(a))) * peak
    with wave.open(os.path.join(OUT, name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((np.clip(a, -1, 1) * 32767).astype(np.int16).tobytes())
    print("wrote", name, "%.2f s" % (len(a) / RATE))


def main():
    rng = np.random.default_rng(7)
    pumps = [read("pump-C_%02d.wav" % i) for i in range(10)]
    clicks = [read("ratchet-A_%02d.wav" % i) for i in range(10)]
    squeals = [read("squeal-A_%02d.wav" % i) for i in range(3)]
    spray = read("spray-B.wav")
    for k in range(4):
        buf = np.zeros(int(0.75 * RATE))
        # The pawl as the handle comes up, then the pump's squelch going down, and its knock at the bottom.
        at(buf, slowed(clicks[(2 * k) % 10], 0.55), 0.02, 0.35)
        at(buf, slowed(clicks[(2 * k + 1) % 10], 0.6), 0.11, 0.3)
        at(buf, lowpass(slowed(pumps[(3 * k) % 10], 0.62 + 0.03 * k), 2400), 0.16, 1.0)
        knock = lowpass(rng.standard_normal(int(0.06 * RATE)) * np.exp(-np.linspace(0, 9, int(0.06 * RATE))), 380)
        at(buf, knock, 0.16 + len(slowed(pumps[(3 * k) % 10], 0.62 + 0.03 * k)) / RATE * 0.85, 2.2)
        write("jack_stroke_%d.wav" % k, fade(buf, 0.002, 0.08), 0.75)
    for k in range(2):
        g = lowpass(slowed(squeals[k], 0.5 + 0.05 * k), 1800)
        write("jack_creak_%d.wav" % k, fade(g[: int(1.6 * RATE)], 0.08, 0.5), 0.45)
    hiss = lowpass(slowed(spray, 0.6), 3000)[: int(1.4 * RATE)]
    write("jack_lower_0.wav", fade(hiss, 0.05, 0.4), 0.4)


if __name__ == "__main__":
    main()

"""The parts book's telephone (Data/Sounds/Workshop/telephone_ring_0.wav): what you hear in the earpiece of
an old telephone when "Telephone the order" is pressed (the person, 2026-11-30: "it should make a ringing
tone (old style telephone)"). The handset comes off its rest with a click, the line hums, the old British
ringing tone purrs twice ("brr-brr ... brr-brr": 400 and 450 Hz together under a 25 Hz flutter, 0.4 s on,
0.2 s off, 0.4 s on), and the other end picks up with a clunk. Synthesised here (no recording), so it is
ours to use.

Run with any Python 3 with numpy:  python Tools/shop/make_shop_sounds.py [--check]
--check makes it in memory and fails if the file in the repository differs (CI keeps them in step).
Tools/ue_build_workshop.py imports it with the rest of Data/Sounds/Workshop (to /Game/Workshop/Sounds).
"""
import io
import os
import sys
import wave

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Data", "Sounds", "Workshop", "telephone_ring_0.wav")
RATE = 44100


def silence(length):
    return np.zeros(int(length * RATE))


def earpiece(a):
    """An old carbon line: nothing below about 300 Hz or above about 3 kHz (two one-pole filters)."""
    out = np.empty_like(a)
    lo = hi = 0.0
    k_lo = 1.0 - np.exp(-2 * np.pi * 3000.0 / RATE)
    k_hi = 1.0 - np.exp(-2 * np.pi * 300.0 / RATE)
    for i, x in enumerate(a):
        lo += k_lo * (x - lo)
        hi += k_hi * (lo - hi)
        out[i] = lo - hi
    return out


def click(length, seed, thump):
    """The handset's rest or the far end's switch: a short rattle of contacts over a low thump."""
    rng = np.random.RandomState(seed)
    n = int(length * RATE)
    t = np.arange(n) / RATE
    rattle = rng.uniform(-1.0, 1.0, n) * np.exp(-t / 0.012)
    return 0.4 * (0.8 * rattle + thump * np.sin(2 * np.pi * 180.0 * t) * np.exp(-t / 0.03))


def burr(length):
    t = np.arange(int(length * RATE)) / RATE
    tone = np.sin(2 * np.pi * 400.0 * t) + np.sin(2 * np.pi * 450.0 * t)
    flutter = 0.6 + 0.4 * np.sin(2 * np.pi * 25.0 * t)
    env = np.clip(np.minimum(t / 0.012, (length - t) / 0.02), 0.0, 1.0)
    return 0.5 * tone * flutter * env


def ring():
    rng = np.random.RandomState(7)
    brr = np.concatenate([burr(0.4), silence(0.2), burr(0.4)])
    a = np.concatenate([click(0.12, 1, 0.9), silence(0.25), brr, silence(1.1), brr, silence(0.35), click(0.16, 2, 1.4), silence(0.15)])
    # The line's own hiss and mains hum under it all, from the handset coming up.
    start = int(0.05 * RATE)
    t = np.arange(len(a) - start) / RATE
    a[start:] += 0.035 * rng.uniform(-1.0, 1.0, len(t)) + 0.03 * np.sin(2 * np.pi * 100.0 * t)
    a = earpiece(a)
    fade = int(0.05 * RATE)
    a[-fade:] *= np.linspace(1.0, 0.0, fade)
    return 0.6 * a / np.max(np.abs(a))


def wav_bytes(a):
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((np.clip(a, -1, 1) * 32767).astype("<i2").tobytes())
    return buf.getvalue()


def main(argv):
    data = wav_bytes(ring())
    if "--check" in argv:
        have = open(OUT, "rb").read() if os.path.isfile(OUT) else b""
        if have != data:
            raise SystemExit("telephone_ring_0.wav is not what make_shop_sounds.py makes: run it again")
        print("SHOP SOUNDS: PASS")
        return
    with open(OUT, "wb") as f:
        f.write(data)
    print("wrote %s (%.2f s)" % (OUT, (len(data) - 44) / 2 / RATE))


if __name__ == "__main__":
    main(sys.argv[1:])

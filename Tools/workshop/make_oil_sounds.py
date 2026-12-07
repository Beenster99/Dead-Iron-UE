"""The penetrating oil can's sounds (the person, 1 Dec 2026: "penetrating oil needs to squirt oil from
the nozzle and make a sound"). An aerosol can of penetrating oil with its thin straw in the spout:

    oil_squirt_on_0.wav    the actuator pressed down: a plastic click, then the spray catching
    oil_squirt_0.wav       held down: the spray through the straw, a sharp wet hiss with spatter (loops)
    oil_squirt_off_0.wav   let go: the valve shutting, the spray choking off and a last spit

Synthesised here (no recording), so they are ours to use. Filtered noise made in the frequency domain
over the whole length, so the loop meets itself with no join.

Run with any Python 3 with numpy:  python Tools/workshop/make_oil_sounds.py [--check]
--check makes them in memory and fails if a file in the repository differs.
Tools/ue_build_workshop.py imports them with the rest of Data/Sounds/Workshop.
"""
import io
import os
import sys
import wave

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Data", "Sounds", "Workshop")
RATE = 44100


def band(n, lo, hi, seed, tilt=0.0):
    """White noise of n samples, kept between lo and hi Hz (soft edges), circular (it loops)."""
    rng = np.random.default_rng(seed)
    spec = np.fft.rfft(rng.standard_normal(n))
    f = np.fft.rfftfreq(n, 1.0 / RATE)
    edge_lo = 1.0 / (1.0 + (lo / np.maximum(f, 1.0)) ** 4)
    edge_hi = 1.0 / (1.0 + (f / hi) ** 4)
    shape = edge_lo * edge_hi * (np.maximum(f, 1.0) / hi) ** tilt
    a = np.fft.irfft(spec * shape, n)
    return a / (np.max(np.abs(a)) + 1e-12)


def spatter(n, rate_hz, seed):
    """Wet crackle: short random ticks of the spray's droplets, about rate_hz a second (circular)."""
    rng = np.random.default_rng(seed)
    a = np.zeros(n)
    count = int(n / RATE * rate_hz)
    for at in rng.integers(0, n, count):
        L = int(RATE * (0.0015 + 0.002 * rng.random()))
        t = np.arange(L)
        tick = rng.standard_normal(L) * np.exp(-t / (L * 0.3))
        idx = (at + t) % n
        a[idx] += tick * (0.4 + 0.6 * rng.random())
    # (Kept bright: a droplet's tick, not a thump.)
    spec = np.fft.rfft(a)
    f = np.fft.rfftfreq(n, 1.0 / RATE)
    a = np.fft.irfft(spec * (1.0 / (1.0 + (1800.0 / np.maximum(f, 1.0)) ** 2)), n)
    return a / (np.max(np.abs(a)) + 1e-12)


def hiss(n, seed):
    # The spray: the main hiss high and sharp, a softer body under it, the droplets' spatter, and the
    # pressure wavering a little (a slow beat that divides the loop exactly, so it still loops).
    a = 0.62 * band(n, 3800, 9500, seed, 0.3) + 0.28 * band(n, 1200, 3600, seed + 1) + 0.22 * spatter(n, 90, seed + 2)
    t = np.arange(n) / RATE
    beat = 1.0 + 0.08 * np.sin(2 * np.pi * (round(n / RATE * 7) / (n / RATE)) * t)
    return a * beat


def click(seed):
    rng = np.random.default_rng(seed)
    L = int(0.018 * RATE)
    t = np.arange(L) / RATE
    # A stiff plastic actuator going down: a bright knock with a short ring.
    knock = rng.standard_normal(L) * np.exp(-t / 0.0025)
    ring = np.sin(2 * np.pi * 2300 * t) * np.exp(-t / 0.006) * 0.5
    a = knock + ring
    return a / np.max(np.abs(a))


def on():
    n = int(0.32 * RATE)
    t = np.arange(n) / RATE
    h = hiss(n, 11)
    env = np.clip((t - 0.012) / 0.05, 0.0, 1.0) * np.clip((0.32 - t) / 0.06, 0.0, 1.0)
    a = 0.55 * h * env
    c = click(5)
    a[: len(c)] += 0.6 * c
    # A first spit as the liquid reaches the straw.
    spit = band(int(0.04 * RATE), 900, 4000, 21) * np.exp(-np.arange(int(0.04 * RATE)) / (0.012 * RATE))
    s0 = int(0.03 * RATE)
    a[s0: s0 + len(spit)] += 0.35 * spit
    return a


def loop():
    n = int(1.2 * RATE)
    return 0.5 * hiss(n, 31)


def off():
    n = int(0.22 * RATE)
    t = np.arange(n) / RATE
    h = hiss(n, 41) * np.exp(-t / 0.035)
    c = click(7) * 0.4
    a = 0.5 * h
    a[: len(c)] += c * 0.6
    # The last of it spat out of the straw.
    L = int(0.05 * RATE)
    s0 = int(0.06 * RATE)
    a[s0: s0 + L] += 0.22 * band(L, 700, 3000, 43) * np.exp(-np.arange(L) / (0.01 * RATE))
    return a


def wav_bytes(a):
    a = np.clip(a, -1.0, 1.0)
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((a * 32767).astype("<i2").tobytes())
    return buf.getvalue()


SOUNDS = {"oil_squirt_on_0.wav": on, "oil_squirt_0.wav": loop, "oil_squirt_off_0.wav": off}


def main(argv):
    bad = []
    for name, make in SOUNDS.items():
        data = wav_bytes(make())
        path = os.path.join(OUT, name)
        if "--check" in argv:
            have = open(path, "rb").read() if os.path.isfile(path) else b""
            if have != data:
                bad.append(name)
            continue
        with open(path, "wb") as f:
            f.write(data)
        print("wrote %s (%.2f s)" % (path, (len(data) - 44) / 2 / RATE))
    if "--check" in argv:
        if bad:
            raise SystemExit("not what make_oil_sounds.py makes: %s (run it again)" % ", ".join(bad))
        print("OIL SOUNDS: PASS")


if __name__ == "__main__":
    # (Superseded 7 Dec 2026: these files are now the soundscape's ElevenLabs recordings, Docs/Sound.md "Workshop
    # machines". Making them again here would put the old computed sounds back: only with --force.)
    if "--force" not in sys.argv:
        raise SystemExit("%s: its sounds are now the soundscape's recordings; run with --force to make the old ones again" % __file__)
    main(sys.argv[1:])

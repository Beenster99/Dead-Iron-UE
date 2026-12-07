"""The pressure washer's sounds (Data/Sounds/Workshop/washer_*.wav, Docs/Washer.md), made from Dead Iron's CC0
tool recordings (Data/Sounds/DeadIron/Tools) so they sit with the rest of the workshop. Each is its own layer:
the machine plays as many of them at once as fit what it is doing.

  washer_motor_0   (loops) the machine running with the trigger held: its motor's hum and the pump's
                   pistons knocking fast (Dead Iron's spin and hand primer, slowed and repeated).
  washer_jet_0     (loops) the jet leaving the nozzle: a hard narrow hiss (Dead Iron's spray, high-passed).
  washer_splash_0  (loops) the jet on metal and mud: a low wet drumming spatter, played where it hits.
  washer_start_0   the trigger squeezed: the gun's click and the motor starting up.
  washer_stop_0    the trigger let go: the motor winding down and the pressure let off.

Run with any Python 3 with numpy:  python Tools/washer/make_washer_sounds.py
Seeded, so the files come out the same every time. Tools/ue_build_workshop.py imports them with the rest
(and loops the three loops).
"""
import sys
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


def resampled(a, rate):
    # rate < 1 slower and lower, > 1 faster and higher.
    n = int(len(a) / rate)
    return np.interp(np.arange(n) * rate, np.arange(len(a)), a)


def lowpass(a, cut):
    # One pole, run as a filter over the whole array (fast enough for a few seconds).
    k = np.exp(-2.0 * np.pi * cut / RATE)
    from itertools import accumulate

    out = np.fromiter(accumulate(a * (1 - k), lambda y, x: x + k * y), dtype=np.float64, count=len(a))
    return out


def highpass(a, cut):
    return a - lowpass(a, cut)


def at(buf, a, t, gain):
    i = max(0, int(t * RATE))
    end = min(len(buf), i + len(a))
    if end > i:
        buf[i:end] += a[: end - i] * gain


def fade(a, fin=0.005, fout=0.05):
    a = a.copy()
    ni, no = int(fin * RATE), int(fout * RATE)
    if ni:
        a[:ni] *= np.linspace(0, 1, ni)
    if no:
        a[-no:] *= np.linspace(1, 0, no)
    return a


def looped(a, seconds, xfade=0.25):
    """A seamless loop `seconds` long: the tail crossfaded into the head."""
    n, x = int(seconds * RATE), int(xfade * RATE)
    a = a[: n + x].copy()
    if len(a) < n + x:
        a = np.concatenate([a, np.zeros(n + x - len(a))])
    ramp = np.linspace(0, 1, x)
    out = a[:n].copy()
    out[:x] = a[:x] * ramp + a[n : n + x] * (1 - ramp)
    return out


def write(name, a, peak=0.7):
    a = a - np.mean(a)
    a = a / max(1e-9, np.max(np.abs(a))) * peak
    with wave.open(os.path.join(OUT, name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((np.clip(a, -1, 1) * 32767).astype(np.int16).tobytes())
    print("wrote", name, "%.2f s" % (len(a) / RATE))


def motor_bed(seconds, rng):
    """The motor's hum (Dead Iron's spin, slowed to a heavy drone) with the pump's pistons knocking at ~28 Hz."""
    n = int(seconds * RATE)
    spin = read("spin-A.wav")
    drone = lowpass(resampled(spin, 0.7), 1400)
    while len(drone) < n:
        drone = np.concatenate([drone, drone])
    drone = drone[:n]
    t = np.arange(n) / RATE
    # (A universal motor's whine and its 100 Hz mains hum, quiet under the recording.)
    hum = 0.25 * np.sin(2 * np.pi * 100 * t) + 0.12 * np.sin(2 * np.pi * 200 * t) + 0.05 * np.sin(2 * np.pi * 1310 * t)
    pumps = [lowpass(resampled(read("pump-C_%02d.wav" % i), 2.6), 2200) for i in range(10)]
    knocks = np.zeros(n)
    step = 1.0 / 28.0
    k = 0
    tt = 0.0
    while tt < seconds:
        at(knocks, pumps[k % 10][: int(step * RATE * 1.4)], tt + rng.uniform(-0.002, 0.002), 0.5 + 0.1 * rng.random())
        k += 1
        tt += step
    return drone / max(1e-9, np.max(np.abs(drone))) + hum + knocks * 0.8


def main():
    rng = np.random.default_rng(11)
    spray = read("spray-B.wav")
    clinks = [read("clink-A_%02d.wav" % i) for i in range(8)]

    # The motor running, the trigger held (a 2 s loop).
    write("washer_motor_0.wav", looped(motor_bed(2.4, rng), 2.0), 0.6)

    # The jet: Dead Iron's spray high-passed hard and sped up a little (a narrow jet at 130 bar), with a
    # hiss of noise so it never pulses (a 2 s loop).
    jet = highpass(resampled(spray, 1.25), 1800)
    while len(jet) < 3 * RATE:
        jet = np.concatenate([jet, jet[::-1]])
    noise = highpass(rng.standard_normal(len(jet)), 3500) * 0.12
    write("washer_jet_0.wav", looped(jet + noise, 2.0), 0.55)

    # Where it hits: a low wet drumming (the spray slowed and low-passed) with spatter ticks.
    splash = lowpass(resampled(spray, 0.55), 1600)
    while len(splash) < 3 * RATE:
        splash = np.concatenate([splash, splash[::-1]])
    ticks = np.zeros(len(splash))
    for _ in range(int(len(splash) / RATE * 140)):
        burst = rng.standard_normal(int(0.006 * RATE)) * np.exp(-np.linspace(0, 6, int(0.006 * RATE)))
        at(ticks, burst, rng.uniform(0, len(splash) / RATE - 0.01), rng.uniform(0.1, 0.35))
    write("washer_splash_0.wav", looped(splash + lowpass(ticks, 4200), 2.0), 0.5)

    # The trigger squeezed: the gun's click, the motor starting under load (its knocks speeding up).
    n = int(0.9 * RATE)
    start = np.zeros(n)
    at(start, resampled(clinks[2], 1.4), 0.0, 0.5)
    bed = motor_bed(1.0, rng)[:n]
    ramp = np.clip(np.linspace(-0.1, 1.6, n), 0, 1) ** 1.5
    # (Spun up: read the bed faster and faster, so it rises into the running pitch.)
    pos = np.cumsum(0.55 + 0.45 * ramp)
    pos = pos[pos < len(bed) - 1]
    rising = np.interp(pos, np.arange(len(bed)), bed)
    at(start, rising * ramp[: len(rising)], 0.03, 0.8)
    write("washer_start_0.wav", fade(start, 0.002, 0.12), 0.6)

    # The trigger let go: the motor dying away (the bed read slower and slower) and the pressure off.
    n = int(1.1 * RATE)
    stop = np.zeros(n)
    bed = motor_bed(1.4, rng)
    pos = np.cumsum(np.linspace(1.0, 0.35, n))
    pos = pos[pos < len(bed) - 1]
    falling = np.interp(pos, np.arange(len(bed)), bed) * np.linspace(1, 0, len(pos)) ** 1.6
    at(stop, falling, 0.0, 0.8)
    hiss = highpass(resampled(spray, 1.6), 2500)[: int(0.35 * RATE)]
    at(stop, fade(hiss, 0.002, 0.25), 0.01, 0.35)
    at(stop, resampled(clinks[5], 1.3), 0.0, 0.35)
    write("washer_stop_0.wav", fade(stop, 0.002, 0.2), 0.55)


if __name__ == "__main__":
    # (Superseded 7 Dec 2026: these files are now the soundscape's ElevenLabs recordings, Docs/Sound.md "Workshop
    # machines". Making them again here would put the old computed sounds back: only with --force.)
    if "--force" not in sys.argv:
        raise SystemExit("%s: its sounds are now the soundscape's recordings; run with --force to make the old ones again" % __file__)
    main()

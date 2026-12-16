"""STAND-IN sounds, synthesised, until ElevenLabs credits return (the person, 14 Dec 2026: "sythesize the sounds until
my credits return on eleven labs"). Every sound in the game is otherwise an ElevenLabs take or the person's own
recording (Tools/sound/check_sounds_elevenlabs.py); these few are listed apart, in Tools/sound/standin_sounds.sha256,
and the check names them as still to replace every run. When credits are back: run make_elevenlabs.py --fetch for the
names below (their prompts are there, under "welding and bodywork"), cut them in over these files, delete this file's
entries from standin_sounds.sha256 and list them with check_sounds_elevenlabs.py --write.

    python3 Tools/sound/make_standins.py          write them all (deterministic: the same bytes every run)

  weld_arc_0      a MIG welder's arc held on steel (loops): the short-circuit crackle, about 120 shorts a second,
                  each a tiny burst of broadband noise, uneven as the wire stick-out wanders, over a thin hiss, a
                  little mains buzz and now and then a spatter pop. ("Frying bacon": what a good short-arc weld
                  sounds like; a steady hiss or a hum alone is wrong.)
  weld_strike_0   the arc struck: a sharp crack and the crackle catching
  weld_stop_0     let go: the crackle stops with a last pop and a tick of the cooling metal
  sc_pump_whoosh_0..3
                  (16 Dec 2026, the person: the foot pump pumping up a tyre should be "an air whoosh noise rather
                  than the squeak") one stroke of the foot pump: the puff of air rushing down its hose into the
                  tyre, a soft breathy whoosh that swells as the pedal goes down (brighter as the pressure builds)
                  and sighs away as it comes back up; no squeak, no creak. Four takes, each a little different.
  sc_tyre_hiss_{hard,mid,soft}_0..1
                  (16 Dec 2026, the person: "add a hiss as the air escapes", and "this hiss gets less intense as
                  the air pressure reduces") the tyre's air hissing out past the valve core while the chuck's
                  release is held: at full pressure a hard bright jet with a faint whistle, half down a softer
                  rush, nearly flat a dull breathy sigh with a little flutter. Played over each other every 0.3 s
                  (soft-edged takes) for a steady hiss; the foot pump picks the bank by the tyre's pressure.
  sand_0          an air DA (dual-action orbital) sander on body filler (loops): its motor's whine near 10,000 rpm,
                  the abrasive's dry rasp throbbing with the pad's orbit, the air exhaust's hiss, and the hand's
                  pressure wandering

Levels: loops to about -20 dBFS RMS, as the workshop's other loops (impact_run_0 -20, spray_gun_0 -18.5).
"""
import hashlib
import os
import wave

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Data", "Sounds", "Workshop")
RATE = 48000
NAMES = ("weld_arc_0", "weld_strike_0", "weld_stop_0", "sand_0") + tuple("sc_pump_whoosh_%d" % k for k in range(4)) \
    + tuple("sc_tyre_hiss_%s_%d" % (s, k) for s in ("hard", "mid", "soft") for k in range(2))


def rng(name):
    return np.random.default_rng(int(hashlib.sha256(name.encode()).hexdigest()[:8], 16))


def band(x, lo, hi):
    """Band-pass by FFT (a gentle edge, no ringing)."""
    n = len(x)
    f = np.fft.rfftfreq(n, 1.0 / RATE)
    X = np.fft.rfft(x)
    g = np.ones_like(f)
    if lo > 0:
        g *= 1.0 / (1.0 + (lo / np.maximum(f, 1e-3)) ** 4)
    if hi > 0:
        g *= 1.0 / (1.0 + (f / hi) ** 4)
    return np.fft.irfft(X * g, n)


def slow(r, n, hz, depth):
    """A slow random wander (smoothed noise), 1 +- depth."""
    k = max(2, int(n / RATE * hz) + 2)
    pts = r.normal(0, 1, k)
    w = np.interp(np.linspace(0, k - 1, n), np.arange(k), pts)
    w = w / (np.abs(w).max() + 1e-9)
    return 1.0 + depth * w


def loop(x, xf=0.08):
    """Seamless: the tail crossfaded into the head (equal power)."""
    m = int(xf * RATE)
    a, b = x[:m], x[-m:]
    t = np.linspace(0, np.pi / 2, m)
    head = b * np.cos(t) + a * np.sin(t)
    return np.concatenate([head, x[m:-m]])


def level_rms(x, db):
    r = np.sqrt((x ** 2).mean()) + 1e-12
    return x * (10 ** (db / 20) / r)


def level_peak(x, db):
    return x * (10 ** (db / 20) / (np.abs(x).max() + 1e-12))


def write(name, x):
    # (The crackle's loudest shorts softly limited, never clipped.)
    x = 0.85 * np.tanh(x / 0.85)
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((x * 32767).astype(np.int16).tobytes())


def crackle(r, n, rate_hz, wander):
    """The short-circuit transfer: impulses at an uneven rate, each a burst of bright noise 0.3-2 ms long."""
    x = np.zeros(n)
    t = 0.0
    dens = slow(r, n, 3.0, wander)
    while True:
        i = int(t * RATE)
        if i >= n:
            break
        t += r.exponential(1.0 / (rate_hz * max(0.3, dens[i])))
        L = int(RATE * r.uniform(0.0003, 0.002))
        amp = r.lognormal(0.0, 0.55)
        if i + L >= n:
            continue
        env = np.exp(-np.linspace(0, 5, L))
        x[i:i + L] += amp * env * r.normal(0, 1, L)
    return band(x, 700, 12000)


def pops(r, n, per_s):
    """Spatter: a few louder, lower pops."""
    x = np.zeros(n)
    for _ in range(int(per_s * n / RATE)):
        i = int(r.uniform(0, n - RATE * 0.02))
        L = int(RATE * r.uniform(0.004, 0.012))
        x[i:i + L] += r.uniform(1.5, 3.0) * np.exp(-np.linspace(0, 6, L)) * r.normal(0, 1, L)
    return band(x, 250, 6000)


def weld_arc():
    r = rng("weld_arc")
    n = int(6.0 * RATE)
    c = crackle(r, n, 120.0, 0.45)
    hiss = band(r.normal(0, 1, n), 2500, 14000) * 0.06
    t = np.arange(n) / RATE
    buzz = 0.02 * (np.sin(2 * np.pi * 100 * t) + 0.5 * np.sin(2 * np.pi * 200 * t) + 0.25 * np.sin(2 * np.pi * 300 * t))
    x = c * slow(r, n, 1.2, 0.25) + hiss + buzz + pops(r, n, 1.5) * 0.6
    return level_rms(loop(x), -20.0)


def weld_strike():
    r = rng("weld_strike")
    n = int(0.45 * RATE)
    x = np.zeros(n)
    L = int(0.006 * RATE)
    x[:L] += 4.0 * np.exp(-np.linspace(0, 4, L)) * r.normal(0, 1, L)
    c = crackle(r, n, 160.0, 0.3)
    env = np.minimum(1.0, np.arange(n) / (0.03 * RATE)) * np.exp(-np.arange(n) / (0.35 * RATE))
    x = band(x, 300, 14000) * 0.5 + c * env
    return level_rms(x, -19.0)


def weld_stop():
    r = rng("weld_stop")
    n = int(0.5 * RATE)
    c = crackle(r, n, 120.0, 0.5)
    env = np.exp(-np.arange(n) / (0.04 * RATE))
    x = c * env
    i = int(0.06 * RATE)
    L = int(0.01 * RATE)
    x[i:i + L] += 2.0 * np.exp(-np.linspace(0, 6, L)) * r.normal(0, 1, L)
    # A tick of the metal shrinking as it cools.
    j = int(0.38 * RATE)
    K = int(0.003 * RATE)
    x[j:j + K] += 0.6 * np.exp(-np.linspace(0, 5, K)) * np.sin(2 * np.pi * 4200 * np.arange(K) / RATE)
    return level_rms(band(x, 300, 14000), -26.0)


def sand():
    r = rng("sand")
    n = int(5.0 * RATE)
    # The motor: about 10,000 rpm (167 Hz), its whine and harmonics, wandering a little with load.
    f0 = 167.0 * slow(r, n, 0.8, 0.03)
    ph = 2 * np.pi * np.cumsum(f0) / RATE
    motor = sum(a * np.sin(k * ph) for k, a in ((1, 0.5), (2, 0.35), (3, 0.25), (4, 0.15), (6, 0.08), (9, 0.05)))
    # The paper on filler: dry rasp, throbbing with the orbit, louder as the hand presses.
    rasp = band(r.normal(0, 1, n), 1500, 9000)
    orbit = 0.65 + 0.35 * np.sin(ph * 0.5)
    press = slow(r, n, 1.5, 0.35)
    # The air exhaust.
    air = band(r.normal(0, 1, n), 4000, 16000) * 0.3
    x = 0.25 * motor * slow(r, n, 0.5, 0.08) + rasp * orbit * press * 0.9 + air
    return level_rms(loop(x), -20.0)


def pump_whoosh(k):
    r = rng("pump_whoosh_%d" % k)
    dur = (0.62, 0.74, 0.68, 0.82)[k]
    n = int(dur * RATE)
    t = np.arange(n) / RATE
    rise = (0.10, 0.14, 0.12, 0.16)[k] * r.uniform(0.9, 1.1)
    # The pedal going down: the air swells in quickly, then sighs away as the stroke ends and the pedal lifts.
    env = np.where(t < rise, np.sin(0.5 * np.pi * np.minimum(t / rise, 1.0)) ** 2,
                   np.exp(-np.maximum(t - rise, 0.0) / (0.22 + 0.04 * k)))
    env = env * (1.0 - np.clip((t - (dur - 0.06)) / 0.06, 0.0, 1.0))
    # Three bands of the same rush, the brighter ones swelling a little later and dying sooner: the hiss brightens
    # as the pressure builds behind the valve, then falls back to a breathy low "hoo".
    low = band(r.normal(0, 1, n), 180, 900)
    mid = band(r.normal(0, 1, n), 600, 2400)
    high = band(r.normal(0, 1, n), 1800, 5200)
    lag = np.clip((t - 0.35 * rise) / rise, 0.0, 1.0)
    bright = lag * np.exp(-np.maximum(t - rise, 0.0) / 0.12)
    flutter = slow(r, n, 18.0, 0.12)   # the air shuddering in the hose
    x = env * flutter * (0.9 * low + 0.7 * mid * (0.4 + 0.6 * bright) + 0.35 * high * bright)
    return level_peak(x, -5.0)


# The let-down hiss, by how hard the air is pushed out: (low edge, high edge, whistle Hz or 0, flutter, level dB RMS).
HISS = {"hard": (2200, 10000, 4600, 0.05, -20.0), "mid": (1400, 6500, 0, 0.10, -24.5), "soft": (600, 3200, 0, 0.22, -29.0)}


def tyre_hiss(strength, k):
    lo, hi, whistle, flut, db = HISS[strength]
    r = rng("tyre_hiss_%s_%d" % (strength, k))
    n = int(0.48 * RATE)
    t = np.arange(n) / RATE
    # Soft edges, so takes laid over each other every 0.3 s make one steady hiss.
    edge = int(0.12 * RATE)
    env = np.ones(n)
    env[:edge] = np.sin(0.5 * np.pi * np.arange(edge) / edge) ** 2
    env[-edge:] = env[:edge][::-1]
    x = band(r.normal(0, 1, n), lo, hi) * slow(r, n, 22.0, flut) * slow(r, n, 3.0, 0.06)
    if whistle:
        f = whistle * slow(r, n, 2.0, 0.02)
        x = x + 0.05 * np.std(x) / 0.7 * np.sin(2 * np.pi * np.cumsum(f) / RATE)
    return level_rms(x * env, db)


def main():
    os.makedirs(OUT, exist_ok=True)
    makers = [("weld_arc_0", weld_arc), ("weld_strike_0", weld_strike), ("weld_stop_0", weld_stop), ("sand_0", sand)]
    makers += [("sc_pump_whoosh_%d" % k, (lambda k=k: pump_whoosh(k))) for k in range(4)]
    makers += [("sc_tyre_hiss_%s_%d" % (s, k), (lambda s=s, k=k: tyre_hiss(s, k))) for s in ("hard", "mid", "soft") for k in range(2)]
    for name, fn in makers:
        write(name, fn())
        print("make_standins: Data/Sounds/Workshop/%s.wav" % name)


if __name__ == "__main__":
    main()

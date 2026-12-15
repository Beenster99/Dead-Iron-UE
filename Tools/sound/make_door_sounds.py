"""Every hinged door's creak and slam (the person, 15 Dec 2026: "the close door noises dont actually slam when the
door closes - they make a noise when you click the door. So a creak (when pressed) and a slam when closed would be
better (assume the same for ALL doors with a variety of squeek and slam noises").

Four voices, six takes of each sound, so no two presses in a row sound the same:
  cab     cab doors (and the Wayfarer's rear passenger doors)
  locker  the Drover's and Surveyor's locker doors, the battery locker
  tail    tailgates, tail doors and windows, the box trailer's rear doors
  bonnet  bonnets, bonnet side panels and lids

    python3 Tools/sound/make_door_sounds.py      writes Data/Sounds/Workshop/door_{creak,slam}_<voice>_<n>.wav

Made only from ElevenLabs takes already in the game (the all-ElevenLabs rule, Tools/sound/check_sounds_elevenlabs.py),
cut, pitched, stretched, filtered and layered: ElevenLabs had no credits left on 15 Dec 2026. Creaks come from the
leaf spring squeaks and the jack's and chassis' creaks and the bonnet's own creak; slams from the cab door and bonnet
slams with a body rattle (and, for the tail doors, the roller door's thump) under them. Seeded, so a rerun writes the
same files. Workshop/DITeardownComponent plays a creak on the click and a slam when the swing reaches shut.
"""
import os
import subprocess
import wave

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SND = os.path.join(ROOT, "Data", "Sounds")
OUT = os.path.join(SND, "Workshop")
RATE = 48000
TAKES = 6
VOICES = ("cab", "locker", "tail", "bonnet")


def read(rel, start=0.0, end=None):
    pcm = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", os.path.join(SND, rel), "-ac", "1", "-ar", str(RATE),
                          "-f", "s16le", "-"], capture_output=True, check=True).stdout
    a = np.frombuffer(pcm, dtype="<i2").astype(np.float64) / 32768.0
    return a[int(start * RATE): None if end is None else int(end * RATE)]


def ff(a, filt):
    """Runs a through an ffmpeg audio filter chain."""
    raw = (np.clip(a, -1, 1) * 32767).astype("<i2").tobytes()
    out = subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "s16le", "-ar", str(RATE), "-ac", "1", "-i", "-",
                          "-af", filt, "-f", "s16le", "-ar", str(RATE), "-ac", "1", "-"], input=raw, capture_output=True,
                         check=True).stdout
    return np.frombuffer(out, dtype="<i2").astype(np.float64) / 32768.0


def pitch(a, f):
    """Pitched by f (and shortened by it, as a faster swing would)."""
    return ff(a, "asetrate=%d,aresample=%d" % (int(RATE * f), RATE))


def stretch(a, secs):
    """Lengthened or shortened to secs without changing its pitch."""
    t = (len(a) / RATE) / secs
    chain = []
    while t > 2.0:
        chain.append("atempo=2.0")
        t /= 2.0
    while t < 0.5:
        chain.append("atempo=0.5")
        t /= 0.5
    chain.append("atempo=%.4f" % t)
    return ff(a, ",".join(chain))


def trim(a, rel=0.06):
    """From its first sound on, to its last."""
    h = int(0.005 * RATE)
    n = len(a) // h
    e = np.sqrt(np.mean(a[:n * h].reshape(n, h) ** 2, 1))
    on = np.nonzero(e > rel * e.max())[0]
    if not len(on):
        return a
    return a[max(0, on[0] * h - int(0.004 * RATE)): min(len(a), (on[-1] + 1) * h + int(0.02 * RATE))]


def fade(a, fin=0.006, fout=0.06):
    a = a.copy()
    i, o = min(len(a) // 3, int(fin * RATE)), min(len(a) // 2, int(fout * RATE))
    a[:i] *= np.linspace(0, 1, i)
    a[-o:] *= np.linspace(1, 0, o) ** 1.5
    return a


def mix(base, layer, at, db):
    at = int(at * RATE)
    out = np.zeros(max(len(base), at + len(layer)))
    out[:len(base)] += base
    out[at:at + len(layer)] += layer * 10 ** (db / 20)
    return out


def loudest(a, ms=50):
    h = int(RATE * ms / 1000)
    if len(a) <= h:
        return 20 * np.log10(np.sqrt(np.mean(a ** 2)) + 1e-12)
    c = np.cumsum(np.concatenate([[0], a ** 2]))
    return 10 * np.log10(((c[h:] - c[:-h]) / h).max() + 1e-12)


def level(a, db):
    a = a * 10 ** ((db - loudest(a)) / 20)
    p = np.abs(a).max()
    return a * (0.95 / p) if p > 0.95 else a


def write(name, a):
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((np.clip(a, -1, 1) * 32767).astype("<i2").tobytes())


# Creaks: the steadiest squeaks and creaks of the ElevenLabs takes (tonal, held), by how big the door is.
SQUEAKS = ["DeadIron/Chassis/leaf-metal_%02d.wav" % i for i in (0, 2, 3, 4, 17, 18, 21)]
CREAKS = ["Workshop/jack_creak_0.wav", "Workshop/jack_creak_1.wav", "Workshop/sc_jack_creak_0.wav",
          "Workshop/sc_jack_creak_1.wav", "Workshop/sc_jack_creak_2.wav", "DeadIron/Chassis/frame-girders_03.wav",
          "DeadIron/Chassis/frame-girders_12.wav"]
BONNET_CREAK = ("Workshop/bonnet_open_0.wav", 0.5)     # (its catch before 0.5 s left out)
RATTLES = ["DeadIron/Chassis/rattle-truck_%02d.wav" % i for i in range(16)]
# voice: (creak sources, pitch range, length range s, second-squeak chance, creak loudness dB, band Hz)
CREAK = {
    "cab": (SQUEAKS + CREAKS[:2], (0.78, 1.05), (0.42, 0.62), 0.5, -19.0, (280, 6500)),
    "locker": (SQUEAKS, (1.1, 1.38), (0.28, 0.42), 0.3, -22.0, (500, 8000)),
    "tail": (CREAKS + SQUEAKS[:3], (0.66, 0.86), (0.55, 0.85), 0.6, -18.0, (160, 5000)),
    "bonnet": (CREAKS + [BONNET_CREAK], (0.72, 0.95), (0.6, 0.9), 0.4, -17.0, (140, 5000)),
}
# voice: (slam sources, pitch range, keep s, rattle dB, thump dB or None, loudness dB: the old slams' own)
SLAM = {
    "cab": (["Workshop/cab_door_shut_0.wav", "Workshop/cab_door_shut_1.wav"], (0.9, 1.08), 0.85, -15.0, None, None),
    "locker": (["Workshop/cab_door_shut_0.wav", "Workshop/cab_door_shut_1.wav"], (1.3, 1.6), 0.45, -19.0, None, -3.0),
    "tail": (["Workshop/cab_door_shut_0.wav", "Workshop/cab_door_shut_1.wav", "Workshop/bonnet_shut_1.wav"], (0.74, 0.88),
             1.0, -12.0, -5.0, 1.0),
    "bonnet": (["Workshop/bonnet_shut_0.wav", "Workshop/bonnet_shut_1.wav"], (0.88, 1.08), 1.3, -16.0, None, None),
}


def src(s):
    return read(*s) if isinstance(s, tuple) else read(s)


def creak(voice, n, rng):
    pool, (p0, p1), (l0, l1), second, db, (lo, hi) = CREAK[voice]
    s = pool[n % len(pool)] if n < len(pool) else pool[rng.integers(len(pool))]
    a = stretch(pitch(trim(src(s)), rng.uniform(p0, p1)), rng.uniform(l0, l1))
    if rng.random() < second:
        # (A second, different note part way through, as a hinge's squeak changes with the swing.)
        b = trim(src(pool[rng.integers(len(pool))]))
        b = stretch(pitch(b, rng.uniform(p0, p1) * rng.uniform(0.9, 1.15)), rng.uniform(0.18, 0.3))
        a = mix(a, fade(b, 0.03, 0.08), rng.uniform(0.1, 0.25) * len(a) / RATE, rng.uniform(-9, -4))
    a = ff(a, "highpass=f=%d,lowpass=f=%d" % (lo, hi))
    return level(fade(a, 0.012, 0.1), db + rng.uniform(-1.5, 1.0))


def slam(voice, n, rng, thump):
    pool, (p0, p1), keep, rattle_db, thump_db, rel = SLAM[voice]
    s = pool[n % len(pool)]
    base = trim(read(s), 0.02)
    target = loudest(base) + (rel or 0.0)
    a = pitch(base, rng.uniform(p0, p1))[:int(keep * RATE)]
    # (Her panels and glass answering the slam: a body rattle just after it, never the same one twice.)
    r = trim(read(RATTLES[(n * 5 + VOICES.index(voice) * 3) % len(RATTLES)]))
    r = pitch(r, rng.uniform(0.85, 1.2) * (1.3 if voice == "locker" else 1.0))
    a = mix(a, fade(r, 0.004, 0.08), rng.uniform(0.025, 0.07), rattle_db + rng.uniform(-2, 2))
    if thump_db is not None:
        t = pitch(thump[n % len(thump)], rng.uniform(0.8, 0.95))
        a = mix(a, t, 0.0, thump_db)
    return level(fade(a, 0.002, 0.12), target + rng.uniform(-1.2, 0.8))


def main():
    rng = np.random.default_rng(20261215)
    thump = [trim(read("Workshop/sc_door_thump_%d.wav" % i), 0.02) for i in range(3)]
    for voice in VOICES:
        for n in range(TAKES):
            c = creak(voice, n, rng)
            s = slam(voice, n, rng, thump)
            write("door_creak_%s_%d" % (voice, n), c)
            write("door_slam_%s_%d" % (voice, n), s)
            print("%-7s %d  creak %.2f s %5.1f dB   slam %.2f s %5.1f dB" % (voice, n, len(c) / RATE, loudest(c), len(s) / RATE,
                                                                             loudest(s)))


if __name__ == "__main__":
    main()

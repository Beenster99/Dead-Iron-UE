"""The torque wrench's beep (Data/Sounds/Workshop/torque_beep_0.wav): what a digital torque wrench's
piezo buzzer does when the reading reaches the set torque, two short bright pips. Synthesised here (no
recording), so it is ours to use.

Run with any Python 3 with numpy:  python Tools/workshop/make_torque_sounds.py [--check]
--check makes it in memory and fails if the file in the repository differs (CI keeps them in step).
Tools/ue_build_workshop.py imports it with the rest of Data/Sounds/Workshop.
"""
import io
import os
import sys
import wave

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Data", "Sounds", "Workshop", "torque_beep_0.wav")
RATE = 44100


def pip(length, freq):
    t = np.arange(int(length * RATE)) / RATE
    # A piezo: a square-ish tone (the fundamental and its odd harmonics), a fast attack and release.
    tone = np.sin(2 * np.pi * freq * t) + 0.33 * np.sin(2 * np.pi * 3 * freq * t) + 0.18 * np.sin(2 * np.pi * 5 * freq * t)
    env = np.minimum(1.0, np.minimum(t / 0.004, (length - t) / 0.008))
    return tone * np.clip(env, 0.0, 1.0)


def beep():
    gap = np.zeros(int(0.07 * RATE))
    a = np.concatenate([pip(0.11, 2730.0), gap, pip(0.11, 2730.0), np.zeros(int(0.05 * RATE))])
    return 0.42 * a / np.max(np.abs(a))


def wav_bytes(a):
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((np.clip(a, -1, 1) * 32767).astype("<i2").tobytes())
    return buf.getvalue()


def main(argv):
    data = wav_bytes(beep())
    if "--check" in argv:
        have = open(OUT, "rb").read() if os.path.isfile(OUT) else b""
        if have != data:
            raise SystemExit("torque_beep_0.wav is not what make_torque_sounds.py makes: run it again")
        print("TORQUE SOUNDS: PASS")
        return
    with open(OUT, "wb") as f:
        f.write(data)
    print("wrote %s (%.2f s)" % (OUT, len(data) / 2 / RATE))


if __name__ == "__main__":
    main(sys.argv[1:])

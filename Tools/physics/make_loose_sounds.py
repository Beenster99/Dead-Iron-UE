"""Loose things' knocks and splashes (Data/Sounds/Workshop/glass_smash_*, plastic_crack_*, can_split_*,
loose_splash_*.wav; Physics/DILooseFate plays them, Docs/Physics.md "Breakage" and "Floating"). Steel knocks use
the workshop's own metal_drop takes. The person (9 Dec 2026): breakage and floating, the plan started.

    glass_smash_0..2   a lamp's glass lens smashing on a hard floor
    plastic_crack_0..1 a heavy battery's plastic case cracking as it lands
    can_split_0..1     a full steel jerry can landing hard, its seam splitting and liquid glugging out
    loose_splash_0..2  a thing dropped into a shallow river: a plank, a can, a wheel

Made with ElevenLabs' sound effects (the project's account; see Data/Sounds/Workshop/CREDITS.md) from the
prompts below, then made mono 44.1 kHz 16-bit and levelled here to a peak just under full.

    python3 Tools/physics/make_loose_sounds.py --fetch RAW   fetch new takes into RAW (needs the API)
    python3 Tools/physics/make_loose_sounds.py RAW           level RAW's takes into Data/Sounds/Workshop

Tools/ue_build_workshop.py imports them with the workshop's sounds.
"""
import json
import os
import subprocess
import sys
import wave

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Data", "Sounds", "Workshop")
RATE = 44100

# name, seconds, loops, prompt
SOUNDS = [
    ("glass_smash_0", 1.2, False, "A vehicle headlamp glass lens dropped onto a concrete workshop floor and smashing, sharp glass shatter with small pieces skittering, close up, no voices"),
    ("glass_smash_1", 1.2, False, "Thick old glass lamp lens breaking on hard concrete, a crack and tinkling shards scattering, dry workshop acoustic"),
    ("glass_smash_2", 1.0, False, "Small glass mirror falling and breaking on a stone floor, one sharp smash and glass bits settling"),
    ("plastic_crack_0", 1.0, False, "Heavy lead acid truck battery dropped onto concrete, dull heavy thud with its hard plastic case cracking, close up"),
    ("plastic_crack_1", 1.0, False, "A heavy black plastic battery box landing hard and splitting, deep thump and a plastic crack"),
    ("can_split_0", 2.5, False, "Full steel jerry can thrown down onto hard ground, heavy metallic clank, then liquid starting to glug and splash out of a split seam"),
    ("can_split_1", 2.5, False, "Metal fuel can hitting the ground hard and bursting a seam, clang followed by liquid gushing out onto gravel"),
    ("loose_splash_0", 1.5, False, "A wooden plank dropped into a shallow fast river, a flat slap on the water and a splash, outdoors, burbling stream behind"),
    ("loose_splash_1", 1.2, False, "A small metal can dropped into a river, a plop and a short splash, outdoors"),
    ("loose_splash_2", 1.8, False, "A heavy object thrown into a shallow river, a deep splosh and water slapping back, outdoors"),
]
LOOP_RMS_DB = -20.0
PEAK = {}


def fetch(raw):
    os.makedirs(raw, exist_ok=True)
    for name, secs, loop, text in SOUNDS:
        body = json.dumps({"text": text, "duration_seconds": secs, "prompt_influence": 0.5, "loop": loop})
        out = os.path.join(raw, name + ".mp3")
        code = subprocess.run(["curl", "-s", "-o", out, "-w", "%{http_code}", "-X", "POST", "https://api.elevenlabs.io/v1/sound-generation",
                               "-H", "Content-Type: application/json", "-d", body], capture_output=True, text=True).stdout
        print(name, code)


def read(path):
    pcm = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-ac", "1", "-ar", str(RATE), "-f", "s16le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(pcm, dtype=np.int16).astype(np.float64) / 32768.0


def level(raw):
    for name, secs, loop, text in SOUNDS:
        a = read(os.path.join(raw, name + ".mp3"))
        if loop:
            a *= 10 ** (LOOP_RMS_DB / 20) / max(1e-9, np.sqrt(np.mean(a ** 2)))
        else:
            a *= PEAK.get(name, 0.89) / max(1e-9, np.abs(a).max())
            fade = int(0.01 * RATE)
            a[-fade:] *= np.linspace(1, 0, fade)
        a = 0.95 * np.tanh(a / 0.95)
        with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes((a * 32767).astype("<i2").tobytes())
        print("%-16s %.2f s, rms %.1f dB, peak %.2f" % (name, len(a) / RATE, 20 * np.log10(np.sqrt(np.mean(a ** 2))), np.abs(a).max()))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--fetch":
        fetch(sys.argv[2])
    elif len(sys.argv) == 2:
        level(sys.argv[1])
    else:
        print(__doc__)
        sys.exit(1)

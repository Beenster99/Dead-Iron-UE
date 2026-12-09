"""The cab's switch clicks (Data/Sounds/Workshop/sc_switch_<n>.wav, three takes; Game/DISoundBank plays them as
"switch", Data/Sounds/Workshop/soundscape.json). The person (0.13.0 playtest): "no click sounds" from the Scout's
cab: a hand on the master switch, the lamps, the wipers, the cab light, the starter button made no sound at all.
A layer of its own: the starter's own sounds are kept as they are.

Made with ElevenLabs' sound effects (the project's account; see Data/Sounds/Workshop/CREDITS.md) from the
prompts below, then made mono 44.1 kHz 16-bit, trimmed to the click and levelled to a peak just under full.

    python3 Tools/fix/make_cab_sounds.py --fetch RAW   fetch new takes into RAW (needs the API)
    python3 Tools/fix/make_cab_sounds.py RAW           level RAW's takes into Data/Sounds/Workshop

Tools/ue_build_workshop.py imports every .wav in Data/Sounds/Workshop with the workshop's sounds.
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
KEEP_S = 0.35   # s of each take kept from its first sound

# name, prompt
SOUNDS = [
    ("sc_switch_0", "A single crisp click of a heavy 1970s military truck toggle switch flicked on a painted steel dashboard, close up, dry cab, no voices, no music"),
    ("sc_switch_1", "One firm mechanical snap of an old bakelite toggle switch on a vintage lorry dashboard, close microphone, short, no voices"),
    ("sc_switch_2", "A single chunky click of a rugged military vehicle rocker switch being pressed, metal panel, close up, short, no voices"),
]


def fetch(raw):
    os.makedirs(raw, exist_ok=True)
    for name, text in SOUNDS:
        body = json.dumps({"text": text, "duration_seconds": 0.6, "prompt_influence": 0.6})
        out = os.path.join(raw, name + ".mp3")
        code = subprocess.run(["curl", "-s", "-o", out, "-w", "%{http_code}", "-X", "POST", "https://api.elevenlabs.io/v1/sound-generation",
                               "-H", "Content-Type: application/json", "-d", body], capture_output=True, text=True).stdout
        print(name, code)


def read(path):
    pcm = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-ac", "1", "-ar", str(RATE), "-f", "s16le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(pcm, dtype=np.int16).astype(np.float64) / 32768.0


def level(raw):
    for name, _ in SOUNDS:
        a = read(os.path.join(raw, name + ".mp3"))
        # From just before the click (the first sample past a tenth of its peak), KEEP_S long, faded out.
        start = max(0, int(np.argmax(np.abs(a) > 0.1 * np.abs(a).max())) - int(0.004 * RATE))
        a = a[start:start + int(KEEP_S * RATE)].copy()
        a *= 0.89 / max(1e-9, np.abs(a).max())
        fade = int(0.06 * RATE)
        a[-fade:] *= np.linspace(1, 0, fade)
        a[:int(0.002 * RATE)] *= np.linspace(0, 1, int(0.002 * RATE))
        with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes((a * 32767).astype("<i2").tobytes())
        print("%-12s %.2f s, rms %.1f dB, peak %.2f" % (name, len(a) / RATE, 20 * np.log10(np.sqrt(np.mean(a ** 2))), np.abs(a).max()))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--fetch":
        fetch(sys.argv[2])
    elif len(sys.argv) == 2:
        level(sys.argv[1])
    else:
        print(__doc__)
        sys.exit(1)

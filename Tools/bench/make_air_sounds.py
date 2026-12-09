"""The air compressor's and the impact wrench's own sounds (Data/Sounds/Workshop/comp_*.wav, impact_*.wav;
Bench/ADIAirCompressor and Workshop/UDIWorkshopHands play them, Docs/Workshop.md "Air"). The 0.13.0 playtest:
"No sounds for the compressor" (it borrowed the pressure washer's motor, pitched down) and the impact wrench had
none at all.

Made with ElevenLabs' sound effects (the project's account; see Data/Sounds/Workshop/CREDITS.md) from the prompts
below, then made mono 44.1 kHz 16-bit and levelled here: loops to an even loudness, one-shots to a peak just
under full.

    python3 Tools/bench/make_air_sounds.py --fetch RAW   fetch new takes into RAW (needs the API)
    python3 Tools/bench/make_air_sounds.py RAW           level RAW's takes into Data/Sounds/Workshop

Tools/ue_build_workshop.py imports them with the workshop's sounds (and loops the loops).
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
    ("comp_run_0", 6, True, "Workshop piston air compressor running steadily, belt-driven twin cylinder pump chugging rhythmically with an electric motor hum and a little valve clatter, recorded close up in a garage, no voices"),
    ("comp_start_0", 2.5, False, "Workshop piston air compressor's electric motor starting from rest with a heavy thunk, spinning up quickly into its chugging run"),
    ("comp_stop_0", 2.5, False, "Workshop air compressor reaching pressure: the motor cuts out and winds down while the unloader valve gives a short sharp hiss of air"),
    ("comp_switch_0", 0.6, False, "Chunky red on off switch on a workshop air compressor's pressure switch box flicked with a firm mechanical click"),
    ("impact_run_0", 3, True, "Pneumatic air impact wrench hammering continuously at full power, loud rapid metallic rattling brrrrt of its hammer mechanism with air rushing through it, close up"),
    ("impact_burst_0", 1.2, False, "Pneumatic air impact wrench short burst brrrt undoing a rusty wheel nut, metallic hammering rattle, then it stops"),
    ("impact_burst_1", 1.5, False, "Pneumatic air impact gun quick burst running a nut on, rapid metallic hammer rattle rising in pitch then stopping with a puff of air"),
    ("impact_free_0", 1.2, False, "Pneumatic air impact wrench trigger squeezed with nothing on its socket, a free spinning whirr of air motor with no hammering, then released"),
    ("air_couple_0", 0.7, False, "Air hose quick-release coupler snapped onto an air tool's brass nipple, a metallic click and a short hiss of compressed air"),
]
LOOP_RMS_DB = -20.0
PEAK = {"comp_switch_0": 0.7, "air_couple_0": 0.75}


def fetch(raw):
    os.makedirs(raw, exist_ok=True)
    for name, secs, loop, text in SOUNDS:
        body = json.dumps({"text": text, "duration_seconds": secs, "prompt_influence": 0.5, "loop": loop})
        out = os.path.join(raw, name + ".mp3")
        code = subprocess.run(["curl", "-s", "-o", out, "-w", "%{http_code}", "-X", "POST", "https://api.elevenlabs.io/v1/sound-generation",
                               "-H", "Content-Type: application/json", "-H", "xi-api-key: proxy", "-d", body], capture_output=True, text=True).stdout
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
    if len(sys.argv) > 2 and sys.argv[1] == "--fetch":
        fetch(sys.argv[2])
    elif len(sys.argv) > 1:
        level(sys.argv[1])
    else:
        print(__doc__)

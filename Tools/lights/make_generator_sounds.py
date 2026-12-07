"""The generators' own sounds (Data/Sounds/Workshop/gen_*.wav; Lights/ADIWorkPower plays them, Docs/Lights.md
"Power"). The person (2026-12-03): "Generator sounds when running are very poor - they just whirr". Each is a
layer the game plays together: the engine's run (the small one's and the field one's, loops), the frame's
rattle over it (a loop, louder under load), the electric starter turning it over, and one-shots when it
catches, doesn't, runs down and when its engine switch is turned.

Made with ElevenLabs' sound effects (the project's account; see Data/Sounds/Workshop/CREDITS.md) from the
prompts below, then made mono 44.1 kHz 16-bit and levelled here: loops to an even loudness, one-shots to a
peak just under full.

    python3 Tools/lights/make_generator_sounds.py --fetch RAW   fetch new takes into RAW (needs the API)
    python3 Tools/lights/make_generator_sounds.py RAW           level RAW's takes into Data/Sounds/Workshop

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
    ("gen_small_run_0", 6, True, "Small portable petrol generator running steadily at constant speed, single cylinder four-stroke engine with a fast putt-putt exhaust beat and mechanical clatter, recorded close up outdoors, no voices"),
    ("gen_field_run_0", 6, True, "Large heavy-duty petrol site generator running at constant speed, deep single cylinder engine thump, loud exhaust drone and alternator hum, rugged industrial machine, close up"),
    ("gen_rattle_0", 4, True, "Steel tube frame and sheet metal panels vibrating and buzzing from a running engine, continuous metallic rattle, no engine tone"),
    ("gen_crank_0", 2, False, "Electric starter motor cranking a small petrol engine, rhythmic whirring crank with compression strokes, does not start"),
    ("gen_catch_0", 2.5, False, "Small petrol generator engine catching and firing up after cranking, revs up briefly then settles to a steady run"),
    ("gen_nocatch_0", 1.2, False, "Small petrol engine coughs once weakly and dies after cranking, starter stops, failed start"),
    ("gen_stop_0", 2.5, False, "Small petrol generator switched off, engine runs down quickly with the last few slowing chuffs and stops, clunk"),
    ("gen_switch_0", 0.5, False, "Chunky plastic rotary switch on an industrial control panel turned with a firm click"),
]
LOOP_RMS_DB = -20.0
PEAK = {"gen_switch_0": 0.7}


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
        a = 0.95 * np.tanh(a / 0.95)   # (a soft limit: the small engine's exhaust pulses are spiky)
        with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes((a * 32767).astype("<i2").tobytes())
        print("%-16s %.2f s, rms %.1f dB, peak %.2f" % (name, len(a) / RATE, 20 * np.log10(np.sqrt(np.mean(a ** 2))), np.abs(a).max()))


if __name__ == "__main__":
    # (Superseded 7 Dec 2026: these files are now the soundscape's ElevenLabs recordings, Docs/Sound.md "Workshop
    # machines". Making them again here would put the old computed sounds back: only with --force.)
    if "--force" not in sys.argv:
        raise SystemExit("%s: its sounds are now the soundscape's recordings; run with --force to make the old ones again" % __file__)
    if len(sys.argv) == 3 and sys.argv[1] == "--fetch":
        fetch(sys.argv[2])
    elif len(sys.argv) == 2:
        level(sys.argv[1])
    else:
        print(__doc__)
        sys.exit(1)

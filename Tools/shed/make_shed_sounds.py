"""The roller doors' and the overhead hoist's own sounds (Data/Sounds/Workshop/door_*.wav, hoist_*.wav;
Upgrades/ADIRollerDoor and Hoist/ADIOverheadHoist play them). The person (3 Dec 2026): "roller door sound need
improving. hoist sound improvement." Each is a layer of its own, over the old made-up motor hum and clunks
(kept, quieter, so a build without these imported still sounds):

    door_motor_0   the door's geared motor running (a loop)
    door_rattle_0  the steel curtain's slats rattling as they wind over the barrel (a loop)
    door_stop_0    the bottom rail landing on the floor, or the curtain stopping at the top
    hoist_lift_0   the electric chain hoist lifting or lowering: motor whine and the chain through it (a loop)
    hoist_travel_0 the trolley's wheels rolling on the steel beam (a loop)
    hoist_brake_0  the hoist's brake catching as it stops

Made with ElevenLabs' sound effects (the project's account; see Data/Sounds/Workshop/CREDITS.md) from the
prompts below, then made mono 44.1 kHz 16-bit and levelled here: loops to an even loudness, one-shots to a
peak just under full.

    python3 Tools/shed/make_shed_sounds.py --fetch RAW   fetch new takes into RAW (needs the API)
    python3 Tools/shed/make_shed_sounds.py RAW           level RAW's takes into Data/Sounds/Workshop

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
    ("door_motor_0", 5, True, "Industrial roller shutter door electric motor running steadily, geared motor drone with chain drive, inside a large metal workshop, close up, no voices"),
    ("door_rattle_0", 5, True, "Corrugated steel roller shutter door slats rattling and clattering as the curtain rolls up onto its barrel, continuous metallic rattle, workshop"),
    ("door_stop_0", 1.5, False, "Heavy steel roller shutter door bottom rail hitting a concrete floor, deep metallic clang and rattle settling"),
    ("hoist_lift_0", 5, True, "Electric chain hoist lifting a heavy load in a workshop, steady motor whine with load chain links clicking through the sprocket, close up, no voices"),
    ("hoist_travel_0", 5, True, "Motorised trolley rolling along a steel I-beam overhead, steel wheels rumbling on the beam with a quiet electric motor hum, workshop"),
    ("hoist_brake_0", 1, False, "Electric hoist motor brake engaging with a solid clunk as it stops, chain swaying"),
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

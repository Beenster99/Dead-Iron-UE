#!/usr/bin/env python3
"""
Cuts the truck's engine sounds out of free recordings (see public/audio/CREDITS.md).

    python3 tools/audio/make_loops.py <folder of the source recordings> public/audio

The sources are the USC Optical Sound Effects Library (CC0) on the Internet Archive: download
each file named in SOURCES below from https://archive.org/download/<item>/<file>. Needs
ffmpeg and numpy.

What it does to each LOOP:
  - takes a steady stretch of the recording (found by measuring: level and pitch constant);
  - evens out slow swells in loudness, so the loop doesn't pulse once per turn of the loop;
  - finds an end point where the engine's beat lines up with the start, and crossfades the
    end into the start, so the loop turns over without a click or a skipped beat;
  - sets every loop to the same loudness (the game does the mixing);
  - writes it with a little of the loop repeated before its start and after its end, so the
    seam stays clean whatever padding the MP3 coder adds (the game loops the middle part).
A ONE-SHOT (starter clunk, gear lever) is just trimmed, faded and levelled.

It prints the table for src/audio/engineSamples.ts (each loop's length).
"""
import subprocess, sys, os, json
import numpy as np

SR = 44100
PAD = 0.25  # s of the loop repeated at each end of the file
TARGET_RMS = 0.1  # -20 dB re full scale

# name: (item on archive.org, file, start s, length s, rough beat Hz or 0, crossfade s)
LOOPS = {
    'idle': ('GOLD_TAPE_40_Motors', 'G40-14-Diesel Engine.wav', 36.5, 10.0, 21.75, 0.5),
    'low': ('GOLD_TAPE_15_Tanks_Bulldozers', 'G15-20-Caterpillar Working.wav', 33.0, 12.0, 35.7, 0.5),
    'mid': ('GOLD_TAPE_15_Tanks_Bulldozers', 'G15-02-Steady Army Truck.wav', 0, 10.0, 54.6, 0.5),
    'high': ('GOLD_TAPE_14_Trucks', 'G14-08-Diesel Truck.wav', 1.2, 4.2, 87.25, 0.35),
    'load': ('Red_Library_Trucks', 'R03-32-Old Truck Engine Working Hard.wav', 6.0, 11.0, 0, 0.8),
    'starter': ('SSE_Library_VEHICLES', 'VEHCar_Large car engine tries to start; never does_CS_USC.wav', 0.45, 1.1, 5.5, 0.12),
}
# name: (item, file, start s, length s)
SHOTS = {
    'starterOff': ('SSE_Library_VEHICLES', 'VEHCar_Large car engine tries to start; never does_CS_USC.wav', 1.97, 0.95),
    'gear1': ('SSE_Library_VEHICLES', 'VEHMisc_Car gear shift lever_CS_USC.wav', 9.2, 0.9),
    'gear2': ('SSE_Library_VEHICLES', 'VEHMisc_Car gear shift lever_CS_USC.wav', 17.0, 0.9),
    'gear3': ('SSE_Library_VEHICLES', 'VEHMisc_Car gear shift lever_CS_USC.wav', 21.2, 0.7),
    'gear4': ('SSE_Library_VEHICLES', 'VEHMisc_Car gear shift lever_CS_USC.wav', 29.65, 0.6),
}


def load(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(SR), '-af', 'highpass=f=28', '-f', 'f32le', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).astype(np.float64)


def smooth(x, n):
    return np.convolve(x, np.ones(n) / n, mode='same')


def level(x, window=1.0):
    """Evens out slow changes in loudness (by at most 4 dB either way)."""
    n = int(window * SR)
    env = np.sqrt(np.maximum(smooth(x * x, n), 1e-12))
    # The ends of a moving average see zeros beyond the clip: hold the nearest good value.
    env[: n // 2] = env[n // 2]
    env[-n // 2 :] = env[-n // 2 - 1]
    gain = np.clip(np.median(env) / env, 10 ** (-4 / 20), 10 ** (4 / 20))
    return x * gain


def steadiest(x, length, step=0.5):
    """The start (s) of the stretch of `length` s whose loudness varies least."""
    n = int(SR * 0.5)
    env = 10 * np.log10(np.maximum(smooth(x * x, n), 1e-12))
    best = (1e9, 0.0)
    for t in np.arange(2.0, len(x) / SR - length - 2.0, step):
        s = env[int(t * SR) : int((t + length) * SR)]
        spread = s.max() - s.min()
        # Loud and steady: quiet stretches (the lead-in and the tail) don't count.
        if s.mean() < env.max() - 8:
            continue
        if spread < best[0]:
            best = (spread, t)
    return best[1]


def make_loop(x, start, length, beat, fade):
    X = int(fade * SR)
    a = int(start * SR)
    slack = int(SR * (min(2.5 / beat, 0.2) if beat else 0.05))  # a beat or two either way
    lead = min(SR, a)  # some of the recording before and after, for the leveller's window
    y = level(x[a - lead : a + int(length * SR) + X + slack + SR], min(1.0, length / 2))[lead:]
    L = int(length * SR)
    head = y[:X]
    best = (-2.0, L)
    for e in range(L - slack, L + slack, 3):
        tail = y[e : e + X]
        c = float(np.dot(head, tail) / (np.linalg.norm(head) * np.linalg.norm(tail) + 1e-12))
        if c > best[0]:
            best = (c, e)
    rho, e = best
    out = y[:e].copy()
    t = np.linspace(0, 1, X)
    wa, wb = np.sin(t * np.pi / 2), np.cos(t * np.pi / 2)  # the start coming in, the end going out
    # Hold the power steady through the fade whatever the likeness of the two (rho).
    norm = np.sqrt(np.maximum(wa * wa + wb * wb + 2 * wa * wb * max(rho, 0), 1e-6))
    out[:X] = (head * wa + y[e : e + X] * wb) / norm
    return out, rho


def finish(x):
    x = x * (TARGET_RMS / np.sqrt((x * x).mean()))
    peak = np.abs(x).max()
    if peak > 0.9:  # a soft limit on the odd spike, rather than turning the whole loop down
        x = np.tanh(x / 0.9 * 1.2) / np.tanh(1.2) * 0.9 if peak > 1.2 else x * (0.9 / peak)
    return x


def write(path, x):
    pcm = (np.clip(x, -1, 1) * 32767).astype('<i2').tobytes()
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-', '-af', 'lowpass=f=11000', '-c:a', 'libmp3lame', '-b:a', '96k', path], input=pcm, check=True)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    os.makedirs(dst, exist_ok=True)
    table = {}
    for name, (_item, file, start, length, beat, fade) in LOOPS.items():
        x = load(os.path.join(src, file))
        if start == 0:
            start = steadiest(x, length + 1.5)
        loop, rho = make_loop(x, start, length, beat, fade)
        loop = finish(loop)
        P = int(PAD * SR)
        write(os.path.join(dst, f'{name}.mp3'), np.concatenate([loop[-P:], loop, loop[:P]]))
        table[name] = {'length': round(len(loop) / SR, 4), 'from': start, 'seam': round(rho, 2), 'peak': round(float(np.abs(loop).max()), 2)}
    for name, (_item, file, start, length) in SHOTS.items():
        x = load(os.path.join(src, file))
        s = x[int(start * SR) : int((start + length) * SR)].copy()
        f = int(0.004 * SR)
        s[:f] *= np.linspace(0, 1, f)
        g = int(0.08 * SR)
        s[-g:] *= np.linspace(1, 0, g)
        s = s * (0.5 / np.abs(s).max())
        write(os.path.join(dst, f'{name}.mp3'), s)
        table[name] = {'length': round(len(s) / SR, 3)}
    print(json.dumps(table, indent=1))


if __name__ == '__main__':
    main()

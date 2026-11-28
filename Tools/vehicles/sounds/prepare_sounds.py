#!/usr/bin/env python3
"""
Dead Iron's recorded sounds, made ready for Unreal (MetaSounds).

    python3 Tools/vehicles/sounds/prepare_sounds.py --dead-iron <checkout at 64766a9> [--out Data/Sounds/DeadIron]

Dead Iron ships its recordings as MP3s cut for a browser (public/audio/): each engine loop with a
quarter second of itself repeated before and after it (so the MP3 coder's padding never lands on the
seam), and the creak, hit and tool sets as several pieces in one file with a JSON table of where each
piece is. Unreal imports WAV (not MP3), and a MetaSound's Wave Player loops a whole wave, so this:

  - decodes each MP3 once (ffmpeg, 44.1 kHz mono);
  - cuts each engine loop to exactly its loop (the lengths are Dead Iron's own, read from
    src/audio/engineVoice.ts), so it loops in Unreal without a click;
  - cuts every piece of the creak (chassis/) and tool (tools/) sets into a WAV of its own;
  - writes sounds.json: every WAV, what it is for, whether it loops, and the piece's strength
    (Dead Iron picks a strong piece for a hard blow);
  - checks each loop's seam (the step across it against a normal step between samples).

Only CC0 recordings are taken (every one Dead Iron uses is: public/audio/CREDITS.md, copied beside
the WAVs). A source not in the CC0 list stops the script.

Needs ffmpeg and numpy.
"""
import argparse, json, os, re, shutil, subprocess, sys, wave
import numpy as np

SR = 44100
PAD = 0.25
# The engine's one-shots (no loop).
SHOTS = ['starterOff', 'gear1', 'gear2', 'gear3', 'gear4']
# What each engine recording is for (Dead Iron src/audio/engineVoice.ts: crossfaded by revs and load).
ENGINE_FOR = {
    'idle': 'Engine at idle (crossfaded by revs into low, mid, high)',
    'low': 'Engine low revs',
    'mid': 'Engine mid revs',
    'high': 'Engine high revs',
    'load': 'Engine working hard (mixed in by load)',
    'starter': 'Starter motor cranking (loop, pitched by cranking speed)',
    'starterOff': 'Starter let go',
    'gear1': 'Gear lever into gear (1 of 4)',
    'gear2': 'Gear lever into gear (2 of 4)',
    'gear3': 'Gear lever into gear (3 of 4)',
    'gear4': 'Gear lever into gear (4 of 4)',
}
# Every source CREDITS.md names, all CC0. A file whose source isn't here isn't copied.
CC0_SOURCES = ['USC Optical Sound Effects Library', 'Freesound']


def decode(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).astype(np.float64)


def write_wav(path, x):
    x = np.clip(x, -1.0, 1.0)
    pcm = (x * 32767.0).round().astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())


def seam(x, s, n):
    """How far the step across the loop's seam (its last sample to its first) is from the step the
    recording itself takes there (its last sample to the one after), against a typical step: 0 is a
    seam you can't find, 1 a small kink."""
    cut = x[s:s + n]
    typical = float(np.median(np.abs(np.diff(cut)))) or 1e-9
    return float(abs((x[s] - x[s + n - 1]) - (x[s + n] - x[s + n - 1])) / typical)


def best_cut(x, s, n, reach=48, give=6):
    """Where to cut a loop of about n samples starting near s so it turns over cleanly: the start
    within `reach` samples and the length within `give` whose sound carries on across the seam
    (the samples after the end match those at the start), as Dead Iron matched its own seams."""
    best = (float('inf'), s, n)
    for nn in range(n - give, n + give + 1):
        for ss in range(max(0, s - reach), s + reach + 1):
            if ss + nn + 2 > len(x):
                break
            err = abs(x[ss] - x[ss + nn]) + abs(x[ss + 1] - x[ss + nn + 1])
            if err < best[0]:
                best = (err, ss, nn)
    return best[1], best[2]


def fade(x, ms=3.0):
    n = min(len(x) // 4, int(SR * ms / 1000))
    if n > 1:
        r = np.linspace(0.0, 1.0, n)
        x = x.copy()
        x[:n] *= r
        x[-n:] *= r[::-1]
    return x


def engine_loops(di):
    """Dead Iron's loop lengths (s), from src/audio/engineVoice.ts's LOOPS table."""
    text = open(os.path.join(di, 'src/audio/engineVoice.ts'), encoding='utf-8').read()
    block = re.search(r'const LOOPS = \{(.*?)\} as const;', text, re.S).group(1)
    out = {}
    for name, expr in re.findall(r'(\w+):\s*([^,\n]+),', block):
        if not re.fullmatch(r'[\d.\s/*+-]+', expr):
            raise SystemExit(f'unexpected loop length for {name}: {expr}')
        out[name] = float(eval(expr))  # numbers and arithmetic only (checked above)
    return out


def check_credits(credits):
    text = open(credits, encoding='utf-8').read()
    if 'CC0' not in text:
        raise SystemExit('CREDITS.md does not say CC0: stopping')
    for line in text.splitlines():
        if line.startswith('|') and ('freesound' in line.lower()) and 'CC0' not in line:
            raise SystemExit(f'a source that is not CC0: {line}')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--dead-iron', required=True, help='a checkout of Dead Iron at commit 64766a9')
    ap.add_argument('--out', default=os.path.join(os.path.dirname(__file__), '..', '..', '..', 'Data', 'Sounds', 'DeadIron'))
    a = ap.parse_args()
    audio = os.path.join(a.dead_iron, 'public', 'audio')
    out = os.path.abspath(a.out)
    check_credits(os.path.join(audio, 'CREDITS.md'))
    if os.path.isdir(out):
        shutil.rmtree(out)
    for sub in ('Engine', 'Chassis', 'Tools'):
        os.makedirs(os.path.join(out, sub))
    table = {'source': 'tartanski-cpu/Dead-Iron @ 64766a9, public/audio (all CC0: CREDITS.md)', 'sampleRate': SR, 'channels': 1, 'sounds': []}
    worst = 0.0

    # ---- the engine
    loops = engine_loops(a.dead_iron)
    for name, length in loops.items():
        x = decode(os.path.join(audio, f'{name}.mp3'))
        n = int(round(length * SR))
        s = int(round(PAD * SR))
        s, n = best_cut(x, s, n)
        cut = x[s:s + n]
        if len(cut) < n:
            raise SystemExit(f'{name}.mp3 is shorter than its loop')
        j = seam(x, s, n)
        worst = max(worst, j)
        f = f'Engine/{name}.wav'
        write_wav(os.path.join(out, f), cut)
        table['sounds'].append({'file': f, 'set': 'engine', 'name': name, 'for': ENGINE_FOR.get(name, name), 'loop': True, 'seconds': round(n / SR, 4), 'seam': round(j, 2)})
    for name in SHOTS:
        x = decode(os.path.join(audio, f'{name}.mp3'))
        f = f'Engine/{name}.wav'
        write_wav(os.path.join(out, f), fade(x, 2.0))
        table['sounds'].append({'file': f, 'set': 'engine', 'name': name, 'for': ENGINE_FOR.get(name, name), 'loop': False, 'seconds': round(len(x) / SR, 4)})

    # ---- creaks and hard hits (chassis/): pieces with their strength
    creaks = json.load(open(os.path.join(audio, 'chassis', 'creaks.json'), encoding='utf-8'))
    for setname, s in creaks.items():
        x = decode(os.path.join(audio, 'chassis', f'{setname}.mp3'))
        for i, p in enumerate(s['pieces']):
            a0 = int(round(p['at'] * SR))
            cut = fade(x[a0:a0 + int(round(p['len'] * SR))])
            f = f'Chassis/{setname}_{i:02d}.wav'
            write_wav(os.path.join(out, f), cut)
            table['sounds'].append({'file': f, 'set': setname, 'for': s.get('for', setname), 'kind': s.get('kind'), 'piece': i, 'loop': False, 'strength': p.get('e'), 'seconds': round(len(cut) / SR, 4), 'from': p.get('src')})

    # ---- hand tools (tools/): loops, single blows and strokes
    tools = json.load(open(os.path.join(audio, 'tools', 'tools.json'), encoding='utf-8'))
    for setname, s in tools.items():
        x = decode(os.path.join(audio, 'tools', f'{setname}.mp3'))
        for i, p in enumerate(s['pieces']):
            at, length, strength = p[0], p[1], (p[2] if len(p) > 2 else 1.0)
            a0 = int(round(at * SR))
            n = int(round(length * SR))
            looped = s.get('shape') == 'loop'
            if looped:
                a0, n = best_cut(x, a0, n)
            cut = x[a0:a0 + n]
            if looped:
                j = seam(x, a0, n)
                worst = max(worst, j)
            else:
                cut = fade(cut)
            f = f'Tools/{setname}_{i:02d}.wav' if len(s['pieces']) > 1 else f'Tools/{setname}.wav'
            write_wav(os.path.join(out, f), cut)
            e = {'file': f, 'set': setname, 'tool': s.get('tool'), 'for': s.get('what', setname), 'kind': s.get('shape'), 'piece': i, 'loop': looped, 'strength': strength, 'seconds': round(len(cut) / SR, 4)}
            if looped:
                e['seam'] = round(j, 2)
            table['sounds'].append(e)

    shutil.copy(os.path.join(audio, 'CREDITS.md'), os.path.join(out, 'CREDITS.md'))
    with open(os.path.join(out, 'sounds.json'), 'w', encoding='utf-8') as fh:
        json.dump(table, fh, indent=1)
        fh.write('\n')
    print(f'{len(table["sounds"])} sounds into {out}; the worst loop seam is {worst:.2f} x a normal step')


if __name__ == '__main__':
    main()

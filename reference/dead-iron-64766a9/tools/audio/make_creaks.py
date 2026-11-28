#!/usr/bin/env python3
"""
Cuts the truck's creaks, squeaks, bangs and rattles out of free recordings (CC0; credits in
public/audio/CREDITS.md once chosen).

    python3 -I tools/audio/make_creaks.py <folder of the source recordings> <out folder> [--fetch] [--kbps=96] [--only=a,b]

The game's sets (the owner's choices on the listening bench, 27 Nov 2026) are made with
    python3 -I tools/audio/make_creaks.py <sources> public/audio/chassis --fetch --only=leaf-metal,frame-girders,bang-shed,rattle-truck,load-scrap
and named in CONFIG.audio.chassis.samples. With no --only, every candidate set is made (the bench's).

--fetch downloads any source missing from the folder first (archive.org's USC library, and
Freesound's previews, which need no login). Needs ffmpeg and numpy.

Each SET below is one candidate voice for one sound (spring squeak, shackle tick, frame groan, the
bang of bottoming out, the stop's thud, the rattle after, the load jumping). It is cut from one or
more stretches of recordings into many short PIECES, each one creak, squeak or blow found by
measuring (no hand-picked times inside a stretch):
  - the stretch is filtered to the sound's band (a creak has nothing below a couple of hundred Hz
    worth keeping; a thud is nothing but the low end);
  - its loudness is followed every 2.5 ms; the quiet floor is a low percentile of it;
  - a piece starts where it rises well above the floor and ends where it has stayed near the floor
    for a while (or at the set's longest), with short fades so it starts and stops clean;
  - pieces too faint over the floor (hiss, a distant knock) are dropped;
  - each is levelled to the same peak, and its own strength before levelling is kept (0..1 in the
    set) so the game can choose a strong piece for a hard slip and a faint one for a light one.
The pieces of a set are written one after another, with silence between, into one MP3, and their
places into one JSON table: the game (and the listening bench) play a piece by its place.
"""
import subprocess, sys, os, json, urllib.request, urllib.parse
import numpy as np

SR = 44100
GAP = 0.12  # s of silence between pieces (and before the first): room for the MP3 coder's padding

# Where each source comes from: archive.org item (USC library) or a Freesound preview URL.
ORIGIN = {
    'G13-38-Squeaky Car Loop.wav': 'GOLD_TAPE_13_13.1_Cars',
    'G13.1-20-Old Car In and Squeak.wav': 'GOLD_TAPE_13_13.1_Cars',
    'G13.1-22-Old Car on Rough Road.wav': 'GOLD_TAPE_13_13.1_Cars',
    'G13-35-Rattling Car.wav': 'GOLD_TAPE_13_13.1_Cars',
    'G27-02-Metal Squeak.wav': 'GOLD_TAPE_27_Creaks',
    'G27-07-Back and Forth Crank.wav': 'GOLD_TAPE_27_Creaks',
    'R16-30-Large Metal Squeak.wav': 'Red_Library_Metal',
    'R16-29-Squeaky Wheel.wav': 'Red_Library_Metal',
    'R15-22-Metal Clanging and Squeaking.wav': 'Red_Library_Metal',
    'R16-35-Metal Thump.wav': 'Red_Library_Metal',
    'R08-55-Metal Clanks.wav': 'Red_Library_Metal',
    'R27-37-Metal Clanks and Hits.wav': 'Red_Library_Metal',
    'R29-47-Giant Door Creaks and Rattles.wav': 'Red_Library_Creaks',
    'R19-29-Banging, Open and Close Large Metal Door.wav': 'Red_Library_Impacts',
    'R29-27-Short Impact Sweeteners.wav': 'Red_Library_Impacts',
    'R18-54-Objects Rattle on Horse-Drawn Wagon.wav': 'Red_Library_Wagons',
    'R22-02-Metal Rattle Wood Rattle for Wagon.wav': 'Red_Library_Wagons',
    'METLMvmt-GIRDERS_Steel girders wrench and tear; creaking metal_CS_USC.wav': ('SSE_Library_METAL', 'MOVEMENT/'),
    'METLImpt_Metal hits against metal; foley_CS_USC.wav': ('SSE_Library_METAL', 'IMPACT/'),
    'METLImpt_Metal objects hitting and fall_CS_USC.wav': ('SSE_Library_METAL', 'IMPACT/'),
    'METLCrsh_Two cars crash foley; good metallic bump_CS_USC.wav': ('SSE_Library_METAL', 'CRASH & DEBRIS/'),
    'CHAINMvmt_Rattling chains or spurs; high metal clinks_CS_USC.wav': ('SSE_Library_CHAINS', 'MOVEMENT/'),
    '86234_1188748-hq.mp3': 'https://cdn.freesound.org/previews/86/86234_1188748-hq.mp3',  # nmscher, Car_Suspension_Creak.aif
    '118605_1269383-hq.mp3': 'https://cdn.freesound.org/previews/118/118605_1269383-hq.mp3',  # krb21, bed springs
    '390515_6762104-hq.mp3': 'https://cdn.freesound.org/previews/390/390515_6762104-hq.mp3',  # StinkhornAdrian, bedsprings
    '207993_1038806-hq.mp3': 'https://cdn.freesound.org/previews/207/207993_1038806-hq.mp3',  # unfa, creaking steel stool
    '429130_4437257-hq.mp3': 'https://cdn.freesound.org/previews/429/429130_4437257-hq.mp3',  # leonelmail, rusty door
    '515289_9159316-hq.mp3': 'https://cdn.freesound.org/previews/515/515289_9159316-hq.mp3',  # Breviceps, rusty door / ticks
    '475221_3248005-hq.mp3': 'https://cdn.freesound.org/previews/475/475221_3248005-hq.mp3',  # Sheyvan, metal slam
    '264889_2291325-hq.mp3': 'https://cdn.freesound.org/previews/264/264889_2291325-hq.mp3',  # EpicWizard, shed door hits
    '199455_2320755-hq.mp3': 'https://cdn.freesound.org/previews/199/199455_2320755-hq.mp3',  # martinimeniscus, Truck Rattle FF657
    '587443_5487341-hq.mp3': 'https://cdn.freesound.org/previews/587/587443_5487341-hq.mp3',  # SamsterBirdies, scrap metal
}

# The kinds of piece: the band kept (Hz), how far over the floor a piece must rise to start (dB) and
# to count at all, how long it may be, how long a quiet spell ends it, and how many a set keeps.
KINDS = {
    'creak':  dict(hp=180, lp=12000, on=12, keep=20, least=0.03, most=0.5, quiet=0.04, fade=0.012, n=32),
    'tick':   dict(hp=400, lp=14000, on=12, keep=20, least=0.01, most=0.15, quiet=0.015, fade=0.008, n=32),
    'groan':  dict(hp=60, lp=6000, on=10, keep=16, least=0.12, most=1.0, quiet=0.08, fade=0.04, n=16),
    'bang':   dict(hp=40, lp=14000, on=15, keep=24, least=0.08, most=1.0, quiet=0.06, fade=0.05, n=16),
    'thud':   dict(hp=25, lp=350, on=12, keep=20, least=0.08, most=0.6, quiet=0.05, fade=0.05, n=12),
    'rattle': dict(hp=150, lp=12000, on=8, keep=14, least=0.2, most=0.6, quiet=0.06, fade=0.03, n=16),
}

# The candidate sets: id -> (what it is for, kind, [(source, from s, to s)...]). Stretches start after
# each USC recording's spoken slate. A to of 0 is the end of the recording.
SETS = {
    # The leaves rubbing (spring squeak)
    'leaf-car':   ('Spring squeak', 'creak', [('86234_1188748-hq.mp3', 0, 0), ('G13-38-Squeaky Car Loop.wav', 2.5, 0), ('G13.1-20-Old Car In and Squeak.wav', 16.5, 32)]),
    'leaf-bed':   ('Spring squeak', 'creak', [('118605_1269383-hq.mp3', 0, 0), ('390515_6762104-hq.mp3', 0, 0)]),
    'leaf-metal': ('Spring squeak', 'creak', [('R16-30-Large Metal Squeak.wav', 0.4, 0), ('G27-02-Metal Squeak.wav', 2.5, 0)]),
    # The shackle's dry pin (short ticks)
    'shackle-wheel': ('Shackle tick', 'tick', [('R16-29-Squeaky Wheel.wav', 0.5, 0)]),
    'shackle-door':  ('Shackle tick', 'tick', [('429130_4437257-hq.mp3', 0, 0), ('515289_9159316-hq.mp3', 0, 0)]),
    'shackle-crank': ('Shackle tick', 'tick', [('R15-22-Metal Clanging and Squeaking.wav', 0, 0), ('G27-07-Back and Forth Crank.wav', 2.5, 0)]),
    # The frame and the body's mounts (groans)
    'frame-door':    ('Frame groan', 'groan', [('R29-47-Giant Door Creaks and Rattles.wav', 2.0, 0)]),
    'frame-girders': ('Frame groan', 'groan', [('METLMvmt-GIRDERS_Steel girders wrench and tear; creaking metal_CS_USC.wav', 1.0, 0)]),
    'frame-stool':   ('Frame groan', 'groan', [('207993_1038806-hq.mp3', 0, 0)]),
    # Bottoming out: metal on metal
    'bang-foley':  ('Bang', 'bang', [('METLImpt_Metal hits against metal; foley_CS_USC.wav', 0, 0)]),
    'bang-sweet':  ('Bang', 'bang', [('R29-27-Short Impact Sweeteners.wav', 0, 0)]),
    'bang-clanks': ('Bang', 'bang', [('R27-37-Metal Clanks and Hits.wav', 0, 0), ('R08-55-Metal Clanks.wav', 0, 0)]),
    'bang-shed':   ('Bang', 'bang', [('264889_2291325-hq.mp3', 0, 0), ('475221_3248005-hq.mp3', 0, 0)]),
    # The stop: the bump rubber's thud (the low end of real hits)
    'thud-door':  ('Stop thud', 'thud', [('R19-29-Banging, Open and Close Large Metal Door.wav', 0, 0), ('R16-35-Metal Thump.wav', 0, 0)]),
    'thud-crash': ('Stop thud', 'thud', [('METLCrsh_Two cars crash foley; good metallic bump_CS_USC.wav', 0, 0), ('R29-27-Short Impact Sweeteners.wav', 0, 0)]),
    # The rattle after: doors, bonnet, wings
    'rattle-road':  ('Rattle', 'rattle', [('G13.1-22-Old Car on Rough Road.wav', 2.0, 0), ('G13-35-Rattling Car.wav', 2.0, 0)]),
    'rattle-metal': ('Rattle', 'rattle', [('R22-02-Metal Rattle Wood Rattle for Wagon.wav', 1.0, 0)]),
    'rattle-truck': ('Rattle', 'rattle', [('199455_2320755-hq.mp3', 0, 0)]),
    # The load jumping in the back
    'load-wagon':  ('Load', 'rattle', [('R18-54-Objects Rattle on Horse-Drawn Wagon.wav', 0.5, 0)]),
    'load-chains': ('Load', 'rattle', [('CHAINMvmt_Rattling chains or spurs; high metal clinks_CS_USC.wav', 1.5, 0)]),
    'load-scrap':  ('Load', 'rattle', [('METLImpt_Metal objects hitting and fall_CS_USC.wav', 0, 0), ('587443_5487341-hq.mp3', 0, 0)]),
}


def fetch(src, name):
    where = ORIGIN[name]
    if isinstance(where, str) and where.startswith('https://'):
        url = where
    else:
        item, sub = (where, '') if isinstance(where, str) else where
        url = f'https://archive.org/download/{item}/{urllib.parse.quote(sub + name)}'
    print('fetching', url)
    urllib.request.urlretrieve(url, os.path.join(src, name))


def load(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype='<f4').astype(np.float64)


def band(x, hp, lp):
    """The stretch filtered to the sound's band (by FFT: a brick wall eased over a sixth of an octave)."""
    n = len(x)
    f = np.fft.rfftfreq(n, 1 / SR)
    X = np.fft.rfft(x)
    lo = np.clip((np.log2(np.maximum(f, 1) / hp) + 0.17) / 0.34, 0, 1)
    hi = np.clip((np.log2(lp / np.maximum(f, 1)) + 0.17) / 0.34, 0, 1)
    return np.fft.irfft(X * lo * hi, n)


def pieces(x, K):
    hop = int(0.0025 * SR)
    win = int(0.01 * SR)
    frames = 1 + max(0, (len(x) - win) // hop)
    env = np.array([np.sqrt(np.mean(x[i * hop:i * hop + win] ** 2)) + 1e-9 for i in range(frames)])
    db = 20 * np.log10(env)
    floor = np.percentile(db, 15)
    on, keep = floor + K['on'], floor + K['keep']
    off = floor + K['on'] * 0.5
    quiet = int(K['quiet'] / 0.0025)
    most = int(K['most'] / 0.0025)
    out = []
    i = 0
    while i < frames:
        if db[i] < on:
            i += 1
            continue
        a = max(0, i - 3)
        j, still = i, 0
        while j < frames and j - a < most:
            still = still + 1 if db[j] < off else 0
            if still >= quiet:
                break
            j += 1
        b = j - still + 2
        peak = db[a:b].max()
        if peak >= keep and (b - a) * 0.0025 >= K['least']:
            out.append((a * hop, min(len(x), b * hop + win), peak - floor))
        i = max(j, i + 1)
    return out


def cut(x, a, b, K):
    s = x[a:b].copy()
    fi = max(1, int(0.003 * SR))
    fo = max(1, min(len(s) // 3, int(K['fade'] * SR)))
    s[:fi] *= 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, fi))
    s[-fo:] *= 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, fo))
    return s


def write(path, x, kbps=96):
    pcm = (np.clip(x, -1, 1) * 32767).astype('<i2').tobytes()
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-', '-c:a', 'libmp3lame', '-b:a', f'{kbps}k', path], input=pcm, check=True)


def main(src, dst, get=False, kbps=96, only=None):
    os.makedirs(dst, exist_ok=True)
    cache = {}
    table = {}
    for sid, (what, kind, stretches) in SETS.items():
        if only and sid not in only:
            continue
        K = KINDS[kind]
        found = []
        for name, t0, t1 in stretches:
            path = os.path.join(src, name)
            if not os.path.exists(path) or os.path.getsize(path) == 0:
                if get:
                    fetch(src, name)
                else:
                    print(f'  ({name} missing: skipped)')
                    continue
            if name not in cache:
                try:
                    cache[name] = load(path)
                except subprocess.CalledProcessError:
                    print(f'  ({name} unreadable: skipped)')
                    continue
            x = cache[name]
            x = x[int(t0 * SR):(int(t1 * SR) if t1 > 0 else len(x))]
            x = band(x, K['hp'], K['lp'])
            for a, b, strength in pieces(x, K):
                found.append((strength, name, cut(x, a, b, K)))
        if not found:
            print(sid, 'nothing found')
            continue
        # The strongest `n`, spread over the sources, then in a mixed order (so neighbours differ).
        found.sort(key=lambda p: -p[0])
        found = found[:K['n']]
        top = max(p[0] for p in found)
        low = min(p[0] for p in found)
        rng = np.random.default_rng(7)
        order = rng.permutation(len(found))
        gap = np.zeros(int(GAP * SR))
        parts, info, at = [gap], [], GAP
        for k in order:
            strength, name, s = found[k]
            s = s / (np.abs(s).max() + 1e-9) * 0.7
            info.append({'at': round(at, 4), 'len': round(len(s) / SR, 4), 'e': round((strength - low) / max(1e-6, top - low), 3), 'src': name})
            parts += [s, gap]
            at += len(s) / SR + GAP
        write(os.path.join(dst, f'{sid}.mp3'), np.concatenate(parts), kbps)
        table[sid] = {'for': what, 'kind': kind, 'pieces': info}
        lens = [p['len'] for p in info]
        print(f'{sid:15s} {what:14s} {len(info):3d} pieces, {min(lens):.3f}..{max(lens):.3f} s, {at:.1f} s in all')
    with open(os.path.join(dst, 'creaks.json'), 'w') as f:
        json.dump(table, f, indent=1)


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    kb = [int(a[7:]) for a in sys.argv if a.startswith('--kbps=')]
    on = [a[7:].split(',') for a in sys.argv if a.startswith('--only=')]
    main(args[0], args[1], '--fetch' in sys.argv, kb[0] if kb else 96, on[0] if on else None)

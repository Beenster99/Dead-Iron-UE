#!/usr/bin/env python3
"""
Cuts the hand tools' sounds out of free recordings (all CC0; credits in public/audio/CREDITS.md once chosen).

    python3 -I tools/audio/make_tools.py <folder of the source recordings> <out folder> [--fetch] [--kbps=112] [--only=id,id,...]

--only cuts just the named sets (the game's: `--only=` the ids in CONFIG.audio.layers.tools.samples.sets, out
folder public/audio/tools); without it every candidate is cut, for the listening bench.

--fetch downloads any source missing from the folder first (archive.org's USC library, and Freesound's
previews, which need no login). Needs ffmpeg and numpy.

The owner (28 Nov 2026): the computed grinder "sounds hollow, as if inside something", the welder "like
bubbles", the panel-beating hammer "like somebody playing the xylophone". So, as with the creaks (change set
276), the tools are recordings, and the game decides only when and how hard they play.

Each SET is one candidate voice, of one of three shapes:
  - 'loop': a steady stretch of a recording (the grinder biting, the arc, the spray) made into a seamless
    loop: its last `XF` seconds are crossfaded (equal power) into its first, so it repeats with no seam.
    Levelled to the same loudness (RMS), so candidates compare fairly and the game sets the level.
  - 'hits': single blows found by measuring, as make_creaks.py does: loudness every 2.5 ms; a blow starts
    where it jumps well above the moment before, and ends where it has fallen 35 dB or the next one starts.
    Each is levelled to the same peak; its own strength before levelling is kept (0..1 in the set) so the
    game can choose a strong piece for a hard blow.
  - 'strokes': longer sounds (a pump's stroke, a squeal, a bolt bouncing): wherever the sound stands well over
    its floor, joined across short gaps.
A set's pieces (one for a loop) are written one after another, with silence between, into one MP3, and their
places into one JSON table: the game and the listening bench play a piece (or loop it) by its place, so the
MP3 coder's padding never comes into a loop.
"""
import subprocess, sys, os, json, urllib.request
import numpy as np

SR = 44100
GAP = 0.12  # s of silence between pieces (and before the first)
XF = 0.35  # s crossfaded at a loop's seam

FS = 'https://cdn.freesound.org/previews/'
# Where each source comes from: a Freesound preview (CC0 sounds only) or an archive.org item (USC library, CC0).
ORIGIN = {
    # The grinder.
    '512992.mp3': FS + '512/512992_5804919-hq.mp3',  # be_a_hero_not_a_patriot: 230 mm angle grinder on metal, close up
    '501172.mp3': FS + '501/501172_8644110-hq.mp3',  # shelbyshark: Angle Grinder On Metal (2)
    '273722.mp3': FS + '273/273722_4930786-hq.mp3',  # lextrack: Angle Grinder
    '412255.mp3': FS + '412/412255_4644020-hq.mp3',  # Mehdiikazemi: Angle grinder
    '347446.mp3': FS + '347/347446_2247456-hq.mp3',  # Kinoton: Angle grinder on/off grinding
    '496288.mp3': FS + '496/496288_10773661-hq.mp3',  # 16GPanskaToman_Kristian: Angle grinder tool
    '516593.mp3': FS + '516/516593_3874107-hq.mp3',  # jameswrowles: 9in Angle Grinder
    '461728.mp3': FS + '461/461728_7991093-hq.mp3',  # domiscz: Angle Grinder
    # The welder.
    '385995.mp3': FS + '385/385995_3474310-hq.mp3',  # ivolipa: Welding_3_continious
    '264827.mp3': FS + '264/264827_1038806-hq.mp3',  # unfa: MIG Welding
    '496210.mp3': FS + '496/496210_10725617-hq.mp3',  # tosha73: Welding machine
    '79697.mp3': FS + '79/79697_1231187-hq.mp3',  # labailey: welding2
    '17164.mp3': FS + '17/17164_99-hq.mp3',  # eruk: Lassen (welding)
    '256915.mp3': FS + '256/256915_1149179-hq.mp3',  # squashy555: Arc Welding
    'G32-12-Arc Welding.flac': 'GOLD_TAPE_32_Electricity',
    # The wire brush.
    '484857.mp3': FS + '484/484857_7663691-hq.mp3',  # PappaBert: Wirebrush
    '872972.mp3': FS + '872/872972_16682330-hq.mp3',  # loganzsound: Cleaning grill with brass brush
    # The spray can.
    '516815.mp3': FS + '516/516815_8956746-hq.mp3',  # C-V: Aerosol spray
    '476839.mp3': FS + '476/476839_1481531-hq.mp3',  # richwise: spray can
    '404927.mp3': FS + '404/404927_1079491-hq.mp3',  # squidge316: spray can twist open and spray
    '339121.mp3': FS + '339/339121_5246823-hq.mp3',  # lukebadluck: paint in spray 02
    # The hammer.
    'METLImpt_Metal barrel being hit with wooden hammer;_CS_USC.flac': ('SSE_Library_METAL', 'IMPACT/'),
    'R16-35-Metal Thump.flac': 'Red_Library_Metal',
    'R27-37-Metal Clanks and Hits.flac': 'Red_Library_Metal',
    'R28-41-Hammer Metal Stakes or Nails.flac': 'Red_Library_Tools',
    '785411.mp3': FS + '785/785411_16799146-hq.mp3',  # bubblegump1977: Sheet metal impact
    '244985.mp3': FS + '244/244985_4487520-hq.mp3',  # zbig77: Repair_metal
    '262000.mp3': FS + '262/262000_3820822-hq.mp3',  # olliehahn12: Hammer.aif
    '182821.mp3': FS + '182/182821_71257-hq.mp3',  # qubodup: Metal Hammer on Metal
    '592112.mp3': FS + '592/592112_3609684-hq.mp3',  # pablodavilla: HAMMER_1
    # Round two: the spanner and bolts, the ratchet, the foot pump.
    '591529.mp3': FS + '591/591529_4921277-hq.mp3',  # Rudmer_Rotteveel: Ratchet Wrench Fast Multiple
    '566049.mp3': FS + '566/566049_8615383-hq.mp3',  # Pagey1969: ratchet
    '616628.mp3': FS + '616/616628_6810382-hq.mp3',  # Loinnats: Socket wrench
    '147018.mp3': FS + '147/147018_2188235-hq.mp3',  # xxqmanxx: Socket Wrench
    'R18-01-Large Ratchet Turn and Spin.flac': 'Red_Library_Tools',
    '766417.mp3': FS + '766/766417_15764407-hq.mp3',  # DariusOW: Spanners clanging together
    '530074.mp3': FS + '530/530074_11537497-hq.mp3',  # magnuswaker: Wrench Clanking
    '488592.mp3': FS + '488/488592_4023516-hq.mp3',  # cjolley: metal wrenches, general handling
    '742600.mp3': FS + '742/742600_13504080-hq.mp3',  # xkeril: Squeaky metal screwed 01
    '624283.mp3': FS + '624/624283_1758452-hq.mp3',  # kendel: Bolt-NutDrop1
    '624284.mp3': FS + '624/624284_1758452-hq.mp3',  # kendel: Bolt-NutDrop2
    '510180.mp3': FS + '510/510180_7085413-hq.mp3',  # Kiyoshiakira: Bolt drop
    '378359.mp3': FS + '378/378359_7020379-hq.mp3',  # 13GPanska_Lakota_Jan: Pumping bicycle air pump
    '627193.mp3': FS + '627/627193_13875907-hq.mp3',  # KaleidacousticsAudio: Bike Pump, pumping up tyre
    '248019.mp3': FS + '248/248019_4361022-hq.mp3',  # sophiehall3535: Foot Pump
}

# id: (tool, what it is in the owner's words, shape, [(source, from s, to s), ...], band (hp, lp) Hz)
SETS = {
    # The disc biting metal (the game crossfades it in by how hard the disc is pressed).
    'grind-A': ('grinder', '230 mm grinder on steel, close', 'loop', [('512992.mp3', 22, 32)], (60, 16000)),
    'grind-B': ('grinder', 'grinder on metal, bright', 'loop', [('501172.mp3', 6, 15)], (60, 16000)),
    'grind-C': ('grinder', 'grinder, hard and loud', 'loop', [('273722.mp3', 13.5, 18.5)], (60, 16000)),
    'grind-D': ('grinder', 'grinder, uneven bite', 'loop', [('412255.mp3', 3, 10)], (60, 16000)),
    'grind-E': ('grinder', 'grinder, workshop', 'loop', [('347446.mp3', 34, 39)], (60, 16000)),
    'grind-F': ('grinder', 'grinder, steady', 'loop', [('496288.mp3', 9, 18)], (60, 16000)),
    # The disc spinning free (no bite): the game slows and speeds it with the motor.
    'spin-A': ('spin', '9 inch grinder running', 'loop', [('516593.mp3', 7, 13)], (40, 16000)),
    'spin-B': ('spin', 'small grinder running', 'loop', [('461728.mp3', 0.6, 3.6)], (40, 16000)),
    # The MIG arc.
    'weld-A': ('welder', 'MIG welding, continuous', 'loop', [('385995.mp3', 3, 13)], (150, 16000)),
    'weld-B': ('welder', 'MIG welding, a bead', 'loop', [('264827.mp3', 4.1, 6.2)], (150, 16000)),
    'weld-C': ('welder', 'welding machine', 'loop', [('496210.mp3', 0.2, 3.4)], (150, 16000)),
    'weld-D': ('welder', 'welding, harsher', 'loop', [('79697.mp3', 4, 8)], (150, 16000)),
    'weld-E': ('welder', 'welding, fine crackle', 'loop', [('17164.mp3', 1, 9)], (150, 16000)),
    'weld-F': ('welder', 'arc welding (stick)', 'loop', [('256915.mp3', 9, 14)], (150, 16000)),
    # The wire brush (a stretch of strokes, looped).
    'brush-A': ('brush', 'wire brush strokes', 'loop', [('484857.mp3', 0.2, 5.4)], (300, 16000)),
    'brush-B': ('brush', 'brass brush scrubbing', 'loop', [('872972.mp3', 1, 9)], (300, 16000)),
    # The spray can.
    'spray-A': ('spray', 'aerosol can', 'loop', [('516815.mp3', 0.7, 2.3)], (400, 18000)),
    'spray-B': ('spray', 'spray can, fine', 'loop', [('476839.mp3', 7.7, 11)], (400, 18000)),
    'spray-C': ('spray', 'spray can, close', 'loop', [('404927.mp3', 4.1, 7.6)], (400, 18000)),
    'spray-D': ('spray', 'paint spray, soft', 'loop', [('339121.mp3', 17.5, 27)], (400, 18000)),
    # The hammer: blows. "dull" for a dent (the panel gives), "ring" for a straight panel.
    'hit-A': ('hammer', 'barrel hit with a mallet (dull)', 'hits', [('METLImpt_Metal barrel being hit with wooden hammer;_CS_USC.flac', 0, 25)], (60, 16000)),
    'hit-B': ('hammer', 'metal thump (dull)', 'hits', [('R16-35-Metal Thump.flac', 0, 5)], (60, 16000)),
    'hit-C': ('hammer', 'sheet metal impact', 'hits', [('785411.mp3', 0, 3)], (60, 16000)),
    'hit-D': ('hammer', 'hammer, repairing metal', 'hits', [('244985.mp3', 0, 1.7)], (60, 16000)),
    'hit-E': ('hammer', 'hammer on metal (sharp)', 'hits', [('262000.mp3', 0, 9.4)], (60, 16000)),
    'hit-F': ('hammer', 'hammer on metal, hard', 'hits', [('182821.mp3', 0, 8.9)], (60, 16000)),
    'hit-G': ('hammer', 'hammering stakes', 'hits', [('R28-41-Hammer Metal Stakes or Nails.flac', 14, 32)], (60, 16000)),
    'hit-H': ('hammer', 'metal clanks (ringing)', 'hits', [('R27-37-Metal Clanks and Hits.flac', 0, 21)], (60, 16000)),
    'hit-I': ('hammer', 'hammer, long ring', 'hits', [('592112.mp3', 0, 7.6)], (60, 16000)),
    # Round two. The ratchet's clicks as a bolt is turned.
    'ratchet-A': ('ratchet', 'ratchet, fast', 'hits', [('591529.mp3', 0, 5)], (300, 18000)),
    'ratchet-B': ('ratchet', 'ratchet', 'hits', [('566049.mp3', 0, 17)], (300, 18000)),
    'ratchet-C': ('ratchet', 'socket wrench', 'hits', [('616628.mp3', 0, 1.05)], (300, 18000)),
    'ratchet-D': ('ratchet', 'large ratchet', 'hits', [('R18-01-Large Ratchet Turn and Spin.flac', 0, 20)], (150, 18000)),
    'ratchet-E': ('ratchet', 'socket wrench, bright', 'hits', [('147018.mp3', 0, 8.7)], (300, 18000)),
    # The spanner's jaws on the nut.
    'clink-A': ('clink', 'spanners knocking', 'hits', [('766417.mp3', 0, 3.7)], (200, 18000)),
    'clink-B': ('clink', 'wrench clanking', 'hits', [('530074.mp3', 0, 5.9)], (200, 18000)),
    'clink-C': ('clink', 'wrenches handled', 'hits', [('488592.mp3', 0, 60)], (200, 18000)),
    # A rusted thread giving.
    'squeal-A': ('squeal', 'squeaky screw turning', 'strokes', [('742600.mp3', 0, 7.4)], (300, 16000)),
    # The nut or bolt coming free and dropping.
    'drop-A': ('drop', 'bolt and nut drop', 'strokes', [('624283.mp3', 0, 3.4)], (150, 18000)),
    'drop-B': ('drop', 'bolt drop, short', 'strokes', [('624284.mp3', 0, 5.4)], (150, 18000)),
    'drop-C': ('drop', 'bolt drop, bright', 'strokes', [('510180.mp3', 0, 1.7)], (150, 18000)),
    # A stroke of the foot pump.
    'pump-A': ('pump', 'bicycle pump strokes', 'strokes', [('378359.mp3', 0, 10.9)], (80, 16000)),
    'pump-B': ('pump', 'pumping up a tyre', 'strokes', [('627193.mp3', 0, 27)], (80, 16000)),
    'pump-C': ('pump', 'foot pump', 'strokes', [('248019.mp3', 0, 16.4)], (80, 16000)),
}

MOST_HITS = 10


def fetch(src, name):
    path = os.path.join(src, name)
    if os.path.exists(path):
        return path
    o = ORIGIN[name]
    if isinstance(o, str) and o.startswith('http'):
        url = o
    else:
        item, sub = (o, '') if isinstance(o, str) else o
        url = 'https://archive.org/download/' + item + '/' + urllib.request.quote(sub + name)
    print('  fetching', name)
    urllib.request.urlretrieve(url, path)
    return path


def load(path):
    b = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', path, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(b, np.float32).astype(np.float64)


def band(x, hp, lp):
    """A gentle band (FFT, smooth edges): rumble and hiss beyond what the sound is made of left out."""
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    g = 1 / (1 + (hp / np.maximum(f, 1)) ** 4) / (1 + (f / lp) ** 4)
    return np.fft.irfft(X * g, len(x))


def loop(x):
    """A seamless loop: the tail crossfaded (equal power) into the head."""
    n = int(XF * SR)
    body = x[:-n].copy()
    t = np.linspace(0, 1, n)
    body[:n] = x[:n] * np.sin(t * np.pi / 2) + x[-n:] * np.cos(t * np.pi / 2)
    rms = np.sqrt(np.mean(body ** 2))
    return body * (0.12 / max(rms, 1e-6))


def hits(x):
    h = int(SR * 0.0025)
    n = len(x) // h
    e = np.sqrt(np.mean(x[: n * h].reshape(n, h) ** 2, axis=1)) + 1e-7
    db = 20 * np.log10(e)
    floor = np.percentile(db, 20)
    out = []
    i = 1
    while i < n:
        if db[i] - db[max(0, i - 4):i].min() > 14 and db[i] > floor + 20:
            j = pk = i
            while j < n and j - i < int(1.2 / 0.0025):
                if db[j] > db[pk]:
                    pk = j
                if j > pk + 8 and db[j] < db[pk] - 35:
                    break
                if j > pk + 12 and db[j] - db[j - 4:j].min() > 14:
                    break
                j += 1
            a, b = max(0, i * h - int(0.002 * SR)), j * h
            seg = x[a:b].copy()
            fo = min(len(seg) // 3, int(0.03 * SR))
            seg[-fo:] *= np.linspace(1, 0, fo)
            seg[:int(0.001 * SR)] *= np.linspace(0, 1, int(0.001 * SR))
            out.append((np.abs(seg).max(), seg))
            i = j
        else:
            i += 1
    out.sort(key=lambda p: -p[0])
    out = out[:MOST_HITS]
    top = out[0][0] if out else 1
    return [(p / top, seg * (0.7 / p)) for p, seg in out]


def strokes(x):
    """Longer sounds (a pump's stroke, a squeal, a bolt bouncing): wherever the loudness (20 ms) stands 12 dB
    over the floor, joined across gaps under 80 ms, at least 0.12 s; levelled as hits are."""
    h = int(SR * 0.02)
    n = len(x) // h
    db = 20 * np.log10(np.sqrt(np.mean(x[: n * h].reshape(n, h) ** 2, axis=1)) + 1e-7)
    loud = db > np.percentile(db, 15) + 12
    runs, i = [], 0
    while i < n:
        if loud[i]:
            j = i
            while j < n and (loud[j] or loud[j:j + 4].any()):
                j += 1
            if j - i >= 6:
                runs.append((i, j))
            i = j
        else:
            i += 1
    out = []
    for a, b in runs:
        seg = x[max(0, a * h - h):min(len(x), b * h + 2 * h)].copy()
        fi, fo = int(0.005 * SR), min(len(seg) // 4, int(0.05 * SR))
        seg[:fi] *= np.linspace(0, 1, fi)
        seg[-fo:] *= np.linspace(1, 0, fo)
        out.append((np.abs(seg).max(), seg))
    out.sort(key=lambda p: -p[0])
    out = out[:MOST_HITS]
    top = out[0][0] if out else 1
    return [(p / top, seg * (0.7 / p)) for p, seg in out]


def write(path, x, kbps):
    pcm = (np.clip(x, -1, 1) * 32767).astype('<i2').tobytes()
    subprocess.run(['ffmpeg', '-v', 'quiet', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '1', '-i', '-', '-b:a', '%dk' % kbps, path], input=pcm, check=True)


def main(src, dst, get=False, kbps=112, only=None):
    os.makedirs(dst, exist_ok=True)
    table = {}
    for sid, (tool, what, shape, stretches, (hp, lp)) in SETS.items():
        if only and sid not in only:
            continue
        found = []
        for name, a, b in stretches:
            path = fetch(src, name) if get else os.path.join(src, name)
            x = load(path)[int(a * SR):int(b * SR)]
            x = band(x, hp, lp)
            found += [(1.0, loop(x))] if shape == 'loop' else hits(x) if shape == 'hits' else strokes(x)
        sound = [np.zeros(int(GAP * SR))]
        at = GAP
        places = []
        for strength, seg in found:
            places.append([round(at, 4), round(len(seg) / SR, 4), round(float(strength), 3)])
            sound += [seg, np.zeros(int(GAP * SR))]
            at += len(seg) / SR + GAP
        write(os.path.join(dst, sid + '.mp3'), np.concatenate(sound), kbps)
        table[sid] = {'tool': tool, 'what': what, 'shape': shape, 'pieces': places}
        print(sid, tool, shape, len(places), 'piece(s)')
    with open(os.path.join(dst, 'tools.json'), 'w') as f:
        json.dump(table, f, indent=1)


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    kb = [int(a.split('=')[1]) for a in sys.argv[1:] if a.startswith('--kbps=')]
    on = [a.split('=')[1].split(',') for a in sys.argv[1:] if a.startswith('--only=')]
    main(args[0], args[1], '--fetch' in sys.argv, kb[0] if kb else 112, on[0] if on else None)

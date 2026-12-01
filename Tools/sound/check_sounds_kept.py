"""The game's recorded sounds are kept as they are (the person, 2026-11-30: the engine start sounds "are very good,
so keep them and augment additional sound layers over them"). Every file under Data/Sounds is listed with its
SHA-256 in Tools/sound/kept_sounds.sha256; this check fails if any listed file is changed or gone. New sounds may
be added (list them with --write once they're wanted for good); new effects go in as extra layers
(Sim/TruckSound/FaultLayers.h), never as replacements.

    python3 Tools/sound/check_sounds_kept.py            the check (CI)
    python3 Tools/sound/check_sounds_kept.py --write    list every sound now (only to add new ones)
"""
import hashlib
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
SOUNDS = os.path.join(ROOT, 'Data', 'Sounds')
AUDIO = ('.wav', '.ogg', '.mp3', '.flac', '.aif', '.aiff')
LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'kept_sounds.sha256')


def now():
    out = {}
    for d, _, fs in os.walk(SOUNDS):
        for f in fs:
            if os.path.splitext(f)[1].lower() not in AUDIO:
                continue   # (credits and notes: not sounds)
            p = os.path.join(d, f)
            out[os.path.relpath(p, ROOT).replace(os.sep, '/')] = hashlib.sha256(open(p, 'rb').read()).hexdigest()
    return out


def main():
    have = now()
    if '--write' in sys.argv:
        old = {}
        if os.path.exists(LIST):
            for line in open(LIST):
                h, p = line.rstrip('\n').split('  ', 1)
                old[p] = h
        changed = [p for p in old if p in have and have[p] != old[p]]
        if changed:
            sys.exit('check_sounds_kept: refusing to write: these kept sounds changed: %s' % ', '.join(changed))
        with open(LIST, 'w') as f:
            for p in sorted(have):
                f.write('%s  %s\n' % (have[p], p))
        print('check_sounds_kept: %d sounds listed' % len(have))
        return
    bad = []
    n = 0
    for line in open(LIST):
        h, p = line.rstrip('\n').split('  ', 1)
        n += 1
        if p not in have:
            bad.append('%s is gone' % p)
        elif have[p] != h:
            bad.append('%s has changed' % p)
    if bad:
        print('check_sounds_kept: FAIL\n  ' + '\n  '.join(bad))
        sys.exit(1)
    print('check_sounds_kept: all %d kept sounds unchanged' % n)


if __name__ == '__main__':
    main()

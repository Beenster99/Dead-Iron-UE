"""Every sound in the game is made with ElevenLabs (the person, 10 Dec 2026: "i wanted ALL sounds to be from eleven
labs now, the old sounds can all be removed"). Every audio file under Data/Sounds and Data/UI/Sounds is listed here
with its SHA-256 (Tools/sound/elevenlabs_sounds.sha256); the check fails on a file that isn't listed (a sound from
anywhere else) or a listed file that changed or is gone. A new or remade sound is listed with --write, and only once
it is an ElevenLabs take (its prompt in a maker under Tools/, credited in its folder's CREDITS.md).

    python3 Tools/sound/check_sounds_elevenlabs.py            the check (CI, SimTest workflow)
    python3 Tools/sound/check_sounds_elevenlabs.py --write    list every sound now
"""
import hashlib
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
FOLDERS = [os.path.join(ROOT, 'Data', 'Sounds'), os.path.join(ROOT, 'Data', 'UI', 'Sounds')]
AUDIO = ('.wav', '.ogg', '.mp3', '.flac', '.aif', '.aiff')
LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'elevenlabs_sounds.sha256')


def now():
    out = {}
    for top in FOLDERS:
        for d, _, fs in os.walk(top):
            for f in fs:
                if os.path.splitext(f)[1].lower() not in AUDIO:
                    continue   # (credits and notes: not sounds)
                p = os.path.join(d, f)
                out[os.path.relpath(p, ROOT).replace(os.sep, '/')] = hashlib.sha256(open(p, 'rb').read()).hexdigest()
    return out


def main():
    have = now()
    if '--write' in sys.argv:
        with open(LIST, 'w') as f:
            for p in sorted(have):
                f.write('%s  %s\n' % (have[p], p))
        print('check_sounds_elevenlabs: %d sounds listed' % len(have))
        return
    listed = {}
    for line in open(LIST):
        h, p = line.rstrip('\n').split('  ', 1)
        listed[p] = h
    bad = []
    for p in sorted(have):
        if p not in listed:
            bad.append('%s is not listed (every sound must be an ElevenLabs take: list it with --write once it is)' % p)
        elif listed[p] != have[p]:
            bad.append('%s changed since it was listed (remade? list it again with --write)' % p)
    for p in sorted(listed):
        if p not in have:
            bad.append('%s is listed but gone' % p)
    if bad:
        print('check_sounds_elevenlabs: FAILED')
        for b in bad:
            print('  ' + b)
        sys.exit(1)
    print('check_sounds_elevenlabs: all %d sounds are the listed ElevenLabs takes' % len(have))


if __name__ == '__main__':
    main()

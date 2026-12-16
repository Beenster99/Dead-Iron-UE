"""Every sound in the game is made with ElevenLabs (the person, 10 Dec 2026: "i wanted ALL sounds to be from eleven
labs now, the old sounds can all be removed"). Every audio file under Data/Sounds and Data/UI/Sounds is listed here
with its SHA-256 (Tools/sound/elevenlabs_sounds.sha256); the check fails on a file that isn't listed (a sound from
anywhere else) or a listed file that changed or is gone. A new or remade sound is listed with --write, and only once
it is an ElevenLabs take (its prompt in a maker under Tools/, credited in its folder's CREDITS.md).

    python3 Tools/sound/check_sounds_elevenlabs.py            the check (CI, SimTest workflow)
    python3 Tools/sound/check_sounds_elevenlabs.py --write    list every sound now

The one exception (the person, 11 Dec 2026, "I recorded them myself"): the engine sounds Tools/sound/make_recorded_engines.py
cuts from the person's OWN recordings (Data/Sounds/Engines, but for its ElevenLabs knock and tap) are listed in
Tools/sound/own_recordings.sha256 instead. --write puts every sound of that folder made from them there (OWN), the rest in
the ElevenLabs list.

And for now (the person, 14 Dec 2026, ElevenLabs out of credits: "sythesize the sounds until my credits return on eleven
labs"): the welder's, the sander's and the foot pump's whoosh and let-down hiss STAND-IN sounds Tools/sound/make_standins.py synthesises are listed in
Tools/sound/standin_sounds.sha256, and every run names them as still to be replaced by ElevenLabs takes.

And the engine voice (the person, 15 Dec 2026: "add them to the game too and provide a switch in settings to flick between
synthesized and real"): Engine Simulator's renders (Data/Sounds/Engines/voice/sim, from the EngineSoundSimulator v0.1.0
pack, Tools/sound/make_voice.py) are listed in Tools/sound/simulated_engines.sha256; the voice's takes of the person's own
recordings (Data/Sounds/Engines/voice/*_take.wav) go with their own recordings.
"""
import hashlib
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
FOLDERS = [os.path.join(ROOT, 'Data', 'Sounds'), os.path.join(ROOT, 'Data', 'UI', 'Sounds')]
AUDIO = ('.wav', '.ogg', '.mp3', '.flac', '.aif', '.aiff')
LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'elevenlabs_sounds.sha256')
OWN_LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'own_recordings.sha256')
STANDIN_LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'standin_sounds.sha256')
# Synthesised stand-ins until ElevenLabs credits return (make_standins.py NAMES).
STANDIN = tuple('Data/Sounds/Workshop/%s.wav' % n for n in ('weld_arc_0', 'weld_strike_0', 'weld_stop_0', 'sand_0') + tuple('sc_pump_whoosh_%d' % k for k in range(4)) + tuple('sc_tyre_hiss_%s_%d' % (s, k) for s in ('hard', 'mid', 'soft') for k in range(2)))
# The person's own recordings, cut by make_recorded_engines.py and engine_extract.py (grain banks; the 14 Dec Dead Iron
# Sounds diesels too): the recorded engines' files (not the mech_ layers).
OWN = tuple('Data/Sounds/Engines/' + s + '_' for s in ('lr101', 'scout', 'diesel4', 'diesel6', 'diesel8', 'petrol4', 'petrolv8', 'lr101v8')) + \
    tuple('Data/Sounds/Engines/voice/' + s + '_take' for s in ('diesel4', 'diesel6', 'diesel8', 'petrol4', 'petrolv8', 'lr101v8'))
SIM_LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'simulated_engines.sha256')
SIM = 'Data/Sounds/Engines/voice/sim/'


def is_own(p):
    return p.startswith(OWN)


def is_standin(p):
    return p in STANDIN


def which(p):
    return OWN_LIST if is_own(p) else (STANDIN_LIST if is_standin(p) else (SIM_LIST if p.startswith(SIM) else LIST))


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
        for path in (LIST, OWN_LIST, STANDIN_LIST, SIM_LIST):
            with open(path, 'w') as f:
                for p in sorted(have):
                    if which(p) == path:
                        f.write('%s  %s\n' % (have[p], p))
        print('check_sounds_elevenlabs: %d sounds listed (%d of them the person\'s own recordings)' % (len(have), sum(map(is_own, have))))
        return
    listed = {}
    for path in (LIST, OWN_LIST, STANDIN_LIST, SIM_LIST):
        if not os.path.exists(path):
            continue
        for line in open(path):
            h, p = line.rstrip('\n').split('  ', 1)
            if which(p) != path:
                print('check_sounds_elevenlabs: FAILED\n  %s is in the wrong list (%s)' % (p, os.path.basename(path)))
                sys.exit(1)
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
    print('check_sounds_elevenlabs: all %d sounds are the listed ElevenLabs takes or the person\'s own recordings' % len(have))
    left = [p for p in sorted(have) if is_standin(p)]
    if left:
        print('  %d synthesised stand-ins still to replace with ElevenLabs takes (make_standins.py): %s' % (len(left), ', '.join(os.path.basename(p) for p in left)))


if __name__ == '__main__':
    main()

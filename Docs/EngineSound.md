# Engine sound from real recordings: rev tracking and the granular engine (engine plan, 14 Dec 2026)

Plan: "Dead Iron UE: engine sound, starting and clutch plan". The sim drives every change; the sound only follows it.

## 1. Cutting a recording: `Tools/sound/engine_extract.py`

Works on any recording of an engine, not only ones made to a checklist (the person, 12 Dec 2026: public archive
recordings rarely fit it).

    python3 Tools/sound/engine_extract.py rec.wav --cyl 4 --idle 666 --report
    python3 Tools/sound/engine_extract.py rev1.wav rev2.wav --cyl 4 --idle 666 --bank scout

- Tracks the firing rate through the take (subharmonic summation on a whitened spectrum + a Viterbi path; `--idle`
  anchors the octave), rpm = firing Hz x 120 / cylinders.
- Cuts one engine CYCLE per grain (all cylinders once: two turns), tagged with its rpm and pulling (revs rising or
  steady) or coasting (falling).
- Finds events: crank, catch, shut-off.
- `--report`: rpm covered per 100 rpm, gaps, problems and whether it is usable (right cylinder count, wide rev travel,
  engine dominant, not clipped).
- `--bank NAME`: writes `Data/Sounds/Engines/NAME_grains.wav` (mono 16-bit 48 kHz) and `NAME_grains.json`.

Match a recording to a truck by CYLINDER COUNT (a 4 played as an 8 sounds wrong whatever the pitch).

## 2. Playing it: `Sim/TruckSound/Granular` and the MetaSound

`GranularEngine` plays cycle after cycle at the revs asked: the nearest recorded cycles (pulling or coasting by load),
each stretched at most a little to the exact speed and crossfaded into the next, levels matched to their neighbours.
`SimTest/EngineVoice/granular_test` sweeps every bank in `Data/Sounds/Engines/*_grains.json` from idle to top and fails
on a level jump over 4.5 dB or a stretch over 10% (a gap in the recording's revs).

In the game: the MetaSound node "DI Granular Engine" (`Fix/DIGranularNode.cpp`) wraps it, and
`/Game/Fix/Sounds/MS_DIGranularEngine` (built by `Tools/ue_build_engine_metasound.py`) exposes Bank, Rpm, Load, Seed.
`UDIEngineAudio` plays it where `engines.json` gives her kind `"grains": "<bank>"` (and `"grain_idle"`, the bank's
idle rpm) and both bank and asset exist; her loops then stay quiet. Cranks, catches, stops, knock and tap stay the
recorded ones. Without a bank she plays her loops as before.

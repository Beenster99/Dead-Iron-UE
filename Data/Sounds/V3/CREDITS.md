# The V3 pilot's engine (Carrick Surveyor III)

Its running loops (Fix/DIEngineAudio with Sim/V3/EngineBed, Data/V3/audio.json), imported to /Game/Fix/Sounds by
Tools/ue_build_fix.py. Cut by Tools/v3/audio/prepare_loops.py; each loop's revs measured from its firing rate
(Tools/v3/audio/firing_rate.py). Mono, 16-bit, 48 kHz.

| File | Heard at | Source |
|---|---|---|
| v3_idle.wav | 780 rpm | the person's ElevenLabs take "Close-mic recording #1", 2-12 s |
| v3_mid.wav | 1,230 rpm | the person's ElevenLabs take "Authentic close-mic #3", 8-11 s |
| v3_high.wav | 1,640 rpm | a steady high take generated with ElevenLabs sound effects (7 Dec 2026), 5-14 s |
| v3_catch.wav | she fires and settles (M5) | the person's ElevenLabs take "Realistic 1970s military #2", 0.6-2.5 s |
| v3_rundown.wav | shut off at idle, running down (M5) | the same take from 12 s to the end |
| v3_stall.wav | she stalls (M5) | the person's take "Realistic 1970s military #3" from 13 s to the end |

The one-shots' levels are matched to the idle loop's.

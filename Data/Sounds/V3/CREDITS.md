# The V3 pilot's engine (Carrick Surveyor III)

Its running loops (Fix/DIEngineAudio with Sim/V3/EngineBed, Data/V3/audio.json), imported to /Game/Fix/Sounds by
Tools/ue_build_fix.py. Cut by Tools/v3/audio/prepare_loops.py; each loop's revs measured from its firing rate
(Tools/v3/audio/firing_rate.py). Mono, 16-bit, 48 kHz.

| File | Heard at | Source |
|---|---|---|
| v3_idle.wav | 780 rpm | the person's ElevenLabs take "Close-mic recording #1", 2-12 s |
| v3_mid.wav | 1,230 rpm | the person's ElevenLabs take "Authentic close-mic #3", 8-11 s |
| v3_high.wav | 1,640 rpm | a steady high take generated with ElevenLabs sound effects (7 Dec 2026), 5-14 s |

# Every truck's engine, from the person's own recordings (11 Dec 2026)

The person recorded these themselves (a Land Rover 101, and their own Scout) and gave them to the game (the Scout, a diesel, is every diesel truck's engine; the LR101 only the Gunner's): "I recorded them
myself". They are the one exception to "every sound from ElevenLabs" (10 Dec 2026), at the person's ask, listed in
Tools/sound/own_recordings.sha256 rather than the ElevenLabs list (Tools/sound/check_sounds_elevenlabs.py checks both).
The source recordings are in Tools/sound/recordings; Tools/sound/make_recorded_engines.py cuts every file here and writes
engines.json (Sim/TruckSound/RecordedEngine, Fix/DIEngineAudio). Mono, 16-bit, 48 kHz.

| Files | What | From |
|---|---|---|
| lr101_idle | the whole idle take, looped at its best seam (825 rpm) | LR101_Idle.wav |
| lr101_rev1..3 | steady loops at 1,060, 1,580, 1,880 rpm, each louder (about +3, +8, +10 dB) | slices of LR101_Revving.wav measured at those revs |
| lr101_crank_045..105 | the starter turning it over at 45-105 % of a healthy crank | LR101_Startup2.m4a, its starter-turn (0.30-0.62 s) repeated |
| lr101_catch_hot / warm / cold | it fires and settles (cold: a fast idle easing down) | LR101_Startup1.m4a from 0.12 s; LR101_Startup2.m4a from 0.62 s |
| lr101_stop, lr101_stall | running down from idle, slower and quicker | the idle take, slowed |
| scout_idle | the whole idle take (666 rpm) | Scout_Idle2.m4a |
| scout_rev1..3 | 1,020, 1,420, 1,760 rpm, each louder | slices of Scout_revving.m4a and Scout_Fast_Idle.m4a |
| scout_crank_045..105 | its own starter at five speeds | Scout_start2.m4a, its crank (0.3-4.3 s) |
| scout_catch_hot / warm / cold | fires and settles | Scout_start2.m4a from 4.4 s; Scout_Cold_Startup1_v2.wav from 11.3 s |
| scout_stop, scout_stall | running down | the idle take, slowed |

Two layers here are ElevenLabs takes (the engine sound board, 10 Dec 2026), in the ElevenLabs list:

| File | Prompt |
|---|---|
| mech_knock.wav | Close-mic recording of the hard metallic injector knock and clatter of a big old diesel engine at a steady idle, the nailing sound only, steady rhythm, close microphone, dry, no reverb, no music, no voices (pitched 0.78, darkened) |
| mech_tap.wav | Close-mic recording of the steady rhythmic ticking and tapping of the valve rockers and tappets on top of an old idling engine, rocker cover off, light metallic ticks only, close microphone, dry, no reverb, no music, no voices (pitched 0.78, darkened) |

## Grain banks (engine plan, 14 Dec 2026)

Engine cycles cut by `Tools/sound/engine_extract.py --bank` (Docs/EngineSound.md), all from the person's own recordings:

| Bank | Engine | Cut from |
|---|---|---|
| scout_grains | 4-cylinder petrol (Scout) | Tools/sound/recordings/scout (all five takes) |
| lr101_grains | petrol V8 (Gunner) | LR101_Idle.wav, LR101_Revving.wav |
| diesel6_grains | 6-cylinder diesel (Ranger, Carrier, Surveyor, Drover, Thane) | Tools/sound/recordings/incoming/Diesel 6 cyl (Dead Iron Sounds) |
| diesel8_grains | 8-cylinder diesel (Wayfarer, Colossus) | Tools/sound/recordings/incoming/Diesel 8cyl (Dead Iron Sounds) |

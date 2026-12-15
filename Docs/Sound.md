# The world's sound, and the sound check

Owner: the "Get game sound working" thread. Folders: `Source/DeadIron/Sim/Ambience/`, `Source/DeadIron/Ambience/`,
`SimTest/Ambience/`, `Source/DeadIron/Sim/TruckSound/`, `Source/DeadIron/TruckSound/`, `SimTest/TruckSound/`,
`Tools/sound_test.ps1`.

## Why

The packaged 0.2.0 build was silent. Its sounds were cooked and its audio device opened (the game log shows
WASAPI on the player's speakers), but nothing in the world made a sound: the engine is only heard once she
turns, the tools only while used, the water only near a burn and thunder only in a storm. Standing in the shed
or walking the estate in the rain gave silence. Dead Iron always has the world round you: the wind, the trees
in it, the rain and birds (`src/audio/ambience.ts`, `ambienceModel.ts`, `natureProcessor.js`, `rainSound.ts`).

## What plays

All computed sample by sample, nothing recorded, as Dead Iron's (`Sim/Ambience/Nature.h`, plain C++):

| Sound | What it follows | Dead Iron's |
|---|---|---|
| Wind | the weather (rain, cloud, fog), the trees round you (sheltered under them), the lie of the land | `windLevel`, natureProcessor's turbulent drifts |
| Trees | the cover within 25 m (the estate's `ADIFoliage`), how hard it blows: leaves tick, needles sigh | `treeHiss`, natureProcessor's leaves |
| Rain | how hard it rains now; under a roof (the shed, a cab) duller and louder | `rainSound.ts` |
| Birds | daylight squared, more at dawn and dusk and over trees, none in rain or a gale; curlews on the open moor | `birdRate`, `pickBird`, `call` |
| Owl | at night, more under trees | `owlRate` |

`ADIAmbience` (one per machine that plays sound, from `UDIAmbienceSubsystem`) follows the listener, reads
`ADIWeather` (rain, cloud, fog, hour, daylight), counts the trees within 25 m, and traces 12 m up for a roof.
In a cab the wind is a quarter as loud and low passed at 1100 Hz (Dead Iron's `cab`); under the shed's roof
about half, low passed at 2600 Hz. Birds sing from perches 12 to 225 m off with Dead Iron's inverse fall and
the air taking their top off. Everything is at the World volume (Settings, Sound): the sounds are named
`DIWeatherAmbience...`, which `Game/DISettings.cpp` puts in the world's group.

## The sound check

`DeadIron.exe /Game/Maps/Estate -DISoundCheck[=<seconds>]` (default 12 s): listens to the main submix (what
actually goes to the speakers), loads every recorded sound the code plays by path (`ADISoundCheck::Required`:
the engine's loops, starter, gears, knocks, the workshop's tools), plays the idle loop, a clink and a bird,
then logs `DI TEST PASS sound:<map>: output rms ...` or `DI TEST FAILED sound:<map>: <why>` and quits. It also plays a truck's computed pipes at idle and checks that the recorded creaks and hits were read and
that every truck within earshot (50 m) made her two voices; a far truck's voices never run. It hears the game as
if its window were in front: a packaged game is otherwise silent behind another window (Unreal's
`UnfocusedVolumeMultiplier`), which failed 0.4.0's hands-off check with "nothing reached the speakers". It fails on no audio device, a sound missing from the
package, the world voice or the pipes never running, the creaks not read, a truck silent, or silence at the
output.

Its clock is real time, not the level's: it runs on while a menu or the help pauses the world, and a level
loaded after the first carries the same check on. It logs each stage (`sound: listening ...`, `playing ...`,
`deciding`), and a watchdog outside any level gives `DI TEST FAILED sound: no verdict ... stopped at "<stage>"`
and quits if no verdict comes 30 s after the wait (0.6.0 logged its start and then nothing).

`Tools/sound_test.ps1 -Exe <packaged exe>` runs it on the Estate (the Yard is editor-only now) and ends `SOUND TEST: PASS` or
`SOUND TEST: FAILED: <maps>`. `Tools/release/package.ps1` runs it after the placeholder check on every
package, and a failure fails the release. SimTest's `nature_sound_test` checks the voices in the cloud on
every pull request (never silent when they should be heard, follow the weather, cheap enough).

## Every sound of Dead Iron

The audit of 30 November 2026: every sound original Dead Iron makes (at 64766a9, `src/audio/` and the events the
game sends it), and what plays it here. A truck's own sounds are `Source/DeadIron/TruckSound/DITruckSound`
(two procedural voices at her engine, fed by `Fix/DIFixComponent` on every machine that draws her) over the plain
C++ ports in `Source/DeadIron/Sim/TruckSound/` (tested by SimTest's `truck_sound_test`).

| Dead Iron | What it is | Here |
|---|---|---|
| `engineVoice.ts` | the recorded diesel loops, crossfaded by revs, the load layer, the recorded starter | `Fix/DIEngineAudio` |
| `pipesProcessor.js` (blend) | each cylinder's blow through manifold, silencer and stack; intake, turbo whistle, fan | `Sim/TruckSound/Pipes` (pipes at 0.6, the recordings under them at 0.6 and the roar at 0.5, fading above their top speed: `highFade`) |
| `engineBeat.ts`, `dieselWorklet.ts` | the beat over the loops, the computed stand-in engine | not used: Dead Iron loads neither with the pipes on (its default) |
| `truckAudio.ts` layers | gear whine, fan, idle rattle, trickle of the fuel bowl, cracked injectors' spurts, oil running out, pouring, cooling ticks | `Sim/TruckSound/Layers` |
| `brakeSqueal.ts` | each wheel's squeal from brake and spin | `Layers` (`BrakeSqueal`) |
| horn | square through a ring and a body | `Layers`, the `Horn` key (H; LB + RB), with the master switch on, weaker on flat batteries |
| `truckAudio.ts` one-offs | the solenoid's click and clunk, a stall or overheat, winch slip, a lever or switch | `Layers` shots, from her events and her controls changing |
| gear lever | the recorded clunks | `DIEngineAudio::PlayGear` on a gear change |
| knock | an engine knock | `DIEngineAudio` (hit_A) |
| `toolSound` | clink, ratchet, squeal, tink, squirt, pump/wheeze, probe, scrub, spray, prime, spit, take | `Layers` shots: the primer and the bleed screw (`OnRep_Seen`), oil can, meter probes, pump chuck and strokes, dispersant and the spanner at her (`Fix/DIFixHands`); the workshop's spanner, ratchet, pump and jack keep their recordings (`Workshop/DIWorkshopHands`), as Dead Iron's `recordedTool` |
| `groundProcessor.js`, `chassisModel.ts`, `chassisSound.ts` | gravel, earth, grass, tarmac, mud; lugs, rumble, slide, wind past her; spring blows and landings; six stick-slip joints playing the recorded creaks; the recorded bang, rattle and load; loose parts; belly scraping; the cab's walls | `Sim/TruckSound/Ground` and `Pieces` (the recordings read from `Data/Sounds/DeadIron`) |
| winch, hook, crack, dig | recovery's sounds | `Recovery/DIRecoverySound` |
| water, splash, wading | `truckAudio.ts` water, splash | `Water/DIWaterSound` |
| `ambience.ts`, `natureProcessor.js`, `rainSound.ts` | wind, trees, rain, birds, owl | `Ambience/DIAmbience` (above) |
| thunder | | `Weather/DISky` |
| `toolAudio.ts`, `toolProcessor.js` | grinder, welder, wire brush loops | the blaster and sprayers here have their own recordings (`Workshop/DIWorkshopHands`); this game has no grinder, welder or brush |
| `chime.ts` | the pay banner's chime | none: Dead Iron UE has no pay banner (contracts pay on the board) |
| hinge squeal, rusty bolt squeal, jet suit, drone, generator, radio handset | | none: those features are not in Dead Iron UE |
| `crunch` | a soft body's dent | none: no soft body here |

Known limits: a client hears her lash and oil run only from what the host sends (the host hears them exactly);
a client's wheel loads come from her springs' squeeze; her joints' age is her condition on the host, a middling
age on clients.

## How far sounds carry

0.5.2's test: "I can hear a gear change from 200 yards!" The recorded one-offs (the gear lever, the tools, a
knock, a part put down) were played with Unreal's `PlaySoundAtLocation` and no attenuation, and an imported
sound has none of its own, so they were heard everywhere at full volume. Every sound placed in the world now
carries by its kind (`Sim/TruckSound/Reach.h`, made Unreal's by `Game/DISoundReach`): full within the inner
distance, falling away (Unreal's NaturalSound, -60 dB at the edge) to silence beyond it.

| Kind | Full within | Silent from | What |
|---|---|---|---|
| cab | 1.5 m | 15 m | her gear lever's clunk, switches and levers |
| hand | 1.5 m | 20 m | a clink, a ratchet's click, a part put down, the primer's stroke, the starter letting go |
| tool | 2 m | 35 m | the sandblaster and spray gun, the jack, a hammer on a dent |
| machine | 1.5 m | 36.5 m | the work lights' generator |
| ground | 3 m | 50 m | her tyres, springs, joints and body (TruckSound) |
| loud | 3 m | 60 m | an engine knock |
| engine | 4 m | 64 m | her recorded engine, her pipes and engine bay (TruckSound), her starter |

The winch, hoist and recovery's bangs keep their own (`UDIRecoverySound::Outdoors`, 43 m), the water its own.
What has no place says so on its line (`// sound-reach: 2D, ...`): the world round you, thunder, the sound
check's sounds, the torque wrench's beep and the parts book's telephone in your own ear.

Checked automatically: `Tools/sound/check_reach.py` (the Sound workflow) fails on any play of a sound without an
attenuation, and SimTest's `truck_sound_test` checks the ranges (every kind silent 200 yards off, a cab's sounds
by 20 m, a hand's by 25 m, a tool's by 40 m, each never louder further off).

## Engine fault hints (the soundscape)

The soundscape work (thread "Soundscape", 2 December 2026; plan: the project's "Dead Iron UE: Soundscape plan" doc). The
person's rules: subtle, not obvious; never a sound a real engine wouldn't make (no coughs, no gurgles you couldn't hear
over her, no footsteps); a fault mostly shows as what her engine *does*. So:

- **Her rhythm is the engine model's.** A fault that misses (air in the fuel, a dribbling injector, a weak coil, a dead
  lead, a blown gasket) drops beats in `Vehicle/Engine.cpp` already: her recorded voice dips (`Fix/DIEngineAudio`), her
  pipes lose that firing (TruckSound/DITruckSound `Fire`) and her revs hunt as the governor chases them. Nothing here
  changes that, or any recording.
- **Recorded hints are mechanical noises only**, laid over her in `Sim/TruckSound/FaultLayers` (after the D3 layers),
  timed to her firings, each a little different every time (pitch and level), silent on a sound truck:

| Hint | Her fault (`FaultNoises`, Fix/EngineTests) | What is heard | Level against her pipes at tick-over |
|---|---|---|---|
| nail | a dribbling injector | a hard metallic knock on that cylinder's firing, once a cycle | about -20 dB |
| gasket | a head gasket blown between two cylinders | a faint tick of escaping gas on both their firings | about -29 dB (sample "Subtle C") |
| spark | a weak coil, failed condenser, burnt points, tracking cap, bad lead | a bang in the exhaust after about half her misses, never two within 0.6 s | bangs stand out ("Clearer") |
| lean | a blocked carb jet | now and then a pop back through the carb, mostly as she's revved | short pops |
| rich | a clogged air filter, a flooding carb | a low woolly burble under her; the odd bang on the overrun | about -20 dB |

The recordings are `Data/Sounds/Faults` (credits there), read loose like the chassis pieces
(`UDITruckSound::FaultGrains`), listed by `Tools/sound/check_sounds_elevenlabs.py`, and the packaged sound check fails if any
isn't read. SimTest `fault_sound_test` checks each is heard at its level, adds nothing without the files or on a sound
truck, and that a dead cylinder bangs now and then, not every cycle.

## The Scout's petrol engine

The Scout is petrol but played the diesel recordings. The soundscape gave her steady petrol loops of her own
(`Data/Sounds/Petrol`: idle at 820 rpm, 2,100 and 3,150, generated with ElevenLabs; the idle looped from its most even
stretch so a sound engine idles solid). `Fix/DIEngineAudio` plays them on any petrol engine (`SetPetrol`, from her spec
each frame, so a diesel conversion swaps back), crossfaded by revs as the diesel's four are; the starter, its clunk and
the load layer are the same recordings every truck has (the start sounds stay as they are). Imported by
`Tools/ue_build_fix.py`; without them imported she falls back to the diesel loops. The sound check requires them.

## Tool sounds (the soundscape)

Generated with ElevenLabs from the soundscape's first sample pack, in `Data/Sounds/Workshop` (imported with the
rest by `Tools/ue_build_workshop.py`, credited in its CREDITS.md):

- **A rusted-in fixing cracks free.** Undoing a fixing for the first time can crack before the ratchet, more
  likely the rustier its part (none at rust 0.2 or under, at most 85 %). A fixing done up again and undone
  later comes undone quietly. `UDITeardownComponent::HostCrackedFree`, played by the hands as `ESound::Crack`
  (`bolt_crack_0`/`_1`).
- **A can glugs as it pours.** While a fluid can is tipped over a filler with something in it, it plays one
  gulp after another (`pour_glug_0` .. `_3`, pitch varied), at the spout, on every machine
  (`ADIFluidCan::Tick`).

- **Doors and bonnets.** Every hinged door, locker door, tailgate, bonnet and lid creaks when it is clicked
  (whichever way it swings) and slams only when its swing reaches shut (the person, 15 Dec 2026: "a creak (when
  pressed) and a slam when closed"). Four voices by size (`cab`, `locker`, `tail`, `bonnet`;
  `Sim/Workshop/DoorSounds.h` `DoorVoiceOf`), six takes each of `door_creak_<voice>_<n>` and
  `door_slam_<voice>_<n>`, never the same take twice in a row. The host says when one is clicked
  (`UDITeardownComponent::MulticastSwung`, from `HostSetOpen`) and every machine creaks it; `ShowHinges` slams it
  where it is drawn reaching shut. The battery locker (`UDIBatteryLocker`) does the same with the locker voice.
  Made by `Tools/sound/make_door_sounds.py` from ElevenLabs takes already in the game (the cab door and bonnet
  slams, leaf spring squeaks, jack and chassis creaks, body rattles, the roller door's thump), as ElevenLabs had no
  credits; checked by SimTest/Doors.

No footsteps (the person, 2 Dec 2026). Only sounds for things the game does are added: the compression
tester and body filler from the sample pack wait for those jobs.

## The soundscape's recordings

The person, 7 December 2026: new ElevenLabs sounds across the game (not the engines), recorded sound first, computed
sound only for shaping and as a fallback. Each sound is a few dry takes, `Data/Sounds/Workshop/sc_<name>_<n>.wav`
(imported with the workshop's sounds), played by `Game/DISoundBank::Play` (a different take each time, its pitch varied
a little). Each sound's level, reach and pitch spread are in `Data/Sounds/Workshop/soundscape.json`, read loose at
the first play, so they can be tuned without a rebuild. Where a sound's takes aren't imported, the caller plays what it
played before (the computed thump or Dead Iron's recording).

Batch 1 (hand tools, the workshop and recovery): her cab levers, the winch slipping, a panel crumpling, hooks, a line
or plank breaking, a spade, the ratchet (sliced into single clicks), a spanner's clink, a rusty thread's squeal, a
bolt's ring, the oil can, the foot pump, a meter probe, the wire brush, a spray, the primer and the bleed screw's air,
froth and fuel, a tool out of the roll, a part set down, the jack and the crane's pump, the hoist's clunks. Her
starter's click and clunk, a stall and her cooling ticks stay computed (her engine's and starting sounds are not
part of this). All are in the packaged sound check (`ADISoundCheck::Required`).

### Workshop machines (batch 2)

The machines' own files were made again with ElevenLabs, under the same names, so nothing that plays them changed:
the sandblaster (`blast_*`), the spray gun, the airline hiss, the pressure washer (`washer_*`), the penetrating oil
can (`oil_squirt_*`), the overhead hoist (`hoist_*`), the roller doors (`door_*`) and the generators (`gen_*`). Each
was set to the loudness of the file it replaced, so the game's mix holds; the running ones are seamless loops. Their
old makers (`Tools/workshop/make_oil_sounds.py`, `Tools/lights/make_generator_sounds.py`,
`Tools/washer/make_washer_sounds.py`, `Tools/shed/make_shed_sounds.py`) now refuse to run without `--force`, so the
recordings aren't overwritten by accident. The parts book's telephone stays as it was (its earpiece ring is made by
`Tools/shop/make_shop_sounds.py`, kept in step by CI).

### Her continuous layers (batch 3)

A truck's continuous layers in `Sim/TruckSound/Layers` play the soundscape's recordings (`Data/Sounds/Truck`, read
loose by `LoadRecordedLayers`, `UDITruckSound::RecordedLayers`) in place of the computed tones and noise: the gear
whine, the brakes' squeal, the horn, the running gear's faults (a worn wheel bearing, a dry gearbox or axle, a worn
release bearing, shoes worn to the metal), oil running out, fuel running into the bowl and pouring. Each loops; the
sim still drives it (its speed follows what the computed note would have been, within 0.4 to 2.5 times, and its level
the computed level, set so it is as loud as the computed layer was: SimTest `truck_sound_test`, "Recorded layers").
Her engine's own layers (the fan, the idle rattle, cracked injectors) stay computed. Where a file is missing, its
layer is computed as before.

### The outdoors, recorded (batch 4)

The wind, the trees, the rain and the birds (`Sim/Ambience/Nature`) play the soundscape's recordings
(`Data/Sounds/Nature`, read loose by `LoadRecordedNature`, `DIRecordedNature()` in `Ambience/DIAmbience`). The sim
still does the weather's work: the wind's strength and gusts crossfade a soft and a strong wind loop and swell them,
the cover and the share of conifers bring in leaves or pine needles, the rain's strength crossfades light and heavy
rain (on a roof, the cab's or the shed's, its own loop), and each bird call is one of three takes of the kind, chosen
by the call's seed, through the place's echo. Levels are set so each is as loud as the computed voice was (SimTest
`nature_sound_test`, "The recorded outdoors"). Thunder (`Weather/DISky.cpp`) plays one of two recorded rolls, low
passed the further off it is and as loud as the computed roll for that distance. A recovery winch's motor
(`Data/Sounds/Recovery/winch_motor.wav`) loops, sped up and slowed with the winch's computed pitch; the hoist's and
the roller door's hums are unchanged. Anything missing falls back to the computed voice.

### Tyres and water, recorded (batch 5)

Her tyres on the ground (`Sim/TruckSound/Ground`) play the soundscape's recordings (`Data/Sounds/Ground`,
`UDITruckSound::RecordedGround`) in place of the computed gravel crunches and grit, earth clods, grass blades and the
mud's suck and churn: four loops, each at the level the computed stream had for the same surface share and speed
(SimTest `truck_sound_test`, "Recorded ground"), a little faster the faster she goes. The stones' knocks, the lugs'
hum, the rumble up her frame, the howl on a hard road, her joints' creaks and every blow stay as they were. The water
(`Sim/Water/WaterVoice`) plays `Data/Sounds/Water`: a burn babbling and in spate, crossfaded by how swift and big it
is and duller from far off; the wash round her wheels; and three plunges (SimTest `water_voice_test`, "Recorded
water"). Missing files fall back to the computed voices.

## Every sound is ElevenLabs' (10 December 2026)

The person, 10 December 2026: "i wanted ALL sounds to be from eleven labs now, the old sounds can all be removed". This
retires the earlier rule to keep Dead Iron's engine start and running recordings. Every audio file the game plays is now
an ElevenLabs sound-effects take, and nothing heard in the game is computed:

- **Remade in place, same names.** Dead Iron's recordings still played (her diesel loops, the load layer, the starter
  and its letting go, the gear lever, the tools' clinks, hits, pumps and ratchets, the starting spray, a bolt dropped,
  and her chassis' 96 creaks, bangs, rattles and load clatters), the files that were computed or cut from Dead Iron's
  (the jack's strokes, creaks and letting down, the torque wrench's beep, the telephone, a part put down, the special
  machines' sprocket, coupling, winch clutch and cable), and the person's own exhaust bang (Data/Sounds/Faults). Each is
  set to the loudness of the file it replaced (`Tools/sound/elevenlabs_levels.json`), so the mix holds and nothing that
  plays them changed. Dead Iron's unused tool recordings (brush, grinder, spin, squeal, weld) are gone.
- **Her engine is her recordings alone.** The computed pipes (`Sim/TruckSound/Pipes`) are never heard: her four diesel
  loops play at their full level, crossfaded by revs at the revs each was measured to run at (idle 780, 1,110, 1,840 and
  2,400 rpm, `Fix/DIEngineAudio` Loops), each looped from its steadiest four seconds. A misfire still dips her voice.
- **Her engine bay, recorded** (`Sim/TruckSound/Layers`, `Data/Sounds/Truck`): the fan, the idle rattle and cracked
  injectors' spurts are loops; the solenoid's click and clunk, a stall and the cooling ticks are takes played whole.
- **Her tyres, frame and body, recorded** (`Sim/TruckSound/Ground`, `Data/Sounds/Ground`): the lugs and a hard road's
  hiss, the rumble up her frame, tyres sliding, the air past her and her belly scraping are loops; stones knocking under
  her, blows into her body and her steel and tin ringing are takes. The sim still decides when and how hard.
- **The rest**: a roller door's thumps and the ping's call tone (`Game/DISoundBank` "door_thump", "ping"), the shed
  radio's static between stations (`Data/Sounds/Radio/radio_hiss.wav`, `Upgrades/DIShedRadio`); the hoist's and roller
  door's computed hums are silent (their recorded motor layers carry them).

Each new recording is set to the computed sound's loudness by SimTest `truck_sound_test` ("Recorded layers", "Recorded
ground, the rest"). The computed code stays only as the fallback if a file can't be read, and the packaged sound check
fails the release if any of them isn't read (`ADISoundCheck`). Every audio file under `Data/Sounds` and
`Data/UI/Sounds` is listed in `Tools/sound/elevenlabs_sounds.sha256`; `Tools/sound/check_sounds_elevenlabs.py` (SimTest
workflow) fails on a file that isn't (it replaces the old `check_sounds_kept.py`). All the prompts are in
`Tools/sound/make_elevenlabs.py` (`--fetch RAW`, then `RAW` to cut, loop and level); the raw takes are in the project
files (soundscape/all-el/raw). The old makers of computed or Dead Iron-cut sounds are deleted.

## Rooms, distance and occlusion

- **Rooms.** `Game/DIAcoustics` (a world subsystem) switches Unreal's reverb with where the local player is: her cab
  (seated, cab view: a short tight ring), the shed (inside the shed's box, `ADIWorkPower::InShed`: a long bright
  tail off the steel walls) or outdoors (a faint wash). Each room's `UReverbEffect` is made in code; a room is switched
  to after 0.3 s in it, faded over 0.5 s.
- **Reverb send.** Every placed sound sends to the room's reverb by distance (`DISoundReach`): 15 % wet close by,
  80 % at the edge of its reach. The recordings are made dry for this.
- **Distance.** A sound is dulled with distance, full brightness within its inner reach down to 2.5 kHz at its edge.
- **Occlusion.** A tool's, a machine's or a bang's sound behind something solid (a shed wall, a parked truck, a bank)
  is muffled to 1.2 kHz and quieter (0.45), eased over 0.25 s. Not for a hand's sound or her engine's, which are
  placed inside the part that makes them.

## Not done yet

- Footsteps (Dead Iron has none).
- The engine's MetaSound (`/Game/Fix/Sounds/MS_Engine`) is still not built; the crossfaded loops play instead.

## 0.15.0's silent idle, and every sound layered (10 December 2026)

0.15.0 cranked and then idled in silence. Each truck's recorded engine loops (Fix/DIEngineAudio) were started
when it was built and left playing at volume 0.001 while it was off; Unreal culls a voice that quiet and a culled
one never came back. The computed pipes had covered this up until PR 600 switched them off. A parked fleet's
whispering loops also held voices that the doors and tools needed. Now a loop starts when it is wanted and stops
when it is not (KeepAlive). Engine voices have priority 4 and are always looping, whatever their import says.

The voice limit is 256 (Config/DefaultEngine.ini). The packaged sound check (ADISoundCheck, Tools/sound_test.ps1)
now also:
- takes a recorded engine beside the listener through off, cranking and idling, and fails unless every loop it
  wants is playing and not virtualised;
- plays every sound in `Required()` at once, on top of the weather and that engine, and fails if any one of them
  is dropped, virtualised or stops before 80% of its length (or of the 5 s watched).
Any new recorded sound goes in `Required()` so that it is checked too.

Rain and a thin engine (same day): with rain on a roof the person heard only the rain. The ElevenLabs roof
drumming played at 1.4× the open rain and buried the recorded engine, which since PR 600 had nothing under it.
The roof factor is now 0.55 (FRainVoice::LevelFor). The recorded engine is louder (Volume 1.8, Light 0.75), its
low-pass opens from 6 kHz, not 3.2 kHz, and each loop gains a body layer: the same recording an octave down under
a 450 Hz low-pass, at 0.4 (the Scout "sounded like a 250cc").

Bigger engines (0.15.1): every truck's engine loops (idle, low, mid, high, load) and the Scout's petrol loops were
remade from "big" prompts in Tools/sound/make_elevenlabs.py: a ten-litre six-cylinder diesel with a deep bass exhaust
and clatter on top, a howl and turbo whine at the top end and under load, and a four-litre straight-six petrol for
the Scout. They are much darker than the old takes (spectral centroid about 1 kHz, was 3.9 kHz). The steadiest of two
takes each was used. Raw takes are in /mnt/project-files/soundscape/all-el/raw-big (1,840 credits). The loops keep their
slots' revs. Each needs Tools/ue_build_fix.py on the PC to import.

## Every truck's engine from the person's own recordings (11 December 2026)

The person recorded a Land Rover 101 and their own Scout and asked for them on every vehicle: the starts used "across the
board", the battery-to-catch phase varied so each vehicle sounds different, louder with the revs, deeper for bigger
engines, and knock and tap sitting behind the engine. They are the one exception to "every sound from ElevenLabs"
(Tools/sound/own_recordings.sha256; the check reads both lists).

- **Sounds**: Tools/sound/make_recorded_engines.py cuts Data/Sounds/Engines from Tools/sound/recordings and writes
  engines.json. Two sets (lr101, scout), each: the WHOLE idle take as a loop (short loops of a real recording are heard
  repeating), three rev loops built from slices of the real revving measured at those revs (louder each step, about
  +10 dB idle to top), the starter turning it over at five speeds (slower = time-stretched, only a quarter into pitch,
  quieter), hot/warm/cold catches from Startup 1 and 2 (not 3), a stop and a stall. Plus mech_knock and mech_tap
  (ElevenLabs, the sound board's) played 16 and 20 dB under the engine.
- **Kinds** (engines.json "kinds"): every diesel truck plays the Scout's set (the person, 11 Dec 22:28: the LR101 made
  them all sound like petrol V8s), at a depth by size (pitch 1.0 the Scout down to 0.75 the Thane) with more low note
  (the loops an octave down under a low-pass) the bigger it is. Only the Gunner (a real LR101) plays the V8. The V3 pilot keeps its own bed. Sim/TruckSound/RecordedEngine is the plan (SimTest/EngineVoice).
- **In play** (Fix/DIEngineAudio): her revs are put in the recording's terms (her idle its idle, her governed top 10 %
  past its top loop), the two loops either side crossfaded, each two-headed. Cranking plays the crank loops either side
  of the model's own cranking speed (165 rpm healthy, about 130 on a weak battery, 80 flat), so a flat battery labours as
  the model makes it; the running loops stay silent until she fires. Her catch is picked by her coolant (cold under
  30 C, hot over 65 C), and each start rolls its own small pitch, starter-note and level difference, each kind leaning
  its own way.
- **On the PC**: Tools/ue_build_fix.py imports Data/Sounds/Engines to /Game/Fix/Sounds. Until it has run, every truck
  plays the old loops. The sound check runs a Ranger's recorded engine and requires every file.

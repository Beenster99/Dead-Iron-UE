# The world's sound, and the sound check

Owner: the "Get game sound working" thread. Folders: `Source/DeadIron/Sim/Ambience/`, `Source/DeadIron/Ambience/`,
`SimTest/Ambience/`, `Tools/sound_test.ps1`.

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

`DeadIron.exe /Game/Maps/Yard -DISoundCheck[=<seconds>]` (default 12 s): listens to the main submix (what
actually goes to the speakers), loads every recorded sound the code plays by path (`ADISoundCheck::Required`:
the engine's loops, starter, gears, knocks, the workshop's tools), plays the idle loop, a clink and a bird,
then logs `DI TEST PASS sound:<map>: output rms ...` or `DI TEST FAILED sound:<map>: <why>` and quits. It
fails on no audio device, a sound missing from the package, the world voice never running, or silence at
the output.

`Tools/sound_test.ps1 -Exe <packaged exe>` runs it on the Yard and the Estate and ends `SOUND TEST: PASS` or
`SOUND TEST: FAILED: <maps>`. `Tools/release/package.ps1` runs it after the placeholder check on every
package, and a failure fails the release. SimTest's `nature_sound_test` checks the voices in the cloud on
every pull request (never silent when they should be heard, follow the weather, cheap enough).

## Not done yet

- Dead Iron's other sounds: chassis creaks and bangs over bumps (`chassisSound.ts`; the recordings are in
  `Data/Sounds/DeadIron/Chassis`), brake squeal, tyre and ground noise (`groundProcessor.js`).
- Footsteps (Dead Iron has none).
- The engine's MetaSound (`/Game/Fix/Sounds/MS_Engine`) is still not built; the crossfaded loops play instead.

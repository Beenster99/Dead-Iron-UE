# Sound credits

The truck's engine, starter and gear lever sounds are cut from recordings in the **USC Optical
Sound Effects Library** (the Gold, Red and Sunset Editorial libraries of film sound effects),
published on the Internet Archive by the USC School of Cinematic Arts' Hugh M. Hefner Moving
Image Archive, and dedicated to the public domain under
[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). No credit is required; this
file is here so anyone can find the originals.

Collection: https://archive.org/details/usc-sound-effect-archive

| File here | Cut from | Item on archive.org |
|---|---|---|
| `idle.mp3` | G40-14 "Diesel Engine" | `GOLD_TAPE_40_Motors` |
| `low.mp3` | G15-20 "Caterpillar Working" | `GOLD_TAPE_15_Tanks_Bulldozers` |
| `mid.mp3` | G15-02 "Steady Army Truck" | `GOLD_TAPE_15_Tanks_Bulldozers` |
| `high.mp3` | G14-08 "Diesel Truck" | `GOLD_TAPE_14_Trucks` |
| `load.mp3` | R03-32 "Old Truck Engine Working Hard" | `Red_Library_Trucks` |
| `starter.mp3`, `starterOff.mp3` | "Large car engine tries to start; never does" | `SSE_Library_VEHICLES` |
| `gear1.mp3` to `gear4.mp3` | "Car gear shift lever" | `SSE_Library_VEHICLES` |

How they were cut (steady stretches, levelled, looped without a seam):
`tools/audio/make_loops.py` in the game's repository. How the game plays them from the engine
model: `src/audio/engineVoice.ts`.

## The creaks and hard hits (`chassis/`)

The springs' squeaks, the frame's groans and the bang, rattle and load of a hard hit on the bump stops are short
pieces cut from these recordings (all CC0) by `tools/audio/make_creaks.py`, chosen by ear on the listening bench
(27 Nov 2026). Each `chassis/<set>.mp3` is its pieces one after another; `chassis/creaks.json` says where each is.
How the game plays them from the springs' friction model: `src/audio/groundProcessor.js` (`creaks`, `hits`).

| Set | Cut from | Where |
|---|---|---|
| `leaf-metal` (spring squeak) | R16-30 "Large Metal Squeak"; G27-02 "Metal Squeak" | USC: `Red_Library_Metal`; `GOLD_TAPE_27_Creaks` |
| `frame-girders` (frame groan) | "Steel girders wrench and tear; creaking metal" | USC: `SSE_Library_METAL` |
| `bang-shed` (bang) | "SFX Metal Shed Door - Hits, Clangs, Rattle" by EpicWizard; "Impact: Metal 1" by Sheyvan | Freesound [264889](https://freesound.org/people/EpicWizard/sounds/264889/), [475221](https://freesound.org/people/Sheyvan/sounds/475221/), CC0 |
| `rattle-truck` (rattle) | "Truck Rattle FF657" by martinimeniscus | Freesound [199455](https://freesound.org/s/199455/), CC0 |
| `load-scrap` (load) | "Scrap metal dropping / crashing" by SamsterBirdies | Freesound [587443](https://freesound.org/people/SamsterBirdies/sounds/587443/), CC0 |

## The hand tools (`tools/`)

The grinder, welder, wire brush, spray can, panel-beating hammer, spanner, ratchet, bolts and foot pump are cut from
these recordings (all CC0) by `tools/audio/make_tools.py`, chosen by ear on the tool bench (28 Nov 2026): steady
stretches made into seamless loops, or single blows and strokes. Each `tools/<set>.mp3` is its pieces one after
another; `tools/tools.json` says where each is. How the game plays them: `src/audio/toolSamples.ts`,
`src/audio/toolAudio.ts`, `src/audio/truckAudio.ts`.

| Set | Cut from | Where |
|---|---|---|
| `grind-D` (the disc biting) | "Angle grinder" by Mehdiikazemi | Freesound [412255](https://freesound.org/s/412255/), CC0 |
| `spin-A` (the disc running free) | "9in Angle Grinder" by jameswrowles | Freesound [516593](https://freesound.org/s/516593/), CC0 |
| `weld-A` (the MIG arc) | "Welding_3_continious" by ivolipa | Freesound [385995](https://freesound.org/s/385995/), CC0 |
| `brush-B` (wire brush) | "Cleaning Charcoal Grill with Brass Brush" by loganzsound | Freesound [872972](https://freesound.org/s/872972/), CC0 |
| `spray-B` (spray can) | "spray can" by richwise | Freesound [476839](https://freesound.org/s/476839/), CC0 |
| `hit-D` (hammer on a dent) | "Repair_metal" by zbig77 | Freesound [244985](https://freesound.org/s/244985/), CC0 |
| `hit-A` (hammer on a straight panel) | "Metal barrel being hit with wooden hammer" | USC: `SSE_Library_METAL` |
| `clink-A` (spanner on the nut) | "Spanners clanging together" by DariusOW | Freesound [766417](https://freesound.org/s/766417/), CC0 |
| `ratchet-A` (ratchet) | "Ratchet Wrench Fast Multiple" by Rudmer_Rotteveel | Freesound [591529](https://freesound.org/s/591529/), CC0 |
| `squeal-A` (rusty thread) | "Squeaky metal screwed 01" by xkeril | Freesound [742600](https://freesound.org/s/742600/), CC0 |
| `drop-C` (nut dropping) | "Bolt drop.wav" by Kiyoshiakira | Freesound [510180](https://freesound.org/s/510180/), CC0 |
| `pump-C` (foot pump) | "Foot Pump .wav" by sophiehall3535 | Freesound [248019](https://freesound.org/s/248019/), CC0 |

The winch, mud and other sounds are computed by the game.

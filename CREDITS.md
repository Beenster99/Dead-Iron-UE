# Credits

Dead Iron UE is a non-commercial fan port. Every third-party source used in the repository or the
game is listed here with its licence. Add a line in the same pull request that brings something in.

## Original game

- **Dead Iron** by tartanski-cpu (https://github.com/tartanski-cpu/Dead-Iron, private). Its design,
  simulation, tuning, vehicle models and sounds are ported here with the author's permission.
  All rights remain with the author. Pinned reference copy: commit 64766a9 (change set 303).

## Our own projects reused

- **torque-shed-ue** (Beenster99/torque-shed-ue): project skeleton, co-op session, UPnP and EOS code,
  SimTest pattern, level-builder pattern, environment generators.
- **FredDibnah** (Beenster99/HouseBuilder): environment models and their generator recipes.

## Engine and services

- Unreal Engine 5.8, Epic Games, under the Unreal Engine EULA.
- Epic Online Services (friend codes), under the EOS terms.

## Data, sounds and models

(Each thread adds its sources here: LiDAR and map data with their licences, sound recordings with
their authors and licences, any Fab or Megascans assets used, which stay out of the repository.)

### Vehicle models (`Data/Vehicles/`)

- Dead Iron's vehicles (Ranger, Surveyor, Lomond Carrier, Wetherby Drover, Lochaber Scout, Kintail
  Wayfarer, Strathmore Colossus, Cromarty Sixty, Torridon Thane), drawn in code in Dead Iron's
  `src/view/truck/` by tartanski-cpu and exported as part meshes by `Tools/vehicles/`. Used with the
  author's permission; all rights remain with the author.

### Sounds (`Data/Sounds/DeadIron/`)

Cut by Dead Iron from these recordings, all dedicated to the public domain under
[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) (no credit required; listed so the
originals can be found). Per-file detail: `Data/Sounds/DeadIron/CREDITS.md`.

- **USC Optical Sound Effects Library** (Gold, Red and Sunset Editorial libraries), USC School of
  Cinematic Arts' Hugh M. Hefner Moving Image Archive, on the Internet Archive
  (https://archive.org/details/usc-sound-effect-archive): the engine loops, starter, gear lever,
  spring and metal squeaks, girder groans, hammer on a barrel.
- **Freesound** (CC0 only): "SFX Metal Shed Door - Hits, Clangs, Rattle" by EpicWizard (264889);
  "Impact: Metal 1" by Sheyvan (475221); "Truck Rattle FF657" by martinimeniscus (199455); "Scrap
  metal dropping / crashing" by SamsterBirdies (587443); "Angle grinder" by Mehdiikazemi (412255);
  "9in Angle Grinder" by jameswrowles (516593); "Welding_3_continious" by ivolipa (385995);
  "Cleaning Charcoal Grill with Brass Brush" by loganzsound (872972); "spray can" by richwise
  (476839); "Repair_metal" by zbig77 (244985); "Spanners clanging together" by DariusOW (766417);
  "Ratchet Wrench Fast Multiple" by Rudmer_Rotteveel (591529); "Squeaky metal screwed 01" by
  xkeril (742600); "Bolt drop.wav" by Kiyoshiakira (510180); "Foot Pump .wav" by sophiehall3535
  (248019).

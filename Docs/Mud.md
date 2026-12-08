# Flung mud and the mud on the trucks

Owner: the mud thread ("Improve mud fling and splatter"). Folders: `Source/DeadIron/Sim/Mud/` (plain C++),
`Source/DeadIron/Mud/` (Unreal), `SimTest/Mud/`, `Tools/mud/`, `Tools/ue_build_mud.py`, `Data/Mud/`.
It took over thrown mud from the ground (`Sim/Ground/MudThrow`, `Ground/MudSpray`, both gone) and has small,
marked parts in other areas' files, agreed with their owners: `FDIDrawnWheel`'s hub, spin, radius and width
and `ADITruck::IsWheelMesh` (truck sim), and the coat's nodes in `Tools/wet/wet_nodes.py` and `wet.hlsl`'s
APPLY (wetness).

Player's side: help topic `mud`.

## What the player sees

All of it is drawn and kept by one Niagara GPU system, `/Game/Mud/NS_DIMudFling` (2026-12, the person: "Switch to
Niagara now"). There is no CPU coat and no instanced stand-in any more.

- **Mud packs into the tread** rolling through soft ground (more the softer, more again spinning) and stays
  there while the tyre turns slowly. The grooves fill first: the tread's coat rises as a flat, matte fill level
  between the lugs until the tyre looks slick. When the turn pulls harder than the mud holds (about two to three
  g at the tread, less for wet slurry) it is slung off. Firm ground rubs the packing out (`WearOff`, 0.08 a metre
  rolled), and fast spinning clears it in about 4 s. The sim has no tread-clog grip term, so packing changes
  nothing in the tyre's grip.
- **A spinning tyre throws a stream**: clods (6 to 11 cm), globs (2.5 to 6 cm) and fine spray (6 to 16 mm), torn
  straight up from the bog as well, each leaving with the tread's own velocity, hub's plus w x r, back and up.
- **It sticks where it strikes, and stays**: the tight arch over the tyre's top, her floor over her wheels, her
  low side behind each wheel (sill, tank, steps), her ends low, and her thicker parts through the scene's distance
  fields. A clod or glob leaves a ragged blot with flecks round it when it lands hard; spray leaves specks.
- **Her tyres and wheels**: each wheel has a coat of its own (the wheel tile: outer wall, tread, inner wall).
  Thrown mud splats on it; rolling through soft ground the walls cake from their outer edge in, a band as deep
  as the tyre sinks; the rim's dish fills slowly in clumps, never more than about half. A parked tyre picks up
  nothing: a fresh truck starts clean.
- **Nothing in her cab, a little in her engine bay** (`mud_look.hlsl`'s `Exposure`, from her own shape).
- **Wet and dry**: dark and slick while wet, drying to a pale, dull crust.
- **Washing**: wherever the wetness system washes her (`Docs/Wet.md`: a ford, rain), her coat there goes too.
- **The pressure washer** (`Docs/Washer.md`): its jet is NS_DIMudFling's own water drops (1800 a second at 28 m/s,
  pale glossy streaks). Each drop scrubs the coat where it strikes (her body's or her wheels'), soaks it and
  washes her band mud there; what it meets throws a fine spray back. The mud it takes off is thrown off her
  (`ShedAt`). At 80% clean (the host's reckoning) her whole coat comes off, wheels too.

**Co-op**: every machine flings the same mud from the same replicated wheels, and her replicated dirt bands
limit how thick her coat may get at each height and wash it where they drop, so players see about the same mud.

## How it works

### The fling (`Sim/Mud/MudFling.h`)

`FMudFling` keeps each wheel's tread load (0..1), picked up rolling and spinning in soft ground, let go when the
turn pulls harder than the mud holds, rubbed off on firm ground, washed in deep water. Each frame it says how many
clods, globs and flecks each wheel lets go; the GPU throws them.

### The GPU system (`Tools/mud/niagara_mud.hlsl`, `Mud/DIFlungMud`, `Mud/DIMudSubsystem`)

`UDIMudSubsystem` (every machine that draws; nothing replicated) fills float4 arrays each frame: each wheel (hub,
spin, radius, width, its coat's turning line and slot), each truck (her design frame and coat box), each tile (her
bands' keep and limit, drying, wash, and for a wheel tile how deep each tyre sinks and its tread load), the
washer's drops, and test daubs. `ADIFlungMud` hands them to NS_DIMudFling:

- **Fling** (mesh particles, at most 12 000): spawned exactly as many as the CPU says; flown under gravity and drag;
  struck against her arch, floor and low sides (analytic), any wheel (analytic), her coat box (the washer's water),
  and the scene's distance fields near a truck. A strike writes its splat into `Hits`.
- **Coat** (a simulation stage over the 2048-square `CoatGrid`, every texel every frame): takes the frame's
  splats (lumpiness 0 marks the washer's water: a scrub, not mud), packs and clears the treads, smears soft
  ground onto rolling tyres and their rims, keeps what her bands allow, dries, rounds to bytes at random (so slow
  changes are not lost to 8-bit rounding) and writes `/Game/Mud/RT_MudCoat`.

Niagara trims particle attributes its compiler doesn't see read, and custom HLSL reads are invisible to it:
`DIFxNiagaraBuilder` lists every custom attribute in `AttributesToPreserve` (without it every bit died in 1 to 3
frames).

**The atlas** `RT_MudCoat` (2048 square RGBA8: R thick, G wet, B lumpy, A band mud washed): tiles 1 to 8 her
body (box projection, `MudCoatLayout`), tiles 9 to 16 her wheels (64 rows a wheel, 8 wheels a tile).

**The materials**: `Tools/mud/coat.hlsl` turns the part's custom primitive data, place and normal into the atlas
uv (`Tools/mud/mud_nodes.py`, through `Tools/wet/wet_nodes.py`); a wheel reads its own rows. `mud_look.hlsl` draws
only the coat: ragged by grain, crisp edged, the tread's grooves filled to a level. (Until 2026-12 it also drew
mud from her dirt bands, flicks and wheel mud: that painted mud on a truck that had never been near any, and went.)

Custom primitive data on her parts: 10-13 `WetPlane`, 25-32 her coat box axes, 33 her tile, 34 her box's height;
on a wheel 25-28 its axle and along, 29-32 its turning line and radius, 33 its coat row, 34 its half width
(`PlaceParts`, `PlaceWheels`). `Tools/ci/cpd_lint.py` checks every index.

**The flying mud's look**: `SM_MudGlob0..2` (320 triangles, smooth), `SM_MudFleck` (80) and `SM_WashDrop` (the
washer's water), made by `Tools/mud/make_mud_meshes.py`. `M_MudFlung` (`Tools/mud/flung.hlsl`): peat to clay,
roughness 0.45 to 0.72, specular 0.25 (glossier read pale, like pebbles in the sun). `M_WashDrop`: pale and glossy.
Lit, never emissive.

## Budget (60 fps)

63 fps on the PC driving a bog with 14 000 bits in the air (quiet GPU, 2026-12-08). The coat stage runs every
texel every frame (4 M cells, a few cheap reads each); the distance-field march runs only for bits inside a truck's
box, up to 6 looks.

## Tests

- `SimTest/Mud` (`mud_test`): the fling's rules, the coat layout and `coat.hlsl` read as C++.
- **The bog drive** (`Tools/mud_drive_test.ps1 -Hidden [-DriveFor 120]`, `-DIMudDriveTest`): a fresh truck in the
  bog must start clean (0% on tread, walls, rim, arches, sill, ends), then throw mud that lands and stays; it logs
  per-area cover at 0, 30, 60 and 120 s, each wheel's bits a second and exit speed (the near-side rear filmed), the
  fps, and a slow-motion sequence `mud_drive_seq_00..11.png`.
- **The washer** (`Tools/washer/wash_test.ps1 -Hidden`): the drops clear the coat where aimed and not 0.3 m below,
  the sweep takes her coat off, mud is thrown off, at 80% she comes clean.
- `-DIPropCheck` in the packaged game: four bog tyres spun before the eye; fails under 60 fps with the mud costing
  over 1.5 ms.

Build order on the PC: compile; `Tools/ue_build_mud.py` (ends `[DeadIron] mud assets PASS`) before
`ue_build_workshop.py` and `ue_build_vehicle_materials.py`.

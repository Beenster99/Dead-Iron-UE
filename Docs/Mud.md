# Flung mud and the mud on the trucks

Owner: the mud thread ("Improve mud fling and splatter"). Folders: `Source/DeadIron/Sim/Mud/` (plain C++),
`Source/DeadIron/Mud/` (Unreal), `SimTest/Mud/`, `Tools/mud/`, `Tools/ue_build_mud.py`, `Data/Mud/`.
It took over thrown mud from the ground (`Sim/Ground/MudThrow`, `Ground/MudSpray`, both gone) and has small,
marked parts in other areas' files, agreed with their owners: `FDIDrawnWheel`'s hub, spin, radius and width
and `ADITruck::IsWheelMesh` (truck sim), and the coat's nodes in `Tools/wet/wet_nodes.py` and `wet.hlsl`'s
APPLY (wetness).

Player's side: help topic `mud`.

## What the player sees

- **Mud packs into the tread** rolling through soft ground (more the softer, more again spinning), and
  stays there while the tyre turns slowly. When the turn pulls harder than the mud holds (about two to
  three g at the tread, less for wet slurry), it is slung off: crawl through a bog and the tyres come out
  caked, then fling it all off in a shower as she speeds up on the track.
- **A spinning tyre throws a stream**: it tears mud straight up from the ground under it as well.
- **Two kinds**: lumpy **globs** (1.5 to 7 cm, heavy, barely slowed by the air; most of a bog's mud) and
  fine **spray** (3 to 12 mm, many, slowed quickly; more of it in loose, wet mud and in water). A firm
  track throws nothing; deep water (15 cm over the foot) washes the tread and throws only spray.
- **Along the tread**: each bit leaves with the tread's own velocity where it lets go, her hub's plus
  the turn's w x r. Behind a forward-rolling tyre that is up and back, over its top forward; mud lets go
  soonest just after it leaves the ground (earlier the harder the turn pulls), globs hold on longer than
  slurry. The tyre's shoulders fan it outward a little.
- **It sticks where it strikes.** A glob leaves a lumpy blot, wider the harder it hit, smeared along the
  panel the way it was going, with flecks thrown round it when it lands hard; spray leaves freckles. On
  the edge of her side (a sill's leading edge, a mudguard's lip) it wraps round onto the side. Mud landing
  hard on mud splashes a few flecks back up, spattering her low down. After a minute spinning in a bog the
  arches and mudguards are packed, the sills and the panels round the arches splattered, her top clean.
- **Wet and dry**: dark and slick while wet, drying (half as wet in a quarter of an hour) to a pale, dull
  crust; thin spray is a pale film, thick mud a dark caked lump.
- **Washing**: wherever the wetness system washes her (`Docs/Wet.md`: a ford below its water, rain from
  the top), the coat there goes too.
- **The pressure washer** (`Docs/Washer.md`): its jet scrubs the coat off where it hits (`ScrubAt`, `FMudCoat::Scrub`)
  and the mud it takes off is thrown off her (`ShedAt`, `FMudFling::Shed`: it falls and sticks to nothing). While
  the jet is on her the coat isn't washed band by band as well; at 80% clean her whole coat comes off.

Other trucks' wheels throw mud at her too: every truck's coat takes every truck's mud.

## How it works

### The fling (`Sim/Mud/MudFling.h`)

`FMudFling` keeps each wheel's tread load (0..1) and two pools: 700 globs and 3000 flecks of spray. Each
frame, per wheel (`FMudWheelIn`: hub, its up and forward, hub velocity, radius, width, spin, contact,
softness and water at the foot):

| What | Rule (`FMudFlingConfig`) |
|---|---|
| Softness counted | smoothstep from 0.12 (none) to 0.75 (all) |
| Picking up | (0.35 x tread speed + 0.6 x slip) x softness a second, toward 1 |
| Letting go | 2.5 x (w²r/g over the hold - 1) of the load a second, at most 6; hold 2.6 g sticky, 1.2 g wet |
| Torn from the ground | 0.1 a second per m/s of slip over 0.3, x softness (spinning) |
| Into bits | 90 globs and 700 flecks a load, shared by the glob share 0.25 + 0.55 x softness (less 0.35 in water) |
| Where | an angle round the tread from the ground: 0.15 rad plus an exponential, mean 1.3 rad for globs and 0.9 for spray, shorter the harder the pull; torn mud 0.1 to 0.6 rad |
| Flight | gravity, quadratic drag 0.0022 x speed² / size; at most 3 s |
| Splash | landing over 3 m/s on mud: two flecks a glob, one in three a fleck, low and wide |

### Her shape and her coat (`Sim/Mud/MudBody.h`)

`FMudShape`: her part meshes' boxes (in her design frame) filled into 8 cm cells, her wheels' room (tyre
plus bounce plus 3 cm) carved out. A bit's path is marched through it each frame; the first solid cell it
enters is the strike, and which way the cell's face looks.

`FMudCoat`: box projection of her bounds, with depth layers so a deep surface doesn't paint her skin:

| Face | Layers (by depth along the face's axis) | Axes (a, b) | Region of the 512 tile |
|---|---|---|---|
| her -x, +x sides | her skin (outer eighth of her width), deeper | along, up | 256 x 104 each |
| her -z, +z ends | thirds of her length | across, up | 170 x 104 each |
| top, underside | below / above 0.55 of her height | across, along | 128 x 96 each |

A cell holds thickness (1 = about 3 cm), wetness, and lumpiness (globs rather than spray). A glob adds 0.55
at its middle (more for bigger), as a blot of 0.9 to 3.5 x its size plus three lumps, smeared up to 3
blots along the face, and flecks round it when it struck faster than 3 m/s. A fleck adds 0.1 over 1.6 x
its size. `Wash(from, to, keep)` keeps a share of the coat between two heights; `Dry` halves the wet in
900 s. Changed cells are sent as one rectangle (BGRA8: B lumpy, G wet, R thick).

### In the game (`Mud/DIMudSubsystem`, `Mud/DIFlungMud`)

`UDIMudSubsystem` (every machine that draws; nothing replicated) ticks after the trucks are drawn: each
truck's wheels (`ADITruck::Wheels()`: hub, spin, radius, width, contact, softness, water) feed the fling;
each truck is an `FMudBody` (her shape built from her visible part meshes, again within a second of a part
coming off or going on; her coat kept unless her bounds change). The flying mud is stepped against every
truck and the ground (the survey and the ruts). The coat washes where `UDIWetSubsystem::BodyOf`'s dirt
bands drop (by the share they drop), and dries.

**The atlas** `/Game/Mud/RT_MudCoat` (2048 square RGBA8, 16 tiles of 512, one per truck; a 17th truck is
flung mud but no coat) is written straight from the coat's changed rectangle (`RHICmdList.UpdateTexture2D`).

**Each part mesh** (not the wheels) gets custom primitive data:

| Index | Name | What |
|---|---|---|
| 10-13 | `WetPlane` | her up in the part's frame and her ground line's offset (the wet marks' own, set here too) |
| 25-28 | `MudCoatX` | her x as a covector of the part's frame, 0..1 across her coat box |
| 29-32 | `MudCoatZ` | her z likewise |
| 33 | `MudCoatTile` | her tile, 1..16 (0 none) |
| 34 | `MudCoatH` | her coat box's height, cm |

**The materials**: `Tools/mud/coat.hlsl` turns those, the pixel's local place and normal into the atlas
uv (face by the normal's largest axis in her frame, layer by depth); `Tools/mud/mud_nodes.py` makes its
nodes and the `MudCoat` texture sample, called from `Tools/wet/wet_nodes.py`, so every truck material that
has the wet marks has the coat; `wet.hlsl`'s APPLY draws it over the band mud: ragged clumpy edges by
noise (more for globs), pale thin film to dark caked lumps, slick and darker while wet. One surface, no
decals: nothing to z-fight.

**The flying mud** (`ADIFlungMud`): four instanced meshes. Globs come in three shapes (`SM_MudGlob0..2`,
320 triangles each, an icosphere pushed into broad bulges and small knobs by smooth noise, sagged, with
smooth normals so they read round and glossy, never faceted); each glob is drawn out a little along its
way and rolls. Droplets of spray (`SM_MudFleck`, 80 triangles, round) are drawn as short streaks (how far
one goes in a 120th of a second, at most 6 times its width). `Tools/mud/make_mud_meshes.py` writes them
to `Data/Mud/*.obj` with their normals, and `Tools/ue_build_mud.py` imports them keeping those normals.
Material `M_MudFlung` (`Tools/mud/flung.hlsl`): two sided, peat to clay brown by noise and each
instance's own random, grit specks, glossy and wet (roughness 0.12 to 0.38). No shadows. Four draw calls.

**The packaged game's check**: with `-DIPropCheck` (the shed's props check, run by `package.ps1` through
`Tools/shed/props_test.ps1`), `UDIMudSubsystem` times frames without mud, then spins four bog tyres 5 m in
front of the eye until the pools are full, times frames again, takes `mud_fling.png` and logs
`DI TEST PASS|FAILED mud: ...`. It fails on stand-in meshes or material, a glob under 240 triangles or a
droplet under 64 (made with 320 and 80; Nanite is off on them, as its fallback thinned the globs), no coat atlas, fewer than 2000 bits flying, or under 60 fps with the mud costing over
1.5 ms (so a slow map alone doesn't fail it). `props_test.ps1` prints the `mud:` line and fails the release on it.

## Budget (60 fps)

| Item | Cost |
|---|---|
| Fling and strikes, 4 wheels in a bog, ~900 bits flying | about 0.1 ms CPU (SimTest) |
| Full pools (3700 bits), several trucks | under 2 ms CPU (SimTest checks a busy bog) |
| Instance updates | 3700 transforms a frame at most, only while mud flies |
| Triangles drawn | at most about 224k for globs and 240k for spray (full pools), four draw calls |
| Coat uploads | the changed rectangle only, a few KB a frame while mud strikes |
| Coat in the materials | one texture read and a little noise per truck pixel |

## Tests

`SimTest/Mud` (`mud_test`): mud leaves along the tread (up and back behind, forward over the top, about
the tread's speed, tangential), and the other way in reverse; none on firm ground, more and globbier in a
bog; a crawling tyre cakes and holds, then slings it off at speed; deep water washes the tread; the shape's
strikes and faces, her wheels' room clear, mud slung up meets the arch above; a glob's blot, spray's
speck, the other side and an inner face untouched; the dirty rectangle and the bytes; washing by height,
drying, a full wash; `coat.hlsl` (compiled as C++) reading every face and layer where the coat laid it,
for a turned and moved part; a minute in a bog (arches and mudguards packed, the sides low down muddied,
hardly any up top, litres of it, under 2 ms a frame); the pools' limits; the meshes in `Data/Mud` (320
triangles a glob, 80 a droplet, closed, wound outward, smooth unit normals, globs lumpy and sagged, three shapes).

On the PC (the stage-end run): compile `Mud/` and `Sim/Mud/` and the touched `Vehicle/DITruck.*`; run
`Tools/ue_build_mud.py` (ends `[DeadIron] mud assets PASS`) **before** `ue_build_workshop.py` and
`ue_build_vehicle_materials.py`, with no shader errors in `M_DIVehicle_*` or `M_DIVehiclePaint`; the
estate log's `DI MUD:` lines after driving in soft ground (bits flung, some struck a truck, litres on her);
the packaged run's `mud:` line from `props_test.ps1` and `Saved/Screenshots/.../mud_fling.png`.

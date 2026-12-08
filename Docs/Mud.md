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
  crust; thin spray is a pale film, thick mud a dark caked lump. It dries in patches: thin edges, film and
  flicks first, thick middles last.
- **Definition** (0.7.2, "The look" below): the mud's edge is crisp (paint to mud within half a cm close
  up), it stands proud of the paint (its lumps and thickness in the normal), and round each wheel arch are
  **flicks**: drops thrown off the tyre, a round splat with a thin streak running out the way it flew (away
  from the hub), thickest just past the tyre and thinning out to about three radii, with fine specks of
  spray among them. Tyres and wheels carry mud all round.
- **Washing**: wherever the wetness system washes her (`Docs/Wet.md`: a ford below its water, rain from
  the top), the coat there goes too.
- **The pressure washer** (`Docs/Washer.md`): its jet scrubs the coat off where it hits (`ScrubAt`, `FMudCoat::Scrub`)
  and the mud it takes off is thrown off her (`ShedAt`, `FMudFling::Shed`: it falls and sticks to nothing). While
  the jet is on her the coat isn't washed band by band as well; at 80% clean her whole coat comes off.

Other trucks' wheels throw mud at her too: every truck's coat takes every truck's mud.

**It builds up slowly** (0.11; the person: "it should build and build with time so that you can almost tell how
long the vehicle has been in the mud"). Her dirt bands rise over minutes, not seconds (`Docs/Wet.md`: all four
wheels spinning in a bog, caked in about six minutes; a soft field at 30 km/h, half in ten and caked in twenty),
and a rut's puddle, being muddy water, no longer washes it off as it goes on (0.10's did, so it kept
disappearing; only a burn, a loch or the sea washes). The look shows every step: first a few streaks and fine
specks round the arches, then more spray and small globs, the arches and sills caking last. The flung coat builds
glob on glob too (a glob adds 0.22, not 0.55, and lands as a splat under twice its size, not 3.5 times), and
mostly as spray (the glob share 0.08 + 0.3 x softness, was 0.25 + 0.55; globs 1 to 4.5 cm, were 1.5 to 7).

**Where it can reach** (0.11; the person: "there should not be mud splatters inside the vehicle and only some in
the engine bay"). Thrown mud reaches her outside. `mud_look.hlsl`'s `Exposure` works it from her own shape for each
pixel: a face looking in toward her middle is inside her (her cab's walls, her bed's sides) and gets none; one
looking out gets it only near her outside (within 20 to 40 cm of her wheels' outsides across her, 60 to 110 cm of
her ends); a face looking up only on her very edge and low down (a sill, a step: never her cab floor). Round her
wheels, low down, mud packs in whichever way a face looks (a mudguard's front, a wing's back, the arch's roof).
Her cab's controls, dials and fittings (`fixtures`, her levers: tag `DIMudCab`) get none, and what is reached with
her bonnet open (vehicle.json `open`: tag `DIMudBay`) a third. The flung coat is read through it too.

**Her ends** (her front and back; 0.11, "the back splashes finer"): a fine spray of small specks, denser low down
and thinning upward, over a faint film that builds with it; no globs, and body mud only low (under 35 cm). Until
0.11 a little of her band mud was drawn on every face, which came out on her back as big camouflage blotches.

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
| Into bits | 90 globs and 700 flecks a load, shared by the glob share 0.08 + 0.3 x softness (less 0.2 in water; 0.25 + 0.55 until 0.11) |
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
has the wet marks has the coat; `wet.hlsl`'s APPLY draws it with the body mud: ragged clumpy edges by
noise (more for globs), pale thin film to dark caked lumps, slick and darker while wet. One surface, no
decals: nothing to z-fight.

### The look (`Tools/mud/mud_look.hlsl`, `mud_tint.hlsl`)

0.7.1's mud was a soft brown blur (a low-frequency blotch faded in over centimetres). The look is now one
custom node, `MUD`, made by `mud_nodes.Look` for every truck material (through `Tools/wet/wet_nodes.py`):

- **Body mud** (0.9; until 0.8 a "band" up to a level line, which the person called a silly sludge band).
  How much she carries at a height still comes from her replicated dirt bands, and how muddy she is from
  the lowest two; **where** it sits is shaped by her wheels, as in the person's photos of real trucks off a
  muddy track: packed in and round each arch (most behind the wheel and low, least over its top, never an
  even ring, out to 1.4 radii), thrown back low behind each wheel (over three radii), patchy along the
  bottom of her sills (to 22 cm), and hardly anywhere else. Large patches (two octaves of domain-warped
  noise, squared) make even the sills muddier in places than others; its edge is domain-warped noise run
  through with streaks down the panel (runs and smears where wet mud slid), cut crisply (a few mm, widening
  only with the pixel's footprint). On a face whose wheels aren't known (her ends, a 17th truck) it is
  low down only, as patches. The pressure washer's washed share (the coat's A, `Docs/Washer.md`) takes it
  and the flicks off where the jet hit.
- **The coat** (the atlas): its thickness ragged by grain (more for globs), edged as crisply.
- **Flicks** (as in the person's reference photos of real trucks): two kinds, both drawn from how muddy her
  lowest two bands are, mostly **behind** each wheel (the tread throws its mud up and back driving forward;
  ahead of a wheel the chance is a fraction of behind it, and none goes down into the ground).
  - **Streaks**: long thin lines (10 to 60 cm, 1 to 4 mm wide, swelling and pinching, pointed at the
    start, some ending in a drop) fanned out from the arch's lip and curling back as they go (thrown off a
    turning tread). Worked in angle round the nearest hub: three layers of thin wedges (420 to 760 round),
    each may hold one streak; a pixel looks at the five wedges round the angle its streaks started from.
  - **Globs**: on a 6 cm grid over her panel (a part's own place, so a glob stays put and is the same on
    every machine), a lump of its own shape (its outline pushed in and out by two octaves of noise, never
    a circle), 0.25 to 1.6 cm, with a ragged flick running on from it the way it flew, sometimes split in
    two. The 3 x 3 cells round the pixel are looked at; every glob's reach is under 1.15 cells.
  - Fine specks on a 1.4 cm grid besides. Past 1.6 cm a pixel all of it becomes a faint even tint (no
    shimmer, and no cost).
- **Wet**: the coat's own or the water's, held longest in thick mud, drying in patches (a smoothstep, so
  wet and dry have edges of their own). **Tone**: peat to clay over half a metre, with grain.
- **Relief** (mode 1, `Wet.bend`): the surface's bent normal flattened under mud, then bent by the slope of
  the mud's height (cm: band patches build from their edge and are lumpy, the coat stands as thick as it
  lies, a drop's head stands proud) across two tangents. Skipped past 2.5 cm a pixel.
- `mud_tint.hlsl` turns (cover, wet, thick, tone) into colour and roughness; `wet.hlsl`'s APPLY lays it
  over the look.

Custom primitive data for it, set by `UDIMudSubsystem::PlaceParts` on every part (not the wheels):

| Index | Name | What |
|---|---|---|
| 35 | `WetWheel` | (the wet marks', `UDIWetSubsystem`) 1 on a wheel: mud all round it (its lowest band), no flicks |
| 0-3 | `MudArch` | her wheels along her coat box: front, middle (-1 none), rear (0..1), radius cm |
| 4-7 | `MudBox` | her coat box's length and width (cm), her hubs' height above her ground line (cm); and where on her the part is: 1000 x (0 outside, 1 her cab, 2 her engine bay) + her wheels' outside, cm across from her coat box's middle |

(0-7 are the tyre squash's on a wheel; on her other parts they are free, and the squash moves nothing while
its 8-9 read 0. Unreal draws custom primitive data 0-35 only: 0.8.0 had these at 36-43, which read
nothing, so there were no streaks round the arches; `Tools/ci/cpd_lint.py` now checks every index.)
Unset (a 17th truck, a loose part) the flicks just rise up her panels from her ground line. **Co-op**: all
of it is worked from the replicated bands and wet, her own shape and the coat (each machine flings the
same mud from the same replicated wheels), with nothing random per frame or per machine.

**The visual check** (`SimTest/Mud/mud_look_test.cpp`, in the SimTest workflow on every PR): the three
bodies compiled as C++ and rendered over a Scout-sized side panel (a quarter cm a pixel) and round a
wheel, then measured: a clean or washed truck untouched; plenty of mud low down with its edge under 2 px
(half a cm); over a hundred separate spots between 20 and 130 cm, gathered round the arches at least four
times as thick as mid-door, **no band** (between the wheels no height from 12 to 90 cm is covered along
more than 60% of the door; the low part more covered than the high, by half again; the arches' lips behind
the wheels covered over half, and twice the worst mid-door row), at least three times as many behind the wheels as ahead of them, at least eight drawn out into streaks, lined up with the way out from the
hub (0.8 or better); the normal bent over mud (over 3 degrees on average) and not over paint; fresh mud
wet nearly all over, drying mud wet in patches and dry in others, dry mud none wet, and wet mud darker;
far off (3 cm a pixel) no single-pixel speckle; a wheel out of a puddle wet all round (over 97%), drying
in patches, dry when dry, wet all round in rain, and any other part left to the level wet line. Building up (0.11):
five steps of her dirt, each muddier than the last, the first under 1% of her side and fine spray; her back a
fine spray (no piece over 0.6 cm², thinning upward); none on her cab's wall, floor, dash, a seat or her fittings,
a little in her engine bay, a mudguard's face by a wheel and a sill's top muddy. It writes
`build/mud_look/side_fresh.png`, `side_drying.png`, `side_dry.png`, `side_far.png`, `build_1..5.png` and
`back_fresh.png` (the workflow keeps them as the `mud-look` artifact).

**The flying mud** (`ADIFlungMud`): drawn by the **Niagara GPU system `/Game/Mud/NS_DIMudFling`** (built by
`ue_build_mud.py` through `Fx/DIFxNiagaraBuilder` from `Tools/mud/niagara_mud.hlsl`). Each frame the flying
globs and flecks go to it in float4 arrays (place and velocity) and it draws them as mesh particles; a third
emitter, `Drips`, sheds small drops off the flying globs on the GPU that fall under gravity and shrink. The
system follows the box round the flying bits (fixed bounds). The four instanced meshes stay as the stand-in
if the system isn't there. Globs come in three shapes (`SM_MudGlob0..2`,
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
`DI TEST PASS|FAILED mud: ...`. It fails if the flying mud isn't drawn by `NS_DIMudFling`, on stand-in meshes or material, a glob under 240 triangles or a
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
| The look (`MUD` node) | nothing on a clean truck (it returns at once); close up, about 25 noise reads and 10 drop tests for the colour and three times that for the relief; far off (over 1.6 cm a pixel) no drop tests, over 2.5 cm no relief |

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

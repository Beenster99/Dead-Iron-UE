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
- **A spinning tyre throws a stream**: clods (3.5 to 10 cm, only out of real mud), globs (1 to 6 cm) and fine spray
  (2 to 15 mm), all smaller off a wet field's turf (its softness under 0.9), where fist-sized lumps looked wrong, torn
  straight up from the bog as well, each leaving with the tread's own velocity, hub's plus w x r, back and up.
- **A bow wave off a tyre ploughing on**: rolling (over 1 m/s) sunk past 8% of its radius in the bog (really sunk,
  or very soft ground; firm wet grass throws none), or through a puddle, each tyre shoves mud up off its shoulders just ahead of its foot, globs and spray, as many as it is
  sunk (or wading) and as fast as it rolls (`UDIMudSubsystem`, its `Bows`; row 4.y of its wheel in the feed).
  They go up as high as her doors and slower than she goes, so she runs on into them; most go outside, and half
  of those are the wave's crest, heaped out past the tyre and curling back in as they fall. That is what reaches
  her flat sides (her doors, bed sides, tank), which she only ever runs past: a tyre's own throw goes back off its
  tread, under and behind her.
- **It sticks where it strikes, and stays**: wherever it really meets her, as she is modelled: the arch liner
  over the tyre, her floor, sill, tank and steps behind the wheels, her ends low, another wheel. Every bit's every
  step is a ray traced on the GPU against the hardware ray tracing scene, so nothing is caught by a made-up shape.
  A clod or glob leaves a ragged blot with flecks round it when it lands hard; spray leaves specks. The ground
  takes what misses her.
- **Her tyres and wheels**: each wheel has a coat of its own (the wheel tile: outer wall, tread, inner wall).
  Thrown mud splats on it where it lands. Rolling through soft ground, the bog is pushed against its walls as bits
  of their own, below the ground's face, as deep as the tyre sinks; sunk deep, slop is flung up off the rising
  wall and some of it drops into the rim's dish. As the tread packs with its load (below), the mud squeezes out
  over its shoulders onto its walls, a ragged band as deep as the load (a caked tyre's walls down to its rim), and
  the lugs press spots of it into the rim's dish; built up over time as the tread is, worn off with it. A parked
  tyre picks up nothing: a fresh truck starts clean.
- **Nothing in her cab, a little in her engine bay** (`mud_look.hlsl`'s `Exposure`, from her own shape).
- **Wet and dry**: dark and slick while wet, drying to a pale, dull crust.
- **Washing**: wherever the wetness system washes her (`Docs/Wet.md`: a ford, rain), her coat there goes too.
- **The pressure washer** (`Docs/Washer.md`): its jet is NS_DIMudFling's own water drops (1800 a second at 28 m/s,
  pale glossy streaks), each traced like the mud, so it reaches under her arches. Each drop scrubs the coat where
  it strikes (her body's or her wheels'), soaks it and washes her band mud there. Where there was mud, the drop
  knocks it off as a fleck or now and then a glob, as often as there is mud to knock. Otherwise it bounces back
  off the face as fine spray. The GPU hands every strike back to the game (Niagara's Export data interface), and
  the host counts her washed from those very strikes. At 80% clean her whole coat comes off, wheels too.

### The person's five rules (14 Dec 2026)

1. **Faster wheels throw more.** What a tread picks up rolling through soft ground is in proportion to how far it
   rolls, and once the turn pulls well over the mud's hold it is all slung off within a turn or so
   (`FMudFlingConfig::MostLetGoSpin`; until then the let-go was capped at 6 a second, so a fast wheel threw no more
   than a middling one). Twice the speed, about twice the mud; a crawl throws none (its tread packs instead).
   SimTest/Mud "Rule 1".
2. **The ground says how much.** Bog most, a soft field less, a dry track (packed earth, `WaySoil` 0.2-0.34) under a
   fifth of a bog's, hard standing none. **Fords** wash the tread (`WashDepth`) and now the tyre's walls and rim too:
   every part of the wheel that dips under the water line on its way round, as deep in from its round as the water
   stands at its foot, in about 1.5 s turning (20 s standing): `MudFordWash`, the wheel tile's rows 1-2. Her body is
   washed band by band by the wetness system, as before.
3. **Where it collects**: tread, walls and rims by how deep the tyre sinks, the panels behind the wheels by the rays,
   and now **her back**: the air she drags along. A bluff body at speed has a dead-air wake about two of her heights
   long; at its root, against her back, the air turns and runs at her (about a third again of her speed in the
   ground's frame); alongside her a quarter of her speed, under her two fifths. Spray and small globs fly through
   that air (drag on their speed relative to it), so the spray her rear wheels leave hanging behind her is carried
   onto her tailboard (niagara_mud.hlsl FLING_UPDATE; her velocity is row 4's z and w of her truck in the feed).
4. **It sticks to what it strikes**: her, her wheels, another truck with a coat (the eight nearest the eye), and now
   **walls, posts, buildings, fences, a parked trailer without a coat**: see "Where it sticks" below. Never a person
   (the person: "we do not expect mud to land on avatars").
5. **It has velocity: streaks, not blobs.** Its velocity relative to the face (a truck's own speed taken off) splits
   into the part into the face, which flattens it (a wider blob the harder it hits), and the part along it, which
   slides it on: a thin tail from where it struck thickening to its blob where it stopped, its flecks thrown on ahead
   (as the person's mud/side_track.png). Slide 1.4 cm per (m/s)² along the face (mud slowing at about 3.5 g; 0.35 until 0.17.0 gave dabs), from 0.5 m/s, at most 80 cm; a
   clod half as far, a glob 0.8. `Sim/Mud/MudStuck.cpp MudStreak` and niagara_mud.hlsl's "Its streak" are the same
   sums (SimTest checks the HLSL's text). On the trucks' coats only (a wheel's own coat turns: its splats stay blots).

**Where it lets go, in a bog** (14 Dec 2026): never below the ground's face. The rays strike the land as surveyed, not
dug where she sinks, and her tyres stand 30-45 cm down in a bog, so bits let go lower fell through to the far ground
3.5 m under it: about 70% of the flying mud's time was spent there, unseen. Each wheel's true sink goes to the GPU (row
4.x, whole part), which lets go only where the tread has come up clear. As all of it is now seen, fewer are drawn the
deeper she stands (`GlobsLostToSink`, `SpecksLostToSink` in DIMudSubsystem.cpp), so the mud in the air over the ground
is within 5% of what it was.

### Where it sticks (walls, posts, buildings)

What strikes neither a truck nor a wheel is handed back from the GPU (Export, scrub -10 - kind - size; every clod and
glob on an upright face and a third of the spray, a quarter of the clods and globs on a floor; the export holds 1024
a frame). `FDIMudStuck` (Mud/DIMudStuck) traces a few cm along its way to find what it met (at most 400 a second),
leaves be the ground (`DIEstateGround`, Landscape), trucks and pawns, and hands it to `FMudStuck` (plain C++): a
strike within 6 cm of a splat on the same thing thickens that one, else a new splat, at most 768 (the oldest go
first). Splats dry pale over about 15 minutes in the open (slower at night), and rain washes off those open to the
sky (a trace up 40 m) in about 8 minutes of heavy rain; under a roof they stay. Each is a deferred decal
(`/Game/Mud/M_MudStuck`, DBuffer colour, normal and roughness; `Tools/mud/stuck.hlsl`) whose box runs along its
streak (local Z = along, so the decal's U), its state in the decal's colour (R thick, G wet, B seed, A length over
width). A moving thing (a shed door) carries its decals. Logged in the "DI MUD:" line ("stuck on walls and posts").
Local to each machine, as the coat is.

### Streaks on the trucks (0.17.0 playtest)

The person (15 Dec): the coat's blots were "far too low def and they do not streak given the velocity and direction in
which they hit the body"; "1 pixel is not enough for a streak and in any case a streak does not have one thickness of
line". A truck's side gets about 256 x 104 coat texels (3-4 cm each on a big truck), so a splat stamped in the coat is
a few texels, and its streak's tail a line one texel wide. Now:

- **Her skin's strikes are decals.** A clod, a glob or a third of the spray striking her skin (her sides' outer layer,
  her ends) is handed back too (scrub -30 - (her box's face x 3 + kind) - size; its own velocity) and
  `FDIMudStuck::StrikeTruck` sticks it on the part there (the smallest of hers whose bounds hold the point: her parts
  have no collision to trace), in that part's own frame, its velocity relative to her: `MudStreak`'s streak, drawn by
  `stuck.hlsl` at screen detail (a lobed blob where it stopped; a tail that starts thin and broken and thickens to it,
  its width wandering, striated along, a side drip on some; flecks ahead). Not her wheels or her cab; a third in her
  engine bay. At most 900 on a truck (besides her fans) (past it her smallest, thinnest goes, not the oldest), 3000 in all. Her wet
  bands wash them with her coat (a ford, rain: `WashTruck`), and the pressure washer's jet scrubs those it strikes
  (`WashNear`). Her coat takes only an eighth of such a strike, as a soft round film.
- **Streaks fanning from the wheels (the person's choice, 15 Dec: "physics sets amount, rule sets shape").** On
  trucks whose wings and bed sides stand outboard of their tyres (the Gunner), flung mud almost never grazes the
  side panels, so the physics alone left them clean. Now a wheel's own mud striking her within 2.5 radii of its hub
  (two in three clods and globs, one in ten of the spray: the amount is the physics') is told as -60 - kind -
  size with that hub, and `FDIMudStuck::StrikeFan` lays a streak on her side beside the wheel: out from the hub
  from near the tyre's edge (1.02-1.5 radii), up and back at 8-55 degrees from straight back, more low, never vertical, each start scattered (out to 2.2 radii, -12..25 cm back, -10..15 cm up) (the person, 15 Dec: "no splashes should be vertical ... a lot more variation ... more unpredictable"), each sliding up to 18 degrees off that line, its panel looked for 20 cm out along it, sliding by
  `MudStreak` at 40-130% of the tread's speed (longer the faster it turns; at least 8-35 cm), a blob 1-5 cm in
  radius, most small (spray 0.8-2.5), at its far end, or for 4 in 10 where it struck with its tail running on, and a tail tapering from half the blob's width to a point at the
  wheel end (lines radiating from the wheel, drops at their ends, as mud/side_track.png); wet mud dark
  (0.045, 0.031, 0.019), a dull sheen (roughness 0.72: at 0.5 the sun off it read pale khaki); never merged and its drop never laid within 5 cm of another of that wheel's, solid (thick 0.9) (separate lines, not a band), 240 a wheel; each its own taper and width from its seed
  (that wheel's oldest go, so every arch keeps its own). Its plane is the panel actually there: her outermost piece box (collision.json; the part's bounds where it has none) or part
  (not a wheel or cab fixture) whose bounds hold that point along and up, looked for 8 cm and 35 cm along its line (the decal from 3 cm outside the outer face to 10 cm inside it, or 12 cm past an inner part's own face where that is further in (a door's bounds stand out by its handle and hinges: 1.5 and 4 cm missed the skin; what lies further in, her dash's top, faces another way and M_MudStuck skips it), as part bounds stand wider than the panel there: the Gunner's door and step sit 9 cm inside her front wing's bounds; a far face over 10 cm inside the near, the bonnet's middle, is ignored); `stuck:` log line gives fans laid / no panel per wheel;
  no part there, no streak. (Her coat box was wider than her body, set by her wheels and mirrors, and left the
  fans at the edge of the rear wings' reach.) Her wheels take no decals (their coat turns with them). M_MudStuck draws only on faces looking out the way its box was laid (the face from the camera-relative world position's screen derivatives, against the box's X): it drew black bars on a door's edge and hinges and a blob through the door onto the dash.
- **The coat's film draws as specks.** Its grain now ragged in proportion to its thickness (the 0.17.0 grain was added
  on top, so a film far under the 0.07 that reads as mud passed it in 15 cm camouflage blotches); under 0.07 it draws
  fine specks a few mm across, more the thicker the film. Thin mud is a little lighter, no pale rim.

**Co-op**: every machine flings the same mud from the same replicated wheels, and her replicated dirt bands
limit how thick her coat may get at each height and wash it where they drop, so players see about the same mud.
Her % clean is the host's alone, replicated: its wash map is advanced by the strikes its own GPU found (a
dedicated server, which draws nothing, uses where the jet's aim meets her).

**The provider is asked for by name**: the trace interface is set to hardware ray tracing (HWRT), not "Project
Default". In UE 5.8, "Project Default" is settled at the start of each frame, before that frame's ray tracing scene
exists, so it always fell to the global distance field. That field has the ground and the shed, but none of a
truck's runtime-built parts: until 0.12.0 every ray passed through the trucks (the washer's jet went straight
through a door). **Without ray tracing** (a card without it), `ADIFlungMud` switches the interface to the global
distance field at play: the ground and the shed still catch mud, the trucks don't.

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

- **Fling** (mesh particles, at most 12 000): spawned exactly as many as the CPU says (thrown bits, then each
  wheel's smears of bog, then the washer's drops); flown under gravity and drag. Each frame each bit sends a ray
  along its next step and a third more (`Async GPU Trace`, hardware ray tracing; one frame late, so it is read
  before the bit moves). Its first frame it waits for its first answer. Met: a hit inside a wheel's round is that
  wheel's (tread or wall by the face's normal), inside her coat box hers (the face from the real normal), anything
  else is the ground. The system's component is its own ray tracing collision group, so rays pass other bits. A
  strike writes its splat into `Hits`; a washer's drop also reads her coat there and turns into a fleck of mud or
  spray, and is exported.
- **Coat** (a simulation stage over the 2048-square `CoatGrid`, every texel every frame): takes the frame's
  splats (lumpiness 0 marks the washer's water: a scrub, not mud), packs and clears the treads by the tread model's
  load, keeps what her bands allow, dries, rounds to bytes at random (so slow changes are not lost to 8-bit
  rounding) and writes `/Game/Mud/RT_MudCoat`. It adds no mud of its own anywhere.

Niagara trims particle attributes its compiler doesn't see read, and custom HLSL reads are invisible to it:
`DIFxNiagaraBuilder` lists every custom attribute in `AttributesToPreserve` (without it every bit died in 1 to 3
frames).

**The atlas** `RT_MudCoat` (2048 square RGBA8: R thick, G wet, B lumpy, A band mud washed): tiles 1 to 8 her
body (box projection, `MudCoatLayout`), tiles 9 to 16 her wheels (64 rows a wheel, 8 wheels a tile).
So 8 trucks have a coat at once: the 8 nearest the eye (`UDIMudSubsystem::ShareTiles`, once a second; the
nearest without a tile takes the farthest one's when she is 20 m nearer, and that truck's coat is lost). In
0.13.0 the tiles went first come at load and never moved: with 11-15 trucks on the estate, a Scout spawned
after eight others flung mud but had none on her body, tyres or arches. The mud drive test parks trucks
first so its Ranger is the tenth.

**The materials**: `Tools/mud/coat.hlsl` turns the part's custom primitive data, place and normal into the atlas
uv (`Tools/mud/mud_nodes.py`, through `Tools/wet/wet_nodes.py`); a wheel reads its own rows. `mud_look.hlsl` draws
only the coat: ragged by grain, crisp edged, the tread's grooves filled to a level. (Until 2026-12 it also drew
mud from her dirt bands, flicks and wheel mud: that painted mud on a truck that had never been near any, and went.)

Her coat box is built round her own shown parts only (`UDIMudSubsystem::CoatPart`): not her wheels, nor ropes, straps,
cables or hoses drawn on her (spline pieces), nor instanced spares parked far off. A box that moves more than 5 cm starts
her coat again, logged as "coat box changed" (0.13.0: the off-screen wash test lost her coat that way; the count that
says when to build the box again now counts the same parts as the box).

Custom primitive data on her parts: 10-13 `WetPlane`, 25-32 her coat box axes, 33 her tile, 34 her box's height;
on a wheel 25-28 its axle and along, 29-32 its turning line and radius, 33 its coat row, 34 its half width
(`PlaceParts`, `PlaceWheels`). `Tools/ci/cpd_lint.py` checks every index.

**The flying mud's look**: `SM_MudGlob0..2` (320 triangles, smooth), `SM_MudFleck` (80) and `SM_WashDrop` (the
washer's water), made by `Tools/mud/make_mud_meshes.py`. `M_MudFlung` (`Tools/mud/flung.hlsl`): peat to clay,
roughness 0.45 to 0.72, specular 0.25 (glossier read pale, like pebbles in the sun). `M_WashDrop`: pale and glossy.
Lit, never emissive.

## Budget (60 fps)

63 fps on the PC driving a bog with 14 000 bits in the air (quiet GPU, 2026-12-08, before the rays). The coat
stage runs every texel every frame (4 M cells, a few cheap reads each); each bit traces one ray a frame (12 000 at
most, up to 3 retraces past other bits).

## Tests

- `SimTest/Mud` (`mud_test`): the fling's rules, the coat layout and `coat.hlsl` read as C++.
- **The bog drive** (`Tools/mud_drive_test.ps1 -Hidden [-DriveFor 120]`, `-DIMudDriveTest`): a fresh truck in the
  bog must start clean (0% on tread, walls, rim, arches, sill, ends), then throw mud that lands and stays; it logs
  per-area cover at 0, 30, 60 and 120 s, each wheel's bits a second and exit speed (the near-side rear filmed), the
  fps, and a slow-motion sequence `mud_drive_seq_00..11.png`. **What the eye sees** (`muddrive:look`): three views
  of her alone (near rear wheel, near side, her cab from the driver's eye), clean before and muddy after from the
  same place on her, in linear base colour (light doesn't count). Each pixel is placed by its depth into tyre, rim,
  arch, sill, upper side or cab; an area's mud is its share of earth-brown pixels (green ~0.8 of red, blue ~0.6,
  no darker than wet thick mud, so not black rubber, green paint or rust) after the drive less before. It must be
  at least: tyre 25%, arch 5%, sill 2%; cab at most 0.2% (rim reported only: the bog reaches a rim's dish only
  sunk past ~40% of a wheel). Four runs gave tyre 51-63%, arch 11-16%, sill 0-10%, rim 1.5-5%, cab none; with the
  walls and dish packing from the tread's load, tyre 90%, rim 40%, arch 28%, sill 10%; with the bow wave, tyre 92%,
  rim 90%, arch 32%, sill 10%, upper side 6% (from 4%; her outer skin's coat 1% to 4%). `-DIMudDriveRealGround`
  drives on the estate's own ground as the weather left it (no bog): in heavy rain, with the bow wave through its
  puddles, tyre 85%, rim 50%, arch 38%, sill 10%, upper side 15%.
  `Saved/Screenshots/mud_look_*.png` and `mud_look_*_clean.png`.
- **The washer** (`Tools/washer/wash_test.ps1 -Hidden`): the drops clear the coat where aimed and not 0.3 m below,
  the sweep takes her coat off, mud is thrown off, at 80% she comes clean.
- `-DIPropCheck` in the packaged game: four bog tyres spun before the eye; fails under 60 fps with the mud costing
  over 1.5 ms.

Build order on the PC: compile; `Tools/ue_build_mud.py` (ends `[DeadIron] mud assets PASS`; it now also makes
`M_MudStuck`) before
`ue_build_workshop.py` and `ue_build_vehicle_materials.py`.

## Mud that gathers: lumps in the treads and arches (15 Dec 2026, PR 648)

The person (0.17.0): "loading up the tyre treads with mud and also a build up of mud on the inside of the wheel
arches. These are not marks painted on they are physical objects of mud which gather", and the whole tyre wall brown
when only part of it went in.

- **Arch lumps** (`Sim/Mud/MudClumps`, drawn by `Mud/DIMudClumps`): the fling tells a wheel's own mud that strikes
  within 1.9 radii of its hub on a face looking down or back at the wheel as scrub `-90 - kind - size`, velocity slot
  the face normal x 100. Each told strike stands for `Carried` (30) globs: a new lump of about 5-6 cm, or it adds by
  volume to a lump within its radius + 4 cm (up to 16 cm across, 260 an arch). Drawn as SM_MudGlob ISMs on her root,
  flattened (0.45) and half sunk on the face. Washed by fords (dirt bands), the washer jet; forgotten with her.
- **Tread lumps**: the groove load `Packed` (rows 3-4) fills slots round the tyre (`MudTreadPack`: patchy from 18%,
  nearly all round full), one ISM per wheel attached to the wheel mesh so it turns and steers with it. The tyre's
  radius and width come from the wheel mesh's own bounds (the spec's radius put the middle lanes inside the rubber:
  round 21's bead necklace at the shoulder). Each lump jittered off its slot, its own size, its middle 1 cm under the
  tread face, deeper toward the shoulders.
- Lumps are kept out of ray tracing and distance fields, and an arch strike must be clear of the tyre (past 1.08
  radii) and above the hub: else the fling's traces struck the lumps and grew arch lumps out in the air.
- Both draw in `M_MudLump` (`Tools/mud/lump.hlsl`): packed earth in her coat's browns, wet glints. In M_MudFlung's
  near-black they could not be seen (round 20); at 0.18 albedo they were cream pebbles (round 23). Shapes are
  `SM_MudClump0-2` (Data/Mud/clump*.obj, make_mud_meshes.py): ridged folds and a flat foot; the round flight globs
  read as river stones (round 24) and are only the stand-in.
- **Tyre walls as deep as it sank**: the person first asked for the whole wall brown, then (15 Dec 21:31): "only the
  part of the tyre wall which has been submerged in mud should go brown ... 4 inches into mud then ... 4 inches of
  dirt on the tyre wall". Wheel tile row 6 carries each slot's Sink/Radius; COAT_STAGE muds the wall from the
  shoulder in that far (ragged, +0-20%), all the way round; the coat keeps the deepest. Bits and smears striking a
  wall mud it only inside that reach too (round 24: sunk 2-3 cm, they had mudded 10 cm and more in). The tread's squeeze-out
  adds only a few cm at the shoulder; rim-dish spots only where it went that deep.
- Log: `DI MUD: lumps: N in her arches from S strikes (G grown on), w# n (biggest x cm); M packed in her treads`.
- 0.18.0 playtest (16 Dec): the person saw no tread or arch mud. Their log had 316 arch lumps (up to 16 cm) and 467
  tread lumps, so they were made but drawn wrong or out of sight:
  - The tread ring was attached to the scaled wheel mesh and inherited its non-uniform scale, so as the wheel turned
    it sheared into a flat band across the wheel's face. It now uses its own scale (`SetUsingAbsoluteScale`), is laid
    again if the wheel mesh is replaced, and the drive test fails if more than 5% of tread lumps lie off the tread
    (`FDIMudClumps::TreadFit`).
  - Arch strikes were landing on the Gunner's rails and bed floor inboard of the tyres. They now count only over
    the tyre, within its half width + 12 cm along the axle.
- The person (0.18.0): tread mud read a lighter, drier brown than the wall mud; "they should be the same. Dark & wet".
  Two causes, both fixed. The tread texels were only re-wetted while their fill was rising, so a filled tread dried while
  the walls kept being re-splatted. COAT_STAGE now keeps a loaded tread wet (0.92) while it carries fresh loose mud. And
  mud_look's wet term let thick, pressed tread mud read drier, so on a tread `wet` is now at least the coat's wet x 1.6.
  Needs ue_build_mud.py (Niagara) and the vehicle-materials builder (mud_look).

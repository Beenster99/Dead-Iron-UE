# The ground that remembers: ruts, mud and how they are drawn and shared

Owner: the Ground thread (`Source/DeadIron/Sim/Ground/`, `Source/DeadIron/Ground/`, `SimTest/Ground/`).
Stage 2 of the plan ("Ruts and mud"). Exit test: **60 fps or better at 4K with ruts**, host and client,
and **no z-fighting** anywhere on the ground.

## 1. What is built: the dig map (plain C++)

`Sim/Ground/DigMap.h` is Dead Iron's `src/sim/dig.ts` (commit 64766a9) in C++17, rule for rule:

- A fine grid (12.5 cm) of how far the ground has been **pressed down** (steps of 2 mm, up to 51 cm)
  and how far mud has been **pushed up** beside it (the berm), kept only where wheels have been, in
  8 m tiles of 8 KB. At most 1000 tiles (8 MB, about 8 km of ruts); the tile untouched longest weathers
  away.
- `Press(x, z, depth)`: a tyre presses the ground to its sinkage (it never springs back) with a berm
  either side. `Spade(x, z, fill)`: the shovel. `DepthAt` is what the wheels read (pressed ground
  only), `HeightAt` what the chassis, feet and drawing read (berm counted).
- Sim frame: metres, x and z across the ground, y up (Dead Iron's). The Unreal side converts:
  `UE.X = sim.x * 100`, `UE.Y = sim.z * 100`, `UE.Z = sim.y * 100` (`DIGround::ToUnreal`). Swapping
  y and z is what turns Dead Iron's right-handed frame into Unreal's left-handed one without a mirror,
  so Unreal's +Y is Dead Iron's +z, which is south (Dead Iron's north is -z).
- `SimTest/Ground` checks it against **Dead Iron's own dig.ts**: `make_golden.mjs` runs the original on a
  made-up day's work (960 presses along curving ruts across tile edges and zero, 40 spadefuls) and the
  C++ must give the same ops and the same depth and height at 4000 points to 1e-12 m. It does.
  The other checks are Dead Iron's own tests of the map (ruts hold, berms, weathering, the shovel).

Three deliberate differences from Dead Iron, each marked `Port:` in the code:

1. A tile pressed continuously now counts as freshly used. In Dead Iron the one-tile lookup cache
   skipped the "last pressed" stamp, so the tile under a truck working in one spot could weather away
   while she was in it.
2. A forgotten tile is an op in the same ordered stream as the presses. Dead Iron sent forgotten tiles
   in a list after the presses, so a tile forgotten and pressed again in one snapshot vanished on the
   clients.
3. The shovel's strokes count toward the tile limit (Dead Iron's never weathered anything).

Cost (`ground_test`, this container, Release): eight six-wheeled trucks pressing and reading every
sub-step, 0.19 ms a 60 Hz tick.

### The interface with the truck

Agreed with the truck thread: `Sim/Vehicle/Ground.h` defines `IDig { DepthAt, HeightAt, Press }`, and
`TruckSim::Step` takes a nullable `IDig*`, exactly as Dead Iron's `stepTruck` takes `dig`. Survey
height, normal and softness come from the terrain (`ITerrain`), not from here. `FDigMap` derives from
`IDig`; on the host `UGroundMemorySubsystem` hands its map to `UDITruckSubsystem::SetDig`. The truck's
"ruts" trace (SimTest/Vehicle, recorded from Dead Iron with its dig map) now runs with `FDigMap`: over
40 s the truck follows Dead Iron's to 6e-14 m. The rut patch has no collision and is tagged
`DINotGround`, so the trucks' traces never count ruts twice.

## 2. Over the wire: host authority (built, plain C++)

The host owns the only real map. Clients keep a copy that is **point for point the host's**, because
they replay the host's exact integer ops (`Sim/Ground/DigWire.h`):

- **Delta**, every net update: the ops since the last, numbered in one stream that never restarts.
  Positions go as centimetre differences in variable-length integers: about 5 bytes a press along a
  rut (Dead Iron sent ~20 as JSON). A busy truck is a few KB/s at most.
- **Snapshot**, once to a joiner: every tile with its zero runs squeezed out (a rutted tile is about
  0.75 KB of its 8 KB), split into chunks of 32 KB. It carries the op number it is up to; the receiver
  skips older ops and holds back deltas that arrive while its chunks are still coming.
- **Epoch**: a new game wipes every copy. **Gaps**: a delta that skips op numbers flags
  `NeedsMap()`; the client asks for the map again. Malformed bytes are refused, never read past.

### On Unreal (written; compiles on the PC at the end of the stage)

- `UGroundMemorySubsystem` (`Ground/GroundMemorySubsystem.h`): a world subsystem on every machine,
  holding the `FDigMap` (the host's real one, a client's copy) and the survey; the host's truck
  stepping presses into it. Not replicated as a property (far too big). It sends the deltas, and
  spawns the local `ARutPatch` in any world that is drawn.
- `UGroundSyncComponent` on each `APlayerController`. The host sends **both** the snapshot chunks and
  the deltas to each client through this component's *client reliable* RPCs, so they arrive on one
  channel, in order, and nothing is lost to a multicast fired before the client's actor channel opened.
  `ServerRequestGroundMap()` answers `NeedsMap()`. Snapshot chunks go a few per tick so joining doesn't
  stall everyone else's updates.
- Deltas are sent at the net update rate (20 to 30 Hz), not every tick: one `TakeDelta` per send,
  the same bytes to every connection.
- A listen-server host draws from the real map; a client from its copy. Same drawing code.

## 3. Drawing the ruts (design; to build on the PC)

### What the base ground must be (the contract)

The yard is a flat grey-box pad for now (top 5 cm up); the map's terrain comes with the map stage.
Whoever builds it must meet this, because the rut patch's rim has to land exactly on it
(`Sim/Ground/GroundSurvey.h`, checked in SimTest):

1. **Heights on a square grid, 2 m cells by default**, its vertices at whole multiples of the cell.
   (Any cell that is a whole number of 12.5 cm steps works; 2.5 m, Dead Iron's, too.)
2. **Each cell split along the diagonal from its (+x, -z) corner to its (-x, +z) corner** (in
   Unreal, (+X, -Y) to (-X, +Y)), height linear on each triangle. No smoothing and no LOD morphing
   within 30 m of the view (the patch's reach plus a margin).
3. **A plain-C++ `IGroundSurvey`** giving that same height (`FGridSurvey` is the reference), handed to
   `UGroundMemorySubsystem::SetSurvey` when the level loads. The patch draws from it.
4. **`MF_GroundPatchHole` added to its material's World Position Offset** (made by
   `Tools/ue_build_ground.py`). If the base ground is ever a Landscape, the same function goes in the
   landscape material; nothing else changes.
When the patch is drawn: only once a level has set its own survey (`SetSurvey`; its terrain carries
`MF_GroundPatchHole`) and only while a wheel has pressed somewhere inside it. Otherwise it is hidden
and the hole is shut (`PatchBox.w` = -1). The default flat survey is the yard's grey-box pad, a plain
mesh with no hole: drawing the patch there put it in the pad's own plane, and the first PC run
showed it z-fighting across its whole square.

5. **Gaps** (optional): where the base mesh leaves whole cells out for something else to draw (a
   bridge's deck), `IGroundSurvey::Drawn(x, z)` returns false there. The patch then draws nothing in
   those cells (its material is masked: the change texture's G is 1 where drawn, read per quad) and no
   ruts show there. The default is drawn everywhere.

### Two layers, one texture

- **The change texture**: a 2048 x 2048 `RGBA16F` texture (32 MB; G the gap mask, B and A the mud look, below) of `HeightAt`'s change (berm less
  depth, metres) on the dig grid, covering 256 m round the local player's view. It never shifts: a
  point on the ground always uses the same texel (its grid index wrapped), as Dead Iron's `RutMap`.
  Rows and columns that come into the window are filled from the map (`FDigMap::SampleChange`, tile by
  tile); wherever `Touched` says the map changed, a small region is refilled; `bWiped` refills it all.
  Uploads go through `UpdateTextureRegions`: a few hundred bytes a frame while driving.
- **Far ruts (beyond the patch, out to 64 m)** are colour and normal only: the base ground's material
  reads the change texture to darken, wet and shade the ruts (normal from the texture's differences).
  No mesh, no decal, so nothing to fight with.
- **Near ruts (the patch)**: real geometry, 48 m square round the view, so rut walls catch Lumen's
  light and cast VSM shadows, and wheels visibly sit in ruts.

### The patch

- One flat grid mesh, 12.5 cm cells (384 x 384: 147k vertices, 295k triangles, one draw), built
  once (`ARutPatch`, a procedural mesh with no collision). It is moved, never rebuilt: it snaps in
  whole base-ground cells (`FPatchPlacer`), its middle on a base vertex, a whole even number of base
  cells wide, so its rim is on base vertices. Its cells are split the base ground's way.
- Its material's **World Position Offset** sets each vertex's height: the survey's height from a second
  toroidal texture (`R32F`, same grid, filled from `ITerrain` as rows come into the window), plus the
  change texture's value, the change faded to nothing over the last 3 m to the patch's rim.
- Normals in the pixel shader from the two textures' differences (rut walls stay sharp; a 12.5 cm
  grid faceted with vertex normals makes saw-teeth, as Dead Iron found).
- If the PC shows the grid's cost is too high, the outer half goes to 25 cm cells (a second ring
  mesh); first measure.
- Alternative to try on the PC: Nanite tessellation with displacement from the same textures on the
  base ground itself, which needs no second mesh at all. Only if it holds 60 fps at 4K.

### No z-fighting (the person's ask)

The rule (Docs/LAYOUT.md): never two visible surfaces in one plane. For the ground:

1. **The base ground under the patch is moved out of the way, not covered.** The base material
   includes `MF_GroundPatchHole`: inside the patch's box (from a material parameter collection,
   `MPC_Ground`), shrunk by one base cell, its vertices drop 1.5 m (more than the deepest rut plus
   berm). Its triangles in the outer ring slope down under the patch. The base and the patch then
   share no faces, only the rim's line.
2. **The rim meets the base exactly.** The patch's rim vertices sit on base-ground vertices (it snaps
   in whole base cells and is a whole number of them wide), the change there is faded to zero, and its
   survey height is the base's own interpolation, so along the rim the two are the same line, not two
   surfaces.
3. **Collision is untouched.** WPO moves only what is drawn: the base's collision (used by players on
   foot) stays the surveyed surface. Trucks read the sim (`ITerrain` + `FDigMap`), not collision.
4. **No decals or puddle planes on the ground.** Rut colour, wet mud and standing water in ruts are
   worked out in the ground's and patch's own materials from the change texture and softness (Dead
   Iron's `waterFrom` / `waterFull`), so nothing is laid on top. Mud splats from Niagara are written
   into a small "splat" channel of the same texture, not drawn as decals.
5. Checks on the PC: a debug view that draws the patch rim and the hidden box; a fly-round with the
   camera's near plane at 10 cm and screenshots at grazing angles; a SimTest check that the patch's
   snap step divides the base cell and its width is a whole number of base cells.

### Mud materials

`M_Ground` layers (grass, earth, gravel, mud) blended by the terrain's surface kind and softness,
then by the change texture: pressed ground darker and smoother, torn turf shows earth (Dead Iron's
`markShade`), wet ruts glossier, deep ruts in soft ground hold standing water. The same function in
`M_GroundPatch` so the patch and base agree at the rim to the pixel. Materials are built by an editor
Python script (`Tools/ue_build_ground.py`), as the layout asks; nothing under `/Content` is committed.

### Clods and spray (Niagara)

`NS_WheelMud`: one system per truck, one emitter set per wheel, driven each frame by user parameters
from the wheel's state (contact point, slip speed, softness, wetness, sinkage; clients have these from
the truck snapshot). GPU particles: lit mesh clods thrown off the tread, mist and droplets when wet,
collisions against the depth buffer. Budget: at most 2,000 particles a truck, 0.5 ms GPU for all.
Splats land in the change texture's splat channel (1).

### The mud look

Dead Iron's rut shading, ported. For each point of the rut picture the CPU works out (in
`Sim/Ground/RutShade.h`, tested against Dead Iron's `markShade` and `RutMap.shade`):

- **Shade** (B, 0..1): how dark the mark is. A pressed track through grass is 0.32 dark once 12 mm
  deep; turf torn deeper than 25 mm shows bare earth; on soft ground a wheel's passing shows more.
  The ground's softness comes from `IGroundSurvey::Softness` (0 by default; the map's survey gives
  its own) and is asked only where a wheel has pressed.
- **Hollow** (A, m) and **holding** (G, 1 + 0..1 where drawn): the deepest press within two texels and how
  well the ground keeps water in it. The weather fills the hollows to one flat level; the patch lifts its
  vertices under the water to that level and the base ground shades it (`Sim/Wet/Puddle.h`, `Docs/Wet.md`,
  the wetness thread's). `RutShade::Puddle` (Dead Iron's fixed puddles on bog) is kept for its tests but
  no longer drawn.

`MF_GroundRuts` (made by `Tools/ue_build_ground.py`) lays them over any ground's colour and roughness:
torn turf toward earth, darker by up to 60 %, wet mud glossier, standing water dark and mirror smooth,
and the wet tyre tracks (`WetTex`, `Docs/Wet.md`).
Its picture fades out between 0.42 and 0.48 of its 256 m span from its middle (`MPC_Ground.RutWindow`).

- **The base ground** (the map's terrain material) puts its own BaseColor and Roughness through
  `MF_GroundRuts` with a texture parameter `RutTex` and Painted 1 (the flat ground's rut walls are
  painted lit and shaded, as Dead Iron does). Each dynamic instance of it is handed to
  `UGroundMemorySubsystem::AddGroundMaterial`, which sets `RutTex`.
- **The patch** does the same over the map's `/Game/Map/MF_GroundSurface` (the terrain's own look as a
  function, so the two match at the rim), with Painted 0: its walls are really there.

### Thrown mud

Moved to its own area: the mud a wheel picks up and flings, and the mud it leaves on the trucks, are
`Docs/Mud.md` (`Sim/Mud`, `Mud/`). Dead Iron's ground splats are still left out: a blot lying on the
ground would be a second surface on the ground's plane (z-fighting); the ruts' shading stands for them.
`M_MudClod` (made here) is the flung mud's fallback material until `Tools/ue_build_mud.py` has run.

### The look check

`Tools/ground_test.ps1` (`ADIGroundLookTest`, `-DIGroundTest`) plays each map straight in, presses two
ruts in front of a fixed camera, pauses the world and compares pictures of the same view: two still
frames must match (no flicker or z-fighting); with the patch drawn and then hidden (`di.Ground.Patch`
0), the picture away from the ruts must not change (the patch lies on the base ground); at the ruts
it must. It also logs whether opening the base ground's hole (`di.Ground.Patch` 2) changes anything,
i.e. whether the terrain's material really drops out of the patch's way. Pictures go to
`Saved/GroundTest/`. They are drawn by a scene capture into a 1280 x 720 render target of the test's
own (the window shows the same camera): 0.4.0's read-back of the borderless packaged window came out
plain black, and every check compared black with black. A nearly black picture now fails
`ground:capture` at once.

### Worked ground and tread marks (7 Dec 2026)

The person's ask: more tread marks, and ground that trucks chew up, so working one area hard (worse in
long rain) makes it harder to drive and trucks bog down.

- **Worked ground** (`FDigMap::Work`, `Worked`, `Settle`; `FDigConfig::bWork`, on in the game, off for
  Dead Iron's golden tests): how churned the ground is, 0..1, on 1 m cells kept inside the dig tiles.
  Each wheel marking the ground adds to it by how far it rolls at full bearing (`dig.workPerM`) and how
  fast it spins (`dig.workSpin`), times (softness / `workWet`) squared, so wet ground works up fast and
  firm ground hardly at all. The truck sim softens the ground by it: `soft += (1 - soft) x workSoften x
  worked x min(1, soft / workWet)`. Past the dig's churn threshold the ruts stop firming up and only
  stir, so a lane driven over and over gets softer, deeper and slower each time (vehicle_test: on lane
  A's soft section the 12th trip gets 14 m, against 24 m on ground never worked).
- **Shared like the ruts**: `Work` ops (a cell's new level, sent only when it changes) and `Settle` ops
  (every cell down by n steps) in the same ordered stream; a joiner's snapshot carries each tile's work
  cells (wire version 2).
- **Drying**: the host settles worked ground over about 8 game hours of dry weather
  (`UGroundMemorySubsystem::SettleWorkedGround`), faster by day, not at all in rain. Not saved in save
  games (nor are the ruts).
- **Look**: worked ruts shade as wetter, darker mud (`RutPatch`, softness raised as above). **Tread marks**:
  every tyre in contact writes the way it rolled into the wet tracks' grid (`FWetTracks::Head`, WetTex B
  and A, now RGBA16F); `MF_GroundRuts` draws staggered 9 cm tread blocks across the pressed ruts in that
  direction (snapped to 10 degrees so a track's cells line up). Where a block is under ~3 pixels across they fade
  to a plain darker track (no shimmer). Range (person, 7 Dec): the rut picture is 2048 texels (256 m, ruts drawn
  to ~110-120 m) and the wet tracks' grid 1024 cells (256 m), about 40 MB more video memory, no extra drawing.

### Deep mud (8 Dec 2026, quality plan Q4)

The person's ask: ground deformation like SnowRunner and RoadCraft. Deep mud with real volume, wheels that sink
and plough it into berms, ruts that last and steer the next truck, mud on the tyres, water in the ruts, over a
wide area. All of it is on in the game (`GameDigConfig`: `bDeep`, `MaxSteps` 600) and off in Dead Iron's own
map, so its golden data and the truck traces still match to the last bit.

**The map** (`FDigMap`, `FDigConfig` deep fields):
- Steps are 16-bit now: ruts and berms go to 1.2 m (`MaxSteps`), not 51 cm.
- **Plough** (`IDig::Plough`, op 7): a tyre's footprint (half its tread's width across, half the chord of a
  wheel sunk that far along) goes down to its sinkage. The mud that stood there is kept: `KeepDry` (0.8) of it
  is pressed firm on dry ground, `KeepWet` (0.1) in wet mud, and the rest is pushed up beside the footprint
  (berms, `BermWidth`) and `BowShare` (0.3) of it in front (the bow wave, `BowLength`). Loose mud met again (a
  bow wave being pushed) is not pressed firm, and `BowCarry` (0.75) of it goes on ahead, so the wave builds
  until it spills aside. Volume is kept to the step in wet mud (ground_test).
- **Slump** (op 8): the host lets each tile that wheels moved settle toward its angle of rest, rise over run
  `ReposeDry` (3.0: rut walls stand) on firm ground down to `ReposeWet` (0.8) in bog. Half the excess slides
  down a pass, in whole steps and a fixed order, so it replays the same everywhere. It runs on 8 tiles every
  0.1 s, so a berm sags while you watch, then the tile drops out until a wheel moves it again.
- **Over the wire**: wire version 3. Tiles go as two squeezed byte planes (high bytes are almost all zero).
  Plough ops carry heading, wetness and footprint in their key. Slump ops carry the tile and the step.
- **Revision**: `Revision()`, `WipeRevision()` and `ForEachChangedTile(Since, Fn)` say which 8 m tiles changed,
  so the Unreal physics can rebuild its dug-ground collision patches only where needed.
- **Saved games**: the host's map goes in the save whole (section "ground", a one-chunk snapshot) and comes back
  on load. Ruts last.

**The wheel in the mud** (`Sim/Ground/MudContact.h`, header only, no Unreal types, no allocation): everything the
ground does to a wheel and the wheel to the ground, taken out of `Truck.cpp` so the trucks on Unreal's physics
call the same thing. The steps are Read (softness, the rut ahead, its walls, the plough, the bow wave), Grip,
Peaks (slip peaks and the grass pit), Churn, Drag and Hold (rolling torque, drag, rut walls), then Sink (sinkage,
digging in, worked ground and the mark). With deep mud:
- in bog (softness from `mud.deepFrom` 0.55) a wheel can sink `mud.deepSink` (0.5 m) past `maxSink`, but never
  past `mud.deepHub` (0.85) of its radius;
- the rut's walls are read from the height with the berms in, so a rut holds a wheel and steers it;
- `mud.bowPlough` of the mud heaped in front of a wheel counts as ground to plough (drag);
- the mark is a plough along the way the wheel rolls; a track ploughs its plates' whole width.
- a tyre sunk in bog bites the mud round it: up to `mud.deepBite` (0.3) more grip at its hub in full bog
  (`MudContact::Bite`), and the depth it sinks past `maxSink` drags only `mud.deepDrag` (0.4) as hard (19 Dec 2026,
  the person: "even a 6 wheel drive vehicle should be able to make some progress"). `SimTest/Bog`: every truck makes
  way through bog of 0.95 flat out in low first; the 17-20 t trucks belly out in 1.0 and a 30 kN hand winch brings
  them through.
vehicle_test "Deep mud": on the soft lane her wheels sink deeper, the berms stand higher and she gets less far.

**The look**: the base ground's own **Nanite tessellation** draws the ruts. `MF_GroundRuts` gives `Depth` (cm:
the change, lifted flat to water standing in a rut, tread grooves pressed 2.5 cm into the rut's floor, and the
scanned mud's relief where churned), `RutNormal` and `Churn`. `Tools/weather/snow_surfaces.py` `_displace` adds
the rut depth to the lying snow's, about a middle of 0.5 over 240 cm (`SetGroundDisplacement`), so snow lifts and
ruts sink the same surface. Churned ground wears the scanned wet mud (`rut_mud` role in `Tools/map/textures.json`:
a Megascans `Wet_Mud_` surface if one is downloaded, else ambientCG Ground025) with its colour, normal and height.
The rut walls are lit by their real normal (Painted 0). The 48 m WPO rut patch is hidden by default
(`di.Ground.Patch` 0) and kept as the cheaper fallback. Ruts are drawn as far as the rut picture reaches (~120 m).
`ground_test.ps1` now compares the ground before and after pressing ruts (still, away unchanged, ruts showing).

Lessons from the first on-screen runs (8 Dec, Si-Beast):
- The rut floors draw near black in low evening sun. That is real shade: they sit in the berms' shadow, see little
  sky and are dark wet mud (base colour about (24,16,8)). Ordinary shade in that scene is near black too (gravel in a
  truck's shadow (9,10,9) against (72,56,32) in sun), so it is the scene's fill light, owned by the lighting work.
  Ruled out on Si-Beast: the VSM page cache, distance-field and contact shadows, the Lumen back-face skip and Nanite
  ray tracing (none changed a pixel). Water standing in a deep rut is silty brown rather than the moor's peat black.
  The test captures the top view's base colour and normal (`mud_top_base`, `mud_top_normal`) to tell colour from light.
- The scanned mud is projected three ways by the rut slope (colour in `RUT_COLOUR`, normal in the estate builder),
  since a top-down projection streaks down steep walls. Its colour is held to a wet-mud albedo of about 0.07 by its own
  smallest mip, because a dry scan lit the berms' lips bright tan.
- The ground test spawns the Ranger with its actor yaw along the ruts (a truck's yaw is the way it faces). It logs
  `ground:base frame` (truck, no deep ruts) and `ground:mud frame` with the difference.

Still to check on the PC (Si-Beast): the materials build and compile, the displacement depth and normals look
right against SnowRunner reference shots, 60 fps at 4K, and the tuning on screen (how deep, how fast berms sag).

### Wheels on the dug ground, uneven floors, earth ways (0.13.0 feedback, 9 Dec 2026)

The person, playing 0.13.0: ruts "too even at their base", "when someone drives over those ruts it doesn't affect
their suspension at all, it's like the ground is made of custard for the top 12 inches", and "the road should chew
up like it's made of soil/mud - it's like tarmac".

- Wheels stand on the dug ground (deep mud only, Dead Iron's goldens unchanged): `MudContact::StandsAt` = the dig
  map's `HeightAt` under the tyre's round (five points along its heading: it eases into a rut over the edge and
  climbs a berm's face) and its shoulders across, less its own sinkage past the ground already pressed there.
  Before, a wheel stood on the survey less its own `Sink`, which lagged over `recoverLength` and never saw berms:
  another truck's ruts barely moved its suspension. `Truck.cpp` calls it in the wheel ray's `Under`.
- Uneven floors: `SettleVariation` (about 2.5 m, +-30%) on how far a wheel settles and `MarkVariation` (about
  0.6 m, +-22%) on the mark it ploughs: stonier and softer patches, a fixed pattern of the place.
- Tracks and roads are earth (`ClassSurface` Earth: the weather softens them fully) with their own dry softness,
  `FEstateGround::WaySoil` (0.2, stretches and patches 0.1..0.34) in place of the map's 0.02..0.04: ruts a few cm
  dry, deeper wet and where traffic works them. Roads draw as the gravel layer (no tarmac in the game).

### Worn ways (15 Dec 2026)

The person: "the roads in the maps need to be pre-baked with tyre tracks already in them to show that they are
already used for traffic. Not just two tracks but a number of them which have created their own troughs and
gulleys - this makes driving across them a bit more bumpy (unless its really wet)."

- **What**: `Sim/Map/WornWays` builds, from a map's `features.json` ways (line, width, kind, y), a fixed function
  of the place: ten vehicles' passes per way (round 2, 16 Dec), each from a class (car/Land Rover, van, lorry
  twins, tractor, estate truck, timber lorry) with its own track width, tyre width, depth, tread pattern, line
  and wander, so the troughs are many overlapping grooves rather than one truck's pair, with a grass crown and
  low berms on tracks, a camber on roads; deeper on soft stretches (`WaySoil`), scoured into gulleys on slopes
  (grade from the way's `y`), runnels cut slantwise across steep ways, potholes mostly in the wheel lines, and a
  fine roughness. It fades out at the edges, in the yard, onto bridge decks and in fords. Seeds are hashes of
  each way's id: every machine computes the same ground. Every map with ways (the estate, baked maps) gets it;
  `FEstateGround::Load` builds it as `Worn`.
- **Where it lives**: the dig map's `IWornGround` (`Sim/Ground/WornGround.h`). Untouched ground reads as worn
  (`DepthAt`, `HeightAt`, `SampleChange`, `AnyIn`); a new tile is *seeded* from it, so pressing, ploughing,
  levelling and slumping work on worn ground exactly as on any other, and a forgotten tile goes back to worn.
  So the wheels (MudContact `StandsAt`/`Read`), the trucks' Chaos ground (`ADIDugGround`), the rut picture's
  Nanite displacement, the rut shade and puddles in the troughs all see it with no code of their own.
  A wheel no deeper than a trough leaves it as it was (no op, no traffic); deeper, it ploughs as usual.
- **Wet**: a wear level 0..4 from the open ground's wetness (`FDigMap::WornLevelOf`: from "very wet", 0.65,
  a level each 0.1, 0.015 hysteresis). Wetter, ridges keep less (1 - 0.14 a level), troughs silt (to 0.78)
  and potholes fill a little. The host sets it (`UGroundMemorySubsystem::WearWornGround`), as an op (`Wear`,
  wire version 4; the snapshot carries the level), so copies stay point for point alike. Untouched worn ground
  in made tiles takes the new level; ruts pressed into it stay.
- **Feel** (`SimTest/Map/worn_ways_test`): a Ranger in 3rd on a worn track shakes ~3x a smooth one (vertical
  acceleration RMS), about 20% less when really wet; on a soaked way (softness 0.5) the pressed wheel lines carry
  her where a smooth soaked way bogs her (stay in the lines in the wet).
- **Tread** (rounds 2 and 3, 16 Dec): the person wanted ~10 vehicles with different lines and easily seen tread,
  then sent photos (`/mnt/project-files/refs/tyre-tracks-reference*.png`): deep staggered tractor chevrons, tracks
  over tracks, running along the road, curving and crossing only where roads join. `IWornGround::PrintsAt` gives
  the prints over a point (heading, the print's middle line from the point, half width, pattern, lug depth, rank:
  the later laid drawn on top). `FWetTracks` keeps two a 25 cm cell, the top first, as whole-number codes in a
  32-bit float texture (`PrintCode`/`DecodePrint`; `PF_A32B32G32R32F`, B and A); a live tyre's code is pattern 7
  (blocks) with its tyre's own line and half width, drawn only where the rut is pressed and cut off at the tyre's
  sides (18 Dec: the old whole-cell live code, half width 0, cut lugs into the rut's walls and berms past the tyre,
  leaving fins of mud standing up round the wheels; such codes still draw as before) and `Wipe` puts the old prints back. `MF_GroundRuts`
  (`Tools/ue_build_ground.py` RUT_COMMON) decodes them, cuts the tread off sharp at each tyre's sides and draws
  six patterns (0 blocks, 1 tractor chevrons 26 cm apart, 2 straight bars, 3 road ribs, 4 a car's fine blocks,
  5 military chevrons), the lugs pressed into the Nanite displacement 0.8 to 4.5 cm (car to tractor) times 0.25-2.6
  along the way (value noise, ~2.5 m and ~0.8 m: the person wanted it to vary to show the road's unevenness) and
  more in a deep trough (to 2x), at most 14 cm, with sloped walls, crumbs (7 cm noise) and the mud between lugs squeezed up a
  little; a car's and a van's fine treads mostly a scuffed band (a dot grid read machine-stamped); beyond ~8 m (camera distance: the displacement has no screen steps) only their average pressing, as
  Nanite can't hold finer relief (fins, ripples and square pits on the first pictures). A print a crowded cell had
  no room for is read from the nearer neighbouring cells too, with their
  own slope in the normal (three taps in the depth node). Needs the ground/estate builders rerun on the PC.
- **Soft stretches** (0.19.0: "do some at 10cm or more depth"): `FWornWays::SoftPatch`, about a fifth of each way
  (15-60 m at a time) where the troughs and passes sink up to 2.4x: ~1/3 of sections 10 cm or deeper, ~1/4 under 6.
- **Joins**: where a way's end meets another way, each of its passes (most of them) turns onto it, either way
  along it unless it ends there too, round its own curve (radius 4.5-12 m) and a fading lead out; off the
  ways (a corner's verge) those prints make troughs of their own. ~960 turns on the estate.
- **Cost**: ~0.5 us a point on a way, nothing off them (bucketed segments). Not yet measured in the game.

## 4. Performance budget (4K, RTX 4090 class, 60 fps = 16.6 ms)

| Item | Budget |
|---|---|
| Dig map, host, 8 trucks | 0.2 ms CPU a tick (measured 0.19 in SimTest) |
| Texture uploads | under 0.2 ms CPU, under 64 KB a frame |
| Patch draw (base pass + VSM + Lumen) | under 1.5 ms GPU |
| Flung mud (Docs/Mud.md) | under 0.5 ms GPU |
| Net | a few KB/s a busy truck; a joiner's map under 1 MB |

## 5. Order of work

1. Done: `FDigMap`, `DigWire`, `GroundSurvey`, `RutWindow` (texture window, patch placement), SimTest
   with golden data from Dead Iron.
2. Done: `FDigMap` is the truck's `IDig`; the "ruts" trace passes.
3. Written, not yet compiled: `UGroundMemorySubsystem`, `UGroundSyncComponent` (on
   `ADIPlayerController`), `ARutPatch` (textures, grid, MPC), `Tools/ue_build_ground.py` (MPC_Ground,
   MF_GroundPatchHole, M_GroundPatch). To do on the PC: compile, a two-player PIE test, the z-fighting
   fly-round.
5. `M_Ground` mud layers; `NS_WheelMud`.
6. Measure at 4K on the PC; adjust the patch size and cells.

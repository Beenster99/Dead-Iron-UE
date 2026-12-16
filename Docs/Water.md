# Water

Owner: the water thread ("Make water react to trucks"). Folders: `Source/DeadIron/Sim/Water/` (plain C++),
`Source/DeadIron/Water/` (Unreal), `SimTest/Water/`, `Tools/water/`, `Data/Water/`. The stage plan is
W0 to W5 (this page grows with each): W0 the water contract (done), W2 the reactive surface, W3 spray,
splash and sound are this thread's; W1 wading is the truck sim's, W4 marks and W5 floods and puddles the
wetness thread's.

What it is: surface water, a height field. Burns, rivers, lochs and the sea each have a surface, a depth
and a current; nothing pours into a cab or sloshes in a trailer.

## The water contract (W0)

`Sim/Water/Water.h`, namespace `DeadIronSim`, the sim's frame (metres, x east, z south, y up):

```cpp
struct WaterHere { double Surface, Depth, CurrentX, CurrentZ; };   // m, m, m/s east and south
class IWater { public: virtual bool At(double X, double Z, WaterHere& Out) const = 0; };  // false: no water
```

One question for everything that wades, floats, splashes or ripples. It never allocates (each wheel,
the body and the ripples ask it many times a step) and any flood is already in it.

### The estate's water: FEstateWater

`Sim/Water/EstateWater.h` is Dead Iron's `waterAt` (`reference/dead-iron-64766a9/src/sim/water.ts`)
over the estate's bake (`Data/Maps/Estate/features.json`):

- **Burns and rivers**: a ribbon either side of each line, half-width `width / 2 + 0.8` m (the same as
  the drawn ribbon in `Tools/map/make_terrain.py`), the surface the baked water line, linear along each
  stretch. Past the channel (`width / 2`) only where that surface stands over the ground. The nearest
  stretch decides.
- **The current**: downstream along the stretch, fastest at the middle, slack at the edges (1 - t²).
  At the middle it is Manning's `D^(2/3) S^(1/2) / n` from the stretch's depth (water minus bed) and its
  slope over 7 points, with n = 0.07 (a shallow, bouldery upland burn), clamped to 0.12..1.6 m/s; so
  the steep shallow burns race and the flat river pools drift. A spate quickens it up to 2.5 times
  (Dead Iron's `spate`), never past 3.2 m/s.
- **Lochs**: flat at their level wherever the ground is under it within their reach. **The sea**:
  wherever the ground is under sea level (0.59 m).
- **Depth** is to the terrain (`FEstateGround::SurveyHeight`), not to a bridge's deck: a wheel on a deck
  stands above the water, so it is dry.
- **Floods**: each burn has its own flood 0..1 (`SetStreamFlood(stream index in features.json, flood,
  most rise)`; `SetFlood` sets all). In flood it stands most rise x flood higher (default 0.5 m, the
  weather's `FloodRise`; the floods thread's spate gives a hill burn about 0.6 m, Saddell Water 1.2 m) and
  spreads up to 2.5 m beyond its ribbon where its banks are low. Lochs rise with the mean flood.
  `FloodVersion()` is bumped on every change.
- `Fords`: the six fords, each with the index of its burn; `StreamAt(x, z)`; `DesignCurrent(stream, point)`.

The six fords as designed and at full spate (from `SimTest/Water`):

| Ford | Depth | Current | In spate |
|---|---|---|---|
| Abhain a Chnocain (-255, -2789) | 0.22 m | 0.12 m/s | 0.72 m, 0.30 m/s |
| a burn (2625, 1213) | 0.22 m | 1.52 m/s | 0.72 m, 3.2 m/s |
| a burn (-1305, 4722) | 0.23 m | 1.60 m/s | 0.73 m, 3.2 m/s |
| Saddell Water (4979, 383) | 0.55 m | 1.13 m/s | 1.05 m, 2.8 m/s |
| Saddell Water, the yard's ford (2950, -1650) and (2941, -1648) | 0.55 m | 0.72 m/s | 1.05 m, 1.8 m/s |

### In Unreal: UDIWaterSubsystem

`Source/DeadIron/Water/DIWaterSubsystem.h`, on every machine. When the estate's ground has loaded
(`ADIEstate`) it loads `FEstateWater` over the terrain, with the weather's `FloodRise` and `FloodWiden`.
Each tick it sets every burn's flood from `ADIWeather`'s `Flood`, unless a per-burn spate model has
called `SetFloodFromWeather(false)` and sets them itself (the wetness and floods thread, W5).
`UDIWaterSubsystem::WaterOf(this)` is the `IWater*` to ask, null on levels with no water (the yard,
the proving ground). Log category `LogDIWater`: "The estate's water: N burns, N lochs, 6 fords".

## Unreal's Water plugin: the sea, the lochs and the rivers

Since December 2026 the sea (Kilbrannan Sound), the seven lochs and the two rivers (Saddell Water, Glenlussa
Water, 14 runs) are drawn by Unreal's Water plugin (Experimental in 5.8; enabled in `DeadIron.uproject`, module
`Water` in `DeadIron.Build.cs`). The 229 hill burns stay `make_terrain.py`'s shaped ribbons with
`M_EstateWater`: the plugin can't stand water on a fall or a rapid (Epic's own advice is a shaped mesh).
What the trucks and people feel doesn't change: `FEstateWater` stays the water contract; the plugin only draws.

- `Tools/water/water_bodies.py` (pure Python, called by `make_terrain.py`): from the masks and lines
  make_terrain already works out, `build/map/terrain/water_bodies.json`: the sea's outline (from its 8 m
  blocks, smoothed), each loch's outline (1 m outside its water; the ground hides the rest) and level, and
  each river run's points on the burn's own line at its water line, thinned while the surface stays within
  5 mm of the line FEstateWater interpolates, with each point's width (the ribbon's), depth and current
  (`ford_water.design_current`). `check()` asserts the 5 mm. `make_terrain.py --mesh-water` is the old way
  (sea, lochs and rivers as meshes, no bodies).
- `Tools/water/ue_build_water_bodies.py` (editor; the estate builder calls `place()`, or run it alone): a Water
  Zone over the field and far sea (tessellated only within 600 m of the camera, 2048 water info), the ocean at
  sea level, a lake per loch, a river per run with linear spline points and per-point width, depth and current
  in the spline metadata; nothing carves (there is no landscape). Actors `DIWater_*`, folder `Water/Bodies`,
  tag `DIWaterBody`, always loaded. Each body is told its zone (`join_zone`): left to itself the plugin can
  pick the zone the rebuild has just deleted, and then nothing is drawn. Each river point is drawn as wide
  as `water_bodies.drawn_width` says (make_terrain, `"drawn"` in water_bodies.json): the narrowest width from
  the channel's own to 20.48 m (`DRAWN_MOST`) whose edges, both sides, stand on ground 3 cm over the water
  and stay over it 0.5 m on out, so they end under the banks (at the channel's 8.6 m they stood in the open
  bed as a brown wall), each point as wide as its neighbours need; 20.48 m where no width does, and for a
  water_bodies.json without `"drawn"` (`RIVER_DRAWN_M`). (16 Dec: drawn 20.48 m everywhere, the river spread
  over any low ground within 10 m of its line: by the ford track, 90 m up Saddell Water from the ford, as a
  pale flat patch with straight edges where the track runs 0.4 m under the water beside it. Now a median of
  11.1 m; 21 of 1186 points still 20.48. Until 14 Dec the meshes were 20.48 m by accident: the plugin's
  default, never rebuilt after our widths were set.) Materials: instances of the plugin's own under `/Game/Water/Plugin`
  (`MI_DIWater_Sea`, `_Loch`, `_River`, and for each body `_ToSea`, `_ToLoch`, `_Far` for its transition
  and far static mesh materials) with the peat or sea absorption and scattering set by name (never "Foam
  Scattering"); the log lists every parameter each plugin material has. (14 Dec, Si-Beast probe: the
  plugin's material takes absorption as 1 / (RGB x A) per cm and scattering as RGB x A / 1000 per cm, so
  `plugin_colour` hands peat over as absorption (125, 58.8, 27.8) and scattering (0.08, 0.07, 0.06); our
  per-cm values had drawn nearly clear, turquoise water. At the ford the river draws with its ocean
  transition material, which was never coloured.) The plugin's materials have no ripple parameters, so
  the rivers hang on our own copy of them, kept by hand in `Content/Authored/Water` (Docs/Authoring.md; made by
  the 14 Dec builder's `Copy_*` code, moved there on 16 Dec and that code deleted): `M_DIWater_River` (the
  plugin's one water material with the Custom node "Dead Iron: ripples and rain rings" in front of its output:
  the ripples' slopes and foam and the rain rings, over the plugin's own waves), `MI_DIWater_RiverInst`,
  `MI_DIWater_RiverBase` and the transitions `MI_DIWater_RiverToSeaBase`, `MI_DIWater_RiverToLochBase` (the
  plugin's instances' values). The builder only hangs the tinted `MI_DIWater_River*` on them (`RIVER_AUTHORED`).
  The sea, the lochs and the far river meshes keep the plugin's. If one is missing the build logs an error and
  the rivers keep the plugin's material, without ripples (and water:ripples fails). The rain rings in it are
  `water_material.RAIN_RINGS` as it was on 14 Dec: a change there must be made in the authored material too.
- `Water/DIWaterBodies` (one per world, every machine): lifts each river and loch body to the sim's surface
  when the spate has moved it 2 cm (and redraws the water zone), hands the bodies' dynamic materials to
  the ripples, hides them for the clear-water pictures, and gives `DrawnSurface` for the test.
- `water_test.ps1` also needs "DI TEST PASS water:match": round the yard's ford, every 2 m out to 16 m, the
  drawn river and the felt water agree within 1 cm (at least 10 points). The clear-water check now picks a
  hill burn (a ribbon), never a river.
- Still to do on Si-Beast (the on-screen pass): read the plugin's 5.8 source to confirm each property
  name the builder sets (it warns with what the object does have when one doesn't fit), put the ripples and
  rain rings (`MF_DIRainRings`) into the plugin materials' normals, tune the peat colour and the sea's waves against reference
  pictures, check the shoreline waves and the underwater view, and profile the ford (build 29: 1% low 44 fps).

## The water feels the truck (W2)

### The ripples: FRippleField

`Sim/Water/RippleField.h`, plain C++: a 256 x 256 height field, 12.5 cm cells (32 m square), on the
water round the action. Each wet cell has the ripple's height and vertical speed, stepped by the
shallow-water wave equation (celerity sqrt(g depth), held between 0.35 and 1.6 m/s, so rings slow in
the shallows and bend round them), substepped for stability. Then:

- **banks**: dry cells mirror their wet neighbour, so waves reflect from them upright, losing 10% a time;
- **the current** carries everything downstream (semi-Lagrangian, bilinear): a wake trails down the burn;
- a **sponge** 12 cells deep round the edge soaks up what leaves, and the water settles back to its
  level (0.3/s) so what a drop or a bow wave heaps up drains away;
- **foam**: churned by fast vertical motion and at a mover's bow, carried by the current, fading 0.45/s.

What disturbs it: `Mover(x, z, vx, vz, radius, depth)`, a moving dipole (up ahead, down behind, pressed
a little), from which the bow wave and the V wake come of themselves (7 cm at 2 m/s in half a metre,
12 cm at 4 m/s); `Drop(x, z, radius, height)` a ring. `Place` moves the field in whole cells keeping its
ripples where they are in the world (only the newly uncovered cells are asked of the water). `Pack`
gives 4 floats a cell: height, slope x, slope z, foam.

### In Unreal: ADIWaterRipples

`Source/DeadIron/Water/DIWaterRipples.h`, one per machine that draws (spawned by `UDIWaterSubsystem`),
never replicated: every machine ripples its own water from each truck's drawn wheels (`ADITruck::Wheels`,
replicated already) and each character's feet, so it costs the network nothing. Each frame:

- the field goes on the wading wheel or player nearest the camera (within 120 m), else on the ford
  nearest the camera (within 80 m), else it is off and costs nothing; it follows in whole metres once the
  focus is 6 m from its middle;
- each wheel with 3 cm or more of water over its foot is a mover (radius 0.3 m, its speed from where
  it was last frame), each character's feet one of 0.25 m; rain drops land on it (260 a second at full rain);
- the step runs on a worker (`UE::Tasks`) while the frame draws (3 ms in CI with eight wheels; a PC is
  faster), and the next frame uploads it to a 256 x 256 RGBA16F texture;
- the water's meshes (materials `MI_Burn`, `MI_Sea`) get one dynamic instance each with `Ripples`,
  `RippleX0`, `RippleY0`, `RippleSize` and `RippleOn`. Log: `LogDIRipples` "ripples: N water meshes share
  2 dynamic materials".
- `AddDrop(at, radius, height)` for anything else that falls in (the spray, W3).

### The fords' dense water

The burns' ribbons are baked by `Tools/map/make_terrain.py` through `Tools/water/ford_water.py`: within
18 m of each ford the ribbon is cut into 25 cm squares (bilinear inside its own quads, so it is the same
surface and nothing new can z-fight; vertices within 4 cm of the ground are sunk 5 cm under it; the
check that no water triangle lies in the ground's plane still passes, 286,416 triangles). Every ribbon
vertex also carries TEXCOORD_1 = (the burn's current there as designed, m/s; the water's depth, m) and
TEXCOORD_2.x = 1 on a ford's dense stretch (0 at its end rows, so it meets the plain ribbon edge to edge),
and TEXCOORD_2.y its class for the spate (1 a burn, 2 the river; the lochs' mesh 3).

No burn or loch triangle stands steeper than about 60 degrees (`STEEP_WATER`, up-normal 0.5): where a
fall or a steep shore would stand a slab of water on end, make_terrain leaves the triangle out and the bed
shows through. A standing slab of mirror-like Single Layer Water shows the hillside behind it upside down
(build 8's "hills in the sky" near Bridge_04). The water check fails on any such triangle.

### The water's look: M_EstateWater

Built by `Tools/water/water_material.py`, called from the estate builder (`ue_build_estate.py`
`water_material`, which hands it its own names; it falls back to the map's plain water, also clear, if this fails, and logs why with the traceback). Single Layer Water:

- THE WAVES ARE TEXTURES, not sums of sines (those drew a regular diamond pattern in 0.4.0):
  `Data/Water/T_WaterNormal.png`, a tiling height field of a few thousand random waves (a power-law
  spectrum, every wavelength a whole number of times across the tile) as normals, and
  `Data/Water/T_WaterFoam.png`, foam's bubbles and lacy holes in three sizes, made by
  `Tools/water/make_water_textures.py` (no photographs; `--check` in CI: they tile, lean 4 to 20 degrees
  on average, don't repeat inside a tile, and the foam has bubbles and holes). The material imports them
  from Data/Water itself and stops (the fallback, with the reason logged) if they are missing;
- burns: the normals are sampled three times (1.9 x 1.3 m, 0.62 m turned 37 degrees, 0.23 m) and
  carried downstream at each burn's own current (TEXCOORD_1.x) along the burn's own direction, worked
  out per pixel from how UV0 changes (two phases cross-faded every 5 s, so a changing speed never
  tears the pattern); choppier the faster it runs, pools nearly a mirror, and gentle enough that the
  stones show from above (half build 20's slopes, which hid the bed: water:clear r 0.21);
- the sea and lochs: three sizes (7.5, 2.9 and 1.1 m) driven down the wind at three angles, by its
  strength;
- far off (from 15 m, by 105 m) the small waves fade to a smooth sheen and the finest go from 6 m, so
  nothing shimmers or shows a tile repeating;
- foam only on white water: lace and streaks (the foam texture, carried with the current) where a burn
  runs faster than 0.9 m/s and shallower than 30 cm, a little more in spate, and wherever the ripples
  churn it (build 8 foamed half the burn: from 0.45 m/s and the whole flood); the lit surface is only
  ever the foam, creamy over peat, whiter at sea (blending the water's brown into thin foam drew orange
  flakes in build 8);
- rain rings (`MPC_Weather` Rain) everywhere on the water: three layers of 40 cm cells, each drop a ring of
  two or three crests 2.2 cm apart running out to about 13 cm in a second, to 60 m off; slow water calms in rain so they read, more drops the harder it rains,
  drifting down a burn with its current, slope up to 0.45 so they read through a burn's chop (build 30: the
  old single 1.2 cm crest at 0.08, gone past 30 m, was lost in it, so only the ruts' puddles showed rings). The block is
  `RAIN_RINGS` in water_material.py, also built as `MF_DIRainRings` (inputs P m, Time, Rain, Flow m/s;
  output the slope) for the Water plugin's materials;
- the ripples' slopes bend the normals everywhere in the field; on the fords' dense stretches their
  height lifts the surface (scaled down in the last 12 cm of depth);
- the spate lifts each water by its own class (TEXCOORD_2.y, baked by `make_terrain.py`: 1 a burn, 2 the
  river, 3 a loch, 0 the sea), from `MPC_Ground` Spate (the burns' and river's rise, written each frame by
  the wetness thread's `UDIWetSubsystem`, Docs/Wet.md); a loch takes the mean of the two. Built before
  MPC_Ground has Spate, it follows `MPC_Weather` FloodRise, and its log line says which. Only where the
  water has depth (its edges on the banks stay put, over the first 10 cm of depth): lifted whole, the
  ribbon stood proud of low banks in build 8's rain;
- clear: only the foam is a lit surface (Single Layer Water's Opacity pin is the foam; unwired it is 1,
  which drew the burns as an opaque painted ribbon in 0.3.0-b5); the rest is the water itself, so the
  stony bed shows through; no foam line along the banks, and the glint fades where the depth
  (TEXCOORD_1.y) runs out at the edges, so the banks are soft;
- peat brown: the burns' absorption (0.8, 1.7, 3.6 per m, red, green, blue; handed to Single Layer Water
  per centimetre, times 0.01, as it takes them: given per metre, build 9's 30 cm burn drew solid dark brown) with next to no scattering,
  and that grey (0.008, 0.007, 0.006), make shallow water clear amber over the gravel and deep pools whisky brown to
  near black, from the real depth behind the surface; the sea absorbs red first (0.45, 0.09, 0.07);
- a real water's reflection: specular 0.255 (water's 2% straight on, rising to a mirror at a low angle),
  roughness 0.035 (0.085 in rain), the foam matt.

## Spray, splash and drips (W3)

### The spray: FWaterSpray

`Sim/Water/Spray.h`, plain C++17, after Dead Iron's `view/waterSpray.ts` (the PC's look) and built the
way thrown mud is: drawing only, nothing is felt, and every machine throws its own from what it already
draws of each wheel and player, so nothing more goes over the network. A pool of 2,400 drops (2 to 7.5 cm)
and 220 mist puffs (20 cm growing to 1.2 m):

- `Wheel`: a tyre turning through water throws drops off its tread up and back, more and higher the
  faster she goes and the deeper it runs, more again when it spins, with a fan of mist;
- `Plunge`: a wheel or a body arriving in water faster than 1 m/s bursts a crown of drops and a cloud;
- `Bow`: a bow wave over 12 cm breaks white, sheets of drops forward and out to each side;
- `Drip`: water running off her for 20 s after she comes out, falling straight down from under her;
- `Step`: drops fly under gravity and air drag; one falling back on water is gone with a ring on the
  ripples (`OnLand`), one landing on the ground is just gone.

### In Unreal: ADIWaterSpray

`Water/DIWaterSpray.h`, one per machine that draws (spawned by `UDIWaterSubsystem`, never replicated).
Each frame it asks the water (`IWater`) how deep every truck's wheels run and every player's legs stand,
throws spray from that, takes the bow wave's height from the ripples just ahead of her front wheels, and
draws two instanced meshes: drops as streaks (a cube stretched along 35 ms of its own flight) and mist
as soft puffs (a sphere, its age in per-instance custom data). Two draw calls, none when nothing flies.
Materials `/Game/Water/M_WaterDrop` and `M_WaterMist` are built by `Tools/water/ue_build_water.py`
(run it in the editor; it ends "[DeadIron] water assets PASS"); without them the spray is drawn grey
and the log says so.

### The water's sounds: WaterVoice and ADIWaterSound

Computed as Dead Iron computes them (`Sim/Water/WaterVoice.h`, after its `audio/natureProcessor.js`
burn and `audio/truckAudio.ts` water and plunge): no recordings.

- the burn: bubbles, each ringing at a note set by its size and dying in hundredths of a second (a
  third of them rising as they come up), dozens a second and more the swifter; in spate bigger ones and
  the bed's low roar; past 45 m only their wash. One voice per machine, placed at the nearest burn's
  edge to the listener (looked for 4 times a second), as loud as Dead Iron's `burnLevel` (gone at 140 m),
  at the world's volume (Settings, Sound, Ambience: its name has `DIWaterAmbience`);
- a truck in water: a band of noise round her wheels, louder and brighter with Dead Iron's swash (the
  sum over her wheels of depth x speed); a wheel running in faster than 1 m/s plunges (a 240 Hz thump
  and a 1500 Hz crash of spray);
- a player wading: the same, quieter, from their legs; a plunge jumping in.

`Water/DIWaterSound.h`: one per machine, spawned by `UDIWaterSubsystem`, never replicated; each truck's
or player's voice starts as they go in and stops 2 s after they come out.

## Tests

`SimTest/Water` (`water_test`): the water loads; each of the six fords has 8 cm to 1.2 m of water
running 0.1 to 1.6 m/s, half a metre deeper and much faster in spate; the current runs downhill; one
burn in flood leaves the others alone; the yard and quarry are dry, the sea and lochs are water; a
question takes well under 5 us (0.2 us in CI).

`SimTest/Water` (`ripple_test`): still water stays still; a drop's ring runs at the water's celerity,
is round and dies away; rings run slower in 3 cm; a bank 1.5 m away sends the wave back; a wheel at
2 m/s throws a 3 to 15 cm bow wave, a wake behind (5 times the water beside her) and foam at the bow,
bigger at 4 m/s; the current carries a ring 2 m in 2 s at 1 m/s; moving the field keeps the ripples in
place; a frame (eight wheels, a current, packed) under 4 ms.

`SimTest/Water` (`spray_test`): nothing flies until something throws; a wheel at speed throws drops up
and back, more when faster, deeper or spinning; a still wheel throws none; a plunge bursts a crown and a
cloud, a slow arrival none; a small bow wave stays unbroken; drips fall straight down; drops fall back,
ring the water and are gone; the pool never overflows.

`SimTest/Water` (`water_voice_test`): a burn is silent when off, louder the swifter and louder and deeper
in spate, its single bubbles lost from far off; the wash round her wheels is silent out of the water and
louder and brighter the harder she goes through it; a plunge thumps, a gentle one quieter, gone in 0.6 s;
a burn in spate and four trucks' wash take under 60 ms of the audio thread a second (12 ms in CI).

On the PC: `Tools\water_test.ps1 -Editor <UnrealEditor.exe>` (`-DIWaterTest`, `Water/DIWaterTest.h`), alone
on the estate: first "DI TEST PASS water:clear": a plain burn near the yard, 15 to 60 cm deep, seen
from 2.5 m above at a dry midday with its water hidden and then shown (`water_burn_bed.png`,
`water_burn_clear.png`); it passes when the bed's pattern shows through the water (their brightness
correlates 0.45 or more, compared in 12 x 12 pixel squares, since real water bends the bed's picture by
a few pixels through its waves: build 17 read 0.33 pixel by pixel) and the water tints it (the pixels are the screenshot's own, taken with the capture
hooked, not the viewport's read-back, which is black on some machines). From the same two pictures,
"DI TEST PASS water:surface": what the water adds over the bed, less its broad changes, has small waves
in it (the mean size of its Laplacian 0.6 of 255 or more: a flat sheet fails) and doesn't repeat (its
autocorrelation at shifts of 12 to 60 pixels stays under 0.8: the old diamonds would fail). Then
`water_burn_look.png`: the same burn from 9 m upstream at a player's height, for the record. Then a Ranger is made healthy, started 18 m short of the yard's ford and driven through it in
first, steered along the way (it bends nearly a right angle at the ford, so how far past the ford she is
goes by whichever leg she is nearer: build 17 steered for the far side from the start and skirted it; held up 20 s, she takes low range, 4WD and the diff
lock), saying every 5 s what she is doing; the player watches from the bank. "DI TEST PASS water:ripples" when the drawn river has the ripples in its material, on, over the ford, they are seen in the picture (16 Dec: three captures of the player's view mid-ford with the world held still (time dilation 0.0001, 12 frames between them for the anti-aliasing to settle), with the ripples, without them, with them again; in a window on her, at least 3% of the pixels must change by more than 6 of 255 with the ripples, 5 points more than change between the two with them, and the mean change 2.5 times theirs; running, the heavy rain alone changed 65% of the pixels between frames; `water_ford_ripples_on.png` and `_off.png`; Tools/water_test.ps1 also wants both pictures from this run), and a bow wave
(1.5 cm or more) stood at her wheels; "DI TEST PASS water:spray" when 40 or more drops flew at once; "DI TEST PASS water:sound" when the ford's burn was heard and the wash rose round her wheels; screenshots `Saved/Screenshots/.../water_ford_mid.png` and
`water_ford_wake.png`; "DI TEST PASS water:perf" when the 1% low (the slowest 1% of frames, from
every frame within 10 m of the ford driving through plus 20 s watching it, in heavy rain, vsync and the
frame cap off) is 60 fps or better at 1440p: the person's rule is 60 at the least in the worst place; it ends "WATER TEST: PASS". It rides with the stage-end PC run.

**Drawing (8 Dec 2026):** now the hand-authored Niagara system `NS_DIWheelSpray` (spray and splashes) (Docs/WorkshopFx.md); the instanced-mesh drawing described above is gone.

The lighting check (Docs/Lighting.md) runs it at night with the ranger's headlamps on: `-DIWaterTestClock=23 -DIWaterTestWeather=fog` (any hour and weather preset; with a clock given her headlamps are on).

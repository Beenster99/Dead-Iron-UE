# The estate map

Owner: the map thread. Tools in `Tools/map/`, data in `Data/Maps/Estate/`, plain C++ in
`Source/DeadIron/Sim/Map/`, tests in `SimTest/Map/`.

## The place

A 10 km square of Kintyre behind Saddell, on Scotland's 50 cm LiDAR survey: British National Grid
e 169000 to 179000, n 627000 to 637000. It takes in the whole of Dead Iron's own Saddell field (its
south-east corner, with the shore of Kilbrannan Sound), the spine of the peninsula up to Beinn an
Tuirc (454 m), Glen Saddell and Saddell Water, and the plantations and open hill down the west side.

| Place | Where (BNG) | What |
| --- | --- | --- |
| The yard (hub) | 177060, 633870 | Glen Saddell's farm by Saddell Water, on the glen road; a level pad 34 m across |
| The bridge | 176797, 633878 | The glen road's bridge over Saddell Water, 260 m west of the yard |
| The ford | 176950, 633650 | The ford track: out of the yard, south through Saddell Water into the forest |
| The quarry | 173564, 630435 | Where OpenStreetMap maps one, on Sgreadan Hill's flank |
| The shieling | 171524, 630469 | Where OpenStreetMap maps ruins, on the west side |
| Peat bog | the high flats | 4.9 km² in patches on open hill above 120 m flatter than 1 in 14 |
| Forestry | 39 km² | From OpenStreetMap's forest compartments |

Numbers: 118 km of forestry and hill track and 23 km of road graded into the hill, 243 burns and
rivers cut in, 6 fords, 11 bridges, 59 culverts (a small burn under a track).

## Making it

```
python3 -I Tools/map/fetch_lidar.py    # once: 100 tiles (1.7 GB) into build/map/lidar, reduced to 1 m
python3 -I Tools/map/fetch_osm.py      # once: OpenStreetMap into build/map/osm
python3 -I Tools/map/build_ground.py   # about 4 minutes: writes Data/Maps/Estate
```

Numpy and Pillow only. Every number is in `Tools/map/estate.json`. The result is deterministic. Pictures
of it land in `build/map/preview/` (classes, softness, relief).

What `build_ground.py` does, in order (it is Dead Iron's `tools/terrain/build.py` grown to 10 km):

1. Heights: each 2 m point the mean of the survey within a metre of it. Where the survey has no return
   (open water): the sea if it is big or touches the edge (its bed falls away from the shore), else a
   loch (its bed 2 m under its rim).
2. Land cover from OpenStreetMap's areas: forest, wood and scrub, heath, wetland, quarries, beaches.
3. Burns and rivers: along each mapped line, the lowest ground within 3 m, never rising downstream; the
   bed cut under it (35 cm for a burn, 80 cm for a river) and the banks blended out.
4. Tracks and roads: mapped pieces joined end to end (so a track runs over its bridge), moved onto the
   track the survey shows (Dead Iron's line snap: up to 8 m, 1.5 m typical), smoothed along their
   length and levelled across, blended into the hill over their shoulders. Over a burn a track is an
   embankment with a culvert under it, unless:
   - a bridge is mapped there, or a road crosses a river: a **bridge**. The terrain stays whole: the
     burn's channel runs on under the bridge, the way's ramps rise to the deck at each end (aimed
     1.2 m over the water), and the deck is its own mesh. The deck (in `features.json`: middle,
     direction, span, width, the heights at its two ends) is what trucks drive on there. The
     terrain cells under it are marked `bridge`;
   - a track crosses a river or a burn over 1.5 km long: a **ford** (the burn cut through the track,
     its banks eased to 9 m each side).
5. Sites: the yard levelled, the shieling's floor eased into its hillside.
6. Softness: Dead Iron's lie-of-the-land model (firm on slopes, soft on flats and in hollows); peat bog
   on the high flats (0.82); rushes in wet dips; the forest floor at least 0.34; tracks 0.04, roads
   0.02, the yard 0.03, fords' approaches 0.4. Pasture on the low gentle glen floors, crags where the
   open hill is steeper than 1 in 1.

## Data/Maps/Estate

- `estate_ground.json`: the field's sizes and frame, the base height, sea level, the ground classes
  (each with the truck sim's surface and whether it is under trees) and credits.
- `Ground/g_<i>_<j>.bin`: the 2 m grid in 1 km chunks, 501 x 501 points each, edges shared. Chunk
  (i, j) is i km east and j km south of the north-west corner. Format **DIG2**:
  - `"DIG2"`, u16 cols, u16 rows (little-endian);
  - heights in cm above `baseHeight`, each written as its difference from the plane through the three
    points before it (west + north - north-west; the west one on the first row, the north one in the
    first column), mod 65536: all the low bytes, then all the high bytes;
  - softness, 0..255 for 0..1, each as its difference from the point to its west (mod 256);
  - the class, one byte each.
  Rows run north to south, points west to east. 36 MB compressed for the whole field.
- `features.json`: what lies on the ground, in sim metres: the ways (line, heights, width, kind),
  the burns (line, water and bed heights, width), lochs, fords, bridges (deck height, span, width),
  culverts, the sites, and where the truck starts.

Ground classes: 0 grass, 1 moor, 2 peat, 3 forest, 4 wood, 5 track, 6 road, 7 yard, 8 rock, 9 burn
bed, 10 shore, 11 seabed, 12 rush, 13 mud, 14 bridge (left out of the terrain mesh), 15 ruin.

- `Types/` (optional): the ground types, what every 2 m of open country is (pasture, tussock, heather, bog,
  bracken, boulder, crag, burn, plantation, clear-fell, broadleaf, shore), made from the lie of the land by
  `Tools/map/ground_types.py`; the plants, rocks, the ground's colours and what a tyre feels follow them.
  Docs/GroundTypes.md.

## Frames

The sim's (Dead Iron's): metres, x east and z **south** of the field's middle (BNG 174000, 632000),
y up in metres above Ordnance Datum. Grid point (i, j) is at x = -5000 + 2i, z = -5000 + 2j.
Unreal: (100 x, 100 z, 100 y) cm, so Unreal +X is east and +Y is south.

## The ground contract

`DeadIronSim::FEstateGround` (`Sim/Map/EstateGround.h`) is the truck sim's `ITerrain`; the rut patch's
`IGroundSurvey` is `FEstateSurvey`, a view of it. The survey's height is exactly `FGridSurvey`'s: the
2 m grid, each cell split from its (+x, -z) corner to its (-x, +z) corner, linear on each triangle
(SimTest checks it at 20,000 points). The terrain meshes are built from the same points with the same
split, so what is drawn and what the ruts are cut from are one surface. The trucks read the same,
plus the bridges' decks (hard, softness 0, so no ruts on them). More than a metre off the field the
height is `NoGround` (-10001), the truck actor's "nothing here".

`Softness` is the map's softness with the weather on it: `SetWetness({open, forest})` and Dead Iron's
`wetSoftness` (rain softens grass and earth, half as much on gravel, not tarmac; dry weather firms).

## The level

The meshes and the level are made from `Data/Maps/Estate` (nothing under `/Content` is committed):

```
python3 -I Tools/map/fetch_far.py        # once: the far hills' heights (Copernicus GLO-30, 11 MB)
python3 -I Tools/map/fetch_textures.py   # once: the ground's scans (ambientCG, CC0) into build/map/textures
python3 -I Tools/map/make_terrain.py     # about a minute: build/map/terrain (1.6 GB of glb)
python3 -I Tools/map/make_sites.py       # (committed output) Data/Maps/Estate/sites.json, obstacles_sites.json
UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\Tools\env\ue_import_env.py"
UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\Tools\ue_build_ground.py"
UnrealEditor-Cmd DeadIron.uproject -ExecutePythonScript="<repo>\Tools\map\ue_build_estate.py"
UnrealEditor-Cmd DeadIron.uproject /Game/Maps/Estate -run=WorldPartitionBuilderCommandlet -Builder=WorldPartitionHLODsBuilder -AllowCommandletRendering
```

(Don't run `Tools/ue_build_ground.py` after `ue_build_estate.py`: the estate builder runs it itself, before
it builds `M_EstateGround`. The ground script makes `MF_GroundRuts` afresh, and run afterwards it leaves the
ground's material calling a deleted function: base colour 0 and roughness 0, black glossy ground that shows
the sky as a pale grey-white sheet (0.4.0 build 7). Tools/shed/ue_shed.py goes after both the estate and the
baked map.)

(The weather's `Tools/ue_build_weather.py`, when there, goes before `ue_build_estate.py`: the ground and
water read its `/Game/Weather/MPC_Weather`.)

`make_terrain.py` writes:

| File | What | In the level |
| --- | --- | --- |
| `T_<i>_<j>.glb` (400) | the field in 500 m tiles, every 2 m point, split as the contract says, 3 m skirts; layer weights in COLOR_0 (grass, heather, peat, forest floor), TEXCOORD_1 (gravel, rock), TEXCOORD_2 (tarmac, stones) | Nanite, its fallback kept whole so the collision is the survey itself; streamed by World Partition, drawn beyond the streaming range by an instancing HLOD (the same meshes, no collision); tagged `DIEstateGround` |
| `Far_<NW,NE,SW,SE>.glb` | the hills out to 25 km (Arran, Gigha, Kintyre) at 50 m, a hole for the field, its inner edge 0.5 m under the field's edge | Nanite, no collision, always loaded |
| `Far_Field_<NW,NE,SW,SE>.glb` | the whole field again at 10 m, each point the lowest of the survey in the four 10 m blocks round it, sunk 0.5 m (4.5 m round the shed's pit), so it lies wholly under the survey (`check_under` asserts it at every 2 m point) | `M_EstateFieldFar`: the ground's own look from the weight pictures, drawn everywhere, so wherever a tile isn't streamed in there is still ground, never sky; Nanite, no collision, always loaded. (0.2.0 showed sky through the hills where tiles weren't streamed in; until 0.10.0 this copy was allowed 2 m over the survey and hidden within 600 m of the camera instead, which left holes near the players and smooth blotches through the tiles on steep ground beyond 600 m.) |
| `Weights_A.png`, `Weights_B.png` | the eight layer weights over the field (A: layers 0-3, B: 4-7, RGBA, 4096 px, row 0 north) | `T_EstateWeights_A/B`, linear BC7; the ground material reads its weights from these by world position (0.2.0's tiles lost their vertex colours on import and drew no layers) |
| `Bridge_<n>.glb` | deck slab 2 cm proud of its ramps, abutments, parapets; a band of mud (slot `BridgeMud`) along the parapets' foot and up to the burn's spate line on the abutments | Nanite, collision; `M_EstateStone` (old concrete, world-planar: ambientCG Concrete032 walls, Concrete035 deck) and `M_EstateBridgeMud` (Ground051) |
| `Water_*.glb` | the hill burns as ribbons on their water line (by 2.5 km square); with `--mesh-water` also the rivers, the sea in the field (8 m grid), the lochs and the sea round the field | single layer water, no collision, always loaded |
| `water_bodies.json` | the sea, lochs and rivers for Unreal's Water plugin (Tools/water/water_bodies.py) | `ue_build_water_bodies.py`: ocean, lakes, rivers (Docs/Water.md) |

The water's edges are sunk 5 cm under the lowest ground beside them, so the banks cut across the water
rather than lying in its plane; a burn stops 2 points into the water it joins, 3 cm under it.
`check_water()` asserts no water triangle lies within 2 cm of the ground at its corners and middle.

`ue_build_estate.py` makes:

- `M_EstateGround`: the eight scanned layers (`Tools/map/textures.json`, a Megascans surface from Fab
  first where the project has it) blended by the weight pictures (by world position; the tiles' vertex weights only without them), on screen every frame, and also
  written into `RVT_EstateGround`, a runtime virtual texture over the field, which nothing reads now. (0.1.0 drew the screen from that texture, and on Si-Beast under UE 5.8 the ground
  near the camera came out black, so the screen no longer depends on it. 0.2.0 then drew it a flat
  blue-grey: no scans had been fetched on that PC. The builder now fetches any missing scans itself,
  logs "ground weights:" for the first tile (its vertex colours and UV channels, which carry the
  weights), and a pixel with no weight at all draws the grass layer rather than black.) It is darkened and glossed
  by the weather's `Wetness` (only the bare layers, gravel, rock, tarmac and stones, go glossy; grass, moor, bog and forest floor just darken), through the ruts' `MF_GroundRuts` (`RutTex`, Painted 1) and `MF_GroundPatchHole`.
  `ADIEstate` shares one instance of it among the tiles as World Partition streams them in, and hands
  it to `UGroundMemorySubsystem::AddGroundMaterial`.
- `MF_GroundSurface`: the ground's BaseColor and Roughness at any world point, worked out as
  `M_EstateGround` works them (the same layers, weight pictures and wetness: `ground_look()`). The rut
  patch's material draws it under its ruts, so patch and ground match at the rim. (Until 0.3.0 it read
  the virtual texture, whose pages came back unwritten in the packaged game: the patch round a truck
  drew black and mirror-like polygons.)
- `M_EstateWater` (`MI_Burn`, `MI_Sea`): single layer water with travelling waves, peat-brown in the
  burns; the burns rise with the weather's `FloodRise`.
- The level `/Game/Maps/Estate` (World Partition): the tiles, the far hills, the bridges, the water, the
  sites (`ue_estate_sites.py`), `ADIEstate`, `ADIWeather` (when compiled), the trees and ground plants (`ue_foliage.py`, when there), a sun tagged `DISun`, sky
  atmosphere, sky light, clouds, height fog, an unbound post process, eight player starts on the floor
  of the yard's shed (the Yard map's barn, built there by Tools/shed: Docs/Shed.md), a TargetPoint tagged `DITruckBay`
  inside it where what the noticeboard orders stands, nose out of its open front (Docs/Spawn.md); both
  as on the Yard map, in the shed's frame. And the title's camera over the yard.

### The sites

`make_sites.py` dresses the yard, the quarry, the shieling and the fords with the environment set's
models (`Data/Env`, `Docs/env.md`) and writes where each goes (`sites.json`) and the solid parts as
circles for the truck sim (`obstacles_sites.json`; `FEstateGround` reads every `obstacles*.json`, so
the trees' file sits beside it). The trucks drive on the sim's ground, not Unreal's collision: a wall
that isn't an obstacle there is one they pass through.

- The yard: a lonely shed, as in Dead Iron (the person, 2026-11-28): only the Yard map's barn the players
  start in (the person: "the shed which is used in the yard map is all we need in the estate map"). Here
  it's only a spot (`shed.yard_barn`, set `Shed`; `ue_estate_sites.py` skips it) and its three walls as
  obstacle circles; the shed area builds and fits it out (Docs/Shed.md). Nothing else stands on the
  levelled yard; the way out stays clear.
- The quarry: rock faces along its steepest ground, scree under them, gritstone blocks, boulders and
  stone heaps on its floor, a loader tractor.
- The shieling: the broken dykes of a 7 x 4.5 m room, door to the south, stones fallen about it.
- The fords: stream gravel across each ford's bed.

Buildings stand with their floor 5 cm over the levelled yard and their walls running down into it;
loose things stand 1 cm proud and settle.

## The ground's colours

Every ground layer (`Tools/map/textures.json`: grass, moor, peat and mud, forest floor, gravel, rock, tarmac,
stones; and the far hills) has an `albedo`: its mean colour on screen, linear RGB, before light. The ground's
material divides each scan by its own average (its smallest mip, read in the shader) and multiplies by the
albedo (`ue_build_estate.py` `ground_layers`, `Graph.calibrated`), so a layer is the same brightness and hue
whichever scan or Megascans surface paints it: on the estate's tiles, its field copy, its far hills
(`M_EstateFar` takes its colours from the same albedos), the rut patch's `MF_GroundSurface`, and every baked map
(`M_BakedGround`). 0.9.0 drew its moor at 5% and its bog at 3% from a dark grass scan (a near black hillside,
navy through the haze) and the forest floor as a bright orange soil.

The vegetated layers (grass, moor, peat, forest floor) are matt as well: each has a `rough` range [lo, hi] the
scan's roughness is laid into (lo + (hi - lo) x scan; grass 0.82 to 0.96, moor 0.84 to 0.97, peat 0.72 to 0.92,
forest floor 0.82 to 0.96), and the rain takes grass and moor down to 0.8 at most (bare ground to 0.35). Build 23's
grass was painted from a wet grass Megascans scan at the scan's own roughness: it shone, mirrored the tree line,
and the hills read pale as sand at a low angle.

`Tools/map/check_ground_look.py` keeps every albedo in a real ground's range (6% to 30% bright, red at most
1.35 x green), every scan within 8 x of its albedo, and every vegetated layer's `rough` range at 0.7 or more. CI's Map baker job runs it; the estate builder stops
("GROUND LOOK FAILED") before it builds a material if it fails; every bake runs it.

| Layer | Albedo (linear) | Bright |
| --- | --- | --- |
| grass | 0.105 0.140 0.045 | 13% |
| moor (heather, molinia) | 0.120 0.105 0.060 | 10% |
| peat and mud | 0.090 0.078 0.048 | 8% |
| forest floor (needles) | 0.095 0.075 0.050 | 8% |
| gravel | 0.160 0.155 0.135 | 16% |
| rock (lichened schist; 17% until 9 Dec read as pale blotches on the crags) | 0.120 0.115 0.105 | 12% |
| tarmac | 0.075 0.075 0.075 | 8% |
| burn stones, shore | 0.110 0.105 0.090 | 11% |

### Edges and swathes (9 Dec)

A layer's albedo is the middle of its range, not the whole of it. `make_terrain.py` `layer_weights` lets the
natural ground (grass, moor, bog, forest floor, crags) grow into its neighbours over an ecotone some 10 to 20 m
wide, its edge pushed in and out by noise (`ECOTONE`, `ECOTONE_NOISE`); tracks, roads, the yard and burn beds keep
their 4 m edges. `macro_map` writes `Macro.png` over the field (2048 px, linear RGBA: lightness, heather,
dead bracken, wetness, from the ground's own shape: knolls and ridges dry and heathery, hollows and high flats
wet, bracken on well-drained slopes under 250 m), and the ground's material (`ue_build_estate.py` `MACRO`)
tints by it: moor russet-brown under heather, rust under bracken, straw in the wet; pasture greener in its wet
hollows, yellower on dry knolls; every natural layer lighter or darker in big swathes. Until 9 Dec every class
edge was a ruled 4 m line and every layer one colour: from the yard the hill across the glen was flat tan with a
straight line to a felled compartment's dark floor and pale crag patches.

## The ground view check

`Tools/ground_view_test.ps1` (in `package.ps1`'s gate) plays the Estate, and the Baked level drawing the
estate's pack (`/Game/Maps/Baked?DIMap=estate`), with `-DIGroundViewTest`. `ADIGroundViewTest`
(`Source/DeadIron/Map`) waits for the map and 20 s of streaming, stands a scene capture 18 m over the player
and looks round in eight directions, 6 degrees down, taking each view's scene depth and base colour. Its judge,
`Sim/Map/GroundView` (SimTest `ground_view_test`), ray-marches the sim's own ground for every second pixel:

- a **hole**: the ray meets the ground, but the picture is drawn 1.5 x and 300 m further off or more (the sky,
  or ground far behind, seen through it). More than 0.3% of the ground's pixels fails the view;
- the **colour** of the pixels drawn where the ground is (within 4% and 3 m), after dividing out the weather's
  darkening (`MPC_Weather` Wetness): on average 6% to 30% bright, at most 10% near black (under 2.5%), red at
  most 1.35 x green.

Each picture is taken twice and the first thrown away, with no rendering state kept between pictures: a
view's first picture after the camera turns can leave out ground the last heading saw hidden behind a hill
(occlusion culling's lag), holes that aren't (0.11.0 b19's Baked:135). SimTest `ground_view_test` also draws
the Baked level's ground as `ADIBakedGround` builds it (chunks at their steps, bridge cells and decks) from the
estate's start and looks round as the game does: at most 3 hole pixels a heading (crests drawn coarser).

It logs `[DeadIron] groundview` lines (rays, holes and where they are, mean colour) and `DI TEST PASS/FAILED groundview:<map>:<heading>`,
then `DI TEST PASS groundview`, and saves each view (base colour, holes magenta) in `Saved/GroundView`.

Bakes: `Tools/mapbaker/check_pack_ground.py` runs in every bake after the ground is shaped (no missing or
"no ground" point, no pit or spike over 3 m, the colours above) and the bake fails if it doesn't pass. The
chunks a baked map is drawn in hang skirts that reach under any neighbour (Sim/Map/GroundMesher, below), checked
on every chunk edge by SimTest `ground_mesher_test` (the estate) and `baked_pack_check` (CI's test bake).

## Map packs

Every map is a **pack**: one folder holding everything the map is, with a `map.json` saying what it is
(`Source/DeadIron/Sim/Map/MapPack.h` lists its fields). The estate's is `Data/Maps/Estate` (id `estate`,
drawn in `/Game/Maps/Estate`). Maps players bake in the game (the map baker, built in stages M0 to M5 by
the "map baker" thread) are packs in `Saved/Maps/<id>`, all drawn in the one level `/Game/Maps/Baked`
from the pack at load.

Nothing in the game names a map's folder any more: `FDIMaps` (`Source/DeadIron/Map/DIMaps.h`) finds the
packs and says which is the current world's, and the ground (`ADIEstate::DataDir`), the water, the trees
(`TreesDir` "Trees"), the ground plants (`FoliageDir` "Foliage") and the job director read from it. Files a
map uses that live elsewhere in the project are named in `map.json` "extra": the estate's `landmarks`
(Data/Director/landmarks.json), and its winch `posts` and recovery `jobs` (Data/Recovery/estate_*.json).
A map without them has none. The Host game list is the packs with `"offered": true`.

What a pack must hold (`MapPack::Check`): `estate_ground.json`, `Ground/g_*.bin`, `features.json`. Trees
(`Trees/`) and plants (`Foliage/`) are optional. `MapPack::Fingerprint` is 16 hex digits over every file
but `map.json`: two machines with the same fingerprint have the same map (the hosting checks a map sent to
a joining player by it). SimTest `map_pack_test` reads every pack under `Data/Maps`.

## Drawing a baked map

A packaged game can't make Nanite meshes or World Partition cells, so a baked map isn't drawn from cooked
tiles like the estate. Every baked map plays in one level, `/Game/Maps/Baked` (built by
`Tools/mapbaker/ue_build_baked.py` after the estate's builders), and `ADIBakedGround`
(`Source/DeadIron/MapBaker`) builds it from the pack while the game loads:

- the ground in 250 m chunks (`Sim/Map/GroundMesher`, worker threads), every 2 m point within 400 m of a
  player and halving with each doubling of the distance, down to every 16th point (32 m), each chunk with a
  skirt so mixed detail shows no cracks: each skirt point hangs down to the lowest survey point within 16
  along its edge, under any neighbour's edge at any step (0.9.0's 1.5 x step skirts left gaps of up to 6.5 m on
  burn banks and crags: holes in the hills). At full detail a chunk is the ground contract itself (SimTest
  `ground_mesher_test` checks 20,000 points against `SurveyHeight`). Only full-detail chunks collide. A chunk
  keeps its detail until it is 40 m past the boundary (`GroundStepKeep`, `KeepMetres`: a camera swinging round
  its player on a boundary had chunks rebuilt back and forth), and only chunks within 3.2 km cast shadows
  (`ShadowMetres`): 0.9.0's `baked:perf` had a 1% low of 54.5 fps. The test logs what its slowest frames
  waited on (game, render, GPU) and how many chunks were redrawn while it measured;
- its look: `M_BakedGround`, the estate's ground material with its weight pictures and the field's corner
  and size as parameters (`WeightsA`, `WeightsB`, `FieldX0`, `FieldZ0`, `FieldSize`); the pictures are built
  from the map's classes as `make_terrain.py` builds the estate's. The chunks are tagged `DIEstateGround`
  and share `ADIEstate`'s material instance (`AdoptTerrain`), so the ruts and the wetness work as on the estate;
- the bridges' decks as stone slabs with parapets, and the water once `UDIWaterSubsystem` has the map's:
  burns as ribbons on their water line, lochs, the sea round the field;
- the trees and plants: the same `ADIFoliage` and `ADIFoliageCover`, reading the pack.

**The yard rig.** The level's player starts, truck bay and title camera are placed round the estate's
yard (its `features.json` start and `sites.yard`) and tagged `DIYardRig`. A baked pack stays centred on its
field; at load (`ADIBakedGround::PostInitializeComponents`, before anyone is placed) the rig is carried to
the pack's own yard: the same offsets from the yard's middle, turned with its way out, at its height
(`Sim/Map/YardRig`, SimTest `yard_rig_test`). The shed is not yet in the baked level
(it comes with the shed's builder learning a second level).

The PC's check: `Tools/mapbaker/baked_test.ps1` runs `/Game/Maps/Baked -DIBakedTest=estate`, the estate's
own pack drawn this way: `baked:ready`, `baked:match` (2,000 traces within 300 m of the yard land on the
sim's ground to 2 cm) and `baked:perf` (the 1% low at least 60 fps), and `Saved/Screenshots/baked_yard.png`.

## Licences

Ground: Scottish Government LiDAR for Scotland (national programme, 50 cm DTM), Open Government
Licence v3.0. The far hills: Copernicus DEM GLO-30 (ESA), free to use with credit. Ground textures:
ambientCG, CC0. Tracks, roads, burns, woods: (c) OpenStreetMap contributors, ODbL 1.0. Neither the
survey nor the map data is committed; what is committed is our own grid made from them, credited in
`CREDITS.md` and in `estate_ground.json`.

# The map baker

Players bake a real square of Britain into a Dead Iron map, host it, and their friends' games fetch it.
The design (stages M0 to M5) is in the map baker PDF the project keeps beside the plan; this page is how
the parts in the repository fit.

| Part | Where | Stage |
| --- | --- | --- |
| Map packs: one map-file format the whole game reads | `Sim/Map/MapPack`, `Map/DIMaps`, Docs/Map.md "Map packs" | M0 |
| Drawing a baked map at load (ground chunks, water, layer weights) | `Sim/Map/GroundMesher`, `MapBaker/DIBakedGround`, `/Game/Maps/Baked`, Docs/Map.md "Drawing a baked map" | M1 |
| The bake: real data to a pack | `Tools/mapbaker/bake.py` | M2 |
| The Make a Map menu, map files, the game's Python | `MapBaker/DIMapBakeJob`, `UI/DIMenus` (Make a Map pages), `Tools/mapbaker/mapfile.py`, `Tools/release/package.ps1` | M3 |
| Hosting: joiners fetch the host's map | `Sim/Map/MapTransfer`, `MapBaker/DIMapTransfer`, `MapBaker/DIBakedGround` (replicated map) | M4 |
| Picking the place on a map | `UI/SDIMapPicker`, `Sim/Map/MapPicker` (SimTest map_picker_test) | after M5 |
| The shed on a baked map, the tree regions | `Data/Shed/layout.json` (`baked`), `Tools/shed/ue_shed.py`, `Tools/map/make_trees.py` (`region_of`) | M5 |

## A bake

    python -I Tools/mapbaker/bake.py --name "My Grampians" --lat 57.0 --lon -3.4 --size 6000 --shorten 0.75

The game will run this from the Make a map menu with the Python it ships with. Progress comes out as
`BAKE STEPS <name>|<name>|...` once, then
`BAKE <percent> [<step>/<steps> <step percent>] <step>: <what now>` lines (bake.py `Progress`: ten steps,
a line whenever anything happens and at least every two seconds while a download waits or a tool thinks,
the step's percentage creeping on by how long that step usually takes, downloads saying their megabytes),
then `BAKE DONE <folder>` or `BAKE FAILED <why>`. While it bakes, Make a Map shows only the bake: what's being
baked and the time so far, a drawn bar for the whole bake with its percent, then one bar per stage with its
name and percent (done stages full, this one filling, the rest empty), what it's doing now, and after 20 s with
no line that the baker may be stuck; then Stop baking, My maps, Help and Back. `Sim/Map/BakeProgress` reads the
lines (bars never go back) and fixes the layout; the rows are made once and only their fills and words change,
so nothing flickers or redraws on top of itself (0.9.0 remade every row four times a second).
Checks: SimTest `bake_progress_test` (the layout, and test_bake.py's whole bake played through in CI's Map
baker job) and the menu check's `bakestart` / `bakefeed` / `bakecheck` steps in the game (Tools/menu_test.ps1),
which measure the bars where they were drawn.
OpenStreetMap is asked only for what the map tools keep (`fetch_osm.py` KEEP), of overpass-api.de and then
overpass.kumi.systems (150 s, then 90 s), before OpenStreetMap's own API in counted pieces (the 0.4.0 bake that sat on 4% was
asking Overpass for everything in the square, silently, for many minutes).

1. **The square.** 4, 6, 8 or 10 km of game, centred on the place's whole kilometre. A shortening of
   0.75 or 0.5 draws a real square 1/0.75 or 2 times as wide into it (heights kept), for less empty driving.
   Everything is on the *game grid*: National Grid squashed about the middle, so Tools/map works unchanged.
2. **OpenStreetMap** for the real square (Overpass, or OpenStreetMap's own API in pieces when Overpass is
   busy), squashed onto the game grid as `osm.json`.
3. **Heights**, best survey first for each metre: Scotland's national LiDAR (50 cm), its earlier phases
   (50 cm, 1 m), then Copernicus GLO-30 (30 m) with detail from the map's seed wherever no LiDAR covers
   (most of the Cairngorms). The LiDAR fades into the fill over 100 m (`SEAM`) so no step shows.
4. **The yard**: level ground near the middle, 44 to 62 m beside a track and not on a burn, facing the track.
5. **Tools/map/build_ground.py** shapes it with the estate's own tables: burns, tracks, bridges, fords,
   softness, the yard's pad. Heights are stored in 1 cm steps, or 2 cm where hills span 655 m or more.
6. **map.json**: baked, drawn in `/Game/Maps/Baked`, with the seed, shortening, place and credits.
7. **Places**: `Tools/mapbaker/make_places.py`, a few places and finds, sparse on purpose (the person:
   "our scenery needs to feel remote and sparse. So only place a few"). Real ones from OpenStreetMap's
   buildings and ruins: clustered 120 m across (a farm is one place), never in a settlement (more than six
   buildings within 250 m), 500 m from the yard, 1.2 km apart, ruins and fanks first, then lone steadings
   (a barn of the footprint's length, a second where the farm had one, a trough, bales, a trailer), then
   lone houses (a log pile, a 4x4). 2 per 4 km square up to 6 on 10 km; where OpenStreetMap has too few, a
   seeded ruin or two by the tracks. Then the finds, seeded, 7 to 14 m off a track and 400 m or more from the
   yard: an old car, a rusting tractor, a trailer, fuel drums, a bale stack, log piles, a caravan, a dead
   van (2 on 4 km up to 8 on 10 km). The models are the environment set's (FredDibnah, `env_props.json`),
   stood as `make_sites.py`'s `Site` stands the estate's: a building's floor 5 cm proud, on ground that falls
   under 2 m across it (else a smaller one, else a ruin there). They go in `places.json` (the estate's
   `sites.json` format), their solid parts in `obstacles_places.json` (the trucks meet them), and each place
   and find in `features.json` `sites` with its `kind`, `name` ("the old fank", "the rusting tractor": the job
   director says it) and radius (the trees keep out), and, under a roof, `bare` (no ground plants).
   `ADIBakedGround::BuildPlaces` stands them up at load, each a static mesh with collision, in the importer's
   frame `ue_build_baked.py` finds (`PlacesYaw`, `PlacesMirror`, `PlacesScale`). Nothing simulates, so every
   machine has the same.
8. **Trees, ground types, trails and ground plants**: `Tools/map/make_trees.py --pack`, then `make_trails.py --pack` (the
   ground types, what every 2 m of open country is, from the lie of the land: Docs/GroundTypes.md; then OpenStreetMap's
   paths and the rule-made sheep trails, their burn crossings and built jumps, stamped in: Docs/Trails.md), then
   `make_foliage.py --pack`, the estate's
   own tree models and plant communities, placed from Meta's 1 m canopy height map over the pack's ground
   and from its seed (`Trees/`, `Foliage/`, read by the same `ADIFoliage` and `ADIFoliageCover`). The species
   follow the map's region (`region_of`, from where it is): east of the Great Glen and north of the Highland
   line (Deeside, Speyside, the Cairngorms, Atholl, Rannoch) the old pinewood's rules, plantations half Scots
   pine, woods pine and birch, pine seeding onto the moor; everywhere else Kintyre's (mostly Sitka).
9. **Rocks and walls** (16 Dec 2026, the estate's terrain pass): `make_rocks.py --pack` (`Rocks/`, drawn by the
   baked level's Rocks `ADIFoliage`), `make_barriers.py --pack --no-ruins` (`Barriers/`, `obstacles_barriers.json`:
   OpenStreetMap's walls and fences, the plantation's deer fence and the in-bye's head dyke, gates, and a field gateway every ~220 m of dyke; drawn by
   `ADIBarriers`, Docs/Foliage.md), and the ground's look as the estate's (`bake.py ground_look`: make_terrain's
   layer weights with their 10-20 m ecotones as `Weights_A.png`/`Weights_B.png`, 2048 px, and its macro picture
   `Macro.png`, 1024 px; `ADIBakedGround` reads them in place of the weights it would build from the classes, and
   sets `M_BakedGround`'s Macro and MacroOn). Last, `make_episodes.py --pack` (`episodes.json`: the wild places off
   the tracks the director deals rumoured wrecks to, each with its difficulty and a way round: Docs/Episodes.md).

Downloads stay in the cache (`Saved/MapBakerCache`, one folder per square) for the next bake. The pack goes
to `Saved/Maps/<id>`; it's built in `<id>.baking` and only renamed into place when complete.

Packs stay centred on their square's middle (Tools/map assumes it). The baked level carries its yard rig
(starts, truck bay, title camera) to the pack's `sites.yard` at load rather than the baker shifting the
field (Docs/Map.md "The yard rig").

## The shed

Every baked map starts in the estate's shed (Docs/Shed.md): `baked` in `Data/Shed/layout.json` is the
`estate` entry again (`like`), with its upgrades, in `/Game/Maps/Baked` round
the estate's yard where the estate places it. `ue_shed.py` (run after `ue_build_baked.py`) makes every actor
it places there movable and tags it `DIYardRig` (`rig_tag`), so the shed goes with the starts and the bay
to the map's own yard at load. The yard's pad (34 m round) holds it, and no tree stands within 38 m.
The work lights (Data/Lights) aren't stood on baked maps yet.

## In the game

**Make a Map** on the title (Docs/Menus.md): Name, Place (a place's name found through OpenStreetMap's
Nominatim, a grid reference, or "lat, lon"), Size, Distances, Seed, Bake. `FDIMapBakeJob` runs
`bake.py --find <place>` with the game's own Python in the background and reads its `BAKE` lines; the menu
shows the percentage and step, and can stop it. A finished map is in Start Solo's Map choice: the choice
is `/Game/Maps/Baked?DIMap=<id>` (`FDIMaps::ChoicePath`), which `FDIMaps::ForWorld` reads back from the
travel URL, and a save remembers it the same way. Host Game offers them too (below).

**Picking the place** (the person, 2026-11-30): Make a Map > **Pick on a map** opens OpenStreetMap's map of
Britain to the right of the panel (`SDIMapPicker`). Drag or the left stick or W A S D moves it, the wheel, the
shoulder buttons or the Zoom row zooms (5 to 15). A click (or "Pick the middle of the view", the small cross)
puts the middle there, on whole kilometres as `bake.py`'s Plan does, and draws the real square each size
covers at the chosen distances (size / shortening across), the chosen one bold. **Use this place** writes
the grid reference to the metre ("NO 15000 91000", `MapPicker::GridRef`) into Place, which `bake.py --find`
reads back to the same kilometre. Tiles come from tile.openstreetmap.org as the view needs them, two at a
time, with the game's name as User-Agent (OpenStreetMap's tile usage policy), and are kept a week in
`Saved/MapTiles`; the map shows "© OpenStreetMap contributors".

**The game's Python**: `Tools/release/package.ps1` makes `Python/` (Python's embeddable build with numpy and
Pillow, not tracked) once on the PC and runs `test_bake.py` with it; `Config/DefaultGame.ini` stages
`Python/`, `Tools/map`, `Tools/mapbaker` and the modules they import (`Tools/water`, `Tools/shed`) beside
the packaged game. `Tools/mapbaker/test_staged.py` (CI and `package.ps1`) bakes from only those staged folders,
so a module the bake needs that isn't staged fails before a build ships.

## Map files

My maps > **Export** writes `<id>.dimap` (a zip of the pack, `mapfile.py export`) to Documents\Dead Iron
maps; **Import a map** lists the .dimap files there and adds one (`mapfile.py import`). Import refuses a
file that isn't one baked map, any path out of its folder, or a different map with the same id.

## Hosting

Host Game offers made maps. The host's `ADIBakedGround` replicates the map's id, name, fingerprint
(`FDIMaps::FingerprintOf`, FNV-1a 64 of every file but map.json) and packed size to everyone. A joiner arrives
in `/Game/Maps/Baked` not knowing the map, so it draws no ground, and its controller's `UDIMapTransfer`:

1. finds the map on its own PC (`FDIMaps::FindBaked`: the same id, or `<id>-<fp>` from an earlier fetch,
   with the same fingerprint), or
2. fetches it from the host over the game connection: the host packs the folder once (`PackMapFolder`, a
   simple DIMX blob), the joiner asks for 16 KB pieces, 4 at a time (a channel holds 256 unacknowledged bunches), by reliable RPCs. The screen says
   "Fetching <name> from the host: n%". At the game's 200 KB/s a 45 MB map takes about four minutes.
   `UnpackMapFolder` checks every path stays in the folder; the fingerprint is checked before the map is
   kept in Saved/Maps. A different map of the same id already on the joiner's PC stays: the fetched one is
   kept as `<id>-<fp>`, named "<name> (a friend's)".
3. joins again with the map chosen (`FDIMaps::SetBakedMap`, `ClientTravel` to the host), so everything on
   the joiner reads the right map from the start.

`SimTest/Map/map_transfer_test.cpp` checks the pack and unpack (round trip, bad paths, cut-short blobs).

## Licences

LiDAR for Scotland: Scottish Government, Open Government Licence v3.0. Copernicus DEM GLO-30: ESA, free
use with credit. OpenStreetMap: ODbL 1.0. Weather records: ERA5 (Copernicus Climate Change Service, ECMWF)
via Open-Meteo, CC BY 4.0 (`Weather/records.bin`, `fetch_records.py`; Docs/Weather.md). Each pack's `credits` lists the ones its bake used, and the game
shows them with the map.

## Checks

`Tools/mapbaker/test_bake.py` (CI's Map baker job) runs offline: grid letters and tile names, the
shortening, tile sampling, the seam, the seed's detail, the yard, and a whole bake on a made-up hillside
(with a made-up canopy), which `SimTest/Map/baked_pack_check.cpp` then reads with the game's own readers:
ground, the places' obstacles, trees and ground plants. The made-up hillside has a lone ruin, a fank, a farm
and a village of twelve: the bake must stand up the ruin and the fank, nothing in the village, and a few finds.

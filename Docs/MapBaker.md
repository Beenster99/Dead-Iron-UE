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
| Hosting: joiners fetch the host's map | (to come) | M4 |

## A bake

    python -I Tools/mapbaker/bake.py --name "My Grampians" --lat 57.0 --lon -3.4 --size 6000 --shorten 0.75

The game will run this from the Make a map menu with the Python it ships with. Progress comes out as
`BAKE <percent> <what>` lines, then `BAKE DONE <folder>` or `BAKE FAILED <why>`.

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
7. **Trees and ground plants**: `Tools/map/make_trees.py --pack` and `make_foliage.py --pack`, the estate's
   own tree models and plant communities, placed from Meta's 1 m canopy height map over the pack's ground
   and from its seed (`Trees/`, `Foliage/`, read by the same `ADIFoliage` and `ADIFoliageCover`). The species
   rules are still Kintyre's (mostly Sitka in plantations); Deeside's Scots pine is a later tune.

Downloads stay in the cache (`Saved/MapBakerCache`, one folder per square) for the next bake. The pack goes
to `Saved/Maps/<id>`; it's built in `<id>.baking` and only renamed into place when complete.

Packs stay centred on their square's middle (Tools/map assumes it). The baked level carries its yard rig
(starts, truck bay, title camera) to the pack's `sites.yard` at load rather than the baker shifting the
field (Docs/Map.md "The yard rig").

## In the game

**Make a Map** on the title (Docs/Menus.md): Name, Place (a place's name found through OpenStreetMap's
Nominatim, a grid reference, or "lat, lon"), Size, Distances, Seed, Bake. `FDIMapBakeJob` runs
`bake.py --find <place>` with the game's own Python in the background and reads its `BAKE` lines; the menu
shows the percentage and step, and can stop it. A finished map is in Start Solo's Map choice: the choice
is `/Game/Maps/Baked?DIMap=<id>` (`FDIMaps::ChoicePath`), which `FDIMaps::ForWorld` reads back from the
travel URL, and a save remembers it the same way. Host Game leaves made maps out until M4.

**The game's Python**: `Tools/release/package.ps1` makes `Python/` (Python's embeddable build with numpy and
Pillow, not tracked) once on the PC and runs `test_bake.py` with it; `Config/DefaultGame.ini` stages
`Python/`, `Tools/map` and `Tools/mapbaker` beside the packaged game.

## Map files

My maps > **Export** writes `<id>.dimap` (a zip of the pack, `mapfile.py export`) to Documents\Dead Iron
maps; **Import a map** lists the .dimap files there and adds one (`mapfile.py import`). Import refuses a
file that isn't one baked map, any path out of its folder, or a different map with the same id.

## Licences

LiDAR for Scotland: Scottish Government, Open Government Licence v3.0. Copernicus DEM GLO-30: ESA, free
use with credit. OpenStreetMap: ODbL 1.0. Each pack's `credits` lists the ones its bake used, and the game
shows them with the map.

## Checks

`Tools/mapbaker/test_bake.py` (CI's Map baker job) runs offline: grid letters and tile names, the
shortening, tile sampling, the seam, the seed's detail, the yard, and a whole bake on a made-up hillside
(with a made-up canopy), which `SimTest/Map/baked_pack_check.cpp` then reads with the game's own readers:
ground, trees and ground plants.

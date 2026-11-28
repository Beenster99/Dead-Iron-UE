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

## Licences

Ground: Scottish Government LiDAR for Scotland (national programme, 50 cm DTM), Open Government
Licence v3.0. Tracks, roads, burns, woods: (c) OpenStreetMap contributors, ODbL 1.0. Neither the
survey nor the map data is committed; what is committed is our own grid made from them, credited in
`CREDITS.md` and in `estate_ground.json`.

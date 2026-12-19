# The forest's management

Environment plan stage E4 (plan doc "Dead Iron UE: whole-map environment plan", 17 Dec 2026): replant the woods
for variety with the same tree models. Until now every plantation stood at the canopy map's one height, in one
dark block. `Tools/map/forester.py` decides what each part of a wood IS; `Tools/map/make_trees.py` calls it after it
has found the canopy's trees and before it picks species, on the estate and on every baked map (`bake.py` runs
`make_trees.py --pack`).

| Part | Where |
| --- | --- |
| The rules and their numbers | `Tools/map/forester.py` (top of the file) |
| Calls it, places the trees | `Tools/map/make_trees.py` `main` |
| Structure map, lying trees, counts | `Data/Maps/Estate/Trees/forest.bin` (DIF1), `windblow.bin` (DIW1), `forest.json` |
| The ground follows it | `Tools/map/ground_types.py` (rides are type 14 `ride`; Docs/GroundTypes.md) |
| A forester's map of a patch | `python3 -I Tools/map/forester.py --patch X Z [--size 1000 --px 0.5]` -> `build/map/preview/forest_patch.png` |

## What it does

| Code | Name | What it is | Trees |
| --- | --- | --- | --- |
| 1 | tall | tall timber | the canopy map's own trees and heights |
| 2 | pole | pole stage | replanted 2.9 m apart (hexagonal), the block's own height, 0.45-0.68 of the map's tall timber (estate 5.7-8.6 m; at most 8-13.5 m), each tree +-10% |
| 3 | thicket | thicket | replanted 2.3 m apart, 2.6-5.5 m |
| 4 | ride | ride, 8 m trunk to trunk | none: the way through a plantation (and the only way through a thicket) |
| 5 | firebreak | firebreak, 18 m | none |
| 6 | felled | lately felled | the canopy's young restock; stumps and brash are the dead-wood stage's (E3) |
| 7 | felled_old | felled long ago, gone to grass | as the canopy has it |
| 8 | windblow | blown down | 78% lie where they fell (windblow.bin), a third of the rest stand dead |
| 9 | burnside | 8-16 m either side of a burn in a plantation | broadleaves (alder, birch, willow, rowan); in felled blocks broadleaves planted back 3 m apart |
| 10 | belt | larch or Scots pine 14-26 m deep along 40% of the outer edge | the block's age; larch or pine by the run of edge |
| 11 | hill | open-hill glen strips along burns below ~220 m | broken strips of broadleaves |

- **Blocks** are laid out as a forester lays them (19 Dec 2026, `forester.blocks`): the forest roads and tracks
  (OpenStreetMap's), the burns and the plantation's own edge part the plantation; a block still bigger than 22 ha is
  cut by a ride along its contour or straight down its fall line (whichever runs across it, between its 35th and 65th
  percentile, wandering a few metres), again up to 6 times, never leaving a side under 4 ha or 120 m wide. So blocks
  come in every size and shape and the rides end at the track or burn they meet. A block has one crop (make_trees
  reads it) and one age: tall 50%, pole 28%, thicket 22% (hashed per block). The same rules run in every map bake.
- **Rides**: the cuts (22% of them firebreaks, 18 m) and every track's verge through the forest (5 m each side of
  the track, ride ground, no stumps); a ride crosses felled ground as felled ground.
- **Windblow**: one candidate pocket in every 110 m cell, taken (45%) where it lies in tall timber on a windward
  edge (open ground, a ride or a felled block within 40 m to the south-west) or a knoll; 10-28 m, ragged and drawn
  out down-wind. The trees fall to the north-east (+-17 degrees), 80% torn up by the roots.
- **Dead standing trees** (`snag` models: the spruce models with every needle taken off, grey; scanned stand-in the
  Megaplants dead pine): 1.2% of tall timber, 8% within 30 m of windblow.
- **The hill**: birch (55%), rowan (35%) and hawthorn seeding out from every wood up to 240 m, in clumps, thinning
  with the distance, below 330 m, never on peat, ways or slopes over 0.9; lone thorns on the knolls; 3-8 old oak,
  beech, sycamore and ash round each ruin, the yard and the shieling.
- East of the Great Glen (`region` "east") belts are pine and birch, and the hill gets pine.

## Files

`forest.bin` (DIF1, whole map): `"DIF1"`, u16 cols, u16 rows, u32 byte length, then runs of (u8 count - 1, u8 code)
row by row from the north-west on the map's 2 m grid. Reader: `forester.read(folder)`.

`windblow.bin` (DIW1): `"DIW1"`, u32 count, then 28-byte records: f32 x, z (sim m), f32 y (ground at the root), f32 yaw
(radians from +x toward +z: the way the top points), f32 length (m), f32 radius (m, at the foot), u8 species (index into
`forest.json` "species"), u8 rooted, u16 0. Reader: `forester.read_windblow(folder)`. The dead-wood stage (E3) draws them.

## The estate (17 Dec 2026)

3.70 million trees (was 2.30 million): 1.31 million replanted at pole stage, 1.12 million thicket, 98,000 taken off
the rides, 9,900 windblown in ~170 pockets, 7,900 dead standing, 40,000 birch and rowan on the hill, 9,000 in the
glen strips, 23,600 broadleaves planted back by the burns. Rides and firebreaks 1.6% of the map.

19 Dec 2026 (blocks from the tracks and burns): 797 blocks, 3.99 million trees, rides, verges and firebreaks 1.1% of
the map; 13,600 trees taken back out of the dykes, ruins and posts (the forest rebuild of 17 Dec had put them back).

**Cost:** the young blocks are most of the new trees (small, but many instances). The 60 fps floor is checked on
Si-Beast in the densest pole and thicket blocks; if it fails, `POLE_SPACING` and `THICKET_SPACING` are the knobs
(2.9 / 2.3 m are the realistic spacings: wider is cheaper and reads thinner).

Still to do: tree shelters (tubes) for the broadleaves planted back by the burns (a model of their own).

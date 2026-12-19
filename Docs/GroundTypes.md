# Ground types

Environment plan stages E0 and E1 (plan doc "Dead Iron UE: whole-map environment plan", 17 Dec 2026). The land
itself decides what every 2 m of open country IS, so what you see is what the truck finds, everywhere on the map
and on every baked map. There is no track corridor: a wreck three kilometres from any track lies in country as
worked out as the yard's doorstep.

| Part | Where |
| --- | --- |
| The rules, the type map, the table | `Tools/map/ground_types.py` |
| The estate's type map | `Data/Maps/Estate/Types/` (`ground_types.json`, `t_<i>_<j>.bin`) |
| Baked maps | `Tools/mapbaker/bake.py` runs `ground_types.py --pack` after the trees, before the plants |
| Plants follow the types | `Tools/map/make_foliage.py` `plan` (communities by type) |
| Rocks and dead wood follow the types | `Tools/map/make_rocks.py` `places`, `dw_places` (`Docs/RocksAndDeadWood.md`) |
| The ground's colours follow the types | `Tools/map/make_terrain.py` `layer_weights(Ty=)`, `macro_map(Ty=)`; `bake.py ground_look` |
| What a tyre feels | `Sim/Map/EstateGround` (`TypeFeel`, `GripScale`, `Lumps`, softness), `Sim/Vehicle/Truck.cpp` |
| The forest's management (rides, felled, windblow, burnsides) | `Trees/forest.bin` from `make_trees.py` (`forester.py`, Docs/Forest.md), read by `ground_types.py` |
| The trails (types 15, 16) | `Tools/map/make_trails.py` (Docs/Trails.md): classify, then the trails stamped in; `classify` stamps them again from `Trails/trails.json` on any rerun |
| Checks | SimTest `ground_types_test`; `Tools/mapbaker/test_bake.py` (a whole bake makes `Types/`) |

## The types

| Id | Type | What you see | What it does to a truck | Where the rules put it |
| --- | --- | --- | --- | --- |
| 0 | made | tracks, roads, the yard, bridges, ruins | as before (the classes' own) | the map's classes |
| 1 | pasture | short grass | firm, greasy when wet | grass class, low (under ~110 m above the map's floor, never above 380 m) and gentle |
| 2 | tussock | molinia and rush tussocks | lumpy (16 cm lumps about 1.1 m apart), slow | the wetter, gentler open hill; old felling |
| 3 | heather | heather, grey stones | firm and grippy, hides stones (a third of its lumps are hard) | the drier, steeper ground and knolls |
| 4 | bog | pools, cotton grass, moss | much softer, swells after rain, less grip | the wettest flat ground more than 60 m above the map's floor; mapped peat |
| 5 | bracken | fern | hides the ground, a little greasy | sunny, drier, deep-soiled slopes under ~260 m above the map's floor (never above 480 m) |
| 6 | boulder | boulder fields, scree | firm, big hard lumps | the fans below crags; proud knolls on the open hill |
| 7 | crag | bare rock | hard, grippy, sudden steps | rock class, steeper than 1 in 1 |
| 8 | burn | burn beds and cut banks | stones, less grip | each burn's line and bed; steep banks within 5 m |
| 9 | plantation | spruce rows, needles | furrows | forest class under canopy (and 4 m round it) |
| 10 | clearfell | stumps, brash | brash and ruts (the stumps themselves are drawn, E3 dead wood, and wheels climb them) | felled forest, lately felled patches and young restock |
| 11 | broadleaf | oak, birch, moss | some roots | wood class |
| 12 | shore | shingle, sand | | shore class |
| 13 | water | sea and loch beds | | seabed class, below the sea |
| 14 | ride | rank grass over old drains | firm-ish, greasy when wet, a few old stumps | a plantation's rides and firebreaks (`Trees/forest.bin`, Docs/Forest.md) |
| 15 | path | a trodden line: bare earth, short grazed turf beside it | firmer and smoother than the hill round it | OpenStreetMap's paths and the rule-made sheep trails (`Trails/trails.json`, Docs/Trails.md), stamped after the tidy |
| 16 | rocky path | a trail worn to its stones | firm, lumpy with hard stones (the stones are rocks a wheel climbs) | where a trail crosses boulders, crags, burn banks, knolls or steep ground, or is tagged rocky (Docs/Trails.md) |

## Rules

`ground_types.py` works out, at every point: slope; **wetness**, a topographic wetness index (flow routed downhill
on a 4 m copy of the ground, D8, highest first; ln(area drained / slope), squashed by its own 5th-98th
percentiles) blended with the map's own softness and its hollows; **exposure**, how far the point stands above the
ground within 40 m and 200 m; **sun**, how far the slope faces south; the distance to the burns; the crags and the
fans below them (the crag's height carried outward point by point, octagonally, each point reached only as far as
the noise lets it: lobes, not a band). Every rule's threshold is pushed in and out by smooth noise at a few scales,
so boundaries finger and islands sit inside other types; lone points take their neighbours' commonest type.

The numbers are at the top of the tool (`BOG_FROM`, `TUSSOCK_FROM`, `BRACKEN_TOP`, ...). Heights count from the map's floor (`floor_height`): Ordnance Datum where the map has a sea, else the valley floor (the 2nd percentile of its open ground), so a baked inland map keeps its in-bye pasture and lower-slope bracken (Kielder, floor 182 m: pasture 0% before, 3.1% after); `PASTURE_CEIL` and `BRACKEN_CEIL` stop a high map growing lowland ground. The estate is unchanged. On the estate (17 Dec):
pasture 3%, tussock 30%, heather 21%, bog 6%, bracken 4%, boulder 1.4%, crag 0.2%, burn 1.2%, plantation 22%,
clear-fell 8%, broadleaf 0.7%. `--patch X Z` draws the 1 km round a point (`build/map/preview/types_patch.png`).

**The E0 proof patch** is the 1 km square round sim (3500, -900) (BNG 177500, 632900), 1.1 km south of the yard:
a burn in a gully, bog, crags with boulder fans, heather, tussock and bracken, pasture by Saddell Water, plantation
edge. SimTest `ground_types_test` checks it holds all of them.

## DIT1

`Types/t_<i>_<j>.bin`: `"DIT1"`, u16 cols, u16 rows (501 x 501, edges shared as `Ground/`), u32 byte length, then runs
of (u8 count - 1, u8 type), row by row from the north-west. `ground_types.json` holds the table and each type's share.
A pack without `Types/` (or with any fault in it) drives exactly as before.

## What a tyre feels

Each type's row (`ground_types.json`): `soft` moves the map's dry softness toward bog (by its share of what is left)
or toward hard (by its share of what it has); `wet` is the share of the weather's softening it takes (bog 1.35,
crag 0.2); `grip` multiplies the tyre's grip (`ITerrain::GripScale`, bilinear between points); `bump`, `pitch` and
`hidden` make the lumps (`ITerrain::Lumps`): on a 1 m lattice, at most one lump in a cell at a hashed place, kept by
the type at its middle so they average `pitch` apart, a smooth dome up to `bump` high; `hidden` is the share of
them that are stone or stump. The wheels stand on the lumps (soft ones count 60% and are pressed flat as the wheel
sinks); nothing else does, and they are not drawn as terrain: the tussocks, heather, stones and stumps drawn there
are what they stand for. The lattice is hashed, so every machine feels the same lumps (co-op).

**Two-wheel drive (17 Dec):** pulling away on soft grass in two-wheel drive has a sharp edge near softness 0.45 to 0.5:
the open differential spins one rear wheel, it digs itself a hole and the truck stops (on flat ground a Ranger in
first goes 20 m at 0.46 and 1 m at 0.50). In four-wheel drive it pulls away up to about 0.9 (Ranger, Carrier) or 0.94
(Scout) before it digs in, without deep mud. That is the point of the 4WD and diff-lock switches off the tracks, so it
stays. The types therefore keep the open hill's softness as the map has it, except bog (softer: dry bog about 0.86, so
4WD only, and wet bog swallows trucks) and heather, boulder and crag (firmer); grip changes are a few percent; the lumps
carry most of the feel. SimTest `ground_types_test` drives in 4WD: bog much softer and less grippy than heather,
tussock far lumpier than pasture, a Ranger drives 20 s across both and is thrown about twice as much on tussock.

Trucks on Chaos read the same (`Docs/TruckPhysics.md`: the wheels read `ITerrain`).

## Scanned surfaces (E1, 18 Dec)

`Tools/map/textures.json` `ue_find` lists, best first, the Megascans surfaces each terrain layer paints with
(`ue_build_estate.py` takes the first one the copy has; a role's fixed `ue` block, then its ambientCG scan, are the
fallbacks): peat (bog) Mossy_Swamp_Ground then Peat_Moss; forest floor (plantation, clear-fell, broadleaf) Nordic_Moss
then Icelandic_Moss; rock (crag) Icelandic_Rocky_Ground then Layered_Rock; gravel (tracks) Ground_Gravel then
Icelandic_Ground_Gravel. Each is held to its layer's albedo, so a swap changes detail, not brightness.

No grid from the repeat (18 Dec): from 30 m up the bog's Mossy Swamp Ground showed its 3.5 m tile as a grid (one pale
stone and the dark hollows on every repeat; the scan itself has no seam). Roles marked `hex` in textures.json (grass,
moor, peat, forest floor, rock) now sample colour, normal and occlusion hex-tiled (`Graph.hex_sample`, after Mikkelsen
2022): three samples per point, one per corner of the hex cell round it, each turned and shifted at random, blended by
sharpened weights, with the unturned UVs' gradients so the mips don't jump. Fab's newer surfaces (`T_<id>_4K_B`, `_N`,
`_ORM`, `_H`) are found too: roughness from the ORM's G, occlusion from its R. Every sampler's type follows its
texture's compression (`sampler_for`), so a packed ORM samples as Masks.

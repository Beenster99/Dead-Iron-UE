# Rocks and dead wood

Environment plan stage E3 (plan doc "Dead Iron UE: whole-map environment plan", 17 Dec 2026). Everything 30 cm and
over, or solid to a truck, lying on open ground: boulders, scree, outcrops, stumps, fallen trunks, windblown trees
on their root plates, bog pine. Placed by the land's own rules and its ground types (`Docs/GroundTypes.md`), on the
whole map and on every baked map, and kept in map data so every co-op player meets the same stone in the same place.
Small loose detail (pebbles, twigs, brash, moss, flowers) is the ground plants' (`Tools/map/make_foliage.py`).

| Part | Where |
| --- | --- |
| Placement, the way-through rule, the patch picture | `Tools/map/make_rocks.py` (its docstring has the rules) |
| Our own dead wood models | `Tools/map/deadwood_models.py` -> `Data/Env/DeadWood/*.glb` (`--check` in CI) |
| The estate's data | `Data/Maps/Estate/Rocks` (`rocks.json`), `Data/Maps/Estate/DeadWood` (`deadwood.json`): DIT1 chunks as the trees' |
| Baked maps | `Tools/mapbaker/bake.py` step 8 runs `make_rocks.py --pack` (both folders) |
| What a wheel climbs | `FEstateTrees::ClutterTop` (`IClutterSource`), `FEstateGround::ClutterTop`, `ITerrain::ClutterTop`; the tyre in `Truck.cpp` |
| Drawn, collided | `ADIFoliage` actors "Rocks" and "DeadWood" (`Tools/map/ue_foliage.py` `place_rocks`, `place_deadwood`) |
| Scanned stand-ins | `Data/Foliage/scanned.json` `rocks`, `deadwood` (Settings > Graphics > Scanned trees and plants) |
| Checks | SimTest `clutter_test`; `Tools/mapbaker/test_bake.py` |

## Where things lie (17 Dec, estate)

Rocks, per hectare of that ground: crag 60, scree 140, boulder field 340 (groups of 5), burn banks 30, heather 6,
bracken 2, clear-fell 3, tussock 0.8, pasture 0.4, bog 0.3, woods 1.5, shore 8. About 42,600 rocks (was 10,300),
15,700 of them solid boulders.

Dead wood: clear-fell sawn stumps in the planting rows (2.0 x 2.2 m lattice, one row direction per compartment,
about 650 an hectare); old felling (tussock in the forest) old mossy stumps in the same rows, 220 an hectare;
plantation thinning stumps 40; broadleaf woods fallen limbs and old stumps 22; burn banks drift logs 3; bog
bleached bog pine 2; logs and windblow on clear-fell 3.5. Plantation windblow: the forest's own
(`<Trees>/windblow.bin`, DIW1, written by `make_trees.py`, thread E4: the standing trees are already gone there)
when that file exists, else this tool's patches on exposed shoulders; a tree the wind snapped (not torn up) leaves
an old jagged stump at its root. Where the forester wrote `<Trees>/forest.bin` (DIF1) the stumps follow it: sawn
stumps in rows on the blocks it felled lately (code `felled`), old mossy ones on those felled long ago (`felled_old`),
25 an hectare on its rides and firebreaks (cut through standing timber), and no sawn rows in its windblow pockets.
No stump stands through lying wood or a root plate: every stump but a snapped tree's own keeps its
trunk radius + 0.2 m clear of each log's line and of each windblow's plate (`on_lying`); a snapped tree's log lies
with its butt 0.45 m past its stump. About 810,000 pieces on the estate. Lying wood lies along
the contour on a slope; windblow falls to the north-east. Nothing on a way (3 m wider), a burn bed, a bridge, a
site, the trucks' way out of the yard or in the sea; dead wood never through a standing trunk.

`python Tools/map/make_rocks.py --patch 3500 -900` draws the E0 proof patch with every piece on it
(`build/map/preview/rocks_patch.png`, solid ones rimmed red) and a 200 m square zoomed.

## What a truck meets

Flags in the DIT1 record: bit 0 solid, bit 1 a wheel climbs it, bit 2 one of the forest's own windblown trees (`Trees/windblow.bin`, Docs/Forest.md): its pocket is gone round, so the way-through rule neither thins it nor counts it.

- **A wheel climbs** every rock standing 15 cm or more proud, every stump and every log. The ground answers
  `ClutterTop(x, z)`: a rock is a dome from its mesh's lowest point to its top over 0.8 of its half width; a stump is
  flat over its cut top and slopes down over its roots; a log is a round ridge along its yaw (a windblow's trunk
  lifted toward its plate as the model is). The tyre is round: `Truck.cpp` takes the highest top within 0.8 of the
  wheel's radius ahead and behind, less the tyre's curve there, so a wheel rolls up a log's face instead of stepping
  onto it. These are hard (they never give). In SimTest a Ranger meeting a 35 cm log is lifted 28 cm and carries on.
- **Solid** (Chaos colliders near a pawn, `ADIFoliage::BuildColliders`, and the old sim's circles): rocks 0.8 m and
  taller (an upright cylinder), logs 30 cm thick and over (a cylinder laid along the log), a windblow (its trunk laid
  down, and its root plate an upright cylinder; the plate is also the sim's circle).
- The ground types' hashed lumps (`Lumps`) still carry the small, hidden things under heather and tussock.

## Always a way through

The person (17 Dec): off-road episodes must stay avoidable. The solid things (boulders, root plates, logs 50 cm
thick and over) are linked wherever two stand within 3.2 m clear of each other (the widest truck, 2.6 m, and room);
in a random but fixed order each joins only if the linked run it makes stays within 16 m across; a boulder that
would make it longer is shrunk to a stone (a wheel still climbs it), a log taken away. A boulder choke is a choke,
never a wall. The forest's windblow pockets are left whole: a pocket is gone round. SimTest checks the E0 patch's
longest linked run.

## Our own models and the scans

`deadwood_models.py` (numpy, seeded): three sawn spruce stumps, two old mossy stumps, two bog pine, two spruce logs,
a mossy log, a fallen broadleaf limb, two windblown spruce with root plates. Flat colour materials made by
`ue_foliage.deadwood_material` (`M_DIDeadWoodBark` and so on, darker when wet). They are stand-ins: the person's
Megascans replace them where `scanned.json` `deadwood` finds them under `/Game/Fab/Megascans` (a lying scan is
turned onto +x and scaled to our model's length; a stump by size, as the rocks).

Scans in use (18 Dec 2026, the person's Fab additions): old stumps from Broken Pine Stump and Mossy Stump (by id:
a Megascans 3D mesh is named by its id alone, so `find` words never match one); mossy and broadleaf logs from the two
Birch Logs. The Nordic spruce trunk, Broken Tree and the ash, beech and birch trunks stand upright, so a kind marked
`"lying"` drops them before its models pick (ue_foliage.lies) and spruce logs keep our own (from 19 Dec the Medieval Village sample's MossyLog joins the mossy
logs, and its stumps the stumps; its TreeLog is a heap of branches on a leaf patch, not a log, so it is left out, as is
its FallenFirTree from the windblow, which has a root plate collider: `deadwoodAlsoRoots` `/Game/Megascans/3D_Assets`, copied by `install_scans.ps1`). No sawn stump, root
plate or bog pine scan exists, so clear-fell rows, windblow and bog pine keep our own too. Rocks gain Mossy Rock(s), the Icelandic sulfur boulder, Mossy Rock Face, two Nordic
ledges and two mossy embankments. Scree is now 3D rocky ground patches (Nordic Beach, Tundra Rocky Ground, Rocky
Forest Path, Tundra mossy mixed): marked `"hug"` in `scanned.json`, they are kept although flat, fitted by width,
and ADIFoliage tilts each to the ground's slope with its middle on the ground (`FDITreeModel::bHug`). Ten scree slots (our two
heaps five times over), so each of the nine big patches is used; a patch spreads 2.5 times as wide as our heap
(`SCREE_SPREAD`), a spread rather than a pile. Root plates: a dull turf face, soil back, grey stones (`Turf`, `Soil`,
`Stone` in `deadwood_mats.py`). (Run of 18 Dec
in copy E: the two scree models take the first two of the eleven, ydzleai and ukniffg; three of the new outcrop and
boulder scans, thxwahida, ti1fbiifa and tjmudcfda, are under a fifth as tall as wide and so are left out as
patches of ground.)

## Drawing cost

The DeadWood actor draws only chunks within 600 m (`NearDistance` 60000, `FarKeep` 0): stumps vanish at distance.
Rocks draw everywhere as before. Both are Nanite instanced meshes, outside Lumen's distance fields and ray tracing
except near the camera (as the trees). The fps check is on Si-Beast at the E0 patch (60 fps floor).

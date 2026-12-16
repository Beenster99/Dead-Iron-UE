# Trees and ground plants on the estate

The estate (Docs/Map.md) grows about 2.1 million trees and, around the camera, every grass mat, rush,
heather, fern and bit of brash on the hill. Both come from the map's own ground (`Data/Maps/Estate`), so
nothing grows on a track, in the yard, in a burn's bed or under a bridge.

## Regenerate

```
python Tools/map/make_trees.py            # models (build/map/trees) and placement (Data/Maps/Estate/Trees)
python Tools/map/make_trees.py --placement-only
python Tools/map/make_trees.py --models-only
python Tools/map/make_foliage.py          # plant meshes and the cover map (Data/Maps/Estate/Foliage)
```

Run them again whenever the ground (`Data/Maps/Estate/Ground`, `features.json`) changes. `make_trees.py`
downloads two Meta/WRI canopy tiles to `build/canopy` the first time (CC BY 4.0, see CREDITS.md) and
needs torque-shed-ue's tree generator, which is in `Tools/env/torque_shed`.

## Trees

- **Where.** The canopy height map (1 m, sampled to 2 m through a proper BNG to Mercator projection)
  gives crown tops; a hex lattice per height band fills the rest of each crown. Plantations are the
  OpenStreetMap forests plus any solid block of tall canopy; they are cut into compartments about
  320 m across, each one species (Sitka spruce mostly, then larch, pine and a few broadleaves), with
  young restock spruce where the canopy is low. Woods get oakwood species, burns get alder and willow,
  the open hill rowan, birch and hawthorn (leaning away from the wind), the yard a few shelter trees.
- **Not where.** Ways, bare classes, below the shore, within 4 m of a site, the start box ahead of the
  trucks, bridges, and any foot that would hang off a crag (ground more than 0.9 m different across it).
- **Files.** `Data/Maps/Estate/Trees/trees.json` (models, heights, trunk radii, counts), `t_<i>_<j>.bin`
  per 1 km chunk (DIT1: 10-byte records, x and z in 2 cm from the chunk's corner, y in cm, model, yaw,
  scale, solid flag), and `plantation.bin` (DIM1, a 0/1 RLE mask on the 2 m grid, for the ground).
- **Models.** 14 species, 44 models with veterans, each a full Nanite model, a far model of leaf masses,
  and for broadleaves a bare winter model (`build/map/trees`, imported to `/Game/Map/Trees`).
- **C++.** `DeadIronSim::FEstateTrees` (`Source/DeadIron/Sim/Foliage/EstateTrees.h`) loads them in under
  a second. It is an `IObstacleSource`: `ADIFoliage` adds it to the estate's ground, so trucks hit trunks.
  The winch finds anchors with `ADIFoliage::Find(World)->Trees()->AnchorsNear(...)` / `NearestAnchor`.
- **Actor.** `ADIFoliage` (one in the level, "Trees"): near chunks draw the full models, far ones the far
  models (`FarKeep` keeps a stable share), broadleaves go bare while `MPC_Weather.LeafDrop > 0.5`, and
  invisible trunk cylinders stand near any pawn for people on foot.

## Ground plants

- **Map.** `make_foliage.py` gives every 2 m point a community (pasture, verge, moor grass, heath, dry
  moor, bog, rush, bracken, forest floor and edge, clearfell, wood floor, burnside, crag) and a density
  (16 steps), stored per 1 km chunk as `c_<i>_<j>.bin` (DIC1, two RLE planes). `foliage.json` lists the
  layers, the 25 species (with their mesh and cull distance) and each community's mix.
- **Scatter.** `DeadIronSim::FGroundCover::Scatter` lays each layer's hex lattice over any square from
  stable hashes: every machine scatters the same plants, squares join seamlessly, half density is a
  subset of full, and nothing is stored or replicated.
- **Actor.** `ADIFoliageCover` ("GroundPlants") keeps 64 m squares filled around the camera on worker
  threads, nearest first, each layer to its own reach; each species thins out over three distance bands.

## Scanned trees and plants (14 Dec 2026)

A second, photo-scanned set (Megaplants and Megascans from Fab, the person's own library from Torque Shed,
copied by `Tools/release/install_scans.ps1` into Content at the same `/Game/Megaplant_Library` and
`/Game/Fab/Megascans` paths; Fab Standard License, so never in git, only cooked into the package) stands in for the game's own models, entry for
entry: `Data/Foliage/scanned.json` names, per tree kind and plant species, the words to find in the scans'
asset names. `Tools/map/ue_foliage.py` fills `ADIFoliage::ScannedModels` and each `FDICoverSpecies::Scanned`,
with a `Fit` scale so a scan stands as tall as the model it replaces (scans are Unreal assets: no glb frame).

A Megaplants tree is a skeletal mesh of the bare trunk, with its branches (up to a few thousand) held as a Nanite
Assembly. The instanced trees need a static mesh, so `static_copy` copies the trunk and each kind of branch to
static meshes and joins them again at the same places (`NaniteAssemblyStaticMeshBuilder`). The first
`SCAN_VARIANTS` (2) whole plants of each kind are used. The copies go in `/Game/Megaplant_Library/_DIStatic`
(git-ignored: Fab and Epic assets), with our own copy of the scans' master material, which is the Procedural
Vegetation Editor plugin's and draws as the engine's grid without it. They are made once: about a quarter of
an hour for all, before the level opens (`prepare_scans`). The editor grows to some 35 GB doing it, so make them
in a run of their own first (`DI_SCANS=only`, then `Tools/map/ue_foliage.py`; a run cut short carries on where it
stopped). Delete `_DIStatic` to make them again.
All this needs `r.Nanite.Foliage=1` (`Config/DefaultEngine.ini`) and the plugins `NaniteAssemblyEditorUtils`
(editor only) and `ProceduralVegetationEditor` (the game too: the master uses its functions and textures). A tree
that can't be copied is warned about and keeps the game's own model. So does a scan with no material of its own
(Megascans' wild grass, grass clumps and tundra grass come from Fab without one).

A kind with no scan keeps the game's own; far chunks keep the game's far models unless a scan has its own;
a broadleaf scan with no bare model leaves winter to the game's bare one.

Settings > Graphics > **Scanned trees and plants** (`di.ScannedPlants`, live) switches between the two sets;
the game's own are the lighter backup (the person, 8 Dec: measure fps in the densest spruce before making
scans the default). Larch, hawthorn, ash and holly have no free scan: to be shaped in the Procedural
Vegetation Editor. Leaf materials keep albedo plus transmission under about 0.5 (Docs/Lighting.md), or Lumen's
bounce turns the woods green at night.

## Performance (60 fps)

- All plants and trees are Nanite (preserve area); no foliage is in Lumen's distance fields or the ray
  tracer's scene; only the taller plants cast shadows and those shadows are cached (no redraw on sway);
  the wind stops beyond `WpoDisableDistance`.
- Console: `di.TreeNear` (cm), `di.TreeFarKeep` (0..1), `di.FoliageDensity` (0..1), `di.FoliageCull`
  (multiplier). Command line: `-DITrees=0` (trunks still stop the trucks), `-DIFoliage=0.5`.
- Z-fighting: plants sink a little into the ground (more on slopes) and settle on the exact ground the
  terrain draws (`FEstateGround::SurveyHeight`), so they never flicker against it.

## Unreal build

`Tools/map/ue_foliage.py` imports the models, makes the tree and plant materials (ground colour from the
ground's weight pictures, wetness and seasons from `MPC_Weather`) and places both actors. The
map's builder calls `ue_foliage.place(frame)`; run on its own it opens
`/Game/Maps/Estate`, places and saves. `DI_TREES=off` skips the trees, `DI_FOLIAGE_REIMPORT=1` reimports.

## Tests

`SimTest/Foliage/foliage_test.cpp`: the files load and match `trees.json`, no tree on a way or in the
yard, no floating feet, trunks reach the ground's obstacles and leave again, anchors, the scatter is
deterministic, seamless, subset by density, off the ways and on the ground.

## Rocks (14 Dec 2026)

`python Tools/map/make_rocks.py` places the estate's rocks from its own ground (about 8,700: outcrops and
boulders on the crags, scree below them, boulders on burn banks, lone erratics on the moor, a few mossy
ones in the woods, beach boulders on the shore; never on ways, beds, bridges, sites or the trucks' way
out of the yard) and writes them as the trees' DIT1 chunk files into `Data/Maps/Estate/Rocks`
(`rocks.json`, and the same spec as `trees.json` for the reader). `ue_foliage.py` (`place_rocks`) adds a
second `ADIFoliage` ("Rocks": `TreesDir` Rocks, `bIsTrees` false so `ADIFoliage::Find`, the winch, the
director and the birdsong still mean the trees, `bColliderFitsHeight` so each solid rock's collider is
its own height). Our own rocks are the HouseBuilder set (`/Game/Env/FredDibnah/landscape`,
`Tools/env/ue_import_env.py landscape.rock`); the person's Megascans boulders stand in for them by the
same Settings switch as the scanned trees (`Data/Foliage/scanned.json` "rocks", Megascans ids with
"any"). Each is our own copy in the git-ignored scan folder (`_DIStatic/Rocks`), with the mossy ones' fuzz
texture connected (Fab leaves it unconnected), sized to fill the place of ours; a scan that is really a patch
of stony ground (under a fifth as tall as it's wide) is left out, so the scree keeps our own models. The
boulders have eight slots so all eight scans are used. Rocks 0.8 m tall or more are solid. `DI_ROCKS=off` leaves them out. Baked maps: not yet.

## Scanned grasses (14 Dec 2026)

The wild grass, tundra grass and grass clumps come from Fab with their pictures but no material, so until now
they were never drawn. `ue_foliage.py` (`grass_material`, `grass_copy`) makes each one at build time in the
git-ignored scan folder (`_DIStatic/Grass`): colour cut out by its opacity, and the ground's colour at the
roots, wind, wet and energy cap as our own plants have. While it wires the nodes the log says "Failed to
compile"; only the instruction count after it matters (`must_compile`).

## Scanned plants far off (16 Dec 2026)

The Megaplants bulrush, reed, bracken and heather come with a material of their own (the Procedural
Vegetation Editor's `MA_Foliage_Trees`), so they kept their own colour and their thin blades' own normals at
any distance: dark upright dots over the far fields, where the grass beside them had melted into the ground.
`ue_foliage.py` (`plant_master`, `plant_copy`) now copies each onto `_DIStatic/Plants`, its instances on
`MA_DIPlant`: a copy of that master (never changed in the engine's folder) whose attributes are taken apart
and put back with our plants' far look: from 25 m to 100 m the colour goes to the ground's (`GROUND_FAR` of it
by 100 m, the roots more), the normal turns up (to `1 - BLADE_NORMAL`), no occlusion of their own, matt,
little specular, and the leaves' energy cap (`LEAF_MOST`, `LEAF_THROUGH`) throughout. Under a clear sky
(`r.VolumetricCloud 0`, the same view 1080p) the darkest 0.3% of the field went from 0.39 of its median
brightness to 0.46 (0.64 with no rushes at all); under cloud from 0.20 to 0.24. At the ford in heavy rain,
2560x1440, it costs nothing measurable (48.3 fps average either way). Rushes and bracken still show as
darker clumps, as they do in a field; the bulrush is the nearest Megaplant to soft rush (none in the library).

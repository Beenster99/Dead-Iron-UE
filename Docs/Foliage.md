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
`SCAN_VARIANTS` (2) whole trees of each kind are used (`PLANT_VARIANTS`, 6, of each ground plant: below). The copies go in `/Game/Megaplant_Library/_DIStatic`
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

Settings > Graphics > **Scanned trees and plants** (`di.ScannedPlants`, live) switches between the two sets (a scan with no far model of its own draws itself in the far chunks too, `di.ScannedFar` 1, live; 0 gives them the game's light far models; before 21 Dec they always had those, so every distant wood was the game's own; the trees' load line in the log says which set draws and which models have no scan);
the game's own are the lighter backup (the person, 8 Dec: measure fps in the densest spruce before making
scans the default). Hawthorn, ash and holly have no free scan: until they are shaped in the Procedural
Vegetation Editor, as the larch now is, the hawthorn stands in as Megaplants' elder and the ash as its hornbeam
(18 Dec: the person saw home-made trees round the shed); holly keeps the game's own. Rowan is Megaplants' own.

**Our own larch** (16 Dec): `Tools/map/ue_pve_larch.py` copies Epic's Norway spruce graph
(`PVE_Norway_Spruce_01`) into `_DIStatic/Larch/PVE_DI_Larch` and grows it as a larch: 1 to 3 branches a whorl
(not 2 to 5), limbs 1.3 times as long with their tips turned up (branch phototropism x2.5), sparser shoots
(density 2, not 3) hanging twice as heavily. The spruce's shoots are copied with their needles on `MA_DILarch`
(`ue_foliage.larch_master`, a copy of PVE's foliage master): blue-grey-green in summer, fresh green in spring,
gold to russet in autumn (`LeafTurn`, a little different per tree), under the leaves' energy cap; the needles stay
opaque (masked, all 223,000 larches would pay for it all year in Nanite). It presses PVE's own Export for each of trees A to D
(`UDIPlantTools`: PVE's settings aren't open to Python, and its export is the editor's command, so it runs in
the full editor: `UnrealEditor.exe DeadIron.uproject -ExecCmds="py Tools/map/ue_pve_larch.py"`; every build runs
it as the release builder `larch`, kind `editor_window`, before the estate, when its folder is missing (without it a
packaged game draws the game's own larch). scanned.json's
larch (`"winter": "bare"`) gets a bare model of its own (`ue_foliage.bare_copy`: its trunk and limbs without the
shoots), drawn while the leaves are down as the broadleaves' bare ones are. Leaf materials keep albedo plus transmission under about 0.5 (Docs/Lighting.md), or Lumen's
bounce turns the woods green at night.

**Our own shrubs** (19 Dec): gorse, broom, juniper and bramble, which no free scan covers. `Tools/map/ue_pve_shrubs.py`
grows them the same way, up to four plants each, from Megaplants' greasewood (gorse, broom, juniper) and beach rose
(bramble): a Gravity node of PVE's own put in before each plant's Scale bends the branches up or over, the twigs'
size and angle are the shrub's, and the juniper wears the Utah juniper's sprays (its `SHRUBS` table). Their leaves are on
`MA_DIShrub` (`ue_foliage.shrub_master`, colours in `SHRUB_LOOK`): each one's own green, and yellow flowers on gorse and
broom while the trees' leaves are fresh (`LeafFresh`, late April to June; gorse keeps a few all year). They are the release
builder `shrubs`, before the estate; without them the game draws its own (`make_foliage.shrub`). They grow in patches of
their own, the communities `gorse_bank` (dry banks and crags below 190 m), `broom_bank` (burns, tracks, the wood's edge),
`juniper_heath` (heather and crags) and `bramble_patch` (clearfell, the wood's edge, dyke foots), in the `shrub` layer.

**Fab's newer plants** (18-19 Dec: SM_<id>_VarX, pictures T_<id>_4K_B, _N, _ORT): each has its own material named by its id
(they all shared one until 19 Dec, so each wore the last one's pictures). White heads (cotton grass) stay white: a pale
picture lets little light through and takes no colour from the ground; leaves let through their own colour. All were
looked at side by side in game on 19 Dec and are on, but for one toad rush mesh (a bush 1.1 m wide: its entry's `skip`).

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
boulders have eight slots so all eight scans are used. Rocks 0.8 m tall or more are solid. `DI_ROCKS=off` leaves them out. Baked maps: the baker runs `make_rocks.py --pack`
(16 Dec 2026) and the baked level has its own Rocks actor.

## Walls, fences and ruins (16 Dec 2026)

`python Tools/map/make_barriers.py` (on the estate, with OpenStreetMap at `build/map/osm/osm.json` from
`fetch_osm.py`; `--pack <pack> --osm <osm.json> --no-ruins` in the baker) writes `<pack>/Barriers/barriers.json`
and `obstacles_barriers.json`:

- **Lines.** OpenStreetMap's `barrier=wall` (dry-stone dyke), `barrier=fence` (stock fence; deer fence when
  tagged so or 1.6 m+), `barrier=hedge`; and what OpenStreetMap seldom maps on a hill, from the ground's
  classes: the plantation's deer fence round the outside of every forest block that meets open hill (its rides,
  coupes and clearings closed over and filled first), and the head dyke round the in-bye pasture. Lines break at
  ways (a field gate swung open along the line, so the way stays clear), burn beds, crags and ground over 1.1,
  the sea, sites, the yard's way out, bridges and fords. A share of each kind is old: dykes breached with their
  stones tumbled out, fence posts leaning and spans down.
- **Pieces.** Dykes: the environment set's dry-stone lengths end to end, each pitched to the fall (22 degrees
  at most), end pieces at the run's ends. Fences: posts every 3.2 m (stock) or 4 m (deer), strainers at the ends
  and bends, a wire span from post foot to post foot (`Data/Env/Barriers/SM_DIFenceWire_*.glb`, made by the
  same tool: 2.5 mm galvanised line wires and a barbed top; deer: hinge-joint netting to 1.9 m). Ruins (the
  estate only; baked maps have `make_places.py`'s): a few OpenStreetMap buildings outside any village as
  roofless ruins (`make_places` `Places.ruin`), added to `features.json` as sites `ruin_<n>`.
- **Trees.** Trees within 0.9 m of a dyke's or ruin's circles or 0.6 m of a post, or inside a ruin's site, are
  taken out of the Trees chunk files (`--keep-trees` leaves them).
- **Drawn** by `ADIBarriers` (`Source/DeadIron/Map/DIBarriers.h`; `ue_foliage.py place_barriers`, estate and
  baked level alike): one instanced Nanite component per model per 500 m chunk, each model to its own
  distance (wire 600-900 m, posts 1.2-1.5 km, stone 4 km), the wire without shadows, stone in Lumen's and the
  ray tracer's scene. The wire is plain Nanite (`plant_nanite(area=False)`): with the plants' preserve-area its
  2.5 mm strands grew as they simplified, and a deer fence 100 m off stood as a striped board wall (16 Dec). Collision only near a pawn: dykes and ruins block everything (the trucks meet their
  circles in the sim too); posts, gates and hedges block people only, so a truck pushes a fence over.
- **Scans.** `Data/Foliage/scanned.json` "barriers" (kinds dyke, ruin, post, strainer): the person's Megascans
  walls, ruins and posts, fitted to each game model's length, height and width; same Settings switch.
  Since 16 Dec: dykes the three Mossy Stone Walls, ruins the five Castle Walls and the Medieval Church Ruin
  Wall, posts and strainers the upright part of Modular Fence Post (`shape` upright/long keeps only parts of
  that shape: the Megascans fence comes as posts and rail sections). Each is copied into
  `/Game/Megaplant_Library/_DIStatic/Barriers` (git-ignored) as the rocks are: Fab's masters lack the Nanite and
  instanced usage, and the game drew the engine's grey default material on the originals.
  `DI_BARRIERS=off` leaves the actor out.

The estate today: about 2.3 km of mapped dykes, 11 km of mapped stock fence, 95 km of plantation deer fence,
23 km of head dyke, 180 gates, 5 ruins; about 68,000 pieces.

**Check** (`-DIBarriersTest` on the estate, `Source/DeadIron/Map/DIBarriersTest.h`; about 90 s, quits the game):
the pieces read and drawn; from where the player starts, the nearest level dyke and fence post with open
ground both sides (no slope over 1 in 7, ditch or bank over 50 cm, nor the trucks' circles in the way), the
player walked at each for 6 s (stopped short of the line: `walk_dyke`, `walk_post`); a ranger driven at a deer
fence in first, low range (through it: `drive_fence`) and at a dyke (stopped: `drive_dyke`). "DI TEST PASS
barriers" when all four pass. (16 Dec: the posts' instance bodies blocked the trucks' channel, though the
component said ignore; the ranger stopped dead 3 m short of the fence. The responses are now set in one go
and the bodies made again.) Run it as its own game: started under the off-screen picture driver (which sets `di.TimeScale 0` and the weather) the player never moved and the ranger froze mid-drive (not followed up).

### Field gateways (19 Dec 2026)

The person found the dykes unbroken for a kilometre at a time, hard to get across. `make_barriers.py gateways()` now
opens a field gateway along every dyke about every `GATEWAY_M` (220 m, 0.7-1.3x), on the gentlest ground within
45 m of its spot (none steeper than 0.28 rise over run, none within `MIN_RUN_M` of a run's end): 65% hold an open field
gate (`lay_gate`), the rest are old gateways, a plain 4.5-7 m gap with a few stones tumbled at its sides
(`lay_old_gateway`). The trucks' circles stop at the gap. Estate: 82 gateways, the longest unbroken dyke 318 m (was
1,187 m). Baked maps get them too (`--pack`). Fences need none: the trucks push through the wire.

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

## More scanned ground plants (17 Dec 2026)

The person: "we should use many as we can for variety". Each cover species used one scan, the same plant over
and over, though its pack held up to nine. Now `FDICoverSpecies` carries `ScannedMore` and `FitMore` beside
`Scanned` and `Fit`; `ADIFoliageCover` gives each plant one of them (up to `MaxVariants`, 6) by a stable hash of
where it stands, so every machine draws the same, one instanced component per species, band and variant. A pack is scaled as one (the median of its plants' fits to the game model), so its plants keep their own sizes; the new species (scanned.json `"size": "own"`) stand at the scan's own size.
`ue_foliage.py` takes up to `PLANT_VARIANTS` (6) whole Megaplants of each plant kind (trees stay at
`SCAN_VARIANTS`, 2: a tree kind has no more game models to stand in for), each fitted to the game model's height.

New species, drawn only as scans (with scans off each draws our nearest own plant, `OWN_MESH` in
`Tools/map/make_foliage.py`): **bilberry** (heather layer: moor heath and dry moor, crags, wood floors and edges,
a little under the plantations; ours: `heather_b`), **lingonberry** (heath, dry moor, crags, woods; ours:
`heather_twig_b`), **stinging nettle** (fern layer: `nettle_bed`, a patchy ring 18 m wide round each site, the
ruins, shieling, quarry and yard, on grassy ground; sparse on verges, burnsides and pasture; ours: `fern_a`) and
**wood anemone** (twig layer: wood floors and edges; ours: `tuft_b`; in leaf all year, as the ground plants have no
seasons yet). Left out of the library: Small Balsam and Japanese Knotweed (invasive, not on a Kintyre hill),
Beach Rose, Greasewood and Huckleberry Oak (not this country's), European Spindle (a hedge shrub, no kind for it).
No moss, cotton grass or brash scan is in the library: those keep our own.

## Plants for every ground type, and the small sizes (environment plan E2, 18 Dec 2026)

The plants follow the ground types (Docs/GroundTypes.md): each type picks a community in `make_foliage.plan()`.
Two types now have mixes of their own:
- **Ride** (forest rides and firebreaks, from `forest.bin`): rank grass and tussock, rush in the drains, and bracken and bilberry creeping in from the trees.
- **Boulder**: bitten grass, heather and berries in the lee of the stones, and a little bracken.

There is no flat moss on open ground any more. Our own sphagnum mat drew as smooth, raised khaki sheets in the bog (E0 pictures, 17 Dec). The bog's peat-moss look now comes from the ground's scanned layer, and the bog has more heather and lingonberry. Moss stays under the trees.

Two new layers carry the plan's small size of detail:
- `litter` (0.95 m apart, out to 26 m): `pebbles_a` (small stones), `pebbles_b` (fist-sized), `dung` (sheep droppings on the grazing), `twigs_a`/`twigs_b`, and `cones` (spruce cones under the plantations).
- `flower` (1.25 m apart, out to 42 m): `tormentil` (grass and heath), `asphodel` (bog), `devilsbit` (damp grass, rush, burnsides) and `thistle` (pasture, verges, clear-fell).

They are our own models, made by `make_foliage.py` into `Data/Maps/Estate/Foliage/Meshes`. None of them has collision: anything a wheel should feel belongs to the rocks and dead wood (Docs/RocksAndDeadWood.md). Medium sizes are the clump, rush, heather, fern and brash layers already there. The large size (gorse, broom, bramble and juniper under 2 m) waits for models.

Edges: the 2 m along each side of a dry-stone dyke is `wall_foot` (rank grass, nettles, fern, stones fallen from the wall). The line under a stock or deer fence is `fence_line`, the ungrazed strip of taller grass, or rush where it's wet. Both read the pack's `Barriers/barriers.json`. On a baked map the walls are made after the plants (bake step 9), so its plants have no wall edges yet. The other edges are already rules: burnside (with stones on the bank), forest_edge (bracken and berries in front of the trees) and verge.

`make_foliage.py --spec-only` writes `foliage.json` alone and leaves the cover chunks as they are, with each community's share as last measured. Use it after a change to the mixes when the LiDAR canopy cache isn't to hand. New communities are appended to the list, so existing ids don't move. Until the full run on the PC, rides and boulder fields keep their old communities in the chunks.

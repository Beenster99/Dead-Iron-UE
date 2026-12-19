# Estate scenes and landmarks (environment plan E6)

The things people left on a 1970s Highland estate, placed by rules from the map's own ground, so the estate
and every baked map get them the same way (the person, 17 Dec 2026: "This MUST be set up so that when we use
the map baking tool we end up with great quality end maps too").

## Pieces

| File | What |
|---|---|
| `Tools/env/scenes/scene_models.py` | Blender models (bpy), `Data/Env/Scenes/<id>.glb` and `models.json` (sizes). Run `python Tools/env/scenes/scene_models.py [-- ids]` with a Python that has `bpy`. |
| `Data/Env/Scenes/materials.json` | Each material slot key: a vehicle surface library set (`surface`, real tileable maps, `Docs/Surfaces.md`) with a tint and a tile size, or one of the environment set's slots (`fd`: stone, concrete, slate, soil, galvanised). |
| `Tools/map/make_scenes.py` | The rules: writes `<pack>/Scenes/barriers.json` (ADIBarriers' format, `Tools/map/make_barriers.py`) and `<pack>/obstacles_scenes.json` (the truck sim's circles). `--check` (CI, Map baker workflow) checks every model, glb and material slot is in. |
| `Tools/map/ue_foliage.py` `place_scenes` | Imports the glbs to `/Game/Env/Scenes` (again only when a glb changes: `DI.GlbHash`), makes `MI_Scene_<key>` from `M_DISurfaceSet`, Nanite on, and adds a second ADIBarriers labelled Scenes (`BarriersDir` Scenes). `DI_SCENES=off` skips it. Needs `ue_build_surfaces.py` and `ue_import_env.py` run first. |
| `Tools/mapbaker/bake.py` | Step 8 runs `make_scenes.py --pack` after the walls; `test_bake.py` checks a baked map has its scenes and one trig point. |

## Rules (estate counts, 18 Dec 2026)

| Scene | Where | Estate |
|---|---|---|
| Culvert ends | both ends of every culvert under a track (`features.json` culverts), pipe sized to the culvert | 118 |
| Telegraph poles | along the public road that serves the yard, from the yard out towards the main road, every 65 m, 8 m off the road; four wires span to span | 32 poles |
| Sheep fanks | 14 x 9.4 m dry stone pens (the walls' own lengths), a shedding pen, a hurdled gap toward the way, a trough and hurdles; gentle pasture and tussock 30-160 m from a way, 250 m+ from the yard | 8 |
| Peat stacks | groups of 2-4 at the bog's firm edge, 15-300 m from a way | 16 banks |
| Grouse butts | lines of 5-8 along the contour on heather, one every 40 m, facing downhill | 4 lines |
| Forestry | log stacks on road verges at the plantation's edge, 3 forestry huts with drums and fire beaters, beaters at the edge | 17 stacks |
| Farm junk | tractor, harrows, trailer, wire coils on pasture 150-1500 m from the yard; coils by fanks | 16 |
| Water | the yard's header tank 10 m+ above it; a ram pump on a burn below | 2 |
| Landmarks | trig point on the highest top (not crag), 2 standing stones on open knolls, a bothy 15-40 m from a remote burn near a way or trail, a jetty where a way meets the sea | 1, 2, 1, 1 |

Nothing stands on a way, the yard, a site, a bridge, a burn's bed, a trail, the sea, or on a tree, rock, dead
wood, wall or fence, or on another scene. Every scene is under 20 m across, so the hill stays open (the way
through rule of `Docs/RocksAndDeadWood.md`).

## Collision

Buildings, wrecks, log stacks, butts, the tank, stones, poles and the fank walls block people (BlockAll) and
are circles in `obstacles_scenes.json` for the trucks. Troughs, hurdles, drums, beaters, coils, harrows, peat
stacks, the ram pump, culvert ends and the jetty are Pawn only: a truck pushes through them.

## Fab (19 Dec 2026, the person: "lean in on fab materials and objects as much as you can")

- Surfaces: each key in `Data/Env/Scenes/materials.json` lists Fab/Megascans surface folders best first (`scan`). `place_scenes`
  builds `M_Scene_<key>` from the first one found under `/Game/Fab/Megascans/Surfaces` (old `_BaseColor/_Normal/_Roughness/_AO`
  or new `_B/_N/_ORM` names), UV0 in metres at `scan_tile_m` a tile; painted keys keep their paint colour over the scan's
  lightness. With no Fab scan the key takes its ambientCG CC0 surface (`acg`: planks, tarred wood, bark, rust,
  rusty galvanised, corrugated steel, concrete, roof slates, chipped paint, rock), fetched on the PC to
  `build/map/textures` like the ground's (`Tools/map/fetch_textures.py`). Only with neither does it keep the surface
  library or environment set material. Stone stays on the environment set's dry stone pattern: the library's
  Mossy_Stone_Wall surface folder holds only its roughness, and a 3D wall's textures are a mesh atlas, not a tile. Its log says
  "scenes: <key> wears the scanned <name>".
- Objects: `Data/Foliage/scanned.json` "scenes" names Fab objects per kind (`find` words or Megascans ids), fitted to our
  model's size like the walls' scans and switched by the same Settings switch. The fanks' dykes use the walls' dyke scans.
  Kinds without a scan keep our Blender model.

## Not yet

- Plants and trees placed before the scenes can grow inside the bothy and huts until `make_foliage.py` and
  `make_trees.py` read the scenes (they run before them in the baker).
- The director could name scenes for rumoured wrecks ("by the old fank"): not wired yet.
- On-screen check on the PC: materials, sizes, the poles' wires, fank walls on slopes.

# The vehicle surface library

Owner: the "Build AAA vehicle surface library" thread (stage B0b of the vehicle rebuild,
`/mnt/project-files/vehicle-rebuild/brief.md`). Folder: `Tools/surfaces/`. Data: `Data/Surfaces/`.
Shared with the workshop's blasting, priming and painting (`Docs/Workshop.md`): the surface the sandblaster
reveals and the one a rebuilt truck arrives with come from the same textures and the same recipe.

## Why

The person, 2 Dec 2026: "The rust, paint wear, holes, welds, marks, dents should all be high fidelity. It has
to look like a AAA game model - despite being industrial in style." The trucks being rebuilt in Blender (B1
onward) need real surfaces under them, at a density that holds up with your face at the panel, across the
whole range from New to Wreck. The judge is how it looks in the game's light, close up, not the checks.

## What is in it

`python3 Tools/surfaces/make_library.py` writes `Data/Surfaces/` (plain numpy, deterministic, about two
minutes). Every set is three tileable 1024 maps: `_C` colour (sRGB; paint, primer and canvas near white,
the colour is multiplied in), `_N` normal (DirectX, Unreal's convention, from the set's relief in real
millimetres) and `_ARMH` (R ambient occlusion, G roughness, B metallic, A height over the set's
`height_mm` range in `library.json`).

| Set | Tile | What it is |
|---|---|---|
| `paint_gloss` | 40 cm | fresh works enamel, satin (roughness about 0.5, not a mirror gloss; the person, 0.18.0): orange peel, a rare dust nib, the long ripple of pressed steel |
| `paint_old` | 40 cm | years-old enamel: chalky blotches, crazing, a haze of fine scratches |
| `primer` | 30 cm | spray primer (grey etch or red oxide): dry stipple, flatted with 320 paper in places |
| `steel_blasted` | 12 cm | freshly blasted "white metal": fine even peen, sparkle where the grit cut cleanest |
| `steel_pitted` | 20 cm | steel blasted out of heavy rust: ragged clustered pits, a little brown left in the worst |
| `steel_bare` | 30 cm | steel rubbed bright by wear: brushed one way, scored across |
| `steel_millscale` | 40 cm | hot-rolled steel (frames, brackets): blue-black scale cracked off in places |
| `rust_light` | 25 cm | flash rust and bloom |
| `rust_heavy` | 30 cm | thick laminated scale lifting in plates with curled rims, cracks, pits |
| `weld_bead` | 10 cm | a weld run along U (tiles end to end): ripples, heat tint, spatter, dressed flat in places |
| `grime` | 50 cm | road grime and old oil, glossier where thick |
| `mud_dust` | 40 cm | dried mud, cracked where thick |
| `rubber_worn` | 20 cm | perished rubber with a brown bloom and crazing |
| `wood_weathered` | 60 cm | silvered planks, grain along U, worn soft between the late-wood ridges, cracks, knots |
| `canvas_weave` | 20 cm | cotton duck, plain weave of 3 mm threads with slubs |
| `glass_dirt` | 50 cm | road film, spots and scratches to lay over glass |

And two masks (RGBA, 60 cm tile): `masks_wear` (R paint loss, G scratches, B streaks down V, A blisters)
and `masks_age` (R chalking, G crazing, B pits, A perforation lace). `none_M.png` is the black default for a
part's wear and work maps. The pits, blisters, flakes and scale are thresholded warped noise, never round
dots or regular cells: real corrosion is ragged, merged and clustered.

## The recipe: New to Wreck

`Tools/surfaces/compose.py` (numpy, draws the previews) and `Tools/surfaces/age.hlsl` (Unreal) are the
same recipe; `check_library.py` fails if a number or a cut is in one and not the other. A painted steel
panel is built the way a real one is, and decays the same way:

steel (pitted where rust has eaten it) → rust (bloom, then heavy scale) → primer → topcoat → blisters and
rust runs → grime and mud.

Per texel it takes the condition (`Cond`: New 0, Rough runner 0.35, Non starter 0.6, Wreck 0.9) and the
part's own **wear map** (below). Wear cuts down through the coats, compared with the chip noise so every cut
has a ragged edge and the coats it passes through show as rings: paint, a thin band of primer, steel, rust.
Deeper with age, on edges and where water lies; less in cavities. A dent is crumpled, not a bowl (the
person, 2 Dec: "dents are crumpled, often have a crease which opens the paintwork up and help create
rust"): its folds and crease read as sharp edges in the wear map's curvature, and inside a dent those
crack the paint open in a ragged band (along the crazing) that rusts with condition, while its flat facets
keep their paint. The test panel's dent (`panel.py` `dent_shape`) has the game's own crease (two straight
runs, a linear V `clamp(0.08 R, 1.2, 4)` cm wide, half the dent's depth at the kink: `Sim/Condition`,
PR #420) over faceted, lumpy hollows and a buckled rim. Exposed steel blooms with rust
at once and scales up where it has been open longest and where water lies. Rust creeps under the paint at a
chip's edge and stains it; blisters lift sound paint and burst on a Wreck. Only a Wreck rusts through, low
down and on edges first, with a rim of heavy scale. Paint fades and chalks with age. Grime gathers in
cavities and low down; mud low down. `check_recipe.py` holds those rules on the test panel.

The workshop's work goes over it (`Work`: blasted, primed, painted, 0..1 each): blasting takes off paint,
rust, grime and mud and leaves bright peened steel, pitted wherever rust had been; primer fills the pits
only partly (they still read); paint goes on satin. Holes stay holes until filled or plated (`Docs/Weld.md`,
`Docs/Condition.md`).

## In Unreal

`Tools/surfaces/ue_build_surfaces.py` (editor script, last log line `DI SURFACES DONE`) imports the
textures to `/Game/Vehicles/Surfaces` and builds:

- **`M_DISurface`**: a painted steel part, three custom nodes running `age.hlsl` (colour and roughness;
  normal and metallic; opacity mask and AO). Masked (rust-through), two sided, Nanite. Every texture sampler
  uses the shared wrap sampler, so the 31 textures don't hit the sampler limit. Parameters: `Cond`,
  `PaintColor`, `PrimerColor`, `WearMap`, `WorkMap`, `Relief` (how strongly coat edges stand out: the
  summed height's slope from screen derivatives, so a chip's edge has its step).
- `MI_DISurface_New`, `_RoughRunner`, `_NonStarter`, `_Wreck`: the four arrival looks in the Scout's green.
- **`M_DISurfaceSet`** and `MI_DISurf_<set>`: any one set on its own, tinted: a rebuilt truck's bare
  surfaces (rubber, wood, canvas, mill scale, bare steel, welds, glass film).
- `SM_DISurfaceTestPanel`: the previews' door panel (`make_test_panel.py`, `Data/Surfaces/TestPanel`) with
  its wear map, for the capture run to stand in the shed and outdoors beside the Blender previews.

### On the rebuilt trucks in the game: `M_DIVehicleSurface`

The rebuilt trucks wear the library in the game (2 Dec 2026: the person saw the rebuilt Scout still in the old
procedural rust and asked for far more detail). `Tools/ue_build_workshop.py` builds
`/Game/Workshop/Materials/M_DIVehicleSurface` from these textures and `age.hlsl`, with every parameter
`M_DIVehiclePaint` has, and `DIWorkshopLook::MaterialFor` gives it to any part whose mesh is under
`/Game/Vehicles` (the old trucks keep `M_DIVehiclePaint`). The game's rules still say where: one custom
node (`VSURF_GAME_HLSL`, with Dead Iron's rust field from `Tools/vehicle_look/rust.hlsl`) works out what
`age.hlsl` reads, so no wear map has to be baked:

- **Wear**: edge from the piece's rust box (within 1.5 cm of its edges), a dent's crease and chips; cavity a
  little along a lying piece's edges; low on an upright piece's lower lip, a floor facing up, low on the
  truck, and wherever the rules' rust field has surface rust or scale; dent inside a dent's radius.
- **Cond** from the part's rust as its age (the board's New, Rough, Won't run and Wreck land on the library's
  0, 0.35, 0.6 and 0.9); a part that had rusted through stays 0.9 underneath once blasted.
- **Work**: blasted, primed, painted from the part's fine mask (UV 3) or its work map, as `M_DIVehiclePaint`.
- **Holes** are the rules' rust-through only (what the welder finds), with body filler where they are filled;
  `age.hlsl`'s own holes are not drawn. The water, mud and oil marks go over it as on every truck material.

The PC build runs `Tools/surfaces/ue_build_surfaces.py` (builder `surfaces`) before the workshop builder.
`Tools/capture/vehicle_shots.ps1 -Kinds scout -Looks rebuild -Conditions new,rough,dead,wreck,blasted,primed,painted`
takes the pictures: `blasted`, `primed` and `painted` are a wreck with every part blasted, then primed, then
painted green, as the workshop does it.

### What a rebuilt part must carry (the B1 recipe)

- **UV0 in metres** (1 UV = 1 m of surface), unwrapped with even texel density, seams on hidden edges. Every
  set then lands at its true size on every part, whatever its shape.
- **UV1 0..1**, non-overlapping, for the part's own maps.
- **A wear map** on UV1 (RGBA, linear, about 4 texels a cm): R convex edges (curvature, about 1 cm wide), G
  cavities (folds, seams, recesses: ambient occlusion), B where water lies (low on the part as fitted, floors
  facing up, the bottom lip of upright panels), A dents (pressed hollows). Baked in Blender from the model;
  `Tools/surfaces/panel.py` works the same four out for the test panel.

### What the workshop draws (the blasting and painting thread)

`WorkMap` on UV1: R blasted, G primed, B painted (0..1 each). The work mask the workshop already paints
(`Sim/Workshop/FinePaint`, UV 3 today) can feed it directly once the rebuilt parts carry UV1; until then the
workshop's own `M_DIVehiclePaint` stays on the existing trucks and can read this library's textures
(`steel_blasted`, `steel_pitted`, `rust_heavy`, `primer`, `paint_gloss`) in place of `Data/Workshop/Surfaces`.

## Scanned sets (quality plan Q3, 8 Dec 2026)

The person, 8 Dec: "having proper textures would have a great impact on the quality of the look". They chose
Poly Haven photoscans (CC0), with Megascans used first wherever they add one in Fab. `Tools/surfaces/scans.json`
lists which generated sets a scan replaces:

| Set | Scan | Real size |
|---|---|---|
| `paint_old` | `green_metal_rust` (its light and dark only; the paint colour is the game's) | 1 m |
| `rust_light` | `rust_coarse_01` | 2.2 m |
| `rust_heavy` | `rusty_metal_05` (other paint's blue flecks turned to rust's hue) | 1.25 m |
| `mud_dust` | `brown_mud_dry` | 1.3 m |
| `rubber_worn` | `rubberized_track` (grain only) | 2 m |
| `wood_weathered` | `wood_planks_grey` (turned so the grain runs along U) | 1.5 m |
| `canvas_weave` | `hessian_380` (weave only; dyed by the canvas colour) | 27 cm |

At 4k that is 18 to 150 texels a centimetre. The rest stay generated: neither Poly Haven nor Megascans has
blasted, pitted, bare or mill-scale steel, and weld beads, primer, fresh gloss paint, grime and glass film
have no clean scan either.

`Tools/surfaces/fetch_scans.py` (the build's `surface_scans` step, before `surfaces`; the PC's Python with
numpy and Pillow) fetches them into `build/surfaces/download` and turns each into the library's form in
`build/surfaces/scanned`: colour brought to the generated set's mean (so the recipe's tuning holds), roughness
keeping the scan's variation around the generated set's mean, metallic the set's own, height from the scan's
displacement over the set's `height_mm`, the scan's own DirectX normal and AO. It writes
`build/surfaces/library.json`, which `ue_build_surfaces.py`, `ue_build_workshop.py` and
`ue_build_vehicle_materials.py` read when it is there (the scanned sets at their real size); without it they
build the generated look as before. `check_scans.py` (CI) checks the list without fetching.

The bare parts get scanned detail too: `M_DIVehicle_Rubber` and `_Canvas` lay the scanned rubber and canvas
triplanar in the part's own frame (`Tools/vehicle_look/scan_detail.hlsl`, `ScanTile`, `ScanAmount`: 0 on the
bakelite, stickers and porcelain that share the rubber's material, 0.6 on rubber, 1 on canvas). Wood isn't:
the scan is several planks, and its gaps would cross a truck's own bed planks.

The shed's scans (`Tools/shed/fetch_shed.py`) are fetched at 4k, not 2k; `ue_shed.py` re-imports any it had at 2k.

## Baked wear (quality plan Q3, 8 Dec 2026)

The person chose "bake wear maps for every part (best)": the paint should wear where a real truck's does, on
its real edges and in its real corners, not along the edges of each piece's rust box. Build 29's Scout showed
why: hard blotches and wear in the wrong places.

`Tools/vehicles/wear/bake_wear.py <kind>` (numpy, scipy, Pillow, `pip install xatlas`; about 2 minutes a truck
on 4 cores) does every part of a truck:

- **Unwrap**: xatlas over the part's welded mesh (the export splits vertices along hard edges, so welding first
  keeps a faceted part in a few charts), written into the glb as `TEXCOORD_3`. Every other attribute is kept; only
  vertices on the new seams are split. That is the UV the workshop's fine work mask already reads, so
  `ue_import_vehicles.py` keeps it instead of making lightmap UVs over it (a part with a wear map).
- **Bake** to `Data/Vehicles/<kind>/wear/<part>.png` (Git LFS; linear RGB): R convex edge, within 1.2 cm of a
  fold sharper than 28 degrees or a sheet's open edge; G cavity, within 3 cm of an inside fold; B creep, within 12 cm of either (bake version 2). About
  4.5 texels a centimetre, at most 2048 a side (4096 for a part over 40 m2, Thane's hull with its links),
  padded past every chart. A rebake over an unchanged glb keeps its unwrap and only bakes the map again.
- `wear.json` beside them records each part's texture size and its glb's hash: `--check` (CI, vehicle_rebuild
  workflow) fails when a part was rebuilt after its bake. **Re-run the bake after rebuilding a truck.**

In Unreal the wear maps are `/Game/Vehicles/<Kind>/Wear/T_<Kind>_<part>_Wear`; `DIWorkshopLook` gives each
part's `M_DIVehicleSurface` instance its map (`WearBake`, `WearOn`), and `VSURF_GAME_HLSL` takes edge and
cavity from it instead of from the rust box. Its creep (B) moves the drawn rust: the field is lowered near
real edges, seams and corners and raised over a panel's open middle (`rfD`), so rust starts at the edges and
spreads in instead of spotting the middle of a panel. Holes still follow the rules' own field. The rules'
rust, chips, creases and dents still add on top, and a part without a map looks as before.

Also 8 Dec: rust patches have ragged outlines at a few centimetres (`rust.hlsl` `RustDrawn`) and a softer
edge (`Bloom`), and old paint chalks less (`age.hlsl` = `compose.py`): rough and wreck Scouts had faded to near
white.

## Previews

`python3 Tools/surfaces/blender_preview.py --out <folder> --board` (needs `pip install bpy==5.3.0`; CPU
Cycles, about a minute a shot) renders the test panel at each condition in the shed's light (warm dome
pendants, cool daylight from the roller door) and outdoors (sun and sky), whole and at arm's length; the
workshop's blast, prime and paint over the wreck; and a board of every set. They are the look check before
Unreal. The final judgement is Unreal renders in the game's own lighting (the B0c capture run).

## Checks (CI: `.github/workflows/surfaces.yml`)

- `check_library.py`: every map is there and the right size; every texture tiles (the wrap step is no
  bigger than the steps inside); plausible values (non-metals 0.01..0.9 linear, metals 0.4..0.85, roughness
  above 0.02, unit normals); at least 15 texels a cm; the test panel has both UVs; `age.hlsl` and
  `compose.py` agree.
- `make_library.py --check`: the textures are as the script writes them (give or take a level on a few texels).
- `check_recipe.py`: the recipe's rules on the test panel, every condition and workshop step.

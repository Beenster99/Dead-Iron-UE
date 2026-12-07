# Vehicles and sounds from Dead Iron

> **Since 7 Dec 2026 the trucks in `Data/Vehicles` are the Blender rebuilds** (Docs/VehicleRebuild.md, "The
> swap"). The export from Dead Iron described below is history: its exporter is removed, and its patch tools
> would overwrite the rebuilt meshes. Part ids, pivots, fixings and the sim data are still Dead Iron's.

Owner: the "Vehicle models and sounds" thread. Folders: `Tools/vehicles/`, `Data/Vehicles/`, `Data/Sounds/`.

Dead Iron draws every vehicle in code (boxes, drums and lofts in its `src/view/truck/`). We keep those
models, as the person asked, but as separate parts that come off, so a truck can be stripped, its parts
blasted back to bare metal, primed and sprayed. Its recordings (engine, starter, gears, chassis creaks
and bangs, hand tools) come across as WAVs ready for MetaSounds.

## What is where

| Path | What |
|---|---|
| `Data/Vehicles/index.json` | Every kind, its part and triangle counts, and the surface tags (finish, paintable, metal, rough) |
| `Data/Vehicles/<kind>/vehicle.json` | Every part: file, pivot, where it sits (`pivotUE`), hinge, grip, bolts, mass, what it hangs on (`on`) and what is in its way (`under`), its surfaces |
| `Data/Vehicles/<kind>/parts/<part>.glb` | One mesh per part, its origin at its pivot |
| `Data/Vehicles/<kind>/<kind>_assembled.glb` | All of her in place, to look at (not for the game) |
| `Data/Sounds/DeadIron/Engine/*.wav` | Engine loops (idle, low, mid, high, load, starter) cut to loop without a click; starter let-go and four gear-lever clunks |
| `Data/Sounds/DeadIron/Chassis/*.wav` | Spring squeaks, frame groans, bangs, rattles and load shifts, one piece per file, strongest noted |
| `Data/Sounds/DeadIron/Tools/*.wav` | Grinder, welder, wire brush, spray can (loops); hammer, spanner, ratchet, bolt drop, foot pump, rusty thread |
| `Data/Sounds/DeadIron/sounds.json` | Every WAV: what it is for, loops or not, seconds, a piece's strength, the loop seam check |
| `Data/Sounds/DeadIron/dead_iron_audio_config.json` | Dead Iron's own sound settings (`CONFIG.audio`): how the loops are crossfaded by revs and load, levels, cab muffling. Build the MetaSounds from these |
| `Data/Sounds/DeadIron/CREDITS.md` | Dead Iron's sound credits (all CC0) |
| `Tools/vehicles/export_vehicles.py` | Makes `Data/Vehicles/` from a Dead Iron checkout |
| `Tools/vehicles/sounds/prepare_sounds.py` | Makes `Data/Sounds/DeadIron/` from a Dead Iron checkout |
| `Tools/vehicles/ue_import_vehicles.py` | Editor Python: imports the parts into `/Game/Vehicles/<Kind>/` |

## The kinds

| Kind | What she is | Parts that come off |
|---|---|---|
| `ranger` | ex-army 4x4 cargo truck, the first truck | 40 |
| `surveyor` | six-wheeled, Ranger front, jib | 37 |
| `carrier` | Lomond Carrier, six-wheeled lorry with deck and ramps | 39 |
| `drover` | Wetherby Drover, forward-control wrecker with crane | 33 |
| `scout` | Lochaber Scout, short-wheelbase utility 4x4 | 29 |
| `wayfarer` | Kintail Wayfarer, four-door wagon | 30 |
| `colossus` | Strathmore Colossus, ballast tractor | 27 |
| `sixty` | Cromarty Sixty, drawbar low trailer (towable with her deck since V5: Docs/Haul.md) | none (shell and running gear only); its six twin wheels are drawn (`wheels` group, from the vehicle rebuild: Tools/vehicles/rebuild/sixty_wheels.py) but don't come off |
| `boxtrailer` | Kilbrannan box trailer, for the cars: made here in Blender, not Dead Iron's (Docs/Trailer.md) | 18 |
| `thane` | Torridon Thane, tank; road wheels and track plates are one mesh each with their copies' places in `instances` | 11 |

About 20 to 34 thousand triangles for a whole truck (a few hundred a panel), so a yard of them is
well inside the 60 fps budget. Nanite is off for them (glass, and they are small).

## Parts and their names

Part ids are Dead Iron's own parts register (`src/sim/parts.ts`), so the sim port and the models agree:
`doorL`/`doorR`, `bonnetL`/`bonnetR` (side panels), `bonnetTop`, `lid` (one-piece bonnet or engine deck),
`wingL`/`wingR`, `innerWingL/R`, `rearWingL/R`, `lampL/R`, `mirrorL/R`, `screenL/R` (panes), `screen`,
`screenFrame`, `roof`, `scuttle`, `grille`, `bumper`, `cabSideL/R`, `cabBack`, `cabFront`, `bedSideL/R`,
`tailgate`, `headboard`, `radiator`, `starter`, `engine`, `gearbox`, `snorkel` (an add-on), `wheel0..n`
(front left, front right, then back along her, left before right), and per kind a few more (`lockers`,
`flapL/R`, `guardL/R`, `kerbL/R`, `sideL/R`, `tailWindow`, `binL/R`, `skirtL/R`). `hoops` and `load` are the
Ranger's canopy hoops and old load, which Dead Iron leaves off every truck (`leftOff: true`).

Besides the parts, each kind has:
- `shell`: the painted body that never comes off (cab tub, frame of the bed...). Paintable like a part.
- `fixed`: frame rails, cross members, tank, exhaust, steps, the cab inside: the rest of her that stays on.
- `fixtures`: the cab's controls, dials, seats and small fittings, in one mesh (they are rebuilt as
  working controls in Unreal; this is their look). Not her levers: those are `parts/lever_<id>.glb`, listed
  in `levers` (pivot, axes, notches), turned as she is set (Docs/Dash.md, "The levers move"). Nor the
  engine's hand levers (Dead Iron's `HandLever` controls, the lift pump's primer and the stop lever):
  `Fix/DIHandLevers` draws those turning, so the exporter leaves them out of `fixtures` (208 triangles
  on every kind) and no still copy stands beside the moving one.
- running gear: `axle0..`, `spring0..`, `shaft0..`, `fan` (pivots at their middles, for the sim to move).
  Dead Iron never takes these off, so its export gives them a mesh and a pivot only. Here the axles, springs
  and propeller shafts come off: `Tools/vehicles/running_gear.py` (run by the export, and checked in CI)
  makes each a `part` with a label, its weight (the shop's, `Data/Shop/prices.json`), bolts, and what it
  hangs on: wheels on their axle, the axle on its two springs, a shaft on the axle it drives (`drives`:
  which wheels turn by it). A heavy axle has an `eye` for the crane. The fan, the Sixty's axles and the
  Thane's road wheels and track plates stay `running`.
- her engine's fittings: `injection`, `fuelPump`, `fuelFilter`, `charging` (a dynamo or an alternator) and
  `fan`. Dead Iron draws the first four inside the `engine` and `fixed` meshes;
  `Tools/vehicles/ancillaries.py` (run by the export before running_gear.py, and checked in CI) finds each
  one's connected pieces by where Dead Iron's drawing puts it, writes them as `parts/<slot>.glb`, writes
  `engine.glb` and `fixed.glb` again without them, and gives each a part's entry (`on: ["engine"]`,
  `open: true`, weight from the shop's families). `--islands <kind>` lists a kind's engine bay pieces, to
  write a new kind's boxes from.
- her filler caps (fuel tank, radiator, oil filler) are drawn by Unreal (`Fix/DIFillerLook`), not her meshes.
  Dead Iron drew them into the `fixtures`; `Tools/vehicles/baked_parts.py` (run by the export after
  running_gear.py) takes each cap's two pieces (the drum and its bar) out of every part mesh and the
  assembled file, and its `--check` (CI) fails if a filler cap, or any part with a model of its own, is
  baked into another mesh she keeps on.
- the old copies of the parts we drew again ourselves (the person, 2026-12-01: "brake drums need to be removed
  original model ... across all vehicles and all new parts"). Dead Iron had drawn most of them into meshes that
  never come off: a drum on each axle end, the universal joint at each propeller shaft's axle end, the water
  pump, fan belt, radiator hoses, injectors and their pipes, the fuel pipe from the tank, the air cleaner and
  its hose, the control box, the spring shackles and the steering box, and in `fixtures` its sump plug, oil
  filter can and battery locker. `Tools/vehicles/find_baked_copies.py` finds each by the line of Dead Iron's
  source that drew it (the export's `--trace`) and lists it in `Data/Vehicles/baked_copies.json`;
  `baked_parts.py` takes them out of the part meshes and the assembled file (keeping each mesh's old box as
  `wholeBounds`, which running_gear.py and running_parts.py place by). Its `--check` fails if a listed copy
  is back, or if any piece of a mesh that stays on stands inside one of our parts (`OVER_KEPT` lists the few
  that belong there: a spring's eye in its shackle, the fan on the water pump, the rear oil seal behind the
  clutch). Kept on purpose: the drums' backplates, the crank pulley, steering arms and track rod, swivel
  balls, bellhousing, wheel studs (the nuts screw onto them), a shaft's far-end joint and the fuel pipes
  from lift pump to injection pump (no part of ours for those).
- Open exhausts (the person, 2 Dec 2026: "engine exhausts need to be hollow"). Dead Iron's cylinders shut
  each end with a flat disc, so tailpipes and stacks looked solid. `Tools/vehicles/hollow_exhausts.py` (run
  by the export after the upgrades) takes the disc out at each exhaust's mouth (Dead Iron's
  `CONFIG.vehicles.<kind>.exhaust`, and the Thane's second pipe) and puts in a lip, a bore going down four
  radii in `black_metal` and a black floor at its bottom. Its `--check` (CI) fails if a mouth is shut. The
  Ranger's stack keeps its rain-cap flap lying on top, in `fixtures`. The stack-exhaust upgrade is a round
  tube open at the top in its own model (`Tools/vehicle_upgrades/upgrades.py` `stack_exhaust`, `Model.tube`).
- Round exhausts (the person, 7 Dec 2026: "Exhausts on all vehicles should be round not hexagonal!"):
  `Tools/vehicles/round_exhausts.py` (run by the export after `hollow_exhausts.py`) follows each exhaust from
  its mouth through every touching solid of revolution in `fixed` (pipes, bends' balls, silencers threaded on
  the pipe) and lathes any of 12 sides or fewer anew with 32 to 64 sides, smooth normals, UV0 in metres and
  the other attributes (the rebuilt trucks' too) from the old piece. It also swaps the rebuilt trucks'
  square stack-exhaust pipes for the round one. Its `--check` (CI) fails on any faceted piece left.

Pivots: a hinged part (door, bonnet panel, lid, tailgate) turns about its hinge (`hinge.axis`,
`hinge.openDeg` from Dead Iron); a wheel is at its hub; any other part at its grip. `grip`, `bolts` and
`eye` are given from the pivot, in the part's own frame, and become sockets when imported.

## Surfaces and paint

Each part's triangles are sorted into surfaces by the paint and colour Dead Iron drew them with, and each
surface is a glTF material, so in Unreal each is a material slot named by its tag:

| Tag | Paintable | What |
|---|---|---|
| `paint` | yes | Body colour (army olive, a livery) |
| `paint_frame` | yes | Chassis black |
| `paint_engine` | yes | Engine enamel |
| `paint_trim` | yes | Other painted bits |
| `raw_steel`, `black_metal`, `brass` | no | Bare metal |
| `rubber`, `canvas`, `wood` | no | |
| `glass`, `lamp_lens`, `lamp_red`, `lamp_amber` | no | See-through or lit |

This is torque-shed-ue's scheme (`Data/Parts/Blender/index.json` surfaces: tag, finish, colour, metallic,
roughness; the shed's `ApplyLooks` sets `Color`, `Metallic`, `Roughness`, `Rust`, `Grime` on a part's
paint slots and leaves its bare ones alone). For the copied sandblast, primer and spray work:
- Blasting to bare metal, priming and spraying act on a part's `paint*` slots only; its bare slots stay.
- A part is one static mesh, so a coat goes on part by part, as on the bikes.
- The spray coverage in torque-shed-ue is a voxel mask in the part's own frame (`TorqueSprayJob`), so it
  needs no special UVs. The UVs here are box-projected in metres (one UV unit = 1 m), which also suits
  tiled rust, primer and grime textures.
- Vertex colours keep Dead Iron's own two-tone shading (darker inner panels). Use them or not.

## Z-fighting

Dead Iron's models are boxes placed flush, which fight in the depth buffer where two faces lie on one
plane. The export settles flush faces as Dead Iron does (the smaller face 2 mm back into its own piece),
then checks the whole assembled vehicle again, every pair of same-facing faces of different pieces on one
plane overlapping by 1 cm² or more, and pushes the smaller back 2.5 mm into its own piece. Counts are in
each `vehicle.json` (`zFighting`). After the fix every kind is clean but the Drover, which keeps two
overlaps of 2.8 cm² between leaves inside her rear spring packs (out of sight).

Separate parts sit 2 mm or more apart where they meet, so a door or panel never fights the body behind it.

## Hooks and eyes

Dead Iron drew an engine's or gearbox's lifting eye as a solid ten-sided disc on a pad, its towing and
lashing eyes as five-by-eight-sided rings, the Ranger's tail hook as three-fifths of such a ring and the
Colossus's as a plain block (cheap shapes for the Quest). The person asked for real ones (0.5.1), so the
export swaps them as Dead Iron's code is loaded (`Tools/vehicles/exporter/transform.ts`, a vite plugin:
the checkout is never changed; each swap names the exact text it replaces and the export stops if
Dead Iron's code differs) for the shapes in `exporter/hooks.ts`:

- **Lifting eye**: a steel ring 7.3 cm across with a 3.9 cm hole (a crane hook's bar goes through), its
  foot welded into the old pad with a bead. Same place, so the crane's eye point is unchanged.
- **Towing hook** at the tail (Ranger, and the kinds on her chassis; Colossus 1.4 times the size): a
  forged hook, a round shank out of a shorter bracket, the bight, and a tapered point turned up.
- **Towing and lashing eyes**: round, 24 by 10 segments.

`Tools/vehicles/check_hooks.py` (CI) checks the committed data: every engine's and gearbox's eye has a
ring and no face across its hole, and both tail hooks are forged shapes. The winch hook is not in the
export: Unreal draws it (`Sim/Recovery/HookShape`, see `Docs/Recovery.md`).

## Making them again

Dead Iron is never changed: a checkout is only read. With Node 20+ and Python 3 with numpy and ffmpeg:

```
git clone https://github.com/tartanski-cpu/Dead-Iron <somewhere outside this repo>
git -C <that> checkout 64766a9
(cd <that> && npm install --legacy-peer-deps)
python3 Tools/vehicles/export_vehicles.py --dead-iron <that>
python3 Tools/vehicles/sounds/prepare_sounds.py --dead-iron <that>
```

The exporter copies `Tools/vehicles/exporter/` into the checkout for the run and deletes it after.

Then `python3 Tools/vehicles/raise_cab.py`: the wayfarer's and scout's cab roofs are raised (11 and 18 cm,
everything over a cut under the eye lifted, the windows stretched) so the player's 1.75 m body sits under
them (Docs/Avatar.md). A fresh export has no `cabRaised` in vehicle.json, so it is raised again; a raised
kind is left alone. The stretched parts keep their triangles, so the importer tells them by their box
(`same_box`) and imports them again (Docs/NewTruck.md "Raised roofs floated").

## Into Unreal (on the PC)

```
UnrealEditor-Cmd G:/Dev/<project>/DeadIron.uproject -ExecutePythonScript="G:/Dev/<project>/Tools/vehicles/ue_import_vehicles.py"
```

Give both paths in full: the editor resolves relative ones against its own folder. UE 5.8's Interchange
puts each glb's mesh in a `<file>/StaticMeshes/` folder of its own; the script moves it to
`/Game/Vehicles/<Kind>/SM_<Kind>_<part>`, where `DITruck` loads it. The `<kind>_assembled.glb` files are
not imported (Interchange splits them into a mesh per node, and the game doesn't use them).

Placing parts on the simulated truck (`ADITruck`, whose frame is UE = (x, z, y) * 100 of Dead Iron's design
frame, nose along -Y, root at the centre of mass): an imported part sits at (-x, -z, y) * 100 of design, which
is ADITruck's frame turned 180° about Z. So each part takes yaw 180 and location `ToUnreal(pivot_design - Com)`,
where `pivot_design = (-px, py, -pz)` from the part's `pivot` in vehicle.json.

First run on Si-Beast 28 Nov 2026 (the Ranger's 52 parts in place). `check_frame()` measures the Ranger's
bumper and says whether the importer lays glTF as (x, z, y), which `pivotUE` assumes. Sounds import as plain WAV (drag in, or an import task).

## Not done yet

- The engine is one part (with its injection pump, filters and so on drawn on it); only the starter and
  radiator come off it. Splitting it further needs those pieces named in a new export.
- The Sixty trailer has no parts that come off in Dead Iron, so none here.
- The workshop engine crane (`kelso`) has its own drawing and is not exported.
- LODs: none (the trucks are light). Add Unreal's own if the fleet in view gets large.

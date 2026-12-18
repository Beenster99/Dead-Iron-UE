# New find vehicles and the new-vehicle kit

The plan (the person said go on 9 Dec 2026): Claude Doc "Dead Iron UE: new vehicles research and plan".
Stages N0 kit, N0b discovery ([Discovery.md](Discovery.md)), N1 research workbook, N2 engine, N3 body and
cab, N4 driving, N5 into the game as a find, N6 review. Order chosen by the person: a Land Rover 101 style
forward-control truck, an Alvis Stalwart style swimmer, a Volvo Bv 202 style snow vehicle, a UAZ-469 style
rare find. Each is an original design under a fictional name.

The rules every find keeps: **never on the order sheet**, only ever found as a wreck; raw, rugged,
industrial, flat panels, no curved surfaces, rectangular mirrors; the vehicle is "it"; the existing engine
start sounds stay, new sounds go on as layers; best approach first (Niagara, Chaos, MetaSounds as named).

The Surveyor III (V3, [V3.md](V3.md)) is a different route: a **variant** of an existing kind, with no new
model. A find vehicle is a whole new kind.

## The kit (N0)

| Piece | Where | What it does |
|---|---|---|
| The register | `Tools/vehicles/kit/places.json` | Every place outside a vehicle's own folder where a kind is listed (37 today), what each holds, which classes need it and what writes it |
| The kinds | `Data/Vehicles/kinds.json` | Every kind's class (truck, tracked, swimmer, trailer), `findOnly`, `rarity`, `stage`, and any place it skips with the reason |
| The check | `Tools/vehicles/kit/check_kinds.py` (CI: `vehicle_kit.yml`) | Fails if a kind is missing from a place its class needs, a skip has no reason, or a find-only kind is sent by a job type, has no rarity or is the start vehicle. `--table` prints every kind against every place |
| The start | `Tools/vehicles/kit/new_vehicle.py <kind> --like <donor> --name "Name: what it is"` | Lists a new kind in every place as a copy of the donor's (stand-ins), find-only at stage "N0 template", and re-spaces the books on the shed's manual shelf |
| The workbook | `Tools/vehicles/kit/make_workbook.py` → `reference/new-vehicles/workbook-template.xlsx` | The Surveyor III workbook's sheets and columns, empty, plus Body and cab, Driving and Kit places. N1 drafts one per vehicle (`--kind`) for the person to correct |
| The fuel | `Tools/vehicles/kit/set_fuel.py <kind> --fuel petrol --like scout --cylinders 8 [--engine numbers.json]` | Gives a kit-made kind the other fuel's engine: its tuning (fuel, cylinders, engine numbers, the fuel's slots), the parts book's slots, the other fuel's parts off and the donor's carburettor or injection pump where the old one sat; then reruns plugs.py, the Blender engine_parts.py (`.bpy/bin/python`), engine_parts.py, baked_parts.py and the lock. Bake the changed parts' wear after (`bake_wear.py <kind> --only ...`) |
| Find only | `Sim/Shed/Orders.cpp` `ReadOffers` / `FindOnly` | The order sheet leaves out any kind `kinds.json` marks `findOnly` (SimTest `shed_test`) |

The CI job makes a dummy kind from the Scout in a scratch copy of the repository and runs the kit check,
the manuals, help and vehicle checks and the whole SimTest suite on it: the kit is proven when a vehicle
started from it passes every check the existing ones do.

## Making a new vehicle, stage by stage

1. **N0.** `python3 Tools/vehicles/kit/new_vehicle.py lr101 --like scout --name "...: ..." --rarity uncommon`.
   Everything is a stand-in (the donor's). `kinds.json` lists which (`standIns`). Commit; CI must pass.
2. **N1.** `make_workbook.py --kind lr101 --out reference/new-vehicles/lr101.xlsx`; fill it from sources;
   the person corrects it. A page of reference pictures goes with it.
3. **N2.** Engine (the Gunner, 14 Dec: `set_fuel.py gunner --fuel petrol --like scout --cylinders 8`, a V8's
   numbers from its workbook; the block itself stays the donor's until N3 models it): Data/Fix/works.json, drains, filler necks, oil leaks, engine_parts.json, Pipes.cpp,
   the fault model and chart (Tools/diagnosis/engine_chart.py), sound layered over the start sounds. Tell
   the V3 thread before touching EngineFaults.inl, EngineParts or DIEngineAudio.
   **Its own faults (N2b, the Gunner):** the workbook's faults the game didn't have are added as the V3
   pilot's were, dealt by name only (`bEstate` false) so no other truck is found with them; its wreck deals
   them in N5. Each is a quantity on a part with a sim effect, a board check that can be done in the game
   (an observer, a Recorder way and aim or drive test) and a help page. The Gunner's: `deadTankPump`
   (fuelPump "dead", check `fuel-pump-listen`), `splitDiaphragm` (carburettor "diaphragm", `carb-piston`),
   `wornCamFollowers` (engine "followers", `listen-top` answers "clatter"), `blowingManifold` (cylinderHead
   "manifold", `manifold-look`; `ManifoldBlow()` is there for its sound) and `stuckDiffLock` (axle1 "lock",
   `RunningGear::DiffLockIn`, drive test `lock-turn` in running.json). Engine faults: run engine_chart.py
   twice, then Tools/fix/engine_diagnosis.py and Tools/diagnosis/make_help.py. Running gear faults: hand-edit
   running.json, GearDiagnosis.inl and its help topic; a gear diagnosis's Order must be unique (engine
   faults own 26-129).
4. **N3.** Body and cab in Blender (`Tools/vehicles/rebuild/blender/lr101.py`, kit_vehicle.py), interior,
   seats, cab controls, lights, CB, mirrors, wipers, damage outline, exhaust; rebuild checks on the PC.
   **Its own layout first (N3a, the Gunner):** `Data/Vehicles/<kind>/layout.json` says how each place of the
   donor moves to the new vehicle's proportions (groups with an affine map and piecewise `xPiece`/`zPiece`,
   region boxes for points and whole-truck meshes, `rigid` parts that keep their shape, `rigidScale`).
   Then, in order: `Tools/vehicles/kit/relayout.py <kind>` (every place in vehicle.json, the sim json,
   cabs, seats, cab lights and sets, works, drains, oil leaks, water, engine_parts.json; writes
   layout_plan.json and `applied`, take `applied` out to run again from a clean checkout),
   `relayout_meshes.py <kind>` (the part meshes, the whole engine and the look-at `_assembled.glb`),
   `rebuild/finish_vehicle.py <kind>`, `vehicle_upgrades/upgrades.py --kind <kind>` (its POINTS row),
   cab_lights.py, mirror_glass.py, wipers.py (a stand-in's wipers follow the layout), radio
   place_cab_sets.py, part_collision.py <kind>, wear/bake_wear.py <kind>, check_rebuild.py --lock <kind>,
   then the manual. Generators that rewrite every kind: keep only the new kind's changes. Hand-set places
   (Pipes.cpp, Damage.cpp stations) are set by hand. The stretched stand-in body parts where two groups
   meet: its changes.json `floating` allows that until N3b gives it its own body.
   The driver's place keeps its size (SimTest Avatar and Cab sit the player in it), so the cab's heights go
   by a `yPiece`: from floor to cushions the stand-in's legroom is pressed (the Gunner's floor sits high over
   its front wheels), from the cushions up nearly full size, and the roof comes to 2.2 m (the real one 2.14).
   The cab's `xPiece` puts the seats outboard of the engine cover; `leverGroups` stand the floor levers on
   the cover and keep the hand throttle and winch lever within reach. Its driver's window is wound up, as the
   Drover's. Seats.json's floor is the one SimTest measured on it (91 cm).
   **Its own body (N3b, the Gunner):** `Tools/vehicles/rebuild/blender/<kind>_body.py` builds the body parts
   again in the vehicle's final frame, after relayout_meshes.py (every pivot and bolt it reads is already
   the new vehicle's), and writes them over the moved stand-ins; then `Tools/vehicles/kit/swap_assembled.py
   <kind> <parts>` puts them in the look-at `_assembled.glb`. The rest of the run is as above. The Gunner's:
   flat roof (no hatch, the roof kits stand on it), cab sides, back, front-hinged doors with two sliding
   panes, a two-pane screen, the flat front panel with the headlamps set back in square boxes and two
   louvred intakes, a flat grille, flat-topped wings stepped down under the lamps, a channel bumper; and
   `fixed` less the stand-in's bonnet seal. Engine cover, interior and V8 follow (N3c, N3d).
5. **N4.** Data/Sim/Vehicles/lr101.json on Chaos, water (swimming for the Stalwart style one), recovery.
6. **N5.** Prices, look, help, despatcher, upgrades that fit it, the wreck's lie and rumour (Data/Director).
   Drop each place from `standIns` as it becomes the vehicle's own; `stage` moves on.
7. **N6.** The person plays it; what was learned goes back into this kit.

## Places that are not data

`Source/DeadIron/Sim/TruckSound/Pipes.cpp` (exhaust pipe sound) and `Sim/Condition/Damage.cpp` (dent
outline) are code tables; `new_vehicle.py` adds the donor's line again under the new kind, marked
STAND-IN. A few hands-off tests name a kind to spawn (the Ranger, the Scout); they need no new line.

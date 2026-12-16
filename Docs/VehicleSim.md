# The truck sim

Dead Iron's own truck model, ported from TypeScript (`src/sim/vehicle.ts`, `driveline.ts`, `engine.ts`,
`systems.ts`, `turbo.ts` at commit 64766a9) to plain C++17 with no Unreal types. It is not Chaos Vehicles:
it is Dead Iron's ray-cast truck, so she drives, digs in and stalls exactly as she did in the browser.
Owner: the truck sim thread (Docs/LAYOUT.md).

In the game (since Q5, Docs/TruckPhysics.md) each truck's body is a Chaos rigid body: the step runs with an
`ExternalBody`, sums what her wheels, driveline, water and pulls do to her, and hands that to Chaos, which
moves her and meets the world by her real shape. Without one (the tests here) the step moves her itself.

## Where things are

| Path | What |
|---|---|
| `Source/DeadIron/Sim/Vehicle/Truck.h/.cpp` | `TruckSim` (one per kind: her kit worked out once) and `TruckState` (one per truck: plain data). `TruckSim::Step` is Dead Iron's `stepTruck`. |
| `Source/DeadIron/Sim/Vehicle/EngineModel.h`, `Engine.cpp` | The diesel, starter, batteries, fuel, oil, cooling, turbocharger and the automatic clutch. |
| `Source/DeadIron/Sim/Vehicle/Driveline.h/.cpp` | Engine, clutch, gearbox, transfer box, diffs and lock, brakes and tyres solved together (implicit, fixed size, no allocation). |
| `Source/DeadIron/Sim/Vehicle/Ground.h` | What the sim asks of the world: `ITerrain` (height, normal, softness, surface, posts and trees) and `IDig` (the dig map: ruts). |
| `Source/DeadIron/Sim/Vehicle/GridTerrain.h/.cpp` | A place on a grid, read exactly as Dead Iron reads one (the tests' proving ground). |
| `Source/DeadIron/Sim/Vehicle/VehicleSpec.h/.cpp`, `SimJson.h/.cpp` | A kind's tuning, loaded from JSON. |
| `Data/Sim/Vehicles/<kind>.json` | Every kind's tuning (Dead Iron `CONFIG.truck` and `CONFIG.vehicles`, laid over as `specs.ts` does). Names are Dead Iron's: look a number up in its `config.ts` for what it means. |
| `Data/Sim/Vehicles/_world.json` | What is no one vehicle's: the mud, what the dig map does to a wheel, the tick. |
| `SimTest/Vehicle/` | The tests, and the traces and proving ground they replay (`data/`). |
| `Tools/vehicle_sim/` | The recorder that makes the traces and the JSON from Dead Iron's TypeScript. |

## Using it

```cpp
DeadIronSim::VehicleSpec Ranger;  DeadIronSim::VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Ranger);
DeadIronSim::SimWorld World;      DeadIronSim::SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World);
DeadIronSim::TruckSim Sim(Ranger, World);                 // one per kind, shared by her trucks
DeadIronSim::TruckState T = Sim.NewTruck("truck-1", X, Z, Yaw, Ground);
// each 60 Hz tick, on the host only, every truck:
T.Throttle = ...; T.Steer = ...; T.Gear = ...;             // the controls (players' inputs)
T.Events = 0;
for (int k = 0; k < 4; ++k) Sim.Step(T, 1.0 / 240, Ground, Dig, &OtherTrucks);
```

- Frame: Dead Iron's: metres, +Y up, -Z forward, +X right. The Unreal actor converts at the boundary.
- The step is deterministic (same inputs, same bits) and costs about 4 us per truck per small step here,
  0.14 ms a tick for eight trucks.
- Parts and faults are data on `TruckState`: `Gone` (slots and places with nothing in them: `"wheel2"`,
  `"engine"`, `"gearbox"`, `"starter"`...), `Fit` (a part in a slot that differs from her own: its wear and
  faults, by Dead Iron's names: `starter.weak`, `engine.compression`, `fuelFilter.water`, `wheel1.perished`...),
  `MassOff` (the mass of what is gone). The teardown work changes these; the step reads them each time.
- Outside pulls (a winch cable, a rope) are `TruckState::Pulls`, world forces at world points, set each tick.

## What is ported, and what is not yet

Ported (stage 1): wheeled kinds of four or six wheels; suspension and bump stops; tyres with their brush,
pressure and flats; the diesel with its starter, batteries, governor, misfires, fuel, oil, cooling and turbo;
the automatic clutch; gearbox and range; four-wheel drive, the six-wheeler's bogie, diff locks (front too
on a kind that has one); brakes, handbrake (a car's part-way pull too), seized brakes; mud, grass and turf,
sinkage and digging in; the dig map's ruts through `IDig`; her body, axle ends and tyre faces on the
ground; posts and trees; air drag; central tyre inflation; water and wading (below); tracks (the Thane:
Docs/Tracks.md).

Not yet: the soft shell (`softBody.ts`: her rigid body points are used, as Dead Iron
does while it sleeps), transporter decks, drive-up
ramps, bridges, a petrol engine's ignition. The winch and planks are stepped through `Step`'s `IWinch` and
`IBoards` (Sim/Recovery, Docs/Recovery.md). Trailers on a drawbar or a ball coupling are ported
in `Hitch.h` (Docs/Trailer.md); Dead Iron's Sixty has her tuning since V5 (Docs/Haul.md). Where `stepTruck` does one of these, `Truck.cpp`
says "(Not ported: ...)" at that place.

## The tests: traces from Dead Iron

`SimTest/Vehicle/data/traces/*.json` were recorded from Dead Iron's TypeScript sim at 64766a9 by
`Tools/vehicle_sim/record_traces.rec.ts`, on Dead Iron's proving ground. Each trace is:

```
{ name, note, kind, start: {x, z, yaw}, setup: {systems, engine, faults}, dig, dt, substeps, every,
  massOff, ownWear, cooling, initial: <the TruckState Dead Iron made>,
  controls: [{tick, control, value}],     // applied before that tick's steps
  events:   [{tick, kind}],               // start, stall, click, clunk...
  samples:  [{tick, pos, quat, vel, angVel, speed, engine: {...}, systems: {...}, wheels: [{omega, length, load, sink, ...}]}] }
```

`vehicle_test` makes the same truck, replays the controls through the same loop, and checks her pose,
velocity, revs, wheel spins, springs, loads, sinkage, coolant and events against every sample. On GCC she
follows Dead Iron to about 1e-13 m over 45 s (the tolerances allow 1e-4 m for other compilers). The traces:
standing, starting, lane D flat out and braking, circles on grass, the hill in low range, the soft section,
the humps and split mud with the diff lock, the bog, reversing, the Scout (both diff locks), the Carrier
(six wheels, turbo), a sick truck (cold, air in the line, weak starter, worn engine: she catches, stalls and
misfires), and `ruts` (driven with the dig map, the Ground thread's `FDigMap`, fresh from tick 0).

```
cmake -S SimTest -B build/simtest && cmake --build build/simtest --config Release
ctest --test-dir build/simtest -C Release --output-on-failure -R vehicle
build/simtest/Vehicle/vehicle_test soft -v      # one trace, every sample
```

To record again (after porting more of Dead Iron, or adding a drive): `Tools/vehicle_sim/README.md`.

## Water

A truck in water is `Step`'s last argument, an `IWater` (the water contract, `Sim/Water/Water.h`,
Docs/Water.md: surface, depth and current at a point, floods already in). The code is
`Sim/Vehicle/Wading.h` and `Wading.inl` (included at the end of `Truck.cpp`, so nothing that builds the
truck sim needs another file). Two models:

- **Dead Iron's** (a `TruckSim` with no `SetWater`): its W2 wading exactly. Her body is 18 points
  (2 across, 3 along, 3 up between `water.bottom` and `water.top`); each under the surface is buoyed by
  its share of `water.float` of her weight and dragged against the water's motion, so a current pushes
  her. Her engine's air intake (`intake` in her JSON, from Dead Iron's `works.ts`; her snorkel's head
  when `snorkel` is not in `Gone`) under the water or her bow wave is `TruckState::Wading`, which drowns
  her engine (`Engine.cpp`: hydraulic lock past `drown.lockAt`, a bent rod over `drown.bendRpm`, blown
  out with `Systems.Cracked`). Checked by four traces recorded from Dead Iron with water laid on the
  proving ground (`Tools/vehicle_sim/record_wading.rec.ts`: a ford on lane D at 1.5 m/s, a pond on lane A;
  `SimTest/Vehicle/ribbon_water.h` is Dead Iron's `waterAt` for them): the Ranger fording, the Scout
  drowned at speed, the Scout with her snorkel, the Ranger in the pond. All match to about 1e-13 m.
- **Dead Iron UE's** (`SetWater(&WaterTuning)`, `Data/Sim/Vehicles/_water.json`; the game uses it):
  - her own body's box (per kind `bottom`/`top`), buoyant by the share of it that keeps water out
    (`sealed`; the heavy kinds float as Dead Iron's do, the Scout and the Wayfarer more), less as her
    cab fills (`TruckState::Flooded`, `floodRate`, `drainRate`);
  - drag from her own frontal, side and underside areas against the water's motion (as its square),
    so it builds with depth and speed and a current shoves her broadside far harder than nose on;
  - her tyres: the air in them floats them, the water drags on them;
  - wet brakes (`WheelState::BrakeWet`: a drum under water loses `brakes.fade` of its bite, dries in
    `dryTime`, faster braking while rolling);
  - damp electrics: water over her starter (`electrics` height per kind, 0.55 of her intake's by
    default) is the fault `starter.damp` (a weak crank, 0.8 of it added to `starter.weak`; batteries
    leak down), drying over `dryTime` s, faster running warm;
  - water in her fuel: her filler (per kind, from Data/Fix/works.json) under water adds to the fault
    `fuelFilter.water` Dead Iron already has.
    Her tank's vent stands `water.vent` (her own JSON, 0 as she comes) above her filler: raised
    breathers (a vehicle upgrade) lift it;
  - her exhaust: her outlet (`water.exhaust`, m up her design frame, per kind) under water while her
    engine is stopped (not turning, not on the starter) lets water run back up into her cylinders, the
    same `engine.water` as her intake drinks (`exhaust.seep` per s per m under). Running, it blows clear.
    A stack exhaust (a vehicle upgrade) lifts the outlet.
  `SafeWadeDepth(spec, snorkel)` is her safe ford at a walk (intake height times `wadeShare`, Dead Iron's
  `access.ts`), for anything that grades fords. `SimTest/Vehicle/wading_test.cpp` checks each kind's safe
  ford and drowning depth, a car floated off in spate (and a Ranger not), broadside against nose-on
  current, drag building with depth, wet brakes and drying, damp electrics, water in the fuel, a drowned
  engine put right by cracking her injectors, a bent rod when drowned at speed, and the cost (about 5 us
  a small step in water).

What the sim leaves for the water's looks (every step, both models): per wheel `WheelState::WaterDepth`
(water over the tyre's foot) and `WaterSurface`; per truck `Wading`, `WaterLine` (how high the water
stands up her body, m up her design frame, 0 dry), `Bow` (her bow wave) and `Flooded`. `ADITruck`
replicates them in her snapshot (whole cm) and every machine reads them as drawn: `Wheels()[i].WaterDepth`
(and `.Sink`, `.Soft`, `.Slip`), `WaterLine()`, `Wading()`, `BowWave()`, `Flooded()`, `IsInWater()`, and
`DesignFrame()` (her design frame in the world: local Z up her, the water line is local Z = WaterLine() * 100).
The host passes `UDIWaterSubsystem::WaterOf(this)` to every truck's step (null on dry levels). Her
driver's line on screen says how far up her the water is, in red while it is at her intake.

On foot: `Sim/Wade/OnFoot.h` (`Wade`, `WadePace`): pace by depth (about half at the knees), the
current's drag on the part of them under water against their feet's grip (weight less the water's lift),
swept off past it (where flood guidance puts it: depth times speed about 0.75 to 1.1 m^2/s), swimming
past the chest. `Wade/UDIWadeComponent` on `ADICharacter` applies it where their movement runs (host and
their own machine) from the same water, so nothing more is replicated: `SetWaterPace` scales their walking
and running speeds and the push is a force on their movement.

## In Unreal: `Source/DeadIron/Vehicle/`

| File | What it is |
|---|---|
| `DITruckFrame.h` | The one frame rule: UE = (sim.x, sim.z, sim.y) × 100 cm; a quaternion (x, y, z, w) is Unreal's (−x, −z, −y, w). Her nose (sim −z) is Unreal's −Y in her own frame. The Ground thread uses the same rule. |
| `DITraceGround.h/.cpp` | `ITerrain` by line traces: object type **WorldStatic** only, from 50 m above her to 200 m below, on a 12.5 cm lattice read bilinearly (kept until 120,000 points). Tags on the hit component or actor: `DISoft=0.6` (softness 0..1), `DISurface=Grass/Gravel/Hard/Earth`; `DINotGround` is skipped (the rut mesh: the sim adds the dig map itself). Defaults: softness 0.1, grass. |
| `DITruckSubsystem.h/.cpp` | A world subsystem. The host steps every truck in one fixed 60 Hz loop of 4 small steps (at most 8 ticks caught up in a frame), in the order they arrived, each meeting the others as posts (`TruckSim::AsPosts`, Dead Iron `truckAsPosts`). Loads each kind's JSON once (both sides). `SetDig(IDig*)` takes the Ground thread's dig map on the host. `SetTerrain(const ITerrain*)` lets a level that knows its ground exactly (the estate's `FEstateGround`) replace the traces on the host (null: traces again); `GroundAround(y)` is what every reader asks. A level with no truck gets a Ranger near its first player start (not the one tagged `Title`), side on, on the first spot `ClearFor` finds free of anything solid above a hand's breadth over the ground (in the yard, a static block under her tail is ground to her and stood her tipped). Console: `DI.SpawnTruck [kind]`. |
| `DITruck.h/.cpp` | The truck, a replicated pawn. Host: her `TruckState`, drawn between her last two ticks. After each tick a snapshot (pose, velocity, springs, wheel spin and steer, rpm, speed, controls, running) replicates at 30 Hz; clients draw 6 ticks (100 ms) behind the newest, interpolating. The driver's client sends the whole control set unreliably on change and every 0.1 s. Engine and truck events go out as an unreliable multicast (for the sounds). Drawn by the Vehicles thread's part meshes (`Data/Vehicles/<kind>/vehicle.json`, imported to `/Game/Vehicles/<Kind>/SM_<Kind>_<part>`): one component per part named by its id, turned yaw 180 and placed at `ToUnreal(pivot - Com)` (pivot from glTF: design = (-x, y, -z)); wheels spin, steer and ride their springs, beam axles follow their wheels, the fan turns with the revs; springs and prop shafts stay at rest; `leftOff` parts are not hung and `addon` ones start hidden. `PartMesh(Id)` and `ShowPart(Id, bShown)` are for the teardown; `DrawnWheels`/`Wheels()` give each wheel as drawn this frame on both sides (foot, forward with steer, slip, contact), for the thrown mud. Her tyres squash from their pressure and load (Docs/VehicleLook.md): the snapshot carries each tyre's Flat and Sag in mm, each drawn hub is lower by its Sag, the wheel meshes' custom primitive data drives the rubber's shader, and a wheel's foot is where the squashed tread meets the ground. Trucks are listed in the subsystem on both sides (`AllTrucks()`), stepped only on the host. A kind not imported yet falls back to a box and cylinders. The box stays, hidden, as what people bump into. |

Getting in and out: on foot, **F** by her driver's door (her left, beside the cab) gets into the seat
(`ADICharacter::ServerBoard` finds the truck, `ADITruck::Board` possesses her); **F** in the seat gets
out. A player who leaves the game from a seat is put back on foot first (`ADIPlayerController::PawnLeavingGame`), so the truck stays.

Driving keys (Dead Iron's): **I** master switch, **E** starter (hold), **O** stop knob, **W** throttle,
**S** brake, **A D** steer, **Space** handbrake, **Left Shift / C** gear up / down, **R** range,
**T** four-wheel drive, **K** diff lock, **] [** hand throttle, **V** cab or chase view. A pad: triggers
are the pedals, left stick steers, shoulders change gear, X starter, B handbrake, Y out. A line at the top
of the screen shows speed, rpm, gear, range and switches (a debug message, until the HUD has a dial).

Not yet in Unreal: posts and trees from the level (only other trucks are posts), client-side
prediction for the driver (a client drives 100 ms behind), doors and bonnets opening on the models, springs and shafts that move, sounds, and staging `Data/Sim/Vehicles` in a packaged build (the editor and
PIE read it from the project folder).


## Lamps

`Vehicle/DITruckLamps` (every machine, from `ADITruck::ShownControls`): `FDITruckControls::bLights` is the
headlamps' switch (EDIKey::Lights, L; pad LB + X; the cab's `lamps` control). With the master switch on:
two spot lights from her `lampL` / `lampR` (1400 lm, 27 degree cone, dipped 5 degrees; the left casts
shadows), their `lamp_lens` glass lit, and her `lamp_red` glass dim (tail lamps). The foot brake over 5 %
with the master switch on makes the red glass bright (brake lamps; Dead Iron had none). The glass glows
through the vehicle look's `Lit` parameter (`Tools/ue_build_vehicle_materials.py`, bare.hlsl) on a dynamic
instance of each lamp slot. A trailer's lamps follow her tug's switches. Checked by `-DIStartTest`
(start:lamps, start:brake-lamps) and `-DIBayTest` (bay:lamps, bay:brake-lamps).

## What you bump into

People on foot used to meet one box round the whole truck, so nobody could lean in over an engine even
with the wings off. Now (`Vehicle/DITruckReach`, `Sim/Vehicle/BodyReach`) every part that comes off has a
box of its own on the Pawn channel, hung on the part (it opens, swings and goes with it: a part hidden by
the teardown has no box), and her `shell`, `fixed` and `fixtures` are her old body box cut back to start
behind her engine (`CutBodyAtBay`). Her `Body` box no longer answers to Pawn but still answers every other
trace. Looking down (8 to 20 degrees and more) into a truck within 2.5 m, the walker's eyes lean in along
the look up to 55 cm, as far as a 10 cm head goes clear (`Game/DICharacter::Lean`, `FLean`), so the dot
stays on what is looked at. `SimTest/Reach` checks every bonneted kind from her own part bounds:
`-DIBayTest` (bay:part-boxes, bay:stand-in, bay:lean) checks it in the game.

Climbing (0.5.0, the person: "a clip box ... stopping me from climbing up the side of a vehicle"): the
part boxes can be stepped up onto (`CanCharacterStepUpOn` yes), and the Jump key facing a truck climbs
onto a ledge 35 cm to 1.85 m up within 80 cm ahead (a wing, a tyre, a bumper). One press scrambles on
from there (0.5.2, the person: "I cant jump onto the bonnet to access a vehicle"; the Ranger's bonnet top
is 1.93 m up, over the old 1.6 m limit): up to three steps, each a knee up of at most 60 cm from a ledge
you could stand on or 1.1 m from a foothold you could not (a bumper, a tyre under her wing), ending on the
highest top with room, no more than 2.3 m up (so onto her bonnet, not on to her cab roof). The rule is
plain C++ (`FindClimbPath` in `Sim/Vehicle/BodyReach`, given a ray and a room test); the game feeds it
Unreal's traces (`ADICharacter::FindClimb`; the host checks and moves them too, `ServerClimb`), the tests
her part boxes. `SimTest/Reach` checks every bonneted kind has places to climb onto, that from up there,
leaning in, her stop lever is in a hand's reach, and that one press beside either front wing or in front
of her ends on her bonnet (Ranger, Surveyor, Carrier, Scout, Wayfarer, Colossus). `-DIBayTest` bay:climb
climbs her right wing; bay:climb-bonnet climbs her bonnet from in front with one press; the release gate
(`Tools/release/package.ps1`) runs it.

Beds and decks (0.18.0, the person: "I should be able to jump onto the bed of the ranger"): her body box ran a
cab's height over her open bed or deck, so behind her stood a 2.6 m wall. `CutBodyAtFloor` stops the body box
at her load floor's front (`loadFloor` in Data/Sim/Vehicles/<kind>.json) and puts a box under the floor, its
top the floor's, to her tail (`Reach_UnderFloor`; a deck from her front on: the body box itself comes down to
it). The bed's sides, headboard and tailgate are part boxes as before. Not done for a floor under her `roof`
(behind a car's seats) or a tilt bed (its plate carries its own box). With her tailgate let down, one press of
Jump from behind ends on the floor (Ranger, Gunner 1.6 m; Carrier 1.5 m; Drover 1.6 m). Shut, the Ranger's
tailgate is 2.2 m up, past a jump. A floor higher than a ledge (the Colossus's bed, 2.45 m; the person: "I
should be able to jump up, like i do on the bonnet", no step) is pulled up onto straight from the ground, up
to 2.5 m (`FClimb::MostOntoFloor`): only a top tagged as her load floor (`UDITruckReach::FloorTag`), never a
roof. `SimTest/Reach` checks it.

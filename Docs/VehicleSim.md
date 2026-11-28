# The truck sim

Dead Iron's own truck model, ported from TypeScript (`src/sim/vehicle.ts`, `driveline.ts`, `engine.ts`,
`systems.ts`, `turbo.ts` at commit 64766a9) to plain C++17 with no Unreal types. It is not Chaos Vehicles:
it is Dead Iron's ray-cast truck, so she drives, digs in and stalls exactly as she did in the browser.
Owner: the truck sim thread (Docs/LAYOUT.md).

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
ground; posts and trees; air drag; central tyre inflation.

Not yet: tracks (the Thane), the soft shell (`softBody.ts`: her rigid body points are used, as Dead Iron
does while it sleeps), water and wading, the winch, trailers' drawbars, transporter decks, planks and
ramps, bridges, jacks, a petrol engine's ignition. Where `stepTruck` does one of these, `Truck.cpp`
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
misfires), and `ruts` (driven with the dig map: skipped until `Sim/Ground` has its `DigMap`).

```
cmake -S SimTest -B build/simtest && cmake --build build/simtest --config Release
ctest --test-dir build/simtest -C Release --output-on-failure -R vehicle
build/simtest/Vehicle/vehicle_test soft -v      # one trace, every sample
```

To record again (after porting more of Dead Iron, or adding a drive): `Tools/vehicle_sim/README.md`.

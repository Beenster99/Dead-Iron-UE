# Trucks on Unreal physics (Chaos)

Quality plan stage Q5 (8 Dec 2026, "best": the trucks on Unreal's own physics, all trucks together).
The person chose "ours, inside Chaos": Chaos owns each truck's body, collisions and contacts; Dead Iron's
own engine, gearbox, diffs, tyres, mud, water and faults (Docs/VehicleSim.md) drive it, applied as forces
inside every Chaos substep. This is how Epic's own Chaos Vehicle plugin works internally; its stock
drivetrain was the alternative offered and declined (it has no 6x6 bogie, transfer box, diff locks, tyre
pressure or our faults).

## What is Chaos's

- **Her body.** `ADITruck`'s root (`Chassis`, a small box of no collision at her centre of mass) is a
  simulating Chaos rigid body. Her part meshes are welded to it by their own simple collision (convex
  hulls for lumps, boxes for panels: `Tools/ue_build_workshop.py` `part_collision`), so she meets the
  ground, walls, posts, trees, loose things and other trucks by her real shape, and rolls, tips and
  settles under Chaos. Not welded: what moves every frame (wheels, axles, hubs, the fan, a tank's road
  wheels and plates), her cab fittings, her engine bay's insides, and parts hung on another part.
- **Her mass.** `ADITruck::ApplyMass`: her kind's mass less what is off her (`TruckSim::BodyMass`), her
  kind's inertia, her centre of mass at the root's origin. Applied again whenever a part is welded on or
  off (Chaos recomputes mass from the shapes then) and whenever her mass changes.
- **Collision channel.** Part shapes are object type `DITruck` (`ECC_GameTraceChannel1`, Config/
  DefaultEngine.ini). They block WorldStatic, WorldDynamic, PhysicsBody, Vehicle, Destructible and
  DITruck; they ignore Visibility and Camera (hands and eyes aim as before) and Pawn (people on foot
  still bump into `Vehicle/DITruckReach`'s per-part boxes). Her old `Body` box stays query-only for
  traces that look for trucks.
- **Teleports.** Anything that puts her somewhere by writing her `TruckState` (righting, the Carrier's
  deck, tests) is noticed at the next substep and handed to the body (`ADITruck::PhysSync`). Righting
  (`TruckSim::Right`) stands her on the slope under her wheels (to 30 degrees) and lifts her until every
  wheel and body point is 10 cm clear: stood level on a bank, a long truck's uphill end was in the ground
  and Chaos threw her back over. She is stood on what she lay on (a deck, planks, the test pad: a trace
  for movable things' tops), not the estate ground under it. Wheel casts take only tops (faces under 60
  degrees): a truck's flank taken as ground let a Scout's springs lift her onto a Ranger she pushed.

## What is the truck sim's

Every Chaos substep (`[/Script/Engine.PhysicsSettings]`: synchronous, substeps of at most 1/240 s, as
the sim was tuned), `FDITruckSimCallback` (`Vehicle/DITruckPhysics.cpp`, a Chaos sim callback) calls
`UDITruckSubsystem::PhysicsSubstep`. For each hitch group it reads her pose and velocities from the
body, adds her outside pulls (winch, hoist, push, hitch: unchanged), and runs `TruckSim::Step` with an
`ExternalBody`: springs, tyres, driveline, engine, brakes, mud, digging, snow, water, jacks, air drag
and pulls are summed into one force and torque about her centre of mass, which go onto the body. The
step does not move her, and does not use her old body points or posts (Chaos has her real shape).

The wheels still read the ground from `ITerrain` and the dig map, exactly as before (estate heights,
ruts, softness, snow). `FDITruckWheelProbe` also sweeps each wheel (a sphere of its radius down its
spring's line) against made things: other trucks' parts and physics bodies. Where one stands higher
than the ground, the wheel stands on it, hard and undug: she can drive onto another truck's deck or a
loaded trailer's bed by its real shape.

A truck with no Chaos body (built with no model and no box, or held by a hands-off test with
`TestGlide`) is still stepped and moved by the sim alone, as Dead Iron does.

## Threads

Physics is synchronous: the solver's task overlaps only `TG_DuringPhysics` on the game thread.
**Rule: no game code reads or writes a truck's `TruckState` in `TG_DuringPhysics`.** Tick in
`TG_PrePhysics` or `TG_PostPhysics` instead. `DITruckPhysics::InStep()` says when the trucks are being
stepped.

The step's hooks (`IDITruckStepHooks::BeforeStep`, `IDITruckPulls::AddPulls`) run on the physics thread,
inside the substeps. They must only read what was made ready on the game thread: no component lookups
(`FindComponentByClass`), no map inserts, no rebuilding shared lists. A pulls source does that in
`IDITruckPulls::PrepareStep`, called once a tick on the game thread before the step (8 Dec: Haul's
`AddPulls` walking a truck's components tripped "Container has changed during ranged-for iteration").

## Resting

A truck alone (no trailer, no pulls), parked (no throttle or starter, handbrake or brake on, or engine off
in gear) and still for 120 substeps (half a second) is held asleep: Chaos leaves her out of its collision
work, her wheel casts are not swept again (each wheel reads its last finding), and her sim still steps
(engine, fluids, cooling) with her forces kept off her body. Her controls, a pull, a teleport, a jack under
her pumped, let down, set or taken away (or an axle stand set), or Chaos waking her at a touch wake her at
once. (17 Dec: with no wake for the jack, a jack pumped under a parked truck counted up and lifted nothing.) (8 Dec, build 30: nine parked trucks' 26-hull bodies against the
ground every 1/240 s held the game thread at 22 ms on load.)

The physics thread never reads the game thread's truck lists: each tick's groups, their wheel casts' trucks
to look through, and their hitch members are copied with StepGroups on the game thread; a guest's bodies are
copied each frame under a lock.

## Far away

A truck (or a truck and her trailer) with no player's body or camera within 300 m is held asleep and her
sim paused: no forces, no wheel sweeps, no engine, fluids or cooling, her speeds zeroed. When anyone comes
within 250 m she wakes (or stays asleep, if parked: "Resting" above). Something pulling her (a winch, a tow)
keeps her awake wherever she is. This is the usual physics level-of-detail of open-world games: nobody can
see a truck that far off move. 9 Dec: every truck the director put out on the estate was stepped 240 times a
second, and the PR 566 test build ran at 11 fps. Logged as "far from everyone: held asleep" / "someone near: awake".

## Co-op

Every machine's truck body is a Chaos body. The host simulates; guests simulate too and are pulled to
the host's pose by Unreal's physics replication (`EPhysicsReplicationMode::PredictiveInterpolation`,
physics prediction on). Between corrections a guest's body is driven by the host's last force and
torque (`FDITruckSnap::Force`, `Torque`) and has the host's mass (`MassKg`). Loose things use the same
replication mode, so cargo on a guest's view of a bed does not fight it. The snapshot still carries the
wheels, engine, water and controls for drawing.

## Attach points

For the physical ropes (thread "Make cargo, ropes and canvas physical"): scene components on her body,
`ADITruck::AttachPoint(Name)`, from her kind's tuning: `Fairlead`, `WinchDrum` (0.3 m behind it),
`RearFairlead`, `TowFront`, `TowFrontLeft`, `TowRear`, `Hitch` (her rear tow hook), and lifting eyes
`Eye_Left`, `Eye_Right`, `Eye_RoofLeft`, `Eye_RoofRight`. A rope's Chaos constraint fastens to the root
body at one of these. `PtoPowerKw()` is her engine's power now; `SetPtoLoadNm()` loads her engine from a
drum on her power take-off (`TruckState::PtoLoad`, added to the Sim/Recovery winch's own drag).

## Tests

- `SimTest/Vehicle/vehicle_test` and the other trace tests: the sim moving her itself, unchanged against
  Dead Iron's traces.
- `SimTest/Vehicle/external_body_test`: the same truck moved by an outside integrator from the forces
  handed out is the same truck (Ranger and Carrier, straight and circling); a made thing under her
  wheels carries her, hard and undug, and she settles on the ground when it goes.
- `Tools/chaos_drive_test.ps1` (`-DIChaosDriveTest`, `Vehicle/DIChaosDriveTest.h`): every drivable kind on
  the estate in turn: her Chaos body and welded parts and mass, at rest on all wheels without bobbing,
  started, driven 12 s changing up (Chaos's speed agreeing with her sim's), braked (nose dips), turned
  (leans, stays up), run slowly into a parked Ranger (no passing through: none of her outline points, 30 cm in, inside its
  real shape; no climbing onto it; shoving it round is allowed), laid on her roof (stays down)
  and righted. Never under the ground, never flying apart. `-OffScreen` needs no screen; `-Kinds a,b`
  runs only those. Screenshots in `Saved/Screenshots/chaos_<kind>.png`.
- `Tools/park_test.ps1` (`-DIParkTest`, `Vehicle/DIParkTest.h`): parked on the estate's own ground, not
  the pad (9 Dec: a Ranger stood for the cargo test rolled away with her handbrake on). Each kind, handbrake on,
  out of gear, nobody in her: 9 m in front of the player, then nose down a 6-12 degree slope. She comes to rest
  within 15 s and moves under 30 cm in the next 10 s. Every second a "park test:" line with each wheel's
  load, spin, slip, brush, sink and softness. `-NoChaos` for comparing with the old sim-moved trucks.
- The Unreal hands-off tests run on Si-Beast (package.ps1 gates).

## Dug ground

The dig map's ruts go to 1.2 m (the deep mud work, Docs/Ground.md), but the terrain tiles' collision is
the ground as surveyed. So every truck carries `ADIDugGround` (`Vehicle/DIDugGround.h`): a collision
mesh 24 m across on a 25 cm grid of the survey plus the dig map's `HeightAt` (berms in), centred under her,
made again when she has moved 5 m from its middle or every 0.2 s while she moves or spins her wheels
(async cooking). It is object channel `DIDugGround` (`ECC_GameTraceChannel2`), met by trucks' parts only,
never drawn. Within it, her body's contacts with the terrain tiles (tag `DIEstateGround`) are switched
off in the same Chaos callback's contact modification, so in a deep rut she rests on its floor and her
axles drag on its walls and berms. Every machine has one per truck (guests keep a copy of the dig map).
Levels without a ground survey have none: their trucks meet the level as it stands.

## Collision from real pieces

Each part mesh is imported with one simple collision: a box for a small part or a panel, otherwise one
26-sided hull (Tools/vehicles/ue_import_vehicles.py). Welded into a truck's Chaos body, the hull of a hollow
part is a solid block. That covers her 'fixed' frame (one hull for the whole truck), a bed with sides, a tilt's
hoops, a hard body, a roll cage and a roof rack. The block fills her bed or roof, so anything put there starts
inside her and Chaos throws it out. On build 30's reruns, a generator set on the Ranger's bed was thrown 3.7 m
up and knocked her over.

Tools/vehicles/part_collision.py finds every part whose own collision takes more of a load space (her
loadFloor and roofLoad, Data/Sim/Vehicles/<kind>.json) than its real pieces do. For each one it builds boxes
from the part's surface:
- voxelise the surface at 8 cm and shrink each box to the triangles inside it;
- merge the boxes in pairs, cheapest in empty space first, never further into a load space than the metal
  already is;
- stop at 40 boxes for a frame and 16 for any other part.

The result is written to Data/Vehicles/<kind>/collision.json, in each part's glTF frame about its pivot.
ADITruck::BuildPieces welds these boxes, tagged DIPiece and attached to the part's mesh, in place of the
mesh's own hull. ShowPart and PartBody weld or release them as the part goes on or comes off.

The Physics workflow runs `part_collision.py --check`. It fails if a part fills a load space and has no
boxes. Rerun the tool for that kind after a vehicle rebuild changes its parts.

## Trucks carried on a deck

A truck on a lorry's ramps or home on its deck is placed by the deck each tick (Sim/Haul/Deck, DeckPlace),
as every truck was before Chaos. While she is, ADITruck::HoldOnDeck makes her body kinematic, and the deck's
loads put her weight on the lorry. Where the deck lets her go (the ramps' foot, or tipped off), she goes back
to Chaos at the speed it left her with (FPhysSync::bWrite). Left simulating and teleported up the rails every
tick, a Ranger shoved the Carrier about (9 Dec: 12 m/s with its handbrake on, 88 degrees of lean read).

## Still to come in this stage

- Rebuild the dug-ground patch only where the dig map changed (`FDigMap::ForEachChangedTile`, deep mud PR).
- The Thane's hull on its tracks, jacks and stands as Chaos contacts, hitches and tow bars as Chaos
  joints.

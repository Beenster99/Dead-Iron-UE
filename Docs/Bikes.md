# Motorbikes

Owner: the thread "Build the motorbikes plan" (plan doc: "Dead Iron UE: motorbikes plan", stages M0 to M8). Folders:
`Source/DeadIron/Bike/` (Unreal), `Source/DeadIron/Sim/Bike/` (plain C++, the riding sim), `SimTest/Bike/`,
`Data/Bikes/`, `Tools/bikes/`. Trails in the map baker (M5) are the trails thread's (`Tools/map/make_trails.py`).

## What the player gets (M0)

- The bikes stand free in a lean-to on the yard barn's back wall (`bike_lean_to` in `Data/Shed/layout.json`,
  modelled in Blender: `Tools/upgrades/blender_kit_models.py`), with a wall-fixed pressure washer. The marker
  `DIBikeLeanTo` (its +X out from the wall, +Y along it) is where `Data/Bikes/places.json` lines them up, 1.1 m apart.
- **F** by a bike's seat gets on (`ADICharacter::ServerBoard` asks `UDIBikeSubsystem::InReach`), or picks a fallen
  one up. **F** on it gets off below 3 m/s; it is left leaning on its side stand.
- A click (Work) in the lean-to, empty-handed, fetches a bike that is more than 4 m from its place back to it, tank
  filled (`UDIBikeHands`).
- The trucks' driving keys: throttle, foot brake = front brake, handbrake = back brake, steering = lean; the pad's
  left stick is lean and (up/down) the rider's weight. View switches the rider's eyes and the chase camera.
- Settings, Gameplay, **Riding realism** (`FDISettings::BikeAssist`, default 0.7): Torque Shed's Assist dial, 0 full
  sim .. 1 easy. The host's is used.
- Fuel burns by Torque Shed's `FuelModel` for the power made; a dry tank stops the engine.

Not yet (later stages): the person's own recorded bike engine (it slots in as the voice's recorded set), off-road ground feel and the dug-ground patch
under a bike (M1), air control, whips and jumps (M2), standing on the pegs, the foot out, ragdoll and the respawn
at the fall (M3), the other bikes (M4: the bought models stay on the PC, never in git), recce beacons (M6), races (M7).

## Engine sound

The bike's engine is the engine voice the trucks have (`Sim/TruckSound/EngineVoice`, `UDIEngineAudio` with
`SetVoiceOnly`: none of a truck's loops, starter or clunks), kind = the bike's id in
`Data/Sounds/Engines/voice/voice.json`, fed from the sim's revs, throttle and starter every frame (`ADIBike::FeedSound`;
a guest from the 30 Hz snapshot). Its seed is the id's hash, the same on every machine.

The sound is Engine Simulator's: the EngineSoundSimulator repo's `corvano_mx` engine (`tools/sync_game.py` reads
`Data/Bikes/*/ride.json`; character `single_450`: 96 x 62.1 mm, 12.5:1, four valves, open race silencer), rendered
and packed there, then `python3 Tools/sound/make_voice.py --bike corvano_mx --pack <EngineSoundPack-x.y.z>` adds only
its set and kind. A kind with no recorded set plays its simulated one on either Settings choice
(`EngineVoice::Setup`). When the person's own recordings come in, they become its recorded set (`BIKES` in
make_voice.py).

## Riding sim

`Sim/Bike/` is torque-shed-ue's `Source/TorqueShedProto/Sim` brought across (BikeSim, TyreModel, BikeSpec,
BikeContacts, BikeHeat, SimMath, FuelModel). Changes are marked `[Dead Iron]`:

- `BikeSim::ExternalBody`: the game owns the rigid body. `SetBody` gives the body's pose and velocities before each
  `Step`; Step works out wheels, tyres, engine, steering, the rider's balance and the crash check as before, and leaves
  its push in `BodyForce` (N, world, gravity left out) and `BodyTorque` (N m about `BodyCom`, which also carries the
  rider's moved weight). `ResolveContacts` is skipped (Chaos does walls, trucks and bikes). Crashed, it pushes nothing.
- `RayHit::Grip`: the ground's own grip (`ITerrain::GripScale`), times the tyre's.
- `Sim/Bike/BikeData`: `Data/Bikes/<id>/ride.json` into a `BikeSpec`.

`SimTest/Bike/bike_ride_test.cpp` rides it on its own integrator and on an outside body integrated like Chaos at
240 Hz, and checks they match (sag, 0-60, top speed, a held lean, braking to a stop, wet grass).

## Physics

As the trucks' (Docs/TruckPhysics.md): the root is one Chaos rigid body whose centre of mass is its origin, its mass
and inertia the spec's (`ApplyMass`). Welded to it: a frame box and two spheres where the wheels are at full travel
(what it lands on when the springs run out). They block the world, trucks, other bikes and people.
`Bike/DIBikePhysics` registers its own Chaos sim callback; each substep the host's bikes step their sims on their
bodies (`ADIBike::PhysicsSubstep`), a guest's get the host's last push between corrections (physics replication,
`PredictiveInterpolation`). Parked, a bike is not simulated: it stands leant 9 degrees on its stand.

The wheels see the ground through `Bike/DIBikeGround`: the trucks' `GroundAround` (survey, lumps, rocks and logs),
the dig map's ruts, and the trucks' wheel probe for made things (decks, ramps, planks). Ground types map to Torque
Shed's surfaces: hard = tarmac, gravel and earth = gravel, the rest grass. (M1: the bike's body still meets the
landscape's own collision, not a dug-ground patch; deep ruts want the patch.)

## Frames

- Sim: metres, right-handed, +Y up; body x right, y up, z back (nose -z). Unreal = (x, z, y) x 100 (`DIBikeFrame`).
  A turn's axis is swapped and negated (the swap is a reflection): sim (x, y, z, w) is Unreal (-x, -z, -y, w).
- Actor: +X right, +Y back (the nose is -Y, as a truck's), +Z up. A bike spawned to face yaw Y has actor yaw Y + 90.
- Model (`model.json`): metres, x forward from the rear axle, y left, z up from the ground; the glb parts import as
  Unreal X forward, Y right, Z up, each group's origin at its pivot, hung on the root at yaw -90.
- Drawn: bars, fork and front wheel turn by +Steer about the steering axis (the sim's front turns by -Steer about its
  own), the fork slides along `ForkPath`, the swingarm follows `RearAxleAt(compression)`, wheels spin about +X.

## Data and tools

- `Data/Bikes/<id>/ride.json`: the spec (masses, geometry, suspension, tyres, brakes, engine curve, gears, tank).
- `Data/Bikes/<id>/model.json`, `parts/*.glb`: from `Tools/bikes/split_bike.py` (bpy), which splits a torque-shed-ue
  `Data/BikesV2/<id>.glb` into moving groups (body, steer, front_hub, front_wheel, swingarm, rear_wheel, shock_top,
  shock_bottom, shock_spring, side_stand) and names each slot `<tag>__s<n>` by its finish.
- `Tools/bikes/ue_import_bikes.py` (editor, after `Tools/ue_build_vehicle_materials.py`): imports them to
  `/Game/Bikes/<Title>/SM_<Title>_<group>` (Nanite, the trucks' bare materials). Then the shed builder
  (`Tools/shed/ue_shed.py`) for the lean-to.
  Run all three with `UnrealEditor-Cmd ... -ExecutePythonScript="G:/Dev/<copy>/Tools/bikes/ue_import_bikes.py all"
  -RenderOffScreen` (forward slashes: a `\b` in the path is eaten). Not `-run=pythonscript -nullrhi`: there the
  materials don't compile and the editor subsystem that sets Nanite is missing (Si-Beast, 18 Dec).

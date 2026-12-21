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
Shed's surfaces: hard = tarmac, gravel and earth = gravel, the rest grass. (The bike's body still meets the
landscape's own collision, not a dug-ground patch. Its Chaos frame box and wheel stops are kept clear of it by the
tyre's dig limit, dirt.json's `maxSink`: the stops are that much smaller than the tyres and the box's floor that much
higher, because in a bog the sim's wheels ride that far below the surveyed surface. With stops the tyres' size,
0.20.2's bike test fell in the bog 2 times in 3: the diving fork brought the front stop onto the hard ground under
the mud at 20 m/s and Chaos threw the bike. `bike_dirt_test` "into a bog at speed" checks the shapes stay 6 cm clear.)

## Off-road (M1)

The knobblies on every ground type go through the trucks' own wheel in the mud (`Sim/Ground/MudContact.h`), so a
bike and a truck feel the same bog, and the ruts one leaves the other drives in.

- `Sim/Bike/BikeSoil`: each wheel, each substep (`BikeSim::Soil`): MudContact's Read, Grip, Peaks, Churn, Drag, Hold
  and Sink with the world's tuning (`Data/Sim/Vehicles/_world.json` "mud"), at a bike's weight. What comes back
  (`SoilOut`): the grip times the tyre's, how late its grip peaks (loose ground peaks later and holds on, so it slides
  and digs in rather than letting go), the mud's drag and churn, a rut's walls (Hold) and how far it sinks. The sink
  presses the dig map (`IDig`), so a bike leaves ruts the trucks feel; it rides lower in a rut already pressed. A bike digs itself in no deeper
  than dirt.json's `maxSink` (0.12 m), deep bog or not: its frame meets the landscape's own collision about 0.3 m up,
  and on Si-Beast (19 Dec) a back wheel spinning flat out in deep mud dug 0.3 m and beached it.
- `Data/Bikes/dirt.json`: the knobbly's bite on each ground type (`bite` x grip, `softLoss` how much soft ground takes
  off, `peak` x its slip peak) and the truck model's drag, churn and bearing scaled to a bike ("tyre"). Swept in
  `bike_dirt_test` (DI_BIKE_SWEEP=1): from rest, 6 s flat out, firm 25-29 m/s, soft 0.54 15 m/s, dry bog 6.6, wet bog 4.8.
- The rider's traction control (Assist) cuts the throttle at the slip the ground grips best at (`Wheel::PeakNow`),
  not the dry tyre's: otherwise it never lets the back wheel dig in a bog.
- Water (`BikeSim::Water`, from the game's `IWater`): drag on each wheel and on the bike's body above 0.15 m, end on
  and side on to the current, which pushes it downstream. Water over the airbox (`intakeHeight` in ride.json, 0.6 m on
  the Corvano) while the engine runs drowns it (`Drowned`): it won't start until fetched back to the lean-to
  (`ADIBike::FillUp`). The trails' burn crossings are about 0.22 m deep: ride them, slowly. A tyre's spray drag grows
  with the square of its speed only up to 14 m/s, where it starts to plane, then falls off with speed (ESDU 83042's
  contaminant drag). Before that, 15 cm of water at 20 m/s stopped the front wheel dead and threw the rider (0.20.2).
  `bike_dirt_test` "a shallow puddle or burn edge at speed": puddles and 15 cm at any speed, 22 cm up to about 40 km/h
  (the rider bracing back, M2).
- Balance in a bog (`ApplyRiderBalance`, BALANCE_SOFT_*): on firm ground the rider's balance fades as the tyres pass
  their grip (a slide); on soft ground it stays, as a back tyre spinning through mud is always past it. Before that a
  bike meeting a bog a few degrees sideways, flat out, was thrown (1 in 6 of the game's bike tests, 20 Dec).
  `bike_dirt_test` "into a bog from 7 m/s crooked". None at full sim, as all the rider's help.
- The front brake on rough ground (BRAKE_LEAN_*): it pulls a leaning bike down, so past 3 degrees further over than the
  rider is leaning it they let go of it, altogether by 8, until it is back up. Not at full sim. With the balance above,
  `bike_dirt_test` "braking on rough slopes" went from 298 falls in 1000 to 13.
- Standing on the pegs (`BikeSim::Standing`, Left Shift / RB toggles it): the rider's body rides on their legs, a
  spring and damper (2 Hz, 0.16 m of travel) between the pegs and the body, so the bumps reach them softened. Sat
  down, the rider is part of the bike. The camera's eye rises with them (`RiderPlaces`, `RiderBob`).
- Roost: each bike's wheels go into the mud fling (`UDIMudSubsystem`, `Sim/Mud/MudFling`, NS_DIMudFling) as a truck's
  do, at a knobbly's size (`ADIBike::MudWheels`). No coat on the bike yet (no tile; truck index -9 in the feed); its
  mud strikes trucks, walls and the ground. No bow wave or smears.
- Skids and power slides come out of the tyre model on loose ground: a locked back wheel slides (back brake), and
  flat out leaned over the back tyre spins past its peak and steps out.

In the game, `Tools/bike_test.ps1` (`-DIBikeTest`, `Bike/DIBikeTest`): the player gets on a bike stood on a clear run
near them, starts it and rides it through the same inputs as the keys (`ADIBike::TestInput`): half throttle on the
estate's ground, off the throttle on the front brake to 7 m/s (a locked back wheel steps out by design and, on a
camber, spun the hands-off rider off), then a bog made round it (softness 0.86, ground type bog), stood
on the pegs and flat out (the back wheel sinks, its tyres throw mud), both brakes to a stop, off. It logs the fps while
riding, a "bike trace" line each frame from just before the bog, and any Chaos hit on the bike's shapes. In tests.json
(`bike`). (Until 19 Dec it went into the bog flat out at 20 m/s wherever the run had got to: on the estate that was over
a crest, where the bike flew nose down off the edge, landed on its front wheel in the mud and came down crossed up, in
every run. A hands-off bike off a crest at speed is the jumps' business: pitch in the air, M2.)

`SimTest/Bike/bike_dirt_test.cpp`: firm ground as M0, a bog (knobbly against a plain tread, the sink, the rut), a ford
(drag, current, drowning, the fetch home), standing on the pegs, the roost and the skids.

## Air and tricks (M2)

All in `BikeSim` (`ApplyRiderBalance`, `CheckLanding`), the rider's help scaled by riding realism (Assist: none at 0.2
or under, all of it at 1; the game's default 0.7). At full sim it is all the player's.

- In the air the rider sets the bike to the line it's flying (AIR_SET_*): off a crest or a lip the nose follows the
  fall, so both wheels meet a landing slope together. A body shift of the player's own (weight forward or back)
  takes over. Throttle still lifts the nose and the back brake drops it, as in Torque Shed.
- Down on the front alone with the nose going (landing front first into soft ground): the rider throws their weight
  back and gets the back wheel down (AIR_CATCH_*, no more than a body can haul; not during a stoppie). The 0.20.2
  bike test's fall (over a crest at 20 m/s into a bog) now rides out.
- Water hauling the bike back: the rider braces against it (WATER_BRACE_ARM), 15 cm of water at any speed.
- Landings (`CheckLanding`, after 0.25 s in the air): into the ground faster than LAND_HARD_* along its normal (8.5 m/s
  stood, 6.5 sat, on 310 mm of travel; about a 3.7 m and a 2.2 m drop to flat) or with the bike pointing more than 38
  degrees off the way it's going puts the rider off (`LandedOff`). A big jump onto a downslope meets it at a glancing
  angle and rides out; the same jump to flat doesn't.
- Whips: leaning in the air (the steer keys or stick) turns the bike sideways, nose into the lean, up to 32 degrees;
  let go and the rider straightens it for the landing (at full sim, lean back yourself). Held into the landing, off.
- Wheelies and stoppies are Torque Shed's, and work the same on every ground type: weight half back flat out holds a
  wheelie, weight right back flat out loops it ("asked for, nothing holds it up"); weight forward on the front brake
  lifts the back on a made track and pasture, and in a bog the front digs in.
- Roost: the back tyre's mud stays under the chase camera (`ADIBike::MudWheels` Ceiling, from `CalcCamera`; the fling's
  row 6 x for a bike, `Tools/mud/niagara_mud.hlsl`), so it flies off below the view rather than across it (the
  person's 0.20.2 ride). Only on the bike being watched, only from behind. Needs `Tools/ue_build_mud.py` rerun.
- Open: hard on both brakes on a camber, the light back wheel locks, steps out and spins a hands-off rider round. An
  eased back brake didn't save it (the front brake on a leaning bike pulls it down); the game's bike test stops on the
  front brake.

`bike_dirt_test`: "off a crest at speed (M2)", "landings (M2)" (with the whips), "wheelies and stoppies on dirt (M2)".

## Rider and crashes (M3)

The person's 0.20.2 ride asked for the hands and speedo in first person, a HUD in both views, and respawn on the bike.

- **First person** (ADIBike::CalcCamera): a helmet camera 16 cm back and 4 cm up from the eye, looking 17 degrees
  down, field of view 100 (the grips sit ~60 degrees under a seated eye), so the hands on the grips, the bars and the
  speedo are in view. Chase view: field of view 85 (FDISettings FovFor).
- **Speedo** on the bar clamp (a text render turned with the bars): mph and the gear; blank with the engine off.
- **HUD** (UI/DIHUD DrawBike, both views): mph, gear (N), revs bar (amber past 90% of the redline), fuel bar (amber
  under 20%, red under 10%), and a note: water in the airbox, engine off, starting, fuel low, stood up or seated, lights.
- **Respawn** (ADIBike::RespawnOn, host): the rider it threw off gets straight back on with the Board key, from 1.2 s
  after the fall for a minute, wherever they landed: upright where the bike lies, engine running if it was. If it lies
  somewhere hopeless (wading over 0.3 m, drowned, more than 4 m below where it was last ridden) it goes back to the
  last good spot ridden through at least 2 s before the fall (kept once a second while both tyres are down, upright,
  moving, not wading). The bike test's `respawn` step checks it.
- **Stance** (Sim/Avatar AvatarPose ElbowsUp, DIAvatarComponent GatherOnBike, ADIBike RiderPlaces): elbows up and out
  (fully stood up, three quarters seated), the eye forward over the bars climbing and back descending (0.9 cm a degree
  stood, 0.35 seated, at most 16 cm), the inside foot out in a slow tight turn (lean over 0.25 rad at 1.5-11 m/s), a
  foot down on the low side when stopped (both on soft ground) on a line trace to the ground.
- **Helmet**: `Tools/bikes/make_helmet.py` (bpy) writes `Data/Bikes/rider/helmet.glb` (shell with beak chin bar,
  peak, goggles, strap; white and red bakelite, rubber, glass; origin at the head joint, AxisX/Y/Z sockets);
  `ue_import_bikes.py` imports it to `/Game/Bikes/Rider/SM_Helmet`. Worn on the head bone while riding or thrown,
  not drawn in first person (its shadow is).
- **Ragdoll** (Sim/Avatar/Ragdoll, made in code: no physics asset): 19 points (pelvis, chest, neck, head and crown,
  shoulders, elbows, hands, hips, knees, ankles, balls of the feet) held by stiff links, trunk braces and stops that
  keep an elbow or knee from folding shut; Verlet, 4 substeps a frame, 10 passes; ground from line traces with
  friction, at rest after 0.6 s under 25 cm/s. The bones between points (spine, neck, collarbones) bend to reach them.
  Thrown (the avatar sees the bike it left name him as FellRider) from his last pose on the bike, at its speed plus
  1.5 m/s up, tumbling forward faster the faster it went. Every machine runs it from the same start (nothing more is
  sent). His own view is a fall camera 3.5 m back along his look; he can't walk while thrown. At rest (or after 5 s)
  host and owner stand his capsule up where he lies; the body is drawn until then, he gets back on, or 8 s pass.
  SimTest Avatar/ragdoll_test: a drop, a 15 m/s throw, a 25 degree slope, free fall.
- **PC steps**: compile; `ue_import_bikes.py all` (the helmet); `Tools/ue_build_mud.py` (M2 roost ceiling);
  `Tools/bike_test.ps1`; then a ride.

## Recce by bike (M6)

Ride out to a wreck call on a bike, survey it with the clipboard, plant its beacon, ride home and tool up: the
survey writes a **job sheet** (which truck carries it, whose winch, what to bring, the way in) and pins it to the
wreck's card on the noticeboard; the **beacon** shows on the map, the compass and everyone's screen, and **route
notes** ("Cross here", "Bog", "Gate", "Rocky") mark the way in. Docs/Wreck.md "The job sheet" and "Beacons and route
notes".

**What a bike carries** (`Data/Bikes/carry.json`, `ADIBike::TooLaden`): in hand or packed, only the recce's small set:
the clipboard, compass, torch, kinetic rope, tree and ratchet straps, and small hand tools. Getting on with anything
else (planks, shovel, jerry can, lifting bag, jack, batteries) is refused, saying what to leave, so the trucks stay
essential for the recovery itself.

## It gets dirty (M8)

A bike takes a coat of mud as a truck does (Docs/Mud.md): `UDIMudSubsystem` gives it its own tile of
`RT_MudCoat` while it is within 80 m of the eye (back when it is past 150 m, or taken only when a tile is free:
trucks keep theirs), and feeds it to `NS_DIMudFling` as one more coat box, round its frame, forks and swingarm,
fixed in its own frame. Its parts get the same custom primitive data as a truck's (25-34, the look's 0-7), so
their materials (the trucks' `M_DIVehicle_<kind>` through `ue_import_bikes.py`) draw the mud where it struck:
its own roost, another bike's or a truck's, and the bog it rides through. The lean-to's washer scrubs it (the
jet's drops scrub any coat box they strike in); a ford washes it up to the water at its wheels; it dries as a
truck's does. Its wheels turn, so they have no coat yet. The bike test's `coat` step checks it has a tile.

## The starter (M8)

The starter turns the engine at 760 rpm (`BikeSim` CRANK_RPM: a 450 single's electric start through its decompressor;
Engine Simulator rendered the Corvano's at 720). The voice picks its crank clip by that speed, so it plays the
good-battery crank. Before M8 it cranked at 0.3 of idle (570 rpm), which picked the weak-battery crank, labouring, on
every start (the person's 0.20.2 ride: "Starter sound could be improved"). A struggling start turns slower, down to
0.8 of it, and so sounds weaker.

## Races (M7)

Point to point races, set up on the CB's Race page and the paper map by every player, with a countdown, any route,
results, awards, a replay on the map, and a ghost of the best time. See [Race.md](Race.md). While a bike is lined up
at the start it is held on both brakes with no throttle (`ADIBike::SetHeld`), released at go.

## The bought bikes (M4)

The person's four CGTrader bikes (Kawasaki KLE 500 2026, Kawasaki KLR 650 2023, Ducati Multistrada V4 2024, KTM 1390
Super Adventure 2026) are bought files: they and everything made from them stay on the PC, never in git.

- `Tools/bikes/bought/make_rides.py` (committed): our own riding numbers from the published specs plus the PC survey's
  measured geometry (wheel radii, wheelbase, swingarm pivot); writes `Tools/bikes/bought/<id>/ride.json`. Springs and
  dampers scale from the Corvano by mass and travel. `--check` fails if a file is stale. `bike_ride_test` rides each
  (Kawasakis 0-80 km/h inside 8 s, Ducati/KTM 0-100 inside 5 s, lean, stand up, stop).
- `Tools/bikes/bought/install.py --blender <exe> <id>=<glb> ...` (PC): splits Torque Shed's V2 exports
  (`G:\CGTrader Models\game\<id>.glb`) with `split_bike.py --out Data/Bikes/Bought/<id>`, copies the ride.json and
  writes `Data/Bikes/Bought/places.json`. `Data/Bikes/Bought/` is git-ignored.
- A bought model's own tyres are kept (a wheel whose mesh reaches the stats' radius gets no bent tread); a finish
  with no tag falls back by metalness/roughness and says so.
- The game reads `Data/Bikes/<id>` first, else `Data/Bikes/Bought/<id>` (`DIBikeDetail::DataDir`); the lean-to adds
  the Bought places after the repo's own. `ue_import_bikes.py all` imports them too.
- Engine voices: Engine Simulator renders (EngineSoundSimulator `engines/characters.json`: KLE 451 180-degree twin,
  KLR 652 single, Ducati 1158 Twin Pulse V4, KTM 1350 V-twin on the builder's 90-degree twin), in
  `Data/Sounds/Engines/voice/sim/<id>` via `make_voice.py --bike <id> --pack ...`.
- Gaps in Torque Shed's split (accepted for now as part of the body): the KLR's chain and callipers sit in the frame.
- The Kawasakis' rear shocks: their exports fused them into other surfaces (KLE: the engine's black metal; KLR: the
  frame's chrome and iron, the spring in the side panels' black). `Tools/bikes/bought/<id>/shock.json` (our own
  measurements: mounts, a capsule round the axis, each surface's span along it, where the body meets the rod) has
  `split_bike.py --shock` (install.py passes it) carve them out whole into shock_top, shock_bottom and shock_spring.
  The game turns the spring and does not squash it, so its lower half rides with the bottom eye and the halves
  overlap as the shock closes. The Uni-Trak linkage stays with the frame: the bottom eye follows the swingarm.

## Frames

- Sim: metres, right-handed, +Y up; body x right, y up, z back (nose -z). Unreal = (x, z, y) x 100 (`DIBikeFrame`).
  A turn's axis is swapped and negated (the swap is a reflection): sim (x, y, z, w) is Unreal (-x, -z, -y, w).
- Actor: +X right, +Y back (the nose is -Y, as a truck's), +Z up. A bike spawned to face yaw Y has actor yaw Y + 90.
- Model (`model.json`): metres, x forward from the rear axle, y left, z up from the ground; each group's origin at
  its pivot. How the glTF importer lays them is measured, not assumed: `ue_import_bikes.py` puts AxisX/Y/Z sockets
  on every mesh (where Blender's x, y, z landed, from `Data/Tools/axis_probe.glb`) and `ADIBike::BuildModel` turns
  each part from them onto the actor (nose -Y, left -X, up +Z). Without the sockets it falls back to X forward, Y
  right, Z up, hung at yaw -90, and warns.
- Tyres: Torque Shed's models have rims only (its game bends a tread round each). `split_bike.py` does the same
  (Fit/BikeParts.cpp Wheels()): the stats' tread (`knobs` on the MX) from torque-shed-ue
  `Data/Parts/Redrawn/tyre/<tread>.glb`, 32 sections round, from just inside the rim to the stats' radius, the stats'
  width, into the wheel's glb as a `rubber__tyre_<front|rear>` slot. (0.20.1 had bare rims, and every part wore its
  first slot's material: Blender's materials.clear() had put every face on slot 0.)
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

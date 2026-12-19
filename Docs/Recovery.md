# Recovery: the winch, towing and the kit

Dead Iron's recovery (src/sim/winch.ts, rope.ts, kit.ts, the hook's rules in simulation.ts, and the
winch's part of vehicle.ts stepTruck, at commit 64766a9), ported to plain C++17 with no Unreal types,
and the Unreal side that draws it and puts it in players' hands. Owner: the recovery thread
(Docs/LAYOUT.md). Plan stage 6.

## Where things are

| Path | What |
|---|---|
| `Source/DeadIron/Sim/Recovery/Recovery.h/.cpp` | `RecoveryWorld`: each truck's winch (hook, cable, control lever), one truck's winch on another (towing, righting), the kinetic rope, the kit pieces (planks, shovel, strap and snatch block), the posts and trees; the hands' actions; the three jobs' trucks (`SetUpJob`). |
| `Source/DeadIron/Sim/Recovery/RecoveryTuning.h/.cpp` | Each kind's winch and tow points (read from her own `Data/Sim/Vehicles/<kind>.json`), and the kit's numbers. |
| `Data/Sim/Recovery/kit.json` | The kit's tuning (Dead Iron `CONFIG.kit`: plank, strap, rope, shovel, what each kind carries; the anchors' heights). Names are Dead Iron's. |
| `SimTest/Recovery/` | The tests, the traces they replay and the proving ground's posts and trees (`data/`). |
| `Tools/recovery_sim/` | The recorder that makes the traces and the kit's JSON from Dead Iron's TypeScript. |

The truck sim (`Sim/Vehicle`, the truck thread's) took two small hooks for this, both optional
arguments of `TruckSim::Step`:

- `IBoards` (`Vehicle/Ground.h`): planks lying on the ground. A wheel's ray stands on a plank's top
  where it is higher than the ground under the wheel; on it the tyre has the plank's grip and
  softness, does not dig or plough, and the plank feels its load (Dead Iron underWheel, plankTop).
- `IWinch` (`Vehicle/Truck.h`): her winch, stepped inside her step at exactly the place Dead Iron
  steps it (after her tyres, her body and the air, before her chassis moves), and its drum's drag
  on her crank asked before her engine turns. So the winch sees her engine's revs of this step, and
  the two agree with Dead Iron to the last bits.

## Using it

```cpp
KitTuning Kit;   KitTuning::LoadFile("Data/Sim/Recovery/kit.json", Kit);
RecoverySpec R;  RecoverySpec::LoadFile("Data/Sim/Vehicles/ranger.json", R);   // her winch and tow points
RecoveryWorld World(Kit, Ground);
World.AddAnchor("post-7", /*tree*/ false, 6, 46);
const int a = World.AddTruck(&TruckA, &RangerSim, &R, /*her kit*/ true);
// each 60 Hz tick, host only (Dead Iron Simulation.step's truck part):
World.BeginTick(Dt, Dig);                                 // the ropes, the planks as the wheels see them
for (each truck i in order) for (k = 0; k < 4; k++) {
    World.BeforeStep(i);                                  // her Pulls: another's cable on her, a rope
    Sim.Step(S, Dt / 4, Ground, Dig, &Others, World.Boards(), World.WinchOf(i));
}
World.EndTick(Dt);                                        // planks settle and crack, a strap's block is weighed
```

The hands (host, between ticks; each returns whether it was done, by Dead Iron's rules):
`TakeHook`, `CarryHook` (carried past the cable's length it is pulled out of the hand and drops),
`AttachHook` (a post, a tree, or a tow point on another truck, within `hookReach + 0.6` m of the
hand; through a snatch block, back on her own), `DropHook` (on its rest if near it, else on the
ground), `Reeve` (the cable through a rigged strap's block), `TakeKit`, `LayKit`, `StowKit`,
`RigStrap`, `HookRope`, `Shovel` (a spadeful out of the dig map, or thrown in), `LetGo`.
`WinchState::Lever` is the control box: +1 wind in, -1 pay out. In the game the box is drawn at
`Data/Fix/works.json` `winchBox` (Dead Iron's works.ts; at her front, the Carrier's at her tail) with a
lever on top (Fix/DIHandLevers) that tilts as `Lever` says. On foot, **Left mouse** at its knob takes it,
the wheel pushes it back (in) or forward (out), and **Left mouse** again lets go
(Recovery/DIRecoveryHands); U and Y by the fairlead still work. The host takes the lever from a player
by her fairlead or by her box (`AtWinchControls`).

What is modelled, in Dead Iron's words: the cable is a spring that only pulls. Hooked on and wound
in, the pull builds; at the winch's limit (`pull`, 80 kN on the Ranger) its safety clutch slips and
cable creeps back out, so the winch alone cannot always shift her: the wheels must help. Winding is
done by the engine, faster with more revs, and loads it. On another truck the same cable pulls her
as hard the other way: towing, and pulling a truck on her side back onto her wheels by her uppermost
rail. Through a snatch block on a strapped tree the fairlead and the hook are both pulled toward the
block; hooked back on her own front hook that is two lines, twice the pull at half the speed, and
the block's load is weighed against the strap. The kinetic rope between two tow hooks stretches and
snatches; pulled too hard it frays, then parts. A plank spans a hollow, gives grip, settles into
soft ground and cracks over its strength. The shovel takes spadefuls out of the dig map and throws
them aside. Nothing here decides that a truck comes free: the truck model does.

The Carrier's and the Surveyor's own winch works her deck or jib at the back. The drum drawn in every
truck's front bumper is a working winch on them too: their second winch slot (`rearWinch` with `front` 1,
`RecoverySpec::SecondAtFront`), with its hook on a rest at the bumper (0.8.0, the person: "there is no
towing winch hook on this truck"). A winch's hook at home points on from its fairlead past its rest.

**No planks or kinetic ropes at the start** (the person, 2026-12-01: "please remove the invisible planks and
kinetic ropes from all vehicles - these can be added by the player and not provided as default - they are
hidden in any case"). `Data/Sim/Recovery/kit.json` `notGiven` lists them; the game sets
`KitTuning::DropNotGiven`, so `RecoveryWorld::AddTruck` and `SyncExtraKit` lay none of her kind's own planks
or ropes on her. Since 2026-12-15 no shovel or tree strap either (the person: "There was a tree strap in the boot (all of
these items must be removed from all vehicles by default) - they can be bought and added to the vehicle for each
mission"): `notGiven` is plank, shovel, rope and strap, so no truck starts with any recovery piece. Planks and ropes a vehicle upgrade brings (the roof rack's,
extra planks) are the player's own and still come. The loadout itself stays Dead Iron's, so the checks
against its traces run as before; recovery_test checks a Ranger in the game starts with none of them.

Kit that no truck's loadout had (a shovel or plank bought from the shop, one off a shelf, one out of a
saved game or the backpack) joins the kit when a player takes it in hand (`RecoveryWorld::AdoptKit`,
`UDIRecoverySubsystem::Adopt`): held by them and belonging to no truck. Before this, such a shovel had no
kit piece and the host's dig did nothing (0.7.1, "shovel doesn't dig"). recovery_test's "A shovel from
the shop digs" and the in-game check `recovery:loose-shovel-digs` guard it.

Vehicle upgrades (Docs/VehicleUpgrades.md "Recovery gear") give a truck her own `RecoverySpec`
(a heavier winch, a longer line, an electric winch, extra planks): `UDIRecoverySubsystem::SpecFor(Truck)`
and `RecoveryWorld::Retarget`. `WinchSpec::Electric` (not Dead Iron's) is off on every kind as she comes,
so the traces below are untouched.

## The hand winch

Dead Iron's hand winch (`src/sim/handWinch.ts`, `CONFIG.kit.puller`), ported to `RecoveryWorld` (`SlingPuller`,
`HookPuller`, `UnhookPuller`, `PackPuller`, `HaulPuller`, stepped in `StepPullers` each tick beside the ropes). The
person, 16 Dec 2026: "Add hand winch (same as in original dead iron game). A tool we have for free which we can use to
attach a vehicle to a tree or something solid and hand winch the vehicle out."

- **A player's own tool**, not a truck's kit: `Data/Kit/items.json` row `handWinch` (category tool, so every player has
  one and the shop shows it as already carried). In the sim it is the piece `puller@<player>` (`EKit::Puller`), made the
  first time it is slung; no truck's loadout lays one.
- **Slung** round a post or tree with nothing else round it (one thing to an anchor: a strap and a winch never share
  one), its hook in the hand (the kit's hands busy, `handWinch`). **Hooked** on any truck's tow point (its roof rails
  and side rails too) within its 20 m of wire (`cable`, +0.3 m), hand-tight.
- **The wire** is a spring that only pulls (`stiffness` 60 kN/m, `damping` 6 kN s/m) between the anchor and the tow
  point, pushed on the truck as one of its `Pulls`; pulled past `strength` (50 kN, a truck rolling away on it) it parts.
- **The lever**: a swing draws in `stroke` (4 cm), at most one every `strokeTime` (0.35 s); the game sends one every
  `deskStroke` (0.55 s) while the button is held. A swing that would make the wire pull past `shear` (40 kN, its
  rating `rated` 3.2 t with a margin) breaks the **shear pin**: the winch lies broken by its tree. Its owner picks it
  up and it is mended (a spare pin from its handle: the person wants repair forgiving). The reverse lever lets out a
  stroke at a time.
- Nothing decides a truck comes free: the force goes into the truck model. It rights a Scout or a Ranger on its side and
  rolls a Drover with its brakes off, and breaks its pin on a Drover on its side (SimTest, below). 3.2 t is the
  person's choice (16 Dec 2026); Dead Iron's was 1.6 t.

In the game (`Recovery/DIRecoveryHands` `WinchHands`, `UDIRecoverySubsystem::Host*Winch`): the tool in hand,
**Left mouse** at a tree or post slings it; with its hook in hand, **Left mouse** at a tow point hooks it on, at the
winch unslings it into the hand, and **1** puts it straight back in the pack. At a rigged winch, hold **Left mouse**
(or **U**) to wind in and **Right mouse** (or **Y**) to let out; anyone may work it, only its owner takes it down.
`ADIRecoveryState` draws it (`FDIPullerSnap`, `DrawPullers`): the casing `SM_handWinchBody` on its sling round the
trunk, pulled straight along its wire, the lever `SM_handWinchLever` swinging on its `Fwd` (or `Rev`) socket a stroke
at a time, the wire a Chaos rope (`Physics/DIRope`, kind `winchWire`) taut or slack, and the forged hook. The models are
`Tools/tools/blender_hand_tools.py` `handWinch` (carried), `handWinchBody` and `handWinchLever`. Its sounds are
ElevenLabs takes (`Tools/sound/make_elevenlabs.py` `handwinch_in`, `handwinch_out`, `shear_pin`; events `PullerIn`,
`PullerOut`, `ShearPin`). F1 topic `hand-winch`.

## The tests: traces from Dead Iron

`SimTest/Recovery/data/traces/*.json`, recorded on Dead Iron's proving ground: `winch_post` (she
winches herself to a post), `winch_slip` (against her brakes), `winch_out` (the hook carried out,
dropped and dragged home), `tow` (one truck winds in another), `right` (a truck on her side pulled
onto her wheels), `bogged` (a truck left in the bog's core winched out backwards, the clutch
slipping), `block` (the strap round a tree, a double line back to her own hook), `rope` (a kinetic
rope snatch out of the bog's edge), `planks` (dug in, the shovel ahead of the wheels, planks under
all four, out over them), `dead_hill` (Dead Iron's abandoned truck on the hill, held and winched up
from the top). `recovery_test` replays every control and action and checks both trucks, the winch
and the kit against every sample: on GCC they follow Dead Iron to about 1e-13 m over 50 s
(tolerances 1e-4 m, as the truck sim's). Then the rules by themselves.

```
cmake -S SimTest -B build/simtest && cmake --build build/simtest --config Release
ctest --test-dir build/simtest -C Release --output-on-failure -R recovery
build/simtest/Recovery/recovery_test bogged -v
```

## In Unreal

| Path | What |
|---|---|
| `Source/DeadIron/Recovery/DIRecoverySubsystem.h/.cpp` | The host's `RecoveryWorld`, stepped inside the truck subsystem's own loop (`IDITruckStepHooks` on `UDITruckSubsystem`), so one truck's winch on another works in co-op. The posts and trees, the hands' rules on the host (each checks the player is within 4.5 m), the jobs (`MakeJob`) and when each is done. Console: `DI.Recovery.Job`. |
| `Source/DeadIron/Recovery/DIRecoveryState.h/.cpp` | What every machine sees, replicated at 20 Hz: each winch's hook, cable, tension and lever, the ropes and straps, the kit stowed on each truck, the jobs. Draws the hook hanging on its rest at her bumper with the cable's end from her fairlead when it is home (so there is a winch to see), the cables (Unreal's Cable component, taut or sagging with the slack; each cable's end is set in its own frame with SetAttachEndToComponent(itself), because left unset the engine reads EndLocation from this actor's root at the world's origin), the hook, the straps and blocks; the winch's whine and the thumps and cracks. |
| `Source/DeadIron/Sim/Recovery/HookShape.h/.cpp` | The winch hook's shape, built in code (no Unreal): a swivel eye on top, a round shank with a collar, the bight tapering through 220 degrees to its point (a 4.5 cm throat), and a spring latch across the throat. `DIRecoveryState` draws it as a procedural mesh (red hook, steel latch): home, it hangs on her rest under her fairlead; out, it hangs by its eye from the cable, or by its seat (the bight's bottom) on a post, tree or tow point. The cable ends in its own spliced loop linked through the swivel eye like two chain links (square to it, its bottom wire through the eye's hole, clear of the bar all round; the mesh's origin is the loop's top, where the line ends). `SimTest/Recovery/hook_shape_test.cpp` checks its faces point out, it is closed, its size and throat, and that the loop and eye link without touching. |
| `Source/DeadIron/Recovery/DIRecoveryHands.h/.cpp` | A player's hands for recovery (on the player controller): the keys below and the prompt. (A truck with the rear winch upgrade has two hooks: Docs/VehicleUpgrades.md "The rear winch".) |
| `Source/DeadIron/Recovery/DIRecoveryPiece.h/.cpp` | A plank, the shovel, a strap or the kinetic rope off a truck: a kit item (the shared kit, `Kit/`) lying under Chaos, carried in the hands. A plank under a wheel is held still at the sim's pose; broken, it goes back to Chaos. Each is a real model (`Tools/tools/blender_hand_tools.py`: `build_shovel`, `build_plank` at the sim's plank size and `build_plank_broken` once it cracks, `build_strap`, `build_kinetic_rope`; `/Game/Tools/SM_<Kind>`); a basic shape stands in only until they are imported. |
| `Source/DeadIron/Recovery/DIRecoverySound.h/.cpp` | The sounds, made as Dead Iron makes them (a filtered saw for the winch, noise bursts for the rest). |
| `Source/DeadIron/Recovery/DIProvingGround.h/.cpp`, `Data/Maps/Proving/` | The proving ground: Dead Iron's 400 m test field (the same heights, softness and surfaces the sim tests drive on), its posts and trees (`anchors.json`) and the three jobs (`jobs.json`). |
| `Source/DeadIron/Recovery/DIRecoveryTest.h/.cpp`, `Tools/recovery_coop_test.ps1` | The co-op test: the three jobs done by two players. |
| `Tools/ue_build_proving.py` | Builds `/Game/Proving/M_ProvingGround` and the level `/Game/Maps/Proving` (run `Tools/ue_build_ground.py` first). |

Keys (on foot, **H** does whatever fits what you look at; the prompt under the middle of the screen
says what):

- **H**, empty hands: take a truck's hook, take a piece of her kit from her tail (the mouse wheel
  chooses plank, shovel, strap or rope), take a strap off a tree or a rope's end off a tow hook.
- **H** with the hook: put it on the post, tree or tow point you look at, or through a rigged strap's
  block; looking at nothing, put it back. **1** lets it go where you stand.
- **H** with the strap: round the tree or post. With the rope: its ends on two tow hooks. With the
  shovel: dig a spadeful, then throw it. With a plank: lay it where you look, along the way you face.
  At a truck's tail: put the piece back on her.
- **U / Y**, held, beside a truck's winch: the control box, wind in and pay out (let go and it
  stops). In a driving seat, U / Y work her own winch.

The jobs are listed at the top left of the screen, ticked when done. A job's truck stands with her
handbrake on, out of gear and her engine off.

### The proving ground and the co-op test

```
UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript=Tools/ue_build_ground.py -unattended
UnrealEditor-Cmd.exe DeadIron.uproject -ExecutePythonScript=Tools/ue_build_proving.py -unattended
powershell -ExecutionPolicy Bypass -File Tools\recovery_coop_test.ps1 -Editor "<UnrealEditor.exe>"
```

The host opens `/Game/Maps/Proving` and a guest joins it. For each job the host stands a rescuer
where Dead Iron's traces have her (behind the bogged truck, beside the one on her side, on the hill's
top), the guest walks to her, takes her hook with its own hands' requests, carries it and puts it on
the job's truck; the host starts her engine and winds in until the job is done. Passes: host
`recovery:joined`, `recovery:bogged`, `recovery:over-the-edge`, `recovery:dead-on-hill`,
`recovery:all-three`, `recovery:host-done`; guest `recovery:guest-held-hook`,
`recovery:guest-saw-pull`, `recovery:guest-done`.

### On the estate

`ADIEstateJobs` (`Source/DeadIron/Recovery/DIEstateJobs.h/.cpp`) puts the three jobs on the estate. It
isn't placed in the level: the recovery subsystem stands one on every machine when the world has an
`ADIEstate`. The spots were agreed with the map:

| Job | Where (sim m, x east, z south) | Recovered |
|---|---|---|
| Bogged | In the peat 12 m off the ford track, about 316 m south-west of the yard: (2837, -2090), nose away from the track | On the track edge, within 5 m of (2847.5, -2099) |
| Over the edge | 9 m below a hill track about 760 m north of the yard: (3098.2, -1120.7) | Back on her wheels, within 10 m of where she lies |
| Dead on the hill | On the 27% slope below the high hill's top (424 m) to the south-west: (1410, -3650), nose uphill | On the top, within 8 m of (1385, -3675) |

- `Data/Recovery/estate_jobs.json` holds the jobs (in the proving ground's format) and where to look for
  trees.
- `Data/Recovery/estate_posts.json` holds five winch posts. One is across the ford track, two are north
  of the edge track, and two are on the hill's top, which has no trees.
- The solid trees within 40 m of the bog and 30 m of the edge become anchors (`ADIFoliage`
  `Trees()->AnchorsNear`), in the trees' own order, so every machine numbers them alike.
- The posts are drawn and block players, but trucks drive through them: they are not in the estate
  ground's obstacles.

Placing jobs on any other map:

1. On every machine, call `UDIRecoverySubsystem::AddAnchor` for each post and tree, or
   `AddAnchorsFrom` with a file. (The first `SpareAnchors` (6) anchors are spare trees, "spare0".., parked
   underground: something that moves, such as a fallen tree across a wreck (Docs/Wreck.md), takes one and
   places it with `PlaceAnchor` on every machine, and `ParkAnchor` gives it back.)
2. Hand the trucks the map's ground with `UDITruckSubsystem::SetTerrain`.
3. On the host, call `StandJobsFrom(JobsFile, GroundY)`, or stand each truck and call
   `MakeJob(Truck, Job, Goal, Radius, Name)`.

## Wild anchors: any tree, stump, rock or fence post

19 Dec 2026, the person: "I couldn't get the hand winch to attach to a post of a tree, or a tree stump". Before,
only the map's winch posts and the trees near its recovery jobs were anchors. Now the hand winch, the tree strap
and a winch's hook go round anything solid where you look: the map's solid trees (1 m tall or more), stumps and
boulders (0.5 m or more) in every `ADIFoliage` set, and the timber fence posts in `ADIBarriers`
(`UDIRecoverySubsystem::WildNear`). The hands offer them along their height (`UDIRecoveryHands::OfferWild`); a click
sends the spot (`FDIWildSpot`) to the host, which checks the map has it there and puts one of 16 wild anchors
(`wild<n>`, after the spares) round it (`HostClaimWild`); `ADIRecoveryState::Wild` replicates where each one is.
A wild anchor stays put until it's wanted again with nothing round it.

## The lifting bag

A port of Dead Iron's exhaust jack (`liftBag.ts`, `CONFIG.kit.bag`), and since 16 Dec 2026 the only way to stand a
rolled truck back up: the old Backspace auto-right (`DITruckRighting`, `EDIKey::RightTruck`) was removed at the
person's request. Item `liftBag` (tool, free, every player; 16 kg). Help topic: `right-a-truck`.

- Sim: `Sim/Recovery/LiftBag.*`, numbers in `Data/Sim/Recovery/liftbag.json` (a 2.0 m long tube, 1.8 m across
  blown round; relief 70 kPa; 6 m hose). `BagSpot` lays it along the truck just past its middle on the roof
  side; `StepBag` fills it (from an exhaust: cylinders x rpm, falling off toward `engineMost`; or the foot pump
  while it is worked), vents it and finds how high it stands under the truck's body box; `BagPush` gives the
  truck's pulls (no terrain calls, so safe on the physics thread).
- Unreal: `Recovery/DILiftBag.*` (`ADILiftBag`, replicated, drawn from `SM_liftBagTube` scaled to its squash, hose
  is a Chaos rope `bagHose` in `Data/Physics/ropes.json`; `UDILiftBagSubsystem` steps it on the host and hands
  its pushes to the truck physics through `IDITruckPulls`), `Recovery/DILiftBagHands.*` (the left-click prompts:
  lay, hose on/off at the hose end, hold to pump, roll up). `ADITruck::LayOver` lays a truck over (tests).
- The foot pump rights the trucks under about 9.6 t (Scout, Ranger, Wayfarer, Carrier); the Surveyor, Drover and
  Colossus need a running exhaust (their own, or another truck's within the hose's 6 m).
- Under a truck on her wheels (19 Dec 2026, the person: "deployable even if your vehicle is not on its side"):
  `BagSpotUnder` lays it under her chassis at the side or end the player stands at (`underIn` in from it);
  `LiftBag::Under` makes it press on her chassis's underside (`BagBody::Belly`, her lowest body point) and lift
  her no more than `underMost` (0.9 m), easing off near it so she is held there steady.
- Tests: `SimTest/LiftBag` (every truck in the game laid on its side is righted from its exhaust; the light ones
  by the pump too); in game `-DILiftBagTest` (`Tools/liftbag_test.ps1`: Backspace does nothing, lay, pump,
  hose on the exhaust, hose off lets it down, roll up).

## Not ported (yet)

A wrecker's crane hook and hung loads (`hoist.ts`, the Drover), drive-up ramps, the hand winch
(`handWinch.ts`), wheel straps on a deck (the transporter's winch-on, `deck.ts`, is ported in its first form: Docs/Haul.md), and
pack-up from the menu. The jack is the workshop's (`Sim/Vehicle` `WheelState::Jack`).

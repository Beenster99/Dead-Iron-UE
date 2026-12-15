# Vehicle upgrades

The person's plan (30 Nov 2026, https://claude.ai/artifact/J1QjCVJazg1JDsiQs3Q1yK): every vehicle upgrade
is a real part bought from the shop and bolted on, and any truck can take any upgrade its fitting points
allow, so trucks cross roles. Their answers: trucks sometimes arrive with an upgrade already on, but fewer
than one in four; upgrades wear; the limit is weight, set by the truck's power, with no cap on how many.
Nothing is purely cosmetic, and a part that doesn't fit is refused with the reason.

Stages: **V0** fitting points and the upgrade system (this page, with one sample upgrade, the helper
springs), V1 wheels and running gear, V2 engine, fuel, electrics and the wading kit, V3 recovery gear,
V4 cab, lights and air, V5 role kits, V6 balance and paths.

## Where it lives

| What | Where |
|---|---|
| The upgrades: id, label, family, the point they bolt to, size, mass, price, the tuning they change, home kinds | `Data/VehicleUpgrades/upgrades.json` |
| Each kind's fitting points and her allowance | `Data/Vehicles/<kind>/points.json` (written by the tool) |
| Each upgrade on each kind that takes it: an add-on place `upg_<id>` with its model `parts/upg_<id>.glb` | `Data/Vehicles/<kind>/vehicle.json` (written by the tool) |
| The tool that writes the three above | `Tools/vehicle_upgrades/upgrades.py` (its models and rules). Since the Blender rebuild it must not be run over Data/Vehicles: it would write every upgrade's old mesh back (Docs/VehicleRebuild.md). A new row goes on with a small maker of its own that calls its place makers for that row only, as `Tools/vehicles/roof_kit.py` does for the searchlight and amber beacons (`--check` in CI; then `bake_wear.py <kinds> --only <its parts>`) |
| The rules, plain C++ | `Source/DeadIron/Sim/VehicleUpgrades/VehicleUpgrades.*`, tested in `SimTest/VehicleUpgrades` |
| The game side | `Source/DeadIron/VehicleUpgrades/` (`UDIVehicleUpgradeSubsystem`, `ADIVehicleUpgradeTest`, `ADICabKitTest`), `Tools/vehicle_upgrades_test.ps1`, `Tools/cab_kit_test.ps1`; the hauling kits' deck `Source/DeadIron/Haul/` (Docs/Haul.md) |
| V4's models, the cab console point and the clash check | `Tools/vehicle_upgrades/cab_models.py`, `Tools/vehicle_upgrades/clearance.py`; lamps' light in `Source/DeadIron/Sim/VehicleUpgrades/Lamps.*`, drawn by `Vehicle/DITruckLamps` |

## Fitting points

Named places on a vehicle: `front` (bumper), `roof`, `cab`, `bed` (or deck), `rear` (chassis rear),
`bay` (engine bay), `under` (underside), `axle0`.. (each axle, type `axle`), `wheels0`.. (the wheels on
each axle, type `wheel`: at her hubs' height over the axle's middle, a box round one wheel with room
outside it for a twin, carrying what the axle does) and `pto` (power take-off).
Each has a place in vehicle.json's frame (glTF: m, y up, x her left, z forward), a **size** (the box,
across, up and along, that an upgrade must fit in) and a **strength** (kg it carries). The tool works
the places out from her own parts' pivots and bounds (the bumper's front face, the roof's top, the
springs' tops over each axle, her bed's floor found from her meshes); `POINTS` at the top of the tool
holds each kind's strengths and her bed. A kind without a part has no point there (the Sixty has no
cab or engine bay, the Thane no axles, the box trailer no engine bay).

**Her allowance** (`allowanceKg` in points.json, `upgradeAllowanceKg` in vehicle.json): kg of upgrades
she can carry, `kgPerKw` (6) times her engine's best kW from her torque curve; a trailer's is
`trailerShare` (a quarter) of her own mass. The workshop refuses an upgrade that would take her over
(`ERefusal::OverAllowance`, "More weight than its engine can carry"). Their weight is her parts' mass too
(`Register::GoneMass`), so she is heavier with them on.

## An upgrade

Each is a part: an add-on place in her parts register (Sim/Workshop, Docs/Workshop.md), like the
snorkel: not on her as she comes, carried, bolted on with the spanner, taken off, blasted, primed and
painted (its `paint*` surfaces), dented, rusted and straightened like any part. What the register adds
for upgrades: `Place::Upgrade` and `Place::Point`, and its place id is `upg_<id>` on every kind that
takes it, so a loose one bought for one kind goes on any of them (`Teardown::CanFit` skips `WrongKind`
for upgrades). The tool writes a place only where `Fits` says it goes: the point type is there (an
`axle` or `wheel` upgrade's `"axle"` picks which: `front` her first, `rear` her last, `rears` all but her
first, `all` every one with its weight shared among them, none her first), the upgrade is no bigger
than the point's size (each point's, for `all` and `rears`), no heavier than its strength, the kind is
one of its `home` kinds if it has any, it has an engine if it `needs` one, and it would change
something on her: one whose edits only `set` what her tuning has already is refused, "she has that
already" (a front locker on a Scout, whose lock is both ends). The same rule in C++ (`DeadIronVehicleUpgrades::Fits`) gives the reason when
someone carries one to a truck with no place for it (`UDIVehicleUpgradeSubsystem::WhyNotOn`, on the
hands' line); SimTest checks the two agree for every kind and upgrade.

**One of a slot**: an upgrade with a `slot` (`"winchDrum"`, `"tyres"`) is never on a truck with another
of the same slot: the tool writes `slot` into its place, and the workshop refuses the second
(`ERefusal::SlotTaken`, "Remove the tyre chains first (by hand)", naming the one on it: `Teardown::FirstStep`).
Upgrades that would sit in the same space at a point, or replace the same thing, share a slot.

**What it changes**: `edits`, each a dotted path into her kind's tuning (`Data/Sim/Vehicles/<kind>.json`)
with `mul`, `add` or `set` (a list's element by its number or `last`: `gearbox.gears.last`; `set` 1 or 0
also sets a true/false switch: `diffLock.front`). They may not touch what she is built as (`Forbidden`: her mass and centre
of mass, inertia, axles, wheels, tracks, trailer coupling, body points): her drawn model is hung about
her kind's centre of mass.

**Wear**: from its part's condition, `Wear = max(holes, bend)`; below `wearFrom` (0.15) it does all it
should; above, its edits are scaled down in `wearStep` (0.05) steps to nothing when rusted through. The
repair tools that fill holes and straighten bends put it right.

## A truck's own tuning

`UDIVehicleUpgradeSubsystem` runs on every machine. Each tick it reads which upgrades are on each truck
(her teardown's replicated `Gone`) and each one's wear (its replicated finish); when that changes
(`Signature`) it copies her kind's tuning JSON, applies the edits (`ApplyEdits`), builds a `VehicleSpec`
and a `TruckSim` of her own (the kind's world and water numbers) and gives it to her with
`ADITruck::UseSim`; with none on, she goes back to her kind's. The host steps her with it; guests draw
her with it. The new sim is handed over before the old one is freed, and all go back to their kind's
before the subsystem goes. Readers that take a kind's spec from `UDITruckSubsystem::SimOf` rather than
`ADITruck::Sim()` still see the kind's numbers: V0's helper springs change only what the sim's step
reads (`Suspension.Rear`).

## Buying

The parts book (Docs/Shop.md) lists the upgrades on their own aisle, `EAisle::Upgrades`, **a line for each
vehicle an upgrade fits** (15 Dec 2026, the person: "a selection of upgrades per vehicle"), all under the
upgrade's one part number (UP-005). Each vehicle's chapter ends with an **Upgrades to fit it** section, on
pages of its own after its parts, the families as headings (`Section::Kind`; `Catalogue::PageOf(EAisle::Upgrades, kind)`).
Its line (`upgrade/<id>/<kind>`; `upgrade/<id>` still finds the first vehicle's) shows that vehicle's own
model and caption, and says what it does, that it fits this vehicle and on which point, what else it is
made for, its weight, bolts and paint. "On the vehicle" shows it fitted. It comes new only, is charged to
the contract core's purse like any order, and is laid on the delivery spot as a loose part (that
vehicle's model). An upgrade a vehicle can't take (its `notOn`, no room) has no line for it.

## Arriving with one

A truck ordered in any condition but new (from `arrivalFromAge`, 0.3) arrives with one of the upgrades
her kind takes on her `arrivalChance` (0.2) of the time, picked by her name (`Arrival`, called from
`UDIShedSubsystem::HostOrderIn` after her age is set; the teardown puts it on when she starts,
`UDITeardownComponent::HostPutOn`). The first free truck is ordered without a condition and gets none.

## Saving

The save's `vehicleupgrades` section: one truck a line, her name and the upgrades on her. On a load,
each is put back on a truck of that name when she is there. No section saves the trucks themselves yet;
when one does, this rides with it.

## The sample: helper springs

`helperSprings`: a short three-leaf pack clamped on top of each rear spring by two U-bolts and a plate
(the tool makes it for each kind from her own springs), on her last axle, hanging on its springs (they
come off after it). 56 kg, £140. Rear springs 35 % stiffer and damped 25 % more: on the proving ground
a Ranger standing still sits about 2.5 cm higher at the back (SimTest). Fits every wheeled kind and
the box trailer; not the Thane (no axles) or the Sixty (her springs are too short for it).

## V1: wheels and running gear

Family `running`. Models in `Tools/vehicle_upgrades/running.py`, made from her own parts; sim effects
the truck sim lacked were added first (neutral numbers in every kind's tuning, so her own truck and
Dead Iron's traces are as they were):

| Upgrade | Point | Slot | What it edits | New in the sim |
|---|---|---|---|---|
| `roadTyres`, `allTerrainTyres`, `mudTyres` | `wheel`, all | `tyres` | `tyre.hardGrip`, `tyre.softLoss`, `tyre.rolling` (mud also `tyre.anglePeak`: she wanders) | `tyre.softLoss`: the share of soft ground's grip loss (`mud.muLoss`) this tread suffers; `tyre.hardGrip`: its grip on `SurfaceHard` (tarmac, concrete) as a share of `mu` |
| `tyreChains` | `wheel`, all | `chains` | the same three: least loss in mud, least grip and most drag on tarmac | |
| `twinRears` | `wheel`, rears | `twins` | `tyre.rearSpread` 1.7, `tyre.rolling` | `tyre.rearSpread`: a rear wheel's load spread wider (its `Spread`): less grip lost and less sinking in soft ground |
| `frontLocker` | `axle`, front | | `diffLock.front` set 1 | (none: a switch every kind has) |
| `crawlerBox` | `under`, its left front | | `gearbox.lowRange` x1.6 | |
| `overdrive` | `under`, beside the crawler box | | `gearbox.gears.last` x0.78 | |
| `liftBlocks` | `axle`, all | | `suspension.lift` +0.08 | `suspension.lift`: max and min spring length longer, her springs' mounts where they were, so she stands that much higher |
| `heavySprings` | `axle`, all | `springs` (with `helperSprings`) | front and rear stiffness x1.45, damping x1.3 | |
| `brakeServo` | `bay` | | `brakes.front`, `brakes.rear` x1.4 | |
| `exhaustBrake` | `rear`, her right | | `engine.exhaustBrake` +0.45 | `engine.exhaustBrake`: a share of her best torque, added to her engine's drag while she runs with her foot off, from none at idle to all at her governed speed |

**Riding her wheels.** A tread, chains or twin rears is one place (one part to buy, carry and fit) on
all the wheels its point stands for. The tool makes its model for each wheel in that wheel's own frame
(the hub at 0): the place's own model is the first wheel's (its `pivot` is that wheel's), and
vehicle.json's `onWheels` lists each wheel and its mesh (`upg_<id>` for the first and for any wheel the
same size and side; `upg_<id>_w<n>` otherwise, imported by `ue_import_vehicles.py` as meshes of their
own). `ADITruck` hangs the place's own mesh on its first wheel and a copy on each other one, so each
turns, steers and rises with its wheel; `ShowPart` shows and hides them together, and only on a wheel
that is on her (a wheel off takes its tread, and brings it back on). The hands aim at, bolt and paint
the first wheel's. They are not hung on her wheels (`on` is empty), so a wheel still comes off with
its tread on.

Each has its own `offset` in its point (V2's room rule). The wheel point's upgrades ride the tyre
itself and are made to go together (one tread, chains over it, twins outside), so the room rule leaves
that point out; their slots keep one of each on her.

## V2: engine, fuel, electrics and the wading kit

Twelve upgrades in the family `engine`, all for a vehicle with an engine (`needs`), so never a trailer.
Each against the same Ranger without it in SimTest `engine_upgrades_test`:

| Upgrade | Point | What it changes in her tuning | Checked |
|---|---|---|---|
| Injection pump tune `pumpTune` | bay, on her engine | `engine.power` x1.12, `fuelSystem.bsfc` x1.05 | further against the same brakes, more fuel, more heat |
| Turbo kit `turboKit` | bay, on her engine | `engine.power` x1.22, `engine.turbo.gain` +0.45 (lag below full boost) | the same, and slower to answer while it spools |
| Auxiliary radiator `auxRadiator` | bay | `cooling.radiator` x1.35 | a tuned Ranger's pull, cooler |
| Oil cooler `oilCooler` | front | `oil.hotThin` x0.4, `cooling.radiator` x1.08 | more oil pressure hot |
| Long-range tanks `longRangeTank` | under | `fuelSystem.capacity` x1.75 | 210 l; the fix rules fill to and read her gauge against it |
| Reserve can rack `jerryRack` | rear | `fuelSystem.capacity` +40 | 160 l |
| Second battery `secondBattery` | under | `electrics.internal` x0.6, `electrics.crankDrain` x0.55 | cranks faster half-flat, drains slower |
| Heavy-duty dynamo `bigDynamo` | bay, on her engine | `electrics.chargeRate` x1.8, `electrics.chargeRpm` x0.9 | charges faster |
| Cold-start heater `coldStart` | bay, on her engine | `engine.firstStart.missCold` x0.35, `engine.starter.fireRpm` x0.85, `electrics.crankDrain` x1.1 | a cold Ranger on a tired battery catches |
| Fuel water trap `waterTrap` | bay | `fuelSystem.water.reach` +0.25 | water at 0.6 in her filter doesn't reach her engine |
| Raised breathers `breathers` | bay | `water.vent` +1 m | no water in her fuel standing over her filler |
| Stack exhaust `stackExhaust` | roof | `water.exhaust` +1.6 m, `engine.power` x0.98 | stopped 90 s in water over her exhaust: dry, starts |

The wading kit is her snorkel (Dead Iron's own add-on part, in the book with her engine parts), the
raised breathers and the stack exhaust: with all three a Ranger crosses a ford 15 cm over her intake
that drowns a standard one, engine and fuel dry (SimTest).

What V2 added to the truck sim, each 1 or 0 as she comes so nothing changes without an upgrade (the
Dead Iron traces still match): `engine.power` (her torque curve's scale; `FullTorqueOf`, her radiator
still sized for her own curve, `CurveTorque`), `cooling.radiator` (her radiator's share), `fuelSystem.
capacity` read into `VehicleSpec` (and `DeadIronFix::TankLitres`: the fix rules use her own sim's tank;
`ADITruck::UseSim` points her state at the spec she is stepped with), `water.vent` and `water.exhaust`
(Docs/VehicleSim.md "Water"). The exhaust rule is new for every truck in the game's water model: stall
or stop with her exhaust under and she fills, as a real one would.

## Recovery gear (V3)

Thirteen rows in family `recovery` (twelve from V3, the rear winch from V5), their models in `Tools/vehicle_upgrades/recovery_models.py` (merged
into the tool's `MODELS`), the rules that aren't tuning edits in `Sim/VehicleUpgrades/RecoveryGear.*`,
tested in `SimTest/VehicleUpgrades/recovery_gear_test.cpp`.

| Upgrade | Point, slot | What it changes |
|---|---|---|
| `winchUprated` | front, `winchDrum` | `winch.pull` x1.4, `speed` x0.95 |
| `winchHeavy` | front, `winchDrum` | `pull` x2, `speed` x0.8, `maxCable` +10 m (110 kg: not on the Scout or Wayfarer) |
| `winchElectric` | front, `winchDrum` | `winch.electric` 1, `pull` x1.1 (below) |
| `capstan` | front, `winchDrum`; home: Scout | `pull` x1.5, `speed` x0.6, `maxCable` +35 m |
| `twinWinch` | front, `winchDrum`; home: Colossus | `pull` x2, `maxCable` +20 m |
| `ropeSynthetic` | front, `winchLine` | `maxCable` +15 m, `stiffness` x0.55, `damping` x0.8 |
| `cableLong` | front, `winchLine` | `maxCable` +25 m |
| `ptoDrive` | pto | `speed` x1.35, `efficiency` x1.2 (more drag on her crank; nothing to an electric winch) |
| `bullbar` | front | guard, zone `front`, takes 85 % |
| `sumpGuard` | `sump` (new point, below) | guard, zone `under`, takes 90 % (her track rod too) |
| `rockSliders` | `sills` (new point, below) | guard, zone `sills`, takes 85 % |
| `plankMounts` | rear | `kit`: two more planks |
| `rearWinch` (V5) | rear, `rearWinch` | `rearWinch.on` 1: a second winch with its own hook (below) |

**Her own winch numbers.** Sim/Recovery's `RecoverySpec` is read from her tuning JSON like her
`VehicleSpec`, so `winch.*` edits are ordinary edits. `UDIVehicleUpgradeSubsystem` builds her a
`RecoverySpec` beside her own sim (`RecoveryOf`), with `ExtraKit` from her upgrades' `kit` (a mount worn
past half carries none). `UDIRecoverySubsystem::SpecFor(Truck)` gives hers, else her kind's; its `Sync`
calls `RecoveryWorld::Retarget` when her sim or numbers change, which also swaps the sim the recovery
world steps her winch with (before V3 it kept her kind's), lays on extra kit or retires stowed extras.
Replaced sims and specs are kept two seconds before they are freed, so nothing reads a freed one.

**Electric winch** (`WinchSpec::Electric`, Recovery.cpp, not Dead Iron's): winds at `electricSpeed`
(0.16 m/s) with or without her engine, takes nothing off her crank, and takes `drain` (0.0025) of her
battery's charge a second at full pull (a quarter of that light), slowing as the charge falls under
30 % and stopping at 5 %. Every kind's `winch` block has `electric` 0, `electricSpeed`, `drain`.

**Guards** (`guard: {zone, share}`): `Outline` reads her `body.rub`; `InZone` says whether a knock is
in a zone (front: within 0.6 m of her front, hit from ahead; under: below her rub line, hit from below;
sills: along her sides between her ends, low, hit from the side). In `UDIConditionSubsystem::PutKnock`,
`UDIVehicleUpgradeSubsystem::HostGuard` takes `share` x its effect of each knock in its zone and bends
the guard by `GuardBend` (4 x the depth it took); her panels, and her track rod, get what's left; the
guard itself is dented by the whole knock where its shape is hit.

**Sills and sump points**: a truck with a cab, doors and two or more axles gets `sills` (under her doors,
between her first two axles, as wide as her doors plus 0.3 m; strength her underside's). A truck with an
engine and axles gets `sump` (under her engine's front, between her front axle and her bumper, at least
0.3 m long; strength her underside's).

**Room at her front and tail** (`offset`, upgrades.py `check_room`): a winch drum low ahead of her bumper
face (z 0 to 0.17 m, y -0.29 to -0.07 m about her bumper's middle), its line just ahead of it (to 0.2 m),
the bullbar's rails ahead of that (0.2 to 0.25 m, the low rail parted for the line, its two legs back to
her bumper at the outer ends), and V2's oil cooler raised above the winch (y 0.06 to 0.36 m). At her
tail the plank mounts' rail runs across the top of the reserve can rack, on two brackets outboard of it.

The ground anchor goes with the Thane's recovery spade in V5.

### The rear winch (V5)

(0.8.0) Not for the Carrier or the Surveyor (`notOn`): their own winch works the deck or jib at the back,
so their second winch slot is their bumper winch, always on (`rearWinch.front` 1 in Data/Sim/Vehicles,
`RecoverySpec::SecondAtFront`). The person found the Carrier's bumper drum had no hook.

`rearWinch` (£1,100, 90 kg, needs an engine, slot `rearWinch`) is a second winch slung under her tail,
with its own cable and hook, on every kind with an engine. Its model (`recovery_models.py` `rear_winch`)
sits inboard of her rear bumper face, below its middle (offset [0, -0.235, 0.13], size [0.7, 0.23, 0.24]
in the rear point's box), clear of the reserve can rack and the tow hitch slot outboard of it and the
hydraulic ramps' pump to her left.

**Her tuning.** Every kind with an engine has a `rearWinch` block beside `winch`: `on` 0 (the upgrade sets
it 1), `fairlead` 0.2 m below her rear point's middle and 0.02 m behind her bumper face, `hookRest` 0.15 m
behind that, `maxCable` 30 m, her front winch's `speed`, and `pull` 0.6 x her kind's own winch's.
`RecoverySpec` reads it into `HasRear` and `RearWinch` (an engine-driven drum whatever her front one is:
a front drum upgrade doesn't change it).

**In the recovery world** (`Sim/Recovery/Recovery.*`) her rear winch is a slot of its own, made by
`AddTruck` and `Retarget` (`SyncRear`) and dropped with her by `RemoveTruck`, or by `Retarget` when the
upgrade comes off (its hook goes with it). It shares her `TruckState` and sim and holds its own
`WinchState`, so the hands (`TakeHook`, `AttachHook`, `DropHook`, `Reeve`, `LetGo`) work on it by its
slot as on any winch. It is never a truck to hook on or to step: `SlotOf` and `Find` give her own slot,
`MainOf` and `RearOf` go between the two, `WinchOf(her slot)` steps both drums (their pulls on her and
on what each is hooked to, their drag on her crank summed), and `WinchOf(the rear slot)` is null. A
truck's pull on another is now kept by the pulling winch's slot (`Truck::Pulled`), so two winches on one
truck both pull. `UDIRecoverySubsystem` gives the rear slot her truck too (`MapRear`), `SlotOf` skips it,
and `WinchSlot(T, Which)`, `HookRest`/`Fairlead(T, Out, Which)`, `HostTakeHook(..., Which)` and
`HostLever(..., Which)` take 0 for her front winch, 1 for the rear; `HeldSlot(P)` is the hook a player
holds. `FDIWinchSnap::Which` tells the clients which it is: `ADIRecoveryState` draws each cable and
hook (the rear one's hook turned to face away from her tail), and `UDIRecoveryHands` offers both hooks,
works U and Y at the nearer fairlead, and in her seat works the rear winch while its hook is out and her
front one's is home.

Tests: `recovery_gear_test` (a Ranger with the rear winch draws a free-rolling Ranger 7 m in to her
tail while her front winch drags her 13 m to a post, both lines taut at once; her own tow hook refused
for the rear hook; refused on the Sixty with no engine; unbolted and bolted on again; she goes and it
goes with her), and on the PC `Tools/haul_test.ps1` step `haul:rear-winch` (bolted on the Carrier, its
hook taken from its rest at her tail and put back).

## V4: cab, lights and air

Fourteen upgrades in the family `cab`: seven in part 1 (lamps and air), seven in part 2 (gauges, the
heater and demister, the wireless set, lockers and the roof rack). Checked in SimTest `cab_kit_test` and
`cab_comforts_test` and on the PC by `Tools/cab_kit_test.ps1`.

| Upgrade | Point | What it does |
|---|---|---|
| Spot lamps `spotLamps` | front, on her bumper's top | two beams, 4000 lm, 200 m, 6 deg cone; `lamps.extra` +0.6 |
| Flood lamps `floodLamps` | front, on her bumper's top | two beams, 2400 lm, 40 m, 60 deg; `lamps.extra` +0.5. Slot `bumperLamps` with the spots |
| Roof lamp bar `roofLampBar` | roof, its front edge | two long-range and two wide turned 30 deg out; `lamps.extra` +1.2 |
| Rear work lamps `workLamps` | rear, behind her chassis' end | two beams tipped 40 deg down, switch `work`; `lamps.work` +0.5 |
| Onboard compressor `compressor` | bed (or her load space), front corner on her right | `air.on` 1; `engine.friction` +4 |
| Air horns `airHorns` | roof, her right side | `requires` the compressor; `horn.air`, `horn.level` 2.2, `horn.pitch` 0.72 |
| Tyre pressure kit `tyrePressureKit` | cab console | `requires` the compressor; sets her `ctis` (floor 0.3, deflate, inflate); a `ctis` valve in her cab. `notOn` the trucks that have their own |
| Tilt gauge `tiltGauge` | cab console, lane x -0.035 | `gauges` tilt: her lean to her right, -40 .. +40 deg, red past 30. A pendulum: reads with her master off |
| Oil temperature gauge `oilTempGauge` | cab console, lane x -0.09 | `gauges` oilTemp: 40 .. 160 C (the sim's new `Systems.OilTemp`) |
| Wading depth gauge `wadeGauge` | cab console, lane x -0.145 | `gauges` wade: 0 .. 2 m, the deeper of her water line and her deepest wheel's water |
| Heater and demister `heaterDemister` | cab console, lane x -0.21 | `cooling.heater` 0.3; a `heater` switch in her cab (click) |
| Wireless set `wirelessSet` | roof, her right rear | `radio.bearing` 0.35: a bearing's wedge and skew from her cab times that |
| Kit locker `lockers` | bed (or load space), front corner on her left | `kit` 2 straps, a shovel (V3's extra kit) |
| Roof rack `roofRack` | roof, her middle | `kit` 2 planks, a rope |
| Amber beacons `amberBeacons` | roof, its back corners (`boxes`: only the two pods take room, 0.7 m behind the roof's middle) | two beams, switch `beacon` (its own dash switch `beacons`), 900 lm amber, 6 to 16 deg, going round 1.5 times a second (`UDITruckLamps::BeaconRevs`), no shadows; the domes flash as a beam faces you. `lamps.beacons` +0.15. Every player's HUD marks a truck whose beacons turn, past 40 m (`UDITruckLamps::DrawBeacons`) |

**Part 2 in the sim.** `SystemsState::OilTemp` follows her water plus `oil.tempRise` (30 C) times her
work (shaft power over her torque curve's peak power), lag `oil.tempLag` (60 s); only gauges read it
(`FDIFixView::GaugeOilTemp` sends it to every machine). `cooling.heater` (0 as she comes) with
`TruckState::Heater` on draws `Ua * heater` more from her water (a seventh of it with her engine stopped).
`radio.bearing` (`VehicleSpec::RadioBearing`, 1) is passed by `UDIDirectorSubsystem::HostBearing` as
`Radio::Bearing`'s `Sharp`. **Mist** (`Sim/VehicleUpgrades/CabMist`, every truck): with someone in her and
the weather wet (rain or fog, plus half the night's cold) it rises at 1/300 a second; it falls at 1/400
otherwise; a demister on with her water from 45 to 75 C clears it at up to 1/15 a second; never past 0.5.
`UDICabMistSubsystem` steps it on every machine (occupied: a player possesses her) and turns up her
`glass` slots' Opacity and Dust near the camera, by `MistedPane`: at the most mist +0.05 opacity a face
(never past 0.17) and +0.2 dust, so a pane drawn two sided still lets over two thirds of the view
through. (0.8.0 added up to +0.25 a face, to 0.6: in the rain the Scout's windscreen filled white with
the sky's reflection, from the seat and from outside.)

**Gauges in the game.** A row's `gauges` (`dial`: tilt, oilTemp or wade) gets a pod (`cab_models.gauge_pod`)
and the tool writes each face's middle (the pod's front, looking back at her driver) and radius into her
vehicle.json place. `UDIDashSubsystem` draws each fitted gauge on its pod (the dial faces' atlas has a
third row for them, `DeadIronDash::GaugeScales`; quad 2 mm proud of the pod, needle pivot 3.5 mm),
refits when the gauge parts on her change, and leaves a needle at rest when its upgrade is worn out (or,
oil temperature and wading, her master is off).

New in a row (V4): `beams` (each lamp: `switch` "lights" or "work", yaw and dip in degrees, lumens,
reach in m, inner and outer cone; the tool writes each one's `at` on her into her vehicle.json place),
`controls` (cab controls it adds: an `id` her cab already works, "ctis"; the tool writes where it is
clicked), `requires` (another upgrade it works through: it bolts on without it and does nothing;
`Working` zeroes it, `Lacks` says "needs an onboard compressor on her to work" on the hands' line and the
control's prompt) and `notOn` (`kinds` and `why`: the kinds it is not for, said when carried to one).

New in the truck sim, each off as she comes: `lamps` (head 1, extra 0, work 0, drain: her battery draws
`(head + extra) * drain` per second with her lamps on and master on, `work * drain` with her work lamps
on, engine running or not), `horn` (level, pitch, `air`: an air horn sounds only with her engine
running), `air.on` (`VehicleSpec::HasAir`). `TruckState::Lights` and `WorkLights` carry her switches into
the sim. A `set` edit worn past half does nothing, and `set` and `add` make a path her tuning lacks
(`horn`, `lamps`, `air` are not in every kind's file); `mul` still refuses one.

**In the game**: `UDITruckLamps` makes a spot light (no shadows) for each beam of an upgrade on her and
lights its lens glass with her lamps (work lamps with her work lamps switch; a cab with no such switch
runs them off her lamps switch). `UDIVehicleUpgradeSubsystem::WorkingParts` says which upgrades work now
(on her, not worn out, not lacking what they need); `Recab` gives her a copy of her kind's cab seat with
the controls of the upgrades on her added (`ADITruck::SetUpgradeCab`), so the tyre pressure valve is
aimed at and worked like the big trucks' own (hold left click and drag).

**The cab console** (point `cab`): `cab_models.console` finds, for each kind with a seat (cabs.json), a
box 34 x 12 x 10 cm (plus 2 cm round it) ahead of and above her driver's eye, clear of all her meshes,
seen from the eye and outside 12 degrees of straight ahead, towards her middle; `mount_of` the roof
lining or shelf it hangs from or stands on (the straps drawn to it).

**The clash check**: each V4 upgrade is tried in the ways `cab_models.variants` gives (lamps spread
apart, the whole moved), plainest first, until none of its triangles cuts into any of her own parts
(`clearance.piece_cuts`: an edge through a triangle, either way) nor into an upgrade placed before it
that can be on her with it. A V4 model that stands on her floor (`STANDS`: the compressor) is set on the
highest of her under its base, looking down from 0.6 m over its point, so it never sits hidden inside
her bed's frame. If no way is clear, the kind has no room for it: the tool writes it in points.json
`noRoom`, and `Fits` says "no room for it on her front bumper". Its row's `offset` and `size` are the
lane it keeps to in the point for `check_room`; where its model sits is the point (or
`cab_models.shift`) plus the variant.

## V5 role kits: hauling and towing (part B)

Family `role`. The Carrier's deck kits (PR 1), the towing kits: the Drover's underlift, the Wayfarer's tow pack
and winch bar, the Colossus's ballast, heavy drawbar and trailer air brakes (PR 2); the Sixty low trailer's
extra axle, steering dolly and loading winch (PR 3, with her tuning: Docs/Haul.md "The low trailer"). The deck itself (ramps, rails, the winch taking a truck up to the headboard) is Docs/Haul.md.

| Upgrade | Point | What it does |
|---|---|---|
| Deck winch `deckWinch` | bed, slung under the headboard (slot `winchDrum`) | `winch.pull`, `winch.speed` x1.6; needs an engine |
| Hydraulic ramps `hydraulicRamps` | rear, the power pack on her left | `deck.rampLength` +1.2, `deck.rampTime` 2.5, `deck.powered` 1 |
| Tilt bed `tiltBed` | bed, the rams under her middle | `deck.tilt` 1: let down, one straight slope foot to headboard |
| Deck extensions `deckExtensions` | bed, channels under her tail | `deck.overhang` +1, `deck.capacity` +2000 |
| Lashing points `lashingPoints` | bed, rails along her deck's edges | `deck.lashed` 1. Standard on the Carrier (`standard`: on her as she comes) |
| Underlift `underlift` | rear (slot `towHitch`), folded under her tail | Drover: `underlift.on` 1 |
| Tow pack `towPack` | rear (slot `towHitch`) | Wayfarer: `tow.rating` +1500, `tow.trailerBrake` 1.3 |
| Winch bar `winchBar` | bed, lying on her floor | Wayfarer: `winchBar.on` 1 |
| Ballast blocks `ballastBlocks` | bed, in her ballast box | Colossus: 6000 kg, `ballast` (outside her allowance) |
| Heavy drawbar `heavyDrawbar` | rear (slot `towHitch`) | Colossus: `tow.rating` +40000 |
| Trailer air brakes `trailerAirBrakes` | sills, a tank each side | Colossus: `tow.trailerBrake` 1.6; needs an engine |
| Extra bogie axle `extraAxle` | bed, under her deck ahead of her bogie | Sixty: `deck.capacity` +15000, `tyre.rearSpread` x1.5, `suspension.rear.stiffness` x1.3 |
| Steering dolly `steeringDolly` | rear axle (slot `steering`) | Sixty: `steering.rear` 0.6, her last axle steered against her front |
| Loading winch `loadingWinch` | bed, under the front of her deck (slot `winchDrum`) | Sixty: `winch.pony` 0.16, her winch winds with no tug |

All five are `home` the Carrier (a deck is hers). Their models (`Tools/vehicle_upgrades/haul_models.py`)
sit under her deck's floor or in its edge rails, so a carried truck never stands in one. Her own deck
numbers come from her own tuning (`UDIVehicleUpgradeSubsystem::HaulOf`, `HaulSpec` beside her
`RecoverySpec`). Checked in SimTest `deck_test` and on the PC by `Tools/haul_test.ps1`.

## Cranes and lifting (V5 A)

Ten rows in family `role` (Data/VehicleUpgrades/upgrades.json): seven cranes and booms (slot `crane`,
needs an engine), two sets of legs (slot `legs`) and a counterweight. Their work is not an edit of her
tuning: a crane row has a `crane` block, legs a `legs` block, the counterweight `craneMoment`
(`Upgrade::bCrane`, `bLegs`, `CraneMoment`).

**The Drover's own crane** (the person, 7 Dec 2026: "the drover crane should work out of the box"). Dead
Iron bakes it into her `fixtures`: the turret over her tail, the boom folded forward over her bed.
Tools/vehicles/drover_crane.py (export step after round_exhausts.py; CI `--check`) takes it out into
`parts/crane_column|boom|stage1|head.glb` and writes them on `fixtures` as `moving`, with a `crane` block
carrying `own` (its numbers: no upgrade row, nothing to buy), `stow` 180 (rests pointing forward),
`pitch` (the boom rises 7.8 degrees toward its head: the stage and the falls follow it) and `modelOut`
(drawn run out; the stage runs back in from there). `UDIVehicleUpgradeSubsystem::HostOwnCrane` mounts an
`ADITruckCrane` on every Drover with its remote by the turret; a crane upgrade on her gets its own crane
and remote beside it (`CraneOn` gives the upgrade's first). Its rope along the boom is left off: the hoist
draws its falls from the head. Run upgrades.py before it (export order), so the upgrades still clear it.

**The Drover's fit-out** (the person's Wetherby feedback, 15 Dec 2026). Tools/vehicles/rebuild/drover_fit.py holds
the numbers and writes the data (`--check` in no CI yet: run it after editing); `blender/drover.py --fitout`
builds the meshes (blender/drover_fitout.py), then finish_vehicle.py, bake_wear.py and check_rebuild.py. All of
it is data-driven, so any kind can carry the same blocks (the Surveyor III is next):

- `crane.luff` {`pin`, `min`, `max`, `rate`, `rest`, `ramBase`, `ramBoom`}: the boom luffs about its foot pin
  (`ADITruckCrane::LuffTurn`), `min`..`max` degrees from as drawn, no lower than as drawn within `rest` degrees
  of its stow slew. Movers `ram` (pivot `ramBase`) and `rod` (pivot at the ram's pin on the boom) turn to meet.
  The hook's reach (`St.X`) and the falls' drop follow from the boom's run and luff, so `Rated` rises as it goes
  up. Keys `CraneRaise` / `CraneLower` (Page Up / Page Down; LB + D-pad right / left), the remote in hand.
- `crane.remote` {`at`, `yaw`}: where its remote stands in its holder (`RemoteRest`).
- `legs.own` {`label`, `share`} with `out`, `lift` and `controls` [{`side`, `up`, `down`}] on a `legs` block of a
  part's own (the Drover's on `fixed`, movers `legFL`/`footFL`...): legs that are not an upgrade, used when no
  legs upgrade is fitted, worked by the UP / DOWN buttons (`UDIHoistHands::LocalLegs`, `ServerLegs`), not the
  remote. DOWN runs them out, down and lifts her `lift` m on them (`LegForces` holds the feet at `Heads` + lift).
- Locker doors: hinged parts (`drawn` "door": a "lid" counts as a bonnet and stops a tilt cab tipping; top hinge), and `lockers` [{`door`, `x`, `z`, `y`, `word`}] in
  Data/Sim/Vehicles/<kind>.json: each bay is a load space (`FDILoadSpace::Of`) while its door is open; shut,
  what is in it stays (`Holds`).
- `spareWheel`: a road wheel part with the road wheels' `swap` (`wheel_drover`), so it goes on any hub.

| Row | Point | On | Reach (m) | Stages | Slew (each way) | Moment (kg m) | Most (kg) | Share, no legs | Rigs a truck |
|---|---|---|---|---|---|---|---|---|---|
| loadingCrane | bed front | any with room: Ranger, Carrier, Colossus | 1.6 to 3.6 | 2 | 130 | 2200 | 900 | 0.5 | no |
| partsDavit | rear bracket | any | 0.9 to 1.3 | 1 | 100 | 300 | 250 | 1.0 | no |
| heavyCrane | bed front | Carrier, Colossus | 1.9 to 6.0 | 3 | 140 | 9000 | 3000 | 0.45 | no |
| surveyorJib | rear bracket | Surveyor | 1.7 to 4.5 | 2 | 140 | 3600 | 1200 | 0.5 | no |
| longBoom | rear bracket | Drover, Colossus | 1.6 to 4.0 | 2 | 30 | 14000 | 6000 | 0.6 | yes |
| twinBoom | rear bracket | Drover | 1.5 to 3.25 | 2 | 35 | 24000 | 10000 | 0.6 | yes |

Legs: `stabiliserLegs` (sills, share 1.0, out 0.9 m) and `outriggers` (Drover and Colossus, share 1.25,
out 1.4 m). `counterweight` (Drover, low on her front, 240 kg): its crane lifts a quarter more.

**The rules** (Sim/VehicleUpgrades/TruckCrane, plain C++, SimTest truck_crane_test): what a crane lifts
at a reach R from its slewing pivot is `min(MaxKg, MomentKgm x share x moment / max(R, ReachMin))`, all
times its effect (worn, it lifts less). `share` is its `noLegs` with no legs down, her legs' share with
them down (worn legs give part of theirs). `RigOf` reads her crane, legs and counterweights from what is
on her; `Refuse` says why a load won't come up. The load on her hook pulls her down where it hangs
(`HookLoad`), so she leans; her legs down are props at their feet (`LegForces`: push only, from where each
foot stood when let down, a centimetre's sink under its share of her weight, damped, the pad gripping).
The proof: a Ranger's loading crane takes 733 kg at 3 m with her legs down, 367 kg with them up, so her
own engine (560 kg) comes up only with them down; 400 kg swung out to her side at 3 m rolls her 1.5
degrees, and with her legs down 0.02.

**The models** (Tools/vehicle_upgrades/crane_models.py): a crane is placed at the front of her bed
(searched back from the bed front for floor and room behind her cab) or on a bracket at her tail (rails
forward to her frame); its post is tall enough for the boom and its sheave to swing over her cab. The
static part (`upg_<id>.glb`) is the base plate and slewing ring; its moving meshes are its column, boom,
stages and head (`upg_<id>_column`, `_boom`, `_stage1`..., `_head`), each about its own pivot, in the
place's `moving` list with their own surfaces; its `crane` block gives the pivot, pin height, the hook's
drop below the head and each stage's travel. Legs are housings under her sills either side, outboard of
her rails, searched for room along her and down, with legs and feet as moving meshes (`legL`, `footL`...)
and the stowed pads in `legs.feet`. `crane_room` refuses a crane whose stowed pieces, or whose boom swung
to either end of its slew with its stages out, cut any of her parts (but the floor under it) or an
upgrade that can be on her with it. The importer brings each moving mesh in as a mesh of its own.

**In the game**: `ADITruckCrane` is the shed's overhead hoist (`ADIOverheadHoist`) with its runway made a
boom: the actor sits at the crane's pin on her, turned by its slew, its +X along the boom; the hoist's
trolley along the runway is the hook's reach, its chain the hook's height. `UDIVehicleUpgradeSubsystem`
makes one for each crane upgrade on a truck (host; replicated) and takes it away when it comes off. It
re-rates the hoist's limiter every tick from `Rated` at the hook's reach, so asking it to lift more stops
it (it still lets down). Its remote (the hoist's) rests on her by the crane's base (`RemoteRest`); the
hoist hands work it, with Left/Right turning it (`TurnDir`) and the new keys `CraneOut` / `CraneIn` (Up /
Down arrows since 2026-12-02, LB + D-pad down / LB + left stick click) running the boom, and the mouse wheel the hook. Taken from its rest with her
stood still, her legs run out (3 s) and let down (3 s); the crane adds `HookLoad` and `LegForces` to her
own sim's pulls (`IDITruckPulls`). A crane only rigs a truck by her bumper if its row says `rigs`, and
never its own truck. A truck crane is hers: the shed's hoist upgrade doesn't gate it.

**Hands-off**: Tools\vehicle_upgrades_test.ps1 now ends with `crane-refused` (a Scout is told why a
loading crane won't go on her), `crane` (the loading crane and legs go on the Ranger and a crane is made
on her), `crane-legs-up` (560 kg on the hook at 3 m doesn't come up, and the limiter says so) and
`crane-lifts` (her legs down, it comes up at least 20 cm).
## V5: ground, crew and workshop kits

Part C of stage V5 (parts A and B, the hauling and towing kits, are their own). Eleven upgrades in the
family `role`, each refused on a truck too small for it. Checked in SimTest `role_kits_test` and on the
PC by `Tools/role_kits_test.ps1`.

| Upgrade | Point | Kinds | What it does |
|---|---|---|---|
| Dozer blade `dozerBlade` | nose (blade mounts) | Drover, Colossus | `blade` block: drag 26 kN, edge 0.62 m ahead of her front, drops 0.28 m. Switch `blade` in her cab |
| Recovery spade `recoverySpade` | tail (spade mounts) | Drover, Colossus | `spade` block: holds 320 kN, 0.6 m behind her tail, drops 0.35 m. Switch `spade` |
| Canvas tilt `canvasTilt` | cover (bed sides) | Ranger | `loadFloor.high` 1.5 m. Slot `bedBody` |
| Hard body `hardBody` | cover | Ranger | `loadFloor.high` 1.6 m; carries a strap and a shovel. Slot `bedBody` |
| Spotlight ring `spotlightRing` | roof | Ranger | four work beams, ahead, behind and to each side; `lamps.work` +0.8 |
| Searchlight `searchlight` | roof | all but the box trailer | one beam, 6000 lm, 300 m, 2 to 5 deg, switch `search` (its own dash switch `searchlight`); `lamps.search` +0.5. Its yoke and lamp are `moving` meshes (vehicle.json `search`): they turn at 60 deg/s to where its driver looks (`ADITruck::SearchAimFrame`, `FDITruckControls` SearchYaw/SearchTilt), tipping 20 down to 15 up. Each foot stands on the roof's skin under it (`role_models.top_under`). Its box is its footprint; its post stands above it, as the long-range wireless's whip does, so the lamp shines over a roof lamp bar ahead of it |
| Roll cage `rollCage` | cage (cab inside) | Scout | a guard, zone `roof`, takes 0.8 of a knock |
| Parts store `partsStore` | bed | Wayfarer | racks down both sides (`takes`); carries 2 straps and a kinetic rope |
| Workshop fit-out `workshopFitOut` | bed | box trailer | bench and vice, shelving, a field press (`press`) and a generator (`generator`); `takes` four rooms on her floor |
| Tea stove `teaStove` | bed | Wayfarer | Interact at it at night: everyone at it waits for morning (`use` `morning`) |
| Long-range wireless `longRangeWireless` | roof | Scout | needs `wirelessSet`; `radio.range` 0.25: a call's bearing also says how far off |

**New points** (`upgrades.py` `points_of`): `nose` across her front below her bumper (or her hull's
front), `tail` behind her chassis' end, `cover` over her bed, `cage` under her roof inside her cab. The
heavy trucks' nose and tail take 1.2 t to 2.5 t; the rest have none, so a Ranger is told "she has no
blade mounts to bolt it to".

**New in a row**: `press` (true: the tool writes where its bed is into her vehicle.json place, `press`)
and `takes` (rooms on her load floor, design frame `[x0, x1, z0, z1]`, that its racks or bench take:
the cargo puts nothing there). The overlap rule at a point now applies only to two upgrades some kind can
take together (the trailer's fit-out and a truck's compressor share a point name but never a truck). A
row's `rim` (m) makes its lane only a band that wide round the rim of its box, across and along (the
spotlight ring round a roof): an upgrade wholly inside its open middle (the wireless set) is clear of it.
The fit-out shares the slot `bedFitting` with the kit lockers: a trailer has one or the other.

**The blade and spade** (`Sim/VehicleUpgrades/GroundKit`): blocks in her tuning made by `set` edits,
worked from switches in her cab (`TruckState::Blade`, `Spade`). The host's `UDIVehicleUpgradeSubsystem`
is an `IDITruckPulls` source and runs `StepGroundKit` before each of her small steps:
- the blade, down, going forward faster than 5 cm/s: every 25 cm its edge goes it levels round patches
  across her rub width (and the stretch back to the last stroke) with `IDig::Level`, a new dig map op
  (kind 4, `Code` the radius in cm) that zeroes depth and pushed-up mud and is sent to every machine
  like the others; it drags up to its `drag` from 0.6 m/s;
- the spade, down: its teeth dig in where they are, and a stiff spring (full hold over 12 cm, damped)
  holds that spot back to there, up to `hold`; past that it ploughs (the spot follows her).
Every machine draws the blade and spade parts let down by their `drop` while their switches are down
(eased at 40 cm/s).

**Loads**: `Cargo::Floor::High` (a stack's top over her floor, if not the tuning's) is her tuning's
`loadFloor.high`; `UDICargoComponent` uses it and adds every fitted upgrade's `takes` to her fixed rooms.

**The roll cage**: `InZone` zone `roof` (up near her roof, knocked down or from the side up high).

**The field press**: the host makes an `ADIFieldPress` (an invisible replicated box tagged `DIBodyPress`)
attached to a trailer whose fit-out works, its bed where the fit-out's press is drawn, and takes it away
(letting down what lay in it) when the fit-out comes off or wears out. The repair rules and hands treat
it as the shed's bench press (`UDIRepairSubsystem::PressesChanged` finds it again).

**Proved** (SimTest `role_kits_test`, on made-up ground): a Drover with the blade down drives a track
churned 40 cm deep and leaves it under 6 cm; a Ranger then drives it without being thrown about (her body
turning under half as fast as on the churned one); blade up the ruts stay, blade down she is slower. A
Drover parked on wet grass with her own winch's full pull at her fairlead is dragged over 2 m bare and
holds within 30 cm with the spade down. A 1.4 m part is too tall for a bare Ranger's bed and fits under
the tilt or body. The ring lights the ground over 10 m all round; the searchlight reaches over four
times as far as the Scout's headlamps. On the PC (`Tools/role_kits_test.ps1`): the field press rides in
the trailer and a bent wing is pumped straight in it; a Drover's blade levels as she drives and her spade
digs in.

**The fit-out's generator**: a row's `generator` (true) makes the tool write where it is drawn into her
vehicle.json place (`generator`). The host makes an `ADIFitGenerator` (an invisible replicated box tagged
`DIGenerator`, with a replicated `Key` "fitgen_<truck>") riding there while the fit-out works, and takes it
away when it comes off. `ADIWorkPower` finds it like the shed's generator (`KeyOf` is its Key, the same on
every machine and in the save; a line for one not made yet is kept until it is), so work lights plug
into it, it is pulled over with Interact and filled from a jerry can. Its tank starts empty: no free
diesel.

**The tea stove**: a row's `use` names what Interact does at it (looked at within reach, like a shed
upgrade's use: `UDIUpgradeHands`, `UDIVehicleUpgradeSubsystem::Usables` and `HostUse`). `morning` is the
shed stove's own rule (`UDIUpgradeSubsystem::HostWaitForMorning`): at night, with everyone within 8 m of
a stove, the clock goes to 7 o'clock; by day it just says it's warm.

**The long-range wireless**: her tuning's `radio.range` (`VehicleSpec::RadioRange`). A call heard in her
(`CallIn::Bearing`, given her `RadioBearing` and `RadioRange`) also says how far off the job is from the
signal's strength, within that share: its search area is cut to a band of the cone.

**Proved** (part C's second PR): SimTest `role_kits_test` checks the rows, that the long-range wireless
is refused without the wireless set, and her tuning with both; `director_test` checks a ranged bearing
still holds the site, says "km off" and covers under a third of the cone's area. On the PC: the
fit-out's generator rides in the trailer, is found as a generator with an empty tank and goes with the
fit-out; a Wayfarer's tea stove can be used.

**Waiting**: crew benches wait for a
way for a second player to ride in the back of a truck (there is none yet: only the cab's passenger
view).

### Wide tracks (V5): removed

The Thane-only wide tracks went with the Thane (14 Dec 2026).

## Balance and paths (V6)

**Tiers.** Each row of `upgrades.json` has a `tier` (1 to 5): the contract tier that must be open
(`DeadIronContracts::Book::TierOpen`, from reputation) before the parts book sells it. 28 upgrades are
on sale from the start, 23 at tier 2, 19 at tier 3, 15 at tier 4 and 2 at tier 5 (the Drover's twin
booms). The tool copies `tier` onto every upgrade place in vehicle.json;
`Sim/Shop/Catalogue` reads it (`Item::Tier`), its details say "On sale: from the start" or "once tier N
contracts are open", and `TierWhy` gives the refusal the book shows ("Not sold to you yet: …"). The
book's Add button checks it on every machine (`UDIContractSubsystem::TierOpen` replicates), and the
host checks it again in `HostOrder`, so a client can't order past it.

**Prices.** No upgrade costs more than 12 hours of the average pay of its tier's contracts (each type's
pay over `workShare` of its work clock plus travel). The big cranes and boom kits came down for it
(heavy deck crane £4400, hydraulic jib £3600, long boom £3800, twin booms £5200, A-frame £4800,
loading crane £1600; underlift and workshop fit-out £2400; extra axle £2600).

**The career** (`Data/VehicleUpgrades/career.json`, `Sim/VehicleUpgrades/Career`). A scripted team
starts with the start's Scout and its Economy level's money (Docs/Contracts.md "The Economy setting"), works the contract types it can do at its top two open
tiers (what each type needs: `needs`, in trucks, kinds and upgrade capabilities such as lamps, crane,
big crane, boom) and buys down `fleet` (every truck kind and the kit that opens the big work) as soon
as each is affordable and on sale, on every Economy level and for three players (finds and restores,
buys runners, buys refurbished). SimTest `economy_test` runs it (it was `career_test` before the 1980
repricing): at Fair the restorer has the whole list in about 151 hours (limit 170), never more than 16
hours waiting for the next thing, the purse never below nothing; and each contract type's needs are on
sale by the tier it is offered at.

**The build sheet** (`Sim/VehicleUpgrades/BuildSheet`). `BuildSheet(Book, Fitted, AllowanceKg)`: a
heading (upgrades' weight against her allowance; ballast doesn't count) and a line per upgrade on her
with what it does in words and its state (sound, worn with its share, worn out, or "does nothing" with
`Lacks`' reason). The words come from a table of every tuning number an upgrade edits (a new edit path
without words fails `build_sheet_test`), then its crane, legs, guard, kit, gauges, press, generator.
`UDIVehicleUpgradeSubsystem::SheetOf(Truck)` builds it on any machine, and **Your trucks**
(`VehicleUpgrades/SDITruckSheets`), a panel of its own on **Tab** (pad **LB + View**, free in both places;
the person's ask, 30 Nov 2026, in place of an Esc menu page), lists every truck's. The backpack moved
from Tab to **I** for it.

Wear and repair, and trucks arriving with an old upgrade, were built in V0.

## Checks

- SimTest `economy_test` and `build_sheet_test` (V6): see Balance and paths above.
- SimTest `vehicle_upgrades_test`: every kind's points; allowance the same in the tool, the C++ and her
  register; a place on her exactly where `Fits` says; refusals with their reasons (too heavy, too big,
  no point, home only, needs an engine, over her allowance); a Scout's upgrade going on a Ranger;
  her tuning changing and changing back, worn halfway, edits to what she's built as refused; her rear
  sitting up on the proving ground; wear; arrivals (about 20 % of old trucks, never a new one).
- SimTest `running_gear_test` (V1), on made-up level ground so only the upgrade differs: in a bog
  rising 15 in 100, mud tyres and chains get more than twice as far as her own, all-terrain between,
  road tyres bog down; up a tarmac hill of 7 in 10, her own and road tyres climb, mud tyres and chains
  spin; stopping from 12 m/s on tarmac (with the servo, so the tyres limit it), road shortest, mud and
  chains longer; coasting, road tyres roll freer and chains drag; twin rears sink less and get further
  in a bog; lifted, she stands 8 cm higher and clears a 42 cm rock her own underside grounds on; the
  locker turns both front wheels together; the crawler box and overdrive gearing; the exhaust brake
  slowing her with her foot off, nothing at idle; heavy springs settling less under three tonnes; one
  set of tyres at a time; "she has that already"; a tread riding each of her four wheels.
- SimTest `engine_upgrades_test` (V2): the table above.
- SimTest `cab_kit_test` (V4): each lamp set's light on the ground at night against her headlamps
  (spots reach furthest, floods widest, the work lamps behind her), their draw on her battery with the
  engine off, air horns louder and lower only with the compressor and her engine running, the tyre
  pressure kit letting a Ranger's tyres down from her seat only with the compressor, which kinds take
  each and why not, a Ranger's console point ahead of and above her driver's eye within reach. (The tool
  itself refuses a V4 model cutting into her.)
- SimTest `cab_comforts_test` (V4 part 2): the gauges' scales; on every kind that takes them a face that
  looks at her driver, within reach, none overlapping; her oil near her water idling and above it in a
  hard pull; the heater taking heat from her water, the switch doing nothing without one; mist rising with
  her driver in on a wet night, capped at half, a cold demister no help, a warm one clearing it in seconds,
  slowly clearing empty, none on a dry day; every kind's window glass (as the build script makes it)
  letting over two thirds of the view through at the most mist and a little cloudier than clean; the wireless set's bearing; the lockers' and rack's kit; which
  kinds take each. SimTest `director_test`: a wireless set's bearing under half as wide and still on her.
- `Tools/cab_kit_test.ps1` (V4, PC): after the night pictures, the three gauges drawn on a Ranger's pods
  (tilt mid-scale, wading at nought), the heater switch and her own sim's heater, a sharper bearing, her
  glass misting with her driver in on a wet night, no pane drawn more opaque than the mist's cap.
- SimTest `shop_test`: each vehicle's upgrades, a line per vehicle at the end of its chapter, ordered from the purse.
- SimTest `recovery_gear_test`: every piece fits some kind and its edits apply there; her own
  `RecoverySpec`; a Drover bogged with her brakes locked, her own winch slipping at 110 kN and leaving
  her in the bog, the heavy winch dragging her onto firm ground; the electric winch winding her to a
  post with her engine stopped and drawing her battery (not with a flat one); plank mounts and
  `Retarget`; a tree's knock at 7 m/s denting a bare bumper 16 cm and, behind a bullbar, 2.4 cm, the
  bullbar bent; the sump guard's and sliders' zones.
- `Tools/vehicle_upgrades_test.ps1` on the PC (host and guest): order a Ranger, buy the springs from the
  book, fit them, her sim's rear stiffer on both machines, off again, the save;
  a heavy winch on her and the recovery world's numbers for her twice her kind's pull.
- `Tools/cab_kit_test.ps1` on the PC (solo): a Ranger, the tyre pressure kit idle without air, the
  compressor, tyres let down from her seat, air horns, then at night each lamp set lit in turn with a
  picture of its reach (`cabkit_night_*.png`), and her battery draining with them.
- SimTest `deck_test` (V5, Docs/Haul.md): each Carrier kit doing its job against her plain deck.
- SimTest `tow_test` (V5, Docs/Haul.md "Towing"): the underlift, winch bar, tow pack, heavy drawbar,
  trailer air brakes and ballast blocks.
- `Tools/haul_test.ps1` on the PC (solo): a dead Ranger winched up a Carrier's hydraulic ramps and home.

- SimTest `role_kits_test` (V5 part C): the blade, spade, loads, lamps, cage, store and fit-out above.
- `Tools/role_kits_test.ps1` on the PC (solo): the trailer's field press straightening a bent wing, the
  Drover's blade levelling and spade digging in.
- CI: `python3 Tools/vehicle_upgrades/upgrades.py --check`.

## Adding an upgrade (V1 onwards)

1. A row in `upgrades.json` (its family's `stage`), with its point, size, mass, price and edits (and a
   `slot` if it can't be on her with another of its kind), and its `offset` in the point (m: across, up,
   along from its middle): its box (size about offset) must lie in the point's box (else "no room for it
   on her ...") and share none of it with another upgrade at that point, unless the two share a slot
   (the tool and SimTest refuse an overlap), so any set of them can be on her with nothing drawn through
   anything else. Keys a row may also have: `needs` ("engine"), `on` ("springs", "engine": what it hangs
   on), `open` (her bonnet must be open to reach it).
2. Its model: a function in the tool's `MODELS` that builds it from her parts (boxes in her style; paint
   surfaces named `paint*`, bare ones `raw_steel` and the like; nothing coplanar). It may give the
   tuple `(model, bolts, on)` (her frame colour and bare steel) or a dict (`running.py` says what it
   holds: any of her own surface tags, a pivot of its own, models that ride her wheels).
3. Run the tool, then SimTest; if it needs a new effect the sim doesn't have, that comes first.
4. Its line in the help topic (`Data/Help/Topics/vehicle-upgrades.md`).

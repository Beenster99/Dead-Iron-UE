# The Scout's diesel conversion

Owner: the thread "Add Scout diesel conversion job" (2026-11-30). The person said yes to a petrol-to-diesel
conversion of the Scout as a job in the game, scoped by the spark plug thread (Docs/SparkPlugs.md) as: the
fitted engine decides petrol or diesel and how she pulls; the parts that go with each fuel; a diesel engine for
the Scout in the parts book as a 3D part; a "convert to diesel" contract. Help topic: `diesel-conversion`.
The swap can be done any time on any Scout the team owns; the contract only pays for doing it.

## Another engine in her bay

A kind's bay may take engines other than her own. Each is a place of its own in her vehicle.json, written by
`python3 Tools/vehicles/diesel_conversion.py` (CI runs `--check`) for every kind whose tuning has `"engines"`:
only the Scout, whose `engineDiesel` is Dead Iron's own diesel four for her (CONFIG.engines at 64766a9; the
engine she had before PR #272 made her petrol, kept as SimTest/Vehicle/data/scout_diesel.json).

New fields on a place (Sim/Workshop/PartsRegister `Place`):

- `fuel`: "petrol" or "diesel". A part with a fuel goes on only when the engine in her is of that fuel (or
  none is in): `ERefusal::WrongFuel`. Engines carry theirs; Tools/vehicles/plugs.py marks every plug.
- `instead`: the places it goes in instead of. It goes on only when they are off, and they only when it is
  (`ERefusal::InsteadOn`, naming the one in the way). What hangs `on` a place hangs on what goes in instead
  of it too (the fan and dynamo on either engine; `Teardown::MountsGone`, `InTheWay`).
- `as`: the truck sim's slot it stands for ("engine", "fuelPump", "fuelFilter"). Her record of the part
  (wear, faults: `TruckState::TakePart/PutPart`) is kept under that slot.

The Scout's conversion parts, all add-ons (not on her as she comes), placed after her own parts and before her
vehicle upgrades: `engineDiesel` (instead of `engine`, as `engine`; her block's shape in a darker grey with
four injectors, their pipes and a leak-off rail), `injection` (on the diesel, instead of `carburettor`: an
in-line pump on its cradle), `glow0..3` (on the diesel, each instead of `plug<n>`, swap "glow", Tools/
vehicles/plugs.py's glow plug), `fuelPumpDiesel` and `fuelFilterDiesel` (instead of hers and as hers: their
shapes, larger). Prices: Data/Shop/prices.json `kinds.scout.slots` names their families (a light diesel
engine, a light injection pump, diesel pumps and glow plugs).

## The engine decides her tuning

Data/Sim/Vehicles/scout.json `"engines": {"engineDiesel": {"engine": {...}, "slots": {...}}}`: its own engine
block (fuel, torque curve, starter, glow plugs) and her slots (an injection pump and glow plugs, no
carburettor, spark plugs, distributor or coil). `DeadIronSim::WithEngine` (Sim/Vehicle/EngineSwap) puts it in
place of hers.

- `UDIVehicleUpgradeSubsystem` builds a truck with another engine in her a TruckSim of her own, as it does for
  upgrades: her kind's tuning `WithEngine`, then her upgrades' edits. The engine is in her retune signature.
- `UDIFixSubsystem::For` keys a converted truck's FixSpec by kind and engine (`scout+engineDiesel`), its
  `Spec.Truck` her tuning with that engine: the fixing knows she is a diesel (injectors, no choke).
- `UDITeardownComponent::HostToSim` tells the sim `Register::SimGone`: her Gone list less the slots a place on
  her stands for, less every place of the other fuel to her engine (a petrol Scout has no injection pump to
  miss). `NoEngine()` replaces "engine is gone" checks in the fixing (the oil cap, the hand levers).

## Saved games

The `vehicleupgrades` save section also holds `engine=<place>` for a truck with another engine in her;
loading calls `UDITeardownComponent::HostSetEngine`, which builds her with that engine as if she came so
(`Teardown::SetEngine`: every other engine and every part for the other fuel off, every part for its fuel on
and done up).

## The contract

Data/Contracts/types.json `dieselConversion` (tier 3): since 9 Dec 2026 it pays £500 labour plus the diesel kit
at book price (`partsAtBook`: engine, injection pump, four glow plugs, lift pump and filter, £1,112 new at Fair,
times the Economy level's prices, paid in full however late; `DeadIronContracts::PartsDue`). After the 1980
reprice the old flat £800 lost £312 with new parts. Fitting new parts now breaks even on them and keeps the
labour; reconditioned ones (about £500 for the kit, in stock about half the time) earn the difference too. The
card and the noticeboard note show both ("£500 + parts £1,112"); the ledger has the parts as their own line. And
Data/Director/director.json: dealt on the board, a petrol Scout left by a track, goals
`custom:dieselConverted` and `home`. The director maps a rule goal "custom:<key>" to Goal.Kind "custom" with
Arg <key>; `UDIVehicleUpgradeSubsystem` answers "dieselConverted" (`HostConverted`): a diesel in her bay in
place of her own, every part for it on and done up and none of her petrol ones left (`FuelPartsOn`), and she
has run on it since it went in. Career: Data/VehicleUpgrades/career.json needs a Scout or a crane.

## Not done

- Another kind's engine (a Wayfarer's in a Scout): a bay takes only the engines its own vehicle.json lists.
- The engine sounds are the Scout's own recordings either way (they are Dead Iron's diesel ones).

## Checks

SimTest `diesel_test` (the rules, SetEngine, the sim driving both ways, the parts book, the contract's data).
In game: `-DIDieselTest` / `Tools/diesel_test.ps1` (Workshop/DIDieselTest) in the stage-end run on the PC.

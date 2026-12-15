# Gear changes and the clutch (engine plan E4 and E6, 14 Dec 2026)

Plan: "Dead Iron UE: engine sound, starting and clutch plan" (Claude Doc). Sim: `Source/DeadIron/Sim/Vehicle/Shift.inl`
(included by `Engine.cpp`), tests: `SimTest/Clutch/clutch_test.cpp`.

## The lever and the gear in mesh

`TruckState::Gear` is the LEVER, what the player asked for. `TruckState::Shift.InMesh` is the gear actually engaged:
the driveline, the clutch and the gearbox ratio use it. With `gearbox.shiftTime` 0 (trailers, and every Dead Iron trace
test) the two are always the same, exactly as before.

## Automatic (the default)

Each change takes the truck's own time (`gearbox.shiftTime` in `Data/Sim/Vehicles/<kind>.json`): Scout 0.7 s,
Wayfarer 0.8, Ranger 1.2, Carrier 1.5, Surveyor 1.6, Thane 1.6, Drover 1.8, Colossus 2.0.

1. Out (first quarter): foot off (`Shift.Lift` ramps the throttle away), clutch down (`Shift.Holding`).
2. Gap: neutral, clutch held, revs fall. A box with no synchromesh (`gearbox.synchro: false`, the heavies) waits
   `noSynchroWait` x `shiftTime` longer for the shafts to slow.
3. In at three quarters (`EvGearIn`, a clunk), clutch up through its own take-up, the foot back down.

Out of neutral the change is half as long and the clutch is left where neutral leaves it (ready), so pulling away is as
it always was. A slow change on a steep hill costs speed (the Drover loses about a quarter on a 22% slope).

## The player's clutch (Settings > Controller > Clutch)

`DISettings::ClutchMode`: 0 Automatic, 1 Clutch button (held = right down), 2 Full pedal (the button eases it down at
5/s and up at 1.6/s; a pad's trigger sets it directly). `ADITruck::ClutchFrame` sets `TruckState::ClutchPedal`
(-1 = automatic) and `ClutchManual`.

- The plate follows the pedal: bite from 0.65 of the pedal to 0.3 (`PedalEngage`).
- Into gear needs the clutch down (under 0.35) or the engine stopped. A synchro gear goes in after 0.15 s; without a
  synchro it grinds (`EvCrunch`, every 0.45 s) until the shafts slow. Clutch up but the revs matched within 12%:
  a clean double-declutch.
- Let up too fast, or lugged in too high a gear: the drive drags the revs under half her idle (less with the foot
  down) and she stalls (`LuggedDead`).
- Rolling in gear with the clutch let up, a dead engine is turned by the wheels: a bump start.

## Sound

`EvGearIn` plays a gear clunk; `EvCrunch` plays `gear_grind` where it is imported, else two low clunks
(`UDIEngineAudio::PlayGrind`). The lever's own clunk only plays for trucks without a pause.

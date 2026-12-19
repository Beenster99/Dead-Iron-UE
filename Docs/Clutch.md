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

A change UP between gears is brisk: 0.6 of `shiftTime` (and of the no-synchro wait), as a driver changes up quickly on a
climb to keep the truck's way; a change down takes the whole time. Once the new gear is in, the clutch comes back up
over the change's last quarter (`Shift.Rejoin`), not over a pull-away's 0.8 s take-up, because the gearbox is already
turning with the road.

### Changing down is heard (the person, 18 Dec 2026)

"When you drop down a gear I don't seem to get a sound response." The revs sank out of gear and then slipped back up
over the pull-away take-up (foot off ended `Shift.Rejoin` at once) while the truck dragged, so they ended barely above
where they started. Now, out of gear on a change DOWN, the automatic clutch blips the throttle (`Shift.Blip`, full while
the revs are 25% or more short of what the lower gear will turn the engine at, easing to none as they reach it, never
past 92% of the governed top), and the clutch comes up at the change's pace with the foot off too. A Scout changing
3rd to 2nd at 1,600 rpm now rises to about 2,400 rpm; the voice follows the revs, so the change down is heard rising.
`clutch_test` "A change down is heard" checks Scout, Wayfarer and Drover, foot off and on. The player's own clutch
(button or pedal) is untouched: their blip is their own foot.

### Changing up on a hill (the person, 15 Dec 2026)

"When you are accelerating up a hill and the revs are rising quickly that gives you confidence to go up a gear. The
next gear catches and can either fade away, or it stabilises, or it rises (much slower than before)." Before this fix
every truck had a gear that ran fast to the governor and then faded in the next one. Three causes, all fixed:

1. The turbo trap (Carrier, Drover, Wayfarer). The turbo runs down while the foot is off in a change. Its spool-up
   was driven by the fuel actually burnt, and the smoke limit (`AirLimit`) holds that to about 65% with no boost, so
   below about 1,300 rpm the turbo ran down further at full throttle and never came back: 5th faded from 1,250 rpm.
   `StepTurbo` now spools by the fuel burnt as a share of what the cylinders can burn unboosted. Turbo lag is kept
   (the `rise` time). The Dead Iron trace tests set `engine.turbo.DeadIronSpool` to keep the original's maths.
2. The change was slow: a full `shiftTime` (1.5 to 2.0 s on the heavies) plus the no-synchro wait.
3. The clutch came back up over the 0.8 s pull-away take-up after every change.

`clutch_test` "Pulling hard up a hill to the governor" climbs a 10% hill in every truck: wherever a gear went from 70%
to 95% of its governed revs in under 5 s, the next gear up must hold its speed or climb. Where the revs crept up, a
fade is allowed (a driver would not have chanced it).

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

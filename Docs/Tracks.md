# Tracks (no tracked kind in the game)

**Taken out of the game (14 Dec 2026):** the person asked for the Thane to go: its model, manual, parts, upgrades, jobs, sounds and tests were removed. The tracked model below stays in the sim, unused, with its track faults; its tests and traces went with her (`tracks_test`, `wide_tracks_test`, the `thane_*` traces).

The Torridon Thane is Dead Iron's tracked vehicle (run 4, H1 and H2; `CONFIG.truck.track` in Dead Iron's
`src/config.ts`, `stepTruck` and `stepTracks` in `src/sim/vehicle.ts`). Dead Iron UE ports her into the
one vehicle model (Docs/VehicleSim.md), as Dead Iron does.

## The model (`Source/DeadIron/Sim/Vehicle/Truck.cpp`)

- Her numbers: `VehicleSpec::Track` (`Data/Sim/Vehicles/thane.json`, key `track`): stations, half track,
  width, inertia, the steering (`steerRatio`, `leverCurve`, `steerTorque`), the gear train's drag, a
  thrown track's numbers, spread, side grip, scrub and tear, brakes, and how many places across the track
  press the ground (`press`).
- Her road wheels are the sim's wheels (twelve: left then right at each station, front first), each a ray
  and spring (`trackMounts`). `WheelSlot` is empty for a tracked kind: no wheel places, no jack.
- The driveline has five spinning things: the engine, each track, and each side's bare road wheels while
  that track is off. The gearbox drives both sprockets (half each); the two levers couple them:
  in gear a lever slows its own track to (1 - pull^leverCurve) of the other's, in neutral the engine's
  speed turns them opposite ways (a pivot). Both levers back brake. Seized road wheels and the gear
  train's drag are couplings too.
- On the ground: her weight spread along the track (sinking, drag and digging by `spread`), side grip by
  `sideMu`, scrub tearing turf when she slews, marks pressed at `press` places across the track. Her
  faces and axle ends never touch.
- `StepTracks`: a slack track (`TruckState::Slack`) scrubbed hard enough is thrown (a clunk), and driven
  slowly forward the sprocket walks it back on.
- Her steering: `TruckState::Levers` [left, right] 0..1. `SteerTracked` moves them from a wheel's steer
  (Dead Iron's `steer` intent), `PullLever` works one by hand, `SteerFromControls` takes both (a lever
  held by hand wins).

Checks: SimTest/Vehicle replays ten traces recorded from Dead Iron's own sim
(`Tools/vehicle_sim/record_tracks.rec.ts`: settle, straight, pivot, levers by hand, reverse, soft ground
with the dig map, a grass pivot, a thrown track walked on, a slack track thrown, a seized road wheel);
`tracks_test` checks the lever rules and the drawn track.

## Drawn (`Source/DeadIron/Vehicle/DITruck.cpp`, `Sim/Vehicle/TrackRun.h`)

Her model (`Data/Vehicles/thane/vehicle.json`) has two parts drawn many times: `roadWheel` (12 copies)
and `trackPlate` (188, in order round each track). Each is one instanced mesh (`BuildTrackGear`). A road
wheel copy rides its sim wheel's spring and turns at its spin. Each track's loop is laid from its plates
at rest (`TrackRun`); every frame the plates go round it at the track's speed (its road wheels' mean
surface speed) and the lower run rides the road wheels up and down (`DrawTrackGear`).

## In the cab

Two steering levers (`levers` in vehicle.json, `leverL` / `leverR` in `Data/Vehicles/cabs.json`, marked
`byFeel`: her driver's eye is out of the hatch and the hull hides them, so the cab check lets them be
unseen). Held with the mouse they are notch levers of ten steps, sprung forward when let go
(`NotchOf`, `SetNotch`); the keys and the pad steer her through them (`FDITruckControls::LeverL/R`,
`BeginSimTick`).

## Wide tracks

The V5 upgrade `wideTracks` widens both tracks (Docs/VehicleUpgrades.md "Wide tracks (V5)"): its extensions are
drawn on every plate, going round with them.

## Not yet

Her tensioners from the cab; drawing a thrown track off her wheels. (Mending her tracks by hand, her
tensioners at her, worn sprockets and seized road wheels came with the fault-finding board's special
machines stage: Docs/Diagnosis.md "Special machines (D5)".)

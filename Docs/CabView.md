# The cab view and the cab's controls

In a truck's seat you see from her driver's eye, as in Dead Iron, and work her switches and levers by
looking at them and clicking. F1 help: `Data/Help/Topics/driving.md` ("In the cab").

## Where it comes from

Dead Iron at 64766a9 (`reference/dead-iron-64766a9`): each kind's `driverEye` in `src/config.ts` (her
design frame: metres, x right, y up from the ground, -z forward, origin midway between her axles), and
her cab's controls as `src/view/truckView.ts` places them from `src/view/truck/works.ts` (the dash's
switches on the dash's face, the floor and dash levers from their pivots). `Tools/fix/dump_works.ts`
dumps both to `Data/Vehicles/cabs.json` (how to run it is at its top); `Data/Fix/works.json` comes from
the same script.

The one change of the port's own: the Thane's eye is lifted 40 cm (`EYE_LIFT` in the script). Dead
Iron has her driver's head out of a hatch, but her exported hull has no hatch cut in it, so his eye
sat 8 cm under the hull's top plate.

## In the game

- `Sim/Vehicle/Cab.h` reads the file (`ReadCabs`) and picks the control looked at (`PickCabControl`:
  the one the look passes nearest, as a share of its reach, within 1.6 m). A floor lever or gear stick
  is taken where it stands now, not where it stood upright: `ADITruck` turns each lever's knob with its
  pose (`LiveLever` in `Sim/Dash/Levers.h`) and the look is measured to the nearest point of its shaft,
  pivot to knob, within 5 cm (`KnobReach`). Before, a lever was a 17 cm ball round its upright knob, and
  the Ranger's levers stand 11 cm apart, so looking at the blue diff lock often took the red front-axle
  lever. `SimTest/Dash/dash_test.cpp` section 9 looks at every lever's knob, the middle and most of its
  shaft in every notch of every kind and checks that lever is taken.
- `ADITruck::ApplyView` puts the camera on her spring arm at the eye (less her centre of mass, which is
  her root), with no arm length, lag or collision, and turns it with her: in the cab the controller's
  rotation is the head's turn relative to her nose (yaw within 160 degrees, pitch -75 to 70), so she
  pitches and rolls round you. From behind, the arm is the chase camera as before.
- `ADITruck::CabFrame`, each frame on the driver's machine: the head's turn, the control under the dot
  (its name at the top of the screen), and the clicks: `EDIKey::SeatWork` (left mouse, the pad's A,
  Dead Iron's "A on a switch you look at") and `SeatWorkBack` (right mouse: a lever the other way).
  `PressCabControl` does what the control's key does (the master switch, stop knob, starter held,
  gears, range, four-wheel drive, diff lock, handbrake, hand throttle, AIR lever, the headlamps' LAMPS switch: `OnLights`). The work
  lights are listed but not in the port yet. Since 30 Nov 2026 the mouse takes a lever or the steering wheel
  and drags it, and the winch lever works her winch (Docs/Dash.md, "The mouse in the cab"); the pad's A
  still presses through `PressCabControl`.
- Which view: `FDISettings::DrivingView` (Settings > Controller > Driving view), 0 the cab (the
  default, as Dead Iron starts you), 1 from behind. `V` (the pad's View, `EDIKey::View`) switches it
  and saves it, as Dead Iron keeps `deadiron.view`.

The controls are part of each kind's `fixtures` mesh, so they don't move when worked yet; the
switches' state shows on the readout and the gauges.

## Checks

- `SimTest/Cab` (`cab_test`, on every pull request), on every kind's real part models placed as the
  truck places them: every kind with an engine has a seat; the eye is more than 11 cm (Unreal's 10 cm
  near plane, `Config/DefaultEngine.ini`) from every surface; looking down, forward, left (at the belt
  line: the driver's window is open), right, back and up from it meets her cab (a head out of a hatch
  only needs the floor under it); every control is seen from the eye, a look at it picks it and not a
  neighbour, and it is within a seated arm's reach. The eye 0.2.0 had (a guess from her axles) was
  5 cm from her steering wheel and 26 cm behind the dash's face, and fails it.
- The fix check (`-DIFixTest`, `Tools/fix_test.ps1`, on the PC in the stage-end run): once in her seat,
  the camera is at her seat's eye (`ADITruck::CheckCabView`), and a click on the master switch (through
  `PressCabControl`, as the mouse does) turns it on.

The driver's eye in the game is `cabs.json`'s raised by `Data/Avatar/seats.json` `eyeUp` and moved by its `eyeForward` (Docs/Avatar.md): the player's body sits on her seat behind it.

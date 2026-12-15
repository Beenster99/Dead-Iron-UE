# The cab's dials and the driving panel

The person (30 Nov 2026): "There are no working dials in the cabin of the truck", "All vehicles should have
working dials in the cabin (not in the HUD only) - properly aligned to the areas in the cabin (like Dead Iron
original)", "The HUD in 1st person and third person should be in the centre", and it should show "what gear I
am in, if the handbrake is on or off, if I am in high or low ratio, if the diff lock is on or off and if I am in
2WD, 4WD or 6WD". F1 help: `Data/Help/Topics/dials.md`.

## Where it comes from

Dead Iron at 64766a9: the faces (`src/view/truck/dials.ts`: black faces, cream figures and marks, the name in
gold, green / amber / red / blue bands), the needles (`src/view/truckView.ts`: 4.5 mm wide, 0.86 of the radius
long, swinging 120 degrees either side of the top, eased at `dt * 5`), the scales (`CONFIG.truck.dash`, a
kind's own `dash` for the Scout, Wayfarer and Thane) and where each kind's dials are (`src/view/truck/works.ts`
`gauges`, dumped to `Data/Fix/works.json` "dash" by `Tools/fix/dump_works.ts`). The warning lamps' lift above
their dials and their size are in `Data/Dash/dash.json` (works.ts `gauges.lampU - gauges.u`, `lampRadius`).

The trucks' exported models have the dials' bezels and the needles standing still, straight up (they are in
the "fixtures" mesh); the faces were a canvas picture and weren't exported. So the port puts the faces 13 mm
out of the dash (in front of the bezels' fronts at 8 mm and the still needles at 9.5 to 11.5 mm, hiding them)
and its own needles 1.5 mm in front of the faces.

## The code

- `Source/DeadIron/Sim/Dash/Dash.h` (plain C++): the scales (`Scales`), a reading as a share of its scale
  (`Share`), the needle's angle (`NeedleAngle`) and swing (`Ease`), the faces painted into one picture
  (`Paint`, with a 5 x 7 letter face of its own; `HalfSize` for its mips), each kind's layout on her dash
  (`LayoutFrom`, `Quads`, `NeedleTip`), and the panel's cells (`Cells`, `DriveName`: the rear wheels always,
  her front pair with the front axle in, as `Sim/Vehicle/Truck.cpp` drives them).
- `Source/DeadIron/Dash/DIDashSubsystem`: on every machine, each truck with a dash gets a procedural mesh of
  the five faces and three lamps (two sections, material `/Game/Dash/M_DIDialFace` from
  `Tools/dash/ue_build_dash.py`, the picture as its "Face" texture) and five needles (engine cubes on pivots
  turned in the dash's plane). They read `Fix/DIFixComponent`'s view (oil, water, volts, fuel, lamps) and her
  revs; needles further than 40 m from the camera aren't turned. The faces glow (`Glow`) with the master on.
- The driving panel: `DrawPanel` on `AHUD::OnHUDPostRender` for the player driving, centred at the bottom in
  both views: the cells, the five dials over them, and the water line (was `ADITruck::ShowReadout`'s debug line).
  The prompts' band is kept above it (`FDIPrompts::ReserveBottom`). The old bottom-left HUD dials
  (`UDIFixComponent::DrawDials`) are gone; its start hint stays.

## The speedometer

The person (15 Dec 2026): "Can we please add a speedometer to all vehicles (inside the cab and on the HUD too)".
Dead Iron had none, so the port places it.

- `Sim/Dash/Dash.h`: `EDial::Speed` (the sixth main dial, `DialCount` 6; works.json's five are `WorksDials`),
  painted in tile 10 (`SpeedTile`, `TileOf`): SPEED / MPH, a figure every 10 mph, a mark every 5, no bands.
  Its top is `speedMax` in `Data/Dash/dash.json` (60 for the lorries, 80 for the Scout, Wayfarer and Gunner).
- Where: the rev counter's size, on the same face of the dash, at `speedo.x` (her design x) and `speedo.up` (up
  the dash's face from the rev counter's middle), per kind in dash.json. Straight in front of the driver, read
  through the top of the wheel; the Wayfarer's rev counter already sits there, so its speedometer is just outboard
  of it. The places were found by casting from the driver's eye (cabs.json) at nine points round each candidate
  face against her real model (fixtures, wheel, levers) and keeping ones all nine see clearly, with the dash
  close behind (the Colossus' recessed dash, like its other dials, sees seven of nine).
- The trucks' models have bezels for the other five dials, not for this one, so `Quads` adds its own: a
  satin black lip 2 mm proud of the face lapping its black rim and a drum back 6 mm past the dash's face
  (`bBezel` quads, the solid `BezelTile` 11). `DIDashSubsystem::Fit` gives each its own normal.
- What it reads: `SpeedoMph`, as a real speedometer off its cable from the transfer box: the back axle's
  turning (the mean of the back wheels' spin, `FDITruckSnap::Spin`, times the tyre's radius; the front axle is
  left out). Wheels spinning in mud read high, locked wheels sliding read nothing, backwards reads the same,
  and it needs no electrics (it reads with the master off; the panel lamps light it like the others).
- The HUD: the speedometer after the rev counter over the cells, and a `SPEED  23 MPH` cell first.
  `-DIDashTest`'s `dash:panel` step wants `SPEED 0 MPH` on a standing Ranger.

## The mouse in the cab, and the view from behind

The person (30 Nov 2026): "Lclick for start, ignition, off, lights and hold for all knobs, gear knob, high
ration, 4WD, Diff, winch controls. Holding on to the steering wheel is the same - hold LClick and drag mouse",
and from behind her "a zoom in and zoom out on this view (up and down on the Dpad)... it should return to
centre gently after a few seconds (unless the view is held by the user)".

- `Sim/Dash/CabGrip` (plain C++): `GripOf` (a switch is clicked, the starter held, a lever or the wheel taken
  and dragged), a lever's notches from forward (0) to back as Dead Iron's `NotchLever`s are laid
  (`TakeLever`, `DragLever`: a notch per `GripTuning::Notch` of drag; `LetGoLever`: a click without a drag
  moves it a notch, a sprung lever goes home), `SteerDrag`, `PickWheel` (a look at the rim or spokes);
  and the view from behind: `ChaseZoom`, `ChaseZoomHeld`, `TurnWith` (the look keeps its angle round her as she
  turns; since 15 Dec 2026 it no longer eases back behind her: the person, "it should stay in the place where
  it is left and not return to centre").
- `ADITruck::CabFrame`: the keyboard's `SeatWork` (left mouse) or `SeatWorkBack` (right) takes what the dot
  is on (`TakeGrip`); while held, `OnLook` hands the mouse's movement to it (`GripDrag`) instead of the head,
  and `GripFrame` moves the lever (`NotchOf` / `SetNotch` map each lever to her controls) or the wheel
  (`SteerIn`, left where it is let go). The pad's A still presses (`PressCabControl`). The winch lever is
  read by `UDIRecoveryHands::Seat` through `CabWinchLever`.
- `ADITruck::ChaseFrame`: `EDIKey::CamCloser` / `CamFurther` (mouse wheel; the pad's D-pad up / down in the
  seat, which outside take the place of the range and the unported winch out) zoom the arm
  (`ChaseLength * ChaseZoom`); the control rotation is turned by her own change of yaw each frame
  (`TurnWith`, `ChaseYawWas`), so a look left at her side stays at her side, and nothing brings it back
  behind her. Getting in and switching to the view from behind still start it behind her. `LookIdle()` and
  the mouse/pad look counts remain for other uses.

Build 9's cab faces were the engine's grey checker: `ue_build_dash.py` masked the alpha out of the vertex
colour's first output, which is its RGB only, so `M_DIDialFace` didn't compile. It now takes the vertex
colour's own `A` output, and the script fails (`dash assets FAILED`) when the material has an input unwired or
no pixel shader.

The needles are drawn by the game (a box each, `DashNeedle0-4`, in `M_DIDialFace` with a solid cream picture,
lit with the faces): 0.5.1's placeholder check counted the engine's cube they were before as grey-box.

## The levers move

The person (30 Nov 2026, after 0.5.0): "the levers that I click on should move". Dead Iron draws each cab lever
as an arm turned about its pivot (`controls/NotchLever.ts`, `GearStick.ts`, `CarHandbrake.ts`, `SteerLever.ts`);
the first export baked them, upright or wherever they stood, into her one `fixtures` mesh, so nothing moved.

- `Tools/vehicles/exporter/export.test.ts` now writes each lever on its own, upright (Dead Iron's angle 0)
  about its pivot: `parts/lever_<id>.glb`, listed in `vehicle.json`'s `levers` (not `parts`: they never come
  off) with its pivot, its axes, and how it turns: a notched lever's `notches` (angle and value, forward to
  back), the gear stick's `planeAngle`, `depthAngle` and `forward` gears, the Scout's car handbrake's `rest`
  and `top`, a tank's steering levers' `rest` and `back`. They are left out of `fixtures`.
  `Tools/vehicles/ue_import_vehicles.py` imports them as `SM_<Kind>_lever_<id>`.
- `Sim/Dash/Levers` (plain C++): `ReadLevers`, `PoseFor` (a value to its angle, between notches for the hand
  throttle; a gear to its slot, Dead Iron's `gearSlots`), `StepPose` (eased: `LeverTuning::Turn` rad/s, the
  stick `Gate` slots a second and through the gate: out to the crossway, across, then in) and `LeverTurn`
  (the turn about its pivot: about its X axis, or the stick's ball joint, Dead Iron's `GearStick.dir`).
- `ADITruck::BuildLevers` hangs each lever's mesh at its pivot; `DrawLevers` (every frame, from `Draw`) turns
  it to how she is set: her own controls on the driver's machine (no wait for the host), the host's for
  everyone else, the winch lever as the mouse holds it. `LeverIds` / `LeverTurnNow` read the meshes back.
- `Data/Vehicles/cabs.json`: the Scout's handbrake is clicked at its grip in the middle of its lift (it lies
  along the tunnel; `Tools/fix/dump_works.ts` had it as an upright lever, 28 cm above it).

## Checks

- `SimTest/Dash` (`dash_test`, every pull request): the readings and needles (the speedometer's off the back axle), the painted faces (round,
  banded, marked, named), every kind's faces out of her dash and clear of the still needles, facing her
  driver, not over each other, and seen from the seat with nothing of her real model between (the Thane's
  from Dead Iron's eye, under her hatch), the panel's words, the mouse's levers and wheel, her eye behind her wheel on every kind, the view
  from behind's zoom and easing back, and her levers: every lever her cab offers the mouse is a mesh of its
  own, on the place it is clicked, gone from `fixtures`, its knob moving across its places, and the stick
  going across only in the gate's crossway.
- `-DIDashTest` (`Tools/dash/dash_test.ps1`, on the PC; run `Tools/dash/ue_build_dash.py` first): a healthy
  Ranger: her dials fitted, the panel centred and right through the switches, her range lever and wheel worked
  by the mouse (held and dragged; the range lever's mesh must swing into LOW, `dash:lever-moves`), every
  lever's mesh turned as she is set and the winch lever's as the mouse holds it back (`dash:levers`), the master on (faces lit, volts
  up), started (revs and oil up), from behind her, and the camera turned round her coming back. Pictures in `Saved/DashTest`.

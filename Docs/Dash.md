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

## The mouse in the cab, and the view from behind

The person (30 Nov 2026): "Lclick for start, ignition, off, lights and hold for all knobs, gear knob, high
ration, 4WD, Diff, winch controls. Holding on to the steering wheel is the same - hold LClick and drag mouse",
and from behind her "a zoom in and zoom out on this view (up and down on the Dpad)... it should return to
centre gently after a few seconds (unless the view is held by the user)".

- `Sim/Dash/CabGrip` (plain C++): `GripOf` (a switch is clicked, the starter held, a lever or the wheel taken
  and dragged), a lever's notches from forward (0) to back as Dead Iron's `NotchLever`s are laid
  (`TakeLever`, `DragLever`: a notch per `GripTuning::Notch` of drag; `LetGoLever`: a click without a drag
  moves it a notch, a sprung lever goes home), `SteerDrag`, `PickWheel` (a look at the rim or spokes);
  and the view from behind: `ChaseZoom`, `ChaseZoomHeld`, `SettleAngle` (`ChaseTuning`: 3 s still, then eased
  back behind her).
- `ADITruck::CabFrame`: the keyboard's `SeatWork` (left mouse) or `SeatWorkBack` (right) takes what the dot
  is on (`TakeGrip`); while held, `OnLook` hands the mouse's movement to it (`GripDrag`) instead of the head,
  and `GripFrame` moves the lever (`NotchOf` / `SetNotch` map each lever to her controls) or the wheel
  (`SteerIn`, left where it is let go). The pad's A still presses (`PressCabControl`). The winch lever is
  read by `UDIRecoveryHands::Seat` through `CabWinchLever`.
- `ADITruck::ChaseFrame`: `EDIKey::CamCloser` / `CamFurther` (mouse wheel; the pad's D-pad up / down in the
  seat, which outside take the place of the range and the unported winch out) zoom the arm
  (`ChaseLength * ChaseZoom`); the control rotation eases back behind her once `LookIdle()` passes the wait
  (`OnLook` and `OnPadLook` stamp `LastLookAt`).

## Checks

- `SimTest/Dash` (`dash_test`, every pull request): the readings and needles, the painted faces (round,
  banded, marked, named), every kind's faces out of her dash and clear of the still needles, facing her
  driver, not over each other, and seen from the seat with nothing of her real model between (the Thane's
  from Dead Iron's eye, under her hatch), the panel's words, the mouse's levers and wheel, her eye behind her wheel on every kind, and the view
  from behind's zoom and easing back.
- `-DIDashTest` (`Tools/dash/dash_test.ps1`, on the PC; run `Tools/dash/ue_build_dash.py` first): a healthy
  Ranger: her dials fitted, the panel centred and right through the switches, her range lever and wheel worked
  by the mouse (held and dragged), the master on (faces lit, volts
  up), started (revs and oil up), from behind her, and the camera turned round her coming back. Pictures in `Saved/DashTest`.

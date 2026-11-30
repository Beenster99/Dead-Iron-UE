# The controller

Owner: the controller thread ("Port Dead Iron controller support"). Folders: `Source/DeadIron/Sim/Pad/`
(plain C++: the shaping and Dead Iron's layout as a table), `Source/DeadIron/Pad/` (Unreal: the sticks and
triggers in play), `SimTest/Pad/`. The buttons' bindings themselves live with the rest in `Game/DIKeys`
(the front end's), in the controller column of Settings > Controller > Key bindings. The player's side
is the F1 topic `Data/Help/Topics/controller.md`.

## Where it comes from

Dead Iron at 64766a9 (`reference/dead-iron-64766a9`): `src/player/gamepad.ts` (the pad and its LB
modifier), `src/app/App.ts` (`PAD_SEAT`, `driveFromSeat`'s combos, on foot's buttons),
`src/app/promptBar.ts` (`PAD_FOOT`, `PAD_SEAT`: the whole layout as the prompts show it) and
`src/config.ts` (`CONFIG.gamepad`). The layout is copied exactly; `DeadIronPad::Layout()` holds it, one
row per action and place, and marks the rows whose feature the port doesn't have yet (`bPorted`), so
their buttons are kept free.

## The rules

- **LB is a modifier** (gamepad.ts): held, the other buttons are a second set (`LB + A` the starter...).
  A button pressed with LB held does only its combo, never its own job too. LB let go within 0.35 s with
  nothing pressed meanwhile is its own press (gear down in the seat, the last tool on foot). The
  triggers and sticks are never changed by it. Read through `FDIKeys`' pad queries.
- **Sticks** (`FTuning`): a 0.15 dead zone on each axis, remapped so just past it is just above nothing.
  The right stick is a rate: 2.2 rad/s (126 degrees a second) at full push, times Settings' stick look
  speed, frame-rate independent (`FDIPad::Look` adds to the control rotation's input directly, so the
  engine's legacy mouse scales don't touch it). Up looks up everywhere: on foot, in the cab and round a
  truck from outside (the owner, 0.4.0; 0.3.1's chase-camera flip is gone). The stick's +Y goes onto the
  rotation input negated, measured by 0.4.0's pad check. The in-game check tests both (`pad:look-up`, `pad:chase-look`). The left stick walks; pushed right over (0.9 past the
  dead zone) it runs, because its click is the tag.
- **Steering**: the left stick's x through Settings' dead zone, then raised to Dead Iron's 1.7 (Enhanced
  Input's exponential response curve), then Settings' response.
- **Triggers** are the pedals themselves (no foot's pace, unlike the keys), with a 0.06 slack, read with
  `FDIKeys::PadValue` so they can be rebound like the buttons.
- **Buttons** are read each frame with `FDIKeys::PadJust` / `PadDown` (not as Enhanced Input mappings), so
  the LB rules hold: `ADICharacter::PadButtons` (jump, crouch, get in), `ADITruck::PadControls` (pedals,
  every cab button, the starter held), the hands' `DI_PRESSED` / `DI_DOWN` (work, interact, put back),
  the kit's hot bar (RB / LB tap), and `ADIPlayerController` (Help and Menu, each place's own).
- Two rows clash when they share a place, a button and LB's state. Dead Iron means two: on foot **A** is
  both work and interact (E and the left click were one "use" there), and **View + Menu** (stuck) shares
  View with the cameras.

## Beyond Dead Iron's layout

Dead Iron had no second work button, hook key, winch on foot or backpack. The owner wants everything
reachable with a controller (30 Nov 2026), so these take buttons its layout left free, never one kept for
a feature still to come: **LB + Y** AltWork (held), **LB + RB** Hook, **RT** / **LT** WinchIn / WinchOut
at the winch's control box (shared with the hoist remote in hand, an allowed pair in `Clashes` and
`FDIKeys::Clash`: one is held, the other stood at), **LB + D-pad up** Backpack. In the backpack with a
pad, D-pad left / right (AdjustDown / AdjustUp) step through the tiles, A takes one, B shuts it. Still
without one: the spray gun's colour, finish and coat (Z, X, B, N) and the cab lever back (SeatWorkBack).

## PlayStation pads

Unreal on Windows reads only XInput (Xbox) pads, so a DualSense or DualShock 4 did nothing (owner, 28 Nov
2026; their pad is a DualSense on USB, 054C:0CE6). `Pad/DIPlayStationPad` reads the first Sony pad it
finds through Windows' HID API (shared, so Steam can have it open too), on USB or Bluetooth, and sends it
on through the platform's message handler as an Xbox pad's sticks, triggers and buttons, the same calls
XInput makes, so the bindings, the menus and the help need nothing of their own. Cross is A, Circle B,
Square X, Triangle Y, L1 / R1 LB / RB, L2 / R2 the triggers, Create View, Options Menu. It looks again
every two seconds while none is open. The report layouts are plain C++ in `Sim/Pad/PlayStationPad`
(`sony_pad_test`). The player controller registers it at BeginPlay; the log says
`pad: DualSense on USB (054C:0CE6), read as an Xbox pad` when it opens one.

Not done: the DualSense's rumble, lights and adaptive triggers (they need output reports).

## Checks

`SimTest/Pad` (`pad_test`, on every pull request): the shaping numbers against Dead Iron's, the layout
has no clashes, spot checks of the layout against App.ts, and every ported row appears word for word as
a table row in `controller.md` (so the F1 page can't drift from the layout), and the game's default pad
bindings in `Game/DIKeys.cpp` match the layout (read from the source). `sony_pad_test`: a DualSense's and a
DualShock 4's reports over USB and Bluetooth read as the right Xbox controls.

**In the game** (`Tools/pad_test.ps1 -Game <exe>` or `-Editor <UnrealEditor.exe>`, `-DIPadTest`,
`Pad/DIPadTest`): starts at the title and plays with a pad hands off, sending a pad's sticks and buttons
through the platform's message handler as a real one's come in: A and B on the title, walk, run, look,
jump, crouch, the Esc menu and the help, Y into the nearest truck, RT, B, LB tapped and RB, LB + A held,
Y out, and a plugged-in Sony pad's reports being read. Ends `PAD TEST: PASS` or `FAILED`. It runs with the
packaging (the stage-end run) on the PC.

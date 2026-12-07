# The shed's roller doors

The **Fourth wall and doors** upgrade (Docs/Upgrades.md) closes the barn's open front. The person
(2026-12-01): "when I upgraded the shed with a fourth wall it put two very large roller doors in, are
they usable? Can I close them?", and "make sure the two doors line up with the existing post (not the
new centre line one you created for the doors)".

## Where they hang

The fourth wall (`Tools/upgrades/make_upgrade_models.py` `fourth_wall`, in the yard barn's own frame:
metres, x along the front, y up, z into the barn, the front at z -6.0) is a clad pier at each end (out to
x ±10.56), a clad header, and for each door its steel channels, a hood under the header that the curtain
rolls into, and its switch boxes. There is **no pier between the doors**: they meet on the barn's own
front column at x -3.0 (`Tools/shed/make_shed_models.py` `shed_frame_yard`'s `front_cols`), a channel
on each of its flanges. The west door is 7.4 m wide, the east one 13.4 m; the truck bay's way out
(Unreal x 0 to 1050) is all in the east doorway. The doorway is 4.2 m high.

The numbers are `Source/DeadIron/Sim/Upgrades/RollerDoor.h`. The model script reads them from there, and
its `--check` fails if the barn's column isn't at `PostX`.

## How they work

- **Rules** (plain C++, `Sim/Upgrades/RollerDoor`, tested by `SimTest/Upgrades/roller_door_test`): a press
  brings an open door down, puts a shut (or part-way) one up, and turns a moving one round. A run takes
  9 s. Coming down, anything in the doorway under it sends it straight back up; a press with something in
  the doorway doesn't start it down. A truck passes under it only while its bottom is over 3.2 m.
- **In the level** (`Upgrades/DIRollerDoor`): the host stands two doors at each marker tagged
  `DIRollerDoors` (`Data/Upgrades/layout_upgrades.json`, at the fourth wall's origin). They adopt
  themselves into the `fourth_wall` upgrade's props, so they are hidden, inert and up until it's bought.
  The host runs them and replicates where each is and which way it's going; every machine draws the
  curtain as slats of `roller_slat` (one model, scaled along to the door's width, from the bottom rail up
  to the hood) and plays its motor (the hoist's winch voice) and its clunks.
- **Solid**: a box from the bottom rail to the hood blocks players (`BlockAllDynamic`); the trucks' sim,
  which meets only circles, gets a row of 0.35 m circles along a door that's too low to drive under (an
  obstacle source on the estate's ground).
- **Safety**: the host checks the doorway under the curtain (40 cm either side of it, the door's width
  less 4 cm at each end) for pawns, trucks, physics bodies and dynamic things every step while a door
  comes down.
- **Working it**: `UDIUpgradeHands` looks for a door's switch boxes (on each pier's back and front face,
  1.35 m up) and, while a door hangs low enough to reach, its curtain. Each box has a green UP button over
  a red DOWN one, 7.5 cm either side of its middle (`ButtonDY`; the person, 2026-12-03: "add clickspots for
  up and down"): looking within 5 cm of one, the Work key (left mouse) or Interact sends it that way
  (`PressUp`, `PressDown`; DOWN still refuses with something in the doorway); the rest of the box or the
  curtain turns it round as before (`Press`). The host is asked through `ServerDoor(Door, Button)`,
  checked for reach.
- **The roller**: the curtain winds on a round barrel under the header (`roller_drum`, a component of the
  door), at `RollY`/`RollZ` in the wall's frame. Its radius grows with what has wound on (`RollRadius`:
  the core's area plus the curtain's length times its thickness, kept under the header) and it turns by the
  length wound over its radius (`RollAngle`), so it rolls as the door runs.
- **Not saved**: the doors start up on every load.

## Tests

- `SimTest/Upgrades/roller_door_test`: where they hang, the run times, never closing on anything, the
  slats drawn, the trucks' circles.
- `-DIUpgradeTest` (`Upgrades/DIUpgradeTest`): with everything bought, a door comes down shut and solid
  with trucks' circles, goes back up, won't start down on a player in the doorway, and goes back up when
  a player steps under it on its way down. A guest sees both doors.

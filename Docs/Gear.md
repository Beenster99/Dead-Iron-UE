# Picking up, carrying, pushing and putting down

Owner: the "Fix moving shed equipment" thread. Folders: `Source/DeadIron/Gear/`, `Source/DeadIron/Sim/Gear/`,
`Data/Gear/`, `SimTest/Gear/`, `Tools/gear/`. Player side: help topic `carrying`.

The person, playing 0.3.0 (2026-11-29): "when I press E on these items they rotate but do not move with
me. This should be hold left mouse", and then: "if I want to put something down it should be left click,
with the wheel mouse for move away and towards and the highlight box for where it will be. This should be
the same for all held objects." And of the hoist's remote: "I should be able to put it back in its housing
with a left click too." Then, 2026-11-30 (0.5.0): "One click should put it in hand. The second LM Click
should drop it where I want", and "All objects in hand and moved should follow the same rule for
interaction": so pushing is click to take, click to let go, as carrying; nothing is held on the button.

## The one rule

| Key (pad) | What |
|---|---|
| Left mouse (A), empty hands | Pick up what you look at |
| Left mouse (A), at something on wheels | Take hold and push it in front of you (the button need not stay down) |
| Left mouse or G (A, LB + A), pushing | Let go of it: it stays where it is |
| Left mouse or G (A, LB + A), carrying | Put it down where the orange square shows |
| Mouse wheel (D-pad right / left) | Carrying: the square further / nearer. Pushing: it further / nearer |
| 1 | Let go of it |

Left mouse first does what the held thing is for where you look: a part goes on at its place on a truck
(Workshop), on a free room hook (Rooms), the booster on her terminals (Fix), the hoist's remote back in its
cradle (Hoist). An area that uses the click calls `UDIKitComponent::TakeWorkPress`; what is left of the
click is a put-down. Areas whose look means the click is theirs (fix, repair, recovery claims) never lose
it to a put-down.

**The square** (`Gear/DICarryPlace`, `FDICarryPlace`, one for everything): the held thing's own footprint
as it will stand, arm's length plus a reach the wheel moves (`DeadIronGear::ReachStep` 25 cm a notch,
-15 to 300 cm), short of walls (traces low and at waist height), or where you look down at the floor near
you; onto whatever is under it, 2 mm proud of it (never in its plane). Orange where a box test there is
clear, red where it hits something (`ECC_PhysicsBody`); a notch on its far side. Drawn on the HUD canvas.
The workshop's loose parts, the kit's things (`Gear/DICarryHands`) and the equipment all use it. The host
checks a put-down is within the furthest the square reaches (`DeadIronGear::HostCanPutDown`).

On a shelf (the person, 2026-11-30: "Items should be placeable on these shelves"): when the look lands on
a shed prop tagged `DIShelf` (every steel rack: the delivery and supplies shelves and the Shelving
upgrade's, `"collide": "complex"` in `Data/Shed/layout.json` so each board is hit), the square goes on the
board looked at (`FDICarryPlace::bShelf`), or the board just behind a front edge or an upright, if it is
within `ShelfReach` (220 cm) across the floor and `ShelfTop` (200 cm) up (`Sim/Gear CanReachShelf`). The
same box test turns it red where the thing is too tall for the gap. The host's `HostCanPutDown` already
allows the height. Checked on the PC by `shop_test`'s `shelf-place` step.

## The shed's equipment

`Data/Gear/gear.json` names the shed props that move (by `prop`: the actor tag `Prop:<prop>` that
`Tools/shed/ue_shed.py` gives each one, or a level actor tagged `DIGearKind_<prop>`), what the prompt calls
each, and whether it is carried or pushed. Carried: axle stands, the bench press, the small and field generators,
the welder (so it rides a truck out to a job: Docs/Weld.md), gas bottle, tyres, wheel rim, bin, ladder. Pushed
(castors or wheels): tool chest, engine stand, trolley jack,
compressor, pressure washer, oil drums. A prop that is hidden (an upgrade or shop item the team doesn't own:
the Shed Shop's and Upgrades' `DIUpgrade_<id>`) can't be moved, and is let go of if it is hidden while held.

- `Gear/UDIGearSubsystem` (every machine): finds the pieces when the level starts and makes them movable
  (the shed builder places them static). The host keeps what has moved in `Gear/ADIGearState` (one per
  level, replicated, always relevant): per piece, by its actor's name (the same on every machine), who
  holds it, carried or pushed, where it lies, the push's reach and how it was turned to its holder. Every
  machine puts each piece where that says each frame: carried, low in front of its holder (bottom 20 cm
  over their feet), turned as it was to them, with no collision; pushed, where the host rolled it,
  ignoring people; lying, where it was put down, solid again.
- Pushing (host): the piece's middle follows `DeadIronGear::PushedAt` (arm's length plus half its depth
  plus the wheel's reach ahead) with `Follow`; its box is swept against walls, props and trucks lifted
  4 cm off the floor, then set on the floor traced under it. It is let go of if held back 1.6 m for a
  second, if its pusher gets in a truck or leaves.
- `Gear/UDICarryHands` (every character, added by the host): the look (a line from the eye, or the
  nearest middle within 18 degrees, 2.6 m), the prompt, the click, the wheel, the square, and the server
  calls the host checks (within 4.5 m to take hold; the square's reach to put down). It ticks last
  (`TG_PostUpdateWork`), after every other area's hands.
- The kit counts the hands busy (`gear`) while equipment is held; key 1 lets go.
- Saved with the game (section `gear`): each moved piece's actor name, place and yaw.

## Riding on a truck

Carried equipment put down with its square on a truck (the line down from its foot finds an `ADITruck`:
her bed, her deck) rides with her: its entry in `ADIGearState` keeps her (`On`) and its place in her own
frame (`OnLoc`, `OnRot`), and every machine sets it there each frame. While it rides it is only looked at
(its parts block the look's line and nothing else, their own collision put back when it comes off), as her
body is the physics. Picked up again, it comes off her. If she is gone, it lies where it was. Saved as
where it is. The work lights thread added it for taking the generator out to the field (Docs/Lights.md).

## Axle stands

The person, 2026-11-30: "I should be able to put the axle stands underneath a jacked up or hoisted vehicle
so that I can set it down on the axle stands" and "The axle stands should have adjustable heights".

- **Under her**: carrying a stand (`UDICarryHands::SnapStand`), the square goes under the truck's jacking
  point (`Sim/Vehicle/JackPlaces`, the jack's ten places) that you look at (within 15 degrees, 3 m), else the
  one nearest the square (90 cm). Its floor is traced under the point with her ignored, so the square isn't
  stopped at her side or put on her body. Red, with the reason in the prompt, where the jack is under that
  point, a stand is there already, or there isn't room under her for its lowest (it says how much higher to
  jack her). Put down there (`UDIGearSubsystem::HostPutDown`, `HostStandUnder`), it is wound up to the
  highest notch under the point (`DeadIronGear::StandRaiseUnder`: she comes down at most a notch onto it).
- **Its height**: the pin is wound up from the model's own height (its lowest) in 2.5 cm notches up to
  32.5 cm (`StandRaiseStep`, `StandRaiseMax`), kept in `FDIGearSpot::Raise` (replicated, saved as a sixth
  field of its line). Looking at a stand on the floor with empty hands, the mouse wheel (D-pad right / left)
  winds it (`ServerRaise`, `HostRaise`): never while she rests on it, never up into her. The pin and its
  saddle are drawn out of the stand's tube (`ShowPin`, every machine).
- **Holding her**: every machine's `UDITeardownComponent::FindStands` takes the stands on the floor
  (`UDIGearSubsystem::StandsDown`) within `StandHoldsCm` (20 cm) across the floor of one of her points and
  under it. The host puts each into the truck sim as a `FrameJack` with a fixed `Head` (her world height,
  m): a stiff prop that holds her when she comes down on it and never lifts her (`Sim/Vehicle/Truck.cpp`). The
  wheels it holds up count as jacked (`Rules.Jacked`), so they can come off. Let down on the jack or the
  hoist, she rests on it.
- **Checks**: SimTest `vehicle_test` ("An axle stand under her": a stand just under her doesn't lift her;
  jacked at her left sill, a stand under her front axle's left end, the jack let down and taken away: she
  rests on its head, still, her front left wheel clear) and `gear_test` (the notches). In the game,
  `Tools/stand_test.ps1` (`-DIStandTest`, Game/DIStartTest.h): from the title, her jacked at her left sill,
  a stand fetched, wound up and down with the wheel, picked up, set under her front axle's left end by the
  prompt and left mouse, and her let down onto it with the jack. It ends `STAND TEST: PASS`.

## The work lights

The work lights (Docs/Lights.md) are pushed the same way now: a click on the stand takes hold, the next lets
go; a click on the lamp head (or E) switches it (the person's pick, 2026-11-30);
the wheel pushes them further or nearer (every light's `slideMinCm`..`slideMaxCm`). Their push was swept
along the floor it started touching, so it never moved (the 0.3.0 report: they turned to face you but
didn't come with you); it is now swept with its box lifted off the floor, as the equipment's.

## Checks

- **SimTest** `gear_test`: `gear.json` reads (every kind named, carry or push), the square's reach and
  steps, the host's put-down limits, pushing and following.
- **In the game** (on the PC, part of the stage-end run): `Tools/gear/gear_test.ps1 -Game <exe>` (or
  `-Editor`) runs `-DIGearTest` (`Gear/DIGearTest.h`) on the estate: every upgrade granted so the
  equipment shows; an axle stand picked up with a simulated left click, the square shown and moved by the
  wheel, put down with left click where the square was (upright, on the floor); the tool chest taken by one
  click and pushed while walking with the button up, let go of by the next click; a jerry can put down with left click at its square;
  the save's text and loading it. It ends `GEAR TEST: PASS`. The hoist check (`hoist_test.ps1`) stows the
  remote with left click, the work light check switches the
  trolley with a click on its lamp head and takes and leaves it with clicks on its stand, and the part
  carry check (`part_carry_test.ps1`) picks a wing up with one click and puts it down with the next.

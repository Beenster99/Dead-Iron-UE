# Lying down and the creeper

Owner: the thread "Add creeper trolley and lying down". Folders: `Source/DeadIron/Sim/Lie/`,
`Source/DeadIron/Lie/`, `SimTest/Lie/`, `Tools/lie_test.ps1`. Player side: help topic `lying-down`.

The person (2026-11-30): "add a floor trolley for me to lay on and slide about" and "allow my avatar to
lie down on the floor".

## Lying on your back

Dead Iron's own lying down (its `App.ts`, `CONFIG.desktop.lie`, change set 238), ported:

| Key (rebindable) | Pad | What |
|---|---|---|
| **Z**, or **L** (`EDIKey::Lie`; Z the person's choice, 1 Dec 2026) | **LB + right stick click** (Dead Iron's) | Lie down on your back, on the creeper looked at or stood over if there is one; again to get up |
| Jump (**Space**) | **X** | Get up |
| Crouch (**Left Ctrl**, **C**) | **right stick click** | Get up to a crouch |

- His head stays where he stood (the capsule) and his body lies back along the floor behind him, face up.
  He looks up past his forehead at pitch 0, straight up at pitch 90.
- Lying is the character movement's own **crouch** with the crouched half height set to
  `DeadIronLie::CapsuleHalf` (34 cm: the standing radius, so a ball round his head and chest). So the
  movement's prediction and replication carry it in co-op like any crouch: the owner crouches at once,
  the host follows the owner's moves, and `bLying` (replicated) tells every machine the capsule's size
  (`ADICharacter::OnRep_IsCrouched` sets the crouched half height before the crouch is applied, whichever
  arrives first). Getting up waits for the host (it may find a truck over him).
- Trucks don't stop him lying down (`IgnoreActorWhenMoving` on every `ADITruck`, on the host and the
  owner): her body is above him, so he slides under her, as in Dead Iron. Getting up needs room for a
  standing capsule (`ADICharacter::RoomToStand`): under her the prompt says "no room" and he stays down.
- The eyes are down by the floor: `DeadIronLie::EyeHeight(bOnCreeper, Pitch)`, 22.5 cm looking straight
  up, 11 cm with his head tipped back looking along the floor (never under the camera's 10 cm near plane
  over the floor). It is the avatar's own lying pose's eye at every pitch (SimTest `lie_test` checks).
- Slow: `FloorPace` 70 cm/s (Dead Iron: 0.4 of its walk). No running, jumping, climbing, leaning or
  getting in a truck while lying. Equipment in your arms must be put down first; a tool in the hand stays
  (a torque wrench on a bolt above you).

The avatar (`Sim/Avatar` `FAvatarIn::bLying`, `LieBack`): posed as a standing man, then turned onto his
back (`FPoser::LieTurn`) and lifted until his back's and skull's joints are their thickness over what he
lies on. His heels on the floor push in turn as he moves; his arms lie by his sides unless a hand has a
target (the tool's grip). His bounds are grown while lying so his legs aren't culled.

## The creeper

A mechanic's creeper: a red vinyl pad over a plywood board, a head rest, a black tubular frame and six
swivel castors, 1.0 x 0.44 m, the pad 13.5 cm off the floor. Modelled by `creeper()` in
`Tools/upgrades/make_upgrade_models.py` (`Data/Upgrades/Models/creeper.glb`). Its origin is 5 cm behind
the middle of its length, so `FDICreeper::HeadDir` finds its head end from its bounds in any importer's
frame.

- **Bought**: the shed's "Creepers" upgrade (£60, `Data/Upgrades/upgrades.json`) stands two in the shed
  (`layout_upgrades.json`: west of the engine stand, `DIUpgrade_creeper`), hidden until it is owned, as the
  empty-shed rule wants.
- **Carried**: it is shed equipment (`Data/Gear/gear.json` kind `creeper`): one left click picks it up, the
  next puts it down at the orange square, as everything (Docs/Gear.md). That click is on its **frame**
  (ends, side tubes, castors). A left click on its **pad** (the look meets it within 3 cm of the pad's top
  or above: `DeadIronLie::ClickLiesOn`) lies you down on it instead, as a work light's head switches it and
  its stand takes it. The lie key lies you on it wherever you look at it.
- **Keys**: L on foot (L is also the headlamps, but only in the cab: the bindings' on-foot and driving
  places never clash, as W and E), the pad's LB + right stick click (Dead Iron's own kept-free "Lie").
- **Lain on**: `ADICharacter::ToggleLie` finds a free one looked at (2.6 m) or stood over (1.2 m from your
  feet: `FDICreeper::FindFor`). The host moves the player onto it (head at its head rest, facing as they
  faced) and makes it **ride** them: `UDIGearSubsystem::HostRide` sets its gear spot's `On` to the player,
  in their feet's frame (`FeetFrame`: the capsule's bottom, turned their way), so every machine draws it
  under them (only looked at, never bumped into) and no one can take it meanwhile. Getting up
  (`HostUnride`) leaves it where it is; the save keeps where it was. Rolling on it is `CreeperPace`,
  220 cm/s, and the eyes are the pad's height higher.
- **Axle stands from underneath**: lying (on a creeper or the floor) you can't pick anything up, and the
  look sees only axle stands (`UDICarryHands`): the mouse wheel winds the one you look at up or down, as
  standing (Docs/Gear.md). The creeper never uses the wheel itself, so it never takes it from a stand.

## Checks

- SimTest `lie_test` (`SimTest/Lie`): the keys' rules, the look, the avatar laid on the floor and on a
  creeper on the real skeleton (on his back, heels down, nothing through the floor, bones their length,
  his eye at the camera's height at every pitch, shuffling, a hand to a grip), the creeper's measured model
  against `Sim/Lie`, the upgrade, layout and gear entries, the key and the help topic.
- In the game: `-DILieTest` (`Lie/DILieTest`, `Tools/lie_test.ps1`, on the estate): lies down on the floor,
  shuffles, gets up; lies down under a truck's middle and finds no room to get up, slides out and gets up;
  buys the creepers, lies on one, rolls 2 m on it and finds it under him, gets up and finds it left there.
  Its line is in the stage-end run.

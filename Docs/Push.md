# Pushing a vehicle by hand

The person, 30 November 2026: "I should be able to push a vehicle (although this shouldn't really work in
the local area it can work in the garage) 1 person can push a small vehicle, 2 can push the big ones. It
needs a specific key and a lean animation for the avatar (only works with handbrake off)."

Then, 1 December 2026: "pushing vehicles should work on the flat area outside the shed and a little on
soft ground." So firm ground outside (the yard, hard standing, a track) now pushes as the shed's floor
does, and soft ground slowly.

Owner: thread "Let players push vehicles". F1 topic: `Data/Help/Topics/pushing.md`.

## Playing it

- Walk right up to a vehicle, facing her, hands empty. The prompt shows **P: push her** (a controller's
  **LB + Menu**, Settings > Key bindings > "Push").
- **P** leans you on her: your avatar leans in from the hips, one foot back, palms flat on her where your
  hands meet her. Walk into her (W, or the left stick) to push; you walk at a pushing pace (0.45 of a walk).
- **P** again lets go. So does walking away from her (out of touch 1.5 s and over 2.5 m off), getting in a
  truck, lying down, or taking something in hand.
- The prompt says how it goes: her handbrake is on (let it off in the cab), she is in gear (put her in
  neutral: in gear her stopped engine holds her, as a real one does), she wants two of you (and how many
  push now), or soft ground: heavy going.
- A trailer is walked by her drawbar instead (Docs/Trailer.md); nobody pushes the Thane.

## The rules (Source/DeadIron/Sim/Push, plain C++)

| | |
|---|---|
| Her weight | her kind's mass less her parts off (`MassOff`) plus her load (`Cargo`) |
| How many she wants | 1 up to 3000 kg (Scout 1600, Wayfarer 1950), 2 above (Ranger 7000 ... Colossus 20000), never over 25000 kg (the Thane), tracked kinds or trailers |
| Handbrake | must be off (a car's lever counts on past half way, as the hitch reads it) |
| The team's shove | 5% of her weight on firm ground, split between as many as she wants; each pusher's share times how hard they walk into her (their acceleration along the way they face), less as she goes their way: none at 1.3 m/s |
| Soft ground | they dig in: the shove times 1 + 4 x the ground's softness under her wheels (`DigIn`, `SoftUnder`); the shed's floor counts as 0 |
| Where she stands (the prompt) | in the shed (`ADIWorkPower::InShed`, Data/Lights/placed.json's shed box); outside, `Yard` (softness under 0.25: the estate's yard is 0.03 dry) or `Soft` (heavy going) |
| Fewer than she wants | nobody's shove is put on her |

Each shove is an `OutsideForce` at the pusher's hands, level, along the way they face, added before each of
her small truck-sim steps (`UDIPushSubsystem` is an `IDITruckPulls`). Her tyres, brakes, driveline and the
ground do the rest: on soft grass her tyres' drag eats most of even the dug-in shove, so she goes, slowly
(SimTest/Push, a Scout in 6 s: 3.3 m on a shed's floor or hard standing, 1.9 m on the yard's gravel at
softness 0.1, 0.5 m on soft grass at 0.45, 0.4 m in a bog; a Ranger with two 5 m in 8 s on the floor, 1.6 m
on the yard, 0.4 m on soft grass; the Colossus with two 6.8 m in 10 s; in first gear, engine stopped, a
Scout doesn't move).

## Unreal side (Source/DeadIron/Push)

- `UDIPushSubsystem` (world): the host gives every `ADICharacter` its `UDIPushHands`; each frame it finds
  who leans on which truck, where their hands meet her (a level trace from their chest, at 115, 90 and
  140 cm, out to 55 cm past their capsule), how hard they walk into her, and where she stands; it tells
  each pusher how it goes (`FDIPushShown`, owner only) and adds the shoves before each small step.
- `UDIPushHands` (on each character, replicated): the Push key on the owner's machine (`ServerPush`), the
  host's checks (`HostPush`: hands empty, not lying, touching her), the lean (`Lean()`, replicated to
  everyone as a byte of effort), and the pushing pace (`ADICharacter::SetPushPace`, set on the host and the
  owner so their moves agree).
- The avatar (`UDIAvatarComponent::HandsToPush`): `FAvatarIn::PushLean` leans him up to 26 degrees from the
  hips with his right foot 30 cm back (`Sim/Avatar/AvatarPose`), and both hands get targets on her, palms
  flat, shoulder width apart, where the same trace meets her on every machine.

## Checks

- `SimTest/Push` (push_test): the rules and the shoves on the truck sim (above), the shed, the yard, soft
  grass and a bog. `SimTest/Avatar`: the push
  lean (leant from the hips, palms on her within 4 cm, feet down, upright again after).
- `SimTest/Pad`: the Push key's pad button (LB + Menu) is in the layout and the F1 controller topic.
- In game, `Tools/push_test.ps1` (`-DIPushTest`, host and guest on the estate; `-Solo` for one copy with a
  stand-in second person): `setup`, `handbrake`, `small`, `lean`, `letgo`, `yard` (the Scout on firm ground
  just outside the shed: over 1 m and at least half the shed's in 5 s), `soft` (on soft ground further out:
  over 0.15 m in 6 s, less than the yard, the prompt says soft ground), `big-alone`,
  `big-two`, `guest` on the host; `guest-push` and `guest-sees-lean` on the guest. `Tools/release/package.ps1`
  runs it on every package.

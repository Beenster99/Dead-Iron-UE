# The overhead hoist

The shed's 10 t electric chain hoist (the person, 2026-11-28: "We need a remote control box which is
mounted on a wall and can be picked up and used to control, left and right on the rail and up and down
for the chain/hook. This would give us an alternative way of lifting the engine out but could also be
used to hook to bumper/frame units to lift the vehicle itself"). It runs on a motorised trolley along
the runway beam across the truck bay (over her engine as she stands in the bay), and is worked by a
yellow radio remote that lives in a cradle on the shed's east wall.

## Playing it

| Key (keyboard / pad) | With the remote in hand |
|---|---|
| Left mouse with empty hands, looking at the remote | take it from its cradle (the kit's, Docs/Kit.md) |
| Up / Down arrows (RT / LT), held | the hook up / down |
| Left / Right arrows (LB + LT / LB + RT), held | the trolley along the beam, to your left / right as you look |
| Left mouse (A), within 9 m of the hook | what the hook can do where it is (the prompt says) |
| Left mouse (A) or E, looking at the cradle | hang the remote back (the person, 2026-11-29: "put it back in its housing with a left click") |
| Left mouse (when the hook has nothing to do) or G | put the remote down where the orange square shows (Docs/Gear.md) |

The keys are rebindable (Settings > Controller > Key bindings: "Hoist remote: ..."). While you hold
the remote the prompt over the hot bar lists them, what the hook carries against its 10 t, and what Left
mouse will do. The remote works from anywhere (radio), but you must be near the hook to hook or unhook.

What the hook takes:

- **An engine or gearbox by its lifting eye.** In a truck, once its bolts are out (Docs/Workshop.md), it lifts
  out (the same rules as the engine crane's hook); lying loose, it is picked up. Lowered onto its place in
  a truck, it goes back in, loose, for its bolts. Anywhere else, Left mouse lets it down where it hangs.
- **A truck by her front or back bumper.** Bring the hook to within 60 cm of the middle of her bumper:
  a two-leg bridle goes to its ends and that end comes up as you lift. Her other wheels stay on the floor.
- **A truck whole.** Bring the hook over her middle (within 1.2 m) and 0.1 to 2.6 m above her roof: a
  four-leg sling to her frame over her front and back axles lifts her level. (A Ranger has the headroom
  under the beam; a taller truck may not.)
- **Unhooking a truck** only once she is let down: while the legs still carry more than 5% of her weight
  the hook says to let her down first.

The limiter: over 110% of its rating (11 t) it won't lift (it still lets down) and the prompt says
OVERLOAD. A load of 2.5 times the rating tears the hook off.

## How it works

- `Source/DeadIron/Sim/Hoist/` (plain C++, namespace `DeadIronHoist`): the hoist's rules and numbers.
  `Spec` (runway 9 m, chain 0.15 to 4.1 m, lifting 0.12 m/s, travel 0.35 m/s, soft starts and stops,
  10 t rating), `Step` (trolley, chain, the hook's swing, the end stops and the limiter), `RigNear` /
  `MakeRig` (which rig the hook's place offers, each leg's length as rigged) and `RigForces` (each leg
  a stiff, damped, tension-only rope pulling on her through the truck sim's outside forces, plus a little
  cross-leg drag so a hanging truck settles). `SimTest/Hoist/hoist_test.cpp` checks it all, including a
  Ranger lifted by her front bumper (front wheels off, pitched, still), a Ranger lifted whole (level,
  still) and a Drover tripping the limiter.
- `ADIOverheadHoist` (`Source/DeadIron/Hoist/`): the hoist in the level, host-owned and replicated (one
  snapshot of trolley, chain and swing; what's rigged; what hangs). It adds its rig's pulls to the truck
  sim through `UDITruckSubsystem`'s `IDITruckPulls` sources. Its input is a dead-man's: the remote resends
  held buttons every 0.15 s, and the hoist stops 0.35 s after the last one.
- `ADIHoistRemote`: a kit item (`Data/Kit/items.json` "hoistRemote") paired with its hoist and cradle;
  its holder sees it in front of their eyes.
- `UDIHoistHands`: on each character; reads the keys while the remote is in hand, sends them to the host,
  draws the prompt.
- `UDIHoistSubsystem`: on the host, puts a hoist on each runway the level marks (TargetPoints tagged
  `DIHoistWest` and `DIHoistEast`, at the beam's underside at its end stops) and its remote in the
  nearest cradle (the prop tagged `DIHoistCradle`).
- The models are ours (`Tools/shed/make_shed_models.py`: `hoist_trolley`, `hoist_hook`, `hoist_link`,
  `hoist_remote`, `hoist_cradle`, and the runway beam with its end stops in the shed's frame), imported by
  `Tools/shed/ue_shed.py`. The cradle and the runway's ends are placed by `Data/Shed/layout.json`.

## The hands-off check

`Tools/hoist_test.ps1` (`-DIHoistTest`, `Hoist/DIHoistTest.h`) plays the Yard and the estate as a player
would, with the real keys: takes the remote from its cradle, runs the hook over the Ranger's back bumper
(she is first moved so that bumper is under the runway, as a player would back her there: in the bay the
beam is over her engine), hooks her, lifts her back wheels off the floor, checks she hangs still under 10 t, lets her down, unhooks her and hangs the
remote back. `Tools/release/package.ps1` runs it on every release.

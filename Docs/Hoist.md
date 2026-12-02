# The overhead hoist

The shed's 10 t electric chain hoist (the person, 2026-11-28: "We need a remote control box which is
mounted on a wall and can be picked up and used to control, left and right on the rail and up and down
for the chain/hook. This would give us an alternative way of lifting the engine out but could also be
used to hook to bumper/frame units to lift the vehicle itself"). It runs on a motorised trolley along
a beam that spans the shed from wall to wall, and is worked by a yellow radio remote that lives in a
cradle on the shed's east wall. The beam is a travelling bridge (the person, 2026-12-01: "It would be
nice if our ceiling hoist could move on 3 axes ... That way we could simply manipulate the crane into
positions when we cant move a vehicle"): its two end carriages run on rails on the side walls, from the
open front to the back, so the hook goes over any truck in any of the four bays where she stands.

## Playing it

| Key (keyboard / pad) | With the remote in hand |
|---|---|
| Left mouse with empty hands, looking at the remote | take it from its cradle (the kit's, Docs/Kit.md) |
| Up / Down arrows (LB + D-pad down / LB + left stick click), held | the bridge along the shed, forward (away from you) / back (toward you) as you look (a truck crane's boom out / in) |
| Left / Right arrows (LB + LT / LB + RT), held | the trolley along the bridge, to your left / right as you look |
| Mouse wheel up / down (RT / LT, held) | the hook up / down: each notch runs it 0.3 s, scrolled steadily it runs on (`UDIHoistHands` NotchRun, NotchMost); the person, 2026-12-02: "map defaults as forward, back, left and right on the cursor keys and lower and raise the hook on wheelmouse". Carried, the remote takes no wheel for its put-down reach |
| Left mouse (A), within 9 m of the hook | what the hook can do where it is (the prompt says) |
| Left mouse (A) or E, looking at the cradle | hang the remote back (the person, 2026-11-29: "put it back in its housing with a left click") |
| G, or Left mouse when the hook has nothing to do | put the remote down where the orange square shows (Docs/Gear.md); carried, the remote says its own keys (`ADIKitItem::OwnsCarryPrompt`), so Left mouse never shows two meanings |

The keys are rebindable (Settings > Controller > Key bindings: "Hoist remote: ..."). While you hold
the remote the prompt over the hot bar lists them, what the hook carries against its 10 t, and what Left
mouse will do. The remote works from anywhere (radio), but you must be near the hook to hook or unhook.

What the hook takes:

The hook takes hold by a short sling, so it needn't be dead on (0.5.2: the person couldn't get it to meet
a bumper or the engine's eye when it had to be within 35 to 60 cm of each). The bridge, the trolley and
the chain bring the hook along the shed, across it and up or down, so the truck never needs moving. While
nothing is in reach the prompt names the nearest thing it could take and says what to do: "The hook to
her engine's lifting eye: bridge 2.1 m away from you, trolley 0.4 m left, hook 0.6 m down" (and, past the
end of the bridge's run, "move her nearer"). Sim/Hoist's `Reach`:

| What | Across the floor | Under it | Over it |
|---|---|---|---|
| An engine's or gearbox's lifting eye (`EyeReach`) | 0.6 m | 0.25 m | 1.2 m |
| The middle of a bumper (`BumperReach`) | 1.0 m | 0.3 m | 1.8 m |

A part hooked from a little way off stays where it is, hung on a chain sling drawn from the hook to its
eye (the engine crane's hook still brings the eye to the hook). It goes into its place in a truck when its
eye comes within 50 cm of where the eye sits there. When several eyes are in reach at once (an engine's
block and its cylinder head sit one over the other), the hook takes the nearest one that can come out, and
otherwise says what holds the nearest. A truck's front bumper taken off her takes no bridle. Over her
engine bay the hook is for her engine, not her bumper (0.7.1: over a Wayfarer's open bonnet, right above
her engine's eye, it offered her front bumper): a bumper in reach gives way to one of her eyes when the
hook, across the floor, is past halfway from the bumper's middle back to the eye, so nearer the eye (`EyeBeforeBumper`).

- **An engine or gearbox by its lifting eye.** In a truck, once its bolts are out (Docs/Workshop.md), it lifts
  out (the same rules as the engine crane's hook); lying loose, it is picked up. Lowered onto its place in
  a truck, it goes back in, loose, for its bolts. Anywhere else, Left mouse lets it down where it hangs.
- **A truck by her front or back bumper.** Bring the hook near the middle of her bumper (table above):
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
  `Spec` (the bridge's run, trolley travel, chain 0.15 to 4.1 m, lifting 0.12 m/s, travel 0.35 m/s, the
  bridge 0.3 m/s, soft starts and stops, 10 t rating), `Step` (bridge, trolley, chain, the hook's swing
  along the beam, the end stops and the limiter), `RigNear` /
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
  `DIHoistWest` and `DIHoistEast`, at the beam's underside at the trolley's end stops, with the bridge
  where it starts) and its remote in the nearest cradle (the prop tagged `DIHoistCradle`). The bridge's
  run is the spots tagged `DIHoistBridgeSouth` and `DIHoistBridgeNorth` (where the west stop is with the
  bridge at each end); a runway without them stays put.
- The models are ours (`Tools/shed/make_shed_models.py`: `hoist_bridge` (the beam and its end carriages,
  which the game moves), `hoist_trolley`, `hoist_hook`, `hoist_link`, `hoist_remote`, `hoist_cradle`, and
  the wall rails with their brackets and end stops in the shed's frame), imported by `Tools/shed/ue_shed.py`.
  The cradle and the markers are placed by `Data/Shed/layout.json`. The shed was raised a metre and the runway
  half a metre on 2026-12-01 (markers' `zo` 587; the hook's top 4.58 m over the floor) so the hanging dome
  pendants (`shed_pendant`) hang between the bridge and the purlins; `Tools/shed/check_lamps.py` checks no
  lamp is in the bridge's way, and `SimTest/Hoist` that every truck within the 10 t rating lifts whole.

## The hands-off check

`Tools/hoist_test.ps1` (`-DIHoistTest`, `Hoist/DIHoistTest.h`) plays the Yard and the estate as a player
would, with the real keys: takes the remote from its cradle, then for her back bumper, her front bumper
and her engine's lifting eye in turn leaves the Ranger where she stands, runs the bridge to her with the
Up / Down arrows (the hook's line left 40 cm off each bumper, to try the reach), runs the trolley over
the point, lets the hook down with the mouse wheel to a little way over it and hooks it with Left mouse. Each bumper: her wheels at that end come off the
floor, she hangs still under 10 t, the wheel lets her down and Left mouse unhooks her. Her engine, bolted in as
she comes: the hook meeting its eye says what still holds it (unbolted, it lifts it out); all the way
down from a sling's length over the eye it must never offer her bumper. Then the same for a Wayfarer,
ordered into a bay as a player would. Then it hangs the remote back. `SimTest/Hoist` checks the reach, and every truck's bumpers with the runway 0.7 m off
them, the bridge's travel and a Ranger 3 m off the beam reached by running the bridge to her.
`Tools/release/package.ps1` runs it on every release.

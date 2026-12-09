# The wash bay's pressure washer

The person (2026-12-01): "OK, please make the power washer look like one (images attached). It needs to be plugged in
with a 3 pin for power. It should use the power spray method that was originally in Dead Iron as a pointed spray
nozzle which emits water at high speed and creates a mist cloud, you can see the mud coming off. When the vehicle is
at 80% clean it auto finishes".

## In the game

1. Buy the **Wash-down bay** upgrade (Docs/Upgrades.md): the pressure washer stands by the back wall behind bay 2,
   fed by the wall hose. It is shed equipment you push (Docs/Gear.md).
2. Its UK 3-pin plug hangs on the cable hook on its left side. Left mouse takes it; left mouse on a wall socket or a
   generator plugs it in, as a work light's (Lights/, `ADIWorkPower`). It draws 5 W plugged in and 1.8 kW with the
   trigger held (the motor stops with the trigger let go), so the small 2 kW generator runs it, but not with much else.
3. Left mouse on the gun in its holster (right side) takes it on its 18 m high-pressure hose. G or 1 puts it back.
   Walk further than the hose and it goes back in its holster by itself.
4. Hold left mouse: with power, a fast narrow jet leaves the pointed nozzle where you look (up to 4 m), with a mist
   cloud round where it hits. Where it meets a truck her mud coat is scrubbed off round the spot and thrown off her in
   flecks and globs. The prompt says how clean she is.
5. At **80% clean** the rest comes off by itself (the wash bay's hose-down): every dirt band as clean as her paint
   gets, her coat gone, dripping wet.

## How it's made

| Piece | Where |
|---|---|
| The machine and the gun and lance (Blender, our own generic design: no maker's shapes or lettering) | `Tools/washer/blender_pressure_washer.py` writes `Data/Washer/Models/pressure_washer.glb` and `Parts/washer_lance.glb`; `Tools/shed/make_layout.py` places the machine (`--measure pressure_washer`), `Tools/shed/ue_shed.py` imports both (re-imports a washer prop when its file's sha1 changes) |
| The washing, ported from Dead Iron (reference `src/app/toolkit.ts` case `lance`, `src/view/truckView.ts` `washAt`, `config.ts` `wash`) | `Source/DeadIron/Sim/Wash/Wash.h` (plain C++, `SimTest/Wash`): the wash map, `WashAt` (all the mud off within the spot, fading over the fade beyond, at `rate` of a full coat a second), `CleanShare`, `Done` |
| Its numbers | `Data/Washer/washer.json` (jet, map, machine) |
| The actor: plug and lead, gun and hose, jet, coat scrub, flung mud, sounds | `Source/DeadIron/Washer/DIPressureWasher.*` |
| The hands (left mouse, G) | `Washer/DIWasherHands.*` |
| The host's wash maps, spawning, the 80% finish | `Washer/DIWashSubsystem.*` |
| The jet drawn | `/Game/Weather/NS_DIWasherJet` (0.13.0, the person: "isn't using Niagara surely - its really bad"), built by `Tools/ue_build_weather.py` from the `WASH_*` sections of `Tools/weather/niagara_weather.hlsl`, run by `ADIPressureWasher::DrawJet`: the stream (velocity-aligned streaks at 36 m/s, a few mm wide at the nozzle opening to about a centimetre), its breakup into fine spray further out, the splash thrown back where it meets something (round the jet's mirror, and a crown), and a light mist that billows, swells and drifts down. Water drawn as the rain's (M_DIRainDrop: refracting, lit per pixel), mist as the ground mist's (M_DIMist). No system, no water drawn: an error in the log and `-DIWashTest` fails. NS_DIMudFling's water drops (`UDIMudSubsystem::JetWater`: 1800 a second at 28 m/s) still do the scrubbing, unseen. The other jets (grit, paint, oil) are still `Jet/ADIJetFx` (their Niagara is the workshop effects work, PR 556) |
| Her mud | NS_DIMudFling's drops (`UDIMudSubsystem::JetWater`): each traced on the GPU, scrubs where it strikes, knocks the mud there off as flecks and globs (fall, stick to nothing) or bounces as spray |
| Her dirt bands | left as they were while washing (`UDIWetSubsystem::HostSoaked` only wets her), `HostHoseDown` at the finish |
| Sounds (new layers, nothing replaced) | `Tools/washer/make_washer_sounds.py` from Dead Iron's CC0 recordings: `washer_motor_0`, `washer_jet_0`, `washer_splash_0` (loops), `washer_start_0`, `washer_stop_0` |

### The wash map

A truck's mud is the wetness system's dirt bands (Docs/Wet.md: one value a 25 cm band up her, replicated), which her
drawn dirt follows. So that the jet washes where it is aimed and not a whole band at once, the host keeps a wash map
for each truck being washed: her two sides in cells 50 cm along her and one band up, each with how much of its mud is
left. A band's dirt is its mud when washing began, less what its cells have lost. A hit on her roof (near her middle
line) or off her ends washes both sides there. Her clean share is weighted by each band's mud, so a muddy sill counts
for more than a nearly clean roof. Driven into the mud again (a band muddier than the map by `muddierBy`), her wash
starts over. Dead Iron washed per wheel patch with a 0.45 m spot; here the spot is 0.3 m with a 0.3 m fade at 0.6 a
second, so a ranger takes about a minute of sweeping.

### Co-op

The host owns the washer: its power, plug, who holds the gun, whether it's spraying, the truck it's washing, her clean
percentage and each finish replicate. Every machine draws the jet itself from the gun's aim, scrubs its own copy of her
mud coat where the jet hits, and throws the mud off (none of that is sent, as with all flung mud). While the jet is on
her, her coat isn't also washed band by band. Each finish clears her coat on every machine.

## Tests

- `SimTest/Wash`: the json; washing where it's aimed; ends and roof washing both sides; 80% in a fair time of
  realistic sweeping; clean already; muddier starts again; the water jet narrower and faster than grit, its mist rising
  and clearing; the coat scrub and shed mud not sticking back; the small generator running it.
- `-DIWashTest` (`Washer/DIWashTest.*`, `Tools/washer/wash_test.ps1` on the PC): the upgrade granted, a washer with the
  machine, a muddy ranger in front of it, no jet unplugged, plugged into the wall, the jet drawn with its mist, mud
  coming off her, both sides swept to the 80% finish, clean already, the hose's reach. Each step logs
  `DI TEST PASS wash:<step>`.
- `-DIUpgradeTest` checks the wash bay's washer stands ready with its machine.

## After the 0.8.0 playtest

The person (2026-12-01): "click spots are very difficult to find. On controller right trigger should start it. When
trying to clean a car it cleaned the wheels and not the body. Too much spray I couldn't see what I was doing."

- **Finding it**: `UDIWasherHands::LookedAt`. The plug and the gun are found from 38 and 45 cm off the look, and a
  look anywhere on the washer's body offers what's wanted next: its plug while it's unplugged, else its gun. The
  washer's hands claim the look from its face, ahead of the shed's carry hands.
  While it's unplugged with its plug on the hook, the gun is only offered when looked at squarely (18 cm), so a
  look at its body near the holster still offers the plug (0.9.0 build 16's wash:find).
- **RT**: a new key action `Spray` (left mouse, and RT on a pad; Game/DIKeys, Sim/Pad/PadLayout), read with Work.
- **Aim**: what the jet meets and washes is where the look meets (`ADIPressureWasher::AimHit`), the lance always
  pointed at a point on the look's own line. Before, the jet was worked out from the nozzle at the hip and, close to
  her, aimed past the look, so it washed below it. The coat is scrubbed 0.375 m round the hit. Her dirt bands (which
  tint her all round at a height, her wheels and chassis too) are no longer lowered band by band while she's washed:
  they showed her wheels coming clean wherever the jet was aimed. Only her coat comes off where it hits, until the
  finish. A wash starts over when a band gets muddier than when she was last sprayed.
- **Spray**: the water jet's mist is light (`JetTuning::Water`: 110 puffs at most, small and short-lived, drawn at
  0.2 alpha, little mist along the stream), so the panel shows through.
- Tests: wash_test's new steps `find` and `aim`; SimTest/Wash checks the mist stays light; SimTest/Pad checks RT.

## After the 0.9.0 playtest

The person (2026-12-01, 0.9.0 build 16): "power wash does not remove mud. Wheels instantly clean - this is still a bug".

Why it wasn't caught: most of the mud you see on a truck's body is her **band mud**, drawn by her material from her
dirt bands (one value per 25 cm of height, the same all round her: Tools/mud/mud_look.hlsl `Band`), not her coat.
The jet only took the coat off (the lumps thrown up from her wheels), so the body stayed muddy; and #351 also made her
wet up to where the jet hit, and wet mud and tyres turn near black and read as clean. The tests checked the coat and
the wash map's numbers, not the band mud, and in build 16 wash_test stopped at `find` before it reached the jet.

Now:

- The coat keeps a **Washed** share per cell (`FMudCoat::Scrub`, sent in the coat texture's A). The material takes
  her band mud off where it's washed: `dirt * (1 - washed)`. So the jet cleans the patch it hits, body or wheel,
  and nothing else. Mud thrown up her again in a band covers its washed cells again (`FMudCoat::Unwash`, from
  `UDIMudSubsystem::Wash` when a band gets muddier).
- Her bands are untouched while washing and she isn't wetted all over; only the washed patch is soaked (the coat's
  wet). At 80% the hose-down cleans her bands and her coat (and its Washed) is cleared.
- The mud knocked off counts her band mud not yet washed as well as the coat (the drop reads both on the GPU).
- Tests: SimTest/Mud mud_look_test "Washed by the pressure washer"; SimTest/Wash checks Washed only where hit, its A
  byte, Unwash and Clear; wash_test `aim` checks the band mud washed where hit and not 0.3 m below, her bands
  untouched and her not wet all over. Tools/release/package.ps1 now runs wash_test on the package (Estate).
- On the PC: the vehicle materials must be rebuilt for the new mud look (Tools/ue_build_vehicle_materials.py, and
  Tools/ue_build_workshop.py for the workshop's parts, and Tools/ue_build_mud.py).

**2026-12 (Niagara):** the water jet moved into NS_DIMudFling: its drops clear the coat where they hit (no
CPU spot any more). Each drop is a ray traced against her real shape, so the jet reaches under her arches; its
spray and the mud it knocks off are the drops' own doing where they strike. The GPU hands each strike back
(`ADIFlungMud`, Niagara's Export), and the host's wash map (`UDIWashSubsystem::HostSprayed`) is advanced by the
strikes on her, a drop's share of a second's washing each, so her % clean is where her coat came clean. Off her a
moment (past her end on a sweep) the washer keeps telling her share. `wash_test.ps1 -Hidden` runs it off screen.

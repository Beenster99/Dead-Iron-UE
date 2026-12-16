# Find, fix and start

Owner: the "Find, fix and start" thread (plan Stage 3). Folders: `Source/DeadIron/Sim/Fix/` (plain C++,
tested in `SimTest/Fix`), `Data/Fix/`, `Source/DeadIron/Fix/` (Unreal), `Tools/ue_build_fix.py`.
The kit (hot bar, backpack, carried things) is its own page: `Docs/Kit.md`.

## Where the rules come from

Dead Iron at 64766a9: `src/sim/faults.ts` (every fault as data: system, slot, how it is dealt, how much
is present now), `systems.ts` (`newSystems`: how an old truck is found; `primerStroke`, `workStopLever`,
`exhaustSmoke`), `items.ts` (cans poured into their own filler, the booster pack, the charged pair,
the foot pump, the compression gauge), `gauges.ts` (the cab's dials), and the bodies of
`simulation.ts`'s intents (caps, the locker, the bleed screw). The truck sim (Sim/Vehicle, ported in
stage 1) already models what the batteries, the fuel line, the stop lever, oil and water DO; this
area only deals the starting state and changes those quantities the way hands and tools would.

**Model, not script.** Nothing says which fault she has. A flat pair's volts collapse under the
starter, so it clicks; a dry tank lets the lift pump fill the line with air, so no fuel reaches the
injectors and there is no smoke; a seized stop lever holds the pump at stop whatever the cab's knob
does. Every symptom, sound and puff of smoke comes from the model.

## The three starting faults (Dead Iron's first slice, `docs/SPEC.md`)

| Condition | What she does | The check that shows it | The fix |
|---|---|---|---|
| `batteries` | A click, or a slow groan; no proper cranking | The multimeter across the batteries reads well under 24 V | The booster pack's leads on her batteries (locker open), or the charged pair from the bench fitted |
| `fuel` (dry tank, air in the line) | Cranks strongly, no smoke, never fires | Open the bleed screw (spanner) and pump the primer: nothing comes, or air | Fill from a jerry can (tank's cap off), open the bleed screw, pump the primer until solid fuel comes (about 13 strokes), shut the screw |
| `stop` (seized stop lever) | Cranks strongly, no smoke, never fires | The bleed screw gives solid fuel at once; the lever on the pump is at stop and the cab's knob won't move it | Penetrating oil on the lever, then work it by hand until it frees (about 8 strokes; dry, it barely moves) |

The second and third look the same from the cab: only the bleed screw tells them apart. Every old
truck is also found low on coolant (45 %) and oil (55 %), cold, stopped by the knob, her fuel gauge's
sender stuck at 30 %. Bodges carry into the drive: jump-started without swapping the batteries
(`jumped`), bled in a hurry (`rushed`: she hunts), and the water never topped up (she overheats).

All 28 of Dead Iron's faults and 34 conditions are in the list, with one of ours (`dampStarter`) and two
conditions (`damp`, `forded`); the ones the truck sim can't play yet
(a petrol engine's ignition, tracks, the jammed selector) are marked `bModelled = false` and never dealt.

## After a ford

The water sim (Docs/VehicleSim.md "Water") leaves three marks a player finds and puts right:

| Fault | Seen | Put right (Service.h) |
|---|---|---|
| `drownedEngine` (engine `water`) | The starter can't turn her (hydraulically locked); fast in, a bent rod (`bend`, permanent) | `SetInjectors` cracks her injectors' pipe nuts (spanner); turned over, `InjectorSpit` gives water, then fuel or air; `SetInjectors(false)` does them up. Cracked, she turns but never fires |
| `waterInFilter` (fuelFilter `water`) | `BowlWater`: a layer of water in the filter's glass bowl | `SetDrain` opens the bowl's drain tap (hands): `DrainOut` gives water, then fuel; the tap draws air, so she is bled after |
| `dampStarter` (starter `damp`, ours) | `StarterDamp`: beads of water on the starter and dynamo; a weak starter; it leaks her batteries (dealt at 0.7 or less) | `DryStarter` with the water dispersant (`dispersantRate` a second, `Data/Fix/fix.json`) |

The places are in `Data/Fix/works.json` per kind (`injectors`, `bowl` for the drain tap, `starter`). In
the game they are `EDIServicePoint::Injectors`, `DrainTap` and `Starter`, under the bonnet; the view
carries `bCracked`, `bDrainOpen`, `DrainOut`, `Spit`, `BowlWater`, `StarterDamp`. The tool is the kit's
`dispersant`. Help: `Data/Help/Topics/after-a-ford.md`. `DI.Fault forded` deals all three.

## Plain C++ (Source/DeadIron/Sim/Fix)

| File | What |
|---|---|
| `Faults.h/.cpp` | The fault list, the conditions, `DealCondition` (newSystems + faultsAtStart), `FaultsOf` |
| `Dipstick.h/.cpp` | The dipstick as drawn (the person, 1 Dec 2026): `WetLength` (the sump's level against LOW 3 cm and FULL 9 cm), `MarkWords`, `OilColour` (fresh amber to old black), `OilOpacity` (fresh see-through, old hiding the steel), `StepOut` and `PoseAt` (straight up out of the tube until its tip is 4 cm clear, upright, its flat side to the viewer, and straight back down, 0.7 s; 0.9.0 had it go diagonal), `AimsAt` (drawn out, looking at the stick puts it back, not only at its tube), `StickShape` (a thin steel blade with a pointed tip, LOW and FULL rings and hatching between them, a yellow collar and ring, like the person's photos of a real one) and `OilShape` (a wet film over the blade thinning at its top, a drop at the tip). Drawn by `UDIFillerLook` (the film in M_FluidShell, see-through and glossy); `StepFix` sends it home when her bonnet shuts. Each kind's own model had a dipstick head baked into `fixtures` (a second head on the tube: 0.9.0, "The scout has two head to the dipstick!"), taken out by `Tools/vehicles/baked_parts.py`. `SimTest/Fix/dipstick_test`, fix_test steps `dipstick-up`, `dipstick-home` and `dipstick-bonnet` |
| `Service.h/.cpp` | `FixState` (bleed screw strokes and flow, the stop lever's oil and freeing, the stuck sender, caps, locker, dipstick, booster, bonnet open); `PrimerStroke`, `SetBleed`, `OilStopLever`, `WorkStopLever`, `Pour`, `SetBooster`, `FitBatteries`, `Inflate`, `Deflate`, `SetCap`, `StepFix`; readings: `MultimeterVolts`, `GaugeReadings`, `DipstickMark`, `CoolantLevel`, `ExhaustSmoke`, `CompressionAt` |
| `HandLevers.h/.cpp` | Her levers worked by hand outside the cab as drawn turning: the primer's stroke (`PrimerSwing`), the stop lever lying at run or stop and rocking as it is worked (`StopSwing`), the winch box lever's tilt (`WinchBoxTilt`), the way it leans to wind in (`WinchBoxWindIn`: toward her cab along her length, so the Carrier's box on her side swings fore and aft, not in and out; 0.8.0), and the box's facing. The game draws them in `Fix/DIHandLevers` (a rod and knob each, about the pivot in `Data/Fix/works.json`; the winch box at its `winchBox`). Checked by `SimTest/Fix/hand_levers_test.cpp` and the bay test's `bay:primer-moves`, `bay:stop-moves`, `bay:winch-box` |
| `FixSpec.h/.cpp` | The numbers: the kind's own (from `Data/Sim/Vehicles/<kind>.json`, Dead Iron's key names) and the tools' (`Data/Fix/fix.json`) |

## The foot pump

The tyre pressure tool (the person, 15 Dec 2026: "the tyre pressure kit should not be a vehicle upgrade it
should be a tool"; the cab-console kit upgrade is gone). With the foot pump (hot bar 7) look at a tyre's valve
(`Tyre0..5` in `Data/Fix/works.json`): its gauge is drawn round the reticle (`UDIFixHands::DrawGauge`), a dial
from 0 to a quarter over her road pressure with a green mark at road pressure and the reading under it, live
(the host publishes the pressure in 500ths; the needle eases to it). Hold **left mouse** to pump it up
(`Inflate`, `fix.json` `pump.perSecond`, four times as fast near the shed's compressor) and **right mouse**
(`AltWork`) to hold the chuck's release and let it down (`Deflate`, `pump.letDownPerSecond`, all the way to
flat), each sent to the host every tenth of a second (`ServerInflate`, `ServerDeflate`). Each stroke of the pump is a
whoosh of air down its hose (`EShot::PumpWhoosh`, `sc_pump_whoosh_0..3`; 16 Dec 2026, the person: "an air
whoosh noise rather than the squeak"). Letting down hisses: one steady looping voice at the valve
(`UDIFixHands::UpdateHiss`, `sc_tyre_hiss_loop`), its level, note and brightness following the square root of
the pressure left, so a hard bright jet dies smoothly to a dull weak sigh as the tyre goes flat (the person:
"this hiss gets less intense as the air pressure reduces"; an earlier build laid short pieces over each other,
which "cycled": "the sounds should not have oscillation"). Both are ElevenLabs takes (`make_elevenlabs.py`
`pump_whoosh`, `tyre_hiss_loop`, the loop held level with `steady=True`). Before the loop is imported the hiss is
the computed `EShot::TyreHiss`. Pressures are a share
of road pressure in the sim; the gauge reads psi from each kind's own `tyre.roadPsi` in
`Data/Sim/Vehicles/<kind>.json` (a Land Rover's 30 to a heavy tractor's 75). What a soft tyre does: the sim
stands it lower on its rim, spreads its footprint (less sinking in mud), loses grip on its rim and drags
(`Truck.cpp`); it is drawn squashed by a real tyre's deflection (Docs/VehicleLook.md "Tyre squash").

## Tests

`SimTest/Fix/fix_test.cpp` runs the real truck sim on flat ground: each of the three faults is
dealt, tried (it won't start, with the right symptom), checked (meter, bleed screw), fixed by the
rules and started; fault 2 and 3 are told apart at the bleed screw; the old truck's water and oil;
the booster pulled off by driving away; the foot pump (up in about 9 s, let down to 30% in about 12 s and
to flat, refused with no tyre); the kit's table.

```
cmake -S SimTest -B build/simtest && cmake --build build/simtest --config Release
ctest --test-dir build/simtest -C Release --output-on-failure -R fix
```

## In the game (Source/DeadIron/Fix)

| File | What |
|---|---|
| `DIFixTypes.h` | `EDIServicePoint` (her worked places), `FDIFixView` (what every machine sees of her: caps, gauges, the meter's volts, smoke, the dipstick, the neck, the bleed screw's last stroke; never which fault) |
| `DIFixSubsystem` | Each kind's fixing numbers and her places (`Data/Fix/works.json`, from Dead Iron's `works.ts` by `Tools/fix/dump_works.ts`); gives every truck a `UDIFixComponent` and every character a `UDIFixHands`; lays out the bench's things (booster pack, charged pair, two jerry cans, water, engine oil) in a row at the shed's supplies spot (an actor tagged `DIShedSupplies`, Docs/Shed.md) once the floor there is loaded, or by the first truck on a level whose shed has none. Console: `DI.Fault <condition>`, `DI.Faults`, `DI.Bench` |
| `DIFixComponent` | One truck's fixing. Host: deals her condition (`-DIFault=`, else one of the three at random, `-DISeed=` to replay), runs the rules after each sim tick and when hands ask. Every machine: where her places are, the cab's dials when you drive her, her smoke and her engine's sound |
| `DIFixHands` | A player's hands at her (mouse and keyboard; the keys are in its header). Aims at her places, shows what is there and what the tool in hand reads (meter, tyre gauge, dipstick, the neck, the bleed screw), asks the host. The kit and the workshop yield to it when its place is nearer than what they are looking at (`UDIKitComponent::ClaimAim`) |
| (exhaust) | Her smoke, steam and heat haze are drawn by `Exhaust/DIExhaustComponent` (Docs/Exhaust.md), fed from `FDIFixView` (white, black, oil, temperature) by `UDIFixComponent::ExhaustFeed` |
| `DIEngineAudio` | Her engine heard: Dead Iron's recordings crossfaded and pitched by the engine model's revs and fuel, the starter loop at the model's cranking speed, missed beats when she runs rough. A MetaSound source at `/Game/Fix/Sounds/MS_Engine` takes over if one is made (parameters `Rpm`, `Rack`, `Cranking`, `Running`, `Rough`, `Temp`, `IdleRpm`); none is built yet |
| `DIFixTest` | The exit test (below) |

The bonnet is the workshop's: open a bonnet side with empty hands and E (Docs/Workshop.md). The places
under it can only be aimed at with it open, so the workshop's panel is never fought over.

Assets: run `Tools/ue_build_fix.py` in the editor once (after `Tools/ue_build_workshop.py`): it imports
the engine recordings to `/Game/Fix/Sounds` (and the old, now unused, `/Game/Fix/M_StackSmoke`; the smoke is Docs/Exhaust.md).
Without them the game runs silent.

## Caps, cans and pouring

The person, 2026-11-30: "When I remove a cap from a radiator or the engine oil I need to see it animate,
the cap will be in hand and I need to put it down somewhere, then I can fill with water or oil. Please
make the fluid (oil and water) slosh about in the semi-transparent container (same as Torque Shed UE).
Please create an animation for the water and oil pouring in to the radiator or engine."

- **Her caps** (`Fix/DIFillerLook`, on every truck): the tank's filler cap, the radiator's and the oil
  filler's are drawn on her (Dead Iron's `liveParts.ts` caps: a brass drum and the bar across it, the oil
  filler's gold; sizes 5.8, 5 and 4.5 cm). A cap put back screws down onto its neck (a turn and a half,
  0.6 s); with it off the open neck is a metal rim round a black hole with no bottom to be seen.
  Her own meshes hold no cap of their own: Dead Iron's export had left a brass cap and its bar in every
  truck's `fixtures` mesh at all three fillers, so in 0.7.1 a copy stayed put when the real cap came off
  (the person, 2026-12-01: "when I remove the radiator cap the old one is still there"). Tools/vehicles/
  baked_parts.py takes them out (the export runs it), and CI's `baked_parts.py --check` fails if any filler
  cap, or any part with a model of its own, is also baked into a mesh that stays on her.
- **A cap off is a thing in the hands** (`Fix/ADIFillerCap`, kit kinds `fuelCap`, `radCap`, `oilCap`,
  category part so never packed). Left mouse at a cap with empty hands: the host sets it off and spawns the
  cap, which unscrews on her neck (a turn and a half and 2.2 cm up, 0.75 s) and comes up into the hand
  (0.35 s), on every machine (it carries where and when it came off). Then the one rule (Docs/Gear.md):
  left mouse puts it down at the orange square, left mouse picks it up. Carried back to her open filler,
  left mouse screws it on. One thing in the hands at a time, so the cap is put down before the can is
  carried. Only her own cap goes back on her. The host keeps them: a cap off with no cap of hers about
  (lost, or the game loaded with it off) is laid on the ground by her filler; a loose cap of a filler capped
  some other way is taken away.
- **The cans** (`Kit/ADIFluidCan`, the `actor` of `jerry`, `water` and `engineOil`): the shapes are
  `Sim/Kit/Fluids` (plain C++, ported from the person's Torque Shed UE `TorqueFluidModels.cpp`): diesel in a
  green plastic jerry can, water in a big clear bottle, oil in a bottle with its label and a clear strip.
  The plastic is see-through (`/Game/Fix/M_FluidShell`) and the fluid inside is a solid cut flat at its
  surface (`/Game/Fix/M_FluidLiquid`): the level shows what is left, and the surface leans against how the
  can is swung and settles (a damped spring, `StepSlosh`). The fluid is always a wall's thickness inside
  the plastic (no z-fighting; SimTest checks it). The materials are made by `Tools/ue_build_fix.py`; without
  them the cans are drawn opaque.
- **Pouring**: hold left mouse with the can at its open filler. Each time the host lets some in
  (`UDIFixHands::ServerPour`) it tells the can (`HostPourAt`, replicated), and on every machine the can tips
  over her neck (its cap off, its spout 9 cm above the neck) and a stream of the fluid runs from its spout
  into the filler; it rights itself when the pouring stops.
- **Checks**: `SimTest/Fluids` (the shapes face out, the fluid fits and never touches the plastic, the level
  rises as it fills, the slosh leans, swings back and settles, a jump across the shed doesn't fling it, the
  caps). The exit test (below): `cap-in-hand` (the radiator's cap unscrewing, in the host's hands, none
  drawn on her), `cap-to-hand`, `top-up <can>:cap-put-down`, `:pour-shown` (tipped, stream), `:cap-on`;
  the guest's fuel round `fuel-cap-in-hand`, `pour-seen` (the host's word seen on the guest's machine) and
  `fuel-cap-on`.

## The exit test: two players, four rounds, drive out

`Tools/fix_test.ps1 -Editor <UnrealEditor.exe>` runs a host and a guest on one PC
(`-DIFixTest=host|guest`). For each of the three conditions the host deals it, opens the bonnet, checks
oil and water (and tops both up from the bench's cans the first time), shows she won't start; the guest
then diagnoses through its own hands from what it can see (meter on the terminals, bleed screw and
primer), fixes it with the bench's things and says so; the host starts her. The fourth round is
`forded`: the guest sees the wet starter or the bowl's water, dries the starter with the dispersant,
drains the bowl until diesel runs, bleeds her, cracks the injectors and says so; the host turns her
over until the water is blown out (water must be seen at the injectors), and hands her back; the guest
does the injectors up. On the last she is driven 8 m out. Every step logs `DI TEST PASS` or `DI TEST FAILED`; the script checks both logs.

## Her battery locker (1 Dec 2026)

The person: "Please make the battery locker door open and shut so that I can see the battery and the terminals",
and "the meter seems to show 12.6 v all the time and doesnt respond". Until then her locker was only a place in
the air (`Data/Fix/works.json` `locker`), and the multimeter's model had "12.6" baked into its glass.

- `Sim/Fix/Locker.h/.cpp`: `LayoutOf` puts the pieces in each kind's locker box: the door on its outboard face,
  hinged along the bottom; her two 12 V batteries in series on its floor, scaled evenly to fit (Scout 0.61, Ranger
  1.0), pushed toward the door, their free posts (the outboard battery's plus, the inboard one's minus) toward
  her front. The Terminals place is midway between those posts. `StepDoor`/`DoorDegrees`: the door drops 100
  degrees in 0.6 s. `MultimeterLcd`: what the meter's screen says (her volts on her terminals, else "0.0").
- `Fix/UDIBatteryLocker` (every truck, every machine but a dedicated server): draws the box, the door following
  her replicated `bLocker`, the batteries, and the meter's two probes on the posts while this machine's player
  reads them. Placed by each model's Grip socket; the pair is turned end for end if its Plus socket lands at the
  other end.
- Models: `Tools/fix/blender_battery_locker.py` (lockerBox, lockerDoor, lockerBatteries, meterProbeRed,
  meterProbeBlack) through the hand tools' machinery into `Data/Tools`, marked `"fitted": true` in tools.json
  (grip_test leaves them out). Imported by `Tools/tools/ue_import_tools.py` like the tools.
- `Fix/UDIFixHands::ShowMeter`: the reading drawn on the multimeter's `Lcd` socket in hand, every frame.
- Tests: SimTest `locker_test` (every kind's batteries fit, the plus terminal can be seen from beside her with the
  door down, the door clears the ground, the screen's words, the models' sizes and sockets agree with the layout,
  no reading baked into the meter's glass); `fix_test` steps `locker-open`, `meter-reads`, `meter-off`,
  `locker-shut` (the host at her locker, looking at her terminals).
- `Sim/Diagnosis/Recorder` `PartTest` matches tool and part names in any case (a packaged game keeps the first
  spelling of a name made; see `Vehicle/DIPartIds`).

### Open fillers show a hole (1 Dec 2026)

The person: "the engine oil cap and radiator cap should show a hole (not a flat surface)". With a cap off,
`Fix/UDIFillerLook` draws the filler's open neck from `Sim/Kit/Fluids` `NeckShape`: a metal rim (outside, top,
a chamfer into the bore; its outside runs 5 cm down so it never floats over a lower surface), and a bore 2.4 cm
deep with a floor, both drawn in the void: `/Game/Fix/M_Void` (Tools/ue_build_fix.py), unlit black, so no surface,
colour or shine shows down it, torch or not (the person, 0.9.0: "in real life the radiator and engine block are
hollow ... When we take a cap off they should look hollow"). The coolant's level is read off the hands' inset,
not seen. Before it was built, plain lit black. Before #360 it was a flat dark disc.

In 0.9.0 the neck stood on the cap's seat, and the person saw "the radiator and the engine block are hollow - I
can still see the flat plate in both caps": the Scout's radiator model has its own capped neck (2.6 cm across) up
to the filler's point, which came up inside the new bore, and the bore's wall took the water's grey. Now each
neck stands where `Data/Fix/filler_necks.json` says, written by `Tools/fix/measure_filler_necks.py` (bpy) from
every kind's assembled model: its floor 0.3 cm over the highest of her own model inside the bore (at least 0.5 cm
over the point), and square to a top sloping more than 10 degrees (the Wayfarer's oil filler, on her rocker cover,
58 degrees over). Re-run it when a kind's model or its filler points change (`--check` says if it is out of date).
The cap sits square to the same way. SimTest `fluids_test` checks the shape faces the right ways and its floor
fills the bore; `fix_test` step `neck-open` checks it is drawn with her radiator's cap off, its floor over the point.

## Battery charger (0.12.0)

The person, 0.11.0: the charger had no interaction points; they wanted to pick up the cable ends, put them on a
battery, switch it on, and see the state of charge on its display.

- Rules: `Sim/Fix/Charger.h` (SimTest `locker_test`). A pair of batteries' kit amount is how flat it is (0 charged,
  so bought and laid-out pairs need no change; 100 dead flat). `Charged` raises it only with the switch on and the
  clamps on; `ChargerLcd` is the display ("OFF", "- -", "37%", "FULL"); `PairName` names the pair by its charge.
- Fitting (`UDIFixComponent::HostFitBatteries`): needs a pair 80% charged or more; the pair that comes out stays in
  the player's hands at the truck's old charge (it used to vanish).
- Unreal: `Charger/DIBatteryCharger` (`ADIBatteryCharger` on the upgrade's prop: two clamps on cable leads, the
  display as a text render; `UDIChargerHands` on every player, added beside the work lights' hands). Left click
  on the red switch, on the hanging clamps (taken in hand, kit hands busy "charger clamps"), on a pair within the
  2.5 m leads (clamped on), on the clamps on a pair (hung back). The model's points (switch, display, hooks,
  glands) are constants at the top of the .cpp and must match `make_upgrade_models.py battery_charger`.
- The upgrade's tap still lays one charged pair by the bench, once (a tap re-lays only when none of its kind is
  left anywhere).
- Not saved: the switch and where the clamps are (they start hung up, off). The pair's charge is saved as its amount.

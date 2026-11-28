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

All 28 of Dead Iron's faults and 34 conditions are in the list; the ones the truck sim can't play yet
(a petrol engine's ignition, tracks, the jammed selector) are marked `bModelled = false` and never dealt.

## Plain C++ (Source/DeadIron/Sim/Fix)

| File | What |
|---|---|
| `Faults.h/.cpp` | The fault list, the conditions, `DealCondition` (newSystems + faultsAtStart), `FaultsOf` |
| `Service.h/.cpp` | `FixState` (bleed screw strokes and flow, the stop lever's oil and freeing, the stuck sender, caps, locker, dipstick, booster, bonnet open); `PrimerStroke`, `SetBleed`, `OilStopLever`, `WorkStopLever`, `Pour`, `SetBooster`, `FitBatteries`, `Inflate`, `SetCap`, `StepFix`; readings: `MultimeterVolts`, `GaugeReadings`, `DipstickMark`, `CoolantLevel`, `ExhaustSmoke`, `CompressionAt` |
| `FixSpec.h/.cpp` | The numbers: the kind's own (from `Data/Sim/Vehicles/<kind>.json`, Dead Iron's key names) and the tools' (`Data/Fix/fix.json`) |

## Tests

`SimTest/Fix/fix_test.cpp` runs the real truck sim on flat ground: each of the three faults is
dealt, tried (it won't start, with the right symptom), checked (meter, bleed screw), fixed by the
rules and started; fault 2 and 3 are told apart at the bleed screw; the old truck's water and oil;
the booster pulled off by driving away; the foot pump; the kit's table.

```
cmake -S SimTest -B build/simtest && cmake --build build/simtest --config Release
ctest --test-dir build/simtest -C Release --output-on-failure -R fix
```

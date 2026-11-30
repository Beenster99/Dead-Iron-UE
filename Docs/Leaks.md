# Leaks you can see

The person, 2026-11-30: drips falling from the right place under the truck (oil dark, coolant clear and
green), and puddles that grow on the ground or the shed floor while she stands, at the sim's own leak rate
(oil faster running, water faster hot), as a clue for diagnosis; synced in co-op; 60 fps kept.

## What leaks

| Fluid | From (drawn at) | Rate (Sim/Leak `RatesOf`) |
|---|---|---|
| Oil | the bottom of her `sump` part (her `engine` where no sump is drawn) | `OilLeakShare` x her sump's litres (Sim/Fix ToolSpec `Sump`) |
| Coolant | the bottom of her `radiator` | `CoolantLeakShare` x her radiator's litres |
| Water | the bottom of her `fuelFilter` (its drain tap) | drain tap open with water in the bowl: `Water.Drain` x `bowlLitres` |
| Fuel | the same | drain tap open, bowl clear: `Water.DrainFuel` l/s |

`OilLeakShare` and `CoolantLeakShare` (Sim/Vehicle/EngineModel.h) are the very functions `StepSystems`
takes off her levels with, so what drips is what she loses (SimTest/Leak checks it on four kinds to 3 %).
The sim has no gearbox oil or brake fluid, so neither leaks. A fault-free truck drips nothing.

Anything else spilt (a drained sump with no tub under it, a tub poured out on the floor) lands through
`UDILeakSubsystem::HostSpill(World, From, Litres, Fluid, Ignore)` and joins the same puddles.

## How it works

- **Sim/Leak/Puddles.h** (plain C++): the fluids' looks (`Data/Leaks/leaks.json`), `PuddleField`: a spill
  joins the nearest puddle of the same fluid within its radius (else a new one; the smallest goes past
  `most`), a puddle's radius is its volume spread `depth` thick (to `maxRadius`), and it soaks in and
  dries at `soak` litres a square metre a second (`softSoak` times that on earth; rain slows it).
- **Sim/Leak/Drips.h**: `RatesOf`, drops a second (`rate / dropMl`, at most `drops.max`, then bigger
  drops: a run), `DripSource`: a bead swells where it leaks, lets go and falls with her speed.
- **Leak/DILeakSubsystem** (Unreal, every machine): the host reads every truck's rates, gathers what
  drips a drop at a time and lands it straight below (traced to WorldStatic/WorldDynamic, passing through
  her), carried on by her speed; sends the puddles and the rates on **ADILeakState** (always relevant,
  4 Hz, a puddle re-sent as it dries only once it changes by a few per cent). Every machine draws from
  that: puddles as flattened discs (with a lobe so they aren't perfect ellipses), drops and beads as
  small spheres, one instanced mesh per fluid for each (8 draws in all, no shadows, drops only within
  40 m, puddles culled at 90 m). Materials: `M_DIVehicle_BlackMetal` for oil and `M_DIVehicle_Glass`
  for the see-through fluids (DIShapeLook), so no new assets.
- **No z-fighting:** each fluid is drawn at its own height above the ground (`liftCm`: 0.30, 0.45, 0.60,
  0.75 cm, discs 0.2 cm thick), so overlapping puddles of different fluids never share a plane; two of
  the same fluid share a material and colour, so where they overlap nothing flickers. SimTest/Leak checks
  the heights stay apart.
- **Saved:** section `leaks` of the save (one puddle a line).
- **Log:** "DI LEAK:" every 30 s while there are puddles.

## Tests

- `SimTest/Leak` (CI): rates against the levels falling, running and hot faster, the drain tap, drops,
  puddles growing, trails, merging, drying, the cap, a save's puddles back, and five minutes standing in
  the shed making one puddle under her engine.
- `-DILeakTest` (`Tools/leak_test.ps1`, PC): a Ranger stood in front of the player, her sump plug and
  radiator set leaking; after 25 s: `leak:rates`, `leak:drops`, `leak:oil` (puddle under her engine),
  `leak:coolant` (under her nose), `leak:apart`, `leak:perf` (under 1 ms a frame against before), then
  "DI TEST PASS leak" and it quits.

Help topic: `Data/Help/Topics/leaks.md`.

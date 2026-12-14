# Starting by feel: pumping, flooding and the cold diesel (engine plan E5, 14 Dec 2026)

Sim: `Source/DeadIron/Sim/Vehicle/Starting.inl`, numbers `engine.ignition.pump` and `engine.coldThrottle` in
`Data/Sim/Vehicles/<kind>.json` (defaults in `VehicleSpec.h`). Tests: `SimTest/Clutch/clutch_test.cpp`.

## Petrol (the Scout)

One hidden number, `Systems.Wet`: the fuel standing in her cylinders and manifold, against what she needs
(`needCold` cold, `needWarm` warm).

- Each stroke of the pedal down squirts `shot`; holding it while cranking adds `hold` a second.
- Cranking draws fuel (`draw`, `chokeDraw` with the choke out) and burns it off (`burn`), both at the speed she turns.
- Standing, it evaporates over `evap` s.
- Under `lean` x need she is too thin: she has to turn far faster to catch (as cold with the choke in used to be).
- Over `flood` x need she is FLOODED: no fire at all, and it burns off only slowly (`floodBurn`). Cleared by cranking
  with the foot right OFF the pedal (the person, 12 Dec 2026); touching the pedal sets her back. The battery pays.
- Caught on the wet side: rough, with a puff of black smoke (`EvRichCatch`, `ExhaustSmoke`).
- With the choke out she starts exactly as before (the choke is the old way, the pedal the new). A warm Scout starts on
  the starter alone; cold, two or three pumps or the choke.

## Diesel

No flooding. Cranked cold with the pedal partly down (up to `coldThrottle.upto`), she fires sooner (`help`); more than
`roughAbove` and she catches rough and hunting until warm (`rough`).

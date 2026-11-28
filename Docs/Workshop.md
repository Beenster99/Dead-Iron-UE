# The workshop: taking trucks apart, blasting, priming and painting

Owner: the "Teardown and paint" thread (plan Stages 4 and 5). Folders: `Source/DeadIron/Sim/Workshop/`
(plain C++, tested in `SimTest/Workshop`), `Source/DeadIron/Workshop/` (Unreal), `Tools/ue_build_workshop.py`,
`Data/Sounds/Workshop/`.

## Where the rules come from

- **Taking apart and putting back** is Dead Iron's own parts register (`src/sim/parts.ts` at 64766a9),
  run on the Vehicles thread's export of it (`Data/Vehicles/<kind>/vehicle.json`, the `part` entries):
  bolts for the spanner, screws for the screwdriver, a few parts by hand; `under` (parts over it, in its
  way) and `on` (what it hangs on: a door on her cab side, a wing on its inner wing); parts got at only
  with her bonnet open (the Drover's cab tips instead); a road wheel only with its corner jacked clear
  (carrying under 200 N); nothing over 150 kg by hand (the engine and gearbox go on a crane's hook). A
  part goes back on loose, every bolt out, to be turned back in. Bolts take 1.5 s each on a sound truck,
  2 s on a wreck.
- **Paint** is Torque Shed's paint job (torque-shed-ue `Shed/TorqueBuildSubsystem`: Paint, Prime, Coat,
  their checks, quality, primer and lacquer bonuses, `FinishLook`; the 16 spray colours and five
  finishes; clear and satin lacquer, black and silver engine enamel).
- **How a coat lands as you spray** is Torque Shed's spray mini game (`Shed/TorqueSprayJob`): the part's
  surface as points, a voxel mask of coats per facing, the fan's sweet spot, runs when too close or too
  slow, dry spray when too far, done at 90 % covered. Here it is plain C++ (`Coverage`) so the spray can,
  the spray gun and the sandblaster share it.
- **Sandblasting is new** (Torque Shed has only a blast cabinet model). It uses the same coverage with
  the blaster's nozzle (`Tool::Blaster`: works 20 to 60 cm off, slow); a full film is the old paint and
  rust off; "runs" is grit held too long in one spot (pitting, thin metal warped). A blast takes
  everything back to steel; how clean it comes out sets how much rust is left in the pits (all of it off
  above 0.9). Bare steel left unprimed starts to flash-rust after 20 minutes. Primer over a good blast
  keys better (up to +0.1). Paint and primer won't go on above 0.2 rust: blast it first.

## Multiplayer

The host owns every truck's teardown (`Teardown`: TruckState.Gone, bolts out, panels open, jacks) and
every part's finish. Clients send what their hands do; the host checks it with the same rules and
replicates the result. A spray or blast job runs on the sprayer's own machine (as in Torque Shed), drawn
there as it goes; when it's done the score goes to the host, which applies the coat and every machine
redraws the part.

## Z-fighting

Rust, bare steel, primer and paint are all one material on the part's own paint slots, never layers of
geometry. The wet coat while spraying is an overlay material on the same mesh (Torque Shed's
`M_SprayCoat`), drawn only on the sprayer's machine for the length of the job.

## Tests

`SimTest/Workshop/workshop_test.cpp`: every kind's register reads; the Ranger's door, cab side, wings,
engine and wheel go by the rules above; **every kind strips to her frame and goes back together**; the
finish rules; spraying and blasting a test plate (good passes cover, close and slow runs or pits, far
lands dry); a real part's mesh (the Ranger's door) read from its .glb and set up for a spray job.

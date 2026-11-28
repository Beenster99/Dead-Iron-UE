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

## The Unreal side (Source/DeadIron/Workshop)

| File | What it is |
|---|---|
| `DIWorkshopSubsystem` | The host gives every truck a `UDITeardownComponent` and every player on foot a `UDIWorkshopHands` as they arrive (both replicate), and stands the engine crane where the shed's noticeboard orders it (`SpawnCrane`; Docs/Shed.md "The noticeboard"). Console: `DI.Crane`, `DI.TruckAge <0..1>`. |
| `DITeardownComponent` | One truck's teardown and paint: the rules (host), replicated as lists (parts gone, bolts out, panels open, cab up, jacks, finishes, wheels free); every machine rebuilds the rules from them to say why not. Hides parts that are off (`ADITruck::ShowPart`), swings hinged panels, draws jacks and every part's paint. Writes `TruckState.Gone`, `MassOff`, each wheel's `Jack` and the `FrameJacks` into her sim. Jacking places from `Sim/Vehicle/JackPlaces.h`: each axle end (inboard of the tyre, its wheel's number), each axle's middle, each sill behind the front wheel and ahead of the back one; a jack is drawn as the trolley jack's model with a ram up to her. |
| `DILoosePart` | A part off a truck: carried, lying (Unreal physics on the host, replicated movement), or on the crane's hook. Keeps its own finish, so it can be worked off the truck. |
| `DIEngineCrane` | The folding hydraulic engine crane on swivel castors (Docs/Crane.md): pushed by its handle, its boom pumped up a stroke at a time and let down by the release button, its tackle hooking a part's lifting eye. |
| `DIWorkshopHands` | The tools in hand and what they do (keys below), the on-screen prompt, server calls the host checks for distance, sounds. |
| `DISprayJob` | A spray or blast job on the sprayer's machine: `Coverage` on the part's paintable triangles, the coat drawn going on with `M_SprayCoat` as an overlay, the score sent to the host. |
| `DIPartShapes` | Each kind's register and each part's triangles from its .glb (the truck's part meshes have no collision, so pointing is done against these). |
| `DIWorkshopLook` | Each paint slot gets an instance of `M_DIVehiclePaint` with the part's look. |

Keys on foot (the tool in hand is the kit's hot bar, Docs/Kit.md): **1** hands, **2** spanner, **3** screwdriver, **4** jack, **8** sandblaster, **9** primer
gun, **0** spray gun. **Left mouse** (hold) uses it: take off, pick up, put on, undo a bolt, pump a jack
up, spray. **Right mouse** (hold) the other way: a bolt in, the jack down. **E** opens or shuts a panel,
tips a cab, sets or takes away a jack, takes or lets go of the crane, and finishes a spray job that's
good enough (90 %; it finishes itself at 99.5 %). **G** puts down what you carry. Spray gun: **Z X**
colour, **B** finish, **N** a coat instead. With the spanner or screwdriver in hand, every bolt or screw
within 3.5 m that it can turn now and that is in sight is ringed on screen: green to undo, amber to do
back up (`Teardown::Workable`, tested in SimTest/Workshop). With the crane: **Left mouse** pumps it up, **Right mouse** lets it down, **H** hooks or unhooks (Docs/Crane.md).

The editor script `Tools/ue_build_workshop.py` builds `M_DIVehiclePaint` and `M_SprayCoat` in
`/Game/Workshop/Materials`, gives every `/Game/Vehicles` part mesh a simple collision (run it after the
vehicles' import), and imports the sounds into `/Game/Workshop/Sounds`. Without it the game runs but
parts show as imported, the coat doesn't show going on, and loose parts have no collision of their own to land on.

## Z-fighting

Rust, bare steel, primer and paint are all one material on the part's own paint slots, never layers of
geometry. The wet coat while spraying is an overlay material on the same mesh (Torque Shed's
`M_SprayCoat`), drawn only on the sprayer's machine for the length of the job.

## Tests

`SimTest/Workshop/workshop_test.cpp`: every kind's register reads; the Ranger's door, cab side, wings,
engine and wheel go by the rules above; **every kind strips to her frame and goes back together**; the
finish rules; spraying and blasting a test plate (good passes cover, close and slow runs or pits, far
lands dry); a real part's mesh (the Ranger's door) read from its .glb and set up for a spray job.

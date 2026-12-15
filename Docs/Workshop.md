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
  the blaster's nozzle (`Tool::Blaster`); a full film is the old paint and rust off. Since 0.5.2 it has no
  mini game (the person: "remove mini game for sandblasting (I dont want a proximity readout)"): its
  `bEven` tool cuts at the same rate from close in to the edge of its reach (about 1.8 m since 1 Dec 2026, FarScale 0.8; was a metre), never lands
  dry and never pits; there is no gauge and the prompt only says how much is bare. A blast takes
  everything back to steel; how clean it comes out sets how much rust is left in the pits (all of it off
  above 0.9). Bare steel left unprimed starts to flash-rust after 20 minutes. Primer over a good blast
  keys better (up to +0.1). Paint and primer won't go on above 0.2 rust: blast it first.

## Multiplayer

The host owns every truck's teardown (`Teardown`: TruckState.Gone, bolts out, panels open, jacks) and
every part's finish. Clients send what their hands do; the host checks it with the same rules and
replicates the result. A spray or blast job runs on the sprayer's own machine (as in Torque Shed), drawn
there as it goes; when it's done the score goes to the host, which applies the coat and every machine
redraws the part.

## Running gear (Dead Iron UE's own: Shed Shop stage SP1)

Dead Iron's axles, springs and propeller shafts never come off. Here they do, by the same rules as any
part, from what `Tools/vehicles/running_gear.py` writes into each kind's `vehicle.json` (Docs/VEHICLES.md):

- a **wheel** hangs `on` its axle, so both wheels come off before the axle and go back after it;
- a **propeller shaft** (eight flange bolts) hangs `on` the axle it drives;
- an **axle** (eight U-bolt nuts) hangs `on` its two springs; one over 150 kg has an `eye` for the crane;
- a **spring** (a pin at each eye) comes off once its axle is off it.

The truck sim reads the shafts (`Sim/Vehicle/Truck.cpp`): `shaft0` gone, her front axle is never driven;
`shaft1` gone, her rear wheels are not, and she drives on her front axle alone if it is engaged; both
gone, the engine turns nothing. A corner with its wheel off stands as before (on its drum, or the jack)
whether or not its axle is still under her. Her fan, the Sixty's axles and the Thane's tracks are not
parts yet (her tracks drive: Docs/Tracks.md; their faults have no hands to mend them yet). Checks: SimTest/Workshop "Ranger: her running gear", SimTest/Vehicle "A propeller shaft off
her drives nothing at its end".

## The engine's fittings (Dead Iron UE's own: Shed Shop stages SP2 and SP3)

Dead Iron draws an injection pump, a lift pump, a fuel filter and a dynamo or alternator on each engine, and
its catalogue has a slot for each, but they are pieces of two big meshes (the `engine` part and her `fixed`
frame). `Tools/vehicles/ancillaries.py` cuts each out as a part of its own, named by its slot: `injection`,
`fuelPump`, `fuelFilter`, `charging`, and makes her `fan` a part (Docs/VEHICLES.md). Each hangs `on` her
engine and is under her bonnet, so by the rules there already are: they come off first (the engine's mounts
are not got at, nor is it lifted, with any still on) and go back once it is in. The Colossus has no lift pump
or dynamo drawn, so none to take off; the Thane's engine is not a part.

The truck sim reads them (`Sim/Vehicle/Engine.cpp`): `injection`, `fuelPump` or `fuelFilter` gone, her fuel
line is open and empty (`Primed` 0): she stops, and is bled and primed when the part is back; `charging`
gone, nothing charges her batteries; `fan` gone, only the road's air cools her. The fix prompts say which
part is off (`DIFixComponent::Reachable`). Weights and prices are Dead Iron's catalogue's
(`Data/Shop/prices.json`). Checks: SimTest/Workshop (her fittings in the engine's way; every part's model of
every kind reads), SimTest/Vehicle "Her engine's fittings off her", SimTest/Shop.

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

Keys on foot (the tool in hand is the kit's hot bar, Docs/Kit.md): **1** hands, **2** torque wrench (the kit's `spanner`), **3** screwdriver, **4** jack, **8** sandblaster, **9** primer
gun, **0** spray gun. **Left mouse** uses it: a click takes off or picks up (and the next click puts down), puts on; held, it
undoes a bolt, pumps a jack up, sprays. A hinged panel (door, bonnet, boot lid) opens and shuts on a click
while its fixings are in; once they're out, a click lifts it off into your hands and E opens and shuts it. **Right mouse** (hold) the other way: a bolt in, the jack down. **E** opens or shuts a panel,
tips a cab, sets or takes away a jack, takes or lets go of the crane, and finishes a spray job that's
good enough (90 % of the job; the part finishes itself at 90 % of its map when blasting, 80 % priming or painting). **Left mouse** away from her, or **G**, puts down what you carry at the square. Spray gun: **, .** (comma and full stop; LB + D-pad left / right on a pad)
colour, **B** finish, **N** a coat instead. With the torque wrench or screwdriver in hand, every bolt or screw
within 3.5 m that it can turn now and that is in sight is ringed on screen: green to undo, amber to do
back up, red in but slack (`Teardown::Workable`, tested in SimTest/Workshop). The torque wrench's **mouse
wheel** (D-pad right / left) sets its torque ("Torque" below). With the crane: the **mouse wheel** up pumps it, down (or **Right mouse**) lets it down, a **Left mouse** click on the hook hooks or unhooks (or **H**), a click anywhere else lets go (Docs/Crane.md).

The editor script `Tools/ue_build_workshop.py` builds `M_DIVehiclePaint` and `M_SprayCoat` in
`/Game/Workshop/Materials`, gives every `/Game/Vehicles` part mesh a simple collision (run it after the
vehicles' import), and imports the sounds into `/Game/Workshop/Sounds`. Without it the game runs but
parts show as imported, the coat doesn't show going on, and loose parts have no collision of their own to land on.

## Work that stays (the work map)

What the sandblaster, primer gun and spray gun leave behind stays on the part where it was done, for
everyone, after the tool is put down. Sim/Workshop/WorkMap keeps each part's paintable surface as
points (its .glb paint triangles, SampleTriangles about 2 cm apart since the clip-style rework (3 before),
coarser on a big part to stay under 9000: the same points on every machine), each with three amounts 0..255: Bare, Primer and Paint. A
blast raises Bare and cuts primer and paint back where it lands; primer covers paint; paint goes over
all, in the colour sprayed last.

- The sprayer's FDISprayJob is set up on those same points (Coverage::SourceOf maps its surface points
  back to them) and sends what it laid since last time, a few times a second and when it stops
  (TakeWork, UDIWorkshopHands::ServerWork, at most 1024 points a call).
- The host lays it on the part's map (FDIWorkMaps::HostLay) and puts the touched 512-point chunks
  (1536 bytes each) in replicated arrays (FDIWorkChunk, FDIWorkPaint) on UDITeardownComponent (her
  parts and shell) or ADILoosePart. Chunks move with a part when it comes off and goes back on.
- When eight tenths of a part shows the work on top (a blast, primer or paint: `AutoDoneShare` in Sim/Workshop/Finish.h, the person 1 Dec 2026), the host finishes the part as a whole. A pass finished at its mark scores as whole (`AutoDoneQuality`: a blast leaves no rust; a primer or paint coat keeps only what its runs and dry spray cost it) and the host fills the rest of its work map done
  (UDIWorkshopHands::HostFinishJob, also the path for the sprayer's E): once per job until other
  work is laid on it, or the weather changes it.
- Every machine lays the chunks into its own maps and draws them (WorkAtlas: up to 64 cubes a side,
  slices side by side in one BGRA texture). M_DIVehiclePaint reads it (WorkMask, WorkOrigin, WorkDims,
  WorkAtlas, WorkVoxel, WorkOn, PaintColor, PaintRough, PaintMetal, BareColor, PrimerColor) and sets
  bareHere, primedHere and paintedHere (0..1 a pixel) for the rust drawing.
- Saving: nothing in the game saves trucks yet; when trucks are saved, a part's chunks are what to save.

## Carrying (as Torque Shed)

Carrying a part, an orange square on the floor shows where it goes down (its mesh's box, turned the
way you face, with a notch on its far side): arm's length plus a reach the mouse wheel (AdjustUp /
AdjustDown; D-pad right / left) moves 25 cm a click between -15 and 300 cm, or where you look down at
the floor near you, short of walls (two traces, low and at waist height). Red when a box test there
hits something (her body, another part, someone). Left mouse (unless it fits the part to a truck or hangs it
on a hook) or G (Drop; LB + A) puts it down at the square; G on a red square puts it down in front of you.
The square is every held thing's (`Gear/DICarryPlace`, Docs/Gear.md). The host checks the spot is within reach and puts the part's box bottom there (ADILoosePart::HostPutDown).

One click, one thing: the click that picks a part up (or takes it off her) is never also the click that
puts it down. On the host the pick-up happens in the same frame as the click, so the put-down only
counts for a part that was already in hand before the click (0.5.0: a wing went straight back down at
your feet). The hands-off check: `Source/DeadIron/Workshop/DIPartCarryTest.*` with
`Tools/part_carry_test.ps1 -Editor <UnrealEditor.exe>` (or `-Game <exe>`), Yard, under a minute: a
Ranger's rear wing laid loose, one click picks it up and it stays in hand, the square and the wheel, a
second click puts it down at the square (`DI TEST PASS partcarry`).

## Torque (the digital torque wrench)

The person asked on 30 Nov 2026 for the hot bar's wrench to become a digital torque wrench, from their
pictures: adjustable up and down, beeping at the right torque. Its model is Tools/tools (Docs/Tools.md);
the kit id stays `spanner` (saves, the shop, the fix hands and the tests all name it), named "Torque
wrench".

- **The rules** (plain C++, SimTest/Workshop `TorqueTests`): `Sim/Workshop/TorqueWrench.h` is the wrench:
  a target from 10 to 650 Nm, 5 Nm a notch to 100 then 10, starting at 50; a pull's reading climbs with
  the square of how far through the bolt's time it is (running down, then biting); it beeps once on
  reaching the target; one LED a strip at a quarter, two at half, three at three quarters (green), four
  at the target (the fourth red). `SpecTorque(Place)` in PartsRegister is what a place's bolts want: wheel
  nuts by their size (below), a crane-lifted part's (engine, gearbox) 120, 40 kg and over 90, 10 kg and over 50, else 25;
  screws and parts held by hand none. `Teardown::TurnBolt(..., Nm)` done up with the wrench short of
  `TorqueShort` (0.9) of it leaves the bolt in but **slack** (`Teardown::Slack`, a bit a bolt as
  `Unbolted`); `Teardown::Tighten` pulls a slack bolt up. A slack bolt counts in `AnyLoose` (it rattles),
  shows red in the bolt rings (`BoltMark::bSlack`) and is replicated in `FDIBoltsOut::Slack`. Over-tight
  does no harm (the person's earlier ask for repair work: work only ever makes her better).
- **The hands** (`UDIWorkshopHands`, owner's machine): the wheel (`AdjustUp` / `AdjustDown`, so the Key
  bindings page and the pad's D-pad right / left already carry it) sets the target while the wrench is in
  hand. Holding **Right mouse** on a bolt that's out runs it in as before; the reading follows, and at the
  target it beeps (`torque_beep_0`, heard at once by the owner and sent on by the host to the others) and
  `ServerTurnBolt` carries the target to the host. While it works a bolt (in or out) the ratchet clicks
  (`RatchetTick`: Dead Iron's ratchet_A recordings, every 0.13 s running down to 0.32 s at the target,
  louder and lower as it bites; the owner's machine). The beep plays in the owner's ears (2D, 1.4x). The
  aimed bolt's ring has what it wants written beside it ("50 Nm", "(slack)"). On a slack bolt, **Right mouse** held for 0.6 s pulls it
  up to the target (`ServerTighten`). The prompt names what the bolt wants and what the wrench is set to.
- **The LCD**: the model's glass is blank; `ShowWrench` draws the reading (or the target) and "SET .. Nm"
  as text at its `Lcd` socket and the lit LEDs as bars at `LedL` and `LedR` (the sockets come from
  `tools.json` through `ue_import_tools.py`). Without those sockets (an old import) the wrench still works
  and the prompt carries the numbers.
- **The beep**: `Data/Sounds/Workshop/torque_beep_0.wav`, made by `Tools/workshop/make_torque_sounds.py`
  (two piezo pips, synthesised). The sound check loads it (`ADISoundCheck::Required`).
- **Check on the PC**: `Tools/torque_test.ps1` (`-DITorqueTest`, Estate): key 2 puts it in hand with its
  LCD drawn at 50; three wheel notches up and one down make 60; a Ranger in the bay with a bolt out; held
  at half its torque it climbs, lights four LEDs, beeps and leaves the bolt slack; set to its torque and
  held again it beeps and the bolt is done.

## Blasting, priming and painting like the clip (anywhere in the shed)

The person, 1 Dec 2026, with a clip of a restoration game (`/mnt/project-files/Reshine ... .mp4`): "can you
create this sort of experience for sandblasting, priming and painting? To replace the one we have. We should
be able to do this from anywhere in the shed", and the blast and paint rooms "can go". In the clip a rusty
part floats at eye level and is turned freely, and the stream strips it exactly where it lands, in
soft-edged strokes.

- **Held up to work on.** Carrying a loose part, the kit lets the sandblaster, primer gun and spray gun out
  with it (`UDIKitComponent::SetHandsBusy`'s Tools; **8**, **9**, **0**), and the part comes up in front of
  the eyes (`UDIWorkshopHands::WorkHolding`, `ShowHold`; the maths in `Sim/Workshop/HoldPose.h`, tested):
  its box middle 10 cm under the eye, its broadest face to you, its near face about 38 cm off (55 .. 150 cm).
  **Right mouse** held and the mouse (or the pad's right stick) turns it about your up and right
  (`TurnHeld`; look input is ignored meanwhile); the **mouse wheel** brings it nearer or further. The hold
  faces where you faced when you held it up (`DragYaw`). **The work cursor** (`WorkCursor`, the numbers in
  `HoldPose`, tested): held up, the view eases onto the part's middle and stays there; the mouse (or the
  pad's right stick) moves a ring about the screen instead of turning the view, and the jet goes where it
  points (`LookAlong` turns the aim by `CursorYaw`/`CursorPitch`; `UI/DIHUD` draws the ring in place of the
  dot). Pushed past 80 % of the way to the screen's edge, what goes past turns the view, and turning more
  than 40 degrees away brings the part round with you. The gun in hand moves 7 cm lower and further right
  and turns most of the cursor's way (`UDIKitComponent::SetViewPose`), the nozzle with it
  (`UDISprayFxSubsystem::NozzleOf`); the others see the jet go where the cursor is (`HoldCursorRep`). **1** puts the gun away (carried again),
  1 again lets go; **G** puts it down; left mouse sprays and never puts it down. Every machine draws it:
  the holder's machine sends the turn, distance and yaw ten times a second (`ServerHoldPose`), the others
  ease to them (`HoldTurnRep`, `HoldDistRep`, `HoldYawRep`, not back to the holder), and each sets the
  part's place in the holder's hands (`ADILoosePart::SetHeldPose`).
- **One stroke system.** The primer and spray guns have the blaster's way now (`Tool::Sprayer()`, `bEven`):
  a soft-edged fan, no sweet spot, no runs, no dry spray; each pass builds the coat. There is no gauge;
  the prompt says only how far it has got. A part finishes itself at 90 % blasted (0.13.0, the person) and 80 % primed or painted.
- **Finer.** Work map points 2 cm apart (up to 9000 a part), the job's cubes 1.5 cm (up to 64 a side),
  the drawn work map up to 64 cubes a side.
- **Big parts in place.** Her shell, a cab, a frame, a part still on her or too heavy to lift: the same
  gun on it where it stands, as before.
- **The jets** (`Workshop/DISprayFx`, every machine): every firing tool's grit, dust, droplets and mist
  drawn by `Jet/ADIJetFx` (Sim/Jet), meeting the sprayer's own hit on the part, or a trace elsewhere.
- **What comes off piles up** (`Sim/Jet/Pile`, drawn by `Workshop/DISprayFx`, `/Game/Rooms/M_JetPile` from
  `Tools/jet/ue_jet.py`): every grit streak that meets the work drops spent grit and the rust it took off
  under it on the floor, and every paint droplet a little overspray. The floor is gridded in 6 cm squares,
  one heap each, which spill into their neighbours past 4 cm high, so a long blast spreads wide.
  Heaps left alone for 3 minutes go over the next 4. There are never more than 700. They're drawn flat as
  a fine speckle of 2 mm specks: one disc a heap on the engine's plane, on one instanced mesh, overlapping
  its neighbours and thinning to its rim so no grid shows, redrawn 4 times a second while they change.
  (0.9.0 drew coin-sized domes full of holes; SimTest/Jet now checks the speck size. Only a jet on the work (the
  job's own hit, or a trace that meets a part or a truck) drops anything, and it lands on the world's
  static ground under the hit (`GroundUnder`: facing up, never a pawn, part or truck), so nothing is left
  hanging when the truck drives off and nothing is strewn over the bays (0.9.0 did both). Each landing lies on the ground at its own square (`Pile::GroundAt`), so grit scattered under a bench or past a step lies on the floor there; a probe that starts inside a bench or shelf over the spot doesn't count as ground (0.10.0's check failed on that). DIBlasterTest checks
  every heap lies on the ground within 1.5 m of the part.) They're cosmetic: every
  machine heaps its own and nothing is saved. SimTest/Jet tests it, and DIBlasterTest checks that a blast
  leaves a drawn pile.
- **Richer layers in `M_DIVehiclePaint`** (`Tools/ue_build_workshop.py`): a blast's feathered edge scours
  the old paint pale; lightly blasted steel keeps rust in its pits until the blast has gone over it enough;
  a first light pass of primer or paint is a speckled mist; and paint laid on thickest is a touch deeper.
  The wet gloss while you spray is `M_SprayCoat`'s.
- **The rooms went**: Sim/Rooms (but its Jet, now Sim/Jet), Rooms/ (but DIJetFx, now Jet/), Tools/rooms,
  Data/Rooms, their two upgrades and their models, their help topic and `rooms_test.ps1`; the booth's
  finish (`Job.bBooth`) with them. The barn's back wall is whole again and the estate's obstacles behind
  it are gone. The jets' materials stay at `/Game/Rooms` (`Tools/jet/ue_jet.py`).

### The look, a millimetre at a time (the hero pass)

The person, later on 1 Dec 2026, after 0.9.0: "why did you build me a really simple, messy version of it
with no attention to detail, no fine spray, dust buildup, beautiful surface being revealed". So the look
was redone part first (a Ranger's rear wing, the one the blaster check works), to be compared side by side
with the clip before it goes to every part:

- **Real surfaces** (`Tools/workshop/make_surfaces.py`, numpy, deterministic and tileable, written to
  `Data/Workshop/Surfaces`, imported to `/Game/Workshop/Surfaces` by `Tools/ue_build_workshop.py`; `--check`
  in CI): old rust in oranges, ochres and browns with raised scale, near-black pits and the old green-grey
  paint where it is thin; where old paint has flaked; blasted steel's fine matt peen with a sparkle where
  the grit cut cleanest; and the pits rust left in the steel. `M_DIVehiclePaint` lays them on a part
  triplanar in its own frame (rust every 30 cm, the grain every 6 cm), with their relief in its normal.
- **A fine work mask** (`Sim/Workshop/FinePaint`, tested in SimTest/Workshop; `Workshop/DIWorkPaint` on
  the GPU): a part being worked gets a render target over its own unwrap (UV channel 3, made on import by
  `Tools/vehicles/ue_import_vehicles.py`, with a CPU copy of the mesh kept), about a millimetre a texel,
  at most 2048 square: r bare, g primer, b paint. The part's triangles are laid flat once on a worker
  thread (`UvRaster`: the point and normal under each texel, grown 4 texels past each chart's edge so no
  seam shows); then each frame a jet is on it, `M_WorkBrush` adds that frame's spot: a Gaussian across the
  jet, its width growing with distance (the blaster's cone 0.07, a 10 cm spot at 70 cm; the guns' 0.16),
  only on faces towards the nozzle, grainy at its edge. The blast cuts to steel and strips primer and paint
  twice as fast; primer and paint build up pass by pass. SimTest checks the material's numbers match.
  The 2 cm work map stays the rules (what is done, the 80 %, what is saved and sent); the mask is only how
  it looks. Every machine paints its own from the replicated firing, aim and what the jet is on
  (`UDIWorkshopHands::JetOn`, `JetPart`); it starts from the work map when a part is first brushed and
  takes a whole layer all over when the map fills (`FDIWorkDraw::bFull`), so a part finished at 80 % shows
  done on every texel. Three parts at most have one; one left alone 5 minutes lets it go.
- **A finer jet** (`Sim/Jet`, `Jet/DIJetFx`): grit a millimetre across, droplets finer, the dust and mist
  that come off as many small soft wisps thinning into a haze (SimTest/Jet checks none grows past about
  30 cm: "not great globs"), and the stream itself a soft, churning translucent cone from the nozzle to
  the work (`/Game/Rooms/M_JetCone`, `Tools/jet/ue_jet.py`).
- **Dust that builds up**: under the pile's specks a soft film of the finest dust (`M_JetDust`, the same
  discs a little wider), as thick as the heap. Both work out their soft rim in the world from each disc's
  middle and radius (custom data 4..6), not from the plane's UVs, which drew build 21's dust as squares.
- **Bright steel as it is blasted**: blasted steel is a light matt grey (`BareLook`: metallic 0.4), and
  steel just blasted mid-job shows no old rust over it (the part's `BloomCut` is its rust as a whole until
  the blast finishes; only flash rust shows on bare steel, once the whole part is bare).
- **Framed close** while a part is held up (`UDIWorkshopHands::FrameHold`, the numbers in `HoldPose`): the
  view narrows from 90 to 70 degrees and focuses on the part's near face with a shallow depth of field, so
  the shed goes soft behind it, eased in and out over a third of a second.
- **Checked by eye against the clip**: `Tools/blaster_test.ps1 -Solo -Shots <folder>` screenshots the wing
  rusty, being blasted, half done, blasted, primed and painted, and the grit on the floor;
  `Tools/workshop/compare_shots.py` puts each beside the clip's frame at the same stage. The blaster check
  also checks each finished job shows on every texel of the wing's mask (fine-blast, fine-prime,
  fine-paint).

## Z-fighting

Rust, bare steel, primer and paint are all one material on the part's own paint slots, never layers of
geometry. The wet coat while spraying is an overlay material on the same mesh (Torque Shed's
`M_SprayCoat`), drawn only on the sprayer's machine for the length of the job.
On a part with a fine work mask the overlay is hidden for blasting, priming and painting alike: the mask
draws the work, and the overlay's coarser coat only drew a glossy, silvery halo past its edge (0.16.0
feedback). Primer's overlay is never wet-glossy (it dries dead matt).

## Tests

`SimTest/Workshop/workshop_test.cpp`: every kind's register reads; the Ranger's door, cab side, wings,
engine and wheel go by the rules above; **every kind strips to her frame and goes back together**; the
finish rules; spraying a test plate (good passes cover, close and slow runs, far lands dry) and blasting
one (the same cut close in and further off, no pitting, nothing dry, nothing past its reach); priming and
painting it stroke by stroke (no sweet spot, no runs, each pass builds, soft at a stroke's edges, only where
pointed); holding a part up (its face to you, its middle at the hold point however turned, turning about
your axes, the wheel's reach, looking about leaves it put); a real part's mesh (the Ranger's door) read
from its .glb and set up for a spray job.

In the game, `Tools/blaster_test.ps1` (`-DIBlasterTest`, `Workshop/DIBlasterTest.h`) runs a host and a
guest on one PC: each takes the blaster (8) to a wing, blasts, lets go, blasts and puts it away (1) with
the button down; each checks its own jet stops and its loop goes quiet, and watches the other's as it
sees it (never on more than 4 s, silent once stopped). 0.5.2's bug: the jet only stopped when the
blaster's own code saw the button come up, so a tool switched away, a menu opened or another area's look
with the button down left it going for everyone, its loop sounding for good. Now `UDIWorkshopHands::Local`
stops it any frame no spray tool worked it, `SetTool` stops it, the host stops one left going with no
spray tool in hand, and `Firing` isn't replicated back to its owner (`COND_SkipOwner`). The loop is
attenuated (full to 4 m, gone by 30 m).

Since the clip-style rework the same check goes on (each player, wherever they stand): picks the wing up,
takes the blaster out with it (8: held up in front of the eyes), turns it 90 degrees, looks 20 degrees
across (the wing stays put), blasts it all over with the work cursor (the view stays on it), turning it round, until it finishes itself at 90 %
(60 fps or better when alone), then primes it (9) and paints it (0) the same way, puts the gun away (1:
carried again, not dropped) and puts it down (G). The host also fails unless it saw the guest's wing held
up in front of the guest.

## Wheel nuts

Each wheel's studs (its place's `bolts`) carry a nut, `/Game/Workshop/SM_WheelNut`
(`Tools/workshop/make_wheel_nut.py` writes `Data/Workshop/WheelNut/wheel_nut.glb`, a flanged 27 mm hex
nut; `Tools/ue_build_workshop.py` imports it). `UDITeardownComponent::ShowNuts` draws one instance on
every stud whose bolt isn't out, on an instanced mesh attached to the wheel (it turns with it), out along
the axle; one undone with the spanner comes off, done up it goes back on. Every machine, from the
replicated bolt lists. The part carry check's `nuts` step counts them.

Their size and torque (1 Dec 2026, the person: "please add bolts for all of the wheels", after 0.7.1's
Wayfarer showed studs but no nuts) go by the wheel's stud circle, as real wheels do: `WheelNuts` in
`Sim/Workshop/PartsRegister.h` (`WheelNutOf`, `StudCircle`):

| Stud circle radius | Thread | Nut | Torque | Wheels |
|---|---|---|---|---|
| up to 65 mm | M12 x 1.5 | 21 mm | 90 Nm | the box trailer |
| up to 110 mm | M14 x 1.5 | 21 mm | 130 Nm | Scout, Wayfarer |
| up to 150 mm | M20 x 1.5 | 30 mm | 450 Nm | Ranger, Carrier, Surveyor |
| over | M22 x 1.5 | 32 mm | 600 Nm | Drover, Colossus |

The nut model is drawn at its nut's real size. Until then it was scaled to the stud circle, which drew the
Wayfarer's and the Scout's 14 mm across: smaller than the 22 mm stud Dead Iron's wheel model has at each
bolt, so it hid inside it. The torque wrench reaches 650 Nm for the heavy trucks' nuts.

What made the wrench say "The Wheel1: nothing to undo there": a packaged game keeps one spelling for each
FName, the first made, and the engine crane's castor wheels are `Wheel0` to `Wheel3`, so her wheels'
`wheel0` came out as `Wheel0` and the rules (which match ids exactly) found no such part, nor its label.
The editor keeps each FName's own spelling, so no check run there saw it. Every FName id handed to the
rules now goes through `Vehicle/DIPartIds` (`DIPartIds::Std`), which gives the spelling the vehicle.json
files use. The torque check's `wheel` step names her wheel `Wheel0` itself.

`Tools/workshop/wheel_nuts.py --check` (CI, SimTest's workflow): every road wheel of every machine is held
by four or more nuts on one circle, its nuts' torque is in the wrench's range, the nut drawn covers the
wheel model's stud, and no Unreal code hands a part's FName to the rules by its own spelling. The Thane runs
on tracks, and the Sixty's wheels have no models yet (nothing to take off): both are listed, not failed.

## A wheel off and on

The person (0.8.0): "it seems like the wheels can be unbolted but not removed". With the torque wrench in
hand, the click did nothing once a wheel's last nut was out. Only empty hands (key 1) could lift a part off,
and nothing said so, or that the corner had to be jacked clear first. Now, with the wrench or screwdriver in
hand, once every fixing of a part is out, its line says "Left mouse: take off the ..." and a click lifts it
off as empty hands do (`UDIWorkshopHands::UseBolts`). Or the line says what stops it: "Jack that corner up
first", or "Pump the jack higher: her wheel still takes her weight" when it is jacked but not yet clear
(`UDITeardownComponent::TakeOffRefusal`). Carried back, its place glows and a click puts it on with its nuts
out, to be done up with the wrench.

Checks: SimTest's "Wheel nuts" takes every road wheel of every machine off and puts it on again (it stays on
until jacked clear). `Tools/torque_test.ps1` (run by `Tools/release/package.ps1` on every package) plays it
with the player's own keys on a Ranger: `wheel-stays` (all the nuts out, on the floor, the click leaves it on),
`wheel-jack`, `wheel-off` (left mouse with the wrench in hand) and `wheel-on`.

## A ring pointed at wins the click

0.9.0's release check held the right mouse on a Ranger's bed side bolt with the torque wrench, and the bolt
never went in. Another area's hands can claim the look (`UDIKitComponent::ClaimAim`; a service point claims
30 cm ahead of itself so a lever beats the panel around it), and the workshop's hands then stood aside. Now,
with the torque wrench or screwdriver in hand and the line within 8 cm of a fixing's ring on the part it
turns, the fixing wins over any claim no more than 45 cm nearer than the part (`UDIWorkshopHands::FixingWins`).
A claim at 0 (hands busy with something) still wins.

That wasn't all of it: 0.10.0's check, which writes what the player had, showed the look on her body ("The
body: nothing to undo there"), not the bed side. The bed side's bottom bolt sits at its edge, against her
body, and the line looked along it caught her body's skin first on most frames. With the wrench or
screwdriver in hand, a fixing's ring on the line (within 8 cm) at the surface looked at or up to 12 cm
behind it is what is pointed at (`UDITeardownComponent::RingAt`, `UDIWorkshopHands::RingBehind`), so the
ring you see is the one you turn. When torque_test fails at doing a bolt up, it now
writes what the player had: the fixing pointed at, which hands claimed the look and at what distance, and
the line on screen.

## The name over the ring

The person (1 Dec 2026): "when you have wrench in hand and rollover a green highlight circle it should say
what it is right above the circle (remove this info from the tooltip) - this helps with rapid inspection of
items". With the torque wrench or screwdriver on a fixing, its name is written just above its ring, in the
ring's colour (green to undo, amber to do up, red slack): the part's readable label and what holds it,
"Front left wheel: wheel nut", "Driver's door: bolt" (`UDIWorkshopHands::FixingName`, drawn in
`DrawBoltLights`). The line above the hot bar then leaves the name out ("1 of 4 bolts out, 50 Nm   Left
mouse: undo this one"), and the look line at the bottom isn't shown while a fixing is pointed at. The
torque check's `label` and `wheel-label` steps read it.

Fixings the tool would turn but can't yet get a **grey** ring (Sim `Teardown::Blocked`), and the aimed one
has what comes off first written over its name (`Teardown::WhyBlocked`: "Remove the left and right
headlamps first (screwdriver)"). The person (1 Dec 2026): "grille doesnt come off on the kintail
(please check on other vehicles too)": every grille hangs its headlamps (screws) and some a bonnet top, so
with the torque wrench in hand the grille showed no ring at all. SimTest's "Grilles" section takes every
machine's grille or front panel off, with what is in its way first, and checks the grey rings and words.

**Which part first, both ways.** The person (2 Dec 2026): "'remove headlights first' would be more
helpful. Please make sure that the tooltip helps with the sequencing of removing (and adding) parts".
Every refusal that names parts says the step to do first, by name (`Teardown::FirstStep`, used by the
grey ring's label, the empty-hands line, the tool line and the carrying line):
- Taking off, or turning its fixings, with parts in its way: "Remove the left and right headlamps first
  (screwdriver)". A left and right pair is said once.
- Fitting a part whose mount is off: "Fit the grille panel first". Parts over its place still on, an
  upgrade of the same slot, or the one it goes in instead of: "Remove ... first".
- "Open the bonnet first", "Lower the cab first".
SimTest's "Which part first" section checks every machine's every part both ways (taking off with its
way clear, fitting back with its mount off) and that the words never call a truck "her".

## Mirrors

The person (1 Dec 2026): "mirrors should be bolted on" ... "and made as separate parts (3D blender asset
needed)". Dead Iron's mirrors were screwed on, a low box each, and the Colossus had none.
`Tools/vehicles/blender/mirrors.py` (Blender, or `bpy` on Python 3.11) makes each kind's pair in three
styles, fitted where Dead Iron put hers (`PLACES`): **lorry** (Ranger, Carrier, Surveyor, Drover, Colossus:
a tall oblong head on a top and a bottom arm, each ending in a foot plate held by two bolts), **screen**
(Scout: a round head on a cranked arm to a foot on her screen pillar) and **wing** (Wayfarer: a round head
on a stalk from a foot on her front wing). One material per surface tag (paint_frame head and arms,
black_metal feet, raw_steel the glass, silvered). It writes `Data/Vehicles/_mirrors/mirror_<kind>_<L|R>.glb`
and `mirrors.json` (pivots, bolts, `boltOut`, style, what each hangs on).

`Tools/vehicles/mirrors.py` (run by the export after `baked_parts.py`; `--check` in CI) copies them into
each kind's `parts/mirrorL.glb`, `mirrorR.glb` and writes their places (maker `mirrors`, fixing bolts, on the
cab side, pillar or wing, so that comes off only once the mirror is off) and the parts book's `mirror`
family (lorry 4 kg, screen 1.5 kg, wing 1.2 kg) with each kind's `mirrorL`/`mirrorR` slots; the parts book's
doors group already takes `mirror*`. Prices are edited as text so the file keeps its layout, and its members go
before engine_parts' own (each tool's run leaves the other's alone).

A place's `boltOut` (new, Sim `Place::BoltOut`) says which way its bolts' heads face, where the part's
thinnest side would be wrong: a mirror's is fore and aft, but its foot plates' bolts face out of the cab's
side (`DITeardownBolts::SeatsOf`). SimTest's "Mirrors" section takes every cab's mirrors off with the torque
wrench. The new Colossus meshes, and the others' new models, come into Unreal with
`Tools/vehicles/ue_import_vehicles.py` on the PC, as any vehicle part.

## Bolts you can see, and the bolt that falls

The person (30 Nov 2026): "The game doesnt do a great job of highlighting what can be removed - the bolts
need to be easier to see and actually animated as real bolts (like Dead Iron original). When we undo a bolt
it should fall to the ground - the highlighter hoop should be a bit bolder. When we have a part in hand and
walk to the car, when we are in a certain range the location of the part should highlight to indicate to
us that we can click to put it there."

Blasted steel drew black in 0.7.1 (the person's screenshot): fully metallic (1.0) at roughness 0.45, all
its light was reflection, and the shed gave it little to reflect. It is now `BareLook` in
Sim/Workshop/Finish.h, metallic 0.7, roughness 0.6 (a dull toothy grey that keeps some scattered light),
both in `LookOf` and in M_DIVehiclePaint's work map; SimTest/Workshop fails if the material script's
numbers drift from it or if bare steel could go near-black (`DiffuseFloor`).

Which way they turn (the person, 1 Dec 2026: "bolts should go anticlockwise for unscrew and clockwise for
screw up"): every fixing has a right-hand thread, so seen at its head it is undone anticlockwise and done up
clockwise. `Sim/Workshop/Threads.h` has the rule (`EThreadWay`, `TurnAngleUE` for Unreal's left-handed
frame, where a positive turn about an axis pointing at you is clockwise, `TurnAngleRH`, `RingSense`). The
bolt drawn turning (`UDIWorkshopHands::ShowTurn`), its white progress ring (`DrawHoop`'s `Sense`), the filler
caps unscrewing and screwing down (`ADIFillerCap`, `UDIFillerLook`) all take it. SimTest/Workshop checks the
senses from the frames themselves; bolt_test's `turn` and `doup` steps measure the drawn bolt's turn about
its way out (`TurnHeadOut`) and fail it the wrong way round.

As Dead Iron's `view/boltsView.ts` and `app/bolting.ts` (64766a9), with Unreal's lighting and physics:

- **The models**: `Tools/workshop/make_bolt_heads.py` writes `Data/Workshop/Bolts/` (plain Python glTF, as
  the wheel nut): `bolt_head.glb` (a flanged hex head, 22 mm across the flats), `bolt.glb` (with its 35 mm
  threaded shank), `screw_head.glb` (an 18 mm cross-point pan head) and `screw.glb` (with its pointed
  shank). `Tools/ue_build_workshop.py` imports them as `/Game/Workshop/SM_BoltHead`, `SM_Bolt`,
  `SM_ScrewHead`, `SM_Screw` (no collision, Nanite off; "bolts PASS: 4 models").
- **A head on every fixing done up**: `UDITeardownComponent::ShowBolts` draws one instanced mesh per part,
  attached to the part (a door's heads swing with it), with a head on each of its bolts or screws that is
  in. Every machine, from the replicated bolt lists, like the wheel nuts (which stay `ShowNuts`'s). Each
  head sits on the metal: as Dead Iron's `faceOf`, the part's thinnest side (out away from her middle) gives
  the way to look, and a line along it onto the part's shape (`DIPartShapes::Trace`) finds the face and its
  slope within 2.5 cm of the bolt's own point; the head is sunk 1.2 mm into it (no coplanar faces). Heads
  are 15 % bigger on parts of 40 kg and over, 15 % smaller under 3 kg; not drawn beyond 30 m.
- **The bolt being turned turns**: with the torque wrench or screwdriver held on a bolt, it is drawn
  turning (60 degree pulls of 0.35 s with 0.2 s back to seat, the screwdriver 90 degree twists: Dead Iron's
  `M.spanner` and `M.screwdriver`) and rising out of its hole (16 mm, a screw 7 mm, Dead Iron's
  `M.bolt.lift`) as it is undone, sinking home as it is done up; a slack one pulled up turns a little in
  place. It is left out of the heads meanwhile (`SetTurning`). The owner's machine draws its own from its
  keys and sends `ServerSetTurn` when a turn starts or stops (not every frame); the others draw it from
  the replicated `UDIWorkshopHands::Turn` (`COND_SkipOwner`), counting it through at her bolt time.
  Wheel nuts turn the same way.
- **An undone bolt falls**: when a bolt (screw, nut) of hers goes from in to out, every machine drops its own
  `ADIFallenBolt` (`Workshop/DIFallenBolt.h`): the whole bolt with its shank, springing off its hole along
  the way out and up (0.5 and 0.6 m/s, Dead Iron's `drop()`), tumbling, landing on the floor or the ground
  with a tink (`clink_A`, higher), and lying there, its physics put to sleep. It collides with world static
  only, so it drops past her body box to the floor under her. Done back up, the one from that hole is taken
  up off the floor. Nothing drops as she arrives or for a guest joining late (her bolts are only noted then).
  At most 80 lie in a world (the oldest goes). No wire traffic: each machine drops its own, so where one
  rests can differ by a few centimetres between machines.
- **Bolder hoops**: the rings round the bolts the tool can turn are thicker (3.5 px, the one pointed at
  5 px), never under 8 px across, with a dark edge under the colour so they read on bright paint
  (`UDIWorkshopHands::DrawHoop`).
- **The glow** (`/Game/Workshop/Materials/M_FitGlow`: unlit, translucent, seen through what is in front, a
  brighter rim, pulsing when `Pulse` is 1). Carrying a part within `FitRange` (300 cm) of its place on a
  truck that takes it, the place glows green and beats, drawn in the part's own shape where it goes, with a
  green hoop on screen round it, and the prompt says "Left mouse: put the ... on (its place glows)"; a click
  puts it on. As Dead Iron's guide, the part you look at glows a steady gold when it can come off now (empty
  hands), or with the torque wrench or screwdriver when its fixings are that tool's. The owner's machine
  only (`WantGlow`, `ApplyGlow`).
- **Check**: `Tools/bolt_test.ps1` (`-DIBoltTest`, `Workshop/DIBoltTest.h`): host and guest on one PC. The
  host's player: heads on every bolt in, aim (part glows), turn (drawn rising, left out of the heads),
  fall (an `SM_Bolt` at rest below its hole, on something), doup (back in, head back, the fallen one gone),
  fitspot (a light part carried: no glow 9 m off, its place glows within reach) and fit (a click puts it
  on). The guest: heads, seeturn, seefall, seedoup, as a friend would see them.

## Sounds

A part put down or dropped makes a metal drop (`metal_drop_0..3`, `Tools/workshop/make_drop_sounds.py`,
from Dead Iron's hit-A and clink-A with a plate's ring; 0.5.2: "change put down noise to metal drop
sound"), not Dead Iron's bolt drop.

## Rust, holes and dents

A part's finish also carries how far it has rusted through (`Holes`) and its dents with their chipped paint;
the rust is drawn by Dead Iron's rust field rather than a uniform patch. See [Condition.md](Condition.md).

**Drawing (8 Dec 2026):** the blaster, the guns and the oil can are now the hand-authored Niagara systems `NS_DIBlast`, `NS_DIPaintSpray` and `NS_DIOilSpray` (Docs/WorkshopFx.md); the washer jet is separate.

## 0.13.0 playtest polish (9 Dec 2026)

- **The ring is where it hits.** The jet is drawn, and lays the fine mask, from the gun's nozzle straight at the
  point under the reticle (`UDISprayFxSubsystem::NozzleOf`, `UDIWorkshopHands::AimPoint`); before, it ran parallel
  to the look from the gun 20 cm right of and below the eye, so the bare metal came up that far off the ring.
  The ring is drawn the size of the spot the jet takes off there (`FinePaint::SpotRadius`, `CursorSpot`).
- **Quicker:** the blast cuts half as fast again (`BlastRate` 9, `Tool::Blaster` rate 13.5); a held part turns
  twice as fast (arrow keys 240 degrees a second, mouse 0.7 degrees a count, `HoldPose`).
- **90 %:** blasting finishes a part by itself at 90 % (`BlastAutoDone`); priming and painting stay at 80 %.
- **Primer** builds at under half colour's rate (`PrimeRate`, `Tool::Primer`) and is dead matt grey
  (roughness 0.92 in the work layer, 0.9 at least on the surface library's primer, `age.hlsl`).
- **More air, less grit, more dust:** half the grit streaks (`JetTuning::Grit`), nearly every hit beats off a
  wisp of dust in the part's own paint colour (the jet's colour, `PaintDustOf`) or rust brown, the air drives it
  out further. `NS_DIBlast` (PR 556) takes the same numbers through its contract.

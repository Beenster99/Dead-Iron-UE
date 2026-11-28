# Renovation: taking parts off, and putting new ones on

The owner, 15 November 2026: "I'd like pretty much everything that could be removed on the vehicle or rusted, or have a different state through the damage model, to be removable. So it can be gamified: you point at it and click and it comes off in your hand. Or, if possible, a couple of bolts for most of the things that would be bolted on, that you point the spanner or a screwdriver at: two or three things you do. You hold your tool at it for a few seconds, it makes a nice animation and a noise, you've taken the two bolts off, and then you can lift the whole wing off, or a door. It maybe doesn't need to be every single bit on the vehicle, but I would like to be able to renovate the vehicles by taking bits off, eventually cleaning them, but in the beginning just replacing them with new bits. That's quite a big thing, so if it needs a plan and a milestone plan, go ahead."

This is that plan. **The owner's answers (15 Nov 2026): the parts suggested in question 1, an endless rack in the shed, and start R1. R1 to R5 are built (change sets 69 to 75).** The rest is not.

## What there is to build on

- **A wreck's decay record** (`sim/decay.ts`, `TruckState.decay`) already says which parts she has lost: doors, bonnet panels, and on the Ranger-front kinds a named list (`CONFIG.decay.parts`: load, hoops, lamps, tailgate, windscreen halves, bed sides, front and rear wings, bonnet top). It is dealt once and never changes in play.
- **The Ranger's drawing names its parts** (`panel('wingR', ...)` in `view/truck/bonnet.ts`, `cab.ts`, `bed.ts`), and her body is merged afresh from the parts she still has (`TruckView.showDecay`, `bodyParts`). The doors and bonnet panels are already separate controls on hinges (`HingedPanel`).
- **The Scout, the Wayfarer and the Drover name no parts.** Their drawings are one list each; only their doors, bonnet lid and cab are separate.
- **Wreckage** (`view/truck/wreckage.ts`) dents and rusts her as a whole, by position, from her decay. It is drawn only and has no idea of parts.
- **Tools** (`sim/items.ts`, `app/toolkit.ts`): the spanner is already held to a part and turned (the bleed screw); the toolbar, the VR backpack and the desktop click all exist. **The kit** (`sim/kit.ts`) already has things that are taken, carried, laid and put back. Both are the patterns to copy.
- **Desktop elastic hand** (change set 67), **touch** press-and-hold, **controller** A: all already work a "hold the tool at it" action.

## The idea, as the player meets it

1. Walk up to a door, a wing, a lamp. Take the **spanner** (or the **screwdriver** for small fittings: lamps, mirrors, plates).
2. Each bolted part shows its **bolts** (two to four, drawn as hex heads). Hold the tool to one: VR, the tool's tip at the bolt with the trigger held; desktop, look at it and hold the click; touch, press and hold. A ring fills over **about two seconds**, the tool turns with a ratchet's clicks, and the bolt spins out and drops into your pocket.
3. With its bolts out, the part is **loose**: take it (grip / click) and it comes away in your hand, a door on its hinge pins, a wing off its brackets. A big part wants **both hands in VR** (one is enough to drag it; both lift it). On desktop the elastic hand carries it.
4. Lay it down, or put it in the **bed** or on the **shed's racks**.
5. To fit one: take a part (a **new one from the shed's parts rack**, or one **salvaged from a wreck**), offer it up near its place: it **snaps** onto its brackets when close and square. Then the bolts back in, the same hold-and-turn.
6. Some parts are only **held on**, not bolted (the hoops, the load, the tarpaulin): they come off with a click, as asked.

Every part keeps its own **condition**: rust and dents. A wreck's old wing stays a rusty, dented wing wherever it is; a new one from the rack is clean paint. Later, **cleaning and painting** (wire brush, paint tin) bring an old part back.

## What it touches underneath

- **State.** A new record in the world, `WorldState.parts`, one entry per removable part of every truck: which truck and which place it belongs to (or none), whether it is **on** (with each bolt in or out), **held** (by whom, which hand), **lying** (where), or **stowed** (in a bed, on the shed's rack), and its **condition** (rust, dents, a seed for its dents). The decay record deals the starting state into it; after that, the parts record is the truth. Sent to the other players like the kit is.
- **The drawing.** A part **on** the truck stays merged in her body (no extra draw calls); a part **off** her is its own small mesh while it is held or lying, merged into the shed's or bed's mesh when stowed. Each part needs, in its own vehicle's drawing: its name, a frame (where it sits and how it is turned), its bolt positions, and its hinge or bracket points. That is the main work, vehicle by vehicle.
- **The model.** A part's mass adds to or comes off the truck's (a door is 25 kg, a wing 15 kg). A few parts matter beyond that, later (see R7). Nothing is scripted: a missing part is only missing.
- **Multiplayer.** As the kit: the host owns the record; a player's intents take a bolt out, take a part, put it down, fit it.

## Milestones

| | What | Done when |
|---|---|---|
| **R1** (built, change set 69) | **The parts register.** Every vehicle's drawing names its removable parts, with a frame and bolt points for each: the Ranger's list as now, plus doors, bonnet panels, bumper, mirrors, lamps, wings, windscreen; the Scout, Wayfarer and Drover given the same. `WorldState.parts`, dealt from the decay record; the decay record's "missing" moved into it. Nothing new for the player yet; wrecks look as they do now | Tests: every kind's parts named and found; a wreck's missing parts are exactly what her record said |
| **R2** (built, change set 70) | **Off by hand.** The parts that are only held on (hoops, load, bed sides, mirrors, lamps as a first stand-in) come off with a click or a grip, are carried, laid down, put in the bed, and offered back on (snap when close). VR two-handed lifting for the long ones | A part taken off one truck and fitted to another, in a test and in the browser |
| **R3** (built, change set 72) | **Bolts and tools.** Bolt heads on bolted parts (doors, wings, bonnet panels, bumper, tailgate). The spanner or the screwdriver held to a bolt for about two seconds: a progress ring, the tool turning, a ratchet's clicks (computed sound), the bolt spinning out. Loose parts lift off. Fitting: bolts back in. Desktop, VR, touch and controller | A wing unbolted and lifted off, a door off its hinges, both put back, on desktop and in the VR emulator |
| **R4** (built, change set 73) | **Spares.** A parts rack in the shed: new parts for each kind of vehicle, clean. Salvage: a part off a wreck can go on your truck if it fits her kind. A part carried in the bed has its weight | The owner renovates a worn start truck back to whole from the rack |
| **R5** (built, change sets 74 and 75) | **Each part its own condition.** The wreckage's dents and rust held per part, so a part keeps them when it moves; a new part clean. The truck's look made from her parts' conditions | A rusted wing moved to a clean truck stays rusted |
| **R6** | **Cleaning and painting.** A wire brush takes rust back over time held at a part; a paint tin repaints it in your truck's colour | A wing brushed and painted on the bench |
| **R7** | **Parts that matter.** Lamps light the road at night only if fitted and whole; a windscreen keeps the mud and rain off the driver (a view effect); a bumper carries the winch's fairlead; a missing wing lets the wheel throw mud at the cab. Each by the model | Each one in a test |

R1 to R3 are the heart of what the owner asked for. R4 makes it a renovation game. R5 to R7 are the polish and the reasons to bother.

## Costs and risks

- **Drawing work per vehicle** (R1) is the biggest cost: four vehicle drawings to cut into named parts with frames and bolt points. The Surveyor and the Carrier still stand on the Ranger's front, so they come with it.
- **Draw calls on the Quest:** parts on a truck stay merged; only a part in your hands or lying loose is its own mesh. A shed rack full of spares is one merged mesh.
- **Merging the body again** each time a part comes off or goes on costs a moment (it already does this once per wreck). Fine for a few parts a minute; it would not be for many a second.
- **Two-handed lifting in VR** is new; the kit's planks have a second hand that steers, which is the start of it.
- **The decay record and the parts record must agree** in a shared game: the host deals both, the joiners only read.

## Questions for the owner

1. **Which parts first?** Suggested: doors, bonnet panels (or the cars' lid), front wings, lamps, mirrors, bumper, tailgate, bed sides, hoops, windscreen. Wheels as a later step (a wheel change wants the jack, which is in the kit's brief and not yet built).
2. **Where do new parts come from?** An endless rack in the shed, a limited stock, or only what can be salvaged from wrecks? (Salvage makes the wrecks worth more than the trip home.)
3. **Bolts:** two to four per part, about two seconds each: does that feel right, or should a whole part come off in one longer hold?
4. **Does a missing part need to matter** beyond looks and weight (R7), and which first?
5. **The screwdriver** is a new tool in the backpack: fine?

## Answers (15 Nov 2026)

1. **Which parts first:** as suggested (doors, bonnet panels or a car's lid, front wings, lamps, mirrors, bumper, tailgate, bed sides, hoops, windscreen); wheels later.
2. **New parts:** an endless rack in the shed (R4).
3. **Bolts:** two to four, 1.5 to 2 seconds each (built: by the truck's rust).
4. Still open: whether a missing part matters beyond looks and weight.
5. **The screwdriver:** yes, a new tool (built).

## What R1 built

`src/sim/parts.ts` (`PLACES`, `placesOf`, `goneAtStart`, `isGone`): each kind's places with fixings, grip, mass and how the drawing knows it. `TruckState.gone`: the empty places, dealt from the decay record (`CONFIG.decay.more` for the parts named since the record was made, on a stream of their own), read by the doors' and bonnet's intents and by the drawing. The drawings name every place (`panel(...)` in `view/truck/`). R2 starts from here: a part taken off becomes a thing of its own in the world (`WorldState.parts`, as the plan says), and comes off `TruckState.gone` when it is fitted.

## What R2 built

`WorldState.parts` (`LoosePart`: held or lying), the rules in `sim/parts.ts` (`takeOff`, `takePart`, `layPart`, `fitPart`, `fitsOn`, `goneMass`, `kitOnIt`), the hands in `app/partHands.ts`, the shapes in `view/partsView.ts` (cut from the vehicle's own drawing by name). By hand for now: hoops, load, bed sides, mirrors, headlamps (`CONFIG.parts.byHand`). Not yet: carrying parts in a bed or on a rack (R4), a part's own paint and dents once fitted elsewhere (R5).

## What R3 built

`TruckState.unbolted` and the rules in `sim/parts.ts` (`loose`, `toolFor`, `boltTime`, `turnBolt`, intent `bolt`); the hands in `app/bolting.ts` (from the toolkit's spanner and screwdriver); the heads and the ring in `view/boltsView.ts`; the screwdriver (`ItemKind`, `itemsView.ts`, key 6). Next is R4: a parts rack in the shed (endless, the owner's answer) and carrying parts in a truck's bed.

## What R4 built

The parts yard (`view/partsView.ts` `buildYard`: one of every part of each make in the game, new, on pallets beside the shed; endless: `newPart`, `returnPart`); parts carried on a truck's load floor (`spec.loadFloor`, `stowPart`, `LoosePart` `carried`, `TruckState.cargo` weighed each tick and added to her mass). Next is R5: each part its own condition (rust, dents, paint), so a rusty wing stays rusty on a clean truck and a new one stays clean on a rusty one.

## What R5 built

`PartLook` (age, livery, and `dents`: the truck it was first knocked about on) on a loose part and by place on a truck (`TruckState.looks`); `applyLook` sets any paint from it; each truck's dents kept by her id (`DENTS`) so a part is pressed with them wherever it goes; old parts rusted through, new ones smooth and clean; a renovated truck not baked into one shape. Next is R6: cleaning and painting (a wire brush and a paint tin), which would change a part's look in place.

## The guide, the radiator, and wheels (change set 76)

The owner wanted to strip a truck's front to work on the engine and could not see what held things on. Built: the guide (the part pointed at glows, its fixings ringed and seen through anything; a part in its way glows blue), `under` / `open` in the register for parts under other parts, and the radiator as a part.

**Wheels (proposed, not built).** A wheel off is the vehicle model's business: she must stand on something. Proposal: (1) a **jack** in the recovery kit (it is in the kit's brief), put under an axle end by hand and pumped up: it carries that corner in the model in place of the wheel's spring; (2) the wheel's **nuts** (five or six, the spanner) show and come off only with that corner's weight on the jack; (3) the wheel is a part (heavy: both hands in VR), with a spare on the truck or new from the yard; (4) driven off the jack, or with a wheel missing, she comes down on her brake drum (a hard, dragging contact). About the size of R3. To be asked of the owner.
